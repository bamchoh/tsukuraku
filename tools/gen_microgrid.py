#!/usr/bin/env python3
"""Writes projects/microgrid: AURORA MICROGRID, a 1920x1080 demo of a small island power grid.

Wind turbines turn with the wind, sparks run along the lines the power flows on, the battery charges and
discharges, the grid takes the rest. In AUTO a day passes in 3 minutes and tells its story by itself (sunrise,
an afternoon storm that cuts the turbines out, the evening peak, the REPORT screen at night); a touch makes it
manual (NIGHT, STORM), 45 s without one brings AUTO back. A turbine or the battery opens its details. English,
Japanese and Chinese. The values come from one script (scripts/microgrid.lua) and `simulation` (no device).
The pictures, the font (the characters used, from Noto Sans JP / SC; needs fontTools), the screens and
project.json are all written here (needs Pillow).

    python tools/gen_microgrid.py
"""
import json, math, os
from PIL import Image, ImageDraw

P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'projects', 'microgrid')
out = os.path.join(P, 'assets')
os.makedirs(out, exist_ok=True)
os.makedirs(os.path.join(P, 'screens'), exist_ok=True)
S = 4  # pictures are drawn 4 times larger and scaled down (smooth edges)
# The screen is laid out on a 1280x720 grid below and written K times larger: 1920x1080 (Full HD).
# Coordinates and sizes are multiplied, fonts go to the nearest size the runtime has, the pictures
# are drawn at the size they are shown (an enlarged picture would have jagged edges).
K = 1.5

# ---------------- pictures ----------------

def blades(size, name):
    W = size * S
    im = Image.new('RGBA', (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = W / 2
    R = W / 2 - 2 * S
    for k in range(3):
        a = math.radians(-90 + k * 120)
        # a slim blade: wide near the hub, a point at the tip, slightly swept
        pts = []
        for t, wdt in [(0.10, 0.075), (0.35, 0.085), (0.70, 0.05), (1.0, 0.012)]:
            r = R * t
            off = wdt * R
            px, py = c + r * math.cos(a), c + r * math.sin(a)
            nx, ny = -math.sin(a), math.cos(a)
            pts.append((px + nx * off * 1.0, py + ny * off * 1.0, px - nx * off * 0.35, py - ny * off * 0.35))
        poly = [(p[0], p[1]) for p in pts] + [(p[2], p[3]) for p in reversed(pts)]
        d.polygon(poly, fill=(255, 255, 255, 255))
    hr = R * 0.11
    d.ellipse((c - hr, c - hr, c + hr, c + hr), fill=(255, 255, 255, 255))
    im = im.resize((size, size), Image.LANCZOS)
    im.save(os.path.join(out, name))

def sun(size, name):
    W = size * S
    im = Image.new('RGBA', (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = W / 2
    r0 = W * 0.22
    d.ellipse((c - r0, c - r0, c + r0, c + r0), fill=(255, 255, 255, 255))
    for k in range(12):
        a = math.radians(k * 30)
        r1, r2, w = W * 0.30, W * (0.47 if k % 2 == 0 else 0.41), W * 0.035
        x1, y1, x2, y2 = c + r1 * math.cos(a), c + r1 * math.sin(a), c + r2 * math.cos(a), c + r2 * math.sin(a)
        nx, ny = -math.sin(a) * w, math.cos(a) * w
        d.polygon([(x1 + nx, y1 + ny), (x2, y2), (x1 - nx, y1 - ny)], fill=(255, 255, 255, 255))
    im.resize((size, size), Image.LANCZOS).save(os.path.join(out, name))

def moon(size, name):
    W = size * S
    im = Image.new('RGBA', (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r = W * 0.36
    c = W / 2
    d.ellipse((c - r, c - r, c + r, c + r), fill=(255, 255, 255, 255))
    d.ellipse((c - r + W * 0.20, c - r - W * 0.10, c + r + W * 0.20, c + r - W * 0.10), fill=(0, 0, 0, 0))
    im.resize((size, size), Image.LANCZOS).save(os.path.join(out, name))

def glow(size, name):
    # a soft round glow for the flow dots: white, transparent edge
    W = size * S
    im = Image.new('RGBA', (W, W), (0, 0, 0, 0))
    px = im.load()
    c = (W - 1) / 2
    for y in range(W):
        for x in range(W):
            r = math.hypot(x - c, y - c) / (W / 2)
            a = 1.0 if r < 0.32 else max(0.0, 1 - (r - 0.32) / 0.68) ** 2
            px[x, y] = (255, 255, 255, int(255 * a))
    im.resize((size, size), Image.LANCZOS).save(os.path.join(out, name))

px = lambda v: round(v * K)
blades(px(104), 'rotor_l.png')
blades(px(88), 'rotor_m.png')
blades(px(72), 'rotor_s.png')
sun(px(72), 'sun.png')
moon(px(72), 'moon.png')
glow(px(18), 'spark.png')

def new(size):
    W = size * S
    return W, Image.new('RGBA', (W, W), (0, 0, 0, 0))
def save(im, size, name):
    im.resize((size, size), Image.LANCZOS).save(os.path.join(out, name))
WH = (255, 255, 255, 255)

def battery(size=48):
    W, im = new(size); d = ImageDraw.Draw(im); u = W / 48
    d.rounded_rectangle((8*u, 13*u, 38*u, 35*u), radius=4*u, outline=WH, width=int(3*u))
    d.rectangle((38*u, 19*u, 42*u, 29*u), fill=WH)
    for i in range(3):
        d.rectangle(((12 + i*8.5)*u, 17*u, (18 + i*8.5)*u, 31*u), fill=WH)
    save(im, size, 'battery.png')

def bolt(size=48):
    W, im = new(size); d = ImageDraw.Draw(im); u = W / 48
    d.polygon([(27*u, 4*u), (11*u, 27*u), (22*u, 27*u), (19*u, 44*u), (37*u, 19*u), (26*u, 19*u), (30*u, 4*u)], fill=WH)
    save(im, size, 'bolt.png')

def pylon(size=48):
    W, im = new(size); d = ImageDraw.Draw(im); u = W / 48; w = int(2.6*u)
    L = lambda a, b, c, e: d.line((a*u, b*u, c*u, e*u), fill=WH, width=w)
    L(24, 4, 12, 44); L(24, 4, 36, 44)
    L(8, 14, 40, 14); L(11, 22, 37, 22)
    L(18, 24, 30, 34); L(30, 24, 18, 34); L(16, 34, 32, 34)
    save(im, size, 'pylon.png')

def city(size=48):
    W, im = new(size); d = ImageDraw.Draw(im); u = W / 48
    blocks = [(4, 24, 13, 44), (14, 12, 24, 44), (25, 18, 34, 44), (35, 28, 44, 44)]
    for (a, b, c, e) in blocks:
        d.rectangle((a*u, b*u, c*u, e*u), fill=WH)
    # windows cut out
    for (a, b, c, e) in blocks:
        y = b + 4
        while y < e - 3:
            x = a + 2
            while x < c - 2:
                d.rectangle((x*u, y*u, (x+2)*u, (y+2)*u), fill=(0, 0, 0, 0))
                x += 4
            y += 5
    d.line((19*u, 12*u, 19*u, 5*u), fill=WH, width=int(2*u))
    save(im, size, 'city.png')

def wind(size=48):
    W, im = new(size); d = ImageDraw.Draw(im); u = W / 48; w = int(3*u)
    d.line((4*u, 16*u, 30*u, 16*u), fill=WH, width=w)
    d.arc((26*u, 6*u, 40*u, 20*u), start=-180, end=90, fill=WH, width=w)
    d.line((4*u, 26*u, 38*u, 26*u), fill=WH, width=w)
    d.arc((32*u, 20*u, 44*u, 32*u), start=-120, end=90, fill=WH, width=w)
    d.line((8*u, 36*u, 26*u, 36*u), fill=WH, width=w)
    d.arc((20*u, 30*u, 34*u, 44*u), start=-90, end=180, fill=WH, width=w)
    save(im, size, 'wind.png')

for f in (battery, bolt, pylon, city, wind): f(px(48))

def warning(size=48):
    W, im = new(size); d = ImageDraw.Draw(im); u = W / 48
    d.polygon([(24*u, 4*u), (45*u, 42*u), (3*u, 42*u)], fill=WH)
    d.rounded_rectangle((21.5*u, 15*u, 26.5*u, 31*u), radius=2*u, fill=(0, 0, 0, 0))
    d.ellipse((21.5*u, 34*u, 26.5*u, 39*u), fill=(0, 0, 0, 0))
    save(im, size, 'warning.png')

def rain(w, h):
    # one streak of rain: transparent at the top, brighter at the bottom
    im = Image.new('RGBA', (w * S, h * S), (0, 0, 0, 0)); px_ = im.load()
    for y in range(h * S):
        a = int(200 * (y / (h * S)) ** 1.5)
        for x in range(w * S):
            edge = 1 - abs(x - (w * S - 1) / 2) / (w * S / 2)
            px_[x, y] = (255, 255, 255, int(a * max(0, edge)))
    im.resize((w, h), Image.LANCZOS).save(os.path.join(out, 'rain.png'))

warning(px(48)); rain(px(3), px(60))

# ---------------- fonts ----------------
# One font for English, Japanese and Chinese: the characters the texts use, Japanese ones from
# Noto Sans JP (the demo's subset), the Chinese ones it lacks from Noto Sans SC (the designer's
# subset), both turned into TrueType outlines and merged (the runtime takes one font file).
ROOT = os.path.normpath(os.path.join(P, '..', '..'))
FONT_JP = os.path.join(ROOT, 'projects', 'demo', 'assets', 'fonts', 'NotoSansJP-subset.otf')
FONT_SC = os.path.join(ROOT, 'tools', 'designer', 'fonts', 'NotoSansSC-subset.otf')

def make_font(ja, zh, dst):
    from fontTools import subset
    from fontTools.ttLib import TTFont, newTable
    from fontTools.merge import Merger
    from fontTools.pens.cu2quPen import Cu2QuPen
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    import io, tempfile
    latin = ''.join(chr(c) for c in range(0x20, 0x7f)) + '°±·×–—…•'
    def sub(path, text):
        f = TTFont(path); o = subset.Options(); o.name_IDs = ['*']; o.notdef_outline = True; o.layout_features = ['*']
        s = subset.Subsetter(o); s.populate(text=text); s.subset(f); return f
    def to_ttf(f):
        order = f.getGlyphOrder(); gs = f.getGlyphSet()
        glyf = newTable('glyf'); glyf.glyphs = {}; glyf.glyphOrder = order
        for name in order:
            pen = TTGlyphPen(gs); gs[name].draw(Cu2QuPen(pen, 1.0, reverse_direction=True)); glyf.glyphs[name] = pen.glyph()
        f['glyf'] = glyf; f['loca'] = newTable('loca')
        for t in ('CFF ', 'VORG'):
            if t in f: del f[t]
        mp = f['maxp']; mp.tableVersion = 0x00010000
        for k in ('maxPoints', 'maxContours', 'maxCompositePoints', 'maxCompositeContours', 'maxTwilightPoints', 'maxStorage', 'maxFunctionDefs',
                  'maxInstructionDefs', 'maxStackElements', 'maxSizeOfInstructions', 'maxComponentElements', 'maxComponentDepth'):
            setattr(mp, k, 0)
        mp.maxZones = 1
        f['head'].indexToLocFormat = 0; f['head'].glyphDataFormat = 0
        post = f['post']; post.formatType = 2.0; post.extraNames = []; post.mapping = {}; post.glyphOrder = order
        f.sfntVersion = '\x00\x01\x00\x00'
        return f
    tmp = tempfile.mkdtemp()
    a = os.path.join(tmp, 'a.ttf'); b = os.path.join(tmp, 'b.ttf')
    to_ttf(sub(FONT_JP, latin + ja)).save(a)
    have = set(TTFont(a).getBestCmap())
    rest = ''.join(sorted(set(c for c in zh if ord(c) > 0x7f and ord(c) not in have)))
    to_ttf(sub(FONT_SC, rest or '中')).save(b)
    Merger().merge([a, b]).save(dst)
    cm = TTFont(dst).getBestCmap()
    missing = sorted(set(c for c in latin + ja + zh if c.strip() and ord(c) not in cm))
    if missing: raise SystemExit('the font lacks: ' + ''.join(missing))

# ---------------- colours ----------------
BG, CARD, EDGE = '#060d17', '#0d1826', '#1d3049'
DIM, TXT = '#7f97ad', '#e6f1fb'
CYAN, SUN, VIOLET, TEAL, SKY = '#4dd0e1', '#ffca28', '#b388ff', '#4db6ac', '#90caf9'
RED, GREEN, AMBER = '#ef5350', '#66bb6a', '#ffa726'

# ---------------- texts (en / ja / zh) ----------------
TEXTS = {}
def T(key, en, ja, zh):
    TEXTS[key] = {"en": en, "ja": ja, "zh": zh}
    return '@' + key
STATE_WIND = {"0": T('calm', 'CALM', '無風', '无风'), "1": T('generating', 'GENERATING', '発電中', '发电中'), "2": T('cutout', 'STORM CUT-OUT', '暴風停止', '暴风停机')}
STATE_BATT = {"0": T('standby', 'STANDBY', '待機', '待机'), "1": T('charging', 'CHARGING', '充電中', '充电中'), "2": T('discharging', 'DISCHARGING', '放電中', '放电中')}
STATE_GRID = {"0": T('balanced', 'BALANCED', '均衡', '平衡'), "1": T('export', 'EXPORT', '売電', '送出'), "2": T('import', 'IMPORT', '買電', '购入')}

def card(x, y, w, h, children, extra=None):
    c = {"type": "panel", "x": x, "y": y, "w": w, "h": h, "scrollable": False,
         "style": {"bg_color": CARD, "bg_grad_color": "#0a131f", "bg_grad_dir": "ver", "border_color": EDGE, "border_width": 1,
                   "radius": 14, "pad": 16, "shadow_width": 28, "shadow_color": "#000000", "shadow_opa": 140},
         "children": children}
    if extra: c.update(extra)
    return c
def cap(text, x=0, y=0, **kw):
    d = {"type": "label", "x": x, "y": y, "text": text, "style": {"font": 14, "text_color": DIM, "text_letter_space": 2}}
    d.update(kw); return d
def val(tag, fmt, x, y, font=32, color=TXT, **kw):
    d = {"type": "label", "x": x, "y": y, "bind": {"text": {"tag": tag, "format": fmt}}, "style": {"font": font, "text_color": color}}
    d.update(kw); return d
TOUCH = {"action": "set", "tag": "touched", "value": True}       # every touch: the demo goes manual for a while

# ---------------- background, header, rain (both screens) ----------------
def sky():
    # the screen's background follows the hour of the day: night, dawn / dusk, day
    return {"type": "panel", "x": 0, "y": 0, "w": 1280, "h": 720, "scrollable": False, "clickable": False,
            "style": {"bg_color": "#0b2236", "bg_grad_color": "#050b14", "bg_grad_dir": "ver", "radius": 0, "border_width": 0, "pad": 0},
            "bind": {"bg_color": {"tag": "sky", "map": {"0": "#03070f", "1": "#21183d", "2": "#0c2741"}}}}
BTN = {"bg_color": "#16263a", "border_color": EDGE, "border_width": 1, "radius": 10, "shadow_width": 0}
def header(active):
    tab = lambda key, en, ja, zh, x, scr: {"type": "button", "x": x, "y": 16, "w": 104, "h": 48, "text": T(key, en, ja, zh),
        "style": dict(BTN, **({"bg_color": "#123a4a", "border_color": CYAN} if scr == active else {})),
        "style_label": {"font": 16, "text_letter_space": 1, "text_color": TXT if scr == active else DIM},
        "on_click": [TOUCH] + ([] if scr == active else [{"action": "goto", "screen": scr, "anim": "fade"}])}
    return [
        {"type": "image", "x": 16, "y": 22, "src": "assets/bolt.png", "zoom": 0.75, "style": {"image_recolor": CYAN}},
        {"type": "label", "x": 60, "y": 16, "text": "AURORA MICROGRID", "style": {"font": 28, "text_color": TXT, "text_letter_space": 3}},
        {"type": "label", "x": 62, "y": 52, "text": T('sim', 'SIMULATION', 'シミュレーション', '模拟运行'), "bind": {"visible": "sys.sim.active"},
         "style": {"font": 12, "text_color": "#f5b942", "text_letter_space": 2}},
        # the clock of the simulated day
        val("clock", "%s", 446, 14, 32, TXT),
        {"type": "label", "x": 448, "y": 52, "bind": {"text": {"tag": "day", "format": "DAY %d"}}, "style": {"font": 12, "text_color": DIM, "text_letter_space": 2}},
        tab('live', 'LIVE', 'ライブ', '实时', 572, 'grid'), tab('report', 'REPORT', '記録', '报告', 684, 'report'),
        {"type": "button", "x": 808, "y": 16, "w": 96, "h": 48, "text": T('lang_name', 'EN', '日本語', '中文'),
         "style": BTN, "style_label": {"font": 16},
         "on_click": [TOUCH, {"action": "language", "lang": "next"}]},
        {"type": "button", "x": 912, "y": 16, "w": 112, "h": 48, "text": T('auto', 'AUTO', '自動', '自动'), "checkable": True, "bind": {"checked": "auto"},
         "style": BTN, "style_checked": {"bg_color": "#0f4c45", "border_color": TEAL}, "style_label": {"font": 16, "text_letter_space": 2}},
        {"type": "button", "x": 1032, "y": 16, "w": 112, "h": 48, "text": T('night', 'NIGHT', '夜', '夜间'), "checkable": True, "bind": {"checked": "night"},
         "style": BTN, "style_checked": {"bg_color": "#283593", "border_color": "#7986cb"}, "style_label": {"font": 16, "text_letter_space": 2},
         "on_click": [TOUCH]},
        {"type": "button", "x": 1152, "y": 16, "w": 112, "h": 48, "text": T('storm', 'STORM', '嵐', '风暴'), "checkable": True, "bind": {"checked": "storm"},
         "style": BTN, "style_checked": {"bg_color": "#4a148c", "border_color": "#ba68c8"}, "style_label": {"font": 16, "text_letter_space": 2},
         "on_click": [TOUCH]},
    ]
def rain_layer():
    out = []
    for i in range(18):
        x = 30 + (i * 397) % 1220; t = 650 + (i * 137) % 400; d = (i * 271) % 900
        out.append({"type": "image", "x": x, "y": -60, "src": "assets/rain.png", "style": {"image_recolor": "#9ecbff", "opa": 150},
                    "bind": {"visible": "storm"},
                    "animate": [{"prop": "y", "from": -60, "to": 720, "time": t, "delay": d, "when": "storm"},
                                {"prop": "x", "from": x, "to": x - 70, "time": t, "delay": d, "when": "storm"}]})
    return out

# ---------------- LIVE: wind farm ----------------
def turbine(cx, cy, size, ground, unit):
    r = size // 2
    spin = [{"preset": "spin", "time": t, "when": {"tag": "wind_level", "eq": lv}} for lv, t in ((1, 3600), (2, 1700), (3, 750))]
    return [
        {"type": "panel", "x": cx - 3, "y": cy, "w": 6, "h": ground - cy, "scrollable": False,
         "style": {"bg_color": "#cfd8dc", "bg_grad_color": "#5f7384", "bg_grad_dir": "ver", "radius": 3, "border_width": 0, "pad": 0}},
        {"type": "image", "x": cx - r, "y": cy - r, "src": "assets/rotor_%s.png" % {104: "l", 88: "m", 72: "s"}[size], "style": {"image_recolor": "#eef6fb"}, "animate": spin},
        # what is touched: the whole turbine (the rotor alone is small)
        {"type": "panel", "x": cx - r, "y": cy - r, "w": 2 * r, "h": ground - cy + r, "scrollable": False,
         "style": {"bg_opa": 0, "border_width": 0, "pad": 0},
         "on_click": [TOUCH, {"action": "popup", "screen": "turbine", "set": {"sel_unit": unit}}]},
    ]
GROUND = 196
wind = [cap(T('wind_farm', 'WIND FARM', '風力発電所', '风电场')),
        {"type": "image", "x": 112, "y": -4, "src": "assets/warning.png", "zoom": 0.5, "style": {"image_recolor": RED},
         "bind": {"visible": "wind_cutout"}, "animate": {"preset": "blink", "when": "wind_cutout"}},
        {"type": "label", "align": "top_right", "bind": {"text": {"tag": "wind_state", "map": STATE_WIND},
                                                          "text_color": {"tag": "wind_state", "map": {"1": GREEN, "2": RED, "default": DIM}}},
         "style": {"font": 14, "text_letter_space": 1}},
        ] + turbine(58, 92, 104, GROUND, 1) + turbine(160, 108, 88, GROUND, 2) + turbine(248, 122, 72, GROUND, 3) + [
        {"type": "panel", "x": 0, "y": GROUND, "w": 288, "h": 2, "style": {"bg_color": "#2b4562", "border_width": 0, "radius": 1, "pad": 0}},
        cap(T('wind_speed', 'WIND SPEED', '風速', '风速'), 0, 210, style={"font": 12, "text_color": DIM, "text_letter_space": 2}),
        val("wind_speed", "%.1f", 0, 228, 28), {"type": "label", "x": 68, "y": 240, "text": "m/s", "style": {"font": 14, "text_color": DIM}},
        cap(T('output', 'OUTPUT', '出力', '输出'), 160, 210, style={"font": 12, "text_color": DIM, "text_letter_space": 2}),
        val("wind_kw", "%.0f kW", 160, 228, 28, CYAN)]
wind_card = card(16, 80, 320, 300, wind, {"bind": {"border_color": {"tag": "wind_state", "map": {"2": RED, "default": EDGE}}}})

solar = [cap(T('solar', 'SOLAR ARRAY', '太陽光発電', '光伏阵列')),
         {"type": "image", "x": 0, "y": 32, "src": "assets/sun.png", "style": {"image_recolor": SUN},
          "bind": {"visible": {"tag": "night", "eq": False}}, "animate": {"preset": "spin", "time": 24000, "when": {"tag": "solar_kw", "gt": 5}}},
         {"type": "image", "x": 0, "y": 32, "src": "assets/moon.png", "style": {"image_recolor": "#b0bec5"}, "bind": {"visible": "night"}},
         cap('@output', 96, 28, style={"font": 12, "text_color": DIM, "text_letter_space": 2}),
         val("solar_kw", "%.0f kW", 96, 46, 32, SUN),
         {"type": "bar", "x": 96, "y": 98, "w": 192, "h": 10, "min": 0, "max": 450, "bind": "solar_kw",
          "style": {"bg_color": "#1a2b3f", "radius": 5}, "style_indicator": {"bg_color": "#ff8f00", "bg_grad_color": SUN, "bg_grad_dir": "hor", "radius": 5}}]
solar_card = card(16, 396, 320, 150, solar)

# ---------------- LIVE: power flow ----------------
R = 44
nodes = {'wind': ((64, 96), R, 'wind.png', CYAN), 'solar': ((64, 330), R, 'sun.png', SUN),
         'hub': ((272, 212), 60, None, '#e6f1fb'), 'city': ((480, 96), R, 'city.png', VIOLET),
         'battery': ((480, 330), R, 'battery.png', TEAL), 'grid': ((272, 384), 40, 'pylon.png', SKY)}
flow = [cap(T('power_flow', 'POWER FLOW', '電力の流れ', '能量流向'))]
def ends(a, b):
    (ax, ay), ra = nodes[a][0], nodes[a][1]; (bx, by), rb = nodes[b][0], nodes[b][1]
    L = math.hypot(bx - ax, by - ay); ux, uy = (bx - ax) / L, (by - ay) / L
    return (ax + ux * (ra + 4), ay + uy * (ra + 4)), (bx - ux * (rb + 4), by - uy * (rb + 4))
for a, b in [('wind', 'hub'), ('solar', 'hub'), ('hub', 'city'), ('hub', 'battery'), ('hub', 'grid')]:
    (x1, y1), (x2, y2) = ends(a, b)
    flow.append({"type": "line", "x": 0, "y": 0, "points": [[round(x1), round(y1)], [round(x2), round(y2)]],
                 "style": {"line_color": "#1f3a57", "line_width": 4, "line_rounded": True}})
sparks = [('wind', 'hub', {"tag": "wind_kw", "gt": 1}, CYAN), ('solar', 'hub', {"tag": "solar_kw", "gt": 1}, SUN),
          ('hub', 'city', {"tag": "demand_kw", "gt": 1}, VIOLET),
          ('hub', 'battery', {"tag": "battery_kw", "gt": 1}, TEAL), ('battery', 'hub', {"tag": "battery_kw", "lt": -1}, TEAL),
          ('hub', 'grid', {"tag": "grid_kw", "gt": 1}, SKY), ('grid', 'hub', {"tag": "grid_kw", "lt": -1}, SKY)]
for a, b, cond, col in sparks:
    (x1, y1), (x2, y2) = ends(a, b)
    t = int(math.hypot(x2 - x1, y2 - y1) * 9)
    for k in range(3):
        d = int(t * k / 3)
        flow.append({"type": "image", "x": round(x1) - 9, "y": round(y1) - 9, "src": "assets/spark.png",
                     "style": {"image_recolor": col}, "bind": {"visible": cond},
                     "animate": [{"prop": "x", "from": round(x1) - 9, "to": round(x2) - 9, "time": t, "delay": d, "when": cond},
                                 {"prop": "y", "from": round(y1) - 9, "to": round(y2) - 9, "time": t, "delay": d, "when": cond}]})
def node(name, popup=None):
    (cx, cy), r, icon, col = nodes[name]
    kids = [{"type": "image", "align": "center", "src": "assets/" + icon, "zoom": 0.62 if icon.startswith('sun') else 1,
             "style": {"image_recolor": col}}] if icon else []
    n = {"type": "panel", "x": cx - r, "y": cy - r, "w": 2 * r, "h": 2 * r, "scrollable": False,
         "style": {"bg_color": "#0a1420", "border_color": col, "border_width": 2, "radius": r, "pad": 0, "shadow_width": 22, "shadow_color": col, "shadow_opa": 70},
         "children": kids}
    if popup: n["on_click"] = [TOUCH, {"action": "popup", "screen": popup}]
    return n
flow += [node('wind'), node('solar'), node('city'), node('battery', 'battery'), node('grid')]
hub = node('hub')
hub["style"].update({"border_width": 3, "border_color": CYAN, "shadow_opa": 110, "shadow_color": CYAN, "shadow_width": 30})
hub["children"] = [
    {"type": "label", "align": "top_mid", "y": 24, "text": T('generation', 'GENERATION', '発電量', '发电量'), "style": {"font": 11, "text_color": DIM, "text_letter_space": 1}},
    {"type": "label", "align": "center", "y": 6, "bind": {"text": {"tag": "gen_kw", "format": "%.0f"}}, "style": {"font": 28, "text_color": TXT}},
    {"type": "label", "align": "bottom_mid", "y": -22, "text": "kW", "style": {"font": 12, "text_color": DIM}}]
flow.append(hub)
cen = lambda **kw: dict({"w": 128}, **kw)
flow += [
    val("wind_kw", "%.0f kW", 0, 146, **cen(style={"font": 20, "text_color": CYAN, "text_align": "center"})),
    val("solar_kw", "%.0f kW", 0, 380, **cen(style={"font": 20, "text_color": SUN, "text_align": "center"})),
    cap(T('city_demand', 'CITY DEMAND', '街の需要', '城市用电'), 416, 146, **cen(style={"font": 12, "text_color": DIM, "text_letter_space": 1, "text_align": "center"})),
    val("demand_kw", "%.0f kW", 416, 164, **cen(style={"font": 20, "text_color": VIOLET, "text_align": "center"})),
    {"type": "label", "x": 416, "y": 380, "w": 128, "bind": {"text": {"tag": "battery_state", "map": STATE_BATT}},
     "style": {"font": 12, "text_color": DIM, "text_letter_space": 1, "text_align": "center"}},
    val("battery_abs", "%.0f kW", 416, 398, **cen(style={"font": 20, "text_color": TEAL, "text_align": "center"})),
    {"type": "label", "x": 322, "y": 360, "w": 120, "bind": {"text": {"tag": "grid_dir", "map": STATE_GRID}},
     "style": {"font": 12, "text_color": DIM, "text_letter_space": 1}},
    val("grid_abs", "%.0f kW", 322, 378, 20, SKY, w=120),
    {"type": "alarm_banner", "align": "top_right", "w": 380, "h": 36, "blink": True, "bind": {"visible": "wind_cutout"},
     "labels": {"idle": T('no_alarms', 'No alarms', 'アラームなし', '无报警')}},
]
flow_card = card(352, 80, 576, 466, flow)

# ---------------- LIVE: battery, grid, chart ----------------
batt = [cap(T('battery', 'BATTERY STORAGE', '蓄電池', '储能电池')),
        {"type": "arc", "x": 64, "y": 26, "w": 160, "h": 160, "min": 0, "max": 100, "bind": "battery_soc", "adjustable": False, "clickable": False,
         "start_angle": 135, "end_angle": 45,
         "style": {"arc_color": "#1a2b3f", "arc_width": 14, "arc_rounded": True},
         "style_indicator": {"arc_color": TEAL, "arc_width": 14, "arc_rounded": True}},
        {"type": "label", "x": 64, "y": 76, "w": 160, "bind": {"text": {"tag": "battery_soc", "format": "%.0f%%"}},
         "style": {"font": 40, "text_color": TXT, "text_align": "center"}},
        {"type": "label", "x": 64, "y": 126, "w": 160, "text": T('charged', 'CHARGED', '残量', '电量'), "style": {"font": 12, "text_color": DIM, "text_align": "center", "text_letter_space": 2}},
        {"type": "label", "x": 0, "y": 172, "w": 288, "bind": {"text": {"tag": "battery_state", "map": STATE_BATT},
            "text_color": {"tag": "battery_state", "map": {"1": TEAL, "2": VIOLET, "default": DIM}}},
         "style": {"font": 16, "text_align": "center", "text_letter_space": 2}}]
batt_card = card(944, 80, 320, 230, batt, {"on_click": [TOUCH, {"action": "popup", "screen": "battery"}]})

grid = [cap(T('grid_freq', 'GRID FREQUENCY', '系統周波数', '电网频率')),
        {"type": "meter", "x": 0, "y": 22, "w": 172, "h": 172, "min": 49, "max": 51, "bind": "grid_freq", "ticks": 5, "major_every": 2, "decimals": 1,
         "unit": "Hz", "show_value": False, "needle_color": TXT,
         "zones": [{"from": 49, "to": 49.5, "color": RED}, {"from": 49.5, "to": 49.8, "color": AMBER},
                   {"from": 50.2, "to": 50.5, "color": AMBER}, {"from": 50.5, "to": 51, "color": RED}],
         "style": {"bg_opa": 0, "border_width": 0, "font": 10}},
        val("grid_freq", "%.2f", 184, 56, 28, TXT),
        {"type": "label", "x": 184, "y": 90, "text": "Hz", "style": {"font": 14, "text_color": DIM}},
        {"type": "label", "x": 184, "y": 124, "bind": {"text": {"tag": "grid_dir", "map": STATE_GRID}},
         "style": {"font": 12, "text_color": DIM, "text_letter_space": 1}},
        val("grid_abs", "%.0f kW", 184, 142, 20, SKY)]
grid_card = card(944, 326, 320, 220, grid)

def legend(x, color, text):
    return [{"type": "panel", "x": x, "y": 7, "w": 20, "h": 4, "style": {"bg_color": color, "radius": 2, "border_width": 0, "pad": 0}},
            {"type": "label", "x": x + 28, "y": 0, "text": text, "style": {"font": 14, "text_color": color}}]
chart = [cap(T('gen_vs_demand', 'GENERATION vs DEMAND  |  last 2 minutes', '発電量と需要  |  直近 2 分', '发电与用电  |  最近 2 分钟'))] + \
        legend(640, CYAN, T('gen_l', 'generation', '発電量', '发电')) + legend(780, VIOLET, T('demand_l', 'demand', '需要', '用电')) + [
         {"type": "chart", "x": 0, "y": 24, "w": 1170, "h": 86, "chart_type": "line", "points": 120, "sample_ms": 1000, "min": 0, "max": 1500,
          "hdiv": 4, "vdiv": 12, "update_mode": "shift",
          "series": [{"tag": "gen_kw", "color": CYAN}, {"tag": "demand_kw", "color": VIOLET}],
          "style": {"bg_color": "#08111c", "border_color": EDGE, "border_width": 1, "radius": 6, "line_color": "#16283c", "line_width": 1}},
         {"type": "label", "x": 1180, "y": 20, "text": "1500", "style": {"font": 12, "text_color": DIM}},
         {"type": "label", "x": 1180, "y": 96, "text": "0 kW", "style": {"font": 12, "text_color": DIM}}]
chart_card = card(16, 562, 1248, 142, chart)

live = {"name": "grid", "style": {"bg_color": BG},
        "children": [sky()] + header('grid') + [wind_card, solar_card, flow_card, batt_card, grid_card, chart_card] + rain_layer()}

# ---------------- REPORT ----------------
# energy of the simulated day, per 2 hours: wind and solar side by side
bars = [cap(T('energy_today', 'ENERGY TODAY  |  MWh per 2 hours', '本日の発電量  |  2 時間ごと (MWh)', '今日发电量  |  每 2 小时 (MWh)'))] + \
       legend(400, CYAN, T('wind_l', 'wind', '風力', '风电')) + legend(500, SUN, T('solar_l', 'solar', '太陽光', '光伏'))
for i in range(12):
    x = 8 + i * 46
    bars += [{"type": "bar", "x": x, "y": 40, "w": 16, "h": 170, "min": 0, "max": 1400, "bind": {"value": {"tag": "ew%d" % i, "scale": 1000}}, "clickable": False,
              "style": {"bg_color": "#132235", "radius": 3}, "style_indicator": {"bg_color": CYAN, "radius": 3}},
             {"type": "bar", "x": x + 19, "y": 40, "w": 16, "h": 170, "min": 0, "max": 1400, "bind": {"value": {"tag": "es%d" % i, "scale": 1000}}, "clickable": False,
              "style": {"bg_color": "#132235", "radius": 3}, "style_indicator": {"bg_color": SUN, "radius": 3}},
             {"type": "label", "x": x - 4, "y": 216, "w": 44, "text": "%02d" % (i * 2), "style": {"font": 12, "text_color": DIM, "text_align": "center"}}]
tot = lambda y, key, en, ja, zh, tag, fmt, col: [
    cap(T(key, en, ja, zh), 572, y, style={"font": 12, "text_color": DIM, "text_letter_space": 2}),
    val(tag, fmt, 572, y + 16, 24, col)]
bars += tot(36, 'tot_wind', 'WIND', '風力', '风电', 'ew_day', '%.2f MWh', CYAN) + tot(96, 'tot_solar', 'SOLAR', '太陽光', '光伏', 'es_day', '%.2f MWh', SUN) + \
        tot(156, 'tot_share', 'RENEWABLE SHARE', '再エネ比率', '可再生占比', 'share_day', '%.0f %%', GREEN)
energy_card = card(16, 80, 760, 300, bars)

curve = [cap(T('power_curve', 'POWER CURVE  |  output by wind speed', 'パワーカーブ  |  風速と出力', '功率曲线  |  风速与输出')),
         {"type": "xy_chart", "x": 28, "y": 30, "w": 400, "h": 200, "x_tag": "wind_speed", "x_min": 0, "x_max": 30, "y_tag": "wind_kw", "y_min": 0, "y_max": 650,
          "points": 300, "sample_ms": 150, "mode": "dots", "color": CYAN, "hdiv": 3, "vdiv": 6,
          "style": {"bg_color": "#08111c", "border_color": EDGE, "border_width": 1, "radius": 6}},
         {"type": "label", "x": 28, "y": 238, "w": 400, "text": T('wind_ms', 'wind speed m/s', '風速 m/s', '风速 m/s'), "style": {"font": 12, "text_color": DIM, "text_align": "center"}},
         {"type": "label", "x": 0, "y": 30, "text": "kW", "style": {"font": 12, "text_color": DIM}}]
curve_card = card(792, 80, 472, 300, curve)

COLS = [{"title": T('c_unit', 'UNIT', '号機', '机组'), "width": 110}, {"title": T('c_state', 'STATE', '状態', '状态'), "width": 160},
        {"title": T('c_rpm', 'ROTOR', '回転数', '转速'), "width": 110, "align": "right"}, {"title": T('c_kw', 'OUTPUT', '出力', '输出'), "width": 120, "align": "right"},
        {"title": T('c_pitch', 'PITCH', 'ピッチ', '桨距'), "width": 100, "align": "right"}, {"title": T('c_mwh', 'TODAY', '本日', '今日'), "align": "right"}]
rows = [["WTG-%02d" % u, {"tag": "wind_state", "map": STATE_WIND}, {"tag": "t%d_rpm" % u, "format": "%.1f rpm"}, {"tag": "t%d_kw" % u, "format": "%.0f kW"},
         {"tag": "t%d_pitch" % u, "format": "%.0f°"}, {"tag": "t%d_mwh" % u, "format": "%.2f MWh"}] for u in (1, 2, 3)]
table_card = card(16, 396, 760, 308, [cap(T('turbines', 'TURBINES', '風車', '风机')),
        {"type": "table", "x": 0, "y": 28, "w": 728, "h": 160, "columns": COLS, "rows": rows,
         "style": {"bg_color": "#08111c", "border_color": EDGE, "font": 16, "text_color": TXT}},
        {"type": "label", "x": 0, "y": 204, "w": 728, "text": T('tap_turbine', 'Tap a turbine on LIVE for its details.', 'ライブ画面で風車に触れると詳細が開きます。', '在实时画面点击风机可查看详情。'),
         "style": {"font": 14, "text_color": DIM}}])

alarm_card = card(792, 396, 472, 308, [cap(T('alarm_hist', 'ALARM HISTORY', 'アラーム履歴', '报警记录')),
        {"type": "alarm_list", "x": 0, "y": 28, "w": 440, "h": 248, "mode": "history", "rows": 20, "row_height": 40, "columns": ["time", "message"],
         "labels": {"empty": '@no_alarms'},
         "colors": {"history": "#13233a", "cleared": "#13233a", "history_text": "#cfe0ef", "warning": AMBER}, "style": {"bg_color": "#08111c", "border_color": EDGE, "font": 14}}])

report = {"name": "report", "style": {"bg_color": BG},
          "children": [sky()] + header('report') + [energy_card, curve_card, table_card, alarm_card] + rain_layer()}

# ---------------- popups ----------------
def close_btn():
    return {"type": "button", "align": "bottom_right", "w": 140, "h": 48, "text": T('close', 'CLOSE', '閉じる', '关闭'),
            "style": BTN, "style_label": {"font": 16, "text_letter_space": 1}, "on_click": [TOUCH, {"action": "close"}]}
POP = {"bg_color": "#0d1826", "border_color": CYAN, "border_width": 2, "radius": 16, "pad": 20, "shadow_width": 40, "shadow_color": "#000000", "shadow_opa": 200}
def kv(y, key, en, ja, zh, tag, fmt, col=TXT):
    return [cap(T(key, en, ja, zh), 280, y, style={"font": 12, "text_color": DIM, "text_letter_space": 2}), val(tag, fmt, 280, y + 16, 28, col)]
spin = [{"preset": "spin", "time": t, "when": {"tag": "wind_level", "eq": lv}} for lv, t in ((1, 3600), (2, 1700), (3, 750))]
turbine_pop = {"name": "turbine", "popup": True, "w": 620, "h": 420, "dim": True, "style": POP, "children": [
    val("sel_unit", "WTG-%02d", 0, 0, 28, TXT),
    {"type": "label", "align": "top_right", "bind": {"text": {"tag": "wind_state", "map": STATE_WIND},
                                                      "text_color": {"tag": "wind_state", "map": {"1": GREEN, "2": RED, "default": DIM}}}, "style": {"font": 16}},
    {"type": "panel", "x": 117, "y": 120, "w": 6, "h": 236, "style": {"bg_color": "#cfd8dc", "bg_grad_color": "#5f7384", "bg_grad_dir": "ver", "radius": 3, "border_width": 0, "pad": 0}},
    {"type": "image", "x": 68, "y": 68, "src": "assets/rotor_l.png", "style": {"image_recolor": "#eef6fb"}, "animate": spin}] +
    kv(56, 'rotor_speed', 'ROTOR SPEED', 'ローター回転数', '叶轮转速', 'sel_rpm', '%.1f rpm') +
    kv(116, 'blade_pitch', 'BLADE PITCH', 'ブレードピッチ', '桨距角', 'sel_pitch', '%.1f°') +
    kv(176, 'unit_output', 'OUTPUT', '出力', '输出', 'sel_kw', '%.0f kW', CYAN) +
    kv(236, 'nacelle', 'NACELLE TEMP.', 'ナセル温度', '机舱温度', 'sel_temp', '%.1f °C') +
    [close_btn()]}

MROWS = [["M%d" % i, {"tag": "m%d_soc" % i, "format": "%.1f %%"}, {"tag": "m%d_t" % i, "format": "%.1f °C"}, {"tag": "m%d_v" % i, "format": "%.3f V"}] for i in range(1, 9)]
battery_pop = {"name": "battery", "popup": True, "w": 620, "h": 470, "dim": True, "style": dict(POP, border_color=TEAL), "children": [
    cap('@battery', 0, 0, style={"font": 20, "text_color": TXT, "text_letter_space": 2}),
    {"type": "label", "align": "top_right", "bind": {"text": {"tag": "battery_state", "map": STATE_BATT},
                                                      "text_color": {"tag": "battery_state", "map": {"1": TEAL, "2": VIOLET, "default": DIM}}}, "style": {"font": 16}},
    {"type": "table", "x": 0, "y": 40, "w": 576, "h": 330,
     "columns": [{"title": T('c_module', 'MODULE', 'モジュール', '模组'), "width": 140}, {"title": T('c_soc', 'CHARGE', '残量', '电量'), "align": "right"},
                 {"title": T('c_temp', 'TEMP.', '温度', '温度'), "align": "right"}, {"title": T('c_cell', 'CELL', 'セル電圧', '电芯电压'), "align": "right"}],
     "rows": MROWS, "style": {"bg_color": "#08111c", "border_color": EDGE, "font": 16, "text_color": TXT}},
    close_btn()]}

# ---------------- the script: the simulated day, the story, the plant ----------------
LUA = r'''-- AURORA MICROGRID: the simulated day and the plant (runs every 200 ms).
-- AUTO: a day passes in 3 minutes and tells its story by itself: the sun rises, a storm comes in the
-- afternoon (the turbines cut out), the city lights up in the evening and the REPORT screen is shown
-- at night. A touch makes it manual (the day stops, NIGHT / STORM are the operator's); 45 s without
-- a touch and AUTO comes back.
local function on(v) return v == true or (type(v) == 'number' and v ~= 0) end
local function clamp(v, a, b) if v < a then return a elseif v > b then return b end return v end
local function bump(h, c, w) local d = (h - c) / w return math.exp(-d * d) end
local dt, now = 0.2, millis()
local SPEED = 8                                   -- simulated minutes per second: 24 h in 3 min

-- touch -> manual; back to AUTO after 45 s without a touch
if on(tag.touched) then tag.touched = false; tag.auto = false; tag.manual_ms = now end
if not on(tag.auto) and tag.manual_ms > 0 and now - tag.manual_ms > 45000 then tag.auto = true end
if on(tag.auto) then tag.manual_ms = 0 end
local auto = on(tag.auto)

-- the clock of the simulated day
local m = tag.sim_min
if prev_night == nil then prev_night = on(tag.night) end
if auto then
  m = m + dt * SPEED
else
  -- manual: the day stands still; NIGHT moves it to 23:00 or back to noon
  if on(tag.night) ~= prev_night then m = on(tag.night) and 23 * 60 or 12 * 60 end
end
if m >= 1440 then
  m = m - 1440; tag.day = tag.day + 1
  for i = 0, 11 do tag["ew" .. i] = 0; tag["es" .. i] = 0 end
  tag.ew_day = 0; tag.es_day = 0; tag.ed_day = 0; tag.ex_day = 0
  for u = 1, 3 do tag["t" .. u .. "_mwh"] = 0 end
end
local prev_m = tag.sim_min
tag.sim_min = m
local h = m / 60
tag.clock = string.format("%02d:%02d", math.floor(h), math.floor(m % 60))
if auto then tag.night = h < 6 or h >= 19 end
prev_night = on(tag.night)
if h < 5 or h >= 20 then tag.sky = 0 elseif h < 7 or h >= 18 then tag.sky = 1 else tag.sky = 2 end
if on(tag.night) and tag.sky == 2 then tag.sky = 0 end

-- the story of the day
local function crossed(at) return prev_m < at * 60 and m >= at * 60 end
if auto then
  tag.storm = h >= 13 and h < 16
  if crossed(20.5) and current_screen() == "grid" then goto_screen("report") end
  if crossed(23) and current_screen() == "report" then goto_screen("grid") end
end

-- weather and the city
local storm = on(tag.storm)
tag.wind_target = storm and 29 or (8.5 + 3.5 * math.sin(2 * math.pi * (m / 1440) * 2 + 1))
local sun = 0
if h > 6 and h < 19 then sun = math.sin(math.pi * (h - 6) / 13) ^ 1.3 end
if on(tag.night) then sun = 0 end
if storm then sun = sun * 0.3 end
local solar = clamp(430 * sun + (sun > 0 and (math.random() - 0.5) * 12 or 0), 0, 450)
tag.solar_kw = tag.solar_kw + (solar - tag.solar_kw) * 0.15
local demand = 470 + 130 * bump(h, 8, 1.5) + 90 * bump(h, 13, 3) + 300 * bump(h, 19.5, 2.2) + (math.random() - 0.5) * 16
tag.demand_kw = tag.demand_kw + (demand - tag.demand_kw) * 0.2

-- the turbines: power curve, storm protection above 25 m/s (back below 21)
local ws = tag.wind_speed
local cut = on(tag.wind_cutout)
if cut then cut = ws > 21 else cut = ws > 25 end
if on(tag.wind_cutout) and not cut and auto then call("alarm.ack_all", "") end
tag.wind_cutout = cut
local p = 0
if not cut and ws > 3 then p = math.min(620, 620 * ((ws - 3) / 9) ^ 3) end
tag.wind_kw = p
if p <= 0 then tag.wind_level = 0 elseif ws < 7 then tag.wind_level = 1 elseif ws < 13 then tag.wind_level = 2 else tag.wind_level = 3 end
if cut then tag.wind_state = 2 elseif p > 0 then tag.wind_state = 1 else tag.wind_state = 0 end
local share = { 0.36, 0.33, 0.31 }
local hours = dt * SPEED / 60                     -- simulated hours of this step
for u = 1, 3 do
  local k = "t" .. u .. "_"
  tag[k .. "rpm"] = (p > 0) and math.min(16, ws * 1.25) * (1 + (u - 2) * 0.03) or 0
  tag[k .. "kw"] = p * share[u]
  tag[k .. "pitch"] = cut and 90 or (ws > 12 and math.min(30, (ws - 12) * 3) or 2)
  tag[k .. "temp"] = 36 + p * share[u] / 18 + u * 0.7
  tag[k .. "mwh"] = tag[k .. "mwh"] + p * share[u] * hours / 1000
end
local s = clamp(math.floor(tag.sel_unit), 1, 3)
tag.sel_rpm = tag["t" .. s .. "_rpm"]; tag.sel_kw = tag["t" .. s .. "_kw"]
tag.sel_pitch = tag["t" .. s .. "_pitch"]; tag.sel_temp = tag["t" .. s .. "_temp"]

-- balance: the battery takes what it can (200 kW), the grid the rest
local gen = p + tag.solar_kw
tag.gen_kw = gen
local bal = gen - tag.demand_kw
local soc = tag.battery_soc
local b = 0
if bal > 0 and soc < 99.5 then b = math.min(bal, 200) elseif bal < 0 and soc > 5 then b = math.max(bal, -200) end
soc = clamp(soc + b * dt * 0.0006, 0, 100)
tag.battery_soc = soc; tag.battery_kw = b; tag.battery_abs = math.abs(b)
if b > 1 then tag.battery_state = 1 elseif b < -1 then tag.battery_state = 2 else tag.battery_state = 0 end
for i = 1, 8 do
  local k = "m" .. i .. "_"
  tag[k .. "soc"] = clamp(soc + math.sin(i * 1.7) * 1.2, 0, 100)
  tag[k .. "t"] = 24 + math.abs(b) / 45 + math.sin(i * 2.3) * 0.8 + (math.random() - 0.5) * 0.1
  tag[k .. "v"] = 3.18 + soc / 100 * 0.2 + b / 20000 + math.sin(i * 0.9) * 0.004
end
local g = bal - b
tag.grid_kw = g; tag.grid_abs = math.abs(g)
if g > 5 then tag.grid_dir = 1 elseif g < -5 then tag.grid_dir = 2 else tag.grid_dir = 0 end
local f = 50 + g * 0.0004 + (math.random() - 0.5) * 0.03
tag.grid_freq = tag.grid_freq + (f - tag.grid_freq) * 0.25

-- the energy of the day (MWh), per 2 hours
if auto or m ~= prev_m then
  local slot = math.floor(h / 2)
  tag["ew" .. slot] = tag["ew" .. slot] + p * hours / 1000
  tag["es" .. slot] = tag["es" .. slot] + tag.solar_kw * hours / 1000
  tag.ew_day = tag.ew_day + p * hours / 1000
  tag.es_day = tag.es_day + tag.solar_kw * hours / 1000
  tag.ed_day = tag.ed_day + tag.demand_kw * hours / 1000
  tag.ex_day = tag.ex_day + math.max(0, g) * hours / 1000
  if tag.ed_day > 0 then tag.share_day = clamp(100 * (tag.ew_day + tag.es_day - tag.ex_day) / tag.ed_day, 0, 100) end
end
'''
os.makedirs(os.path.join(P, 'scripts'), exist_ok=True)
open(os.path.join(P, 'scripts', 'microgrid.lua'), 'w', encoding='utf-8', newline='\n').write(LUA)

# ---------------- project ----------------
F, I, B, Sg = 'float', 'int', 'bool', 'string'
tags = [("auto", B, True), ("touched", B, False), ("manual_ms", F, 0), ("sim_min", F, 6.5 * 60), ("clock", Sg, "06:30"), ("day", I, 1), ("sky", I, 1),
        ("night", B, False), ("storm", B, False),
        ("wind_speed", F, 9.0), ("wind_target", F, 9.5), ("wind_kw", F, 0), ("wind_level", I, 0), ("wind_state", I, 0), ("wind_cutout", B, False),
        ("solar_kw", F, 60), ("demand_kw", F, 600), ("gen_kw", F, 0),
        ("battery_soc", F, 62), ("battery_kw", F, 0), ("battery_abs", F, 0), ("battery_state", I, 0),
        ("grid_kw", F, 0), ("grid_abs", F, 0), ("grid_dir", I, 0), ("grid_freq", F, 50),
        ("sel_unit", I, 1), ("sel_rpm", F, 0), ("sel_kw", F, 0), ("sel_pitch", F, 0), ("sel_temp", F, 0),
        ("ew_day", F, 0), ("es_day", F, 0), ("ed_day", F, 0), ("ex_day", F, 0), ("share_day", F, 0)]
tags += [("ew%d" % i, F, 0) for i in range(12)] + [("es%d" % i, F, 0) for i in range(12)]
tags += [("t%d_%s" % (u, k), F, 0) for u in (1, 2, 3) for k in ("rpm", "kw", "pitch", "temp", "mwh")]
tags += [("m%d_%s" % (i, k), F, 0) for i in range(1, 9) for k in ("soc", "t", "v")]
ALARM_MSG = T('alarm_cutout', 'Storm cut-out: wind > 25 m/s', '暴風停止: 風速 25 m/s 超', '暴风停机: 风速超过 25 m/s')
project = {
    "title": "Aurora Microgrid",
    "display": {"width": round(1280 * K), "height": round(720 * K)},
    "theme": {"dark": True, "primary": CYAN, "secondary": "#19707c", "font": 24},
    "languages": ["en", "ja", "zh"],
    "font": {"file": "assets/fonts/microgrid.ttf"},
    "start_screen": "grid",
    "tags": [dict({"name": n, "type": t}, **({"init": i} if i not in (0, False, "") else {})) for n, t, i in tags],
    "scripts": [{"name": "microgrid", "trigger": "interval", "interval_ms": 200, "file": "scripts/microgrid.lua"}],
    "simulation": {"items": [{"tag": "wind_speed", "mode": "follow", "target": "wind_target", "rate": 1.6, "noise": 1.1, "min": 0, "max": 32}]},
    "alarms": {"items": [
        {"name": "wind_cutout", "tag": "wind_cutout", "severity": "warning", "message": ALARM_MSG},
        {"name": "battery_low", "tag": "battery_soc", "condition": "lt", "value": 10, "severity": "warning",
         "message": T('alarm_batt', 'Battery below 10 %', '蓄電池残量 10 % 未満', '电池电量低于 10 %')}]},
    "sound": {"volume": 60, "touch": "click", "alarm": "alarm", "alarm_every_s": 0},
    "texts": TEXTS,
    "screens": ["screens/grid.json", "screens/report.json", "screens/turbine.json", "screens/battery.json"],
}

# ---------------- write ----------------
FONTS = [12, 14, 16, 18, 20, 24, 28, 32, 40, 48]
GEOM = {'x', 'y', 'w', 'h', 'pad', 'pad_left', 'pad_right', 'pad_top', 'pad_bottom', 'pad_row', 'pad_column', 'pad_gap', 'margin', 'radius',
        'border_width', 'outline_width', 'shadow_width', 'line_width', 'arc_width', 'text_letter_space', 'width', 'row_height'}
def scaled(o):
    # every length K times larger; fonts to the nearest size there is; an animation of x / y / w / h too
    if isinstance(o, list): return [scaled(v) for v in o]
    if not isinstance(o, dict): return o
    res = {}
    for k, v in o.items():
        if k in GEOM and isinstance(v, (int, float)) and not isinstance(v, bool): v = round(v * K)
        elif k == 'font' and isinstance(v, int): v = min(FONTS, key=lambda f: abs(f - v * K))
        elif k == 'points' and isinstance(v, list) and v and isinstance(v[0], list): v = [[round(a * K) for a in pt] for pt in v]
        elif k in ('from', 'to') and o.get('prop') in ('x', 'y', 'w', 'h') and isinstance(v, (int, float)): v = round(v * K)
        else: v = scaled(v)
        res[k] = v
    return res
for scr in (live, report, turbine_pop, battery_pop):
    json.dump(scaled(scr), open(os.path.join(P, 'screens', scr['name'] + '.json'), 'w', encoding='utf-8', newline='\n'), indent=2, ensure_ascii=False)
json.dump(project, open(os.path.join(P, 'project.json'), 'w', encoding='utf-8', newline='\n'), indent=2, ensure_ascii=False)

fonts = os.path.join(P, 'assets', 'fonts'); os.makedirs(fonts, exist_ok=True)
make_font(''.join(t['ja'] for t in TEXTS.values()), ''.join(t['zh'] for t in TEXTS.values()), os.path.join(fonts, 'microgrid.ttf'))
import shutil
shutil.copy(os.path.join(ROOT, 'projects', 'demo', 'assets', 'fonts', 'OFL.txt'), os.path.join(fonts, 'OFL.txt'))
open(os.path.join(fonts, 'README.txt'), 'w', encoding='utf-8', newline='\n').write(
    'microgrid.ttf: the characters of this demo\'s texts, from Noto Sans JP (Japanese) and Noto Sans SC (Chinese)\n'
    '(https://github.com/notofonts/noto-cjk), subset and merged by tools/gen_microgrid.py.\n\n'
    'Copyright 2014-2021 Adobe (http://www.adobe.com/).\n'
    'Licensed under the SIL Open Font License, Version 1.1 (OFL.txt in this folder).\n')
print('written', os.path.normpath(P))
