#!/usr/bin/env python3
"""Smoothness of the watch over USB: the same swipes every time, "@F" lines out (frames/s, refresh and render in ms).
Usage: tools/bench.py [port] (needs pyserial; opening the port restarts the watch)"""
import glob, re, sys, time
import serial

port = sys.argv[1] if len(sys.argv) > 1 else glob.glob("/dev/cu.usbmodem*")[0]
s = serial.Serial()
s.port, s.baudrate, s.timeout, s.dtr, s.rts = port, 115200, 0.01, False, False
s.open()
log = b""

def pump(sec):
    global log
    end = time.time() + sec
    while time.time() < end:
        log += s.read(4096)

def cmd(c, wait=0.0):
    s.write(c.encode() + b"\n")
    pump(wait)

def swipe(x0, y0, x1, y1, sec=0.25, rest=0.55):
    n = int(sec / 0.016)
    for i in range(n + 1):
        cmd(f"touch {x0 + (x1 - x0) * i // n} {y0 + (y1 - y0) * i // n}", 0.016)
    cmd("touch", rest)

def perf(name):
    n = len(log)
    cmd("perf", 0.5)
    m = re.search(rb"@F ([^\n]*)\n", log[n:])
    print(f"{name:22s}", m[1].decode().strip() if m else "no answer", flush=True)

def measure(name, act):
    cmd("perf", 0.2)
    act()
    perf(name)

pump(8)
cfg = re.findall(rb'@S .*?"face":(\d+).*?"theme":(\d)', log)
face, theme = (int(v) for v in cfg[-1])
for t in (2, 4):
    cmd(f"theme {t}", 1.5)
    for f, name in enumerate(("ultra", "matrix", "analog", "minimal", "sport", "california", "rings", "typograph", "modular", "solar")):
        cmd(f"face {f}", 1.2)
        measure(f"t{t} face {name}", lambda: pump(4))
    cmd("face 0", 1)
    measure(f"t{t} swipe faces", lambda: [swipe(380, 233, 80, 233) for _ in range(3)])
    cmd("home", 1)
    cmd("btn 0", 1.2)
    measure(f"t{t} scroll menu", lambda: [swipe(233, 360, 233, 100) for _ in range(4)] + [swipe(233, 100, 233, 360) for _ in range(4)])
    for a in ("calc", "timer", "g2048", "settings", "weather"):
        measure(f"t{t} open {a}", lambda: cmd(f"open {a}", 1.2))
    cmd("home", 1)
cmd(f"theme {theme}", 1.5), cmd(f"face {face}", 1)
at = max(log.find(b"Guru"), log.find(b"assert failed"), log.find(b"task_wdt"))
if at >= 0:
    print("CRASHED\n" + log[max(0, at - 300):at + 1500].decode("utf-8", "replace"))
s.close()
