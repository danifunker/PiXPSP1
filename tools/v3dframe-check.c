/*
 * v3dframe-check.c: run on the machine that builds. The control lists v3dinfo writes by hand
 * (ported/sdktools/v3dinfo/v3dframe.h) are made a second time with the packers Mesa generates
 * from v3d_packet.xml, and the two compared byte for byte.
 *
 *   gcc -I ported/sdktools/v3dinfo -I $MESA/src -I $MESA/include -I $MESA/src/broadcom \
 *       -I $GEN/src/broadcom -DHAVE_ENDIAN_H tools/v3dframe-check.c -o v3dframe-check && ./v3dframe-check
 *
 * ($MESA the tree of Mesa, $GEN where its generated v3d_packet_v42_pack.h lies.)
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

typedef struct { uint32_t offset; } check_address;
#define __gen_user_data void
#define __gen_address_type check_address
#define __gen_address_offset(a) ((a)->offset)
#define __gen_emit_reloc(d, a) ((void)0)
#define __gen_unpack_address(cl, s, e) ((check_address){ 0 })

#include "cle/v3d_packet_v42_pack.h"
#include "v3dframe.h"

#define EMIT(P, Name, Var) \
    for (struct V3D42_##Name Var = { V3D42_##Name##_header }, *Once = &Var; Once != NULL; \
         V3D42_##Name##_pack(NULL, P, &Var), P += V3D42_##Name##_length, Once = NULL)

int main(void)
{
    static uint8_t Hand[FRAME_LISTS_LENGTH], Mesa[FRAME_LISTS_LENGTH];
    FRAME Frame = { 0x00040000, 0x00080000, 0x00120000, 128, 128, 0xFF336699 };
    uint32_t TilesX = 2, TilesY = 2, BclEnd, RclEnd, TileStart, TileEnd;
    uint8_t *P;
    int i, x, y, Bad = 0;

    FrameBuild(Hand, &Frame);

    P = Mesa + FRAME_BCL_OFFSET;
    EMIT(P, NUMBER_OF_LAYERS, c) { c.number_of_layers = 1; }
    EMIT(P, TILE_BINNING_MODE_CFG, c) {
        c.width_in_pixels = Frame.Width; c.height_in_pixels = Frame.Height; c.number_of_render_targets = 1;
        c.maximum_bpp_of_all_render_targets = V3D_INTERNAL_BPP_32;
    }
    EMIT(P, FLUSH_VCD_CACHE, c) { }
    EMIT(P, OCCLUSION_QUERY_COUNTER, c) { }
    EMIT(P, START_TILE_BINNING, c) { }
    EMIT(P, FLUSH, c) { }
    BclEnd = Frame.Lists + (uint32_t)(P - Mesa);

    P = Mesa + FRAME_TILE_OFFSET;
    TileStart = Frame.Lists + (uint32_t)(P - Mesa);
    EMIT(P, TILE_COORDINATES_IMPLICIT, c) { }
    EMIT(P, END_OF_LOADS, c) { }
    EMIT(P, PRIM_LIST_FORMAT, c) { c.primitive_type = LIST_TRIANGLES; }
    EMIT(P, SET_INSTANCEID, c) { c.instance_id = 0; }
    EMIT(P, BRANCH_TO_IMPLICIT_TILE_LIST, c) { }
    EMIT(P, STORE_TILE_BUFFER_GENERAL, c) {
        c.buffer_to_store = RENDER_TARGET_0; c.address.offset = Frame.Target;
        c.output_image_format = V3D_OUTPUT_IMAGE_FORMAT_RGBA8; c.memory_format = 0 /* V3D_TILING_RASTER */;
        c.height_in_ub_or_stride = Frame.Width * 4; c.decimate_mode = V3D_DECIMATE_MODE_SAMPLE_0;
    }
    EMIT(P, CLEAR_TILE_BUFFERS, c) { c.clear_z_stencil_buffer = 1; c.clear_all_render_targets = 1; }
    EMIT(P, END_OF_TILE_MARKER, c) { }
    EMIT(P, RETURN_FROM_SUB_LIST, c) { }
    TileEnd = Frame.Lists + (uint32_t)(P - Mesa);

    P = Mesa + FRAME_RCL_OFFSET;
    EMIT(P, TILE_RENDERING_MODE_CFG_COMMON, c) {
        c.early_z_disable = 1; c.image_width_pixels = Frame.Width; c.image_height_pixels = Frame.Height;
        c.number_of_render_targets = 1; c.maximum_bpp_of_all_render_targets = V3D_INTERNAL_BPP_32;
        c.internal_depth_type = V3D_INTERNAL_TYPE_DEPTH_32F;
    }
    EMIT(P, TILE_RENDERING_MODE_CFG_CLEAR_COLORS_PART1, c) { c.clear_color_low_32_bits = Frame.Colour; }
    EMIT(P, TILE_RENDERING_MODE_CFG_COLOR, c) {
        c.render_target_0_internal_bpp = V3D_INTERNAL_BPP_32; c.render_target_0_internal_type = V3D_INTERNAL_TYPE_8;
        c.render_target_0_clamp = V3D_RENDER_TARGET_CLAMP_NONE;
    }
    EMIT(P, TILE_RENDERING_MODE_CFG_ZS_CLEAR_VALUES, c) { c.z_clear_value = 1.0f; c.stencil_clear_value = 0; }
    EMIT(P, TILE_LIST_INITIAL_BLOCK_SIZE, c) {
        c.use_auto_chained_tile_lists = 1; c.size_of_first_block_in_chained_tile_lists = TILE_ALLOCATION_BLOCK_SIZE_64B;
    }
    EMIT(P, MULTICORE_RENDERING_TILE_LIST_SET_BASE, c) { c.address.offset = Frame.TileAlloc; }
    EMIT(P, MULTICORE_RENDERING_SUPERTILE_CFG, c) {
        c.number_of_bin_tile_lists = 1; c.total_frame_width_in_tiles = TilesX; c.total_frame_height_in_tiles = TilesY;
        c.supertile_width_in_tiles = 1; c.supertile_height_in_tiles = 1;
        c.total_frame_width_in_supertiles = TilesX; c.total_frame_height_in_supertiles = TilesY;
    }
    for (i = 0; i < 2; i++) {
        EMIT(P, TILE_COORDINATES, c) { }
        EMIT(P, END_OF_LOADS, c) { }
        EMIT(P, STORE_TILE_BUFFER_GENERAL, c) { c.buffer_to_store = NONE; }
        if (i == 0) {
            EMIT(P, CLEAR_TILE_BUFFERS, c) { c.clear_z_stencil_buffer = 1; c.clear_all_render_targets = 1; }
        }
        EMIT(P, END_OF_TILE_MARKER, c) { }
    }
    EMIT(P, FLUSH_VCD_CACHE, c) { }
    EMIT(P, START_ADDRESS_OF_GENERIC_TILE_LIST, c) { c.start.offset = TileStart; c.end.offset = TileEnd; }
    for (y = 0; y < (int)TilesY; y++) {
        for (x = 0; x < (int)TilesX; x++) {
            EMIT(P, SUPERTILE_COORDINATES, c) { c.column_number_in_supertiles = x; c.row_number_in_supertiles = y; }
        }
    }
    EMIT(P, END_OF_RENDERING, c) { }
    RclEnd = Frame.Lists + (uint32_t)(P - Mesa);

    for (i = 0; i < FRAME_LISTS_LENGTH; i++) {
        if (Hand[i] != Mesa[i]) {
            if (Bad++ < 20) {
                printf("offset %03x: by hand %02x, Mesa %02x\n", i, Hand[i], Mesa[i]);
            }
        }
    }

    printf("binning list ends %08x / %08x, rendering list %08x / %08x; %d bytes differ\n", Frame.BclEnd, BclEnd,
           Frame.RclEnd, RclEnd, Bad);
    return Bad != 0 || Frame.BclEnd != BclEnd || Frame.RclEnd != RclEnd;
}
