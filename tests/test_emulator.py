#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Boots the watch in QEMU and uses it: keys, phone messages, readings, screenshots.
Run tools/build_watch.sh first; this borrows the test tools of the WatchOS it downloaded.

  python3 tests/test_emulator.py [folder for screenshots]
"""
import pathlib
import re
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "build/watchos/tests"))
from test_boot import H, RED, W, WHITE, Watch, count  # noqa: E402

BLACK = (0, 0, 0)
LINE = re.compile(r"\[Simulated\] hr=(\d+) true=(\d+) steps=(\d+) kcal=(\d+) "
                  r"exercise=(\d+) battery=(\d+) mode=(\d+)\n")


def readings(w):
    return [tuple(map(int, m)) for m in LINE.findall(w.text())]


def wait_for(w, good, limit):
    end = time.time() + limit
    while time.time() < end:
        r = readings(w)
        if r and good(r[-1]):
            return r[-1]
        time.sleep(0.5)
    raise AssertionError(f"never happened; readings: {readings(w)}")


def main(shots):
    w = Watch(shots)
    try:
        w.wait("SIMULATED sensors")
        w.send("@TIME|1798716360|-480")           # 03:26 local
        w.wait("[clock] set by phone")
        assert wait_for(w, lambda r: r[0], 30)[0] == 68
        w.key("w", "s")
        face = w.shot("1-face")
        assert count(face, RED, (28, 250, 368, 322)) > 500, "no heart rate on the face"

        # The phone can't overwrite what the watch measures.
        w.send("@HR|199")
        w.send("@ACT|600|30|12")

        w.screen("GRID", "spc")
        w.open(0, "HEART")
        assert w.shot("2-heart") != w.shot("2-heart"), "trace is not moving"
        w.back(0)
        w.open(6, "ACTIVITY")
        assert count(w.shot("3-rings-empty"), RED, (198, 60, 325, 310)) < 50, "phone totals were shown"

        # Untouched, it dims to the time; a message wakes it.
        wait_for(w, lambda r: r[6] == 1, 40)
        assert count(w.shot("4-dimmed"), BLACK) > W * H * 0.8, "did not dim"
        w.send("MESSAGES|Dinner at 7?")
        w.wait("screen=NOTIFICATIONS")
        assert count(w.shot("5-message"), BLACK) < W * H * 0.1, "message did not wake it"

        # Walking: steps, calories, exercise and the faster heart rate all follow.
        r = wait_for(w, lambda r: r[4] >= 2, 260)
        assert abs(r[0] - 131) <= 2 and r[1] == 131, r
        assert 224 <= r[2] <= 500 and r[3] >= 5, r
        # A reading can trail by about 21 s: 4 for the middle of the 8 s window, 2 for three
        # in a row to agree, 15 held. The simulated heart speeds up by 1 a second.
        late = [x for x in readings(w) if x[0] and not -2 <= x[1] - x[0] <= 22]
        assert not late, f"wrong heart rates: {late}"
        w.screen("GRID", "spc")
        w.key(*["w"] * 6)
        w.screen("ACTIVITY", ["s"] * 6 + ["ret"])
        assert count(w.shot("6-walking"), WHITE) > 100
        w.key("q")
        assert w.proc.wait(10) == 0
        print("last reading: hr=%d true=%d steps=%d kcal=%d exercise=%d battery=%d mode=%d" % r)
    finally:
        w.close()
    print("emulator tests passed")


if __name__ == "__main__":
    if len(sys.argv) > 1:
        out = pathlib.Path(sys.argv[1]).resolve()
        out.mkdir(parents=True, exist_ok=True)
        main(out)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            main(tmp)
