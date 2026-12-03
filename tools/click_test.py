# -*- coding: utf-8 -*-
"""模拟点击某个控件，前后各截一张图，用来确认自绘控件的状态真的变了。
用法: python tools/click_test.py <控件ID> <输出前缀>
"""
import ctypes, ctypes.wintypes as wt, os, sys, time

user32 = ctypes.WinDLL('user32', use_last_error=True)
gdi32 = ctypes.WinDLL('gdi32', use_last_error=True)
user32.FindWindowW.restype = wt.HWND
user32.GetDlgItem.restype = wt.HWND
user32.GetDC.restype = wt.HDC
# 显式声明原型：ctypes 默认按 C int 解释参数和返回值，
# 句柄在 64 位上会被截断/溢出（CreateCompatibleDC 直接抛 OverflowError）
gdi32.CreateCompatibleDC.argtypes = [wt.HDC]
gdi32.CreateCompatibleDC.restype = wt.HDC
gdi32.CreateCompatibleBitmap.argtypes = [wt.HDC, ctypes.c_int, ctypes.c_int]
gdi32.CreateCompatibleBitmap.restype = wt.HBITMAP
gdi32.SelectObject.argtypes = [wt.HDC, wt.HGDIOBJ]
gdi32.SelectObject.restype = wt.HGDIOBJ
gdi32.GetDIBits.argtypes = [wt.HDC, wt.HBITMAP, wt.UINT, wt.UINT,
                            ctypes.c_void_p, ctypes.c_void_p, wt.UINT]
gdi32.DeleteObject.argtypes = [wt.HGDIOBJ]
gdi32.DeleteDC.argtypes = [wt.HDC]
user32.ReleaseDC.argtypes = [wt.HWND, wt.HDC]
user32.GetWindowRect.argtypes = [wt.HWND, ctypes.POINTER(wt.RECT)]
user32.PrintWindow.argtypes = [wt.HWND, wt.HDC, wt.UINT]

EXE = r'D:/DisplaySwitch/DisplaySwitch.exe'
BM_CLICK = 0x00F5


class BIH(ctypes.Structure):
    _fields_ = [('s', wt.DWORD), ('w', wt.LONG), ('h', wt.LONG), ('p', wt.WORD), ('b', wt.WORD),
                ('c', wt.DWORD), ('si', wt.DWORD), ('x', wt.LONG), ('y', wt.LONG),
                ('u', wt.DWORD), ('i', wt.DWORD)]


class BI(ctypes.Structure):
    _fields_ = [('h', BIH), ('col', wt.DWORD * 3)]


def grab(hwnd):
    r = wt.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(r))
    w, h = r.right - r.left, r.bottom - r.top
    hdc = user32.GetDC(0)
    mem = gdi32.CreateCompatibleDC(hdc)
    bmp = gdi32.CreateCompatibleBitmap(hdc, w, h)
    gdi32.SelectObject(mem, bmp)
    user32.PrintWindow(hwnd, mem, 2)
    bi = BI()
    bi.h.s = ctypes.sizeof(BIH); bi.h.w = w; bi.h.h = -h; bi.h.p = 1; bi.h.b = 32
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mem, bmp, 0, h, buf, ctypes.byref(bi), 0)
    gdi32.DeleteObject(bmp); gdi32.DeleteDC(mem); user32.ReleaseDC(0, hdc)
    return w, h, buf.raw


def accent_ratio(w, buf, x0, y0, x1, y1, h=10**9):
    hit = tot = 0
    y1 = min(y1, h)
    for y in range(y0, y1):
        for x in range(x0, x1):
            o = (y * w + x) * 4
            b, g, r_ = buf[o], buf[o + 1], buf[o + 2]
            tot += 1
            if b > 150 and g > 80 and r_ < 120:
                hit += 1
    return hit / max(tot, 1)


def main():
    ctrl_id = int(sys.argv[1])
    tag = sys.argv[2] if len(sys.argv) > 2 else 'ct'
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from shot_gui import write_png

    # 必须先声明 DPI 感知，否则拿到的控件坐标被系统按缩放虚拟化过，
    # 和 PrintWindow 截出来的物理像素对不上（会截到别的地方）
    try:
        ctypes.WinDLL('shcore').SetProcessDpiAwareness(2)
    except OSError:
        user32.SetProcessDPIAware()

    os.system('taskkill /F /IM DisplaySwitch.exe >nul 2>nul')
    time.sleep(0.8)
    ctypes.windll.shell32.ShellExecuteW(None, 'open', EXE, None, r'D:/DisplaySwitch', 1)
    hwnd = 0
    for _ in range(60):
        time.sleep(0.25)
        hwnd = user32.FindWindowW('DisplaySwitchWnd', None)
        if hwnd:
            break
    if not hwnd:
        print('ERROR: no window'); return 1
    time.sleep(1.2)

    ctl = user32.GetDlgItem(hwnd, ctrl_id)
    rc = wt.RECT(); user32.GetWindowRect(ctl, ctypes.byref(rc))
    # PrintWindow(PW_RENDERFULLCONTENT) 截的是「整窗含标题栏」，所以用窗口相对坐标。
    # 注意别点会弹窗/改系统的按钮（提权、切换模式），窗口一变尺寸就截不到了。
    wr = wt.RECT(); user32.GetWindowRect(hwnd, ctypes.byref(wr))
    x0, y0 = rc.left - wr.left, rc.top - wr.top
    x1, y1 = x0 + (rc.right - rc.left), y0 + (rc.bottom - rc.top)

    w, h, b1 = grab(hwnd)
    before = accent_ratio(w, b1, x0, y0, x1, y1, h)
    write_png('build/%s-before.png' % tag, w, h, b1)
    user32.SendMessageW(ctl, BM_CLICK, 0, 0)
    time.sleep(0.8)
    w, h, b2 = grab(hwnd)
    after = accent_ratio(w, b2, x0, y0, x1, y1, h)
    write_png('build/%s-after.png' % tag, w, h, b2)
    print('控件 %d 区域(%d,%d)-(%d,%d) 高亮像素占比  点击前 %.3f  点击后 %.3f  %s'
          % (ctrl_id, x0, y0, x1, y1, before, after,
             '状态已切换' if abs(before - after) > 0.02 else '没有变化！'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
