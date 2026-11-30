/*++

Module Name:

    mpglavc.c

Abstract:

    The port's MPEG decoders' side of FFmpeg's libavcodec (release 4.4.5, third_party/ffmpeg): a parser and
    a decoder of libavcodec for each stream, the times DirectShow gives carried through them, the pictures
    handed on as libavcodec made them and the sound converted to interleaved 16-bit samples. See mpglavc.h.
    Compiled with FFmpeg's headers by build/make-ffmpeglib.sh (obj/xp/lib/mpglavc.lib), not by the sources
    file of the directory above, whose XP headers have no stdint.h.

    The input is copied into a buffer of the decoder's own with the zeroed tail libavcodec reads past the
    end of its data (AV_INPUT_BUFFER_PADDING_SIZE): the parser hands the decoder pointers into what it is
    given, and a sample of DirectShow has no such tail.

--*/

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string.h>

#include "libavcodec/avcodec.h"
#include "libavutil/frame.h"
#include "libavutil/mem.h"
#include "libavutil/log.h"
#include "libavutil/pixdesc.h"
#include "libavutil/ffversion.h"

#include "mpglavc.h"

struct _MPGLAVC {
    int Kind;
    AVCodecContext *Context;
    AVCodecParserContext *Parser;
    AVPacket *Packet;
    AVFrame *Frame;
    uint8_t *Header;                // the sequence header, padded
    int HeaderLength;
    int HeaderPending;              // to be given before the next data
    uint8_t *Buffer;                // the copy of the input, padded
    int BufferSize;
    short *Pcm;                     // the interleaved sound of a frame
    int PcmSize;                    // in samples
    unsigned long Frames;
    unsigned __int64 Ticks;
    LARGE_INTEGER Frequency;
};

//
// libavcodec's messages: warnings and errors to the debugger, the rest nowhere
//

static void
MpgLavcLog(
    void *Object,
    int Level,
    const char *Format,
    va_list Arguments
    )
{
    char Line[256];
    int Prefix = 1;

    if (Level > AV_LOG_WARNING) {
        return;
    }

    strcpy(Line, "mpgcodec: ");
    av_log_format_line(Object, Level, Format, Arguments, Line + 10, sizeof(Line) - 10, &Prefix);
    OutputDebugStringA(Line);
}

const char *
MpgLavcVersion(
    void
    )
{
    return FFMPEG_VERSION;
}

static enum AVCodecID
MpgLavcCodecId(
    int Kind
    )
{
    switch (Kind) {
    case MPGLAVC_MPEG1VIDEO: return AV_CODEC_ID_MPEG1VIDEO;
    case MPGLAVC_MPEG2VIDEO: return AV_CODEC_ID_MPEG2VIDEO;
    case MPGLAVC_MPEGAUDIO1: return AV_CODEC_ID_MP1;
    case MPGLAVC_MPEGAUDIO2: return AV_CODEC_ID_MP2;
    case MPGLAVC_MPEGAUDIO3: return AV_CODEC_ID_MP3;
    }
    return AV_CODEC_ID_NONE;
}

static int
MpgLavcIsVideo(
    const MPGLAVC *Decoder
    )
{
    return Decoder->Kind == MPGLAVC_MPEG1VIDEO || Decoder->Kind == MPGLAVC_MPEG2VIDEO;
}

MPGLAVC *
MpgLavcOpen(
    int Kind,
    const unsigned char *Header,
    int HeaderLength
    )
{
    static LONG LogSet;
    enum AVCodecID Id = MpgLavcCodecId(Kind);
    const AVCodec *Codec;
    MPGLAVC *Decoder;

    if (InterlockedExchange(&LogSet, 1) == 0) {
        av_log_set_callback(MpgLavcLog);
    }

    Codec = avcodec_find_decoder(Id);
    if (Codec == NULL) {
        return NULL;
    }

    Decoder = av_mallocz(sizeof(*Decoder));
    if (Decoder == NULL) {
        return NULL;
    }

    Decoder->Kind = Kind;
    QueryPerformanceFrequency(&Decoder->Frequency);
    Decoder->Context = avcodec_alloc_context3(Codec);
    Decoder->Parser = av_parser_init(Id);
    Decoder->Packet = av_packet_alloc();
    Decoder->Frame = av_frame_alloc();
    if (Decoder->Context == NULL || Decoder->Parser == NULL || Decoder->Packet == NULL || Decoder->Frame == NULL) {
        MpgLavcClose(Decoder);
        return NULL;
    }

    //
    // One thread (the port's FFmpeg has none), times in DirectShow's units, and of the sample formats
    // the fixed-point MPEG audio decoders make, interleaved 16-bit
    //

    Decoder->Context->thread_count = 1;
    Decoder->Context->pkt_timebase.num = 1;
    Decoder->Context->pkt_timebase.den = 10000000;
    if (!MpgLavcIsVideo(Decoder)) {
        Decoder->Context->request_sample_fmt = AV_SAMPLE_FMT_S16;
    }

    if (avcodec_open2(Decoder->Context, Codec, NULL) < 0) {
        MpgLavcClose(Decoder);
        return NULL;
    }

    if (Header != NULL && HeaderLength > 0) {
        Decoder->Header = av_mallocz(HeaderLength + AV_INPUT_BUFFER_PADDING_SIZE);
        if (Decoder->Header == NULL) {
            MpgLavcClose(Decoder);
            return NULL;
        }

        memcpy(Decoder->Header, Header, HeaderLength);
        Decoder->HeaderLength = HeaderLength;
        Decoder->HeaderPending = 1;
    }

    return Decoder;
}

void
MpgLavcClose(
    MPGLAVC *Decoder
    )
{
    if (Decoder == NULL) {
        return;
    }

    if (Decoder->Parser != NULL) {
        av_parser_close(Decoder->Parser);
    }

    avcodec_free_context(&Decoder->Context);
    av_packet_free(&Decoder->Packet);
    av_frame_free(&Decoder->Frame);
    av_free(Decoder->Header);
    av_free(Decoder->Buffer);
    av_free(Decoder->Pcm);
    av_free(Decoder);
}

static unsigned __int64
MpgLavcNow(
    void
    )
{
    LARGE_INTEGER Now;

    QueryPerformanceCounter(&Now);
    return (unsigned __int64)Now.QuadPart;
}

//
// A picture or a sound decoded: to the callback
//

static int
MpgLavcPicture(
    MPGLAVC *Decoder,
    AVFrame *Frame,
    void *Context,
    MPGLAVC_PICTURE_CALLBACK OnPicture
    )
{
    const AVPixFmtDescriptor *Format = av_pix_fmt_desc_get(Frame->format);
    AVRational Rate = Decoder->Context->framerate;
    MPGLAVC_PICTURE Picture;
    int64_t Time;

    if (Format == NULL || (Format->flags & AV_PIX_FMT_FLAG_PLANAR) == 0 || Format->nb_components < 3 ||
        Format->comp[0].depth != 8 || (Format->flags & AV_PIX_FMT_FLAG_RGB) != 0) {
        return 0;
    }

    Picture.Plane[0] = Frame->data[0];
    Picture.Plane[1] = Frame->data[1];
    Picture.Plane[2] = Frame->data[2];
    Picture.Pitch[0] = Frame->linesize[0];
    Picture.Pitch[1] = Frame->linesize[1];
    Picture.Pitch[2] = Frame->linesize[2];
    Picture.Width = Frame->width;
    Picture.Height = Frame->height;
    Picture.ChromaShiftX = Format->log2_chroma_w;
    Picture.ChromaShiftY = Format->log2_chroma_h;
    Picture.KeyFrame = Frame->key_frame;
    Picture.PictureType = (char)av_get_picture_type_char(Frame->pict_type);
    Time = Frame->best_effort_timestamp != AV_NOPTS_VALUE ? Frame->best_effort_timestamp : Frame->pts;
    Picture.Time = Time != AV_NOPTS_VALUE ? Time : MPGLAVC_NOTIME;
    Picture.Duration = 0;
    if (Rate.num > 0 && Rate.den > 0) {
        Picture.Duration = av_rescale(10000000, Rate.den, Rate.num);
        Picture.Duration += Picture.Duration * Frame->repeat_pict / 2;
    }

    return OnPicture != NULL ? OnPicture(Context, &Picture) : 0;
}

static int
MpgLavcSound(
    MPGLAVC *Decoder,
    AVFrame *Frame,
    void *Context,
    MPGLAVC_SOUND_CALLBACK OnSound
    )
{
    MPGLAVC_SOUND Sound;
    int Channels = Frame->channels;
    int Count = Frame->nb_samples;
    int c, i;

    if (Channels <= 0 || Count <= 0) {
        return 0;
    }

    if (Decoder->PcmSize < Channels * Count) {
        av_free(Decoder->Pcm);
        Decoder->PcmSize = 0;
        Decoder->Pcm = av_malloc(Channels * Count * sizeof(short));
        if (Decoder->Pcm == NULL) {
            return 0;
        }

        Decoder->PcmSize = Channels * Count;
    }

    //
    // 16-bit, interleaved or a plane each (S16, S16P: what the fixed-point decoders make)
    //

    switch (Frame->format) {
    case AV_SAMPLE_FMT_S16:
        memcpy(Decoder->Pcm, Frame->extended_data[0], Channels * Count * sizeof(short));
        break;

    case AV_SAMPLE_FMT_S16P:
        for (c = 0; c < Channels; c++) {
            const short *Plane = (const short *)Frame->extended_data[c];
            short *Out = Decoder->Pcm + c;

            for (i = 0; i < Count; i++) {
                *Out = Plane[i];
                Out += Channels;
            }
        }
        break;

    default:
        return 0;
    }

    Sound.Samples = Decoder->Pcm;
    Sound.Count = Count;
    Sound.Channels = Channels;
    Sound.Rate = Frame->sample_rate;
    Sound.Time = Frame->pts != AV_NOPTS_VALUE ? Frame->pts : MPGLAVC_NOTIME;
    return OnSound != NULL ? OnSound(Context, &Sound) : 0;
}

//
// Everything the decoder has ready, to the callbacks
//

static int
MpgLavcReceive(
    MPGLAVC *Decoder,
    void *Context,
    MPGLAVC_PICTURE_CALLBACK OnPicture,
    MPGLAVC_SOUND_CALLBACK OnSound
    )
{
    unsigned __int64 Start;
    int Result, Stop;

    for (;;) {
        Start = MpgLavcNow();
        Result = avcodec_receive_frame(Decoder->Context, Decoder->Frame);
        Decoder->Ticks += MpgLavcNow() - Start;
        if (Result < 0) {
            return 0;
        }

        Decoder->Frames++;
        if (MpgLavcIsVideo(Decoder)) {
            Stop = MpgLavcPicture(Decoder, Decoder->Frame, Context, OnPicture);
        } else {
            Stop = MpgLavcSound(Decoder, Decoder->Frame, Context, OnSound);
        }

        av_frame_unref(Decoder->Frame);
        if (Stop != 0) {
            return Stop;
        }
    }
}

//
// A frame the parser cut out (or NULL: the end), to the decoder; what that makes, to the callbacks
//

static int
MpgLavcSend(
    MPGLAVC *Decoder,
    const uint8_t *Data,
    int Length,
    int64_t Time,
    void *Context,
    MPGLAVC_PICTURE_CALLBACK OnPicture,
    MPGLAVC_SOUND_CALLBACK OnSound
    )
{
    unsigned __int64 Start;
    AVPacket *Packet = NULL;
    int Result, Stop;

    if (Data != NULL) {
        Packet = Decoder->Packet;
        av_packet_unref(Packet);
        Packet->data = (uint8_t *)Data;
        Packet->size = Length;
        Packet->pts = Time;
        Packet->dts = AV_NOPTS_VALUE;
    }

    for (;;) {
        Start = MpgLavcNow();
        Result = avcodec_send_packet(Decoder->Context, Packet);
        Decoder->Ticks += MpgLavcNow() - Start;
        Stop = MpgLavcReceive(Decoder, Context, OnPicture, OnSound);
        if (Stop != 0) {
            return Stop;
        }

        //
        // (a decoder with output it could not hand on takes the packet once that is received)
        //

        if (Result != AVERROR(EAGAIN)) {
            return 0;
        }
    }
}

//
// Bytes of the stream through the parser; each frame it completes, to the decoder
//

static int
MpgLavcParse(
    MPGLAVC *Decoder,
    const uint8_t *Data,
    int Length,
    int64_t Time,
    void *Context,
    MPGLAVC_PICTURE_CALLBACK OnPicture,
    MPGLAVC_SOUND_CALLBACK OnSound
    )
{
    unsigned __int64 Start;
    uint8_t *Frame;
    int FrameLength, Used, Stop;
    int End = Data == NULL;

    if (Decoder->Parser == NULL) {
        return 0;
    }

    do {
        Start = MpgLavcNow();
        Used = av_parser_parse2(Decoder->Parser, Decoder->Context, &Frame, &FrameLength, Data, Length,
                                Time, AV_NOPTS_VALUE, 0);
        Decoder->Ticks += MpgLavcNow() - Start;

        //
        // (the time belongs to the first frame that starts in these bytes: given once, as libavformat
        // gives a packet's)
        //

        Time = AV_NOPTS_VALUE;
        if (Used < 0) {
            return 0;
        }

        if (Data != NULL) {
            Data += Used;
            Length -= Used;
        }

        if (FrameLength > 0) {
            Stop = MpgLavcSend(Decoder, Frame, FrameLength, Decoder->Parser->pts, Context, OnPicture, OnSound);
            if (Stop != 0) {
                return Stop;
            }
        }
    } while (Length > 0 && !End);

    return 0;
}

int
MpgLavcDecode(
    MPGLAVC *Decoder,
    const unsigned char *Data,
    int Length,
    __int64 Time,
    void *Context,
    MPGLAVC_PICTURE_CALLBACK OnPicture,
    MPGLAVC_SOUND_CALLBACK OnSound
    )
{
    int64_t Pts = Time != MPGLAVC_NOTIME ? Time : AV_NOPTS_VALUE;
    int Stop;

    //
    // The end: what the parser holds, then the decoder drained; both made ready for a new stream
    //

    if (Data == NULL) {
        Stop = MpgLavcParse(Decoder, NULL, 0, AV_NOPTS_VALUE, Context, OnPicture, OnSound);
        if (Stop == 0) {
            Stop = MpgLavcSend(Decoder, NULL, 0, AV_NOPTS_VALUE, Context, OnPicture, OnSound);
        }

        MpgLavcFlush(Decoder);
        return Stop;
    }

    if (Length <= 0) {
        return 0;
    }

    //
    // The sequence header ahead of the first data (after the start, a flush or the end): with the data's time,
    // as the frame the parser cuts starts in the header and takes the time of the bytes it starts in
    //

    if (Decoder->HeaderPending) {
        Decoder->HeaderPending = 0;
        Stop = MpgLavcParse(Decoder, Decoder->Header, Decoder->HeaderLength, Pts, Context, OnPicture, OnSound);
        Pts = AV_NOPTS_VALUE;
        if (Stop != 0) {
            return Stop;
        }
    }

    if (Decoder->BufferSize < Length) {
        av_free(Decoder->Buffer);
        Decoder->BufferSize = 0;
        Decoder->Buffer = av_malloc(Length + AV_INPUT_BUFFER_PADDING_SIZE);
        if (Decoder->Buffer == NULL) {
            return 0;
        }

        Decoder->BufferSize = Length;
    }

    memcpy(Decoder->Buffer, Data, Length);
    memset(Decoder->Buffer + Length, 0, AV_INPUT_BUFFER_PADDING_SIZE);
    return MpgLavcParse(Decoder, Decoder->Buffer, Length, Pts, Context, OnPicture, OnSound);
}

void
MpgLavcFlush(
    MPGLAVC *Decoder
    )
{
    avcodec_flush_buffers(Decoder->Context);

    //
    // (the parser has no flush of its own: a new one)
    //

    av_parser_close(Decoder->Parser);
    Decoder->Parser = av_parser_init(MpgLavcCodecId(Decoder->Kind));
    Decoder->HeaderPending = Decoder->Header != NULL;
}

void
MpgLavcSkip(
    MPGLAVC *Decoder,
    int Level
    )
{
    Decoder->Context->skip_frame = Level >= 2 ? AVDISCARD_NONKEY : Level == 1 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
}

void
MpgLavcStatistics(
    MPGLAVC *Decoder,
    unsigned long *Frames,
    unsigned __int64 *Microseconds
    )
{
    *Frames = Decoder->Frames;
    *Microseconds = Decoder->Frequency.QuadPart != 0 ? Decoder->Ticks * 1000000 / (unsigned __int64)Decoder->Frequency.QuadPart : 0;
}
