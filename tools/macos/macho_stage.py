#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Mach-O spelling stage for a derived x64 tree (docs/MACOS.md "Object format").

Run AFTER tools/x64/derive.py on a tree used only for macOS (it rewrites in place):

    python tools/x64/derive.py --out build/macos-x64src
    python tools/macos/macho_stage.py build/macos-x64src [--check]

What changes (the Windows / Linux trees never see this stage):
  attr    `section(".data$rgADDR")` -> `section("__DATA,__rgdata")`: Mach-O section names are
          "SEG,sect" (16 chars max, at most 255 sections per image), so the per-address
          sections that order the retail data image on COFF / ELF become ONE section; the
          order then comes from the input order (data-layer objects link in address order,
          as on ELF) -- checked by tools/x64/datalayout.py on the link map.
          `.sdata` / `.data` -> `__DATA,__data`, `.sbss` / `.bss` -> `__DATA,__bss`,
          `.text` -> `__TEXT,__text`.
  asmsec  addr32 blocks: `".section .data$rgADDR," RG_ASM_SECF_RW "\\n"` -> `".section __DATA,__rgdata\\n"`
  asmsym  addr32 blocks: C symbols in `.globl`, labels and `.long` lists get Mach-O's `_` prefix
  drsym   datareloc's RG_DR_ASYM / RG_DR_SYM macros take the `_` prefix on __APPLE__ too
Idempotent (a staged file starts with the rg:macho marker and is skipped).  --check: report what would change, write nothing.  Prints counts.
"""
import argparse, os, re, sys, collections

SEC_MAP = {
    ".sdata": "__DATA,__data",
    ".data": "__DATA,__data",
    ".sbss": "__DATA,__bss",
    ".bss": "__DATA,__bss",
    ".text": "__TEXT,__text",
}
RX_ATTR_RG = re.compile(r'section\("\.data\$rg[0-9A-Fa-f_]+"\)')
RX_ATTR = re.compile(r'section\("(\.sdata|\.data|\.sbss|\.bss|\.text)"\)')
RX_ASMSEC = re.compile(r'"\.section \.data\$rg[0-9A-Fa-f_]+," RG_ASM_SECF_R[OW] "\\n"')
RX_DRCOND = re.compile(r'#if defined\(_WIN32\) && defined\(__i386__\)(\s*\n#define RG_DR_A?SYM)')
# one C string literal on an addr32 asm line
RX_ASMLINE = re.compile(r'^(\s*)"((?:[^"\\]|\\.)*)"(.*)$')
RX_IDENT = re.compile(r'(?<![\w.$%])([A-Za-z_][A-Za-z0-9_]*)')


def prefix_syms(lit):
    """`_` before every C symbol in one addr32 literal (several asm lines joined by \\n)."""
    out = []
    for part in lit.split("\\n"):
        s = part.strip()
        if s.startswith(".globl ") or s.startswith(".long ") or s.startswith(".quad "):
            d, rest = s.split(" ", 1)
            rest = RX_IDENT.sub(lambda m: "_" + m.group(1), rest)
            part = part[: len(part) - len(part.lstrip())] + d + " " + rest
        elif re.fullmatch(r"[A-Za-z_]\w*:", s):
            part = part.replace(s, "_" + s)
        out.append(part)
    return "\\n".join(out)


MARK = "/* rg:macho (tools/macos/macho_stage.py) */\n"


def stage_text(s, c):
    if s.startswith(MARK):
        return s
    s2, k = RX_ATTR_RG.subn('section("__DATA,__rgdata")', s)
    c["attr-rg"] += k
    s2, k = RX_ATTR.subn(lambda m: 'section("%s")' % SEC_MAP[m.group(1)], s2)
    c["attr"] += k
    if "rg:addr32" in s2:
        s2, k = RX_ASMSEC.subn('".section __DATA,__rgdata\\\\n"', s2)
        c["asmsec"] += k
        lines = s2.split("\n")
        inasm = False
        for i, ln in enumerate(lines):
            if ln.startswith("__asm__("):
                inasm = True
                continue
            if inasm:
                m = RX_ASMLINE.match(ln)
                if m:
                    lit = m.group(2)
                    new = prefix_syms(lit)
                    if new != lit:
                        lines[i] = m.group(1) + '"' + new + '"' + m.group(3)
                        c["asmsym-lines"] += 1
                if ln.rstrip().endswith(");"):
                    inasm = False
        s2 = "\n".join(lines)
    if "RG_DR_" in s2:
        s2, k = RX_DRCOND.subn(r"#if (defined(_WIN32) && defined(__i386__)) || defined(__APPLE__)\1", s2)
        c["drsym"] += k
    return MARK + s2 if s2 != s else s


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tree")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    c = collections.Counter()
    order = {}
    for d in ("game", "overrides", "missing"):
        for dp, dn, fn in os.walk(os.path.join(a.tree, d)):
            for f in fn:
                if not f.endswith((".c", ".cpp", ".h", ".inc")):
                    continue
                p = os.path.join(dp, f)
                with open(p, encoding="utf-8", newline="") as fh:
                    s = fh.read()
                if "section(" not in s and "RG_DR_" not in s and "rg:addr32" not in s:
                    continue
                s2 = stage_text(s, c)
                collect_order(s2, order)
                if s2 != s:
                    c["files"] += 1
                    if not a.check:
                        with open(p, "w", encoding="utf-8", newline="") as fh:
                            fh.write(s2)
    # the link order of the data image (ld64 -order_file): COFF / ELF got it from the per-address
    # section names; on Mach-O the overrides' data objects and the gap pads would otherwise land
    # after the image (they link later).  Entries sorted by the retail address in the name.
    c["order"] = len(order)
    if not a.check:
        with open(os.path.join(a.tree, "RGDATA.order"), "w", encoding="utf-8", newline="\n") as o:
            for n in sorted(order, key=lambda k: (order[k], k)):
                o.write("_" + n + "\n")
    print("macho_stage:", ", ".join(f"{k}={v}" for k, v in sorted(c.items())), "(check only)" if a.check else "")


# names defined in the __rgdata image: C definitions with the section attribute and asm labels
RX_DEF_C = re.compile(r'\b([A-Za-z_]\w*_([0-9A-Fa-f]{8}))\s*(?:\[[^\]]*\])*\s*__attribute__\(\(section\("__DATA,__rgdata"\)')
RX_DEF_ASM = re.compile(r'(?:"|\\n)_([A-Za-z]\w*_([0-9A-Fa-f]{8})):')


def collect_order(s, order):
    if "__DATA,__rgdata" not in s:
        return
    for rx in (RX_DEF_C, RX_DEF_ASM):
        for m in rx.finditer(s):
            order[m.group(1)] = int(m.group(2), 16)


if __name__ == "__main__":
    sys.exit(main())
