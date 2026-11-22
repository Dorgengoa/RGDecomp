#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Online 2-Player Battle tests: two rg-game processes, host and joiner, on 127.0.0.1 (lane insnet2
2026-11-16; docs/INSECTRON-VERSUS.md section 8 "Tests").

    python tools/net/netpair.py match [--exe EXE] [--exe-join EXE2] [--saves DIR] [--out D] [--port P]
    python tools/net/netpair.py lost  [same]       (the joiner is killed in the battle)
    python tools/net/netpair.py proto [--exe EXE]  (a bad peer: garbage, wrong version, oversized frame)

Each process plays its own side through the game's own menus with scripted input on its own pad
(`--net-input`: tests/fixtures/net_host.txt / net_join.txt, keyed from session events such as
`@teamsel` or `@myturn:2`, rg_insnet.c "test hooks").  Each brings its own save (the --saves
copy, card 1 FILE 00) and loads it as Player 1's data.  The test-only switches make the match
repeatable: RG_INSNET_SEED (the team selection's own auto-select / auto-layout rolls),
RG_INSNET_FIRST (the host's coin), RG_INSNET_FORCE (the ACTING side's outcome rolls; the other
side must replay them from the wire).

match: title -> Insectron -> Online Battle (host / join from --net-host / --net-join) -> each loads
their data -> "Start the battle?" Yes on both -> the host picks "Defeat the king", both set up
their teams at once (the faster one waits), the coin -> turns with moves, attacks (one a miss),
a special move and a status roll -> the rematch prompt: the host says Yes, the joiner No -> both
back in the Insectron menu.  PASS = both logs show the session's steps (team exchange, the coin,
>= MIN commands replayed with "state equal" on each side, attack + special kinds, a missed hit
roll), no desync, both exit 0, both saves trees unchanged (no card writes).  Screenshots of the
waiting screens: <out>/shots/*.png (RG_INSNET_SHOTS).
lost: like match, the joiner is killed (its PID) during the battle; PASS = the host says the
connection was lost, leaves the battle for the Insectron menu, shows the notice, exits 0, saves
unchanged.
proto: a fake peer (this script) answers a hosting rg-game with garbage / a protocol-1 HELLO /
an oversized frame; PASS = the host refuses each cleanly (its message in the log), no crash.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import random
import re
import shutil
import socket
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PORT_ROOT = HERE.parents[1]
sys.path.insert(0, str(PORT_ROOT / "tools" / "fixtures"))
try:
    import fxlib  # noqa: E402
except Exception:  # pragma: no cover
    fxlib = None

FIX = PORT_ROOT / "tests" / "fixtures"
DEF_SAVES = PORT_ROOT / "out" / "insnet" / "saves_base"
FIELDS = 120000         # a whole match at headless speed, with room (--net-exit-at-end stops earlier)
MIN_CMDS = 4            # commands replayed per side, at least

# the deterministic switches of the match test (rg_insnet.c "test hooks"): each side's OWN outcome rolls
# (the other side must take them from the wire).  The host's first hit roll misses (99 >= ~85).
FORCE = {"host": "hit=99,0,0,0;crit=99;resist=99;*=50", "join": "hit=0,0,0;crit=99;resist=99;*=50"}


def tree_hash(d: Path) -> str:
    """the save folders (card1/, card2/): what the game writes when it saves.  The port's own card
    index beside them (cardN.card entry order, cardN.txt) is rewritten whenever a card is read."""
    h = hashlib.sha256()
    for p in sorted(d.rglob("*")):
        if p.is_file() and p.relative_to(d).parts[0] in ("card1", "card2"):
            h.update(str(p.relative_to(d)).replace("\\", "/").encode())
            h.update(p.read_bytes())
    return h.hexdigest()[:16]


def data_dir() -> str | None:
    if os.environ.get("RG_DATA"):
        return os.environ["RG_DATA"]
    d = PORT_ROOT / "data"
    return str(d) if d.is_dir() else None


def default_exe() -> Path:
    for c in (PORT_ROOT / "build" / "insnet2-i686" / "rg-game.exe", PORT_ROOT / "build" / "play-i686" / "rg-game.exe"):
        if c.exists():
            return c
    return PORT_ROOT / "build" / "play-i686" / "rg-game.exe"


def free_port(base: int) -> int:
    for p in range(base, base + 200):
        s = socket.socket()
        try:
            s.bind(("127.0.0.1", p))
            return p
        except OSError:
            continue
        finally:
            s.close()
    return base


def start(exe: Path, role: str, port: int, saves: Path, out: Path, script: Path, shots: str, extra_env=None,
          fields: int = FIELDS):
    log = out / f"{role}.log"
    args = [str(exe), "--headless", "--fields", str(fields), "--saves", str(saves), "--net-local",
            "--net-input", str(script), "--net-log", str(log), "--net-exit-at-end"]
    args += ["--net-host", str(port)] if role == "host" else ["--net-join", f"127.0.0.1:{port}"]
    env = dict(os.environ)
    if data_dir():
        env["RG_DATA"] = data_dir()
    env.update({"RG_NET_LOCAL": "1", "RG_INSNET_SEED": "7", "RG_INSNET_FIRST": "0", "RG_INSNET_FORCE": FORCE[role],
                "RG_INSNET_SHOTS": shots})
    env.update(extra_env or {})
    so = open(out / f"{role}.stdout.txt", "w")
    se = open(out / f"{role}.stderr.txt", "w")
    p = subprocess.Popen(args, env=env, stdout=so, stderr=se, cwd=str(out))
    return p, log


def read(p: Path) -> str:
    try:
        return p.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


def prep(a, out: Path):
    if out.exists():
        shutil.rmtree(out)
    (out / "shots").mkdir(parents=True)
    hs, js = out / "saves_host", out / "saves_join"
    shutil.copytree(a.saves, hs)
    shutil.copytree(a.saves, js)
    return hs, js


def shots_for(out: Path, role: str) -> str:
    s = out / "shots"
    if role == "host":
        return ";".join([f"teamsel:1+2150={s}/host_waiting_for_team.png",
                         f"coin:1+60={s}/host_coin.png",
                         f"theirturn:1+120={s}/host_player2s_turn.png",
                         f"theirturn:2+700={s}/host_player2s_attack.png",
                         f"rematch:1+200={s}/host_rematch.png",
                         f"lost:1+60={s}/host_connection_lost.png",
                         f"menu:1+300={s}/host_menu.png",
                         f"menu:1+900={s}/host_menu_notice.png"])
    return ";".join([f"battle:1+200={s}/join_victory_wait.png",
                     f"coin:1+60={s}/join_coin.png",
                     f"theirturn:1+120={s}/join_player1s_turn.png",
                     f"rematch:1+100={s}/join_rematch.png",
                     f"menu:1+300={s}/join_menu.png"])


def wait_all(procs, limit_s):
    t0 = time.time()
    while time.time() - t0 < limit_s and any(p.poll() is None for p in procs):
        time.sleep(1)
    for p in procs:
        if p.poll() is None:
            p.kill()   # (our own child, by its handle)
            p.wait()
    return [p.returncode for p in procs]


def cmd_match(a) -> int:
    out = Path(a.out)
    hs, js = prep(a, out)
    h0, j0 = tree_hash(hs), tree_hash(js)
    port = free_port(a.port)
    t0 = time.time()
    ph, hl = start(Path(a.exe), "host", port, hs, out, FIX / "net_host.txt", shots_for(out, "host"))
    time.sleep(1)
    pj, jl = start(Path(a.exe_join or a.exe), "join", port, js, out, FIX / "net_join.txt", shots_for(out, "join"))
    rc = wait_all([ph, pj], a.timeout)
    H, J = read(hl), read(jl)
    res = []

    def need(cond, what):
        res.append(("ok  " if cond else "FAIL") + " " + what)
        return cond

    ok = True
    for name, L, r in (("host", H, rc[0]), ("join", J, rc[1])):
        ok &= need(r == 0, f"{name} exit 0 (got {r})")
        ok &= need("DESYNC" not in L, f"{name}: no desync")
        ok &= need("sent my team" in L and "their team arrives" in L, f"{name}: teams exchanged")
        ok &= need("coin toss: Player 1 first" in L, f"{name}: the coin (Player 1 first)")
        n = len(re.findall(r"replayed cmd \d+.*state equal", L))
        ok &= need(n >= MIN_CMDS, f"{name}: {n} commands replayed, state equal (>= {MIN_CMDS})")
        ok &= need("back in the Insectron menu" in L, f"{name}: back in the Insectron menu")
    sent = re.findall(r"send cmd \d+ kind (\d)", H + J)
    ok &= need("2" in sent and "3" in sent and "4" in sent and "5" in sent and "6" in sent,
               "attack, special move, wait, end turn and give up were played")
    ok &= need(re.search(r"move \d,\d", H) is not None and re.search(r"move \d,\d", J) is not None,
               "moves travelled inside the next command (both sides)")
    ok &= need("roll 0: site 1 value 99" in H, "a missed hit roll (the host's first attack)")
    ok &= need(re.search(r"roll \d: site 3", H + J) is not None, "a resist / status roll (the special move)")
    ok &= need("victory condition: defeat the king" in J, "the joiner got the host's victory condition")
    ok &= need("my rematch answer: yes" in H and "my rematch answer: no" in J and "rematch: no" in H,
               "rematch: host yes, joiner no -> no rematch")
    ok &= need(tree_hash(hs) == h0 and tree_hash(js) == j0, "no memory card written (both saves unchanged)")
    for line in res:
        print("netpair:", line)
    print(f"netpair match: {'PASS' if ok else 'FAIL'} ({time.time() - t0:.0f} s, logs in {out})")
    return 0 if ok else 1


def cmd_lost(a) -> int:
    out = Path(a.out)
    hs, js = prep(a, out)
    h0 = tree_hash(hs)
    port = free_port(a.port)
    ph, hl = start(Path(a.exe), "host", port, hs, out, FIX / "net_host.txt", shots_for(out, "host"))
    time.sleep(1)
    pj, jl = start(Path(a.exe_join or a.exe), "join", port, js, out, FIX / "net_join.txt", "")
    t0 = time.time()
    killed = False
    while time.time() - t0 < a.timeout and ph.poll() is None:
        if not killed and "replayed cmd" in read(jl):
            pj.kill()   # the joiner's process (our child, by its handle: never by name)
            pj.wait()
            killed = True
            print("netpair lost: joiner killed in the battle")
        time.sleep(0.5)
    rc = wait_all([ph, pj], 5)
    H = read(hl)
    res = []

    def need(cond, what):
        res.append(("ok  " if cond else "FAIL") + " " + what)
        return cond

    ok = need(killed, "the joiner was killed in the battle")
    ok &= need("session ended: The connection to your rival was lost." in H, "host: the connection was lost")
    ok &= need("leaving the battle" in H and "back in the Insectron menu" in H, "host: back in the Insectron menu")
    ok &= need(rc[0] == 0, f"host exit 0 (got {rc[0]})")
    ok &= need(tree_hash(hs) == h0, "host saves unchanged")
    for line in res:
        print("netpair:", line)
    print(f"netpair lost: {'PASS' if ok else 'FAIL'} (logs in {out})")
    return 0 if ok else 1


def hello(protocol=2, rules=0, data=0, role=1) -> bytes:
    body = b"RGINSNET" + struct.pack("<IIQQ", protocol, role, rules, data) + b"fake".ljust(16, b"\0")
    return struct.pack("<HHI", 1, 0, len(body)) + body


def cmd_proto(a) -> int:
    out = Path(a.out)
    hs, _ = prep(a, out)
    cases = [("garbage hello", struct.pack("<HHI", 1, 0, 48) + os.urandom(48), "That isn't a Rogue Galaxy game."),
             ("protocol 1", hello(protocol=1), "Your rival's game is another version."),
             ("oversized", struct.pack("<HHI", 5, 0, 0x7FFFFFFF) + b"x" * 32, "Something went wrong.")]
    ok = True
    for i, (name, payload, want) in enumerate(cases):
        port = free_port(a.port + 10 * i)
        d = out / f"case{i}"
        d.mkdir()
        p, log = start(Path(a.exe), "host", port, hs, d, FIX / "net_host.txt", "", fields=6000)
        sent = False
        t0 = time.time()
        while time.time() - t0 < 600 and p.poll() is None and not sent:
            try:
                s = socket.create_connection(("127.0.0.1", port), timeout=1)
            except OSError:
                time.sleep(0.5)
                continue
            s.sendall(payload)
            time.sleep(3)
            s.close()
            sent = True
        rc = wait_all([p], 300)[0]
        err = read(d / "host.stderr.txt")
        good = sent and want in err and rc == 0
        print(f"netpair proto: {'ok  ' if good else 'FAIL'} {name}: refused ({want!r} {'seen' if want in err else 'missing'}), exit {rc}")
        ok &= good
    print(f"netpair proto: {'PASS' if ok else 'FAIL'}")
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["match", "lost", "proto"])
    ap.add_argument("--exe", default=str(default_exe()))
    ap.add_argument("--exe-join")
    ap.add_argument("--saves", default=str(DEF_SAVES))
    ap.add_argument("--out")
    # (a random base: another lane's test on a fixed port would take our joiner's call)
    ap.add_argument("--port", type=int, default=random.randint(41000, 59000))
    ap.add_argument("--timeout", type=int, default=3000)
    a = ap.parse_args()
    if not Path(a.exe).exists():
        print(f"netpair: no exe {a.exe} (rg-game is EXCLUDE_FROM_ALL: build it first)")
        return 77
    if not data_dir():
        print("netpair: no game data (RG_DATA)")
        return 77
    if not Path(a.saves).is_dir():
        print(f"netpair: no saves {a.saves}")
        return 77
    a.out = a.out or str(PORT_ROOT / "out" / "insnet2" / f"net_{a.cmd}")
    return {"match": cmd_match, "lost": cmd_lost, "proto": cmd_proto}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
