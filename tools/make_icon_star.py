# -*- coding: utf-8 -*-
"""
用 k7「星芒」生成程序图标 src/icon.ico。

关键点：大图（256）和任务栏小图（16/24）不是同一张图缩下来的。
  星芒的辉光缩到 16px 会糊成一团灰，所以小尺寸单独处理：
  加粗星臂、压缩辉光、提高对比，保证 16px 下仍是一个锐利星形。

用法: python tools/make_icon_star.py
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import icon_cool as ic   # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_ICO = os.path.join(ROOT, 'src', 'icon.ico')
PREVIEW = os.path.join(ROOT, 'build', 'icons2')

SIZES = [16, 24, 32, 48, 64, 128, 256]


def star_master(arm=0.062, glow=0.022, radius_scale=1.0):
    """按给定星臂粗细 / 辉光强度画一张 1024 的母版"""
    ic_arm, ic_glow = arm, glow
    # 复用 k7 的画法，但允许调参数
    S = ic.S
    img = Image.new('RGBA', (S, S), (8, 8, 14, 255))
    img.alpha_composite(ic.radial_spot(ic.p(0.5), ic.p(0.5), ic.p(0.8), (0x2A, 0x10, 0x5A), 235))
    img.alpha_composite(ic.radial_spot(ic.p(0.5), ic.p(0.5), ic.p(0.32), (0x00, 0xB4, 0xFF), 120))

    cx = cy = S // 2
    R = ic.p(0.40 * radius_scale)
    w = ic.p(ic_arm)
    import math
    tips = []
    for i in range(4):
        a = math.pi / 2 * i
        tips.append((cx + R * math.cos(a), cy + R * math.sin(a)))
    poly = []
    for i, tip in enumerate(tips):
        nxt = tips[(i + 1) % 4]
        poly.append(tip)
        mx = (tip[0] + nxt[0]) / 2
        my = (tip[1] + nxt[1]) / 2
        poly.append((mx * 0.30 + cx * 0.70, my * 0.30 + cy * 0.70))

    layer = ic.new_rgba()
    ImageDraw.Draw(layer).polygon(poly, fill=(255, 255, 255, 250))
    img.alpha_composite(ic.bloom(layer, S * ic_glow, 3))

    core = ic.new_rgba()
    ImageDraw.Draw(core).ellipse([cx - ic.p(0.05), cy - ic.p(0.05),
                                  cx + ic.p(0.05), cy + ic.p(0.05)],
                                 fill=(0xBF, 0xF6, 0xFF, 255))
    img.alpha_composite(ic.bloom(core, S * 0.018, 2))
    # 必须走一遍统一收尾：裁圆角 + 暗角 + 噪点。
    # 少了这步，导出的图标是方角的（第一次就栽在这）。
    return ic.finish(img, vignette=95, grain=5)


def small_variant(size):
    """小尺寸专用：星臂更粗、辉光更收、星尖更锐"""
    base = star_master(arm=0.105, glow=0.010, radius_scale=0.94)
    im = base.resize((size, size), Image.LANCZOS)
    # 缩完再提一点对比，否则 16px 会发灰
    r, g, b, a = im.split()
    from PIL import ImageEnhance
    im = ImageEnhance.Contrast(im.convert('RGB')).enhance(1.18).convert('RGBA')
    im.putalpha(a)
    return im


def main():
    os.makedirs(PREVIEW, exist_ok=True)
    big = star_master()                      # 1024 母版，给大尺寸用
    frames = []
    for s in SIZES:
        if s <= 32:
            im = small_variant(s)
        else:
            im = big.resize((s, s), Image.LANCZOS)
        frames.append(im)
        im.save(os.path.join(PREVIEW, 'ico_%d.png' % s))
        print('  %3dpx ok' % s)

    # 以最大那张为准写 ICO，其余尺寸单独塞进去
    frames[-1].save(OUT_ICO, format='ICO',
                    sizes=[(s, s) for s in SIZES],
                    append_images=frames[:-1])
    print('写出', OUT_ICO, os.path.getsize(OUT_ICO), 'bytes')


if __name__ == '__main__':
    main()
