#!/usr/bin/env python3
"""Smoke suite of the headless simulator: every watchface, theme and app renders inside the round screen,
the games react to a finger, the screen sleeps when idle and later in an app, the pedometer counts,
and the chimes are quiet. Usage: python3 sim/check.py [path/to/fobsim]"""
import hashlib, os, re, subprocess, sys, tempfile, wave
from PIL import Image

sim = sys.argv[1] if len(sys.argv) > 1 else "build/fobsim"
tmp = tempfile.mkdtemp()
BG = (42, 42, 48)
R = 233.0  # the glass

def run(events="", secs=1.2, name="x", fps=20, rec=False):
    path = os.path.join(tmp, name + ".png")
    args = [sim, "--out", path, "--secs", str(secs), "--fps", str(fps), "--events", events]
    wavp = os.path.join(tmp, name + ".wav")
    if rec:
        args += ["--wav", wavp]
    out = subprocess.run(args, check=True, capture_output=True, text=True).stdout
    status = dict(re.findall(r"(\w+)=(\S*)", out.splitlines()[-2]))
    status["lint"] = out.splitlines()[-3][len("lint: "):] # letters the font lacks, Cyrillic, labels and buttons on top of each other
    state = out.splitlines()[-1][len("state: "):]
    img = Image.open(path).convert("RGB")
    return img, status, state, wavp

def ink(img):
    """pixels that are not the dark bezel around the glass, with their distance from the center"""
    px = img.load()
    pts = [(x, y, ((x + 0.5 - 233) ** 2 + (y + 0.5 - 233) ** 2) ** 0.5)
           for y in range(0, 466, 2) for x in range(0, 466, 2)
           if max(abs(px[x, y][i] - BG[i]) for i in range(3)) > 12]
    return pts

def spill(img):
    """drawn pixels past the glass rim: the rim's own antialias blends the background into the bezel, a real
    label or button there stays much brighter than that blend would be"""
    px = img.load()
    n = 0
    for y in range(466):
        for x in range(466):
            r = ((x + 0.5 - 233) ** 2 + (y + 0.5 - 233) ** 2) ** 0.5
            if r <= 233.0:
                continue
            cover = max(0.0, min(1.0, 233.5 - r))
            base = (BG[0] + BG[1] + BG[2]) / 3 * (1 - cover)
            c = px[x, y]
            if (c[0] + c[1] + c[2]) / 3 > base + 25:
                n += 1
    return n

def digest(img):
    return hashlib.sha1(img.tobytes()).hexdigest()

def between(state, key):
    m = re.search(r"\b" + key + r"=(-?\d+)", state)
    return int(m.group(1)) if m else None

def peak(wavp):
    with wave.open(wavp, "rb") as w:
        raw = w.readframes(w.getnframes())
    if not raw:
        return 0
    return max(abs(int.from_bytes(raw[i:i + 2], "little", signed=True)) for i in range(0, len(raw), 2))

ok = True
def check(name, cond, info=""):
    global ok
    ok &= bool(cond)
    print(("ok    " if cond else "FAIL  ") + name + ("" if cond else f"   {info}"))
    return cond

# ---------- the lists ----------
lst = subprocess.run([sim, "--list"], check=True, capture_output=True, text=True).stdout
FACES = ["ultra", "matrix", "analog", "minimal", "sport", "california", "rings", "typograph", "modular", "solar"]
check("ten watchfaces", lst.splitlines()[0].split()[1:] == FACES, lst)
THEMES = (0, 2, 3, 4, 5, 7) # 1 and 6 were themes once
check("six themes", len(lst.splitlines()[1].split()[1:]) == len(THEMES), lst)
check("chimes are listed", len(lst.splitlines()[2:]) >= 8, lst)

# ---------- pure logic ----------
r = subprocess.run([os.path.join(os.path.dirname(sim), "logic_test")], capture_output=True, text=True)
check("logic: pedometer and generator", r.returncode == 0, r.stderr.strip())

# ---------- watchfaces ----------
faces, face_imgs = [], {}
for f in range(len(FACES)):
    img, st, _, _ = run(f"0:f{f}", 1.2, f"face{f}")
    p = ink(img)
    face_imgs[f] = digest(img)
    faces.append(st)
    check(f"watchface {f} draws", len(p) > 300, len(p))
    check(f"watchface {f} inside the glass", spill(img) <= 40, spill(img))
    check(f"watchface {f} is the chosen one", st["face"] == str(f), st["face"])
check("the faces differ", len(set(face_imgs.values())) == len(FACES), face_imgs)

# ---------- themes ----------
theme_imgs = {}
for t in THEMES:
    img, st, _, _ = run(f"0:P 0.4:H{t}", 1.6, f"theme{t}")
    p = ink(img)
    theme_imgs[t] = digest(img)
    check(f"theme {t} menu draws", st["theme"] == str(t) and st["screen"] == "menu" and len(p) > 300, st)
    check(f"theme {t} inside the glass", spill(img) <= 6, spill(img))
check("the six themes differ", len(set(theme_imgs.values())) == len(THEMES), theme_imgs)
for old, new in ((1, 4), (6, 0)): # saved in a watch by an older firmware
    _, st, _, _ = run(f"0:H{old}", 0.5, "theme_old")
    check(f"theme {old} of older versions is now {new}", st["theme"] == str(new), st)

# ---------- every app opens, draws and stays inside the glass ----------
APPS = ["settings", "calc", "torch", "timer", "stopwatch", "alarm", "pass", "noise",
        "display", "weather", "remote", "camera", "music", "find", "qr", "games",
        "notify", "bt",
        "g2048", "mines", "block", "snake", "simon", "flappy", "pong", "xo", "c4", "duel", "decide", "eight"]
for a in APPS:
    img, st, state, _ = run(f"0:o{a}", 1.4, "app_" + a)
    p = ink(img)
    check(f"app {a} opens", st["screen"] == a or (a == "games" and st["screen"] == "menu"), st["screen"])
    check(f"app {a} draws", len(p) > 200, len(p))
    check(f"app {a} inside the glass", spill(img) <= 6 or a == "torch", spill(img))

# the list of games must name each game's own state
img, st, state, _ = run("0:ogames", 1.4, "games_menu")
check("the games list opens", st["screen"] == "menu", st)

# ---------- the games ----------
def word(state, key):
    m = re.search(r"\b" + key + r"=(\S+)", state)
    return m.group(1) if m else None
def tap(t, x, y, hold=0.05):
    return f" {t:.2f}:d{x},{y} {t + hold:.2f}:u"
def swipe(t, dx, dy, x=233, y=233):
    return f" {t:.2f}:d{x},{y} {t + 0.05:.2f}:m{x + dx // 3},{y + dy // 3} {t + 0.1:.2f}:m{x + dx},{y + dy} {t + 0.15:.2f}:u"
# the remote: the finger as on a touchpad, then the hand in the air
def slide(t, x, y, dx, dy, sec=0.3):
    n = max(2, int(sec / 0.05))
    return f" {t:.2f}:d{x},{y}" + "".join(f" {t + sec * k / n:.2f}:m{x + dx * k // n},{y + dy * k // n}" for k in range(1, n + 1)) + f" {t + sec + 0.05:.2f}:u"
R = "0:X2 0:oremote"
AIR = R + tap(0.3, 233, 370)
def rem(ev, secs=2): return run(ev, secs, "remote_x")[1]
quick, slow = rem(R + slide(0.5, 150, 233, 150, 0, 0.2)), rem(R + slide(0.5, 150, 233, 150, 0, 1.2))
check("pad: the pointer follows the finger, a quick one goes further", int(quick["mx"]) > int(slow["mx"]) * 1.3 and int(slow["mx"]) > 60 and quick["clicks"] == "0", (quick, slow))
st = rem(R + slide(0.5, 233, 200, 0, 140))
check("pad: a slide down moves the pointer and does not leave", st["screen"] == "remote" and int(st["my"]) > 60, st)
st = rem(R + slide(0.5, 233, 20, 0, 160))
check("remote: a swipe down from the top leaves", st["screen"] == "menu", st)
st = rem(R + tap(0.5, 233, 233))
check("pad: a tap clicks once", (st["clicks"], st["rights"], st["mx"]) == ("1", "0", "0"), st)
st = rem(R + tap(0.5, 233, 233) + tap(0.7, 233, 233))
check("pad: two taps click twice", st["clicks"] == "2", st)
st = rem(R + tap(0.5, 233, 233, 0.7))
check("pad: held still and let go is the right button", (st["clicks"], st["rights"]) == ("0", "1"), st)
HELD = " 0.5:d200,233 1.1:m215,233 1.2:m240,233 1.3:m270,233"
on, off = rem(R + HELD, 1.4), rem(R + HELD + " 1.4:u")
check("pad: held, then moved is a drag", (on["drags"], on["held"], off["held"], off["rights"], off["clicks"]) == ("1", "1", "0", "0", "0") and int(off["mx"]) > 20, (on, off))
st = rem(R + slide(0.5, 410, 300, 0, -140))
check("pad: the right side scrolls and the pointer stays", int(st["scroll"]) > 3 and st["mx"] == "0" and st["my"] == "0", st)
st = rem(AIR + " 0.6:g0,-40,0 0.8:d233,233 1.6:u")
check("air: the pointer follows the hand", int(st["mx"]) > 100 and st["clicks"] == "0", st)
st = rem(AIR + " 0.6:g0,-15,0 0.8:d233,233 0.88:u")
check("air: a tap does not shift the pointer", st["mx"] == "0" and st["clicks"] == "1", st)

# Find iPhone: only the iPhone plays, Stop works at once, the volume comes back
_, _, state, _ = run("0:L2 0:X2 0:ofind" + tap(0.5, 233, 220), 5, "find_on")
check("find: it plays and gets louder", word(state, "on") == "1" and word(state, "playing") == "1" and float(word(state, "vol")) > 0.9, state)
_, st, _, _ = run("0:L2 0:X2 0:ofind" + tap(0.5, 233, 220), 5, "find_host")
check("find: the computer is left alone", st["media"] == "-", st)
_, _, state, _ = run("0:L2 0:X2 0:ofind" + tap(0.5, 233, 220) + tap(5, 233, 220) + " 5.5:B 5.8:ofind", 6.5, "find_stop")
check("find: Stop pauses and brings the volume back", word(state, "on") == "0" and word(state, "playing") == "0" and word(state, "vol") == "0.50", state)
_, _, state, _ = run("0:L2 0:ofind" + tap(0.5, 233, 220) + " 5:B 5.5:ofind", 6.5, "find_left")
check("find: so does leaving the app", word(state, "playing") == "0" and word(state, "vol") == "0.50", state)
_, _, state, _ = run("0:L2 0:ofind" + tap(0.5, 233, 220) + tap(1.0, 233, 220) + " 3:B 3.4:ofind", 4, "find_quick")
check("find: Stop before the music has started", word(state, "playing") == "0" and word(state, "vol") == "0.50", state)
_, _, state, _ = run("0:L2 0:M1 0:ofind" + tap(0.5, 233, 220) + tap(4, 233, 220) + " 4.5:B 4.8:ofind", 5.5, "find_was")
check("find: music that played before goes on", word(state, "playing") == "1" and word(state, "vol") == "0.50", state)
_, _, state, _ = run("0:L2 0:ofind" + tap(0.5, 233, 220), 34, "find_end")
check("find: it ends by itself", word(state, "on") == "0" and word(state, "playing") == "0" and word(state, "vol") == "0.50", state)
_, _, state, _ = run("0:X2 0:ofind" + tap(0.5, 233, 220), 2, "find_none")
check("find: nothing starts without the iPhone", word(state, "on") == "0", state)

FOOT, TOP, MAIN, LEFT, RIGHT = (233, 417), (233, 28), (233, 260), (160, 334), (305, 334) # the frame's keys

# the frame: before the first move, pause, restart, the end, the way out
_, st, state, _ = run("0:oflappy", 3, "g_ready")
check("games: nothing moves before the first touch", word(state, "phase") == "ready" and between(state, "over") == 0, state)
_, st, _, _ = run("0:oflappy" + tap(0.5, *TOP), 1.5, "g_x")
check("games: the cross goes out before a game begins", st["screen"] == "menu", st)
_, _, state, _ = run("0:og2048" + swipe(0.5, -120, 0) + swipe(1.2, 0, 150, 233, 35), 2, "g_from_key")
check("games: a swipe that starts on the pause key is a swipe", word(state, "phase") == "play", state)
_, _, state, _ = run("0:osnake" + swipe(0.5, 100, 0) + swipe(1.0, 0, 140, 233, 35), 1.7, "g_from_key2")
check("snake: and it goes the way of the finger", word(state, "phase") == "play" and word(state, "dy") == "1", state)
_, _, state, _ = run("0:osnake" + swipe(0.5, 0, -120, 233, 415), 1.2, "g_from_foot")
check("games: and one from the mode key does not change the mode", word(state, "mode") == "0" and word(state, "dy") == "-1", state)
_, _, state, _ = run("0:omines 0.5:d205,210 0.55:m209,212 0.6:u", 1.2, "mines_roll")
check("mines: a finger that rolls over a border still opens", between(state, "opened") == 1, state)
_, _, state, _ = run("0:omines 0.5:d205,210 0.55:m265,212 0.6:u", 1.2, "mines_away")
check("mines: one that slides away does not", between(state, "opened") == 0, state)
_, _, state, _ = run("0:oxo 0.5:d183,230 0.55:m187,232 0.6:u", 0.9, "xo_roll")
check("tic-tac-toe: the same for a mark", between(state, "marks") == 1, state)
_, _, state, _ = run("0:oc4" + tap(0.5, 66, 300), 0.9, "c4_beside")
check("four in a row: beside the board is its edge column", between(state, "moves") == 1, state)
FLY = "0:oflappy" + tap(0.5, 233, 300)
_, _, up, _ = run("0:oflappy 0.5:d233,300", 0.66, "g_press")
_, _, was, _ = run("0:oflappy", 0.66, "g_still")
check("orbit: it jumps on the press, with the finger still down", between(up, "y") < between(was, "y") - 10, (up, was))
_, _, p1, _ = run(FLY + " 0.8:P", 1.2, "g_p1")
_, _, p2, _ = run(FLY + " 0.8:P", 4, "g_p2")
check("games: the top button pauses", word(p1, "phase") == "paused" and p1 == p2, (p1, p2))
_, _, p3, _ = run(FLY + tap(0.8, *TOP), 4, "g_p3")
check("games: so does the key on the screen", word(p3, "phase") == "paused", p3)
_, _, state, _ = run(FLY + " 0.8:P" + tap(1.2, *MAIN), 4, "g_goon")
check("games: after a pause it waits for the finger", word(state, "phase") == "ready" and between(state, "over") == 0, state)
_, _, state, _ = run(FLY + " 0.8:P" + tap(1.2, *MAIN) + tap(1.6, 233, 300), 4, "g_goon2")
check("games: and then goes on", between(state, "over") == 1, state)
_, _, state, _ = run(FLY + " 0.8:P" + tap(1.2, *LEFT), 2, "g_restart")
check("games: restart begins from the start", word(state, "phase") == "ready" and between(state, "y") == between(was, "y"), state)
_, st, _, _ = run(FLY + " 0.8:P" + tap(1.2, *RIGHT), 2, "g_exit")
check("games: exit goes to the list", st["screen"] == "menu", st)
_, _, state, _ = run(FLY, 4, "g_over")
check("games: a crash ends it", word(state, "phase") == "over", state)
_, _, state, _ = run(FLY + tap(3.5, *MAIN), 4.5, "g_again")
check("games: play again", word(state, "phase") == "ready" and between(state, "over") == 0, state)
_, st, _, _ = run(FLY + tap(3.5, *RIGHT), 4.5, "g_over_exit")
check("games: exit after the end", st["screen"] == "menu", st)
_, _, state, _ = run("0:L2 0:oflappy" + tap(0.5, 233, 300) + " 0.7:C1", 1.5, "g_call")
check("games: a call pauses", word(state, "phase") == "paused", state)
_, st, state, _ = run("0:opong" + tap(0.5, 100, 233) + " 1:P" + tap(1.4, *MAIN) + tap(1.8, 100, 233), 2.5, "g_pong_on")
check("ping-pong: goes on after a pause", word(state, "phase") == "play", state)

# modes and bests are remembered
_, _, state, _ = run("0:osnake" + tap(0.5, *FOOT) + tap(0.8, *FOOT) + " 1.2:B 1.6:osnake", 2.2, "g_mode")
check("games: the mode is remembered", between(state, "mode") == 2, state)
X_WINS = tap(0.8, 137, 137) + tap(1.1, 137, 233) + tap(1.4, 233, 137) + tap(1.7, 233, 233) + tap(2.0, 329, 137)
_, _, state, _ = run("0:oxo" + tap(0.5, *FOOT) + X_WINS, 2.6, "xo_win")
check("tic-tac-toe: three in a line wins", between(state, "won") == 0 and word(state, "phase") == "over", state)
_, _, state, _ = run("0:oxo" + tap(0.5, *FOOT) + X_WINS + tap(2.5, *FOOT), 3, "xo_again")
check("tic-tac-toe: play again", between(state, "marks") == 0 and word(state, "phase") == "ready" and between(state, "mode") == 1, state)
CELL = [(137 + 96 * (i % 3), 140 + 96 * (i // 3)) for i in range(9)]
_, _, state, _ = run("0:oxo" + tap(0.4, *FOOT) + "".join(tap(0.7 + 0.25 * k, *CELL[c]) for k, c in enumerate((0, 1, 2, 4, 3, 5, 7, 6, 8))), 3.4, "xo_draw")
check("tic-tac-toe: a full board is a draw", between(state, "draw") == 1 and between(state, "marks") == 9 and word(state, "phase") == "over", state)
_, _, state, _ = run("0:oxo" + "".join(tap(0.3 + 0.2 * k, *FOOT) for k in range(3)) +
                     "".join(tap(1.1 + 0.25 * k, *CELL[c]) for k, c in enumerate((0, 1, 4, 2, 5, 3, 7))), 3.2, "xo_three")
check("tic-tac-toe: with three marks the fourth takes the first away", between(state, "marks") == 6 and between(state, "won") == -1, state)
_, st, state, _ = run("0:oxo 0.4:d233,233 0.5:u", 0.9, "xo_tap")
check("tic-tac-toe: a tap places the mark", between(state, "turn") == 1 and between(state, "marks") == 1, state)
_, st, state, _ = run("0:oxo 0.4:d233,233 0.5:u", 2.0, "xo_reply")
check("tic-tac-toe: the watch answers", between(state, "marks") == 2 and between(state, "turn") == 0, state)
_, st, state, _ = run("0:oxo 0.4:d233,233 0.5:u 0.7:B 1.2:oxo", 2.4, "xo_kept")
check("tic-tac-toe: left while the watch thinks, it answers when opened again", between(state, "marks") == 2, state)
_, st, state, _ = run("0:oxo 0.4:d233,233 0.5:u 0.7:P" + tap(1.8, *MAIN), 2.4, "xo_paused")
check("tic-tac-toe: a pause while the watch thinks", between(state, "marks") == 2 and word(state, "phase") == "play", state)

# 2048
MOVES = "".join(swipe(0.5 + 0.25 * k, *((-90, 0), (0, 90), (90, 0), (0, 90))[k % 4]) for k in range(12))
_, st, state, _ = run("0:og2048" + MOVES, 4, "g2048")
check("2048: swipes join tiles", between(state, "score") > 0 and between(state, "best") == between(state, "score") and word(state, "phase") == "play", state)
_, st, kept, _ = run("0:og2048" + MOVES + " 4:B 4.5:og2048", 5.5, "g2048_kept")
check("2048: the game is still there after going out", kept == state, (state, kept))
a, _, held, _ = run("0:og2048 0.5:d233,233 0.55:m200,233 0.6:m140,233 0.65:m140,300 0.7:m140,340", 1.2, "g2048_held")
b, _, once, _ = run("0:og2048 0.5:d233,233 0.55:m200,233 0.6:m140,233", 1.2, "g2048_once")
check("2048: moves before the finger leaves, once a swipe", digest(a) == digest(b) and word(held, "phase") == "play", (held, once))

# mines
def mine(x, y): return 110 + 49 * x, 114 + 49 * y
_, st, state, _ = run("0:omines" + tap(0.6, *mine(2, 2)), 1.8, "mines_tap")
check("mines: the first tap is safe", between(state, "over") == 0 and word(state, "phase") == "play", state)
_, st, state, _ = run("0:omines" + tap(0.6, *mine(2, 2), 0.7), 1.8, "mines_hold")
check("mines: a long press sets a flag", between(state, "left") == 5 and between(state, "opened") == 0, state)
_, st, state, _ = run("0:omines" + tap(0.4, *FOOT) + tap(0.6, *mine(2, 2)) + tap(0.9, *mine(3, 2)) + tap(1.2, *mine(3, 2)), 1.8, "mines_flag")
check("mines: the Flag key sets and takes flags", between(state, "left") == 5, state)
for seed in range(1, 7): # every closed cell in turn: it ends with a mine or with a win
    _, st, state, _ = run(f"0:omines 0.2:r{seed}" + "".join(tap(0.4 + 0.1 * i, *mine(i % 6, i // 6), 0.05) for i in range(36)), 4.4, "mines_all")
    check(f"mines: the game ends, board {seed}", between(state, "over") in (1, 2) and word(state, "phase") == "over", state)

# blocks
DROP = " 0.5:d147,390 0.55:m147,360 0.6:m190,300 0.7:m233,300"
_, st, state, _ = run("0:oblock" + DROP, 1, "block_hold")
check("blocks: a piece is held", between(state, "drag") == 0 and between(state, "score") == 0, state)
_, st, state, _ = run("0:oblock" + DROP + " 0.8:u", 1.2, "block_drop")
check("blocks: let go on the board, it stays", between(state, "left") == 2 and between(state, "score") > 0, state)
_, st, state, _ = run("0:oblock" + DROP + " 0.75:m30,120 0.8:u", 1.2, "block_miss")
check("blocks: let go beside it, it goes back", between(state, "left") == 3 and between(state, "score") == 0, state)
SPOTS = [(x, y) for y in range(160, 420, 33) for x in range(118, 364, 33)] # everywhere, until nothing fits
ev = "".join(f" {0.4 + 0.1 * i:.2f}:d{147 + 86 * ((i // 7) % 3)},390 {0.43 + 0.1 * i:.2f}:m{SPOTS[(i * 11) % len(SPOTS)][0]},{SPOTS[(i * 11) % len(SPOTS)][1]} {0.48 + 0.1 * i:.2f}:u" for i in range(900))
_, st, state, _ = run("0:oblock" + ev, 92, "block_end", fps=50)
check("blocks: with no more room the game ends", word(state, "phase") == "over" and between(state, "done") == 1 and between(state, "best") > 0, state)

# four in a row
_, st, state, _ = run("0:oc4" + tap(0.8, 233, 300), 1.05, "c4_tap")
check("four in a row: a tap drops a disc", between(state, "moves") == 1, state)
_, st, state, _ = run("0:oc4" + tap(0.8, 233, 300), 3, "c4_reply")
check("four in a row: the watch answers", between(state, "moves") == 2 and between(state, "turn") == 0, state)
_, st, state, _ = run("0:oc4 0.8:d95,300 0.85:m140,300 0.9:m233,300 0.95:m233,60 1:u", 1.4, "c4_away")
check("four in a row: the finger may leave without a move", between(state, "moves") == 0, state)
def cols(order, t=0.8, d=0.6): return "".join(tap(t + d * i, 95 + 46 * int(c), 300) for i, c in enumerate(order))
_, st, state, _ = run("0:oc4" + tap(0.4, *FOOT) + cols("0101010"), 5.4, "c4_win")
check("four in a row: four in a column win", between(state, "won") == 1 and word(state, "phase") == "over", state)
_, st, state, _ = run("0:oc4" + tap(0.4, *FOOT) + cols("00112233445566", 0.8), 10, "c4_two")
check("four in a row: two friends play on", between(state, "mode") == 1 and between(state, "moves") >= 7, state)
_, st, state, _ = run("0:oc4" + tap(0.8, 233, 300) + " 0.9:B 1.4:oc4", 3.5, "c4_kept")
check("four in a row: left while a disc falls, the game goes on", between(state, "moves") == 2 and between(state, "turn") == 0, state)

# snake
_, st, state, _ = run("0:osnake" + swipe(0.5, 0, -60), 1.2, "snake_up")
check("snake: a swipe turns it", between(state, "dy") == -1 and between(state, "alive") == 1, state)
_, st, state, _ = run("0:osnake" + swipe(0.5, -60, 0), 1.2, "snake_left")
check("snake: the first swipe may go back", between(state, "dx") == -1 and between(state, "alive") == 1, state)
_, st, state, _ = run("0:osnake" + swipe(0.5, 60, 0) + swipe(0.9, -60, 0), 1.6, "snake_back")
check("snake: later it cannot turn into itself", between(state, "dx") == 1 and between(state, "alive") == 1, state)
_, st, state, _ = run("0:osnake 0.5:d233,233 0.55:m233,190 0.6:m190,190", 1.6, "snake_two")
check("snake: two turns in one stroke", between(state, "dx") == -1 and between(state, "alive") == 1, state)
_, st, state, _ = run("0:osnake" + swipe(0.5, 60, 0), 12, "snake_open")
check("snake: without walls it comes out on the other side", between(state, "alive") == 1, state)
_, st, state, _ = run("0:osnake" + tap(0.3, *FOOT) + swipe(0.7, 60, 0), 6, "snake_walls")
check("snake: a wall ends it", between(state, "alive") == 0 and word(state, "phase") == "over", state)

# simon: watch the row, repeat it
PADS = ((150, 160), (310, 160), (150, 320), (310, 320))
_, st, state, _ = run("0:osimon" + tap(0.5, 233, 430), 2.4, "simon_show")
first = between(state, "next")
check("simon: shows the first light, then waits", between(state, "showing") == 0 and first in (0, 1, 2, 3), state)
_, st, state, _ = run("0:osimon" + tap(0.5, 233, 430) + tap(2.4, *PADS[first]), 5, "simon_two")
check("simon: right, and the row grows", between(state, "len") == 2 and between(state, "best") == 1 and between(state, "showing") == 0, state)
_, st, state, _ = run("0:osimon" + tap(0.5, 233, 430) + tap(2.4, *PADS[first ^ 1]), 3, "simon_wrong")
check("simon: a wrong light ends it", word(state, "phase") == "over", state)

# ping-pong
_, st, still, _ = run("0:opong", 5, "pong_wait")
check("ping-pong: waits for the first touch", "0:0" in still and word(still, "phase") == "ready", still)
_, st, state, _ = run("0:opong 0.5:d100,140", 0.9, "pong_bat")
check("ping-pong: the bat goes to the finger", abs(between(state, "me") - 52) <= 2, state)
_, st, state, _ = run("0:opong 0.5:d100,120", 30, "pong_end")
check("ping-pong: ends at five", re.search(r"pong \d:5 ", state) and word(state, "phase") == "over", state)

# duel: the players take turns
_, st, state, _ = run("0:oduel" + tap(0.5, 233, 233) + tap(0.9, 233, 233), 1.4, "duel_early")
check("duel: too early costs the turn", word(state, "step") == "shown" and between(state, "got") == 999, state)
t = 1.0
while t < 5 and word(run("0:oduel 0.3:r3" + tap(0.5, 233, 233), t, "duel_when")[2], "step") != "go":
    t += 0.1
_, st, state, _ = run("0:oduel 0.3:r3" + tap(0.5, 233, 233) + tap(t + 0.2, 233, 233), t + 0.6, "duel_time")
check("duel: measures the time", 150 <= between(state, "got") <= 400 and between(state, "best") == between(state, "got"), state)
TURN = "".join(tap(0.5 + 1.6 * i, 233, 233) + tap(0.8 + 1.6 * i, 233, 233) + tap(1.6 + 1.6 * i, 233, 233) for i in range(6))
_, st, state, _ = run("0:oduel" + TURN, 2.4, "duel_next")
check("duel: then it is the other player's turn", between(state, "who") == 1 and between(state, "round") == 0, state)
_, st, state, _ = run("0:oduel" + TURN, 11, "duel_end")
check("duel: three rounds each", word(state, "phase") == "over" and "sums=2997:2997" in state, state)

# the toys
_, st, state, _ = run("0:oeight 0.8:d233,233 0.95:u", 2.4, "eight_tap")
check("8-ball: a tap gives an answer", st["screen"] == "eight" and "says=" in state, state)
answers = [word(run(f"0:odecide 0.3:r{r} 0.5:d233,300 0.6:u", 3, "decide")[2], "result") for r in range(1, 13)]
check("yes or no: both come", set(answers) == {"yes", "no"}, answers)

# ---------- sleep, wake, apps that stay awake longer ----------
img, st, _, _ = run("", 32, "sleep_idle", fps=10)
check("left alone the screen dims and sleeps", st["display"] == "0" and st["asleep"] == "1", st)
check("the dark screen is black", len(ink(img)) == 0, len(ink(img)))
img, st, _, _ = run("31:d233,233 31.1:u", 32, "sleep_wake", fps=10)
check("a tap wakes it and does nothing else", int(st["display"]) > 0 and st["screen"] == "watch", st)
_, st, _, _ = run("0:oblock", 32, "awake_game", fps=10)
check("a game keeps the screen longer than the watch face", int(st["display"]) > 0 and st["asleep"] == "0", st)
_, st, _, _ = run("0:oblock", 125, "idle_game", fps=10)
check("a forgotten game lets the screen sleep and stays open", st["display"] == "0" and st["screen"] == "block", st)
_, st, state, _ = run("0:osimon 0.5:d233,430 0.55:u", 125, "idle_simon", fps=10)
check("a game is paused when the screen goes dark", st["display"] == "0" and word(state, "phase") == "paused", (st, state))
_, st, _, _ = run("0:W", 45, "walk_sleep", fps=20)
check("walking does not keep the screen on", st["display"] == "0" and int(st["steps"]) > 40, st)
_, st, _, _ = run("0:oqr", 32, "awake_tool", fps=10)
check("a QR code stays on long enough to scan", int(st["display"]) > 0, st)
_, st, _, _ = run("0:oqr", 125, "idle_tool", fps=10)
check("a forgotten QR code lets the screen sleep", st["display"] == "0", st)
TIMER = "0:otimer 0.8:d199,265 0.9:u 1.2:d233,345 1.3:u" # 3 minutes, start
_, st, state, _ = run(TIMER, 2, "timer_run")
check("timer: a preset starts", between(state, "set") == 180 and between(state, "run") == 1 and 178 <= between(state, "left") <= 180, state)
_, st, _, _ = run(TIMER, 130, "timer_dark", fps=10)
check("a running timer lets the screen sleep", st["display"] == "0", st)
TIMER = "0:otimer 0.8:d131,265 0.9:u 1.2:d233,345 1.3:u 2:osettings 2.5:B 3.2:B" # 1 minute, start, leave
_, st, _, _ = run(TIMER, 58, "timer_quiet", fps=10)
quiet = st["display"]
_, st, _, w = run(TIMER, 64, "timer_rings", fps=10, rec=True)
check("a timer rings and wakes the dark screen", quiet == "0" and int(st["display"]) > 0 and peak(w) > 150, (quiet, st, peak(w)))
_, st, _, _ = run("0:a0,0,-1", 2.0, "face_down")
check("face down the screen goes dark", st["display"] == "0", st)
_, st, _, _ = run("0:a0,0,-1 1.8:a0,0.7,0.7", 3.2, "face_up")
check("turning it over turns the dark screen back on", int(st["display"]) > 0, st)

# ---------- battery ----------
def green(img):
    px = img.load()
    return sum(px[x, y][1] > px[x, y][0] + 60 and px[x, y][1] > px[x, y][2] + 60 for y in range(0, 466, 2) for x in range(0, 466, 2))
img, st, _, _ = run("0:J40 1:J41+", 2, "charge_on")
check("plugging in shows the charging screen", st["screen"] == "charging" and green(img) > 500, (st["screen"], green(img)))
_, st, _, _ = run("0:J40 1:J41+", 7, "charge_gone")
check("the charging screen goes by itself", st["screen"] == "watch", st)
_, st, _, _ = run("0:J40 1:J41+ 1.5:J41", 2, "charge_off")
check("unplugging closes it", st["screen"] == "watch", st)
_, st, _, _ = run("0:J40 34:J41+", 35, "charge_wake", fps=10)
check("plugging in wakes the screen", st["screen"] == "charging" and int(st["display"]) > 0, st)
for f in range(len(FACES)):
    a, _, _, _ = run(f"0:f{f} 0.2:J41", 2.5, f"bolt_off{f}")
    b, _, _, _ = run(f"0:f{f} 0.2:J41+ 0.4:d233,233 0.5:u", 2.5, f"bolt_on{f}")
    check(f"watchface {f} shows that it charges", digest(a) != digest(b))
_, st, _, _ = run("0:J16 1:J15", 2, "low")
check("15% warns", st["screen"] == "low", st)
_, st, _, _ = run("0:J16 1:J15 6:J14 7:J13", 8, "low_once")
check("and only once", st["screen"] == "watch", st)
_, st, _, _ = run("0:J16 1:J15 6:J5", 7, "low_again")
check("5% warns again", st["screen"] == "low", st)
_, st, _, _ = run("0:J4 1:E1", 8, "empty")
check("the empty screen stays until the power goes", st["screen"] == "empty", st)

# ---------- pedometer ----------
_, st, _, _ = run("0:W", 5.0, "walk")
check("walking counts steps", 5 <= int(st["steps"]) <= 14, st)
_, st, _, _ = run("0:W 2.5:R", 5.0, "walk_reset")
check("the pedometer resets", int(st["steps"]) <= 4, st)

# ---------- quiet chimes ----------
_, st, _, w = run("0:oxo 0.6:d233,233 0.75:u", 1.6, "snd_tap", rec=True)
loud = peak(w)
check("a tap chimes", loud > 150, loud)
check("the chime is quiet", loud < 4000, loud)
_, st, _, w = run("0:k 0.2:oxo 0.8:d233,233 0.95:u", 1.8, "snd_muted", rec=True)
check("muted, it is silent", peak(w) < 60, peak(w))
_, st, _, wl = run("0:K100 0.2:oxo 0.8:d233,233 0.95:u", 1.8, "snd_100", rec=True)
_, st, _, wq = run("0:K20 0.2:oxo 0.8:d233,233 0.95:u", 1.8, "snd_20", rec=True)
check("the volume knob works", peak(wl) > peak(wq) * 1.5, (peak(wl), peak(wq)))

# ---------- calculator ----------
CALC = {k: f"{x},{y}" for y, row in ((146, "C<%/"), (208, "789*"), (270, "456-"), (332, "123+")) for x, k in zip((90, 185, 280, 375), row)}
CALC.update({k: f"{x},394" for x, k in zip((117, 194, 271, 348), "n0.=")}) # n: plus or minus
def keys(s, app="0.2:ocalc"):
    return f"{app} " + " ".join(f"{0.5 + 0.2 * i:.1f}:d{CALC[k]} {0.6 + 0.2 * i:.1f}:u" for i, k in enumerate(s))
def calc(s):
    return run(keys(s), 0.8 + 0.2 * len(s), "calc")[2]
for s_, want in (("5+5=", "10"), ("12C", "0"), ("7-9C7", "7"), ("5+3==", "11"), ("2*3===", "54"), ("5+=", "10"), ("5+3=2=", "5"), ("2+3*4=", "20"),
                 ("12<", "1"), ("7-9=n", "2"), ("9n<", "0"), ("1/3=", "0.33333333"), ("7/0=", "ERROR"), ("7/0=5", "5"), ("50%", "0.5"), ("0.1+0.2=", "0.3")):
    state = calc(s_)
    check(f"calculator: {s_} is {want}", state == "calc " + want, state)
img, st, state, _ = run("0:ocalc", 1.2, "calc")
check("calc inside glass", spill(img) <= 6, spill(img))
_, _, state, _ = run(keys("42") + " 1.2:B 1.8:ocalc", 2.4, "calc_again")
check("calculator: keeps the number when you come back", state == "calc 42", state)

# ---------- tic-tac-toe: 6 moves no freeze ----------
# vs chip (default): player taps 3 cells; chip replies after each; then 7th tap still works
_, st, state, _ = run("0:oxo 0.4:d137,233 0.45:u 1.2:d329,233 1.25:u 2.0:d137,329 2.05:u 2.8:d329,329 2.85:u", 3.4, "xo6")
check("xo survives 6+ moves", st["screen"] == "xo" and "xo " in state, (st["screen"], state))

# ---------- display and sound ----------
img, st, state, _ = run("0:odisplay", 1.4, "display")
check("display opens", st["screen"] == "display", st["screen"])
check("display draws", len(ink(img)) > 180, len(ink(img)))
check("display inside glass", spill(img) <= 6, spill(img))
def slid(name, events, key, want, app="display"):
    _, st, state, _ = run(f"0:K50 0:o{app} " + events, 1.6, "slide")
    check(name, st["screen"] == app and between(state, key) == want, (st["screen"], state))
slid("light: a tap on + is one step", "0.5:d385,124 0.55:u", "light", 85)
slid("light: a tap on - is one step", "0.5:d80,124 0.55:u", "light", 75)
slid("light: a tap in the middle changes nothing", "0.5:d160,124 0.55:u", "light", 80)
slid("light: a drag from anywhere moves it", "0.5:d300,124 0.55:m280,124 0.6:m225,124 0.65:u", "light", 60)
slid("light: never fully dark", "0.5:d380,124 0.55:m300,124 0.6:m20,124 0.65:u", "light", 10)
slid("light: + held goes on", "0.4:d385,124 1.5:u", "light", 100)
slid("sound: to zero", "0.5:d380,220 0.55:m300,220 0.6:m20,220 0.65:u", "sound", 0)
slid("sound: zero is silent", "0.5:d380,220 0.55:m300,220 0.6:m20,220 0.65:u", "silent", 1)
slid("silent mode keeps the volume", "0.5:d233,308 0.55:u", "sound", 50)
slid("silent mode turns on", "0.5:d233,308 0.55:u", "silent", 1)

# ---------- settings ----------
img, st, state, _ = run("0:osettings", 1.4, "settings")
check("settings draws", len(ink(img)) > 180, len(ink(img)))
check("settings inside glass", spill(img) <= 6, spill(img))
ROW = {"face": 118, "theme": 194, "light": 270, "sleep": 346}
def page(p): return f"0:osettings 0.4:d233,{ROW[p]} 0.45:u "
DOWN = " 1.4:d233,60 1.45:m233,120 1.5:m233,200 1.55:m233,300 1.6:u"
_, st, state, _ = run(page("sleep") + "0.8:d233,270 0.85:u", 1.4, "set_sleep")
check("settings: the screen timeout is one tap away", st["timeout"] == "60" and between(state, "page") == 0, (st["timeout"], state))
_, st, state, _ = run(page("face") + "0.8:d350,200 0.85:m250,200 0.9:m120,200 0.95:u 1.8:d233,374 1.85:u", 2.4, "set_face")
check("settings: a swiped face is used", st["face"] == "1" and between(state, "now") == 1, (st["face"], state))
_, st, state, _ = run("0:H2 " + page("theme") + "1.2:d440,200 1.25:u 2:d233,374 2.05:u", 2.8, "set_theme")
check("settings: a tapped theme is used, and stays on the page", st["theme"] == "3" and between(state, "now") == 3 and st["screen"] == "settings", (st, state))
for p in ("face", "theme", "light", "sleep"):
    _, st, state, _ = run(page(p) + DOWN, 2.2, "set_back")
    check(f"settings: a swipe down goes from {p} to the list", st["screen"] == "settings" and state == "settings page=0", (st["screen"], state))
_, st, _, _ = run("0:osettings " + DOWN, 2.4, "set_out")
check("settings: a swipe down leaves the list", st["screen"] == "menu", st)
UP = "0.4:d233,350 0.45:m233,300 0.5:m233,150 0.55:m233,20 0.6:u"
_, st, state, _ = run(f"0:osettings {UP}" + DOWN, 2.4, "set_scrolled")
check("settings: in the middle of the list it only scrolls", st["screen"] == "settings", st)
_, st, state, _ = run(page("face") + "1:B", 1.6, "set_btn")
check("settings: the bottom button goes to the list", state == "settings page=0", state)
a, _, _, _ = run("0:H2 0:f2 0.5:osettings 2:B", 3, "pic_a")
a2, _, _, _ = run("0:H3 0:f2 0.4:osettings 0.8:d233,194 0.85:u 2:B 2.3:B 2.7:B", 4, "pic_b")
b2, _, _, _ = run("0:H3 0:f2 0.4:osettings 2.3:B 2.7:B", 4, "pic_c")
check("theme previews leave the watch as it was", digest(a2) == digest(b2))

# ---------- timer, stopwatch, alarms ----------
def app(name, events, key, want, secs=2.4, appid=None):
    _, st, state, _ = run(events, secs, "app")
    check(name, between(state, key) == want, (st["screen"], state))
WHEELS = "0:otimer 0.4:d233,181 0.45:u" # a tap on the time
app("timer: a flick rolls the minutes", WHEELS + " 0.8:d233,181 0.85:m233,157 0.9:m233,117 1.2:u", "set", 360)
app("timer: a tap above steps back", WHEELS + " 0.8:d233,117 0.85:u", "set", 240)
app("timer: the hours roll round", WHEELS + " 0.8:d113,117 0.85:u", "set", 23 * 3600 + 300)
app("timer: from the wheels back to the bezel", WHEELS + " 0.8:d353,245 0.85:u 1.2:d233,375 1.25:u 1.6:d233,345 1.65:u", "set", 301)
KNOB = "0:otimer 0.4:d341,46"
TURN = " 0.5:m420,200 0.6:m400,330 0.7:m233,440 0.8:m60,330 0.9:m40,180 1:m100,60 1.1:m233,20 1.2:m341,46 1.3:m400,120 1.4:u"
app("timer: the bezel turns to 15 minutes", KNOB + " 0.5:m400,100 0.6:m449,233 0.7:u", "set", 900)
app("timer: round once more is an hour", KNOB + TURN, "set", 4140)
app("timer: it does not turn below zero", KNOB + " 0.5:m233,17 0.6:m100,60 0.7:m17,233 0.8:u", "set", 0)
_, st, state, _ = run("0:otimer 0.4:d150,440 0.45:m230,447 0.5:m320,440 0.55:u", 2, "off_knob")
check("timer: only the knob turns the bezel", between(state, "set") == 300, state)
_, st, _, _ = run("0:otimer" + DOWN, 2.2, "timer_back")
check("timer: a swipe down leaves", st["screen"] == "menu", st)
app("timer: zero does not start", KNOB + " 0.5:m233,17 0.6:u 1.2:d233,345 1.25:u", "run", 0)
app("timer: pause keeps what is left", "0:otimer 0.4:P 2.4:d289,349 2.45:u", "left", 298, 6)
app("timer: go on after a pause", "0:otimer 0.4:P 1.4:d289,349 1.45:u 3:d289,349 3.05:u", "run", 1, 4)
app("timer: cancel goes back to the bezel", "0:otimer 0.4:P 1.4:d177,349 1.45:u", "left", 300)
_, st, state, _ = run(WHEELS + " 0.8:d233,181 0.85:m233,240 0.9:m233,300 0.95:m233,420 1:u", 2, "wheel_down")
check("timer: rolling a wheel down does not leave", st["screen"] == "timer", st)
ONE = "0:K40 0:otimer 0.4:d131,265 0.45:u 0.8:d233,345 0.85:u"
_, st, state, _ = run(ONE + " 64:d233,317 64.1:u", 66, "timer_again", fps=10)
check("time is up: Start again", between(state, "run") == 1 and between(state, "left") >= 57, state)
_, st, _, w = run(ONE + " 64:d233,391 64.1:u", 80, "timer_stop", fps=10, rec=True)
check("time is up: Stop", st["screen"] == "timer" and st["vol"] == "0.40", st)

app("stopwatch: laps", "0:ostopwatch 0.3:d289,349 0.35:u 0.8:d177,349 0.85:u 1.2:d177,349 1.25:u 1.6:d289,349 1.65:u", "laps", 2)
app("stopwatch: stop stops", "0:ostopwatch 0.3:P 1.3:d289,349 1.35:u", "run", 0)
app("stopwatch: reset", "0:ostopwatch 0.3:P 1.3:d289,349 1.35:u 1.6:d177,349 1.65:u", "ms", 0)
_, st, _, _ = run("0:ostopwatch 0.3:P 1.3:B 1.5:B 1.8:B", 2.4, "sw_btn")
check("stopwatch: the bottom button stops, resets, leaves", st["screen"] == "menu", st)

app("alarms: on", "0:oalarm 0.4:d380,190 0.45:u", "on", 1)
app("alarms: the next one is counted from now", "0:oalarm 0.4:d380,190 0.45:u", "next", 19 * 60 + 30)
app("alarms: a new one", "0:oalarm 0.4:d233,284 0.45:u", "n", 2)
app("alarms: rolling the time turns it on", "0:oalarm 0.4:d150,180 0.45:u 0.8:d157,219 0.85:u", "on", 1)
app("alarms: its days", "0:oalarm 0.4:d150,180 0.45:u 0.8:d62,270 0.85:u", "days", 0x7E)
app("alarms: deleted", "0:oalarm 0.4:d150,180 0.45:u 0.8:d177,369 0.85:u", "n", 0)
_, st, state, _ = run("0:oalarm 0.4:d150,180 0.45:u" + DOWN.replace("233", "20"), 2.2, "al_back")
check("alarms: a swipe down goes to the list", st["screen"] == "alarm" and between(state, "edit") == -1, (st["screen"], state))

# ---------- passwords ----------
app("passwords: one longer", "0:opass 0.4:d385,202 0.45:u", "len", 17)
app("passwords: never without any kind", "0:opass 0.4:d117,284 0.45:u 0.6:d233,284 0.65:u 0.8:d349,284 0.85:u", "set", 4)
app("passwords: hidden after a while", "0:opass", "hidden", 1, 32)
app("passwords: a tap shows it again", "0:opass 31:d233,106 31.1:u", "hidden", 0, 33)
_, _, state, _ = run("0:opass 0.4:d117,284 0.45:u 0.6:B 1.2:opass", 2, "pass_keep")
check("passwords: the choice is remembered", between(state, "set") == 6, state)

# ---------- flashlight ----------
def middle(img): return img.getpixel((233, 120))
img, _, _, _ = run("0:K40 0:otorch", 4, "torch")
check("flashlight: white from edge to edge", middle(img) == (255, 255, 255) and img.getpixel((233, 455)) == (255, 255, 255), middle(img))
app("flashlight: a drag to the left dims it", "0:otorch 0.4:d300,200 0.45:m280,200 0.5:m130,200 0.55:u", "light", 50)
app("flashlight: a drag keeps the color", "0:otorch 0.4:d300,200 0.45:m280,200 0.5:m130,200 0.55:u", "color", 0)
app("flashlight: a tap changes the color", "0:otorch 0.4:d300,200 0.45:u", "color", 1)
_, st, _, _ = run("0:otorch 0.4:d233,402 0.45:u", 1.4, "torch_x")
check("flashlight: the cross leaves", st["screen"] == "menu", st)
_, st, _, _ = run("0:otorch" + DOWN, 2.4, "torch_down")
check("flashlight: a swipe down leaves", st["screen"] == "menu", st)

# ---------- weather ----------
img, st, state, _ = run("0:oweather", 1.4, "weather")
check("weather opens", st["screen"] == "weather", st["screen"])
check("weather draws", len(ink(img)) > 120, len(ink(img)))
KEY = (233, 399)
_, _, state, _ = run("0:oweather" + tap(0.5, *KEY), 1.2, "wx_setup")
check("weather: without Wi-Fi the key opens the setup", word(state, "net") == "qr" and word(state, "setup") == "1", state)
_, st, state, _ = run("0:oweather" + tap(0.5, *KEY) + swipe(1.2, 0, 200, 233, 120), 2, "wx_back")
check("weather: a swipe down leaves the setup first", st["screen"] == "weather" and word(state, "setup") == "0" and word(state, "net") == "none", (st["screen"], state))
_, _, state, _ = run("0:oweather" + tap(0.5, *KEY) + " 1:i5 1.3:i6 1.6:i7", 2, "wx_wrong")
check("weather: a wrong password keeps the setup", word(state, "net") == "wrong" and word(state, "setup") == "1", state)
_, _, state, _ = run("0:oweather" + tap(0.5, *KEY) + " 1:i6 1.5:i2", 2, "wx_joined")
check("weather: once connected it goes back and loads", word(state, "net") == "loading" and word(state, "setup") == "0", state)
_, _, state, _ = run("0:i1 0:oweather" + tap(3, *KEY), 5, "wx_load")
check("weather: loads when it opens, and by the key", word(state, "temp") == "3" and word(state, "net") == "saved" and word(state, "age") == "0", state)
a, b = (digest(run(f"0:H4 0:f8 0.2:w-12 0.4:T{h}", 1.2, "wx_old")[0]) for h in (3, 7))
c = digest(run("0:H4 0:f8 0.4:T7", 1.2, "wx_no")[0])
check("weather: after six hours the face shows none", b == c and a != c)

# ---------- game swipe-exit protection ----------
img, st, _, _ = run("0:oflappy 0.5:d233,320 0.6:m233,180 0.7:u", 1.2, "game_swipe")
check("game stays open on swipe", st["screen"] == "flappy", st["screen"])

# ---------- no leftovers: all apps twice in a row ----------
seq = " ".join(f"{0.7 * i:.1f}:o{a}" for i, a in enumerate(APPS)) + " " + " ".join(
    f"{0.7 * (len(APPS) + i):.1f}:o{a}" for i, a in enumerate(APPS))
img, st, _, _ = run(seq, 0.7 * 2 * len(APPS) + 1.2, "cycles", fps=25)
check("every app twice in one run, no leftovers", st["screen"] == APPS[-1], st)

# ---------- a theme change in every app keeps them drawing ----------
for a in ("block", "snake", "mines", "g2048", "xo", "c4", "duel", "pass", "settings"):
    img, st, _, _ = run(f"0:H3 0.4:o{a}", 1.8, "theme_app_" + a)
    p = ink(img)
    check(f"{a} redraws in the terminal theme", st["screen"] == a and len(p) > 150, (st, len(p)))

# ---------- no missing letters, no Russian, nothing on top of anything else, in every theme ----------
CLEAN = "glyphs=0 cyr=0 cross=0"
def clean(name, events, secs=1.2):
    _, st, _, _ = run(events, secs, "lint")
    if st["lint"] != CLEAN:
        check(f"{name} has clean text", False, st["lint"])
    return st["lint"] == CLEAN
for t in THEMES:
    good = [clean(f"theme {t} {a}", f"0:H{t} 0.1:V50 0.2:o{a}") for a in APPS]
    good += [clean(f"theme {t} {a} with a link", f"0:H{t} 0:L2 0:X2 0.2:o{a}") for a in ("remote", "camera", "music", "bt")]
    good += [clean(f"theme {t} face {f}", f"0:H{t} 0.1:f{f}") for f in range(len(FACES))]
    good += [clean(f"theme {t} face {f}, time not sure", f"0:H{t} 0.1:f{f} 0.2:t0") for f in range(len(FACES))]
    good += [clean(f"theme {t} calculator {s}", f"0:H{t} " + keys(s), 0.8 + 0.2 * len(s)) for s in ("7-9=", "7/0=", "9%")]
    good += [clean(f"theme {t} weather with data", f"0:H{t} 0:w-12 0.2:oweather"),
             clean(f"theme {t} stopwatch", f"0:H{t} 0.2:ostopwatch 0.5:P 0.8:P 1:P 1.2:P 1.4:P", 1.7),
             clean(f"theme {t} timer runs", f"0:H{t} 0.2:otimer 0.5:P"),
             clean(f"theme {t} long timer runs", f"0:H{t} 0.2:otimer 0.5:d233,181 0.55:u 0.8:d113,117 0.85:u 1.1:P", 1.9),
             clean(f"theme {t} timer wheels", f"0:H{t} 0.2:otimer 0.5:d233,181 0.55:u"),
             clean(f"theme {t} timer rings", f"0:H{t} 0.2:otimer 0.5:d131,265 0.55:u 0.8:P", 64),
             clean(f"theme {t} alarm rings", f"0:H{t} 0.2:oalarm 0.5:d380,190 0.55:u 0.8:T19.4995", 9),
             clean(f"theme {t} alarm page", f"0:H{t} 0.2:oalarm 0.5:d150,180 0.55:u"),
             clean(f"theme {t} alarm list", f"0:H{t} 0.2:oalarm 0.5:d380,190 0.55:u 0.7:d233,284 0.75:u 0.9:d62,270 0.95:u 1.1:d289,369 1.15:u", 1.6),
             clean(f"theme {t} hidden password", f"0:H{t} 0.2:opass 0.5:d233,106 0.55:u"),
             clean(f"theme {t} long password", f"0:H{t} 0.2:opass 0.5:d200,202 0.55:m230,202 0.6:m400,202 0.65:u"),
             clean(f"theme {t} silent", f"0:H{t} 0.2:odisplay 0.5:d380,220 0.55:m300,220 0.6:m20,220 0.65:u")]
    good += [clean(f"theme {t} {g} paused", f"0:H{t} 0.2:o{g}" + tap(0.6, 233, 233) + swipe(0.8, 90, 0) + " 1.2:P", 1.6) for g in ("g2048", "snake", "flappy", "pong", "xo")]
    good += [clean(f"theme {t} mode {k} of {g}", f"0:H{t} 0.2:o{g}" + "".join(tap(0.4 + 0.2 * i, *FOOT) for i in range(k)), 1.6)
             for g, k in (("snake", 1), ("snake", 2), ("snake", 3), ("pong", 1), ("pong", 2), ("xo", 1), ("xo", 2), ("xo", 3), ("c4", 1), ("duel", 1))]
    good += [clean(f"theme {t} orbit ends", f"0:H{t} 0.2:oflappy" + tap(0.6, 233, 300), 3.5),
             clean(f"theme {t} tic-tac-toe ends", f"0:H{t} 0.2:oxo" + tap(0.5, *FOOT) + X_WINS, 2.6),
             clean(f"theme {t} duel, too early", f"0:H{t} 0.2:oduel" + tap(0.5, 233, 233) + tap(0.9, 233, 233)),
             clean(f"theme {t} duel ends", f"0:H{t} 0.2:oduel" + TURN, 11)]
    good += [clean(f"theme {t} settings {p}", f"0:H{t} " + page(p), 1.4) for p in ROW]
    good += [clean(f"theme {t} settings, the end", f"0:H{t} 0.2:osettings 0.5:d233,350 0.55:m233,300 0.6:m233,150 0.65:m233,20 0.7:u", 2.5)]
    check(f"theme {t}: clean text on all screens", all(good))

# ---------- phase 2 bugs ----------
fresh, _, _, _ = run("0:ocalc", 2.0, "calc_new")
used, _, _, _ = run(keys("7-9C", "0:ocalc"), 2.0, "calc_c")
check("calculator: C leaves the screen as new", digest(fresh) == digest(used))

for f in (0, 2, 3, 4, 5, 6, 7, 8, 9):
    a, _, _, _ = run(f"0:f{f} 0.5:t0", 2, f"sure0{f}")
    b, _, _, _ = run(f"0:f{f}", 2, f"sure1{f}")
    c, _, _, _ = run(f"0:f{f} 0.5:t0 1:t1", 2, f"sure2{f}")
    check(f"watchface {f}: warns after a power-off, until the first sync", digest(a) != digest(b) == digest(c))
for f in (0, 2, 3, 4, 5, 6, 7, 8, 9):
    a, _, _, _ = run(f"0:f{f} 0:H3", 4, f"theme_first{f}")
    b, _, _, _ = run(f"0:f{f} 1:H3", 4, f"theme_later{f}")
    c, st, _, _ = run(f"0:f{f} 0.3:P 1:H3 1.5:B", 4, f"theme_menu{f}")
    d, _, _, _ = run(f"0:f{f} 0:H0", 4, f"theme_other{f}")
    check(f"watchface {f}: a new theme redraws it with the right time", digest(a) == digest(b) != digest(d))
    check(f"watchface {f}: so does one picked in the menu", st["screen"] == "watch" and digest(a) == digest(c), st)
a, _, _, _ = run("0:f0", 1.5, "sec1")
b, _, _, _ = run("0:f0", 4.5, "sec4")
check("ultra: the seconds move", digest(a) != digest(b))
a, _, _, _ = run("0:f3 0.5:T22", .8, "jump_a")
b, _, _, _ = run("0:f3", .8, "jump_b")
check("a clock set within a second shows at once", digest(a) != digest(b))
a, _, _, _ = run("0:oalarm 0.5:d380,190 0.55:u 0.8:B 1.2:B 1.5:f0", 2.5, "next_a")
b, st, _, _ = run("0:oalarm 0.8:B 1.2:B 1.5:f0", 2.5, "next_b")
check("ultra: shows the next alarm", st["screen"] == "watch" and digest(a) != digest(b), st)
a, _, _, _ = run("0:f0 0.5:d380,233 0.55:m330,233 0.6:m250,233 0.65:m60,233", 1, "rain_in")
rain = sum(1 for x, y in ((x, y) for x in range(100, 460, 2) for y in range(330, 440, 2)) if a.convert("RGB").getpixel((x, y))[1] > 60)
check("matrix: it already rains when it slides in", rain > 60, rain)

for f in range(len(FACES)): # built at 00:00, 1 January 1970: the same hour and minute, another day
    a, _, _, _ = run(f"0:T12 0:f{f}", 1.2, "midnight_a")
    b, _, _, _ = run(f"0:T11.98 0:f{f} 0.1:T0.02", 1.2, "midnight_b")
    if f != 1: check(f"{FACES[f]}: the right date at midnight", digest(a) == digest(b))
def moves(name, f, a, b, secs=2):
    x, y = run(f"0:f{f} {a}", secs, "mv_x")[0], run(f"0:f{f} {b}", secs, "mv_y")[0]
    check(name, digest(x) != digest(y))
def rim(t, secs): # the battery of Analog, at the bottom of the rim
    return run(f"0:f2 0:T{t}", secs, "an_rim")[0].convert("RGB").crop((190, 427, 276, 463)).tobytes()
clear = rim(1, 3)
check("analog: no hand ever covers the battery", all(rim(t, s) == clear for t in (6.5, 6.5167, 5.4833) for s in (3, 28.5, 29.5)) # the long hand, then the thin one:
      and all(rim(6.5 + 20 / 3600, s) == clear for s in (8, 9, 9.5, 10, 10.5, 11, 12)))
def heard(ev, secs): # the loudest sound, the screen, what is on top
    _, st, _, wavp = run(ev, secs, "note", rec=True)
    return peak(wavp), int(st["display"]), st["screen"]
calc = "0:ocalc" + "".join(tap(0.5 + 0.25 * k, x, y) for k, (x, y) in enumerate((x, y) for y in range(170, 440, 55) for x in (100, 190, 280, 365)))
quiet = heard(calc, 6)
check("the calculator is silent", quiet[0] < 50 and quiet[2] == "calc", quiet)
loud, dark = heard("0:L2 2:N", 4), heard("0:L2 33:N", 36)
check("a message chimes while the screen is lit", loud[0] > 200 and loud[2] == "banner", loud)
check("a message in the dark: no chime, the screen stays off", dark[0] < 50 and dark[1] == 0 and dark[2] != "banner", dark)
call = heard("0:L2 33:C1", 36)
check("a call lights the dark screen", call[1] == 100 and call[2] == "call", call)
icons = [int(run(f"0:H{t} 0.2:o{a}", 1, "icons")[1]["icons"]) for t in (4, 2) for a in ("calc", "remote", "music")]
check("app icons are drawn one by one, not all at once", icons == [0, 1, 1] * 2, icons) # all of them take 6 s on the watch
for f, n in ((5, "california"), (6, "rings"), (7, "typograph"), (9, "solar")):
    a, b = (digest(run(f"0:H4 0:f0 0.2:n4000 {s} 0.4:f{f}", 3, "starve")[0]) for s in ("", "0.4:F2"))
    check(f"{n}: painted later when there was no memory at first", a == b)
x, y = (digest(run("0:f5", t, "hand")[0]) for t in (2.0, 2.2))
check("california: the second hand moves within a second", x != y)
moves("rings: steps", 6, "", "0.5:n3000")
moves("rings: battery", 6, "", "0.5:J40")
moves("rings: walking", 6, "", "0.5:y12 0.5:n1")
moves("typograph: the line is the seconds", 7, "", "0.5:T0.005")
moves("modular: weather when it comes", 8, "", "0.1:w-12")
moves("solar: the sun goes on", 9, "", "0.5:T3")
_, _, state, _ = run("0:oweather", 1.4, "weather_none")
check("weather: no numbers without data", "has=0" in state, state)
_, _, state, _ = run("0:w-12 0.2:oweather", 1.4, "weather_data")
check("weather: shows what came", "has=1 temp=-12 hours=4" in state, state)

for x, y in ((0, 0), (2, 2), (5, 5), (3, 1), (1, 4)):
    _, st, state, _ = run("0:omines" + tap(0.5, *mine(x, y)), 1.2, "mines_open")
    check(f"mines: opens from cell {x},{y}", between(state, "opened") == 1 and between(state, "over") in (0, 1), state)

# motion: screens and faces move as pictures, and at the end the live one is there
def same(name, events, still, secs=2.5):
    a, sa, _, _ = run(events, secs, "mv_a")
    b, sb, _, _ = run(still, secs, "mv_b")
    check(name, digest(a) == digest(b) and sa["screen"] == sb["screen"], (sa, sb))
SWIPE = "0.5:d380,233 0.55:m330,233 0.6:m250,233 0.65:m170,233"
for t in (0, 2, 7):
    same(f"theme {t}: a swipe ends on the next face", f"0:H{t} 0:f3 {SWIPE} 0.7:u", f"0:H{t} 0:f4", 3.5) # the page dots are gone by then
    a, _, _, _ = run(f"0:H{t} 0:f3", .68, "mv_a")
    b, _, _, _ = run(f"0:H{t} 0:f3 {SWIPE}", .68, "mv_b")
    c, _, _, _ = run(f"0:H{t} 0:f4", .68, "mv_c")
    check(f"theme {t}: half-way both faces show", len({digest(a), digest(b), digest(c)}) == 3)
for f in range(5, 9):
    same(f"a swipe from {FACES[f]} to {FACES[f + 1]}", f"0:H5 0:f{f} {SWIPE} 0.7:u", f"0:H5 0:f{f + 1}", 3.5)
same("an app opened while another one comes in", "0:H2 0.5:ocalc 0.6:oqr", "0:H2 0.5:oqr")
same("home while an app comes in", "0:H2 0.5:ocalc 0.6:B 0.65:B", "0:H2 0.5:P 1:B")
a, _, _, _ = run(f"0:H2 0:f3 {SWIPE}", 2, "mv_a")
b, _, _, _ = run(f"0:H2 0:f3 {SWIPE} 0.8:Z", 2, "mv_b")
c, _, _, _ = run("0:H2 0:f3 0.8:Z", 2, "mv_c")
check("a message shows while a finger holds two faces", digest(b) == digest(c) != digest(a))

# the alarm: 07:30 on, rings; stopped and moved to 07:31, it rings again the same day
def loud(wavp, a, b):
    with wave.open(wavp, "rb") as w:
        r = w.getframerate()
        raw = w.readframes(w.getnframes())[int(a * r) * 2:int(b * r) * 2]
    return max((abs(int.from_bytes(raw[i:i + 2], "little", signed=True)) for i in range(0, len(raw), 2)), default=0)
SET = "0.1:oalarm 0.8:d380,190 0.85:u 1.2:T19.495" # on, then the clock shows 07:29:43
STOP = "30:d233,391 30.1:u"
_, st, state, w = run(f"0:K40 {SET} {STOP} 32:d150,180 32.1:u 33:d309,219 33.1:u", 95, "alarm", fps=10, rec=True)
check("alarm rings", loud(w, 17, 29) > 150, loud(w, 17, 29))
check("alarm: Stop stops it", loud(w, 40, 70) < 60, loud(w, 40, 70))
check("alarm: changed on the same day, it rings again", loud(w, 77, 94) > 150, loud(w, 77, 94))
_, st, _, w2 = run(f"0:K40 {SET} {STOP}", 40, "alarm_vol", fps=10, rec=True)
check("alarm: the volume stays as it was", st["vol"] == "0.40" and st["muted"] == "0", st)
_, st, _, w = run(f"0:k {SET} {STOP}", 40, "alarm_mute", fps=10, rec=True)
check("alarm: rings in silent mode and leaves it on", loud(w, 17, 29) > 150 and st["muted"] == "1", (loud(w, 17, 29), st))
_, _, state, _ = run(f"0:K40 {SET} {STOP}", 40, "alarm_daily", fps=10)
check("alarm: one for every day stays on", between(state, "on") == 1 and between(state, "snoozed") == 0, state)
ONCE = SET.replace("0.8:d380,190 0.85:u", "0.3:d150,180 0.35:u " + " ".join(f"{0.4 + i * 0.05:.2f}:d{62 + 57 * i},272 {0.42 + i * 0.05:.2f}:u" for i in range(7)) + " 0.85:d289,369 0.9:u 1:d380,190 1.05:u")
_, _, state, _ = run(f"0:K40 {ONCE} {STOP}", 40, "alarm_once", fps=50)
check("alarm: one for once is off after it rang", between(state, "days") == 0 and between(state, "on") == 0, state)
_, st, state, w = run(f"0:K40 {SET} 25:P 38:oalarm", 40, "alarm_snooze", fps=10, rec=True)
check("alarm: a side button snoozes it", between(state, "snoozed") == 1 and loud(w, 27, 38) < 60, (state, loud(w, 27, 38)))
_, st, state, _ = run(f"0:K40 {SET} 30:d233,317 30.1:u", 580, "alarm_back", fps=10)
check("alarm: it comes back after the snooze", int(st["display"]) == 100 and "Snooze" not in st["lint"], st)
_, st, _, _ = run(f"0:K40 {SET}", 1700, "alarm_alone", fps=5)
check("alarm: nobody came: it does not ring for ever", st["display"] == "0" and st["vol"] == "0.40", st)

# ---------- every QR code can be read (Apple's Vision, as in the iPhone's camera; only on a Mac) ----------
reader = os.path.join(os.path.dirname(os.path.abspath(sim)), "qr_read")
if sys.platform == "darwin" and not os.path.exists(reader):
    subprocess.run(["swiftc", "-O", os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/qr_read.swift"), "-o", reader])
if os.path.exists(reader):
    LINKS = ["https://t.me/example_name", "https://www.instagram.com/example.name/", "https://example.com/" + "a" * 90, "https://example.com/" + "b" * 179]
    for link in LINKS:
        for t in THEMES:
            run(f"0:H{t} 0:q{link} 0.2:oqr", 1.4, "qr")
            got = subprocess.run([reader, os.path.join(tmp, "qr.png")], capture_output=True, text=True).stdout.strip()
            check(f"QR: a phone reads {len(link)} letters in theme {t}", got == link, got)
else:
    print("skip  QR codes: no reader here")

print("\nall ok" if ok else "\nFAILED")
sys.exit(0 if ok else 1)
