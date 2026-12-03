"""Makes the three test pictures of the trial "an AI makes a Tsukuraku screen from a photo of an old HMI" (#364):
a clean front view of an old 640x480 HMI screen, the same screen as a phone photo (tilted, a reflection, soft),
and a hand-drawn sketch of another screen. The HMI is made up (no real product). Needs Pillow; run once, the
PNGs are kept next to this file.    python make_photos.py
"""
import math, os, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
F = 'C:/Windows/Fonts/'
def font(name, size, index=0): return ImageFont.truetype(F + name, size, index=index)
JP = lambda s: font('YuGothM.ttc', s)
JPB = lambda s: font('YuGothB.ttc', s)


def bevel(d, box, fill, up=True):
    x0, y0, x1, y1 = box
    d.rectangle(box, fill=fill)
    hi, lo = ('#ffffff', '#404040') if up else ('#404040', '#ffffff')
    d.line([(x0, y1), (x0, y0), (x1, y0)], fill=hi, width=2)
    d.line([(x1, y0), (x1, y1), (x0, y1)], fill=lo, width=2)


def text_c(d, box, s, f, fill='#000000'):
    x0, y0, x1, y1 = box
    w, h = d.textbbox((0, 0), s, font=f)[2:]
    d.text(((x0 + x1 - w) / 2, (y0 + y1 - h) / 2 - 2), s, font=f, fill=fill)


def lamp(d, cx, cy, color):
    d.ellipse((cx - 13, cy - 13, cx + 13, cy + 13), fill='#202020')
    d.ellipse((cx - 10, cy - 10, cx + 10, cy + 10), fill=color)
    d.ellipse((cx - 6, cy - 7, cx - 1, cy - 3), fill='#ffffff')


def clean():
    im = Image.new('RGB', (640, 480), '#c0c0c0')
    d = ImageDraw.Draw(im)
    d.ink = d.draw.draw_ink((0, 0, 0))                # (the default ink would be white)
    d.rectangle((0, 0, 640, 34), fill='#000080')
    d.text((10, 5), 'No.1 給水ポンプ　運転画面', font=JPB(18), fill='#ffffff')
    d.text((490, 8), '2026/12/03 10:45', font=font('consola.ttf', 15), fill='#ffff00')
    # tank
    d.text((24, 46), 'タンク水位', font=JP(15))
    d.rectangle((30, 72, 130, 292), outline='#000000', width=2, fill='#ffffff')
    d.rectangle((32, 72 + int(220 * 0.275), 128, 290), fill='#3060ff')
    for i in range(0, 5):
        y = 72 + i * 55
        d.line((130, y, 138, y), fill='#000000')
        d.text((142, y - 8), str(100 - i * 25), font=font('arial.ttf', 12))
    bevel(d, (24, 300, 150, 330), '#000000', up=False)
    d.text((34, 304), '72.5', font=font('consola.ttf', 20), fill='#00ff00')
    d.text((110, 306), '%', font=font('arial.ttf', 15), fill='#00ff00')
    # pumps
    d.text((190, 46), 'ポンプ状態', font=JP(15))
    for i, (name, col, st) in enumerate([('P-1', '#00e000', '運転中'), ('P-2', '#606060', '停止'), ('P-3', '#ff2020', '異常')]):
        y = 80 + i * 44
        bevel(d, (186, y - 18, 400, y + 18), '#d4d4d4')
        lamp(d, 210, y, col)
        d.text((234, y - 10), name, font=font('arialbd.ttf', 16))
        d.text((290, y - 11), st, font=JP(16), fill='#c00000' if st == '異常' else '#000000')
    # values
    for i, (label, val, unit) in enumerate([('吐出圧力', '0.45', 'MPa'), ('流量', '12.3', 'm³/h'), ('モーター電流', '18.2', 'A')]):
        y = 222 + i * 36
        d.text((190, y + 4), label, font=JP(15))
        bevel(d, (300, y, 380, y + 28), '#000000', up=False)
        w = d.textbbox((0, 0), val, font=font('consola.ttf', 18))[2]
        d.text((374 - w, y + 3), val, font=font('consola.ttf', 18), fill='#00ff00')
        d.text((386, y + 6), unit, font=font('arial.ttf', 14))
    # setpoint
    d.text((420, 46), '目標圧力', font=JP(15))
    bevel(d, (420, 70, 530, 102), '#ffffff', up=False)
    d.text((470, 74), '0.50', font=font('consola.ttf', 20))
    d.text((538, 78), 'MPa', font=font('arial.ttf', 14))
    d.text((420, 106), '(0.00〜1.00)', font=JP(12))
    # operation
    for i, (s, col, fg) in enumerate([('運　転', '#20a020', '#ffffff'), ('停　止', '#d02020', '#ffffff'), ('異常リセット', '#f0d020', '#000000')]):
        y = 140 + i * 58
        bevel(d, (430, y, 620, y + 46), col)
        text_c(d, (430, y, 620, y + 46), s, JPB(18), fg)
    # alarm line
    bevel(d, (0, 340, 640, 370), '#ffffc0', up=False)
    d.text((10, 345), '! 10:42  P-3 過負荷トリップ', font=JPB(16), fill='#c00000')
    # navigation
    for i, s in enumerate(['メイン', 'トレンド', 'アラーム', '設定']):
        x = 8 + i * 158
        bevel(d, (x, 384, x + 150, 470), '#e0e0e0' if i else '#a0c0ff', up=i != 0)
        text_c(d, (x, 384, x + 150, 470), s, JPB(18))
    return im


def photo(im):
    # the screen in a bezel, seen from the side and from above, a ceiling light on it, a phone's soft focus
    W, H = 1280, 960
    scr = im.resize((1280 * 640 // 900, 1280 * 480 // 900), Image.BILINEAR)
    board = Image.new('RGB', (scr.width + 120, scr.height + 120), '#2b2b2e')
    board.paste(scr, (60, 60))
    bd = ImageDraw.Draw(board)
    bd.text((60, scr.height + 75), 'OPERATOR PANEL', font=font('arialbd.ttf', 20), fill='#8a8a8a')
    # perspective: the far (right) side smaller
    bw, bh = board.size
    def coeffs(src, dst):
        import numpy as np
        A = []
        for (x, y), (u, v) in zip(dst, src):
            A.append([x, y, 1, 0, 0, 0, -u * x, -u * y]); A.append([0, 0, 0, x, y, 1, -v * x, -v * y])
        b = [c for p in src for c in p]
        return np.linalg.solve(np.array(A, float), np.array(b, float)).tolist()
    src = [(0, 0), (bw, 0), (bw, bh), (0, bh)]
    dst = [(70, 90), (1180, 170), (1150, 860), (40, 900)]
    out = Image.new('RGB', (W, H), '#7d7a72')
    warped = board.transform((W, H), Image.PERSPECTIVE, coeffs(src, dst), Image.BICUBIC, fillcolor='#7d7a72')
    mask = Image.new('L', (bw, bh), 255).transform((W, H), Image.PERSPECTIVE, coeffs(src, dst), Image.BICUBIC, fillcolor=0)
    out.paste(warped, (0, 0), mask)
    # glare: a soft white blob, top right
    glare = Image.new('L', (W, H), 0)
    gd = ImageDraw.Draw(glare)
    gd.ellipse((700, 150, 1100, 420), fill=170)
    glare = glare.filter(ImageFilter.GaussianBlur(70))
    out = Image.composite(Image.new('RGB', (W, H), '#ffffff'), out, glare)
    out = out.filter(ImageFilter.GaussianBlur(1.6))
    rnd = random.Random(4)
    px = out.load()
    for _ in range(W * H // 6):
        x, y = rnd.randrange(W), rnd.randrange(H)
        r, g, b = px[x, y]; n = rnd.randint(-18, 18)
        px[x, y] = (max(0, min(255, r + n)), max(0, min(255, g + n)), max(0, min(255, b + n)))
    return out.resize((960, 720), Image.BILINEAR).rotate(-2.5, resample=Image.BICUBIC, fillcolor='#7d7a72')


def sketch():
    # a mixer screen drawn by hand on squared paper, with notes
    rnd = random.Random(7)
    im = Image.new('RGB', (1100, 800), '#fbfaf4')
    d = ImageDraw.Draw(im)
    for x in range(0, 1100, 25): d.line((x, 0, x, 800), fill='#dfe6ee')
    for y in range(0, 800, 25): d.line((0, y, 1100, y), fill='#dfe6ee')
    ink = '#1b2a55'
    def wob(pts, w=3):
        out = []
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            n = max(2, int(math.hypot(x1 - x0, y1 - y0) / 30))
            for i in range(n + 1):
                t = i / n
                out.append((x0 + (x1 - x0) * t + rnd.uniform(-2, 2), y0 + (y1 - y0) * t + rnd.uniform(-2, 2)))
        d.line(out, fill=ink, width=w, joint='curve')
    def box(x0, y0, x1, y1, w=3): wob([(x0, y0), (x1, y0 + rnd.uniform(-4, 4)), (x1, y1), (x0, y1), (x0, y0)], w)
    def write(x, y, s, size=30, color=ink):
        for i, ch in enumerate(s):
            f = JP(size) if ord(ch) > 127 else font('Inkfree.ttf', size + 4)
            d.text((x + rnd.uniform(-1, 1), y + rnd.uniform(-2, 2)), ch, font=f, fill=color)
            x += d.textbbox((0, 0), ch, font=f)[2] + rnd.uniform(-1, 2)
    box(60, 50, 1040, 740, 4)                       # the screen
    wob([(60, 120), (1040, 118)])
    write(80, 66, 'ミキサー 2号機', 34)
    write(820, 70, '12:00', 30)
    # temperature big
    box(100, 160, 470, 360)
    write(120, 172, '温度', 28)
    write(190, 240, '85.0 ℃', 56)
    write(500, 250, '← 大きく！', 26, '#b02020')
    # speed and time
    box(100, 390, 470, 500); write(120, 400, '回転数', 26); write(270, 440, '120 rpm', 34)
    box(100, 520, 470, 630); write(120, 530, '残り時間', 26); write(290, 570, '15 分', 34)
    # state lamp
    d.ellipse((640, 170, 700, 230), outline=ink, width=3)
    write(720, 180, '運転中 / 停止', 28)
    write(640, 240, '(緑 / 灰)', 22, '#b02020')
    # buttons
    box(640, 300, 980, 380); write(760, 322, 'スタート', 30)
    box(640, 400, 980, 480); write(780, 422, 'ストップ', 30)
    write(990, 420, '赤', 24, '#b02020')
    box(640, 520, 980, 600); write(720, 542, 'レシピ選択 →', 30)
    write(650, 610, '押すとレシピの画面へ', 22, '#b02020')
    # bottom
    wob([(60, 660), (1040, 662)])
    write(90, 680, '異常: (ここに 最新の異常 1行)', 26)
    return im


if __name__ == '__main__':
    c = clean()
    c.save(os.path.join(HERE, 'hmi_front.png'))
    photo(c).convert('RGB').save(os.path.join(HERE, 'hmi_photo.jpg'), quality=72)
    sketch().save(os.path.join(HERE, 'sketch.png'))
    print('made hmi_front.png, hmi_photo.jpg, sketch.png')
