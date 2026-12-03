/* SPDX-License-Identifier: CC0-1.0
 * (lane ovd 2026-11-16) culling / overdraw census of the D3D11 backend, $RG_NR_OVD=1 (default off):
 * MEASUREMENT ONLY (docs/PERF-3D.md "Culling / overdraw census (2026-11-16)").  Included inside
 * class D3D11Backend (nr_d3d11.cpp), before nr_draw.  With the switch off nothing here runs.
 *
 * Per native draw (mesh or immediate) a pipeline-statistics query around the real draw; per mesh
 * draw sent without culling (GpuNrDraw.cull 0, cull_sign != 0) an extra draw of the same mesh BEFORE
 * the real one, rasterizing only the triangles the game's own cull rule would remove (area * cull_sign
 * > 0), colour mask 0, no depth write, same depth test, in its own statistics query; per mesh draw a
 * CPU pass (welded-edge topology once per mesh id; per draw the screen orientation of every triangle
 * and the screen bounding box with its nearest Z).  Depth-tested mesh draws are kept until their depth
 * target's content is about to change non-monotonically (clear, a Z-ALWAYS depth write, a copy into
 * the twin, destroy / resize, display) and re-drawn then against that final depth: colour mask 0, no
 * depth write, test EQUAL (depth writers) or the draw's own test, in an occlusion query (0 samples =
 * fully hidden); the same with the screen bounding box as one quad at its nearest Z (GEQUAL); closed
 * meshes also with only their back faces (visible back-face samples: what a CULL_BACK rule would
 * change on screen).  Queries are read back without waiting, a few displays later (a pool, no stall
 * per draw).  Output: $RG_NR_OVD_OUT (TSV, one row per display and colour target), a summary at exit.
 * The measurement draws write no colour, depth or UAV: pictures and run hashes are unchanged. */

int ovd_on = -1;
FILE *ovd_f = NULL;
uint32_t ovd_frame = 0;
std::vector<int> ovd_qfree[2];   /* free query indices: 0 pipeline statistics, 1 occlusion */
std::vector<ID3D11Query *> ovd_qall;
ID3D11DepthStencilState *ovd_ds_eq = NULL;
ID3D11Buffer *ovd_box_vb = NULL;
uint32_t ovd_box_off = 0;
enum { OVD_BOX_VERTS = 6 * 4096 };
uint64_t ovd_flush_why[7] = {};            /* clear, Z-ALWAYS write, copy into the twin, destroy/resize, display, twin clone, game frame */
uint32_t ovd_last_rf = 0;
FILE *ovd_topo_f = NULL;
uint64_t ovd_n_rec = 0, ovd_n_wait = 0, ovd_n_unmeasured_im = 0;
struct OvdTopo {
    uint32_t tris = 0;        /* non-degenerate triangles (welded by position) */
    uint32_t closed = 0;      /* 1: every directed edge once, its reverse once */
    uint32_t closed_tris = 0; /* triangles in closed, consistently wound edge-connected components */
};
std::unordered_map<uint32_t, OvdTopo> ovd_topo;
struct OvdRec {
    uint32_t frame = 0;
    int rt = -1, zt = -1;
    uint8_t im = 0, measured = 0, await_rd = 0, cull = 0, closed = 0, opaque = 0, atest = 0, abe = 0;
    uint8_t skinned = 0, zwrite = 0, zfunc = 0, clip = 0, box_ok = 0, flushrec = 0, mirror = 0;
    int q_ps = -1, q_back = -1, q_vis = -1, q_bvis = -1, q_box = -1;
    uint32_t tris = 0, back_tris = 0, unk_tris = 0, closed_tris = 0, cl_comp = 0;
    float cull_sign = 0;
    /* results */
    uint64_t ps = 0, cprim = 0, back_ps = 0, vis = 0, bvis = 0, boxs = 0, geq_ps = 0, geq_s = 0, cov_ps = 0, geqp_ps = 0, occ = 0, cov_s = 0;
    int q_geq = -1, q_geqs = -1, q_cov = -1, q_geqp = -1, q_occ = -1, q_covs = -1;   /* (flush records) */
    uint32_t mesh_id = 0;
    uint32_t imk = 0, nim = 0;   /* (lane imovd) immediate draws: the kind (ovd_imkeys index), vertices, box area (native px) */
    double imarea = 0, imtri = 0, imfail = 0;   /* (triangle area, of it the triangles every vertex of which fails the alpha test) */
    uint16_t got = 0;         /* bits: 1 ps, 2 back, 4 vis, 8 bvis, 16 box, 32 geq, 64 geqs, 128 cov, 256 geqp, 512 occ, 1024 covs */
    /* re-draw state (depth-tested meshes until their target's flush) */
    ID3D11Buffer *vb = NULL, *ib = NULL;
    uint32_t nidx = 0;
    float cb[26][4];
    std::vector<float> bones;
    ID3D11RasterizerState *rs = NULL, *rs_back = NULL;
    ID3D11PixelShader *ps_sh = NULL;
    ID3D11ShaderResourceView *srv = NULL;
    ID3D11SamplerState *smp = NULL;
    int vpw = 0, vph = 0;
    D3D11_RECT sc = {};
    float box[4] = {};        /* GS window coordinates (before the target mapping of row 11) */
    uint32_t zmax = 0;        /* nearest Z (GS units) */
    int rt_w = 0, rt_h = 0;
};
std::deque<OvdRec> ovd_recs;
uint64_t ovd_base = 0;                                     /* sequence number of ovd_recs.front() */
std::unordered_map<int, std::vector<uint64_t>> ovd_pend;   /* depth target -> records awaiting the re-draw */
struct OvdAgg {
    uint64_t v[58];
};
std::map<std::pair<uint32_t, int>, OvdAgg> ovd_agg;
std::map<int, OvdAgg> ovd_tot;
std::map<int, uint32_t> ovd_tot_frames;
std::map<std::pair<uint32_t, int>, std::pair<int, int>> ovd_dims;
std::vector<float> ovd_tx;   /* per-vertex sx, sy, z, ok */
/* per (block of 64 game frames, mesh id): draws, ps, cull-none writer draws, their back PS, visible back samples
 * (written at exit as $RG_NR_OVD_OUT.mesh.tsv: the mesh-level rule "back faces never visible") */
struct OvdMeshAcc { uint64_t draws = 0, ps = 0, cnw = 0, back_ps = 0, bvis = 0; uint32_t closed = 0, closed_tris = 0, tris = 0; };
std::map<std::pair<uint32_t, uint32_t>, OvdMeshAcc> ovd_mesh;
std::string ovd_out_path;
/* (lane imovd 2026-11-26) immediate draws by kind: (game frame, kind) -> draws, vertices, PS, box area;
 * the kind = game task | screen-effect class | target size | path | texture | blend | coverage | depth | mask
 * (written at exit as $RG_NR_OVD_OUT.im.tsv; tools/native/imovd.py groups it) */
std::vector<std::string> ovd_imkeys;
std::unordered_map<std::string, uint32_t> ovd_imkid;
struct OvdImAcc { uint64_t draws = 0, verts = 0, ps = 0; double area = 0, tri = 0, fail = 0; };
std::map<std::pair<uint32_t, uint32_t>, OvdImAcc> ovd_imagg;
void ovd_imkey(const GpuNrDraw &g, OvdRec &r)
{
    static const char *cls[] = { "none", "glare", "tbox_bloom", "dof", "focus", "cblur", "tint", "fade", "pause", "flash", "particles", "shadow" };
    static const char *ab[] = { "s", "d", "0", "?" }, *cc[] = { "as", "ad", "fx", "?" };
    char k[512], bl[32];
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    uint32_t aor = 0, cor = 0;   /* vertex alpha / colour bits over the draw */
    for (uint32_t i = 0; i < g.nim; i++) {
        aor |= g.im[i].rgba >> 24; cor |= g.im[i].rgba & 0xFFFFFFu;
        x0 = std::min(x0, g.im[i].x); x1 = std::max(x1, g.im[i].x);
        y0 = std::min(y0, g.im[i].y); y1 = std::max(y1, g.im[i].y);
    }
    x0 -= g.cb[11][0]; x1 -= g.cb[11][0]; y0 -= g.cb[11][1]; y1 -= g.cb[11][1];
    x0 = std::max(x0, (float)g.scissor.x0); y0 = std::max(y0, (float)g.scissor.y0);
    x1 = std::min(x1, (float)g.scissor.x1); y1 = std::min(y1, (float)g.scissor.y1);
    double a = x1 > x0 && y1 > y0 ? (double)(x1 - x0) * (y1 - y0) : 0.0;
    double tp = (double)std::max(1, g.rt_w) * std::max(1, g.rt_h);
    const char *cov = a >= 0.9 * tp ? "full" : a >= 0.25 * tp ? "large" : a >= 0.02 * tp ? "mid" : "small";
    if (!g.abe) snprintf(bl, sizeof bl, "none");
    else snprintf(bl, sizeof bl, "(%s-%s)%s+%s", ab[g.alpha_abcd & 3], ab[(g.alpha_abcd >> 2) & 3], cc[(g.alpha_abcd >> 4) & 3], ab[(g.alpha_abcd >> 6) & 3]);
    uint32_t fl;
    memcpy(&fl, &g.cb[23][0], 4);
    uint32_t at;
    memcpy(&at, &g.cb[23][1], 4);
    const uint32_t C = (g.alpha_abcd >> 4) & 3;
    /* the source term's vertex side: a0 every vertex alpha 0, fix0 FIX 0 (C = FIX), rgb0 every vertex colour 0 */
    const char *src = g.abe && C == 2 && (at >> 24) == 0 ? "fix0" : !aor ? "a0" : !cor ? "rgb0" : "-";
    /* the shader paths the flags select (PS_nr): tex = plain Sample, gslin, nattap, subph, box, foclp, sharp, shuf, snap, fog, ate */
    char fls[96];
    snprintf(fls, sizeof fls, "%s%s%s%s%s%s%s%s%s%s%s%s",
             !(fl & 1u) ? "notex" : (fl & 0x10000000u) ? "foclp" : (fl & 0x4000000u) ? (g.cb[22][2] != 0.0f ? "boxtwin" : "box")
             : (fl & 0x800u) ? "nattap" : (fl & 0x1000u) ? "subph" : (fl & 0x4000u) ? "gslin" : (fl & 0x8000u) ? "sharp" : "sample",
             (fl & 0x400u) ? "+snap" : "", (fl & 2u) ? "+fog" : "", (fl & 4u) ? "+ate" : "", (fl & 0x8000000u) ? "+shuf" : "",
             (fl & 0x200u) ? "+ct24" : "", (fl & 0x2000u) ? "+ct16" : "", (fl & 8u) ? "+fba" : "", (fl & 0x40u) ? "+fixf" : "",
             (fl & 0x80u) ? "+adest" : "", (fl & 0x100u) ? "+fault" : "", g.direct && g.d_pass3 ? "+p3" : g.direct && g.d_pass2 ? "+p2" : g.direct && g.d_twice ? "+x2" : "");
    const char *tex = !g.tme ? "notex" : g.tex_rt >= 0 ? (g.tex_snap ? "snap" : "rt") : g.rep ? "rep" : "dec";
    snprintf(k, sizeof k, "%s\t%s\t%dx%d\t%s\t%s\t%s\t%s\t%s%s\tm%X%s%s\t%s\t%s",
             g.ovd_task ? g.ovd_task : "(null)", g.ovd_cls >= 0 && g.ovd_cls < 12 ? cls[g.ovd_cls] : "-", g.rt_w, g.rt_h,
             g.crov ? "crov" : g.direct ? "direct" : "om", tex, bl, cov,
             g.depth_rt < 0 || g.zfunc == GZ_OFF ? "z-" : g.zfunc == GZ_ALWAYS ? "zA" : "zT", g.depth_rt >= 0 && g.zwrite ? "w" : "",
             g.cmask, (fl & 4u) ? " ate" : "", g.nruns > 0 ? " runs" : "", src, fls);
    auto it = ovd_imkid.find(k);
    if (it == ovd_imkid.end()) { it = ovd_imkid.emplace(k, (uint32_t)ovd_imkeys.size()).first; ovd_imkeys.push_back(k); }
    r.imk = it->second;
    r.nim = g.nim;
    r.imarea = a;
    /* triangle area (native px) and the share whose three vertex alphas all fail the alpha test where the source
     * alpha is the vertex's (no texture, or no TCC / MODULATE... only the vertex's: untextured or TCC off): an
     * estimate of what culling those primitives would save (interpolated alpha lies between the vertices') */
    {
        uint32_t at2;
        memcpy(&at2, &g.cb[23][1], 4);
        const bool va = !(fl & 1u) || !(fl & 16u);
        const uint32_t atst = at2 & 7u, aref = (at2 >> 8) & 255u;
        double ta = 0, fa = 0;
        for (uint32_t i = 0; i + 2 < g.nim; i += 3) {
            const GpuImVtx *v = &g.im[i];
            double ar = 0.5 * fabs((double)(v[1].x - v[0].x) * (v[2].y - v[0].y) - (double)(v[2].x - v[0].x) * (v[1].y - v[0].y));
            ta += ar;
            if (!(fl & 4u) || !va) continue;
            uint32_t a0 = v[0].rgba >> 24, a1 = v[1].rgba >> 24, a2 = v[2].rgba >> 24;
            uint32_t mn = std::min(a0, std::min(a1, a2)), mx = std::max(a0, std::max(a1, a2));
            bool f = atst == 0u || (atst == 2u && mn >= aref) || (atst == 3u && mn > aref) || (atst == 4u && mn == mx && mn != aref) ||
                     (atst == 5u && mx < aref) || (atst == 6u && mx <= aref) || (atst == 7u && mn == mx && mn == aref);
            if (f) fa += ar;
        }
        r.imtri = ta;
        r.imfail = fa;
    }
}
struct nr_ovd_vtx { int16_t p[4]; int8_t n[4]; int16_t uv[2]; uint8_t col[4]; uint8_t bi[4]; uint8_t bw[4]; };   /* nr_mesh.h nr_vtx */
OvdRec ovd_tmp;

/* column names of OvdAgg (the TSV header after frame, rt, w, h) */
static const char *ovd_col(int i)
{
    static const char *n[] = {
        "mesh_draws", "mesh_tris", "mesh_cprim", "mesh_ps",                               /* 0-3 */
        "im_draws", "im_ps",                                                              /* 4-5 */
        "cull_draws", "cull_tris",                                                        /* 6-7: sent with the cull flag */
        "cn_draws", "cn_tris", "cn_back_tris", "cn_unk_tris", "cn_back_ps", "cn_ps",      /* 8-13: cull none (cull_sign != 0) */
        "c0_draws", "c0_tris", "c0_back_tris", "c0_back_ps", "c0_ps", "c0_bvis",          /* 14-19: + closed mesh, no alpha blend */
        "c1_draws", "c1_tris", "c1_back_tris", "c1_back_ps", "c1_ps", "c1_bvis",          /* 20-25: + no alpha test */
        "c0_skin_back_ps", "cc_back_ps_est",                                              /* 26-27: c0 skinned; closed-component share (no blend) */
        "rd_draws", "rd_ps", "rd_tris",                                                   /* 28-30: re-drawn against the final depth */
        "hid_draws", "hid_ps", "hid_tris",                                                /* 31-33: 0 samples */
        "box_draws", "boxhid_draws", "boxhid_ps", "boxhid_tris",                          /* 34-37: screen box decidable / hidden */
        "wr_draws", "wr_ps", "wr_vis",                                                    /* 38-40: depth writers re-drawn: PS, visible samples */
        "rd_pass_ps",                                                                     /* 41: PS invocations of the EQUAL re-draw passes */
        "mirror_draws", "unmeasured_mesh", "cn_closed_draws", "cn_closed_back_ps",       /* 42-45 (cn_closed: closed incl. blended) */
        "geq_pass_ps", "geq_pass_samples", "cov_pass_ps",                                 /* 46-48: re-draws GEQUAL (no write) / no depth test, whole pass */
        "rd_vis", "geqp_pass_ps",                                                         /* 49-50: visible samples of every re-drawn draw; pass B with PS_nr (no depth output) */
        "cnw_back_ps", "cnw_bvis", "cnw_bv0_back_ps", "cnw_bv0_draws", "cnw_draws",
        "mesh_samples", "cov_pass_samples" };   /* 56: samples passing the real draws' depth test (in submission order); 57: pass C samples (no depth test: discards) */   /* 51-55: cull-none depth writers: back PS, visible back samples, draws whose back faces are all hidden */
    return i < (int)(sizeof n / sizeof n[0]) ? n[i] : "x";
}

bool ovd_enabled()
{
    if (ovd_on < 0) {
        const char *e = getenv("RG_NR_OVD");
        ovd_on = e && atoi(e) != 0 ? 1 : 0;
        if (ovd_on) {
            const char *o = getenv("RG_NR_OVD_OUT");
            if (o && o[0]) {
                ovd_out_path = o;
                ovd_f = fopen(o, "w");
                if (ovd_f) {
                    fprintf(ovd_f, "frame\trt\tw\th");
                    for (int i = 0; i < 58; i++) fprintf(ovd_f, "\t%s", ovd_col(i));
                    fprintf(ovd_f, "\n");
                }
            }
            const char *tp = getenv("RG_NR_OVD_TOPO");
            if (tp && tp[0]) {
                ovd_topo_f = fopen(tp, "w");
                if (ovd_topo_f) fprintf(ovd_topo_f, "id\tnvtx\twelded\ttris\tclosed\tclosed_tris\tboundary_edges\tdup_edges\n");
            }
            fprintf(stderr, "nr ovd: culling / overdraw census on (scale %d, out %s)\n", scale, ovd_f ? o : "(none)");
        }
    }
    return ovd_on > 0;
}
ID3D11Query *ovd_q(int kind, int *idx)
{
    if (!ovd_qfree[kind].empty()) { *idx = ovd_qfree[kind].back(); ovd_qfree[kind].pop_back(); return ovd_qp(*idx); }
    ID3D11Query *q = NULL;
    D3D11_QUERY_DESC qd = { kind ? D3D11_QUERY_OCCLUSION : D3D11_QUERY_PIPELINE_STATISTICS, 0 };
    if (FAILED(dev->CreateQuery(&qd, &q))) { *idx = -1; return NULL; }
    ovd_qall.push_back(q);
    *idx = (int)(ovd_qall.size() - 1) | (kind << 30);   /* the index into ovd_qall, the kind in bit 30 */
    return q;
}
ID3D11Query *ovd_qp(int idx) { return idx < 0 ? NULL : ovd_qall[idx & 0x3FFFFFFF]; }
void ovd_qret(int idx) { if (idx >= 0) ovd_qfree[idx >> 30].push_back(idx); }

/* the welded-edge topology of a mesh (once per id) */
const OvdTopo &ovd_topo_of(const gpu_nr_mesh &m)
{
    auto it = ovd_topo.find(m.id);
    if (it != ovd_topo.end()) return it->second;
    OvdTopo t;
    const uint8_t *vx = (const uint8_t *)m.vtx;
    if (vx && m.idx && m.stride == 28 && m.nidx >= 3) {
        std::unordered_map<uint64_t, uint32_t> weld;
        std::vector<uint32_t> wid(m.nvtx);
        for (uint32_t i = 0; i < m.nvtx; i++) {
            const int16_t *p = (const int16_t *)(vx + (size_t)i * 28);
            uint64_t k = (uint64_t)(uint16_t)p[0] | ((uint64_t)(uint16_t)p[1] << 16) | ((uint64_t)(uint16_t)p[2] << 32);
            auto w = weld.emplace(k, (uint32_t)weld.size());
            wid[i] = w.first->second;
        }
        uint32_t nt = m.nidx / 3;
        std::vector<uint32_t> tv;   /* welded corners of the non-degenerate triangles */
        tv.reserve(nt * 3);
        for (uint32_t i = 0; i < nt; i++) {
            uint32_t a = m.idx[3 * i], b = m.idx[3 * i + 1], c = m.idx[3 * i + 2];
            if (a >= m.nvtx || b >= m.nvtx || c >= m.nvtx) continue;
            a = wid[a]; b = wid[b]; c = wid[c];
            if (a == b || b == c || a == c) continue;
            tv.push_back(a); tv.push_back(b); tv.push_back(c);
        }
        t.tris = (uint32_t)(tv.size() / 3);
        std::unordered_map<uint64_t, uint32_t> de;   /* directed edge -> count */
        de.reserve(tv.size() * 2);
        for (size_t i = 0; i < tv.size(); i += 3)
            for (int e = 0; e < 3; e++) de[((uint64_t)tv[i + e] << 32) | tv[i + (e + 1) % 3]]++;
        /* components through shared (undirected) edges: union-find over triangles */
        std::vector<uint32_t> par(t.tris);
        for (uint32_t i = 0; i < t.tris; i++) par[i] = i;
        auto find = [&](uint32_t x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; };
        std::unordered_map<uint64_t, uint32_t> first;   /* undirected edge -> a triangle */
        first.reserve(tv.size() * 2);
        std::vector<uint8_t> bad(t.tris, 0);
        bool all = t.tris > 0;
        for (uint32_t i = 0; i < t.tris; i++)
            for (int e = 0; e < 3; e++) {
                uint32_t a = tv[3 * i + e], b = tv[3 * i + (e + 1) % 3];
                auto f = de.find(((uint64_t)a << 32) | b);
                auto r = de.find(((uint64_t)b << 32) | a);
                if (f->second != 1 || r == de.end() || r->second != 1) { bad[i] = 1; all = false; }
                uint64_t u = a < b ? (((uint64_t)a << 32) | b) : (((uint64_t)b << 32) | a);
                auto fs = first.emplace(u, i);
                if (!fs.second) { uint32_t x = find(i), y = find(fs.first->second); if (x != y) par[x] = y; }
            }
        std::unordered_map<uint32_t, std::pair<uint32_t, uint8_t>> comp;   /* root -> triangles, any bad */
        for (uint32_t i = 0; i < t.tris; i++) { auto &c = comp[find(i)]; c.first++; c.second |= bad[i]; }
        for (auto &c : comp) if (!c.second.second) t.closed_tris += c.second.first;
        t.closed = all ? 1 : 0;
        if (ovd_topo_f) {
            uint32_t nb = 0, nd = 0;   /* directed edges without a reverse; directed edges used more than once */
            for (auto &e : de) {
                if (e.second > 1) nd++;
                if (!de.count((e.first << 32) | (e.first >> 32))) nb++;
            }
            fprintf(ovd_topo_f, "%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n", m.id, m.nvtx, (unsigned)weld.size(), t.tris, t.closed, t.closed_tris, nb, nd);
        }
    }
    return ovd_topo[m.id] = t;
}

/* per draw: screen orientation of every triangle (back = the game's cull rule would remove it),
 * the screen box of the vertices and their nearest Z (as VS_nr places them) */
void ovd_cpu(const GpuNrDraw &g, OvdRec &r)
{
    const gpu_nr_mesh &m = g.d->mesh;
    const uint8_t *vx = (const uint8_t *)m.vtx;
    r.tris = m.nidx / 3;
    if (!vx || !m.idx || m.stride != 28) return;
    const float (*R)[4] = g.cb;
    uint32_t var;
    memcpy(&var, &R[22][0], 4);
    const bool skin = (var & 1u) && g.d->nbones_rows;
    const bool zs = (var & (8u | 1024u | 16384u)) != 0;
    ovd_tx.resize((size_t)m.nvtx * 4);
    float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f, zmx = 0;
    bool allok = true;
    for (uint32_t i = 0; i < m.nvtx; i++) {
        const nr_ovd_vtx *v = (const nr_ovd_vtx *)(vx + (size_t)i * 28);
        float p[3] = { v->p[0] * (1.0f / 32768.0f) * R[4][0], v->p[1] * (1.0f / 32768.0f) * R[4][1], v->p[2] * (1.0f / 32768.0f) * R[4][2] };
        if (skin) {
            float ap[3] = { 0, 0, 0 };
            for (int k = 0; k < 4; k++) {
                float w = (float)v->bw[k] * (1.0f / 255.0f);
                if (w == 0.0f) continue;
                const float (*B)[4] = g.d->bones;
                int row = v->bi[k];
                if (row > 252) continue;
                for (int j = 0; j < 3; j++)
                    ap[j] += B[row][j] * p[0] * w + B[row + 1][j] * p[1] * w + B[row + 2][j] * p[2] * w + B[row + 3][j] * w;
            }
            p[0] = ap[0]; p[1] = ap[1]; p[2] = ap[2];
        }
        float c[4];
        for (int j = 0; j < 4; j++) c[j] = R[0][j] * p[0] + R[1][j] * p[1] + R[2][j] * p[2] + R[3][j];
        float *o = &ovd_tx[(size_t)i * 4];
        if (!(c[3] > 0.0f)) { o[3] = 0; allok = false; continue; }
        float q = 1.0f / c[3];
        float z = c[2] * q;
        if (zs) z = std::min(z * R[10][0], R[10][1]);
        z = std::max(0.0f, std::min(z, R[10][2]));
        o[0] = c[0] * q; o[1] = c[1] * q; o[2] = z; o[3] = 1;
        bx0 = std::min(bx0, o[0]); bx1 = std::max(bx1, o[0]);
        by0 = std::min(by0, o[1]); by1 = std::max(by1, o[1]);
        zmx = std::max(zmx, z);
    }
    uint32_t back = 0, unk = 0;
    for (uint32_t t = 0; t + 2 < m.nidx; t += 3) {
        uint32_t a = m.idx[t], b = m.idx[t + 1], c = m.idx[t + 2];
        if (a >= m.nvtx || b >= m.nvtx || c >= m.nvtx) { unk++; continue; }
        const float *A = &ovd_tx[(size_t)a * 4], *Bv = &ovd_tx[(size_t)b * 4], *C = &ovd_tx[(size_t)c * 4];
        if (!A[3] || !Bv[3] || !C[3]) { unk++; continue; }
        float area = (Bv[0] - A[0]) * (C[1] - A[1]) - (C[0] - A[0]) * (Bv[1] - A[1]);
        if (area * r.cull_sign > 0.0f) back++;
    }
    r.back_tris = back;
    r.unk_tris = unk;
    if (allok && m.nvtx) {
        r.box_ok = 1;
        r.box[0] = floorf(bx0) - 1; r.box[1] = floorf(by0) - 1; r.box[2] = ceilf(bx1) + 1; r.box[3] = ceilf(by1) + 1;
        double zq = (double)zmx * (1.0 + 1.0 / 1048576.0) + 256.0;
        r.zmax = zq >= 4294967295.0 ? 0xFFFFFFFFu : (uint32_t)zq;
    }
}

/* nr_draw: a mesh draw about to be issued with its state bound (nb): the back-face draw of a
 * cull-none mesh, then the statistics query of the real draw begins */
void ovd_pre(const GpuNrDraw &g, NrMeshBuf *mb, bool zd, bool zr, bool clip, OvdRec &r)
{
    r.frame = ovd_frame;
    r.rt = g.color_rt;
    r.zt = g.depth_rt;
    r.im = g.im ? 1 : 0;
    r.rt_w = targets[g.color_rt].w;
    r.rt_h = targets[g.color_rt].h;
    if (zr) return;   /* depth through the ordered view (RG_NR_ZDSV=0 / colour ROV): not measured */
    r.measured = 1;
    if (g.im) ovd_imkey(g, r);   /* (lane imovd) */
    if (!g.im) {
        const gpu_nr_draw *d = g.d;
        uint32_t fl, at;
        memcpy(&fl, &g.cb[23][0], 4);
        memcpy(&at, &g.cb[23][1], 4);
        r.abe = (fl & 32u) ? 1 : 0;
        r.atest = (fl & 4u) && (at & 7u) != 1u ? 1 : 0;
        r.cull = (uint8_t)g.cull;
        r.cull_sign = d->cull_sign;
        r.mirror = d->cull_sign < 0.0f ? 1 : 0;
        r.skinned = d->nbones_rows ? 1 : 0;
        r.zfunc = (uint8_t)(g.depth_rt >= 0 ? g.zfunc : GZ_OFF);
        r.zwrite = g.depth_rt >= 0 && g.zwrite ? 1 : 0;
        r.clip = clip ? 1 : 0;
        const OvdTopo &tp = ovd_topo_of(d->mesh);
        r.closed = (uint8_t)tp.closed;
        r.closed_tris = tp.closed_tris;
        r.cl_comp = tp.tris;
        r.mesh_id = d->mesh.id;
        ovd_cpu(g, r);
        if (g.cull == 0 && d->cull_sign != 0.0f) {
            /* only the faces the game's rule would cull: area * cull_sign > 0; area > 0 = clockwise =
             * D3D11 front -> keep front (cull back, state 2) when cull_sign > 0 */
            ID3D11RasterizerState *rb = (zd ? rs_nrzd : rs_nr)[d->cull_sign > 0.0f ? 2 : 1];
            r.rs_back = rb;
            ID3D11Query *q = ovd_q(0, &r.q_back);
            if (q) {
                const bool ff = g.depth_rt >= 0 && !zr;
                float bf[4] = { 0, 0, 0, 0 };
                ctx->RSSetState(rb);
                ctx->OMSetBlendState(bs[0], bf, 0xFFFFFFFFu);
                ctx->OMSetDepthStencilState(ds[ff ? g.zfunc : GZ_OFF][0], 0);
                ctx->Begin(q);
                if (clip && !nb_gs) { ctx->GSSetShader(gs_nr, NULL, 0); ctx->GSSetConstantBuffers(0, 1, &cb_nr); }
                ctx->DrawIndexed(mb->nidx, 0, 0);
                if (clip && !nb_gs) ctx->GSSetShader(NULL, NULL, 0);
                ctx->End(q);
                ctx->RSSetState(nb.rs);
                ctx->OMSetBlendState(nb.bs, bf, 0xFFFFFFFFu);
                ctx->OMSetDepthStencilState(nb.ds, 0);
            }
        }
    }
    ID3D11Query *q = ovd_q(0, &r.q_ps);
    if (q) ctx->Begin(q);
    if (!g.im && (q = ovd_q(1, &r.q_occ)) != NULL) ctx->Begin(q);
}
/* ... the real draw issued: end its query, keep the record (and the re-draw state) */
void ovd_post(const GpuNrDraw &g, NrMeshBuf *mb, OvdRec &r)
{
    if (r.q_ps >= 0) ctx->End(ovd_qp(r.q_ps));
    if (r.q_occ >= 0) ctx->End(ovd_qp(r.q_occ));
    if (r.measured && !g.im && mb && r.zt >= 0 && r.zfunc != GZ_OFF && nb.dsv && !(r.zfunc == GZ_ALWAYS && !r.zwrite)) {
        r.await_rd = 1;
        r.vb = mb->vb; r.vb->AddRef();
        r.ib = mb->ib; r.ib->AddRef();
        r.nidx = mb->nidx;
        memcpy(r.cb, nb_cb, sizeof r.cb);
        if (r.skinned) r.bones.assign(&g.d->bones[0][0], &g.d->bones[0][0] + 1024);
        r.rs = nb.rs;
        r.ps_sh = nb.ps;
        r.srv = nb.srv; if (r.srv) r.srv->AddRef();
        r.smp = nb.smp;
        r.vpw = nb.vpw; r.vph = nb.vph;
        r.sc = nb.sc;
        ovd_pend[r.zt].push_back(ovd_base + ovd_recs.size());
    }
    ovd_recs.push_back(std::move(r));
    ovd_n_rec++;
}

/* nr_draw, before anything is bound: will this draw change its depth target non-monotonically? */
void ovd_draw_check(const GpuNrDraw &g, bool zd)
{
    /* the game frame: the mesh record's frame number (nr_scene.c build_cb, nr_frame_begin count) */
    if (!g.im && g.d && g.d->rt_frame && g.d->rt_frame != ovd_last_rf) {
        ovd_last_rf = g.d->rt_frame;
        ovd_flush_all(6);
        ovd_frame++;
        ovd_resolve(false);
    }
    if (g.depth_rt < 0) return;
    auto it = ovd_pend.find(g.depth_rt);
    if (it == ovd_pend.end() || it->second.empty()) return;
    Target &t = targets[g.depth_rt];
    if (zd && t.zst == 0) ovd_flush(g.depth_rt, 2);
    else if (g.zwrite && g.zfunc == GZ_ALWAYS) ovd_flush(g.depth_rt, 1);
}

/* re-draw the kept mesh draws of depth target zt against its depth as it is now */
void ovd_flush(int zt, int why)
{
    auto it = ovd_pend.find(zt);
    if (it == ovd_pend.end() || it->second.empty()) return;
    std::vector<uint64_t> L;
    L.swap(it->second);
    ovd_flush_why[why]++;
    Target &t = targets[zt];
    ID3D11DepthStencilView *dsv = t.zdsv ? t.zdsv : t.dsv;
    unbind_all();
    if (!ovd_ds_eq) {
        D3D11_DEPTH_STENCIL_DESC d = {};
        d.DepthEnable = TRUE;
        d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        d.DepthFunc = D3D11_COMPARISON_EQUAL;
        dev->CreateDepthStencilState(&d, &ovd_ds_eq);
    }
    if (!ovd_box_vb) {
        D3D11_BUFFER_DESC bd = {};
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        bd.ByteWidth = OVD_BOX_VERTS * (UINT)sizeof(GpuImVtx);
        dev->CreateBuffer(&bd, NULL, &ovd_box_vb);
        ovd_box_off = OVD_BOX_VERTS;
    }
    if (!dsv || !ovd_ds_eq || !ovd_box_vb) {
        for (uint64_t s : L) { if (s < ovd_base) continue; OvdRec &r = ovd_recs[(size_t)(s - ovd_base)]; ovd_rd_release(r); r.await_rd = 0; }
        return;
    }
    float bf[4] = { 0, 0, 0, 0 };
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->OMSetRenderTargets(0, NULL, dsv);
    ctx->OMSetBlendState(bs[0], bf, 0xFFFFFFFFu);
    ID3D11Buffer *cbs[2] = { cb_nr, cb_nr_bones };
    ctx->VSSetConstantBuffers(0, 2, cbs);
    ctx->PSSetConstantBuffers(0, 1, &cb_nr);
    OvdRec pr;   /* the pass's statistics (a record of its own: rd_pass_ps) */
    pr.flushrec = 1;
    pr.measured = 1;
    pr.rt = -1;
    bool first = true;
    ID3D11Query *pq = ovd_q(0, &pr.q_ps);
    if (pq) ctx->Begin(pq);
    std::vector<OvdRec *> rl;
    for (uint64_t s : L) {
        if (s < ovd_base) continue;
        OvdRec &r = ovd_recs[(size_t)(s - ovd_base)];
        if (r.await_rd) rl.push_back(&r);
    }
    if (!rl.empty()) { pr.frame = rl[0]->frame; pr.rt = rl[0]->rt; first = false; }
    D3D11_MAPPED_SUBRESOURCE ms;
    /* pass A: per record EQUAL (writers) / own test, back faces of closed meshes, the screen box */
    for (OvdRec *rp : rl) {
        OvdRec &r = *rp;
        if (!ovd_bind_rec(r)) continue;
        ctx->OMSetDepthStencilState(r.zwrite ? ovd_ds_eq : ds[r.zfunc][0], 0);
        ID3D11Query *q = ovd_q(1, &r.q_vis);
        if (q) { ctx->Begin(q); ctx->DrawIndexed(r.nidx, 0, 0); ctx->End(q); }
        if (r.rs_back && r.zwrite) {
            ctx->RSSetState(r.rs_back);
            q = ovd_q(1, &r.q_bvis);
            if (q) { ctx->Begin(q); ctx->DrawIndexed(r.nidx, 0, 0); ctx->End(q); }
        }
        if (r.clip) ctx->GSSetShader(NULL, NULL, 0);
        if (r.box_ok) {
            if (ovd_box_off + 6 > OVD_BOX_VERTS) ovd_box_off = 0;
            D3D11_MAP mode = ovd_box_off ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
            if (SUCCEEDED(ctx->Map(ovd_box_vb, 0, mode, 0, &ms))) {
                GpuImVtx *v = (GpuImVtx *)ms.pData + ovd_box_off;
                const float xs[6] = { r.box[0], r.box[2], r.box[0], r.box[2], r.box[2], r.box[0] };
                const float ys[6] = { r.box[1], r.box[1], r.box[3], r.box[1], r.box[3], r.box[3] };
                for (int k = 0; k < 6; k++) {
                    memset(&v[k], 0, sizeof v[k]);
                    v[k].x = xs[k]; v[k].y = ys[k]; v[k].z = r.zmax; v[k].q = 1.0f;
                }
                ctx->Unmap(ovd_box_vb, 0);
                UINT st = (UINT)sizeof(GpuImVtx), of = 0;
                ctx->IASetVertexBuffers(0, 1, &ovd_box_vb, &st, &of);
                ctx->IASetInputLayout(layout_im);
                ctx->VSSetShader(vs_im, NULL, 0);
                ctx->PSSetShader(NULL, NULL, 0);
                ctx->RSSetState(rs_im);
                ctx->OMSetDepthStencilState(ds[GZ_GEQUAL][0], 0);
                q = ovd_q(1, &r.q_box);
                if (q) { ctx->Begin(q); ctx->Draw(6, ovd_box_off); ctx->End(q); }
                ovd_box_off += 6;
            }
        }
    }
    if (pq) ctx->End(pq);
    /* pass B: every record with its own test (GEQUAL / GREATER, no write) against the final depth, one
     * statistics + one occlusion query (PS invocations vs passing samples: early depth rejection) */
    if (!rl.empty()) {
        ID3D11Query *qb = ovd_q(0, &pr.q_geq), *qs = ovd_q(1, &pr.q_geqs);
        if (qb) ctx->Begin(qb);
        if (qs) ctx->Begin(qs);
        for (OvdRec *rp : rl) {
            if (!ovd_bind_rec(*rp)) continue;
            ctx->OMSetDepthStencilState(ds[rp->zfunc == GZ_ALWAYS ? GZ_GEQUAL : rp->zfunc][0], 0);
            ctx->DrawIndexed(rp->nidx, 0, 0);
            if (rp->clip) ctx->GSSetShader(NULL, NULL, 0);
        }
        if (qs) ctx->End(qs);
        if (qb) ctx->End(qb);
        /* pass B': the same with PS_nr (no depth output; depth from the rasterizer): does early depth
         * rejection happen without SV_DepthLessEqual? (twin draws only: their shader is PS_nr_zd) */
        ID3D11Query *qp = ovd_q(0, &pr.q_geqp);
        if (qp) ctx->Begin(qp);
        for (OvdRec *rp : rl) {
            if (rp->ps_sh != ps_nr_zd || !ovd_bind_rec(*rp)) continue;
            ctx->PSSetShader(ps_nr, NULL, 0);
            ctx->OMSetDepthStencilState(ds[rp->zfunc == GZ_ALWAYS ? GZ_GEQUAL : rp->zfunc][0], 0);
            ctx->DrawIndexed(rp->nidx, 0, 0);
            if (rp->clip) ctx->GSSetShader(NULL, NULL, 0);
        }
        if (qp) ctx->End(qp);
        /* pass C: no depth test (the rasterized coverage) */
        ID3D11Query *qc = ovd_q(0, &pr.q_cov), *qcs = ovd_q(1, &pr.q_covs);
        if (qc) ctx->Begin(qc);
        if (qcs) ctx->Begin(qcs);
        for (OvdRec *rp : rl) {
            if (!ovd_bind_rec(*rp)) continue;
            ctx->OMSetDepthStencilState(ds[GZ_OFF][0], 0);
            ctx->DrawIndexed(rp->nidx, 0, 0);
            if (rp->clip) ctx->GSSetShader(NULL, NULL, 0);
        }
        if (qcs) ctx->End(qcs);
        if (qc) ctx->End(qc);
    }
    for (OvdRec *rp : rl) { ovd_rd_release(*rp); rp->await_rd = 0; }
    if (!first) ovd_recs.push_back(std::move(pr));
    else { ovd_qret(pr.q_ps); ovd_qret(pr.q_geq); ovd_qret(pr.q_geqs); ovd_qret(pr.q_cov); ovd_qret(pr.q_geqp); ovd_qret(pr.q_covs); }
    unbind_all();
    ctx->VSSetShader(NULL, NULL, 0);
    nb_cb_ok = false;
    nb_bones_ok = false;
}
bool ovd_bind_rec(OvdRec &r)
{
    D3D11_MAPPED_SUBRESOURCE ms;
    if (!r.vb || !r.ib) return false;
    if (FAILED(ctx->Map(cb_nr, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return false;
    memcpy(ms.pData, r.cb, sizeof r.cb);
    ctx->Unmap(cb_nr, 0);
    if (r.skinned && r.bones.size() == 1024 && SUCCEEDED(ctx->Map(cb_nr_bones, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
        memcpy(ms.pData, r.bones.data(), 1024 * sizeof(float));
        ctx->Unmap(cb_nr_bones, 0);
    }
    UINT stride = 28, off = 0;
    ctx->IASetVertexBuffers(0, 1, &r.vb, &stride, &off);
    ctx->IASetIndexBuffer(r.ib, DXGI_FORMAT_R32_UINT, 0);
    ctx->IASetInputLayout(layout_nr);
    ctx->VSSetShader(vs_nr, NULL, 0);
    ctx->PSSetShader(r.ps_sh, NULL, 0);
    ctx->PSSetShaderResources(0, 1, &r.srv);
    if (r.smp) ctx->PSSetSamplers(0, 1, &r.smp);
    set_viewport(r.vpw, r.vph);
    ctx->RSSetScissorRects(1, &r.sc);
    ctx->RSSetState(r.rs);
    if (r.clip) { ctx->GSSetShader(gs_nr, NULL, 0); ctx->GSSetConstantBuffers(0, 1, &cb_nr); }
    return true;
}
void ovd_rd_release(OvdRec &r)
{
    REL(r.vb); REL(r.ib); REL(r.srv);
    std::vector<float>().swap(r.bones);
}
void ovd_flush_all(int why)
{
    std::vector<int> ks;
    for (auto &e : ovd_pend) if (!e.second.empty()) ks.push_back(e.first);
    for (int k : ks) ovd_flush(k, why);
}

/* read back what is ready (wait: block on everything), aggregate, write finished frames */
bool ovd_get(int idx, void *out, UINT n, bool wait)
{
    ID3D11Query *q = ovd_qp(idx);
    if (!q) return true;
    HRESULT h;
    if (wait) { while ((h = ctx->GetData(q, out, n, 0)) == S_FALSE) {} }
    else h = ctx->GetData(q, out, n, D3D11_ASYNC_GETDATA_DONOTFLUSH);
    return h != S_FALSE;
}
void ovd_resolve(bool wait)
{
    uint32_t minf = ovd_frame;
    size_t i = 0;
    for (; i < ovd_recs.size(); i++) {
        OvdRec &r = ovd_recs[i];
        if (r.await_rd) { minf = std::min(minf, r.frame); if (!wait) break; continue; }
        const bool w = wait || r.frame + 8 < ovd_frame;   /* a few displays late: wait (rare) */
        D3D11_QUERY_DATA_PIPELINE_STATISTICS st;
        UINT64 s;
        if (!(r.got & 1) && r.q_ps >= 0) { if (!ovd_get(r.q_ps, &st, sizeof st, w)) break; r.ps = st.PSInvocations; r.cprim = st.CPrimitives; r.got |= 1; }
        if (!(r.got & 2) && r.q_back >= 0) { if (!ovd_get(r.q_back, &st, sizeof st, w)) break; r.back_ps = st.PSInvocations; r.got |= 2; }
        if (!(r.got & 32) && r.q_geq >= 0) { if (!ovd_get(r.q_geq, &st, sizeof st, w)) break; r.geq_ps = st.PSInvocations; r.got |= 32; }
        if (!(r.got & 64) && r.q_geqs >= 0) { if (!ovd_get(r.q_geqs, &s, sizeof s, w)) break; r.geq_s = s; r.got |= 64; }
        if (!(r.got & 256) && r.q_geqp >= 0) { if (!ovd_get(r.q_geqp, &st, sizeof st, w)) break; r.geqp_ps = st.PSInvocations; r.got |= 256; }
        if (!(r.got & 512) && r.q_occ >= 0) { if (!ovd_get(r.q_occ, &s, sizeof s, w)) break; r.occ = s; r.got |= 512; }
        if (!(r.got & 1024) && r.q_covs >= 0) { if (!ovd_get(r.q_covs, &s, sizeof s, w)) break; r.cov_s = s; r.got |= 1024; }
        if (!(r.got & 128) && r.q_cov >= 0) { if (!ovd_get(r.q_cov, &st, sizeof st, w)) break; r.cov_ps = st.PSInvocations; r.got |= 128; }
        if (!(r.got & 4) && r.q_vis >= 0) { if (!ovd_get(r.q_vis, &s, sizeof s, w)) break; r.vis = s; r.got |= 4; }
        if (!(r.got & 8) && r.q_bvis >= 0) { if (!ovd_get(r.q_bvis, &s, sizeof s, w)) break; r.bvis = s; r.got |= 8; }
        if (!(r.got & 16) && r.q_box >= 0) { if (!ovd_get(r.q_box, &s, sizeof s, w)) break; r.boxs = s; r.got |= 16; }
        if (w && !wait) ovd_n_wait++;
    }
    /* records [0, i) complete: aggregate and pop them */
    for (size_t k = 0; k < i; k++) {
        OvdRec &r = ovd_recs.front();
        if (!r.await_rd) ovd_add(r);
        ovd_qret(r.q_ps); ovd_qret(r.q_back); ovd_qret(r.q_vis); ovd_qret(r.q_bvis); ovd_qret(r.q_box); ovd_qret(r.q_geq); ovd_qret(r.q_geqs); ovd_qret(r.q_cov); ovd_qret(r.q_geqp); ovd_qret(r.q_occ); ovd_qret(r.q_covs);
        ovd_rd_release(r);
        ovd_recs.pop_front();
        ovd_base++;
    }
    for (auto &rr : ovd_recs) minf = std::min(minf, rr.frame);
    /* frames below every remaining record's frame are finished */
    while (!ovd_agg.empty() && (wait || ovd_agg.begin()->first.first < minf)) {
        auto e = ovd_agg.begin();
        auto dm = ovd_dims[e->first];
        if (ovd_f) {
            fprintf(ovd_f, "%u\t%d\t%d\t%d", e->first.first, e->first.second, dm.first * scale, dm.second * scale);
            for (int c = 0; c < 58; c++) fprintf(ovd_f, "\t%llu", (unsigned long long)e->second.v[c]);
            fprintf(ovd_f, "\n");
        }
        OvdAgg &T = ovd_tot[e->first.second];
        for (int c = 0; c < 58; c++) T.v[c] += e->second.v[c];
        ovd_tot_frames[e->first.second]++;
        ovd_dims.erase(e->first);
        ovd_agg.erase(e);
    }
}
void ovd_add(const OvdRec &r)
{
    if (!r.measured || r.rt < 0) return;
    auto key = std::make_pair(r.frame, r.rt);
    auto ins = ovd_agg.emplace(key, OvdAgg());
    uint64_t *v = ins.first->second.v;
    if (ins.second) memset(v, 0, sizeof(OvdAgg));
    if (!ovd_dims.count(key) && r.rt_w) ovd_dims[key] = std::make_pair(r.rt_w, r.rt_h);
    if (r.flushrec) { v[41] += r.ps; v[46] += r.geq_ps; v[47] += r.geq_s; v[48] += r.cov_ps; v[50] += r.geqp_ps; v[57] += r.cov_s; return; }
    if (r.im) {
        v[4]++; v[5] += r.ps;
        OvdImAcc &A = ovd_imagg[std::make_pair(r.frame, r.imk)];   /* (lane imovd) */
        A.draws++; A.verts += r.nim; A.ps += r.ps; A.area += r.imarea; A.tri += r.imtri; A.fail += r.imfail;
        return;
    }
    v[0]++; v[1] += r.tris; v[2] += r.cprim; v[3] += r.ps; v[56] += r.occ;
    if (r.mirror) v[42]++;
    if (r.cull) { v[6]++; v[7] += r.tris; }
    else if (r.cull_sign != 0.0f) {
        v[8]++; v[9] += r.tris; v[10] += r.back_tris; v[11] += r.unk_tris; v[12] += r.back_ps; v[13] += r.ps;
        if (r.closed) { v[44]++; v[45] += r.back_ps; }
        if (r.closed && !r.abe) {
            v[14]++; v[15] += r.tris; v[16] += r.back_tris; v[17] += r.back_ps; v[18] += r.ps; v[19] += r.bvis;
            if (r.skinned) v[26] += r.back_ps;
            if (!r.atest) { v[20]++; v[21] += r.tris; v[22] += r.back_tris; v[23] += r.back_ps; v[24] += r.ps; v[25] += r.bvis; }
        }
        if (!r.abe && r.cl_comp) v[27] += (uint64_t)((double)r.back_ps * r.closed_tris / r.cl_comp);
    }
    {
        OvdMeshAcc &M = ovd_mesh[std::make_pair(r.frame >> 6, r.mesh_id)];
        M.draws++; M.ps += r.ps; M.closed = r.closed; M.closed_tris = r.closed_tris; M.tris = r.cl_comp;
        if (r.got & 8) { M.cnw++; M.back_ps += r.back_ps; M.bvis += r.bvis; }
    }
    if (r.got & 8) {
        v[51] += r.back_ps; v[52] += r.bvis; v[55]++;
        if (r.bvis == 0) { v[53] += r.back_ps; v[54]++; }
    }
    if (r.got & 4) {
        v[28]++; v[29] += r.ps; v[30] += r.tris; v[49] += r.vis;
        if (r.vis == 0) { v[31]++; v[32] += r.ps; v[33] += r.tris; }
        if (r.got & 16) { v[34]++; if (r.boxs == 0) { v[35]++; v[36] += r.ps; v[37] += r.tris; } }
        if (r.zwrite) { v[38]++; v[39] += r.ps; v[40] += r.vis; }
    } else {
        v[43]++;
    }
}
/* display(): the frame's kept draws re-drawn, finished queries read */
void ovd_display()
{
    ovd_flush_all(4);
    ovd_resolve(false);
}
void ovd_finish()
{
    if (ovd_on <= 0 || !ctx) return;
    ovd_flush_all(4);
    ovd_frame++;
    ovd_resolve(true);
    std::vector<std::pair<uint64_t, int>> top;
    for (auto &e : ovd_tot) top.push_back(std::make_pair(e.second.v[3], e.first));
    std::sort(top.rbegin(), top.rend());
    fprintf(stderr, "nr ovd: %llu records, %llu late reads; flushes clear %llu zalways %llu copy-in %llu destroy %llu display %llu clone %llu frame %llu\n",
            (unsigned long long)ovd_n_rec, (unsigned long long)ovd_n_wait, (unsigned long long)ovd_flush_why[0],
            (unsigned long long)ovd_flush_why[1], (unsigned long long)ovd_flush_why[2], (unsigned long long)ovd_flush_why[3],
            (unsigned long long)ovd_flush_why[4], (unsigned long long)ovd_flush_why[5], (unsigned long long)ovd_flush_why[6]);
    for (size_t k = 0; k < top.size() && k < 3; k++) {
        const uint64_t *v = ovd_tot[top[k].second].v;
        fprintf(stderr, "nr ovd: rt %d frames %u mesh draws %llu tris %llu PS %llu | im draws %llu PS %llu | cull-none back PS %llu "
                "closed-noblend back PS %llu | hidden draws %llu PS %llu | box-hidden %llu PS %llu | writers PS %llu visible %llu\n",
                top[k].second, ovd_tot_frames[top[k].second], (unsigned long long)v[0], (unsigned long long)v[1], (unsigned long long)v[3],
                (unsigned long long)v[4], (unsigned long long)v[5], (unsigned long long)v[12], (unsigned long long)v[17],
                (unsigned long long)v[31], (unsigned long long)v[32], (unsigned long long)v[35], (unsigned long long)v[36],
                (unsigned long long)v[39], (unsigned long long)v[40]);
    }
    if (ovd_f) { fclose(ovd_f); ovd_f = NULL; }
    if (ovd_topo_f) { fclose(ovd_topo_f); ovd_topo_f = NULL; }
    if (!ovd_out_path.empty()) {
        FILE *mf = fopen((ovd_out_path + ".mesh.tsv").c_str(), "w");
        if (mf) {
            fprintf(mf, "block\tmesh\tclosed\tclosed_tris\ttris\tdraws\tps\tcnw_draws\tback_ps\tbvis\n");
            for (auto &e : ovd_mesh)
                fprintf(mf, "%u\t%u\t%u\t%u\t%u\t%llu\t%llu\t%llu\t%llu\t%llu\n", e.first.first, e.first.second, e.second.closed,
                        e.second.closed_tris, e.second.tris, (unsigned long long)e.second.draws, (unsigned long long)e.second.ps,
                        (unsigned long long)e.second.cnw, (unsigned long long)e.second.back_ps, (unsigned long long)e.second.bvis);
            fclose(mf);
        }
    }
    if (!ovd_out_path.empty()) {   /* (lane imovd) */
        FILE *mf = fopen((ovd_out_path + ".im.tsv").c_str(), "w");
        if (mf) {
            fprintf(mf, "frame\ttask\tcls\trt\tpath\ttex\tblend\tcover\tz\tmask\tsrc\tfl\tdraws\tverts\tps\tarea\ttri\tfail\n");
            for (auto &e : ovd_imagg)
                fprintf(mf, "%u\t%s\t%llu\t%llu\t%llu\t%.0f\t%.0f\t%.0f\n", e.first.first, ovd_imkeys[e.first.second].c_str(),
                        (unsigned long long)e.second.draws, (unsigned long long)e.second.verts, (unsigned long long)e.second.ps, e.second.area, e.second.tri, e.second.fail);
            fclose(mf);
        }
    }
    for (ID3D11Query *q : ovd_qall) q->Release();
    ovd_qall.clear();
    ovd_qfree[0].clear(); ovd_qfree[1].clear();
    REL(ovd_ds_eq); REL(ovd_box_vb);
    ovd_on = 0;
}
