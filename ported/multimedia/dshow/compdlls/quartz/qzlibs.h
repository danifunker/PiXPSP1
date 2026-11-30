/*++

Module Name:

    qzlibs.h

Abstract:

    The names quartz.cpp's class factory table takes from the filter libraries: for each class,
    the one static member the table names (its CreateInstance, and an init routine where XP's
    table has one), declared as the library's own header declares it (the file and line are
    given). The tree lacks the directory that links quartz.dll (dshow\compdlls\quartz), so
    nothing says how its master table reached them.

    The libraries' headers are not included here: each wants its library's own include path
    (render.h, modex.h, colour.h, mpegdef.h, the ATL 2.1 headers, VPManager.h...) and several
    have names in common (allocate.h of image\video and of image\modex, window.h of image\video
    and of image2\wm, resource.h of four of them), so one file cannot include them all. A member
    declared here has the decorated name of the library's, which is what the linker joins:
    ?CreateInstance@<class>@@SAPAVCUnknown@@PAUIUnknown@@PAJ@Z for each factory and
    ?<name>@<class>@@SAXHPBU_GUID@@@Z for an init routine. The classes are declared with that
    member alone, and nothing here or in quartz.cpp makes or uses one of them otherwise.

--*/

#ifndef _QZLIBS_H_
#define _QZLIBS_H_

//
// filters\core\filgraph\filgraph (filgraph.lib)
//

class CFilterGraph {                    // filgraph.h:1033-1037
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
    static void InitClass(BOOL, const CLSID *);
    static CUnknown *CreateThreadedInstance(LPUNKNOWN pUnk, HRESULT *phr);
};

class CFilterMapper2 {                  // mapper.h:338-341
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
    static void MapperInit(BOOL bLoading,const CLSID *rclsid);
};

//
// filters\avi
//

class CAVIDocument {                    // avisrc\avisrc.h:82 (avisrc.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CAVIDec {                         // dec\dec.h:64 (dec.lib)
public:
    static CUnknown * CreateInstance(LPUNKNOWN, HRESULT *);
};

class CAVIDraw {                        // draw\draw.h:169 (draw.lib)
public:
    static CUnknown * CreateInstance(LPUNKNOWN, HRESULT *);
};

class CMjpegDec {                       // mjpeg\decode\mjpeg.h:56 (MJPGdec.lib)
public:
    static CUnknown * CreateInstance(LPUNKNOWN, HRESULT *);
};

class CMJPGEnc {                        // mjpeg\encode\mjpgenc.h:56 (MJPGEnc.lib)
public:
    static CUnknown * CreateInstance(LPUNKNOWN, HRESULT *);
};

//
// filters\image
//

class CColour {                         // colour\colour.h:158 (colour.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk,HRESULT *phr);
};

class CDither {                         // dither\dither.h:38 (dither.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk,HRESULT *phr);
};

class CModexRenderer {                  // modex\modex.h:365 (modex.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CRenderer {                       // video\image.h:119 (image.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

// video\hook.h:31 (image.lib, hook.cpp)
void OnProcessAttachment(BOOL bLoading,const CLSID *rclsid);

class CVideoProperties {                // vidprop\vidprop.h:92 (vidprop.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
};

class CQualityProperties {              // vidprop\vidprop.h:141
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
};

class CPerformanceProperties {          // vidprop\vidprop.h:166
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
};

class CModexProperties {                // vidprop\vidprop.h:222
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
};

//
// filters\image2: the Video Mixing Renderer and its parts
//

class CVMRFilter {                      // video\vmrenderer.h:544-545 (VMRenderer.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
    static CUnknown *CreateInstance2(LPUNKNOWN, HRESULT *);
};

class CAllocatorPresenter {             // ap\apobj.h:34-35 (VMRAllocPresenter.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
    static CUnknown *CreateInstanceDDXclMode(LPUNKNOWN, HRESULT *);
};

class CVideoMixer {                     // mixer\mixerobj.h:432 (VMRMixer.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CImageSync {                      // core\imagesyncobj.h:18 (VMRImageSync.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CVPMFilter {                      // vpm\vpmanager.h:51 (VPManager.lib)
public:
    static CUnknown* CreateInstance(LPUNKNOWN, HRESULT* );
};

//
// filters\wav\audio
//

class CWaveOutDevice {                  // waveout\wave.h:20 (waveout.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CDSoundDevice {                   // waveout\dsr.h:191-194
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
    static void InitClass(BOOL, const CLSID *);
};

class CMidiOutDevice {                  // waveout\midiout.h:19
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CAudioRendererProperties {        // waveout\audprop.h:25
public:
    static CUnknown *CreateInstance(LPUNKNOWN lpunk, HRESULT *phr);
};

class CAudioRendererAdvancedProperties { // waveout\audprop.h:67
public:
    static CUnknown *CreateInstance(LPUNKNOWN lpunk, HRESULT *phr);
};

class CQKsAudIntfHandler {              // qksaud\qksaud.h:130 (qksaud.lib)
public:
    static CUnknown* CALLBACK CreateInstance(LPUNKNOWN UnkOuter, HRESULT* hr);
};

class CAudioInputMixerProperties {      // audpropi\audpropi.h:16 (audpropi.lib)
public:
    static CUnknown *WINAPI CreateInstance(LPUNKNOWN lpUnk,HRESULT *phr);
};

//
// filters\mpeg1, filters\core\asyncrdr, filters\lin21dec2, filters\xmlgraph
//

class CMpeg1Splitter {                  // mpeg1\mpgsplit\mpgsplit.h:444 (mpgsplit.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CAsyncReader {                    // core\asyncrdr\code\asyncrdr.h:172 (asyncrdr.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CURLReader {                      // core\asyncrdr\url\urlrdr.h:278 (urlrdr.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CPersistMoniker {                 // core\asyncrdr\url\urlrdr.h:357 (urlrdr.lib, pmkrpid.cpp)
public:
    static CUnknown *CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
};

class CLine21DecFilter2 {               // lin21dec2\l21dfilt.h:258 (Lin21Dec2.lib)
public:
    static CUnknown * CreateInstance(LPUNKNOWN, HRESULT *) ;
};

// xmlgraph\xmlgraph.h:18 (xmlgraph.lib)
CUnknown *CreateXMLGraphInstance(LPUNKNOWN, HRESULT *);

//
// filterus
//

class CAviMSRFilter {                   // avi\avimsr\avimsr.h:25 (avimsr.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CMediaPropertyBag {               // avi\avimsr\avimsr.h:318 (avimsr.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CWAVEParse {                      // wav\wavemsr\wavemsr.h:32 (waverdr.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN lpunk, HRESULT *phr);
};

class CACMWrapper {                     // wav\acmwrap\acmwrap.h:54 (acmwrap.lib)
public:
    static CUnknown * CreateInstance(LPUNKNOWN, HRESULT *);
};

class CMIDIParse {                      // midi\midirdr\midirdr.h:30 (midirdr.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN lpunk, HRESULT *phr);
};

class CLyricRead {                      // text\lyrread\lyrread.h:24 (lyrread.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN lpunk, HRESULT *phr);
};

// text\sami\samiread.h:9 (samiread.lib)
CUnknown *CreateSAMIInstance(LPUNKNOWN lpunk, HRESULT *phr);

class CTextThing {                      // text\textrend\textrend.h:25 (textrend.lib)
public:
    static CUnknown * WINAPI CreateInstance(LPUNKNOWN pUnk, HRESULT *phr);
};

class CFileRendFilter {                 // core\filerend\filerend.h:111 (filerend.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

class CMultFilter {                     // core\filerend\filerend.h:232 (filerend.lib)
public:
    static CUnknown *CreateInstance(LPUNKNOWN, HRESULT *);
};

//
// The registration data of the filters (AMOVIESETUP_FILTER), each declared extern const in the
// library's header before the definition its .cpp has, so of external linkage
//

extern const AMOVIESETUP_FILTER sudAVIDoc;          // filters\avi\avisrc\avisrc.h:9
extern const AMOVIESETUP_FILTER sudAVIDec;          // filters\avi\dec\dec.h:3
extern const AMOVIESETUP_FILTER sudAVIDraw;         // filters\avi\draw\draw.h:3
extern const AMOVIESETUP_FILTER sudColourFilter;    // filters\image\colour\colour.h:7
extern const AMOVIESETUP_FILTER sudDitherFilter;    // filters\image\dither\dither.h:7
extern const AMOVIESETUP_FILTER sudModexFilter;     // filters\image\modex\modex.h:7
extern const AMOVIESETUP_FILTER sudVideoFilter;     // filters\image\video\image.h:8
extern const AMOVIESETUP_FILTER sudVMRFilter;       // filters\image2\video\vmrenderer.h:29
extern const AMOVIESETUP_FILTER sudVPManager;       // filters\image2\vpm\vpmextern.h:20
extern const AMOVIESETUP_FILTER sudMpgsplit;        // filters\mpeg1\mpgsplit\mpgsplit.h:13
extern const AMOVIESETUP_FILTER sudAsyncRdr;        // filters\core\asyncrdr\code\asyncrdr.h:6
extern const AMOVIESETUP_FILTER sudURLRdr;          // filters\core\asyncrdr\url\urlrdr.h:6
extern const AMOVIESETUP_FILTER sudMjpegDec;        // filters\avi\mjpeg\decode\mjpeg.h:9
extern const AMOVIESETUP_FILTER sudLine21Dec2;      // filters\lin21dec2\l21dfilt.h:11
extern const AMOVIESETUP_FILTER sudAvimsrDll;       // filterus\avi\avimsr\avimsr.h:13
extern const AMOVIESETUP_FILTER sudWAVEParse;       // filterus\wav\wavemsr\wavemsr.h:3
extern const AMOVIESETUP_FILTER sudAcmWrap;         // filterus\wav\acmwrap\acmwrap.h:10
extern const AMOVIESETUP_FILTER sudMIDIParse;       // filterus\midi\midirdr\midirdr.h:3
extern const AMOVIESETUP_FILTER sudLyricRead;       // filterus\text\lyrread\lyrread.h:3
extern const AMOVIESETUP_FILTER sudSAMIRead;        // filterus\text\sami\samiread.h:3
extern const AMOVIESETUP_FILTER sudTextRend;        // filterus\text\textrend\textrend.h:19
extern const AMOVIESETUP_FILTER sudMultiParse;      // filterus\core\filerend\filerend.h:257
extern const AMOVIESETUP_FILTER sudFileRend;        // filterus\core\filerend\filerend.h:258

//
// Class identifiers the libraries define themselves (DEFINE_GUID in their headers, defined
// where their .cpp includes initguid.h; the others are in uuids.h, strmiids.lib)
//

EXTERN_C const GUID CLSID_WAVEParser;               // filterus\wav\wavemsr\wavemsr.h
EXTERN_C const GUID CLSID_MIDIParser;               // filterus\midi\midirdr\midirdr.h
EXTERN_C const GUID CLSID_MultFile;                 // filterus\core\filerend\filerend.h
EXTERN_C const GUID CLSID_FileRend;                 // filterus\core\filerend\filerend.h
EXTERN_C const GUID CLSID_LyricReader;              // filterus\text\lyrread\lyrread.h
EXTERN_C const GUID CLSID_SAMIReader;               // filterus\text\sami\samiread.h
EXTERN_C const GUID CLSID_TextThing;                // filterus\text\textrend\textrend.h
EXTERN_C const GUID CLSID_XMLGraphBuilder;          // filters\xmlgraph\xmlgraph.h
EXTERN_C const GUID CLSID_VideoMixer;               // filters\image2\inc\vmruuids.h
EXTERN_C const GUID CLSID_ImageSynchronization;     // filters\image2\inc\vmruuids.h

#endif // _QZLIBS_H_
