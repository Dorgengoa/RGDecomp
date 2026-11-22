/* SPDX-License-Identifier: CC0-1.0 */
/* rg-nr-meshparse: the model-asset mesh parser (src/native/render/nr_mesh.c) on a synthetic model resource
 * (docs/NATIVE-RENDER.md "Mesh cache from the asset").  i686 only: the resource lives in this process's memory and its
 * addresses are the 32-bit "game addresses" the parser reads through nr_game_ptr.
 *
 *   rg-nr-meshparse [--control]
 *
 * The resource has two groups: a strip entry split into parts of the model's batch size (consecutive parts share two
 * vertices), 16-bit positions, 8-bit normals, 16-bit UVs above 32767 (uvwide), colours, two-bone skin records; and a
 * group whose entry shares the first entry's geometry.  Checked against an independent walk of the index lists:
 * vertices (both skin variants), triangles and their winding, parts, the kept inputs (nr_mesh_parts_inputs), the
 * save-state section's round trip; the geometric normals of parts without a normal array (nr_mesh_geometric_normals, a
 * hand-made mesh).  --control: one expected position is wrong (must FAIL). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nr_mesh.h"
#include "nr_const.h"

size_t nr_mesh_ss_size(void);
int nr_mesh_ss_save(void *buf, size_t cap);
int nr_mesh_ss_load(const void *buf, size_t len);

static int g_bad;
#define CHECK(c, ...) do { if (!(c)) { if (g_bad++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t A(const void *p) { return (uint32_t)(uintptr_t)p; }
static void put32(uint8_t *b, uint32_t off, uint32_t v) { memcpy(b + off, &v, 4); }

#define NV 10        /* vertices of the asset's arrays */
static int16_t g_pos[NV][3];
static int8_t g_nrm[NV][3];
static uint16_t g_uv[NV][2];
static uint8_t g_col[NV][4];
static struct { int32_t x, y, n; } g_skin[NV];
static uint16_t g_lpos[NV], g_lnrm[NV], g_luv[NV], g_lcol[NV];
static struct { uint8_t pad[4]; uint32_t list; } g_hold[4];
static uint8_t g_res[0x130];
static uint32_t g_ent[2][10], g_grp[2][5];

typedef struct ctx { uint32_t parts, rows; int bad; } ctx;
static void in_cb(void *user, const nr_mesh_inputs *in)
{
    ctx *c = (ctx *)user;
    uint32_t i, k, first = in->part->vfirst % 12u == 0 ? 0u : 4u;   /* parts start at vertex 0 and 4 of an entry */
    for (i = 0; i < in->part->n; i++) {
        uint32_t v = first + i;
        for (k = 0; k < 3; k++) if (!in->pos || in->pos[i][k] != g_pos[g_lpos[v]][k]) c->bad++;
        for (k = 0; k < 3; k++) if (!in->nrm || in->nrm[i][k] != g_nrm[g_lnrm[v]][k]) c->bad++;
        for (k = 0; k < 2; k++) if (!in->uv || in->uv[i][k] != (int32_t)g_uv[g_luv[v]][k]) c->bad++;
        for (k = 0; k < 4; k++) if (!in->col || in->col[i][k] != (int32_t)g_col[g_lcol[v]][k]) c->bad++;
        if (!in->bidx || in->bidx[i][0] != (int8_t)(g_skin[g_lpos[v]].x & 0xFF) || in->bidx[i][1] != (int8_t)((g_skin[g_lpos[v]].x >> 8) & 0xFF) ||
            in->bwgt[i][0] != (g_skin[g_lpos[v]].y & 0xFF) || in->bwgt[i][1] != ((g_skin[g_lpos[v]].y >> 8) & 0xFF))
            c->bad++;
        c->rows++;
    }
    c->parts++;
}

int main(int argc, char **argv)
{
    int control = argc > 1 && strcmp(argv[1], "--control") == 0;
    uint32_t i, k, e, place[2];
    const nr_mesh *m, *m0, *s;
    ctx c;
    for (i = 0; i < NV; i++) {
        g_pos[i][0] = (int16_t)(100 * i - 400); g_pos[i][1] = (int16_t)(7 * i); g_pos[i][2] = (int16_t)(-3000 + 11 * i);
        g_nrm[i][0] = (int8_t)(i * 9 - 40); g_nrm[i][1] = (int8_t)(127 - i); g_nrm[i][2] = (int8_t)(-128 + i);
        g_uv[i][0] = (uint16_t)(33000 + 100 * i); g_uv[i][1] = (uint16_t)(40000 - 50 * i);
        g_col[i][0] = (uint8_t)(i * 20); g_col[i][1] = 0x80; g_col[i][2] = (uint8_t)(255 - i); g_col[i][3] = 0x40;
        /* two bones: indices -4 - i and -6 (bytes), weights 200 / 55; the last vertex one bone */
        g_skin[i].x = (int32_t)((uint8_t)(-4 - (int)i) | (uint8_t)(-6) << 8);
        g_skin[i].y = i == NV - 1 ? 255 : (200 | 55 << 8);
        g_skin[i].n = i == NV - 1 ? 1 : 2;
        g_lpos[i] = (uint16_t)i;
        g_lnrm[i] = (uint16_t)(NV - 1 - i);
        g_luv[i] = (uint16_t)((i * 3) % NV);
        g_lcol[i] = (uint16_t)((i * 7) % NV);
    }
    g_hold[0].list = A(g_lpos); g_hold[1].list = A(g_lnrm); g_hold[2].list = A(g_luv); g_hold[3].list = A(g_lcol);
    /* resource: batch room 64, six words per vertex -> (64 - 4) / 6 = 10; strip: 10 / 2 x 2 - 4 = 6, overlap 2 */
    put32(g_res, 0x0C, 64); put32(g_res, 0x128, 1);
    put32(g_res, 0x64, 16); put32(g_res, 0x68, 8); put32(g_res, 0x6C, 16);
    put32(g_res, 0xB4, A(g_pos)); put32(g_res, 0xBC, A(g_nrm)); put32(g_res, 0xC4, A(g_uv)); put32(g_res, 0xCC, A(g_col));
    put32(g_res, 0xD0, A(g_skin));
    /* entry 0: strip of 10 (parts 6 + 6); entry 1: shares entry 0 */
    memset(g_ent, 0, sizeof g_ent);
    g_ent[0][1] = 4; g_ent[0][2] = NV;
    for (k = 0; k < 4; k++) g_ent[0][6 + k] = A(&g_hold[k]);
    g_ent[1][5] = A(g_ent[0]);
    g_grp[0][0] = A(g_grp[1]); g_grp[0][1] = A(g_ent[0]); g_grp[0][4] = 0x00100000u;
    g_grp[1][0] = 0; g_grp[1][1] = A(g_ent[1]); g_grp[1][4] = 0x00100400u;
    put32(g_res, 0xF0, A(g_grp[0]));
    place[0] = g_grp[0][4]; place[1] = g_grp[1][4];
    nr_mesh_built(A(g_res), A(g_grp[0]), place[0], 1);
    nr_mesh_built(A(g_res), A(g_grp[1]), place[1], 1);
    for (e = 0; e < 2; e++) {
        m = nr_mesh_get(place[e], 1);
        CHECK(!m->bad, "group %u refused: %s", e, m->why ? m->why : "?");
        if (m->bad) continue;
        CHECK(m->nbatch == 2 && m->nvtx == 12 && m->nidx == 24, "group %u: parts %u vertices %u indices %u", e, m->nbatch, m->nvtx, m->nidx);
        CHECK(m->uvwide && m->skinned && !m->missing && m->prim_mask == (1u << 4), "group %u flags", e);
        CHECK(m->part[0].n == 6 && m->part[1].n == 6 && m->part[1].vfirst == 6 && m->part[0].skin == NR_MS_TWO, "group %u parts", e);
        for (i = 0; i < m->nvtx && i < 12; i++) {
            uint32_t v = i < 6 ? i : i - 2, p = g_lpos[v];
            const nr_vtx *x = &m->vtx[i];
            int16_t px = control && i == 7 ? (int16_t)(g_pos[p][0] ^ 8) : g_pos[p][0];
            CHECK(x->px == px && x->py == g_pos[p][1] && x->pz == g_pos[p][2], "group %u vertex %u position", e, i);
            CHECK(x->nx == g_nrm[g_lnrm[v]][0] && x->ny == g_nrm[g_lnrm[v]][1] && x->nz == g_nrm[g_lnrm[v]][2], "group %u vertex %u normal", e, i);
            CHECK((uint16_t)x->u == (uint16_t)(g_uv[g_luv[v]][0] ^ 0x8000u) && (uint16_t)x->v == (uint16_t)(g_uv[g_luv[v]][1] ^ 0x8000u),
                  "group %u vertex %u uv", e, i);
            CHECK(!memcmp(&x->r, g_col[g_lcol[v]], 4), "group %u vertex %u colour", e, i);
            for (k = 0; k < 2; k++) {
                int8_t bi = (int8_t)((g_skin[p].x >> (8 * k)) & 0xFF);
                uint8_t w = (uint8_t)((g_skin[p].y >> (8 * k)) & 0xFF);
                uint32_t row = (900u + 2u * ((uint32_t)(int32_t)bi & 0xFFFFu)) & 1023u;
                CHECK(x->wgt[k] == w && (w == 0 || x->bone[k] == row - NR_BONE_ROW0), "group %u vertex %u bone %u", e, i, k);
            }
        }
        /* strip winding: odd triangles flipped */
        CHECK(m->idx[0] == 0 && m->idx[1] == 1 && m->idx[2] == 2 && m->idx[3] == 2 && m->idx[4] == 1 && m->idx[5] == 3, "group %u winding", e);
        memset(&c, 0, sizeof c);
        CHECK(nr_mesh_parts_inputs(m, in_cb, &c) == 0 && c.parts == 2 && c.rows == 12 && !c.bad, "group %u inputs (%d bad)", e, c.bad);
    }
    /* the other skin variant, from the kept inputs: the same vertices without bones */
    m = nr_mesh_get(place[0], 1);
    m0 = nr_mesh_get(place[0], 0);
    CHECK(!m0->bad && m0->nvtx == m->nvtx && !m0->skinned, "rigid variant");
    for (i = 0; !m0->bad && i < m0->nvtx; i++) {
        nr_vtx a = m->vtx[i];
        memset(a.bone, 0, 4);
        memset(a.wgt, 0, 4);
        CHECK(!memcmp(&a, &m0->vtx[i], sizeof a), "rigid variant vertex %u", i);
    }
    /* (emurt lnrm) geometric normals: a quad in the z = 5 plane (two triangles, area-weighted sum along +z), a vertex
     * no triangle uses (N = 0), and a second part that has its own normals (untouched) */
    {
        nr_vtx v[6];
        uint32_t ix[6] = { 0, 1, 2, 2, 1, 3 };
        nr_mesh_part pp[2];
        nr_mesh hm;
        memset(v, 0, sizeof v);
        memset(pp, 0, sizeof pp);
        memset(&hm, 0, sizeof hm);
        v[0].px = 0; v[0].py = 0; v[1].px = 100; v[1].py = 0; v[2].px = 0; v[2].py = 100; v[3].px = 100; v[3].py = 100;
        for (i = 0; i < 6; i++) v[i].pz = 5;
        v[4].nx = 33;   /* unused vertex of the part without normals: becomes 0 */
        v[5].nx = 11; v[5].ny = -22; v[5].nz = 44;
        pp[0].n = 5; pp[0].vfirst = 0; pp[0].arrays = NR_MA_POS;
        pp[1].n = 1; pp[1].vfirst = 5; pp[1].arrays = NR_MA_POS | NR_MA_NRM;
        hm.nvtx = 6; hm.vtx = v; hm.nidx = 6; hm.idx = ix; hm.nbatch = 2; hm.part = pp; hm.missing = NR_MISS_NRM;
        nr_mesh_geometric_normals(&hm);
        /* +z at 16 bits: 32767 = high byte 127, low byte 255 (in pw's high byte) */
        for (i = 0; i < 4; i++)
            CHECK(v[i].nx == 0 && v[i].ny == 0 && v[i].nz == 127 && v[i].nw == 0 && (uint16_t)v[i].pw == 0xFF00u,
                  "geometric normal of vertex %u: %d %d %d / %d %04X", i, v[i].nx, v[i].ny, v[i].nz, v[i].nw, (uint16_t)v[i].pw);
        CHECK(v[4].nx == 0 && v[4].ny == 0 && v[4].nz == 0 && v[4].nw == 0 && v[4].pw == 0, "unused vertex keeps N = 0");
        CHECK(v[5].nx == 11 && v[5].ny == -22 && v[5].nz == 44 && v[5].nw == 0 && v[5].pw == 0, "a part with normals is untouched");
        CHECK(!hm.nrm_baked, "a mesh with a part that has normals is not nrm_baked");
        v[1].px = 0; v[1].py = 0; v[1].pz = 100;   /* skewed: triangle 0 in the x = 0 plane, normal -x for vertex 0 only */
        v[0].nx = v[0].ny = v[0].nz = 0;
        ix[3] = ix[4] = ix[5] = 0;   /* (degenerate second triangle: no area) */
        nr_mesh_geometric_normals(&hm);
        /* -x at 16 bits: -32767 = high byte -128, low byte 1 */
        CHECK(v[0].nx == -128 && v[0].ny == 0 && v[0].nz == 0 && (uint8_t)v[0].nw == 1 && v[0].pw == 0,
              "skewed triangle normal %d %d %d / %d %04X", v[0].nx, v[0].ny, v[0].nz, v[0].nw, (uint16_t)v[0].pw);
        pp[1].arrays = NR_MA_POS;   /* every part without normals: the whole mesh is nrm_baked */
        nr_mesh_geometric_normals(&hm);
        CHECK(hm.nrm_baked, "a mesh without any normal array is nrm_baked");
    }
    /* a place no builder prepared: refused */
    s = nr_mesh_get(0x00200000u, 0);
    CHECK(s->bad, "an unprepared place parsed");
    /* the save-state section: saved meshes come back (here the session's own are kept) */
    {
        size_t n = nr_mesh_ss_size();
        uint8_t *b = (uint8_t *)malloc(n);
        uint32_t h[3];
        CHECK(b && nr_mesh_ss_save(b, n) == (int)n, "ss save");
        if (b) {
            memcpy(h, b, 12);
            CHECK(h[1] == 2 && h[2] == 3, "ss header version %u count %u", h[1], h[2]);
            CHECK(nr_mesh_ss_load(b, n) == 0, "ss load");
            free(b);
        }
    }
    printf("rg-nr-meshparse: %s (%d failed checks)%s\n", g_bad ? "FAIL" : "PASS", g_bad, control ? " [control]" : "");
    return g_bad ? 1 : 0;
}
