/*
 * v3dframe.h: the control lists of the smallest frame a V3D 4.2 core can be asked for: no
 * primitive, one colour buffer cleared and stored. The packets and their order are those
 * Mesa's v3d driver writes for such a frame (v3dx_draw.c start_binning, v3dx_job.c
 * bcl_epilogue, v3dx_rcl.c emit_rcl); the layout of each is of v3d_packet.xml (V3D 4.2).
 * Plain C with nothing of a system in it, so that the bytes can be compared, on the machine
 * that builds, with what Mesa's own packers make (tools/v3dframe-check.c).
 */

#ifndef _V3DFRAME_
#define _V3DFRAME_

#define FRAME_TILE          64      /* 64 by 64 pixels: 32 bits a pixel, no multisampling */
#define FRAME_BCL_OFFSET    0       /* where the lists lie in their buffer */
#define FRAME_RCL_OFFSET    0x400
#define FRAME_TILE_OFFSET   0x800
#define FRAME_LISTS_LENGTH  0x1000

typedef struct _FRAME {
    unsigned int Lists;             /* addresses, as the core sees them: the buffer of the lists, */
    unsigned int TileAlloc;         /* the tile allocation memory of the binner, */
    unsigned int Target;            /* the picture: RGBA8, raster order, Width * 4 bytes a line */
    unsigned int Width;
    unsigned int Height;
    unsigned int Colour;            /* red in the lowest byte, alpha in the highest */
    unsigned int BclEnd;            /* out: the ends of the two lists, addresses of the core */
    unsigned int RclEnd;
} FRAME;

static unsigned char *FramePut32(unsigned char *P, unsigned int Value)
{
    P[0] = (unsigned char)Value;
    P[1] = (unsigned char)(Value >> 8);
    P[2] = (unsigned char)(Value >> 16);
    P[3] = (unsigned char)(Value >> 24);
    return P + 4;
}

static unsigned char *FramePut16(unsigned char *P, unsigned int Value)
{
    P[0] = (unsigned char)Value;
    P[1] = (unsigned char)(Value >> 8);
    return P + 2;
}

static unsigned char *FrameStore(unsigned char *P, unsigned int Buffer, unsigned int Format, unsigned int Stride,
                                 unsigned int Address)
{
    *P++ = 29;                                      /* STORE_TILE_BUFFER_GENERAL */
    *P++ = (unsigned char)Buffer;                   /* buffer; memory format raster, no flip */
    P = FramePut16(P, Format << 4);                 /* output format; sample 0, no dither, no swap */
    P[0] = (unsigned char)(Stride << 4);            /* the stride, 20 bits from bit 4 */
    P[1] = (unsigned char)(Stride >> 4);
    P[2] = (unsigned char)(Stride >> 12);
    P += 3;
    P = FramePut16(P, 0);                           /* height: for a flipped picture only */
    return FramePut32(P, Address);
}

static void FrameBuild(unsigned char *Lists, FRAME *Frame)
{
    unsigned int TilesX = (Frame->Width + FRAME_TILE - 1) / FRAME_TILE;
    unsigned int TilesY = (Frame->Height + FRAME_TILE - 1) / FRAME_TILE;
    unsigned char *P;
    unsigned char *TileList;
    unsigned int Pass;
    unsigned int X;
    unsigned int Y;

    /*
     * The binning list.
     */

    P = Lists + FRAME_BCL_OFFSET;
    *P++ = 119; *P++ = 0;                           /* NUMBER_OF_LAYERS: 1 */
    *P++ = 120;                                     /* TILE_BINNING_MODE_CFG */
    *P++ = 0;                                       /* blocks of 64 bytes */
    *P++ = 0;                                       /* one render target, 32 bits, no multisampling */
    *P++ = 0; *P++ = 0;
    P = FramePut16(P, Frame->Width - 1);
    P = FramePut16(P, Frame->Height - 1);
    *P++ = 19;                                      /* FLUSH_VCD_CACHE */
    *P++ = 92; P = FramePut32(P, 0);                /* OCCLUSION_QUERY_COUNTER: none */
    *P++ = 6;                                       /* START_TILE_BINNING */
    *P++ = 4;                                       /* FLUSH */
    Frame->BclEnd = Frame->Lists + (unsigned int)(P - Lists);

    /*
     * What is done for each tile: nothing loaded, the binner's list for the tile (empty),
     * the colour buffer stored, the tile buffers cleared for the next.
     */

    TileList = P = Lists + FRAME_TILE_OFFSET;
    *P++ = 125;                                     /* TILE_COORDINATES_IMPLICIT */
    *P++ = 26;                                      /* END_OF_LOADS */
    *P++ = 56; *P++ = 2;                            /* PRIM_LIST_FORMAT: triangles */
    *P++ = 54; P = FramePut32(P, 0);                /* SET_INSTANCEID */
    *P++ = 21; *P++ = 0;                            /* BRANCH_TO_IMPLICIT_TILE_LIST, set 0 */
    P = FrameStore(P, 0, 27, Frame->Width * 4, Frame->Target);  /* render target 0 as RGBA8 */
    *P++ = 25; *P++ = 3;                            /* CLEAR_TILE_BUFFERS: all targets, depth and stencil */
    *P++ = 27;                                      /* END_OF_TILE_MARKER */
    *P++ = 18;                                      /* RETURN_FROM_SUB_LIST */
    X = (unsigned int)(P - Lists);

    /*
     * The rendering list.
     */

    P = Lists + FRAME_RCL_OFFSET;
    *P++ = 121; *P++ = 0;                           /* TILE_RENDERING_MODE_CFG_COMMON, one target */
    P = FramePut16(P, Frame->Width);
    P = FramePut16(P, Frame->Height);
    *P++ = 0x40; *P++ = 0; *P++ = 0;                /* no early Z; 32 bits; depth type 32F */
    *P++ = 121; *P++ = 3;                           /* ..._CLEAR_COLORS_PART1, target 0 */
    P = FramePut32(P, Frame->Colour);
    *P++ = 0; *P++ = 0; *P++ = 0;
    *P++ = 121; *P++ = 0x81;                        /* ..._COLOR: target 0 of type 8, 32 bits, no clamp */
    P = FramePut32(P, 0);
    *P++ = 0; *P++ = 0; *P++ = 0;
    *P++ = 121; *P++ = 2;                           /* ..._ZS_CLEAR_VALUES: stencil 0, depth 1.0; the last of them */
    *P++ = 0;
    P = FramePut32(P, 0x3F800000);
    *P++ = 0; *P++ = 0;
    *P++ = 126; *P++ = 4;                           /* TILE_LIST_INITIAL_BLOCK_SIZE: 64 bytes, chained */
    *P++ = 123; P = FramePut32(P, Frame->TileAlloc);/* MULTICORE_RENDERING_TILE_LIST_SET_BASE */
    *P++ = 122;                                     /* MULTICORE_RENDERING_SUPERTILE_CFG: a tile a supertile */
    *P++ = 0; *P++ = 0;
    *P++ = (unsigned char)TilesX;
    *P++ = (unsigned char)TilesY;
    *P++ = (unsigned char)TilesX;
    *P++ = (unsigned char)((TilesY << 4) | (TilesX >> 8));
    *P++ = (unsigned char)(TilesY >> 4);
    *P++ = 0;
    for (Pass = 0; Pass < 2; Pass += 1) {           /* the tile that is not one (GFXH-1742), twice */
        *P++ = 124; *P++ = 0; *P++ = 0; *P++ = 0;   /* TILE_COORDINATES 0, 0 */
        *P++ = 26;                                  /* END_OF_LOADS */
        P = FrameStore(P, 8, 0, 0, 0);              /* a store of nothing */
        if (Pass == 0) {
            *P++ = 25; *P++ = 3;                    /* CLEAR_TILE_BUFFERS */
        }

        *P++ = 27;                                  /* END_OF_TILE_MARKER */
    }

    *P++ = 19;                                      /* FLUSH_VCD_CACHE */
    *P++ = 20;                                      /* START_ADDRESS_OF_GENERIC_TILE_LIST */
    P = FramePut32(P, Frame->Lists + (unsigned int)(TileList - Lists));
    P = FramePut32(P, Frame->Lists + X);
    for (Y = 0; Y < TilesY; Y += 1) {
        for (X = 0; X < TilesX; X += 1) {
            *P++ = 23; *P++ = (unsigned char)X; *P++ = (unsigned char)Y;    /* SUPERTILE_COORDINATES */
        }
    }

    *P++ = 13;                                      /* END_OF_RENDERING */
    Frame->RclEnd = Frame->Lists + (unsigned int)(P - Lists);
}

#endif /* _V3DFRAME_ */
