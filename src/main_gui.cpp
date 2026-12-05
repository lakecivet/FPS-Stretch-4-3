// =============================================================================
//  main_gui.cpp  --  Win32 图形界面 (DisplaySwitch.exe)  ·  美化版
// -----------------------------------------------------------------------------
//  纯 Win32 API + comctl32，零第三方依赖。核心逻辑全部来自 core.cpp，
//  本文件只负责「界面 + 事件 -> 调用核心 -> 把日志回显到窗口」。
//
//  设计要点：
//    · 自绘按钮（主 / 次 / 危险 三档），圆角 + 悬停反馈 + 禁用态
//    · 卡片式分组（圆角白卡 + 分组标题），替代原先的控件平铺
//    · 顶部状态横幅：状态圆点 + 大标题 + 副标题
//    · 双缓冲绘制，消除闪烁
//
//  命令行：
//      DisplaySwitch.exe                          正常打开图形界面
//      DisplaySwitch.exe --op stretch|daily|...   执行一次后自动退出（供提权子进程使用）
//      DisplaySwitch.exe --elevated               内部标记：本次已被提权拉起
// =============================================================================
#include "core.h"

#include <commctrl.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

// ---------------------------------------------------------------------------
// 主题色（方向 A · 精密桌面工具，供体 Raycast；见 DESIGN.md）
//   整套界面只有这一处调色板，改主题只动这里。
//   核心手法：底接近纯黑、卡片只亮一档、靠 1px 描边而不是明度差分界。
// ---------------------------------------------------------------------------
#define COL_BG          RGB(0x07, 0x08, 0x0A)   // 窗口底（近纯黑，中性不带蓝）
#define COL_CARD        RGB(0x10, 0x11, 0x12)   // 卡片底（只比底亮一档）
#define COL_CARD_LINE   RGB(0x3A, 0x3C, 0x40)   // 卡片 1px 描边（透明卡片下要更实一点）
#define COL_CARD_TOP    RGB(0x2E, 0x30, 0x33)   // 卡片顶边内发光（代替投影）
#define COL_HDR         RGB(0x8B, 0x8F, 0x96)   // 分组标题
#define COL_TEXT        RGB(0xF2, 0xF3, 0xF5)
#define COL_SUBTEXT     RGB(0x9E, 0xA4, 0xAC)
#define COL_MUTED       RGB(0x7C, 0x83, 0x8C)   // 对比度下限，别再往暗调
#define COL_LINE        RGB(0x1E, 0x1F, 0x21)
#define COL_ACCENT      RGB(0x55, 0xB3, 0xFF)   // 天体蓝
#define COL_ACCENT_HI   RGB(0x7A, 0xC6, 0xFF)
#define COL_ACCENT_LO   RGB(0x3E, 0x92, 0xD9)
#define COL_ACCENT_TX   RGB(0x06, 0x13, 0x1C)   // 亮蓝底上的字：必须是深色

#define COL_BTN_BG      RGB(0x17, 0x18, 0x1A)   // 次级按钮（比卡片亮一档）
#define COL_BTN_HOVER   RGB(0x1E, 0x20, 0x23)
#define COL_BTN_DOWN    RGB(0x13, 0x14, 0x16)
#define COL_BTN_LINE    RGB(0x2A, 0x2C, 0x2F)
#define COL_BTN_HI_LINE RGB(0x3A, 0x3D, 0x41)   // 悬停时的描边
#define COL_BTN_DIS_TX  RGB(0x55, 0x5A, 0x61)
#define COL_BTN_DIS_BG  RGB(0x0E, 0x0F, 0x11)

#define COL_INPUT_BG    RGB(0x0A, 0x0B, 0x0D)   // 输入框 / 列表 / 日志底（下沉）
#define COL_INPUT_LINE  RGB(0x26, 0x28, 0x2A)   // 输入框描边
#define COL_LIST_BG     RGB(0x0C, 0x0D, 0x0E)
#define COL_ROW_ALT     RGB(0x13, 0x14, 0x16)   // 列表隔行色（极轻，不要斑马纹）
#define COL_SEL_ROW     RGB(0x14, 0x28, 0x3B)   // 列表选中行：深蓝底
                                                // 系统选中色在近黑底上是一条白灯管，必须自己画
#define COL_HDR_BG      RGB(0x0E, 0x0F, 0x11)   // 列表表头底（比卡片略沉）

#define COL_WARN        RGB(0xF4, 0x6B, 0x5C)   // 警示红
#define COL_WARN_HOVER  RGB(0xFF, 0x8B, 0x7E)
#define COL_WARN_LINE   RGB(0x5E, 0x2E, 0x29)
#define COL_WARN_BG     RGB(0x22, 0x14, 0x12)   // 危险按钮悬停底
#define COL_WARN_DOWN   RGB(0x2C, 0x19, 0x16)

// 状态色（前景 / 横幅底 / 主标题 / 副标题）
#define COL_STRETCH     RGB(0x55, 0xB3, 0xFF)
#define COL_STRETCH_BG  RGB(0x0C, 0x14, 0x1D)
#define COL_STRETCH_TX  RGB(0xCF, 0xE7, 0xFF)
#define COL_STRETCH_SUB RGB(0x76, 0x9F, 0xC9)
#define COL_DAILY       RGB(0x3F, 0xD6, 0x8F)
#define COL_DAILY_BG    RGB(0x0B, 0x18, 0x13)
#define COL_DAILY_TX    RGB(0xC2, 0xF2, 0xDA)
#define COL_DAILY_SUB   RGB(0x6C, 0xA8, 0x8B)
#define COL_UNKNOWN     RGB(0x7C, 0x83, 0x8C)
#define COL_UNKNOWN_BG  RGB(0x12, 0x13, 0x15)
#define COL_UNKNOWN_TX  RGB(0xD2, 0xD6, 0xDB)
#define COL_UNKNOWN_SUB RGB(0x83, 0x8A, 0x93)

// ---------------------------------------------------------------------------
// 控件 ID
// ---------------------------------------------------------------------------
enum {
    IDC_BANNER_TITLE = 1000,
    IDC_BANNER_SUB,
    IDC_BTN_TOGGLE,          // 「切换为真实拉伸」
    IDC_BTN_DAILY,           // 「回到日常」
    IDC_BTN_NVCP,
    IDC_BTN_REFRESH,
    IDC_BTN_ELEVATE,
    IDC_BTN_SAVECFG,
    IDC_BTN_CLEARLOG,
    IDC_BTN_COPYLOG,
    IDC_LV_DISP,
    IDC_LV_MON,
    IDC_CHK_LOG,
    IDC_CHK_ELEV,
    IDC_CHK_DISMON,
    IDC_CHK_ENMON,
    IDC_CHK_NVCP,
    IDC_LBL_DISP,
    IDC_LBL_MON,
    IDC_EDIT_LOG,
    IDC_BTN_MENU,
    // ---- 偏好相关（新）----
    IDC_BTN_SETTINGS,
    IDC_LB_STRETCH,
    IDC_LB_DAILY,
    IDC_LBL_STRETCH,
    IDC_LBL_DAILY,
    // ---- 偏好设置窗口里的控件 ----
    IDC_SET_LB_STRETCH,
    IDC_SET_LB_DAILY,
    IDC_SET_EDIT_STRETCH,
    IDC_SET_EDIT_DAILY,
    IDC_SET_ADD_STRETCH,
    IDC_SET_DEL_STRETCH,
    IDC_SET_UP_STRETCH,
    IDC_SET_DOWN_STRETCH,
    IDC_SET_ADD_DAILY,
    IDC_SET_DEL_DAILY,
    IDC_SET_UP_DAILY,
    IDC_SET_DOWN_DAILY,
    IDC_SET_CHK_EXTERNAL,
    IDC_SET_CHK_KEEP,
    IDC_SET_APPLY,
    IDC_SET_CLOSE
};

#define WM_APP_LOG    (WM_APP + 1)   // wParam=0, lParam=std::wstring*
#define WM_APP_DONE   (WM_APP + 2)   // wParam=退出码
#define WM_APP_TRAY   (WM_APP + 4)
#define WM_APP_REFRESH (WM_APP + 5)  // lParam=RefreshResult*

// 托盘菜单
enum { IDM_SHOW = 2001, IDM_TOGGLE = 2002, IDM_EXIT = 2003, IDM_ABOUT = 2004,
       IDM_M_LOG = 2010, IDM_M_NVCP, IDM_M_SAVECFG, IDM_M_ELEVATE, IDM_M_REFRESH,
       IDM_M_SETTINGS, IDM_M_SAVE, IDM_M_EMERGENCY };

// 按钮档位
// BK_GHOST = 完全透明，只有悬停/按下时才浮出一层极淡的底。
// 用在横幅里的「菜单」上：横幅本身是透明的，再压一块深色方块会像贴了张黑纸。
enum BtnKind { BK_PRIMARY = 0, BK_NORMAL, BK_DANGER, BK_CHECK, BK_GHOST };

// ---------------------------------------------------------------------------
// 全局状态
// ---------------------------------------------------------------------------
static HINSTANCE g_inst   = nullptr;
static HWND      g_hwnd   = nullptr;
static Config    g_cfg;
static bool      g_elevated      = false;
static bool      g_launchedElev = false;
static bool      g_autoExit      = false;   // --op 模式：跑完自动退出
static std::atomic<bool> g_busy(false);
static std::wstring g_mode = L"unknown";    // daily | stretch | unknown
static LRESULT   g_result = 0;

static HFONT g_fUI = nullptr, g_fBig = nullptr, g_fSmall = nullptr,
             g_fLog = nullptr, g_fHead = nullptr, g_fMed = nullptr;
static HBRUSH g_brBg = nullptr, g_brCardBg = nullptr, g_brInputBg = nullptr, g_brListBg = nullptr;

static HWND hBannerTitle = nullptr, hBannerSub = nullptr;
// 主界面只留两个动作按钮（点哪个弹哪个的分辨率选择）+ 横幅上的菜单
static HWND hBtnToggle = nullptr, hBtnDailyBack = nullptr, hBtnMenu = nullptr,
            hBtnSettings = nullptr, hBtnClearLog = nullptr, hBtnCopyLog = nullptr;
static HWND hLvDisp = nullptr, hLvMon = nullptr;
static HWND hLbStretch = nullptr, hLbDaily = nullptr;      // 偏好列表（自绘）
static HWND hLblDisp = nullptr, hLblMon = nullptr, hLblStretch = nullptr,
            hLblDaily = nullptr;
static HWND hLog = nullptr;      // 属于「运行日志」窗口，主窗口里没有日志框

// 自绘复选框的勾选状态（BS_OWNERDRAW 不维护状态，只能自己记）
struct ChkState { HWND h; bool on; };
static std::vector<ChkState> g_chks;

// 卡片 / 分组标题（自绘，无窗口）
struct Group {
    RECT  rc;            // 卡片矩形（客户区坐标）
    RECT  titleRc;       // 标题文字位置
    std::wstring title;
    std::wstring trailing;   // 卡片右上角的小字（可空）
};
static std::vector<Group> g_groups;

static double g_scale = 1.0;      // 系统 DPI 缩放系数（1.0 = 96 DPI）
static int Sc(int v) { return (int)(v * g_scale + 0.5); }

// 卡片内边距 / 圆角：跟着 DPI 缩放（必须在使用之前定义）。
// 注意这些值存的是「已经缩放过」的像素，用的时候直接用，不要再套一层 Sc()。
static int PAD     = 14;    // 卡片内左右留白
static int CARD_R  = 12;    // 卡片圆角
static int BTN_R   = 8;     // 按钮圆角
static int FIELD_R = 6;     // 输入框 / 列表圆角

static NOTIFYICONDATAW g_nid{};
static bool g_trayAdded = false;

// ---------------------------------------------------------------------------
// 小工具
// ---------------------------------------------------------------------------
static void SetWndText(HWND h, const std::wstring& s)
{
    SetWindowTextW(h, s.c_str());
}

static std::wstring GetWndText(HWND h)
{
    int n = GetWindowTextLengthW(h);
    if (n <= 0) return std::wstring();
    std::wstring s((size_t)n + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize((size_t)n);
    return s;
}

static HWND MakeStatic(const wchar_t* text, DWORD style, HWND parent = nullptr)
{
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | style,
                           0, 0, 10, 10, parent ? parent : g_hwnd, nullptr, g_inst, nullptr);
}

// 自绘按钮：BS_OWNERDRAW，档位塞在 GWLP_USERDATA
static HWND MakeButton(const wchar_t* text, int id, BtnKind kind = BK_NORMAL,
                       HWND parent = nullptr)
{
    HWND h = CreateWindowExW(0, L"BUTTON", text,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                             0, 0, 10, 10, parent ? parent : g_hwnd,
                             (HMENU)(INT_PTR)id, g_inst, nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)kind);
    return h;
}

static HWND MakeCheck(const wchar_t* text, int id, HWND parent = nullptr)
{
    // 复选框也自绘：系统主题的勾选框在深色底上是一块白方块，很跳。
    // 注意 BS_OWNERDRAW 不会自动切换勾选状态，状态由 g_chks 自己管。
    HWND h = CreateWindowExW(0, L"BUTTON", text,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                             0, 0, 10, 10, parent ? parent : g_hwnd,
                             (HMENU)(INT_PTR)id, g_inst, nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)BK_CHECK);
    g_chks.push_back({ h, false });
    return h;
}

static bool ChkGet(HWND h)
{
    for (const auto& c : g_chks) if (c.h == h) return c.on;
    return false;
}

static void ChkSet(HWND h, bool on)
{
    for (auto& c : g_chks) if (c.h == h) { c.on = on; break; }
    if (h) InvalidateRect(h, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// 绘图小工具：圆角矩形 / 填充 / 描边 / 文字
// ---------------------------------------------------------------------------
static void FillRoundRect(HDC dc, const RECT& rc, int r, COLORREF fill)
{
    HBRUSH br = CreateSolidBrush(fill);
    HGDIOBJ oldBr = SelectObject(dc, br);
    HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, r * 2, r * 2);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBr);
    DeleteObject(br);
}

static void StrokeRoundRect(HDC dc, const RECT& rc, int r, COLORREF line, int width = 1)
{
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || width <= 0) return;

    int maxr = (w < h ? w : h) / 2;
    if (r > maxr) r = maxr;
    if (r < 2) {                       // 半径太小，退化成直角框
        HBRUSH br = CreateSolidBrush(line);
        FrameRect(dc, &rc, br);
        DeleteObject(br);
        return;
    }

    // 四条直边：本来就是直的，FillRect 就够，不需要抗锯齿
    // 直边往圆角里各多探 1px：圆弧是从直边端点上长出来的，
    // 不重叠的话交界处会留一个 1px 的缺口（看着像断了一截）。
    HBRUSH br = CreateSolidBrush(line);
    RECT t{ rc.left + r - 1, rc.top, rc.right - r + 1, rc.top + width };
    RECT b{ rc.left + r - 1, rc.bottom - width, rc.right - r + 1, rc.bottom };
    RECT l{ rc.left, rc.top + r - 1, rc.left + width, rc.bottom - r + 1 };
    RECT g{ rc.right - width, rc.top + r - 1, rc.right, rc.bottom - r + 1 };
    FillRect(dc, &t, br);
    FillRect(dc, &b, br);
    FillRect(dc, &l, br);
    FillRect(dc, &g, br);
    DeleteObject(br);

    // 四个角：GDI 的 RoundRect 画出来是硬阶梯（150% DPI 下肉眼能看见台阶），
    // 这里逐像素算「到圆弧的距离」当覆盖率，再用 AlphaBlend 叠上去。
    const int halfW = width / 2;
    const float half = width / 2.0f;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = r;
    bi.bmiHeader.biHeight      = -r;
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) { if (dib) DeleteObject(dib); DeleteDC(mem); return; }
    HGDIOBJ oldBmp = SelectObject(mem, dib);

    const float cr = (float)GetRValue(line);
    const float cg = (float)GetGValue(line);
    const float cb = (float)GetBValue(line);

    // 四个角：圆心（窗口坐标）、区域左上角（窗口坐标）
    const int cx[4] = { rc.left + r, rc.right - r, rc.left + r, rc.right - r };
    const int cy[4] = { rc.top + r,  rc.top + r,     rc.bottom - r, rc.bottom - r };
    const int bx[4] = { rc.left,     rc.right - r,   rc.left,      rc.right - r };
    const int by[4] = { rc.top,      rc.top,         rc.bottom - r, rc.bottom - r };

    BYTE* dst = (BYTE*)bits;
    for (int k = 0; k < 4; ++k) {
        for (int y = 0; y < r; ++y) {
            for (int x = 0; x < r; ++x) {
                float px = (float)(bx[k] + x) + 0.5f - (float)cx[k];
                float py = (float)(by[k] + y) + 0.5f - (float)cy[k];
                float d  = sqrtf(px * px + py * py);          // 到圆心距离
                float cov = half + 0.5f - fabsf(d - (float)r);
                if (cov < 0.0f) cov = 0.0f;
                if (cov > 1.0f) cov = 1.0f;
                unsigned a = (unsigned)(cov * 255.0f);
                BYTE* o = dst + ((size_t)y * r + x) * 4;
                o[0] = (BYTE)(cb * a / 255.0f);
                o[1] = (BYTE)(cg * a / 255.0f);
                o[2] = (BYTE)(cr * a / 255.0f);
                o[3] = (BYTE)a;
            }
        }
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(dc, bx[k], by[k], r, r, mem, 0, 0, r, r, bf);
    }
    (void)halfW;

    SelectObject(mem, oldBmp);
    DeleteObject(dib);
    DeleteDC(mem);
}

static void DrawTextAt(HDC dc, const std::wstring& s, RECT rc, HFONT f,
                       COLORREF color, UINT fmt)
{
    HGDIOBJ old = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, s.c_str(), (int)s.size(), &rc, fmt | DT_NOPREFIX);
    SelectObject(dc, old);
}

// ---------------------------------------------------------------------------
// 壁纸（伦敦雨窗，PNG 资源 102 / BMP 兜底 101）
//   照片是阴天灰，原样铺上去白字根本读不出来，所以固定压一层 75% 的黑；
//   卡片再以微透明盖上去，伦敦只在缝隙和面板后面隐约透出来。
//   卡片不能填纯色 —— 一旦半透明，自绘复选框那种「先铺父窗口底色」的做法
//   就会露出一个方块，所以整窗画完要存一份快照给自绘控件当底。
// ---------------------------------------------------------------------------
#include <objidl.h>
#include <gdiplus.h>

#define IDR_WALLPAPER      101   // BMP 兜底
#define IDR_WALLPAPER_PNG  102   // PNG 主资源（体积小 1.5MB）
#define SCRIM_ALPHA    216      // 0..255，越大照片越暗（卡片透明后要靠它保文字对比度）
                                //   202 是卡片还铺底时的值；现在标签也透出壁纸了，再压深一点
// 卡片纯透明：面板只剩 1px 描边 + 顶边光，照片直接透过来。
// 文字就压在照片上了，所以压暗层（SCRIM_ALPHA）要够狠。
#define ALPHA_CARD     0
#define ALPHA_BANNER   0

static HBITMAP g_wallBmp = nullptr, g_scrimBmp = nullptr, g_backBmp = nullptr;
static HDC     g_wallDC  = nullptr, g_scrimDC  = nullptr, g_backDC  = nullptr;
static int     g_wallW = 0, g_wallH = 0, g_backW = 0, g_backH = 0;

// 圆角矩形 + 指定不透明度地叠到目标 DC 上。
// 做法：先用白色画一个圆角矩形当「覆盖率遮罩」（GDI 不写 alpha 字节），
// 再逐像素把覆盖率变成 alpha、把颜色预乘进去，最后 AlphaBlend 贴上去。
// 白色 → 完全覆盖，抗锯齿边是灰的 → 边缘自然过渡。
static void BlendRoundRect(HDC dc, const RECT& rc, int r, COLORREF col, BYTE a)
{
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || a == 0) return;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = w;
    bi.bmiHeader.biHeight      = -h;          // 负 = 自上而下，省得自己翻转
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) return;
    HDC mem = CreateCompatibleDC(dc);
    if (!mem) { DeleteObject(bmp); return; }
    HGDIOBJ ob = SelectObject(mem, bmp);

    memset(bits, 0, (size_t)w * (size_t)h * 4);
    RECT rr{ 0, 0, w, h };
    FillRoundRect(mem, rr, r, RGB(255, 255, 255));

    BYTE* pb = (BYTE*)bits;
    const BYTE cr = GetRValue(col), cg = GetGValue(col), cb = GetBValue(col);
    for (int i = 0; i < w * h; ++i) {
        BYTE* q = pb + i * 4;
        BYTE al = (BYTE)((q[0] * a) / 255);
        q[0] = (BYTE)(cb * al / 255);         // 注意 DIB 是 BGRA
        q[1] = (BYTE)(cg * al / 255);
        q[2] = (BYTE)(cr * al / 255);
        q[3] = al;
    }

    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    AlphaBlend(dc, rc.left, rc.top, w, h, mem, 0, 0, w, h, bf);

    SelectObject(mem, ob);
    DeleteDC(mem);
    DeleteObject(bmp);
}

static bool FinishWallpaper(HDC dc)
{
    if (!g_wallBmp || g_wallW <= 0 || g_wallH <= 0) return false;
    g_wallDC = CreateCompatibleDC(dc);
    if (!g_wallDC) return false;
    SelectObject(g_wallDC, g_wallBmp);
    return true;
}

// PNG 资源经 GDI+ 解码。gdiplus.dll 是系统组件，进程结束时库自己清理。
static bool LoadPngWallpaper(HDC dc, const BYTE* p, DWORD sz)
{
    Gdiplus::GdiplusStartupInput si;
    ULONG_PTR tok = 0;
    if (Gdiplus::GdiplusStartup(&tok, &si, nullptr) != Gdiplus::Ok) return false;

    bool ok = false;
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, sz);
    if (hg) {
        void* m = GlobalLock(hg);
        if (m) { memcpy(m, p, sz); GlobalUnlock(hg); }
        IStream* stream = nullptr;
        if (S_OK == CreateStreamOnHGlobal(hg, FALSE, &stream)) {
            Gdiplus::Bitmap* bmp = Gdiplus::Bitmap::FromStream(stream);
            if (bmp) {
                if (bmp->GetHBITMAP(Gdiplus::Color(0, 0, 0), &g_wallBmp) == Gdiplus::Ok) {
                    g_wallW = (int)bmp->GetWidth();
                    g_wallH = (int)bmp->GetHeight();
                    ok = FinishWallpaper(dc);
                }
                delete bmp;
            }
            stream->Release();
        }
        GlobalFree(hg);
    }
    Gdiplus::GdiplusShutdown(tok);
    return ok;
}

static void LoadWallpaper()
{
    HDC dc = GetDC(nullptr);
    if (!dc) return;

    auto resBytes = [&](int id, const BYTE*& p, DWORD& sz) {
        HRSRC rs = FindResourceW(g_inst, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!rs) return false;
        HGLOBAL hg = LoadResource(g_inst, rs);
        p = hg ? (const BYTE*)LockResource(hg) : nullptr;
        sz = rs ? SizeofResource(g_inst, rs) : 0;
        return p && sz;
    };

    const BYTE* p = nullptr; DWORD sz = 0;
    if (resBytes(IDR_WALLPAPER_PNG, p, sz)) LoadPngWallpaper(dc, p, sz);
    if (!g_wallDC && resBytes(IDR_WALLPAPER, p, sz)) {
        auto* fh = (const BITMAPFILEHEADER*)p;
        auto* ih = (const BITMAPINFOHEADER*)(p + sizeof(BITMAPFILEHEADER));
        if (fh->bfType == 0x4D42 /* 'BM' */) {
            void* bits = nullptr;
            g_wallBmp = CreateDIBSection(dc, (const BITMAPINFO*)ih, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (g_wallBmp && bits) {
                int stride = ((ih->biWidth * ih->biBitCount + 31) / 32) * 4;
                memcpy(bits, p + fh->bfOffBits, (size_t)stride * (size_t)ih->biHeight);
                g_wallW = (int)ih->biWidth;
                g_wallH = (int)ih->biHeight;
                FinishWallpaper(dc);
            }
        }
    }

    // 1x1 纯黑，AlphaBlend 会把它拉满整个窗口当压暗层（黑色预乘后仍是黑）
    BITMAPINFO bi{};
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = 1;
    bi.bmiHeader.biHeight      = -1;
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* sb = nullptr;
    g_scrimBmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &sb, nullptr, 0);
    if (g_scrimBmp && sb) {
        BYTE* q = (BYTE*)sb;
        q[0] = q[1] = q[2] = 0;
        q[3] = SCRIM_ALPHA;
        g_scrimDC = CreateCompatibleDC(dc);
        if (g_scrimDC) SelectObject(g_scrimDC, g_scrimBmp);
    }
    ReleaseDC(nullptr, dc);
}

// 壁纸铺满窗口：等比放大到盖住整个窗口，多出来的居中裁掉（cover）
static void PaintWallpaper(HDC dc, const RECT& rc)
{
    FillRect(dc, &rc, g_brBg);                 // 没图时的兜底底色
    if (!g_wallDC || !g_scrimDC || g_wallW <= 0 || g_wallH <= 0) return;

    int W = rc.right - rc.left, H = rc.bottom - rc.top;
    double s  = (double)W / g_wallW;
    double sy = (double)H / g_wallH;
    if (sy > s) s = sy;
    int dw = (int)(g_wallW * s + 0.5), dh = (int)(g_wallH * s + 0.5);

    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchBlt(dc, (W - dw) / 2, (H - dh) / 2, dw, dh,
               g_wallDC, 0, 0, g_wallW, g_wallH, SRCCOPY);

    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    AlphaBlend(dc, rc.left, rc.top, W, H, g_scrimDC, 0, 0, 1, 1, bf);
}

// 画完壁纸和卡片后存一份快照，给自绘控件（复选框）当底色用
static void CacheBackdrop(HDC src, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    if (!g_backBmp || g_backW != w || g_backH != h) {
        if (g_backDC)  { DeleteDC(g_backDC);      g_backDC  = nullptr; }
        if (g_backBmp) { DeleteObject(g_backBmp); g_backBmp = nullptr; }
        g_backBmp = CreateCompatibleBitmap(src, w, h);
        if (!g_backBmp) return;
        g_backDC = CreateCompatibleDC(src);
        if (!g_backDC) { DeleteObject(g_backBmp); g_backBmp = nullptr; return; }
        SelectObject(g_backDC, g_backBmp);
        g_backW = w; g_backH = h;
    }
    BitBlt(g_backDC, 0, 0, w, h, src, 0, 0, SRCCOPY);
}

// 把按钮所在位置的父窗口底色拷进按钮自己的 DC
static void CopyBackdrop(HDC dc, HWND btn, int w, int h)
{
    // 日志窗口里的按钮不在主窗口的坐标系里，没有快照可用，直接铺窗口底色
    if (!g_backDC || GetParent(btn) != g_hwnd) {
        RECT r{ 0, 0, w, h };
        FillRect(dc, &r, g_brBg);
        return;
    }
    POINT pt{ 0, 0 };
    MapWindowPoints(btn, g_hwnd, &pt, 1);
    BitBlt(dc, 0, 0, w, h, g_backDC, pt.x, pt.y, SRCCOPY);
}

// ---------------------------------------------------------------------------
// 合成缓存：壁纸 + 压暗层 + 卡片 + 描边这一整层「父窗口底」只在必要时画一次，
// 之后的小面积重绘直接从缓存里贴（详见 WM_PAINT）。
// 需要重画缓存的时机：窗口尺寸变了、模式横幅变色了、控件位置动了（Layout）。
// ---------------------------------------------------------------------------
static HBITMAP g_compBmp = nullptr;
static HDC     g_compDC  = nullptr;
static int     g_compW = 0, g_compH = 0;
static bool    g_compDirty = true;

static void InvalidateComposite()
{
    g_compDirty = true;
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// 自绘按钮
// ---------------------------------------------------------------------------
static HWND g_hoverBtn = nullptr;   // 当前鼠标悬停的按钮（用于悬停配色）

// ---------------------------------------------------------------------------
// 界面小图标（RCDATA 201..203）
//   源图是纯白 + alpha，画的时候用目标颜色乘 alpha 着色，所以一套图能用所有配色。
//   格式：4B 宽 + 4B 高（小端）+ w*h*4B BGRA，由 tools/make_icons.py 生成。
// ---------------------------------------------------------------------------
enum { IC_EXPAND = 0, IC_MONITOR, IC_SLIDERS, IC_MENU, IC_COUNT };
#define IDR_ICON_BASE 201

struct IconImg { int w = 0; int h = 0; std::vector<BYTE> px; };
static IconImg g_icons[IC_COUNT];

static void LoadIcons()
{
    for (int i = 0; i < IC_COUNT; ++i) {
        HRSRC hr = FindResourceW(g_inst, MAKEINTRESOURCEW(IDR_ICON_BASE + i), RT_RCDATA);
        if (!hr) continue;
        HGLOBAL hg = LoadResource(g_inst, hr);
        if (!hg) continue;
        const BYTE* p = (const BYTE*)LockResource(hg);
        DWORD sz = SizeofResource(g_inst, hr);
        if (!p || sz < 8) continue;
        int w = (int)(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
        int h = (int)(p[4] | (p[5] << 8) | (p[6] << 16) | (p[7] << 24));
        if (w <= 0 || h <= 0 || (DWORD)(8 + w * h * 4) > sz) continue;
        g_icons[i].w = w;
        g_icons[i].h = h;
        g_icons[i].px.assign(p + 8, p + 8 + (size_t)w * h * 4);
    }
}

// 哪颗按钮配哪个图标
static int IconOf(HWND h)
{
    if (h == hBtnToggle)    return IC_EXPAND;
    if (h == hBtnDailyBack) return IC_MONITOR;
    if (h == hBtnSettings)  return IC_SLIDERS;
    if (h == hBtnMenu)      return IC_MENU;
    return -1;
}

// 把图标按 rc 大小画进去，用 col 着色。
// 源图 64px、实际画到 18~20px，直接 AlphaBlend 拉小会锯齿，
// 所以先按目标尺寸做一次覆盖率平均（盒式降采样），再整块贴上去。
// 降采样结果按「图标 + 目标尺寸」缓存（按钮 hover 翻色只换颜色不换形状，
// 真正贵的逐像素平均没必要每帧重算）。
static void DrawIcon(HDC dc, int id, const RECT& rc, COLORREF col)
{
    if (id < 0 || id >= IC_COUNT) return;
    const IconImg& ic = g_icons[id];
    int dw = rc.right - rc.left, dh = rc.bottom - rc.top;
    if (ic.w <= 0 || dw <= 0 || dh <= 0) return;

    struct IconCacheKey { int id, w, h; };
    static IconCacheKey cached = { -1, 0, 0 };
    static std::vector<BYTE> alpha;

    if (cached.id != id || cached.w != dw || cached.h != dh) {
        alpha.assign((size_t)dw * dh, 0);
        const BYTE* src = ic.px.data();
        for (int y = 0; y < dh; ++y) {
            int sy0 = y * ic.h / dh, sy1 = (y + 1) * ic.h / dh;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            for (int x = 0; x < dw; ++x) {
                int sx0 = x * ic.w / dw, sx1 = (x + 1) * ic.w / dw;
                if (sx1 <= sx0) sx1 = sx0 + 1;
                unsigned sum = 0, n = 0;
                for (int sy = sy0; sy < sy1; ++sy) {
                    const BYTE* row = src + (size_t)sy * ic.w * 4;
                    for (int sx = sx0; sx < sx1; ++sx) { sum += row[sx * 4 + 3]; ++n; }
                }
                alpha[(size_t)y * dw + x] = (BYTE)(n ? sum / n : 0);
            }
        }
        cached = { id, dw, dh };
    }

    BITMAPINFO bi{};
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = dw;
    bi.bmiHeader.biHeight      = -dh;
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(mem);
        return;
    }
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    BYTE* dst = (BYTE*)bits;
    const BYTE cr = GetRValue(col), cg = GetGValue(col), cb = GetBValue(col);
    for (int i = 0; i < dw * dh; ++i) {
        BYTE a = alpha[i];
        BYTE* o = dst + (size_t)i * 4;
        o[0] = (BYTE)(cb * a / 255);        // 预乘 alpha
        o[1] = (BYTE)(cg * a / 255);
        o[2] = (BYTE)(cr * a / 255);
        o[3] = a;
    }

    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    AlphaBlend(dc, rc.left, rc.top, dw, dh, mem, 0, 0, dw, dh, bf);

    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

static int TextWidthOf(HDC dc, HFONT f, const std::wstring& t)
{
    if (t.empty()) return 0;
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz{ 0, 0 };
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
    SelectObject(dc, old);
    return sz.cx;
}

// 按钮文字：带 | 就画两行（上面动作、下面补充说明），不带就一行
//   align 传 DT_CENTER（无图标）或 DT_LEFT（图标在左，文字跟着左对齐）
static void DrawBtnText(HDC dc, const std::wstring& text, RECT rc,
                        COLORREF tx1, COLORREF tx2, UINT align)
{
    size_t bar = text.find(L'|');
    if (bar == std::wstring::npos) {
        DrawTextAt(dc, text, rc, g_fMed, tx1,
                   align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    std::wstring l1 = text.substr(0, bar);
    std::wstring l2 = text.substr(bar + 1);
    int half = (rc.bottom - rc.top) / 2;
    RECT r1 = rc, r2 = rc;
    r1.bottom = rc.top + half + Sc(3);
    r2.top    = rc.top + half + Sc(1);
    DrawTextAt(dc, l1, r1, g_fMed, tx1, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    DrawTextAt(dc, l2, r2, g_fUI,  tx2, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void DrawButton(const DRAWITEMSTRUCT* dis)
{
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    HWND h = dis->hwndItem;
    BtnKind kind = (BtnKind)GetWindowLongPtrW(h, GWLP_USERDATA);
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;
    bool pressed  = (dis->itemState & ODS_SELECTED) != 0;
    bool focus    = (dis->itemState & ODS_FOCUS) != 0;
    bool hover    = (g_hoverBtn == h) && !disabled;

    bool checked  = (kind == BK_CHECK) && ChkGet(h);

    // 底色：从整窗快照里把这颗按钮所在的那块拷过来。
    // 卡片现在是透明的，填纯色会在照片上拍出一个方块；拷底之后下面的
    // 叠色（BlendRoundRect）才是真正半透明的，按钮看起来像一块玻璃片。
    CopyBackdrop(dc, h, rc.right - rc.left, rc.bottom - rc.top);

    RECT r = rc;
    InflateRect(&r, -Sc(1), -Sc(1));
    int radius = BTN_R;

    std::wstring text = GetWndText(h);

    if (kind == BK_CHECK) {
        // 14px 圆角方块 + 勾号，文字紧随其后
        int box = Sc(14);
        int by = (rc.top + rc.bottom - box) / 2;
        RECT br{ rc.left, by, rc.left + box, by + box };
        if (disabled) {
            FillRoundRect(dc, br, Sc(4), COL_BTN_DIS_BG);
            StrokeRoundRect(dc, br, Sc(4), COL_BTN_LINE);
        } else if (checked) {
            FillRoundRect(dc, br, Sc(4), hover ? COL_ACCENT_HI : COL_ACCENT);
        } else {
            FillRoundRect(dc, br, Sc(4), COL_INPUT_BG);
            StrokeRoundRect(dc, br, Sc(4), hover ? COL_ACCENT : COL_BTN_HI_LINE);
        }
        if (checked) {
            // 勾：两条线段（关掉抗锯齿之外的花样，保持锐利）
            HPEN pen = CreatePen(PS_SOLID, Sc(2), disabled ? COL_BTN_DIS_TX : COL_ACCENT_TX);
            HGDIOBJ op = SelectObject(dc, pen);
            int x0 = br.left + Sc(3), y0 = br.top + Sc(7);
            int x1 = br.left + Sc(6), y1 = br.top + Sc(10);
            int x2 = br.left + Sc(11), y2 = br.top + Sc(4);
            POINT pts[3] = { { x0, y0 }, { x1, y1 }, { x2, y2 } };
            Polyline(dc, pts, 3);
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        RECT tr{ br.right + Sc(7), rc.top, rc.right, rc.bottom };
        DrawTextAt(dc, text, tr, g_fUI,
                   disabled ? COL_BTN_DIS_TX : (hover ? COL_TEXT : COL_SUBTEXT),
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        // 不画焦点虚线框：勾选框本身已经足够说明状态，
        // 只在文字外面套一个方框反而像"输入框没生效"。
        return;
    }

    // 带图标的按钮：图标 + 文字作为一个整体居中（只对文字居中的档位生效）
    int     iconId = IconOf(h);
    RECT    irc{ 0, 0, 0, 0 };
    RECT    trc = rc;
    UINT    talign = DT_CENTER;
    if (iconId >= 0) {
        const int iconSz = Sc(20), gap = Sc(10);
        size_t bar = text.find(L'|');
        std::wstring t1 = (bar == std::wstring::npos) ? text : text.substr(0, bar);
        std::wstring t2 = (bar == std::wstring::npos) ? L""  : text.substr(bar + 1);
        int tw = TextWidthOf(dc, g_fMed, t1);
        int tw2 = TextWidthOf(dc, g_fUI, t2);
        if (tw2 > tw) tw = tw2;
        int total = iconSz + gap + tw;
        int x0 = rc.left + ((rc.right - rc.left) - total) / 2;
        if (x0 < rc.left + Sc(8)) x0 = rc.left + Sc(8);
        int cy = (rc.top + rc.bottom) / 2;
        irc = { x0, cy - iconSz / 2, x0 + iconSz, cy + iconSz / 2 };
        trc.left  = x0 + iconSz + gap;
        trc.right = rc.right - Sc(6);
        talign = DT_LEFT;
    }
    auto paintIcon = [&](COLORREF c) {
        if (iconId >= 0) DrawIcon(dc, iconId, irc, c);
    };

    if (kind == BK_PRIMARY) {
        // 主按钮保持实心：它是唯一要抢注意力的东西
        COLORREF bg = pressed ? COL_ACCENT_LO : (hover ? COL_ACCENT_HI : COL_ACCENT);
        if (disabled) bg = RGB(0x1C, 0x1F, 0x23);
        FillRoundRect(dc, r, radius, bg);
        // 两行：上面是动作，下面一行小字说清楚「顺带做了什么」
        paintIcon(disabled ? COL_BTN_DIS_TX : COL_ACCENT_TX);
        DrawBtnText(dc, text, trc,
                    disabled ? COL_BTN_DIS_TX : COL_ACCENT_TX,
                    disabled ? COL_BTN_DIS_TX : RGB(0x11, 0x2E, 0x4A), talign);
    } else if (kind == BK_DANGER) {
        COLORREF bg = COL_BTN_BG, line = COL_WARN_LINE, tx = COL_WARN;
        if (disabled)     { bg = COL_BTN_DIS_BG; line = COL_BTN_LINE; tx = COL_BTN_DIS_TX; }
        else if (pressed) { bg = COL_WARN_DOWN; line = COL_WARN; }
        else if (hover)   { bg = COL_WARN_BG; line = COL_WARN_HOVER; }
        BlendRoundRect(dc, r, radius, bg, pressed ? 235 : (hover ? 215 : 190));
        StrokeRoundRect(dc, r, radius, line);
        DrawTextAt(dc, text, rc, g_fUI, tx, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    } else if (kind == BK_GHOST) {
        // 平时一点底色都不画，完全让壁纸透出来
        COLORREF tx = disabled ? COL_BTN_DIS_TX : (hover ? COL_TEXT : COL_SUBTEXT);
        if (!disabled && (hover || pressed)) {
            BlendRoundRect(dc, r, radius, COL_BTN_BG, pressed ? 170 : 120);
        }
        paintIcon(tx);
        DrawBtnText(dc, text, trc, tx, COL_SUBTEXT, talign);
    } else {
        COLORREF bg = COL_BTN_BG, line = COL_BTN_LINE, tx = COL_TEXT;
        if (disabled)     { bg = COL_BTN_DIS_BG; tx = COL_BTN_DIS_TX; line = COL_BTN_LINE; }
        else if (pressed) { bg = COL_BTN_DOWN; line = COL_ACCENT; }
        else if (hover)   { bg = COL_BTN_HOVER; line = COL_BTN_HI_LINE; }
        BlendRoundRect(dc, r, radius, bg, pressed ? 235 : (hover ? 220 : 200));
        StrokeRoundRect(dc, r, radius, line);
        paintIcon(disabled ? COL_BTN_DIS_TX : tx);
        DrawBtnText(dc, text, trc, disabled ? COL_BTN_DIS_TX : tx,
                    disabled ? COL_BTN_DIS_TX : COL_SUBTEXT, talign);
    }

    if (focus && !disabled) {
        RECT f = r; InflateRect(&f, -Sc(2), -Sc(2));
        StrokeRoundRect(dc, f, radius - Sc(1), COL_BTN_HI_LINE);
    }
}

// 悬停追踪：鼠标下的按钮变化时重绘
static LRESULT CALLBACK ButtonSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR, DWORD_PTR)
{
    switch (msg) {
    case WM_MOUSEMOVE:
        if (g_hoverBtn != h) {
            if (g_hoverBtn) { HWND p = g_hoverBtn; g_hoverBtn = nullptr;
                              InvalidateRect(p, nullptr, FALSE); }
            g_hoverBtn = h;
            InvalidateRect(h, nullptr, FALSE);
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, h, 0 };
            TrackMouseEvent(&tme);
        }
        break;
    case WM_MOUSELEAVE:
        if (g_hoverBtn == h) { g_hoverBtn = nullptr; InvalidateRect(h, nullptr, FALSE); }
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
        // 悬停色跟随按下状态变化
        InvalidateRect(h, nullptr, FALSE);
        break;
    }
    default: break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

// 表格 / 列表的「底」：不铺颜色，改成把窗口快照里对应的那块贴上来。
// 卡片是透明的，这样单元格后面就是壁纸本身，和卡片其它地方连成一片；
// 拿不到快照（比如偏好设置窗口里的列表）才退回纯色底。
static void PaintCellBackdrop(HDC dc, HWND h, const RECT& rc)
{
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    if (w <= 0 || hgt <= 0) return;
    if (g_backDC && GetParent(h) == g_hwnd) {
        POINT pt{ rc.left, rc.top };
        MapWindowPoints(h, g_hwnd, &pt, 1);
        if (BitBlt(dc, rc.left, rc.top, w, hgt, g_backDC, pt.x, pt.y, SRCCOPY)) return;
    }
    HBRUSH br = CreateSolidBrush(COL_BG);
    FillRect(dc, &rc, br);
    DeleteObject(br);
}

// 「可用分辨率」列表是自绘的（LBS_OWNERDRAWFIXED）：
//   系统默认选中态是一条亮色长条，在近黑底上像块白灯管。
//   改成深蓝底 + 左边一道强调竖线，克制得多。
static void DrawModeItem(const DRAWITEMSTRUCT* dis)
{
    if ((int)dis->itemID < 0) return;
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    bool sel = (dis->itemState & ODS_SELECTED) != 0;

    PaintCellBackdrop(dc, dis->hwndItem, rc);

    if (sel) {
        BlendRoundRect(dc, rc, Sc(4), COL_SEL_ROW, 150);
        RECT bar{ rc.left + Sc(3), rc.top + Sc(4), rc.left + Sc(5), rc.bottom - Sc(4) };
        HBRUSH b = CreateSolidBrush(COL_ACCENT);
        FillRect(dc, &bar, b);
        DeleteObject(b);
    }

    wchar_t buf[256] = {0};
    SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, (LPARAM)buf);
    RECT tr = rc;
    tr.left  += Sc(11);
    tr.right -= Sc(4);
    DrawTextAt(dc, buf, tr, g_fUI, COL_TEXT,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

// 表头（Header）自己会用主题色刷一遍底，表头透明的画法就废了。
// 这里只做一件事：把 WM_ERASEBKGND 吃掉，让它别刷，底下父窗口画的壁纸就能透上来。
static LRESULT CALLBACK HeaderNoErase(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                      UINT_PTR, DWORD_PTR)
{
    if (msg == WM_ERASEBKGND) return 1;
    return DefSubclassProc(h, msg, wp, lp);
}

// ListView 交替行色 + 扁平表头（让表格不那么"重"）
//   注意：表头（Header）的 NM_CUSTOMDRAW 是发给「父窗口」（也就是 ListView）的，
//   不是发给自己。所以表头的自绘必须在这个挂在 ListView 上的子类里处理，
//   表头句柄通过 dwRefData 传进来。
static LRESULT CALLBACK ListSubclass(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                     UINT_PTR, DWORD_PTR hdrRef)
{
    if (msg == WM_NOTIFY) {
        LPNMHDR nh = (LPNMHDR)lp;
        if (nh->code != NM_CUSTOMDRAW) return DefSubclassProc(h, msg, wp, lp);

        // --- 列表本体：隔行底色 ---
        if (nh->hwndFrom == h) {
            LPNMLVCUSTOMDRAW cd = (LPNMLVCUSTOMDRAW)lp;
            switch (cd->nmcd.dwDrawStage) {
            case CDDS_PREPAINT:
                return CDRF_NOTIFYITEMDRAW;
            case CDDS_ITEMPREPAINT: {
                // 整行自己画：系统选中态在近黑底上是一条纯白色条，非常刺眼；
                // 而且这两张表是只读信息，选中也没有任何意义，统一按隔行色画就行。
                HDC dc = cd->nmcd.hdc;
                int i = (int)cd->nmcd.dwItemSpec;
                RECT rr = cd->nmcd.rc;
                // 透明底：什么都不画，DC 里本来就是父窗口画好的壁纸。
                // 这两张表是只读信息，选中也没有意义，所以连选中色都不画。
                (void)rr;

                HWND hdr = (HWND)SendMessageW(h, LVM_GETHEADER, 0, 0);
                int ncol = hdr ? Header_GetItemCount(hdr) : 0;
                for (int c = 0; c < ncol; ++c) {
                    RECT cr{};
                    cr.left = c;                  // LVM_GETSUBITEMRECT 用 rc.left 传子项索引
                    if (!SendMessageW(h, LVM_GETSUBITEMRECT, (WPARAM)i, (LPARAM)&cr)) continue;
                    wchar_t buf[512] = {0};
                    LVITEMW it{};
                    it.iSubItem = c;
                    it.pszText = buf;
                    it.cchTextMax = 512;
                    SendMessageW(h, LVM_GETITEMTEXTW, (WPARAM)i, (LPARAM)&it);
                    if (!buf[0]) continue;
                    RECT tr = cr;
                    tr.left  += Sc(7);
                    tr.right -= Sc(4);
                    DrawTextAt(dc, buf, tr, g_fUI, COL_TEXT,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
                return CDRF_SKIPDEFAULT;
            }
            default: break;
            }
            return DefSubclassProc(h, msg, wp, lp);
        }

        // --- 表头：扁平深色 ---
        if (hdrRef && nh->hwndFrom == (HWND)hdrRef) {
            LPNMCUSTOMDRAW cd = (LPNMCUSTOMDRAW)lp;
            switch (cd->dwDrawStage) {
            case CDDS_PREPAINT: {
                RECT rc;
                GetClientRect((HWND)hdrRef, &rc);
                // 表头是主题绘制的，连 WM_ERASEBKGND 都拦不住它自己刷底，
                // 所以这里主动把窗口快照里对应的那块贴上去，等于「手动透明」。
                PaintCellBackdrop(cd->hdc, h, rc);
                // 再压一层极淡的暗色：完全透明的话表头和数据区糊在一起，整张表看着"飘"。
                // 表头每一格是 SKIPDEFAULT（只画文字），所以这层暗色能一直留着。
                BlendRoundRect(cd->hdc, rc, Sc(2), RGB(0, 0, 0), 40);
                // 底部一条分隔线
                HPEN pen = CreatePen(PS_SOLID, 1, COL_CARD_LINE);
                HGDIOBJ op = SelectObject(cd->hdc, pen);
                MoveToEx(cd->hdc, rc.left, rc.bottom - 1, nullptr);
                LineTo(cd->hdc, rc.right, rc.bottom - 1);
                SelectObject(cd->hdc, op);
                DeleteObject(pen);
                return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
            }
            case CDDS_POSTPAINT: {
                // 最后一列右边的那条空白带：不属于任何表头项，控制会用自己的主题底色
                // （白色）刷，所以在这里单独补一下。
                int n = Header_GetItemCount((HWND)hdrRef);
                if (n > 0) {
                    RECT lr;
                    lr.left = n - 1;               // HDM_GETITEMRECT 用 rc.left 传入项索引
                    if (Header_GetItemRect((HWND)hdrRef, n - 1, &lr)) {
                        RECT hc;
                        GetClientRect((HWND)hdrRef, &hc);
                        if (lr.right < hc.right) {
                            RECT strip{ lr.right, hc.top, hc.right, hc.bottom };
                            (void)strip;
                        }
                    }
                }
                break;
            }
            case CDDS_ITEMPREPAINT: {
                // 开了视觉样式后，表头每一格都会用主题自己刷一遍底色（深色主题下仍是白的），
                // 只在 PREPAINT 铺底会被盖掉。所以这里返回 CDRF_SKIPDEFAULT 完全接管：
                // 底色、分隔线、文字全部自己画。
                RECT ir = cd->rc;
                // 列之间一条细分隔线
                HPEN pen = CreatePen(PS_SOLID, 1, COL_LINE);
                HGDIOBJ op = SelectObject(cd->hdc, pen);
                MoveToEx(cd->hdc, ir.right - 1, ir.top + Sc(4), nullptr);
                LineTo(cd->hdc, ir.right - 1, ir.bottom - Sc(4));
                SelectObject(cd->hdc, op);
                DeleteObject(pen);
                // 列名（表头项索引 == 列索引）
                wchar_t buf[128] = {0};
                LVCOLUMNW col{};
                col.mask = LVCF_TEXT;
                col.pszText = buf;
                col.cchTextMax = 128;
                if (SendMessageW(h, LVM_GETCOLUMNW, (WPARAM)cd->dwItemSpec, (LPARAM)&col) && buf[0]) {
                    RECT tr = ir;
                    tr.left += Sc(7);
                    tr.right -= Sc(3);
                    DrawTextAt(cd->hdc, buf, tr, g_fUI, COL_SUBTEXT,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
                return CDRF_SKIPDEFAULT;
            }
            default: break;
            }
        }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// 日志 / 输出重定向
// ---------------------------------------------------------------------------
// 日志框的竖向滚动条：装得下就藏起来。
// 系统给 EDIT 画的滚动条在深色底上是一条发亮的浅灰胶囊，很难看；
// 没内容可滚的时候留着它纯粹是视觉噪音。鼠标滚轮和 EM_SCROLLCARET 不受影响。
static void SyncLogScroll()
{
    if (!hLog) return;
    SCROLLINFO si{};
    si.cbSize = sizeof(si);
    si.fMask  = SIF_RANGE | SIF_PAGE;
    if (!GetScrollInfo(hLog, SB_VERT, &si)) return;
    int total = si.nMax - si.nMin + 1;
    ShowScrollBar(hLog, SB_VERT, total > (int)si.nPage);
}

static void AppendToControl(const std::wstring& line)
{
    if (!hLog) return;
    int len = GetWindowTextLengthW(hLog);
    SendMessageW(hLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    std::wstring out = line + L"\r\n";
    SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)out.c_str());
    // 太长就砍掉前半段，避免无限增长
    len = GetWindowTextLengthW(hLog);
    if (len > 240000) {
        SendMessageW(hLog, EM_SETSEL, 0, (LPARAM)(len - 160000));
        SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)L"[... 前面的日志已截断 ...]\r\n");
    }
    SendMessageW(hLog, EM_SETSEL, -1, -1);
    SendMessageW(hLog, EM_SCROLLCARET, 0, 0);
    SyncLogScroll();
}

// 图形版自己产生的日志：同时进窗口和 DisplaySwitch.log
static void AppendLogLine(const std::wstring& line)
{
    AppendToControl(line);
    AppendLog(line);
}

// 核心代码通过这个回调把日志送进窗口（可能来自工作线程）。
// 注意：核心的 Out() 已经写过日志文件了，这里只负责界面。
static void GuiSink(const std::wstring& line, void* /*user*/)
{
    if (!g_hwnd) return;
    if (GetCurrentThreadId() == GetWindowThreadProcessId(g_hwnd, nullptr)) {
        AppendToControl(line);
    } else {
        PostMessageW(g_hwnd, WM_APP_LOG, 0, (LPARAM)new std::wstring(line));
    }
}

// ---------------------------------------------------------------------------
// 控件文字 / 状态同步
// ---------------------------------------------------------------------------
static void SetBusy(bool busy)
{
    g_busy = busy;
    int cmds[] = { IDC_BTN_TOGGLE, IDC_BTN_DAILY, IDC_BTN_SETTINGS, IDC_BTN_MENU };
    for (int c : cmds) EnableWindow(GetDlgItem(g_hwnd, c), busy ? FALSE : TRUE);
    // 状态没有独立的状态栏了，执行中就写在横幅副标题上
    if (busy) SetWndText(hBannerSub, L"正在执行，请稍候 ...");
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void FillList(HWND lv, const std::vector<std::vector<std::wstring>>& rows)
{
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(lv);
    for (size_t i = 0; i < rows.size(); ++i) {
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        it.pszText = const_cast<LPWSTR>(rows[i][0].c_str());
        int idx = (int)SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
        for (size_t c = 1; c < rows[i].size(); ++c) {
            ListView_SetItemText(lv, idx, (int)c, const_cast<LPWSTR>(rows[i][c].c_str()));
        }
    }
    SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lv, nullptr, TRUE);
}

static void FillDisplays(const LiveState& ls)
{
    std::vector<std::vector<std::wstring>> rows;
    for (size_t i = 0; i < ls.rows.size(); ++i) {
        const auto& r = ls.rows[i];
        std::wstring res = r.active ? Fmt(L"%ux%u@%uHz", r.width, r.height, r.refresh) : L"—";
        std::wstring pos = r.active ? Fmt(L"(%ld,%ld)", r.x, r.y) : L"—";
        rows.push_back({
            std::to_wstring(i),
            r.active ? L"启用" : L"未启用",
            r.technology,
            r.gdi.empty() ? L"—" : r.gdi,
            res,
            pos,
            r.monitor.empty() ? L"—" : r.monitor,
            r.internal ? L"是" : L""
        });
    }
    if (rows.empty()) rows.push_back({ L"—", L"没有检测到显示路径", L"", L"", L"", L"", L"", L"" });
    FillList(hLvDisp, rows);
}

static void FillMonitors(const std::vector<MonitorDev>& devs)
{
    std::vector<std::vector<std::wstring>> rows;
    for (const auto& d : devs) {
        std::wstring state = d.disabled ? L"已禁用" : (d.started ? L"已启用" : L"未启动");
        rows.push_back({
            state,
            d.hardwareId.empty() ? L"—" : d.hardwareId,
            d.desc.empty() ? L"—" : d.desc,
            d.instanceId,
            d.disableable ? L"是" : L"否",
            d.problem ? std::to_wstring(d.problem) : L"—"
        });
    }
    if (rows.empty()) rows.push_back({ L"—", L"未找到监视器设备", L"", L"", L"", L"" });
    FillList(hLvMon, rows);
}

static void SyncModeScroll();   // 实现在 Layout 前面，这里先声明（FillModes 要用）
static void RoundCorners(HWND ctl);   // 同上：Layout 里要用，实现在下面

// 把 "1280x882" 解析成宽高的 ParsePreset、判断当前分辨率是否命中偏好的
// MatchesAnyPreset 已下沉到 core.cpp（CLI 与 GUI 共用，且单测直接测 core）。
static std::wstring PresetText(const std::wstring& s)
{
    UINT32 w = 0, h = 0, hz = 0;
    if (!ParsePreset(s, w, h, hz)) return s;
    std::wstring t = Fmt(L"%u × %u", w, h);
    if (hz) t += Fmt(L"  ·  %u Hz", hz);
    if (w * 3 == h * 4) t += L"   4:3";
    return t;
}

// 偏好列表填进两个列表框；目标屏当前分辨率命中的那条高亮
static void FillPresets(const LiveState& ls)
{
    SendMessageW(hLbStretch, LB_RESETCONTENT, 0, 0);
    SendMessageW(hLbDaily,   LB_RESETCONTENT, 0, 0);

    // 高亮判断跟 RefreshAll 保持一致：看「拉伸目标」指向的那块屏，
    // 不能写死内置屏（外接屏拉伸时会高亮到错误的屏上）
    std::wstring tgt = g_cfg.stretchTarget;
    if (tgt == L"auto") tgt = (ls.externalActive > 0) ? L"external" : L"internal";
    UINT32 cw = (tgt == L"internal") ? ls.internalW : ls.externalW;
    UINT32 ch = (tgt == L"internal") ? ls.internalH : ls.externalH;

    for (const auto& s : g_cfg.stretchPresets)
        SendMessageW(hLbStretch, LB_ADDSTRING, 0, (LPARAM)PresetText(s).c_str());
    for (const auto& s : g_cfg.dailyPresets)
        SendMessageW(hLbDaily, LB_ADDSTRING, 0, (LPARAM)PresetText(s).c_str());

    if (g_cfg.stretchPresets.empty())
        SendMessageW(hLbStretch, LB_ADDSTRING, 0, (LPARAM)L"（还没设置，点下面「编辑偏好…」）");
    if (g_cfg.dailyPresets.empty())
        SendMessageW(hLbDaily, LB_ADDSTRING, 0, (LPARAM)L"（还没设置，点下面「编辑偏好…」）");

    int si = -1, di = -1;
    for (size_t i = 0; i < g_cfg.stretchPresets.size(); ++i) {
        UINT32 w, h, hz; if (ParsePreset(g_cfg.stretchPresets[i], w, h, hz) && w == cw && h == ch) { si = (int)i; break; }
    }
    for (size_t i = 0; i < g_cfg.dailyPresets.size(); ++i) {
        UINT32 w, h, hz; if (ParsePreset(g_cfg.dailyPresets[i], w, h, hz) && w == cw && h == ch) { di = (int)i; break; }
    }
    SendMessageW(hLbStretch, LB_SETCURSEL, (WPARAM)si, 0);
    SendMessageW(hLbDaily,   LB_SETCURSEL, (WPARAM)di, 0);
    SyncModeScroll();
    SyncLogScroll();
}

// ---------------------------------------------------------------------------
// 刷新界面（只读，不改变系统状态）
// ---------------------------------------------------------------------------
// 枚举（CCD 查询 + SetupAPI 设备表 + EnumDisplaySettings）都是几毫秒到几十毫秒的
// 同步系统调用，全堆在 UI 线程会让界面发顿。改成：RefreshAll 只负责重读配置 +
// 派工作线程，WM_APP_REFRESH 回来后在主线程更新控件。
struct RefreshResult {
    bool ok = false;
    LiveState ls;
    std::vector<MonitorDev> devs;
};

static std::atomic<bool> g_refreshBusy(false);
static bool g_selfHealChecked = false;    // 启动自愈只做一次
static HWND g_setWnd = nullptr;           // 偏好设置窗口（实现在下面；热重载要用它判断开没开）
static void InvalidateComposite();        // 见 WM_PAINT 一节
static void RunOp(const std::wstring& op);

static void ApplyRefresh(RefreshResult* r)
{
    if (!r) return;
    if (!r->ok) {
        g_mode = L"unknown";
        SetWndText(hBannerTitle, L"无法读取当前显示配置");
        SetWndText(hBannerSub, L"请点「刷新」重试；若持续失败，可能是显卡驱动异常。");
        InvalidateRect(g_hwnd, nullptr, FALSE);
        delete r;
        return;
    }
    const LiveState& ls = r->ls;

    std::wstring tgt = g_cfg.stretchTarget;
    if (tgt == L"auto") tgt = (ls.externalActive > 0) ? L"external" : L"internal";
    UINT32 w = (tgt == L"internal") ? ls.internalW : ls.externalW;
    UINT32 h = (tgt == L"internal") ? ls.internalH : ls.externalH;
    UINT32 hz = (tgt == L"internal") ? ls.internalHz : ls.externalHz;

    // 模式判定只看「当前分辨率是不是某个拉伸偏好」—— 开机停在日常分辨率就是日常模式，
    // 不需要任何存档或人工标记。
    bool isStretch = MatchesAnyPreset(g_cfg.stretchPresets, w, h);
    g_mode = isStretch ? L"stretch" : L"daily";

    SetWndText(hBannerTitle, Fmt(L"%s    %ux%u @ %uHz",
                                 isStretch ? L"真实拉伸模式" : L"日常模式", w, h, hz));
    SetWndText(hBannerSub, Fmt(L"%s  ·  %s",
                               tgt == L"internal" ? L"内置屏" : L"外接屏",
                               (tgt == L"internal" ? ls.internalGdi : ls.externalGdi).c_str()));

    // 两个按钮都只写「要做什么」，具体分辨率由弹出菜单选
    SetWndText(hBtnToggle, isStretch
        ? L"切换为真实拉伸|当前已是拉伸"
        : L"切换为真实拉伸|选分辨率 → 禁用监视器");
    SetWndText(hBtnDailyBack, isStretch
        ? L"回到日常|选分辨率 → 启用监视器"
        : L"回到日常|当前已是日常");

    // 没有日常偏好时用「屏幕支持的最大分辨率」兜底 —— 保证「回到日常」永远有目标，
    // 不需要用户先手动存一次基准。
    if (g_cfg.dailyPresets.empty()) {
        std::wstring gdi = ls.internalGdi.empty() ? ls.externalGdi : ls.internalGdi;
        GdiMode best{};
        for (const auto& m : EnumGdiModes(gdi))
            if ((UINT64)m.w * m.h > (UINT64)best.w * best.h) best = m;
        if (best.w) g_cfg.dailyPresets.push_back(Fmt(L"%ux%u", best.w, best.h));
    }

    FillDisplays(ls);
    FillMonitors(r->devs);
    FillPresets(ls);
    InvalidateComposite();

    // ---- 启动自愈：监视器设备残留禁用 ----
    // 切换中途崩溃/断电会让「监视器」设备持久地停在禁用态（CM_Disable 是持久化的）。
    // 只在「不在拉伸模式」时提示：拉伸模式下设备被禁用是正常状态。
    if (!g_selfHealChecked && !g_autoExit) {
        g_selfHealChecked = true;
        if (!isStretch) {
            for (const auto& d : r->devs) {
                if (!d.disabled) continue;
                std::wstring msg =
                    std::wstring(L"检测到「监视器」设备处于禁用状态：\n\n    ")
                    + d.instanceId
                    + L"\n\n这可能是上一次切换被中断留下的（崩溃 / 断电）。\n"
                      L"要现在恢复启用吗？（会请求管理员权限）";
                int a = MessageBoxW(g_hwnd, msg.c_str(), APP_NAME_STR_W,
                                    MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON1);
                if (a == IDYES) RunOp(L"enablemon");
                break;
            }
        }
    }

    delete r;
}

static DWORD WINAPI RefreshThread(LPVOID)
{
    RefreshResult* r = new RefreshResult();
    r->ok = ReadLive(r->ls);
    r->devs = EnumMonitorDevices();
    PostMessageW(g_hwnd, WM_APP_REFRESH, 0, (LPARAM)r);
    return 0;
}

static void RefreshAll(bool logIt)
{
    if (!g_hwnd) return;
    if (logIt) AppendLogLine(L"[i] 正在刷新显示状态 ...");

    // 热重载 display.cfg：改完文件不用重启，刷新一下就生效。
    // 偏好设置窗口开着时不能重读（会覆盖掉改到一半的内容）。
    if (!g_setWnd || !IsWindowVisible(g_setWnd)) {
        g_cfg = LoadCfg();
        if (g_cfg.stretchPresets.empty())
            g_cfg.stretchPresets = { L"1280x882", L"1568x1080", L"1280x1080" };
    }

    if (g_refreshBusy.exchange(true)) return;   // 已有刷新在跑，等它自己回来
    HANDLE th = CreateThread(nullptr, 0, RefreshThread, nullptr, 0, nullptr);
    if (!th) { g_refreshBusy = false; AppendLogLine(L"[!] 无法创建刷新线程"); }
    else CloseHandle(th);
}

// ---------------------------------------------------------------------------
// 执行操作（可带自动提权）
// ---------------------------------------------------------------------------
static int DispatchOp(const std::wstring& op)
{
    // op 可带 "@宽x高[@hz]" 后缀：偏好列表里点出来的分辨率必须编码在 op 里，
    // 因为遇到要提权的操作时会拉起一个全新的子进程（--op <op>），
    // 子进程只读得到 display.cfg 里的默认值 —— 不带后缀的话，
    // 用户选的非默认档会被悄悄丢掉，最后切的还是默认分辨率（v1.1.0 前的真实 bug）。
    Config c = g_cfg;
    std::wstring name = op;
    size_t at = op.find(L'@');
    if (at != std::wstring::npos) {
        name = op.substr(0, at);
        UINT32 w = 0, h = 0, hz = 0;
        if (!ParsePreset(op.substr(at + 1), w, h, hz)) return EXIT_USAGE;
        if      (name == L"stretch") { c.stretchW = w; c.stretchH = h; c.stretchHz = hz; }
        else if (name == L"daily")   { c.dailyW   = w; c.dailyH   = h; c.dailyHz   = hz; }
        else return EXIT_USAGE;
    }
    if (name == L"stretch")   return CmdStretch(c);
    if (name == L"daily")     return CmdDaily(c);
    if (name == L"toggle")    return CmdToggle(c);
    if (name == L"save")      return CmdSave(c, false);
    if (name == L"saveforce") return CmdSave(c, true);
    if (name == L"emergency") return CmdEmergentlyRestore();
    if (name == L"enablemon") return CmdEnableMonitors(c);
    if (name == L"nvcp")      return CmdOpenNvcp();
    return EXIT_USAGE;
}

// 把所选分辨率编码进 op，保证提权子进程拿到同一档分辨率
static std::wstring OpWithRes(const wchar_t* name, UINT32 w, UINT32 h, UINT32 hz)
{
    std::wstring op = name + std::wstring(L"@") + Fmt(L"%ux%u", w, h);
    if (hz) op += Fmt(L"@%u", hz);
    return op;
}

static DWORD WINAPI OpThread(LPVOID param)
{
    std::wstring op = *(std::wstring*)param;
    delete (std::wstring*)param;

    AppendLogLine(L"--------------------------------------------");
    int rc = DispatchOp(op);

    // 权限不足 -> 拉起提权的自己再跑一次（子进程跑完会自己退出）
    if (rc == EXIT_ELEVATION && g_cfg.autoElevate && !g_elevated && !g_launchedElev) {
        Out(L"[i] 该操作需要管理员权限，正在请求提权（会弹出 UAC / 切换过程会闪一个新窗口）...");
        std::vector<std::wstring> args{ L"--op", op };
        DWORD child = EXIT_OK;
        if (RelaunchElevated(args, child, true)) rc = (int)child;
        else                                     rc = EXIT_ELEVATION;
    }

    PostMessageW(g_hwnd, WM_APP_DONE, (WPARAM)rc, 0);
    return 0;
}

static std::wstring g_lastOp;

static void RunOp(const std::wstring& op)
{
    if (g_busy) {
        AppendLogLine(L"[i] 上一步操作还没结束，请稍候 ...");
        return;
    }
    g_lastOp = op;
    SetBusy(true);
    std::wstring* p = new std::wstring(op);
    HANDLE th = CreateThread(nullptr, 0, OpThread, p, 0, nullptr);
    if (!th) { delete p; SetBusy(false); AppendLogLine(L"[!] 无法创建线程"); }
    else CloseHandle(th);
}

// ---------------------------------------------------------------------------
// 托盘
// ---------------------------------------------------------------------------
static HICON AppIcon()
{
    HICON ic = (HICON)LoadImageW(g_inst, L"APPICON", IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    if (!ic) ic = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    if (!ic) ic = LoadIconW(nullptr, IDI_APPLICATION);
    return ic;
}

static void TrayAdd()
{
    if (g_trayAdded) return;
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_APP_TRAY;
    g_nid.hIcon = AppIcon();
    std::wstring tip = Fmt(L"%s —— 显示模式切换", APP_TITLE_STR_W);
    wcsncpy(g_nid.szTip, tip.c_str(), 127);
    g_nid.szTip[127] = L'\0';
    if (Shell_NotifyIconW(NIM_ADD, &g_nid)) g_trayAdded = true;
}

static void TrayRemove()
{
    if (!g_trayAdded) return;
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    g_trayAdded = false;
}

static void ShowLogWindow();      // 实现在下面
static void ShowAbout();

static void ExitApp()
{
    TrayRemove();
    DestroyWindow(g_hwnd);
}

static void ShowTrayMenu(POINT pt)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, IDM_SHOW, L"显示主窗口");
    AppendMenuW(m, MF_STRING, IDM_TOGGLE, L"一键切换拉伸 / 日常");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_M_SAVE,      L"保存日常基准");
    AppendMenuW(m, MF_STRING, IDM_M_EMERGENCY, L"紧急恢复");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_M_LOG, L"运行日志");
    AppendMenuW(m, MF_STRING, IDM_ABOUT, L"关于 / 版本");
    AppendMenuW(m, MF_STRING, IDM_EXIT, L"退出");
    SetForegroundWindow(g_hwnd);
    int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hwnd, nullptr);
    DestroyMenu(m);
    if (cmd == IDM_SHOW)   { ShowWindow(g_hwnd, SW_SHOW); ShowWindow(g_hwnd, SW_RESTORE); SetForegroundWindow(g_hwnd); }
    if (cmd == IDM_TOGGLE) RunOp(L"toggle");
    if (cmd == IDM_M_SAVE) RunOp(L"save");
    if (cmd == IDM_M_EMERGENCY) RunOp(L"emergency");
    if (cmd == IDM_M_LOG)  ShowLogWindow();
    if (cmd == IDM_ABOUT)  ShowAbout();
    if (cmd == IDM_EXIT)   ExitApp();
}

// ---------------------------------------------------------------------------
// 布局
// ---------------------------------------------------------------------------
static void ApplyFont(HWND h, HFONT f)
{
    if (h) SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
}

static void SizeColumns();   // 定义在后面

// 卡片内边距 / 圆角定义在文件上方（靠近 Sc），这里不再重复声明。

// 表格按内容定高：表头 + 行高 × 行数。
// 不这么做的话，只有一行的表会占掉整张卡片，表体是一片比卡片还黑的空洞，
// 看起来像「界面没画完」。不足 minRows 时按 minRows 撑住，避免单行表被压扁。
// 另外：定高之后表格基本不会出滚动条，也就没必要给它套深色主题
// （那套主题会在报表视图里画竖向分隔线，见 WM_CREATE 的注释）。
static int TableHeight(HWND lv, int minRows)
{
    if (!lv) return Sc(60);
    HWND hdr = (HWND)SendMessageW(lv, LVM_GETHEADER, 0, 0);
    int hdrH = 0;
    if (hdr) { RECT r; GetWindowRect(hdr, &r); hdrH = r.bottom - r.top; }
    if (hdrH <= 0) hdrH = Sc(24);

    int rowH = 0;
    if (ListView_GetItemCount(lv) > 0) {
        RECT r;
        if (ListView_GetItemRect(lv, 0, &r, LVIR_BOUNDS)) rowH = r.bottom - r.top;
    }
    if (rowH <= 0) rowH = Sc(22);

    int n = ListView_GetItemCount(lv);
    if (n < minRows) n = minRows;
    return hdrH + rowH * n + Sc(2);
}

// 分辨率列表的竖向滚动条：装得下就藏起来。
// 列表右侧挂一条永远不满的滚动条，看起来像界面没做完。
static void SyncOneListScroll(HWND lb)
{
    if (!lb) return;
    RECT rc;
    GetClientRect(lb, &rc);
    int itemH = (int)SendMessageW(lb, LB_GETITEMHEIGHT, 0, 0);
    int n = (int)SendMessageW(lb, LB_GETCOUNT, 0, 0);
    if (itemH <= 0 || rc.bottom <= rc.top) return;
    ShowScrollBar(lb, SB_VERT, n * itemH > (rc.bottom - rc.top));
}

static void SyncModeScroll()
{
    SyncOneListScroll(hLbStretch);
    SyncOneListScroll(hLbDaily);
}

static void Layout()
{
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int W = rc.right - rc.left;
    int H = rc.bottom - rc.top;
    const int M = Sc(16);        // 窗口外边距（壁纸的相框，别太窄）
    const int G = Sc(12);        // 卡片间距

    g_groups.clear();

    // ---------------- 1. 横幅卡片 ----------------
    int banH = Sc(78);
    RECT rBan{ M, M, W - M, M + banH };
    {
        Group g;
        g.rc = rBan;
        g.title = L"";
        g_groups.push_back(g);
    }
    // 横幅内控件：左侧与分组标题文字对齐（PAD + 竖条宽度 + 间距），
    // 原来在左边画了一个状态圆点，文字被迫右移，和下面每张卡片的标题对不上。
    int dotPad = PAD + Sc(10);
    MoveWindow(hBannerTitle, rBan.left + dotPad, rBan.top + Sc(15),
               rBan.right - rBan.left - dotPad - PAD, Sc(34), TRUE);
    MoveWindow(hBannerSub, rBan.left + dotPad, rBan.top + Sc(48),
               rBan.right - rBan.left - dotPad - PAD, Sc(20), TRUE);
    // 菜单按钮挪到右卡「编辑偏好…」旁边了 —— 横幅只留状态文字，保持通透

    // ---------------- 2. 操作卡片 ----------------
    // 只有两个按钮，各占一半：点哪个就弹哪个的分辨率选择
    int y = rBan.bottom + G;
    int opH = Sc(100);
    RECT rOp{ M, y, W - M, y + opH };
    {
        Group g;
        g.rc = rOp;
        g.title = L"操作";
        g.titleRc = { rOp.left + PAD, rOp.top + Sc(10),
                      rOp.right - PAD, rOp.top + Sc(28) };
        g_groups.push_back(g);
    }
    int innerTop = rOp.top + Sc(36);
    int bigH = Sc(52);
    int bigW = (W - 2 * M - 2 * PAD - G) / 2;
    if (bigW < Sc(180)) bigW = Sc(180);
    MoveWindow(hBtnToggle,    rOp.left + PAD,             innerTop, bigW, bigH, TRUE);
    MoveWindow(hBtnDailyBack, rOp.left + PAD + bigW + G,  innerTop, bigW, bigH, TRUE);

    // ---------------- 3. 中部：左 设备 / 右 设置 ----------------
    // 中段高度按内容算：两张表要多少、设置卡最少要多少，取大的那个。
    // 省下来的高度全部给运行日志 —— 日志才是真需要空间的地方；
    // 以前日志固定 112，剩下的全浪费在两张只有一行的表格底下了。
    int midTop = rOp.bottom + G;
    int leftNeed = Sc(38) + Sc(18) + TableHeight(hLvDisp, 2)
                 + Sc(14) + Sc(18) + TableHeight(hLvMon, 2) + PAD;
    // 主窗口不再放工具条和日志（都收进菜单 / 独立日志窗口了），
    // 中段直接吃到窗口底部：卡片随窗口变高，而不是下面留一大片黑。
    int availMid = H - 2 * M - midTop;
    int midH = availMid;
    if (midH < leftNeed) midH = leftNeed;    // 内容实在挤不下时才反过来压
    if (midH < Sc(212)) midH = Sc(212);

    int rightW = Sc(326);
    if (W < Sc(940)) rightW = Sc(300);
    int leftW = W - 2 * M - rightW - G;
    if (leftW < Sc(320)) leftW = Sc(320);

    // --- 左卡片：显示设备 ---
    // 高度跟右卡齐平。试过让左卡按内容收缩，结果左下角空出一大片照片，
    // 比卡内留白更像"没加载完"，所以还是等高；空白交给透明卡片当呼吸位。
    RECT rDev{ M, midTop, M + leftW, midTop + midH };
    {
        Group g;
        g.rc = rDev;
        g.title = L"显示设备";
        g.titleRc = { rDev.left + PAD, rDev.top + Sc(10),
                      rDev.right - PAD, rDev.top + Sc(28) };
        g_groups.push_back(g);
    }
    int devTop = rDev.top + Sc(38);
    int lvH    = TableHeight(hLvDisp, 2);
    int monLvH = TableHeight(hLvMon, 2);

    // 卡片是透明的，空着的地方看到的是照片，不是黑洞，
    // 所以两张表按内容定高就好，不用撑出一堆空行去填满卡片。
    int needH = Sc(18) + lvH + Sc(14) + Sc(18) + monLvH + PAD;
    int haveH = rDev.bottom - devTop;
    if (needH > haveH) {     // 窗口拉得很矮时才收
        int over = needH - haveH;
        int cut = over < monLvH - Sc(46) ? over : (monLvH - Sc(46) > 0 ? monLvH - Sc(46) : 0);
        monLvH -= cut; over -= cut;
        if (over > 0) lvH = lvH - over > Sc(46) ? lvH - over : Sc(46);
    }
    MoveWindow(hLblDisp, rDev.left + PAD, devTop, leftW - 2 * PAD, Sc(16), TRUE);
    MoveWindow(hLvDisp, rDev.left + PAD, devTop + Sc(18), leftW - 2 * PAD, lvH, TRUE);
    int monTop = devTop + Sc(18) + lvH + Sc(14);
    MoveWindow(hLblMon, rDev.left + PAD, monTop, leftW - 2 * PAD, Sc(16), TRUE);
    MoveWindow(hLvMon, rDev.left + PAD, monTop + Sc(18), leftW - 2 * PAD, monLvH, TRUE);

    // --- 右卡片：偏好分辨率 ---
    int rx0 = M + leftW + G;
    RECT rSet{ rx0, midTop, rx0 + rightW, midTop + midH };
    {
        Group g;
        g.rc = rSet;
        g.title = L"偏好分辨率";
        g.titleRc = { rSet.left + PAD, rSet.top + Sc(10),
                      rSet.right - PAD, rSet.top + Sc(28) };
        g_groups.push_back(g);
    }
    int ix = rSet.left + PAD;
    int iw = rightW - 2 * PAD;
    int cardTop = rSet.top + Sc(34);
    int cardBot = rSet.bottom - Sc(12);

    const int labelH = Sc(15);
    const int inputH = Sc(23);
    const int btnH   = Sc(28);
    const int gap    = Sc(4);

    // 底部固定：编辑按钮 + 热键
    int btnBlock = btnH + Sc(12);
    int hotBlock = labelH + gap + inputH;
    int avail    = cardBot - cardTop;
    // 两个列表平分剩下的高度（列表内滚动，不会把卡片撑破）
    int listTotal = avail - (labelH + gap) * 2 - Sc(12) * 3 - btnBlock - hotBlock;
    if (listTotal < Sc(90)) listTotal = Sc(90);
    // 列表按内容定高（3 条就 3 行高），多出来的空间留在卡片底部 ——
    // 卡片是透明的，下面空着看到的是壁纸，不是一块死黑的列表框。
    int maxEach = listTotal / 2;
    if (maxEach < Sc(46)) maxEach = Sc(46);
    int lsH = (int)g_cfg.stretchPresets.size() * Sc(22) + Sc(4);
    int ldH = (int)g_cfg.dailyPresets.size()   * Sc(22) + Sc(4);
    if (lsH > maxEach) lsH = maxEach;
    if (ldH > maxEach) ldH = maxEach;
    if (lsH < Sc(46)) lsH = Sc(46);
    if (ldH < Sc(46)) ldH = Sc(46);

    int sy = cardTop;
    MoveWindow(hLblStretch, ix, sy, iw, labelH, TRUE);
    MoveWindow(hLbStretch,  ix, sy + labelH + gap, iw, lsH, TRUE);

    int dy = sy + labelH + gap + lsH + Sc(12);
    MoveWindow(hLblDaily, ix, dy, iw, labelH, TRUE);
    MoveWindow(hLbDaily,  ix, dy + labelH + gap, iw, ldH, TRUE);

    // 底部动作行：编辑偏好 + 菜单，并排放（菜单窄一点，它是入口不是操作）
    int by = dy + labelH + gap + ldH + Sc(12);
    int menuW = Sc(76);
    int setW = iw - menuW - Sc(8);
    if (setW < Sc(120)) { setW = iw - Sc(8); menuW = 0; }
    MoveWindow(hBtnSettings, ix, by, setW, btnH, TRUE);
    if (menuW > 0)
        MoveWindow(hBtnMenu, ix + setW + Sc(8), by, menuW, btnH, TRUE);

    // 再往下整块留白 —— 以后加新功能就往这儿放

    SizeColumns();

    // 系统控件不会自己画圆角，位置都定好之后统一裁一次
    RoundCorners(hLvDisp);
    RoundCorners(hLvMon);
    RoundCorners(hLbStretch);
    RoundCorners(hLbDaily);

    // 控件位置变了，描边卡片那层合成缓存要重画
    InvalidateComposite();
}

static void AddColumns(HWND lv, const std::vector<std::pair<const wchar_t*, int>>& cols)
{
    for (size_t i = 0; i < cols.size(); ++i) {
        LVCOLUMNW c{};
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        c.pszText = const_cast<LPWSTR>(cols[i].first);
        c.cx = cols[i].second;
        c.iSubItem = (int)i;
        SendMessageW(lv, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
    }
}

// 列宽按控件实际宽度等比分配（DPI 缩放后固定像素宽会把文字挤掉）
static void SizeColumns()
{
    static const int dw[] = { 30, 54, 80, 104, 146, 66, 150, 40 };    // 显示器
    static const int mw[] = { 62, 130, 158, 300, 56, 56 };            // 监视器设备

    RECT rc;
    GetClientRect(hLvDisp, &rc);
    int w = rc.right - rc.left - Sc(20);          // 留出竖向滚动条
    int sum = 0; for (int v : dw) sum += v;
    for (int i = 0; i < 8; ++i)
        ListView_SetColumnWidth(hLvDisp, i, (int)((long long)w * dw[i] / sum));

    GetClientRect(hLvMon, &rc);
    w = rc.right - rc.left - Sc(20);
    sum = 0; for (int v : mw) sum += v;
    for (int i = 0; i < 6; ++i)
        ListView_SetColumnWidth(hLvMon, i, (int)((long long)w * mw[i] / sum));

    // 最后一列补到右边缘：表头在「最后一列右边」的那条空白带是控件按主题色自己刷的
    // （白色），表头透明以后会露出一块白斑。把列铺满就从根上没有了。
    GetClientRect(hLvDisp, &rc);
    int total = 0;
    for (int i = 0; i < 8; ++i) total += ListView_GetColumnWidth(hLvDisp, i);
    if (rc.right > total) ListView_SetColumnWidth(hLvDisp, 7,
        ListView_GetColumnWidth(hLvDisp, 7) + (rc.right - total));

    GetClientRect(hLvMon, &rc);
    total = 0;
    for (int i = 0; i < 6; ++i) total += ListView_GetColumnWidth(hLvMon, i);
    if (rc.right > total) ListView_SetColumnWidth(hLvMon, 5,
        ListView_GetColumnWidth(hLvMon, 5) + (rc.right - total));
}

// ---------------------------------------------------------------------------
// 创建子控件
// ---------------------------------------------------------------------------
// 把控件内部的滚动条切成深色主题（"DarkMode_Explorer" 是系统自带的深色部件库）。
// 顺序很关键：先 AllowDarkModeForWindow（uxtheme 序号 133）放行，再 SetWindowTheme，
// 少了第一步主题会被系统忽略，滚动条依旧是白的。
// 拿不到就什么都不做，控件行为不变，只是滚动条保持浅色。
static void ThemeDarkScroll(HWND h)
{
    if (!h) return;
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    if (!ux) ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux) return;
    typedef bool(WINAPI * PFN_ADMFW)(HWND, BOOL);
    typedef HRESULT(WINAPI * PFN_SWT)(HWND, LPCWSTR, LPCWSTR);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
    PFN_ADMFW allow = (PFN_ADMFW)GetProcAddress(ux, MAKEINTRESOURCEA(133));
    PFN_SWT   swt   = (PFN_SWT)GetProcAddress(ux, "SetWindowTheme");
#pragma GCC diagnostic pop
    if (allow) allow(h, TRUE);
    if (swt) swt(h, L"DarkMode_Explorer", nullptr);
}

static void CreateControls()
{
    hBannerTitle = MakeStatic(L"正在读取显示状态 ...", SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS);
    hBannerSub   = MakeStatic(L"", SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS);

    // 主界面只有两个动作按钮：点哪个就弹哪个的分辨率选择
    hBtnMenu       = MakeButton(L"菜单", IDC_BTN_MENU);
    hBtnToggle     = MakeButton(L"切换为真实拉伸", IDC_BTN_TOGGLE, BK_PRIMARY);
    hBtnDailyBack  = MakeButton(L"回到日常", IDC_BTN_DAILY);
    hBtnSettings   = MakeButton(L"编辑偏好…", IDC_BTN_SETTINGS);

    hLblDisp    = MakeStatic(L"显示器", SS_LEFT);
    hLblMon     = MakeStatic(L"监视器设备", SS_LEFT);
    hLblStretch = MakeStatic(L"真实拉伸", SS_LEFT);
    hLblDaily   = MakeStatic(L"日常", SS_LEFT);

    hLvDisp = CreateWindowExW(0, WC_LISTVIEWW, L"",
                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                              0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)IDC_LV_DISP, g_inst, nullptr);
    // ⚠ 这里不能开 LVS_EX_DOUBLEBUFFER：双缓冲是画在离屏位图上的，
    //   而我们为了「透出壁纸」故意不铺底色，离屏位图里就是未初始化的垃圾，
    //   合成上来就是一片雪花。关掉后直接画到窗口 DC，DC 里已经是父窗口画好的背景。
    ListView_SetExtendedListViewStyle(hLvDisp,
        LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP);
    ListView_SetBkColor(hLvDisp, CLR_NONE);
    ListView_SetTextBkColor(hLvDisp, CLR_NONE);
    ListView_SetTextColor(hLvDisp, COL_TEXT);
    AddColumns(hLvDisp, { {L"#", 30}, {L"状态", 54}, {L"接口", 84}, {L"GDI 名", 104},
                          {L"分辨率", 128}, {L"位置", 72}, {L"显示器名", 146}, {L"内置", 42} });

    hLvMon = CreateWindowExW(0, WC_LISTVIEWW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                             0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)IDC_LV_MON, g_inst, nullptr);
    ListView_SetExtendedListViewStyle(hLvMon,
        LVS_EX_FULLROWSELECT | LVS_EX_LABELTIP);
    ListView_SetBkColor(hLvMon, CLR_NONE);
    ListView_SetTextBkColor(hLvMon, CLR_NONE);
    ListView_SetTextColor(hLvMon, COL_TEXT);
    AddColumns(hLvMon, { {L"状态", 62}, {L"硬件 ID", 130}, {L"描述", 158},
                         {L"实例 ID", 300}, {L"可禁用", 56}, {L"问题码", 56} });

    // 两组偏好：直接用列表框，点一下就按那条分辨率切换
    hLbStretch = CreateWindowExW(0, L"LISTBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY |
                                 LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                                 0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)IDC_LB_STRETCH, g_inst, nullptr);
    hLbDaily   = CreateWindowExW(0, L"LISTBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY |
                                 LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                                 0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)IDC_LB_DAILY, g_inst, nullptr);
    SendMessageW(hLbStretch, LB_SETITEMHEIGHT, 0, Sc(22));
    SendMessageW(hLbDaily,   LB_SETITEMHEIGHT, 0, Sc(22));

    // 日志框和它的两个按钮属于「运行日志」窗口，在 CreateLogWindow() 里建
    // 5 个行为开关搬进「偏好设置」窗口了，主界面不再有复选框


    // 给所有自绘按钮装悬停跟踪
    HWND btns[] = { hBtnMenu, hBtnToggle, hBtnDailyBack, hBtnSettings };
    for (HWND b : btns) SetWindowSubclass(b, ButtonSubclass, 0, 0);
    // 列表交替行色 + 表头扁平化（表头句柄塞进 dwRefData，因为表头通知发给 ListView 本身）
    HWND hdr1 = (HWND)SendMessageW(hLvDisp, LVM_GETHEADER, 0, 0);
    HWND hdr2 = (HWND)SendMessageW(hLvMon, LVM_GETHEADER, 0, 0);
    SetWindowSubclass(hLvDisp, ListSubclass, 1, (DWORD_PTR)hdr1);
    SetWindowSubclass(hLvMon, ListSubclass, 2, (DWORD_PTR)hdr2);
    // 表头也要单独关擦除，否则它是黑的（或白的，看主题），和透明表身接不上
    if (hdr1) SetWindowSubclass(hdr1, HeaderNoErase, 3, 0);
    if (hdr2) SetWindowSubclass(hdr2, HeaderNoErase, 4, 0);
}

static void FontAll()
{
    HWND lists[] = { hBtnMenu, hBtnToggle, hBtnDailyBack, hBtnSettings,
                     hLvDisp, hLvMon, hLbStretch, hLbDaily,
                     hLblDisp, hLblMon, hLblStretch, hLblDaily };
    for (HWND h : lists) ApplyFont(h, g_fUI);
    // 全界面只有四级字阶：14 横幅主标题 / 11 卡片标题·主按钮 / 9 正文 / 9 次要（同号靠颜色分层）
    ApplyFont(hBannerTitle, g_fBig);
    ApplyFont(hBannerSub, g_fSmall);
    ApplyFont(hLog, g_fLog);
    ApplyFont(hBtnToggle, g_fMed);
    ApplyFont(hBtnDailyBack, g_fMed);
}

// ---------------------------------------------------------------------------
// 绘制卡片与分组标题
// ---------------------------------------------------------------------------
// 给系统控件（输入框 / 列表框 / 日志框）在卡片上描一圈细边。
// 这些控件本身没有边框，深色下会和卡片糊成一片；描边画在控件外侧 1px，
// 控件自己绘制时不会把它盖掉。
// 把系统控件（表格 / 列表 / 输入框 / 日志框）裁成圆角。
//   SetWindowRgn 的坐标是相对控件自身左上角的窗口坐标，所以从 (0,0) 起算；
//   半径必须和外层 StrokeRoundRect 的 FIELD_R 一致，否则填充和描边会错开。
//   原生控件不会自己画圆角，只能靠 region 裁——代价是边缘没有抗锯齿，
//   半径只有 6 个逻辑像素，看不出来。
static void RoundCorners(HWND ctl)
{
    if (!ctl || !IsWindowVisible(ctl)) return;
    RECT rc;
    GetWindowRect(ctl, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    // +1 是因为 CreateRoundRectRgn 的 right/bottom 是开区间
    HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, FIELD_R * 2, FIELD_R * 2);
    if (!rgn) return;
    if (!SetWindowRgn(ctl, rgn, TRUE)) DeleteObject(rgn);   // 失败时 region 还归我们
}

static void StrokeFieldBorder(HDC dc, HWND ctl)
{
    if (!ctl || !IsWindowVisible(ctl)) return;
    RECT r;
    GetWindowRect(ctl, &r);
    MapWindowPoints(HWND_DESKTOP, g_hwnd, (POINT*)&r, 2);
    InflateRect(&r, Sc(1), Sc(1));
    // 控件现在没有底色（直接压在壁纸上），原来那档 #26282A 基本看不见，
    // 提亮到卡片描边这个量级，表格才有个"范围"
    StrokeRoundRect(dc, r, FIELD_R, COL_CARD_LINE);
}

static void PaintCards(HWND hwnd, HDC dc)
{
    for (const Group& g : g_groups) {
        // 卡片：只比底亮一档的底 + 1px 描边（不靠明度差分界，靠边线）
        RECT r = g.rc;
        BlendRoundRect(dc, r, CARD_R, COL_CARD, ALPHA_CARD);
        StrokeRoundRect(dc, r, CARD_R, COL_CARD_LINE);
        // 顶边 1px 内发光：近黑底上用投影只会糊成一团脏，一道上沿亮线就能读出「浮起来」
        {
            RECT t{ r.left + CARD_R, r.top + Sc(1), r.right - CARD_R, r.top + Sc(1) + Sc(1) };
            HBRUSH br = CreateSolidBrush(COL_CARD_TOP);
            FillRect(dc, &t, br);
            DeleteObject(br);
        }

        // 分组标题：左侧一根强调色短竖条 + 标题
        if (!g.title.empty()) {
            int tx = g.titleRc.left;
            int ty = g.titleRc.top;
            int th = g.titleRc.bottom - g.titleRc.top;
            // 竖条
            RECT bar{ tx, ty + Sc(2), tx + Sc(3), ty + th - Sc(2) };
            HBRUSH br = CreateSolidBrush(COL_ACCENT);
            FillRect(dc, &bar, br);
            DeleteObject(br);
            RECT tr{ tx + Sc(9), ty - Sc(1), g.titleRc.right, ty + th };
            DrawTextAt(dc, g.title, tr, g_fHead, COL_TEXT,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (!g.trailing.empty()) {
                DrawTextAt(dc, g.trailing, g.titleRc, g_fSmall, COL_MUTED,
                           DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
        }
    }

    // 顶部横幅卡片：按状态着色（深色底 + 状态色描边 + 左侧竖条）
    if (!g_groups.empty()) {
        const RECT& r = g_groups[0].rc;
        COLORREF bg = COL_UNKNOWN_BG, accent = COL_UNKNOWN;
        if (g_mode == L"stretch") { bg = COL_STRETCH_BG; accent = COL_STRETCH; }
        else if (g_mode == L"daily") { bg = COL_DAILY_BG; accent = COL_DAILY; }
        BlendRoundRect(dc, r, CARD_R, bg, ALPHA_BANNER);
        StrokeRoundRect(dc, r, CARD_R, accent);

        // 左侧竖条：状态色，位置和普通卡片的分组竖条完全一致（贴 PAD 内缩），
        // 只是更高、更亮一点，作为整张横幅的状态标识
        RECT bar{ r.left + PAD, r.top + Sc(14), r.left + PAD + Sc(3), r.bottom - Sc(14) };
        FillRoundRect(dc, bar, Sc(2), accent);
    }

    // 系统控件的细描边（画在控件外侧，卡片底上留出一圈轮廓）
    HWND fields[] = { hLbStretch, hLbDaily, hLog, hLvDisp, hLvMon };
    for (HWND f : fields) StrokeFieldBorder(dc, f);
}

// ---------------------------------------------------------------------------
// 运行日志窗口（主界面不再常驻日志，需要时从菜单打开）
//   关掉只是隐藏，日志内容一直在，再打开能看到全部历史。
// ---------------------------------------------------------------------------
static HICON AppIcon();
static void UseDarkTitleBar(HWND h);

static HWND g_logWnd = nullptr;

static void ClearLogText()
{
    if (hLog) SetWndText(hLog, L"");
    SyncLogScroll();
}

static void CopyLogText()
{
    if (!hLog) return;
    std::wstring t = GetWndText(hLog);
    if (!OpenClipboard(g_logWnd ? g_logWnd : g_hwnd)) return;
    EmptyClipboard();
    size_t bytes = (t.size() + 1) * sizeof(wchar_t);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (g) {
        memcpy(GlobalLock(g), t.c_str(), bytes);
        GlobalUnlock(g);
        SetClipboardData(CF_UNICODETEXT, g);
    }
    CloseClipboard();
}

static void LogLayout(HWND h)
{
    RECT rc;
    GetClientRect(h, &rc);
    int M = Sc(14), btnW = Sc(112), gap = Sc(10);
    int editW = (rc.right - M) - M - gap - btnW;
    int editH = rc.bottom - 2 * M;
    if (editW < Sc(120)) editW = Sc(120);
    if (editH < Sc(60))  editH = Sc(60);
    MoveWindow(hLog, M, M, editW, editH, TRUE);
    MoveWindow(hBtnClearLog, rc.right - M - btnW, M, btnW, Sc(28), TRUE);
    MoveWindow(hBtnCopyLog,  rc.right - M - btnW, M + Sc(34), btnW, Sc(28), TRUE);
    RoundCorners(hLog);
}

static LRESULT CALLBACK LogWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        hLog = CreateWindowExW(0, L"EDIT", L"",
                               WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                               ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                               0, 0, 10, 10, h, (HMENU)(INT_PTR)IDC_EDIT_LOG, g_inst, nullptr);
        ApplyFont(hLog, g_fLog);
        ThemeDarkScroll(hLog);
        hBtnClearLog = MakeButton(L"清空日志", IDC_BTN_CLEARLOG, BK_NORMAL, h);
        hBtnCopyLog  = MakeButton(L"复制全部日志", IDC_BTN_COPYLOG, BK_NORMAL, h);
        SetWindowSubclass(hBtnClearLog, ButtonSubclass, 0, 0);
        SetWindowSubclass(hBtnCopyLog, ButtonSubclass, 0, 0);
        return 0;

    case WM_SIZE:
        LogLayout(h);
        return 0;

    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDC_BTN_CLEARLOG) ClearLogText();
        if (id == IDC_BTN_COPYLOG)  CopyLogText();
        return 0;
    }

    case WM_DRAWITEM:
        DrawButton((const DRAWITEMSTRUCT*)lp);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_CTLCOLORSTATIC: {
        // 只读多行 EDIT 走的是 CTLCOLORSTATIC（不是 EDIT）
        HDC dc = (HDC)wp;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, COL_INPUT_BG);
        SetTextColor(dc, RGB(0xC3, 0xCB, 0xD8));
        return (LRESULT)g_brInputBg;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, g_brBg);
        if (hLog) {                     // 系统 EDIT 没有边框，给它描一圈
            RECT r;
            GetWindowRect(hLog, &r);
            MapWindowPoints(HWND_DESKTOP, h, (POINT*)&r, 2);
            InflateRect(&r, Sc(1), Sc(1));
            StrokeRoundRect(dc, r, FIELD_R, COL_INPUT_LINE);
        }
        EndPaint(h, &ps);
        return 0;
    }

    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);         // 只是藏起来，日志不丢
        return 0;

    default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void CreateLogWindow()
{
    static bool clsReady = false;
    if (!clsReady) {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = LogWndProc;
        wc.hInstance     = g_inst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon         = AppIcon();
        wc.hIconSm       = AppIcon();
        wc.lpszClassName = L"DisplaySwitchLogWnd";
        RegisterClassExW(&wc);
        clsReady = true;
    }
    g_logWnd = CreateWindowExW(0, L"DisplaySwitchLogWnd",
                               Fmt(L"运行日志 — %s", APP_TITLE_STR_W).c_str(),
                               WS_OVERLAPPEDWINDOW,
                               CW_USEDEFAULT, CW_USEDEFAULT, Sc(880), Sc(560),
                               nullptr, nullptr, g_inst, nullptr);
    if (g_logWnd) {
        UseDarkTitleBar(g_logWnd);
        // 显式定尺寸 + 相对主窗口居中：不依赖 CreateWindowExW 的初始尺寸，
        // 把日志窗口盖在主窗口上而不是缩成一小块。
        RECT mr, lr;
        GetWindowRect(g_hwnd, &mr);
        GetWindowRect(g_logWnd, &lr);
        int lw = Sc(880), lh = Sc(560);
        int lx = mr.left + ((mr.right - mr.left) - lw) / 2;
        int ly = mr.top + ((mr.bottom - mr.top) - lh) / 2;
        SetWindowPos(g_logWnd, HWND_TOP, lx, ly, lw, lh, SWP_NOACTIVATE);
        LogLayout(g_logWnd);        // WM_SIZE 可能在控件建好前就跑过，这里补一次
    }
}

static void ShowLogWindow()
{
    if (!g_logWnd) return;
    ShowWindow(g_logWnd, SW_SHOW);
    ShowWindow(g_logWnd, SW_RESTORE);
    SetForegroundWindow(g_logWnd);
    SyncLogScroll();
}

static void OnCommand(int id, int code);

// 弹出菜单：主界面只留功能按钮，杂项全收在这里。
// 不用系统菜单栏 —— 深色窗口上它是一条白条，非常跳。
static void ShowAppMenu(HWND from)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, IDM_M_SETTINGS,  L"偏好设置(&P)…");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_M_SAVE,      L"保存日常基准(&B)");
    AppendMenuW(m, MF_STRING, IDM_M_EMERGENCY, L"紧急恢复(&E)");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_M_LOG,      L"运行日志(&L)");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_M_REFRESH,  L"刷新状态(&R)");
    AppendMenuW(m, MF_STRING, IDM_M_NVCP,     L"NVIDIA 控制面板(&N)");
    AppendMenuW(m, MF_STRING, IDM_M_SAVECFG,  L"保存设置到 display.cfg(&S)");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_M_ELEVATE,  L"以管理员身份重启(&M)");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, IDM_ABOUT,      L"关于(&A)");
    AppendMenuW(m, MF_STRING, IDM_EXIT,       L"退出(&X)");

    RECT r;
    GetWindowRect(from ? from : g_hwnd, &r);
    SetForegroundWindow(g_hwnd);
    int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                  r.left, r.bottom + Sc(2), 0, g_hwnd, nullptr);
    DestroyMenu(m);
    if (cmd) OnCommand(cmd, 0);
}

static void ShowAbout()
{
    std::wstring t = std::wstring(APP_TITLE_STR_W) + L"\n\n"
                     L"显示模式一键切换：真实拉伸 / 日常\n"
                     L"用真实分辨率做拉伸，不是游戏里的 UI 缩放。\n\n"
                     L"程序目录：\n" + g_paths.dir.wstring() + L"\n\n"
                     L"配置文件：\n" + g_paths.cfg.wstring() + L"\n\n"
                     L"日常基准：\n" + g_paths.dailySnap.wstring();
    MessageBoxW(g_hwnd, t.c_str(), L"关于 赛琳娜真实拉伸", MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------------
// 主窗口过程
// ---------------------------------------------------------------------------
// 卡片里的"字段名"类静态控件（和正文区分开：这些用次要色，不抢注意力）
static bool IsFieldLabel(HWND h)
{
    return h == hLblDisp || h == hLblMon || h == hLblStretch ||
           h == hLblDaily;
}
// ---------------------------------------------------------------------------
// 偏好设置窗口
//   左：真实拉伸偏好   右：日常偏好
//   每条一行，可增删、可上下移（顺序就是弹出菜单里的顺序），底部是几个行为开关。
// ---------------------------------------------------------------------------
static HWND hSetLblS = nullptr, hSetLblD = nullptr;
static HWND hSetLbS = nullptr, hSetLbD = nullptr;
static HWND hSetEditS = nullptr, hSetEditD = nullptr;
static HWND hSetAddS = nullptr, hSetDelS = nullptr, hSetUpS = nullptr, hSetDnS = nullptr;
static HWND hSetAddD = nullptr, hSetDelD = nullptr, hSetUpD = nullptr, hSetDnD = nullptr;
static HWND hSetChk[7] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
static HWND hSetApply = nullptr, hSetClose = nullptr;
static std::vector<std::wstring> g_setStretch, g_setDaily;

static void FillSetList(HWND lb, const std::vector<std::wstring>& v)
{
    if (!lb) return;
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    for (const auto& s : v)
        SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)PresetText(s).c_str());
}

// 把 g_cfg 里的开关回填到 7 个复选框
static void SyncChkFromCfg()
{
    if (!hSetChk[0]) return;
    ChkSet(hSetChk[0], g_cfg.stretchTarget == L"external");
    ChkSet(hSetChk[1], g_cfg.keepExternalOnly);
    ChkSet(hSetChk[2], g_cfg.stretchDisableMonitor);
    ChkSet(hSetChk[3], g_cfg.dailyEnableMonitor);
    ChkSet(hSetChk[4], g_cfg.logEnabled);
    ChkSet(hSetChk[5], g_cfg.openNvcpOnMissing);
    ChkSet(hSetChk[6], g_cfg.autoElevate);
}

static void SetLayout(HWND h)
{
    RECT rc;
    GetClientRect(h, &rc);
    const int M = Sc(16), G = Sc(16);
    const int W = rc.right, H = rc.bottom;
    const int colW = (W - 2 * M - G) / 2;
    const int rowH = Sc(22), inputH = Sc(26), btnH = Sc(28);

    const int chkRows = 4;
    const int botH = chkRows * rowH + Sc(14) + btnH;
    const int listTop = M + Sc(18) + Sc(8);
    int listH = H - listTop - (inputH + Sc(8) + btnH + Sc(14)) - botH - M;
    if (listH < Sc(90)) listH = Sc(90);

    for (int c = 0; c < 2; ++c) {
        const int x = M + c * (colW + G);
        HWND lbl = c ? hSetLblD : hSetLblS;
        HWND lb  = c ? hSetLbD  : hSetLbS;
        HWND ed  = c ? hSetEditD: hSetEditS;
        HWND a   = c ? hSetAddD : hSetAddS;
        HWND d   = c ? hSetDelD : hSetDelS;
        HWND u   = c ? hSetUpD  : hSetUpS;
        HWND dn  = c ? hSetDnD  : hSetDnS;

        MoveWindow(lbl, x, M, colW, Sc(18), TRUE);
        MoveWindow(lb,  x, listTop, colW, listH, TRUE);

        int y = listTop + listH + Sc(8);
        int aw = Sc(76);
        MoveWindow(ed, x, y, colW - aw - Sc(8), inputH, TRUE);
        MoveWindow(a,  x + colW - aw, y, aw, inputH, TRUE);

        y += inputH + Sc(8);
        int bw = (colW - Sc(8) * 2) / 3;
        MoveWindow(d,  x, y, bw, btnH, TRUE);
        MoveWindow(u,  x + bw + Sc(8), y, bw, btnH, TRUE);
        MoveWindow(dn, x + 2 * (bw + Sc(8)), y, colW - 2 * (bw + Sc(8)), btnH, TRUE);
    }

    int cy = H - M - btnH - Sc(14) - chkRows * rowH;
    int hw = (W - 2 * M) / 2;
    for (int i = 0; i < 7; ++i) {
        int col = i % 2, row = i / 2;
        MoveWindow(hSetChk[i], M + col * hw, cy + row * rowH, hw, Sc(19), TRUE);
    }

    const int by = H - M - btnH;
    const int bw2 = Sc(116);
    MoveWindow(hSetClose, W - M - bw2, by, bw2, btnH, TRUE);
    MoveWindow(hSetApply, W - M - 2 * bw2 - Sc(10), by, bw2, btnH, TRUE);

    RoundCorners(hSetLbS);
    RoundCorners(hSetLbD);
    RoundCorners(hSetEditS);
    RoundCorners(hSetEditD);
}

// 增 / 删 / 上移 / 下移 —— 都直接改 g_setStretch / g_setDaily
static void SetEdit(bool stretch, int what)     // 0=add 1=del 2=up 3=down
{
    std::vector<std::wstring>& v = stretch ? g_setStretch : g_setDaily;
    HWND lb = stretch ? hSetLbS : hSetLbD;
    int sel = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0);

    if (what == 0) {
        HWND ed = stretch ? hSetEditS : hSetEditD;
        std::wstring t = TrimW(GetWndText(ed));
        UINT32 w = 0, h = 0, hz = 0;
        if (!ParsePreset(t, w, h, hz)) {
            MessageBoxW(g_setWnd, L"请按「宽x高」的格式填，例如 1280x882。", L"格式不对",
                        MB_OK | MB_ICONWARNING);
            return;
        }
        for (const auto& s : v) {
            UINT32 a = 0, b = 0, c = 0;
            if (ParsePreset(s, a, b, c) && a == w && b == h && c == hz) {
                MessageBoxW(g_setWnd, L"这条已经在列表里了。", L"重复", MB_OK | MB_ICONINFORMATION);
                return;
            }
        }
        if (v.size() >= 16) {
            MessageBoxW(g_setWnd, L"最多 16 条。", L"太多了", MB_OK | MB_ICONINFORMATION);
            return;
        }
        std::wstring norm = Fmt(L"%ux%u", w, h);
        if (hz) norm += Fmt(L"@%u", hz);
        v.push_back(norm);
        SetWndText(ed, L"");
        FillSetList(lb, v);
        SendMessageW(lb, LB_SETCURSEL, (WPARAM)(v.size() - 1), 0);
        return;
    }

    if (sel < 0 || sel >= (int)v.size()) return;

    if (what == 1) {
        v.erase(v.begin() + sel);
        if (sel >= (int)v.size() && sel > 0) --sel;
    } else if (what == 2 && sel > 0) {
        std::swap(v[sel], v[sel - 1]);
        --sel;
    } else if (what == 3 && sel + 1 < (int)v.size()) {
        std::swap(v[sel], v[sel + 1]);
        ++sel;
    } else {
        return;
    }
    FillSetList(lb, v);
    SendMessageW(lb, LB_SETCURSEL, (WPARAM)sel, 0);
}

static void SetApply(HWND h)
{
    g_cfg.stretchPresets      = g_setStretch;
    g_cfg.dailyPresets        = g_setDaily;
    bool useExternal = ChkGet(hSetChk[0]);
    g_cfg.stretchTarget         = useExternal ? L"external" : L"internal";
    // keepExternalOnly 交给用户自己勾（只在外接屏模式下有意义）；
    // 默认仍是关——「程序自己去关内置屏」那段拓扑代码没有硬件实测过
    g_cfg.keepExternalOnly      = ChkGet(hSetChk[1]);
    g_cfg.stretchDisableMonitor = ChkGet(hSetChk[2]);
    g_cfg.dailyEnableMonitor    = ChkGet(hSetChk[3]);
    g_cfg.logEnabled            = ChkGet(hSetChk[4]);
    g_cfg.openNvcpOnMissing     = ChkGet(hSetChk[5]);
    g_cfg.autoElevate           = ChkGet(hSetChk[6]);

    std::wstring err;
    if (SaveCfg(g_cfg, err)) {
        AppendLogLine(Fmt(L"[OK] 偏好已保存到 %s", g_paths.cfg.wstring().c_str()));
        g_logEnabled = g_cfg.logEnabled;
    } else {
        AppendLogLine(L"[!] " + err);
        MessageBoxW(h, err.c_str(), L"保存失败", MB_OK | MB_ICONERROR);
    }
    RefreshAll(false);
    ShowWindow(h, SW_HIDE);
}

static LRESULT CALLBACK SetWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        const DWORD lblStyle = SS_LEFT | SS_CENTERIMAGE;
        hSetLblS = MakeStatic(L"真实拉伸偏好（点条目即切换）", lblStyle, h);
        hSetLblD = MakeStatic(L"日常偏好（点条目即切回）", lblStyle, h);

        for (int c = 0; c < 2; ++c) {
            HWND* plb = c ? &hSetLbD : &hSetLbS;
            *plb = CreateWindowExW(0, L"LISTBOX", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                                   LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                                   0, 0, 10, 10, h,
                                   (HMENU)(INT_PTR)(c ? IDC_SET_LB_DAILY : IDC_SET_LB_STRETCH),
                                   g_inst, nullptr);
            SendMessageW(*plb, LB_SETITEMHEIGHT, 0, Sc(22));
        }

        hSetEditS = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                    0, 0, 10, 10, h, (HMENU)(INT_PTR)IDC_SET_EDIT_STRETCH, g_inst, nullptr);
        hSetEditD = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                    0, 0, 10, 10, h, (HMENU)(INT_PTR)IDC_SET_EDIT_DAILY, g_inst, nullptr);
        // 灰色占位提示：空输入框不写清楚格式，用户根本不知道该填什么
        SendMessageW(hSetEditS, 0x1501 /*EM_SETCUEBANNER*/, TRUE, (LPARAM)L"宽x高，例如 1280x882");
        SendMessageW(hSetEditD, 0x1501, TRUE, (LPARAM)L"宽x高，例如 2560x1600");

        hSetAddS  = MakeButton(L"添加", IDC_SET_ADD_STRETCH,  BK_NORMAL, h);
        hSetDelS  = MakeButton(L"删除", IDC_SET_DEL_STRETCH,  BK_NORMAL, h);
        hSetUpS   = MakeButton(L"上移", IDC_SET_UP_STRETCH,   BK_NORMAL, h);
        hSetDnS   = MakeButton(L"下移", IDC_SET_DOWN_STRETCH, BK_NORMAL, h);
        hSetAddD  = MakeButton(L"添加", IDC_SET_ADD_DAILY,    BK_NORMAL, h);
        hSetDelD  = MakeButton(L"删除", IDC_SET_DEL_DAILY,    BK_NORMAL, h);
        hSetUpD   = MakeButton(L"上移", IDC_SET_UP_DAILY,     BK_NORMAL, h);
        hSetDnD   = MakeButton(L"下移", IDC_SET_DOWN_DAILY,   BK_NORMAL, h);

        // 第 0 项是「拉伸目标」，第 1 项是「只保留一块屏」，其余是行为开关。
        // 外接屏这条路在作者机器上没法实测，所以做成默认关、勾选时自动关掉
        // keep_external_only（避免走「程序自己去关内置屏」那段未验证的拓扑代码）。
        const wchar_t* chkText[7] = {
            L"在外接显示器上拉伸",
            L"拉伸时只保留一块屏（外接屏模式下生效）",
            L"拉伸时禁用监视器设备",
            L"回日常时启用监视器设备",
            L"写日志文件",
            L"缺分辨率时开 NVIDIA 面板",
            L"需要时自动提权"
        };
        const int chkId[7] = { IDC_SET_CHK_EXTERNAL, IDC_SET_CHK_KEEP, IDC_CHK_DISMON, IDC_CHK_ENMON,
                               IDC_CHK_LOG, IDC_CHK_NVCP, IDC_CHK_ELEV };
        for (int i = 0; i < 7; ++i) hSetChk[i] = MakeCheck(chkText[i], chkId[i], h);

        hSetApply = MakeButton(L"保存并关闭", IDC_SET_APPLY, BK_PRIMARY, h);
        hSetClose = MakeButton(L"取消", IDC_SET_CLOSE, BK_NORMAL, h);

        HWND all[] = { hSetAddS, hSetDelS, hSetUpS, hSetDnS,
                       hSetAddD, hSetDelD, hSetUpD, hSetDnD, hSetApply, hSetClose };
        for (HWND b : all) SetWindowSubclass(b, ButtonSubclass, 0, 0);

        HWND fonts[] = { hSetLblS, hSetLblD, hSetLbS, hSetLbD, hSetEditS, hSetEditD,
                         hSetAddS, hSetDelS, hSetUpS, hSetDnS,
                         hSetAddD, hSetDelD, hSetUpD, hSetDnD,
                         hSetChk[0], hSetChk[1], hSetChk[2],
                         hSetChk[3], hSetChk[4], hSetChk[5], hSetChk[6],
                         hSetApply, hSetClose };
        for (HWND f : fonts) ApplyFont(f, g_fUI);

        // 初始值
        g_setStretch = g_cfg.stretchPresets;
        g_setDaily   = g_cfg.dailyPresets;
        FillSetList(hSetLbS, g_setStretch);
        FillSetList(hSetLbD, g_setDaily);
        SyncChkFromCfg();
        ThemeDarkScroll(hSetLbS);
        ThemeDarkScroll(hSetLbD);
        return 0;
    }

    case WM_SIZE:
        SetLayout(h);
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = Sc(640);
        mm->ptMinTrackSize.y = Sc(500);
        return 0;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (code == BN_CLICKED) {
            HWND ctl = GetDlgItem(h, id);
            for (auto& c : g_chks) {
                if (c.h == ctl) { c.on = !c.on; InvalidateRect(ctl, nullptr, FALSE); break; }
            }
        }
        switch (id) {
        case IDC_SET_ADD_STRETCH:  SetEdit(true, 0); break;
        case IDC_SET_DEL_STRETCH:  SetEdit(true, 1); break;
        case IDC_SET_UP_STRETCH:   SetEdit(true, 2); break;
        case IDC_SET_DOWN_STRETCH: SetEdit(true, 3); break;
        case IDC_SET_ADD_DAILY:    SetEdit(false, 0); break;
        case IDC_SET_DEL_DAILY:    SetEdit(false, 1); break;
        case IDC_SET_UP_DAILY:     SetEdit(false, 2); break;
        case IDC_SET_DOWN_DAILY:   SetEdit(false, 3); break;
        case IDC_SET_CHK_EXTERNAL:
            // 勾上就在日志里说清楚前提条件，并按安全默认关掉「只保留一块屏」
            // （用户想开可以再单独勾那项，改成显式选择而不是悄悄覆盖）
            if (ChkGet(hSetChk[0])) {
                ChkSet(hSetChk[1], false);
                AppendLogLine(L"[i] 拉伸目标已改为外接显示器。请先按 Win+P 选「仅第二屏幕」，"
                              L"并确认 4:3 分辨率已在该外接屏上建好。");
            }
            break;
        case IDC_SET_APPLY:        SetApply(h); break;
        case IDC_SET_CLOSE:        ShowWindow(h, SW_HIDE); break;
        case IDC_SET_LB_STRETCH:
            // 双击直接切到那条
            if (code == LBN_DBLCLK) {
                int s = (int)SendMessageW(hSetLbS, LB_GETCURSEL, 0, 0);
                if (s >= 0 && s < (int)g_setStretch.size()) {
                    UINT32 w = 0, hh = 0, hz = 0;
                    if (ParsePreset(g_setStretch[s], w, hh, hz)) {
                        g_cfg.stretchW = w; g_cfg.stretchH = hh; g_cfg.stretchHz = hz;
                        ShowWindow(h, SW_HIDE);
                        RunOp(OpWithRes(L"stretch", w, hh, hz));
                    }
                }
            }
            break;
        case IDC_SET_LB_DAILY:
            if (code == LBN_DBLCLK) {
                int s = (int)SendMessageW(hSetLbD, LB_GETCURSEL, 0, 0);
                if (s >= 0 && s < (int)g_setDaily.size()) {
                    UINT32 w = 0, hh = 0, hz = 0;
                    if (ParsePreset(g_setDaily[s], w, hh, hz)) {
                        g_cfg.dailyW = w; g_cfg.dailyH = hh; g_cfg.dailyHz = hz;
                        ShowWindow(h, SW_HIDE);
                        RunOp(OpWithRes(L"daily", w, hh, hz));
                    }
                }
            }
            break;
        default: break;
        }
        return 0;
    }

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
        if (dis->CtlID == IDC_SET_LB_STRETCH || dis->CtlID == IDC_SET_LB_DAILY) {
            DrawModeItem(dis);
            return TRUE;
        }
        DrawButton(dis);
        return TRUE;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, g_brBg);
        HWND fields[] = { hSetEditS, hSetEditD, hSetLbS, hSetLbD };
        for (HWND f : fields) {
            if (!f || !IsWindowVisible(f)) continue;
            RECT r;
            GetWindowRect(f, &r);
            MapWindowPoints(HWND_DESKTOP, h, (POINT*)&r, 2);
            InflateRect(&r, Sc(1), Sc(1));
            StrokeRoundRect(dc, r, FIELD_R, COL_INPUT_LINE);
        }
        EndPaint(h, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, COL_SUBTEXT);
        return (LRESULT)g_brBg;
    }

    case WM_CTLCOLORLISTBOX:
        // 列表也是透明的：不刷底，行底由 DrawModeItem 贴窗口快照
        SetBkMode((HDC)wp, TRANSPARENT);
        SetTextColor((HDC)wp, COL_TEXT);
        return (LRESULT)GetStockObject(NULL_BRUSH);

    case WM_CTLCOLOREDIT:
        SetBkMode((HDC)wp, OPAQUE);
        SetBkColor((HDC)wp, COL_INPUT_BG);
        SetTextColor((HDC)wp, COL_TEXT);
        return (LRESULT)g_brInputBg;

    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);       // 关掉只是藏起来，改了一半的内容还在
        return 0;

    default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void ShowSettingsWindow()
{
    if (!g_setWnd) {
        static bool clsReady = false;
        if (!clsReady) {
            WNDCLASSEXW wc{};
            wc.cbSize        = sizeof(wc);
            wc.style         = CS_HREDRAW | CS_VREDRAW;
            wc.lpfnWndProc   = SetWndProc;
            wc.hInstance     = g_inst;
            wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
            wc.hIcon         = AppIcon();
            wc.hIconSm       = AppIcon();
            wc.lpszClassName = L"DisplaySwitchSetWnd";
            RegisterClassExW(&wc);
            clsReady = true;
        }
        g_setWnd = CreateWindowExW(0, L"DisplaySwitchSetWnd",
                                   Fmt(L"偏好设置 — %s", APP_TITLE_STR_W).c_str(),
                                   WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                   Sc(780), Sc(560), nullptr, nullptr, g_inst, nullptr);
        if (!g_setWnd) return;
        UseDarkTitleBar(g_setWnd);
        RECT mr, lr;
        GetWindowRect(g_hwnd, &mr);
        GetWindowRect(g_setWnd, &lr);
        int w = Sc(780), hgt = Sc(560);
        int x = mr.left + ((mr.right - mr.left) - w) / 2;
        int y = mr.top + ((mr.bottom - mr.top) - hgt) / 2;
        SetWindowPos(g_setWnd, HWND_TOP, x, y, w, hgt, SWP_NOACTIVATE);
        SetLayout(g_setWnd);
    } else {
        // 每次打开都重新读一遍当前配置，避免上次改到一半的东西残留
        g_setStretch = g_cfg.stretchPresets;
        g_setDaily   = g_cfg.dailyPresets;
        FillSetList(hSetLbS, g_setStretch);
        FillSetList(hSetLbD, g_setDaily);
        SyncChkFromCfg();
        SetLayout(g_setWnd);
    }
    ShowWindow(g_setWnd, SW_SHOW);
    ShowWindow(g_setWnd, SW_RESTORE);
    SetForegroundWindow(g_setWnd);
}

// ---------------------------------------------------------------------------
// 偏好：切换 / 选择菜单
// ---------------------------------------------------------------------------
static void ShowSettingsWindow();

// idx < 0 表示「用列表当前选中的那条」
static void ApplyPreset(bool stretch, int idx)
{
    HWND lb = stretch ? hLbStretch : hLbDaily;
    const std::vector<std::wstring>& list = stretch ? g_cfg.stretchPresets : g_cfg.dailyPresets;
    if (idx < 0 && lb) idx = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0);
    if (idx < 0 || idx >= (int)list.size()) {
        AppendLogLine(L"[i] 还没有可用的偏好，先点「编辑偏好…」加一条。");
        return;
    }
    UINT32 w = 0, h = 0, hz = 0;
    if (!ParsePreset(list[idx], w, h, hz)) {
        AppendLogLine(L"[!] 偏好写法看不懂: " + list[idx]);
        return;
    }
    if (stretch) {
        g_cfg.stretchW = w; g_cfg.stretchH = h; g_cfg.stretchHz = hz;
        AppendLogLine(Fmt(L"[i] 切换为真实拉伸 %ux%u …", w, h));
        RunOp(OpWithRes(L"stretch", w, h, hz));
    } else {
        g_cfg.dailyW = w; g_cfg.dailyH = h; g_cfg.dailyHz = hz;
        AppendLogLine(Fmt(L"[i] 回到日常 %ux%u …", w, h));
        RunOp(OpWithRes(L"daily", w, h, hz));
    }
}

// 两个大按钮共用这一个弹出菜单：列出该组的全部偏好 + 一条「编辑偏好…」
static void ShowPresetMenu(bool stretch, HWND from)
{
    const std::vector<std::wstring>& list = stretch ? g_cfg.stretchPresets : g_cfg.dailyPresets;
    const int base = 1200;
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < list.size(); ++i)
        AppendMenuW(m, MF_STRING, base + (int)i, PresetText(list[i]).c_str());
    if (list.empty())
        AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"（还没有偏好）");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, base + 99, stretch ? L"编辑拉伸偏好…" : L"编辑日常偏好…");

    RECT r;
    GetWindowRect(from ? from : g_hwnd, &r);
    SetForegroundWindow(g_hwnd);
    int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                  r.left, r.bottom + Sc(2), 0, g_hwnd, nullptr);
    DestroyMenu(m);
    if (!cmd) return;
    if (cmd == base + 99) { ShowSettingsWindow(); return; }
    ApplyPreset(stretch, cmd - base);
}

static void OnCommand(int id, int code)
{
    // 菜单项复用手上已有的命令，省得同一套逻辑写两遍
    switch (id) {
    case IDM_M_NVCP:    id = IDC_BTN_NVCP;    break;
    case IDM_M_REFRESH: id = IDC_BTN_REFRESH; break;
    case IDM_M_SAVECFG: id = IDC_BTN_SAVECFG; break;
    case IDM_M_ELEVATE: id = IDC_BTN_ELEVATE; break;
    case IDM_M_LOG:     ShowLogWindow();      return;
    case IDM_M_SETTINGS: ShowSettingsWindow(); return;
    case IDM_M_SAVE:      RunOp(L"save");      return;
    case IDM_M_EMERGENCY: RunOp(L"emergency"); return;
    case IDM_ABOUT:     ShowAbout();          return;
    case IDM_EXIT:      ExitApp();            return;
    default: break;
    }

    switch (id) {
    case IDC_BTN_TOGGLE:
        // 已在拉伸模式时再弹菜单只会让人疑惑，指个路就好；
        // 想换一档拉伸分辨率，点右卡的「真实拉伸」偏好列表即可
        if (g_mode == L"stretch") {
            AppendLogLine(L"[i] 当前已是拉伸模式。要换一档分辨率，请点右侧「真实拉伸」偏好列表。");
            break;
        }
        ShowPresetMenu(true,  hBtnToggle);
        break;
    case IDC_BTN_DAILY:
        if (g_mode == L"daily") {
            AppendLogLine(L"[i] 当前已是日常模式。");
            break;
        }
        ShowPresetMenu(false, hBtnDailyBack);
        break;
    case IDC_BTN_SETTINGS:  ShowSettingsWindow(); break;
    case IDC_BTN_NVCP:      RunOp(L"nvcp"); break;
    case IDC_BTN_MENU:      ShowAppMenu(hBtnMenu); break;

    case IDC_BTN_REFRESH:
        RefreshAll(true);
        break;

    case IDC_BTN_SAVECFG: {
        std::wstring err;
        if (SaveCfg(g_cfg, err)) {
            AppendLogLine(Fmt(L"[OK] 设置已保存到 %s", g_paths.cfg.wstring().c_str()));
            g_logEnabled = g_cfg.logEnabled;
        } else {
            AppendLogLine(L"[!] " + err);
            MessageBoxW(g_hwnd, err.c_str(), L"保存失败", MB_ICONERROR);
        }
        break;
    }

    case IDC_BTN_ELEVATE: {
        AppendLogLine(L"[i] 正在以管理员身份重新启动 ...");
        std::vector<std::wstring> args;
        if (g_autoExit) { args.push_back(L"--op"); args.push_back(L"none"); }
        DWORD child = 0;
        if (RelaunchElevated(args, child, false)) PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        else AppendLogLine(L"[!] 提权被取消。");
        break;
    }

    case IDC_BTN_CLEARLOG:
        ClearLogText();
        break;
    case IDC_BTN_COPYLOG:
        CopyLogText();
        AppendLogLine(L"[i] 日志已复制到剪贴板。");
        break;

    // 点偏好列表里的某一条 = 直接切到那条分辨率（和从弹出菜单里选是同一个动作）
    case IDC_LB_STRETCH:
        if (code == LBN_SELCHANGE) ApplyPreset(true, -1);
        break;

    case IDC_LB_DAILY:
        if (code == LBN_SELCHANGE) ApplyPreset(false, -1);
        break;

    default: break;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        CreateControls();
        CreateLogWindow();                 // 日志窗口先建好（隐藏），日志从第一行就不丢
        // 滚动条属于系统绘制，WM_CTLCOLOR 管不到，得单独换主题。
        // ⚠ 千万别给 ListView 上 DarkMode_Explorer：那套主题会在报表视图里
        //   自己画竖着的列分隔线（浅灰 1px），在近黑底上像划了刀口。
        //   两张表都按内容定高、不会出滚动条，所以干脆不加主题。
        ThemeDarkScroll(hLbStretch);
        ThemeDarkScroll(hLbDaily);
        ThemeDarkScroll(hLog);
        FontAll();
        Layout();
        TrayAdd();
        AppendLogLine(Fmt(L"==== %s · 显示模式切换 ====", APP_TITLE_STR_W));
        AppendLogLine(Fmt(L"程序目录: %s", g_paths.dir.wstring().c_str()));
        AppendLogLine(Fmt(L"拉伸目标: %ux%u  输出到 %s",
                          g_cfg.stretchW, g_cfg.stretchH,
                          g_cfg.stretchTarget == L"internal" ? L"笔记本内置屏" : L"外接显示器"));
        RefreshAll(false);
        return 0;

    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) { Layout(); InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = Sc(880);
        // 高度下限是算出来的，不是拍脑袋：右卡（5 个开关 + 三个输入框 + 分辨率列表
        // 最少 90）要 374，加上下边距 32、横幅 78、操作 122、两道卡片间距 24 → 630；
        // 工具条和日志搬走以后比原来矮了 150 多。
        mm->ptMinTrackSize.y = Sc(700);
        return 0;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        // 自绘复选框不会自动切换勾选状态，这里手动翻一下（翻完再走正常命令流程）
        if (code == BN_CLICKED) {
            HWND h = GetDlgItem(hwnd, id);
            for (auto& c : g_chks) {
                if (c.h == h) {
                    c.on = !c.on;
                    InvalidateRect(h, nullptr, FALSE);
                    break;
                }
            }
        }
        OnCommand(id, code);
        return 0;
    }

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
        if (dis->CtlID == IDC_LB_STRETCH || dis->CtlID == IDC_LB_DAILY) {
            DrawModeItem(dis);
            return TRUE;
        }
        DrawButton(dis);
        return TRUE;
    }

    case WM_APP_LOG: {
        std::wstring* p = (std::wstring*)lp;
        AppendToControl(*p);
        delete p;
        return 0;
    }

    case WM_APP_REFRESH:
        g_refreshBusy = false;
        ApplyRefresh((RefreshResult*)lp);
        return 0;

    case WM_APP_DONE: {
        int rc = (int)wp;
        SetBusy(false);
        const wchar_t* txt = L"完成";
        if (rc == EXIT_OK) txt = L"✓ 操作成功完成";
        else if (rc == EXIT_PRECHECK) txt = L"⚠ 前置条件不满足（详见日志）";
        else if (rc == EXIT_APPLY_FAILED) txt = L"⚠ 应用失败，已回滚（详见日志）";
        else if (rc == EXIT_ROLLBACK_FAIL) txt = L"✗ 失败且回滚未成功，请紧急恢复";
        else if (rc == EXIT_ELEVATION) txt = L"⚠ 需要管理员权限";
        else txt = L"⚠ 操作未成功（详见日志）";
        SetWndText(hBannerSub, txt);
        AppendLogLine(Fmt(L"[结束] %s（退出码 %d）", txt, rc));
        RefreshAll(false);
        g_result = rc;

        // 「存为日常基准」碰到已有基准时，问一句要不要覆盖
        if (!g_autoExit && g_lastOp == L"save" && rc == EXIT_PRECHECK) {
            int a = MessageBoxW(hwnd,
                                L"已经存在日常基准了。\n\n"
                                L"要用「当前显示状态」覆盖它吗？\n"
                                L"（如果当前不是日常模式，覆盖后回日常会回到错误的分辨率）",
                                L"覆盖日常基准？", MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
            if (a == IDYES) { RunOp(L"saveforce"); return 0; }
        }

        if (g_autoExit) {
            if (rc != EXIT_OK)
                MessageBoxW(hwnd, txt, APP_NAME_STR_W, MB_ICONWARNING | MB_OK);
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    }

    case WM_APP_TRAY:
        if (lp == WM_LBUTTONDBLCLK) {
            ShowWindow(hwnd, SW_SHOW);
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
        } else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
            POINT pt;
            GetCursorPos(&pt);
            ShowTrayMenu(pt);
        }
        return 0;

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        // 横幅：主标题亮、副标题暗一档（同一色系，两级）
        // ⚠ 这里必须返回 NULL_BRUSH（不刷底），不能返回实心刷子：
        //   横幅卡片是纯透明的，控件再铺一块底色，就会在壁纸上拍出一个大方块，
        //   整条横幅看着像贴了张黑纸。文字直接画在父窗口已经画好的背景上。
        if (ctl == hBannerTitle || ctl == hBannerSub) {
            bool isTitle = (ctl == hBannerTitle);
            COLORREF tx;
            if (g_mode == L"stretch")    tx = isTitle ? COL_STRETCH_TX : COL_STRETCH_SUB;
            else if (g_mode == L"daily") tx = isTitle ? COL_DAILY_TX   : COL_DAILY_SUB;
            else                         tx = isTitle ? COL_UNKNOWN_TX : COL_UNKNOWN_SUB;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, tx);
            return (LRESULT)GetStockObject(NULL_BRUSH);
        }
        // 只读的多行日志框走的是 WM_CTLCOLORSTATIC（不是 EDIT），要单独给深底
        if (ctl == hLog) {
            SetBkMode(dc, OPAQUE);
            SetBkColor(dc, COL_INPUT_BG);
            SetTextColor(dc, RGB(0xC3, 0xCB, 0xD8));
            return (LRESULT)g_brInputBg;
        }
        // 字段名（"拉伸分辨率""全局热键"之类）降成次要色：
        // 之前它们和正文一样是亮的白色加粗，每个标签都在抢注意力，读起来没有主次。
        // 同理：卡片也是透明的，字段名同样不能铺底
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, IsFieldLabel(ctl) ? COL_SUBTEXT : COL_TEXT);
        return (LRESULT)GetStockObject(NULL_BRUSH);
    }

    case WM_CTLCOLOREDIT:
        SetBkMode((HDC)wp, OPAQUE);
        SetBkColor((HDC)wp, COL_INPUT_BG);
        SetTextColor((HDC)wp, COL_TEXT);
        return (LRESULT)g_brInputBg;

    case WM_CTLCOLORLISTBOX:
        SetBkMode((HDC)wp, OPAQUE);
        SetBkColor((HDC)wp, COL_INPUT_BG);
        SetTextColor((HDC)wp, COL_TEXT);
        return (LRESULT)g_brInputBg;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);

        // 合成缓存：壁纸 + 压暗层 + 卡片 + 控件描边这些「父窗口底」只画一次，
        // 存进 g_compDC。之后 hover 按钮、复选框翻转这类小面积失效，
        // WM_PAINT 只需要把 ps.rcPaint 对应的那块从缓存里贴出来，
        // 不再每次都 StretchBlt 整张壁纸（HALFTONE 拉伸是这里最贵的操作）。
        if (!g_compDC || g_compW != rc.right || g_compH != rc.bottom || g_compDirty) {
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            SelectObject(mem, bmp);   // 缓存 DC 长期持有 bmp，oldBmp 无需恢复
            PaintWallpaper(mem, rc);      // 壁纸 + 压暗层
            PaintCards(hwnd, mem);        // 半透明卡片 + 描边
            CacheBackdrop(mem, rc.right, rc.bottom);   // 给自绘按钮/单元格当底
            if (g_compDC) { DeleteDC(g_compDC); g_compDC = nullptr; }
            if (g_compBmp) { DeleteObject(g_compBmp); g_compBmp = nullptr; }
            g_compDC  = mem;
            g_compBmp = bmp;
            g_compW   = rc.right;
            g_compH   = rc.bottom;
            g_compDirty = false;
            // mem 选中的就是 bmp，缓存 DC 一直持有它；oldBmp 不用恢复（DC 即将长期保留）
        }

        BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top,
               ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
               g_compDC, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CLOSE:
        // 点 X / Alt+F4 只是收到托盘，程序继续在后台待命（托盘菜单 -> 退出 才真正退出）
        if (!g_autoExit && g_trayAdded) {
            ShowWindow(hwnd, SW_HIDE);
            static bool hinted = false;
            if (!hinted) {
                hinted = true;
                AppendLogLine(L"[i] 已最小化到托盘。右键托盘图标选「退出」才会真正关闭程序。");
            }
            return 0;
        }
        ExitApp();
        return 0;

    case WM_DESTROY:
        if (g_fUI) DeleteObject(g_fUI);
        if (g_fBig) DeleteObject(g_fBig);
        if (g_fSmall) DeleteObject(g_fSmall);
        if (g_fLog) DeleteObject(g_fLog);
        if (g_fHead) DeleteObject(g_fHead);
        if (g_fMed) DeleteObject(g_fMed);
        if (g_brBg) DeleteObject(g_brBg);
        if (g_brCardBg) DeleteObject(g_brCardBg);
        if (g_brInputBg) DeleteObject(g_brInputBg);
        if (g_brListBg) DeleteObject(g_brListBg);
        if (g_wallDC)  DeleteDC(g_wallDC);
        if (g_scrimDC) DeleteDC(g_scrimDC);
        if (g_backDC)  DeleteDC(g_backDC);
        if (g_wallBmp) DeleteObject(g_wallBmp);
        if (g_scrimBmp) DeleteObject(g_scrimBmp);
        if (g_backBmp) DeleteObject(g_backBmp);
        if (g_compDC)  DeleteDC(g_compDC);
        if (g_compBmp) DeleteObject(g_compBmp);
        PostQuitMessage((int)g_result);
        return 0;

    default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// 入口
// ---------------------------------------------------------------------------
static HFONT MakeFont(const wchar_t* face, int pt, bool bold)
{
    HDC dc = GetDC(nullptr);
    LOGFONTW lf{};
    lf.lfHeight = -MulDiv(pt, GetDeviceCaps(dc, LOGPIXELSY), 72);
    ReleaseDC(nullptr, dc);
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    lf.lfFaceName[LF_FACESIZE - 1] = L'\0';
    return CreateFontIndirectW(&lf);
}

// ---------------------------------------------------------------------------
// 深色外观：标题栏 + 进程级深色模式
//   · DwmSetWindowAttribute(20) 让非客户区（标题栏/边框）变暗，属性号在老系统上是 19
//   · uxtheme 的序号导出 135 = SetPreferredAppMode，2 = ForceDark，
//     让滚动条、消息框这些系统绘制的东西也变暗（否则深色界面里会插进一段亮条）
//   两个都是「失败也无所谓」的调用，拿不到函数就静默跳过，不写进日志。
// ---------------------------------------------------------------------------
static void UseDarkTitleBar(HWND h)
{
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT(WINAPI * PFN_DWA)(HWND, DWORD, LPCVOID, DWORD);
    // GetProcAddress 返回 FARPROC，转成具体原型必然触发 -Wcast-function-type，
    // 这里只在本函数内关掉这条警告（GetProcAddress 的标准用法就这样）
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
    PFN_DWA fn = (PFN_DWA)GetProcAddress(dwm, "DwmSetWindowAttribute");
#pragma GCC diagnostic pop
    if (fn) {
        BOOL on = TRUE;
        if (FAILED(fn(h, 20, &on, sizeof(on))))
            fn(h, 19, &on, sizeof(on));
    }
    FreeLibrary(dwm);
}

static void EnableProcessDarkMode()
{
    HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    if (!ux) ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux) return;
    typedef int(WINAPI * PFN_SPAM)(int);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
    PFN_SPAM spam = (PFN_SPAM)GetProcAddress(ux, MAKEINTRESOURCEA(135));
#pragma GCC diagnostic pop
    if (spam) spam(2);      // 2 = ForceDark
}

// 调试用：崩溃时把异常码写进日志文件（不影响正常流程）
static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep){
    std::wstring s = Fmt(L"[!] 崩溃：异常码 0x%08X  地址 0x%p",
                         ep->ExceptionRecord->ExceptionCode,
                         ep->ExceptionRecord->ExceptionAddress);
    AppendLog(s);
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int)
{
    g_inst = inst;
    SetUnhandledExceptionFilter(CrashFilter);   // 调试用，稳定后可留可去

    // --- 解析命令行 ---
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring op;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (LowerW(a) == L"--elevated") g_launchedElev = true;
        else if (LowerW(a) == L"--op" && i + 1 < argc) { op = LowerW(argv[++i]); g_autoExit = true; }
    }
    if (op == L"none") { op.clear(); g_autoExit = false; }   // GUI 版重启自己时用
    if (argv) LocalFree(argv);

    // 计算系统 DPI 缩放（manifest 声明为 system DPI aware）
    {
        HDC dc = GetDC(nullptr);
        int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
        if (dc) ReleaseDC(nullptr, dc);
        g_scale = dpi > 0 ? (double)dpi / 96.0 : 1.0;
        if (g_scale < 1.0) g_scale = 1.0;
        if (g_scale > 3.0) g_scale = 3.0;
    }
    PAD    = Sc(14);             // 卡片内边距 / 圆角也得跟着缩放
    CARD_R = Sc(12);
    BTN_R  = Sc(8);
    FIELD_R = Sc(6);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);
    EnableProcessDarkMode();     // 放在建窗口之前，系统控件才会按深色主题画

    // 单实例：避免重复启动（提权子进程不算）
    if (!g_autoExit) {
        HANDLE mtx = CreateMutexW(nullptr, TRUE, L"DisplaySwitch.GUI.SingleInstance");
        if (mtx && GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND w = FindWindowW(L"DisplaySwitchWnd", nullptr);
            if (w) { ShowWindow(w, SW_SHOW); ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); }
            return 0;
        }
    }

    // --- 初始化核心 ---
    g_quiet = true;
    SetOutputSink(GuiSink, nullptr);
    g_cfg = InitRuntime();
    g_elevated = IsElevated();
    // 第一次运行（cfg 里没有偏好）给三档默认，正好是 4:3 拉伸最常用的几个
    if (g_cfg.stretchPresets.empty())
        g_cfg.stretchPresets = { L"1280x882", L"1568x1080", L"1280x1080" };

    // --- 字体 / 画刷 ---
    // 字阶只有四级，不要更多：14 主标题 / 11 卡片标题·主按钮 / 9 正文 / 9 次要（同号不同色）
    g_fUI     = MakeFont(L"Microsoft YaHei UI", 9,  false);
    g_fMed    = MakeFont(L"Microsoft YaHei UI", 11, true);
    g_fBig    = MakeFont(L"Microsoft YaHei UI", 14, true);   // 横幅主标题
    g_fSmall  = MakeFont(L"Microsoft YaHei UI", 9,  false);  // 次要文字（靠颜色分层，不靠字号）
    g_fHead   = MakeFont(L"Microsoft YaHei UI", 11, true);   // 卡片分组标题
    g_fLog    = MakeFont(L"Consolas", 9, false);
    LoadWallpaper();             // 壁纸资源编在 exe 里，没有也能跑（退化为纯色底）
    LoadIcons();                 // 界面小图标，缺资源时按钮只是没有图标
    g_brBg      = CreateSolidBrush(COL_BG);
    g_brCardBg  = CreateSolidBrush(COL_CARD);
    g_brInputBg = CreateSolidBrush(COL_INPUT_BG);
    g_brListBg  = CreateSolidBrush(COL_LIST_BG);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = g_brBg;
    wc.lpszClassName = L"DisplaySwitchWnd";
    wc.hIcon = AppIcon();
    wc.hIconSm = AppIcon();
    if (!RegisterClassExW(&wc)) {
        MessageBoxW(nullptr, L"窗口类注册失败", L"赛琳娜真实拉伸", MB_ICONERROR);
        return 1;
    }

    // 初始窗口尺寸：按 DPI 缩放，同时不能超过当前桌面（拉伸模式下桌面会变小）
    int defW = Sc(1060), defH = Sc(800);
    int screenW = GetSystemMetrics(SM_CXSCREEN) - Sc(40);
    int screenH = GetSystemMetrics(SM_CYSCREEN) - Sc(70);
    if (defW > screenW) defW = screenW > Sc(880) ? screenW : Sc(880);
    if (defH > screenH) defH = screenH > Sc(660) ? screenH : Sc(660);

    HWND hwnd = CreateWindowExW(0, L"DisplaySwitchWnd",
                                g_autoExit ? Fmt(L"%s - 正在执行操作", APP_TITLE_STR_W).c_str()
                                           : APP_TITLE_STR_W,
                                WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, defW, defH,
                                nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        MessageBoxW(nullptr, L"创建窗口失败", L"赛琳娜真实拉伸", MB_ICONERROR);
        return 1;
    }

    if (g_autoExit) {
        // 提权子进程：不显示完整界面，只跑操作
        ShowWindow(hwnd, SW_SHOWMINNOACTIVE);
        RunOp(op);
    } else {
        UseDarkTitleBar(hwnd);
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (IsDialogMessageW(hwnd, &msg)) continue;   // 让 Tab 键在控件间切换
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
