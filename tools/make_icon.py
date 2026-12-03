# -*- coding: utf-8 -*-
"""
生成程序图标 src/icon.ico —— 四角星芒。

设计要点：
  大图（128/256）和小图（16/24/32）不是同一张缩下来的。
  星芒的辉光缩到 16px 会糊成一团灰，所以小尺寸单独渲染：
  星臂加粗、辉光压缩、对比度提高，保证 16px 下仍是一个锐利星形。

用法: python tools/make_icon.py
      python tools/make_icon.py preview     # 额外导出一张各尺寸对比图
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

S = 1024                       # 母版画布（4 倍超采样，最终最大只有 256）
SIZES = [16, 24, 32, 48, 64, 128, 256]

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_ICO = os.path.join(ROOT, 'src', 'icon.ico')
OUT_PREVIEW = os.path.join(ROOT, 'icon-preview.png')


# ---------------------------------------------------------------------------
# 基础件
# ---------------------------------------------------------------------------
def new_rgba():
    return Image.new('RGBA', (S, S), (0, 0, 0, 0))


def p(v):
    """0..1 归一化坐标 -> 像素"""
    return int(v * S)


def radial_spot(cx, cy, r, color, alpha=200):
    """一团柔和的光斑（高斯糊出来的径向渐变）"""
    layer = new_rgba()
    ImageDraw.Draw(layer).ellipse([cx - r, cy - r, cx + r, cy + r],
                                  fill=color + (alpha,))
    return layer.filter(ImageFilter.GaussianBlur(r * 0.55))


def bloom(layer, radius, passes=3):
    """多级模糊叠出来的辉光"""
    out = new_rgba()
    for i in range(passes):
        g = layer.filter(ImageFilter.GaussianBlur(radius * (1 + i * 1.6)))
        g.putalpha(g.getchannel('A').point(lambda v: int(v * (0.75 ** i))))
        out.alpha_composite(g)
    out.alpha_composite(layer)
    return out


def finish(img, vignette=95, grain=5, radius=0.225):
    """收尾：暗角 + 噪点 + 裁圆角。
    ⚠ 少了裁圆角这步，导出的图标是方角的 —— 踩过一次。"""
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
    m = Image.new('L', (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, S - 1, S - 1],
                                        radius=int(S * radius), fill=255)
    img.putalpha(Image.composite(img.getchannel('A'),
                                 Image.new('L', (S, S), 0), m))
    return img


# ---------------------------------------------------------------------------
# 星芒
# ---------------------------------------------------------------------------
def star_master(arm=0.062, glow=0.022, radius_scale=1.0):
    """按给定星臂粗细 / 辉光强度画一张母版"""
    img = Image.new('RGBA', (S, S), (8, 8, 14, 255))
    img.alpha_composite(radial_spot(p(0.5), p(0.5), p(0.8), (0x2A, 0x10, 0x5A), 235))
    img.alpha_composite(radial_spot(p(0.5), p(0.5), p(0.32), (0x00, 0xB4, 0xFF), 120))

    cx = cy = S // 2
    R = p(0.40 * radius_scale)
    tips = []
    for i in range(4):
        a = math.pi / 2 * i
        tips.append((cx + R * math.cos(a), cy + R * math.sin(a)))

    # 星尖之间用「往中心收」的控制点做出内凹，不然是菱形不是星芒
    poly = []
    for i, tip in enumerate(tips):
        nxt = tips[(i + 1) % 4]
        poly.append(tip)
        mx, my = (tip[0] + nxt[0]) / 2, (tip[1] + nxt[1]) / 2
        poly.append((mx * 0.30 + cx * 0.70, my * 0.30 + cy * 0.70))

    layer = new_rgba()
    ImageDraw.Draw(layer).polygon(poly, fill=(255, 255, 255, 250))
    img.alpha_composite(bloom(layer, S * glow, 3))

    core = new_rgba()
    ImageDraw.Draw(core).ellipse([cx - p(0.05), cy - p(0.05),
                                  cx + p(0.05), cy + p(0.05)],
                                 fill=(0xBF, 0xF6, 0xFF, 255))
    img.alpha_composite(bloom(core, S * 0.018, 2))
    return finish(img)


def small_variant(size):
    """小尺寸专用：星臂更粗、辉光更收、对比更高"""
    im = star_master(arm=0.105, glow=0.010, radius_scale=0.94)
    im = im.resize((size, size), Image.LANCZOS)
    r, g, b, a = im.split()
    im = ImageEnhance.Contrast(im.convert('RGB')).enhance(1.18).convert('RGBA')
    im.putalpha(a)
    return im


def frames():
    big = star_master()
    out = []
    for s in SIZES:
        out.append(small_variant(s) if s <= 32 else big.resize((s, s), Image.LANCZOS))
    return out


def main():
    ims = frames()
    ims[-1].save(OUT_ICO, format='ICO', sizes=[(s, s) for s in SIZES],
                 append_images=ims[:-1])
    print('写出 %s  %d bytes' % (OUT_ICO, os.path.getsize(OUT_ICO)))

    ims[-1].save(OUT_PREVIEW)
    print('写出 %s' % OUT_PREVIEW)

    if 'preview' in sys.argv:
        pad = 16
        W = sum(SIZES) + pad * (len(SIZES) + 1)
        H = 200
        sheet = Image.new('RGB', (W, H), (32, 34, 40))
        x = pad
        for s, im in zip(SIZES, ims):
            sheet.paste(im, (x, (H - s) // 2), im)
            x += s + pad
        out = os.path.join(ROOT, 'build', 'icon_sizes.png')
        os.makedirs(os.path.dirname(out), exist_ok=True)
        sheet.resize((W * 2, H * 2), Image.LANCZOS).save(out)
        print('写出 %s' % out)


if __name__ == '__main__':
    main()
