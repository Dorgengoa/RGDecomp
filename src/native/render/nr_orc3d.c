/* SPDX-License-Identifier: CC0-1.0 */
/* The oracle twin's typed 3D draws (lane orc, 2026-11-21; docs/NATIVE-RENDER.md "Oracle twin adapter").
 *
 * A typed draw (nr_scene.c record: the mesh group's game place, the constant block, the bone rows, the material key) is
 * given to the VU1 model as the retail chain gave it (ModelEmitDrawPacketsMaybe_14ec20 and its siblings, before the API
 * cut): the constant rows the builders' packets unpacked (view 0-19, camera 24-28, lights 30-51), the object matrix
 * (60-63) and MSCAL 0 (the object program), the model info (VIF BASE / OFFSET, rows 76-79, 81, 42), the skin palette, the
 * microcode pieces of the material key that changed since the frame began (DrawCtxAddChangedCallTags: the D_00491280
 * entry's head / kind / tail, decode by LOD, colour, output), then D_0047DE60 (MSCAL 0x320) and a CALL of the mesh
 * group's own VIF packet in game memory (ModelMeshBuildUnpackPktMaybe_15b2a0 still builds it).  The material packet is
 * the nested list before the draw (walked by nr_oracle_gs.c).  VU1 runs the programs; XGKICK reaches the GS model.
 * Typed particles (EffQuadDrawNodes_1a7890) have no VU memory image any more: counted, not drawn.
 * Oracle twin only (RG_NATIVE_ONLY = 0). */
#if !(defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nr_vu1.h"
#include "nr_const.h"
#include "nr_oracle_gs.h"
#include "nr_orc_vu.h"
#include "nr_mem.h"   /* nr_game_ptr */

static const uint8_t *g_tab;          /* D_00491280 (VuMicrocodeTableInitMaybe_152830 fills it) */
void nr_orc_set_game(const void *tab) { g_tab = (const uint8_t *)tab; }

static struct {
    uint64_t draws, stale, parts, part_drawn, nomesh, nokey, nominfo, pieces, rows, bones, skin_out, skin_abs;
} g_d;

/* model info base / offset by key (nr_api3d_model_info: src[4] of the draw) */
#define MI_N 8192u
static struct { uint32_t key, base, off; } g_mi[MI_N];
void nr_orc_minfo(uint32_t key, uint32_t vbase, uint32_t voffset)
{
    uint32_t i = (key >> 4) * 2654435761u % MI_N;
    g_mi[i].key = key; g_mi[i].base = vbase; g_mi[i].off = voffset;
}
static int minfo(uint32_t key, uint32_t *b, uint32_t *o)
{
    uint32_t i = (key >> 4) * 2654435761u % MI_N;
    if (!key || g_mi[i].key != key) return 0;
    *b = g_mi[i].base; *o = g_mi[i].off;
    return 1;
}

/* skin palettes by key (nr_api3d_skin: src[5] of the draw): the UNPACK's address field (bit 15 = from TOPS) and bones */
static struct { uint32_t key, pal, nb; } g_sk[MI_N];
void nr_orc_skin(uint32_t key, uint32_t pal, int nbones)
{
    uint32_t i = (key >> 4) * 2654435761u % MI_N;
    g_sk[i].key = key; g_sk[i].pal = pal; g_sk[i].nb = nbones > 0 ? (uint32_t)nbones : 0u;
}
static int skin(uint32_t key, uint32_t *pal, uint32_t *nb)
{
    uint32_t i = (key >> 4) * 2654435761u % MI_N;
    if (!key || g_sk[i].key != key) return 0;
    *pal = g_sk[i].pal; *nb = g_sk[i].nb;
    return 1;
}

static uint32_t g_piece[6];
void nr_orc_log_frame(void);   /* nr_oracle_gs.c */
void nr_orc_frame_begin(void) { memset(g_piece, 0, sizeof g_piece); nr_orc_log_frame(); }

/* VIF words */
#define VW_MAX 8192
static uint32_t g_vw[VW_MAX];
static uint32_t g_vn;
static void vflush(void) { if (g_vn) nr_orc_vif(g_vw, g_vn); g_vn = 0; }
static void vput(uint32_t w) { if (g_vn == VW_MAX) vflush(); g_vw[g_vn++] = w; }
static void unpack(uint32_t row, uint32_t n, const nr_qw *q)
{
    while (n) {
        uint32_t k = n > 255u ? 255u : n, i, j;
        if (g_vn + 1 + 4 * k > VW_MAX) vflush();
        vput(0x6C000000u | (k << 16) | (row & 0x3FFu));   /* UNPACK V4-32 */
        for (i = 0; i < k; i++)
            for (j = 0; j < 4; j++) vput(q[i].u[j]);
        g_d.rows += k;
        row += k; q += k; n -= k;
    }
}

/* the particle batch packet, word for word as PrimBatchSetBuffer / Begin / AddVertex / Close / Terminate (0x1645b0 ..
 * 0x164530) wrote it into the draw list: CNT-tagged batches (header UNPACK at 0 + FLG, the particles' four arrays as
 * UNPACKs at TOPS, MSCNT), then RET + FLUSH.  xc = the batch object's +0xC (model info row 76 .y: the input area),
 * the batch kind 0x20, six qwords per particle (pos, scale, two corner rows, UV, colour).  Returns the packet's host
 * address (16-byte aligned), 0 if it does not fit. */
#define PB_QW (1u << 16)
static uint32_t g_pb[PB_QW * 4] __attribute__((aligned(16)));
static uint32_t prim_batch(const nr_qw *pin, uint32_t n, uint32_t xc)
{
    int32_t cap = ((int32_t)xc - 4) / 13 - 1, f8 = 0, n4, n6, n5, cnt = 0;
    uint32_t f4 = 0, tag = 0, w108 = 0, w10c = 0, x110 = 0, x114 = 0, x118 = 0, x11c = 0, i;
#define Q(k) (&g_pb[(size_t)(k) * 4u])
    if (cap <= 0) return 0;
    for (i = 0; i <= n; i++) {
        if (i == 0 || cnt >= f8 || i == n) {
            if (i > 0 && cnt > 0) {   /* close the batch: counts, MSCNT */
                if (f4 + 1 > PB_QW) return 0;
                g_pb[w108] = (uint32_t)cnt;
                g_pb[w10c] = (uint32_t)cnt | 0x8000u;
                memset(Q(f4), 0, 16);
                Q(f4)[0] = 0x17000000u;
                f4++;
            }
            if (i > 0) Q(tag)[0] = ((f4 - tag) - 1u) | 0x10000000u;   /* CNT */
            if (i == n) break;
            /* PrimBatchBegin(obj, 0x20, cap) */
            f8 = cap;
            n4 = (f8 + 1) * 2; n6 = n4 * 2; n5 = n6 + n4;
            if (f4 + 3 + 1 + 2 * f8 + 1 + 2 * f8 + 1 + f8 + 1 + f8 + 2 > PB_QW) return 0;
            tag = f4;
            Q(f4)[1] = 0; Q(f4)[2] = 0x01000101u; Q(f4)[3] = 0x6C028000u;
            Q(f4 + 1)[0] = 0x20u; w108 = (f4 + 1) * 4 + 1; w10c = (f4 + 1) * 4 + 2; Q(f4 + 1)[3] = (uint32_t)n4;
            Q(f4 + 2)[0] = (uint32_t)n6; Q(f4 + 2)[1] = (uint32_t)n5; Q(f4 + 2)[2] = 0; Q(f4 + 2)[3] = 0;
            f4 += 3;
            memset(Q(f4), 0, 16); Q(f4)[3] = ((uint32_t)f8 << 17) | 0x6C008002u; f4++;
            x110 = f4; f4 += 2u * (uint32_t)f8;
            memset(Q(f4), 0, 16); Q(f4)[3] = (((uint32_t)n4 + 2u) | 0x8000u) | ((uint32_t)f8 << 17) | 0x6C000000u; f4++;
            x114 = f4; f4 += 2u * (uint32_t)f8;
            memset(Q(f4), 0, 16); Q(f4)[3] = (((uint32_t)n6 + 2u) | 0x8000u) | ((uint32_t)f8 << 17) | 0x64000000u; f4++;
            x118 = f4; f4 += (uint32_t)f8;
            memset(Q(f4), 0, 16); Q(f4)[3] = ((uint32_t)f8 << 16) | (((uint32_t)n5 + 2u) | 0x8000u) | 0x6C000000u; f4++;
            x11c = f4; f4 += (uint32_t)f8;
            cnt = 0;
        }
        {   /* PrimBatchAddVertex */
            const nr_qw *p = pin + (size_t)i * 6u;
            memcpy(Q(x110++), &p[0], 16); memcpy(Q(x110++), &p[1], 16);
            memcpy(Q(x114++), &p[2], 16); memcpy(Q(x114++), &p[3], 16);
            memcpy(Q(x118++), &p[4], 16);
            memcpy(Q(x11c++), &p[5], 16);
            cnt++;
        }
    }
    /* PrimBatchTerminate: RET, FLUSH */
    memset(Q(f4), 0, 16);
    Q(f4)[0] = 0x60000000u; Q(f4)[2] = 0x11000000u;
#undef Q
    return (uint32_t)(uintptr_t)g_pb;
}

void nr_orc_draw3d(uint32_t id)
{
    nr_orc3d_rec r;
    uint32_t info[6], key, row, lod, k4, k5, b, o, k;
    const uint8_t *ent;
    static int on = -1;
    nr_orc_count3d();
    if (on < 0) { const char *e = getenv("RG_ORC3D"); on = !(e && e[0] == '0'); }
    if (!on) return;   /* ($RG_ORC3D=0: typed 3D draws not drawn) */
    if (nr_orc_rec3d(id, &r)) { g_d.stale++; return; }
    if (r.part) {
        /* typed particles: the particle program (VuMicrocodeTableInit row 5: VuProgSelResolveMaybe_14e370 with
         * the material's row, LOD 0, colour 0, output 2) and the batch packet PrimBatch* built from the particles */
        static int prow = -1;
        if (prow < 0) { const char *e = getenv("RG_ORC_PROW"); prow = e && *e ? atoi(e) : 5; }
        if (!r.pin || !r.pin_n) { g_d.parts++; return; }
        key = 0x80000000u | ((uint32_t)prow & 0xFFFu) << 12 | 2u;
        r.place = 0;
    } else {
        if (!r.place) { g_d.nomesh++; return; }
        key = r.src[7];
    }
    if (!g_tab || !(key & 0x80000000u)) { g_d.nokey++; return; }
    row = (key >> 12) & 0xFFFu; lod = (key >> 8) & 15u; k4 = (key >> 4) & 15u; k5 = key & 15u;
    ent = g_tab + (size_t)row * 16u;
    memcpy(info, ent, 12);
    {
        uint32_t p[3];
        memcpy(p, ent + 0x300, 12);
        const uint8_t *t0 = nr_game_ptr(p[0], 4u * (lod + 1u)), *t1 = nr_game_ptr(p[1], 4u * (k4 + 1u)),
                      *t2 = nr_game_ptr(p[2], 4u * (k5 + 1u));
        info[3] = t0 ? ((const uint32_t *)t0)[lod] : 0;
        info[4] = t1 ? ((const uint32_t *)t1)[k4] : 0;
        info[5] = t2 ? ((const uint32_t *)t2)[k5] : 0;
    }
    nr_orc_ad_flush();
    g_d.draws++;
    {
        char ln[200];
        uint32_t pb = 0, nb = 0, mb = 0, mo = 0;
        (void)skin(r.src[5], &pb, &nb);
        (void)minfo(r.src[4], &mb, &mo);
        snprintf(ln, sizeof ln, "D %u var %X place %08X key %08X base %X off %X pal %X nb %u bhi %u pieces %08X %08X %08X %08X %08X %08X\n",
                 id, (unsigned)r.variant, r.place, key, mb, mo, pb, nb, r.bones_hi, info[0], info[1], info[2], info[3], info[4], info[5]);
        nr_orc_log(ln);
    }
    vput(0x01000101u);                          /* STCYCL 1, 1 */
    unpack(0, 20, r.c);                         /* CameraWriteViewPacket_148740 */
    unpack(24, 5, r.c + 24);                    /* DrawPktBuildCameraMatrix_1486c0 */
    unpack(30, 22, r.c + 30);                   /* LightStateWritePacket_1484a0 */
    unpack(60, 4, r.c + 60);                    /* VifPktUploadMatrix_148440 */
    vput(0x14000000u);                          /* MSCAL 0: the object program */
    if (minfo(r.src[4], &b, &o)) {              /* ModelMeshWriteVuHeaderMaybe_15b1d0's packet */
        vput(0x03000000u | (b & 0x3FFu));        /* BASE */
        vput(0x02000000u | (o & 0x3FFu));        /* OFFSET */
    } else g_d.nominfo++;
    vput(0x01000101u);
    unpack(76, 4, r.c + 76);
    unpack(81, 1, r.c + 81);
    unpack(42, 1, r.c + 42);
    {   /* ModelBuildSkinMtxPacketMaybe_150390's packet: FLUSH, UNPACK V4-32 of the palette at its address (bit 15: TOPS) */
        uint32_t pal, nb, a0;
        if (skin(r.src[5], &pal, &nb) && nb) {
            a0 = pal & 0x3FFu;
            if (a0 >= NR_BONE_ROW0 && a0 + nb * 4u <= NR_BONE_ROW0 + NR_BONE_ROWS) {
                const nr_qw *q = r.bones + (a0 - NR_BONE_ROW0);
                uint32_t n = nb * 4u, i, j;
                vput(0x11000000u);                                           /* FLUSH */
                if (g_vn + 1 + 4 * n > VW_MAX) vflush();
                vput(0x6C000000u | ((n & 0xFFu) << 16) | (pal & 0xFFFFu));   /* UNPACK V4-32, as the game wrote it */
                for (i = 0; i < n; i++)
                    for (j = 0; j < 4; j++) vput(q[i].u[j]);
                g_d.bones += n;
            } else g_d.skin_out++;
        } else if (r.bones_hi) { unpack(NR_BONE_ROW0, r.bones_hi, r.bones); g_d.bones += r.bones_hi; g_d.skin_abs++; }
    }
    if (r.xrows) { unpack(82, 1, r.c + 82); unpack(88, 1, r.c + 88); }   /* EffModelDrawNodes_1a7b80's per-node rows */
    vflush();
    for (k = 0; k < 6; k++)                     /* DrawCtxAddChangedCallTags_13fd70 */
        if (info[k] && g_piece[k] != info[k]) {
            (void)nr_orc_chain(info[k]);
            g_piece[k] = info[k];
            g_d.pieces++;
        }
    vput(0x14000064u);                          /* D_0047DE60: MSCAL 0x320 */
    vput(0);
    vflush();
    {
        uint64_t s0[4], s1[4];
        int lg = nr_orc_logging();
        if (lg) { nr_orc_vustat(s0); nr_orc_kicklog(1); }
        if (r.part) {                           /* the particles' batch packet (EffQuadDrawNodes_1a7890's) */
            uint32_t a = prim_batch(r.pin, r.pin_n, r.c[76].u[1]);
            if (a) { (void)nr_orc_chain(a); g_d.part_drawn++; } else g_d.parts++;
        } else
            (void)nr_orc_chain(r.place);        /* the mesh group's packet */
        if (lg) nr_orc_kicklog(0);
        if (lg) {
            char ln[160];
            nr_orc_vustat(s1);
            snprintf(ln, sizeof ln, "K runs %llu kicks %llu bytes %llu pairs %llu\n", (unsigned long long)(s1[0] - s0[0]),
                     (unsigned long long)(s1[1] - s0[1]), (unsigned long long)(s1[2] - s0[2]), (unsigned long long)(s1[3] - s0[3]));
            nr_orc_log(ln);
        }
    }
}

void nr_orc3d_stats(FILE *f)
{
    fprintf(f, "oracle adapter 3D: draws %llu (stale %llu, particle batches %llu, particles not drawn %llu, no mesh %llu, no material key %llu, no model "
               "info %llu); microcode pieces sent %llu, constant rows %llu, bone rows %llu (palettes outside the block %llu, without a palette address %llu)\n",
            (unsigned long long)g_d.draws, (unsigned long long)g_d.stale, (unsigned long long)g_d.part_drawn, (unsigned long long)g_d.parts,
            (unsigned long long)g_d.nomesh, (unsigned long long)g_d.nokey, (unsigned long long)g_d.nominfo,
            (unsigned long long)g_d.pieces, (unsigned long long)g_d.rows, (unsigned long long)g_d.bones, (unsigned long long)g_d.skin_out, (unsigned long long)g_d.skin_abs);
}
#else
typedef int nr_orc3d_empty;
#endif
