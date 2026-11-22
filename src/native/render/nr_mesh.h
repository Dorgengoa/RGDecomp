/* SPDX-License-Identifier: CC0-1.0 */
/* Native mesh cache (docs/NATIVE-RENDER.md "Mesh cache"): a model group's meshes parsed once from the MODEL ASSET
 * (the game's model resource: vertex arrays, index lists, skin table) into a vertex array and a triangle-list index
 * array, at the moment the game's mesh builder (ModelMeshBuildUnpackPktMaybe_15b2a0) prepares the group at model load.
 * (emurt finisher scene r1) the asset is parsed directly; no command stream is decoded. */
#ifndef RG_NR_MESH_H
#define RG_NR_MESH_H

#include <stdint.h>

#include "nr_vu1.h"

#ifdef __cplusplus
extern "C" {
#endif

/* one vertex, the asset's quantised values (scales are applied by the vertex math, nr_meshvs.c / nr_mesh.hlsli);
 * 28 bytes, matches nr_draw.hlsl */
typedef struct nr_vtx {
    int16_t px, py, pz, pw;   /* position, 16-bit signed (pw 0) */
    int8_t nx, ny, nz, nw;    /* normal, 8-bit signed */
    int16_t u, v;             /* UV as stored (8-bit or 16-bit unsigned); minus 32768 in a mesh with uvwide */
    uint8_t r, g, b, a;       /* colour, 8-bit unsigned (0x80 = 1.0) */
    uint8_t bone[4];          /* skin: entry of the bone block (nr_const.h, NR_BONE_ROW0 + bone) */
    uint8_t wgt[4];           /* skin: weights (/255); unused bones 0 */
} nr_vtx;

enum { NR_MISS_NRM = 1, NR_MISS_UV = 2, NR_MISS_COL = 4 };

/* component format of one asset array (the model resource's format words: 32 / 16 / 8 bits per component) */
typedef enum nr_mesh_fmt { NR_MF_NONE = 0, NR_MF_RAW32, NR_MF_16, NR_MF_8 } nr_mesh_fmt;
/* how a part's skin records hold their bones (the largest bone count of its vertices): one bone, two, four */
typedef enum nr_mesh_skin { NR_MS_NONE = 0, NR_MS_ONE, NR_MS_TWO, NR_MS_FOUR } nr_mesh_skin;
/* arrays a part supplies */
enum { NR_MA_POS = 1, NR_MA_NRM = 2, NR_MA_UV = 4, NR_MA_COL = 8, NR_MA_SKIN = 16 };

/* one part of a group (a batch the game draws in one go: the builder splits an entry's index list by the model's
 * batch size, strips overlapping by two vertices) */
typedef struct nr_mesh_part {
    uint16_t prim;            /* the asset's primitive code: 3 list, 4 strip, 5 fan, 0x11 / 0x13 line layouts */
    uint16_t n;               /* vertices */
    uint32_t vfirst;          /* its first vertex in vtx[] */
    uint8_t arrays;           /* NR_MA_* */
    uint8_t pos_fmt, nrm_fmt, uv_fmt;   /* nr_mesh_fmt */
    uint8_t skin;             /* nr_mesh_skin */
    int8_t bones_max;         /* the largest bone count its skin records name (0 when none names one) */
} nr_mesh_part;

typedef struct nr_mesh {
    uint32_t id;              /* unique, never reused (GPU buffer key) */
    uint32_t place;           /* the group's game place (the key the game draws it by) */
    uint32_t obj, grp;        /* the model resource and the group it was parsed from (game addresses) */
    uint32_t nvtx, nidx;
    nr_vtx *vtx;
    uint32_t *idx;            /* triangle list, winding of the even strip triangles */
    uint32_t nbatch;          /* parts */
    nr_mesh_part *part;       /* nbatch parts */
#define NR_MESH_MAXB 128
    int batch_overflow;       /* more than NR_MESH_MAXB parts (the shadow / line draws take at most that many) */
    uint32_t last_prim;       /* the last part's primitive code */
    uint32_t prim_mask;       /* 1 << primitive code of every part */
    int skinned;              /* parsed with skin records */
    int missing;              /* NR_MISS_*: arrays some part does not supply (left zero) */
    int bad;                  /* not drawable natively (reason in why) */
    const char *why;
    float bbox[6];            /* raw position bounds (min xyz, max xyz) */
    int warmed;               /* (cut3d2) its GPU copy was pre-warmed (nr_scene.c; EE thread only) */
    int nrm_baked;            /* (emurt lnrm) no part has a normal array: every normal is geometric (nr_mesh_geometric_normals) */
    int uvwide;               /* (cut3d3) some UV is above 32767 (16-bit unsigned UVs, 0..65535: ch06_vedan's 2.0 = 32768
                                 x 2): every vertex holds u - 32768, v - 32768; the draw's variant gets NRV_UVWIDE */
    /* inputs nr_vtx does not hold exactly (the asset arrays are freed after the builder ran): per vertex the skin
     * record bytes (4 bone indices, 4 weights; any variant, when the asset has skin records) and the normals of a 16 /
     * 32-bit normal array; NULL when not needed */
    uint8_t (*skin_raw)[8];
    int32_t (*nrm_raw)[3];
} nr_mesh;

/* The mesh of the group drawn at game place `place` (cached).  skinned_variant: the skinned vertex math draws it
 * (skin records are parsed).  Never NULL; check ->bad.  Meshes are freed only through the retire hook. */
const nr_mesh *nr_mesh_get(uint32_t place, int skinned_variant);

/* the game's mesh builder has prepared group `grp` of model resource `obj` (game addresses) for drawing at game
 * place `place`: the group is parsed now (skinned_hint: the asset has a skin table); a mesh known at that place is
 * replaced */
void nr_mesh_built(uint32_t obj, uint32_t grp, uint32_t place, int skinned_hint);
/* the per-vertex inputs of every part again as the asset held them (the parser's own check, tools/native/render_meshparse.c), from what
 * the mesh keeps; cb per part in order; -1 for a refused mesh */
typedef struct nr_mesh_inputs {
    const nr_mesh_part *part;
    const int32_t (*pos)[3];  /* as the program receives them: 16 / 8-bit sign-extended, 32-bit raw */
    const int32_t (*nrm)[3];  /* NULL when the part has none */
    const int32_t (*uv)[2];   /* zero-extended; NULL when none */
    const int32_t (*col)[4];  /* NULL when none */
    const int32_t (*bidx)[4]; /* skin: bone indices (sign-extended), lanes as the record kind holds them; NULL: none */
    const int32_t (*bwgt)[4]; /* skin: weights (zero-extended) */
} nr_mesh_inputs;
typedef void (*nr_mesh_inputs_cb)(void *user, const nr_mesh_inputs *in);
int nr_mesh_parts_inputs(const nr_mesh *m, nr_mesh_inputs_cb cb, void *user);
/* (cut3d5) the archive member the game looked up (ArchiveFindEntryByName override): labels refused meshes */
void nr_mesh_source_name(const char *name);
/* (cut3d3) a mesh the cache replaced (a rebuild at its place) is handed to fn; fn owns it and frees it with
 * nr_mesh_free once nothing can reference it (nr_scene.c mesh_gc).  NULL (default): never freed */
void nr_mesh_set_retire(void (*fn)(nr_mesh *m));
void nr_mesh_free(nr_mesh *m);
/* (emurt lnrm) the defined look of parts without a normal array (docs/NATIVE-RENDER.md "Normals of meshes without a
 * normal array"): each of their vertices gets the mesh's area-weighted geometric normal (32767 x the unit vector at 16
 * bits: high byte nx / ny / nz, low bytes nw and pw; N = 0 where no triangle uses the vertex); parts with normals are
 * untouched; nrm_baked = no part has its own normals.  Done for every mesh the cache takes in; exported for
 * tools/native/render_meshparse.c */
void nr_mesh_geometric_normals(nr_mesh *m);
/* (emurt lnrm, USER 11-21 "the prototype look") the normal-scale factor of a lit / environment-mapped record whose
 * mesh is nrm_baked (nr_scene.c, at record time): the stored 16-bit unit vector (v / 2^23 x scale in the vertex shader)
 * becomes 0.5 x the unit vector x the model's normal scale, the length of the look the user approved (lane lnrm
 * prototype, out/emurt/lanes/lnrm/bt/geom).  One constant; nothing per draw. */
#define NR_BAKED_NRM_SCALE (0.5f * 8388608.0f / 32767.0f)
/* vertex + index + header bytes of a mesh (the accounting unit of live_bytes) */
uint32_t nr_mesh_bytes(const nr_mesh *m);

/* parse a group without the cache (tests, checks); free with nr_mesh_free */
nr_mesh *nr_mesh_parse(uint32_t obj, uint32_t grp, uint32_t place, int skinned_variant);

typedef struct nr_mesh_stats {
    uint64_t lookups, decodes, bad;
    /* (cut3d2) groups the builder prepared / parsed then / replaced an older mesh; lookups answered from a
     * prepared group; parses at draw time (other skin variant: late_variant; a place no builder prepared:
     * late_unknown, refused) */
    uint64_t built, built_decodes, built_replaced, built_hits, late_variant, late_unknown;
    uint64_t load_bytes;      /* vertex + index bytes parsed at load */
    uint64_t uvwide;          /* (cut3d3) parses of a mesh with UVs above 32767 */
    uint64_t live, live_bytes;   /* (cut3d3) meshes allocated now (cache, retired not yet freed) */
    uint64_t baked;           /* (emurt lnrm) meshes given geometric normals (nr_mesh_geometric_normals) */
    uint64_t retired;         /* (cut3d3) replaced meshes handed to the retire hook */
    uint32_t bone_row_lo, bone_row_hi;   /* (cut3d5) lowest / highest bone block row a skin record names (weight != 0) */
} nr_mesh_stats;
const nr_mesh_stats *nr_mesh_get_stats(void);

#ifdef __cplusplus
}
#endif
#endif
