# -*- coding: utf-8 -*-
"""
一站式界面验收：自己拉起 DisplaySwitch.exe → 截图 → 点菜单 → 截菜单 → 收尾。
必须在「一条命令」里跑完，因为命令结束后子进程会被回收。
用法: python tools/ui_check.py [场景]
     场景 = menu(默认) | main | log
"""
import ctypes
import ctypes.wintypes as wt
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from screenshot import grab, write_png  # noqa: E402

user32 = ctypes.WinDLL('user32', use_last_error=True)
gdi32 = ctypes.WinDLL('gdi32', use_last_error=True)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, 'build')
EXE = os.path.join(ROOT, 'DisplaySwitch.exe')

IDC_BTN_MENU = 1020
IDC_LB_DAILY = 1023
IDC_SET_CHK_EXTERNAL = 1038
IDC_SET_APPLY = 1040
WM_COMMAND = 0x0111
WM_CLOSE = 0x0010
WM_CANCELMODE = 0x001F
BM_CLICK = 0x00F5
PW_RENDERFULLCONTENT = 2

SRCCOPY = 0x00CC0020


def dpi_aware():
    try:
        ctypes.WinDLL('shcore').SetProcessDpiAwareness(2)
    except OSError:
        user32.SetProcessDPIAware()


def proc_of(hwnd):
    pid = wt.DWORD()
    user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
    return pid.value


def launch():
    # 已在跑就复用
    h = user32.FindWindowW('DisplaySwitchWnd', None)
    if h:
        return None, h
    p = subprocess.Popen([EXE], cwd=ROOT,
                         creationflags=0x00000008 | 0x00000200)  # DETACHED | NEW_GROUP
    for _ in range(60):
        h = user32.FindWindowW('DisplaySwitchWnd', None)
        if h:
            time.sleep(0.6)
            return p, h
        time.sleep(0.1)
    raise RuntimeError('窗口没起来')


def shot_window(hwnd, name):
    """PrintWindow 抓整窗（含标题栏），只截自己窗口，不影响用户。"""
    r = wt.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(r))
    w, h = r.right - r.left, r.bottom - r.top
    hdc = user32.GetDC(0)
    mem = gdi32.CreateCompatibleDC(hdc)
    bmp = gdi32.CreateCompatibleBitmap(hdc, w, h)
    gdi32.SelectObject(mem, bmp)
    mem2 = gdi32.CreateCompatibleDC(hdc)
    bmp2 = gdi32.CreateCompatibleBitmap(hdc, w, h)
    gdi32.SelectObject(mem2, bmp2)
    gdi32.BitBlt(mem2, 0, 0, w, h, mem, 0, 0, SRCCOPY)
    user32.PrintWindow(hwnd, mem2, PW_RENDERFULLCONTENT)

    class BIH(ctypes.Structure):
        _fields_ = [('biSize', wt.DWORD), ('biWidth', wt.LONG), ('biHeight', wt.LONG),
                    ('biPlanes', wt.WORD), ('biBitCount', wt.WORD), ('biCompression', wt.DWORD),
                    ('biSizeImage', wt.DWORD), ('biXPelsPerMeter', wt.LONG),
                    ('biYPelsPerMeter', wt.LONG), ('biClrUsed', wt.DWORD),
                    ('biClrImportant', wt.DWORD)]

    class BI(ctypes.Structure):
        _fields_ = [('bmiHeader', BIH), ('bmiColors', wt.DWORD * 3)]

    bi = BI()
    bi.bmiHeader.biSize = ctypes.sizeof(BIH)
    bi.bmiHeader.biWidth = w
    bi.bmiHeader.biHeight = -h
    bi.bmiHeader.biPlanes = 1
    bi.bmiHeader.biBitCount = 32
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mem2, bmp2, 0, h, buf, ctypes.byref(bi), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteObject(bmp2)
    gdi32.DeleteDC(mem)
    gdi32.DeleteDC(mem2)
    user32.ReleaseDC(0, hdc)
    out = os.path.join(BUILD, name + '.png')
    write_png(out, w, h, buf.raw)
    print('saved', out, '(%dx%d)' % (w, h))
    return out


def shot_screen(rect, name):
    w, h, bgra = grab(rect)
    out = os.path.join(BUILD, name + '.png')
    write_png(out, w, h, bgra)
    print('saved', out, '(%dx%d)' % (w, h))
    return out


def main():
    dpi_aware()
    scene = sys.argv[1] if len(sys.argv) > 1 else 'menu'

    p, hwnd = launch()
    user32.SetForegroundWindow(hwnd)
    time.sleep(0.4)
    print('hwnd=0x%X pid=%d' % (hwnd, proc_of(hwnd)))

    try:
        if scene == 'min':
            user32.SetWindowPos(hwnd, 0, 200, 120, 1320, 1050, 0x0004)
            time.sleep(0.6)
            shot_window(hwnd, 'ui_min')

        elif scene == 'main':
            shot_window(hwnd, 'ui_main')

        elif scene == 'log':
            user32.PostMessageW(hwnd, WM_COMMAND, 2010, 0)   # IDM_M_LOG
            time.sleep(1.0)
            lg = user32.FindWindowW('DisplaySwitchLogWnd', None)
            print('log wnd =', lg)
            if lg:
                shot_window(lg, 'ui_log')

        elif scene == 'preset':
            btn = user32.GetDlgItem(hwnd, 1002)          # IDC_BTN_TOGGLE
            r = wt.RECT(); user32.GetWindowRect(btn, ctypes.byref(r))
            user32.PostMessageW(btn, BM_CLICK, 0, 0)
            time.sleep(1.2)
            l, t = r.left - 20, r.bottom - 6
            shot_screen((l, t, l + 460, t + 320), 'ui_preset')
            user32.PostMessageW(hwnd, WM_CANCELMODE, 0, 0)
            time.sleep(0.3)

        elif scene == 'settings':
            user32.PostMessageW(hwnd, WM_COMMAND, 2015, 0)   # IDM_M_SETTINGS
            time.sleep(1.0)
            sw = user32.FindWindowW('DisplaySwitchSetWnd', None)
            print('settings wnd =', sw)
            if sw:
                shot_window(sw, 'ui_settings')

        elif scene == 'applydaily':
            lb = user32.GetDlgItem(hwnd, IDC_LB_DAILY)     # IDC_LB_DAILY
            user32.SendMessageW(lb, 0x0186, 0, 0)       # LB_SETCURSEL 0
            user32.SendMessageW(hwnd, WM_COMMAND, (1 << 16) | IDC_LB_DAILY, 0)  # LBN_SELCHANGE
            time.sleep(4.0)
            user32.PostMessageW(hwnd, WM_COMMAND, 2010, 0)   # 打开日志
            time.sleep(1.0)
            lg = user32.FindWindowW('DisplaySwitchLogWnd', None)
            if lg:
                shot_window(lg, 'ui_log2')

        elif scene == 'ext':
            user32.PostMessageW(hwnd, WM_COMMAND, 2015, 0)   # 打开设置
            time.sleep(1.0)
            sw = user32.FindWindowW('DisplaySwitchSetWnd', None)
            print('settings wnd =', sw)
            ck = user32.GetDlgItem(sw, IDC_SET_CHK_EXTERNAL) # IDC_SET_CHK_EXTERNAL
            print('checkbox =', ck)
            user32.PostMessageW(ck, BM_CLICK, 0, 0)          # 勾上
            time.sleep(0.4)
            shot_window(sw, 'ui_set_ext')
            user32.PostMessageW(sw, WM_COMMAND, IDC_SET_APPLY, 0)  # 保存并关闭
            time.sleep(1.2)

        elif scene == 'sel':
            lb = user32.GetDlgItem(hwnd, 1015)          # IDC_LB_MODE
            user32.SendMessageW(lb, 0x0186, 3, 0)       # LB_SETCURSEL
            user32.SendMessageW(lb, 0x00F5, 0, 0)       # BM_CLICK 让焦点到位
            time.sleep(0.5)
            shot_window(hwnd, 'ui_sel')

        else:  # menu
            btn = user32.GetDlgItem(hwnd, IDC_BTN_MENU)
            print('menu btn =', btn)
            r = wt.RECT()
            user32.GetWindowRect(btn, ctypes.byref(r))
            print('btn rect =', r.left, r.top, r.right, r.bottom)
            user32.PostMessageW(btn, BM_CLICK, 0, 0)
            time.sleep(1.2)
            # 弹出菜单是独立顶层窗口（类 #32768），从按钮下方展开
            l, t = r.left - 40, r.bottom - 6
            shot_screen((l, t, l + 400, t + 420), 'ui_menu')
            user32.PostMessageW(hwnd, WM_CANCELMODE, 0, 0)
            time.sleep(0.3)
    finally:
        # v1.1.0 起 WM_CLOSE 只是「收到托盘」，必须发 IDM_EXIT 才真正退出
        user32.PostMessageW(hwnd, WM_COMMAND, 2003, 0)   # IDM_EXIT
        time.sleep(0.3)
        if p:
            try:
                p.wait(timeout=3)
            except subprocess.TimeoutExpired:
                p.kill()


if __name__ == '__main__':
    main()
