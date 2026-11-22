/* SPDX-License-Identifier: CC0-1.0 */
/* The model draws' constant rows and draw variants (docs/NATIVE-RENDER.md "The model program").
 *
 * nr_qw / NRQ_*: the row layout of a draw's constant block (struct nr_cblock, nr_const.h), the layout the
 * game's constant builders hand their values in (nr_api3d_rows).  NRV_*: the draw variant (which decode,
 * colour, UV and output steps a material uses).  The per-vertex math is nr_meshvs.c (CPU) and nr_mesh.hlsli
 * (GPU); shadow volumes nr_shvol.c; line strands nr_strand.c.
 * (emufinal finisher mesh r3) the VU1-memory batch decoder and its batch-header accessors are deleted.
 */
#ifndef RG_NR_VU1_H
#define RG_NR_VU1_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* one VU1 data-memory quadword as the VIF leaves it (UNPACK sign/zero
 * extends to 32-bit lanes) */
typedef union nr_qw {
    uint32_t u[4];
    int32_t i[4];
    float f[4];
} nr_qw;

/* VU1 constant-block slots the program reads (quadword addresses) */
enum {
    NRQ_GIFTAG0 = 0,
    NRQ_PROJ = 4,        /* (emurt) projection matrix columns (4..7; the view builder) */
    NRQ_CLIPPROJ = 8,    /* (emurt) clip projection columns (8..11; the view builder) */
    NRQ_LIGHTMTX = 30,   /* (emurt) light direction matrix columns (30..32; the light builder) */
    NRQ_VIEW = 24,       /* view matrix rows (24..27; camera packet) */
    NRQ_CAMPOS = 28,     /* .xyz camera position in world space (kind 0x43F100) */
    NRQ_LIGHTCOL = 33,   /* light colours 33..36 (lanes of 100..102), 37 ambient */     /* A+D GIF tag template of the batch header (PRIM, PRMODE) */
    NRQ_ZMAX = 1,        /* .y: largest Z (CA90 family) */
    NRQ_REGTAG = 19,     /* .yzw: GIF tag of the one-register packet (FOGCOL) */
    NRQ_COLCLAMP = 39,   /* colour clamp (min) */
    NRQ_FOG = 40,        /* fog = max(min(x + w * clip.w, y), z) */
    NRQ_REGDATA = 41,    /* A+D data of the one-register packet (FOGCOL) */
    NRQ_MATCOL = 42,     /* material colour (87.y bit 0x200 clear) */
    NRQ_MATCOL2 = 43,    /* material colour (87.y bit 0x200 set) */
    NRQ_OBJMTX = 60,     /* object matrix rows (60..63) */
    NRQ_NRMMTX = 64,     /* object rotation, rows normalised (64..66; VU program 0) */
    NRQ_SCREEN = 68,     /* object -> GS screen matrix rows (68..71; VU program 0) */
    NRQ_CLIP = 72,       /* object -> clip matrix rows (72..75; the clipper) */
    NRQ_BATCH = 76,      /* .x output offset, .z skinned */
    NRQ_POSSCALE = 77, NRQ_NRMSCALE = 78, NRQ_UVSCALE = 79,
    NRQ_FLAGS = 81,      /* .x bit 1: clipper on; .w alpha multiplier */
    NRQ_COLMUL = 82, NRQ_COLADD = 83,
    NRQ_TAGTPL = 86,     /* .yzw: vertex GIF tag template (STQ RGBAQ XYZF2) */
    NRQ_MAT = 87,        /* .x PRMODE, .y flags, .z Z scale */
    NRQ_UVOFS = 88,      /* .xy UV scroll */
    NRQ_LIGHTDIR = 100,  /* light directions in object space, one light per lane (100..102) */
    NRQ_GUARD = 109,     /* guard band scale / offset (109, 110) */
    NRQ_HAND = 111,      /* .z +-1: object matrix handedness (culling sign) */
    NRQ_BONES = 900,     /* bone matrices: rows at 900 + idx .. 903 + idx (idx even) */
    NRQ_CONST_N = 112
};

/* the program variant: which pieces are resident (VuMicrocodeTableInit
 * slot + D_00491280 tables), as features */
enum {
    NRV_SKIN = 1 << 0,      /* 0x4393B0 (else rigid 0x4392C0) */
    NRV_UVSCROLL = 1 << 1,  /* 0x43E980 */
    NRV_VCOL = 1 << 2,      /* 0x43AEC0 (else constant colour 0x43A620) */
    NRV_ZSCALE = 1 << 3,    /* output CA90 family: Z * 87.z, min qw1.y, bbox */
    NRV_GUARD = 1 << 4,     /* output marks guard-band vertices (ADC) for the clipper */
    NRV_CULL = 1 << 5,      /* output marks back faces (ADC) */
    NRV_ENVMAP = 1 << 6,    /* kind 0x43EA30: UV = view-space normal.xy * 0.5 + 0.5 */
    NRV_LIGHT = 1 << 7,     /* colour 0x43A700: ambient + 4 directional lights */
    NRV_SHADOW = 1 << 8,    /* another program: the shadow volumes, head 0x4425F0 (nr_shvol.h);
                               with NRV_SKIN: decode 0x43A020 */
    NRV_LINES = 1 << 9,     /* another program: the line strands, head 0x441660 (nr_strand.h) */
    NRV_REFLECT = 1 << 12,  /* kind 0x43F100 (the INSECT overlay's floors): reflection map, UV =
                               (R.xz + 1) / 2, R = V - 2 (V.N) N, V = the eye -> vertex direction in
                               world space (object matrix qw60-63, camera position qw28, normalised),
                               N = the normal through qw64-66 (not normalised); 1 << 11 is the
                               shader's NRV_IM */
    NRV_PROJ = 1 << 14,     /* (cut3d3) another program: projected texture (head 0x440970, kind 0x43F450, main piece
                               0x440C20; ShadowMapRender's casters and the map's shadow receivers, drawn by
                               ModelEmitShadowCasterPacketsMaybe_14e780 with the context's one material): UV =
                               (qw30-33 x object matrix qw60-63 x p).xy / .w, colour (128, 128, 128, 82.w x 81.w x
                               128), Z x 87.z min qw1.y, guard band and back-face rejection as the 0x43C2B0 output */
    NRV_UVWIDE = 1 << 13,   /* (cut3d3) not a program piece: the mesh's UVs are V2-16 unsigned above 32767
                               (nr_mesh.h uvwide): nr_vtx holds u - 32768, the vertex math adds 32768 back
                               before ITOF15 (nr_mesh.hlsli VS_nr, nr_meshvs_vertex); set on the record's variant */
    NRV_REFRACT = 1 << 10   /* the refraction material (VuMicrocodeTableInit row 6): head 0x436FB0,
                               kind 0x43ECD0 (UV = the vertex's screen position through the clip
                               matrix qw72-75, around the object origin, scaled by 82.z, offset by
                               (82.xy - 1) * 0.05), output 0x43E380 (STQ = (u, v, 1): linear in
                               screen space; RGB 128; Z scale and clamp as the CA90 family, no
                               bbox) */
};


#ifdef __cplusplus
}
#endif
#endif
