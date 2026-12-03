# 代码结构

给想改这个项目的人看的。目标是：**看完这一篇，你能找到该改哪一行**。

如果你只是想用，回去看 [README.md](README.md) 就够了。

---

## 1. 三个文件的分工

```
src/
├─ core.h / core.cpp     ← 一切和 Windows 打交道的事都在这儿（2100 行）
├─ main_gui.cpp          ← 图形界面（2300 行，全部是绘制和布局）
├─ main_cli.cpp          ← 命令行参数解析 + 分派（很薄）
├─ version.h             ← 版本号，改版本只动这一个文件
├─ gui.rc / cli.rc       ← 资源脚本（manifest + 图标 + VERSIONINFO + 壁纸）
├─ app.manifest          ← DPI 感知 + 请求管理员权限
├─ icon.ico
└─ wallpaper.bmp         ← 界面壁纸，编进 exe 的资源 101
```

规则只有一条：**界面上不许直接调 Win32 的显示 API**。
所有对 CCD / GDI / 设备管理器的操作都必须在 `core.cpp` 里，两个前端都只是调用者。
这样命令行版和图形版的行为永远一致，也方便单独测试。

`core.cpp` 里按功能分了几块，用注释分隔线隔开：

| 块 | 大概行号 | 干什么 |
|---|---|---|
| 路径 / 配置 | 200–400 | `display.cfg` 的读写，`Config` 结构 |
| 工具函数 | 400–900 | 字符串、日志、错误码翻译 |
| GDI | 900–1050 | 枚举分辨率、切换分辨率（`ChangeDisplaySettingsExW`） |
| 监视器设备 | 1050–1110 | 用 CfgMgr32 禁用/启用设备节点 |
| CCD | 1110–1300 | 显示拓扑快照、应用快照、回滚 |
| 命令 | 1400–2100 | `CmdStretch` / `CmdDaily` / `CmdToggle` / `CmdSave` … |

---

## 2. 一次「切换为真实拉伸」的完整调用链

这是最值得先看懂的一条路，其他命令都是它的变体。

```
[用户点「切换为真实拉伸」]
        │
        ▼
main_gui.cpp  OnCommand(IDC_BTN_TOGGLE)
        │  不直接执行，先弹菜单让用户选分辨率
        ▼
ShowPresetMenu(stretch=true, hBtnToggle)
        │  TrackPopupMenu 列出 g_cfg.stretchPresets
        ▼
ApplyPreset(true, idx)
        │  ① 把选中的分辨率写进 g_cfg.stretchW/H
        │  ② RunOp(L"stretch")
        ▼
RunOp()  ──►  CreateThread(OpThread)          ← 起线程，界面不卡
        │
        ▼
OpThread()  ──►  DispatchOp(L"stretch")  ──►  CmdStretch(g_cfg)     【core.cpp】
        │
        ▼
CmdStretch() 内部：
  1. ReadLive()                读当前显示状态（CCD 查询 + GDI 查询 + 设备枚举）
  2. ResolveStretchTarget()    决定动哪块屏（内置 / 外接 / 自动）
  3. 已经是要的样子？直接返回    ← 省掉无意义的闪烁
  4. WriteRollbackPoint()      落盘回滚点：rollback.ccd + rollback.mon
  5. （仅 external 玩法）禁用内置屏的显卡输出
  6. SetMonitorDisabled(true)  ★禁用监视器设备节点 —— 这一步才是让自定义分辨率生效的关键
  7. Sleep(settleMs)           等系统重新枚举
  8. ApplyGdiMode()            真正切分辨率（ChangeDisplaySettingsExW）
  9. ReadLive() 校验            比对实际结果
       └─ 失败 ─► RollbackTo()  按回滚点还原，返回 EXIT_APPLY_FAILED
 10. 成功 ─► EXIT_OK
        │
        ▼
OpThread 发 PostMessage(WM_APP_DONE, 退出码)
        │
        ▼
main_gui.cpp  WM_APP_DONE  ──►  SetBusy(false) + RefreshAll()
```

进度文字是 `core.cpp` 里的 `Out()` 打出来的；图形版在启动时用 `SetOutputSink()`
把它接到日志窗口，所以同一份代码在命令行里是 stdout、在界面里是日志框。

**「回到日常」** 走 `ApplyPreset(false, ...)` → `CmdDaily`，顺序反着来：
先启用监视器设备 → 按存档还原拓扑 → 如果指定了日常偏好，再按它压一次分辨率 → 校验。

---

## 3. 想改某个东西，该动哪儿

| 你想改 | 去这里 |
|---|---|
| 界面配色 | `main_gui.cpp` 顶部 `COL_*` 宏，只有这一处 |
| 圆角 / 间距 / 控件位置 | `main_gui.cpp` 的 `Layout()`，全部用 `Sc()` 缩放 |
| 卡片分组和标题 | `g_groups` + `PaintCards()` |
| 按钮样式 | `DrawButton()`，三档：`BK_PRIMARY` / `BK_NORMAL` / `BK_DANGER` |
| 两行文字的按钮 | 文字里写 `主文字\|副文字`，由 `DrawBtnText()` 拆开 |
| 列表选中行颜色 | `COL_SEL_ROW` + `DrawModeItem()` |
| 默认偏好分辨率 | `wWinMain` 里 `stretchPresets` 的兜底，或直接改 `display.cfg` |
| 切换等待时间 | `display.cfg` 的 `settle_ms` |
| 版本号 | `src/version.h`，改完要重编（写进 VERSIONINFO） |
| 壁纸 | 换 `src/wallpaper.bmp` 再重编，资源 ID 101 |
| 界面图标 | `tools/make_icons.py` 重新生成 → `src/icons/*.bin` → 资源 201~203 |

改界面前**先读 `DESIGN.md`**——那里写死了几条规矩（不许给卡片加填充色、不许用系统选中色、
字阶只有四级），违反了会立刻变丑，而且是有原因的。

---

## 4. 几个必须知道的坑

这些都是踩出来的，改代码时很容易再踩一遍。

### 4.1 存档不能跨重启用（错误码 87）

`DISPLAYCONFIG_PATH_INFO.adapterId` 里存的是 **LUID（适配器本地唯一标识）**，
**每次重启都会变**。所以从磁盘读回来的旧存档，直接塞给
`SetDisplayConfig(SDC_USE_SUPPLIED_DISPLAY_CONFIG)` 会返回 **87（参数错误）**，
而且错误信息毫无提示性。

解法在 `LoadSnapshotFile()` 里的 `RemapSnapshotAdapters()`：读存档时把旧 LUID
映射成当前的再返回。如果映射过了，`CmdDaily` 成功后会自动刷新 `daily.ccd`（自愈）。

### 4.2 `SDC_VALIDATE` 和 `SDC_APPLY` 互斥

同时传这两个标志 → 87。想"只校验不应用"，必须写成：

```cpp
flags = (flags & ~SDC_APPLY) | SDC_VALIDATE;
```

同理，`SDC_PATH_PERSIST_IF_REQUIRED` / `SDC_ALLOW_PATH_ORDER_CHANGES` 跟
`SDC_USE_SUPPLIED_DISPLAY_CONFIG` 一起用也会 87（`SDC_ALLOW_CHANGES` 是安全的），
`SDC_TOPOLOGY_*` 跟 `SDC_SAVE_TO_DATABASE` 一起用还是 87。

排查显示问题先用 `tools/probe_ccd.cpp`，它全程只 `SDC_VALIDATE`，不改任何设置。

### 4.3 为什么要禁用「监视器设备」

内置屏的 EDID 里写死了面板"官方支持"的时序，显卡据此限制可选分辨率列表。
NVIDIA 控制面板里建的自定义分辨率，只要 EDID 还在，就未必能真正应用。
把设备管理器里那个「监视器」节点禁用掉，系统就不读 EDID 了 —— 这才是那一步的真实作用。

代价：需要管理员权限，所以每次切换会弹一次 UAC。

### 4.4 核心里的报错文本必须用 `std::wstring`

曾经 `WinErrText()` 返回 `std::string`，却被塞进宽字符的 `Fmt(L"...%s...")`，
结果是日志乱码 + 越界读，非常难查。现在整个 core 只处理 `wstring`，
需要窄字符时显式 `Narrow()`。

### 4.5 界面图标是「白色 + alpha」，运行时着色

`src/icons/*.bin` 里存的是纯白图标 + 透明度，不是彩色图：

```
4 字节宽 + 4 字节高（小端 uint32）+ w*h*4 字节 BGRA（自上而下）
```

`DrawIcon()` 画的时候用目标颜色乘上 alpha 再预乘，所以**一套图能用遍所有配色**
（蓝色主按钮上用深色、深灰按钮上用白色、禁用时用灰的），不用为每种颜色存一份。

降采样是自己做的盒式平均，不是 `AlphaBlend` 直接拉伸——64px 缩到 20px 直接拉会出锯齿。
改图标就改 `tools/make_icons.py` 里那几个 `icon_xxx()` 函数，重新跑一遍即可，C++ 不用动。

### 4.6 表头的 `NM_CUSTOMDRAW` 发给父窗口

不是发给自己。给 ListView 的 Header 做自绘时，子类要挂在 **ListView** 上，
表头句柄通过 `dwRefData` 传进去，然后判断 `n->hwndFrom == (HWND)dwRefData`。

### 4.7 别给 ListView 套 `DarkMode_Explorer`

那套主题会在报表视图里**自己画竖着的列分隔线**（浅灰 1px），在近黑底上像划了刀口。
深色滚动条只用 `ThemeDarkScroll()` 给 ListBox / Edit 用。

---

## 5. 退出码

`core.h` 里定义的，两个前端共用：

| 码 | 含义 |
|---|---|
| 0 | 成功 |
| 1 | 命令行用法错误 |
| 2 | 前置条件不满足（分辨率不存在 / 没有存档等） |
| 3 | 应用失败，但已成功回滚 |
| 4 | 应用失败且回滚也失败（严重） |
| 5 | 需要管理员权限但被拒绝 |

图形版靠这个码决定 `WM_APP_DONE` 里显示什么，命令行版直接当进程退出码。

---

## 6. 自己加一档偏好

不用改代码也能加（改 `display.cfg` 或界面里「编辑偏好…」）：

```ini
stretch_presets=1280x882,1568x1080,1280x1080,1440x1080
```

**但前提是这个分辨率在显卡的模式表里真的存在**——先确认：

```bash
DisplaySwitchCLI.exe list
```

它会列出每个显示器可用的分辨率。不在列表里的分辨率写进偏好也没用，点下去会报错并回滚。

想永久增加默认档位，改 `main_gui.cpp` 的 `wWinMain` 里那三行兜底即可。

---

## 7. 调试手段

都是零依赖的本地脚本，不需要装任何东西（有 Python 就行）：

| 脚本 | 用途 |
|---|---|
| `tools/probe_ccd.cpp` | CCD 探针，全程只校验不改设置。显示出问题第一个跑它 |
| `tools/screenshot.py` | 截指定窗口或全屏 |
| `tools/shot_gui.py` | 专门截这个程序的窗口（`PrintWindow`，不会把别的程序截进来） |
| `tools/click_test.py` | 点指定控件 ID 并对比前后像素，验证"点了有没有反应" |
| `tools/ui_check.py` | 一条命令里拉起程序 → 截图 → 点菜单/切列表/缩窗 → 退出 |
| `tools/make_icons.py` | 重新生成界面小图标（`src/icons/*.bin`） |
| `tools/make_icon.py` | 重新生成程序图标 `icon.ico`（用 Pillow） |
| `tools/pngtool.py` | 读像素、裁剪、放大，核对界面细节用 |

`ui_check.py` 之所以必须"一条命令跑完"，是因为分隔符结束后子进程会被回收，
分成两条命令跑第二次必然找不到窗口。
