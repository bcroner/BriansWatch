#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Boots build/brianswatch.elf in QEMU and uses it: keys, a phone message, screenshots.

  python3 tests/test_emulator.py [folder for screenshots]
"""
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
W, H = 396, 484


class Watch:
    def __init__(self, shots):
        self.shots = shots
        self.dir = tempfile.mkdtemp()
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind(("127.0.0.1", 0))
        self.udp = s.getsockname()[1]
        s.close()
        self.log = open(f"{self.dir}/serial.log", "wb+")
        self.p = subprocess.Popen(
            ["qemu-system-aarch64", "-M", "virt", "-cpu", "cortex-a53", "-m", "128M",
             "-global", "virtio-mmio.force-legacy=false", "-device", "ramfb", "-display", "none",
             "-netdev", f"user,id=n,hostfwd=udp:127.0.0.1:{self.udp}-:5555",
             "-device", "virtio-net-device,netdev=n", "-serial", "stdio",
             "-monitor", f"unix:{self.dir}/mon,server,nowait",
             "-kernel", str(ROOT / "build/brianswatch.elf")],
            stdin=subprocess.PIPE, stdout=self.log, stderr=subprocess.STDOUT)

    def serial(self):
        return pathlib.Path(self.log.name).read_bytes().decode("latin1")

    def wait(self, text, limit=60):
        end = time.time() + limit
        while text not in self.serial():
            if time.time() > end or self.p.poll() is not None:
                raise SystemExit(f"FAIL: never saw {text!r}\n{self.serial()}")
            time.sleep(0.2)

    def key(self, k):
        self.p.stdin.write(k.encode())
        self.p.stdin.flush()
        time.sleep(0.6)

    def shot(self, name):
        path = f"{self.shots}/{name}.ppm"
        with socket.socket(socket.AF_UNIX) as m:
            m.connect(f"{self.dir}/mon")
            m.sendall(f"screendump {path}\n".encode())
            time.sleep(0.6)
        data = pathlib.Path(path).read_bytes()
        assert data.startswith(b"P6\n%d %d\n255\n" % (W, H)), data[:20]
        return data[-W * H * 3:]


def pixels(img, rgb):
    return sum(img[i:i + 3] == bytes(rgb) for i in range(0, len(img), 3))


def main():
    shots = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else tempfile.mkdtemp()
    os.makedirs(shots, exist_ok=True)
    w = Watch(shots)
    ok = True

    def check(what, good):
        nonlocal ok
        ok &= bool(good)
        print("ok  " if good else "FAIL", what)

    try:
        w.wait("device layer running")
        w.wait("DHCP bound")
        time.sleep(14)
        w.key("w")
        w.key("s")
        face = w.shot("1-face")
        check("watch face is drawn", pixels(face, (255, 255, 255)) > 3000)
        w.key(" ")
        w.key("\r")
        a = w.shot("2-heart")
        time.sleep(1)
        check("heart trace moves", w.shot("2-heart") != a)
        w.key(" ")
        w.key("s")
        w.key("\r")
        w.shot("3-activity")
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.sendto(b"DINNER AT 7 J/Q/Z", ("127.0.0.1", w.udp))
        w.wait("Received: DINNER AT 7", 10)
        time.sleep(0.5)
        w.shot("4-message")
        check("message from the phone arrives", True)
        time.sleep(17)
        dim = w.shot("5-dimmed")
        check("screen dims by itself", pixels(dim, (0, 0, 0)) > W * H * 0.8)
        w.key("w")
        check("a key wakes it", pixels(w.shot("6-awake"), (0, 0, 0)) < W * H * 0.5)
        w.key("q")
        w.wait("Shutting down", 5)
    finally:
        w.p.kill()
    print("screenshots in", shots)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
