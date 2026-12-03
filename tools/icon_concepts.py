# -*- coding: utf-8 -*-
"""
生成几版候选程序图标，输出到 build/icons/ 供挑选。

设计原则（这是桌面图标，不是宣传图）：
  - 只在 16~32px 下也能认出来，细节不超过三层
  - 统一「圆角方底 + 单一主视觉」，避免塞太多元素
  - 每个方案的语义都指向「4:3 拉伸」

用法: python tools/icon_concepts.py
"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter, ImageOps

SIZE = 256          # 最终尺寸
SS = 4              # 超采样倍数
S = SIZE * SS

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'build', 'icons')

FONT_BOLD = r'C:\Windows\Fonts\arialbd.ttf'
FONT_CJK  = r'C://Windows//Fonts//msyhbd.ttc'


# ---------------------------------------------------------------------------
# 基础件
# ---------------------------------------------------------------------------
def linear_bg(c1, c2, angle=135):
    """线性渐变底（c1 左上 -> c2 右下）"""
    g = Image.linear_gradient('L').resize((S, S), Image.BICUBIC)
    if angle:
        g = g.rotate(angle, resample=Image.BICUBIC, expand=False)
        g = ImageOps.fit(g, (S, S))
    return ImageOps.colorize(g, c1, c2).convert('RGBA')


def radial_hi(alpha=70):
    """左上角柔和高光"""
    g = Image.radial_gradient('L').resize((S, S), Image.BICUBIC)
    g = ImageOps.invert(g)                       # 中心亮
    layer = Image.new('RGBA', (S, S), (255, 255, 255, 0))
    layer.putalpha(g.point(lambda v: int(v * alpha / 255)))
    return layer


def rounded_mask(radius=0.225):
    m = Image.new('L', (S, S), 0)
    d = ImageDraw.Draw(m)
    r = int(S * radius)
    d.rounded_rectangle([0, 0, S - 1, S - 1], radius=r, fill=255)
    return m


def base(color1, color2, hi=60, angle=135):
    """圆角方底 + 渐变 + 高光"""
    img = linear_bg(color1, color2, angle)
    img.alpha_composite(radial_hi(hi))
    img.putalpha(rounded_mask())
    return img


def glow(layer, radius=14, strength=1.0):
    """给一层图形加外发光"""
    g = layer.filter(ImageFilter.GaussianBlur(radius))
    a = g.getchannel('A').point(lambda v: min(255, int(v * strength)))
    g.putalpha(a)
    return g


def p(v):
    """0..1 归一化 -> 像素"""
    return int(v * S)


# ---------------------------------------------------------------------------
# 方案 1：拉伸条 —— 一个 4:3 的框被左右箭头拉开
# ---------------------------------------------------------------------------
def c1():
    img = base((0x3B, 0x6B, 0xE8), (0x6A, 0x2F, 0xC9), 70)
    d = ImageDraw.Draw(img)
    w, h = p(0.20), p(0.15)          # 4:3 的框：宽是高的 4/3
    cx, cy = S // 2, S // 2
    box = [cx - w, cy - h, cx + w, cy + h]
    d.rounded_rectangle(box, radius=p(0.018), outline=(255, 255, 255, 240), width=int(S * 0.028))

    # 左右各一个向外的箭头（贴着框，不要顶到边）
    for sgn in (-1, 1):
        x0 = cx + sgn * (w + p(0.035))
        x1 = cx + sgn * (w + p(0.115))
        y = cy
        tw = int(S * 0.052)          # 箭杆粗细
        hw = int(S * 0.068)          # 箭头高
        d.rectangle([min(x0, x1), y - tw // 2, max(x0, x1), y + tw // 2],
                    fill=(255, 255, 255, 250))
        tip = x1 + sgn * hw
        d.polygon([(x1, y - hw), (tip, y), (x1, y + hw)], fill=(255, 255, 255, 250))
    return img


# ---------------------------------------------------------------------------
# 方案 2：霓虹准星 —— FPS 感最强
# ---------------------------------------------------------------------------
def c2():
    img = base((0x10, 0x1B, 0x2E), (0x07, 0x0C, 0x18), 40, 160)
    cx = cy = S // 2

    layer = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    col = (0x3D, 0xE8, 0xA6, 255)
    r = p(0.20)
    lw = int(S * 0.024)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=col, width=lw)
    # 四个方向的短线
    for dx, dy in ((0, -1), (0, 1), (-1, 0), (1, 0)):
        a = r + p(0.03)
        b = r + p(0.11)
        d.line([cx + dx * a, cy + dy * a, cx + dx * b, cy + dy * b], fill=col, width=lw)
    # 中心点
    dot = p(0.022)
    d.ellipse([cx - dot, cy - dot, cx + dot, cy + dot], fill=col)

    # 四角取景框：和准星一起读成「屏幕 + 瞄准」
    m, bl = p(0.115), p(0.085)
    for dx in (-1, 1):
        for dy in (-1, 1):
            x = cx + dx * m
            y = cy + dy * m
            d.line([x, y, x - dx * bl, y], fill=col, width=lw)
            d.line([x, y, x, y - dy * bl], fill=col, width=lw)

    img.alpha_composite(glow(layer, S * 0.03, 1.0))
    img.alpha_composite(layer)
    return img


# ---------------------------------------------------------------------------
# 方案 3：透视拉伸 —— 一个方框被横向拉阔
# ---------------------------------------------------------------------------
def c3():
    img = base((0x22, 0x25, 0x2B), (0x0C, 0x0E, 0x12), 45, 160)
    cx = cy = S // 2
    col = (0x55, 0xB3, 0xFF, 255)

    layer = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    lw = int(S * 0.026)
    # 中间窄、两端宽的梯形，暗示「被拉宽」
    nw, nw2 = p(0.13), p(0.24)
    hh = p(0.098)          # 4:3 -> 高约为宽的 3/4
    d.line([cx - nw, cy - hh, cx + nw, cy - hh], fill=col, width=lw)
    d.line([cx - nw, cy + hh, cx + nw, cy + hh], fill=col, width=lw)
    d.line([cx - nw, cy - hh, cx - nw, cy + hh], fill=col, width=lw)
    d.line([cx + nw, cy - hh, cx + nw, cy + hh], fill=col, width=lw)
    # 两侧向外的箭头
    for sgn in (-1, 1):
        x0 = cx + sgn * (nw + p(0.05))
        x1 = cx + sgn * (nw2 + p(0.16))
        y = cy
        tw = int(S * 0.05)
        hw = int(S * 0.07)
        d.rectangle([min(x0, x1), y - tw // 2, max(x0, x1), y + tw // 2], fill=col)
        tip = x1 + sgn * hw
        d.polygon([(x1, y - hw), (tip, y), (x1, y + hw)], fill=col)

    img.alpha_composite(glow(layer, S * 0.035, 0.9))
    img.alpha_composite(layer)
    return img


# ---------------------------------------------------------------------------
# 方案 4：粗箭头 —— 现有方案的升级（更厚、有高光和暗角）
# ---------------------------------------------------------------------------
def c4():
    img = base((0x4C, 0x8A, 0xFF), (0x14, 0x2E, 0x8C), 0)
    d = ImageDraw.Draw(img)
    cy = S // 2
    tw = int(S * 0.10)
    hw = int(S * 0.15)
    x_left, x_right = p(0.16), p(0.84)
    d.rectangle([x_left + hw, cy - tw // 2, x_right - hw, cy + tw // 2],
                fill=(255, 255, 255, 250))
    d.polygon([(x_left + hw, cy - hw), (x_left, cy), (x_left + hw, cy + hw)],
              fill=(255, 255, 255, 250))
    d.polygon([(x_right - hw, cy - hw), (x_right, cy), (x_right - hw, cy + hw)],
              fill=(255, 255, 255, 250))
    return img


# ---------------------------------------------------------------------------
# 方案 5：4:3 字标
# ---------------------------------------------------------------------------
def c5():
    img = base((0x1A, 0x1D, 0x24), (0x08, 0x0A, 0x0E), 35, 160)
    from PIL import ImageFont
    d = ImageDraw.Draw(img)
    f = ImageFont.truetype(FONT_BOLD, int(S * 0.42))
    txt = '4:3'
    bb = d.textbbox((0, 0), txt, font=f)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    x, y = (S - tw) // 2 - bb[0], (S - th) // 2 - bb[1]

    layer = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    dl = ImageDraw.Draw(layer)
    dl.text((x, y), txt, font=f, fill=(0x55, 0xB3, 0xFF, 255))
    img.alpha_composite(glow(layer, S * 0.03, 0.85))
    img.alpha_composite(layer)
    return img


# ---------------------------------------------------------------------------
# 方案 6：显示器 + 4:3 屏内高亮
# ---------------------------------------------------------------------------
def c6():
    img = base((0x15, 0x18, 0x1F), (0x08, 0x09, 0x0C), 40, 160)
    cx, cy = S // 2, int(S * 0.46)
    d = ImageDraw.Draw(img)

    bw, bh = p(0.30), p(0.215)
    lw = int(S * 0.026)
    d.rounded_rectangle([cx - bw, cy - bh, cx + bw, cy + bh],
                        radius=p(0.03), outline=(0xD6, 0xDC, 0xE6, 255), width=lw)
    # 底座
    d.line([cx, cy + bh, cx, cy + bh + p(0.07)], fill=(0xD6, 0xDC, 0xE6, 255), width=lw)
    d.line([cx - p(0.10), cy + bh + p(0.07), cx + p(0.10), cy + bh + p(0.07)],
           fill=(0xD6, 0xDC, 0xE6, 255), width=lw)

    # 屏内 4:3 高亮块
    hw, hh = p(0.145), p(0.109)
    layer = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    dl = ImageDraw.Draw(layer)
    dl.rounded_rectangle([cx - hw, cy - hh, cx + hw, cy + hh],
                         radius=p(0.012), fill=(0x55, 0xB3, 0xFF, 235))
    img.alpha_composite(glow(layer, S * 0.03, 0.8))
    img.alpha_composite(layer)
    return img


# ---------------------------------------------------------------------------
CANDS = [
    ('c1', '拉伸条', c1),
    ('c2', '霓虹准星', c2),
    ('c3', '透视拉宽', c3),
    ('c4', '粗箭头', c4),
    ('c5', '4:3 字标', c5),
    ('c6', '显示器', c6),
]


def main():
    os.makedirs(OUT, exist_ok=True)
    made = []
    for key, name, fn in CANDS:
        big = fn()
        im = big.resize((SIZE, SIZE), Image.LANCZOS)
        path = os.path.join(OUT, key + '.png')
        im.save(path)
        made.append((key, name, im))
        print('  %-4s %-8s -> %s' % (key, name, os.path.basename(path)))

    # 拼一张对比图：上面 192px 大图，下面 48px 小图（检查小尺寸辨识度）
    from PIL import ImageFont
    pad, cell = 16, 200
    W = len(made) * cell + pad
    H = 200 + 120 + 40
    sheet = Image.new('RGB', (W, H), (18, 20, 24))
    d = ImageDraw.Draw(sheet)
    try:
        f = ImageFont.truetype(FONT_CJK, 15)
        fs = ImageFont.truetype(FONT_CJK, 12)
    except OSError:
        f = fs = None
    for i, (key, name, im) in enumerate(made):
        x = pad + i * cell
        sheet.paste(im.resize((176, 176), Image.LANCZOS), (x, 20), im.resize((176, 176), Image.LANCZOS))
        d.text((x, 206), '%s  %s' % (key, name), fill=(230, 234, 240), font=f)
        small = im.resize((48, 48), Image.LANCZOS)
        sheet.paste(small, (x, 236), small)
        small2 = im.resize((24, 24), Image.LANCZOS)
        sheet.paste(small2, (x + 60, 248), small2)
        d.text((x + 60, 280), '48 / 24px', fill=(120, 128, 140), font=fs)
    sheet.save(os.path.join(OUT, 'sheet.png'))
    print('对比图 ->', os.path.join(OUT, 'sheet.png'))


if __name__ == '__main__':
    main()
