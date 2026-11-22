#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Mach-O link gate for the macOS x64 build (docs/MACOS.md; the counterpart of tools/x64/pecheck.py).

    python tools/macos/machocheck.py <executable> [--limit 0x80000000] [-v]

Exit 0 when the image can hold the game's 4-byte pointers:
  * a thin x86_64 MH_EXECUTE (or the x86_64 slice of a universal file);
  * MH_PIE clear: ld64.lld links 4-byte X86_64_RELOC_UNSIGNED words into a PIE WITHOUT a rebase,
    so a slid image would hold wrong pointers and nothing else would notice;
  * every segment but __PAGEZERO ends below the limit (2 GB: game code tests bit 31);
  * __PAGEZERO is small (the default 4 GB one pushes the image above the limit).
No SDK, no Mac: plain struct parsing.
"""
import argparse, struct, sys

MH_MAGIC_64, FAT_MAGIC, FAT_MAGIC_64 = 0xFEEDFACF, 0xCAFEBABE, 0xCAFEBABF
CPU_X86_64 = 0x01000007
MH_EXECUTE, MH_PIE = 2, 0x200000
LC_SEGMENT_64 = 0x19


def slice_x64(b):
    m = struct.unpack_from(">I", b, 0)[0]
    if m not in (FAT_MAGIC, FAT_MAGIC_64):
        return b
    n = struct.unpack_from(">I", b, 4)[0]
    for i in range(n):
        if m == FAT_MAGIC:
            cpu, sub, off, size, al = struct.unpack_from(">iiIII", b, 8 + i * 20)
        else:
            cpu, sub, off, size, al, _ = struct.unpack_from(">iiQQII", b, 8 + i * 32)
        if cpu == CPU_X86_64:
            return b[off:off + size]
    raise SystemExit("machocheck: no x86_64 slice in the universal file")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--limit", type=lambda s: int(s, 0), default=0x80000000)
    ap.add_argument("-v", action="store_true")
    a = ap.parse_args()
    b = slice_x64(open(a.exe, "rb").read())
    magic, cpu, sub, ftype, ncmds, sz, flags, _ = struct.unpack_from("<IiiIIIII", b, 0)
    errs = []
    if magic != MH_MAGIC_64 or cpu != CPU_X86_64:
        raise SystemExit(f"machocheck: {a.exe}: not a 64-bit x86_64 Mach-O (magic {magic:#x}, cpu {cpu:#x})")
    if ftype != MH_EXECUTE:
        errs.append(f"filetype {ftype} (want MH_EXECUTE)")
    if flags & MH_PIE:
        errs.append("MH_PIE set: link with -no_pie (4-byte pointer words get no rebase)")
    off = 32
    for _ in range(ncmds):
        cmd, csz = struct.unpack_from("<II", b, off)
        if cmd == LC_SEGMENT_64:
            name = b[off + 8:off + 24].split(b"\0")[0].decode()
            vmaddr, vmsize = struct.unpack_from("<QQ", b, off + 24)
            if a.v:
                print(f"  {name:16s} {vmaddr:#014x} + {vmsize:#x}")
            if name == "__PAGEZERO":
                if vmsize > 0x400000:
                    errs.append(f"__PAGEZERO {vmsize:#x} (want <= 0x400000: -pagezero_size)")
            elif vmsize and vmaddr + vmsize > a.limit:
                errs.append(f"segment {name} {vmaddr:#x}+{vmsize:#x} ends above {a.limit:#x}")
        off += csz
    for e in errs:
        print(f"machocheck: {a.exe}: {e}")
    if not errs:
        print(f"machocheck: {a.exe}: OK (non-PIE, image below {a.limit:#x})")
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
