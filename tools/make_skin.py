#!/usr/bin/env python3
"""make_skin.py - draws Pixel Pop's hyperpop artwork and writes its MPC skin (skins/TUI.json, Q-Links.json, PNGs).

Run:  python3 "plugins/Pixel Pop/tools/make_skin.py"
Parameter indices come from tools/params.json (host_sim dump), looked up by NAME. Regenerate it after
changing parameters:
    .sdk-tools/host_sim "plugins/Pixel Pop/build/native/pixel-pop.so" dump > "plugins/Pixel Pop/tools/params.json"

Look: candy gradient sky (hot pink -> violet -> cyan), halftone dots, 4-point sparkles and pixel hearts,
glossy deep-purple bubble panels with white outlines, bubbly outlined lettering, candy knobs.
All artwork is original and generated here.
"""
import json, math, os, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "skins"); os.makedirs(OUT, exist_ok=True)
PARAMS = json.load(open(os.path.join(HERE, "params.json")))["params"]
IDX = {p["name"]: p["index"] for p in PARAMS}
def P(name): return "Parameter %d" % IDX[name]

PINK = (255, 79, 216); VIOLET = (138, 92, 255); CYAN = (63, 242, 255); LIME = (180, 255, 90); YEL = (255, 230, 90)
WHITE = (255, 255, 255); INK = (26, 10, 52); DIM = (210, 190, 255)
MODS = ["Randomizer", "Modulator", "Tape Stop", "Retrigger", "Reverser", "Stretcher", "Lofi", "Distortion", "Gater", "Delay", "Shuffler"]
SHORT = ["RND", "MOD", "TAPE", "RTRG", "REV", "STRCH", "LOFI", "DIST", "GATE", "DLY", "SHUF"]
LANE_COL = [(235, 235, 255), (255, 79, 216), (255, 138, 61), (255, 225, 77), (125, 255, 107), (63, 242, 255),
            (79, 139, 255), (182, 92, 255), (255, 92, 138), (92, 255, 200), (255, 179, 240)]
SLOTS = {
    "Modulator": ["Freq", "Depth", "Osc Vol", "FM Depth", "FM Attack", "FM Release", "Spread"],
    "Tape Stop": ["Slow Down", "Speed Up", "Timing", "Play Mode"],
    "Retrigger": ["Timing", "Start Speed", "End Speed", "Transition", "Decay"],
    "Reverser": ["Time", "Timing", "Point A", "Point B"],
    "Stretcher": ["Speed", "Grain", "Smoothing", "GM Depth", "GM Attack", "GM Release", "Jitter"],
    "Lofi": ["Rate", "Bits", "Lofi Mode", "FM Depth", "FM Attack", "FM Release"],
    "Distortion": ["Dist Mode", "Drive", "Tone", "Wet", "Dry"],
    "Gater": ["Smoothing", "Step Time", "Timing", "Steps"],
    "Delay": ["Time", "Timing", "Slew", "Spread", "Send", "Feedback", "Return"],
    "Shuffler": ["Timing", "Min Time", "Max Time", "Range", "Shuffle", "Repeat", "Reverse"]}
BLURB = {
    "Modulator": "Ring modulation with a stereo sine carrier", "Tape Stop": "Spin the audio down and back up",
    "Retrigger": "Beat repeats and rolls that speed up", "Reverser": "Ping-pong loops played backwards",
    "Stretcher": "Granular slow-down, 90s sampler style", "Lofi": "Bit-crush and sample-rate crunch",
    "Distortion": "Razor, Shape, Fold and Shift drive", "Gater": "16-step trance gate",
    "Delay": "Tempo delay with slew and stereo spread", "Shuffler": "Chops slices and replays them out of order"}

def hx(c, a=255): return "%02x%02x%02x%02x" % (a, c[0], c[1], c[2])
def font(sz, kind="bold"):
    f = {"bold": "DejaVuSans-Bold.ttf", "obl": "DejaVuSans-BoldOblique.ttf", "cond": "DejaVuSansCondensed-Bold.ttf"}[kind]
    return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/" + f, sz)
SS = 3
def save(img, name): img.save(os.path.join(OUT, name), optimize=True); return name

# ================================================================ artwork
def sparkle(d, x, y, r, col):
    pts = [(x, y - r), (x + r * 0.22, y - r * 0.22), (x + r, y), (x + r * 0.22, y + r * 0.22), (x, y + r), (x - r * 0.22, y + r * 0.22), (x - r, y), (x - r * 0.22, y - r * 0.22)]
    d.polygon(pts, fill=col)
def heart(d, x, y, s, col):
    rows = ["0110110", "1111111", "1111111", "0111110", "0011100", "0001000"]
    for j, row in enumerate(rows):
        for i, c in enumerate(row):
            if c == "1": d.rectangle([x + i * s, y + j * s, x + (i + 1) * s - 1, y + (j + 1) * s - 1], fill=col)

def scene(W=1280, H=628, seed=3):
    img = Image.new("RGBA", (W, H)); d = ImageDraw.Draw(img)
    stops = [(0.0, (255, 92, 214)), (0.45, (150, 90, 255)), (1.0, (70, 210, 255))]
    for x in range(W):
        for y in range(0, H, 4):
            t = (x / W) * 0.75 + (y / H) * 0.25
            for k in range(len(stops) - 1):
                if stops[k][0] <= t <= stops[k + 1][0]:
                    u = (t - stops[k][0]) / (stops[k + 1][0] - stops[k][0]); a, b = stops[k][1], stops[k + 1][1]
                    c = tuple(int(a[i] + (b[i] - a[i]) * u) for i in range(3)); break
            d.line([(x, y), (x, y + 3)], fill=c + (255,))
    # halftone dots
    dots = Image.new("RGBA", (W, H), (0, 0, 0, 0)); dd = ImageDraw.Draw(dots)
    for y in range(0, H, 14):
        for x in range((y // 14) % 2 * 7, W, 14):
            r = 1.0 + 2.6 * (0.5 + 0.5 * math.sin(x * 0.006 + y * 0.011))
            dd.ellipse([x - r, y - r, x + r, y + r], fill=(255, 255, 255, 40))
    img.alpha_composite(dots)
    rnd = random.Random(seed)
    fx = Image.new("RGBA", (W, H), (0, 0, 0, 0)); fd = ImageDraw.Draw(fx)
    for _ in range(46):
        sparkle(fd, rnd.randrange(W), rnd.randrange(H), rnd.choice([5, 7, 10, 14]), (255, 255, 255, rnd.randrange(120, 230)))
    for _ in range(10):
        heart(fd, rnd.randrange(W), rnd.randrange(H), rnd.choice([3, 4]), (255, 255, 255, 150))
    img.alpha_composite(fx.filter(ImageFilter.GaussianBlur(1.2))); img.alpha_composite(fx)
    return img

def bubble(img, box, title=None, col=PINK, r=18):
    x0, y0, x1, y1 = box
    sh = Image.new("RGBA", img.size, (0, 0, 0, 0)); ImageDraw.Draw(sh).rounded_rectangle((x0 + 3, y0 + 6, x1 + 3, y1 + 6), radius=r, fill=(40, 0, 70, 120))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(6)))
    lay = Image.new("RGBA", img.size, (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
    d.rounded_rectangle(box, radius=r, fill=(28, 10, 58, 228))
    d.rounded_rectangle((x0 + 4, y0 + 4, x1 - 4, y0 + 4 + min(30, (y1 - y0) // 4)), radius=r - 4, fill=(255, 255, 255, 22))
    d.rounded_rectangle(box, radius=r, outline=(255, 255, 255, 235), width=3)
    img.alpha_composite(lay)
    if title:
        d = ImageDraw.Draw(img)
        f = font(13, "bold"); tw = d.textlength(title, font=f)
        d.rounded_rectangle((x0 + 12, y0 - 9, x0 + 28 + tw, y0 + 11), radius=10, fill=col + (255,), outline=WHITE + (255,), width=2)
        d.text((x0 + 20, y0 + 1), title, font=f, fill=INK + (255,), anchor="lm")

def bubble_text(txt, size, fill_top=(255, 255, 255), fill_bot=PINK, stroke=INK, w=None, h=None):
    f = font(size, "bold")
    tmp = Image.new("L", (10, 10)); td = ImageDraw.Draw(tmp)
    bb = td.textbbox((0, 0), txt, font=f, stroke_width=size // 6)
    W = w or (bb[2] - bb[0] + 20); H = h or (bb[3] - bb[1] + 20)
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(out)
    org = (10 - bb[0], 10 - bb[1])
    d.text(org, txt, font=f, fill=stroke + (255,), stroke_width=size // 6, stroke_fill=stroke + (255,))
    mask = Image.new("L", (W, H), 0); ImageDraw.Draw(mask).text(org, txt, font=f, fill=255, stroke_width=size // 14, stroke_fill=255)
    grad = Image.new("RGBA", (W, H))
    gd = ImageDraw.Draw(grad)
    for y in range(H):
        t = y / H; c = tuple(int(fill_top[i] + (fill_bot[i] - fill_top[i]) * min(1, t * 1.3)) for i in range(3)); gd.line([(0, y), (W, y)], fill=c + (255,))
    out.paste(grad, (0, 0), mask)
    hl = Image.new("L", (W, H), 0); ImageDraw.Draw(hl).text((org[0], org[1] - size * 0.06), txt, font=f, fill=255)
    hl = Image.composite(hl, Image.new("L", (W, H), 0), Image.linear_gradient("L").rotate(180).resize((W, H)).point(lambda v: 255 if v > 150 else 0))
    out.paste(Image.new("RGBA", (W, H), (255, 255, 255, 110)), (0, 0), hl)
    return out

def logo():
    img = Image.new("RGBA", (420, 80), (0, 0, 0, 0))
    t = bubble_text("PIXEL POP", 46, (255, 255, 255), PINK)
    img.alpha_composite(t, (0, 0))
    d = ImageDraw.Draw(img)
    sparkle(d, 395, 18, 12, WHITE + (255,)); sparkle(d, 380, 46, 6, YEL + (255,))
    return img

def knob_bg(size):
    S = size * SS; img = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = S / 2
    for k in range(13):
        a = math.radians(135 + 270 * k / 12); r = S * 0.465
        col = [PINK, VIOLET, CYAN][k % 3]
        d.ellipse([c + math.cos(a) * r - S * 0.03, c + math.sin(a) * r - S * 0.03, c + math.cos(a) * r + S * 0.03, c + math.sin(a) * r + S * 0.03], fill=col + (255,))
    R = S * 0.37
    d.ellipse([c - R, c - R + S * 0.04, c + R, c + R + S * 0.04], fill=(30, 0, 60, 160))
    d.ellipse([c - R, c - R, c + R, c + R], fill=(255, 255, 255, 255))
    return img.resize((size, size), Image.LANCZOS)

def knob_fg(size):
    S = size * SS; img = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = S / 2; R = S * 0.33
    for i in range(40):
        t = i / 39; rr = R * (1 - t * 0.97)
        col = tuple(int(PINK[j] + (255 - PINK[j]) * t ** 1.6) for j in range(3))
        d.ellipse([c - rr, c - rr, c + rr, c + rr], fill=col + (255,))
    d.ellipse([c - R, c - R, c + R, c + R], outline=WHITE + (255,), width=SS * 2)
    d.rounded_rectangle([c - S * 0.03, c - R * 0.95, c + S * 0.03, c - R * 0.35], radius=S * 0.03, fill=INK + (255,))
    return img.resize((size, size), Image.LANCZOS)

def pill(on, w, h, col):
    S = SS; img = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    box = (2 * S, 2 * S, (w - 2) * S, (h - 2) * S); r = min(h, 20) * S // 2
    if on:
        gl = Image.new("RGBA", img.size, (0, 0, 0, 0)); ImageDraw.Draw(gl).rounded_rectangle(box, radius=r, fill=col + (220,))
        img.alpha_composite(gl.filter(ImageFilter.GaussianBlur(3 * S)))
        d.rounded_rectangle(box, radius=r, fill=col + (255,), outline=WHITE + (255,), width=2 * S)
        d.rounded_rectangle((box[0] + 4 * S, box[1] + 3 * S, box[2] - 4 * S, box[1] + max(4, (h - 4) // 3) * S), radius=r, fill=(255, 255, 255, 110))
    else:
        d.rounded_rectangle(box, radius=r, fill=(48, 22, 86, 255), outline=(150, 120, 210, 255), width=2 * S)
    return img.resize((w, h), Image.LANCZOS)

def marker(w, h):
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    d.polygon([(0, 0), (w * 0.55, 0), (0, h * 0.42)], fill=WHITE + (255,))
    return img

# ================================================================ JSON helpers
class O:
    def __init__(self, *pairs): self.pairs = list(pairs)
def cdumps(v):
    if isinstance(v, O): return "{" + ",".join("%s:%s" % (json.dumps(k), cdumps(x)) for k, x in v.pairs) + "}"
    if isinstance(v, list): return "[" + ",".join(cdumps(x) for x in v) + "]"
    if isinstance(v, float): return repr(v)
    return json.dumps(v)
def dumps(v, ind=0):
    sp = "  " * ind
    if isinstance(v, O):
        if not v.pairs: return "{}"
        return "{\n" + ",\n".join("%s  %s: %s" % (sp, json.dumps(k), dumps(x, ind + 1)) for k, x in v.pairs) + "\n" + sp + "}"
    if isinstance(v, list):
        if not v: return "[]"
        if all(not isinstance(x, (O, list)) for x in v): return "[" + ", ".join(dumps(x) for x in v) + "]"
        return "[\n" + ",\n".join(sp + "  " + dumps(x, ind + 1) for x in v) + "\n" + sp + "]"
    if isinstance(v, float): return repr(v)
    return json.dumps(v)
def bgd(colour="0"):
    return O(("version", 1), ("focussed", O(("version", 1), ("colour", colour), ("image", ""))), ("unfocussed", O(("version", 1), ("colour", colour), ("image", ""))))
def R(x, y, w, h): return "%d %d %d %d" % (x, y, w, h)
def bounds(rect, focus="No", show="Show", when="Always", inval=None):
    p = [("version", 2 if inval else 1), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", show), ("whenVisible", when), ("boundsType", "Absolute"), ("bounds", rect)]
    if inval: p.append(("additionalInvalidatingHandles", inval))
    return O(*p)
def entry(name, typ, data, rect, remap=None, focus="No", show="Show", when="Always", inval=None):
    return O(("version", 2), ("componentData", O(("version", 1), ("name", name), ("type", typ), ("data", data))),
             ("handle remapping", O(("version", 1), ("map", [O(("key", k), ("value", v)) for k, v in (remap or [])]))),
             ("bounds", bounds(rect, focus, show, when, inval)))
def comp(children, actions=None, bg=None, ignore=False):
    return O(("version", 2), ("actions", actions or []), ("backgroundData", bg or bgd()), ("ignoreMousePresses", ignore), ("disableCoarseDataWheel", False), ("componentsData", children))
def comp_repeat(children, n):
    return O(("version", 3), ("actions", []), ("backgroundData", bgd()), ("ignoreMousePresses", False), ("disableCoarseDataWheel", False), ("repeats", n), ("componentsData", children))
def step_row(lane, first):
    """32 step cells for one lane, built with repeats + {Increment} (keeps TUI.json small)."""
    cell = "cell%d" % lane
    if cell not in DEFS:
        DEFS[cell] = comp([entry("b", "Button", O(("version", 2), ("onImage", "step_%d_on.png" % lane), ("offImage", "step_off.png"), ("buttonId", 1),
                                                 ("numButtonsInGroup", 1), ("handleName", "Data"), ("gestureBehaviour", "Instant")), R(2, 0, CW - 4, LH - 6), focus="Yes", show="Hide"),
                           entry("m", "Image", image("step_mark_%d.png" % lane), R(2, 0, CW - 4, LH - 6), inval=["IndexedEnabling/1/3/Data"])])
    row = "row%d_%d" % (lane, first)
    if row not in DEFS:
        base = IDX["%s %d" % (SHORT[lane], first + 1)]
        DEFS[row] = comp_repeat([entry("c", cell, O(("version", 1), ("handleName", "Data")), R(0, 0, CW, LH - 6),
                                       remap=[("Data", "Parameter {Increment:Base=%d}" % base)], focus="Children")], 32)
    return row
def action(on, handler, handle="Data", extra=""): return O(("version", 1), ("onAction", on), ("handler", handler), ("handleName", handle), ("additionalData", extra))
def tstyle(size, colour, just="left verticallyCentred", fnt="Nexa", style="Bold", case="Original"):
    return O(("version", 1), ("font", O(("version", 1), ("name", fnt), ("style", style), ("height", float(size)))), ("colour", colour), ("justification", just), ("case", case))
def label(kind, size, colour, just="left verticallyCentred", text=None, handle="Data", fnt="Nexa", style="Bold", case="Original"):
    p = [("version", 1), ("textStyle", tstyle(size, colour, just, fnt, style, case)), ("type", kind), ("handleName", handle)]
    if kind == "Text": p.append(("text", text))
    return O(*p)
def image(img): return O(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", img))
def text(name, rect, txt, size=12, colour=DIM, just="horizontallyCentred verticallyCentred", inval=None, fnt="Nexa"):
    return entry(name, "Label", label("Text", size, hx(colour), just, text=txt, handle="Invalid", fnt=fnt, case="Upper Case"), rect, inval=inval)
FOCUS = O(("version", 1), ("backgroundColour", "1aff4fd8"), ("outlineColour", "ffffffff"), ("backgroundInset", 2.0), ("outlineThickness", 2.0))
STD = lambda ov: [action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", "Data", ov), action("Enter Pressed", "Show Overlay", "Data", ov)]

DEFS = {}
def knob_def(W, H, K, vsize):
    kx = (W - K) // 2
    kids = [entry("focus", "Focus", FOCUS, R(0, 0, W, H), when="WhenFocussed"),
            entry("halo", "HaloDisplay", O(("version", 1), ("lineWidth", 4.0), ("lineColour", hx(CYAN)), ("clipColour", hx(YEL)), ("style", "Circular"),
                                           ("handleName", "Data"), ("arcMin", -0.75), ("arcMax", 0.75)), R(kx + 1, 3, K - 2, K - 2)),
            entry("knob", "Knob", O(("version", 4), ("knobType", "RotatingImage"), ("foregroundImage", "knob_fg_%d.png" % K), ("backgroundImage", "knob_bg_%d.png" % K),
                                    ("imageScale", 1.0), ("dragOrientation", "Vertical"), ("handleName", "Data")), R(kx, 2, K, K)),
            entry("value", "Label", label("Value", vsize, hx(WHITE), "horizontallyCentred verticallyCentred", fnt="Titillium Web", style="SemiBold"), R(0, H - vsize - 6, W, vsize + 4))]
    return comp(kids, STD("knob overlay"))
def browse_def(w, h, size):
    kids = [entry("focus", "Focus", FOCUS, R(0, 0, w, h), when="WhenFocussed"),
            entry("val", "Knob", O(("version", 4), ("knobType", "ValueSlider"), ("textStyle", tstyle(size, hx(WHITE), "left verticallyCentred", "Titillium Web", "SemiBold")),
                                   ("dragOrientation", "Vertical"), ("handleName", "Data")), R(8, 0, w - 16, h))]
    return comp(kids, STD("knob overlay"))
def overlay_knob():
    data = O(("version", 2), ("version", 1), ("actions", [O(("version", 1), ("onAction", "Focus Lost"), ("handler", "Focus Lost"), ("handleName", "Focus Lost"), ("additionalData", ""))]),
             ("overlayType", "Knob With Header"), ("scaleType", "Linear"), ("polarityType", "Unipolar"), ("showMinusSign", True), ("handleName", "Data"))
    return comp([entry("overlay", "KnobOverlay", data, "0 0 1280 800", focus="Yes")], ignore=True)

BIG = (112, 120, 66, 15)     # w, h, knob, value text size
SMALL = (78, 94, 44, 13)
class Panel:
    n = 0
    def __init__(self, x, y, w, h, title, col=PINK):
        self.x, self.y, self.w, self.h, self.title, self.col = x, y, w, h, title, col
        self.kids = []; Panel.n += 1; self.name = "panel%d" % Panel.n
    def knob(self, x, y, pname, lab, size=BIG, inval=None):
        W, H, K, vs = size; key = "knob%d" % K
        DEFS.setdefault(key, knob_def(W, H, K, vs))
        self.kids.append(entry("k_" + pname, key, O(("version", 1), ("handleName", "Data")), R(x, y, W, H), remap=[("Data", P(pname))], focus="Yes", show="Hide", inval=inval))
        self.kids.append(text("l_" + pname, R(x - 4, y + K + 4, W + 8, 14), lab, 11 if size == BIG else 10, DIM, inval=inval))
    def grid(self, names, labels, cols=2, x0=6, y0=22, size=BIG):
        W, H = size[0], size[1]
        for i, (n, l) in enumerate(zip(names, labels)):
            if n: self.knob(x0 + (i % cols) * W, y0 + (i // cols) * H, n, l, size)
    def browse(self, x, y, w, h, pname, lab, size=18):
        key = "browse_%d_%d" % (w, h); DEFS.setdefault(key, browse_def(w, h, size))
        self.kids.append(text("t_" + pname, R(x + 8, y, w, 12), lab, 10, self.col, "left verticallyCentred"))
        self.kids.append(entry("b_" + pname, key, O(("version", 1), ("handleName", "Data")), R(x, y + 12, w, h), remap=[("Data", P(pname))], focus="Yes", show="Hide"))
    def toggle(self, x, y, w, h, pname, lab, col=PINK):
        img = "pill_%d_%d_%s" % (w, h, "%02x%02x%02x" % col)
        PILLS.add((w, h, col))
        self.kids.append(entry("t_" + pname, "Button", O(("version", 2), ("onImage", img + "_on.png"), ("offImage", "pill_%d_%d_off.png" % (w, h)), ("buttonId", 1),
                                                           ("numButtonsInGroup", 1), ("handleName", P(pname)), ("gestureBehaviour", "Instant")), R(x, y, w, h), focus="Yes"))
        self.kids.append(text("tl_" + pname, R(x, y, w, h), lab, 12, WHITE))
    def add(self, e): self.kids.append(e)
    def entry(self):
        DEFS[self.name] = comp(self.kids)
        return entry(self.name, self.name, O(("version", 1), ("handleName", "Data")), R(self.x, self.y, self.w, self.h), focus="Children")
    def qrect(self, pad=5): return R(self.x - pad, self.y - pad, self.w + 2 * pad, self.h + 2 * pad)
PILLS = set()

def page(tabname, fn, sub, panels, extras, qcols, bgname, seed, deco=None):
    bg = scene(seed=seed)
    for p in panels: bubble(bg, (p.x, p.y, p.x + p.w, p.y + p.h), p.title, p.col)
    if deco: deco(bg)
    save(bg.convert("RGB"), bgname)
    kids = [entry("bg", "Image", image(bgname), R(0, 0, 1280, 628))] + extras + [p.entry() for p in panels]
    tab = O(("version", 1), ("tabName", tabname), ("fnKeyIndex", fn), ("fnKeySubIndex", sub), ("componentDefinition", comp(kids, bg=bgd(hx(INK)))),
            ("qlinkBoundsData", [p.qrect() for p in panels]))
    q = {}
    for c in range(4):
        for r in range(4):
            n = qcols[c][r]; q[13 + c - 4 * r] = IDX[n] if n else -1
    qmap = O(("Tab", fn + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", O(*[("Q-Link %d" % n, q[n]) for n in range(1, 17)])))
    return tab, qmap

# ================================================================ pattern pages
GX, CW, LH, GY = 176, 34, 43, 136
def step_imgs():
    for l, col in enumerate(LANE_COL):
        save(pill(True, CW - 4, LH - 6, col), "step_%d_on.png" % l)
    save(pill(False, CW - 4, LH - 6, (0, 0, 0)), "step_off.png")
    for l, col in enumerate(LANE_COL):
        m = pill(True, CW - 4, LH - 6, col); m.alpha_composite(marker(CW - 4, LH - 6)); save(m, "step_mark_%d.png" % l)
    save(pill(True, CW - 4, 10, YEL), "play_on.png"); save(pill(False, CW - 4, 10, (0, 0, 0)), "play_off.png")

def grid_comp(name, first):
    kids = []
    for i in range(32):
        s = first + i
        kids.append(entry("ph%d" % i, "Indicator", O(("version", 1), ("onImage", "play_on.png"), ("offImage", "play_off.png"), ("indicatorId", s),
                                                    ("numIndicatorsInGroup", 64), ("handleName", P("Step"))), R(GX + i * CW + 2, 0, CW - 4, 10)))
    for l in range(11):
        y = 14 + l * LH
        kids.append(text("ln%d" % l, R(8, y + 2, 84, LH - 8), SHORT[l], 15, INK if l != 0 else INK, "horizontallyCentred verticallyCentred"))
        PILLS.add((40, 34, LANE_COL[l]))
        kids.append(entry("mute%d" % l, "Button", O(("version", 2), ("onImage", "pill_40_34_%02x%02x%02x_on.png" % (255, 70, 90)), ("offImage", "pill_40_34_off.png"), ("buttonId", 1),
                                                   ("numButtonsInGroup", 1), ("handleName", P("Mute " + SHORT[l])), ("gestureBehaviour", "Instant")), R(94, y + 2, 40, 34), focus="Yes"))
        kids.append(text("mt%d" % l, R(94, y + 2, 40, 34), "M", 13, WHITE))
        kids.append(entry("dice%d" % l, "Button", O(("version", 2), ("onImage", "pill_40_34_%02x%02x%02x_on.png" % LANE_COL[l]), ("offImage", "pill_40_34_off.png"), ("buttonId", 1),
                                                   ("numButtonsInGroup", 1), ("handleName", P("Dice " + SHORT[l])), ("gestureBehaviour", "Instant")), R(134, y + 2, 40, 34), focus="Yes"))
        kids.append(text("dt%d" % l, R(134, y + 2, 40, 34), "?", 15, WHITE))
        kids.append(entry("row%d" % l, step_row(l, first), O(("version", 1), ("handleName", "Data")), R(GX, y + 3, 32 * CW, LH - 6), focus="Children"))
    DEFS[name] = comp(kids)
    return entry(name, name, O(("version", 1), ("handleName", "Data")), R(0, GY - 14, 1280, 14 + 11 * LH), focus="Children")

def lane_deco(first):
    def f(bg):
        d = ImageDraw.Draw(bg, "RGBA")
        d.rounded_rectangle((4, GY - 18, 1276, GY + 11 * LH + 4), radius=16, fill=(28, 10, 58, 210), outline=(255, 255, 255, 230), width=3)
        for l in range(11):
            y = GY + l * LH
            d.rounded_rectangle((10, y + 3, 90, y + LH - 4), radius=12, fill=LANE_COL[l] + (255,), outline=WHITE + (255,), width=2)
        for i in range(0, 33, 4):
            x = GX + i * CW
            d.line([(x, GY - 4), (x, GY + 11 * LH)], fill=(255, 255, 255, 70 if i % 16 else 140), width=2)
        for i in range(32):
            if i % 4 == 0: d.text((GX + i * CW + 4, GY - 16), str(first + i + 1), font=font(10), fill=(255, 255, 255, 200))
    return f

def tab_pattern(sub):
    first = sub * 32
    SM = (78, 92, 40, 12)
    a = Panel(8, 18, 362, 92, "PRESET", PINK)
    a.browse(6, 10, 350, 30, "Bank", "BANK", 16)
    a.browse(6, 50, 350, 30, "Program", "PROGRAM", 16)
    b = Panel(382, 18, 324, 92, "TIME", CYAN)
    b.grid(["Beats", "Divisions", "Swing", "Trigger"], ["BEATS", "DIVS", "SWING", "TRIGGER"], cols=4, x0=4, y0=0, size=SM)
    c = Panel(718, 18, 286, 92, "DICE", YEL)
    c.toggle(8, 14, 132, 30, "Rand Scene", "SCENE ?", PINK); c.toggle(146, 14, 132, 30, "Rand Pattern", "PATTERN ?", CYAN)
    c.toggle(8, 52, 132, 30, "Mutate", "MUTATE", VIOLET); c.toggle(146, 52, 132, 30, "Clear", "CLEAR", (255, 70, 90))
    d = Panel(1016, 18, 256, 92, "OUT", LIME)
    d.grid(["Mix", "Volume", "Seed"], ["MIX", "VOLUME", "SEED"], cols=3, x0=6, y0=0, size=SM)
    grid = grid_comp("grid%d" % sub, first)
    return page("STEPS %d-%d" % (first + 1, first + 32), 0, sub, [a, b, c, d], [grid],
                [["Bank", "Program", "Mix", "Volume"], ["Beats", "Divisions", "Swing", "Trigger"], ["Rand Scene", "Rand Pattern", "Mutate", "Clear"], ["Mix", "Volume", "Seed", "Pan"]],
                "bg_steps%d.png" % sub, 10 + sub, lane_deco(first))

# ================================================================ module pages
def lane_strip(name, lane, y):
    kids = [text("lst", R(22, 0, 150, 46), SHORT[lane] + "  STEPS", 13, WHITE, "left verticallyCentred")]
    kids.append(entry("row", step_row(lane, 0), O(("version", 1), ("handleName", "Data")), R(GX, 4, 32 * CW, LH - 6), focus="Children"))
    for i in range(32):
        kids.append(entry("p%d" % i, "Indicator", O(("version", 1), ("onImage", "play_on.png"), ("offImage", "play_off.png"), ("indicatorId", i),
                                                   ("numIndicatorsInGroup", 64), ("handleName", P("Step"))), R(GX + i * CW + 2, LH + 1, CW - 4, 10)))
    DEFS[name] = comp(kids)
    return entry(name, name, O(("version", 1), ("handleName", "Data")), R(0, y, 1272, LH + 12), focus="Children")

def module_deco(lane):
    def f(bg):
        d = ImageDraw.Draw(bg, "RGBA")
        bg.alpha_composite(bubble_text(MODS[lane].upper(), 34, (255, 255, 255), LANE_COL[lane]), (12, 4))
        d.rounded_rectangle((8, 520, 1272, 620), radius=16, fill=(28, 10, 58, 210), outline=(255, 255, 255, 230), width=3)
        for i in range(0, 33, 4):
            x = GX + i * CW; d.line([(x, 528), (x, 572)], fill=(255, 255, 255, 80), width=2)
    return f

def tab_module(lane, fn, sub):
    mn = MODS[lane]; col = LANE_COL[lane]
    a = Panel(16, 84, 248, 268 + 2, "MIXER", col)
    a.grid([mn + " Mix", mn + " Volume", mn + " Pan", mn + " Weight"], ["MIX", "VOLUME", "PAN", "RANDOM WEIGHT"])
    b = Panel(278, 84, 248, 270, "FILTER", CYAN)
    b.grid([mn + " Filter", mn + " Cutoff", mn + " Q", None], ["TYPE", "CUTOFF", "Q", ""])
    b.toggle(132, 160, 100, 34, "Mute " + SHORT[lane], "MUTE", (255, 70, 90)); b.toggle(132, 204, 100, 34, "Dice " + SHORT[lane], "DICE", YEL)
    slots = SLOTS[mn]
    c = Panel(540, 84, 248, 270, "SOUND", col)
    c.grid([mn + " " + s for s in slots[:4]], [s.upper() for s in slots[:4]])
    d = Panel(802, 84, 470, 270, "MORE" if lane != 8 else "GATE STEPS", VIOLET)
    extra = slots[4:]
    if lane == 8:
        for i in range(16):
            d.add(entry("g%d" % i, "Slider", O(("version", 2), ("sliderType", "ColourBar"), ("direction", "Vertical"), ("backgroundColour", "ff301660"),
                                                ("outlineColour", "ffffffff"), ("valueColour", hx(col)), ("isBipolar", False), ("handleName", P("Gate Step %d" % (i + 1)))),
                                R(12 + i * 28, 30, 24, 200), focus="Yes", show="Hide"))
            d.add(text("gn%d" % i, R(12 + i * 28, 234, 24, 14), str(i + 1), 9, DIM))
        qd = ["Gate Step 1", "Gate Step 2", "Gate Step 3", "Gate Step 4"]
    else:
        names = [mn + " " + s for s in extra]
        d.grid(names, [s.upper() for s in extra], cols=4, x0=10)
        d.add(text("blurb", R(14, 22 + (BIG[1] if names else 0) + 10, 440, 60), BLURB[mn], 13, WHITE, "left verticallyCentred", fnt="Titillium Web"))
        qd = (names + ["Mute " + SHORT[lane], "Dice " + SHORT[lane], "Volume", "Mix"])[:4]
    strip = lane_strip("strip%d" % lane, lane, 528)
    qc = [mn + " " + s for s in slots[:4]] + [None] * (4 - len(slots[:4]))
    return page(SHORT[lane], fn, sub, [a, b, c, d], [strip],
                [[mn + " Mix", mn + " Volume", mn + " Pan", mn + " Weight"], [mn + " Filter", mn + " Cutoff", mn + " Q", "Mute " + SHORT[lane]], qc, qd],
                "bg_%s.png" % SHORT[lane].lower(), 20 + lane, module_deco(lane))

# ================================================================ master + randomizer
def tab_master():
    a = Panel(16, 96, 520, 270, "GLITCH 2 LIBRARY", PINK)
    a.browse(10, 20, 500, 50, "Bank", "BANK  (.G2BNK)", 22)
    a.browse(10, 96, 500, 50, "Program", "PROGRAM", 22)
    a.add(entry("loaded", "Label", label("Value", 18, hx(YEL), "left verticallyCentred", handle=P("Loaded"), fnt="Titillium Web", style="SemiBold"), R(18, 166, 490, 28)))
    a.add(text("hint", R(18, 200, 490, 40), "Put Glitch2_Presets on your MPC drive", 12, DIM, "left verticallyCentred", fnt="Titillium Web"))
    b = Panel(550, 96, 248, 270, "TIMING", CYAN)
    b.grid(["Trigger", "Beats", "Divisions", "Swing"], ["TRIGGER", "BEATS", "DIVISIONS", "SWING"])
    c = Panel(812, 96, 210, 270, "DICE", YEL)
    c.toggle(14, 26, 182, 40, "Rand Scene", "RANDOM SCENE", PINK); c.toggle(14, 76, 182, 40, "Rand Pattern", "RANDOM PATTERN", CYAN)
    c.toggle(14, 126, 182, 40, "Mutate", "MUTATE", VIOLET); c.toggle(14, 176, 182, 40, "Clear", "CLEAR STEPS", (255, 70, 90))
    d = Panel(1036, 96, 236, 270, "OUTPUT", LIME)
    d.grid(["Mix", "Volume", "Pan", None], ["MIX", "VOLUME", "PAN", ""], x0=6)
    d.toggle(124, 160, 100, 34, "Soft Clip", "SOFT CLIP", LIME); d.toggle(124, 206, 100, 34, "Loop", "LOOP", CYAN)
    def deco(bg):
        bg.alpha_composite(logo(), (14, 8))
        d2 = ImageDraw.Draw(bg)
        d2.text((450, 52), "ECHOSCAPE  ·  STEP-SEQUENCED GLITCH FX", font=font(14), fill=WHITE + (255,), anchor="lm")
        bubble(bg, (16, 384, 1272, 620), None, PINK)
        for i, l in enumerate(range(1, 11)):
            x = 40 + (i % 5) * 246; y = 398 + (i // 5) * 108
            ImageDraw.Draw(bg).rounded_rectangle((x, y, x + 220, y + 80), radius=16, fill=LANE_COL[l] + (255,), outline=WHITE + (255,), width=3)
            ImageDraw.Draw(bg).text((x + 110, y + 28), MODS[l].upper(), font=font(16), fill=INK + (255,), anchor="mm")
            words, lines, cur = BLURB[MODS[l]].split(), [], ""
            for wd in words:
                if len(cur) + len(wd) > 26: lines.append(cur); cur = wd
                else: cur = (cur + " " + wd).strip()
            lines.append(cur)
            for k, ln in enumerate(lines[:2]):
                ImageDraw.Draw(bg).text((x + 110, y + 50 + k * 13), ln, font=font(11, "cond"), fill=INK + (230,), anchor="mm")
    return page("PRESETS", 3, 0, [a, b, c, d], [],
                [["Bank", "Program", "Mix", "Volume"], ["Trigger", "Beats", "Divisions", "Swing"], ["Rand Scene", "Rand Pattern", "Mutate", "Clear"], ["Mix", "Volume", "Pan", "Soft Clip"]],
                "bg_master.png", 40, deco)

def tab_random():
    SM = (96, 112, 54, 13)
    w = [m + " Weight" for m in MODS[1:]]
    a = Panel(16, 84, 412, 270, "RANDOMIZER WEIGHTS", LANE_COL[0])
    for i in range(8):
        a.knob(8 + (i % 4) * 100, 22 + (i // 4) * 120, w[i], SHORT[i + 1], SM)
    b = Panel(442, 84, 212, 270, "MORE WEIGHTS", PINK)
    b.knob(8, 22, w[8], SHORT[9], SM); b.knob(108, 22, w[9], SHORT[10], SM)
    b.knob(8, 142, "Seed", "SEED", SM)
    b.toggle(110, 170, 92, 34, "Dice RND", "DICE", YEL)
    c = Panel(668, 84, 300, 270, "CHAIN ORDER 1-5", CYAN)
    for i in range(5): c.browse(8, 18 + i * 48, 284, 26, "Order %d" % (i + 1), "SLOT %d" % (i + 1), 15)
    d = Panel(982, 84, 290, 270, "CHAIN ORDER 6-10", VIOLET)
    for i in range(5): d.browse(8, 18 + i * 48, 274, 26, "Order %d" % (i + 6), "SLOT %d" % (i + 6), 15)
    strip = lane_strip("stripRnd", 0, 528)
    return page("RANDOM", 3, 1, [a, b, c, d], [strip],
                [w[0:4], w[4:8], [w[8], w[9], "Seed", "Dice RND"], ["Order 1", "Order 2", "Order 3", "Order 4"]], "bg_random.png", 41, module_deco(0))

# ================================================================ main
def main():
    for K in (66, 44, 40, 54):
        save(knob_bg(K), "knob_bg_%d.png" % K); save(knob_fg(K), "knob_fg_%d.png" % K)
    step_imgs()
    DEFS["knob overlay"] = overlay_knob()
    tabs, qmaps = [], []
    for t, q in [tab_pattern(0), tab_pattern(1)] + [tab_module(l, 1, l - 1) for l in range(1, 6)] + [tab_module(l, 2, l - 6) for l in range(6, 11)] + [tab_master(), tab_random()]:
        tabs.append(t); qmaps.append(q)
    for (w, h, col) in sorted(PILLS):
        save(pill(True, w, h, col), "pill_%d_%d_%02x%02x%02x_on.png" % (w, h, col[0], col[1], col[2])); save(pill(False, w, h, (0, 0, 0)), "pill_%d_%d_off.png" % (w, h))
    save(pill(True, 40, 34, (255, 70, 90)), "pill_40_34_ff465a_on.png")
    repl = []
    for p in PARAMS:
        n = p["name"]
        real = n.endswith(" Filter") or n.endswith(" Timing") or n.endswith("Play Mode") or n.endswith("Lofi Mode") or n.endswith("Dist Mode") or n == "Trigger" or n.startswith("Order ")
        if p["kind"] == "bool": repl.append(O(("key", "Parameter %d" % p["index"]), ("value", ["Off", "On"])))
        elif real and p["choices"]: repl.append(O(("key", "Parameter %d" % p["index"]), ("value", p["choices"])))
    defs = [O(("key", k), ("value", v)) for k, v in DEFS.items()]
    tui = O(("pageData", O(("version", 1), ("componentDefinitions", O(("version", 2), ("importFiles", []), ("localComponentDefinitions", defs))),
                           ("replacementStrings", repl), ("info", O(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))
    open(os.path.join(OUT, "TUI.json"), "w").write(cdumps(tui) + "\n")
    prog = ["Mix", "Volume", "Rand Pattern", "Mutate", "Retrigger Mix", "Tape Stop Mix", "Shuffler Mix", "Delay Mix",
            "Beats", "Divisions", "Swing", "Seed", "Bank", "Program", "Rand Scene", "Trigger"]
    ql = O(("version", 4), ("info", O(("version", 1), ("type", "CompleteDescription"))), ("Screen Mode Q-Links", O(("version", 4), ("map", qmaps))),
           ("Program Mode Q-Links", O(*[("Q-Link %d" % (n + 1), IDX[prog[n]]) for n in range(16)])))
    open(os.path.join(OUT, "Q-Links.json"), "w").write(dumps(ql) + "\n")
    print("skin written:", len(tabs), "tabs,", len(DEFS), "components")

if __name__ == "__main__":
    main()
