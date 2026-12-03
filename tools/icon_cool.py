# -*- coding: utf-8 -*-
"""
第二轮图标方案：不做功能语义，只做视觉冲击。
方向：极光渐变 / 霓虹 / 液态金属 / 玻璃 / 赛博网格 / 棱镜

用法: python tools/icon_cool.py
输出: build/icons2/*.png + sheet.png
"""
import math
import os
import random

from PIL import Image, ImageDraw, ImageFilter, ImageOps

SIZE = 256
SS = 4
S = SIZE * SS

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'build', 'icons2')
FONT_CJK = 'C:/Windows/Fonts/msyhbd.ttc'


# ---------------------------------------------------------------------------
# 工具
# ---------------------------------------------------------------------------
def new_rgba():
    return Image.new('RGBA', (S, S), (0, 0, 0, 0))


def vgrad(stops):
    """竖直多段渐变（stops: [(0..1, (r,g,b)), ...]）"""
    col = Image.new('RGB', (1, 256))
    px = col.load()
    for y in range(256):
        t = y / 255.0
        a, b = stops[0], stops[-1]
        for i in range(len(stops) - 1):
            if stops[i][0] <= t <= stops[i + 1][0]:
                a, b = stops[i], stops[i + 1]
                break
        k = 0.0 if b[0] == a[0] else (t - a[0]) / (b[0] - a[0])
        px[0, y] = tuple(int(a[1][j] + (b[1][j] - a[1][j]) * k) for j in range(3))
    return col.resize((S, S), Image.BILINEAR)


def radial_spot(cx, cy, r, color, alpha=200):
    """一团柔和的光斑"""
    layer = new_rgba()
    d = ImageDraw.Draw(layer)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=color + (alpha,))
    return layer.filter(ImageFilter.GaussianBlur(r * 0.55))


def bloom(layer, radius, passes=3):
    """多级模糊叠出来的辉光"""
    out = new_rgba()
    for i in range(passes):
        r = radius * (1 + i * 1.6)
        g = layer.filter(ImageFilter.GaussianBlur(r))
        a = g.getchannel('A').point(lambda v: int(v * (0.75 ** i)))
        g.putalpha(a)
        out.alpha_composite(g)
    out.alpha_composite(layer)
    return out


def rounded_mask(radius=0.225):
    m = Image.new('L', (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, S - 1, S - 1],
                                        radius=int(S * radius), fill=255)
    return m


def finish(img, radius=0.225, vignette=90, grain=5):
    """统一收尾：裁圆角 + 暗角 + 一点噪点（防止渐变色带）"""
    img = img.convert('RGBA')
    if vignette:
        g = Image.radial_gradient('L').resize((S, S), Image.BICUBIC)
        dark = new_rgba()
        dark.putalpha(g.point(lambda v: int(v * vignette / 255)))
        img = Image.alpha_composite(img, dark)
    if grain:
        n = Image.effect_noise((S, S), 24).convert('L')
        ng = new_rgba()
        ng.putalpha(n.point(lambda v: int(abs(v - 128) * grain / 128)))
        img = Image.alpha_composite(img, ng)
    img.putalpha(Image.composite(img.getchannel('A'), Image.new('L', (S, S), 0),
                                 rounded_mask(radius)))
    return img


def p(v):
    return int(v * S)


# ---------------------------------------------------------------------------
# 1. 极光：几团彩色光斑混成 mesh gradient
# ---------------------------------------------------------------------------
def aurora():
    img = Image.new('RGBA', (S, S), (8, 10, 20, 255))
    spots = [
        (0.22, 0.20, 0.55, (0x3D, 0xE8, 0xD0), 210),
        (0.80, 0.22, 0.50, (0x8B, 0x5C, 0xFF), 220),
        (0.30, 0.85, 0.55, (0x2B, 0x6B, 0xFF), 200),
        (0.85, 0.85, 0.45, (0xFF, 0x5C, 0xA8), 190),
    ]
    for cx, cy, r, col, a in spots:
        img.alpha_composite(radial_spot(p(cx), p(cy), p(r), col, a))
    # 中央一道柔和高光，制造"玻璃球"的感觉
    img.alpha_composite(radial_spot(p(0.5), p(0.42), p(0.30), (255, 255, 255), 90))
    # 一圈极细的白环 + 中心亮点：小尺寸下靠这两笔立住形状
    ring = new_rgba()
    rd = ImageDraw.Draw(ring)
    rd.ellipse([p(0.28), p(0.28), p(0.72), p(0.72)],
               outline=(255, 255, 255, 205), width=max(2, int(S * 0.009)))
    rd.ellipse([p(0.475), p(0.475), p(0.525), p(0.525)], fill=(255, 255, 255, 235))
    img.alpha_composite(bloom(ring, S * 0.012, 2))
    return finish(img, vignette=110, grain=6)


# ---------------------------------------------------------------------------
# 2. 霓虹环：黑底 + 两个发光圆环
# ---------------------------------------------------------------------------
def neon():
    img = Image.new('RGBA', (S, S), (6, 7, 12, 255))
    cx = cy = S // 2
    layer = new_rgba()
    d = ImageDraw.Draw(layer)
    lw = int(S * 0.036)
    d.ellipse([cx - p(0.28), cy - p(0.28), cx + p(0.28), cy + p(0.28)],
              outline=(0x36, 0xF0, 0xC8, 255), width=lw)
    d.arc([cx - p(0.17), cy - p(0.17), cx + p(0.17), cy + p(0.17)],
          start=200, end=340, fill=(0xFF, 0x4D, 0xA6, 255), width=int(lw * 0.8))
    img.alpha_composite(bloom(layer, S * 0.035, 3))
    # 中心一颗亮点
    dot = new_rgba()
    ImageDraw.Draw(dot).ellipse([cx - p(0.035), cy - p(0.035),
                                 cx + p(0.035), cy + p(0.035)],
                                fill=(255, 255, 255, 255))
    img.alpha_composite(bloom(dot, S * 0.02, 2))
    return finish(img, vignette=70, grain=5)


# ---------------------------------------------------------------------------
# 3. 液态金属：多段灰阶渐变 + 流线形
# ---------------------------------------------------------------------------
def chrome():
    """铬球：多段金属渐变 + 顶部高光 + 右下反射光。
    形状是圆的，缩到 16px 也立得住；比模糊的流线体好看得多。"""
    img = Image.new('RGBA', (S, S), (7, 8, 12, 255))
    img.alpha_composite(radial_spot(p(0.5), p(0.5), p(0.72), (0x1B, 0x24, 0x3A), 235))

    cx = cy = S // 2
    r = p(0.34)
    ball = Image.new('L', (S, S), 0)
    ImageDraw.Draw(ball).ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)

    body = vgrad([
        (0.00, (0xF2, 0xF7, 0xFF)),
        (0.22, (0x9F, 0xB4, 0xD8)),
        (0.46, (0x39, 0x41, 0x5C)),
        (0.62, (0x14, 0x18, 0x26)),
        (0.82, (0x53, 0x6B, 0x9A)),
        (1.00, (0xC8, 0xDE, 0xFF)),
    ]).convert('RGBA')
    body.putalpha(ball)

    # 顶部镜面高光
    hl = radial_spot(cx - p(0.10), cy - p(0.12), p(0.14), (255, 255, 255), 235)
    hl.putalpha(Image.composite(hl.getchannel('A'), Image.new('L', (S, S), 0), ball))
    # 右下反射光（冷色），金属感的来源
    rim = radial_spot(cx + p(0.14), cy + p(0.16), p(0.20), (0x6F, 0xE6, 0xFF), 170)
    rim.putalpha(Image.composite(rim.getchannel('A'), Image.new('L', (S, S), 0), ball))

    img.alpha_composite(bloom(body, S * 0.02, 2))
    img.alpha_composite(hl)
    img.alpha_composite(rim)
    # 边缘细亮线
    edge = new_rgba()
    ImageDraw.Draw(edge).ellipse([cx - r, cy - r, cx + r, cy + r],
                                 outline=(255, 255, 255, 90), width=max(2, int(S * 0.006)))
    img.alpha_composite(edge)
    return finish(img, vignette=130, grain=6)


# ---------------------------------------------------------------------------
# 4. 玻璃：鲜艳渐变 + 磨砂玻璃片 + 边缘高光
# ---------------------------------------------------------------------------
def glass():
    img = Image.new('RGBA', (S, S), (0, 0, 0, 255))
    for cx, cy, r, col in ((0.2, 0.15, 0.6, (0x4F, 0x2B, 0xFF)),
                           (0.85, 0.3, 0.55, (0x00, 0xC2, 0xFF)),
                           (0.45, 0.9, 0.6, (0xFF, 0x2D, 0x8A))):
        img.alpha_composite(radial_spot(p(cx), p(cy), p(r), col, 235))

    # 玻璃片：圆角矩形，内部再糊一层背景做"磨砂"
    pane = [p(0.17), p(0.17), p(0.83), p(0.83)]
    m = Image.new('L', (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle(pane, radius=p(0.10), fill=255)

    frost = img.filter(ImageFilter.GaussianBlur(S * 0.03))
    frost = Image.composite(frost, Image.new('RGBA', (S, S), (0, 0, 0, 0)), m)
    white = Image.new('RGBA', (S, S), (255, 255, 255, 40))
    white.putalpha(Image.composite(white.getchannel('A'), Image.new('L', (S, S), 0), m))
    img.alpha_composite(frost)
    img.alpha_composite(white)

    # 玻璃边缘：上亮下暗
    d = ImageDraw.Draw(img)
    d.rounded_rectangle(pane, radius=p(0.10), outline=(255, 255, 255, 150),
                        width=int(S * 0.012))
    # 左上角一道斜向高光
    hl = new_rgba()
    ImageDraw.Draw(hl).polygon([(p(0.17), p(0.42)), (p(0.17), p(0.17)),
                                (p(0.60), p(0.17))], fill=(255, 255, 255, 70))
    hl = hl.filter(ImageFilter.GaussianBlur(S * 0.02))
    hl.putalpha(Image.composite(hl.getchannel('A'), Image.new('L', (S, S), 0), m))
    img.alpha_composite(hl)
    return finish(img, vignette=80, grain=5)


# ---------------------------------------------------------------------------
# 5. 赛博网格：透视网格 + 光带
# ---------------------------------------------------------------------------
def grid():
    img = Image.new('RGBA', (S, S), (0, 0, 0, 255))
    img.alpha_composite(radial_spot(p(0.5), p(0.95), p(0.8), (0x6A, 0x11, 0xC9), 230))
    img.alpha_composite(radial_spot(p(0.5), p(0.12), p(0.55), (0x00, 0x9F, 0xFF), 150))

    layer = new_rgba()
    d = ImageDraw.Draw(layer)
    col = (0x9B, 0x5B, 0xFF, 210)
    lw = max(2, int(S * 0.007))
    horizon = p(0.42)
    # 纵向射线
    for i in range(-10, 11):
        x_floor = p(0.5) + i * p(0.13)
        d.line([p(0.5), horizon, x_floor, S], fill=col, width=lw)
    # 横向线（越靠下越宽）
    y = horizon
    step = p(0.012)
    while y < S:
        d.line([0, y, S, y], fill=col, width=lw)
        step *= 1.38
        y += step
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).rectangle([0, horizon, S, S], fill=255)
    g = Image.composite(layer, Image.new('RGBA', (S, S), (0, 0, 0, 0)), mask)
    img.alpha_composite(bloom(g, S * 0.012, 2))

    # 一条横穿的光带
    beam = new_rgba()
    ImageDraw.Draw(beam).polygon([(0, p(0.52)), (S, p(0.38)),
                                  (S, p(0.44)), (0, p(0.58))],
                                 fill=(0x36, 0xF0, 0xFF, 230))
    img.alpha_composite(bloom(beam, S * 0.03, 3))
    return finish(img, vignette=90, grain=5)


# ---------------------------------------------------------------------------
# 6. 棱镜：白光射入三角，散成七彩
# ---------------------------------------------------------------------------
def prism():
    img = Image.new('RGBA', (S, S), (6, 6, 9, 255))
    img.alpha_composite(radial_spot(p(0.5), p(0.55), p(0.75), (0x18, 0x14, 0x2E), 240))

    tri = [(p(0.50), p(0.20)), (p(0.80), p(0.74)), (p(0.20), p(0.74))]
    # 入射白光
    layer = new_rgba()
    d = ImageDraw.Draw(layer)
    d.polygon([(0, p(0.30)), (p(0.42), p(0.46)), (p(0.42), p(0.56)), (0, p(0.40))],
              fill=(255, 255, 255, 240))
    img.alpha_composite(bloom(layer, S * 0.02, 2))

    # 出射彩带
    colors = [(0xFF, 0x3B, 0x6B), (0xFF, 0x9A, 0x2B), (0xFF, 0xE0, 0x3B),
              (0x3B, 0xE8, 0x7A), (0x36, 0xC8, 0xFF), (0x7A, 0x5C, 0xFF),
              (0xE0, 0x5C, 0xFF)]
    band = new_rgba()
    bd = ImageDraw.Draw(band)
    x0, y0 = p(0.56), p(0.52)
    for i, c in enumerate(colors):
        t = i / (len(colors) - 1)
        y1 = p(0.34 + t * 0.40)
        bd.polygon([(x0, y0), (S, y1 - p(0.014)), (S, y1 + p(0.030)),
                    (x0, y0 + p(0.038))], fill=c + (215,))
    img.alpha_composite(bloom(band, S * 0.018, 2))

    # 玻璃三角
    d2 = ImageDraw.Draw(img)
    d2.polygon(tri, fill=(0x0B, 0x0D, 0x14, 235), outline=(255, 255, 255, 215))
    return finish(img, vignette=95, grain=5)


def sparkle():
    """四角星芒：霓虹感最强，缩到 24px 依然是一个锐利的星形"""
    img = Image.new('RGBA', (S, S), (8, 8, 14, 255))
    img.alpha_composite(radial_spot(p(0.5), p(0.5), p(0.8), (0x2A, 0x10, 0x5A), 235))
    img.alpha_composite(radial_spot(p(0.5), p(0.5), p(0.32), (0x00, 0xB4, 0xFF), 120))

    cx = cy = S // 2
    R = p(0.40)         # 长半轴
    w = p(0.062)        # 腰宽
    # 用四条二次曲线拼出「内凹的星」
    def star_pts():
        pts = []
        for i in range(4):
            ang = math.pi / 2 * i
            tip = (cx + R * math.cos(ang), cy + R * math.sin(ang))
            side = (cx + w * math.cos(ang + math.pi / 2),
                    cy + w * math.sin(ang + math.pi / 2))
            side2 = (cx + w * math.cos(ang - math.pi / 2),
                     cy + w * math.sin(ang - math.pi / 2))
            pts.append((tip, side, side2))
        poly = []
        for i, (tip, s1, _) in enumerate(pts):
            nxt = pts[(i + 1) % 4]
            poly.append(tip)
            # 用控制点做出内凹
            ctrl = ((tip[0] + nxt[0][0]) / 2, (tip[1] + nxt[1][0]) / 2)
            mid = ((ctrl[0] * 0.30 + cx * 0.70), (ctrl[1] * 0.30 + cy * 0.70))
            poly.append(mid)
        return poly

    layer = new_rgba()
    ld = ImageDraw.Draw(layer)
    ld.polygon(star_pts(), fill=(255, 255, 255, 250))
    img.alpha_composite(bloom(layer, S * 0.022, 3))

    core = new_rgba()
    ImageDraw.Draw(core).ellipse([cx - p(0.05), cy - p(0.05),
                                  cx + p(0.05), cy + p(0.05)],
                                 fill=(0xBF, 0xF6, 0xFF, 255))
    img.alpha_composite(bloom(core, S * 0.018, 2))
    return finish(img, vignette=95, grain=5)


CANDS = [
    ('k1', '极光渐变', aurora),
    ('k2', '霓虹环', neon),
    ('k3', '液态金属', chrome),
    ('k4', '玻璃', glass),
    ('k5', '赛博网格', grid),
    ('k6', '棱镜', prism),
    ('k7', '星芒', sparkle),
]


def main():
    os.makedirs(OUT, exist_ok=True)
    made = []
    for key, name, fn in CANDS:
        im = fn().resize((SIZE, SIZE), Image.LANCZOS)
        im.save(os.path.join(OUT, key + '.png'))
        made.append((key, name, im))
        print('  %-3s %-8s ok' % (key, name))

    from PIL import ImageFont
    pad, cell = 16, 200
    W, H = len(made) * cell + pad, 340
    sheet = Image.new('RGB', (W, H), (18, 20, 24))
    d = ImageDraw.Draw(sheet)
    f = ImageFont.truetype(FONT_CJK, 15)
    fs = ImageFont.truetype(FONT_CJK, 12)
    for i, (key, name, im) in enumerate(made):
        x = pad + i * cell
        big = im.resize((176, 176), Image.LANCZOS)
        sheet.paste(big, (x, 20), big)
        d.text((x, 206), '%s  %s' % (key, name), fill=(230, 234, 240), font=f)
        s48 = im.resize((48, 48), Image.LANCZOS)
        sheet.paste(s48, (x, 236), s48)
        s24 = im.resize((24, 24), Image.LANCZOS)
        sheet.paste(s24, (x + 60, 248), s24)
        d.text((x + 60, 280), '48 / 24px', fill=(120, 128, 140), font=fs)
    sheet.save(os.path.join(OUT, 'sheet.png'))
    print('对比图 ->', os.path.join(OUT, 'sheet.png'))


if __name__ == '__main__':
    main()
