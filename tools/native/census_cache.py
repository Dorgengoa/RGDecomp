#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Per-file result cache for the static census scanners (addr_census.py, readback_census.py;
docs/NATIVE-RENDER.md "API cut 3D 5", lane cut3d5).

The scanners read every file of the compiled game set (tens of thousands of small files): on a
busy disk that is minutes, and the ctest entries ran into their TIMEOUT.  With a cache a file is
read again only when its (mtime_ns, size) changed; a warm run only enumerates directories.

    c = FileCache(cache_dir / "name.json", version_files=[__file__, ...])
    res = c.get(path, "tag", lambda: expensive(path))     # JSON-serialisable result
    c.save()                                               # atomic (temp file + os.replace)

- the cache is dropped as a whole when one of `version_files` (the scanner sources) changes;
- directory trees named with `index(root)` are enumerated once with os.scandir (on Windows the
  entry carries size and mtime: no per-file open or stat); other paths are stat()ed;
- cache_file None = no cache (every get() computes), the behaviour before the cache;
- entries of files no longer asked for are dropped at save().
A stale answer needs a file changed with the same size AND the same mtime_ns: `--no-cache` in the
scanners is the control.
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path


class FileCache:
    def __init__(self, cache_file, version_files=()):
        self.file = Path(cache_file) if cache_file else None
        h = hashlib.sha256()
        for f in version_files:
            h.update(Path(f).read_bytes())
        self.version = h.hexdigest()
        self.old = {}
        self.new = {}
        self.stats = {}
        self.hits = self.misses = 0
        if self.file and self.file.is_file():
            try:
                d = json.loads(self.file.read_text(encoding="utf-8"))
                if d.get("version") == self.version:
                    self.old = d.get("files", {})
            except (OSError, ValueError):
                self.old = {}

    def index(self, root):
        """enumerate a tree once: every later sig() / exists() under it costs nothing; returns the file paths"""
        stack = [str(root)]
        found = []
        while stack:
            d = stack.pop()
            try:
                with os.scandir(d) as it:
                    for e in it:
                        if e.is_dir(follow_symlinks=False):
                            stack.append(e.path)
                        else:
                            st = e.stat(follow_symlinks=False)
                            self.stats[os.path.normcase(os.path.abspath(e.path))] = (st.st_mtime_ns, st.st_size)
                            found.append(e.path)
            except OSError:
                pass
        self.stats[os.path.normcase(os.path.abspath(str(root))) + os.sep] = True
        return found

    def _key(self, path):
        return os.path.normcase(os.path.abspath(str(path)))

    def _indexed(self, k):
        d = os.path.dirname(k)
        while True:
            if (d + os.sep) in self.stats:
                return True
            n = os.path.dirname(d)
            if n == d:
                return False
            d = n

    def sig(self, path):
        k = self._key(path)
        s = self.stats.get(k)
        if s is None:
            if self._indexed(k):
                return None
            try:
                st = os.stat(k)
                s = (st.st_mtime_ns, st.st_size)
            except OSError:
                s = None
            self.stats[k] = s if s else False
        return s if s else None

    def exists(self, path):
        return self.sig(path) is not None

    def get(self, path, tag, compute):
        k = self._key(path)
        s = self.sig(path)
        e = self.old.get(k)
        if e is None or s is None or e.get("sig") != list(s):
            e = {"sig": list(s) if s else None, "r": {}}
        self.new[k] = e
        if s is not None and tag in e["r"]:
            self.hits += 1
            return e["r"][tag]
        self.misses += 1
        r = compute()
        if s is not None:
            e["r"][tag] = r
            self.old[k] = e
        return r

    def save(self):
        if not self.file:
            return
        try:
            self.file.parent.mkdir(parents=True, exist_ok=True)
            tmp = self.file.with_suffix(".%d.tmp" % os.getpid())
            tmp.write_text(json.dumps({"version": self.version, "files": self.new}, separators=(",", ":")),
                           encoding="utf-8")
            os.replace(tmp, self.file)
        except OSError:
            pass

    def summary(self):
        return f"census cache: {self.hits} cached, {self.misses} scanned" + ("" if self.file else " (no cache)")
