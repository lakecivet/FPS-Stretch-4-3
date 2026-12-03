# -*- coding: utf-8 -*-
"""
点开主界面横幅右上角的「菜单」按钮，然后抓屏确认弹出菜单渲染正常。
TrackPopupMenu 会阻塞 UI 线程，所以这里必须用 PostMessage 异步触发。
用法: python tools/menu_test.py [输出名]
"""
import ctypes
import ctypes.wintypes as wt
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from screenshot import grab, write_png  # noqa: E402

user32 = ctypes.WinDLL('user32', use_last_error=True)

IDC_BTN_MENU = 1034
BM_CLICK = 0x00F5

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, 'build')


def main():
    try:
        ctypes.WinDLL('shcore').SetProcessDpiAwareness(2)
    except OSError:
        user32.SetProcessDPIAware()

    name = sys.argv[1] if len(sys.argv) > 1 else 'shotMenu'

    hwnd = user32.FindWindowW('DisplaySwitchWnd', None)
    if not hwnd:
        print('没找到主窗口')
        return
    user32.SetForegroundWindow(hwnd)
    time.sleep(0.3)

    btn = user32.GetDlgItem(hwnd, IDC_BTN_MENU)
    print('menu btn hwnd =', btn)
    if not btn:
        return
    r = wt.RECT()
    user32.GetWindowRect(btn, ctypes.byref(r))
    print('btn rect =', r.left, r.top, r.right, r.bottom)

    user32.PostMessageW(btn, BM_CLICK, 0, 0)
    time.sleep(1.2)

    # 菜单从按钮下方展开，往下抓 560 高、往左多抓 260 宽
    l = r.left - 260
    t = r.bottom - 12
    w, h = 720, 560
    cw, ch, bgra = grab((l, t, l + w, t + h))
    out = os.path.join(BUILD, name + '.png')
    write_png(out, cw, ch, bgra)
    print('saved', out, cw, ch)

    # 收掉菜单（TrackPopupMenu 认 WM_CANCELMODE）
    user32.PostMessageW(hwnd, 0x001F, 0, 0)


if __name__ == '__main__':
    main()
