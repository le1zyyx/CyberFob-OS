"""Draws the watch numerals: a high-contrast set (thick stems, hairlines, ball ends) for the Typograph and California faces.
Every sign is a few strokes of a pen that is thick going down and thin going across, so there is no font file behind it.
numerals.py <name> <figure height, px> <signs> [weight] > ui/fonts/<name>.c      --png <file> for a look at them"""
import math, sys
from PIL import Image, ImageChops, ImageDraw

args = [a for a in sys.argv[1:]]
png = args.pop(args.index("--png") + 1) if "--png" in args else None
if png: args.remove("--png")
name, size, signs = args[0], int(args[1]), args[2]
W = float(args[3]) if len(args) > 3 else 168 # stem; a figure is 1000 high
T = float(args[4]) if len(args) > 4 else 30  # hairline
SS = 4

def bez(*p):
    """cubic pieces through p0, c, c, p1, c, c, p2 ..."""
    out = []
    for i in range(0, len(p) - 3, 3):
        a, b, c, d = p[i:i + 4]
        for k in range(161):
            t = k / 160; u = 1 - t
            out.append(tuple(u*u*u*a[j] + 3*u*u*t*b[j] + 3*u*t*t*c[j] + t*t*t*d[j] for j in (0, 1)))
    return out
def oval(cx, cy, rx, ry):
    return [(cx + rx * math.cos(k * math.pi / 200), cy + ry * math.sin(k * math.pi / 200)) for k in range(401)]
def line(*p):
    out = []
    for a, b in zip(p, p[1:]): out += [(a[0] + (b[0] - a[0]) * k / 300, a[1] + (b[1] - a[1]) * k / 300) for k in range(301)]
    return out

h = T / 2; TOP = 1000 - h; s = W / 2
def pen(path, w=None, start=0, end=0): # start, end: units over which it grows from a hairline
    w, out, run = w or W, [], [0]
    for a, b in zip(path, path[1:]): run.append(run[-1] + math.dist(a, b))
    for i, (x, y) in enumerate(path):
        a, b = path[max(i - 2, 0)], path[min(i + 2, len(path) - 1)]
        down = abs(b[1] - a[1]) / (math.dist(a, b) or 1)
        f = down ** 1.5
        for left, over in ((run[i], start), (run[-1] - run[i], end)):
            if over and left < over: f *= (left / over) ** 1.3
        out.append((x, y, T + (w - T) * f))
    return ("pen", out)
def hair(path, w=1): return ("pen", [(x, y, T * w) for x, y in path])
def box(x0, y0, x1, y1): return ("box", x0, y0, x1, y1)
def ball(x, y, r): return ("ball", x, y, r)
def poly(*p): return ("poly", p)
def serif(x, y, half, up): # a hairline foot that flows into the stem
    d = 1 if up else -1
    return [box(x - half, y - h, x + half, y + h)] + [poly((x + k * (s - 4), y), (x + k * (s + 70), y), *[(x + k * (s + 70 * (1 - math.sin(a * math.pi / 20))), y + d * 80 * (1 - math.cos(a * math.pi / 20))) for a in range(11)], (x + k * (s - 4), y + d * 80)) for k in (-1, 1)]
def bowl(cx, cy, rx, ry): return ("ring", cx, cy, rx, ry)
six = [bowl(312, 312, 312, 312), pen(bez((s, 330), (s, 720), (190, TOP), (390, TOP), (470, TOP), (540, 940), (548, 850)), end=330), ball(482, 836, 80)]
def turn(shapes, wide):
    out = []
    for q in shapes:
        if q[0] == "pen": out.append(("pen", [(wide - x, 1000 - y, w) for x, y, w in q[1]]))
        elif q[0] == "ball": out.append(ball(wide - q[1], 1000 - q[2], q[3]))
        elif q[0] == "ring": out.append(bowl(wide - q[1], 1000 - q[2], q[3], q[4]))
    return out
G = { # sign: (width, strokes)
    "0": (640, [bowl(320, 500, 320, 500)]),
    "1": (430, [box(250 - s, 0, 250 + s, 1000), poly((250 - s, 1000), (250 - s, 880), (200, 868), (110, 852), (20, 846), (20, 870), (110, 884), (160, 920), (190, 960), (200, 1000)), *serif(250, h, 205, True)]),
    "2": (610, [ball(112, 742, 84), pen(bez((42, 740), (42, 900), (150, TOP), (300, TOP), (450, TOP), (600 - s, 900), (600 - s, 745), (600 - s, 560), (380, 400), (62, 52)), start=330, end=150),
                poly((22, 0), (22, 34), (70, 100), (150, 134), (240, 136), (340, 116), (430, 104), (500, 118), (545, 170), (570, 290), (600, 290), (572, 0))]),
    "3": (600, [ball(118, 800, 82), pen(bez((50, 800), (62, 925), (165, TOP), (285, TOP), (440, TOP), (570 - s, 900), (570 - s, 760), (570 - s, 610), (420, 530), (220, 530)), start=300),
                pen(bez((220, 530), (440, 530), (600 - s, 440), (600 - s, 285), (600 - s, 110), (450, h), (280, h), (140, h), (24, 80), (24, 210)), end=330), ball(100, 212, 90)]),
    "4": (650, [box(440 - s, 0, 440 + s, 1000), poly((440 - s, 1000), (440 - s, 900), (60, 300), (4, 300)), box(4, 270, 646, 270 + T + 8), *serif(440, h, 190, True)]),
    "5": (590, [box(92, 500, 92 + T, 985), poly((92, 1000), (160, 978), (260, 968), (360, 976), (440, 990), (520, 1012), (510, 950), (470, 890), (400, 850), (300, 838), (200, 846), (92, 872)),
                pen(bez((92 + h, 505), (140, 580), (220, 622), (300, 622), (470, 622), (590 - s, 510), (590 - s, 320), (590 - s, 120), (440, h), (275, h), (140, h), (24, 80), (24, 210)), start=200, end=330), ball(100, 212, 90)]),
    "6": (624, six),
    "7": (600, [box(20, 700, 20 + T, 990), poly((20, 1000), (90, 984), (180, 976), (330, 984), (600, 1000), (600, 975), (560, 900), (470, 858), (360, 846), (240, 846), (130, 836), (50, 780), (50, 760), (20, 760)),
                pen(bez((578, 972), (470, 760), (330, 520), (290, s)), W * 1.06, start=260), box(290 - s * 1.06, 0, 290 + s * 1.06, s)]),
    "8": (620, [bowl(310, 750, 280, 250), bowl(310, 266, 310, 266)]),
    "9": (624, turn(six, 624)),
    "I": (430, [box(215 - s, 0, 215 + s, 1000), *serif(215, h, 200, True), *serif(215, TOP, 200, False)]),
    "X": (740, [poly((80, 1000), (80 + W * 1.14, 1000), (680, 0), (680 - W * 1.14, 0)), hair(line((605, 985), (140, 15)), 1.3),
                box(10, 1000 - T, 330, 1000), box(500, 1000 - T, 715, 1000), box(30, 0, 250, T), box(420, 0, 740, T)]),
}
PAD, GAP = 40, 46 # units: room around, the space at each side

def mask(c):
    wide, shapes = G[c]
    k = size / 1000 * SS
    pw, ph = round((wide + 2 * PAD) * k), round((1000 + 2 * PAD) * k)
    im = Image.new("L", (pw, ph), 0); d = ImageDraw.Draw(im)
    X = lambda x: (x + PAD) * k
    Y = lambda y: (1000 + PAD - y) * k
    for q in shapes:
        if q[0] == "pen":
            for x, y, w in q[1]: d.ellipse((X(x - w / 2), Y(y + w / 2), X(x + w / 2), Y(y - w / 2)), fill=255)
        elif q[0] == "box": d.rectangle((X(q[1]), Y(q[4]), X(q[3]), Y(q[2])), fill=255)
        elif q[0] == "ring":
            o = Image.new("L", im.size, 0); e = ImageDraw.Draw(o); _, cx, cy, rx, ry = q
            e.ellipse((X(cx - rx), Y(cy + ry), X(cx + rx), Y(cy - ry)), fill=255)
            e.ellipse((X(cx - rx + W), Y(cy + ry - T), X(cx + rx - W), Y(cy - ry + T)), fill=0)
            im = ImageChops.lighter(im, o); d = ImageDraw.Draw(im)
        elif q[0] == "ball": d.ellipse((X(q[1] - q[3]), Y(q[2] + q[3]), X(q[1] + q[3]), Y(q[2] - q[3])), fill=255)
        else: d.polygon([(X(x), Y(y)) for x, y in q[1]], fill=255)
    out = im.resize((round(pw / SS), round(ph / SS)), Image.BOX)
    return out, round(wide * size / 1000)

if png:
    ms = [mask(c)[0] for c in signs]
    o = Image.new("L", (sum(m.width for m in ms), ms[0].height), 0); x = 0
    for m in ms: o.paste(m, (x, 0)); x += m.width
    o.save(png); sys.exit()

signs = "".join(sorted(signs)); data, dsc, gap, pad = [], [], round(GAP * size / 1000), PAD * size / 1000
for c in signs:
    m, wide = mask(c); l, t, r, b = m.getbbox()
    px = [min(15, (v + 8) // 17) for v in m.crop((l, t, r, b)).tobytes()]
    if len(px) & 1: px.append(0)
    dsc.append((len(data), (wide + 2 * gap) * 16, r - l, b - t, round(l - pad) + gap, round(pad + size) - b))
    data += [px[i] << 4 | px[i + 1] for i in range(0, len(px), 2)]
first = ord(signs[0]); codes = [ord(c) - first for c in signs]
print(f"/* {signs}: figures {size} px high, made by tools/numerals.py */\n#include \"lvgl.h\"\n\nstatic LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {{")
for i in range(0, len(data), 24): print("    " + " ".join(f"{v:#x}," for v in data[i:i + 24]))
print("};\n\nstatic const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {\n    {0},")
for d in dsc: print("    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d}," % d)
print("};\n\nstatic const uint16_t signs[] = {" + ", ".join(map(str, codes)) + "};")
print(f"""static const lv_font_fmt_txt_cmap_t cmaps[] = {{
    {{.range_start = {first}, .range_length = {codes[-1] + 1}, .glyph_id_start = 1, .unicode_list = signs, .list_length = {len(codes)}, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY}},
}};
static const lv_font_fmt_txt_dsc_t font_dsc = {{.glyph_bitmap = glyph_bitmap, .glyph_dsc = glyph_dsc, .cmaps = cmaps, .cmap_num = 1, .bpp = 4}};
const lv_font_t {name} = {{
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = {size},
    .base_line = 0,
    .dsc = &font_dsc,
}};""")
