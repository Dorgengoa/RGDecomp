/* SPDX-License-Identifier: CC0-1.0 */
/* (lane zcull 2026-11-26, docs/PERF-3D.md "Early depth rejection (zcull, 2026-11-26)") $RG_NR_ZCULL: the depth
 * twin's draws (zd) without a shader depth output, so the GPU can reject hidden pixels before shading them.
 * Included inside class D3D11Backend (nr_d3d11.cpp).  Bits of $RG_NR_ZCULL (default 0 = today's path):
 *   1  draws whose PS_nr_zd output equals the interpolated depth (immediates, Z ALWAYS, RG_NR_ZD_SUB=0):
 *      PS_nr_ze / PS_nr_dze, the same rasterizer state (no bias) -> the same value, by construction
 *   2  meshes with the 2-unit bias (GEQUAL / GREATER): PS_nr_ze with the rasterizer's DepthBias -2 (D32_FLOAT:
 *      -2 * 2^(e - 23), e = the exponent of the primitive's largest Z: exactly 2 / 2^32 for e = -9, i.e. the
 *      primitive's largest GS Z in [2^23, 2^24); smaller primitives get a smaller bias)
 *   8  with 2: the bias in the vertex shader instead (nr_mesh.hlsli nr_place: Z - 2 before the divide) and the
 *      unbiased draws' rasterizer state
 *  16  measurement only, NOT exact: mesh draws with PS_nr_zen (no discard at all: no alpha test, no near-plane
 *      discard), to see whether early depth rejection then happens with a depth write
 *   4  check (measurement, slow): before each switched draw, draw it into a scratch depth buffer with PS_nr_zd
 *      (Z ALWAYS, write), then count with occlusion queries the samples that pass EQUAL with PS_nr_zd and with
 *      the switched path; any difference = a fragment whose depth differs (printed at exit, "zcull check") */
int zc_mode = -1;
ID3D11PixelShader *ps_nr_ze = NULL, *ps_nr_dze = NULL, *ps_nr_zen = NULL;
ID3D11RasterizerState *rs_ze[3] = {};      /* meshes: DepthBias -2, no shader output (bit 2) */
ID3D11RasterizerState *rs_ze0[3] = {};     /* meshes: no bias (bit 1: Z ALWAYS / unbiased meshes) */
ID3D11DepthStencilState *zc_ds_eq = NULL;
uint64_t zc_n[4] = {};                     /* switched draws: immediate, mesh unbiased, mesh biased, kept on PS_nr_zd */
struct ZcScr { ID3D11Texture2D *t = NULL; ID3D11DepthStencilView *v = NULL; UINT w = 0, h = 0; } zc_scr;
struct ZcQ { ID3D11Query *a, *b; int kind, cat; };
/* census: mesh twin draws by alpha test (bit 1) / blend (bit 0), draws and (check mode) PS_nr_zd EQUAL samples, which
 * decide whether a mesh shader could run without any discard (early depth with a depth write needs no discard) */
uint64_t zc_cat_n[4] = {}, zc_cat_s[4] = {};
int zc_cat_last = 0;
std::deque<ZcQ> zc_q;
std::vector<ID3D11Query *> zc_qfree;
uint64_t zc_ck_n[3] = {}, zc_ck_bad[3] = {}, zc_ck_ref[3] = {}, zc_ck_got[3] = {}, zc_ck_diff[3] = {};

int zc_get()
{
    if (zc_mode < 0) { const char *e = getenv("RG_NR_ZCULL"); zc_mode = e ? atoi(e) : 1; }   /* (perfint) default 1 */
    return zc_mode;
}

void zc_init()
{
    if (!zc_get()) return;
    dev->CreatePixelShader(g_PS_nr_ze, sizeof g_PS_nr_ze, NULL, &ps_nr_ze);
    dev->CreatePixelShader(g_PS_nr_dze, sizeof g_PS_nr_dze, NULL, &ps_nr_dze);
    if (zc_mode & 16) dev->CreatePixelShader(g_PS_nr_zen, sizeof g_PS_nr_zen, NULL, &ps_nr_zen);
    for (int c = 0; c < 3; c++) {
        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = c == 0 ? D3D11_CULL_NONE : c == 1 ? D3D11_CULL_FRONT : D3D11_CULL_BACK;
        rd.FrontCounterClockwise = FALSE;
        rd.DepthClipEnable = TRUE;
        rd.ScissorEnable = TRUE;
        /* the twin draws' own rasterizer bias (rs_nrzd: RG_NR_ZD_BIAS, default -2) reaches SV_Position.z, so the
         * shader's value is already biased by it: the unbiased draws keep it, the biased ones add 2 units */
        const char *zdb = getenv("RG_NR_ZD_BIAS");
        rd.DepthBias = zdb ? atoi(zdb) : -2;
        dev->CreateRasterizerState(&rd, &rs_ze0[c]);
        const char *zb = getenv("RG_NR_ZCULL_BIAS");   /* measurement */
        rd.DepthBias += zb ? atoi(zb) : -2;
        dev->CreateRasterizerState(&rd, &rs_ze[c]);
    }
    D3D11_DEPTH_STENCIL_DESC d = {};
    d.DepthEnable = TRUE;
    d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = D3D11_COMPARISON_EQUAL;
    dev->CreateDepthStencilState(&d, &zc_ds_eq);
}

void zc_release()
{
    zc_drain(true);
    REL(ps_nr_ze); REL(ps_nr_dze); REL(ps_nr_zen); REL(zc_ds_eq);
    for (int c = 0; c < 3; c++) { REL(rs_ze[c]); REL(rs_ze0[c]); }
    REL(zc_scr.v); REL(zc_scr.t);
    for (ID3D11Query *q : zc_qfree) q->Release();
    zc_qfree.clear();
}

/* which path a depth-twin draw takes: 0 = PS_nr_zd (today), 1 = no output, no bias, 2 = no output, rasterizer bias.
 * biased = the draw's PS_nr_zd value is pos.z - 2 / 2^32 (a mesh, GEQUAL / GREATER, R[23].w bit 32 clear) */
int zc_pick(const GpuNrDraw &g, bool zd, bool dm, uint32_t zc)
{
    if (!zd || g.crov || !zc_get()) return 0;
    const bool biased = !g.im && (zc & 3u) >= 2u && !(zc & 32u);
    int k = biased ? 2 : 1;
    if (biased && (zc_mode & 8)) k = 3;   /* the bias in the vertex shader (R[23].w bit 128), rs_ze0 */
    if (!(zc_mode & (k == 3 ? 2 : k)) || !(dm ? ps_nr_dze : ps_nr_ze) || !rs_ze[0] || !rs_ze0[0]) { zc_n[3]++; return 0; }
    zc_n[g.im ? 0 : biased ? 2 : 1]++;
    if (!g.im) {
        uint32_t fl, at;
        memcpy(&fl, &g.cb[23][0], 4);
        memcpy(&at, &g.cb[23][1], 4);
        zc_cat_last = ((fl & 4u) && (at & 7u) != 1u ? 2 : 0) | ((fl & 32u) ? 1 : 0);
        zc_cat_n[zc_cat_last]++;
    }
    return k;
}

ID3D11Query *zc_qget()
{
    if (!zc_qfree.empty()) { ID3D11Query *q = zc_qfree.back(); zc_qfree.pop_back(); return q; }
    D3D11_QUERY_DESC qd = { D3D11_QUERY_OCCLUSION, 0 };
    ID3D11Query *q = NULL;
    dev->CreateQuery(&qd, &q);
    return q;
}

void zc_drain(bool wait)
{
    while (!zc_q.empty()) {
        ZcQ &e = zc_q.front();
        UINT64 a = 0, b = 0;
        if (wait) {
            while (ctx->GetData(e.a, &a, sizeof a, 0) == S_FALSE) {}
            while (ctx->GetData(e.b, &b, sizeof b, 0) == S_FALSE) {}
        } else if (ctx->GetData(e.a, &a, sizeof a, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
                   ctx->GetData(e.b, &b, sizeof b, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) {
            return;
        }
        /* a = the switched path, b = PS_nr_zd */
        int k = e.kind;
        zc_ck_n[k]++;
        zc_ck_ref[k] += b;
        zc_ck_got[k] += a;
        if (e.cat >= 0) zc_cat_s[e.cat] += b;
        if (a != b) { zc_ck_bad[k]++; zc_ck_diff[k] += a > b ? a - b : b - a; }
        zc_qfree.push_back(e.a);
        zc_qfree.push_back(e.b);
        zc_q.pop_front();
    }
}

/* check (bit 4): the draw into the scratch depth buffer with PS_nr_zd, then EQUAL counts of both paths.  Called
 * with the real draw's state bound (shaders, constants, vertex input, viewport, scissor); restores the outputs,
 * shaders, rasterizer, blend and depth state it changes.  draw() issues the draw call(s) */
template <class F>
void zc_check(int kind, bool vsh, ID3D11DepthStencilView *zdv, ID3D11RasterizerState *rs_ref, ID3D11PixelShader *ps_ref,
              ID3D11RasterizerState *rs_new, ID3D11PixelShader *ps_new, F draw)
{
    if (!(zc_mode & 4) || !zdv || !zc_ds_eq) return;
    ID3D11Resource *res = NULL;
    zdv->GetResource(&res);
    D3D11_TEXTURE2D_DESC td = {};
    ((ID3D11Texture2D *)res)->GetDesc(&td);
    res->Release();
    if (!zc_scr.t || zc_scr.w != td.Width || zc_scr.h != td.Height) {
        REL(zc_scr.v); REL(zc_scr.t);
        D3D11_TEXTURE2D_DESC t = {};
        t.Width = td.Width; t.Height = td.Height; t.MipLevels = 1; t.ArraySize = 1;
        t.Format = DXGI_FORMAT_D32_FLOAT; t.SampleDesc.Count = 1; t.Usage = D3D11_USAGE_DEFAULT;
        t.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(dev->CreateTexture2D(&t, NULL, &zc_scr.t))) return;
        D3D11_DEPTH_STENCIL_VIEW_DESC dd = {};
        dd.Format = DXGI_FORMAT_D32_FLOAT; dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        if (FAILED(dev->CreateDepthStencilView(zc_scr.t, &dd, &zc_scr.v))) { REL(zc_scr.t); return; }
        zc_scr.w = td.Width; zc_scr.h = td.Height;
    }
    ID3D11Query *qa = zc_qget(), *qb = zc_qget();
    if (!qa || !qb) return;
    float bf[4] = { 0, 0, 0, 0 };
    ID3D11UnorderedAccessView *un[2] = { NULL, NULL };
    ctx->OMSetRenderTargetsAndUnorderedAccessViews(0, NULL, zc_scr.v, 2, 2, un, NULL);
    ctx->ClearDepthStencilView(zc_scr.v, D3D11_CLEAR_DEPTH, 0.0f, 0);
    ctx->OMSetBlendState(bs[0], bf, 0xFFFFFFFFu);
    ctx->OMSetDepthStencilState(ds_load, 0);
    ctx->RSSetState(rs_ref);
    ctx->PSSetShader(ps_ref, NULL, 0);
    auto cb_put = [&](bool clear128) {   /* the vertex-shader bias (bit 128): off for the PS_nr_zd reference */
        float all[26][4];
        memcpy(all, nb_cb, sizeof all);
        uint32_t zc;
        memcpy(&zc, &all[23][3], 4);
        if (clear128) zc &= ~128u;
        memcpy(&all[23][3], &zc, 4);
        D3D11_MAPPED_SUBRESOURCE ms;
        if (SUCCEEDED(ctx->Map(cb_nr, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, all, sizeof all); ctx->Unmap(cb_nr, 0); }
    };
    if (vsh) cb_put(true);
    draw();
    ctx->OMSetDepthStencilState(zc_ds_eq, 0);
    ctx->Begin(qb); draw(); ctx->End(qb);
    if (vsh) cb_put(false);
    ctx->RSSetState(rs_new);
    ctx->PSSetShader(ps_new, NULL, 0);
    ctx->Begin(qa); draw(); ctx->End(qa);
    zc_q.push_back(ZcQ{ qa, qb, kind, kind ? zc_cat_last : -1 });
    /* restore what nr_draw bound */
    ID3D11RenderTargetView *rtv = nb.rtv;
    ID3D11UnorderedAccessView *uv[2] = { nb.u2, nb.u3 };
    ctx->OMSetRenderTargetsAndUnorderedAccessViews(rtv ? 1 : 0, rtv ? &rtv : NULL, nb.dsv, 2, 2, uv, NULL);
    ctx->OMSetBlendState(nb.bs, bf, 0xFFFFFFFFu);
    ctx->OMSetDepthStencilState(nb.ds, 0);
    ctx->RSSetState(nb.rs);
    ctx->PSSetShader(nb.ps, NULL, 0);
    if (zc_q.size() > 4096) zc_drain(true);
    else zc_drain(false);
}

void zc_print()
{
    if (!zc_mode) return;
    zc_drain(true);
    fprintf(stderr, "zcull (RG_NR_ZCULL=%d): no depth output for %llu immediate, %llu unbiased mesh, %llu biased mesh draws; "
            "%llu twin draws kept on PS_nr_zd\n", zc_mode, (unsigned long long)zc_n[0], (unsigned long long)zc_n[1],
            (unsigned long long)zc_n[2], (unsigned long long)zc_n[3]);
    fprintf(stderr, "zcull census (mesh twin draws: draws / EQUAL samples): no atest no blend %llu / %llu, blend %llu / %llu, "
            "atest %llu / %llu, atest + blend %llu / %llu\n", (unsigned long long)zc_cat_n[0], (unsigned long long)zc_cat_s[0],
            (unsigned long long)zc_cat_n[1], (unsigned long long)zc_cat_s[1], (unsigned long long)zc_cat_n[2],
            (unsigned long long)zc_cat_s[2], (unsigned long long)zc_cat_n[3], (unsigned long long)zc_cat_s[3]);
    static const char *nm[3] = { "immediate", "mesh unbiased", "mesh biased" };
    if (zc_mode & 4)
        for (int k = 0; k < 3; k++)
            fprintf(stderr, "zcull check %s: %llu draws, %llu with a different EQUAL count (samples PS_nr_zd %llu, switched %llu, "
                    "|diff| %llu)\n", nm[k], (unsigned long long)zc_ck_n[k], (unsigned long long)zc_ck_bad[k],
                    (unsigned long long)zc_ck_ref[k], (unsigned long long)zc_ck_got[k], (unsigned long long)zc_ck_diff[k]);
}
