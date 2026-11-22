#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Translate the game's VU0-model code into plain vector math (lane fvu0,
RG_VU0_PLAIN; docs/NATIVE-CPU.md section 10).

    python tools/vu0/vu0plain.py one SRC [OUT]        # one file (stdout if no OUT)
    python tools/vu0/vu0plain.py all [--out vu0plain] [--only SUBSTR] [--check]

Input: a compiled game source (game/<rel> or its overrides/<rel>) that uses the
VU0 model of port/vu0.h: `RG_VU0_FRAME;` frames, the vu0bind-bound names
(`#define v4_x RG_VU0_BIND_VF(4, T)`), the mwcc intrinsics (`_vmul(...)`), the
vu0asm calls (`rg_vu0_fmac(RG_VMUL, RG_XYZ, 5, 4, 4, RG_BC_NONE)`), the
libvu0.h / vu0inline.h macros, frame helpers (`rg_vu0_state *rg_vu0_p_`) and
the two named contexts (port/vu0_ctx.h).

Output: the same file with every one of those replaced by plain code on
ordinary locals (port/vmath.h): each former register a function uses becomes
one local of that function (named after the decomp's binding when it has one,
else vfN / vacc / vq / g_<gpr>), zero-initialised as the frame was; every
instruction becomes ONE value expression on those locals with the same
operands, lane mask and operation order (`(vf5 = rgv_mul(vf5, RGV_XYZ, vf4,
vf4))`), so the result is the old computation by construction:
  * vf0 reads are the constant RGV_VF0; writes to vf0 by an instruction are
    dropped (as the model did), a binding that writes vf0 gets a local;
  * ACC, Q, the clip history and the EE GPR temporaries the old asm named are
    locals (a GPR temporary keeps the old 128-bit behaviour: `mfc1` widens
    into lanes x/y and keeps z/w, which a later full copy carries);
  * a frame helper (a static function that ran on its caller's register
    file) takes pointers to exactly the caller's locals it reads or writes;
  * a named context (cross-file protocol) becomes a named global struct of
    the values the protocol shares (vu0plain/vmath_ctx.h, src/native/vu0/vmath_ctx.c).
Anything the translator cannot place (a register number that is not a
constant, vcallms on the model path, a raw `rg_vu0` use) stops the file with
an error: those are listed for a hand port.

Every output file starts with `/* rg-vu0plain: from <tree>/<rel> sha256 <hex> */`;
tools/gamesrcs.py --vu0plain refuses a stale one.
"""
from __future__ import annotations

import argparse
import hashlib
import re
import sys
from pathlib import Path

PORT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PORT / "tools" / "census"))
sys.path.insert(0, str(PORT / "tools"))
import snapshot as S  # noqa: E402

INC = PORT / "src" / "sce" / "vu0" / "model"   # (emufinal fold) the VU0 model headers: oracle / test only


class XErr(Exception):
    pass


# ------------------------------------------------------------------ constants
ENUMS = {
    "RG_X": 1, "RG_Y": 2, "RG_Z": 4, "RG_W": 8, "RG_XY": 3, "RG_XZ": 5, "RG_YZ": 6,
    "RG_XYZ": 7, "RG_XW": 9, "RG_YW": 10, "RG_XYW": 11, "RG_ZW": 12, "RG_XZW": 13,
    "RG_YZW": 14, "RG_XYZW": 15,
    "RG_BC_NONE": -1, "RG_BC_X": 0, "RG_BC_Y": 1, "RG_BC_Z": 2, "RG_BC_W": 3,
    "RG_FT_Q": 32, "RG_FT_I": 33,
    "RG_VADD": 0, "RG_VSUB": 1, "RG_VMUL": 2, "RG_VMAX": 3, "RG_VMINI": 4, "RG_VMADD": 5,
    "RG_VMSUB": 6, "RG_VADDA": 7, "RG_VSUBA": 8, "RG_VMULA": 9, "RG_VMADDA": 10, "RG_VMSUBA": 11,
}
GPRN = ["zero", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
        "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra"]
MWMASK = {1: "RGV_W", 2: "RGV_Z", 3: "RGV_ZW", 4: "RGV_Y", 5: "RGV_YW", 6: "RGV_YZ", 7: "RGV_YZW",
          8: "RGV_X", 9: "RGV_XW", 10: "RGV_XZ", 11: "RGV_XZW", 12: "RGV_XY", 13: "RGV_XYW",
          14: "RGV_XYZ", 15: "RGV_XYZW"}
MWFIELD = {8: "RGV_FX", 4: "RGV_FY", 2: "RGV_FZ", 1: "RGV_FW"}
CTXMODE = {"RG_VU0_IS_LOCAL": 1, "RG_VU0_LOCAL": 1, "RG_VU0_IEEE": 1, "RG_VU0_ORACLE": 0,
           "RG_VU0_NO_FRAMES": 0, "RG_VU0_PLAIN": 1}


def rgmask_to_mw(m: int) -> str:
    """port/vu0.h mask (x=1) -> mwcc encoding (x=8) name"""
    mw = ((m & 1) << 3) | ((m & 2) << 1) | ((m & 4) >> 1) | ((m & 8) >> 3)
    if mw == 0:
        raise XErr("empty mask")
    return MWMASK[mw]


def lane_to_field(k: int) -> str:
    return MWFIELD[8 >> k]


# ------------------------------------------------------------ text helpers
def blank(text: str) -> str:
    """comments and string contents blanked (positions kept)"""
    return S.strip_comments(text)[1]


def match_paren(b: str, i: int) -> int:
    """b[i] == '(' -> index of the matching ')'"""
    d = 0
    for j in range(i, len(b)):
        c = b[j]
        if c in "([{":
            d += 1
        elif c in ")]}":
            d -= 1
            if d == 0:
                return j
    raise XErr("unbalanced parenthesis")


def split_args(text: str, b: str) -> list[str]:
    """top-level comma split of an argument list (no outer parens)"""
    out, d, last = [], 0, 0
    for j, c in enumerate(b):
        if c in "([{":
            d += 1
        elif c in ")]}":
            d -= 1
        elif c == "," and d == 0:
            out.append(text[last:j])
            last = j + 1
    if text.strip() or out:
        out.append(text[last:])
    return out


def cval(s: str):
    s = s.strip()
    while s.startswith("(") and s.endswith(")"):
        s = s[1:-1].strip()
    if re.fullmatch(r"-?\d+", s):
        return int(s)
    if re.fullmatch(r"0[xX][0-9a-fA-F]+", s):
        return int(s, 16)
    if s in ENUMS:
        return ENUMS[s]
    m = re.fullmatch(r"RG_VF_vf(\d+)", s)
    if m:
        return int(m.group(1))
    m = re.fullmatch(r"RG_GPR_(\w+)", s)
    if m and m.group(1) in GPRN:
        return GPRN.index(m.group(1))
    m = re.fullmatch(r"RG_MASK_(\w+)", s)
    if m:
        return ENUMS["RG_" + m.group(1).upper()]
    m = re.fullmatch(r"RG_BC_([xyzw])", s)
    if m:
        return "xyzw".index(m.group(1))
    return None


def need(s: str, what: str) -> int:
    v = cval(s)
    if v is None:
        raise XErr(f"{what} is not a constant: {s.strip()!r}")
    return v


# ------------------------------------------------- mini preprocessor (libvu0.h)
TOK = re.compile(r"\s+|[A-Za-z_]\w*|0[xX][0-9a-fA-F]+|\d+|##|#|\.\.\.|->|[^\sA-Za-z_0-9]")


def toks(s: str) -> list[str]:
    return [t for t in TOK.findall(s)]


def parse_defines(path: Path) -> dict:
    text = S.strip_comments(path.read_text(encoding="utf-8"))[0]
    text = re.sub(r"\\\n", " ", text)
    out = {}
    for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)(\(([^)]*)\))?([^\n]*)", text, re.M):
        name, params, body = m.group(1), m.group(3), m.group(4).strip()
        ps = None if m.group(2) is None else [p.strip() for p in params.split(",") if p.strip()]
        out[name] = (ps, body)
    return out


class Cpp:
    def __init__(self, defs: dict):
        self.defs = defs

    def expand(self, s: str, hide=frozenset()) -> str:
        t = toks(s)
        out: list[str] = []
        i = 0
        while i < len(t):
            w = t[i]
            if w in self.defs and w not in hide:
                ps, body = self.defs[w]
                if ps is None:
                    out.append(self.expand(body, hide | {w}))
                    i += 1
                    continue
                j = i + 1
                while j < len(t) and t[j].isspace():
                    j += 1
                if j >= len(t) or t[j] != "(":
                    out.append(w)
                    i += 1
                    continue
                d, k, args, cur = 0, j, [], []
                while k < len(t):
                    c = t[k]
                    if c == "(":
                        d += 1
                        if d > 1:
                            cur.append(c)
                    elif c == ")":
                        d -= 1
                        if d == 0:
                            break
                        cur.append(c)
                    elif c == "," and d == 1:
                        args.append("".join(cur)); cur = []
                    else:
                        cur.append(c)
                    k += 1
                args.append("".join(cur))
                if ps == [] and args == [""]:
                    args = []
                out.append(self.expand(self.subst(ps, body, args), hide | {w}))
                i = k + 1
                continue
            out.append(w)
            i += 1
        return "".join(out)

    def subst(self, ps, body, args):
        if len(args) != len(ps):
            raise XErr(f"macro arity: {ps} vs {args}")
        amap = {p: a.strip() for p, a in zip(ps, args)}
        bt = [x for x in toks(body)]
        res: list[str] = []
        i = 0
        while i < len(bt):
            x = bt[i]
            # a ## b: operands not expanded
            nxt = i + 1
            while nxt < len(bt) and bt[nxt].isspace():
                nxt += 1
            if nxt < len(bt) and bt[nxt] == "##":
                k = nxt + 1
                while k < len(bt) and bt[k].isspace():
                    k += 1
                left = amap.get(x, x)
                right = amap.get(bt[k], bt[k])
                # chained pasting is not used by these headers
                res.append(left + right)
                i = k + 1
                continue
            if x in amap:
                res.append(self.expand(amap[x]))
            else:
                res.append(x)
            i += 1
        return "".join(res)


LIB_DEFS = parse_defines(INC / "libvu0.h")
VU0H_DEFS = {k: v for k, v in parse_defines(INC / "port" / "vu0.h").items()
             if re.match(r"RG_(VF_vf|MASK_|BC_[xyzw]$|GPR_)", k)}
LIB_MACROS = {k for k, (ps, _) in LIB_DEFS.items() if ps is not None and k.startswith("Vu0")}
INL_TEXT = (INC / "vu0inline.h").read_text(encoding="utf-8")
INL_MACROS = dict(re.findall(r"#define (Vu0\w+)\(\.\.\.\) (Vu0\w+_f)\(&rg_vu0, __VA_ARGS__\)", INL_TEXT))


# ----------------------------------------------------------- conditionals
def resolve_conditionals(text: str) -> str:
    """keep the native-mode branch of #if/#ifdef blocks whose condition names
    only RG_VU0_* switches; other conditionals are left alone"""
    lines = text.split("\n")
    out = []
    stack = []  # (kind, active_branch_keep, taken) kind: 'vu0' or 'other'
    for ln in lines:
        m = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", ln)
        if m:
            kw, cond = m.group(1), m.group(2).strip()
            cond = re.sub(r"/\*.*?\*/|//.*", "", cond).strip()
            if kw in ("if", "ifdef", "ifndef"):
                names = re.findall(r"[A-Za-z_]\w*", cond)
                vu0 = names and all(n in CTXMODE or n == "defined" for n in names)
                if vu0:
                    v = eval_cond(kw, cond)
                    stack.append(["vu0", v, v])
                    continue
                stack.append(["other", True, True])
            elif kw == "elif" and stack and stack[-1][0] == "vu0":
                top = stack[-1]
                v = (not top[2]) and eval_cond("if", cond)
                top[1] = v
                top[2] = top[2] or v
                continue
            elif kw == "else" and stack and stack[-1][0] == "vu0":
                top = stack[-1]
                top[1] = not top[2]
                top[2] = True
                continue
            elif kw == "endif" and stack:
                if stack.pop()[0] == "vu0":
                    continue
        if all(s[1] for s in stack if s[0] == "vu0"):
            out.append(ln)
    return "\n".join(out)


def eval_cond(kw: str, cond: str) -> bool:
    if kw == "ifdef":
        return bool(CTXMODE.get(cond, 0))
    if kw == "ifndef":
        return not CTXMODE.get(cond, 0)
    e = re.sub(r"defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)",
               lambda m: str(CTXMODE.get(m.group(1) or m.group(2), 0)), cond)
    e = re.sub(r"[A-Za-z_]\w*", lambda m: str(CTXMODE.get(m.group(0), 0)), e)
    e = e.replace("&&", " and ").replace("||", " or ").replace("!", " not ")
    return bool(eval(e))


# ------------------------------------------------------------- translator
INTR = {  # name -> (rgv function, kind)
    "_vadd": ("rgv_add", "v"), "_vsub": ("rgv_sub", "v"), "_vmul": ("rgv_mul", "v"),
    "_vmax": ("rgv_max", "v"), "_vmini": ("rgv_min", "v"),
    "_vaddbc": ("rgv_addbc", "bc"), "_vsubbc": ("rgv_subbc", "bc"), "_vmulbc": ("rgv_mulbc", "bc"),
    "_vmaxbc": ("rgv_maxbc", "bc"), "_vminibc": ("rgv_minbc", "bc"),
    "_vaddf": ("rgv_adds", "v"), "_vsubf": ("rgv_subs", "v"), "_vmulf": ("rgv_muls", "v"),
    "_vmadd": ("rgv_madd", "v"), "_vmsub": ("rgv_msub", "v"),
    "_vmaddbc": ("rgv_maddbc", "bc"), "_vmsubbc": ("rgv_msubbc", "bc"),
    "_vopmsub": ("rgv_opmsub", "op"), "_vopmula": ("rgv_opmula", "op"),
    "_vmove": ("rgv_move", "v"), "_vmr32": ("rgv_rot", "v"), "_vabs": ("rgv_abs", "v"),
    "_vftoi0": ("rgv_ftoi", "f0"), "_vftoi4": ("rgv_ftoi", "f4"), "_vftoi12": ("rgv_ftoi", "f12"),
    "_vftoi15": ("rgv_ftoi", "f15"),
    "_vitof0": ("rgv_itof", "f0"), "_vitof4": ("rgv_itof", "f4"), "_vitof12": ("rgv_itof", "f12"),
    "_vitof15": ("rgv_itof", "f15"),
    "_vdiv": ("rgv_div", "q"), "_vsqrt": ("rgv_sqrt", "q"), "_vrsqrt": ("rgv_rsqrt", "q"),
    "_vwaitq": (None, "waitq"), "_vnop": (None, "nop"),
}
FMAC_FN = {0: "add", 1: "sub", 2: "mul", 3: "max", 4: "min", 5: "madd", 6: "msub",
           7: "add", 8: "sub", 9: "mul", 10: "madd", 11: "msub"}

SCAN = re.compile(r"\b(?!rg_vu0s_)([A-Za-z_]\w*)\s*\(\s*&\s*rg_vu0\s*[,)]|\brg_vu0s?_(\w+)\s*\(|"
                  r"\b(_v[a-z0-9]+)\s*\(|\b(Vu0\w+)\s*\(|\b(rg_vu0)\b|\b([A-Za-z_]\w*)\b")


class Fn:
    def __init__(self, name):
        self.name = name
        self.regs: set = set()        # register keys used directly
        self.calls: set = set()       # helpers called
        self.bnames: dict = {}        # reg key -> [bound names used]
        self.vf0_written = False


class Translator:
    def __init__(self, text: str, rel: str, ctxname: str | None = None):
        self.rel = rel
        self.text = text
        self.ctx = ctxname
        self.bound: dict = {}   # name -> (regkey, typename)
        self.types: dict = {}   # typedef name -> base text
        self.helpers: set = set()
        self.notes: list[str] = []

    # ---- placeholders: \x01key\x02 ----
    @staticmethod
    def ph(key: str) -> str:
        return "\x01" + key + "\x02"

    def reg(self, fn: Fn, key: str, read=True) -> str:
        if key == "vf0":
            return self.ph("vf0r" if read else "vf0w")
        fn.regs.add(key)
        return self.ph(key)

    def vf(self, fn, n: int) -> str:
        return self.reg(fn, f"vf{n}")

    def g(self, fn, n: int) -> str:
        return self.reg(fn, f"g{n}")

    # ---- one construct ----
    def asmcall(self, fn: Fn, op: str, a: list[str]) -> str:
        A = [x.strip() for x in a]
        if op == "fmac":
            o, m, fd, fs, ft, bc = (need(A[0], "op"), need(A[1], "mask"), need(A[2], "fd"),
                                    need(A[3], "fs"), need(A[4], "ft"), need(A[5], "bc"))
            accf = o >= 7
            if not accf and fd == 0:
                return "((void)0)"
            d = self.reg(fn, "acc") if accf else self.vf(fn, fd)
            s = self.vf(fn, fs)
            name = FMAC_FN[o]
            mm = rgmask_to_mw(m)
            if ft >= 32:
                t = self.reg(fn, "q") if ft == 32 else self.reg(fn, "i")
                f = f"rgv_{name}s"
                tail = f"{t}"
            elif bc >= 0:
                f = f"rgv_{name}bc"
                tail = f"{self.vf(fn, ft)}, {lane_to_field(bc)}"
            else:
                f = f"rgv_{name}"
                tail = self.vf(fn, ft)
            if name in ("madd", "msub"):
                return f"({d} = {f}({d}, {mm}, {self.reg(fn, 'acc')}, {s}, {tail}))"
            return f"({d} = {f}({d}, {mm}, {s}, {tail}))"
        if op == "opmula":
            fs, ft = need(A[0], "fs"), need(A[1], "ft")
            acc = self.reg(fn, "acc")
            return f"({acc} = rgv_opmula({acc}, {self.vf(fn, fs)}, {self.vf(fn, ft)}))"
        if op == "opmsub":
            fd, fs, ft = need(A[0], "fd"), need(A[1], "fs"), need(A[2], "ft")
            if fd == 0:
                return "((void)0)"
            d = self.vf(fn, fd)
            return f"({d} = rgv_opmsub({d}, {self.reg(fn, 'acc')}, {self.vf(fn, fs)}, {self.vf(fn, ft)}))"
        if op in ("abs", "move", "mr32"):
            m, ft, fs = need(A[0], "mask"), need(A[1], "ft"), need(A[2], "fs")
            if ft == 0:
                return "((void)0)"
            d = self.vf(fn, ft)
            f = {"abs": "rgv_abs", "move": "rgv_move", "mr32": "rgv_rot"}[op]
            return f"({d} = {f}({d}, {rgmask_to_mw(m)}, {self.vf(fn, fs)}))"
        if op in ("ftoi", "itof"):
            n, m, ft, fs = need(A[0], "n"), need(A[1], "mask"), need(A[2], "ft"), need(A[3], "fs")
            if ft == 0:
                return "((void)0)"
            d = self.vf(fn, ft)
            f = "rgv_ftoi" if op == "ftoi" else "rgv_itof_t"
            return f"({d} = {f}({d}, {rgmask_to_mw(m)}, {n}, {self.vf(fn, fs)}))"
        if op == "clip":
            fs, ft = need(A[0], "fs"), need(A[1], "ft")
            c = self.reg(fn, "clip")
            return f"({c} = rgv_clip({c}, {self.vf(fn, fs)}, {self.vf(fn, ft)}))"
        if op == "div":
            fs, fsf, ft, ftf = (need(x, "div operand") for x in A[:4])
            q = self.reg(fn, "q")
            return (f"({q} = rgv_div({self.vf(fn, fs)}, {lane_to_field(fsf)}, "
                    f"{self.vf(fn, ft)}, {lane_to_field(ftf)}))")
        if op == "sqrt":
            ft, ftf = need(A[0], "ft"), need(A[1], "ftf")
            q = self.reg(fn, "q")
            return f"({q} = rgv_sqrt({self.vf(fn, ft)}, {lane_to_field(ftf)}))"
        if op == "rsqrt":
            fs, fsf, ft, ftf = (need(x, "rsqrt operand") for x in A[:4])
            q = self.reg(fn, "q")
            return (f"({q} = rgv_rsqrt({self.vf(fn, fs)}, {lane_to_field(fsf)}, "
                    f"{self.vf(fn, ft)}, {lane_to_field(ftf)}))")
        if op == "waitq":
            return "((void)0)"
        if op == "lqc2":
            ft = need(A[0], "ft")
            if ft == 0:
                return f"((void)({A[1]}))"
            d = self.vf(fn, ft)
            return f"({d} = rgv_ld({A[1]}))"
        if op == "sqc2":
            ft = need(A[0], "ft")
            return f"rgv_st({A[1]}, {self.vf(fn, ft)})"
        if op == "mfc1":
            rt = need(A[0], "rt")
            if rt == 0:
                return f"((void)({A[1]}))"
            g = self.g(fn, rt)
            return f"({g} = rgv_wf({g}, {A[1]}))"
        if op == "mtc1":
            rt = need(A[0], "rt")
            return "0.0f" if rt == 0 else f"rgv_f({self.g(fn, rt)}, 0)"
        if op == "qmtc2":
            rt, ft = need(A[0], "rt"), need(A[1], "ft")
            if ft == 0:
                return "((void)0)"
            d = self.vf(fn, ft)
            return f"({d} = 0)" if rt == 0 else f"({d} = {self.g(fn, rt)})"
        if op == "qmfc2":
            rt, ft = need(A[0], "rt"), need(A[1], "ft")
            if rt == 0:
                return "((void)0)"
            g = self.g(fn, rt)
            return f"({g} = {self.vf(fn, ft)})"
        if op in ("cfc2", "ctl_read"):
            if op == "cfc2":
                rt, cid = need(A[0], "rt"), need(A[1], "ctl id")
            else:
                rt, cid = None, need(A[0], "ctl id")
            if 0 < cid < 16:
                v = f"({self.reg(fn, f'vi{cid}')} & 0xFFFFu)"
            elif cid == 0:
                v = "0u"
            elif cid == 18:
                v = self.reg(fn, "clip")
            elif cid == 21:
                v = f"rgm_f2u({self.reg(fn, 'i')})"
            elif cid == 22:
                v = f"rgm_f2u({self.reg(fn, 'q')})"
            elif cid in (20, 23):
                raise XErr(f"control register {cid} (R/P) read")
            else:
                v = "0u"
            if rt is None:
                return v
            if rt == 0:
                return "((void)0)"
            g = self.g(fn, rt)
            return f"({g} = rgv_w32({g}, {v}))"
        if op in ("ctc2", "ctl_write"):
            if op == "ctc2":
                rt, cid = need(A[0], "rt"), need(A[1], "ctl id")
                v = "0u" if rt == 0 else f"rgv_in({self.g(fn, rt)}).u[0]"
            else:
                cid, v = need(A[0], "ctl id"), f"(rgm_u32)({A[1]})"
            if 0 < cid < 16:
                return f"({self.reg(fn, f'vi{cid}')} = {v} & 0xFFFFu)"
            if cid == 18:
                return f"({self.reg(fn, 'clip')} = {v} & 0xFFFFFFu)"
            if cid == 21:
                return f"({self.reg(fn, 'i')} = rgm_u2f({v}))"
            if cid == 22:
                return f"({self.reg(fn, 'q')} = rgm_u2f({v}))"
            if cid in (20,):
                raise XErr("control register R written")
            return "((void)0)"
        if op == "lq":
            rt = need(A[0], "rt")
            if rt == 0:
                return f"((void)({A[1]}))"
            g = self.g(fn, rt)
            return f"({g} = rgv_ld({A[1]}))"
        if op == "sq":
            rt = need(A[0], "rt")
            return f"rgv_st({A[1]}, 0)" if rt == 0 else f"rgv_st({A[1]}, {self.g(fn, rt)})"
        if op == "gpr_setp":
            rt = need(A[0], "rt")
            return f"({self.reg(fn, f'p{rt}')} = (char *)({A[1]}))"
        if op == "gptr":
            rt = need(A[0], "rt")
            return self.reg(fn, f"p{rt}")
        if op == "getf":
            v, k = need(A[0], "vf"), need(A[1], "lane")
            return f"rgv_f({self.vf(fn, v)}, {k})"
        if op == "getq":
            return self.reg(fn, "q")
        raise XErr(f"rg_vu0_{op} has no plain form")

    def intrinsic(self, fn: Fn, name: str, a: list[str]) -> str:
        f, kind = INTR[name]
        A = [x.strip() for x in a]
        if kind == "nop":
            return "((void)0)"
        d = A[0]
        if kind == "waitq":
            return f"({d})"
        if kind == "q":
            if name == "_vsqrt":
                return f"({d} = rgv_sqrt({A[1]}, {self.fld(A[2])}))"
            return f"({d} = {f}({A[1]}, {self.fld(A[2])}, {A[3]}, {self.fld(A[4])}))"
        if kind == "op":
            if name == "_vopmula":
                return f"({d} = rgv_opmula({d}, {A[1]}, {A[2]}))"
            return f"({d} = rgv_opmsub({d}, {A[1]}, {A[2]}, {A[3]}))"
        if kind.startswith("f"):
            return f"({d} = {f}({d}, {self.msk(A[1])}, {kind[1:]}, {A[2]}))"
        rest = A[2:]
        if kind == "bc":
            rest = rest[:-1] + [self.fld(rest[-1])]
        return f"({d} = {f}({d}, {self.msk(A[1])}, {', '.join(rest)}))"

    @staticmethod
    def msk(s):
        v = cval(s)
        return MWMASK.get(v, s) if v is not None else s

    @staticmethod
    def fld(s):
        v = cval(s)
        return MWFIELD.get(v, s) if v is not None else s

    # ---- body walk ----
    def xlate(self, fn: Fn, text: str) -> str:
        b = blank(text)
        out = []
        i = 0
        while True:
            m = SCAN.search(b, i)
            if not m:
                out.append(text[i:])
                break
            out.append(text[i:m.start()])
            if m.group(2) is not None or m.group(3) is not None or m.group(4) is not None:
                word = m.group(2) or m.group(3) or m.group(4)
                po = m.end() - 1
                pc = match_paren(b, po)
                inner, binner = text[po + 1:pc], b[po + 1:pc]
                args = split_args(inner, binner)
                if m.group(2) is not None:
                    if m.group(0).startswith("rg_vu0s_"):
                        if not args or args[0].strip() != "&rg_vu0":
                            raise XErr("rg_vu0s_ call on another state")
                        args = args[1:]
                    if word in ("vcallms", "srt"):
                        if word == "srt":
                            out.append(text[m.start():pc + 1])
                            i = pc + 1
                            continue
                        raise XErr("vcallms on the model path")
                    targs = [self.xlate(fn, x) for x in args]
                    out.append(self.asmcall(fn, word, targs))
                elif m.group(3) is not None:
                    if word not in INTR:
                        out.append(text[m.start():po])
                        i = po
                        continue
                    targs = [self.xlate(fn, x) for x in args]
                    if targs and INTR[word][1] not in ("nop",):
                        dst = args[0].strip()
                        if dst in self.bound and self.bound[dst][0] == "vf0":
                            fn.vf0_written = True
                    out.append(self.intrinsic(fn, word, targs))
                else:
                    if word in self.inl_macros:
                        helper = self.inl_macros[word]
                        out.append(self.xlate(fn, f"{helper}(&rg_vu0, {inner})" if inner.strip()
                                              else f"{helper}(&rg_vu0)"))
                    elif word in LIB_MACROS:
                        exp = Cpp({**LIB_DEFS, **VU0H_DEFS}).expand(f"{word}({inner})")
                        out.append(self.xlate(fn, exp))
                    else:
                        out.append(text[m.start():po])
                        i = po
                        continue
                i = pc + 1
                continue
            if m.group(1) is not None:
                callee = m.group(1)
                if callee not in self.helpers:
                    raise XErr(f"call {callee}(&rg_vu0, ...) to a function that is not a frame helper")
                po = b.index("(", m.start())
                pc = match_paren(b, po)
                inner, binner = text[po + 1:pc], b[po + 1:pc]
                args = split_args(inner, binner)[1:]
                targs = [self.xlate(fn, x) for x in args]
                fn.calls.add(callee)
                out.append(f"{callee}(" + self.ph(f"args:{callee}:{1 if targs else 0}")
                           + ", ".join(t.strip() for t in targs) + ")")
                i = pc + 1
                continue
            if m.group(5) is not None:
                mv = re.match(r"rg_vu0\s*\.\s*vf\s*\[\s*(\d+)\s*\]", b[m.start():])
                if not mv:
                    raise XErr("raw rg_vu0 use")
                after = b[m.start() + mv.end():]
                ma = re.match(r"\s*\.\s*[uif]\s*\[[^\]]*\]\s*(=(?!=)|\+=|-=|\|=|&=)", after)
                if ma or re.match(r"\s*=(?!=)", after):
                    raise XErr("raw write to rg_vu0.vf[]")
                out.append(f"rgv_in({self.vf(fn, int(mv.group(1)))})")
                i = m.start() + mv.end()
                continue
            w = m.group(6)
            if w in self.bound:
                key, _ = self.bound[w]
                if key == "vf0":
                    # an assignment to the bound vf0 name
                    rest = b[m.end():m.end() + 3].lstrip()
                    if rest.startswith("=") and not rest.startswith("=="):
                        fn.vf0_written = True
                    out.append(self.ph("vf0b"))
                else:
                    fn.regs.add(key)
                    fn.bnames.setdefault(key, [])
                    if w not in fn.bnames[key]:
                        fn.bnames[key].append(w)
                    out.append(self.ph(key))
                i = m.end()
                continue
            out.append(text[m.start():m.end()])
            i = m.end()
        return "".join(out)

    # ---- file ----
    def run(self) -> str:
        text = resolve_conditionals(self.text)
        # vu0inline.h helpers used by this file: paste their definitions
        self.inl_macros = {}
        if re.search(r'#\s*include\s*[<"]vu0inline\.h[">]', text):
            self.inl_macros = dict(INL_MACROS)
            inl_funcs = S.find_funcs(blank(INL_TEXT))
            used = {h for mname, h in INL_MACROS.items() if re.search(r"\b%s\s*\(" % mname, blank(text))}
            defs = []
            for f in inl_funcs:
                if f.name in used:
                    defs.append(INL_TEXT[f.start:f.body_close + 1].strip())
            text = re.sub(r'#\s*include\s*[<"]vu0inline\.h[">][^\n]*',
                          "/* vu0inline.h helpers (port replacement), as plain code: */\n"
                          + "\n\n".join(defs), text, count=1)
        # bound names
        for m in re.finditer(r"^[ \t]*typedef\s+([^;]*?)\s+([A-Za-z_]\w*)\s*;", text, re.M):
            self.types[m.group(2)] = m.group(1)
        for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)[ \t]+RG_VU0_BIND_(VF|ACC|Q)\(\s*(?:(\d+)\s*,\s*)?([A-Za-z_]\w*)\s*\)",
                             text, re.M):
            name, kind, n, ty = m.group(1), m.group(2), m.group(3), m.group(4)
            key = {"VF": f"vf{n}", "ACC": "acc", "Q": "q"}[kind]
            base = ty
            for _ in range(6):
                nb_ = re.sub(r"__attribute__\s*\(\([^()]*(?:\([^()]*\))?[^()]*\)\)", "", self.types.get(base.split()[0] if base.split() else base, base)).strip()
                if nb_ == base:
                    break
                base = nb_
            if kind == "Q":
                if not re.search(r"\bfloat\b|\bf32\b", base):
                    raise XErr(f"Q bound as {base}")
            elif not re.search(r"\b(rg_)?[us]128\b", base):
                raise XErr(f"{name} bound as {base}")
            self.bound[name] = (key, ty)
        text = re.sub(r"^([ \t]*#[ \t]*define[ \t]+[A-Za-z_]\w*[ \t]+RG_VU0_BIND_[^\n]*)",
                      lambda m: "/* " + m.group(1).strip().replace("*/", "* /") + "  (rg:vu0plain: a local of each function) */",
                      text, flags=re.M)
        text = re.sub(r'#\s*include\s*"port/vu0intrin\.h"', '#include "port/vmath.h"', text)
        text = re.sub(r'#\s*include\s*[<"]libvu0\.h[">]', '#include "port/vmath.h" /* was libvu0.h */', text)
        text = re.sub(r'#\s*include\s*"port/vu0\.h"', '#include "port/vmath.h"', text)
        ctx = None
        mctx = re.search(r"^[ \t]*#[ \t]*define[ \t]+RG_VU0_CTX_NAME[ \t]+(\w+)[^\n]*\n(?:[^\n]*\n)*?[ \t]*#[ \t]*include[ \t]*\"port/vu0_ctx\.h\"[^\n]*",
                         text, re.M)
        if mctx:
            ctx = mctx.group(1)
            text = text[:mctx.start()] + (f'#include "port/vmath_ctx.h" /* the {ctx} protocol\'s shared values '
                                          f'(was the named context {ctx}) */') + text[mctx.end():]
        self.ctx = ctx
        # helper bracket lines
        text = re.sub(r'^[ \t]*#pragma (push|pop)_macro\("rg_vu0"\)[ \t]*\n', "", text, flags=re.M)
        text = re.sub(r"^[ \t]*#define rg_vu0 \(\*rg_vu0_p_\)[ \t]*\n", "", text, flags=re.M)
        text = re.sub(r"^[ \t]*#undef rg_vu0[ \t]*\n", "", text, flags=re.M)
        text = self.specialize(text)
        funcs = [f for f in S.find_funcs(blank(text)) if f.kind in ("func", "member")]
        for f in funcs:
            if re.search(r"rg_vu0_state\s*\*\s*rg_vu0_p_", f.header):
                self.helpers.add(f.name)
        # first pass: translate bodies with placeholders
        fns: dict = {}
        pieces = []
        last = 0
        for f in funcs:
            body = text[f.body_open:f.body_close + 1]
            bb = blank(body)
            is_helper = f.name in self.helpers
            has_frame = "RG_VU0_FRAME" in bb
            uses_bound = any(re.search(r"\b%s\b" % re.escape(n), bb) for n in self.bound)
            if not (is_helper or has_frame or (ctx and (uses_bound or re.search(r"rg_vu0|_v[a-z0-9]+\s*\(|\bVu0", bb)))):
                if uses_bound:
                    raise XErr(f"{f.name}: bound register name without a frame")
                if re.search(r"\brg_vu0\b|RG_VU0_BIND|\brg_vu0s?_\w+\s*\(", bb):
                    raise XErr(f"{f.name}: model use without a frame")
                continue
            fn = Fn(f.name)
            fn.helper = is_helper
            fn.ctxfn = bool(ctx) and not is_helper and not has_frame
            nb = self.xlate(fn, body)
            nb = re.sub(r"RG_VU0_FRAME\s*;", self.ph("decls"), nb, count=1)
            if fn.ctxfn:
                nb = "{" + self.ph("decls") + nb[1:]
            hdr = text[f.start:f.body_open]
            fns[f.name] = fn
            pieces.append((f, hdr, nb, fn))
        # helper register closure
        changed = True
        while changed:
            changed = False
            for fn in fns.values():
                for c in fn.calls:
                    add = fns[c].regs | ({"vf0w"} if fns[c].vf0_written else set())
                    if not add <= fn.regs:
                        fn.regs |= add
                        changed = True
        out = []
        last = 0
        for f, hdr, nb, fn in pieces:
            out.append(text[last:f.start])
            out.append(self.finish_header(fn, hdr))
            out.append(self.finish_body(fn, nb, fns))
            last = f.body_close + 1
        out.append(text[last:])
        res = "".join(out)
        res = re.sub(r"\brg_vf\b", "rgv4", res)
        res = re.sub(r"\brg_vu_(u32|s32|u64)\b", r"rgm_\1", res)
        res = re.sub(r"\brg_vu_(add|sub|mul|div|sqrt|max|min)f\b", r"rgm_\1", res)
        res = re.sub(r"\brg_(f2u|u2f)\b", r"rgm_\1", res)
        res = re.sub(r"\brg_vu0_srt\s*\(", "rgv_srt(", res)
        if "\x01" in res:
            raise XErr("unresolved placeholder")
        if re.search(r"\brg_vu0\b|RG_VU0_FRAME|\brg_vu0s?_(?!srt)\w+\s*\(", blank(res)):
            raise XErr("model spelling left: " + re.search(r"\brg_vu0\b|RG_VU0_FRAME|\brg_vu0s?_\w+", blank(res)).group(0))
        return res

    def specialize(self, text: str) -> str:
        """a frame helper with an `int` parameter that names a register
        (`rg_f2vf(&rg_vu0, 11, u)`) -> one clone per constant used at the
        call sites (`rg_f2vf__r11(&rg_vu0, u)`)"""
        for _ in range(4):
            b = blank(text)
            funcs = [f for f in S.find_funcs(b) if f.kind == "func"]
            done = False
            for f in funcs:
                hm = re.search(r"\(\s*rg_vu0_state\s*\*\s*rg_vu0_p_\s*,([^)]*)\)\s*$", b[f.start:f.body_open])
                if not hm:
                    continue
                params = [x.strip() for x in hm.group(1).split(",")]
                body = b[f.body_open:f.body_close + 1]
                ridx = [k for k, pdecl in enumerate(params)
                        if re.fullmatch(r"int\s+(\w+)", pdecl) and
                        re.search(r"(rg_vu0_\w+\([^;]*\b%s\b|vf\s*\[\s*%s\s*\])" % ((pdecl.split()[-1],) * 2), body)]
                if not ridx:
                    continue
                if len(ridx) > 1:
                    raise XErr(f"{f.name}: several register parameters")
                k = ridx[0]
                pname = params[k].split()[-1]
                calls = list(re.finditer(r"\b%s\s*\(" % f.name, b[f.body_close:]))
                vals = {}
                edits = []
                for cm in calls:
                    po = f.body_close + cm.end() - 1
                    pc = match_paren(b, po)
                    args = split_args(text[po + 1:pc], b[po + 1:pc])
                    v = need(args[k + 1], f"{f.name} register argument")
                    vals[v] = 1
                    na = args[:k + 1] + args[k + 2:]
                    edits.append((f.body_close + cm.start(), pc + 1, f"{f.name}__r{v}(" + ",".join(na) + ")"))
                for st, en, rep in sorted(edits, reverse=True):
                    text = text[:st] + rep + text[en:]
                src = text[f.start:f.body_close + 1]
                clones = []
                for v in sorted(vals):
                    c = re.sub(r"\b%s\s*\(" % f.name, f"{f.name}__r{v}(", src, count=1)
                    c = re.sub(r",\s*int\s+%s\b" % pname, "", c, count=1)
                    c = re.sub(r"(?<![.\w])%s\b" % pname, str(v), c)
                    clones.append(c)
                text = text[:f.start] + "\n\n".join(clones) + text[f.body_close + 1:]
                done = True
                break
            if not done:
                return text
        return text

    # register key -> (C type, default name, init)
    @staticmethod
    def kinfo(key: str):
        if key.startswith("vf"):
            return "rg_u128", key, "0"
        if key == "acc":
            return "rg_u128", "vacc", "0"
        if key == "q":
            return "float", "vq", "0.0f"
        if key == "i":
            return "float", "vireg", "0.0f"
        if key == "clip":
            return "rgm_u32", "vclip", "0"
        if key.startswith("vi"):
            return "rgm_u32", key, "0"
        if key.startswith("g"):
            return "rg_u128", "g_" + GPRN[int(key[1:])], "0"
        if key.startswith("p"):
            return "char *", "gp_" + GPRN[int(key[1:])], "0"
        raise XErr(key)

    def regorder(self, regs):
        def k(r):
            order = ["vf", "acc", "q", "i", "clip", "vi", "g", "p"]
            for n, p in enumerate(order):
                if r.startswith(p) and (p != "vf" or r[2:].isdigit()) and (p != "vi" or r[2:].isdigit()):
                    num = re.sub(r"\D", "", r)
                    return (n, int(num) if num else 0)
            return (99, 0)
        return sorted([r for r in regs if r not in ("vf0w",)], key=k)

    def names(self, fn: Fn, body: str) -> dict:
        used_ids = set(re.findall(r"[A-Za-z_]\w*", blank(re.sub("\x01[^\x02]*\x02", " ", body))))
        nm = {}
        for r in fn.regs:
            if r == "vf0w":
                continue
            ty, dflt, _ = self.kinfo(r)
            bn = fn.bnames.get(r, [])
            if bn:
                nm[r] = bn[0]
            else:
                n = dflt
                while n in used_ids:
                    n += "_"
                nm[r] = n
        return nm

    def finish_header(self, fn: Fn, hdr: str) -> str:
        if not fn.helper:
            return hdr
        regs = self.regorder(fn.regs)
        params = []
        for r in regs:
            ty, _, _ = self.kinfo(r)
            params.append(f"{ty} *rgp_{r}" if not ty.endswith("*") else f"{ty}*rgp_{r}")
        if fn.vf0_written:
            raise XErr(f"{fn.name}: helper writes vf0")
        p = ", ".join(params)
        if p:
            return re.sub(r"rg_vu0_state\s*\*\s*rg_vu0_p_", p, hdr, count=1)
        return re.sub(r"rg_vu0_state\s*\*\s*rg_vu0_p_\s*,?\s*", "", hdr, count=1)

    def finish_body(self, fn: Fn, nb: str, fns: dict) -> str:
        regs = self.regorder(fn.regs)
        if fn.helper:
            nm = {r: f"*rgp_{r}" for r in regs}
        elif fn.ctxfn:
            nm = {r: f"rgv_ctx_{self.ctx}.{self.kinfo(r)[1]}" for r in regs}
            self.ctxregs = getattr(self, "ctxregs", set()) | set(regs)
        else:
            nm = self.names(fn, nb)
        vf0local = None
        if fn.vf0_written:
            if fn.helper:
                raise XErr("helper writes vf0")
            cand = [n for n, (k, _) in self.bound.items() if k == "vf0"]
            vf0local = cand[0] if cand else "vf0"
        decl = ""
        if not fn.helper and not fn.ctxfn:
            ds = []
            seen = set()
            for r in regs:
                ty, _, init = self.kinfo(r)
                ds.append(f"{ty}{'' if ty.endswith('*') else ' '}{nm[r]} = {init};")
                seen.add(r)
            if vf0local:
                ds.append(f"rg_u128 {vf0local} = RGV_VF0;")
            decl = " " + " ".join(ds) if ds else ""
            if any(len(v) > 1 for v in fn.bnames.values()):
                self.notes.append(f"{fn.name}: aliased bound names " +
                                  ", ".join(f"{k}={v}" for k, v in fn.bnames.items() if len(v) > 1))
        elif fn.ctxfn:
            decl = ""

        def rep(m):
            key = m.group(1)
            if key == "decls":
                return decl.strip() and decl or ""
            if key in ("vf0r", "vf0b"):
                if vf0local:
                    return vf0local
                return "RGV_VF0"
            if key == "vf0w":
                raise XErr("vf0 write placeholder")
            if key.startswith("args:"):
                _, callee, more = key.split(":")
                cr = self.regorder(fns[callee].regs)
                a = ", ".join(f"&{nm[r]}" for r in cr)
                return a + (", " if a and more == "1" else "")
            return nm[key]
        return tidy(re.sub("\x01([^\x02]*)\x02", rep, nb))


def tidy(t: str) -> str:
    """`X = (X = e);` -> `X = e;` and a statement `(X = e);` -> `X = e;`"""
    b = blank(t)
    out, i = [], 0
    pat = re.compile(r"(?:(?<=[;{}\n])[ \t]*|(?<![\w)\]])(\*?[A-Za-z_][\w.]*)\s*=\s*)\(\s*(\*?[A-Za-z_][\w.]*)\s*=(?!=)")
    for m in pat.finditer(b):
        if m.start() < i:
            continue
        if m.group(1) is not None and m.group(1) != m.group(2):
            continue
        po = b.index("(", m.start() if m.group(1) is None else m.start() + len(m.group(1)))
        try:
            pc = match_paren(b, po)
        except XErr:
            continue
        if not b[pc + 1:].lstrip(" \t").startswith(";"):
            continue
        out.append(t[i:po])
        inner = t[po + 1:pc].strip()
        if m.group(1) is not None:
            inner = inner.split("=", 1)[1].strip()
        out.append(inner)
        i = pc + 1
    out.append(t[i:])
    return "".join(out)


def translate(text: str, rel: str):
    t = Translator(text, rel)
    res = t.run()
    return res, t


# ------------------------------------------------------------------ driver
def compiled_sources():
    """(rel, path, tree) of every compiled game source touching the model"""
    import gamesrcs  # noqa: E402
    by, *_ = gamesrcs.select(PORT / "game", PORT / "overrides", PORT / "missing", log=lambda *a: None)
    res = []
    pat = re.compile(r"RG_VU0_FRAME|RG_VU0_CTX_NAME|rg_vu0_p_")
    # candidates without reading the ~20k-file tree (slow disk): the vu0frame
    # stage's table (game/VU0FRAME.tsv) + every file under overrides/ and missing/
    cand = set()
    vf = PORT / "game" / "VU0FRAME.tsv"
    if not vf.is_file():
        # (emufinal fold) game/ is plain since the vu0plain ingest stage: only overrides / missing can
        # still carry model text (a new hand port); `all` then checks those
        vf = None
    for ln in (vf.read_text(encoding="utf-8").splitlines()[1:] if vf else []):
        cand.add(ln.split("\t")[0])
    for tree in ("overrides", "missing"):
        for f in (PORT / tree).rglob("*"):
            if f.suffix in (".c", ".cpp"):
                cand.add(f.relative_to(PORT / tree).as_posix())
    candb: dict = {}
    for c in cand:
        candb.setdefault(c.rsplit("/", 1)[-1], []).append(c)
    for image, paths in by.items():
        for p in paths:
            pp = Path(p)
            rp = pp.as_posix()
            if not any(rp.endswith("/" + c) for c in candb.get(rp.rsplit("/", 1)[-1], ())):
                continue
            try:
                txt = pp.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            if pat.search(txt):
                sp = pp.as_posix()
                for tree in ("game", "overrides", "missing"):
                    root = (PORT / tree).resolve().as_posix() + "/"
                    if sp.startswith(root):
                        res.append((sp[len(root):], pp, tree))
                        break
    return sorted(res)


# ------------------------------------------------------------ ingest stage
# (emufinal fold, RG_VU0_PLAIN folded into the defaults) tools/ingest.py runs the translator as its LAST
# stage, so game/ itself carries the plain-math texts (no VU0-model spelling lands in game/).  The model
# spellings the earlier transforms produce (vu0asm / vu0bind / vu0frame) are only this stage's input.
STAGE_PAT = re.compile(r"RG_VU0_FRAME|RG_VU0_CTX_NAME|rg_vu0_p_")


class Vu0PlainStage:
    def __init__(self):
        self.errors = []
        self.stats = {}
        self.ctxregs = {}

    def apply(self, rel: str, data: bytes):
        try:
            text = data.decode("utf-8")
        except UnicodeDecodeError:
            return data, 0
        if not STAGE_PAT.search(text):
            return data, 0
        try:
            res, t = translate(text, rel)
        except XErr as e:
            self.errors.append(f"{rel}\t{e}")
            return data, 0
        if t.ctx:
            self.ctxregs.setdefault(t.ctx, set()).update(getattr(t, "ctxregs", set()))
        self.stats["translated"] = self.stats.get("translated", 0) + 1
        return res.encode("utf-8"), 1

    def report(self):
        return "vu0plain: " + (f"{len(self.errors)} refused: " + "; ".join(self.errors[:5]) if self.errors
                               else "0 refused")


def ctx_header_text(ctxregs: dict) -> str:
    """include/port/vmath_ctx.h for the protocols' shared registers (checked in; --check compares)"""
    parts = []
    for c in sorted(ctxregs):
        mem = []
        for r in Translator.regorder(None, ctxregs[c]):
            ty, nm, _ = Translator.kinfo(r)
            mem.append(f"    {ty}{'' if ty.endswith('*') else ' '}{nm};")
        parts.append(f"struct rgv_ctx_{c}_t {{\n" + "\n".join(mem) + f"\n}};\nextern struct rgv_ctx_{c}_t rgv_ctx_{c};")
    return CTX_HDR % "\n".join(parts)


def stamp(tree: str, rel: str, data: bytes) -> str:
    return (f"/* rg-vu0plain: from {tree}/{rel} sha256 {hashlib.sha256(data).hexdigest()}\n"
            f" * generated by tools/vu0/vu0plain.py (RG_VU0_PLAIN): the VU0-model code of the source as plain\n"
            f" * vector math on locals (port/vmath.h).  Do not edit: fix the source or the translator. */\n")


CTX_HDR = """/* Shared values of the two cross-file protocols that used named VU0 contexts
 * (generated by tools/vu0/vu0plain.py; RG_VU0_PLAIN).  xfbox: AabbLoadToVu_13bfc0 /
 * BoxToCenterExtentsVu0Maybe_14ff40 leave the box and matrix that AabbPlaneDistances_13bf50 /
 * BoxTransformExtentsVu0Maybe_14fed0 read; colltri: CollFrameTreeCollectTris_16bfb0 leaves the
 * matrix CollTriTransform_16c1a0 reads.  Defined in src/native/vu0/vmath_ctx.c. */
#ifndef RG_VU0PLAIN_VMATH_CTX_H
#define RG_VU0PLAIN_VMATH_CTX_H
#include "port/vmath.h"
#ifdef __cplusplus
extern "C" {
#endif
%s
#ifdef __cplusplus
}
#endif
#endif
"""


def main(argv=None):
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    a1 = sub.add_parser("one")
    a1.add_argument("src")
    a1.add_argument("out", nargs="?")
    a2 = sub.add_parser("all")
    a2.add_argument("--out", default=str(PORT / "vu0plain"))
    a2.add_argument("--only")
    a2.add_argument("--list", action="store_true")
    a = ap.parse_args(argv)
    if a.cmd == "one":
        src = Path(a.src)
        data = src.read_bytes()
        res, t = translate(data.decode("utf-8"), src.name)
        for n in t.notes:
            print("note:", n, file=sys.stderr)
        if a.out:
            Path(a.out).write_text(res, encoding="utf-8", newline="\n")
        else:
            sys.stdout.write(res)
        return 0
    srcs = compiled_sources()
    if a.only:
        srcs = [s for s in srcs if a.only in s[0]]
    if a.list:
        for rel, p, tree in srcs:
            print(tree, rel)
        print(len(srcs), "files", file=sys.stderr)
        return 0
    outd = Path(a.out)
    ok = bad = 0
    ctxregs: dict = {}
    errs = []
    written = set()
    manifest = ["tree	rel	sha256"]
    for rel, p, tree in srcs:
        data = p.read_bytes()
        try:
            res, t = translate(data.decode("utf-8"), rel)
        except XErr as e:
            bad += 1
            errs.append(f"{tree}/{rel}\t{e}")
            continue
        if t.ctx:
            ctxregs.setdefault(t.ctx, set()).update(getattr(t, "ctxregs", set()))
        o = outd / rel
        o.parent.mkdir(parents=True, exist_ok=True)
        new = stamp(tree, rel, data) + res
        if not o.is_file() or o.read_text(encoding="utf-8") != new:
            o.write_text(new, encoding="utf-8", newline="\n")
        written.add(o.resolve())
        manifest.append(f"{tree}	{rel}	{hashlib.sha256(data).hexdigest()}")
        for n in t.notes:
            print("note:", rel, n)
        ok += 1
    if ctxregs:
        parts = []
        for c in sorted(ctxregs):
            mem = []
            for r in Translator.regorder(None, ctxregs[c]):
                ty, nm, _ = Translator.kinfo(r)
                mem.append(f"    {ty}{'' if ty.endswith('*') else ' '}{nm};")
            parts.append(f"struct rgv_ctx_{c}_t {{\n" + "\n".join(mem) + f"\n}};\nextern struct rgv_ctx_{c}_t rgv_ctx_{c};")
        h = outd / "vmath_ctx.h"
        new = CTX_HDR % "\n".join(parts)
        if not h.is_file() or h.read_text(encoding="utf-8") != new:
            h.write_text(new, encoding="utf-8", newline="\n")
        cfile = outd / "vmath_ctx.c"
        newc = ("/* generated by tools/vu0/vu0plain.py: the shared values of the cross-file protocols */\n"
                '#include "vmath_ctx.h"\n' + "".join(f"struct rgv_ctx_{c}_t rgv_ctx_{c};\n" for c in sorted(ctxregs)))
        if not cfile.is_file() or cfile.read_text(encoding="utf-8") != newc:
            cfile.write_text(newc, encoding="utf-8", newline="\n")
    # stale outputs (source no longer uses the model)
    if not a.only:
        for f in outd.rglob("*"):
            if f.suffix in (".c", ".cpp") and f.resolve() not in written and f.name != "vmath_ctx.c":
                print("stale (removed):", f)
                f.unlink()
    if not a.only:
        (outd / "MANIFEST.tsv").write_text("\n".join(manifest) + "\n", encoding="utf-8", newline="\n")
    (outd / "ERRORS.tsv").write_text("".join(e + "\n" for e in errs), encoding="utf-8", newline="\n")
    print(f"vu0plain: {ok} translated, {bad} refused (vu0plain/ERRORS.tsv)")
    for e in errs:
        print("  refused:", e)
    return 0 if bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
