#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Decode the game's condition strings (the base64 op streams in .cfg tables: encounter-table
conditions `*_encount_param_EN` #201, trigger_param6, livet / ptalk conditions) into readable
expressions, for the progression census (tools/fixtures/progression.py, docs/GAME-PROGRESSION.md).

    python tools/fixtures/condexpr.py STRING [STRING ..]      # bytes + expression

Format (decomp): Base64Decode_36a700 is base64 with the bits LSB first (6-bit groups packed
from bit 0 of each byte up); ScriptExecOpStream_3dffa0 runs the bytes: op = high nibble.
  0x0T  constant of variant type T (VariantSetRaw_36ee90 sizes: 1/2 = 1 byte, 3/4 = 2, 5/6 = 4,
        7/8 = 8, 9 = 4 (f32: trigger #102 positions), 10 = 8 (f64); 1 = u8, 3 = s16, 5 = s32, 6 printed as f32)
  0x2N  query, N ignored here: next byte = length L, then L bytes = selector + args
        (ScriptEvalQueryOpMaybe_3daaf0): 70 02 0B = chapter (StateGetChapter_3cd5b0);
        76 74 <s16 code> 02 0B = progress slot of code (ProgressGetByCode_3cd260: chapter*10 +
        sub-chapter, e.g. 10 = ch1, 81 = ch8-A); 64 65/66 <s16 n> 07|0B = story flag n
        (StateFlagTest_3ccd70); 67 68/69 <s16 i> = var i (StateVarGet_3ccac0); 6A 6B/6C <s16 n>
        = flag2 n; 6D 6E/6F <s16 n> = flag256 n; D3 0D = floor (PartyGetFloorNum_3cb000, ghost
        ship floors); others print as Q[hex]
  0x8_  binary op, next byte (ScriptBinaryOpExec_3da740): 1 == 2 != 3 > 4 < 5 >= 6 <= 7 && 8 ||
        9 = (assign) 10 + 11 - 12 * 13 / 15 % 16 & 17 | 18 ^ 20 ! 21 ~
  0x3_/0x4_ commands (actions), 0x5_ scope (+1 byte), 0x6_/0x7_ call (+1 byte), 0x1_ skip:
        printed as <op..> and the decode stops (conditions in the encounter tables have none).
Only what the encounter tables and fixed-battle triggers need is decoded; unknown bytes are
shown in hex, never guessed."""
from __future__ import annotations

import re
import struct
import sys
from pathlib import Path

BINOP = {1: "==", 2: "!=", 3: ">", 4: "<", 5: ">=", 6: "<=", 7: "&&", 8: "||", 9: "=", 10: "+", 11: "-",
         12: "*", 13: "/", 14: "//", 15: "%", 16: "&", 17: "|", 18: "^"}
CONST_SIZE = {1: 1, 2: 1, 3: 2, 4: 2, 5: 4, 6: 4, 7: 8, 8: 8, 9: 4, 10: 8}


def b64_lsb(s: str) -> bytes:
    """Base64Decode_36a700."""
    L = len(s)
    if L < 3:
        return b""
    n = L * 6 // 8
    for _ in range(2):
        if s[L - 1] != "=":
            break
        L -= 1
        n -= 1
    out = bytearray(n)
    for i in range(L):
        c = s[i]
        if "A" <= c <= "Z":
            v = ord(c) - 65
        elif "a" <= c <= "z":
            v = ord(c) - 71
        elif "0" <= c <= "9":
            v = ord(c) + 4
        elif c == "+":
            v = 62
        elif c == "/":
            v = 63
        else:
            v = 0
        idx, bit = i * 6 // 8, i * 6 % 8
        if idx < n:
            out[idx] |= (v << bit) & 0xFF
        if idx < n - 1:
            out[idx + 1] |= (v >> (8 - bit)) & 0xFF
    return bytes(out)


def _s16(b, i):
    return struct.unpack_from("<h", b, i)[0] if i + 2 <= len(b) else None


def query(q: bytes) -> str:
    if not q:
        return "Q[]"
    s = q[0]
    if s == 0x70 and q[1:3] == b"\x02\x0b":
        return "chapter"
    if s == 0x76 and len(q) >= 6 and q[1] in (0x74, 0x75) and q[4:6] == b"\x02\x0b":
        code = _s16(q, 2)
        return f"progress[{code}]"
    if s == 0x98 and q[1:3] == b"":
        return "battle"   # current battle id (CharaSysGetEncounterIdMaybe_3a36d0; lane scenario4)
    if s == 0x98 and len(q) >= 4 and q[1] in (0x99, 0x9A):
        return f"fixed({_s16(q, 2)})"   # named fixed-battle id constant
    # selector families read off ScriptEvalQueryOpMaybe_3daaf0 (s3devcensus E0): sub 0x23 = the fired packet's
    # subject (packet +0x10 -> +0), sub 0x0D = a party field (D_00483960->m18) or a packet value, the other
    # subs = literals
    if s == 0x01 and len(q) >= 2:
        if q[1] == 0x02:
            return "packet.value"              # packet +0x14 (the event number for a field-begin packet)
        if q[1] in (0x03, 0x04) and len(q) >= 6:
            return str(struct.unpack_from("<i", q, 2)[0])
    if s == 0x09 and q[1:2] == b"\x0a":
        return "party[0x1A8]"
    fam = {0x0C: "planet", 0x10: "planet", 0x11: "zone", 0x14: "party[0xA]", 0x1A: "packet.funcbox"}
    lits = {0x0C: (0x0E, 0x0F), 0x10: (0x0E, 0x0F), 0x11: (0x12, 0x13), 0x14: (0x15, 0x16), 0x1A: (0x1B, 0x1C),
            0x17: (0x18, 0x19)}
    if s in lits and len(q) >= 2:
        if q[1] == 0x0D and s in fam:
            return fam[s]                      # party +0x4 planet / +0xC zone / +0xA; 0x1A: packet +0x14
        if q[1] == 0x23:
            return "packet.subject"
        if q[1] in lits[s] and len(q) >= 4:
            return str(_s16(q, 2))
    # literal-only selectors (their case only does VariantSetRaw(&v, 3 = s16, arg3 + 1)): item ids (0x5B 5C/5D),
    # progress codes (0x73 74/75), floors (0x9F A0/A1)
    if s in (0x5B, 0x73, 0x9F) and len(q) >= 4 and q[1] in {0x5B: (0x5C, 0x5D), 0x73: (0x74, 0x75),
                                                           0x9F: (0xA0, 0xA1)}[s]:
        return str(_s16(q, 2))
    if s in (0x41, 0x42, 0x43, 0x44, 0xB1) and len(q) >= 5 and q[1] in (0x45, 0x46) and q[4] == 0x0B:
        return f"chara({_s16(q, 2)})"          # party character by data id (PartyGetMemberChara_3c2420 ..)
    # 0x56 (E1, case 0x56 of ScriptEvalQueryOpMaybe_3daaf0): 23/1E = packet +0x14 (an area-trigger packet's cfg event
    # box id, ActionPacketInitAreaTriggerMaybe_3e36b0 m14, like 0x1A), 57/58 <s16> = literal; then 0B = that value,
    # 59/5A = packet +0x16
    if s == 0x56 and len(q) >= 3:
        if q[1] in (0x23, 0x1E):
            base, j = "packet.funcbox", 2
        elif q[1] in (0x57, 0x58) and len(q) >= 5:
            base, j = str(_s16(q, 2)), 4
        else:
            base, j = None, 0
        if base is not None and q[j:j + 1] == b"\x0b":
            return base
        if base is not None and q[j:j + 1] in (b"\x59", b"\x5a"):
            return "packet[0x16]"
    # 0x1D (E1, case 0x1D): a battle unit.  1E = no id, 21/22 <s16> = unit data id (ObjMgrFindFiltered_3bb190); 23 =
    # the packet's subject actor (ActorCastToUnit_3b8770) when no id; 1F/20 = count form.  Property: 0B data id
    # (v5C), 24 object id (+0xC), 25 v378(), 26 vC0() / count (ObjMgrCountFiltered_3baf10 .., 0, 1, 0), CB v228() /
    # count of low-HP units (ObjMgrCountHpLow_3bae30), 27 vBC() / count (.., 1, 0, 0).  The virtuals are unnamed.
    if s == 0x1D and len(q) >= 3:
        j, uid = 1, None
        if q[1] == 0x1E:
            j = 2
        elif q[1] in (0x21, 0x22) and len(q) >= 4:
            uid, j = _s16(q, 2), 4
        if j < len(q) - 1:
            src, prop = q[j], q[j + 1]
            who = "unit(%d)" % uid if uid is not None else "packet.subject" if src == 0x23 else "unit(any)"
            if src in (0x1F, 0x20):
                cnt = {0x26: "count_units(%s)", 0xCB: "count_units_hp_low(%s)", 0x27: "count_units_b(%s)"}
                if prop in cnt:
                    return cnt[prop] % ("any" if uid is None else uid)
            props = {0x0B: "dataid", 0x24: "objid", 0x25: "v378()", 0x26: "vC0()", 0xCB: "v228()", 0x27: "vBC()"}
            if prop in props:
                return "%s.%s" % (who, props[prop])
    # inventory counts (E1, cases 0x7F 81-85 DA DB): the selector picks the item space (7F -> 0xA, 81..84 -> 0..3,
    # DA -> 4, 85 -> 6, DB -> 7), 5C/5D <s16 item> 80 = InvCountById_3c78d0(item, space); 1E/1F/20 80 =
    # InvSumCountInCategory_3c7a80(space)
    inv = {0x7F: 0xA, 0x81: 0, 0x82: 1, 0x83: 2, 0x84: 3, 0xDA: 4, 0x85: 6, 0xDB: 7}
    if s in inv and len(q) >= 3:
        if q[1] in (0x5C, 0x5D) and len(q) >= 5 and q[4] == 0x80:
            return f"item_count({_s16(q, 2)}, space {inv[s]})"
        if q[1] in (0x1E, 0x1F, 0x20) and q[2] == 0x80:
            return f"items_in_space({inv[s]})"
    if s == 0x01 and q[1:2] == b"\x06":
        return "nil"                           # sub 0x06 has no case: the variant stays empty
    if s == 0xD3 and q[1:2] == bytes([0x0D]):
        return "floor"
    names = {0x64: "flag", 0x67: "var", 0x6A: "flag2", 0x6D: "flag256"}
    if s in names and len(q) >= 4:
        return f"{names[s]}[{_s16(q, 2)}]"
    return "Q[" + q.hex(" ") + "]"


def decode(s: str) -> str:
    """Infix expression of a condition string ('' -> 'always')."""
    if not s:
        return "always"
    return decode_bytes(b64_lsb(s))


def decode_bytes(b: bytes) -> str:
    """decode() of an already base64-decoded op stream (or a slice of one: an action argument)."""
    st, i = [], 0
    try:
        while i < len(b):
            c = b[i]
            op, lo = c >> 4, c & 0xF
            i += 1
            if op == 0:
                n = CONST_SIZE.get(lo)
                if n is None:
                    st.append(f"<const{lo}?>")
                    break
                raw = b[i:i + n]
                if lo in (6, 9):
                    st.append(f"{struct.unpack('<f', raw)[0]:g}")
                elif lo == 10:
                    st.append(f"{struct.unpack('<d', raw)[0]:g}")
                else:
                    st.append(str(int.from_bytes(raw, "little", signed=lo in (3, 5))))
                i += n
            elif op == 2:
                L = b[i]
                st.append(query(b[i + 1:i + 1 + L]))
                i += 1 + L
            elif op == 8:
                k = b[i]
                i += 1
                if k in (20, 21):
                    a = st.pop()
                    st.append(("!" if k == 20 else "~") + a)
                else:
                    r = st.pop()
                    l = st.pop()
                    st.append(f"({l} {BINOP.get(k, f'op{k}')} {r})")
            else:
                st.append(f"<op{c:02x} {b[i - 1:].hex(' ')}>")
                break
    except (IndexError, struct.error):
        st.append("<truncated>")
    e = " ; ".join(st)
    if e.startswith("(") and e.endswith(")") and len(st) == 1:
        e = e[1:-1]
    return e


# ---------------------------------------------------------------- whole streams (actions too)
# Statement grammar (ScriptExecOpStream_3dffa0, as the trigger_param6 #102 streams use it):
#   statement := expr 70 01 | 3C|4C CMD 50 01 [arg (60 02 arg)*] 50 02 70 01
#   0x1_ X L <L bytes> skip (ScriptOpSkipArgs_3da0e0; the trigger header #4 [0] is one: the key)
SRC = Path(__file__).resolve().parents[2] / "game" / "src" / "main"


def tokens(b: bytes):
    """[(pos, kind, payload)] of an op stream: kind const (type, value) / query (bytes) / binop (k) /
    cmd ((op, cmd byte)) / scope (byte) / call ((op, byte)) / skip (bytes) / bad (rest)."""
    out, i = [], 0
    while i < len(b):
        c = b[i]
        op, lo = c >> 4, c & 0xF
        p = i
        i += 1
        try:
            if op == 0:
                n = CONST_SIZE.get(lo)
                if n is None:
                    out.append((p, "bad", b[p:]))
                    break
                raw = b[i:i + n]
                if len(raw) < n:
                    raise IndexError
                v = (struct.unpack("<f", raw)[0] if lo in (6, 9) else struct.unpack("<d", raw)[0] if lo == 10
                     else int.from_bytes(raw, "little", signed=lo in (3, 5, 7)))
                out.append((p, "const", (lo, v)))
                i += n
            elif op == 2:
                L = b[i]
                out.append((p, "query", b[i + 1:i + 1 + L]))
                i += 1 + L
            elif op == 8:
                out.append((p, "binop", b[i]))
                i += 1
            elif op in (3, 4):
                out.append((p, "cmd", (op, b[i])))
                i += 1
            elif op == 5:
                out.append((p, "scope", b[i]))
                i += 1
            elif op in (6, 7):
                out.append((p, "call", (op, b[i])))
                i += 1
            elif op == 1:
                L = b[i + 1]
                n = L if 0 < L < 8 else 0
                out.append((p, "skip", b[i:i + 2 + n]))
                i += 2 + n
            else:
                out.append((p, "bad", b[p:]))
                break
        except IndexError:
            out.append((p, "bad", b[p:]))
            break
    return out


def statements(b: bytes):
    """[{kind: 'cmd' | 'assign' | 'expr' | 'bad', op, cmd, args: [expr], text, bytes}] of an action stream."""
    toks = tokens(b)
    out, cur, depth = [], [], 0
    for t in toks + [(len(b), "end", None)]:
        if t[1] == "scope":
            depth += 1 if t[2] in (1, 3) else -1
        if (t[1] == "call" and depth <= 0) or t[1] in ("end", "bad"):
            if cur or t[1] == "bad":
                start = cur[0][0] if cur else t[0]
                stop = t[0] if t[1] != "bad" else len(b)
                out.append(_statement(b[start:stop], cur + ([t] if t[1] == "bad" else []), start))
            cur = []
            if t[1] == "bad":
                break
        else:
            cur.append(t)
    return out


def _statement(raw, toks, base):
    if any(k == "bad" for _p, k, _v in toks):
        return {"kind": "bad", "bytes": raw, "text": "<bad " + raw.hex(" ") + ">"}
    if toks and toks[0][1] == "cmd":
        op, cmd = toks[0][2]
        args, depth, start = [], 0, None
        for p, k, v in toks[1:]:
            if k == "scope" and v in (1, 3):
                depth += 1
                if depth == 1:
                    start = p + 2
                continue
            if k == "scope" and v in (2, 4):
                if depth == 1 and start is not None and p > start:
                    args.append(raw[start - base:p - base])
                depth -= 1
                continue
            if k == "call" and depth == 1:
                args.append(raw[start - base:p - base])
                start = p + 2
        nm = action_names().get((op, cmd), "")
        ex = [decode_bytes(a) for a in args]
        return {"kind": "cmd", "op": op, "cmd": cmd, "name": nm, "args": ex, "bytes": raw,
                "text": "%s(%s)" % (nm or "cmd%d_%02x" % (op, cmd), ", ".join(ex))}
    e = decode_bytes(raw)
    kind = "assign" if toks and toks[-1][1] == "binop" and toks[-1][2] == 9 else "expr"
    return {"kind": kind, "bytes": raw, "text": e}


_ACTIONS = None


def action_names():
    """{(op 3|4, cmd byte): handler} from the decomp's ScriptEmitCmdHandlerMaybe_3da110 switch (the action
    commands of trigger / condition streams; op 3 = command, op 4 = query-like command)."""
    global _ACTIONS
    if _ACTIONS is None:
        _ACTIONS = {}
        f = SRC / "script" / "ScriptEmitCmdHandlerMaybe_3da110.c"
        try:
            t = f.read_text(errors="replace")
        except OSError:
            return _ACTIONS
        t = t[t.index("switch (kind)"):]
        kind, case = None, []
        for ln in t.splitlines():
            m = re.match(r"(\s*)case (\d+):", ln)
            if m:
                if len(m.group(1)) <= 4:
                    kind = int(m.group(2))
                else:
                    case.append(int(m.group(2)))
                continue
            m = re.search(r"e\.fn = \(void \*\)(\w+)", ln)
            if m:
                for c in case:
                    _ACTIONS[(kind, c)] = m.group(1)
                case = []
    return _ACTIONS


def main(argv=None):
    for s in (argv if argv is not None else sys.argv[1:]):
        print(f"{s}\n  {b64_lsb(s).hex(' ')}\n  {decode(s)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
