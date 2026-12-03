/* SPDX-License-Identifier: CC0-1.0
 * (lane ftime 2026-11-26, measurement only, included inside D3D11Backend) $RG_NR_FTIME=1: GPU time per
 * display by category of work, from one timestamp query at every CHANGE of category (not a pair per
 * draw: that serialises the GPU, RG_GPU_PROFILE=1).  The GPU time between two timestamps counts for the
 * first one's category; GPU idle inside a display (the GPU waiting for the CPU) lands in whatever segment
 * is open, so compare the sum ("span") with the process's GPU running time (RG_FIELD_STATS gpu_ms).
 * Results are read four displays late (no stall per display).  Printed at exit; $RG_NR_FTIME_OUT=file
 * writes one TSV row per display.  docs/PERF-3D.md "Frame time (lane ftime)". */
    enum { FT_MESH, FT_IM, FT_TEX, FT_MEM, FT_LOAD, FT_WB, FT_COPY, FT_COMPOSE, FT_POST, FT_OUT,
           FT_CLEAR, FT_CLONE, FT_SNAP, FT_TWIN, FT_CREATE, FT_N };
    int ft_on = -1;
    int ft_cur = -1;
    struct FtSet {
        ID3D11Query *dj = NULL;
        std::vector<ID3D11Query *> q;
        std::vector<uint8_t> cat;
        size_t n = 0;
        bool open = false, pending = false;
        uint64_t disp = 0;
    };
    FtSet fts[4];
    int ft_i = 0;
    uint64_t ft_disp = 0, ft_frames = 0, ft_disj = 0;
    double ft_ms[FT_N] = {}, ft_span = 0;
    uint64_t ft_seg[FT_N] = {};
    FILE *ft_out = NULL;
    bool ft_init()
    {
        if (ft_on >= 0) return ft_on > 0;
        const char *e = getenv("RG_NR_FTIME");
        ft_on = e && atoi(e) > 0;
        if (ft_on) {
            const char *o = getenv("RG_NR_FTIME_OUT");
            if (o && *o) {
                ft_out = fopen(o, "w");
                if (ft_out)
                    fprintf(ft_out, "# disp\tspan_ms\tmesh\tim\ttex\tmem\tload\twb\tcopy\tcompose\tpost\tout\n");
            }
        }
        return ft_on > 0;
    }
    void ft_tag(int cat)
    {
        if (ft_on == 0 || (ft_on < 0 && !ft_init())) return;
        if (cat == ft_cur) return;
        FtSet &s = fts[ft_i];
        if (!s.open) {
            if (!s.dj) {
                D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
                if (FAILED(dev->CreateQuery(&qd, &s.dj))) { ft_on = 0; return; }
            }
            ctx->Begin(s.dj);
            s.open = true;
            s.n = 0;
            s.disp = ft_disp;
        }
        if (s.n == s.q.size()) {
            D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP, 0 };
            ID3D11Query *q = NULL;
            if (FAILED(dev->CreateQuery(&qd, &q))) return;
            s.q.push_back(q);
            s.cat.push_back(0);
        }
        ctx->End(s.q[s.n]);
        s.cat[s.n] = (uint8_t)cat;
        s.n++;
        ft_cur = cat;
    }
    void ft_take(FtSet &s)
    {
        if (!s.pending) return;
        s.pending = false;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
        while (ctx->GetData(s.dj, &dj, sizeof dj, 0) == S_FALSE) {}
        std::vector<UINT64> t(s.n);
        for (size_t i = 0; i < s.n; i++)
            while (ctx->GetData(s.q[i], &t[i], sizeof t[i], 0) == S_FALSE) {}
        if (dj.Disjoint || !dj.Frequency || s.n < 2) { ft_disj++; return; }
        double row[FT_N] = {};
        const double k = 1000.0 / (double)dj.Frequency;
        for (size_t i = 0; i + 1 < s.n; i++)
            if (t[i + 1] >= t[i]) {
                double ms = (double)(t[i + 1] - t[i]) * k;
                row[s.cat[i]] += ms;
                ft_seg[s.cat[i]]++;
            }
        double span = t[s.n - 1] >= t[0] ? (double)(t[s.n - 1] - t[0]) * k : 0.0;
        for (int c = 0; c < FT_N; c++) ft_ms[c] += row[c];
        ft_span += span;
        ft_frames++;
        if (ft_out) {
            fprintf(ft_out, "%llu\t%.4f", (unsigned long long)s.disp, span);
            for (int c = 0; c < FT_N; c++) fprintf(ft_out, "\t%.4f", row[c]);
            fputc('\n', ft_out);
        }
    }
    /* end of a display (after its readback / share copy is queued): close the set, read the one of 4 displays ago */
    void ft_display_end()
    {
        if (ft_on <= 0) return;
        FtSet &s = fts[ft_i];
        if (s.open) {
            ft_cur = -1;
            ft_tag(FT_OUT);   /* end mark (its category is not counted: no segment after it) */
            ctx->End(s.dj);
            s.open = false;
            s.pending = true;
        }
        ft_cur = -1;
        ft_disp++;
        ft_i = (ft_i + 1) & 3;
        ft_take(fts[ft_i]);
    }
    void ft_print()
    {
        if (ft_on <= 0) return;
        for (int i = 0; i < 4; i++) ft_take(fts[(ft_i + 1 + i) & 3]);
        static const char *nm[FT_N] = { "mesh draws", "immediate draws", "texture decode/upload", "store/memory/CLUT",
                                        "target loads", "write-backs/read-backs", "target copies (rt_copy)",
                                        "display compose", "post chain", "present copy/readback", "target clears",
                                        "target clones (passes)", "own-target snapshots", "depth twin copies/syncs",
                                        "target create/resize" };
        double tot = 0;
        for (int c = 0; c < FT_N; c++) tot += ft_ms[c];
        fprintf(stderr, "nr ftime (RG_NR_FTIME): %llu displays (%llu disjoint), GPU span %.3f ms/display, by category (ms/display, share, segments/display):\n",
                (unsigned long long)ft_frames, (unsigned long long)ft_disj, ft_frames ? ft_span / (double)ft_frames : 0.0);
        for (int c = 0; c < FT_N; c++)
            if (ft_seg[c])
                fprintf(stderr, "nr ftime:   %-28s %8.3f %5.1f%% %8.1f\n", nm[c], ft_ms[c] / (double)(ft_frames ? ft_frames : 1),
                        tot > 0 ? 100.0 * ft_ms[c] / tot : 0.0, (double)ft_seg[c] / (double)(ft_frames ? ft_frames : 1));
        if (ft_out) fclose(ft_out);
        ft_out = NULL;
        for (FtSet &s : fts) { for (ID3D11Query *q : s.q) q->Release(); s.q.clear(); REL(s.dj); }
    }
