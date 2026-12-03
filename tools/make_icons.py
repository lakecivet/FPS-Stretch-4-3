# -*- coding: utf-8 -*-
"""
生成界面用的小图标（线性风格，白色 + alpha 通道）。

运行时再按需要着色，所以这里只画成纯白，alpha 决定形状。
输出 .bin 给 gui.rc 当 RCDATA 编进 exe：
    4 字节宽 + 4 字节高（小端 uint32）+ w*h*4 字节 BGRA（自上而下）

用法: python tools/make_icons.py
"""
import os
import struct
import sys

from PIL import Image, ImageDraw

SIZE = 64          # 最终尺寸（px）
SS = 4             # 超采样倍数：先画 4 倍大，再缩下来
VB = 24.0          # 设计用的 viewBox（按 24×24 画坐标）

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUTDIR = os.path.join(ROOT, 'src', 'icons')


class Canvas:
    """按 24×24 的坐标画，内部自动放大到超采样画布。"""

    def __init__(self):
        self.s = SIZE * SS
        self.k = self.s / VB
        self.img = Image.new('L', (self.s, self.s), 0)
        self.d = ImageDraw.Draw(self.img)
        self.w = int(round(2.2 * self.k))       # 线宽 2.2（viewBox 单位），画到 20px 时约 1.8px

    def p(self, x, y):
        return (x * self.k, y * self.k)

    def line(self, x1, y1, x2, y2):
        a, b = self.p(x1, y1), self.p(x2, y2)
        self.d.line([a, b], fill=255, width=self.w)
        r = self.w / 2.0
        for q in (a, b):                        # 圆头
            self.d.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=255)

    def poly(self, pts, close=False):
        for i in range(len(pts) - 1):
            self.line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1])
        if close:
            self.line(pts[-1][0], pts[-1][1], pts[0][0], pts[0][1])

    def circle(self, cx, cy, r):
        a = self.p(cx - r, cy - r)
        b = self.p(cx + r, cy + r)
        self.d.ellipse([a[0], a[1], b[0], b[1]], outline=255, width=self.w)

    def round_rect(self, x0, y0, x1, y1, r):
        a = self.p(x0, y0)
        b = self.p(x1, y1)
        self.d.rounded_rectangle([a[0], a[1], b[0], b[1]],
                                 radius=r * self.k, outline=255, width=self.w)

    def save(self, name):
        mask = self.img.resize((SIZE, SIZE), Image.LANCZOS)
        out = Image.new('RGBA', (SIZE, SIZE), (255, 255, 255, 0))
        out.putalpha(mask)
        # RGBA -> BGRA
        raw = bytearray(out.tobytes())
        for i in range(0, len(raw), 4):
            raw[i], raw[i + 2] = raw[i + 2], raw[i]
        path = os.path.join(OUTDIR, name + '.bin')
        with open(path, 'wb') as f:
            f.write(struct.pack('<II', SIZE, SIZE))
            f.write(bytes(raw))
        print('  %-14s %d bytes' % (name + '.bin', os.path.getsize(path)))


# ---------------------------------------------------------------------------
# 三个图标
# ---------------------------------------------------------------------------
def icon_expand():
    """切换为真实拉伸：两个对角箭头向外撑开（Lucide maximize-2 的骨架）"""
    c = Canvas()
    c.poly([(15, 3), (21, 3), (21, 9)])
    c.poly([(9, 21), (3, 21), (3, 15)])
    c.line(21, 3, 14.5, 9.5)
    c.line(3, 21, 9.5, 14.5)
    return c


def icon_monitor():
    """回到日常：显示器轮廓 + 底座"""
    c = Canvas()
    c.round_rect(2.5, 4, 21.5, 17, 2.2)
    c.line(12, 17, 12, 20.5)
    c.line(8, 20.5, 16, 20.5)
    return c


def icon_sliders():
    """编辑偏好：三根滑杆，滑块位置错开"""
    c = Canvas()
    rows = [(14.0, 6.5), (9.5, 12.0), (15.5, 17.5)]
    R = 2.6
    for cx, cy in rows:
        c.line(3, cy, cx - R, cy)
        c.circle(cx, cy, R)
        c.line(cx + R, cy, 21, cy)
    return c


def icon_menu():
    """菜单：三根等长横线"""
    c = Canvas()
    for y in (7, 12, 17):
        c.line(4, y, 20, y)
    return c


def main():
    if not os.path.isdir(OUTDIR):
        os.makedirs(OUTDIR)
    print('生成图标 ->', OUTDIR)
    icon_expand().save('ic_expand')
    icon_monitor().save('ic_monitor')
    icon_sliders().save('ic_sliders')
    icon_menu().save('ic_menu')
    print('完成')


if __name__ == '__main__':
    main()
