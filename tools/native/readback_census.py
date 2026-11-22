#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Census of the renderer -> game-logic data flows (docs/NATIVE-RENDER.md "Renderer -> logic
data flows"; history 2026-11-01 (renderdep)).

    python tools/native/readback_census.py [--check] [-v]

The game can only learn something from the GS / renderer through a few doors.  This lists every
site of them, in the compiled game set (game/src, overrides/src: an override replaces the game
file of the same stem) and in the port's runtime (src/):

  game side   sceGsExecStoreImage / GsDownloadImage_140f20 (local->host image read-backs),
              rg_gs_reg_r64 / rg_gs_priv_r64 (GS privileged registers: CSR, PMODE, DISPFBn,
              ...), sceGsSyncPath / sceGsSyncV (waits on the GS: timing only, no data);
  runtime     who serves them: assignments of rg_gs_store_hook, calls of gs_read_fifo /
              gpu_mem_read / gs_read_priv (the producers behind the game-side doors).

Each site must be on the allowlist below with its class:
  DATA-LOGIC  renderer data that reaches game state (a renderless build must reproduce it);
  DATA-VISUAL renderer data that only goes back to the screen (captures re-uploaded as textures);
  REG         a register the port derives from deterministic state (vsync count, own writes);
  SYNC        a wait (no data: deterministic in headless runs, the worker drained);
  SERVE       a runtime producer (must exist in every build kind, rendered AND renderless).
--check exits 1 when a site is not on the list (a NEW renderer -> logic door: classify it, and
if it carries data make sure renderless builds serve it the same way) or when a listed site is
gone (stale entry); --inject adds a fake unlisted site (the control: must fail).  Pure text scan, ~4 s.
--cache DIR (lane cut3d5, tools/native/census_cache.py; ctest passes <build>/census-cache): a file is
read again only when its mtime or size changed (or this script did); without it every file is read.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from census_cache import FileCache  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]

GAME_API = re.compile(r"\b(sceGsExecStoreImage|GsDownloadImage_140f20|rg_gs_reg_r64|rg_gs_priv_r64|"
                      r"rg_gs_read_rect|nr_tex_read_area|nr_texstore_read|"
                      r"sceGsSyncPath(?:_109030)?|sceGsSyncV)\s*\(")
RT_API = re.compile(r"\b(rg_gs_store_hook\s*=(?!=)|nr_readback_hook\s*=(?!=)|gs_read_fifo\s*\(|gpu_mem_read\s*\(|gs_read_priv\s*\()")
DECL = re.compile(r"^\s*(extern|asm|(?:static\s+)?(?:inline\s+)?(?:void|int|s32|u32|u64|uint32_t|uint64_t|"
                  r"unsigned(?:\s+long)*|long)\b[^=;]*\b\w+\s*\([^)]*\)\s*[;{]?\s*$)")

# (stem, api): (class, why)
GAME_ALLOW = {
    # (emufinal fix r3) the two read-backs are native calls now: rg_gs_read_rect (port/rg_disp.h) and
    # nr_tex_read_area; no store-image packet and no sceGsSyncPath / sceGsSyncV wait is left in
    # GfxEndFrame, GsDownloadImage, GfxSetVideoMode, GsClearDoubleBuffers or FixedTexUploadImpl (lanes flist, tex).
    ("GfxEndFrame_141c20", "rg_gs_read_rect"):
        ("DATA-LOGIC", "lens-flare 8x8 Z probe -> slot z; renderless: runtime.c sw_store (software GS)"),
    # (emurt gsin finisher r1) GsDownloadImage reads through the texture store by the typed reference (E1
    # nr_texstore_read; lane tex); nr_tex_read_area is gone
    ("GsDownloadImage_140f20", "nr_texstore_read"):
        ("DATA-VISUAL", "screen capture for ScreenFadeBlockCaptureFrame / MenuCaptureScreenTex"),
    ("ScreenFadeBlockCaptureFrame_177ed0", "GsDownloadImage_140f20"):
        ("DATA-VISUAL", "fade capture: pixels re-uploaded as a texture"),
    ("MenuCaptureScreenTex_298810", "GsDownloadImage_140f20"):
        ("DATA-VISUAL", "menu background capture: pixels re-uploaded as a texture"),
    # (emufinal fix r1) gone from the compiled set: GfxVblankStartHandler / SysInitHardware / GsDbufPutEnv
    # rg_gs_reg_r64, and sceGsSyncV in SysInitHardware, GsDbufPutEnv, GsClearDoubleBuffers, PadWaitReady,
    # PadPortOpen, title_TitleSessionInit (lanes kern, fold, ui2d, flist; devsvc unifdef)
}

# (path relative to src/, api): (class, why)
RT_ALLOW = {
    ("native/render/nr_scene.c", "gpu_mem_read"): ("SERVE", "native_readback / probe_async: the GPU's depth"),
    ("native/render/nr_scene.c", "gs_read_fifo"): ("SERVE", "native_readback, the oracle twin's GS-model branch"),
    ("runtime/runtime.c", "rg_gs_store_hook"):
        ("SERVE", "the oracle twin's libgraph: nr_native_store_fn (its words onto native_readback)"),
    # (gsm stage C) the typed request (nr_texstore.h nr_readback) nr_texstore_read hands to the runtime's reader
    ("runtime/runtime.c", "nr_readback_hook"):
        ("SERVE", "rendered: nr_native_readback_fn; renderless: sw_store (the software GS)"),
    ("runtime/runtime.c", "gs_read_fifo"): ("SERVE", "sw_store (renderless builds)"),
    ("ps2/hwbus/hwbus.c", "gs_read_priv"): ("SERVE", "privileged register reads (emulated bus)"),
    ("ps2/dmac/dmac.c", "gs_read_fifo"): ("SERVE", "VIF1 GS->MEM DMA (emulated DMA path)"),
    ("ps2/gs/gs_rec.c", "gs_read_fifo"): ("SERVE", "GS record replay"),
}


def strip_comments(t: str) -> str:
    t = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


CACHE = None   # (cut3d5) census_cache.FileCache; main() sets it


def tree(base):
    """every file path under base (the cache's directory index when there is one: no second walk)"""
    if CACHE.file:
        return sorted(Path(x) for x in CACHE.index(base))
    return sorted(base.rglob("*"))


def game_sites():
    files = {}
    for base in (ROOT / "game/src", ROOT / "overrides/src"):   # overrides win (later)
        for p in tree(base):
            if p.suffix in (".c", ".cpp") and "_data" not in p.parent.name:
                files[p.stem] = p
    out = {}

    def one(p):
        try:
            t = p.read_text(encoding="utf-8", errors="replace")
        except OSError:
            return []
        if not GAME_API.search(t):
            return []
        r = []
        for i, ln in enumerate(strip_comments(t).splitlines(), 1):
            for m in GAME_API.finditer(ln):
                r.append([m.group(1), i, bool(DECL.match(ln))])
        return r
    for _k, p in files.items():
        rp = p
        stem = rp.stem
        for api, i, decl in CACHE.get(p, "game", lambda: one(p)):
            if decl or stem == api:   # (a declaration / the SDK stub itself)
                continue
            out.setdefault((stem, api), []).append(f"{rp.relative_to(ROOT).as_posix()}:{i}")
    return out


def rt_sites():
    out = {}
    src = ROOT / "src"

    def one(p):
        t = p.read_text(encoding="utf-8", errors="replace")
        if not RT_API.search(t):
            return []
        r = []
        for i, ln in enumerate(strip_comments(t).splitlines(), 1):
            for m in RT_API.finditer(ln):
                if DECL.match(ln) or re.match(r"^\s*(uint32_t|int)\s+(gs_read_fifo|gpu_mem_read|gs_read_priv)\b", ln):
                    continue
                r.append([re.match(r"\w+", m.group(1)).group(0), i])
        return r
    for p in tree(src):
        if p.suffix not in (".c", ".cpp") or "sce" in p.relative_to(src).parts[:1]:
            continue
        rel = p.relative_to(src).as_posix()
        for api, i in CACHE.get(p, "rt", lambda: one(p)):
            out.setdefault((rel, api), []).append(f"src/{rel}:{i}")
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("-v", action="store_true", help="print every site")
    ap.add_argument("--inject", action="store_true", help="control: add a fake unlisted read-back site")
    ap.add_argument("--cache", type=Path, default=None, help="directory of the per-file result cache")
    a = ap.parse_args()
    global CACHE
    CACHE = FileCache(a.cache / "readback_census.json" if a.cache else None,
                      [Path(__file__).resolve(), Path(__file__).resolve().parent / "census_cache.py"])
    bad = 0
    gs = game_sites()
    if a.inject:
        gs[("InjectedProbe_000000", "sceGsExecStoreImage")] = ["(injected)"]
    for title, sites, allow in (("game", gs, GAME_ALLOW), ("runtime", rt_sites(), RT_ALLOW)):
        print(f"== {title}: {len(sites)} (site, api) pairs")
        for key in sorted(sites):
            cls, why = allow.get(key, ("NEW", "not classified: a new renderer -> logic door?"))
            if cls == "NEW":
                bad += 1
            print(f"  {cls:11s} {key[0]:40s} {key[1]:22s} {why}")
            if a.v or cls == "NEW":
                for s in sites[key]:
                    print(f"      {s}")
        for key in sorted(set(allow) - set(sites)):
            # a device implementation may be absent from this checkout (other backends)
            if title == "runtime" and not (ROOT / "src" / key[0]).exists():
                continue
            bad += 1
            print(f"  STALE       {key[0]:40s} {key[1]:22s} (listed, not found: update the allowlist)")
    CACHE.save()
    print(CACHE.summary(), file=sys.stderr)
    print(f"{'FAIL' if bad else 'ok'}: {bad} unclassified / stale")
    return 1 if (a.check and bad) else 0


if __name__ == "__main__":
    sys.exit(main())
