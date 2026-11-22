/* SPDX-License-Identifier: CC0-1.0 */
/* Native mesh cache: a model group's meshes parsed from the model asset (nr_mesh.h, docs/NATIVE-RENDER.md "Mesh
 * cache").
 *
 * The asset is the game's model resource as its mesh builder (ModelMeshBuildUnpackPktMaybe_15b2a0) reads it at model
 * load: per resource the vertex arrays (positions, normals, UVs, colours, each with its component format) and the
 * skin table {bone indices, weights, bone count}; per group a list of entries; per entry a primitive code, a vertex
 * count and four u16 index lists (position / skin, normal, UV, colour), or a reference to an entry prepared before
 * (shared geometry).  The builder splits an entry into parts of the model's batch size (ModelResCalcPrimCountMaybe_
 * 15c780: strips overlap by two vertices) and gathers each part's vertices through the index lists.  This file does
 * the same gather from the same records straight into nr_vtx; the group is parsed once when the builder prepares it
 * (nr_mesh_built, from nr_api3d_mesh_built) and cached by the group's game place.
 * (emurt finisher scene r1) replaces the decoder of the builder's command stream. */
#include "nr_mem.h"
#include "nr_mesh.h"
#include "nr_const.h" /* NR_BONE_ROW0 / NR_BONE_ROWS */
#include "nr_vu1.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static nr_mesh_stats g_st = { .bone_row_lo = 0xFFFFFFFFu };

/* (cut3d5) the archive member the game looked up last (any, and the last model: .mds / .chr), for the
 * refusal census line; game thread only */
static char g_src_last[48], g_src_model[48];
void nr_mesh_source_name(const char *name)
{
    size_t n;
    if (!name) return;
    n = strlen(name);
    snprintf(g_src_last, sizeof g_src_last, "%s", name);
    if (n >= 4 && name[n - 4] == '.' && ((name[n - 3] | 0x20) == 'm' || (name[n - 3] | 0x20) == 'c'))
        snprintf(g_src_model, sizeof g_src_model, "%s", name);
}
const nr_mesh_stats *nr_mesh_get_stats(void) { return &g_st; }
uint32_t nr_mesh_bytes(const nr_mesh *m)
{
    return (uint32_t)sizeof *m + m->nvtx * (uint32_t)sizeof(nr_vtx) + m->nidx * 4u + m->nbatch * (uint32_t)sizeof(nr_mesh_part);
}
/* (emurt lnrm) the defined look of a part without a normal array (docs/NATIVE-RENDER.md "Normals of meshes without a
 * normal array"): every vertex of such a part gets the mesh's own geometric normal -- the area-weighted sum of the
 * faces of the mesh's triangle list that use the vertex, in the asset's position units, normalised -- stored at
 * 16 bits per lane (32767 x the unit vector, rounded: the high byte in nx / ny / nz, the low bytes in nw and pw as
 * the vertex shader reads them, nr_mesh.hlsli).  The vertex is then drawn like any other: the model's normal scale,
 * skinning, lighting and environment map; when every part of the mesh is baked (nrm_baked) a lit / env-mapped record
 * also multiplies its normal scale by NR_BAKED_NRM_SCALE (nr_scene.c, the approved look's length).  A vertex no
 * triangle uses (line layouts, degenerate faces only) keeps N = 0.  Deterministic, from the mesh alone: done once
 * whenever a mesh enters the cache (parse, the other skin variant, a save-state load), so states written by older
 * builds load with the same look. */
void nr_mesh_geometric_normals(nr_mesh *m)
{
    uint32_t b, t, i, c, any = 0, own = 0;
    double (*acc)[3];
    m->nrm_baked = 0;
    if (m->bad || !m->nvtx || !(m->missing & NR_MISS_NRM)) return;
    for (b = 0; b < m->nbatch; b++) {
        if (!(m->part[b].arrays & NR_MA_NRM)) any = 1;
        else own = 1;
    }
    if (!any) return;
    acc = (double (*)[3])calloc(m->nvtx, sizeof *acc);
    if (!acc) return;
    for (t = 0; t + 2 < m->nidx; t += 3) {
        uint32_t i0 = m->idx[t], i1 = m->idx[t + 1], i2 = m->idx[t + 2];
        const nr_vtx *A, *B, *C;
        double e1[3], e2[3], f[3];
        if (i0 >= m->nvtx || i1 >= m->nvtx || i2 >= m->nvtx) continue;
        A = &m->vtx[i0]; B = &m->vtx[i1]; C = &m->vtx[i2];
        e1[0] = B->px - A->px; e1[1] = B->py - A->py; e1[2] = B->pz - A->pz;
        e2[0] = C->px - A->px; e2[1] = C->py - A->py; e2[2] = C->pz - A->pz;
        f[0] = e1[1] * e2[2] - e1[2] * e2[1];
        f[1] = e1[2] * e2[0] - e1[0] * e2[2];
        f[2] = e1[0] * e2[1] - e1[1] * e2[0];
        for (c = 0; c < 3; c++) { acc[i0][c] += f[c]; acc[i1][c] += f[c]; acc[i2][c] += f[c]; }
    }
    for (b = 0; b < m->nbatch; b++) {
        const nr_mesh_part *P = &m->part[b];
        if (P->arrays & NR_MA_NRM) continue;
        for (i = P->vfirst; i < P->vfirst + P->n && i < m->nvtx; i++) {
            double l = sqrt(acc[i][0] * acc[i][0] + acc[i][1] * acc[i][1] + acc[i][2] * acc[i][2]);
            nr_vtx *v = &m->vtx[i];
            int32_t q[3] = { 0, 0, 0 };
            if (l > 0)
                for (c = 0; c < 3; c++) q[c] = (int32_t)lrint(acc[i][c] / l * 32767.0);
            v->nx = (int8_t)(q[0] >> 8); v->ny = (int8_t)(q[1] >> 8); v->nz = (int8_t)(q[2] >> 8);
            v->nw = (int8_t)(uint8_t)(q[0] & 255);
            v->pw = (int16_t)(uint16_t)((q[1] & 255) | (q[2] & 255) << 8);
        }
    }
    free(acc);
    m->nrm_baked = !own;
    g_st.baked++;
}
/* every mesh that enters the cache (parse, the other skin variant, a save-state load) */
static void live_add(nr_mesh *m)
{
    g_st.live++;
    g_st.live_bytes += nr_mesh_bytes(m);
    nr_mesh_geometric_normals(m);
}
static void (*g_retire)(nr_mesh *);
void nr_mesh_set_retire(void (*fn)(nr_mesh *m)) { g_retire = fn; }
static void retire(nr_mesh *m)
{
    if (!m || !g_retire) return;
    g_st.retired++;
    g_retire(m);
}

/* ---- the model asset's records (game data; offsets of the fields the builder reads) ---------------------------- */
enum {
    RES_ROOM = 0x0C,      /* the model's batch room (ModelResCalcPrimCountMaybe_15c780) */
    RES_POS_FMT = 0x64, RES_NRM_FMT = 0x68, RES_UV_FMT = 0x6C,   /* component bits: 32 / 16 / 8 */
    RES_POS = 0xB4, RES_NRM = 0xBC, RES_UV = 0xC4, RES_COL = 0xCC,   /* vertex arrays */
    RES_SKIN = 0xD0,      /* skin table: {s32 bone indices (bytes), s32 weights (bytes), s32 bone count} per record */
    RES_GROUPS = 0xF0,    /* group list */
    RES_WIDE = 0x128      /* > 0: six words of room per vertex, else four */
};
enum { GRP_NEXT = 0x00, GRP_ENTRIES = 0x04, GRP_PLACE = 0x10 };
enum { ENT_NEXT = 0x00, ENT_PRIM = 0x04, ENT_COUNT = 0x08, ENT_SHARED = 0x14, ENT_LISTS = 0x18 };   /* 4 list holders */
enum { HOLDER_LIST = 0x04 };   /* a list holder's u16 index array */

static int rd(uint32_t a, uint32_t *v)
{
    const uint8_t *p = a ? nr_game_ptr(a, 4) : NULL;
    if (!p) return 0;
    memcpy(v, p, 4);
    return 1;
}
static uint32_t rdz(uint32_t a)
{
    uint32_t v = 0;
    return rd(a, &v) ? v : 0;
}

/* the builder's part size for a primitive code, and the vertices consecutive parts share */
static int32_t part_size(int32_t room, int32_t wide, int32_t prim, int32_t *overlap)
{
    int32_t v;
    *overlap = 0;
    if ((prim & 0xF0) == 0x10) {
        v = (room - 4) / 6;
        if (prim == 17) v = v / 2 * 2 - 2;
        else if (prim == 19) v = v / 4 * 4 - 4;
    } else {
        v = wide > 0 ? (room - 4) / 6 : (room - 4) / 4;
        if (prim == 4) { v = v / 2 * 2 - 4; *overlap = 2; }
        else if (prim == 3) v = (1 - v / 3) * -3;
    }
    return v;
}

static nr_mesh_fmt fmt_of(uint32_t bits) { return bits == 32 ? NR_MF_RAW32 : bits == 16 ? NR_MF_16 : bits == 8 ? NR_MF_8 : NR_MF_NONE; }

/* ---- prepared entries: entry -> its resource and its place in build order (shared geometry refers to them) ------- */
#define ENT_SLOTS 65536u
static struct { uint32_t ent, obj, seq; } g_ent[ENT_SLOTS];
static uint32_t g_ent_seq;
static uint32_t ent_hash(uint32_t e) { return ((e >> 2) * 2654435761u) >> 16; }
static void ent_note(uint32_t ent, uint32_t obj)
{
    uint32_t i, k;
    for (i = 0; i < ENT_SLOTS; i++) {
        k = (ent_hash(ent) + i) & (ENT_SLOTS - 1);
        if (!g_ent[k].ent || g_ent[k].ent == ent) {
            g_ent[k].ent = ent;
            g_ent[k].obj = obj;
            g_ent[k].seq = ++g_ent_seq;
            return;
        }
    }
}
static int ent_find(uint32_t ent, uint32_t *obj, uint32_t *seq)
{
    uint32_t i, k;
    for (i = 0; i < ENT_SLOTS; i++) {
        k = (ent_hash(ent) + i) & (ENT_SLOTS - 1);
        if (!g_ent[k].ent) return 0;
        if (g_ent[k].ent == ent) { *obj = g_ent[k].obj; *seq = g_ent[k].seq; return 1; }
    }
    return 0;
}
/* every entry of the resource, in the builder's order */
static void ent_note_res(uint32_t obj)
{
    uint32_t g = rdz(obj + RES_GROUPS), n = 0;
    for (; g && n < 4096; g = rdz(g + GRP_NEXT), n++) {
        uint32_t e = rdz(g + GRP_ENTRIES), k = 0;
        for (; e && k < 65536; e = rdz(e + ENT_NEXT), k++) ent_note(e, obj);
    }
}

/* ---- the parse ------------------------------------------------------------------------------------------------ */
typedef struct pctx {
    nr_mesh *m;
    int sk;
    uint32_t cap_vtx, cap_idx, cap_part, cap_skin, cap_nraw;
    const char *err;
    int uv_neg;               /* (cut3d3) some UV is negative (uvwide needs 0..65535) */
    nr_mesh_inputs_cb cb;     /* nr_mesh_parts_inputs */
    void *user;
    /* one part's inputs */
    int32_t pos[255][3], nrm[255][3], uv[255][2], col[255][4], bidx[255][4], bwgt[255][4];
    uint8_t sraw[255][8];     /* skin record bytes (4 bone index bytes, 4 weight bytes) */
} pctx;

static void fail(pctx *c, const char *why) { if (!c->err) c->err = why; }
static int fits16(int32_t v) { return v >= -32768 && v <= 32767; }
static int fits8s(int32_t v) { return v >= -128 && v <= 127; }
static int fits8u(int32_t v) { return v >= 0 && v <= 255; }

static void push_vtx(pctx *c, const nr_vtx *v)
{
    nr_mesh *m = c->m;
    if (m->nvtx == c->cap_vtx) {
        c->cap_vtx = c->cap_vtx ? c->cap_vtx * 2 : 256;
        m->vtx = (nr_vtx *)realloc(m->vtx, c->cap_vtx * sizeof(nr_vtx));
    }
    m->vtx[m->nvtx++] = *v;
}
static void push_tri(pctx *c, uint32_t a, uint32_t b, uint32_t d)
{
    nr_mesh *m = c->m;
    if (m->nidx + 3 > c->cap_idx) {
        c->cap_idx = c->cap_idx ? c->cap_idx * 2 : 768;
        m->idx = (uint32_t *)realloc(m->idx, c->cap_idx * sizeof(uint32_t));
    }
    m->idx[m->nidx++] = a; m->idx[m->nidx++] = b; m->idx[m->nidx++] = d;
}

/* n components of `bits` each, element i of array `base` through index list `list` (u16 per vertex) */
static int gather(int32_t (*out)[4], int stride, uint32_t base, uint32_t list, uint32_t n, uint32_t comps, nr_mesh_fmt f,
                  int is_signed)
{
    uint32_t esz = (f == NR_MF_RAW32 ? 4u : f == NR_MF_16 ? 2u : 1u) * comps, i, k;
    const uint8_t *L = nr_game_ptr(list, n * 2);
    if (!L) return 0;
    for (i = 0; i < n; i++) {
        uint16_t ix;
        const uint8_t *p;
        int32_t *o = (int32_t *)((uint8_t *)out + (size_t)i * (size_t)stride);
        memcpy(&ix, L + 2 * i, 2);
        p = nr_game_ptr(base + (uint32_t)ix * esz, esz);
        if (!p) return 0;
        for (k = 0; k < comps; k++) {
            if (f == NR_MF_RAW32) { uint32_t w; memcpy(&w, p + 4 * k, 4); o[k] = (int32_t)w; }
            else if (f == NR_MF_16) { uint16_t h; memcpy(&h, p + 2 * k, 2); o[k] = is_signed ? (int32_t)(int16_t)h : (int32_t)h; }
            else o[k] = is_signed ? (int32_t)(int8_t)p[k] : (int32_t)p[k];
        }
    }
    return 1;
}

/* one part: the asset's vertices for it -> nr_vtx + triangles (the program's rules: arrays a part does not supply are
 * left zero and recorded; values outside the vertex format refuse the mesh) */
static void part_add(pctx *c, nr_mesh_part *P, int has_skin_list, int32_t bones_max)
{
    nr_mesh *m = c->m;
    uint32_t n = P->n, i, k, base = m->nvtx, nb = 0;
    int have_nrm = (P->arrays & NR_MA_NRM) != 0, have_uv = (P->arrays & NR_MA_UV) != 0, have_col = (P->arrays & NR_MA_COL) != 0;
    if (c->err) return;
    if (P->prim != 3 && P->prim != 4 && P->prim != 5 && P->prim != 0x11 && P->prim != 0x13) {
        fail(c, "part primitive not a triangle list/strip/fan or line layout");
        return;
    }
    if (!(P->arrays & NR_MA_POS)) { fail(c, "part without positions"); return; }
    if (!have_nrm) m->missing |= NR_MISS_NRM;
    if (!have_uv) m->missing |= NR_MISS_UV;
    if (!have_col) m->missing |= NR_MISS_COL;
    if (c->sk) {
        /* the skinned math takes one, two or four bones per vertex by the part's largest bone count */
        if (!has_skin_list) { fail(c, "skinned draw of a part without skin records"); return; }
        nb = bones_max == 1 ? 1 : bones_max == 2 ? 2 : (bones_max == 3 || bones_max == 4) ? 4 : 0;
        if (!nb) { fail(c, "skin records with a bone count the skinned math has no path for"); return; }
        m->skinned = 1;
    }
    for (i = 0; i < n; i++) {
        nr_vtx v;
        static const int32_t z4[4];
        const int32_t *p = c->pos[i], *nq = have_nrm ? c->nrm[i] : z4, *uq = have_uv ? c->uv[i] : z4;
        const int32_t *cq = have_col ? c->col[i] : z4;
        memset(&v, 0, sizeof v);
        if (!fits16(p[0]) || !fits16(p[1]) || !fits16(p[2])) { fail(c, "position not 16-bit"); return; }
        v.px = (int16_t)p[0]; v.py = (int16_t)p[1]; v.pz = (int16_t)p[2];
        if (fits8s(nq[0]) && fits8s(nq[1]) && fits8s(nq[2])) {
            v.nx = (int8_t)nq[0]; v.ny = (int8_t)nq[1]; v.nz = (int8_t)nq[2];
        } else {
            m->missing |= NR_MISS_NRM;
        }
        /* (cut3d3) -32768..32767 as before; 32768..65535 (16-bit unsigned) makes the mesh uvwide: the low 16 bits are
         * kept here and uv_finish rebases every vertex once the whole mesh is known */
        if (uq[0] < -32768 || uq[0] > 65535 || uq[1] < -32768 || uq[1] > 65535) { fail(c, "UV not 16-bit"); return; }
        if (uq[0] < 0 || uq[1] < 0) c->uv_neg = 1;
        if (uq[0] > 32767 || uq[1] > 32767) m->uvwide = 1;
        v.u = (int16_t)(uint16_t)uq[0]; v.v = (int16_t)(uint16_t)uq[1];
        for (k = 0; k < 4; k++)
            if (!fits8u(cq[k])) { fail(c, "colour not 8-bit unsigned"); return; }
        v.r = (uint8_t)cq[0]; v.g = (uint8_t)cq[1]; v.b = (uint8_t)cq[2]; v.a = (uint8_t)cq[3];
        for (k = 0; k < nb; k++) {
            /* bone index b names the bone block row NRQ_BONES + 2 b (16-bit add, rows wrap at 1024) */
            uint32_t row = ((uint32_t)NRQ_BONES + 2u * ((uint32_t)c->bidx[i][k] & 0xFFFFu)) & 1023u;
            if (!fits8u(c->bwgt[i][k])) { fail(c, "skin weight not 8-bit"); return; }
            if (c->bwgt[i][k] == 0) continue;     /* a bone with weight 0 adds 0 (its index may be junk) */
            if (row < g_st.bone_row_lo) g_st.bone_row_lo = row;
            if (row > g_st.bone_row_hi) g_st.bone_row_hi = row;
            if (row < NR_BONE_ROW0 || row > NR_BONE_ROW0 + NR_BONE_ROWS - 4) {
                static char why[96];
                snprintf(why, sizeof why, "bone matrix outside rows %d..%d (row %u, index %u)", NR_BONE_ROW0,
                         NR_BONE_ROW0 + NR_BONE_ROWS - 1, row, (uint32_t)c->bidx[i][k] & 0xFFFFu);
                fail(c, why);
                return;
            }
            v.bone[k] = (uint8_t)(row - NR_BONE_ROW0);
            v.wgt[k] = (uint8_t)c->bwgt[i][k];
        }
        {
            float f[3] = { (float)v.px, (float)v.py, (float)v.pz };
            if (m->nvtx == 0) { for (k = 0; k < 3; k++) { m->bbox[k] = f[k]; m->bbox[3 + k] = f[k]; } }
            for (k = 0; k < 3; k++) {
                if (f[k] < m->bbox[k]) m->bbox[k] = f[k];
                if (f[k] > m->bbox[3 + k]) m->bbox[3 + k] = f[k];
            }
        }
        push_vtx(c, &v);
    }
    if (P->prim == 3) {
        for (i = 0; i + 2 < n; i += 3) push_tri(c, base + i, base + i + 1, base + i + 2);
    } else if (P->prim == 4) {
        /* strip: odd triangles flipped, so every triangle has the winding of the even ones (the culling rule, docs
         * "Native pipeline rules") */
        for (i = 0; i + 2 < n; i++) {
            if (i & 1) push_tri(c, base + i + 1, base + i, base + i + 2);
            else push_tri(c, base + i, base + i + 1, base + i + 2);
        }
    } else if (P->prim == 5) {
        for (i = 1; i + 1 < n; i++) push_tri(c, base, base + i, base + i + 1);
    }   /* line layouts: vertices only (nr_strand.c reads them per part) */
    m->last_prim = P->prim;
    m->prim_mask |= 1u << P->prim;
}

static nr_mesh_part *new_part(pctx *c)
{
    nr_mesh *m = c->m;
    if (m->nbatch == c->cap_part) {
        void *p;
        c->cap_part = c->cap_part ? c->cap_part * 2 : 16;
        p = realloc(m->part, c->cap_part * sizeof *m->part);
        if (!p) { fail(c, "out of memory"); return NULL; }
        m->part = (nr_mesh_part *)p;
    }
    memset(&m->part[m->nbatch], 0, sizeof *m->part);
    return &m->part[m->nbatch++];
}

/* vertex i's bone / weight lanes from its record bytes (sraw: 4 index bytes, 4 weight bytes) in the part's record kind */
static void skin_lanes(pctx *c, uint32_t i, nr_mesh_skin kind)
{
    uint32_t k;
    for (k = 0; k < 4; k++) {
        uint32_t kk = kind == NR_MS_ONE ? 0 : kind == NR_MS_TWO ? (k & 1) : k;
        c->bidx[i][k] = (int32_t)(int8_t)c->sraw[i][kk];
        c->bwgt[i][k] = (int32_t)c->sraw[i][4 + kk];
    }
}

/* the largest bone count of a part's skin records, and their bone / weight lanes in the record kind that count picks
 * (one: one byte each, broadcast; up to two: two bytes; more: four bytes; indices signed, weights unsigned) */
static int skin_gather(pctx *c, uint32_t tbl, uint32_t list, uint32_t n, int32_t *maxb, nr_mesh_skin *kind)
{
    const uint8_t *L = nr_game_ptr(list, n * 2);
    int32_t mx = 0;
    uint32_t i, k;
    if (!L) return 0;
    for (i = 0; i < n; i++) {
        uint16_t ix;
        int32_t cnt;
        const uint8_t *e;
        memcpy(&ix, L + 2 * i, 2);
        e = nr_game_ptr(tbl + (uint32_t)ix * 12u, 12);
        if (!e) return 0;
        memcpy(&cnt, e + 8, 4);
        if (mx < cnt) mx = cnt;
    }
    *kind = mx == 1 ? NR_MS_ONE : mx < 3 ? NR_MS_TWO : NR_MS_FOUR;
    for (i = 0; i < n; i++) {
        uint16_t ix;
        const uint8_t *e;
        memcpy(&ix, L + 2 * i, 2);
        e = nr_game_ptr(tbl + (uint32_t)ix * 12u, 12);
        for (k = 0; k < 8; k++) c->sraw[i][k] = e[k];
        skin_lanes(c, i, *kind);
    }
    *maxb = mx;
    return 1;
}

/* the inputs nr_vtx does not hold exactly, kept per vertex (the asset's arrays are temporary: the game frees them after
 * the builder ran): the skin record bytes (bone indices, weights) whatever variant is parsed, and normals of a 16 / 32-bit
 * normal array */
static void keep_raw(pctx *c, const nr_mesh_part *P)
{
    nr_mesh *m = c->m;
    uint32_t i, k, n = P->n, v0 = P->vfirst;
    if (c->err || m->nvtx != v0 + n) return;
    if (P->arrays & NR_MA_SKIN) {
        if (!m->skin_raw || c->cap_skin < m->nvtx) {
            uint32_t old = m->skin_raw ? c->cap_skin : 0, cap = m->nvtx * 2 + 64;
            void *p = realloc(m->skin_raw, (size_t)cap * 8);
            if (!p) { fail(c, "out of memory"); return; }
            m->skin_raw = (uint8_t(*)[8])p;
            memset(m->skin_raw + old, 0, (size_t)(cap - old) * 8);
            c->cap_skin = cap;
        }
        for (i = 0; i < n; i++)
            for (k = 0; k < 4; k++) {
                m->skin_raw[v0 + i][k] = c->sraw[i][k];
                m->skin_raw[v0 + i][4 + k] = c->sraw[i][4 + k];
            }
    }
    if ((P->arrays & NR_MA_NRM) && P->nrm_fmt != NR_MF_8) {
        if (!m->nrm_raw || c->cap_nraw < m->nvtx) {
            uint32_t old = m->nrm_raw ? c->cap_nraw : 0, cap = m->nvtx * 2 + 64;
            void *p = realloc(m->nrm_raw, (size_t)cap * sizeof *m->nrm_raw);
            if (!p) { fail(c, "out of memory"); return; }
            m->nrm_raw = (int32_t(*)[3])p;
            memset(m->nrm_raw + old, 0, (size_t)(cap - old) * sizeof *m->nrm_raw);
            c->cap_nraw = cap;
        }
        for (i = 0; i < n; i++)
            for (k = 0; k < 3; k++) m->nrm_raw[v0 + i][k] = c->nrm[i][k];
    }
}

/* a part's inputs again, from what the mesh keeps (nr_vtx + keep_raw) */
static void part_inputs(pctx *c, const nr_mesh *m, const nr_mesh_part *P)
{
    uint32_t i, k, n = P->n;
    for (i = 0; i < n; i++) {
        const nr_vtx *v = &m->vtx[P->vfirst + i];
        c->pos[i][0] = v->px; c->pos[i][1] = v->py; c->pos[i][2] = v->pz;
        if (P->arrays & NR_MA_NRM) {
            if (P->nrm_fmt == NR_MF_8) { c->nrm[i][0] = v->nx; c->nrm[i][1] = v->ny; c->nrm[i][2] = v->nz; }
            else for (k = 0; k < 3; k++) c->nrm[i][k] = m->nrm_raw[P->vfirst + i][k];
        }
        if (P->arrays & NR_MA_UV) {
            /* 8 / 16-bit arrays are unsigned; a 32-bit array's words were kept only when within 16 bits */
            int32_t u = m->uvwide ? (int32_t)(uint16_t)((uint16_t)v->u ^ 0x8000u) : P->uv_fmt == NR_MF_RAW32 ? (int32_t)v->u : (int32_t)(uint16_t)v->u;
            int32_t w = m->uvwide ? (int32_t)(uint16_t)((uint16_t)v->v ^ 0x8000u) : P->uv_fmt == NR_MF_RAW32 ? (int32_t)v->v : (int32_t)(uint16_t)v->v;
            c->uv[i][0] = u; c->uv[i][1] = w;
        }
        if (P->arrays & NR_MA_COL) { c->col[i][0] = v->r; c->col[i][1] = v->g; c->col[i][2] = v->b; c->col[i][3] = v->a; }
        if (P->arrays & NR_MA_SKIN) {
            for (k = 0; k < 8; k++) c->sraw[i][k] = m->skin_raw[P->vfirst + i][k];
            skin_lanes(c, i, (nr_mesh_skin)P->skin);
        }
    }
}
static void give_inputs(pctx *c, const nr_mesh_part *P)
{
    nr_mesh_inputs in;
    in.part = P;
    in.pos = (P->arrays & NR_MA_POS) ? (const int32_t(*)[3])c->pos : NULL;
    in.nrm = (P->arrays & NR_MA_NRM) ? (const int32_t(*)[3])c->nrm : NULL;
    in.uv = (P->arrays & NR_MA_UV) ? (const int32_t(*)[2])c->uv : NULL;
    in.col = (P->arrays & NR_MA_COL) ? (const int32_t(*)[4])c->col : NULL;
    in.bidx = (P->arrays & NR_MA_SKIN) ? (const int32_t(*)[4])c->bidx : NULL;
    in.bwgt = (P->arrays & NR_MA_SKIN) ? (const int32_t(*)[4])c->bwgt : NULL;
    c->cb(c->user, &in);
}

/* one entry's parts (the builder's split and gather) */
static void parse_entry(pctx *c, uint32_t obj, uint32_t e)
{
    uint32_t prim = rdz(e + ENT_PRIM), lists[4], k;
    int32_t count = (int32_t)rdz(e + ENT_COUNT), room = (int32_t)rdz(obj + RES_ROOM), wide = (int32_t)rdz(obj + RES_WIDE);
    int32_t overlap, r = part_size(room, wide, (int32_t)prim, &overlap), q, rem, j;
    uint32_t a_pos = rdz(obj + RES_POS), a_nrm = rdz(obj + RES_NRM), a_uv = rdz(obj + RES_UV), a_col = rdz(obj + RES_COL);
    uint32_t a_skin = rdz(obj + RES_SKIN);
    nr_mesh_fmt f_pos = fmt_of(rdz(obj + RES_POS_FMT)), f_nrm = fmt_of(rdz(obj + RES_NRM_FMT)), f_uv = fmt_of(rdz(obj + RES_UV_FMT));
    uint32_t w0, w1, w2, w3, w4;
    if (r <= 0) { fail(c, "entry part size not positive"); return; }
    q = count / r;
    rem = count % r;
    if (rem > 0) q++;
    for (k = 0; k < 4; k++) {
        uint32_t h = rdz(e + ENT_LISTS + 4 * k);
        lists[k] = h ? rdz(h + HOLDER_LIST) : 0;
    }
    w0 = lists[0]; w1 = lists[1]; w2 = lists[2]; w3 = lists[3]; w4 = w0;
    for (j = 0; j < q && !c->err; j++) {
        int32_t len = r, last = 0, bones_max = 0;
        nr_mesh_part *P;
        uint32_t hi;
        nr_mesh_skin kind = NR_MS_NONE;
        if (j == q - 1 && rem > 0) { last = 1; len = rem; }
        if (j > 0 && overlap > 0) len += overlap;
        if (len < 1 || len > 255) { fail(c, "part size outside 1..255"); return; }
        P = new_part(c);
        if (!P) return;
        P->prim = (uint16_t)prim;
        P->n = (uint16_t)len;
        P->vfirst = c->m->nvtx;
        P->pos_fmt = (uint8_t)f_pos;
        if (f_pos != NR_MF_NONE) {
            if (!gather((int32_t(*)[4])c->pos, sizeof c->pos[0], a_pos, w0, (uint32_t)len, 3, f_pos, 1)) { fail(c, "asset not readable"); return; }
            P->arrays |= NR_MA_POS;
        }
        w0 += (uint32_t)len * 2u;
        if (w1 && a_nrm) {
            P->nrm_fmt = (uint8_t)f_nrm;
            if (f_nrm != NR_MF_NONE) {
                if (!gather((int32_t(*)[4])c->nrm, sizeof c->nrm[0], a_nrm, w1, (uint32_t)len, 3, f_nrm, 1)) { fail(c, "asset not readable"); return; }
                P->arrays |= NR_MA_NRM;
            }
            w1 += (uint32_t)len * 2u;
        }
        if (w2 && a_uv) {
            P->uv_fmt = (uint8_t)f_uv;
            if (f_uv != NR_MF_NONE) {
                if (!gather((int32_t(*)[4])c->uv, sizeof c->uv[0], a_uv, w2, (uint32_t)len, 2, f_uv, 0)) { fail(c, "asset not readable"); return; }
                P->arrays |= NR_MA_UV;
            }
            w2 += (uint32_t)len * 2u;
        }
        if (w3 && a_col) {
            if (!gather(c->col, sizeof c->col[0], a_col, w3, (uint32_t)len, 4, NR_MF_8, 0)) { fail(c, "asset not readable"); return; }
            P->arrays |= NR_MA_COL;
            w3 += (uint32_t)len * 2u;
        }
        if (a_skin) {
            if (!skin_gather(c, a_skin, w4, (uint32_t)len, &bones_max, &kind)) { fail(c, "asset not readable"); return; }
            P->arrays |= NR_MA_SKIN;
            P->skin = (uint8_t)kind;
            P->bones_max = (int8_t)(bones_max > 127 ? 127 : bones_max);
            w4 += (uint32_t)len * 2u;
        }
        /* the program's input area holds 1024 rows: a part's arrays (n + 1 rows each, skin records two per vertex)
         * must fit */
        hi = (P->arrays & NR_MA_SKIN) ? 2u + 4u * ((uint32_t)len + 1u) + 2u * (uint32_t)len
             : (P->arrays & NR_MA_COL) ? 2u + 3u * ((uint32_t)len + 1u) + (uint32_t)len
             : (P->arrays & NR_MA_UV) ? 2u + 2u * ((uint32_t)len + 1u) + (uint32_t)len
             : (P->arrays & NR_MA_NRM) ? 2u + ((uint32_t)len + 1u) + (uint32_t)len : 2u + (uint32_t)len;
        if (hi > 1024) { fail(c, "part larger than the program's input area"); return; }
        if (c->cb) give_inputs(c, P);
        part_add(c, P, (P->arrays & NR_MA_SKIN) != 0, bones_max);
        keep_raw(c, P);
        if (!last && overlap > 0) {
            if (w0) w0 -= (uint32_t)overlap * 2u;
            if (w1) w1 -= (uint32_t)overlap * 2u;
            if (w2) w2 -= (uint32_t)overlap * 2u;
            if (w3) w3 -= (uint32_t)overlap * 2u;
            if (w4) w4 -= (uint32_t)overlap * 2u;
        }
    }
}

/* (cut3d3) end of a parse: a uvwide mesh's vertices hold the low 16 bits of 0..65535; stored as u - 32768 (nr_vtx's
 * int16), which the vertex math undoes (NRV_UVWIDE).  A mesh with both negative UVs and UVs above 32767 has no 16-bit
 * form: refused */
static void uv_finish(pctx *c)
{
    nr_mesh *m = c->m;
    uint32_t i;
    if (!m->uvwide || c->err) return;
    if (c->uv_neg) { m->uvwide = 0; fail(c, "UV range wider than 16 bits"); return; }
    for (i = 0; i < m->nvtx; i++) {
        m->vtx[i].u = (int16_t)((uint16_t)m->vtx[i].u ^ 0x8000u);
        m->vtx[i].v = (int16_t)((uint16_t)m->vtx[i].v ^ 0x8000u);
    }
    g_st.uvwide++;
}

static uint32_t g_next_id = 1;
#ifdef NR_MESH_DEVCMP
void nr_meshcmp(const nr_mesh *m, int sk);
void nr_meshcmp_stats(FILE *f);
static void devcmp_exit(void) { nr_meshcmp_stats(stderr); }
static void devcmp(const nr_mesh *m, int sk)
{
    static int once;
    if (!once) { once = 1; atexit(devcmp_exit); }
    nr_meshcmp(m, sk);
}
#endif

static nr_mesh *parse_group(uint32_t obj, uint32_t grp, uint32_t place, int sk)
{
    pctx *c = (pctx *)calloc(1, sizeof(pctx));
    nr_mesh *m = (nr_mesh *)calloc(1, sizeof(nr_mesh));
    uint32_t e, n = 0, seq_user = 0, o2, s2;
    m->id = g_next_id++;
    m->place = place;
    m->obj = obj;
    m->grp = grp;
    if (!c) { m->bad = 1; m->why = "out of memory"; return m; }
    c->m = m;
    c->sk = sk;
    if (!obj || !grp) fail(c, "group not prepared by the builder");
    for (e = grp ? rdz(grp + GRP_ENTRIES) : 0; e && !c->err && n < 65536; e = rdz(e + ENT_NEXT), n++) {
        uint32_t sh = rdz(e + ENT_SHARED), t = e, depth = 0, o = obj;
        if (!ent_find(e, &o2, &seq_user)) seq_user = 0xFFFFFFFFu;
        /* shared geometry: the entry prepared before that this one refers to (the builder copies its parts) */
        while (sh && depth < 8) {
            if (!ent_find(sh, &o2, &s2) || s2 >= seq_user) { fail(c, "shared entry not prepared before its user"); break; }
            t = sh;
            o = o2;
            seq_user = s2;
            sh = rdz(t + ENT_SHARED);
            depth++;
        }
        if (sh) fail(c, "shared entries nested too deep");
        if (!c->err) parse_entry(c, o, t);
    }
    if (!c->err) uv_finish(c);
    if (!c->err && !m->nvtx) fail(c, "no vertices");
    if (c->err) { m->bad = 1; m->why = c->err; }
    m->batch_overflow = m->nbatch > NR_MESH_MAXB;
    free(c);
    live_add(m);
    g_st.decodes++;
    if (m->bad) g_st.bad++;
    if (m->bad && getenv("RG_NR_DEBUG"))
        fprintf(stderr, "nr_mesh: group %08X (resource %08X) not drawn natively: %s\n", place, obj, m->why);
    /* (cut3d5) the refusal census: one line per refused parse with the model file (the last .mds / .chr member looked
     * up, nr_mesh_source_name) -- tools/native/cut3d_refused.py tabulates them */
    if (m->bad) {
        static int on = -1;
        if (on < 0) { const char *ev = getenv("RG_NR_REFUSED"); on = ev && atoi(ev) != 0; }
        if (on)
            fprintf(stderr, "nr_mesh refused: %s | model %s | last member %s | group %08X resource %08X skinned %d\n",
                    m->why, g_src_model[0] ? g_src_model : "?", g_src_last[0] ? g_src_last : "?", place, obj, sk);
    }
    return m;
}

nr_mesh *nr_mesh_parse(uint32_t obj, uint32_t grp, uint32_t place, int skinned_variant)
{
    return parse_group(obj, grp, place, skinned_variant);
}

int nr_mesh_parts_inputs(const nr_mesh *m, nr_mesh_inputs_cb cb, void *user)
{
    pctx *c;
    uint32_t b;
    if (!m || m->bad || !m->part) return -1;
    c = (pctx *)calloc(1, sizeof(pctx));
    if (!c) return -1;
    c->cb = cb;
    c->user = user;
    for (b = 0; b < m->nbatch; b++) {
        part_inputs(c, m, &m->part[b]);
        give_inputs(c, &m->part[b]);
    }
    free(c);
    return 0;
}

/* the other skin variant of a parsed mesh (a draw with the other vertex math), from what the mesh keeps */
static nr_mesh *variant_of(const nr_mesh *s, int sk)
{
    pctx *c = (pctx *)calloc(1, sizeof(pctx));
    nr_mesh *m = (nr_mesh *)calloc(1, sizeof(nr_mesh));
    uint32_t b;
    m->id = g_next_id++;
    m->place = s->place;
    m->obj = s->obj;
    m->grp = s->grp;
    if (!c) { m->bad = 1; m->why = "out of memory"; return m; }
    c->m = m;
    c->sk = sk;
    if (s->bad || !s->part) fail(c, s->why ? s->why : "refused");
    for (b = 0; b < s->nbatch && !c->err; b++) {
        const nr_mesh_part *S = &s->part[b];
        nr_mesh_part *P = new_part(c);
        if (!P) break;
        *P = *S;
        P->vfirst = m->nvtx;
        part_inputs(c, s, S);
        part_add(c, P, (P->arrays & NR_MA_SKIN) != 0, P->bones_max);
        keep_raw(c, P);
    }
    if (!c->err) uv_finish(c);
    if (!c->err && !m->nvtx) fail(c, "no vertices");
    if (c->err) { m->bad = 1; m->why = c->err; }
    m->batch_overflow = m->nbatch > NR_MESH_MAXB;
    free(c);
    live_add(m);
    g_st.decodes++;
    if (m->bad) g_st.bad++;
    return m;
}

void nr_mesh_free(nr_mesh *m)
{
    if (!m) return;
    g_st.live--;
    g_st.live_bytes -= nr_mesh_bytes(m);
    free(m->vtx);
    free(m->idx);
    free(m->part);
    free(m->skin_raw);
    free(m->nrm_raw);
    free(m);
}

/* ---- cache: open addressing on the group place ----------------------------------------------------------------- */
#define NR_MESH_SLOTS 16384
static struct { uint32_t place; int sk; nr_mesh *m; int built; } g_tab[NR_MESH_SLOTS];
/* the slot of (place, sk), or the free slot it would take (*found 0); -1: table full */
static int tab_slot(uint32_t place, int sk, int *found)
{
    uint32_t h = (place >> 4) * 2654435761u, i, k;
    *found = 0;
    for (i = 0; i < NR_MESH_SLOTS; i++) {
        k = (h + i) & (NR_MESH_SLOTS - 1);
        if (g_tab[k].m == NULL) return (int)k;
        if (g_tab[k].place == place && g_tab[k].sk == sk) { *found = 1; return (int)k; }
    }
    return -1;
}

void nr_mesh_built(uint32_t obj, uint32_t grp, uint32_t place, int skinned_hint)
{
    int sk, any = 0;
    if (!place) return;
    g_st.built++;
    if (grp == rdz(obj + RES_GROUPS)) ent_note_res(obj);   /* the builder prepares a resource's groups in order */
    /* every variant known at this place is stale now: parsed again (the old objects go to the retire hook) */
    for (sk = 0; sk < 2; sk++) {
        int found, k = tab_slot(place, sk, &found);
        if (k < 0 || !found) continue;
        retire(g_tab[k].m);
        g_tab[k].m = parse_group(obj, grp, place, sk);
#ifdef NR_MESH_DEVCMP
        devcmp(g_tab[k].m, sk);
#endif
        g_tab[k].built = 1;
        g_st.built_replaced++;
        g_st.built_decodes++;
        g_st.load_bytes += (uint64_t)g_tab[k].m->nvtx * sizeof(nr_vtx) + (uint64_t)g_tab[k].m->nidx * 4u;
        any = 1;
    }
    if (!any) {
        int found, k;
        sk = skinned_hint ? 1 : 0;
        k = tab_slot(place, sk, &found);
        if (k < 0) return;
        g_tab[k].place = place;
        g_tab[k].sk = sk;
        g_tab[k].built = 1;
        g_tab[k].m = parse_group(obj, grp, place, sk);
#ifdef NR_MESH_DEVCMP
        devcmp(g_tab[k].m, sk);
#endif
        g_st.built_decodes++;
        g_st.load_bytes += (uint64_t)g_tab[k].m->nvtx * sizeof(nr_vtx) + (uint64_t)g_tab[k].m->nidx * 4u;
    }
}

/* (cut12) save states (hook "nr_mesh", src/game/rg_game_ss.c): the meshes of the groups the builder prepared.  The
 * asset arrays they were parsed from are temporary game memory (freed after the builder ran), so a state carries the
 * parsed meshes themselves.  Format: magic, version 2, count, then per mesh: place, skin variant, resource, group, flags
 * (1 refused, 2 skinned, 4 uvwide, 8 skin bytes kept, 16 normals kept), missing, nvtx, nidx, parts, last primitive,
 * primitive mask, bbox[6], the parts, vertices, indices and kept inputs.  On load a mesh fills its (place, variant)
 * slot unless the running session prepared that slot itself.  (emurt finisher scene r1) version 1 (packet addresses)
 * is refused with a message: those states' models are drawn once the game prepares them again. */
#define NR_MESH_SS_MAGIC 0x534D524Eu   /* "NRMS" */
#define NR_MESH_SS_VERSION 2u
enum { SSF_BAD = 1, SSF_SKINNED = 2, SSF_UVWIDE = 4, SSF_SKINRAW = 8, SSF_NRMRAW = 16 };
static size_t ss_rec_size(const nr_mesh *m)
{
    size_t n = 11 * 4 + 6 * 4;
    if (m->bad) return n;
    n += (size_t)m->nbatch * sizeof(nr_mesh_part) + (size_t)m->nvtx * sizeof(nr_vtx) + (size_t)m->nidx * 4u;
    if (m->skin_raw) n += (size_t)m->nvtx * 8u;
    if (m->nrm_raw) n += (size_t)m->nvtx * 12u;
    return n;
}
size_t nr_mesh_ss_size(void)
{
    uint32_t k;
    size_t n = 12;
    for (k = 0; k < NR_MESH_SLOTS; k++) if (g_tab[k].m && g_tab[k].built) n += ss_rec_size(g_tab[k].m);
    return n;
}
static uint8_t *ss_put(uint8_t *p, const void *v, size_t n) { if (n) memcpy(p, v, n); return p + n; }
int nr_mesh_ss_save(void *buf, size_t cap)
{
    uint32_t k, n = 0, h[3];
    uint8_t *p = (uint8_t *)buf + 12;
    if (cap < nr_mesh_ss_size()) return -1;
    for (k = 0; k < NR_MESH_SLOTS; k++) {
        const nr_mesh *m = g_tab[k].m;
        uint32_t e[11];
        if (!m || !g_tab[k].built) continue;
        e[0] = g_tab[k].place; e[1] = (uint32_t)g_tab[k].sk; e[2] = m->obj; e[3] = m->grp;
        e[4] = (m->bad ? SSF_BAD : 0) | (m->skinned ? SSF_SKINNED : 0) | (m->uvwide ? SSF_UVWIDE : 0) |
               (m->skin_raw ? SSF_SKINRAW : 0) | (m->nrm_raw ? SSF_NRMRAW : 0);
        e[5] = (uint32_t)m->missing; e[6] = m->bad ? 0 : m->nvtx; e[7] = m->bad ? 0 : m->nidx; e[8] = m->bad ? 0 : m->nbatch;
        e[9] = m->last_prim; e[10] = m->prim_mask;
        p = ss_put(p, e, sizeof e);
        p = ss_put(p, m->bbox, sizeof m->bbox);
        if (!m->bad) {
            p = ss_put(p, m->part, (size_t)m->nbatch * sizeof(nr_mesh_part));
            p = ss_put(p, m->vtx, (size_t)m->nvtx * sizeof(nr_vtx));
            p = ss_put(p, m->idx, (size_t)m->nidx * 4u);
            if (m->skin_raw) p = ss_put(p, m->skin_raw, (size_t)m->nvtx * 8u);
            if (m->nrm_raw) p = ss_put(p, m->nrm_raw, (size_t)m->nvtx * 12u);
        }
        n++;
    }
    h[0] = NR_MESH_SS_MAGIC; h[1] = NR_MESH_SS_VERSION; h[2] = n;
    memcpy(buf, h, 12);
    return (int)(p - (uint8_t *)buf);
}
static void *ss_take(const uint8_t **p, const uint8_t *end, size_t n)
{
    void *v;
    if ((size_t)(end - *p) < n) return NULL;
    v = malloc(n ? n : 1);
    if (!v) return NULL;
    if (n) memcpy(v, *p, n);
    *p += n;
    return v;
}
int nr_mesh_ss_load(const void *buf, size_t len)
{
    uint32_t h[3], i, put = 0, kept = 0;
    const uint8_t *p = (const uint8_t *)buf + 12, *end = (const uint8_t *)buf + len;
    if (len < 12) return 0;
    memcpy(h, buf, 12);
    if (h[0] != NR_MESH_SS_MAGIC) return 0;
    if (h[1] != NR_MESH_SS_VERSION) {
        fprintf(stderr, "nr_mesh: save state mesh section version %u refused (this exe reads version %u): the state's models "
                        "are drawn once the game prepares them again\n", h[1], NR_MESH_SS_VERSION);
        return 0;
    }
    for (i = 0; i < h[2]; i++) {
        uint32_t e[11];
        nr_mesh *m;
        int found, k;
        if ((size_t)(end - p) < sizeof e + 24) break;
        memcpy(e, p, sizeof e);
        p += sizeof e;
        m = (nr_mesh *)calloc(1, sizeof *m);
        if (!m) break;
        memcpy(m->bbox, p, 24);
        p += 24;
        m->id = g_next_id++;
        m->place = e[0]; m->obj = e[2]; m->grp = e[3];
        m->bad = (e[4] & SSF_BAD) != 0; m->skinned = (e[4] & SSF_SKINNED) != 0; m->uvwide = (e[4] & SSF_UVWIDE) != 0;
        m->missing = (int)e[5]; m->nvtx = e[6]; m->nidx = e[7]; m->nbatch = e[8]; m->last_prim = e[9]; m->prim_mask = e[10];
        if (m->bad) m->why = "refused when the state was saved";
        else {
            m->part = (nr_mesh_part *)ss_take(&p, end, (size_t)m->nbatch * sizeof(nr_mesh_part));
            m->vtx = (nr_vtx *)ss_take(&p, end, (size_t)m->nvtx * sizeof(nr_vtx));
            m->idx = (uint32_t *)ss_take(&p, end, (size_t)m->nidx * 4u);
            if (e[4] & SSF_SKINRAW) m->skin_raw = (uint8_t(*)[8])ss_take(&p, end, (size_t)m->nvtx * 8u);
            if (e[4] & SSF_NRMRAW) m->nrm_raw = (int32_t(*)[3])ss_take(&p, end, (size_t)m->nvtx * 12u);
            if (!m->part || !m->vtx || !m->idx || ((e[4] & SSF_SKINRAW) && !m->skin_raw) || ((e[4] & SSF_NRMRAW) && !m->nrm_raw)) {
                free(m->part); free(m->vtx); free(m->idx); free(m->skin_raw); free(m->nrm_raw); free(m);
                fprintf(stderr, "nr_mesh: save state mesh section cut short (%u of %u meshes)\n", i, h[2]);
                break;
            }
        }
        m->batch_overflow = m->nbatch > NR_MESH_MAXB;
        live_add(m);
        k = tab_slot(m->place, (int)(e[1] & 1u), &found);
        if (k < 0 || (found && g_tab[k].built)) { nr_mesh_free(m); kept++; continue; }   /* the session's own */
        if (found) retire(g_tab[k].m);
        g_tab[k].place = m->place;
        g_tab[k].sk = (int)(e[1] & 1u);
        g_tab[k].built = 1;
        g_tab[k].m = m;
        put++;
    }
    fprintf(stderr, "nr_mesh (cut12): save state: %u prepared meshes restored (%u kept from this session)\n", put, kept);
    return 0;
}

const nr_mesh *nr_mesh_get(uint32_t place, int skinned_variant)
{
    int found, k, o;
    g_st.lookups++;
    k = tab_slot(place, skinned_variant, &found);
    if (k >= 0 && found) {
        if (g_tab[k].built) g_st.built_hits++;
        return g_tab[k].m;
    }
    if (k < 0) {
        static nr_mesh full = { .bad = 1, .why = "mesh table full" };
        return &full;
    }
    g_tab[k].place = place;
    g_tab[k].sk = skinned_variant;
    g_tab[k].built = 0;
    /* at draw time: the other skin variant of a prepared group (from the parsed one), else a place no builder prepared
     * (refused) */
    o = tab_slot(place, !skinned_variant, &found);
    if (o >= 0 && found && g_tab[o].built) {
        g_tab[k].built = 1;
        g_st.late_variant++;
        g_tab[k].m = variant_of(g_tab[o].m, skinned_variant);
    } else {
        g_st.late_unknown++;
        g_tab[k].m = parse_group(0, 0, place, skinned_variant);
    }
    return g_tab[k].m;
}
