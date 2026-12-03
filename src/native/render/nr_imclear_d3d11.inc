/* (lane imclear 2026-11-26) $RG_NR_IMCLEAR: immediate draws that are clears drawn as quads, issued as clears.
 *
 * Included inside the D3D11 backend class (nr_d3d11.cpp).  Bit 1: an immediate draw that
 *   - samples no texture (PS_FLAGS no TME), no alpha test, no fog, no FAULT control,
 *   - has every vertex the same RGBA (the interpolated colour is then that value on every pixel),
 *   - blends nothing (ABE off; direct pipeline: row 1.x flags none but DR_F16, i.e. S = Cs, no scan mask,
 *     no second / third / twice draw, no ALPHA-swap runs),
 *   - writes all four channels (colour mask 0xF: ClearView has no write mask),
 *   - leaves depth alone (no depth target, test OFF, or ALWAYS without a write; no ordered views),
 *   - is a list of axis-aligned rectangles, two triangles each splitting the rectangle along a diagonal
 *     (covered: the pixel centres inside, by the rasterizer's 1/256 snap and top-left rule; an edge whose
 *     transformed position is too near a snapping boundary to decide keeps the draw),
 * goes to ID3D11DeviceContext1::ClearView with those rectangles (clipped to scissor, viewport and target):
 * the value the pixel shader would write (PS_nr / PS_nr_d: rgb, alpha with FBA / the 16-bit frame's alpha bit,
 * / 255 into the UNORM target) on exactly the pixels the draw would cover.  Every other draw takes the usual path.
 * Bit 2: every such draw that bit 1 does not take -- any colour mask, Gouraud colours, any depth test / write through
 * the depth twin or a plain depth target (not the ordered depth view), any shape -- is drawn as usual with PS_imfill
 * (nr_draw.hlsl: the same interpolated colour, FBA and 16-bit alpha bit, no flag paths; for the depth twin the
 * rasterizer's depth, as RG_NR_ZCULL bit 1).
 * Output identity: docs/PERF-3D.md "Clears drawn as quads (imclear)". */
int imc_on = -1;
ID3D11DeviceContext1 *imc_ctx1 = NULL;
uint64_t imc_n[10] = {};   /* 0 cleared draws, 1 rects, 2 pixels, 3 candidates rejected by shape, 4 by edge, 5 by mask */
std::vector<D3D11_RECT> imc_rects;
ID3D11PixelShader *imc_fill = NULL, *ps_imfill = NULL, *ps_imfill_d = NULL;   /* imc_fill: this draw's (bit 2), else NULL */

void imc_release()
{
    if (imc_on > 0)
        fprintf(stderr, "imclear: %llu draws as ClearView (%llu rects after merging, %llu whole-target clears, %.1f Mpx); untextured opaque fills kept as draws: "
                        "%llu shape, %llu edge on a pixel centre, %llu partial colour mask\n",
                (unsigned long long)imc_n[0], (unsigned long long)imc_n[1], (unsigned long long)imc_n[8], imc_n[2] / 1e6,
                (unsigned long long)imc_n[3], (unsigned long long)imc_n[4], (unsigned long long)imc_n[5],
                (unsigned long long)imc_n[6], (unsigned long long)imc_n[7]);
    if (imc_on > 0 && (imc_on & 2)) fprintf(stderr, "imclear: %llu draws with PS_imfill\n", (unsigned long long)imc_n[9]);
    if (imc_ctx1) { imc_ctx1->Release(); imc_ctx1 = NULL; }
    REL(ps_imfill); REL(ps_imfill_d);
}

/* the draw's rectangles merged where two share a whole edge (sprite strips: the GS's 32- / 64-pixel columns), so
 * ClearView gets a few rectangles; overlapping ones are left as they are (the same value written twice) */
void imc_merge()
{
    auto &v = imc_rects;
    for (int pass = 0; pass < 2 && v.size() > 1; pass++) {
        /* pass 0: rows (same top / bottom, touching left / right); pass 1: columns */
        if (pass == 0)
            std::sort(v.begin(), v.end(), [](const D3D11_RECT &a, const D3D11_RECT &b) {
                return a.top != b.top ? a.top < b.top : a.bottom != b.bottom ? a.bottom < b.bottom : a.left < b.left; });
        else
            std::sort(v.begin(), v.end(), [](const D3D11_RECT &a, const D3D11_RECT &b) {
                return a.left != b.left ? a.left < b.left : a.right != b.right ? a.right < b.right : a.top < b.top; });
        size_t o = 0;
        for (size_t i = 1; i < v.size(); i++) {
            D3D11_RECT &m = v[o];
            const D3D11_RECT &r = v[i];
            if (pass == 0 && r.top == m.top && r.bottom == m.bottom && r.left <= m.right) m.right = std::max(m.right, r.right);
            else if (pass == 1 && r.left == m.left && r.right == m.right && r.top <= m.bottom) m.bottom = std::max(m.bottom, r.bottom);
            else v[++o] = r;
        }
        v.resize(o + 1);
    }
}

/* true: the draw was done as a clear (or covers no pixel); false: drawn as usual (imc_fill: with PS_imfill) */
bool imc_try(const GpuNrDraw &g, Target &ct, const Target *zt, bool zr, bool dm)
{
    imc_fill = NULL;
    if (imc_on < 0) {
        const char *e = getenv("RG_NR_IMCLEAR");
        imc_on = e ? atoi(e) : 3;   /* (perfint) default 3 */
        if (imc_on > 0) {
            D3D11_FEATURE_DATA_D3D11_OPTIONS o = {};
            if (FAILED(ctx->QueryInterface(__uuidof(ID3D11DeviceContext1), (void **)&imc_ctx1)) ||
                FAILED(dev->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &o, sizeof o)) || !o.ClearView) {
                if (imc_ctx1) { imc_ctx1->Release(); imc_ctx1 = NULL; }
                fprintf(stderr, "imclear: no ClearView on this device: bit 1 off\n");
                imc_on &= ~1;
            }
            if ((imc_on & 2) && (FAILED(dev->CreatePixelShader(g_PS_imfill, sizeof g_PS_imfill, NULL, &ps_imfill)) ||
                                 FAILED(dev->CreatePixelShader(g_PS_imfill_d, sizeof g_PS_imfill_d, NULL, &ps_imfill_d)))) {
                fprintf(stderr, "imclear: PS_imfill failed: bit 2 off\n");
                imc_on &= ~2;
            }
        }
    }
    if (imc_on <= 0 || !g.im || g.crov || zr || g.tme || g.abe || !ct.rtv || g.nruns > 0) return false;
    if (ovd_on > 0) return false;   /* (the census counts the draws) */
    uint32_t fl, at, dfl = 0;
    memcpy(&fl, &g.cb[23][0], 4);
    memcpy(&at, &g.cb[23][1], 4);
    if (fl & (1u | 2u | 4u | 0x100u)) return false;               /* PF_TME, PF_FGE, PF_ATE, PF_FAULT */
    if (dm) {
        memcpy(&dfl, &g.cb[1][0], 4);
        if ((dfl & ~0x801u) || g.d_pass2 || g.d_pass3 || g.d_twice) {   /* only bit 0 (set on every direct draw) and DR_F16; S = Cs */
            if (imc_on & 64) fprintf(stderr, "imclear: dfl %x pass2 %d pass3 %d twice %d fl %x\n", dfl, g.d_pass2, g.d_pass3, g.d_twice, fl);
            imc_n[6]++;
            return false;
        }
    }
    if ((imc_on & 1) && imc_clear(g, ct, zt, dm, fl, dfl)) return true;
    if (imc_on & 2) { imc_fill = dm ? ps_imfill_d : ps_imfill; imc_n[9]++; }
    return false;
}

/* bit 1: the draw as ClearView rectangles, when it is one */
bool imc_clear(const GpuNrDraw &g, Target &ct, const Target *zt, bool dm, uint32_t fl, uint32_t dfl)
{
    if (zt && g.zfunc != GZ_OFF && !(g.zfunc == GZ_ALWAYS && !g.zwrite)) { imc_n[7]++; return false; }
    const uint32_t rgba = g.im[0].rgba;
    for (uint32_t i = 1; i < g.nim; i++)
        if (g.im[i].rgba != rgba) return false;
    if ((g.cmask & 15u) != 15u) { imc_n[5]++; return false; }
    if (g.nim % 6) { imc_n[3]++; return false; }
    const double vw = (double)g.vp_w * scale, vh = (double)g.vp_h * scale;
    const double kx = (double)g.cb[11][2] * vw * 0.5, ky = (double)g.cb[11][3] * vh * 0.5;
    const double ox = g.cb[11][0], oy = g.cb[11][1];
    D3D11_TEXTURE2D_DESC td;
    ct.tex->GetDesc(&td);
    long cx0 = std::max<long>(0, (long)g.scissor.x0 * scale), cy0 = std::max<long>(0, (long)g.scissor.y0 * scale);
    long cx1 = std::min<long>(std::min<long>((long)g.scissor.x1 * scale, (long)vw), (long)td.Width);
    long cy1 = std::min<long>(std::min<long>((long)g.scissor.y1 * scale, (long)vh), (long)td.Height);
    imc_rects.clear();
    uint64_t px = 0;
    for (uint32_t q = 0; q < g.nim; q += 6) {
        const GpuImVtx *v = g.im + q;
        float xs[2] = { v[0].x, v[0].x }, ys[2] = { v[0].y, v[0].y };
        for (int i = 1; i < 6; i++) {
            if (v[i].x != xs[0] && v[i].x != xs[1]) { if (xs[0] == xs[1]) { if (v[i].x < xs[0]) xs[0] = v[i].x; else xs[1] = v[i].x; } else { imc_n[3]++; return false; } }
            if (v[i].y != ys[0] && v[i].y != ys[1]) { if (ys[0] == ys[1]) { if (v[i].y < ys[0]) ys[0] = v[i].y; else ys[1] = v[i].y; } else { imc_n[3]++; return false; } }
        }
        if (xs[0] == xs[1] || ys[0] == ys[1]) continue;   /* (zero area: no pixel) */
        /* each triangle: three distinct corners; the corners the two leave out: opposite */
        int miss[2];
        for (int t = 0; t < 2; t++) {
            int seen = 0;
            for (int i = 0; i < 3; i++) {
                const GpuImVtx &p = v[t * 3 + i];
                seen |= 1 << ((p.x == xs[1] ? 1 : 0) + (p.y == ys[1] ? 2 : 0));
            }
            if (seen != 7 && seen != 11 && seen != 13 && seen != 14) { imc_n[3]++; return false; }
            miss[t] = seen ^ 15;
        }
        if ((miss[0] | miss[1]) != 9 && (miss[0] | miss[1]) != 6) { imc_n[3]++; return false; }   /* (corners 0+3 or 1+2) */
        double e[4] = { ((double)xs[0] - ox) * kx, ((double)xs[1] - ox) * kx, ((double)ys[0] - oy) * ky, ((double)ys[1] - oy) * ky };
        long r[4];
        for (int i = 0; i < 4; i++) {
            /* the rasterizer snaps the vertex to 1/256 pixel (D3D11: 8 sub-pixel bits), then the top-left rule: a pixel
             * whose centre lies on the left / top edge is in, on the right / bottom edge out.  The GPU's float transform
             * is within ~0.01 of a 1/256 step of this double one: an edge that close to half a step is not decided here */
            const double u = e[i] * 256.0, fu = u - floor(u);
            if (fabs(fu - 0.5) < 0.1) { imc_n[4]++; return false; }
            const double es = floor(u + 0.5) / 256.0;
            r[i] = (long)ceil(es - 0.5);                         /* the first pixel whose centre is at or past the edge */
        }
        D3D11_RECT rc = { std::max(r[0], cx0), std::max(r[2], cy0), std::min(r[1], cx1), std::min(r[3], cy1) };
        if (rc.right <= rc.left || rc.bottom <= rc.top) continue;
        px += (uint64_t)(rc.right - rc.left) * (uint64_t)(rc.bottom - rc.top);
        imc_rects.push_back(rc);
    }
    /* the value PS_nr (PS_nr_d) writes */
    float c[4] = { (float)(rgba & 255u), (float)((rgba >> 8) & 255u), (float)((rgba >> 16) & 255u), (float)(rgba >> 24) };
    if ((fl & 8u) && c[3] < 128.0f) c[3] += 128.0f;               /* PF_FBA */
    if (dm && (dfl & 0x800u)) c[3] = c[3] >= 128.0f ? 128.0f : 0.0f;   /* DR_F16 */
    for (int i = 0; i < 4; i++) c[i] = std::min(c[i], 255.0f) / 255.0f;
    imc_merge();
    if (pend_n) pend_flush();
    if (!imc_rects.empty()) {
        size_t q0 = prof_mode == 1 ? pts() : 0;
        const D3D11_RECT &r0 = imc_rects[0];
        if (imc_rects.size() == 1 && r0.left == 0 && r0.top == 0 && r0.right == (LONG)td.Width && r0.bottom == (LONG)td.Height) {
            ctx->ClearRenderTargetView(ct.rtv, c);   /* the whole target */
            imc_n[8]++;
        } else {
            imc_ctx1->ClearView(ct.rtv, c, imc_rects.data(), (UINT)imc_rects.size());
        }
        if (prof_mode == 1) pev_add(PC_NRIM, q0, (double)px);
    }
    imc_n[0]++; imc_n[1] += imc_rects.size(); imc_n[2] += px;
    return true;
}
