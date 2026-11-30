#!/usr/bin/env python3
"""Writes projects/microgrid: AURORA MICROGRID, a 1920x1080 demo of a small island power grid.

Wind turbines turn with the wind, sparks run along the lines the power flows on, the battery charges and
discharges, the grid takes the rest. NIGHT stops the sun; STORM raises the wind until the turbines cut out.
The values come from the project's `simulation` and one script (no device). The pictures (rotors, sun, moon,
the node icons, the spark) are drawn here with Pillow; the screen file and project.json are written here too.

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

# ---------------- colours ----------------
BG, CARD, EDGE = '#060d17', '#0d1826', '#1d3049'
DIM, TXT = '#7f97ad', '#e6f1fb'
CYAN, SUN, VIOLET, TEAL, SKY = '#4dd0e1', '#ffca28', '#b388ff', '#4db6ac', '#90caf9'
RED, GREEN = '#ef5350', '#66bb6a'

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

# ---------------- header ----------------
header = [
    {"type": "image", "x": 16, "y": 22, "src": "assets/bolt.png", "zoom": 0.75, "style": {"image_recolor": CYAN}},
    {"type": "label", "x": 60, "y": 20, "text": "AURORA MICROGRID", "style": {"font": 28, "text_color": TXT, "text_letter_space": 3}},
    {"type": "label", "x": 444, "y": 30, "text": "Island grid  |  wind + solar + storage", "style": {"font": 16, "text_color": DIM}},
    {"type": "label", "x": 790, "y": 30, "text": "SIMULATION", "bind": {"visible": "sys.sim.active"}, "style": {"font": 14, "text_color": "#f5b942", "text_letter_space": 2}},
    {"type": "button", "x": 956, "y": 16, "w": 148, "h": 48, "text": "NIGHT", "checkable": True, "bind": {"checked": "night"},
     "style": {"bg_color": "#16263a", "border_color": EDGE, "border_width": 1, "radius": 10, "shadow_width": 0},
     "style_checked": {"bg_color": "#283593", "border_color": "#7986cb"},
     "style_label": {"font": 16, "text_letter_space": 2}},
    {"type": "button", "x": 1116, "y": 16, "w": 148, "h": 48, "text": "STORM", "checkable": True, "bind": {"checked": "storm"},
     "style": {"bg_color": "#16263a", "border_color": EDGE, "border_width": 1, "radius": 10, "shadow_width": 0},
     "style_checked": {"bg_color": "#4a148c", "border_color": "#ba68c8"},
     "style_label": {"font": 16, "text_letter_space": 2}},
]

# ---------------- wind farm (left, top) ----------------
def turbine(cx, cy, size, ground):
    r = size // 2
    spin = [{"preset": "spin", "time": t, "when": {"tag": "wind_level", "eq": lv}} for lv, t in ((1, 3600), (2, 1700), (3, 750))]
    return [
        {"type": "panel", "x": cx - 3, "y": cy, "w": 6, "h": ground - cy, "scrollable": False,
         "style": {"bg_color": "#cfd8dc", "bg_grad_color": "#5f7384", "bg_grad_dir": "ver", "radius": 3, "border_width": 0, "pad": 0}},
        {"type": "image", "x": cx - r, "y": cy - r, "src": "assets/rotor_%s.png" % {104: "l", 88: "m", 72: "s"}[size], "style": {"image_recolor": "#eef6fb"}, "animate": spin},
    ]
GROUND = 196
wind = [cap("WIND FARM"),
        {"type": "label", "align": "top_right", "bind": {"text": {"tag": "wind_state", "map": {"0": "CALM", "1": "GENERATING", "2": "STORM CUT-OUT"}},
                                                          "text_color": {"tag": "wind_state", "map": {"1": GREEN, "2": RED, "default": DIM}}},
         "style": {"font": 14, "text_letter_space": 1}},
        ] + turbine(58, 92, 104, GROUND) + turbine(160, 108, 88, GROUND) + turbine(248, 122, 72, GROUND) + [
        {"type": "panel", "x": 0, "y": GROUND, "w": 288, "h": 2, "style": {"bg_color": "#2b4562", "border_width": 0, "radius": 1, "pad": 0}},
        cap("WIND SPEED", 0, 210, style={"font": 12, "text_color": DIM, "text_letter_space": 2}),
        val("wind_speed", "%.1f", 0, 228, 28), {"type": "label", "x": 68, "y": 240, "text": "m/s", "style": {"font": 14, "text_color": DIM}},
        cap("OUTPUT", 160, 210, style={"font": 12, "text_color": DIM, "text_letter_space": 2}),
        val("wind_kw", "%.0f kW", 160, 228, 28, CYAN)]
wind_card = card(16, 80, 320, 300, wind, {
    "bind": {"border_color": {"tag": "wind_state", "map": {"2": RED, "default": EDGE}}},
})

# ---------------- solar (left, bottom) ----------------
solar = [cap("SOLAR ARRAY"),
         {"type": "image", "x": 0, "y": 32, "src": "assets/sun.png", "style": {"image_recolor": SUN},
          "bind": {"visible": {"tag": "night", "eq": False}}, "animate": {"preset": "spin", "time": 24000, "when": {"tag": "solar_kw", "gt": 5}}},
         {"type": "image", "x": 0, "y": 32, "src": "assets/moon.png", "style": {"image_recolor": "#b0bec5"}, "bind": {"visible": "night"}},
         cap("OUTPUT", 96, 28, style={"font": 12, "text_color": DIM, "text_letter_space": 2}),
         val("solar_kw", "%.0f kW", 96, 46, 32, SUN),
         {"type": "bar", "x": 96, "y": 98, "w": 192, "h": 10, "min": 0, "max": 450, "bind": "solar_kw",
          "style": {"bg_color": "#1a2b3f", "radius": 5}, "style_indicator": {"bg_color": "#ff8f00", "bg_grad_color": SUN, "bg_grad_dir": "hor", "radius": 5}}]
solar_card = card(16, 396, 320, 150, solar)

# ---------------- power flow (centre) ----------------
R = 44
nodes = {  # centre, radius, icon, colour
    'wind': ((64, 96), R, 'wind.png', CYAN), 'solar': ((64, 330), R, 'sun.png', SUN),
    'hub': ((272, 212), 60, None, '#e6f1fb'), 'city': ((480, 96), R, 'city.png', VIOLET),
    'battery': ((480, 330), R, 'battery.png', TEAL), 'grid': ((272, 384), 40, 'pylon.png', SKY)}
flow_children = [cap("POWER FLOW")]
def ends(a, b):
    (ax, ay), ra = nodes[a][0], nodes[a][1]
    (bx, by), rb = nodes[b][0], nodes[b][1]
    L = math.hypot(bx - ax, by - ay); ux, uy = (bx - ax) / L, (by - ay) / L
    return (ax + ux * (ra + 4), ay + uy * (ra + 4)), (bx - ux * (rb + 4), by - uy * (rb + 4))
edges = [('wind', 'hub'), ('solar', 'hub'), ('hub', 'city'), ('hub', 'battery'), ('hub', 'grid')]
for a, b in edges:
    (x1, y1), (x2, y2) = ends(a, b)
    flow_children.append({"type": "line", "x": 0, "y": 0, "points": [[round(x1), round(y1)], [round(x2), round(y2)]],
                          "style": {"line_color": "#1f3a57", "line_width": 4, "line_rounded": True}})
# sparks: (from, to, condition, colour)
sparks = [('wind', 'hub', {"tag": "wind_kw", "gt": 1}, CYAN), ('solar', 'hub', {"tag": "solar_kw", "gt": 1}, SUN),
          ('hub', 'city', {"tag": "demand_kw", "gt": 1}, VIOLET),
          ('hub', 'battery', {"tag": "battery_kw", "gt": 1}, TEAL), ('battery', 'hub', {"tag": "battery_kw", "lt": -1}, TEAL),
          ('hub', 'grid', {"tag": "grid_kw", "gt": 1}, SKY), ('grid', 'hub', {"tag": "grid_kw", "lt": -1}, SKY)]
for a, b, cond, col in sparks:
    (x1, y1), (x2, y2) = ends(a, b)
    L = math.hypot(x2 - x1, y2 - y1); t = int(L * 9)      # about 110 px per second
    for k in range(3):
        d = int(t * k / 3)
        flow_children.append({"type": "image", "x": round(x1) - 9, "y": round(y1) - 9, "src": "assets/spark.png",
            "style": {"image_recolor": col}, "bind": {"visible": cond},
            "animate": [{"prop": "x", "from": round(x1) - 9, "to": round(x2) - 9, "time": t, "delay": d, "when": cond},
                        {"prop": "y", "from": round(y1) - 9, "to": round(y2) - 9, "time": t, "delay": d, "when": cond}]})
def node(name, label=None):
    (cx, cy), r, icon, col = nodes[name]
    kids = []
    if icon: kids.append({"type": "image", "align": "center", "src": "assets/" + icon, "zoom": 0.62 if icon.startswith('sun') else 1,
                          "style": {"image_recolor": col}})
    n = {"type": "panel", "x": cx - r, "y": cy - r, "w": 2 * r, "h": 2 * r, "scrollable": False,
         "style": {"bg_color": "#0a1420", "border_color": col, "border_width": 2, "radius": r, "pad": 0, "shadow_width": 22, "shadow_color": col, "shadow_opa": 70},
         "children": kids}
    return n
flow_children += [node('wind'), node('solar'), node('city'), node('battery'), node('grid')]
hub = node('hub')
hub["style"].update({"border_width": 3, "border_color": CYAN, "shadow_opa": 110, "shadow_color": CYAN, "shadow_width": 30})
hub["children"] = [
    {"type": "label", "align": "top_mid", "y": 24, "text": "GENERATION", "style": {"font": 11, "text_color": DIM, "text_letter_space": 1}},
    {"type": "label", "align": "center", "y": 6, "bind": {"text": {"tag": "gen_kw", "format": "%.0f"}}, "style": {"font": 28, "text_color": TXT}},
    {"type": "label", "align": "bottom_mid", "y": -22, "text": "kW", "style": {"font": 12, "text_color": DIM}}]
flow_children.append(hub)
# node values
flow_children += [
    val("wind_kw", "%.0f kW", 0, 146, 20, CYAN, w=128, style={"font": 20, "text_color": CYAN, "text_align": "center"}),
    val("solar_kw", "%.0f kW", 0, 380, 20, SUN, w=128, style={"font": 20, "text_color": SUN, "text_align": "center"}),
    cap("CITY DEMAND", 416, 146, w=128, style={"font": 12, "text_color": DIM, "text_letter_space": 1, "text_align": "center"}),
    val("demand_kw", "%.0f kW", 416, 164, 20, VIOLET, w=128, style={"font": 20, "text_color": VIOLET, "text_align": "center"}),
    {"type": "label", "x": 416, "y": 380, "w": 128, "bind": {"text": {"tag": "battery_state", "map": {"0": "STANDBY", "1": "CHARGING", "2": "DISCHARGING"}}},
     "style": {"font": 12, "text_color": DIM, "text_letter_space": 1, "text_align": "center"}},
    val("battery_abs", "%.0f kW", 416, 398, 20, TEAL, w=128, style={"font": 20, "text_color": TEAL, "text_align": "center"}),
    {"type": "label", "x": 322, "y": 360, "w": 120, "bind": {"text": {"tag": "grid_dir", "map": {"0": "BALANCED", "1": "EXPORT", "2": "IMPORT"}}},
     "style": {"font": 12, "text_color": DIM, "text_letter_space": 1}},
    val("grid_abs", "%.0f kW", 322, 378, 20, SKY, w=120, style={"font": 20, "text_color": SKY}),
    {"type": "alarm_banner", "align": "top_right", "w": 380, "h": 36, "blink": True, "bind": {"visible": "wind_cutout"},
     "labels": {"idle": "No alarms"}},
]
flow_card = card(352, 80, 576, 466, flow_children)

# ---------------- battery (right, top) ----------------
batt = [cap("BATTERY STORAGE"),
        {"type": "arc", "x": 64, "y": 26, "w": 160, "h": 160, "min": 0, "max": 100, "bind": "battery_soc", "adjustable": False,
         "start_angle": 135, "end_angle": 45,
         "style": {"arc_color": "#1a2b3f", "arc_width": 14, "arc_rounded": True},
         "style_indicator": {"arc_color": TEAL, "arc_width": 14, "arc_rounded": True}},
        {"type": "label", "x": 64, "y": 76, "w": 160, "bind": {"text": {"tag": "battery_soc", "format": "%.0f%%"}},
         "style": {"font": 40, "text_color": TXT, "text_align": "center"}},
        {"type": "label", "x": 64, "y": 126, "w": 160, "text": "CHARGED", "style": {"font": 12, "text_color": DIM, "text_align": "center", "text_letter_space": 2}},
        {"type": "label", "x": 0, "y": 172, "w": 288, "bind": {"text": {"tag": "battery_state", "map": {"0": "STANDBY", "1": "CHARGING", "2": "DISCHARGING"}},
            "text_color": {"tag": "battery_state", "map": {"1": TEAL, "2": VIOLET, "default": DIM}}},
         "style": {"font": 16, "text_align": "center", "text_letter_space": 2}}]
batt_card = card(944, 80, 320, 230, batt)

# ---------------- grid (right, bottom) ----------------
grid = [cap("GRID FREQUENCY"),
        {"type": "meter", "x": 0, "y": 22, "w": 172, "h": 172, "min": 49, "max": 51, "bind": "grid_freq", "ticks": 5, "major_every": 2, "decimals": 1,
         "unit": "Hz", "show_value": False, "needle_color": TXT,
         "zones": [{"from": 49, "to": 49.5, "color": RED}, {"from": 49.5, "to": 49.8, "color": "#ffa726"},
                   {"from": 50.2, "to": 50.5, "color": "#ffa726"}, {"from": 50.5, "to": 51, "color": RED}],
         "style": {"bg_opa": 0, "border_width": 0}},
        val("grid_freq", "%.2f", 184, 56, 28, TXT),
        {"type": "label", "x": 184, "y": 90, "text": "Hz", "style": {"font": 14, "text_color": DIM}},
        {"type": "label", "x": 184, "y": 124, "bind": {"text": {"tag": "grid_dir", "map": {"0": "BALANCED", "1": "EXPORT", "2": "IMPORT"}}},
         "style": {"font": 12, "text_color": DIM, "text_letter_space": 1}},
        val("grid_abs", "%.0f kW", 184, 142, 20, SKY)]
grid_card = card(944, 326, 320, 220, grid)

# ---------------- chart (bottom) ----------------
chart = [cap("GENERATION vs DEMAND  |  last 2 minutes"),
         {"type": "panel", "x": 560, "y": 7, "w": 20, "h": 4, "style": {"bg_color": CYAN, "radius": 2, "border_width": 0, "pad": 0}},
         {"type": "label", "x": 588, "y": 0, "text": "generation", "style": {"font": 14, "text_color": CYAN}},
         {"type": "panel", "x": 700, "y": 7, "w": 20, "h": 4, "style": {"bg_color": VIOLET, "radius": 2, "border_width": 0, "pad": 0}},
         {"type": "label", "x": 728, "y": 0, "text": "demand", "style": {"font": 14, "text_color": VIOLET}},
         {"type": "chart", "x": 0, "y": 24, "w": 1170, "h": 86, "chart_type": "line", "points": 120, "sample_ms": 1000, "min": 0, "max": 1500,
          "hdiv": 4, "vdiv": 12, "update_mode": "shift",
          "series": [{"tag": "gen_kw", "color": CYAN}, {"tag": "demand_kw", "color": VIOLET}],
          "style": {"bg_color": "#08111c", "border_color": EDGE, "border_width": 1, "radius": 6, "line_color": "#16283c", "line_width": 1}},
         {"type": "label", "x": 1180, "y": 20, "text": "1500", "style": {"font": 12, "text_color": DIM}},
         {"type": "label", "x": 1180, "y": 96, "text": "0 kW", "style": {"font": 12, "text_color": DIM}}]
chart_card = card(16, 562, 1248, 142, chart)

screen = {"name": "grid", "style": {"bg_color": BG, "bg_grad_color": "#0b1a2c", "bg_grad_dir": "ver"},
          "children": header + [wind_card, solar_card, flow_card, batt_card, grid_card, chart_card]}

# ---------------- project ----------------
tags = [
    ("night", "bool", False), ("storm", "bool", False),
    ("wind_speed", "float", 9.0), ("wind_target", "float", 9.5), ("wind_kw", "float", 0), ("wind_level", "int", 0),
    ("wind_state", "int", 0), ("wind_cutout", "bool", False),
    ("solar_kw", "float", 380), ("demand_kw", "float", 650), ("gen_kw", "float", 0),
    ("battery_soc", "float", 62), ("battery_kw", "float", 0), ("battery_abs", "float", 0), ("battery_state", "int", 0),
    ("grid_kw", "float", 0), ("grid_abs", "float", 0), ("grid_dir", "int", 0), ("grid_freq", "float", 50)]
code = [
    "local function on(v) return v == true or (type(v) == 'number' and v ~= 0) end",
    "local dt = 0.2",
    "tag.wind_target = on(tag.storm) and 29 or 9.5",
    "local ws = tag.wind_speed",
    "local cut = on(tag.wind_cutout)",
    "if cut then cut = ws > 21 else cut = ws > 25 end            -- storm protection, back below 21 m/s",
    "tag.wind_cutout = cut",
    "local p = 0",
    "if not cut and ws > 3 then p = math.min(620, 620 * ((ws - 3) / 9) ^ 3) end",
    "tag.wind_kw = p",
    "if p <= 0 then tag.wind_level = 0 elseif ws < 7 then tag.wind_level = 1 elseif ws < 13 then tag.wind_level = 2 else tag.wind_level = 3 end",
    "if cut then tag.wind_state = 2 elseif p > 0 then tag.wind_state = 1 else tag.wind_state = 0 end",
    "local gen = p + tag.solar_kw",
    "tag.gen_kw = gen",
    "local bal = gen - tag.demand_kw",
    "local soc = tag.battery_soc",
    "local b = 0",
    "if bal > 0 and soc < 99.5 then b = math.min(bal, 200) elseif bal < 0 and soc > 5 then b = math.max(bal, -200) end",
    "soc = math.max(0, math.min(100, soc + b * dt * 0.0006))",
    "tag.battery_soc = soc",
    "tag.battery_kw = b",
    "tag.battery_abs = math.abs(b)",
    "if b > 1 then tag.battery_state = 1 elseif b < -1 then tag.battery_state = 2 else tag.battery_state = 0 end",
    "local g = bal - b",
    "tag.grid_kw = g",
    "tag.grid_abs = math.abs(g)",
    "if g > 5 then tag.grid_dir = 1 elseif g < -5 then tag.grid_dir = 2 else tag.grid_dir = 0 end",
    "local f = 50 + g * 0.0004 + (math.random() - 0.5) * 0.03",
    "tag.grid_freq = tag.grid_freq + (f - tag.grid_freq) * 0.25",
]
project = {
    "title": "Aurora Microgrid",
    "display": {"width": 1280, "height": 720},
    "theme": {"dark": True, "primary": CYAN, "secondary": "#19707c", "font": 16},
    "start_screen": "grid",
    "tags": [dict({"name": n, "type": t}, **({"init": i} if i not in (0, False) else {})) for n, t, i in tags],
    "scripts": [{"name": "microgrid", "trigger": "interval", "interval_ms": 200, "code": code}],
    "simulation": {"items": [
        {"tag": "wind_speed", "mode": "follow", "target": "wind_target", "rate": 1.6, "noise": 1.1, "min": 0, "max": 32},
        {"tag": "solar_kw", "mode": "follow", "target": 410, "rate": 45, "noise": 6, "when": {"tag": "night", "eq": False}, "idle": 0, "min": 0, "max": 450},
        {"tag": "demand_kw", "mode": "sine", "min": 540, "max": 800, "period_ms": 60000, "noise": 8}]},
    "alarms": {"items": [
        {"name": "wind_cutout", "tag": "wind_cutout", "severity": "warning", "message": "Storm cut-out: wind > 25 m/s"},
        {"name": "battery_low", "tag": "battery_soc", "condition": "lt", "value": 10, "severity": "warning", "message": "Battery below 10 %"}]},
    "screens": ["screens/grid.json"],
}
FONTS = [12, 14, 16, 18, 20, 24, 28, 32, 40, 48]
GEOM = {'x', 'y', 'w', 'h', 'pad', 'pad_left', 'pad_right', 'pad_top', 'pad_bottom', 'pad_row', 'pad_column', 'pad_gap', 'margin', 'radius',
        'border_width', 'outline_width', 'shadow_width', 'line_width', 'arc_width', 'text_letter_space'}
def scaled(o):
    # every length K times larger; fonts to the nearest size there is; an animation of x / y / w / h too
    if isinstance(o, list): return [scaled(v) for v in o]
    if not isinstance(o, dict): return o
    out = {}
    for k, v in o.items():
        if k in GEOM and isinstance(v, (int, float)) and not isinstance(v, bool): v = round(v * K)
        elif k == 'font' and isinstance(v, int): v = min(FONTS, key=lambda f: abs(f - v * K))
        elif k == 'points' and isinstance(v, list) and v and isinstance(v[0], list): v = [[round(a * K) for a in pt] for pt in v]
        elif k in ('from', 'to') and o.get('prop') in ('x', 'y', 'w', 'h') and isinstance(v, (int, float)): v = round(v * K)
        else: v = scaled(v)
        out[k] = v
    return out
screen = scaled(screen)
project['display'] = {'width': round(1280 * K), 'height': round(720 * K)}
json.dump(project, open(P + '/project.json', 'w', encoding='utf-8', newline='\n'), indent=2, ensure_ascii=False)
json.dump(screen, open(P + '/screens/grid.json', 'w', encoding='utf-8', newline='\n'), indent=2, ensure_ascii=False)
print('written', P)
