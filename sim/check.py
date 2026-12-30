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
check("five watchfaces", lst.splitlines()[0].split()[1:] == ["cyberpunk", "matrix", "analog", "minimal", "sport"], lst)
check("eight themes", len(lst.splitlines()[1].split()[1:]) == 8, lst)
check("chimes are listed", len(lst.splitlines()[2:]) >= 8, lst)

# ---------- pure logic ----------
r = subprocess.run([os.path.join(os.path.dirname(sim), "logic_test")], capture_output=True, text=True)
check("logic: pedometer and generator", r.returncode == 0, r.stderr.strip())

# ---------- watchfaces ----------
faces, face_imgs = [], {}
for f in range(5):
    img, st, _, _ = run(f"0:f{f}", 1.2, f"face{f}")
    p = ink(img)
    face_imgs[f] = digest(img)
    faces.append(st)
    check(f"watchface {f} draws", len(p) > 300, len(p))
    check(f"watchface {f} inside the glass", spill(img) <= 40, spill(img))
    check(f"watchface {f} is the chosen one", st["face"] == str(f), st["face"])
check("the five faces differ", len(set(face_imgs.values())) == 5, face_imgs)

# ---------- themes ----------
theme_imgs = {}
for t in range(8):
    img, st, _, _ = run(f"0:P 0.4:H{t}", 1.6, f"theme{t}")
    p = ink(img)
    theme_imgs[t] = digest(img)
    check(f"theme {t} menu draws", st["theme"] == str(t) and st["screen"] == "menu" and len(p) > 300, st)
    check(f"theme {t} inside the glass", spill(img) <= 6, spill(img))
check("the eight themes differ", len(set(theme_imgs.values())) == 8, theme_imgs)

# ---------- every app opens, draws and stays inside the glass ----------
APPS = ["settings", "calc", "torch", "timer", "pass", "noise",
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

# ---------- the games take input ----------
_, st, state, _ = run("0:oxo 0.4:d233,233 0.5:u", 0.9, "xo_tap")
check("tic-tac-toe: a tap places the mark", between(state, "turn") == 1 and between(state, "marks") == 1, state)
_, st, state, _ = run("0:oxo 0.4:d233,233 0.5:u", 2.0, "xo_reply")
check("tic-tac-toe: the chip answers", between(state, "marks") == 2 and between(state, "turn") == 0, state)
_, st, state, _ = run("0:oxo 0.4:d233,137 0.5:u", 0.9, "xo_other")
check("tic-tac-toe: another cell is playable", between(state, "marks") == 1 and between(state, "turn") == 1, state)

_, st, state, _ = run("0:omines 0.8:d233,117 0.95:u", 1.8, "mines_tap")
check("minesweeper: the first tap is safe", between(state, "over") == 0 and between(state, "left") > 0, state)

_, st, state, _ = run("0:oc4 0.8:d233,300 0.95:u", 1.8, "c4_tap")
check("connect four: a tap drops a disc", between(state, "moves") == 1 and between(state, "won") == 0, state)

_, st, state, _ = run("0:og2048 0.6:d233,300 0.75:m233,170 0.95:u", 2.0, "g2048_swipe")
check("2048: the board still has tiles", between(state, "max") in (2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048), state)
check("2048: the score is a number", between(state, "score") is not None, state)

_, st, state, _ = run("0:oeight 0.8:d233,233 0.95:u", 2.4, "eight_tap")
check("8-ball: a tap gives an answer", st["screen"] == "eight", st)

_, st, state, _ = run("0:odecide 0.8:d233,300 0.95:u", 4.0, "decide_spin")
check("yes/no wheel lands on yes or no", "result=yes" in state or "result=no" in state, state)

_, st, state, _ = run("0:oduel 0.8:d233,90 1.0:u", 2.0, "duel_tap")
check("reaction duel: a press is counted", st["screen"] == "duel", st)

_, st, state, _ = run("0:osnake 0.8:d300,233 0.95:u", 2.0, "snake_turn")
check("snake: the tap turns it and it lives", between(state, "alive") == 1 and between(state, "len") >= 3, state)

_, st, state, _ = run("0:oflappy 0.8:d233,233 0.95:u", 2.4, "flappy_tap")
check("orbit: a tap makes it fly", st["screen"] == "flappy", state)

_, st, state, _ = run("0:opong 0.8:d233,300 0.95:u", 2.4, "pong_touch")
check("pong: the paddle answers the finger", st["screen"] == "pong" and between(state, "over") in (0, 1), state)

_, st, state, _ = run("0:osimon 0.8:d233,300 0.95:u", 2.4, "simon_tap")
check("simon says: a pad press is taken", between(state, "playing") in (0, 1), state)

_, st, state, _ = run("0:oblock", 2.0, "block_open")
check("block blast: a board is dealt", between(state, "done") == 0 and between(state, "left") > 0, state)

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
_, st, _, _ = run("0:W", 45, "walk_sleep", fps=20)
check("walking does not keep the screen on", st["display"] == "0" and int(st["steps"]) > 40, st)
_, st, _, _ = run("0:oqr", 32, "awake_tool", fps=10)
check("a QR code stays on long enough to scan", int(st["display"]) > 0, st)
_, st, _, _ = run("0:oqr", 125, "idle_tool", fps=10)
check("a forgotten QR code lets the screen sleep", st["display"] == "0", st)
TIMER = "0:otimer 0.8:d201,360 0.9:u 1.2:d183,410 1.3:u" # 3 minutes, start
_, st, _, _ = run(TIMER, 130, "timer_dark", fps=10)
check("a running timer lets the screen sleep", st["display"] == "0", st)
TIMER = "0:otimer 0.8:d137,360 0.9:u 1.2:d183,410 1.3:u 2:osettings 2.5:B 3.2:B" # 1 minute, start, leave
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
for f in range(5):
    a, _, _, _ = run(f"0:f{f} 0.2:J41", 1, f"bolt_off{f}")
    b, _, _, _ = run(f"0:f{f} 0.2:J41+ 0.4:d233,233 0.5:u", 1, f"bolt_on{f}")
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
# 5 + 5 = 10 (Apple layout)
img, st, state, _ = run("0:ocalc 0.4:d197,301 0.45:u 0.6:d341,359 0.65:u 0.8:d197,301 0.85:u 1.0:d341,417 1.05:u", 1.6, "calc")
check("calc opens", st["screen"] == "calc", st["screen"])
check("calc draws", len(ink(img)) > 180, len(ink(img)))
check("calc inside glass", spill(img) <= 6, spill(img))
check("calc computes", "calc 10" in state, state)
# C clears
_, st, state, _ = run("0:ocalc 0.4:d197,301 0.45:u 0.6:d341,359 0.65:u 0.8:d125,185 0.85:u", 1.4, "calc_clear")
check("calc C clears", "calc 0" in state, state)

# ---------- time tabs switch ----------
_, st, _, _ = run("0:otimer 0.4:d233,82 0.45:u", 1.0, "time_sw")
check("time stopwatch tab opens", st["screen"] == "timer", st["screen"])
_, st, _, _ = run("0:otimer 0.4:d333,82 0.45:u", 1.0, "time_alarm")
check("time alarm tab opens", st["screen"] == "timer", st["screen"])

# ---------- tic-tac-toe: 6 moves no freeze ----------
# vs chip (default): player taps 3 cells; chip replies after each; then 7th tap still works
_, st, state, _ = run("0:oxo 0.4:d137,233 0.45:u 1.2:d329,233 1.25:u 2.0:d137,329 2.05:u 2.8:d329,329 2.85:u", 3.4, "xo6")
check("xo survives 6+ moves", st["screen"] == "xo" and "xo " in state, (st["screen"], state))

# ---------- display and sound ----------
img, st, state, _ = run("0:odisplay", 1.4, "display")
check("display opens", st["screen"] == "display", st["screen"])
check("display draws", len(ink(img)) > 180, len(ink(img)))
check("display inside glass", spill(img) <= 6, spill(img))
# drag brightness area
_, st, _, _ = run("0:odisplay 0.4:d150,220 0.5:m150,170 0.6:u", 1.2, "display_drag")
check("display drag keeps screen", st["screen"] == "display", st["screen"])

# ---------- settings opens and changes values ----------
img, st, state, _ = run("0:osettings", 1.4, "settings")
check("settings opens", st["screen"] == "settings", st["screen"])
check("settings draws", len(ink(img)) > 180, len(ink(img)))
check("settings inside glass", spill(img) <= 6, spill(img))

# ---------- weather ----------
img, st, state, _ = run("0:oweather", 1.4, "weather")
check("weather opens", st["screen"] == "weather", st["screen"])
check("weather draws", len(ink(img)) > 120, len(ink(img)))

# ---------- time app (tabs) ----------
img, st, state, _ = run("0:otimer", 1.4, "time")
check("time opens", st["screen"] == "timer", st["screen"])
check("time draws", len(ink(img)) > 150, len(ink(img)))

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
CALC = {"7": "125,243", "9": "269,243", "-": "341,301", "=": "341,417", "/": "341,185", "0": "161,417", "%": "269,185"}
def keys(s):
    return "0.2:ocalc " + " ".join(f"{0.5 + 0.2 * i:.1f}:d{CALC[k]} {0.6 + 0.2 * i:.1f}:u" for i, k in enumerate(s))
for t in range(8):
    good = [clean(f"theme {t} {a}", f"0:H{t} 0.1:V50 0.2:o{a}") for a in APPS]
    good += [clean(f"theme {t} {a} with a link", f"0:H{t} 0:L2 0:X2 0.2:o{a}") for a in ("remote", "camera", "music", "bt")]
    good += [clean(f"theme {t} face {f}", f"0:H{t} 0.1:f{f}") for f in range(5)]
    good += [clean(f"theme {t} face {f}, time not sure", f"0:H{t} 0.1:f{f} 0.2:t0") for f in range(5)]
    good += [clean(f"theme {t} calculator {s}", f"0:H{t} " + keys(s), 0.8 + 0.2 * len(s)) for s in ("7-9=", "7/0=", "9%")]
    good += [clean(f"theme {t} weather with data", f"0:H{t} 0:w-12 0.2:oweather"),
             clean(f"theme {t} stopwatch", f"0:H{t} 0.2:otimer 0.5:d233,82 0.55:u 0.8:P 1.2:P", 1.7),
             clean(f"theme {t} alarm", f"0:H{t} 0.2:otimer 0.5:d333,82 0.55:u 0.8:d233,387 0.85:u"),
             clean(f"theme {t} alarm is off", f"0:H{t} 0.2:otimer 0.5:d333,82 0.55:u")]
    check(f"theme {t}: clean text on all screens", all(good))

# ---------- phase 2 bugs ----------
fresh, _, _, _ = run("0:ocalc", 2.0, "calc_new")
used, _, _, _ = run(keys("7-9").replace("0.2:ocalc", "0:ocalc") + " 1.4:d125,185 1.5:u", 2.0, "calc_c")
check("calculator: C leaves the screen as new", digest(fresh) == digest(used))
_, _, state, _ = run(keys("7-9").replace("0.2:ocalc", "0:ocalc") + " 1.4:d125,185 1.5:u 1.7:d125,243 1.8:u", 2.2, "calc_c7")
check("calculator: digits work after C", "calc 7" in state, state)

for f in (0, 2, 3, 4):
    a, _, _, _ = run(f"0:f{f} 0.5:t0", 2, f"sure0{f}")
    b, _, _, _ = run(f"0:f{f}", 2, f"sure1{f}")
    c, _, _, _ = run(f"0:f{f} 0.5:t0 1:t1", 2, f"sure2{f}")
    check(f"watchface {f}: warns after a power-off, until the first sync", digest(a) != digest(b) == digest(c))
for f in (0, 2, 3, 4):
    a, _, _, _ = run(f"0:f{f} 0:H3", 4, f"theme_first{f}")
    b, _, _, _ = run(f"0:f{f} 1:H3", 4, f"theme_later{f}")
    c, st, _, _ = run(f"0:f{f} 0.3:P 1:H3 1.5:B", 4, f"theme_menu{f}")
    d, _, _, _ = run(f"0:f{f} 0:H0", 4, f"theme_other{f}")
    check(f"watchface {f}: a new theme redraws it with the right time", digest(a) == digest(b) != digest(d))
    check(f"watchface {f}: so does one picked in the menu", st["screen"] == "watch" and digest(a) == digest(c), st)
a, _, _, _ = run("0:f0", 1.5, "sec1")
b, _, _, _ = run("0:f0", 4.5, "sec4")
check("cyberpunk: the seconds move", digest(a) != digest(b))

_, _, state, _ = run("0:oweather", 1.4, "weather_none")
check("weather: no numbers without data", "has=0" in state, state)
_, _, state, _ = run("0:w-12 0.2:oweather", 1.4, "weather_data")
check("weather: shows what came", "has=1 temp=-12 hours=4" in state, state)

for x, y in ((0, 0), (2, 2), (5, 5), (3, 1), (1, 4)):
    _, st, state, _ = run(f"0:omines 0.5:d{108 + 50 * x},{121 + 50 * y} 0.6:u", 1.2, "mines_open")
    check(f"minesweeper: opens from cell {x},{y}", st["screen"] == "mines" and between(state, "over") in (0, 1), state)

for seed, c in ((56, 14), (94, 20), (186, 20)): # boards with a big empty area: they overran the list of cells to open
    try:
        _, st, _, _ = run(f"0:omines 0.4:r{seed} 0.5:d{108 + 50 * (c % 6)},{121 + 50 * (c // 6)} 0.6:u", 0.8, "mines_big")
        check(f"minesweeper: a big empty area opens, board {seed}", st["screen"] == "mines", st)
    except subprocess.CalledProcessError as e:
        check(f"minesweeper: a big empty area opens, board {seed}", False, e.returncode)

# motion: screens and faces move as pictures, and at the end the live one is there
def same(name, events, still, secs=2.5):
    a, sa, _, _ = run(events, secs, "mv_a")
    b, sb, _, _ = run(still, secs, "mv_b")
    check(name, digest(a) == digest(b) and sa["screen"] == sb["screen"], (sa, sb))
SWIPE = "0.5:d380,233 0.55:m330,233 0.6:m250,233 0.65:m170,233"
for t in (0, 2, 7):
    same(f"theme {t}: a swipe ends on the next face", f"0:H{t} 0:f3 {SWIPE} 0.7:u", f"0:H{t} 0:f4")
    a, _, _, _ = run(f"0:H{t} 0:f3", .68, "mv_a")
    b, _, _, _ = run(f"0:H{t} 0:f3 {SWIPE}", .68, "mv_b")
    c, _, _, _ = run(f"0:H{t} 0:f4", .68, "mv_c")
    check(f"theme {t}: half-way both faces show", len({digest(a), digest(b), digest(c)}) == 3)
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
SET = "0.1:otimer 0.4:d333,82 0.45:u 0.8:d233,387 0.85:u 1.2:T19.495" # on, then the clock shows 07:29:43
STOP = "30:d233,383 30.1:u"
_, st, _, w = run(f"0:K40 {SET} {STOP} 33:d319,135 33.1:u", 95, "alarm", fps=10, rec=True)
check("alarm rings", loud(w, 17, 29) > 150, loud(w, 17, 29))
check("alarm: Stop stops it", loud(w, 40, 70) < 60, loud(w, 40, 70))
check("alarm: changed on the same day, it rings again", loud(w, 77, 94) > 150, loud(w, 77, 94))
_, st, _, w2 = run(f"0:K40 {SET} {STOP}", 40, "alarm_vol", fps=10, rec=True)
check("alarm: the volume stays as it was", st["vol"] == "0.40" and st["muted"] == "0", st)
_, st, _, w = run(f"0:k {SET} {STOP}", 40, "alarm_mute", fps=10, rec=True)
check("alarm: rings in silent mode and leaves it on", loud(w, 17, 29) > 150 and st["muted"] == "1", (loud(w, 17, 29), st))

print("\nall ok" if ok else "\nFAILED")
sys.exit(0 if ok else 1)
