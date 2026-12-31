#!/usr/bin/env python3
"""Drive the watch over USB and save its real screen as PNG files.
Usage: tools/shot.py <out-dir> <step> ... (needs pyserial; opening the port restarts the watch)
Steps: "<command>" any debug command, "+<sec>" wait, "=<name>" save the screen, "drag x0,y0 x1,y1", "tap x,y"."""
import base64, glob, os, re, struct, sys, time, zlib
import serial


class Watch:
    def __init__(self, port=None, boot=6):
        s = self.s = serial.Serial()
        s.port, s.baudrate, s.timeout, s.dtr, s.rts = port or glob.glob("/dev/cu.usbmodem*")[0], 115200, 0.01, False, False
        s.open()
        self.log = b""
        self.pump(boot)

    def pump(self, sec, until=None):
        n, end = len(self.log), time.time() + sec
        while time.time() < end:
            self.log += self.s.read(65536)
            if until and until in self.log[n:]:
                return True
        return False

    def cmd(self, c, wait=0.3):
        self.s.write(c.encode() + b"\n")
        self.pump(wait)

    def tap(self, x, y, rest=0.4):
        self.cmd(f"touch {x} {y}", 0.08)
        self.cmd("touch", rest)

    def drag(self, x0, y0, x1, y1, sec=0.25, rest=0.8):
        n = max(1, int(sec / 0.016))
        for i in range(n + 1):
            self.cmd(f"touch {x0 + (x1 - x0) * i // n} {y0 + (y1 - y0) * i // n}", 0.016)
        self.cmd("touch", rest)

    def shot(self, path):
        n = len(self.log)
        self.s.write(b"shot\n")
        self.pump(15, b"@I end")
        rows = {int(y): base64.b64decode(d) for y, d in re.findall(rb"@I (\d+) ([A-Za-z0-9+/=]+)\r?\n", self.log[n:])}
        self.log = self.log[:n]
        if len(rows) < 466:
            raise RuntimeError(f"only {len(rows)} rows came")
        raw = b""
        for y in range(466):
            px = struct.unpack(">466H", rows[y])
            raw += b"\0" + bytes(v for p in px for v in ((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31))

        def chunk(kind, d):
            return struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d))

        with open(path, "wb") as f:
            f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 466, 466, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    w = Watch()
    for a in sys.argv[2:]:
        if a[0] == "+": w.pump(float(a[1:]))
        elif a[0] == "=": w.shot(f"{out}/{a[1:]}.png")
        elif a.startswith("tap "): w.tap(*map(int, a[4:].split(",")))
        elif a.startswith("drag "): w.drag(*[int(v) for p in a[5:].split() for v in p.split(",")])
        else: w.cmd(a)
    w.s.close()
