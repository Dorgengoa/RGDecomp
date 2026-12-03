/* SPDX-License-Identifier: CC0-1.0 */
/* Direct3D 11 backend of the GPU GS renderer (gpu_internal.h GpuBackend).
 * Feature level 11_0: hardware or WARP.  Shaders are compiled at build time
 * by the Windows SDK fxc (src/gpu/CMakeLists.txt) into byte-array headers.
 * docs/GPU.md. */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
/* (moved from src/gpu/gpu_d3d11.cpp at checkpoint 10, docs/NATIVE-RENDER.md: rg_gpu compiles it
 * with RG_GPU_EXACT=1, the GS-exact batch path included; the native-only rg_native_render without
 * it; default rg_native_render builds compile nothing here) */
#if (defined(RG_GPU_EXACT) && RG_GPU_EXACT) || (defined(RG_NATIVE_ONLY) && RG_NATIVE_ONLY)
#if defined(RG_GPU_EXACT) && RG_GPU_EXACT
#define NR_EXACT 1
#else
#define NR_EXACT 0
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3d11_1.h>   /* (lane imclear) ID3D11DeviceContext1::ClearView */
#include <dxgi.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <deque>   /* (lane ovd) */
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "gpu_internal.h"
#include "nr_texrep.h"
#include "nr_texreg.h"   /* (gsm stage B2) tr_prof_* */

/* (gsm stage B) the GS local-memory image and its shaders: the GS-model renderer only (gpu_internal.h GPU_GS_IMAGE) */
#define NR_IMG GPU_GS_IMAGE
/* a reader's shader / view: the store's (a), or the image's (b) when the backend has one and the reader is not switched */
#if NR_IMG
#define IMGSEL(st, a, b) ((st) ? (a) : (b))
#else
#define IMGSEL(st, a, b) (a)
#endif

#if NR_EXACT
#include "VS_main.h"
#include "PS_main.h"
#include "PS_main_x.h"
#include "PS_main_rov.h"
#include "PS_main_x_rov.h"
#include "PS_main_z.h"
#include "PS_main_x_z.h"
#include "PS_main_rov_z.h"
#include "PS_main_x_rov_z.h"
#include "PS_main_xn.h"
#include "PS_main_xn_rov.h"
#include "PS_main_xn_z.h"
#include "PS_main_xn_rov_z.h"
#endif
#include "VS_quad.h"
#if NR_IMG
#include "PS_load_depth_rt.h"
#include "CS_l2l_read.h"
#include "CS_l2l_write.h"
#include "CS_xfer.h"
#include "PS_load_color.h"
#include "CS_load_phase.h"
#include "PS_load_depth.h"
#include "PS_display.h"
#include "CS_wb_color.h"
#include "CS_wb_depth.h"
#include "CS_merge.h"
#include "CS_clut.h"
#include "CS_decode.h"
#endif
#include "PS_copy_depth.h"
/* (gsm stage B) the store (gs_store.hlsli) */
#include "PS_store_load_color.h"
#include "PS_store_load_depth.h"
#include "PS_store_load_depth_rt.h"
#include "PS_store_display.h"
#include "CS_store_decode.h"
#include "CS_store_pal.h"
#include "CS_store_wb_color.h"
#include "CS_store_wb_depth.h"
#include "CS_store_copy.h"
#include "CS_store_compose.h"
#include "CS_store_read.h"
#include "CS_store_scatter.h"
#include "PS_resample.h"
#include "PS_fxaa.h"
#include "PS_sharpen.h"
#include "PS_final.h"
#include "VS_nr.h"
#include "GS_nr.h"
#include "VS_im.h"
#include "PS_nr.h"
#include "PS_nr_z.h"
#include "PS_nr_zd.h"
#include "PS_nr_zdp.h"
/* (lane imovd) */
#include "PS_nri_n.h"
#include "PS_nri_nzd.h"
#include "PS_nri_nd.h"
#include "PS_nri_ndzd.h"
#include "PS_nri_s.h"
#include "PS_nri_szd.h"
#include "PS_nri_sd.h"
#include "PS_nri_sdzd.h"
#include "PS_nri_g.h"
#include "PS_nri_gzd.h"
#include "PS_nri_gd.h"
#include "PS_nri_gdzd.h"
#include "PS_nri_t.h"
#include "PS_nri_tzd.h"
#include "PS_nri_td.h"
#include "PS_nri_tdzd.h"
#include "PS_nri_b.h"
#include "PS_nri_bzd.h"
#include "PS_nri_bd.h"
#include "PS_nri_bdzd.h"
/* (lane imclear) the lean immediate variants without a depth output (RG_NR_ZCULL bit 1 with RG_NR_IMLEAN) */
#include "PS_nri_nze.h"
#include "PS_nri_ndze.h"
#include "PS_nri_sze.h"
#include "PS_nri_sdze.h"
#include "PS_nri_gze.h"
#include "PS_nri_gdze.h"
#include "PS_nri_tze.h"
#include "PS_nri_tdze.h"
#include "PS_nri_bze.h"
#include "PS_nri_bdze.h"
#include "PS_imfill.h"     /* (lane imclear) */
#include "PS_imfill_d.h"
#include "PS_nr_d.h"
#include "PS_nr_dzd.h"
#include "PS_nr_ze.h"    /* (lane zcull) */
#include "PS_nr_dze.h"   /* (lane zcull) */
#include "PS_nr_zen.h"   /* (lane zcull, measurement) */
#include "PS_nr_c.h"
#include "PS_nr_cz.h"
#include "PS_nr_cu.h"
#include "PS_nr_czu.h"

#define REL(x) do { if (x) { (x)->Release(); (x) = NULL; } } while (0)

namespace {

struct Target {
    int used;
    int depth;
    int w, h;                       /* native */
    ID3D11Texture2D *tex;
    ID3D11RenderTargetView *rtv;
    ID3D11DepthStencilView *dsv;
    ID3D11ShaderResourceView *srv;
    ID3D11UnorderedAccessView *uav; /* colour, R32_UINT: the ordered-blend view;
                                       depth (zrov), R32_FLOAT: the ordered depth view */
    ID3D11Texture2D *snap;          /* colour snapshot for shader blending */
    ID3D11ShaderResourceView *snap_srv;
    /* depth (zrov layout): a D32_FLOAT twin for native draws that test depth in the output
     * merger (docs/NATIVE-RENDER.md "Throughput (2026-10-30)"); zst 0 twin stale, 1 both the
     * same, 2 the twin newer (copied back before anything else reads the target) */
    ID3D11Texture2D *ztex;
    ID3D11DepthStencilView *zdsv;
    ID3D11ShaderResourceView *zsrv;   /* (lane vkdirect) the twin as R32_FLOAT, for depth write-backs ($RG_NR_ZWB) */
    int zst;
};

static const uint32_t MAX_VERTS = 65536 + 64;

/* a decoded texture (GpuDraw.dec, docs/GPU.md "Performance"): RGBA8 texels
 * of one texture rect, R32_UINT, cached by the core's content key */
struct DecTex {
    uint32_t key[8];
    GpuRect rect;
    int valid;
    int tw, th;                     /* allocated size */
    uint64_t used;                  /* LRU clock */
    ID3D11Texture2D *tex;
    ID3D11ShaderResourceView *srv;
    ID3D11UnorderedAccessView *uav;
};
static const size_t MAX_DEC = 256;

/* a post-chain surface (docs/GPU.md "Graphics settings") */
struct PostTex {
    int w = 0, h = 0;
    DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN;
    ID3D11Texture2D *tex = NULL;
    ID3D11RenderTargetView *rtv = NULL;
    ID3D11ShaderResourceView *srv = NULL;
};

class D3D11Backend : public GpuBackend {
public:
    int scale = 1;
    ID3D11Device *dev = NULL;
    ID3D11DeviceContext *ctx = NULL;
    char devname[128] = "d3d11";
    ID3D11VertexShader *vs_main = NULL, *vs_quad = NULL;
    ID3D11PixelShader *ps_copy_depth = NULL;
#if NR_IMG
    ID3D11PixelShader *ps_main = NULL, *ps_load_color = NULL, *ps_load_depth = NULL, *ps_display = NULL;
    ID3D11ComputeShader *cs_load_phase = NULL;
    ID3D11ComputeShader *cs_wb_color = NULL, *cs_wb_depth = NULL, *cs_decode = NULL, *cs_merge = NULL;
    ID3D11ComputeShader *cs_clut = NULL;            /* GPU-side CLUT loads (CS_clut) */
#endif
    /* (gsm stage B) the store: its buffer (SRV t12, UAV u6), the put staging, the read-back chunk (u7) and its shaders */
    ID3D11Buffer *st_buf = NULL, *st_up = NULL, *st_out = NULL, *st_out_stage = NULL, *st_desc = NULL;
    ID3D11ShaderResourceView *st_srv = NULL, *st_up_srv = NULL, *st_desc_srv = NULL;
    uint32_t st_desc_cap = 0;
    std::vector<uint32_t> st_dv;
    ID3D11ComputeShader *cs_st_scatter = NULL;
    ID3D11UnorderedAccessView *st_uav = NULL, *st_out_uav = NULL;
    uint32_t st_cap = 0, st_up_cap = 0;
    uint32_t st_up_head = 0;          /* (perf lane) next free byte of the upload ring st_up (store_put) */
    int st_ring_ok = -1;              /* (perf lane) D3D11.1 MapNoOverwriteOnDynamicBufferSRV (store_put's ring) */
    uint64_t n_st_put_disc = 0;       /* (perf lane) puts that started the ring over (DISCARD) */
    enum { ST_OUT = 1u << 20 };
    ID3D11PixelShader *ps_st_load_color = NULL, *ps_st_load_depth = NULL, *ps_st_load_depth_rt = NULL, *ps_st_display = NULL;
    ID3D11ComputeShader *cs_st_decode = NULL, *cs_st_pal = NULL, *cs_st_wb_color = NULL, *cs_st_wb_depth = NULL, *cs_st_copy = NULL,
                        *cs_st_compose = NULL, *cs_st_read = NULL;
    uint64_t n_st_put = 0, n_st_put_bytes = 0, n_st_wb = 0, n_st_copy = 0, n_st_read = 0;
#if NR_IMG
    ID3D11ComputeShader *cs_l2l_read = NULL, *cs_l2l_write = NULL;   /* local->local copies (mem_copy) */
    ID3D11Buffer *l2l_buf = NULL;                   /* the copied pixels (RWBuffer<uint>, u2) */
    ID3D11ComputeShader *cs_xfer = NULL;            /* host->local transfers (mem_xfer_batch) */
    ID3D11Buffer *xdesc_buf = NULL;                 /* their descriptors (raw, t3) */
    ID3D11ShaderResourceView *xdesc_srv = NULL;
    ID3D11UnorderedAccessView *l2l_uav = NULL;
#endif
    ID3D11UnorderedAccessView *clut_uav = NULL;     /* cb_clut as RWBuffer<uint>, u1 */
    ID3D11Buffer *clut_stage = NULL;                /* clut_read */
#if NR_IMG
    ID3D11Buffer *merge_buf = NULL;            /* (data, mask) per mirror word */
    ID3D11ShaderResourceView *merge_srv = NULL;
#endif
    ID3D11Buffer *cb_dec = NULL;
    std::vector<DecTex> dec;
    uint64_t dec_clock = 0;
    ID3D11InputLayout *layout = NULL;
    ID3D11Buffer *vb = NULL, *cb_draw = NULL, *cb_clut = NULL, *cb_util = NULL;
    ID3D11ShaderResourceView *clut_srv = NULL;   /* cb_clut as Buffer<uint>, t5 */
#if NR_IMG
    ID3D11Buffer *mem = NULL, *mem_staging = NULL;
#endif
    ID3D11Buffer *tri_buf = NULL;            /* exact triangles (GpuTri), t4 */
    ID3D11ShaderResourceView *tri_srv = NULL;
    bool exact_ok = false;
    /* rasterizer-ordered views (D3D11.3): blended/DATE/merge batches read and
     * write the colour target in primitive order (docs/GPU.md "Performance") */
    bool rov_ok = false;
    ID3D11PixelShader *ps_rov = NULL;
    /* the float variants: batches without exact triangles/lines (sprites,
     * points) run the same code without the double-precision paths, whose
     * registers slow every pixel of the exact variant down */
    ID3D11PixelShader *ps_main_f = NULL, *ps_rov_f = NULL;
    /* depth in an ordered view (docs/PERF-3D.md): the same four with GS_ZROV */
    bool zrov_ok = false;
    ID3D11PixelShader *ps_main_z = NULL, *ps_rov_z = NULL, *ps_main_fz = NULL, *ps_rov_fz = NULL,
                      *ps_load_depth_rt = NULL;   /* (the image's; NR_IMG) */
    /* exact-triangle variants for untextured batches (GS_NOTEX, docs/PERF-3D.md):
     * [rov][zrov]; NULL: use the full shader */
    ID3D11PixelShader *ps_xn[2][2] = {};
#if NR_IMG
    ID3D11ShaderResourceView *mem_srv = NULL;
    ID3D11UnorderedAccessView *mem_uav = NULL;
    /* scratch local memory for reinterpretations (rt_reinterpret; created on first use) */
    ID3D11Buffer *scr = NULL;
    ID3D11ShaderResourceView *scr_srv = NULL;
    ID3D11UnorderedAccessView *scr_uav = NULL;
#endif
    ID3D11RasterizerState *rs = NULL;
    ID3D11BlendState *bs[16] = {};
    ID3D11DepthStencilState *ds[4][2] = {};
    ID3D11DepthStencilState *ds_load = NULL;
    ID3D11Texture2D *disp_tex = NULL, *disp_staging = NULL;
    ID3D11RenderTargetView *disp_rtv = NULL;
    ID3D11ShaderResourceView *disp_srv = NULL;
    int disp_w = 0, disp_h = 0;
    /* output post chain */
    ID3D11PixelShader *ps_resample = NULL, *ps_fxaa = NULL, *ps_sharpen = NULL, *ps_final = NULL;
    ID3D11Buffer *cb_post = NULL;
    ID3D11SamplerState *smp_lin = NULL;
    PostTex post[3];                 /* 0, 1: float16 ping-pong; 2: RGBA8 output */
    ID3D11Texture2D *post_staging = NULL;
    int post_sw = 0, post_sh = 0;
    /* pipelined read-back (gpu_config.readback_lag, docs/GPU.md
     * "Performance"): two staging copies; each read returns the frame the
     * previous read queued, whose copy has long completed, so the CPU does
     * not wait for the GPU to finish the current one */
    bool lag = false;
    /* GPU time per kind of work ($RG_GPU_PROFILE=1, docs/GPU.md
     * "Performance"): timestamp queries around every draw, decode,
     * write-back, load and display; summed per category, printed at exit */
    bool prof = false;
    ID3D11Query *pq_dis = NULL;
    bool pq_active = false;
    std::vector<ID3D11Query *> pq;
    size_t pq_next = 0;
    struct PEv { int cat; size_t q0, q1; double px; uint32_t dn; };
    /* (lane imovd) GPU ms of every profiled event per game frame (the mesh records' frame number, nr_scene.c: headless
     * runs make no display per field) (RG_GPU_PROFILE_LAST=N: the last N frames' sum and median at exit) */
    uint32_t pd_no = 0;
    std::vector<double> pd_ms, pd_im;   /* (all events; the native immediate draws) */
    std::vector<PEv> pev;
    double p_ms[64] = {}, p_px[64] = {};
    uint64_t p_n[64] = {};
    enum { PC_DECODE = 32, PC_WB, PC_LOAD, PC_DISPLAY, PC_SNAP, PC_NR, PC_NRIM, PC_N };   /* (lane imovd: PC_NRIM native immediate draws, apart from the meshes) */
    /* $RG_GPU_PROFILE=2 (docs/NATIVE-RENDER.md "Throughput"): no timestamp around each draw
     * (a timestamp per draw serializes the GPU and measured ~0.01 ms per draw whatever its
     * size); one at each display(), "frame" = GPU time from one display's start to the next
     * (includes idle when the GPU waits for work) */
    int prof_mode = 0;
    /* $RG_GPU_PROFILE=4 (prof_tag, docs/NATIVE-RENDER.md "Interpolation at 5x"): a timestamp at
     * each tag; the GPU time between two tags counts for the first one's category (idle included),
     * bytes = whole-target / rectangle copy and clear traffic queued in the segment */
    size_t tag_q = (size_t)-1;
    int tag_cat = 0;
    double tag_bytes = 0;
    enum { TAG_MAX = 4096 };   /* GPT_N .. TAG_MAX: detail keys (prof_get) */
    double t_ms[TAG_MAX] = {}, t_mb[TAG_MAX] = {};
    uint64_t t_n[TAG_MAX] = {};
    bool prof_get(int cat, double *ms, double *n) override
    {
        if (prof_mode != 4 || cat < 0 || cat >= TAG_MAX) return false;
        tag_collect();
        *ms = t_ms[cat];
        *n = (double)t_n[cat];
        return true;
    }
    struct TEv { int cat; size_t q0, q1; double b; };
    std::vector<TEv> tev;
    void prof_tag(int cat) override
    {
        if (prof_mode != 4 || cat == tag_cat || cat < 0 || cat >= TAG_MAX) return;
        size_t q = pts();
        if (q == (size_t)-1) return;
        if (tag_q != (size_t)-1) tev.push_back(TEv{ tag_cat, tag_q, q, tag_bytes });
        tag_q = q;
        tag_cat = cat;
        tag_bytes = 0;
        if (pq_next > 8192) {
            tag_collect();
            tag_q = pts();
        }
    }
    void tag_collect()
    {
        if (!pq_active) return;
        ctx->End(pq_dis);
        pq_active = false;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
        while (ctx->GetData(pq_dis, &dj, sizeof dj, 0) == S_FALSE) {}
        if (!dj.Disjoint && dj.Frequency)
            for (const TEv &e : tev) {
                UINT64 a = 0, b = 0;
                while (ctx->GetData(pq[e.q0], &a, sizeof a, 0) == S_FALSE) {}
                while (ctx->GetData(pq[e.q1], &b, sizeof b, 0) == S_FALSE) {}
                if (b >= a) {
                    t_ms[e.cat] += (double)(b - a) * 1000.0 / (double)dj.Frequency;
                    t_n[e.cat]++;
                    t_mb[e.cat] += e.b / 1048576.0;
                }
            }
        tev.clear();
        pq_next = 0;
        tag_q = (size_t)-1;
    }
    void tag_print()
    {
        static const char *nm[GPT_N] = { "game (outside passes)", "pass: save targets", "pass: pre-images put", "pass: target create/destroy",
                                          "pass: clears", "pass: loads put", "pass: target copies", "pass: reinterpretations",
                                          "pass: mesh draws", "pass: immediate draws", "pass: restore", "compose after a pass",
                                          "compose (no pass)" };
        tag_collect();
        double tot = 0;
        for (int c = 0; c < GPT_N; c++) tot += t_ms[c];
        fprintf(stderr, "gpu segments (RG_GPU_PROFILE=4: GPU ms between tags, idle included; MB = copy / clear traffic):\n");
        for (int c = 0; c < GPT_N; c++)
            if (t_n[c])
                fprintf(stderr, "  %-30s %8llu segs %10.1f ms %5.1f%% %10.1f MB\n", nm[c], (unsigned long long)t_n[c], t_ms[c],
                        tot > 0 ? 100.0 * t_ms[c] / tot : 0.0, t_mb[c]);
        fprintf(stderr, "  total %.1f ms\n", tot);
        for (int c = 0; c < GPT_N; c++)   /* (lane ipass, $RG_IPASS_GTAG) the real frames' commands */
            if (t_n[GPT_GTAG + c])
                fprintf(stderr, "  game: %-24s %8llu segs %10.1f ms %10.1f MB\n", nm[c], (unsigned long long)t_n[GPT_GTAG + c],
                        t_ms[GPT_GTAG + c], t_mb[GPT_GTAG + c]);
    }
    /* $RG_GPU_PROFILE=3: one timestamp pair around each run of consecutive native draws (no
     * other work between them): their GPU time without a timestamp per draw */
    size_t nrun_q0 = (size_t)-1;
    uint64_t nrun_draws = 0;
    struct FrQ { ID3D11Query *dj = NULL, *t0 = NULL, *t1 = NULL; bool open = false, pending = false; } frq[4];
    int fr_cur = 0;
    std::vector<float> fr_ms;
    uint64_t fr_disjoint = 0;
    void fr_take(FrQ &q)
    {
        if (!q.pending) return;
        q.pending = false;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
        UINT64 a = 0, b = 0;
        while (ctx->GetData(q.dj, &dj, sizeof dj, 0) == S_FALSE) {}
        while (ctx->GetData(q.t0, &a, sizeof a, 0) == S_FALSE) {}
        while (ctx->GetData(q.t1, &b, sizeof b, 0) == S_FALSE) {}
        if (dj.Disjoint || !dj.Frequency || b < a) { fr_disjoint++; return; }
        fr_ms.push_back((float)((double)(b - a) * 1000.0 / (double)dj.Frequency));
    }
    /* display boundary: close the open interval, open the next (results read 3 displays later) */
    void fr_mark()
    {
        FrQ &c = frq[fr_cur];
        if (c.open) { ctx->End(c.t1); ctx->End(c.dj); c.open = false; c.pending = true; }
        fr_cur = (fr_cur + 1) & 3;
        FrQ &n = frq[fr_cur];
        fr_take(n);
        if (!n.dj) {
            D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, qt = { D3D11_QUERY_TIMESTAMP, 0 };
            if (FAILED(dev->CreateQuery(&qd, &n.dj)) || FAILED(dev->CreateQuery(&qt, &n.t0)) ||
                FAILED(dev->CreateQuery(&qt, &n.t1)))
                return;
        }
        ctx->Begin(n.dj);
        ctx->End(n.t0);
        n.open = true;
    }
    void fr_print()
    {
        for (FrQ &q : frq) fr_take(q);
        if (fr_ms.empty()) return;
        std::vector<float> v = fr_ms;
        std::sort(v.begin(), v.end());
        double s = 0;
        for (float x : v) s += x;
        fprintf(stderr, "gpu frames (RG_GPU_PROFILE=2: GPU time from one display to the next, idle included): %zu intervals, "
                "mean %.3f ms, p50 %.3f, p90 %.3f, p99 %.3f, max %.3f (%llu disjoint)\n", v.size(), s / (double)v.size(),
                v[v.size() / 2], v[v.size() * 9 / 10], v[v.size() * 99 / 100], v.back(), (unsigned long long)fr_disjoint);
        for (FrQ &q : frq) { REL(q.dj); REL(q.t0); REL(q.t1); }
    }
    /* native draw kinds (printed at exit with RG_GPU_PROFILE): colour+depth ordered views,
     * colour ordered view, depth ordered view, output merger only */
    uint64_t n_nd_kind[4] = {}, n_nd_im = 0, n_nd_mesh = 0;
    size_t disp_q0 = (size_t)-1;   /* display(): compose + copy, ended in readback */
    void disp_end(double px)
    {
        if (disp_q0 != (size_t)-1) pev_add(PC_DISPLAY, disp_q0, px);
        disp_q0 = (size_t)-1;
    }
    size_t pts(bool frame = false)
    {
        if (prof_mode == 2 && !frame) return (size_t)-1;
        if (!pq_active) { ctx->Begin(pq_dis); pq_active = true; }
        if (pq_next == pq.size()) {
            D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP, 0 };
            ID3D11Query *q = NULL;
            if (FAILED(dev->CreateQuery(&qd, &q))) return (size_t)-1;
            pq.push_back(q);
        }
        ctx->End(pq[pq_next]);
        return pq_next++;
    }
    void pev_add(int cat, size_t q0, double px)
    {
        size_t q1 = pts();
        if (q0 != (size_t)-1 && q1 != (size_t)-1) pev.push_back(PEv{ cat, q0, q1, px, pd_no });
        if (pq_next > 8192) prof_collect();
    }
    void prof_collect()
    {
        if (!pq_active) return;
        ctx->End(pq_dis);
        pq_active = false;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
        while (ctx->GetData(pq_dis, &dj, sizeof dj, 0) == S_FALSE) {}
        if (!dj.Disjoint && dj.Frequency) {
            for (const PEv &e : pev) {
                UINT64 a = 0, b = 0;
                while (ctx->GetData(pq[e.q0], &a, sizeof a, 0) == S_FALSE) {}
                while (ctx->GetData(pq[e.q1], &b, sizeof b, 0) == S_FALSE) {}
                if (b >= a) {
                    p_ms[e.cat] += (double)(b - a) * 1000.0 / (double)dj.Frequency;
                    p_n[e.cat]++;
                    p_px[e.cat] += e.px;
                    if (pd_ms.size() <= e.dn) pd_ms.resize((size_t)e.dn + 1, 0.0);   /* (lane imovd) */
                    pd_ms[e.dn] += (double)(b - a) * 1000.0 / (double)dj.Frequency;
                    if (pd_im.size() <= e.dn) pd_im.resize((size_t)e.dn + 1, 0.0);
                    if (e.cat == PC_NRIM) pd_im[e.dn] += (double)(b - a) * 1000.0 / (double)dj.Frequency;
                }
            }
        }
        pev.clear();
        pq_next = 0;
    }
    void prof_print()
    {
        prof_collect();
        double tot = 0;
        for (int c = 0; c < PC_N; c++) tot += p_ms[c];
        fprintf(stderr, "gpu profile (GPU ms; draws by rov/direct/decoded/exact/textured):\n");
        for (int c = 0; c < PC_N; c++) {
            if (!p_n[c]) continue;
            char nm[64];
            if (c < 32)
                snprintf(nm, sizeof nm, "draw%s%s%s%s%s", c & 1 ? " rov" : "", c & 2 ? " direct" : "",
                         c & 4 ? " decoded" : "", c & 8 ? " exact" : "", c & 16 ? " tex" : " flat");
            else
                snprintf(nm, sizeof nm, "%s", c == PC_DECODE ? "decode" : c == PC_WB ? "write-back"
                         : c == PC_LOAD ? "load" : c == PC_DISPLAY ? "display+copy" : c == PC_NR ? (prof_mode == 3 ? "native draw runs (Mpx = draws / 1e6)" : "native model draws") : c == PC_NRIM ? "native immediate draws" : "snapshot");
            fprintf(stderr, "  %-36s %8llu calls %10.1f ms %5.1f%% %8.3f ms/call %10.1f Mpx\n", nm,
                    (unsigned long long)p_n[c], p_ms[c], tot > 0 ? 100.0 * p_ms[c] / tot : 0.0,
                    p_ms[c] / (double)p_n[c], p_px[c] / 1e6);
        }
        fprintf(stderr, "  total %.1f ms\n", tot);
        const char *ln = getenv("RG_GPU_PROFILE_LAST");   /* (lane imovd) */
        if (ln && atoi(ln) > 0 && pd_ms.size() > 1) {
            size_t e = pd_ms.size() - 1, n = std::min((size_t)atoi(ln), e);   /* (the last, partial display left out) */
            double sm = 0;
            for (size_t i = e - n; i < e; i++) sm += pd_ms[i];
            std::vector<double> v(pd_ms.begin() + (e - n), pd_ms.begin() + e);   /* (the median: a display another GPU user held up counts once) */
            std::sort(v.begin(), v.end());
            std::vector<double> vi;
            double si = 0;
            for (size_t i = e - n; i < e; i++) { const double x = i < pd_im.size() ? pd_im[i] : 0.0; vi.push_back(x); si += x; }
            std::sort(vi.begin(), vi.end());
            fprintf(stderr, "gpu profile last %zu game frames (%zu .. %zu): %.1f ms, %.4f ms/frame, median %.4f; immediate draws %.4f ms/frame, median %.4f\n",
                    n, e - n, e - 1, sm, n ? sm / (double)n : 0.0, v.empty() ? 0.0 : v[v.size() / 2], n ? si / (double)n : 0.0,
                    vi.empty() ? 0.0 : vi[vi.size() / 2]);
        }
    }
    void nd_print()
    {
        if (!n_nd_mesh && !n_nd_im) return;
        fprintf(stderr, "native draws (d3d11): %llu meshes, %llu immediate; colour+depth ROV %llu, colour ROV %llu, depth ROV %llu, "
                "output merger %llu (depth twin %llu; twin copies in %llu, out %llu; state cache: %llu vertex rebinds skipped; targets allocated %llu, from the pool %llu; colour-ROV draws right after one %llu, same texture and scissor %llu, same constants %llu, merged %llu; through plain views %llu; target RTV <-> colour view switches %llu)\n",
                (unsigned long long)n_nd_mesh, (unsigned long long)n_nd_im,
                (unsigned long long)n_nd_kind[0], (unsigned long long)n_nd_kind[1], (unsigned long long)n_nd_kind[2],
                (unsigned long long)n_nd_kind[3], (unsigned long long)n_nd_zdsv, (unsigned long long)n_z_in,
                (unsigned long long)n_z_out, (unsigned long long)n_nb_skips, (unsigned long long)n_rt_alloc,
                (unsigned long long)n_rt_pool_hits, (unsigned long long)n_crov_follow, (unsigned long long)n_crov_same, (unsigned long long)n_crov_cbsame, (unsigned long long)n_crov_merged, (unsigned long long)n_cplain, (unsigned long long)n_om_uav_switch);
        if (n_direct)
            fprintf(stderr, "native draws (d3d11) direct pipeline: %llu immediate draws (second draws: alpha-fail / As > 0x80 %llu, drawn twice for factor Ad %llu, third draws for As > 0x80 %llu)\n",
                    (unsigned long long)n_direct, (unsigned long long)n_direct_pass2, (unsigned long long)n_direct_twice, (unsigned long long)n_direct_pass3);
        zc_print();   /* (lane zcull) */
        if (n_z_twin) fprintf(stderr, "native draws (d3d11): depth clones / restores twin to twin %llu (RG_NR_ZCLONE)\n", (unsigned long long)n_z_twin);
        if (n_z_wb) fprintf(stderr, "native draws (d3d11): depth write-backs read from the twin %llu (RG_NR_ZWB)\n", (unsigned long long)n_z_wb);
        if (z_out_site[0].line) {   /* (lane vkdirect, measurement) */
            fprintf(stderr, "native draws (d3d11): twin -> R32 copies by caller (nr_d3d11.cpp line: count):");
            for (auto &q : z_out_site) if (q.line) fprintf(stderr, " %d: %llu", q.line, (unsigned long long)q.n);
            fprintf(stderr, "\n");
        }
#if NR_IMG
        if (n_reint_cs) fprintf(stderr, "native device: reinterpretation phases by compute %llu\n", (unsigned long long)n_reint_cs);
#endif
        if (n_share[0] || n_share[1] || n_tex_mipgen)   /* (gfxquick) */
            fprintf(stderr, "native draws (d3d11 present): shared frames copied %llu, drawn in place %llu (RG_PRESENT_NOCOPY); "
                    "decoded-texture mip chains generated %llu (RG_NR_TEXMIPS)\n",
                    (unsigned long long)n_share[0], (unsigned long long)n_share[1], (unsigned long long)n_tex_mipgen);
        if (n_nd_clip) fprintf(stderr, "native draws (d3d11): meshes through the VU clipper (GS_nr) %llu\n", (unsigned long long)n_nd_clip);
        if (imlean_on > 0)   /* (lane imovd) */
            fprintf(stderr, "native draws (d3d11): immediate draws through the lean shaders (RG_NR_IMLEAN): notex %llu, sample %llu, gslin %llu, nattap/subph %llu, box %llu\n",
                    (unsigned long long)n_imlean[0], (unsigned long long)n_imlean[1], (unsigned long long)n_imlean[2],
                    (unsigned long long)n_imlean[3], (unsigned long long)n_imlean[4]);
    }
    struct LagSlot { ID3D11Texture2D *st = NULL; int w = 0, h = 0; bool pending = false; } lagq[2];
    int lag_cur = 0;
    std::vector<Target> targets;
    D3D11_SHADER_RESOURCE_VIEW_DESC srv_unorm = {};

    D3D11Backend()
    {
        srv_unorm.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srv_unorm.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv_unorm.Texture2D.MipLevels = 1;
    }

    bool destroying = false;
    ~D3D11Backend() override
    {
        ovd_finish();   /* (lane ovd) */
        if (tr_prof_on)
            fprintf(stderr, "gsm prof: d3d11 store puts %llu descriptors, %llu bytes, upload ring %u bytes, %llu ring starts (DISCARD)\n",
                    (unsigned long long)n_st_put, (unsigned long long)n_st_put_bytes, st_up_cap, (unsigned long long)n_st_put_disc);
        destroying = true;
        for (size_t i = 0; i < targets.size(); i++) rt_destroy((int)i);
        rt_pool_free();
        REL(vs_main); REL(vs_quad); REL(ps_rov); REL(ps_main_f); REL(ps_rov_f); REL(ps_main_z); REL(ps_rov_z); REL(ps_main_fz); REL(ps_rov_fz); REL(ps_load_depth_rt); for (int i = 0; i < 4; i++) REL(ps_xn[i >> 1][i & 1]);
        REL(ps_copy_depth); REL(clut_uav); REL(clut_stage); REL(cb_dec);
#if NR_IMG
        REL(ps_main); REL(ps_load_color); REL(ps_load_depth); REL(cs_load_phase);
        REL(ps_display); REL(cs_wb_color); REL(cs_wb_depth); REL(cs_merge); REL(merge_srv); REL(merge_buf);
        REL(cs_clut); REL(cs_l2l_read); REL(cs_l2l_write); REL(l2l_uav); REL(l2l_buf); REL(cs_xfer); REL(xdesc_srv); REL(xdesc_buf);
        REL(cs_decode);
        REL(mem_srv); REL(mem_uav); REL(mem); REL(mem_staging); REL(scr_srv); REL(scr_uav); REL(scr);
#endif
        REL(st_srv); REL(st_uav); REL(st_buf); REL(st_up); REL(st_out_uav); REL(st_out); REL(st_out_stage);   /* (gsm stage B) */
        REL(st_up_srv); REL(st_desc_srv); REL(st_desc); REL(cs_st_scatter);
        REL(ps_st_load_color); REL(ps_st_load_depth); REL(ps_st_load_depth_rt); REL(ps_st_display); REL(cs_st_decode); REL(cs_st_pal);
        REL(cs_st_wb_color); REL(cs_st_wb_depth); REL(cs_st_copy); REL(cs_st_compose); REL(cs_st_read);
        for (DecTex &e : dec) { REL(e.srv); REL(e.uav); REL(e.tex); }
        REL(layout); REL(vb); REL(cb_draw); REL(clut_srv); REL(cb_clut); REL(cb_util);
        REL(tri_srv); REL(tri_buf);
        REL(rs);
        for (int k = 0; k < SNAP_SLOTS; k++) REL(snap[k]);
        for (int i = 0; i < 16; i++) REL(bs[i]);
        for (int i = 0; i < 4; i++) for (int j = 0; j < 2; j++) REL(ds[i][j]);
        REL(ds_load);
        REL(disp_rtv); REL(disp_srv); REL(disp_tex); REL(disp_staging);
        REL(ps_resample); REL(ps_fxaa); REL(ps_sharpen); REL(ps_final); REL(cb_post); REL(smp_lin);
        for (int i = 0; i < 3; i++) free_post(post[i]);
        REL(post_staging);
        for (int i = 0; i < 2; i++) REL(lagq[i].st);
        for (int i = 0; i < 2; i++) free_share(shs[i]);
        nr_release();
        if ((prof_mode == 1 || prof_mode == 3) && ctx) prof_print();
        if (prof_mode == 2 && ctx) fr_print();
        if (prof_mode == 4 && ctx && pq_dis) tag_print();
        nd_print();
        if (ctx) ft_print();   /* (lane ftime) */
        if (represent > 0)
            fprintf(stderr, "native draws (d3d11 present): repeats handed out again without compose / copy %llu (slot busy %llu, "
                            "not a repeat %llu) (RG_NR_REPRESENT)\n", (unsigned long long)n_rep, (unsigned long long)n_rep_busy,
                    (unsigned long long)n_rep_miss);
        for (ID3D11Query *q : pq) q->Release();
        REL(pq_dis);
        if (ctx) { ctx->ClearState(); ctx->Flush(); }
        REL(ctx); REL(dev);
    }

    const char *name() const override { return devname; }
    bool exact() const override { return exact_ok; }
    bool rov() const override { return rov_ok; }
    bool zrov() const override { return zrov_ok; }
    bool nr_direct_ok() const override { return zdsv_on && ps_nr_d && ps_nr_dzd; }

    bool init(const gpu_config *cfg, int s, char *err, size_t cap)
    {
        scale = s;
        lag = cfg->readback_lag != 0;
        {
            const char *pe = getenv("RG_GPU_PROFILE");
            prof = pe && (pe[0] == '1' || pe[0] == '2' || pe[0] == '3');
            prof_mode = prof ? pe[0] - '0' : 0;
            if (pe && pe[0] == '4') prof_mode = 4;   /* (prof stays false: only the tags) */
        }
        D3D_FEATURE_LEVEL fl[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        D3D_FEATURE_LEVEL got;
        UINT flags = cfg->debug ? D3D11_CREATE_DEVICE_DEBUG : 0;
        D3D_DRIVER_TYPE dt = cfg->warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
        HRESULT hr = E_FAIL;
        for (int attempt = 0; attempt < 4 && FAILED(hr); attempt++) {
            UINT f = attempt & 1 ? 0 : flags;
            const D3D_FEATURE_LEVEL *pfl = attempt < 2 ? fl : fl + 1;
            UINT nfl = attempt < 2 ? 2 : 1;
            hr = D3D11CreateDevice(NULL, dt, NULL, f, pfl, nfl, D3D11_SDK_VERSION, &dev, &got, &ctx);
        }
        if (FAILED(hr)) {
            snprintf(err, cap, "D3D11CreateDevice(%s) failed: 0x%08lX",
                     cfg->warp ? "WARP" : "hardware", (unsigned long)hr);
            return false;
        }
        IDXGIDevice *dxgi = NULL;
        if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgi))) {
            IDXGIAdapter *ad = NULL;
            if (SUCCEEDED(dxgi->GetAdapter(&ad))) {
                DXGI_ADAPTER_DESC d;
                if (SUCCEEDED(ad->GetDesc(&d))) {
                    char n[128];
                    WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, n, sizeof n, NULL, NULL);
                    snprintf(devname, sizeof devname, "D3D11 %s (FL %x.%x)", n,
                             (unsigned)got >> 12, ((unsigned)got >> 8) & 15);
                }
                ad->Release();
            }
            dxgi->Release();
        }
#define CHK(x, what) do { if (FAILED(x)) { snprintf(err, cap, "%s failed", what); return false; } } while (0)
        CHK(dev->CreateVertexShader(g_VS_quad, sizeof g_VS_quad, NULL, &vs_quad), "VS_quad");
#if NR_EXACT
        CHK(dev->CreateVertexShader(g_VS_main, sizeof g_VS_main, NULL, &vs_main), "VS_main");
        /* Exact triangles (docs/GPU.md "Exact triangles") need double-precision
         * shader ops including the D3D11.1 extended set (ddiv, dtoi/dtou,
         * itod); otherwise the float-interpolation pixel shader is used. */
        {
            D3D11_FEATURE_DATA_DOUBLES fd = {};
            D3D11_FEATURE_DATA_D3D11_OPTIONS fo = {};
            bool dbl = SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_DOUBLES, &fd, sizeof fd)) &&
                       fd.DoublePrecisionFloatShaderOps;
            bool ext = SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &fo, sizeof fo)) &&
                       fo.ExtendedDoublesShaderInstructions;
            exact_ok = dbl && ext &&
                       SUCCEEDED(dev->CreatePixelShader(g_PS_main_x, sizeof g_PS_main_x, NULL, &ps_main));
        }
        if (!exact_ok)
            CHK(dev->CreatePixelShader(g_PS_main, sizeof g_PS_main, NULL, &ps_main), "PS_main");
        const char *nn = getenv("RG_GPU_NO_NOTEX");   /* measurement / check: the full shader everywhere */
        if (exact_ok && !(nn && nn[0] == '1') &&
            SUCCEEDED(dev->CreatePixelShader(g_PS_main_xn, sizeof g_PS_main_xn, NULL, &ps_xn[0][0]))) {
            dev->CreatePixelShader(g_PS_main_xn_rov, sizeof g_PS_main_xn_rov, NULL, &ps_xn[1][0]);
            dev->CreatePixelShader(g_PS_main_xn_z, sizeof g_PS_main_xn_z, NULL, &ps_xn[0][1]);
            dev->CreatePixelShader(g_PS_main_xn_rov_z, sizeof g_PS_main_xn_rov_z, NULL, &ps_xn[1][1]);
        }
        CHK(dev->CreatePixelShader(g_PS_main, sizeof g_PS_main, NULL, &ps_main_f), "PS_main (float)");
        {
            D3D11_FEATURE_DATA_D3D11_OPTIONS2 o2 = {};
            bool rov = !cfg->no_rov &&
                       SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &o2, sizeof o2)) &&
                       o2.ROVsSupported;
            if (rov) {
                HRESULT h = exact_ok ? dev->CreatePixelShader(g_PS_main_x_rov, sizeof g_PS_main_x_rov, NULL, &ps_rov)
                                     : dev->CreatePixelShader(g_PS_main_rov, sizeof g_PS_main_rov, NULL, &ps_rov);
                rov_ok = SUCCEEDED(h) &&
                         SUCCEEDED(dev->CreatePixelShader(g_PS_main_rov, sizeof g_PS_main_rov, NULL, &ps_rov_f));
            }
            if (rov_ok && !cfg->no_zrov) {
                zrov_ok =
                    SUCCEEDED(exact_ok ? dev->CreatePixelShader(g_PS_main_x_z, sizeof g_PS_main_x_z, NULL, &ps_main_z)
                                       : dev->CreatePixelShader(g_PS_main_z, sizeof g_PS_main_z, NULL, &ps_main_z)) &&
                    SUCCEEDED(exact_ok ? dev->CreatePixelShader(g_PS_main_x_rov_z, sizeof g_PS_main_x_rov_z, NULL, &ps_rov_z)
                                       : dev->CreatePixelShader(g_PS_main_rov_z, sizeof g_PS_main_rov_z, NULL, &ps_rov_z)) &&
                    SUCCEEDED(dev->CreatePixelShader(g_PS_main_z, sizeof g_PS_main_z, NULL, &ps_main_fz)) &&
                    SUCCEEDED(dev->CreatePixelShader(g_PS_main_rov_z, sizeof g_PS_main_rov_z, NULL, &ps_rov_fz)) &&
                    SUCCEEDED(dev->CreatePixelShader(g_PS_load_depth_rt, sizeof g_PS_load_depth_rt, NULL, &ps_load_depth_rt));
            }
        }
#else
        {
            /* native-only (no GS-exact draw path): ordered views for the native pipeline's back end
             * (PS_nr_c / PS_nr_z) when the device has them */
            D3D11_FEATURE_DATA_D3D11_OPTIONS2 o2 = {};
            rov_ok = !cfg->no_rov && SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &o2, sizeof o2)) &&
                     o2.ROVsSupported;
            zrov_ok = rov_ok && !cfg->no_zrov;   /* (gsm stage B: its depth load is PS_store_load_depth_rt) */
        }
#endif
#if NR_IMG
        CHK(dev->CreatePixelShader(g_PS_load_color, sizeof g_PS_load_color, NULL, &ps_load_color), "PS_load_color");
        CHK(dev->CreatePixelShader(g_PS_load_depth, sizeof g_PS_load_depth, NULL, &ps_load_depth), "PS_load_depth");
        CHK(dev->CreatePixelShader(g_PS_display, sizeof g_PS_display, NULL, &ps_display), "PS_display");
#endif
        CHK(dev->CreatePixelShader(g_PS_copy_depth, sizeof g_PS_copy_depth, NULL, &ps_copy_depth), "PS_copy_depth");
        CHK(dev->CreatePixelShader(g_PS_resample, sizeof g_PS_resample, NULL, &ps_resample), "PS_resample");
        CHK(dev->CreatePixelShader(g_PS_fxaa, sizeof g_PS_fxaa, NULL, &ps_fxaa), "PS_fxaa");
        CHK(dev->CreatePixelShader(g_PS_sharpen, sizeof g_PS_sharpen, NULL, &ps_sharpen), "PS_sharpen");
        CHK(dev->CreatePixelShader(g_PS_final, sizeof g_PS_final, NULL, &ps_final), "PS_final");
        {
            D3D11_SAMPLER_DESC sm = {};
            sm.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sm.AddressU = sm.AddressV = sm.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sm.MaxLOD = D3D11_FLOAT32_MAX;
            CHK(dev->CreateSamplerState(&sm, &smp_lin), "sampler");
        }
#if NR_IMG
        CHK(dev->CreateComputeShader(g_CS_wb_color, sizeof g_CS_wb_color, NULL, &cs_wb_color), "CS_wb_color");
        CHK(dev->CreateComputeShader(g_CS_load_phase, sizeof g_CS_load_phase, NULL, &cs_load_phase), "CS_load_phase");
        CHK(dev->CreateComputeShader(g_CS_wb_depth, sizeof g_CS_wb_depth, NULL, &cs_wb_depth), "CS_wb_depth");
        CHK(dev->CreateComputeShader(g_CS_merge, sizeof g_CS_merge, NULL, &cs_merge), "CS_merge");
        CHK(dev->CreateComputeShader(g_CS_clut, sizeof g_CS_clut, NULL, &cs_clut), "CS_clut");
        CHK(dev->CreateComputeShader(g_CS_decode, sizeof g_CS_decode, NULL, &cs_decode), "CS_decode");
        CHK(dev->CreateComputeShader(g_CS_l2l_read, sizeof g_CS_l2l_read, NULL, &cs_l2l_read), "CS_l2l_read");
        CHK(dev->CreateComputeShader(g_CS_l2l_write, sizeof g_CS_l2l_write, NULL, &cs_l2l_write), "CS_l2l_write");
        CHK(dev->CreateComputeShader(g_CS_xfer, sizeof g_CS_xfer, NULL, &cs_xfer), "CS_xfer");
#endif
        /* (gsm stage B) the store's shaders */
        CHK(dev->CreatePixelShader(g_PS_store_load_color, sizeof g_PS_store_load_color, NULL, &ps_st_load_color), "PS_store_load_color");
        CHK(dev->CreatePixelShader(g_PS_store_load_depth, sizeof g_PS_store_load_depth, NULL, &ps_st_load_depth), "PS_store_load_depth");
        CHK(dev->CreatePixelShader(g_PS_store_load_depth_rt, sizeof g_PS_store_load_depth_rt, NULL, &ps_st_load_depth_rt), "PS_store_load_depth_rt");
        CHK(dev->CreatePixelShader(g_PS_store_display, sizeof g_PS_store_display, NULL, &ps_st_display), "PS_store_display");
        CHK(dev->CreateComputeShader(g_CS_store_decode, sizeof g_CS_store_decode, NULL, &cs_st_decode), "CS_store_decode");
        CHK(dev->CreateComputeShader(g_CS_store_pal, sizeof g_CS_store_pal, NULL, &cs_st_pal), "CS_store_pal");
        CHK(dev->CreateComputeShader(g_CS_store_wb_color, sizeof g_CS_store_wb_color, NULL, &cs_st_wb_color), "CS_store_wb_color");
        CHK(dev->CreateComputeShader(g_CS_store_wb_depth, sizeof g_CS_store_wb_depth, NULL, &cs_st_wb_depth), "CS_store_wb_depth");
        CHK(dev->CreateComputeShader(g_CS_store_copy, sizeof g_CS_store_copy, NULL, &cs_st_copy), "CS_store_copy");
        CHK(dev->CreateComputeShader(g_CS_store_compose, sizeof g_CS_store_compose, NULL, &cs_st_compose), "CS_store_compose");
        CHK(dev->CreateComputeShader(g_CS_store_read, sizeof g_CS_store_read, NULL, &cs_st_read), "CS_store_read");
        CHK(dev->CreateComputeShader(g_CS_store_scatter, sizeof g_CS_store_scatter, NULL, &cs_st_scatter), "CS_store_scatter");
        D3D11_INPUT_ELEMENT_DESC ie[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "ZF", 0, DXGI_FORMAT_R32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "ZI", 0, DXGI_FORMAT_R32_UINT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "STQ", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "UV", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 44, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "FOG", 0, DXGI_FORMAT_R32_FLOAT, 0, 52, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "VFLAGS", 0, DXGI_FORMAT_R32_UINT, 0, 56, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "SPRA", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 60, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "SPRB", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 76, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "SPRC", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 92, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        static_assert(sizeof(GpuVertex) == 108, "GpuVertex layout");
#if NR_EXACT
        CHK(dev->CreateInputLayout(ie, 11, g_VS_main, sizeof g_VS_main, &layout), "input layout");
#else
        (void)ie;
#endif

        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = MAX_VERTS * sizeof(GpuVertex);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        CHK(dev->CreateBuffer(&bd, NULL, &vb), "vertex buffer");
        bd = {};
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.ByteWidth = sizeof(GpuDrawCB);
        CHK(dev->CreateBuffer(&bd, NULL, &cb_draw), "cb draw");
        CHK(dev->CreateBuffer(&bd, NULL, &cb_dec), "cb decode");
        if (exact_ok) {
            static_assert(sizeof(GpuTri) == 128, "GpuTri layout");
            D3D11_BUFFER_DESC tb = {};
            tb.ByteWidth = (MAX_VERTS / 3 + 1) * sizeof(GpuTri);
            tb.Usage = D3D11_USAGE_DYNAMIC;
            tb.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            tb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            tb.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            tb.StructureByteStride = sizeof(GpuTri);
            CHK(dev->CreateBuffer(&tb, NULL, &tri_buf), "triangle buffer");
            CHK(dev->CreateShaderResourceView(tri_buf, NULL, &tri_srv), "triangle srv");
            D3D11_FEATURE_DATA_D3D11_OPTIONS o1 = {};
            tri_ring = SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &o1, sizeof o1)) &&
                       o1.MapNoOverwriteOnDynamicBufferSRV;
        }
        {
            D3D11_BUFFER_DESC cd = {};
            cd.ByteWidth = sizeof(GpuClutCB);
            cd.Usage = D3D11_USAGE_DEFAULT;
            cd.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
            CHK(dev->CreateBuffer(&cd, NULL, &cb_clut), "clut buffer");
            D3D11_SHADER_RESOURCE_VIEW_DESC cv = {};
            cv.Format = DXGI_FORMAT_R32_UINT;
            cv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
            cv.Buffer.NumElements = sizeof(GpuClutCB) / 4;
            CHK(dev->CreateShaderResourceView(cb_clut, &cv, &clut_srv), "clut srv");
            D3D11_UNORDERED_ACCESS_VIEW_DESC uv = {};
            uv.Format = DXGI_FORMAT_R32_UINT;
            uv.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
            uv.Buffer.NumElements = sizeof(GpuClutCB) / 4;
            CHK(dev->CreateUnorderedAccessView(cb_clut, &uv, &clut_uav), "clut uav");
            D3D11_BUFFER_DESC sd = {};
            sd.ByteWidth = sizeof(GpuClutCB);
            sd.Usage = D3D11_USAGE_STAGING;
            sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            CHK(dev->CreateBuffer(&sd, NULL, &clut_stage), "clut staging");
        }
        bd.ByteWidth = 8 * 16;
        CHK(dev->CreateBuffer(&bd, NULL, &cb_util), "cb util");
        bd.ByteWidth = 6 * 16;
        CHK(dev->CreateBuffer(&bd, NULL, &cb_post), "cb post");

#if NR_IMG
        /* the local-memory mirror: raw buffer, SRV for shaders, UAV for write-back */
        bd = {};
        bd.ByteWidth = GS_VRAM_BYTES;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
        CHK(dev->CreateBuffer(&bd, NULL, &mem), "mirror");
        D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
        sd.Format = DXGI_FORMAT_R32_TYPELESS;
        sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
        sd.BufferEx.NumElements = GS_VRAM_BYTES / 4;
        sd.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
        CHK(dev->CreateShaderResourceView(mem, &sd, &mem_srv), "mirror srv");
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
        ud.Format = DXGI_FORMAT_R32_TYPELESS;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.NumElements = GS_VRAM_BYTES / 4;
        ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
        CHK(dev->CreateUnorderedAccessView(mem, &ud, &mem_uav), "mirror uav");
        bd = {};
        bd.ByteWidth = GS_VRAM_BYTES;
        bd.Usage = D3D11_USAGE_STAGING;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        CHK(dev->CreateBuffer(&bd, NULL, &mem_staging), "mirror staging");
        bd = {};
        bd.ByteWidth = GS_VRAM_BYTES * 2;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
        CHK(dev->CreateBuffer(&bd, NULL, &merge_buf), "merge buffer");
        sd.BufferEx.NumElements = GS_VRAM_BYTES / 2;
        CHK(dev->CreateShaderResourceView(merge_buf, &sd, &merge_srv), "merge srv");
#endif

        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = FALSE;
        rd.ScissorEnable = TRUE;
        CHK(dev->CreateRasterizerState(&rd, &rs), "rasterizer");
        for (int m = 0; m < 16; m++) {
            D3D11_BLEND_DESC b = {};
            b.RenderTarget[0].BlendEnable = FALSE;
            b.RenderTarget[0].RenderTargetWriteMask = (UINT8)m;
            CHK(dev->CreateBlendState(&b, &bs[m]), "blend");
        }
        static const D3D11_COMPARISON_FUNC zf[4] = { D3D11_COMPARISON_ALWAYS, D3D11_COMPARISON_ALWAYS,
                                                     D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_GREATER };
        for (int f = 0; f < 4; f++)
            for (int w = 0; w < 2; w++) {
                D3D11_DEPTH_STENCIL_DESC d = {};
                d.DepthEnable = f != GZ_OFF;
                d.DepthWriteMask = w ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
                d.DepthFunc = zf[f];
                CHK(dev->CreateDepthStencilState(&d, &ds[f][w]), "depth state");
            }
        {
            D3D11_DEPTH_STENCIL_DESC d = {};
            d.DepthEnable = TRUE;
            d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
            d.DepthFunc = D3D11_COMPARISON_ALWAYS;
            CHK(dev->CreateDepthStencilState(&d, &ds_load), "depth load state");
        }
        if (prof || prof_mode == 4) {
            D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
            if (FAILED(dev->CreateQuery(&qd, &pq_dis))) prof = false;
        }
        {
            const char *nn = getenv("RG_GPU_NO_NATIVE");   /* check: native draws refused */
            nr_ok = !(nn && nn[0] == '1') && nr_init();
            if (!nr_ok) nr_release();
        }
#undef CHK
        return true;
    }

    /* ---------------------------------------------------------- mirror */
#if NR_IMG
    void mirror_upload(uint32_t off, uint32_t len, const uint8_t *src) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        D3D11_BOX b = { off, 0, 0, off + len, 1, 1 };
        ctx->UpdateSubresource(mem, 0, &b, src, len, len);
    }
#endif

#if NR_IMG
    void mirror_download(const uint32_t *runs, int nruns, uint8_t *vram) override
    {
        ft_tag(FT_WB);   /* (lane ftime) a read: no op_gen step */
        if ((store_rd & SR_HOST) && st_uav) {   /* (gsm stage B) through the store */
            std::vector<uint32_t> w;
            for (int i = 0; i < nruns; i++) {
                const uint32_t a = runs[2 * i] & ~3u, e = (runs[2 * i] + runs[2 * i + 1] + 3u) & ~3u;
                w.resize((e - a) / 4u);
                if (!store_read(a / 4u, (e - a) / 4u, w.data())) return;
                memcpy(vram + runs[2 * i], (const uint8_t *)w.data() + (runs[2 * i] - a), runs[2 * i + 1]);
            }
            return;
        }
        for (int i = 0; i < nruns; i++) {
            D3D11_BOX b = { runs[2 * i], 0, 0, runs[2 * i] + runs[2 * i + 1], 1, 1 };
            ctx->CopySubresourceRegion(mem_staging, 0, runs[2 * i], 0, 0, mem, 0, &b);
        }
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(mem_staging, 0, D3D11_MAP_READ, 0, &m))) return;
        for (int i = 0; i < nruns; i++)
            memcpy(vram + runs[2 * i], (const uint8_t *)m.pData + runs[2 * i], runs[2 * i + 1]);
        ctx->Unmap(mem_staging, 0);
    }
#endif

#if NR_IMG
    bool can_merge() const override { return cs_merge != NULL; }
#endif
#if NR_IMG
    void mirror_merge(uint32_t w0, uint32_t n, const uint32_t *dm) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        if (!n) return;
        D3D11_BOX b = { w0 * 8, 0, 0, (w0 + n) * 8, 1, 1 };
        ctx->UpdateSubresource(merge_buf, 0, &b, dm, n * 8, n * 8);
        unbind_all();
        uint32_t u[8][4] = {};
        u[0][0] = w0; u[0][1] = n;
        util_cb(u);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ctx->CSSetUnorderedAccessViews(0, 1, &mem_uav, NULL);
        ctx->CSSetShaderResources(2, 1, &merge_srv);
        ctx->CSSetShader(cs_merge, NULL, 0);
        ctx->Dispatch((n + 63) / 64, 1, 1);
        unbind_all();
        ctx->CSSetShader(NULL, NULL, 0);
    }
#endif

    /* ---------------------------------------------- (gsm stage B) the store */
    bool st_rawbuf(uint32_t bytes, bool uav, bool srv, ID3D11Buffer **b, ID3D11ShaderResourceView **s, ID3D11UnorderedAccessView **u,
                   bool dyn = false)
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = bytes;
        bd.Usage = dyn ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
        bd.CPUAccessFlags = dyn ? D3D11_CPU_ACCESS_WRITE : 0;
        bd.BindFlags = (srv ? D3D11_BIND_SHADER_RESOURCE : 0) | (uav ? D3D11_BIND_UNORDERED_ACCESS : 0);
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
        if (FAILED(dev->CreateBuffer(&bd, NULL, b))) return false;
        if (srv) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = DXGI_FORMAT_R32_TYPELESS;
            sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
            sd.BufferEx.NumElements = bytes / 4;
            sd.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
            if (FAILED(dev->CreateShaderResourceView(*b, &sd, s))) return false;
        }
        if (uav) {
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
            ud.Format = DXGI_FORMAT_R32_TYPELESS;
            ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
            ud.Buffer.NumElements = bytes / 4;
            ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
            if (FAILED(dev->CreateUnorderedAccessView(*b, &ud, u))) return false;
        }
        return true;
    }
    bool store_grow(uint32_t cap) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        ID3D11Buffer *b = NULL;
        ID3D11ShaderResourceView *s = NULL;
        ID3D11UnorderedAccessView *u = NULL;
        if (!st_rawbuf(cap, true, true, &b, &s, &u)) { REL(s); REL(u); REL(b); return false; }
        if (st_buf) {
            unbind_all();
            D3D11_BOX bx = { 0, 0, 0, st_cap, 1, 1 };
            ctx->CopySubresourceRegion(b, 0, 0, 0, 0, st_buf, 0, &bx);
        }
        REL(st_srv); REL(st_uav); REL(st_buf);
        st_buf = b; st_srv = s; st_uav = u; st_cap = cap;
        if (getenv("RG_GSM_STORE_LOG")) fprintf(stderr, "gsm store: buffer %u bytes\n", cap);
        return true;
    }
    void store_put(const uint32_t *runs, uint32_t nruns, const uint8_t *blob, uint32_t nblob) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        if (!st_buf || !nruns) return;
        uint64_t q = tr_prof_on ? tr_prof_now() : 0;
        /* the ranges (word-aligned) as one CS_store_scatter dispatch: descriptors (dst, len, src, first word),
         * neighbours in both the store and the blob merged */
        st_dv.clear();
        uint32_t words = 0;
        for (uint32_t i = 0; i < nruns; i++) {
            const uint32_t dst = runs[3 * i], len = (runs[3 * i + 1] + 3u) & ~3u, src = runs[3 * i + 2];
            const size_t n = st_dv.size();
            if (n && st_dv[n - 4] + st_dv[n - 3] == dst && st_dv[n - 2] + st_dv[n - 3] == src) st_dv[n - 3] += len;
            else { st_dv.push_back(dst); st_dv.push_back(len); st_dv.push_back(src); st_dv.push_back(words); }
            words += len / 4u;
        }
        const uint32_t nd = (uint32_t)(st_dv.size() / 4u);
        const uint32_t nb = (nblob + 15u) & ~15u, ndb = nd * 16u;
        auto grow = [&](ID3D11Buffer **b, ID3D11ShaderResourceView **v, uint32_t &cap, uint32_t need) -> bool {
            if (need <= cap) return true;
            REL(*v); REL(*b);
            uint32_t c = cap ? cap : 98304u;   /* (3 x 2^k: never the 4 MB size of the old image) */
            while (c < need) c *= 2;
            ID3D11UnorderedAccessView *nu = NULL;
            if (!st_rawbuf(c, false, true, b, v, &nu, true)) { cap = 0; return false; }   /* (stage B2: dynamic, mapped) */
            cap = c;
            return true;
        };
        /* (perf lane) the blob and its descriptors appended to ONE upload ring (the descriptors after the blob):
         * Map(WRITE_NO_OVERWRITE) while it fits, Map(WRITE_DISCARD) and from offset 0 when it does not.  Two
         * DISCARD maps per put (stage B2) renamed the buffers on every put; with a put before every textured draw
         * the put's Map waited in the driver (town: 301 ms of map + copy for 65 MB, 31 ms before).  The scatter
         * reads its descriptors at U[0].z and its source at U[0].w + offset (gs_util.hlsl; Vulkan passes 0, 0).
         * Without D3D11.1's NO_OVERWRITE on shader-resource buffers (st_ring_ok): DISCARD every put, as before. */
        const uint32_t need = nb + ndb;
        if (need > st_up_cap) st_up_head = 0;
        if (!grow(&st_up, &st_up_srv, st_up_cap, need < (3u << 21) ? (3u << 21) : need)) return;   /* (6 MB: 3 x 2^21) */
        if (tr_prof_on) { tr_prof_add(TRP_PUT_DESC, q, nd); q = tr_prof_now(); }
        if (st_ring_ok < 0) {
            D3D11_FEATURE_DATA_D3D11_OPTIONS o1 = {};
            st_ring_ok = SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &o1, sizeof o1)) && o1.MapNoOverwriteOnDynamicBufferSRV;
        }
        D3D11_MAP mm = D3D11_MAP_WRITE_NO_OVERWRITE;
        if (!st_ring_ok || !st_up_head || st_up_head + need > st_up_cap) { mm = D3D11_MAP_WRITE_DISCARD; st_up_head = 0; }
        const uint32_t at = st_up_head;
        D3D11_MAPPED_SUBRESOURCE ms;
        if (FAILED(ctx->Map(st_up, 0, mm, 0, &ms))) return;
        memcpy((uint8_t *)ms.pData + at, blob, nblob);
        memcpy((uint8_t *)ms.pData + at + nb, st_dv.data(), ndb);
        ctx->Unmap(st_up, 0);
        st_up_head = at + need;
        n_st_put_disc += mm == D3D11_MAP_WRITE_DISCARD;
        if (tr_prof_on) { tr_prof_add(TRP_PUT_COPY, q, nblob); q = tr_prof_now(); }
        unbind_all();
        uint32_t uu[8][4] = {};
        uu[0][0] = nd; uu[0][1] = words; uu[0][2] = at + nb; uu[0][3] = at;
        util_cb(uu);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ctx->CSSetUnorderedAccessViews(6, 1, &st_uav, NULL);
        ID3D11ShaderResourceView *sv[2] = { st_up_srv, st_up_srv };
        ctx->CSSetShaderResources(13, 2, sv);
        ctx->CSSetShader(cs_st_scatter, NULL, 0);
        const uint32_t g = (words + 63u) / 64u;
        ctx->Dispatch(g < 16384u ? g : 16384u, (g + 16383u) / 16384u, 1);
        ID3D11UnorderedAccessView *nu = NULL;
        ctx->CSSetUnorderedAccessViews(6, 1, &nu, NULL);
        ID3D11ShaderResourceView *ns[2] = {};
        ctx->CSSetShaderResources(13, 2, ns);
        ctx->CSSetShader(NULL, NULL, 0);
        if (tr_prof_on) tr_prof_add(TRP_PUT_DISPATCH, q, words);
        n_st_put += nd;
        n_st_put_bytes += nblob;
    }
    bool store_wb(int id, uint32_t bp, uint32_t bw, int psm, const GpuRect &r, uint32_t off, const uint32_t *prev) override
    {
        op_tag(FT_WB);   /* (lane ftime) */
        if (!st_uav || id < 0 || (size_t)id >= targets.size()) return false;
        Target &t = targets[id];
        unbind_all();
        ID3D11ShaderResourceView *zsrc = NULL;   /* (as rt_writeback) */
        if (zwb_env == -2) { const char *e = getenv("RG_NR_ZWB"); zwb_env = e ? (atoi(e) != 0) : -1; }
        if (t.depth && t.zst == 2 && t.ztex && (zwb_env >= 0 ? zwb_env != 0 : direct_hint != 0)) {
            if (!t.zsrv) {
                D3D11_TEXTURE2D_DESC td;
                t.ztex->GetDesc(&td);
                if (td.BindFlags & D3D11_BIND_SHADER_RESOURCE) {
                    D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
                    sd.Format = DXGI_FORMAT_R32_FLOAT;
                    sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                    sd.Texture2D.MipLevels = 1;
                    if (FAILED(dev->CreateShaderResourceView(t.ztex, &sd, &t.zsrv))) t.zsrv = NULL;
                }
            }
            zsrc = t.zsrv;
        }
        if (!zsrc) zsync(t);
        uint32_t u[8][4] = {};
        u[0][0] = bp; u[0][1] = bw; u[0][2] = (uint32_t)psm; u[0][3] = (uint32_t)scale;
        u[1][0] = (uint32_t)r.x0; u[1][1] = (uint32_t)r.y0;
        u[1][2] = (uint32_t)(r.x1 - r.x0); u[1][3] = (uint32_t)(r.y1 - r.y0);
        u[2][0] = off;
        if (prev) { u[3][0] = prev[0]; u[3][1] = prev[1]; u[3][2] = prev[2]; u[3][3] = prev[3]; }   /* (perf lane) */
        util_cb(u);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ctx->CSSetUnorderedAccessViews(6, 1, &st_uav, NULL);
        if (t.depth) {
            ctx->CSSetShaderResources(1, 1, zsrc ? &zsrc : &t.srv);
            ctx->CSSetShader(cs_st_wb_depth, NULL, 0);
        } else {
            ctx->CSSetShaderResources(0, 1, &t.srv);
            ctx->CSSetShader(cs_st_wb_color, NULL, 0);
        }
        ctx->Dispatch((UINT)(r.x1 - r.x0 + 7) / 8, (UINT)(r.y1 - r.y0 + 7) / 8, 1);
        ID3D11UnorderedAccessView *nu = NULL;
        ctx->CSSetUnorderedAccessViews(6, 1, &nu, NULL);
        unbind_all();
        ctx->CSSetShader(NULL, NULL, 0);
        n_st_wb++;
        return true;
    }
    bool store_copy(const uint32_t u[3][4], uint32_t off) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        if (!st_uav) return false;
        unbind_all();
        uint32_t uu[8][4] = {};
        memcpy(uu, u, 3 * 16);
        uu[3][0] = off;
        util_cb(uu);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ctx->CSSetUnorderedAccessViews(6, 1, &st_uav, NULL);
        ctx->CSSetShader(cs_st_copy, NULL, 0);
        ctx->Dispatch((u[1][1] + 7) / 8, (u[1][2] + 7) / 8, 1);
        ID3D11UnorderedAccessView *nu = NULL;
        ctx->CSSetUnorderedAccessViews(6, 1, &nu, NULL);
        ctx->CSSetShader(NULL, NULL, 0);
        n_st_copy++;
        return true;
    }
    void store_compose(uint32_t block, uint32_t off) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        if (!st_uav) return;
        unbind_all();
        uint32_t uu[8][4] = {};
        uu[0][0] = block; uu[0][1] = off;
        util_cb(uu);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ctx->CSSetUnorderedAccessViews(6, 1, &st_uav, NULL);
        ctx->CSSetShader(cs_st_compose, NULL, 0);
        ctx->Dispatch(1, 1, 1);
        ID3D11UnorderedAccessView *nu = NULL;
        ctx->CSSetUnorderedAccessViews(6, 1, &nu, NULL);
        ctx->CSSetShader(NULL, NULL, 0);
    }
    /* words [w0, w0 + nw) of the store into st_out at byte at (nw <= ST_OUT / 4 - at / 4) */
    bool st_read_gpu(uint32_t w0, uint32_t nw, uint32_t at)
    {
        if (!st_out) {
            ID3D11ShaderResourceView *ns = NULL;
            if (!st_rawbuf(ST_OUT, true, false, &st_out, &ns, &st_out_uav)) return false;
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = ST_OUT;
            bd.Usage = D3D11_USAGE_STAGING;
            bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(dev->CreateBuffer(&bd, NULL, &st_out_stage))) return false;
        }
        unbind_all();
        uint32_t uu[8][4] = {};
        uu[0][0] = w0; uu[0][1] = nw; uu[0][2] = at;
        util_cb(uu);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ID3D11UnorderedAccessView *uv[2] = { st_uav, st_out_uav };
        ctx->CSSetUnorderedAccessViews(6, 2, uv, NULL);
        ctx->CSSetShader(cs_st_read, NULL, 0);
        const uint32_t g = (nw + 63u) / 64u;
        ctx->Dispatch(g < 16384u ? g : 16384u, (g + 16383u) / 16384u, 1);
        ID3D11UnorderedAccessView *nu[2] = {};
        ctx->CSSetUnorderedAccessViews(6, 2, nu, NULL);
        ctx->CSSetShader(NULL, NULL, 0);
        n_st_read++;
        return true;
    }
    bool store_get(uint32_t off, uint32_t len, uint8_t *out) override
    {
        ft_tag(FT_WB);   /* (lane ftime) a read: no op_gen step */
        if (!st_buf || (uint64_t)off + len > st_cap) return false;
        if (!st_out && !st_read_gpu(0, 0, 0)) return false;   /* (makes the staging buffer) */
        unbind_all();
        while (len) {
            const uint32_t n = len < (uint32_t)ST_OUT ? len : (uint32_t)ST_OUT;
            D3D11_BOX b = { off, 0, 0, off + n, 1, 1 };
            ctx->CopySubresourceRegion(st_out_stage, 0, 0, 0, 0, st_buf, 0, &b);
            D3D11_MAPPED_SUBRESOURCE m;
            if (FAILED(ctx->Map(st_out_stage, 0, D3D11_MAP_READ, 0, &m))) return false;
            memcpy(out, m.pData, n);
            ctx->Unmap(st_out_stage, 0);
            out += n; off += n; len -= n;
        }
        return true;
    }
    bool store_read(uint32_t w0, uint32_t nw, uint32_t *out) override
    {
        ft_tag(FT_WB);   /* (lane ftime) a read: no op_gen step */
        if (!st_uav) return false;
        spre();
        while (nw) {
            const uint32_t n = nw < ST_OUT / 4u ? nw : ST_OUT / 4u;
            if (!st_read_gpu(w0, n, 0)) return false;
            D3D11_BOX b = { 0, 0, 0, n * 4u, 1, 1 };
            ctx->CopySubresourceRegion(st_out_stage, 0, 0, 0, 0, st_out, 0, &b);
            D3D11_MAPPED_SUBRESOURCE m;
            if (FAILED(ctx->Map(st_out_stage, 0, D3D11_MAP_READ, 0, &m))) return false;
            memcpy(out, m.pData, (size_t)n * 4u);
            ctx->Unmap(st_out_stage, 0);
            out += n; w0 += n; nw -= n;
        }
        return true;
    }

    /* --------------------------------------------------------- targets */
    bool mk_noclear = false;
    bool make_target(Target &t, int depth, int w, int h)
    {
        for (size_t i = 0; i < rt_pool.size(); i++) {
            Target &p = rt_pool[i];
            if (p.depth != depth || p.w != w || p.h != h) continue;
            t = p;
            rt_pool_bytes -= rt_bytes(p);
            rt_pool.erase(rt_pool.begin() + (long)i);
            t.used = 1;
            t.zst = 0;
            n_rt_pool_hits++;
            if (mk_noclear) return true;   /* (rt_clone: overwritten whole at once) */
            if (t.dsv) ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 0.0f, 0);
            else if (t.rtv) { float z[4] = { 0, 0, 0, 0 }; ctx->ClearRenderTargetView(t.rtv, z); }
            return true;
        }
        memset(&t, 0, sizeof t);
        t.used = 1; t.depth = depth; t.w = w; t.h = h;
        n_rt_alloc++;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = (UINT)(w * scale);
        td.Height = (UINT)(h * scale);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        if (depth && zrov_ok) {
            /* the same values as the D32_FLOAT buffer (z / 2^32), tested and
             * written by the pixel shader through an ordered view; loads
             * render into it, write-backs and direct sampling read it as
             * before (docs/PERF-3D.md) */
            td.Format = DXGI_FORMAT_R32_TYPELESS;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &t.tex))) return false;
            D3D11_RENDER_TARGET_VIEW_DESC rv = {};
            rv.Format = DXGI_FORMAT_R32_FLOAT;
            rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            if (FAILED(dev->CreateRenderTargetView(t.tex, &rv, &t.rtv))) return false;
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = DXGI_FORMAT_R32_FLOAT;
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            sd.Texture2D.MipLevels = 1;
            if (FAILED(dev->CreateShaderResourceView(t.tex, &sd, &t.srv))) return false;
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
            ud.Format = DXGI_FORMAT_R32_FLOAT;
            ud.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
            if (FAILED(dev->CreateUnorderedAccessView(t.tex, &ud, &t.uav))) return false;
            float z[4] = { 0, 0, 0, 0 };
            ctx->ClearRenderTargetView(t.rtv, z);
        } else if (depth) {
            td.Format = DXGI_FORMAT_R32_TYPELESS;
            td.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &t.tex))) return false;
            D3D11_DEPTH_STENCIL_VIEW_DESC dd = {};
            dd.Format = DXGI_FORMAT_D32_FLOAT;
            dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            if (FAILED(dev->CreateDepthStencilView(t.tex, &dd, &t.dsv))) return false;
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = DXGI_FORMAT_R32_FLOAT;
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            sd.Texture2D.MipLevels = 1;
            if (FAILED(dev->CreateShaderResourceView(t.tex, &sd, &t.srv))) return false;
            ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 0.0f, 0);
        } else {
            /* typeless so the ordered-blend path can view it as R32_UINT */
            td.Format = rov_ok ? DXGI_FORMAT_R8G8B8A8_TYPELESS : DXGI_FORMAT_R8G8B8A8_UNORM;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE |
                           (rov_ok ? D3D11_BIND_UNORDERED_ACCESS : 0u);
            if (FAILED(dev->CreateTexture2D(&td, NULL, &t.tex))) return false;
            D3D11_RENDER_TARGET_VIEW_DESC rv = {};
            rv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            if (FAILED(dev->CreateRenderTargetView(t.tex, &rv, &t.rtv))) return false;
            if (FAILED(dev->CreateShaderResourceView(t.tex, &srv_unorm, &t.srv))) return false;
            if (rov_ok) {
                D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
                ud.Format = DXGI_FORMAT_R32_UINT;
                ud.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
                if (FAILED(dev->CreateUnorderedAccessView(t.tex, &ud, &t.uav))) return false;
            }
            float z[4] = { 0, 0, 0, 0 };
            ctx->ClearRenderTargetView(t.rtv, z);
        }
        return true;
    }

    void free_target(Target &t)
    {
#if defined(_WIN64)
        if (t.tex) rg_x64_trim_note(dev, ctx, (size_t)rt_bytes(t)); REL(t.rtv); REL(t.dsv); REL(t.srv); REL(t.uav); REL(t.tex); REL(t.snap_srv); REL(t.snap);   /* gpu_internal.h */
#else
#line 880
        REL(t.rtv); REL(t.dsv); REL(t.srv); REL(t.uav); REL(t.tex); REL(t.snap_srv); REL(t.snap);
#endif
#line 881
        REL(t.zsrv); REL(t.zdsv); REL(t.ztex);
        t.zst = 0;
        t.used = 0;
    }

    int rt_create(int depth, int w, int h) override
    {
        op_tag(FT_CREATE);   /* (lane ftime) */
        size_t i = 0;
        while (i < targets.size() && targets[i].used) i++;
        if (i == targets.size()) targets.push_back(Target());
        if (!make_target(targets[i], depth, w, h)) { free_target(targets[i]); return -1; }
        if (!mk_noclear) tag_bytes += (double)rt_bytes1(targets[i]);   /* (the clear) */
        return (int)i;
    }

    void rt_clear(int id) override
    {
        op_tag(FT_CLEAR);   /* (lane ftime) */
        if (id < 0 || (size_t)id >= targets.size() || !targets[id].used) return;
        if (ovd_on > 0) ovd_flush(id, 0);   /* (lane ovd) */
        Target &t = targets[id];
        unbind_all();
        float z[4] = { 0, 0, 0, 0 };
        if (t.dsv) ctx->ClearDepthStencilView(t.dsv, D3D11_CLEAR_DEPTH, 0.0f, 0);
        else if (t.rtv) ctx->ClearRenderTargetView(t.rtv, z);
        if (t.zdsv) { ctx->ClearDepthStencilView(t.zdsv, D3D11_CLEAR_DEPTH, 0.0f, 0); t.zst = 1; }
        tag_bytes += (double)rt_bytes1(t) * (t.zdsv ? 2 : 1);
    }

    /* destroyed targets are kept for reuse (the game's work buffers come and
     * go every frame: creating them was a stutter at every scene start and a
     * steady cost in the effect passes); $RG_GPU_RT_POOL=0 turns it off */
    std::vector<Target> rt_pool;
    int rt_pool_on = -1;
    int64_t rt_pool_cap = -1, rt_pool_bytes = 0;
    int64_t rt_bytes1(const Target &t) const { return (int64_t)t.w * scale * t.h * scale * 4; }
    int64_t rt_bytes(const Target &t) const
    {
        int64_t b = (int64_t)t.w * scale * t.h * scale * 4;
        return b * (t.ztex ? 2 : 1) + (t.snap ? b : 0);
    }
    void rt_pool_free()
    {
        for (Target &t : rt_pool) free_target(t);
        rt_pool.clear();
        rt_pool_bytes = 0;
    }
    void rt_destroy(int id) override
    {
        if (id < 0 || (size_t)id >= targets.size() || !targets[id].used) return;
        op_gen++;   /* (lane ftime) RG_NR_REPRESENT: a display reading this id is not the one composed before */
        if (ovd_on > 0) ovd_flush(id, 3);   /* (lane ovd) */
        unbind_all();
        if (rt_pool_on < 0) { const char *e = getenv("RG_GPU_RT_POOL"); rt_pool_on = !(e && e[0] == '0'); }
#if defined(_WIN64)
        if (rg_x64_va_tight(0) && !rt_pool.empty()) rt_pool_free(); if (rt_pool_on && targets[id].tex && !destroying && !rg_x64_va_tight(0)) {
#else
#line 931
        if (rt_pool_on && targets[id].tex && !destroying) {
#endif
#line 932
            /* bounded by bytes (interpolated presentation clones and restores targets every pass:
             * 24 entries missed ~6 times a field at x3, each a CreateTexture2D of up to 12 MB);
             * $RG_GPU_RT_POOL_MB, default 512 */
            if (rt_pool_cap < 0) { const char *e = getenv("RG_GPU_RT_POOL_MB"); rt_pool_cap = (e ? atoll(e) : 512) << 20; }
            /* (lane alistex) the pool is matched by the native size: a target made before a change of the internal
             * resolution (destroyed after set_scale emptied the pool: a cache's entry) is not kept, or the next
             * target of that size came out at the old scale (copies with invalid boxes, the D3D11 device removed,
             * the map's textures missing).  $RG_GPU_RT_POOL_ANYSCALE=1: kept anyway (1128a) */
            static int anyscale = -1;
            if (anyscale < 0) { const char *e = getenv("RG_GPU_RT_POOL_ANYSCALE"); anyscale = e && e[0] == '1'; }
            D3D11_TEXTURE2D_DESC pd = {};
            targets[id].tex->GetDesc(&pd);
            if (!anyscale && (pd.Width != (UINT)(targets[id].w * scale) || pd.Height != (UINT)(targets[id].h * scale))) {
                free_target(targets[id]);
                return;
            }
            int64_t add = rt_bytes(targets[id]);
            while (!rt_pool.empty() && (rt_pool_bytes + add > rt_pool_cap || rt_pool.size() >= 256)) {
                rt_pool_bytes -= rt_bytes(rt_pool.front());
                free_target(rt_pool.front());
                rt_pool.erase(rt_pool.begin());
            }
            rt_pool_bytes += add;
            rt_pool.push_back(targets[id]);
            memset(&targets[id], 0, sizeof targets[id]);
            return;
        }
        free_target(targets[id]);
    }

    /* ---- bound state of the draw path (docs/GPU.md "Performance") ----
     * draw() sets only what changed since the previous draw.  Every other
     * path (loads, write-backs, display, post) starts and ends with
     * unbind_all(), which forgets the pipeline state. */
    struct Shadow {
        bool pipe = false;                 /* IA/VS/RS/CB bindings of the draw path */
        ID3D11PixelShader *ps = NULL;
        int vp_w = -1, vp_h = -1;
        D3D11_RECT sc = { -1, -1, -1, -1 };
        ID3D11RenderTargetView *rtv = NULL;
        ID3D11DepthStencilView *dsv = NULL;
        ID3D11UnorderedAccessView *uav = NULL, *zuav = NULL;
        ID3D11ShaderResourceView *srv[7] = {};
        ID3D11Resource *srv_res[7] = {};
        ID3D11BlendState *bs = NULL;
        ID3D11DepthStencilState *ds = NULL;
        bool cb_valid = false;
        GpuDrawCB cb;
    } sh;
    uint32_t vb_pos = 0, tri_pos = 0;      /* ring offsets (vertices, triangles) */
    bool tri_ring = false;                 /* NO_OVERWRITE on the triangle SRV buffer */
    std::vector<GpuVertex> vtmp;

    void unbind_all()
    {
        nb_forget();
        ID3D11ShaderResourceView *nul[7] = {};
        ctx->PSSetShaderResources(0, 7, nul);
        ctx->CSSetShaderResources(0, 4, nul);
        ID3D11UnorderedAccessView *nu = NULL;
        ctx->CSSetUnorderedAccessViews(0, 1, &nu, NULL);
        ID3D11UnorderedAccessView *nuv[2] = {};
        ctx->OMSetRenderTargetsAndUnorderedAccessViews(0, NULL, NULL, 1, 2, nuv, NULL);
        bool cbv = sh.cb_valid;
        GpuDrawCB cb = sh.cb;
        sh = Shadow();
        sh.cb_valid = cbv;     /* cb_draw's contents are only written by draw() */
        sh.cb = cb;
    }

    void set_viewport(int w, int h)
    {
        D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0.0f, 1.0f };
        ctx->RSSetViewports(1, &vp);
    }
    void set_scissor(const GpuRect &r)
    {
        D3D11_RECT rc = { r.x0 * scale, r.y0 * scale, r.x1 * scale, r.y1 * scale };
        ctx->RSSetScissorRects(1, &rc);
    }

    void util_cb(const uint32_t u[8][4])
    {
        ctx->UpdateSubresource(cb_util, 0, NULL, u, 0, 0);
    }

    void rt_resize(int id, int w, int h) override
    {
        op_tag(FT_CREATE);   /* (lane ftime) */
        Target &o = targets[id];
        Target n;
        if (!make_target(n, o.depth, w, h)) { free_target(n); return; }
        if (ovd_on > 0) ovd_flush(id, 3);   /* (lane ovd) */
        unbind_all();
        zsync(o);
        int cw = (o.w < w ? o.w : w) * scale, ch = (o.h < h ? o.h : h) * scale;
        if (!o.depth || zrov_ok) {
            D3D11_BOX b = { 0, 0, 0, (UINT)cw, (UINT)ch, 1 };
            ctx->CopySubresourceRegion(n.tex, 0, 0, 0, 0, o.tex, 0, &b);
        } else {
            ctx->OMSetRenderTargets(0, NULL, n.dsv);
            ctx->OMSetDepthStencilState(ds_load, 0);
            ctx->RSSetState(rs);
            set_viewport(w * scale, h * scale);
            D3D11_RECT rc = { 0, 0, cw, ch };
            ctx->RSSetScissorRects(1, &rc);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->IASetInputLayout(NULL);
            ctx->VSSetShader(vs_quad, NULL, 0);
            ctx->PSSetShader(ps_copy_depth, NULL, 0);
            ctx->PSSetShaderResources(3, 1, &o.srv);
            ctx->Draw(3, 0);
            unbind_all();
        }
        free_target(o);
        targets[id] = n;
    }

    void rt_load(int id, uint32_t bp, uint32_t bw, int psm, const GpuRect &r) override
    {
        op_tag(FT_LOAD);   /* (lane ftime) */
        if (store_rd & SR_LOAD) spre();
        Target &t = targets[id];
        unbind_all();
        zsync(t);
        zwrote(t);
        uint32_t u[8][4] = {};
        u[0][0] = bp; u[0][1] = bw; u[0][2] = (uint32_t)psm; u[0][3] = (uint32_t)scale;
        util_cb(u);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->IASetInputLayout(NULL);
        ctx->VSSetShader(vs_quad, NULL, 0);
        ctx->RSSetState(rs);
        set_viewport(t.w * scale, t.h * scale);
        set_scissor(r);
        ctx->PSSetConstantBuffers(0, 1, &cb_util);
#if NR_IMG
        const bool st = (store_rd & SR_LOAD) && st_srv;
#else
        const bool st = true;
#endif   /* (gsm stage B) through the store */
        if (st) ctx->PSSetShaderResources(12, 1, &st_srv);
#if NR_IMG
        else ctx->PSSetShaderResources(0, 1, &mem_srv);
#endif
        if (t.depth && zrov_ok) {
            ctx->OMSetRenderTargets(1, &t.rtv, NULL);
            ctx->OMSetBlendState(bs[15], NULL, 0xFFFFFFFF);
            ctx->OMSetDepthStencilState(ds[GZ_OFF][0], 0);
            ctx->PSSetShader(IMGSEL(st, ps_st_load_depth_rt, ps_load_depth_rt), NULL, 0);
        } else if (t.depth) {
            ctx->OMSetRenderTargets(0, NULL, t.dsv);
            ctx->OMSetDepthStencilState(ds_load, 0);
            ctx->PSSetShader(IMGSEL(st, ps_st_load_depth, ps_load_depth), NULL, 0);
        } else {
            ctx->OMSetRenderTargets(1, &t.rtv, NULL);
            ctx->OMSetBlendState(bs[15], NULL, 0xFFFFFFFF);
            ctx->OMSetDepthStencilState(ds[GZ_OFF][0], 0);
            ctx->PSSetShader(IMGSEL(st, ps_st_load_color, ps_load_color), NULL, 0);
        }
        size_t q0 = prof ? pts() : 0;
        ctx->Draw(3, 0);
        if (prof) pev_add(PC_LOAD, q0, (double)(r.x1 - r.x0) * (r.y1 - r.y0));
        unbind_all();
        if (st) { ID3D11ShaderResourceView *ns = NULL; ctx->PSSetShaderResources(12, 1, &ns); }
    }

    /* (cut10) the colour target's bytes are RGBA8 (typeless or UNORM): PS_load_color's c / 255 is those bytes */
    std::vector<uint32_t> px_tmp;
    bool rt_load_px(int id, const GpuRect &r, const uint32_t *px) override
    {
        op_tag(FT_LOAD);   /* (lane ftime) */
        if (id < 0 || (size_t)id >= targets.size()) return false;
        Target &t = targets[id];
        if (!t.used || t.depth || !t.tex || r.x0 < 0 || r.y0 < 0 || r.x1 > t.w || r.y1 > t.h || r.x1 <= r.x0 || r.y1 <= r.y0) return false;
        unbind_all();
        const int w = r.x1 - r.x0, h = r.y1 - r.y0, s = scale;
        const uint32_t *src = px;
        if (s > 1) {
            px_tmp.resize((size_t)w * s * (size_t)h * s);
            /* (bprewarm) each source row widened once, then copied s - 1 times: the same pixels as the per-pixel
             * x / s, y / s loop it replaces (~8 ms of GS-worker time for a whole-frame load at scale 2) */
            const size_t ws = (size_t)w * (size_t)s;
            for (int y = 0; y < h; y++) {
                uint32_t *row = px_tmp.data() + (size_t)y * (size_t)s * ws;
                const uint32_t *sp = px + (size_t)y * (size_t)w;
                for (int x = 0; x < w; x++)
                    for (int k = 0; k < s; k++) row[(size_t)x * (size_t)s + (size_t)k] = sp[x];
                for (int k = 1; k < s; k++) memcpy(row + (size_t)k * ws, row, ws * 4u);
            }
            src = px_tmp.data();
        }
        D3D11_BOX b = { (UINT)(r.x0 * s), (UINT)(r.y0 * s), 0, (UINT)(r.x1 * s), (UINT)(r.y1 * s), 1 };
        size_t q0 = prof ? pts() : 0;
        ctx->UpdateSubresource(t.tex, 0, &b, src, (UINT)(w * s * 4), 0);
        if (prof) pev_add(PC_LOAD, q0, (double)w * h);
        return true;
    }

#if NR_IMG
    void rt_writeback(int id, uint32_t bp, uint32_t bw, int psm, const GpuRect &r) override
    {
        op_tag(FT_WB);   /* (lane ftime) */
        Target &t = targets[id];
        unbind_all();
        /* (lane vkdirect) the twin holds the newer depth and is shader-readable: read it, no copy */
        ID3D11ShaderResourceView *zsrc = NULL;
        if (zwb_env == -2) { const char *e = getenv("RG_NR_ZWB"); zwb_env = e ? (atoi(e) != 0) : -1; }
        if (t.depth && t.zst == 2 && t.ztex && (zwb_env >= 0 ? zwb_env != 0 : direct_hint != 0)) {
            if (!t.zsrv) {
                D3D11_TEXTURE2D_DESC td;
                t.ztex->GetDesc(&td);
                if (td.BindFlags & D3D11_BIND_SHADER_RESOURCE) {
                    D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
                    sd.Format = DXGI_FORMAT_R32_FLOAT;
                    sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                    sd.Texture2D.MipLevels = 1;
                    if (FAILED(dev->CreateShaderResourceView(t.ztex, &sd, &t.zsrv))) t.zsrv = NULL;
                }
            }
            zsrc = t.zsrv;
        }
        if (zsrc) n_z_wb++;
        else zsync(t);
        uint32_t u[8][4] = {};
        u[0][0] = bp; u[0][1] = bw; u[0][2] = (uint32_t)psm; u[0][3] = (uint32_t)scale;
        u[1][0] = (uint32_t)r.x0; u[1][1] = (uint32_t)r.y0;
        u[1][2] = (uint32_t)(r.x1 - r.x0); u[1][3] = (uint32_t)(r.y1 - r.y0);
        util_cb(u);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ctx->CSSetUnorderedAccessViews(0, 1, &mem_uav, NULL);
        if (t.depth) {
            ctx->CSSetShaderResources(1, 1, zsrc ? &zsrc : &t.srv);
            ctx->CSSetShader(cs_wb_depth, NULL, 0);
        } else {
            ctx->CSSetShaderResources(0, 1, &t.srv);
            ctx->CSSetShader(cs_wb_color, NULL, 0);
        }
        size_t q0 = prof ? pts() : 0;
        ctx->Dispatch((UINT)(r.x1 - r.x0 + 7) / 8, (UINT)(r.y1 - r.y0 + 7) / 8, 1);
        if (prof) pev_add(PC_WB, q0, (double)(r.x1 - r.x0) * (r.y1 - r.y0));
        unbind_all();
        ctx->CSSetShader(NULL, NULL, 0);
    }
#endif

#if NR_IMG
    int reint_cs = -1;
    uint64_t n_reint_cs = 0;
    bool rt_reinterpret(int dst, uint32_t dbp, uint32_t dbw, int dpsm, const GpuRect &dr, int src, uint32_t sbp, uint32_t sbw,
                        int spsm, const GpuRect &sr) override
    {
        op_tag(FT_LOAD);   /* (lane ftime) */
        if (dst == src || dst < 0 || src < 0 || (size_t)dst >= targets.size() || (size_t)src >= targets.size() ||
            !targets[dst].used || !targets[src].used || targets[dst].depth || targets[src].depth)
            return false;
        Target &d = targets[dst], &s = targets[src];
        if (sr.x0 < 0 || sr.y0 < 0 || sr.x1 > s.w || sr.y1 > s.h || sr.x1 <= sr.x0 || sr.y1 <= sr.y0 || dr.x0 < 0 ||
            dr.y0 < 0 || dr.x1 > d.w || dr.y1 > d.h || dr.x1 <= dr.x0 || dr.y1 <= dr.y0)
            return false;
        if (!scr) {
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = GS_VRAM_BYTES;
            bd.Usage = D3D11_USAGE_DEFAULT;
            bd.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
            bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
            if (FAILED(dev->CreateBuffer(&bd, NULL, &scr))) return false;
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = DXGI_FORMAT_R32_TYPELESS;
            sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
            sd.BufferEx.NumElements = GS_VRAM_BYTES / 4;
            sd.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
            ud.Format = DXGI_FORMAT_R32_TYPELESS;
            ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
            ud.Buffer.NumElements = GS_VRAM_BYTES / 4;
            ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
            if (FAILED(dev->CreateShaderResourceView(scr, &sd, &scr_srv)) || FAILED(dev->CreateUnorderedAccessView(scr, &ud, &scr_uav))) {
                REL(scr_srv); REL(scr_uav); REL(scr);
                return false;
            }
        }
        unbind_all();
        if (reint_cs < 0) { const char *e = getenv("RG_NR_REINT_CS"); reint_cs = !(e && e[0] == '0'); }   /* (0: the pixel-shader loads, control) */
        /* bytes the source does not cover (CT24's high byte, pixels outside sr) as local memory has them */
        ctx->CopyResource(scr, mem);
        for (int py = 0; py < scale; py++)
            for (int px = 0; px < scale; px++) {
                uint32_t u[8][4] = {};
                u[0][0] = sbp; u[0][1] = sbw; u[0][2] = (uint32_t)spsm; u[0][3] = (uint32_t)scale;
                u[1][0] = (uint32_t)sr.x0; u[1][1] = (uint32_t)sr.y0;
                u[1][2] = (uint32_t)(sr.x1 - sr.x0); u[1][3] = (uint32_t)(sr.y1 - sr.y0);
                u[2][0] = (uint32_t)px; u[2][1] = (uint32_t)py; u[2][2] = 1;
                util_cb(u);
                ctx->CSSetConstantBuffers(0, 1, &cb_util);
                ctx->CSSetUnorderedAccessViews(0, 1, &scr_uav, NULL);
                ctx->CSSetShaderResources(0, 1, &s.srv);
                ctx->CSSetShader(cs_wb_color, NULL, 0);
                ctx->Dispatch((UINT)(sr.x1 - sr.x0 + 7) / 8, (UINT)(sr.y1 - sr.y0 + 7) / 8, 1);
                unbind_all();
                ctx->CSSetShader(NULL, NULL, 0);
                uint32_t v[8][4] = {};
                v[0][0] = dbp; v[0][1] = dbw; v[0][2] = (uint32_t)dpsm; v[0][3] = (uint32_t)scale;
                v[1][0] = (uint32_t)px; v[1][1] = (uint32_t)py; v[1][2] = 1;
                if (reint_cs && d.uav && cs_load_phase) {
                    /* one thread per native pixel of dr (CS_load_phase) instead of a pixel shader
                     * over all of dr at the internal resolution discarding all phases but one */
                    v[1][2] = 0;
                    v[2][0] = (uint32_t)dr.x0; v[2][1] = (uint32_t)dr.y0;
                    v[2][2] = (uint32_t)(dr.x1 - dr.x0); v[2][3] = (uint32_t)(dr.y1 - dr.y0);
                    util_cb(v);
                    ctx->CSSetConstantBuffers(0, 1, &cb_util);
                    ctx->CSSetShaderResources(0, 1, &scr_srv);
                    ctx->CSSetUnorderedAccessViews(0, 1, &d.uav, NULL);
                    ctx->CSSetShader(cs_load_phase, NULL, 0);
                    ctx->Dispatch((UINT)(dr.x1 - dr.x0 + 7) / 8, (UINT)(dr.y1 - dr.y0 + 7) / 8, 1);
                    unbind_all();
                    ctx->CSSetShader(NULL, NULL, 0);
                    n_reint_cs++;
                    continue;
                }
                util_cb(v);
                ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                ctx->IASetInputLayout(NULL);
                ctx->VSSetShader(vs_quad, NULL, 0);
                ctx->RSSetState(rs);
                set_viewport(d.w * scale, d.h * scale);
                set_scissor(dr);
                ctx->PSSetConstantBuffers(0, 1, &cb_util);
                ctx->PSSetShaderResources(0, 1, &scr_srv);
                ctx->OMSetRenderTargets(1, &d.rtv, NULL);
                ctx->OMSetBlendState(bs[15], NULL, 0xFFFFFFFF);
                ctx->OMSetDepthStencilState(ds[GZ_OFF][0], 0);
                ctx->PSSetShader(ps_load_color, NULL, 0);
                ctx->Draw(3, 0);
                unbind_all();
            }
        return true;
    }
#endif

    bool rt_copy(int dst, int dx, int dy, int src, const GpuRect &sr) override
    {
        op_tag(FT_COPY);   /* (lane ftime) */
        if (dst == src || dst < 0 || src < 0 || (size_t)dst >= targets.size() || (size_t)src >= targets.size() ||
            !targets[dst].used || !targets[src].used)
            return false;
        Target &d = targets[dst], &s = targets[src];
        if (d.depth != s.depth || (d.depth && !zrov_ok)) return false;   /* (as rt_resize copies) */
        if (sr.x0 < 0 || sr.y0 < 0 || sr.x1 > s.w || sr.y1 > s.h || sr.x1 <= sr.x0 || sr.y1 <= sr.y0 || dx < 0 ||
            dy < 0 || dx + (sr.x1 - sr.x0) > d.w || dy + (sr.y1 - sr.y0) > d.h)
            return false;
        unbind_all();
        zsync(s);
        zsync(d);
        zwrote(d);
        D3D11_BOX b = { (UINT)(sr.x0 * scale), (UINT)(sr.y0 * scale), 0, (UINT)(sr.x1 * scale), (UINT)(sr.y1 * scale), 1 };
        ctx->CopySubresourceRegion(d.tex, 0, (UINT)(dx * scale), (UINT)(dy * scale), 0, s.tex, 0, &b);
        tag_bytes += 8.0 * (double)(sr.x1 - sr.x0) * (sr.y1 - sr.y0) * scale * scale;
        return true;
    }

    int rt_read(int id, const GpuRect &r, uint32_t *out) override
    {
        ft_tag(FT_WB);   /* (lane ftime) a read: no op_gen step */
        if (id < 0 || (size_t)id >= targets.size() || !targets[id].used || targets[id].depth)
            return -1;
        Target &t = targets[id];
        int W = (r.x1 - r.x0) * scale, H = (r.y1 - r.y0) * scale;
        if (W <= 0 || H <= 0) return -1;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = (UINT)W; td.Height = (UINT)H;
        td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ID3D11Texture2D *st = NULL;
        if (FAILED(dev->CreateTexture2D(&td, NULL, &st))) return -1;
        D3D11_BOX b = { (UINT)(r.x0 * scale), (UINT)(r.y0 * scale), 0,
                        (UINT)(r.x1 * scale), (UINT)(r.y1 * scale), 1 };
        ctx->CopySubresourceRegion(st, 0, 0, 0, 0, t.tex, 0, &b);
        D3D11_MAPPED_SUBRESOURCE m;
        int rc = -1;
        if (SUCCEEDED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
            for (int y = 0; y < H; y++)
                memcpy(out + (size_t)y * W, (const uint8_t *)m.pData + (size_t)y * m.RowPitch,
                       (size_t)W * 4);
            ctx->Unmap(st, 0);
            rc = 0;
        }
        st->Release();
        return rc;
    }

    /* --------------------------------------------------------- drawing */
    void set_clut(const GpuClutCB &c) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        ctx->UpdateSubresource(cb_clut, 0, NULL, &c, 0, 0);
    }
    /* the words (two cells each) whose own[] is 0; the others hold a GPU-side load */
    void set_clut_part(const GpuClutCB &c, const uint8_t *own) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        const uint32_t *w = &c.c[0][0];
        for (uint32_t i = 0; i < 256;) {
            if (own[i]) { i++; continue; }
            uint32_t e = i;
            while (e < 256 && !own[e]) e++;
            D3D11_BOX b = { i * 4u, 0, 0, e * 4u, 1, 1 };
            ctx->UpdateSubresource(cb_clut, 0, &b, w + i, 0, 0);
            i = e;
        }
    }
    bool clut_load_gpu(const uint32_t u[3][4]) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
#if NR_IMG
        if (!cs_clut || !clut_uav) return false;
#else
        if (!cs_st_pal || !clut_uav) return false;
#endif
#if NR_IMG
        const bool st = (store_rd & SR_PAL) && st_uav;
#else
        const bool st = true;
#endif   /* (gsm stage B) through the store */
        if (st) spre();
        unbind_all();
        uint32_t uu[8][4] = {};
        memcpy(uu, u, 3 * 16);
        util_cb(uu);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ID3D11UnorderedAccessView *uavs[2] = { IMGSEL(st, NULL, mem_uav), clut_uav };
        ctx->CSSetUnorderedAccessViews(0, 2, uavs, NULL);
        if (st) ctx->CSSetUnorderedAccessViews(6, 1, &st_uav, NULL);
        ctx->CSSetShader(IMGSEL(st, cs_st_pal, cs_clut), NULL, 0);
        ctx->Dispatch(4, 1, 1);
        ID3D11UnorderedAccessView *nu[2] = {};
        ctx->CSSetUnorderedAccessViews(0, 2, nu, NULL);
        if (st) ctx->CSSetUnorderedAccessViews(6, 1, nu, NULL);
        ctx->CSSetShader(NULL, NULL, 0);
        return true;
    }
    /* local->local copy (docs/NATIVE-RENDER.md "Checkpoint 10"): the source pixels into l2l_buf,
     * then written at the destination (both in the mirror: the copy reads the source as it was).
     * u: (sbp, sbw, spsm, sx) (sy, w, h, dbp) (dbw, dpsm, dx, dy) */
#if NR_IMG
    bool mem_copy(const uint32_t u[3][4]) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        if (!cs_l2l_read || !cs_l2l_write) return false;
        uint32_t n = u[1][1] * u[1][2];
        if (!n || n > (1u << 22)) return false;
        if (!l2l_buf) {
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = (1u << 22) * 4u;
            bd.Usage = D3D11_USAGE_DEFAULT;
            bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
            if (FAILED(dev->CreateBuffer(&bd, NULL, &l2l_buf))) return false;
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
            ud.Format = DXGI_FORMAT_R32_UINT;
            ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
            ud.Buffer.NumElements = 1u << 22;
            if (FAILED(dev->CreateUnorderedAccessView(l2l_buf, &ud, &l2l_uav))) return false;
        }
        unbind_all();
        uint32_t uu[8][4] = {};
        memcpy(uu, u, 3 * 16);
        util_cb(uu);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ID3D11UnorderedAccessView *uavs[3] = { mem_uav, NULL, l2l_uav };
        ctx->CSSetUnorderedAccessViews(0, 3, uavs, NULL);
        ctx->CSSetShader(cs_l2l_read, NULL, 0);
        ctx->Dispatch((u[1][1] + 7) / 8, (u[1][2] + 7) / 8, 1);
        ctx->CSSetShader(cs_l2l_write, NULL, 0);
        ctx->Dispatch((u[1][1] + 7) / 8, (u[1][2] + 7) / 8, 1);
        ID3D11UnorderedAccessView *nu[3] = {};
        ctx->CSSetUnorderedAccessViews(0, 3, nu, NULL);
        ctx->CSSetShader(NULL, NULL, 0);
        return true;
    }
#endif

#if NR_IMG
    bool mem_xfer_batch(const uint8_t *bytes, uint32_t nbytes, const uint32_t *desc, uint32_t ndesc, uint32_t npx) override
    {
        op_tag(FT_MEM);   /* (lane ftime) */
        if (!cs_xfer || !merge_srv || !ndesc || !npx || nbytes > XFER_BYTES || ndesc > XFER_DESCS) return false;
        if (!xdesc_buf) {
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = XFER_DESCS * 32u;
            bd.Usage = D3D11_USAGE_DEFAULT;
            bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
            if (FAILED(dev->CreateBuffer(&bd, NULL, &xdesc_buf))) return false;
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = DXGI_FORMAT_R32_TYPELESS;
            sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
            sd.BufferEx.NumElements = XFER_DESCS * 8u;
            sd.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
            if (FAILED(dev->CreateShaderResourceView(xdesc_buf, &sd, &xdesc_srv))) return false;
        }
        uint32_t nb = (nbytes + 15u) & ~15u;
        D3D11_BOX b = { 0, 0, 0, nb ? nb : 16u, 1, 1 };
        ctx->UpdateSubresource(merge_buf, 0, &b, bytes, nb, nb);
        D3D11_BOX db = { 0, 0, 0, ndesc * 32u, 1, 1 };
        ctx->UpdateSubresource(xdesc_buf, 0, &db, desc, ndesc * 32u, ndesc * 32u);
        unbind_all();
        uint32_t uu[8][4] = {};
        uu[0][0] = ndesc;
        uu[0][1] = npx;
        util_cb(uu);
        ctx->CSSetConstantBuffers(0, 1, &cb_util);
        ctx->CSSetUnorderedAccessViews(0, 1, &mem_uav, NULL);
        ID3D11ShaderResourceView *srvs[2] = { merge_srv, xdesc_srv };
        ctx->CSSetShaderResources(2, 2, srvs);
        ctx->CSSetShader(cs_xfer, NULL, 0);
        uint32_t groups = (npx + 63u) / 64u;
        ctx->Dispatch(groups < 32768u ? groups : 32768u, (groups + 32767u) / 32768u, 1);
        ID3D11ShaderResourceView *nul[2] = {};
        ctx->CSSetShaderResources(2, 2, nul);
        ID3D11UnorderedAccessView *nu = NULL;
        ctx->CSSetUnorderedAccessViews(0, 1, &nu, NULL);
        ctx->CSSetShader(NULL, NULL, 0);
        return true;
    }
#endif

    bool clut_read(GpuClutCB *out) override
    {
        ft_tag(FT_WB);   /* (lane ftime) a read: no op_gen step */
        if (!clut_stage) return false;
        ctx->CopyResource(clut_stage, cb_clut);
        D3D11_MAPPED_SUBRESOURCE ms;
        if (FAILED(ctx->Map(clut_stage, 0, D3D11_MAP_READ, 0, &ms))) return false;
        memcpy(out, ms.pData, sizeof *out);
        ctx->Unmap(clut_stage, 0);
        return true;
    }

    void ensure_snapshot(Target &t)
    {
        if (t.snap) return;
        D3D11_TEXTURE2D_DESC td;
        t.tex->GetDesc(&td);
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&td, NULL, &t.snap))) return;
        dev->CreateShaderResourceView(t.snap, &srv_unorm, &t.snap_srv);
    }

    /* copy the native rect r of target t into its snapshot (same place) */
    void snapshot_rect(Target &t, const GpuRect &r)
    {
        op_tag(FT_SNAP);   /* (lane ftime) */
        ensure_snapshot(t);
        int x0 = r.x0 < 0 ? 0 : r.x0, y0 = r.y0 < 0 ? 0 : r.y0;
        int x1 = r.x1 > t.w ? t.w : r.x1, y1 = r.y1 > t.h ? t.h : r.y1;
        if (x1 > x0 && y1 > y0 && t.snap) {
            D3D11_BOX b = { (UINT)(x0 * scale), (UINT)(y0 * scale), 0,
                            (UINT)(x1 * scale), (UINT)(y1 * scale), 1 };
            ctx->CopySubresourceRegion(t.snap, 0, b.left, b.top, 0, t.tex, 0, &b);
        }
    }

#if NR_IMG
    void draw(const GpuDraw &g) override
    {
        op_tag(FT_IM);   /* (lane ftime) */
#if NR_EXACT
        Target &ct = targets[g.color_rt];
        Target *zt = g.depth_rt >= 0 ? &targets[g.depth_rt] : NULL;
        const bool rov = g.rov && rov_ok && ct.uav;
        if (zt) { zsync(*zt); zwrote(*zt); }
        if (g.tex_rt >= 0) zsync(targets[g.tex_rt]);
        /* both snapshots hold the pre-draw contents, so they share one
         * texture (blending reads the box, texturing the texel rect).
         * Copies need nothing unbound. */
        size_t qs = prof && ((g.need_dst && !rov) || (g.tex_rt >= 0 && g.tex_snap)) ? pts() : (size_t)-1;
        if (g.need_dst && !rov) snapshot_rect(ct, g.dst);
        if (g.tex_rt >= 0 && g.tex_snap) snapshot_rect(ct, g.tex_rect);
        if (qs != (size_t)-1) pev_add(PC_SNAP, qs, 0);
        /* decoded texture: a cached copy, or decode now */
        GpuDrawCB cbx = g.cb;
        ID3D11ShaderResourceView *dsrv = NULL;
        ID3D11Resource *dres = NULL;
        int pcat = (rov ? 1 : 0) | (g.tex_rt >= 0 ? 2 : 0) | (g.ntris ? 8 : 0) | ((g.cb.d[0][3] & GF_TME) ? 16 : 0);
        if (g.dec) {
            size_t q0 = prof ? pts() : 0;
            uint64_t nd = n_decodes;
            DecTex *e = dec_get(g);
            if (prof && n_decodes != nd)
                pev_add(PC_DECODE, q0, (double)(g.dec_rect.x1 - g.dec_rect.x0) * (g.dec_rect.y1 - g.dec_rect.y0));
            if (e) pcat |= 4;
            if (e) {
                dsrv = e->srv;
                dres = e->tex;
                cbx.d[3][3] |= GD_DECODED;
                cbx.d[10][2] = (uint32_t)g.dec_rect.x0 | ((uint32_t)g.dec_rect.y0 << 16);
                cbx.d[10][3] = (uint32_t)g.dec_rect.x1 | ((uint32_t)g.dec_rect.y1 << 16);
            }
        }
        /* vertices and triangles: rings, NO_OVERWRITE until they wrap */
        D3D11_MAPPED_SUBRESOURCE m;
        uint32_t n = g.nverts > MAX_VERTS ? MAX_VERTS : g.nverts;
        uint32_t tbase = 0;
        if (g.ntris && tri_buf) {
            uint32_t nt = g.ntris > MAX_VERTS / 3 + 1 ? MAX_VERTS / 3 + 1 : g.ntris;
            D3D11_MAP mm = D3D11_MAP_WRITE_DISCARD;
            if (tri_ring && tri_pos + nt <= MAX_VERTS / 3 + 1) mm = D3D11_MAP_WRITE_NO_OVERWRITE;
            else tri_pos = 0;
            if (FAILED(ctx->Map(tri_buf, 0, mm, 0, &m))) return;
            memcpy((GpuTri *)m.pData + tri_pos, g.tris, nt * sizeof(GpuTri));
            ctx->Unmap(tri_buf, 0);
            tbase = tri_pos;
            tri_pos += nt;
        }
        {
            D3D11_MAP mm = D3D11_MAP_WRITE_NO_OVERWRITE;
            if (vb_pos + n > MAX_VERTS) { mm = D3D11_MAP_WRITE_DISCARD; vb_pos = 0; }
            if (FAILED(ctx->Map(vb, 0, mm, 0, &m))) return;
            GpuVertex *dstv = (GpuVertex *)m.pData + vb_pos;
            if (!tbase) {
                memcpy(dstv, g.verts, n * sizeof(GpuVertex));
            } else {
                /* exact primitives index their GpuTri: rebase into the ring
                 * (indices stay below 2^24, exact as floats) */
                vtmp.assign(g.verts, g.verts + n);
                for (uint32_t i = 0; i < n; i++)
                    if (vtmp[i].vflags & 64) vtmp[i].spr_u0 += (float)tbase;
                memcpy(dstv, vtmp.data(), n * sizeof(GpuVertex));
            }
            ctx->Unmap(vb, 0);
        }
        uint32_t vstart = vb_pos;
        vb_pos += n;
        if (!sh.pipe) {
            UINT stride = sizeof(GpuVertex), off = 0;
            ctx->IASetVertexBuffers(0, 1, &vb, &stride, &off);
            ctx->IASetInputLayout(layout);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->VSSetShader(vs_main, NULL, 0);
            ctx->VSSetConstantBuffers(0, 1, &cb_draw);
            ctx->PSSetConstantBuffers(0, 1, &cb_draw);
            ctx->RSSetState(rs);
            sh.pipe = true;
        }
        const bool zr = zt && zrov_ok;   /* depth through its ordered view */
        ID3D11PixelShader *ps = zr ? (g.ntris ? (rov ? ps_rov_z : ps_main_z) : (rov ? ps_rov_fz : ps_main_fz))
                                   : (g.ntris ? (rov ? ps_rov : ps_main) : (rov ? ps_rov_f : ps_main_f));
        if (g.ntris && exact_ok && !(g.cb.d[0][3] & GF_TME) && ps_xn[rov ? 1 : 0][zr ? 1 : 0])
            ps = ps_xn[rov ? 1 : 0][zr ? 1 : 0];
        if (sh.ps != ps) { ctx->PSSetShader(ps, NULL, 0); sh.ps = ps; }
        if (sh.vp_w != g.vp_w * scale || sh.vp_h != g.vp_h * scale) {
            set_viewport(g.vp_w * scale, g.vp_h * scale);
            sh.vp_w = g.vp_w * scale; sh.vp_h = g.vp_h * scale;
        }
        {
            D3D11_RECT rc = { g.scissor.x0 * scale, g.scissor.y0 * scale, g.scissor.x1 * scale,
                              g.scissor.y1 * scale };
            if (memcmp(&rc, &sh.sc, sizeof rc)) { ctx->RSSetScissorRects(1, &rc); sh.sc = rc; }
        }
        /* outputs first: an input view of a texture that becomes an output
         * would otherwise be unbound by the runtime behind the shadow */
        ID3D11RenderTargetView *rtv = rov ? NULL : ct.rtv;
        ID3D11DepthStencilView *dsv = zt && !zr ? zt->dsv : NULL;
        ID3D11UnorderedAccessView *uav = rov ? ct.uav : NULL;
        ID3D11UnorderedAccessView *zuav = zr ? zt->uav : NULL;
        if (rtv != sh.rtv || dsv != sh.dsv || uav != sh.uav || zuav != sh.zuav) {
            ID3D11ShaderResourceView *nul = NULL;
            for (int i = 0; i < 7; i++)
                if (sh.srv[i] && (sh.srv_res[i] == ct.tex || (zt && sh.srv_res[i] == zt->tex))) {
                    ctx->PSSetShaderResources((UINT)i, 1, &nul);
                    sh.srv[i] = NULL; sh.srv_res[i] = NULL;
                }
            if (uav || zuav || sh.uav || sh.zuav) {
                /* u1: the colour target's ordered view, u2: the depth target's */
                ID3D11UnorderedAccessView *uv[2] = { uav, zuav };
                ctx->OMSetRenderTargetsAndUnorderedAccessViews(1, &rtv, dsv, 1, 2, uv, NULL);
            } else {
                ctx->OMSetRenderTargets(1, &rtv, dsv);
            }
            sh.rtv = rtv; sh.dsv = dsv; sh.uav = uav; sh.zuav = zuav;
        }
        ID3D11ShaderResourceView *srv[7] = { mem_srv, g.need_dst && !rov ? ct.snap_srv : NULL, NULL, NULL,
                                             g.ntris ? tri_srv : NULL, clut_srv, dsrv };
        ID3D11Resource *sres[7] = { mem, g.need_dst && !rov ? ct.snap : NULL, NULL, NULL,
                                    g.ntris ? tri_buf : NULL, cb_clut, dres };
        if (g.tex_rt >= 0) {
            /* direct sampling: colour targets at t2, depth targets at t3 */
            Target &st = targets[g.tex_rt];
            int slot = st.depth ? 3 : 2;
            srv[slot] = g.tex_snap ? ct.snap_srv : st.srv;
            sres[slot] = g.tex_snap ? ct.snap : st.tex;
        }
        {
            int lo = 7, hi = -1;
            for (int i = 0; i < 7; i++)
                if (srv[i] != sh.srv[i]) { if (i < lo) lo = i; hi = i; }
            if (hi >= lo) ctx->PSSetShaderResources((UINT)lo, (UINT)(hi - lo + 1), srv + lo);
            for (int i = 0; i < 7; i++) { sh.srv[i] = srv[i]; sh.srv_res[i] = sres[i]; }
        }
        if (rov) {
            /* one draw: both alpha-test passes are resolved per pixel in the
             * shader (ROVCTL); a depth target only with a test that always
             * passes and one Z write mask (the core checks) */
            if (zr) {
                uint32_t zc = (uint32_t)g.zfunc;
                for (int p = 0; p < g.npass; p++)
                    if (g.pass[p].zwrite) zc |= g.pass[p].failpass ? 8u : 4u;
                cbx.d[11][2] = zc;
            }
            put_cb(cbx);
            set_om_state(bs[0], ds[zt && !zr ? g.zfunc : GZ_OFF][zt && !zr && g.pass[0].zwrite ? 1 : 0]);
            size_t q0 = prof ? pts() : 0;
            ctx->Draw(n, vstart);
            if (prof) pev_add(pcat, q0, (double)(g.dst.x1 - g.dst.x0) * (g.dst.y1 - g.dst.y0) * scale * scale);
            return;
        }
        for (int p = 0; p < g.npass; p++) {
            GpuDrawCB cb = cbx;
            if (g.pass[p].failpass) cb.d[0][3] |= GF_FAILPASS;
            if (zr) cb.d[11][2] = (uint32_t)g.zfunc | (g.pass[p].zwrite ? 4u : 0u);
            put_cb(cb);
            set_om_state(bs[g.pass[p].cmask & 15],
                         ds[zt && !zr ? g.zfunc : GZ_OFF][zt && !zr && g.pass[p].zwrite ? 1 : 0]);
            size_t q0 = prof ? pts() : 0;
            ctx->Draw(n, vstart);
            if (prof) pev_add(pcat, q0, (double)(g.dst.x1 - g.dst.x0) * (g.dst.y1 - g.dst.y0) * scale * scale);
        }
#else
        (void)g;   /* (native-only: no GS-exact draw path) */
#endif
    }
#endif

    /* ------------------------------------------------ native draws
     * docs/NATIVE-RENDER.md: model meshes with their own pipeline
     * (nr_draw.hlsl) into the core's render targets.  Hardware depth (DSV),
     * blend and cull state, a hardware-sampled decoded texture. */
    bool nr_ok = false;
    ID3D11VertexShader *vs_nr = NULL, *vs_im = NULL;
    ID3D11GeometryShader *gs_nr = NULL;   /* the VU clipper (nr_draw.hlsl GS_nr) */
    ID3D11PixelShader *ps_nr = NULL, *ps_nr_z = NULL, *ps_nr_c = NULL, *ps_nr_cz = NULL, *ps_nr_zd = NULL;
    /* colour-view draws whose primitives cover disjoint pixels: the same back end through plain
     * (unordered) views, no interlock ($RG_NR_CPLAIN, default 0 until gated) */
    ID3D11PixelShader *ps_nr_cu = NULL, *ps_nr_czu = NULL;
    /* graphics.pipeline = direct (GpuNrDraw.direct): immediate draws, without / with the depth twin */
    ID3D11PixelShader *ps_nr_d = NULL, *ps_nr_dzd = NULL;
    /* (lane imovd 2026-11-26) $RG_NR_IMLEAN=1: an immediate output-merger draw whose flags select none of the
     * removed paths runs a lean PS_nr variant (nr_draw.hlsl NR_IMLEAN; NR_IMNOTEX untextured); [k][zd] */
    enum { NRI_N = 5 };
    ID3D11PixelShader *ps_nri[NRI_N][6] = {};   /* [variant][0 om, 1 om twin, 2 direct, 3 direct twin, 4 om twin NR_ZEARLY, 5 direct twin NR_ZEARLY (lane imclear)] */
    const uint32_t nri_off[NRI_N] = { 0x1C00D901u, 0x1C00D900u, 0x1C009900u, 0x1C00C100u, 0x1800D900u };   /* nr_draw.hlsl NR_IMOFF of each (CMakeLists) */
    int imlean_on = -1;
    uint64_t n_imlean[NRI_N] = {};
    uint64_t n_direct = 0, n_direct_pass2 = 0, n_direct_twice = 0, n_direct_pass3 = 0;
    int cplain_on = -1;
    uint64_t n_cplain = 0, n_om_uav_switch = 0;
    ID3D11Texture2D *nb_last_rtv_tex = NULL, *nb_last_uav_tex = NULL;
    std::vector<float> dj_box;
    /* do the draw's primitives cover disjoint pixels?  Two triangles with the same bounding box
     * are one sprite (they share the diagonal, which the rasterizer gives to one of them); units
     * whose boxes are separated (sprites: may touch, the right / bottom edge is exclusive;
     * triangles: a gap) cannot share a pixel centre.  Coordinates are the GS window units the
     * vertex shader maps linearly. */
    bool im_disjoint(const GpuImVtx *v, uint32_t n)
    {
        uint32_t nt = n / 3;
        if (nt < 2) return true;
        if (nt > 1024) return false;
        dj_box.clear();
        for (uint32_t t = 0; t < nt; t++) {
            const GpuImVtx *p = v + t * 3;
            float x0 = p[0].x, x1 = p[0].x, y0 = p[0].y, y1 = p[0].y;
            for (int j = 1; j < 3; j++) {
                x0 = p[j].x < x0 ? p[j].x : x0; x1 = p[j].x > x1 ? p[j].x : x1;
                y0 = p[j].y < y0 ? p[j].y : y0; y1 = p[j].y > y1 ? p[j].y : y1;
            }
            /* a corner triangle: its vertices are 3 distinct corners of its box; miss = the 4th */
            int seen = 0, miss = -1;
            for (int j = 0; j < 3; j++) {
                bool cx = p[j].x == x0 || p[j].x == x1, cy = p[j].y == y0 || p[j].y == y1;
                if (!cx || !cy) { seen = -1; break; }
                seen |= 1 << ((p[j].x == x1 ? 1 : 0) | (p[j].y == y1 ? 2 : 0));
            }
            if (seen > 0 && x1 > x0 && y1 > y0 && __builtin_popcount((unsigned)seen) == 3)
                for (int c = 0; c < 4; c++) if (!(seen & (1 << c))) miss = c;
            size_t k = dj_box.size();
            if (k && miss >= 0 && dj_box[k - 1] == (float)(10 + (miss ^ 3)) && dj_box[k - 6] == x0 &&
                dj_box[k - 5] == x1 && dj_box[k - 4] == y0 && dj_box[k - 3] == y1) {
                dj_box[k - 1] = 2.0f;   /* the other half of a sprite (the opposite corner missing) */
                continue;
            }
            dj_box.push_back(x0); dj_box.push_back(x1); dj_box.push_back(y0); dj_box.push_back(y1);
            dj_box.push_back(0.0f);
            dj_box.push_back(miss >= 0 ? (float)(10 + miss) : 1.0f);
        }
        size_t nu = dj_box.size() / 6;
        for (size_t a = 0; a < nu; a++) {
            const float *A = &dj_box[a * 6];
            for (size_t b = a + 1; b < nu; b++) {
                const float *B = &dj_box[b * 6];
                bool sep = (A[5] == 2.0f && B[5] == 2.0f)
                               ? (A[1] <= B[0] || B[1] <= A[0] || A[3] <= B[2] || B[3] <= A[2])
                               : (A[1] < B[0] || B[1] < A[0] || A[3] < B[2] || B[3] < A[2]);
                if (!sep) return false;
            }
        }
        return true;
    }
    /* $RG_NR_ZDSV=0: native draws test depth through the depth target's ordered view (the old
     * path; a barrier between consecutive draws, no early depth test) */
    bool zdsv_on = false;
    uint64_t n_nd_clip = 0;   /* meshes drawn with GS_nr */
    uint64_t n_nd_zdsv = 0, n_z_in = 0, n_z_out = 0, n_rt_alloc = 0, n_crov_follow = 0, n_crov_same = 0;
    bool nb_last_crov = false, nb_cb_same = false;
    uint64_t n_crov_cbsame = 0;
    ID3D11ShaderResourceView *nb_last_srv = NULL;
    D3D11_RECT nb_last_sc = {};
    /* the twin of depth target t, current (created / copied from the target when stale) */
    ID3D11DepthStencilView *zt_dsv(Target &t)
    {
        if (!t.ztex) {
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)(t.w * scale);
            td.Height = (UINT)(t.h * scale);
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.Format = DXGI_FORMAT_R32_TYPELESS;
            td.BindFlags = twin_bind();   /* (lane vkdirect; was D3D11_BIND_DEPTH_STENCIL) */
            if (FAILED(dev->CreateTexture2D(&td, NULL, &t.ztex))) return NULL;
            D3D11_DEPTH_STENCIL_VIEW_DESC dd = {};
            dd.Format = DXGI_FORMAT_D32_FLOAT;
            dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            if (FAILED(dev->CreateDepthStencilView(t.ztex, &dd, &t.zdsv))) { REL(t.ztex); return NULL; }
            t.zst = 0;
        }
        if (t.zst == 0) {
            ctx->CopyResource(t.ztex, t.tex);
            t.zst = 1;
            n_z_in++;
            tag_bytes += 2.0 * (double)rt_bytes1(t);
        }
        return t.zdsv;
    }
    /* (lane direct 2026-11-13) whole depth-target copies (rt_clone / rt_put: the interpolated passes'
     * saved and restored depth) between the twins when the source's twin holds the newer depth: no
     * twin -> R32 copy of the source before it, no R32 -> twin copy of the destination at its next
     * draw (the destination's R32 copy is made when something reads it: zsync).  $RG_NR_ZCLONE=0/1;
     * unset: on while immediate draws come in direct mode (graphics.pipeline) */
    int zclone_env = -2, direct_hint = 0;
    /* (lane vkdirect 2026-11-14) $RG_NR_ZWB=0/1 (unset: on while draws come in direct mode): a depth
     * write-back (target -> local memory) reads the twin when it holds the newer depth, instead of
     * copying twin -> R32 first (town: every twin -> R32 copy of a direct-mode run was this one).  The
     * twin is shader-readable when it was created in direct mode (twin_bind) */
    int zwb_env = -2;
    uint64_t n_z_wb = 0;
    UINT twin_bind() const { return D3D11_BIND_DEPTH_STENCIL | (direct_hint ? D3D11_BIND_SHADER_RESOURCE : 0u); }
    uint64_t n_z_twin = 0;
    bool ztwin_copy(Target &d, Target &s)
    {
        if (zclone_env == -2) { const char *e = getenv("RG_NR_ZCLONE"); zclone_env = e ? (atoi(e) != 0) : -1; }
        if (!(zclone_env >= 0 ? zclone_env != 0 : direct_hint != 0)) return false;
        if (!zdsv_on || !s.depth || !d.depth || s.zst != 2 || !s.ztex || s.w != d.w || s.h != d.h) return false;
        op_tag(FT_TWIN);   /* (lane ftime) */
        if (!d.ztex) {
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)(d.w * scale);
            td.Height = (UINT)(d.h * scale);
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.Format = DXGI_FORMAT_R32_TYPELESS;
            td.BindFlags = twin_bind();   /* (lane vkdirect; was D3D11_BIND_DEPTH_STENCIL) */
            if (FAILED(dev->CreateTexture2D(&td, NULL, &d.ztex))) return false;
            D3D11_DEPTH_STENCIL_VIEW_DESC dd = {};
            dd.Format = DXGI_FORMAT_D32_FLOAT;
            dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            if (FAILED(dev->CreateDepthStencilView(d.ztex, &dd, &d.zdsv))) { REL(d.ztex); return false; }
        }
        if (ovd_on > 0) ovd_flush((int)(&d - targets.data()), 5);   /* (lane ovd) */
        ctx->CopyResource(d.ztex, s.ztex);
        d.zst = 2;
        n_z_twin++;
        tag_bytes += 2.0 * (double)rt_bytes1(s);
        return true;
    }
    /* target t about to be read (or partly written) by anything but a twin draw */
    struct { int line; uint64_t n; } z_out_site[16] = {};   /* (lane vkdirect, measurement) twin -> R32 copies by caller line */
    void zsync(Target &t, int site = __builtin_LINE())
    {
        if (t.zst == 2 && t.ztex) {
            op_tag(FT_TWIN);   /* (lane ftime) only a real copy: an empty segment would take the GPU time of the draw around it */
            ctx->CopyResource(t.tex, t.ztex);
            n_z_out++;
            for (auto &q : z_out_site) if (q.line == site || !q.line) { q.line = site; q.n++; break; }
            tag_bytes += 2.0 * (double)rt_bytes1(t);
        }
        if (t.zst == 2) t.zst = 1;
    }
    /* ... and written: the twin is stale */
    void zwrote(Target &t) { t.zst = 0; }
    ID3D11InputLayout *layout_nr = NULL, *layout_im = NULL;
    /* immediate primitives (gpu_nr_im_submit): a dynamic vertex ring, no depth bias */
    ID3D11Buffer *im_vb = NULL;
    uint32_t im_vb_bytes = 0, im_vb_off = 0;
    ID3D11RasterizerState *rs_im = NULL;
    ID3D11Buffer *cb_nr = NULL, *cb_nr_bones = NULL;
    ID3D11RasterizerState *rs_nr[3] = {};
    ID3D11RasterizerState *rs_nrzd[3] = {};   /* depth-twin draws (RG_NR_ZD_BIAS, measurement) */
    ID3D11SamplerState *smp_nr[2][2][2] = {};
    /* graphics.anisotropic: [log2(degree) - 1][clamp u][clamp v] (GpuNrDraw.aniso 2..16) */
    ID3D11SamplerState *smp_nr_an[4][2][2] = {};
    struct NrMeshBuf { ID3D11Buffer *vb = NULL, *ib = NULL; uint32_t nidx = 0; uint64_t used = 0; uint32_t bytes = 0; /* (cut3d4) vb + ib */ };
    std::unordered_map<uint32_t, NrMeshBuf> nr_mesh;
    uint64_t nr_clock = 0;
    struct NrTex { uint32_t key[8]; GpuRect rect; int valid; int tw, th; uint64_t used; uint64_t h;
                   ID3D11Texture2D *tex; ID3D11ShaderResourceView *srv; ID3D11UnorderedAccessView *uav;
                   int mips; /* (gfxquick) a full mip chain, regenerated after each decode */ };
    /* (gfxquick) $RG_NR_TEXMIPS=1: decoded textures get a mip chain (GenerateMips after each decode)
     * and the anisotropic samplers read it; default 0 = one level, as before
     * (docs/NATIVE-RENDER.md "Quick wins (2026-11-13, gfxquick)") */
    int tex_mips = -1;
    uint64_t n_tex_mipgen = 0;
    bool texmips_on()
    {
        if (tex_mips < 0) { const char *e = getenv("RG_NR_TEXMIPS"); tex_mips = e && e[0] == '1'; }
        return tex_mips > 0;
    }
    /* the native texture cache (docs/NATIVE-RENDER.md "Native texture cache"): up to
     * NR_TEX_MAX entries / nr_tex_budget bytes, found through nr_map (hash of key + rect),
     * least recently used evicted.  (Was a 512-entry list searched linearly: the battle's and
     * the town's working sets are larger, 88 % of the decodes were textures evicted earlier.) */
    enum { NR_TEX_MAX = 4096 };
    std::vector<NrTex> nr_tex;
    std::unordered_map<uint64_t, uint32_t> nr_map;
    size_t nr_tex_bytes = 0, nr_tex_budget = 0;
    /* HD texture replacements (GpuNrDraw.rep, docs/TEXTURES.md): uploaded once per NrRepImg id with
     * its mip chain, least recently used evicted past $RG_TEXREP_GPU_MB; sampled with mip-enabled
     * copies of the native samplers */
    /* staged uploads: at most nr_texrep_upload_budget() bytes per frame (rows of the mip levels in
     * order); the replacement is drawn once every level is up, the decoded texture until then */
    struct RepTex { ID3D11Texture2D *tex = NULL; ID3D11ShaderResourceView *srv = NULL; size_t bytes = 0; uint64_t used = 0;
                    int lvl = 0, row = 0; };
    std::unordered_map<uint64_t, RepTex> nr_rep;
    size_t nr_rep_bytes = 0, nr_rep_budget = 0;
    size_t rep_up_bytes = 0;   /* uploaded this frame */
    double rep_up_ms = 0;
    uint32_t rep_frame = 0;    /* (nr_texrep_frame: the field the counts are for) */
    NrTex nr_rep_tex = {};   /* (what nr_tex_get returns for a replacement: its view) */
    ID3D11SamplerState *smp_rep[2][2][2] = {}, *smp_rep_an[4][2][2] = {};
    void rep_frame_end()
    {
        if (rep_up_bytes) nr_texrep_upload(rep_up_ms, rep_up_bytes);
        rep_up_bytes = 0;
        rep_up_ms = 0;
    }
    void nr_rep_clear() override
    {
        for (auto &kv : nr_rep) { REL(kv.second.srv); REL(kv.second.tex); }
        nr_rep.clear();
        nr_rep_bytes = 0;
    }
    NrTex *nr_rep_get(const NrRepImg *im)
    {
        if (!nr_texrep_valid(im)) return NULL;   /* (a freed one: replayed draw after release / eviction) */
        if (nr_texrep_frame() != rep_frame) { rep_frame_end(); rep_frame = nr_texrep_frame(); }   /* (a new field: a new budget) */
        auto it = nr_rep.find(im->id);
        if (it == nr_rep.end()) {
            if (!im->px || im->levels < 1) return NULL;
            if (!nr_rep_budget) {
                const char *mb = getenv("RG_TEXREP_GPU_MB");
                nr_rep_budget = (size_t)(mb ? atol(mb) : (sizeof(void *) >= 8 ? 2048 : 512)) << 20;
            }
            while (nr_rep_bytes + im->bytes > nr_rep_budget && !nr_rep.empty()) {
                auto o = nr_rep.begin();
                for (auto j = nr_rep.begin(); j != nr_rep.end(); ++j) if (j->second.used < o->second.used) o = j;
                REL(o->second.srv); REL(o->second.tex);
                nr_rep_bytes -= o->second.bytes;
                nr_rep.erase(o);
            }
            size_t ub = nr_texrep_upload_budget();
            if (ub && rep_up_bytes >= ub) return NULL;   /* (this frame's uploads are done: the next frame) */
            auto t0 = std::chrono::steady_clock::now();
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)im->w; td.Height = (UINT)im->h;
            td.MipLevels = (UINT)im->levels; td.ArraySize = 1; td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.Usage = ub ? D3D11_USAGE_DEFAULT : D3D11_USAGE_IMMUTABLE;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA sd[NR_REP_MAX_LEVELS] = {};
            for (int l = 0; l < im->levels; l++) { sd[l].pSysMem = im->px + im->off[l]; sd[l].SysMemPitch = (UINT)im->lw[l] * 4u; }
            RepTex t;
            if (FAILED(dev->CreateTexture2D(&td, ub ? NULL : sd, &t.tex)) || FAILED(dev->CreateShaderResourceView(t.tex, NULL, &t.srv))) {
                REL(t.srv); REL(t.tex);
                return NULL;
            }
            if (!ub) { t.lvl = im->levels; rep_up_bytes += im->bytes; }   /* (whole: the hdtex behaviour) */
            rep_up_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            t.bytes = im->bytes;
            nr_rep_bytes += t.bytes;
            it = nr_rep.emplace(im->id, t).first;
            if (!smp_rep[0][0][0]) {
                for (int i = 0; i < 8; i++) {
                    D3D11_SAMPLER_DESC sm = {};
                    sm.Filter = (i >> 2) ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR;
                    sm.AddressU = ((i >> 1) & 1) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressV = (i & 1) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
                    sm.MaxLOD = D3D11_FLOAT32_MAX;
                    dev->CreateSamplerState(&sm, &smp_rep[i >> 2][(i >> 1) & 1][i & 1]);
                }
                for (int i = 0; i < 16; i++) {
                    D3D11_SAMPLER_DESC sm = {};
                    sm.Filter = D3D11_FILTER_ANISOTROPIC;
                    sm.MaxAnisotropy = 2u << (i >> 2);
                    sm.AddressU = ((i >> 1) & 1) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressV = (i & 1) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
                    sm.MaxLOD = D3D11_FLOAT32_MAX;
                    dev->CreateSamplerState(&sm, &smp_rep_an[i >> 2][(i >> 1) & 1][i & 1]);
                }
            }
        }
        RepTex &rt = it->second;
        if (rt.lvl < im->levels) {
            size_t ub = nr_texrep_upload_budget();
            if (ub && rep_up_bytes >= ub) return NULL;
            auto t0 = std::chrono::steady_clock::now();
            while (rt.lvl < im->levels && !(ub && rep_up_bytes >= ub)) {
                int lw = im->lw[rt.lvl], lh = im->lh[rt.lvl], rows = lh - rt.row;
                size_t left = ub ? ub - rep_up_bytes : (size_t)-1, rb = (size_t)lw * 4u;
                if ((size_t)rows * rb > left) rows = (int)(left / rb) > 0 ? (int)(left / rb) : 1;
                D3D11_BOX bx = { 0, (UINT)rt.row, 0, (UINT)lw, (UINT)(rt.row + rows), 1 };
                ctx->UpdateSubresource(rt.tex, D3D11CalcSubresource((UINT)rt.lvl, 0, (UINT)im->levels), &bx,
                                       im->px + im->off[rt.lvl] + (size_t)rt.row * lw, (UINT)rb, 0);
                rep_up_bytes += (size_t)rows * rb;
                rt.row += rows;
                if (rt.row >= lh) { rt.lvl++; rt.row = 0; }
            }
            rep_up_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (rt.lvl < im->levels) return NULL;   /* (the decoded texture until every level is up) */
        }
        it->second.used = ++nr_clock;
        nr_rep_tex.tex = it->second.tex;
        nr_rep_tex.srv = it->second.srv;
        nr_rep_tex.tw = im->w;
        nr_rep_tex.th = im->h;
        return &nr_rep_tex;
    }
    static uint64_t nr_hash(const uint32_t *key, const GpuRect &rc)
    {
        uint64_t h = 1469598103934665603ull;
        const uint8_t *p = (const uint8_t *)key;
        for (int i = 0; i < 32; i++) { h ^= p[i]; h *= 1099511628211ull; }
        p = (const uint8_t *)&rc;
        for (size_t i = 0; i < sizeof rc; i++) { h ^= p[i]; h *= 1099511628211ull; }
        return h;
    }
    NrTex *nr_find(const uint32_t *key, const GpuRect &rc, uint64_t h)
    {
        auto it = nr_map.find(h);
        if (it == nr_map.end()) return NULL;
        NrTex &e = nr_tex[it->second];
        if (e.valid && !memcmp(e.key, key, sizeof e.key) && !memcmp(&e.rect, &rc, sizeof rc)) return &e;
        return NULL;
    }
    std::unordered_map<uint32_t, ID3D11BlendState *> nr_bs;

    bool nr_init()
    {
        if (FAILED(dev->CreateVertexShader(g_VS_nr, sizeof g_VS_nr, NULL, &vs_nr))) return false;
        if (FAILED(dev->CreateGeometryShader(g_GS_nr, sizeof g_GS_nr, NULL, &gs_nr))) return false;
        if (FAILED(dev->CreatePixelShader(g_PS_nr, sizeof g_PS_nr, NULL, &ps_nr))) return false;
        if (zrov_ok && FAILED(dev->CreatePixelShader(g_PS_nr_z, sizeof g_PS_nr_z, NULL, &ps_nr_z))) return false;
        {
            const char *e = getenv("RG_NR_ZDSV");
            const char *pl = getenv("RG_NR_ZD_PLAIN");   /* measurement: SV_Depth, no early test */
            zdsv_on = zrov_ok && !(e && e[0] == '0') &&
                      SUCCEEDED(pl && pl[0] == '1' ? dev->CreatePixelShader(g_PS_nr_zdp, sizeof g_PS_nr_zdp, NULL, &ps_nr_zd)
                                                   : dev->CreatePixelShader(g_PS_nr_zd, sizeof g_PS_nr_zd, NULL, &ps_nr_zd));
        }
        if (rov_ok && FAILED(dev->CreatePixelShader(g_PS_nr_c, sizeof g_PS_nr_c, NULL, &ps_nr_c))) return false;
        if (rov_ok && zrov_ok && FAILED(dev->CreatePixelShader(g_PS_nr_cz, sizeof g_PS_nr_cz, NULL, &ps_nr_cz))) return false;
        dev->CreatePixelShader(g_PS_nr_d, sizeof g_PS_nr_d, NULL, &ps_nr_d);
        {   /* (lane imovd) */
            dev->CreatePixelShader(g_PS_nri_n, sizeof g_PS_nri_n, NULL, &ps_nri[0][0]);
            dev->CreatePixelShader(g_PS_nri_nzd, sizeof g_PS_nri_nzd, NULL, &ps_nri[0][1]);
            dev->CreatePixelShader(g_PS_nri_nd, sizeof g_PS_nri_nd, NULL, &ps_nri[0][2]);
            dev->CreatePixelShader(g_PS_nri_ndzd, sizeof g_PS_nri_ndzd, NULL, &ps_nri[0][3]);
            dev->CreatePixelShader(g_PS_nri_nze, sizeof g_PS_nri_nze, NULL, &ps_nri[0][4]);   /* (lane imclear) */
            dev->CreatePixelShader(g_PS_nri_ndze, sizeof g_PS_nri_ndze, NULL, &ps_nri[0][5]);
            dev->CreatePixelShader(g_PS_nri_s, sizeof g_PS_nri_s, NULL, &ps_nri[1][0]);
            dev->CreatePixelShader(g_PS_nri_szd, sizeof g_PS_nri_szd, NULL, &ps_nri[1][1]);
            dev->CreatePixelShader(g_PS_nri_sd, sizeof g_PS_nri_sd, NULL, &ps_nri[1][2]);
            dev->CreatePixelShader(g_PS_nri_sdzd, sizeof g_PS_nri_sdzd, NULL, &ps_nri[1][3]);
            dev->CreatePixelShader(g_PS_nri_sze, sizeof g_PS_nri_sze, NULL, &ps_nri[1][4]);   /* (lane imclear) */
            dev->CreatePixelShader(g_PS_nri_sdze, sizeof g_PS_nri_sdze, NULL, &ps_nri[1][5]);
            dev->CreatePixelShader(g_PS_nri_g, sizeof g_PS_nri_g, NULL, &ps_nri[2][0]);
            dev->CreatePixelShader(g_PS_nri_gzd, sizeof g_PS_nri_gzd, NULL, &ps_nri[2][1]);
            dev->CreatePixelShader(g_PS_nri_gd, sizeof g_PS_nri_gd, NULL, &ps_nri[2][2]);
            dev->CreatePixelShader(g_PS_nri_gdzd, sizeof g_PS_nri_gdzd, NULL, &ps_nri[2][3]);
            dev->CreatePixelShader(g_PS_nri_gze, sizeof g_PS_nri_gze, NULL, &ps_nri[2][4]);   /* (lane imclear) */
            dev->CreatePixelShader(g_PS_nri_gdze, sizeof g_PS_nri_gdze, NULL, &ps_nri[2][5]);
            dev->CreatePixelShader(g_PS_nri_t, sizeof g_PS_nri_t, NULL, &ps_nri[3][0]);
            dev->CreatePixelShader(g_PS_nri_tzd, sizeof g_PS_nri_tzd, NULL, &ps_nri[3][1]);
            dev->CreatePixelShader(g_PS_nri_td, sizeof g_PS_nri_td, NULL, &ps_nri[3][2]);
            dev->CreatePixelShader(g_PS_nri_tdzd, sizeof g_PS_nri_tdzd, NULL, &ps_nri[3][3]);
            dev->CreatePixelShader(g_PS_nri_tze, sizeof g_PS_nri_tze, NULL, &ps_nri[3][4]);   /* (lane imclear) */
            dev->CreatePixelShader(g_PS_nri_tdze, sizeof g_PS_nri_tdze, NULL, &ps_nri[3][5]);
            dev->CreatePixelShader(g_PS_nri_b, sizeof g_PS_nri_b, NULL, &ps_nri[4][0]);
            dev->CreatePixelShader(g_PS_nri_bzd, sizeof g_PS_nri_bzd, NULL, &ps_nri[4][1]);
            dev->CreatePixelShader(g_PS_nri_bd, sizeof g_PS_nri_bd, NULL, &ps_nri[4][2]);
            dev->CreatePixelShader(g_PS_nri_bdzd, sizeof g_PS_nri_bdzd, NULL, &ps_nri[4][3]);
            dev->CreatePixelShader(g_PS_nri_bze, sizeof g_PS_nri_bze, NULL, &ps_nri[4][4]);   /* (lane imclear) */
            dev->CreatePixelShader(g_PS_nri_bdze, sizeof g_PS_nri_bdze, NULL, &ps_nri[4][5]);
        }
        dev->CreatePixelShader(g_PS_nr_dzd, sizeof g_PS_nr_dzd, NULL, &ps_nr_dzd);
        zc_init();   /* (lane zcull) */
        if (rov_ok) {
            dev->CreatePixelShader(g_PS_nr_cu, sizeof g_PS_nr_cu, NULL, &ps_nr_cu);
            if (zrov_ok) dev->CreatePixelShader(g_PS_nr_czu, sizeof g_PS_nr_czu, NULL, &ps_nr_czu);
        }
        D3D11_INPUT_ELEMENT_DESC ie[] = {
            { "POSITION", 0, DXGI_FORMAT_R16G16B16A16_SINT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R8G8B8A8_SINT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R16G16_SINT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "BLENDWEIGHT", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        if (FAILED(dev->CreateInputLayout(ie, 6, g_VS_nr, sizeof g_VS_nr, &layout_nr))) return false;
        if (FAILED(dev->CreateVertexShader(g_VS_im, sizeof g_VS_im, NULL, &vs_im))) return false;
        {
            D3D11_INPUT_ELEMENT_DESC ii[] = {
                { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 1, DXGI_FORMAT_R32_UINT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            };
            if (FAILED(dev->CreateInputLayout(ii, 5, g_VS_im, sizeof g_VS_im, &layout_im))) return false;
            D3D11_RASTERIZER_DESC rd = {};
            rd.FillMode = D3D11_FILL_SOLID;
            rd.CullMode = D3D11_CULL_NONE;
            rd.DepthClipEnable = TRUE;
            rd.ScissorEnable = TRUE;
            if (FAILED(dev->CreateRasterizerState(&rd, &rs_im))) return false;
        }
        D3D11_BUFFER_DESC bd = {};
        /* dynamic, written with MAP_WRITE_DISCARD per draw (the driver renames
         * them; UpdateSubresource of the whole 2.5 KB block per draw cost a
         * runtime copy and allocator waits on the GS worker) */
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        bd.ByteWidth = 26 * 16;           /* NrCB: 26 rows */
        if (FAILED(dev->CreateBuffer(&bd, NULL, &cb_nr))) return false;
        bd.ByteWidth = 256 * 16;          /* NrBones: the bone rows 688..943, NR_BONE_ROW0 (skinned meshes) */
        if (FAILED(dev->CreateBuffer(&bd, NULL, &cb_nr_bones))) return false;
        for (int c = 0; c < 3; c++) {
            D3D11_RASTERIZER_DESC rd = {};
            rd.FillMode = D3D11_FILL_SOLID;
            rd.CullMode = c == 0 ? D3D11_CULL_NONE : c == 1 ? D3D11_CULL_FRONT : D3D11_CULL_BACK;
            rd.FrontCounterClockwise = FALSE;
            rd.DepthClipEnable = TRUE;
            rd.ScissorEnable = TRUE;
            /* native depth is interpolated in float, the emulated path's
             * exactly (docs/GPU.md "Exact triangles"): a bias of a few ULP
             * toward "far" lets coplanar emulated draws over native surfaces
             * (plane shadows, decals) pass their GEQUAL test as on the GS */
            {
                const char *zb = getenv("RG_NR_ZBIAS");
                rd.DepthBias = zb ? atoi(zb) : -2;
            }
            if (FAILED(dev->CreateRasterizerState(&rd, &rs_nr[c]))) return false;
            {
                const char *zb = getenv("RG_NR_ZD_BIAS");
                if (zb) rd.DepthBias = atoi(zb);
            }
            if (FAILED(dev->CreateRasterizerState(&rd, &rs_nrzd[c]))) return false;
        }
        for (int l = 0; l < 2; l++)
            for (int u = 0; u < 2; u++)
                for (int v = 0; v < 2; v++) {
                    D3D11_SAMPLER_DESC sm = {};
                    sm.Filter = l ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT;
                    sm.AddressU = u ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressV = v ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
                    sm.MaxLOD = 0.0f;
                    if (FAILED(dev->CreateSamplerState(&sm, &smp_nr[l][u][v]))) return false;
                }
        for (int a = 0; a < 4; a++)
            for (int u = 0; u < 2; u++)
                for (int v = 0; v < 2; v++) {
                    D3D11_SAMPLER_DESC sm = {};
                    sm.Filter = D3D11_FILTER_ANISOTROPIC;
                    sm.MaxAnisotropy = 2u << a;
                    sm.AddressU = u ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressV = v ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
                    sm.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
                    sm.MaxLOD = texmips_on() ? D3D11_FLOAT32_MAX : 0.0f;   /* (gfxquick) RG_NR_TEXMIPS */
                    if (FAILED(dev->CreateSamplerState(&sm, &smp_nr_an[a][u][v]))) return false;
                }
        return true;
    }

    void nr_release()
    {
        REL(ps_nr_d); REL(ps_nr_dzd);
        for (int i = 0; i < NRI_N * 6; i++) REL(ps_nri[i / 6][i % 6]);   /* (lane imovd) */
        zc_release();   /* (lane zcull) */
        imc_release();   /* (lane imclear) */
        REL(vs_nr); REL(gs_nr); REL(ps_nr); REL(ps_nr_z); REL(ps_nr_zd); REL(ps_nr_cu); REL(ps_nr_czu); REL(ps_nr_c); REL(ps_nr_cz); REL(layout_nr); REL(cb_nr); REL(cb_nr_bones);
        REL(vs_im); REL(layout_im); REL(im_vb); REL(rs_im);
        im_vb_bytes = im_vb_off = 0;
        for (int c = 0; c < 3; c++) { REL(rs_nr[c]); REL(rs_nrzd[c]); }
        for (int i = 0; i < 8; i++) REL(smp_nr[i >> 2][(i >> 1) & 1][i & 1]);
        for (int i = 0; i < 16; i++) REL(smp_nr_an[i >> 2][(i >> 1) & 1][i & 1]);
        for (auto &e : nr_mesh) { REL(e.second.vb); REL(e.second.ib); }
        nr_mesh.clear();
        for (NrTex &t : nr_tex) { REL(t.srv); REL(t.uav); REL(t.tex); }
        nr_tex.clear();
        nr_map.clear();
        nr_tex_bytes = 0;
        for (auto &e : nr_rep) { REL(e.second.srv); REL(e.second.tex); }
        nr_rep.clear();
        nr_rep_bytes = 0;
        for (int i = 0; i < 8; i++) REL(smp_rep[i >> 2][(i >> 1) & 1][i & 1]);
        for (int i = 0; i < 16; i++) REL(smp_rep_an[i >> 2][(i >> 1) & 1][i & 1]);
        for (auto &e : nr_bs) REL(e.second);
        nr_bs.clear();
    }

    /* pre-warmed meshes (nr_mesh_prewarm, created on another thread: the device is
     * free-threaded), taken into nr_mesh by the GS thread at the next lookup that misses */
    std::mutex pre_mx;
    std::vector<std::pair<uint32_t, NrMeshBuf>> pre;
    std::atomic<int> pre_n{0};
    void nr_mesh_prewarm(const gpu_nr_mesh &m) override
    {
        if (!m.nvtx || !m.nidx || m.stride != 28) return;
        NrMeshBuf b;
        D3D11_BUFFER_DESC bd = {};
        bd.Usage = D3D11_USAGE_IMMUTABLE;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.ByteWidth = m.nvtx * 28;
        D3D11_SUBRESOURCE_DATA sd = { m.vtx, 0, 0 };
        if (FAILED(dev->CreateBuffer(&bd, &sd, &b.vb))) return;
        bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        bd.ByteWidth = m.nidx * 4;
        sd.pSysMem = m.idx;
        if (FAILED(dev->CreateBuffer(&bd, &sd, &b.ib))) { REL(b.vb); return; }
        b.nidx = m.nidx;
        b.bytes = m.nvtx * 28 + m.nidx * 4;   /* (cut3d4) */
        std::lock_guard<std::mutex> lk(pre_mx);
        pre.push_back(std::make_pair(m.id, b));
        pre_n.store((int)pre.size());
    }
    NrMeshBuf *nr_mesh_get(const gpu_nr_mesh &m)
    {
        nr_clock++;
        auto it = nr_mesh.find(m.id);
        if (it != nr_mesh.end()) { it->second.used = nr_clock; return &it->second; }
        op_tag(FT_TEX);   /* (lane ftime) a mesh upload */
        if (pre_n.load()) {
            std::vector<std::pair<uint32_t, NrMeshBuf>> got;
            {
                std::lock_guard<std::mutex> lk(pre_mx);
                got.swap(pre);
                pre_n.store(0);
            }
            NrMeshBuf *hit = NULL;
            for (auto &e : got) {
                auto o = nr_mesh.find(e.first);
                if (o != nr_mesh.end()) { REL(e.second.vb); REL(e.second.ib); continue; }
                e.second.used = nr_clock;
                NrMeshBuf &nb = (nr_mesh[e.first] = e.second);
                n_nr_mesh_pre++;
                n_nr_mesh_live++; n_nr_mesh_live_bytes += nb.bytes;   /* (cut3d4) */
                if (e.first == m.id) hit = &nb;
            }
            if (hit) return hit;
        }
        if (!m.nvtx || !m.nidx || m.stride != 28) return NULL;
        if (nr_mesh.size() >= 8192) {   /* LRU: drop the least recently used eighth */
            std::vector<std::pair<uint64_t, uint32_t>> u;
            for (auto &e : nr_mesh) u.push_back(std::make_pair(e.second.used, e.first));
            std::sort(u.begin(), u.end());
            for (size_t i = 0; i < u.size() / 8; i++) {
                NrMeshBuf &b = nr_mesh[u[i].second];
                n_nr_mesh_live--; n_nr_mesh_live_bytes -= b.bytes;   /* (cut3d4) */
                REL(b.vb); REL(b.ib);
                nr_mesh.erase(u[i].second);
            }
        }
        NrMeshBuf b;
        D3D11_BUFFER_DESC bd = {};
        bd.Usage = D3D11_USAGE_IMMUTABLE;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.ByteWidth = m.nvtx * 28;
        D3D11_SUBRESOURCE_DATA sd = { m.vtx, 0, 0 };
        if (FAILED(dev->CreateBuffer(&bd, &sd, &b.vb))) return NULL;
        bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        bd.ByteWidth = m.nidx * 4;
        sd.pSysMem = m.idx;
        if (FAILED(dev->CreateBuffer(&bd, &sd, &b.ib))) { REL(b.vb); return NULL; }
        b.nidx = m.nidx;
        b.used = nr_clock;
        n_nr_mesh++;
        b.bytes = m.nvtx * 28 + m.nidx * 4; n_nr_mesh_live++; n_nr_mesh_live_bytes += b.bytes;   /* (cut3d4) */
        return &(nr_mesh[m.id] = b);
    }
    /* (cut3d4) the owner freed mesh id (nr_scene.c mesh GC, past every recorded frame that drew it):
     * its buffers go now (a bound buffer stays alive in the context until unbound); a pre-warmed
     * copy not taken yet goes too */
    void nr_mesh_release(uint32_t id) override
    {
        if (pre_n.load()) {
            std::lock_guard<std::mutex> lk(pre_mx);
            for (size_t i = 0; i < pre.size();) {
                if (pre[i].first != id) { i++; continue; }
                REL(pre[i].second.vb); REL(pre[i].second.ib);
                pre.erase(pre.begin() + i);
                n_nr_mesh_rel++;
            }
            pre_n.store((int)pre.size());
        }
        if (ovd_on > 0) ovd_topo.erase(id);   /* (lane ovd) */
        auto it = nr_mesh.find(id);
        if (it == nr_mesh.end()) return;
        n_nr_mesh_live--; n_nr_mesh_live_bytes -= it->second.bytes;
        REL(it->second.vb); REL(it->second.ib);
        nr_mesh.erase(it);
        n_nr_mesh_rel++;
    }

    bool nr_tex_cached(const uint32_t *key, const GpuRect &rc) override
    {
        return nr_find(key, rc, nr_hash(key, rc)) != NULL;
    }

    /* interpolated presentation (nr_interp.h): whole-target copies (pre-images, saved state) */
    int rt_clone(int src) override
    {
        op_tag(FT_CLONE);   /* (lane ftime) */
        if (src < 0 || (size_t)src >= targets.size() || !targets[src].used) return -1;
        int depth = targets[src].depth, w = targets[src].w, h = targets[src].h;
        mk_noclear = true;
        int id = rt_create(depth, w, h);   /* (may grow `targets`) */
        mk_noclear = false;
        if (id < 0) return -1;
        unbind_all();
        if (ztwin_copy(targets[id], targets[src])) return id;
        zsync(targets[src]);
        ctx->CopyResource(targets[id].tex, targets[src].tex);
        tag_bytes += 2.0 * (double)rt_bytes1(targets[src]);
        return id;
    }
    int rt_clone_rect(int src, const GpuRect &r) override
    {
        op_tag(FT_CLONE);   /* (lane ftime) */
        if (src < 0 || (size_t)src >= targets.size() || !targets[src].used) return -1;
        const Target &s0 = targets[src];
        if ((s0.depth && !zrov_ok) || r.x0 < 0 || r.y0 < 0 || r.x1 > s0.w || r.y1 > s0.h || r.x1 <= r.x0 || r.y1 <= r.y0) return -1;
        int depth = s0.depth;
        mk_noclear = true;
        int id = rt_create(depth, r.x1 - r.x0, r.y1 - r.y0);   /* (may grow `targets`) */
        mk_noclear = false;
        if (id < 0) return -1;
        if (!rt_copy(id, 0, 0, src, r)) { rt_destroy(id); return -1; }
        return id;
    }
    bool rt_put(int dst, int src) override
    {
        op_tag(FT_LOAD);   /* (lane ftime) */
        if (dst == src || dst < 0 || src < 0 || (size_t)dst >= targets.size() || (size_t)src >= targets.size() ||
            !targets[dst].used || !targets[src].used)
            return false;
        const Target &d = targets[dst], &s = targets[src];
        if (d.depth != s.depth || d.w != s.w || d.h != s.h) return false;
        unbind_all();
        if (ztwin_copy(targets[dst], targets[src])) return true;
        zsync(targets[src]);
        zwrote(targets[dst]);
        ctx->CopyResource(d.tex, s.tex);
        tag_bytes += 2.0 * (double)rt_bytes1(s);
        return true;
    }

    /* the decoded level-0 texture (CS_decode into RGBA8 viewed as R32_UINT) */
    NrTex *nr_tex_get(const GpuNrDraw &g)
    {
        if (g.rep) {
            if (NrTex *t = nr_rep_get(g.rep)) return t;   /* (else the decoded texture) */
        }
        const GpuRect &rc = g.dec_rect;
        nr_clock++;
        n_nr_tex_look++;
        uint64_t hk = nr_hash(g.dec_key, rc);
        if (NrTex *f = nr_find(g.dec_key, rc, hk)) {
            f->used = nr_clock;
            return f;
        }
        op_tag(FT_TEX);   /* (lane ftime) a decode */
        if (g.tex_cached_only) return NULL;   /* replay: never from local memory */
        {
            /* $RG_NR_TEXLOG=FIRST:COUNT: log misses FIRST .. FIRST + COUNT - 1 (key, rect, cache size) */
            static long lg0 = -2, lgn, nmiss;
            if (lg0 == -2) {
                const char *e = getenv("RG_NR_TEXLOG");
                lg0 = -1;
                if (e) { lg0 = atol(e); const char *c = strchr(e, ':'); lgn = c ? atol(c + 1) : 100; }
            }
            if (lg0 >= 0 && nmiss >= lg0 && nmiss < lg0 + lgn)
                fprintf(stderr, "nr tex miss %ld: key %08x %08x %08x %08x %08x %08x %08x %08x rect %d,%d-%d,%d cache %zu%s\n", nmiss,
                        g.dec_key[0], g.dec_key[1], g.dec_key[2], g.dec_key[3], g.dec_key[4], g.dec_key[5], g.dec_key[6],
                        g.dec_key[7], rc.x0, rc.y0, rc.x1, rc.y1, nr_tex.size(), g.dec_rgba ? " (core-decoded)" : "");
            nmiss++;
        }
        int w = rc.x1 - rc.x0, h = rc.y1 - rc.y0;
        if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return NULL;
        NrTex *e = NULL;
        if (!nr_tex_budget) {
            const char *mb = getenv("RG_NR_TEXCACHE_MB");
            nr_tex_budget = (size_t)(mb ? atol(mb) : 384) << 20;
            if (nr_tex_budget < (8u << 20)) nr_tex_budget = 8u << 20;
            nr_tex.reserve(NR_TEX_MAX);
        }
        size_t need = (size_t)w * h * 4;
#if defined(_WIN64)
        if (nr_tex.size() < NR_TEX_MAX && nr_tex_bytes + need <= nr_tex_budget && (nr_tex.empty() || !rg_x64_va_tight(need))) {
#else
#line 1996
        if (nr_tex.size() < NR_TEX_MAX && nr_tex_bytes + need <= nr_tex_budget) {
#endif
#line 1997
            nr_tex.push_back(NrTex());
            e = &nr_tex.back();
            memset(e, 0, sizeof *e);
        } else {
            /* full: the least recently used entry of this size when it is among the least
             * recently used quarter, else the least recently used one (its texture recreated) */
            NrTex *any = NULL, *same = NULL;
            for (NrTex &c : nr_tex) {
                if (c.tw == w && c.th == h && (!same || c.used < same->used)) same = &c;
                if (!any || c.used < any->used) any = &c;
            }
            e = (same && (nr_clock - same->used) * 4 >= (nr_clock - any->used) * 3) ? same : any;
            if (e->valid) nr_map.erase(e->h);
            if (e->tw != w || e->th != h) {
#if defined(_WIN64)
                if (e->tex) { nr_tex_bytes -= (size_t)e->tw * e->th * 4; rg_x64_trim_note(dev, ctx, (size_t)e->tw * e->th * 4); }
#else
#line 2011
                if (e->tex) nr_tex_bytes -= (size_t)e->tw * e->th * 4;
#endif
#line 2012
                REL(e->srv); REL(e->uav); REL(e->tex);
                e->tw = e->th = 0;
            }
        }
        if (!e->tex) {
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)w; td.Height = (UINT)h;
            td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud = {};
            ud.Format = DXGI_FORMAT_R32_UINT;
            ud.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
            /* (gfxquick) RG_NR_TEXMIPS: all levels + GenerateMips (needs a render-target bind); one
             * level again when the device refuses that for this texture */
            e->mips = 0;
            if (texmips_on() && (w > 1 || h > 1)) {
                D3D11_TEXTURE2D_DESC tm = td;
                D3D11_SHADER_RESOURCE_VIEW_DESC sv = srv_unorm;
                tm.MipLevels = 0;
                tm.BindFlags |= D3D11_BIND_RENDER_TARGET;
                tm.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
                sv.Texture2D.MipLevels = (UINT)-1;
                if (SUCCEEDED(dev->CreateTexture2D(&tm, NULL, &e->tex)) &&
                    SUCCEEDED(dev->CreateShaderResourceView(e->tex, &sv, &e->srv)) &&
                    SUCCEEDED(dev->CreateUnorderedAccessView(e->tex, &ud, &e->uav)))
                    e->mips = 1;
                else { REL(e->srv); REL(e->uav); REL(e->tex); }
            }
            if (!e->mips &&
                (FAILED(dev->CreateTexture2D(&td, NULL, &e->tex)) ||
                FAILED(dev->CreateShaderResourceView(e->tex, &srv_unorm, &e->srv)) ||
                FAILED(dev->CreateUnorderedAccessView(e->tex, &ud, &e->uav)))) {
                REL(e->srv); REL(e->uav); REL(e->tex);
                e->valid = 0;
                return NULL;
            }
            e->tw = w; e->th = h;
            nr_tex_bytes += need;
        }
        if (e->valid) nr_map.erase(e->h);
        e->valid = 0;
        e->h = hk;
        nr_map[hk] = (uint32_t)(e - nr_tex.data());
        if (g.dec_rgba) {
            /* decoded by the core (a pending transfer's data) */
            ctx->UpdateSubresource(e->tex, 0, NULL, g.dec_rgba, (UINT)w * 4u, 0);
            if (e->mips) { ctx->GenerateMips(e->srv); n_tex_mipgen++; }   /* (gfxquick) */
            memcpy(e->key, g.dec_key, sizeof e->key);
            e->rect = rc;
            e->valid = 1;
            e->used = nr_clock;
            n_nr_tex++;
            return e;
        }
        GpuDrawCB c = g.dec_cb;
        c.d[3][3] = 0;
        c.d[10][2] = (uint32_t)rc.x0 | ((uint32_t)rc.y0 << 16);
        c.d[10][3] = (uint32_t)rc.x1 | ((uint32_t)rc.y1 << 16);
        ctx->UpdateSubresource(cb_dec, 0, NULL, &c, 0, 0);
#if NR_IMG
        const bool st = (store_rd & SR_DECODE) && st_srv;
#else
        const bool st = true;
#endif   /* (gsm stage B) through the store */
        if (st) spre();
        ctx->CSSetShader(IMGSEL(st, cs_st_decode, cs_decode), NULL, 0);
        ctx->CSSetConstantBuffers(0, 1, &cb_dec);
        if (st) ctx->CSSetShaderResources(12, 1, &st_srv);
#if NR_IMG
        else ctx->CSSetShaderResources(0, 1, &mem_srv);
#endif
        ctx->CSSetShaderResources(5, 1, &clut_srv);
        ctx->CSSetUnorderedAccessViews(0, 1, &e->uav, NULL);
        ctx->Dispatch((UINT)(w + 7) / 8, (UINT)(h + 7) / 8, 1);
        ID3D11UnorderedAccessView *nu = NULL;
        ID3D11ShaderResourceView *ns = NULL;
        ctx->CSSetUnorderedAccessViews(0, 1, &nu, NULL);
        ctx->CSSetShaderResources(0, 1, &ns);
        ctx->CSSetShaderResources(5, 1, &ns);
        ctx->CSSetShaderResources(12, 1, &ns);
        ctx->CSSetShader(NULL, NULL, 0);
        if (e->mips) { ctx->GenerateMips(e->srv); n_tex_mipgen++; }   /* (gfxquick) */
        memcpy(e->key, g.dec_key, sizeof e->key);
        e->rect = rc;
        e->valid = 1;
        e->used = nr_clock;
        n_nr_tex++;
        return e;
    }

    /* GS blend ((A - B) * C >> 7) + D as D3D11 dual-source blending: the
     * shader outputs F = C / 128 in SV_Target1 (As or FIX); each of Cs and
     * Cd gets a coefficient a + b F (a in {0, 1}, b in {-1, 0, 1}) */
    ID3D11BlendState *nr_blend(int abe, uint32_t abcd, uint32_t cmask)
    {
        uint32_t key = (abe ? 0x100u : 0u) | (abe ? (abcd & 0xCFu) : 0u) | ((cmask & 15u) << 12);
        auto it = nr_bs.find(key);
        if (it != nr_bs.end()) return it->second;
        D3D11_BLEND_DESC b = {};
        D3D11_RENDER_TARGET_BLEND_DESC &t = b.RenderTarget[0];
        t.RenderTargetWriteMask = (UINT8)(cmask & 15u);
        if (abe) {
            int A = (int)(abcd & 3), B = (int)((abcd >> 2) & 3), D = (int)((abcd >> 6) & 3);
            int csa = D == 0, csb = (A == 0) - (B == 0), cda = D == 1, cdb = (A == 1) - (B == 1);
            auto fac = [&](int a, int bb, bool *neg) -> D3D11_BLEND {
                *neg = false;
                if (a == 0 && bb == 0) return D3D11_BLEND_ZERO;
                if (a == 1 && bb == 0) return D3D11_BLEND_ONE;
                if (a == 0 && bb == 1) return D3D11_BLEND_SRC1_ALPHA;
                if (a == 1 && bb == -1) return D3D11_BLEND_INV_SRC1_ALPHA;
                if (a == 0 && bb == -1) { *neg = true; return D3D11_BLEND_SRC1_ALPHA; }
                n_nr_blend_approx++;            /* 1 + F: not expressible */
                return D3D11_BLEND_ONE;
            };
            bool ns, nd;
            t.BlendEnable = TRUE;
            t.SrcBlend = fac(csa, csb, &ns);
            t.DestBlend = fac(cda, cdb, &nd);
            t.BlendOp = ns && !nd ? D3D11_BLEND_OP_REV_SUBTRACT : nd && !ns ? D3D11_BLEND_OP_SUBTRACT : D3D11_BLEND_OP_ADD;
            if (ns && nd) n_nr_blend_approx++;
            t.SrcBlendAlpha = D3D11_BLEND_ONE;
            t.DestBlendAlpha = D3D11_BLEND_ZERO;
            t.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        }
        ID3D11BlendState *s = NULL;
        if (FAILED(dev->CreateBlendState(&b, &s))) return NULL;
        nr_bs[key] = s;
        return s;
    }

    /* graphics.pipeline = direct (GpuNrDraw.direct, gpu_internal.h): the source term premultiplied by
     * the shader, one fixed-function factor for the destination (F through SV_Target1, or the stored
     * alpha); alpha written as the source's */
    ID3D11BlendState *nr_blend_direct(int abe, int dst, int op, int src, uint32_t cmask)
    {
        uint32_t key = 0x80000000u | (abe ? 0x100u : 0u) | (abe ? (uint32_t)(dst | (op << 4) | (src << 6)) : 0u) | ((cmask & 15u) << 12);
        auto it = nr_bs.find(key);
        if (it != nr_bs.end()) return it->second;
        D3D11_BLEND_DESC b = {};
        D3D11_RENDER_TARGET_BLEND_DESC &t = b.RenderTarget[0];
        t.RenderTargetWriteMask = (UINT8)(cmask & 15u);
        if (abe) {
            static const D3D11_BLEND df[6] = { D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_SRC1_ALPHA, D3D11_BLEND_INV_SRC1_ALPHA,
                                               D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA };
            static const D3D11_BLEND sf[4] = { D3D11_BLEND_ONE, D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA, D3D11_BLEND_DEST_COLOR };
            t.BlendEnable = TRUE;
            t.SrcBlend = sf[src >= 0 && src < 4 ? src : 0];
            t.DestBlend = df[dst >= 0 && dst < 6 ? dst : 0];
            /* (REV_SUBTRACT = destination term - source term, as nr_blend) */
            t.BlendOp = op == 1 ? D3D11_BLEND_OP_REV_SUBTRACT : op == 2 ? D3D11_BLEND_OP_SUBTRACT : D3D11_BLEND_OP_ADD;
            t.SrcBlendAlpha = D3D11_BLEND_ONE;
            t.DestBlendAlpha = D3D11_BLEND_ZERO;
            t.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        }
        ID3D11BlendState *s = NULL;
        if (FAILED(dev->CreateBlendState(&b, &s))) return NULL;
        nr_bs[key] = s;
        return s;
    }

    /* RG_NR_CPUTIME=1 (measurement): CPU time of nr_draw's phases, printed
     * every 4,000 native draws */
    int nrt_on = -1;
    double nrt_acc[5] = {}, nrt_freq = 0;
    uint64_t nrt_n = 0;
    double nrt_now()
    {
        LARGE_INTEGER c;
        if (nrt_freq == 0) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); nrt_freq = (double)f.QuadPart / 1000.0; }
        QueryPerformanceCounter(&c);
        return (double)c.QuadPart / nrt_freq;
    }
    /* ---- nr_draw's bound state (docs/NATIVE-RENDER.md "Throughput (2026-10-30)") ----
     * Consecutive native draws set only what changed (the draw path used to unbind and rebind
     * everything around every draw); unbind_all(), which every other path starts with, forgets
     * it.  An output-merger change rebinds the texture (the runtime silently unbinds a shader
     * view of a resource bound as an output), a decode (compute view of the decoded texture) too. */
    struct NrBound {
        bool live = false;
        ID3D11InputLayout *il = NULL;
        ID3D11Buffer *vb = NULL, *ib = NULL;
        UINT stride = 0, off = 0;
        ID3D11VertexShader *vs = NULL;
        ID3D11PixelShader *ps = NULL;
        int ncb = 0;
        ID3D11RasterizerState *rs = NULL;
        int vpw = -1, vph = -1;
        D3D11_RECT sc = { -1, -1, -1, -1 };
        ID3D11RenderTargetView *rtv = NULL;
        ID3D11DepthStencilView *dsv = NULL;
        ID3D11UnorderedAccessView *u2 = NULL, *u3 = NULL;
        ID3D11ShaderResourceView *srv = NULL;
        ID3D11SamplerState *smp = NULL;
        ID3D11BlendState *bs = NULL;
        ID3D11DepthStencilState *ds = NULL;
    } nb;
    /* (cut3d2 prototype, RG_NR_GSLAZY=1, default 0) the VU clipper's geometry shader stays bound from one
     * clipper mesh to the next; unbound before any other draw of nr_draw and by nb_forget (which every other
     * user of the context calls first).  docs/NATIVE-RENDER.md "API cut 3D 2": the per-draw bind / unbind is
     * where the worker waits on the driver. */
    bool nb_gs = false;
    int gs_lazy = -1;
    /* the constants last uploaded (a DISCARD map only when they change) */
    float nb_cb[26][4];
    bool nb_cb_ok = false;
    uint32_t nb_bones[256 * 4];
    bool nb_bones_ok = false;
    bool nb_srv_stale = false;
    /* $RG_NR_STATECACHE=0: the old unbind / rebind around every draw (control) */
    int nb_on = -1;
    uint64_t n_nb_skips = 0;
    /* the colour-ROV draw being merged (RG_NR_CROVMERGE): vertices [pend_start, + pend_n) from
     * the bound offset, ending at byte pend_end of the ring; drawn before any state change */
    int crov_merge = -1;
    uint32_t pend_n = 0, pend_start = 0, pend_end = 0;
    uint64_t n_crov_merged = 0;
    void pend_flush()
    {
        if (!pend_n) return;
        ctx->Draw(pend_n, pend_start);
        pend_n = 0;
    }
    void nb_forget()
    {
        if (nb_gs) { ctx->GSSetShader(NULL, NULL, 0); nb_gs = false; }   /* (cut3d2 prototype) */
        pend_flush();
        if (nrun_q0 != (size_t)-1) {
            pev_add(PC_NR, nrun_q0, (double)nrun_draws);
            nrun_q0 = (size_t)-1;
        }
        if (!nb.live) return;
        ID3D11Buffer *nulcb[2] = {};
        ctx->VSSetConstantBuffers(0, 2, nulcb);
        ctx->PSSetConstantBuffers(0, 1, nulcb);
        float bf[4] = { 0, 0, 0, 0 };
        ctx->OMSetBlendState(NULL, bf, 0xFFFFFFFFu);
        ctx->OMSetDepthStencilState(NULL, 0);
        nb = NrBound();
    }

#include "nr_ovd_d3d11.inc"   /* (lane ovd 2026-11-16) $RG_NR_OVD: culling / overdraw census, measurement only */
#include "nr_ftime_d3d11.inc"   /* (lane ftime 2026-11-26) $RG_NR_FTIME: GPU time by category per display, measurement only */
#include "nr_zcull_d3d11.inc"   /* (lane zcull 2026-11-26) $RG_NR_ZCULL: depth-twin draws without a shader depth output */
#include "nr_imclear_d3d11.inc"   /* (lane imclear 2026-11-26) $RG_NR_IMCLEAR: clears drawn as quads -> ClearView */

    bool nr_draw(const GpuNrDraw &g) override
    {
        if (!nr_ok) return false;
        /* (gsm stage C) the store current before this draw binds or caches any state: a flush inside the texture decode
         * below (nr_tex_get -> spre -> tr_flush -> store_put -> unbind_all -> nb_forget) undid what the draw had bound,
         * with `force` already decided, so the draw went to no target: the save2 Load screen (f02100) came out a
         * uniform grey whenever its background's texels were still pending at the decode (gsm stage B2 "FENCED BUG") */
        /* (perf lane) only when the draw's texture is not decoded already, i.e. when the decode below will read the
         * store: a flush before EVERY textured draw (the store_put Map + unbind_all + a full rebind per draw) cost
         * town D3D11 ~10 % wall (out/emurt/lanes/perf/REPORT.md, source A).  A hit reads no store words, and its key
         * (content keys, nr_texreg tr_key) changes with any pending write that would reach its texels */
        op_tag(g.im ? FT_IM : FT_MESH);   /* (lane ftime) the draw's own set-up; decodes / snapshots / twin copies below tag themselves */
        if (g.tme && g.tex_rt < 0 && !nr_find(g.dec_key, g.dec_rect, nr_hash(g.dec_key, g.dec_rect))) spre();
        if (nrt_on < 0) { const char *e = getenv("RG_NR_CPUTIME"); nrt_on = e && atoi(e) != 0; }
        if (nb_on < 0) { const char *e = getenv("RG_NR_STATECACHE"); nb_on = !(e && e[0] == '0'); }
        double nt0 = nrt_on ? nrt_now() : 0, nt1 = 0, nt2 = 0, nt3 = 0;
        Target &ct = targets[g.color_rt];
        Target *zt = g.depth_rt >= 0 ? &targets[g.depth_rt] : NULL;
        const bool zv = zt && !zt->dsv;              /* a depth target in the ordered-view layout */
        /* depth through its ordered view: with colour in one (crov), or without the
         * depth-stencil twin (RG_NR_ZDSV=0); else the twin's fixed-function test and write */
        const bool zr = zv && (g.crov || !zdsv_on);
        const bool zd = zv && !zr;
        if (ovd_on && ovd_enabled()) ovd_draw_check(g, zd);   /* (lane ovd) */
        if (prof && !g.im && g.d && g.d->rt_frame) pd_no = g.d->rt_frame;   /* (lane imovd) */
        if (zr && (!ps_nr_z || !zt->uav)) return false;
        if (g.crov && (!g.im || !ct.uav || (zr ? !ps_nr_cz : (!ps_nr_c || zt)))) return false;
        const gpu_nr_draw *d = g.d;
        NrMeshBuf *mb = NULL;
        if (!g.im) {
            mb = nr_mesh_get(d->mesh);
            if (!mb) return false;
        } else if (!g.nim || !vs_im) {
            return false;
        }
        /* graphics.pipeline = direct: an immediate draw with the direct shaders (never with a depth
         * ordered view: RG_NR_ZDSV=0 keeps the plain output-merger path) */
        const bool dm = g.direct && g.im && !g.crov && !zr && (zd ? ps_nr_dzd : ps_nr_d);
        if (imc_try(g, ct, zt, zr, dm)) return true;   /* (lane imclear) */
        ID3D11BlendState *bst = dm ? nr_blend_direct(g.abe, g.d_dst, g.d_op, g.d_src, g.cmask) : nr_blend(g.abe, g.alpha_abcd, g.cmask);
        if (!bst) return false;
        if (dm) n_direct++;
        direct_hint = g.direct_mode;   /* (lane vkdirect: every draw says it; was `if (g.im) direct_hint = g.direct`) */
        if (!nb_on) unbind_all();
        /* consecutive colour-ROV immediate draws with nothing changed between them share one
         * draw call (RG_NR_CROVMERGE): the barrier D3D11 puts between draws on a UAV goes, the
         * ordered view keeps primitive order inside the draw.  A candidate: no ALPHA-swap runs,
         * no live target sampled, its texture already decoded, no depth twin to copy back */
        if (crov_merge < 0) { const char *e = getenv("RG_NR_CROVMERGE"); crov_merge = e ? atoi(e) != 0 : 0; }
        if (cplain_on < 0) { const char *e = getenv("RG_NR_CPLAIN"); cplain_on = e ? atoi(e) != 0 : 0; }
        const bool cplain = cplain_on && g.crov && g.im && (zr ? ps_nr_czu : ps_nr_cu) && im_disjoint(g.im, g.nim);
        if (cplain) n_cplain++;
        const bool mc = !cplain && crov_merge && nb_on && g.crov && g.im && g.nruns <= 0 &&
                        (g.tex_rt < 0 || (!g.tex_snap && g.tex_rt != g.color_rt && g.tex_rt != g.depth_rt && targets[g.tex_rt].zst != 2));
        auto S = [&]() { if (pend_n) pend_flush(); };
        if (pend_n && !(mc && (!zt || zt->zst != 2) &&
                        (!g.tme || g.tex_rt >= 0 || nr_find(g.dec_key, g.dec_rect, nr_hash(g.dec_key, g.dec_rect)))))
            pend_flush();
        if (!nb.live) nb = NrBound();
        if (prof_mode == 3 && nrun_q0 == (size_t)-1) { nrun_q0 = pts(); nrun_draws = 0; }
        nrun_draws++;
        const bool force = !nb.live;
        NrTex *tx = NULL;
        /* a live colour target sampled directly (immediate primitives): the
         * target itself, or a copy of the texels read when it is drawn into */
        ID3D11ShaderResourceView *tsrv = NULL;
        if (g.tme && g.tex_rt >= 0) {
            if (g.tex_snap) {
                if (g.tex_snap != 2) snapshot_rect(ct, g.tex_rect);   /* (2: the pass's snapshot, taken by an earlier draw: RG_NR_FBX) */
                tsrv = ct.snap_srv;
            } else {
                zsync(targets[g.tex_rt]);
                tsrv = targets[g.tex_rt].srv;
            }
            if (!tsrv) return false;
        } else if (g.tme) {
            size_t q0 = prof ? pts() : 0;
            uint64_t nd0 = n_nr_tex;
            tx = nr_tex_get(g);
            if (n_nr_tex != nd0) nb_srv_stale = true;   /* the decode's compute view unbound it */
            if (prof && n_nr_tex != nd0)
                pev_add(PC_DECODE, q0, (double)(g.dec_rect.x1 - g.dec_rect.x0) * (g.dec_rect.y1 - g.dec_rect.y0));
            if (!tx) return false;
        }
        ID3D11DepthStencilView *zdv = NULL;
        if (zd) {
            zdv = zt_dsv(*zt);
            if (!zdv) return false;
        } else if (zr) {
            zsync(*zt);
        }
        if (nrt_on) nt1 = nrt_now();
        op_tag(g.im ? FT_IM : FT_MESH);   /* (lane ftime) */
        uint32_t vstart = 0;   /* the first vertex, from the bound offset */
        if (!g.im) {
            UINT stride = 28, off = 0;
            if (force || nb.vb != mb->vb || nb.stride != stride || nb.off != off) {
                S();
                ctx->IASetVertexBuffers(0, 1, &mb->vb, &stride, &off);
                nb.vb = mb->vb; nb.stride = stride; nb.off = off;
            } else n_nb_skips++;
            if (force || nb.ib != mb->ib) { S(); ctx->IASetIndexBuffer(mb->ib, DXGI_FORMAT_R32_UINT, 0); nb.ib = mb->ib; }
            if (force || nb.il != layout_nr) { S(); ctx->IASetInputLayout(layout_nr); nb.il = layout_nr; }
        } else {
            /* immediate vertices into the dynamic ring (NO_OVERWRITE, DISCARD at the wrap) */
            uint32_t bytes = g.nim * (uint32_t)sizeof(GpuImVtx);
            if (bytes > im_vb_bytes) {
                REL(im_vb);
                uint32_t nbt = im_vb_bytes ? im_vb_bytes : (1u << 20);
                while (nbt < bytes) nbt *= 2;
                D3D11_BUFFER_DESC bd = {};
                bd.Usage = D3D11_USAGE_DYNAMIC;
                bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
                bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                bd.ByteWidth = nbt;
                nb.vb = NULL;
                if (FAILED(dev->CreateBuffer(&bd, NULL, &im_vb))) { im_vb_bytes = 0; return false; }
                im_vb_bytes = nbt;
                im_vb_off = nbt;     /* the first map discards */
            }
            D3D11_MAPPED_SUBRESOURCE ms;
            UINT stride = (UINT)sizeof(GpuImVtx), off;
            if (pend_n && pend_end + bytes <= im_vb_bytes) {
                /* after the pending draw's vertices, the binding unchanged */
                if (FAILED(ctx->Map(im_vb, 0, D3D11_MAP_WRITE_NO_OVERWRITE, 0, &ms))) return false;
                memcpy((uint8_t *)ms.pData + pend_end, g.im, bytes);
                ctx->Unmap(im_vb, 0);
                off = nb.off;
                vstart = (pend_end - nb.off) / stride;
                pend_end += bytes;
                uint32_t e = (pend_end + 255u) & ~255u;
                if (e > im_vb_off) im_vb_off = e;
            } else {
                S();
                D3D11_MAP mode = D3D11_MAP_WRITE_NO_OVERWRITE;
                if (im_vb_off + bytes > im_vb_bytes) { mode = D3D11_MAP_WRITE_DISCARD; im_vb_off = 0; }
                if (FAILED(ctx->Map(im_vb, 0, mode, 0, &ms))) return false;
                memcpy((uint8_t *)ms.pData + im_vb_off, g.im, bytes);
                ctx->Unmap(im_vb, 0);
                off = im_vb_off;
                im_vb_off += (bytes + 255u) & ~255u;
            }
            if (force || nb.vb != im_vb || nb.stride != stride || nb.off != off) {
                ctx->IASetVertexBuffers(0, 1, &im_vb, &stride, &off);
                nb.vb = im_vb; nb.stride = stride; nb.off = off;
            }
            if (force || nb.il != layout_im) { S(); ctx->IASetInputLayout(layout_im); nb.il = layout_im; }
        }
        if (force) ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        int zck = 0;   /* (lane zcull) */
        {
            float all[26][4];
            uint32_t zc = (uint32_t)(zt ? g.zfunc : GZ_OFF) | (zt && g.zwrite ? 16u : 0u);
            static int zsub = -1;
            if (zsub < 0) { const char *e = getenv("RG_NR_ZD_SUB"); zsub = !(e && e[0] == '0'); }
            if (zd && !zsub) zc |= 32u;
            zck = zc_pick(g, zd, dm, zc);   /* (lane zcull) */
            if (zck == 2) zc |= 64u;
            if (zck == 3) zc |= 128u;
            memcpy(all, g.cb, sizeof g.cb);
            memcpy(&all[23][3], &zc, 4);
            nb_cb_same = nb_cb_ok && !memcmp(all, nb_cb, sizeof all);
            if (!nb_cb_ok || !nb_on || memcmp(all, nb_cb, sizeof all)) {
                S();
                D3D11_MAPPED_SUBRESOURCE ms;
                if (FAILED(ctx->Map(cb_nr, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return false;
                memcpy(ms.pData, all, sizeof all);
                ctx->Unmap(cb_nr, 0);
                memcpy(nb_cb, all, sizeof all);
                nb_cb_ok = true;
            }
            if (d->nbones_rows && !g.im && (!nb_bones_ok || !nb_on || memcmp(d->bones, nb_bones, sizeof d->bones))) {
                S();
                D3D11_MAPPED_SUBRESOURCE ms;
                if (FAILED(ctx->Map(cb_nr_bones, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return false;
                memcpy(ms.pData, d->bones, sizeof d->bones);
                ctx->Unmap(cb_nr_bones, 0);
                memcpy(nb_bones, d->bones, sizeof d->bones);
                nb_bones_ok = true;
            }
        }
        if (nrt_on) nt2 = nrt_now();
        {
            ID3D11VertexShader *vs = g.im ? vs_im : vs_nr;
            if (force || nb.vs != vs) { S(); ctx->VSSetShader(vs, NULL, 0); nb.vs = vs; }
            int ncb = d->nbones_rows && !g.im ? 2 : 1;
            if (force || nb.ncb < ncb) {
                S();
                ID3D11Buffer *cbs[2] = { cb_nr, cb_nr_bones };
                ctx->VSSetConstantBuffers(0, ncb, cbs);
                if (force) ctx->PSSetConstantBuffers(0, 1, &cb_nr);
                nb.ncb = ncb;
            }
            ID3D11PixelShader *ps = g.crov ? (zr ? (cplain ? ps_nr_czu : ps_nr_cz) : (cplain ? ps_nr_cu : ps_nr_c))
                                   : dm ? (zd ? ps_nr_dzd : ps_nr_d) : zr ? ps_nr_z : zd ? ps_nr_zd : ps_nr;
            if (zck) ps = dm ? ps_nr_dze : (!g.im && ps_nr_zen) ? ps_nr_zen : ps_nr_ze;   /* (lane zcull) */
            if (g.im && !g.crov && !zr) {   /* (lane imovd) the lean immediate variants: the first whose removed bits the draw has none of */
                if (imlean_on < 0) { const char *e = getenv("RG_NR_IMLEAN"); imlean_on = e ? atoi(e) : 1; }   /* (perfint) default 1 */
                if (imlean_on) {
                    uint32_t fl;
                    memcpy(&fl, &g.cb[23][0], 4);
                    const int kd = zck ? (dm ? 5 : 4) : (dm ? 2 : 0) + (zd ? 1 : 0);   /* (lane imclear) zcull bit 1: the lean no-depth-output twins */
                    for (int v = imlean_on == 2 ? 2 : 0; v < NRI_N; v++)   /* (2: from gslin on: fewer shader switches) */
                        if (!(fl & nri_off[v]) && ps_nri[v][kd]) { ps = ps_nri[v][kd]; n_imlean[v]++; break; }
                }
            }
            if (imc_fill) ps = imc_fill;   /* (lane imclear) */
            if (force || nb.ps != ps) { S(); ctx->PSSetShader(ps, NULL, 0); nb.ps = ps; }
            ID3D11RasterizerState *r = g.im ? rs_im : (zck == 2 ? rs_ze : zck ? rs_ze0 : zd ? rs_nrzd : rs_nr)[g.cull >= 0 && g.cull <= 2 ? g.cull : 0];
            if (force || nb.rs != r) { S(); ctx->RSSetState(r); nb.rs = r; }
        }
        {
            int vw = g.vp_w * scale, vh = g.vp_h * scale;
            if (force || nb.vpw != vw || nb.vph != vh) { S(); set_viewport(vw, vh); nb.vpw = vw; nb.vph = vh; }
            D3D11_RECT rc = { g.scissor.x0 * scale, g.scissor.y0 * scale, g.scissor.x1 * scale, g.scissor.y1 * scale };
            if (force || memcmp(&rc, &nb.sc, sizeof rc)) { S(); ctx->RSSetScissorRects(1, &rc); nb.sc = rc; }
        }
        {
            /* outputs: colour RTV (u3: colour ordered view instead), depth DSV (the twin) or u2
             * (depth ordered view) */
            ID3D11RenderTargetView *rtv = g.crov ? NULL : ct.rtv;
            ID3D11DepthStencilView *dsv = zd ? zdv : (zt && !zv ? zt->dsv : NULL);
            ID3D11UnorderedAccessView *u2 = zr ? zt->uav : NULL, *u3 = g.crov ? ct.uav : NULL;
            if (force || rtv != nb.rtv || dsv != nb.dsv || u2 != nb.u2 || u3 != nb.u3) {
                S();
                ID3D11UnorderedAccessView *uv[2] = { u2, u3 };
                /* a target switching between output-merger and ordered-view use (counted) */
                if ((u3 && nb_last_rtv_tex == ct.tex) || (rtv && nb_last_uav_tex == ct.tex)) n_om_uav_switch++;
                if (rtv) { nb_last_rtv_tex = ct.tex; nb_last_uav_tex = NULL; }
                if (u3) { nb_last_uav_tex = ct.tex; nb_last_rtv_tex = NULL; }
                ctx->OMSetRenderTargetsAndUnorderedAccessViews(rtv ? 1 : 0, rtv ? &rtv : NULL, dsv, 2, 2, uv, NULL);
                nb.rtv = rtv; nb.dsv = dsv; nb.u2 = u2; nb.u3 = u3;
                nb_srv_stale = true;
            }
        }
        {
            ID3D11ShaderResourceView *srv = tsrv ? tsrv : tx ? tx->srv : NULL;
            if (srv && (force || nb_srv_stale || srv != nb.srv)) {
                S();
                ctx->PSSetShaderResources(0, 1, &srv);
                nb.srv = srv;
                nb_srv_stale = false;
            }
            if (srv) {
                /* ((tgt6) a mesh reading a work buffer's copy, RG_NR_TGT >= 4: its own wrap modes) */
                ID3D11SamplerState *sm = tsrv && g.im ? smp_nr[g.lin ? 1 : 0][1][1]
                                              : smp_nr[g.lin ? 1 : 0][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];
                if ((!tsrv || !g.im) && g.aniso > 1) {   /* ((tgt7) a mesh's live work-buffer copy too) */
                    int a = g.aniso >= 16 ? 3 : g.aniso >= 8 ? 2 : g.aniso >= 4 ? 1 : 0;
                    sm = smp_nr_an[a][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];
                }
                if (!tsrv && tx == &nr_rep_tex) {
                    /* an HD replacement: its mip chain */
                    int a = g.aniso >= 16 ? 3 : g.aniso >= 8 ? 2 : g.aniso >= 4 ? 1 : 0;
                    sm = g.aniso > 1 ? smp_rep_an[a][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0]
                                     : smp_rep[g.lin ? 1 : 0][g.clamp_u ? 1 : 0][g.clamp_v ? 1 : 0];
                }
                if (force || nb.smp != sm) { S(); ctx->PSSetSamplers(0, 1, &sm); nb.smp = sm; }
            }
        }
        float bf[4] = { 0, 0, 0, 0 };
        if (force || nb.bs != bst) { S(); ctx->OMSetBlendState(bst, bf, 0xFFFFFFFFu); nb.bs = bst; }
        {
            const bool ff = zt && !zr;   /* fixed-function depth (a DSV: the twin or a plain target) */
            ID3D11DepthStencilState *dss = ds[ff ? g.zfunc : GZ_OFF][ff && g.zwrite ? 1 : 0];
            if (force || nb.ds != dss) { S(); ctx->OMSetDepthStencilState(dss, 0); nb.ds = dss; }
        }
        nb.live = true;
        size_t q0 = prof_mode == 1 ? pts() : 0;
        n_nd_kind[g.crov ? (zr ? 0 : 1) : zr ? 2 : 3]++;
        {
            /* colour-ROV draws right after another one (a barrier between them): with the same
             * texture / sampler / scissor they could share one draw call */
            ID3D11ShaderResourceView *srv = tsrv ? tsrv : tx ? tx->srv : NULL;
            if (g.crov && !force && nb_last_crov) {
                n_crov_follow++;
                if (srv == nb_last_srv && !memcmp(&nb.sc, &nb_last_sc, sizeof nb.sc)) n_crov_same++;
                if (nb_cb_same) n_crov_cbsame++;
            }
            nb_last_crov = g.crov != 0;
            nb_last_srv = srv;
            nb_last_sc = nb.sc;
        }
        if (zd) n_nd_zdsv++;
        if (g.im) n_nd_im++; else n_nd_mesh++;
        static int dbg_stats = -1, dbg_n;
        if (dbg_stats < 0) { const char *e = getenv("RG_NR_STATS"); dbg_stats = e ? atoi(e) : 0; }
        static long dbg_skip = -1, dbg_seen;
        if (dbg_skip < 0) { const char *e = getenv("RG_NR_STATS_SKIP"); dbg_skip = e ? atol(e) : 0; }
        if (gs_lazy < 0) { const char *e = getenv("RG_NR_GSLAZY"); gs_lazy = e && atoi(e) != 0; }   /* (cut3d2 prototype) */
        if (nb_gs && !(gs_lazy && !g.im && !dbg_stats && g.cb[25][2] != 0.0f && gs_nr)) {
            ctx->GSSetShader(NULL, NULL, 0);   /* (cut3d2 prototype) this draw runs without the clipper */
            nb_gs = false;
        }
        OvdRec *ovr = ovd_on > 0 && !dbg_stats && !(g.im && mc) ? &ovd_tmp : NULL;   /* (lane ovd) */
        if (ovr) { ovd_tmp = OvdRec(); ovd_pre(g, mb, zd, zr, !g.im && g.cb[25][2] != 0.0f && gs_nr, *ovr); }
        if (zck && (zc_mode & 4) && !dbg_stats && !(g.im && (mc || g.nruns > 0))) {   /* (lane zcull) check */
            S();
            const bool clip = !g.im && g.cb[25][2] != 0.0f && gs_nr;
            const int ci = g.cull >= 0 && g.cull <= 2 ? g.cull : 0;
            zc_check(g.im ? 0 : zck == 3 ? 2 : zck, zck == 3, zdv, g.im ? rs_im : rs_nrzd[ci], dm ? ps_nr_dzd : ps_nr_zd, nb.rs, nb.ps, [&]() {
                if (g.im) { ctx->Draw(g.nim, vstart); return; }
                if (clip) { ctx->GSSetShader(gs_nr, NULL, 0); ctx->GSSetConstantBuffers(0, 1, &cb_nr); }
                ctx->DrawIndexed(mb->nidx, 0, 0);
                if (clip) ctx->GSSetShader(nb_gs ? gs_nr : NULL, NULL, 0);
            });
        }
        if (g.im && g.nruns > 0) {
            /* runs of alternating ALPHA (A, B swapped): one blend state each */
            ID3D11BlendState *bsw = dm ? nr_blend_direct(g.abe, g.d_dst_sw, g.d_op_sw, g.d_src, g.cmask)
                                       : nr_blend(g.abe, (g.alpha_abcd & ~0xFu) | ((g.alpha_abcd & 3u) << 2) | ((g.alpha_abcd >> 2) & 3u),
                                                  g.cmask);
            uint32_t at = 0;
            int cur = 0;
            for (int i = 0; i < g.nruns; i++) {
                uint32_t e = g.runs[2 * i], sw = g.runs[2 * i + 1];
                if (e > g.nim) e = g.nim;
                if (e <= at) continue;
                if ((int)sw != cur && bsw) {
                    ID3D11BlendState *b = sw ? bsw : bst;
                    ctx->OMSetBlendState(b, bf, 0xFFFFFFFFu);
                    nb.bs = b;
                    cur = (int)sw;
                }
                ctx->Draw(e - at, at);
                at = e;
            }
        } else if (g.im && mc && pend_n && vstart == pend_start + pend_n) {
            pend_n += g.nim;     /* merged into the pending draw */
            n_crov_merged++;
        } else if (g.im && mc) {
            S();
            pend_start = vstart;
            pend_n = g.nim;
            pend_end = nb.off + (vstart + g.nim) * (uint32_t)sizeof(GpuImVtx);
        } else if (g.im) {
            S();
            ctx->Draw(g.nim, vstart);
            if (dm && g.d_twice) { ctx->Draw(g.nim, vstart); n_direct_twice++; }
            if (dm && g.d_pass2) {
                /* the second draw (AFAIL: the pixels failing the alpha test; F > 1: the pixels with
                 * As > 0x80), with its own shader flags, blend, depth write and colour mask */
                float all[26][4];
                memcpy(all, nb_cb, sizeof all);
                memcpy(&all[1][0], &g.d_fl2, 4);
                D3D11_MAPPED_SUBRESOURCE ms;
                if (SUCCEEDED(ctx->Map(cb_nr, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
                    memcpy(ms.pData, all, sizeof all);
                    ctx->Unmap(cb_nr, 0);
                    memcpy(nb_cb, all, sizeof all);
                    ID3D11BlendState *b2 = nr_blend_direct(g.abe, g.d_dst2, g.d_op2, g.d_src, g.d_cmask2);
                    const bool ff = zt && !zr;
                    ID3D11DepthStencilState *ds2 = ds[ff ? g.zfunc : GZ_OFF][ff && g.d_zwrite2 ? 1 : 0];
                    if (b2 && b2 != nb.bs) { ctx->OMSetBlendState(b2, bf, 0xFFFFFFFFu); nb.bs = b2; }
                    if (ds2 != nb.ds) { ctx->OMSetDepthStencilState(ds2, 0); nb.ds = ds2; }
                    ctx->Draw(g.nim, vstart);
                    n_direct_pass2++;
                    if (g.d_pass3 && g.d_cmask3) {
                        /* the third draw (factor above 1): + max(Cs * F - 1, 0), the part the source clamp cut */
                        memcpy(&all[1][0], &g.d_fl3, 4);
                        if (SUCCEEDED(ctx->Map(cb_nr, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
                            memcpy(ms.pData, all, sizeof all);
                            ctx->Unmap(cb_nr, 0);
                            memcpy(nb_cb, all, sizeof all);
                            ID3D11BlendState *b3 = nr_blend_direct(g.abe, 1, 0, 0, g.d_cmask3);
                            ID3D11DepthStencilState *ds3 = ds[ff ? g.zfunc : GZ_OFF][0];
                            if (b3 && b3 != nb.bs) { ctx->OMSetBlendState(b3, bf, 0xFFFFFFFFu); nb.bs = b3; }
                            if (ds3 != nb.ds) { ctx->OMSetDepthStencilState(ds3, 0); nb.ds = ds3; }
                            ctx->Draw(g.nim, vstart);
                            n_direct_pass3++;
                        }
                    }
                }
            }
        } else if (dbg_stats && dbg_seen++ >= dbg_skip && dbg_n < 4000) {
            /* debugging: pipeline statistics of each native draw (stalls) */
            D3D11_QUERY_DESC qd = { D3D11_QUERY_PIPELINE_STATISTICS, 0 };
            ID3D11Query *q = NULL;
            dev->CreateQuery(&qd, &q);
            if (q) ctx->Begin(q);
            ctx->DrawIndexed(mb->nidx, 0, 0);
            if (q) {
                D3D11_QUERY_DATA_PIPELINE_STATISTICS st = {};
                ctx->End(q);
                while (ctx->GetData(q, &st, sizeof st, 0) == S_FALSE) {}
                if ((d->nbones_rows != 0) == (dbg_stats == 1) || dbg_stats == 3)
                    fprintf(stderr, "nr gpu: mesh %u idx %u bones %d cull %d z %d/%d tex %d: VS %llu prims %llu clipped-in %llu out %llu PS %llu\n",
                            d->mesh.id, mb->nidx, d->nbones_rows, g.cull, (int)g.zfunc, g.zwrite, g.tme,
                            (unsigned long long)st.VSInvocations, (unsigned long long)st.IAPrimitives,
                            (unsigned long long)st.CInvocations, (unsigned long long)st.CPrimitives,
                            (unsigned long long)st.PSInvocations);
                q->Release();
                dbg_n++;
            }
        } else if (g.cb[25][2] != 0.0f && gs_nr) {
            /* a mesh with the VU clipper: GS_nr cuts the triangles it would (unbound after:
             * every other draw of the context runs without a geometry shader) */
            if (gs_lazy) {   /* (cut3d2 prototype) bound once per run of clipper meshes */
                if (!nb_gs) {
                    S();
                    ctx->GSSetShader(gs_nr, NULL, 0);
                    ctx->GSSetConstantBuffers(0, 1, &cb_nr);
                    nb_gs = true;
                }
                ctx->DrawIndexed(mb->nidx, 0, 0);
            } else {
            ctx->GSSetShader(gs_nr, NULL, 0);
            ctx->GSSetConstantBuffers(0, 1, &cb_nr);
            ctx->DrawIndexed(mb->nidx, 0, 0);
            ctx->GSSetShader(NULL, NULL, 0);
            }
            n_nd_clip++;
        } else {
            ctx->DrawIndexed(mb->nidx, 0, 0);
        }
        if (ovr) ovd_post(g, mb, *ovr);   /* (lane ovd) */
        /* depth written: the twin is newer (zd), or the ordered view (zr: the twin is stale) */
        if (zt && (g.zwrite || (dm && g.d_pass2 && g.d_zwrite2)) && g.zfunc != GZ_OFF) {
            if (zd) zt->zst = 2;
            else if (zr) zt->zst = 0;
        }
        if (prof_mode == 1) pev_add(g.im ? PC_NRIM : PC_NR, q0, (double)(g.scissor.x1 - g.scissor.x0) * (g.scissor.y1 - g.scissor.y0) * scale * scale);
        if (nrt_on) nt3 = nrt_now();
        if (!nb_on) unbind_all();
        if (nrt_on) {
            double nt4 = nrt_now();
            nrt_acc[0] += nt1 - nt0; nrt_acc[1] += nt2 - nt1; nrt_acc[2] += nt3 - nt2; nrt_acc[3] += nt4 - nt3;
            if (++nrt_n % 4000 == 0)
                fprintf(stderr, "nr_draw cpu ms per 4000 draws: mesh/tex/blend %.2f, IA+CB %.2f, state+draw %.2f, unbind %.2f\n",
                        nrt_acc[0], nrt_acc[1], nrt_acc[2], nrt_acc[3]);
            if (nrt_n % 4000 == 0) memset(nrt_acc, 0, sizeof nrt_acc);
        }
        return true;
    }

    void kick() override { pend_flush(); ctx->Flush(); }

    /* $RG_GPU_SNAP_FLUSH=1: flush after every early copy (the old behaviour) */
    const bool snap_flush = getenv("RG_GPU_SNAP_FLUSH") && getenv("RG_GPU_SNAP_FLUSH")[0] == '1';

    ID3D11Buffer *snap[SNAP_SLOTS] = {};
    int snap_next = 0;
    int snap_copy(const uint32_t *runs, int nruns) override
    {
        ft_tag(FT_WB);   /* (lane ftime) a read: no op_gen step */
        int k = snap_next;
        if (!snap[k]) {
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = SNAP_BYTES;
            bd.Usage = D3D11_USAGE_STAGING;
            bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(dev->CreateBuffer(&bd, NULL, &snap[k]))) return -1;
        }
        uint32_t at = 0;
#if NR_IMG
        if ((store_rd & SR_HOST) && st_uav) {   /* (gsm stage B) the runs through the store, then copied */
#else
        if (st_uav) {   /* (gsm stage B) the runs through the store, then copied */
#endif
            /* (perf lane) the flush only when one of the runs' blocks has an unsent table entry (tr_runs_dirty) */
            spre_runs(runs, nruns);
            for (int i = 0; i < nruns; i++) {
                if (at + runs[2 * i + 1] > SNAP_BYTES || ((runs[2 * i] | runs[2 * i + 1]) & 3u)) return -1;
                if (!st_read_gpu(runs[2 * i] / 4u, runs[2 * i + 1] / 4u, at)) return -1;
                at += runs[2 * i + 1];
            }
            if (at) {
                D3D11_BOX b = { 0, 0, 0, at, 1, 1 };
                ctx->CopySubresourceRegion(snap[k], 0, 0, 0, 0, st_out, 0, &b);
            }
        }
#if NR_IMG
        else
        for (int i = 0; i < nruns; i++) {
            if (at + runs[2 * i + 1] > SNAP_BYTES) return -1;
            D3D11_BOX b = { runs[2 * i], 0, 0, runs[2 * i] + runs[2 * i + 1], 1, 1 };
            ctx->CopySubresourceRegion(snap[k], 0, at, 0, 0, mem, 0, &b);
            at += runs[2 * i + 1];
        }
#else
        else return -1;
#endif
        /* no Flush here: a frame takes many early copies (one after every batch
         * run that wrote the region), and each flush cost the GS worker driver
         * time; the copy goes with the next kick, snap_map submits it if not */
        if (snap_flush) ctx->Flush();
        snap_next = (k + 1) % SNAP_SLOTS;
        return k;
    }
    const uint8_t *snap_map(int slot) override
    {
        D3D11_MAPPED_SUBRESOURCE m;
        if (slot < 0 || !snap[slot] || FAILED(ctx->Map(snap[slot], 0, D3D11_MAP_READ, 0, &m))) return NULL;
        return (const uint8_t *)m.pData;
    }
    void snap_unmap(int slot) override { if (slot >= 0 && snap[slot]) ctx->Unmap(snap[slot], 0); }

#if NR_IMG
    /* The decoded copy of g's texture rect: cached under the same key and
     * rect, or decoded now (g.dec_new) into the least recently used slot.
     * NULL: sample the mirror. */
    DecTex *dec_get(const GpuDraw &g)
    {
        const GpuRect &rc = g.dec_rect;
        dec_clock++;
        for (DecTex &e : dec)
            if (e.valid && !memcmp(e.key, g.dec_key, sizeof e.key) && !memcmp(&e.rect, &rc, sizeof rc)) {
                e.used = dec_clock;
                n_decode_hits++;
                return &e;
            }
        if (!g.dec_new || !cs_decode) return NULL;
        int w = rc.x1 - rc.x0, h = rc.y1 - rc.y0;
        if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return NULL;
        DecTex *e = NULL;
        if (dec.size() < MAX_DEC) {
            dec.push_back(DecTex());
            e = &dec.back();
            memset(e, 0, sizeof *e);
        } else {
            e = &dec[0];
            for (DecTex &c : dec) if (c.used < e->used) e = &c;
        }
        e->valid = 0;
        if (e->srv && sh.srv[6] == e->srv) {
            /* about to be a UAV: unbind it from the draw path first */
            ID3D11ShaderResourceView *nul = NULL;
            ctx->PSSetShaderResources(6, 1, &nul);
            sh.srv[6] = NULL; sh.srv_res[6] = NULL;
        }
        if (!e->tex || e->tw < w || e->th < h) {
            REL(e->srv); REL(e->uav); REL(e->tex);
            int tw = e->tw > w ? e->tw : w, th = e->th > h ? e->th : h;
            tw = (tw + 63) & ~63; th = (th + 63) & ~63;
            if (tw > 1024) tw = 1024;
            if (th > 1024) th = 1024;
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)tw; td.Height = (UINT)th;
            td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R32_UINT;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &e->tex)) ||
                FAILED(dev->CreateShaderResourceView(e->tex, NULL, &e->srv)) ||
                FAILED(dev->CreateUnorderedAccessView(e->tex, NULL, &e->uav))) {
                REL(e->srv); REL(e->uav); REL(e->tex);
                e->tw = e->th = 0;
                return NULL;
            }
            e->tw = tw; e->th = th;
        }
        GpuDrawCB c = g.cb;
        c.d[3][3] = 0;
        c.d[10][2] = (uint32_t)rc.x0 | ((uint32_t)rc.y0 << 16);
        c.d[10][3] = (uint32_t)rc.x1 | ((uint32_t)rc.y1 << 16);
        ctx->UpdateSubresource(cb_dec, 0, NULL, &c, 0, 0);
#if NR_IMG
        const bool st = (store_rd & SR_DECODE) && st_srv;
#else
        const bool st = true;
#endif   /* (gsm stage B) through the store */
        if (st) spre();
        ctx->CSSetShader(IMGSEL(st, cs_st_decode, cs_decode), NULL, 0);
        ctx->CSSetConstantBuffers(0, 1, &cb_dec);
        if (st) ctx->CSSetShaderResources(12, 1, &st_srv);
#if NR_IMG
        else ctx->CSSetShaderResources(0, 1, &mem_srv);
#endif
        ctx->CSSetShaderResources(5, 1, &clut_srv);
        ctx->CSSetUnorderedAccessViews(0, 1, &e->uav, NULL);
        ctx->Dispatch((UINT)(w + 7) / 8, (UINT)(h + 7) / 8, 1);
        ID3D11UnorderedAccessView *nu = NULL;
        ID3D11ShaderResourceView *ns = NULL;
        ctx->CSSetUnorderedAccessViews(0, 1, &nu, NULL);
        ctx->CSSetShaderResources(0, 1, &ns);
        ctx->CSSetShaderResources(5, 1, &ns);
        ctx->CSSetShaderResources(12, 1, &ns);
        ctx->CSSetShader(NULL, NULL, 0);
        memcpy(e->key, g.dec_key, sizeof e->key);
        e->rect = rc;
        e->valid = 1;
        e->used = dec_clock;
        n_decodes++;
        return e;
    }
#endif

    void put_cb(const GpuDrawCB &cb)
    {
        if (sh.cb_valid && !memcmp(&cb, &sh.cb, sizeof cb)) return;
        ctx->UpdateSubresource(cb_draw, 0, NULL, &cb, 0, 0);
        sh.cb = cb;
        sh.cb_valid = true;
    }

    void set_om_state(ID3D11BlendState *b, ID3D11DepthStencilState *d)
    {
        if (b != sh.bs) { ctx->OMSetBlendState(b, NULL, 0xFFFFFFFF); sh.bs = b; }
        if (d != sh.ds) { ctx->OMSetDepthStencilState(d, 0); sh.ds = d; }
    }

    /* --------------------------------------------------------- display */
    /* the PCRTC composition into disp_tex ((out_w*scale) x (out_h*scale)) */
    bool compose(const GpuDisplay &d)
    {
        op_tag(FT_COMPOSE);   /* (lane ftime) */
        int W = d.out_w * d.scale, H = d.out_h * d.scale;
        if (!disp_tex || disp_w != W || disp_h != H) {
            REL(disp_rtv); REL(disp_srv); REL(disp_tex); REL(disp_staging);
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)W; td.Height = (UINT)H;
            td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &disp_tex))) return false;
            if (FAILED(dev->CreateRenderTargetView(disp_tex, NULL, &disp_rtv))) return false;
            if (FAILED(dev->CreateShaderResourceView(disp_tex, NULL, &disp_srv))) return false;
            td.Usage = D3D11_USAGE_STAGING;
            td.BindFlags = 0;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &disp_staging))) return false;
            disp_w = W; disp_h = H;
        }
#if NR_IMG
        const bool st = (store_rd & SR_DISP) && st_srv && ((d.c[0].en && d.c[0].rt < 0) || (d.c[1].en && d.c[1].rt < 0));   /* (gsm stage B) */
#else
        const bool st = true;   /* (gsm stage B) circuits without a target read the store */
#endif
        if (st) spre();
        unbind_all();
        uint32_t u[8][4] = {};
        u[0][0] = (uint32_t)d.out_w; u[0][1] = (uint32_t)d.out_h; u[0][2] = (uint32_t)d.scale;
        u[0][3] = (uint32_t)(d.field & 1) | ((uint32_t)d.field_sel << 1);
        u[1][0] = (uint32_t)d.x0; u[1][1] = (uint32_t)d.y0;
        u[1][2] = (uint32_t)d.mmod | ((uint32_t)d.slbg << 1); u[1][3] = d.alp;
        u[2][0] = d.bg;
        ID3D11ShaderResourceView *srv[3] = { IMGSEL(st, NULL, mem_srv), NULL, NULL };
        for (int i = 0; i < 2; i++) {
            const GpuCircuit &c = d.c[i];
            int mirror = c.rt < 0;
            u[3 + 2 * i][0] = (uint32_t)(c.en && c.w > 0 && c.h > 0) | ((uint32_t)mirror << 1);
            u[3 + 2 * i][1] = c.fbp; u[3 + 2 * i][2] = c.fbw ? c.fbw : 1;
            u[3 + 2 * i][3] = (uint32_t)c.psm;
            u[4 + 2 * i][0] = (c.dbx & 0xFFFF) | (c.dby << 16);
            u[4 + 2 * i][1] = (uint32_t)c.ox; u[4 + 2 * i][2] = (uint32_t)c.oy;
            u[4 + 2 * i][3] = ((uint32_t)c.w & 0xFFFF) | ((uint32_t)c.h << 16);
            u[7][i] = (uint32_t)(c.rt_scale > 0 ? c.rt_scale : 1);
            u[7][2 + i] = (uint32_t)c.af_hr;
            if (!mirror) srv[1 + i] = targets[c.rt].srv;
        }
        util_cb(u);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->IASetInputLayout(NULL);
        ctx->VSSetShader(vs_quad, NULL, 0);
        ctx->PSSetShader(IMGSEL(st, ps_st_display, ps_display), NULL, 0);
        ctx->PSSetConstantBuffers(0, 1, &cb_util);
        ctx->PSSetShaderResources(0, 3, srv);
        if (st) ctx->PSSetShaderResources(12, 1, &st_srv);
        ctx->RSSetState(rs);
        set_viewport(W, H);
        D3D11_RECT rc = { 0, 0, W, H };
        ctx->RSSetScissorRects(1, &rc);
        ctx->OMSetRenderTargets(1, disp_out ? &disp_out : &disp_rtv, NULL);   /* (gfxquick) RG_PRESENT_NOCOPY */
        ctx->OMSetBlendState(bs[15], NULL, 0xFFFFFFFF);
        ctx->OMSetDepthStencilState(ds[GZ_OFF][0], 0);
        ctx->Draw(3, 0);
        unbind_all();
        if (st) { ID3D11ShaderResourceView *ns = NULL; ctx->PSSetShaderResources(12, 1, &ns); }
        return true;
    }

    int map_copy(ID3D11Texture2D *staging, int W, int H, uint32_t *out)
    {
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m))) return -1;
        for (int y = 0; y < H; y++)
            memcpy(out + (size_t)y * W, (const uint8_t *)m.pData + (size_t)y * m.RowPitch, (size_t)W * 4);
        ctx->Unmap(staging, 0);
        return 0;
    }

    /* Lagged read-back: queue the copy of this frame and return the frame
     * the previous read queued (same size).  With none queued (the first
     * frame, a new size) this frame is returned now and stays queued, so
     * the next read returns it again. */
    int readback_lag(ID3D11Texture2D *src, int W, int H, uint32_t *out)
    {
        LagSlot &cur = lagq[lag_cur], &prev = lagq[lag_cur ^ 1];
        if (!cur.st || cur.w != W || cur.h != H) {
            REL(cur.st);
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)W; td.Height = (UINT)H;
            td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.Usage = D3D11_USAGE_STAGING;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            cur.pending = false;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &cur.st))) { cur.w = cur.h = 0; return -1; }
            cur.w = W; cur.h = H;
        }
        ctx->CopyResource(cur.st, src);
        if (prof) disp_end((double)W * H);
        cur.pending = true;
        ctx->Flush();
        lag_cur ^= 1;
        LagSlot &ret = prev.pending && prev.st && prev.w == W && prev.h == H ? prev : cur;
        int rc = map_copy(ret.st, W, H, out);
        prev.pending = false;
        return rc;
    }

    /* zero-copy presentation (docs/PERF-3D.md): two shared textures with a
     * keyed mutex (the producer acquires key 0 and releases key 1, the
     * presenter's device acquires 1 and releases 0), alternating */
    struct ShareSlot {
        ID3D11Texture2D *tex = NULL;
        IDXGIKeyedMutex *km = NULL;
        HANDLE h = NULL;
        int w = 0, ht = 0;
        ID3D11RenderTargetView *rtv = NULL;   /* (gfxquick) RG_PRESENT_NOCOPY */
    } shs[2];
    int sh_cur = 0;
    void *sh_last = NULL;
    void free_share(ShareSlot &s) { REL(s.rtv); REL(s.km); REL(s.tex); s.h = NULL; s.w = s.ht = 0; }
    /* (gfxquick) $RG_PRESENT_NOCOPY=1: display_post draws its last pass into the shared texture
     * (the same pixels; no CopyResource of the window-sized frame).  0 (default) = the copy.
     * n_share[0] frames copied, [1] drawn in place */
    int share_nocopy = -1;
    uint64_t n_share[2] = {};
    ID3D11RenderTargetView *disp_out = NULL;   /* compose()'s target instead of disp_rtv (not owned) */
    ShareSlot *share_acquire(int W, int H, bool want_rtv)
    {
        sh_last = NULL;
        ShareSlot &s = shs[sh_cur];
        if (share_slot(s, W, H) != 0) return NULL;
        if (want_rtv && !s.rtv && FAILED(dev->CreateRenderTargetView(s.tex, NULL, &s.rtv))) { s.rtv = NULL; return NULL; }
        /* the presenter released it (key 0) after drawing it, at most two frames ago */
        if (s.km->AcquireSync(0, 500) != S_OK) return NULL;
        return &s;
    }
    int share_done(ShareSlot &s, int W, int H)
    {
        if (prof) disp_end((double)W * H);
        s.km->ReleaseSync(1);
        ctx->Flush();
        sh_last = (void *)s.h;
        sh_cur ^= 1;
        return 0;
    }
    int share_out(ID3D11Texture2D *src, int W, int H)
    {
        op_tag(FT_OUT);   /* (lane ftime) */
        ShareSlot *sp = share_acquire(W, H, false);
        if (!sp) return -1;
        ctx->CopyResource(sp->tex, src);
        n_share[0]++;
        return share_done(*sp, W, H);
    }
    int share_slot(ShareSlot &s, int W, int H)
    {
        if (!s.tex || s.w != W || s.ht != H) {
            free_share(s);
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)W; td.Height = (UINT)H;
            td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &s.tex))) return -1;
            IDXGIResource *res = NULL;
            if (FAILED(s.tex->QueryInterface(__uuidof(IDXGIKeyedMutex), (void **)&s.km)) ||
                FAILED(s.tex->QueryInterface(__uuidof(IDXGIResource), (void **)&res)) ||
                FAILED(res->GetSharedHandle(&s.h))) {
                if (res) res->Release();
                free_share(s);
                return -1;
            }
            res->Release();
            s.w = W; s.ht = H;
        }
        return 0;
    }
    void *shared_out() override { return sh_last; }

    int readback(ID3D11Texture2D *staging, ID3D11Texture2D *src, int W, int H, uint32_t *out)
    {
        op_tag(FT_OUT);   /* (lane ftime) */
        if (!out) return share_out(src, W, H);
        if (lag) return readback_lag(src, W, H, out);
        ctx->CopyResource(staging, src);
        if (prof) disp_end((double)W * H);
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m))) return -1;
        for (int y = 0; y < H; y++)
            memcpy(out + (size_t)y * W, (const uint8_t *)m.pData + (size_t)y * m.RowPitch, (size_t)W * 4);
        ctx->Unmap(staging, 0);
        return 0;
    }

    /* ---- (lane ftime 2026-11-26) $RG_NR_REPRESENT=1 (default 0): a window present whose display is the one
     * composed for the present before -- the same display description (the field parity only when the display
     * reads fields, U[0].w) and no backend operation since that could change what it reads (op_gen: every
     * hooked write op -- draws, target / store / mirror / CLUT operations, clears, copies, creates, destroys,
     * a scale change -- counts; composing and presenting do not) -- is not composed and copied again: the
     * shared slot holding that image is handed to the presenter once more (keyed mutex 0 -> 1, no GPU work).
     * Retail cadence and host pacing present every field while the game draws a frame every second one, so
     * every other present is such a repeat.  Only when the slot is free at once (AcquireSync(0, 0)); else the
     * ordinary compose + copy.  The picture is the slot's own bytes: identical by construction. */
    uint64_t op_gen = 1;
    int represent = -1;
    bool rep_ok = false;
    uint64_t rep_gen = 0;
    GpuDisplay rep_d = {};
    HANDLE rep_h = NULL;
    uint64_t n_rep = 0, n_rep_busy = 0, n_rep_miss = 0;
    void op_tag(int cat)
    {
        if (cat != FT_COMPOSE && cat != FT_POST && cat != FT_OUT) op_gen++;
        ft_tag(cat);
    }
    static GpuDisplay rep_norm(const GpuDisplay &d)
    {
        GpuDisplay n;
        memset(&n, 0, sizeof n);
        n = d;
        if (!n.field_sel) n.field = 0;   /* (PS_display reads the parity only with field_sel) */
        return n;
    }
    /* the repeat, when it applies: 1 = presented (sh_last = the slot), 0 = compose as usual */
    int represent_try(const GpuDisplay &d)
    {
        if (represent < 0) { const char *e = getenv("RG_NR_REPRESENT"); represent = e && e[0] == '1'; }
        if (!represent || !disp_tex) return 0;
#if NR_IMG
        const bool st = (store_rd & SR_DISP) && st_srv && ((d.c[0].en && d.c[0].rt < 0) || (d.c[1].en && d.c[1].rt < 0));
#else
        const bool st = true;
#endif
        if (st) spre();   /* (pending store writes reach the store first: they count in op_gen) */
        const GpuDisplay n = rep_norm(d);
        if (!rep_ok || rep_gen != op_gen || memcmp(&n, &rep_d, sizeof n) != 0) { n_rep_miss++; return 0; }
        ShareSlot &s = shs[sh_cur ^ 1];   /* the slot share_done handed out last */
        if (!s.tex || s.h != rep_h || s.w != disp_w || s.ht != disp_h) { n_rep_miss++; return 0; }
        if (s.km->AcquireSync(0, 0) != S_OK) { n_rep_busy++; return 0; }   /* the presenter still has it */
        op_tag(FT_OUT);
        s.km->ReleaseSync(1);
        ctx->Flush();
        sh_last = (void *)s.h;
        n_rep++;
        return 1;
    }
    void represent_note(const GpuDisplay &d, int rc)
    {
        if (represent <= 0) return;
        rep_ok = rc == 0 && sh_last != NULL;
        rep_gen = op_gen;
        rep_d = rep_norm(d);
        rep_h = (HANDLE)sh_last;
    }

    int display(const GpuDisplay &d, uint32_t *out) override
    {
        if (ovd_on > 0) ovd_display();   /* (lane ovd) */
        if (prof_mode == 2) fr_mark();
        disp_q0 = prof_mode == 1 ? pts() : (size_t)-1;
        int rc = -2;
        /* (gfxquick) RG_PRESENT_NOCOPY: the window's frame (out == NULL) composed straight into the
         * shared texture (the display size of the frame before; a size change composes again) */
        if (share_nocopy < 0) { const char *e = getenv("RG_PRESENT_NOCOPY"); share_nocopy = e && e[0] == '1'; }
        if (!out && share_nocopy <= 0 && represent_try(d)) {   /* (lane ftime) RG_NR_REPRESENT */
            ft_display_end();
            return 0;
        }
        if (!out && share_nocopy > 0 && disp_tex) {
            ShareSlot *shd = share_acquire(disp_w, disp_h, true);
            if (shd) {
                disp_out = shd->rtv;
                const bool ok = compose(d);
                disp_out = NULL;
                if (ok && disp_w == shd->w && disp_h == shd->ht) { n_share[1]++; rc = share_done(*shd, disp_w, disp_h); }
                else { shd->km->ReleaseSync(0); sh_last = NULL; if (!ok) return -1; }
            }
        }
        if (rc == -2) {
            if (!compose(d)) return -1;
            rc = readback(disp_staging, disp_tex, disp_w, disp_h, out);
        }
        if ((prof_mode == 1 || prof_mode == 3) && pq_next > 1024) prof_collect();
        if (!out && share_nocopy <= 0) represent_note(d, rc);   /* (lane ftime) RG_NR_REPRESENT */
        else rep_ok = false;
        ft_display_end();   /* (lane ftime) */
        return rc;
    }

    /* ------------------------------------------------------ post chain */
    void free_post(PostTex &t)
    {
        REL(t.rtv); REL(t.srv); REL(t.tex);
        t.w = t.h = 0;
    }

    bool ensure_post(PostTex &t, int w, int h, DXGI_FORMAT fmt)
    {
        if (t.tex && t.w == w && t.h == h && t.fmt == fmt) return true;
        free_post(t);
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = (UINT)w; td.Height = (UINT)h;
        td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
        td.Format = fmt;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&td, NULL, &t.tex))) return false;
        if (FAILED(dev->CreateRenderTargetView(t.tex, NULL, &t.rtv))) return false;
        if (FAILED(dev->CreateShaderResourceView(t.tex, NULL, &t.srv))) return false;
        t.w = w; t.h = h; t.fmt = fmt;
        return true;
    }

    /* one full-viewport pass: src -> dst */
    void post_pass(ID3D11PixelShader *ps, ID3D11ShaderResourceView *src, PostTex &dst,
                   const float pf[4][4], const uint32_t pq[2][4])
    {
        op_tag(FT_POST);   /* (lane ftime) */
        unbind_all();
        uint8_t cbd[6 * 16];
        memcpy(cbd, pf, 64);
        memcpy(cbd + 64, pq, 32);
        ctx->UpdateSubresource(cb_post, 0, NULL, cbd, 0, 0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->IASetInputLayout(NULL);
        ctx->VSSetShader(vs_quad, NULL, 0);
        ctx->PSSetShader(ps, NULL, 0);
        ctx->PSSetConstantBuffers(0, 1, &cb_post);
        ctx->PSSetShaderResources(0, 1, &src);
        ctx->PSSetSamplers(0, 1, &smp_lin);
        ctx->RSSetState(rs);
        set_viewport(dst.w, dst.h);
        D3D11_RECT rc = { 0, 0, dst.w, dst.h };
        ctx->RSSetScissorRects(1, &rc);
        ctx->OMSetRenderTargets(1, &dst.rtv, NULL);
        ctx->OMSetBlendState(bs[15], NULL, 0xFFFFFFFF);
        ctx->OMSetDepthStencilState(ds[GZ_OFF][0], 0);
        ctx->Draw(3, 0);
        unbind_all();
    }

    /* separable resample of the current image (cw x ch) to tw x th */
    bool resample(ID3D11ShaderResourceView *&cur, int &cw, int &ch, int &slot, int tw, int th,
                  int down, int up)
    {
        for (int axis = 0; axis < 2; axis++) {
            int sn = axis ? ch : cw, dn = axis ? th : tw;
            if (sn == dn || dn <= 0) continue;
            int filt = dn < sn ? down : up;
            int ow = axis ? cw : tw, oh = axis ? th : ch;
            PostTex &dst = post[slot];
            if (!ensure_post(dst, ow, oh, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
            float pf[4][4] = { { (float)cw, (float)ch, (float)ow, (float)oh } };
            uint32_t pq[2][4] = { { (uint32_t)axis, (uint32_t)filt, 0, 0 } };
            post_pass(ps_resample, cur, dst, pf, pq);
            cur = dst.srv; cw = ow; ch = oh; slot ^= 1;
        }
        return true;
    }

    int display_post(const GpuDisplay &d, const GpuPost &p, uint32_t *out) override
    {
        rep_ok = false;   /* (lane ftime) RG_NR_REPRESENT: display() only */
        if (ovd_on > 0) ovd_display();   /* (lane ovd) */
        if (!compose(d)) return -1;
        ID3D11ShaderResourceView *cur = disp_srv;
        int cw = disp_w, ch = disp_h, slot = 0;
        const DXGI_FORMAT F16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
        /* 1. supersampling: down to the wanted size */
        if (!resample(cur, cw, ch, slot, p.ssaa_w, p.ssaa_h, p.downsample, p.downsample)) return -1;
        /* 2. FXAA, then sharpening, on the anti-aliased image */
        if (p.fxaa) {
            if (!ensure_post(post[slot], cw, ch, F16)) return -1;
            float pf[4][4] = { { (float)cw, (float)ch, 1.0f / (float)cw, 1.0f / (float)ch } };
            uint32_t pq[2][4] = {};
            post_pass(ps_fxaa, cur, post[slot], pf, pq);
            cur = post[slot].srv; slot ^= 1;
        }
        if (p.sharpen > 0.0f) {
            if (!ensure_post(post[slot], cw, ch, F16)) return -1;
            float pf[4][4] = { { (float)cw, (float)ch, p.sharpen, 0 } };
            uint32_t pq[2][4] = {};
            post_pass(ps_sharpen, cur, post[slot], pf, pq);
            cur = post[slot].srv; slot ^= 1;
        }
        /* 3. to the window rectangle */
        if (!resample(cur, cw, ch, slot, p.final_w, p.final_h, p.downsample, p.upscale)) return -1;
        /* 4. brightness/gamma, output filter -> RGBA8 */
        /* (gfxquick) RG_PRESENT_NOCOPY: for the window (out == NULL) into the shared texture itself */
        if (share_nocopy < 0) { const char *e = getenv("RG_PRESENT_NOCOPY"); share_nocopy = e && e[0] == '1'; }
        const bool nocopy = !out && share_nocopy > 0;
        if (!nocopy)
        if (!ensure_post(post[2], cw, ch, DXGI_FORMAT_R8G8B8A8_UNORM)) return -1;
        if (!post_staging || post_sw != cw || post_sh != ch) {
            REL(post_staging);
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)cw; td.Height = (UINT)ch;
            td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.Usage = D3D11_USAGE_STAGING;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(dev->CreateTexture2D(&td, NULL, &post_staging))) return -1;
            post_sw = cw; post_sh = ch;
        }
        {
            float g = p.gamma > 0.01f ? p.gamma : 1.0f;
            int lines = p.src_lines > 0 ? p.src_lines : ch;
            float lpp = (float)ch / (float)lines;     /* output rows per source line */
            /* scanlines need >= 2 output rows per line; fade in from 1 to 2 */
            float strength = lpp >= 2.0f ? 0.55f : (lpp > 1.0f ? 0.55f * (lpp - 1.0f) : 0.0f);
            float pf[4][4] = { { (float)cw, (float)ch, p.brightness, 1.0f / g },
                               { (float)lines, strength, 0, 0 } };
            uint32_t pq[2][4] = { { (uint32_t)p.output_filter, 0, 0, 0 } };
            if (nocopy) {
                ShareSlot *shd = share_acquire(cw, ch, true);
                if (!shd) return -1;   /* (as a failed share_out: the caller reads frames back) */
                PostTex st;   /* (a view of the shared slot: not owned) */
                st.w = cw; st.h = ch; st.fmt = DXGI_FORMAT_R8G8B8A8_UNORM; st.tex = shd->tex; st.rtv = shd->rtv;
                post_pass(ps_final, cur, st, pf, pq);
                n_share[1]++;
                const int rs = share_done(*shd, cw, ch);
                ft_display_end();   /* (lane ftime) */
                return rs;
            }
            post_pass(ps_final, cur, post[2], pf, pq);
        }
        const int rb = readback(post_staging, post[2].tex, cw, ch, out);
        ft_display_end();   /* (lane ftime) */
        return rb;
    }

    void set_scale(int s) override
    {
        op_gen++;   /* (lane ftime) RG_NR_REPRESENT */
        unbind_all();
        rt_pool_free();
        scale = s;
        REL(disp_rtv); REL(disp_srv); REL(disp_tex); REL(disp_staging);
        disp_w = disp_h = 0;
    }
};

} /* namespace */

GpuBackend *gpu_backend_d3d11_create(const gpu_config *cfg, int scale, char *err, size_t cap)
{
    D3D11Backend *b = new D3D11Backend();
    if (!b->init(cfg, scale, err, cap)) {
        delete b;
        return NULL;
    }
    return b;
}

#endif /* RG_GPU_EXACT || RG_NATIVE_ONLY */
