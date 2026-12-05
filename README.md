# 赛琳娜真实拉伸 1.1.0 — 笔记本打 FPS 改 4:3 的一键切换器

> **第一代**，专门为笔记本用户打 FPS 游戏、想把画面临时改成 4:3 拉伸的玩家准备。
> 主界面只有两个按钮：点「切换为真实拉伸」选一档分辨率，点「回到日常」切回来。

> 程序对外显示名是 **赛琳娜真实拉伸 1.1.0**（窗口标题 / 托盘 / 属性里的产品名，统一引用 `src/version.h`）。
> 可执行文件名仍是英文的 `DisplaySwitch.exe` / `DisplaySwitchCLI.exe`——
> 中文文件名会让 `.bat`、快捷方式和部分启动器出问题，所以只有"招牌"用中文。

笔记本打 FPS 想上 4:3，真正的瓶颈不是"没有这个分辨率"，而是**显卡驱动的 EDID 限制**：
内置屏的 EDID 里写死了面板「官方支持」的时序，NVIDIA 控制面板里建的自定义分辨率
即使建出来了也未必能真正应用。所以这个工具做的其实是两件事：

1. **禁用目标屏的「监视器」设备节点** —— 系统不再读 EDID，自定义分辨率才会生效
2. 把 GDI 分辨率切成你选的那一档（默认 1280×882 / 1568×1080 / 1280×1080 三档可选）

打完点「回到日常」：重新启用监视器设备，分辨率切回 2560×1600。
整个过程从「设备管理器 → 显示适配器 → 改分辨率 → 再改回来」的手工一串，
压缩成**点两下**。

纯 C++ / 纯 Win32 API，**零第三方依赖、免安装**，不碰注册表以外的任何东西（改分辨率本身会写注册表，这是 Windows 的正常机制）。

> **关于本仓库**：这是个自用的个人小工具，配置和实测数据都基于我自己的笔记本（NVIDIA 独显直连 + 单块 2.5K 240Hz 内置屏）。
> 第 0 节的实测值**仅供参考**，换机器要按第 3 节重新建基准、按第 6 节调配置。
> 想直接用的话，建议先看第 0、3 节了解原理，再照着第 5 节跑一遍。

## 下载

不想自己编译的话，直接下打包好的：

**[→ 最新版本 Releases](https://github.com/lakecivet/FPS-Stretch-4-3/releases/latest)**

| 文件 | 说明 |
|---|---|
| `DisplaySwitch-v1.0.0-win64.zip` | 推荐，解压即用（两个 exe + 配置 + 说明 + 编译脚本） |
| `DisplaySwitch.exe` | 只要图形界面版 |
| `DisplaySwitchCLI.exe` | 控制台版，做快捷方式 / 脚本 / 黑屏应急 |

解压到**英文路径**（例如 `D:\DisplaySwitch`），双击 `DisplaySwitch.exe` 就能用。
切换会弹一次 UAC，因为禁用/启用监视器设备需要管理员权限。

---

现在有两个前端，共用同一套核心代码：

| 程序 | 形态 | 适合 |
|---|---|---|
| **`DisplaySwitch.exe`** | 图形界面（Win32 原生窗口 + 托盘） | 日常使用、想看状态、想改设置 |
| **`DisplaySwitchCLI.exe`** | 控制台命令行 | 做快捷方式、脚本调用、应急排查 |

**想改代码？先读 [ARCHITECTURE.md](ARCHITECTURE.md)** —— 三个文件的分工、
一次切换的完整调用链、几个必踩的坑（错误码 87 / SDC 标志冲突 / 为什么要禁用监视器设备）都在那儿。

---

## 0. 你这台机器的实测情况

程序里的探针读出来的真实参数，它们决定了整套设计：

| 项目 | 实测值 |
|---|---|
| 显卡 | NVIDIA，单适配器 `PCI\VEN_10DE&DEV_28A0`（**独显直连 MUX**，无核显混合） |
| 内置屏 | `TL160ADMP11-0`，接口 **eDP**（`DISPLAYPORT_EMBEDDED`），2560×1600 @ 240Hz，`\\.\DISPLAY1` |
| 「监视器」设备 | `DISPLAY\TMX1601\5&37D6328&1&UID4357`，硬件 ID `MONITOR\TMX1601`，**本来就是禁用状态**（问题码 22 = `CM_PROB_DISABLED`） |
| 自定义分辨率 | **`1280×882` 已存在于模式表中（可选 240Hz）** —— 你已经建好了 |
| CCD 路径总数 | 24 条，其中只有 1 条 ACTIVE（其余都是没插线的 DP/DVI/HDMI 接口） |
| 管理员权限 | **改分辨率不需要**；只有「禁用/启用监视器设备」才需要 |

### 一个重要的机制澄清

「禁用笔记本**内置显示器**」和「禁用**监视器**设备」在 Windows 里是**完全不同的两件事**：

- 禁用**显示器/显卡输出**（`Win+P` → 仅电脑屏幕、CCD 拓扑）→ 这是**关掉画面输出**。在只有一块屏的机器上做这个，会**直接黑屏**。
- 禁用**「监视器」设备**（设备管理器 → 监视器 → 通用即插即用监视器）→ 画面**照常显示**，只是 Windows 不再读这块屏的 EDID。

**EDID 里写死了面板「官方支持」的时序，显卡据此限制可选分辨率列表。** 把监视器设备禁用掉，系统就不再受 EDID 约束，NVIDIA 控制面板里创建的自定义分辨率才能真正被应用 —— 这才是那一步手动操作的真实作用。

你这台机器的现状正好印证：**监视器设备一直是禁用的，屏幕照样正常跑 2560×1600**。

> 也正因为如此，本程序默认 `daily_enable_monitor=0`：回日常时**按存档还原**监视器设备状态（保持禁用），而不是去强行启用它。否则每次回日常都会因为需要管理员权限而失败。
> 如果你的机器情况不同（监视器设备平时是启用的），把这一项改成 `1` 即可。

---

## 1. 运行环境与依赖

**运行环境**
- Windows 10 / 11 x64。用到的 CCD 结构体需要 Win10 1607+。
- 不需要装任何运行库，exe 是静态链接的，拷到别的机器也能跑。

**编译环境**（只有你想自己改代码时才需要）
- MSYS2 MinGW-w64 g++（已装好：`Y:\msys64\ucrt64\bin\g++.exe`）
- C++17
- 双击 `build.bat` 重新编译出两个 exe。

---

## 2. 目录结构

```
D:\DisplaySwitch\
├─ DisplaySwitch.exe          图形界面版（主程序）
├─ DisplaySwitchCLI.exe       控制台版
├─ build.bat                  重新编译
├─ ARCHITECTURE.md            代码结构与调用链（给改代码的人）
├─ display.cfg                配置文件（可以直接用记事本改）
├─ daily.ccd / daily.txt / daily.mon        日常模式基准存档
├─ rollback.ccd / rollback.txt / rollback.mon   切换前的回滚点
├─ DisplaySwitch.log          运行日志
├─ run-toggle.bat             一键切换（无窗口）
├─ run-stretch.bat            强制切拉伸
├─ run-daily.bat              强制切日常
├─ run-check.bat              诊断：列出状态
├─ run-emergency.bat          紧急恢复
├─ make-desktop-shortcut.bat  创建桌面快捷方式
├─ tools\
│   ├─ probe_ccd.cpp          CCD 探针（只校验不改设置，排查显示问题先跑它）
│   ├─ ui_check.py            拉起程序 + 截图 + 点控件，一条命令验完界面
│   ├─ click_test.py          点指定控件并比对像素，验证"点了有没有反应"
│   ├─ shot_gui.py            只截本程序的窗口
│   ├─ screenshot.py          截任意窗口 / 全屏
│   ├─ make_icon.py           生成程序图标
│   └─ pngtool.py             截图放大 / 取色
└─ src\
    ├─ core.h / core.cpp      核心：显示配置 / 分辨率 / 监视器设备
    ├─ main_gui.cpp           图形界面前端
    ├─ main_cli.cpp           控制台前端
    ├─ app.manifest           清单（asInvoker + 通用控件 v6 + 系统 DPI）
    ├─ gui.rc                 图形版资源脚本（清单 + 图标 + 版本信息）
    ├─ cli.rc                 控制台版资源脚本（图标 + 版本信息）
    ├─ version.h              版本号（改这里，两个 exe 一起变）
    └─ icon.ico               程序图标
```

> **克隆源码仓库的话**，上面两个 `.exe` 和 `build\` 目录不会有 —— 二进制统一放在
> [Releases](https://github.com/lakecivet/FPS-Stretch-4-3/releases/latest)，
> 或者自己跑一遍 `build.bat` 编出来。

---

## 3. 首次使用（三步）

1. **建基准**：先确保画面是日常状态（2560×1600），双击 `DisplaySwitchCLI.exe`，或者双击 `run-check.bat` 确认一下，然后在图形界面里点 **「存为日常基准」**。
   > 这一步把当前的分辨率/拓扑/监视器状态存进 `daily.ccd` 等文件，以后「回日常」就是照着它还原。
2. **建快捷方式**：双击 `make-desktop-shortcut.bat`，桌面会出现两个快捷方式：
   - `DisplaySwitch GUI` → 打开图形界面
   - `DisplaySwitch Toggle` → 一键切换（无窗口，双击即切）
   建好后可以按 F2 改成中文名。
3. 想一键触发就用桌面的「DisplaySwitch Toggle」快捷方式（无窗口，双击即切）。
   > v1.0.1 起**移除了全局热键**功能，界面和 `display.cfg` 里都不再有热键项。

---

## 4. 图形界面

界面是**透明卡片 + 壁纸**的路子：一张伦敦雨窗照编在 exe 里当背景，压暗 79% 之后，
卡片只用 1px 描边划出边界，不填充任何颜色。窗口标题栏也走系统深色模式，
不会出现"深色界面配白标题栏"的割裂感。

主界面只有**两个按钮**，点哪个就弹哪个的分辨率选择：

```
┌────────────────────────────────────────────────────────────────┐
│ ▎ 日常模式    2560x1600 @ 240Hz                   [ 菜单 ]      │  ← 横幅（绿=日常 / 蓝=拉伸）
│   内置屏 · \.\DISPLAY1                                         │
├────────────────────────────────────────────────────────────────┤
│ ▎操作                                                          │
│ ┌──────────────────────────┐  ┌──────────────────────────┐     │
│ │    切换为真实拉伸         │  │        回到日常           │     │  ← 点一下弹出分辨率选择
│ │  选分辨率 一 禁用监视器    │  │     当前已是日常          │     │
│ └──────────────────────────┘  └──────────────────────────┘     │
├───────────────────────────────┬────────────────────────────────┤
│ ▎显示设备                 │ ▎偏好分辨率                          │
│  显示器                    │  真实拉伸                            │
│  ┌──┬────┬────┬────────┐  │  ┌────────────────────────┐         │
│  │# │状态│接口│GDI 名… │  │  │ 1280 × 882             │         │
│  └──┴────┴────┴────────┘  │  │ 1568 × 1080            │         │
│  监视器设备                │  │ 1280 × 1080            │         │
│  ┌────┬────────┬───────┐  │  └────────────────────────┘         │
│  │状态│硬件 ID │实例ID…│  │  日常                                │
│  └────┴────────┴───────┘  │  ┌────────────────────────┐         │
│                           │  │ 2560 × 1600            │         │
│   （左卡留白是刻意的，    │  └────────────────────────┘         │
│     以后要加功能就放这儿） │  [ 编辑偏好… ]                       │
│                           │  （下方留白，以后加功能）           │
└────────────────────────────────────────────────────────────────┘
```

### 两个按钮

| 按钮 | 做什么 |
|---|---|
| **切换为真实拉伸** | 弹出拉伸偏好列表，选一个 → 设成那个分辨率 + 禁用监视器设备（让自定义分辨率生效） |
| **回到日常** | 弹出日常偏好列表，选一个 → 启用监视器设备 + 设回那个分辨率 |

**不需要「存为日常基准」了**：开机停在哪就是哪，只要分辨率不命中拉伸偏好，界面就判定为日常模式。
第一次运行时会自动把「屏幕支持的最大分辨率」填进日常偏好，所以一上来就能来回切。

右边的偏好列表**点条目也等于切换**，和从弹出菜单里选是同一回事。

### 偏好设置（横幅「菜单 → 偏好设置」，或右卡「编辑偏好…」）

- 左右两栏：真实拉伸偏好 / 日常偏好，**顺序就是弹出菜单里的顺序**
- 输入 `宽x高`（如 `1280x882`，也认 `1280*882`、`1280 x 882`、`1280x882@240`）→ 添加
- 选中一条可以删除、上移、下移，最多 16 条
- 底部是几个行为开关（拉伸时禁用监视器 / 回日常时启用 / 只保留一块屏 / 写日志 / 缺分辨率开 NV 面板 / 需时自动提权）
- 「保存并关闭」写进 `display.cfg`；「取消」丢弃本次改动

也可以直接改 `display.cfg`，改完点主界面「刷新状态」立即生效（**热重载**，不用重启程序；
偏好设置窗口开着时刷新不会重读，避免覆盖改到一半的内容）：

```ini
stretch_presets=1280x882,1568x1080,1280x1080
daily_presets=2560x1600
```

### 菜单（横幅右上角）

| 菜单项 | 做什么 |
|---|---|
| **偏好设置…** | 打开上面的偏好设置窗口 |
| **运行日志** | 独立的日志窗口。关掉只是藏起来，日志不会丢 |
| **刷新状态** | 重新读取显示状态，刷新两张表 |
| **NVIDIA 控制面板** | 拉起 NVCP，新建/修改自定义分辨率 |
| **保存设置到 display.cfg** | 把当前偏好和开关写回配置文件 |
| **以管理员身份重启** | 一般用不到，程序会按需自动提权 |
| **关于 / 退出** | — |

**界面细节**
- **横幅状态色**：绿=日常、蓝=拉伸、灰=无法识别；体现在描边和底色的极淡染色上
- **配色**：底色近纯黑 `#07080A`、天体蓝 `#55B3FF`（蓝底上的字是深色 `#06131C`）。
  调色板集中在 `src/main_gui.cpp` 顶部的 `COL_*` 宏
- **壁纸**：`src/wallpaper.png`（资源 ID 102，GDI+ 解码；`wallpaper.bmp` 是换图母本），cover 铺满、居中裁切。换图：替换 PNG 后重编 exe 即可
- **卡片是纯透明的**，只有 1px 描边 + 顶边内发光，没有投影、没有填充色
- **列表选中行是自绘的**：深蓝底 + 左侧强调竖线，不会出现系统那条白灯管

### 其它交互
- **托盘图标**：右键 → 显示主窗口 / 一键切换 / 保存日常基准 / 紧急恢复 / 运行日志 / 退出；双击 → 显示窗口。
- **点 X 收到托盘**：主窗口关闭只是隐藏，后台继续待命；真正退出走托盘/菜单的「退出」。
- Tab 键可以在控件之间切换焦点。

---

## 5. 控制台版用法

```
DisplaySwitchCLI.exe toggle      一键切换（最常用）
DisplaySwitchCLI.exe stretch     切到真实拉伸
DisplaySwitchCLI.exe daily       切回日常
DisplaySwitchCLI.exe save        把当前画面存为日常基准
DisplaySwitchCLI.exe status      查看当前状态 / 与基准的差异
DisplaySwitchCLI.exe list        列出显示器、分辨率、监视器设备
DisplaySwitchCLI.exe emergency   紧急恢复
DisplaySwitchCLI.exe nvcp        打开 NVIDIA 控制面板
DisplaySwitchCLI.exe where       显示程序路径和权限状态
```

### 开关
| 开关 | 作用 |
|---|---|
| `--force` | `save` 时覆盖已有基准 |
| `--hard` | 先断开再重新挂载显示器，强制驱动刷新模式表 |
| `--quiet` | 不打印输出 |
| `--no-elevate` | 需要管理员权限时不要自动提权 |
| `--settle=1500` | 每次改完等待稳定的毫秒数 |
| `--res=1280x882` | 临时指定拉伸分辨率 |

### 退出码
| 码 | 含义 |
|---|---|
| 0 | 成功 |
| 1 | 命令行用法错误 |
| 2 | 前置条件不满足（缺存档 / 分辨率不存在等） |
| 3 | 应用失败，但已成功回滚 |
| 4 | 应用失败**且回滚也失败**（严重，用 `emergency`） |
| 5 | 需要管理员权限但被拒绝 |

---

## 外接显示器怎么用

**先说清楚**：下面这套流程已经在代码里实现，但作者只有单屏笔记本，**外接屏这条路没有硬件实测过**。
默认配置只针对笔记本内置屏，要用外接屏请按这一节手动改。

### 推荐配置（风险最低）

前提：先按 `Win+P` 选一次「**仅第二屏幕**」，让笔记本屏关掉、只留外接屏。
之后一直保持这个设置，程序每次只需要改外接屏的分辨率。
这条路走的是 `ChangeDisplaySettingsExW`，和内置屏切换是同一段代码。

```ini
stretch_target=external     # 目标改成外接屏
keep_external_only=0        # 内置屏本来就没开，不用程序去关
stretch_disable_monitor=0   # 外接屏一般自带 4:3 支持，不必解除 EDID
```

界面上也能开：**菜单 → 偏好设置 → 勾选「在外接显示器上拉伸」**，保存即可。
（勾选后程序会自动把 `keep_external_only` 关掉，避免走到下面那段没验证的路径。）

同时要把 4:3 分辨率在 **NVIDIA 控制面板里为外接屏单独建一份** —— 内置屏建过的不通用。

想确认外接屏都支持哪些分辨率：

```bash
DisplaySwitchCLI.exe list
```

### 高级玩法：让程序自己关内置屏

如果两块屏都要用、需要程序每次切换时自己开关内置屏，把 `keep_external_only` 设成 `1`。
这会走 `SDC_TOPOLOGY_EXTERNAL` 拓扑切换 —— **这条路径作者没有实测过**。

程序在动手之前会先用 `SDC_VALIDATE` 干跑校验一次，系统不接受就直接退出、不做任何修改，
所以最坏情况是「切换失败并报错」，不会留下半截状态。

### 外接屏要不要禁用监视器设备

- **先别勾**。大部分显示器本身就支持 4:3，只改分辨率就够了。
- 只有当外接屏也锁了时序、4:3 分辨率设不上去时，再勾「拉伸时禁用监视器设备」重试。
  这一步会禁用**外接屏的**监视器设备节点，和内置屏是同一套 API。

遇到问题欢迎提 issue，把 `DisplaySwitch.log` 一起贴上来。

---

## 6. 配置文件 `display.cfg`

记事本直接改，或者用图形界面改完点「保存设置」。

```ini
stretch_width=1280          # 拉伸分辨率宽
stretch_height=882          # 拉伸分辨率高
stretch_refresh=0           # 0 = 自动取该分辨率下最高刷新率
stretch_target=internal     # internal=笔记本内置屏 / external=外接屏 / auto=自动
stretch_disable_monitor=1   # 拉伸时禁用「监视器」设备（解除 EDID 限制）
daily_enable_monitor=0      # 回日常时: 1=强行启用监视器设备 / 0=按存档还原（推荐 0）
keep_external_only=1        # 拉伸时是否只保留一块活动的屏
settle_ms=1500              # 每次改完等待稳定的毫秒数
log=1                       # 是否写 DisplaySwitch.log
auto_elevate=1              # 需要时自动弹 UAC 提权
open_nvcp_on_missing=1      # 找不到自定义分辨率时自动打开 NVCP
internal_match=             # 手工指定内置屏关键字（留空=按接口类型判断）
monitor_match=              # 手工指定监视器设备关键字（留空=自动匹配）
```

---

## 7. 切换流程

### 切到【真实拉伸】
1. 读当前显示状态，确认目标屏（内置屏）是活动的。
2. 找到目标屏对应的**监视器**设备节点。
   - 已经是禁用状态 → 跳过（本机就是这种情况，所以**不需要管理员权限**）。
   - 还是启用状态 → 调用 `CM_Disable_DevNode` 禁用它（**这一步需要管理员**，程序会自动弹 UAC 提权重跑）。
3. 等 1.5 秒让系统重新枚举显示模式（EDID 消失后模式表会刷新）。
4. 在目标屏上应用 `1280×882`（`ChangeDisplaySettingsExW`）。
5. 校验：重新读取，确认分辨率真的是 1280×882。
   - 成功 → 记录回滚点，退出码 0。
   - 失败 → 按回滚点还原（三级降级，见下）。

### 切回【日常】
1. 读当前状态，按 `daily.mon` 存档还原监视器设备状态（本机保持禁用，**不需要管理员**）。
2. 按 `daily.ccd` 存档精确还原显示拓扑 + 分辨率。
   读存档时会自动做一次 **LUID 重映射** —— 存档里的 `adapterId` 是保存时的显卡 LUID，
   而 Windows **每次重启都会重新分配**，映射回当前值之后这份旧存档才能继续用。
3. 校验；不一致就走降级方案（见下）。
4. 如果刚才确实做了 LUID 重映射，且画面已校验为日常状态，会**顺手把 `daily.ccd` 刷新一遍**
   （自愈），下次回日常就是干净的成功路径。

### 降级回滚
任何一步失败都会按顺序尝试：

1. **严格还原**：用快照调 `SetDisplayConfig(SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_SAVE_TO_DATABASE)`。
   调用前先用 `SDC_VALIDATE` 干跑一遍，参数不合法就直接跳过，不会把画面留在半成品状态。
2. **宽松还原**：加 `SDC_ALLOW_CHANGES` 重试。
3. **降级兜底**：
   - 内置屏**还亮着**（`stretch_target=internal` 的拉伸玩法全程如此）→ 不动拓扑，直接按
     `daily.txt` 逐屏 `ChangeDisplaySettingsExW` 设回分辨率；
   - 内置屏**没亮** → 先 `SDC_TOPOLOGY_EXTEND`（失败再试 `SDC_TOPOLOGY_INTERNAL`）把它拉回来，再设分辨率。

> ⚠️ 有几个 CCD flag 组合是**必然返回 87（参数错误）**的，别再用：
> `SDC_PATH_PERSIST_IF_REQUIRED` / `SDC_ALLOW_PATH_ORDER_CHANGES`（与 `SDC_USE_SUPPLIED_DISPLAY_CONFIG` 同用）、
> `SDC_SAVE_TO_DATABASE`（与 `SDC_TOPOLOGY_*` 同用）、以及 `SDC_VALIDATE` 与 `SDC_APPLY` 同用。
> 这些结论是用 `tools/probe_ccd.cpp` 逐个组合实测出来的。

存档文件用「二进制快照 + `FNV-1a` 哈希校验」，文件损坏会被发现并拒用，不会拿着坏数据乱改你的显示配置。

---

## 8. 一键触发方式（任选）

| 方式 | 怎么做 | 特点 |
|---|---|---|
| **图形界面** | 双击 `DisplaySwitch.exe` | 看得见状态，能改设置 |
| **桌面快捷方式** | 跑 `make-desktop-shortcut.bat` | 双击即切，无窗口 |
| **托盘菜单** | 右键托盘图标 → 一键切换 | 不用切回桌面 |
| **固定到任务栏** | 把 `run-toggle.bat` 拖到任务栏 | 点一下就切 |

---

## 9. 常见问题

**Q：点了切换没反应？**
看 `DisplaySwitch.log` 最后几行，或者双击 `run-check.bat`。退出码含义见第 5 节。

**Q：重启之后「回日常」一直失败（退出码 3）？**
v1.2 已修。原因是 `daily.ccd` 里存的是保存时的**显卡 LUID**，而 Windows 每次重启都会重新分配，
旧 LUID 再拿去调 `SetDisplayConfig` 就返回 `87（参数错误）`。
现在读存档时会自动重映射，并且在第一次成功回日常后自动刷新基准存档。
如果你手上的版本日志里还出现 `㜸⠠迥낕铩꾯胣⦂` 这种乱码，那就是 v1.1 或更早，更新即可。
另外任何时候都可以在日常分辨率下跑一次 `DisplaySwitchCLI.exe save` 手动重建基准。

**Q：明明没动设置，拉伸目标分辨率却变了？**
图形界面右侧「可用分辨率」列表里**点一下**就会把该分辨率填进上方的「拉伸分辨率」输入框
（v1.2 起会写一条日志提示）。要让改动永久生效，还得点「保存设置到 display.cfg」；
不点的话下次启动会读回原值。

**Q：弹了 UAC 窗口？**
说明这一步需要管理员权限（正在禁用/启用监视器设备）。**允许它**，程序会在提权后的新进程里把操作做完。
你这台机器的监视器设备本来就是禁用的，所以正常使用时**不应该**弹 UAC。如果弹了，检查 `display.cfg` 里 `daily_enable_monitor` 是不是被改成 `1` 了。

**Q：NVIDIA 控制面板里找不到 1280×882？**
双击 `run-stretch.bat` 时会提示，图形界面会给出提示，也可以点「打开 NVIDIA 控制面板」→ 显示 → 更改分辨率 → 自定义 → 新建 `1280×882`。
建的时候注意：**先让监视器设备处于禁用状态**，否则 NVCP 可能不让保存。

**Q：切换后画面比例不对？**
NVIDIA 控制面板 → 调整桌面尺寸和位置 → 缩放模式选 **「全屏」**，并勾选「覆盖游戏和程序设置的缩放模式」。

**Q：怎么彻底恢复成没装过这个程序的样子？**
1. `DisplaySwitchCLI.exe daily` 回到日常；
2. 设备管理器 → 监视器 → 右键「通用即插即用监视器」→ 启用设备（如果你想让它是启用状态）；
3. 删掉 `D:\DisplaySwitch` 整个文件夹。

**Q：快捷键被别的程序占用了？**
换个组合，比如 `Ctrl+Alt+F9`。

---

## 10. 重新编译

双击 `build.bat`。它会依次编译两个资源脚本（清单 + 图标 + 版本信息）和两个前端。

手动编译（在 `D:\DisplaySwitch` 下）：

```bash
# 资源（-I src 是为了让 .rc 里的 #include "version.h" 找得到）
Y:/msys64/ucrt64/bin/windres.exe -I src src/gui.rc -O coff -o build/gui.res
Y:/msys64/ucrt64/bin/windres.exe -I src src/cli.rc -O coff -o build/cli.res

# 图形界面版（注意 -mwindows 和 -municode 都要有）
Y:/msys64/ucrt64/bin/g++.exe -std=c++17 -O2 -DUNICODE -D_UNICODE \
    -static -s -mwindows -municode \
    src/core.cpp src/main_gui.cpp build/gui.res -o DisplaySwitch.exe \
    -luser32 -lgdi32 -lshell32 -lsetupapi -lcfgmgr32 -lcomctl32

# 控制台版（带 cli.res，才有图标和版本信息）
Y:/msys64/ucrt64/bin/g++.exe -std=c++17 -O2 -DUNICODE -D_UNICODE \
    -static -s \
    src/core.cpp src/main_cli.cpp build/cli.res -o DisplaySwitchCLI.exe \
    -luser32 -lgdi32 -lshell32 -lsetupapi -lcfgmgr32
```

版本号只改 `src/version.h` 一处，两个 exe 的属性都会跟着变。

> ⚠️ 图形版必须同时加 `-mwindows` 和 `-municode`。只用 `-mwindows` 会报
> `undefined reference to WinMain`（因为入口是 `wWinMain`），而且 MinGW 有时
> 不打印具体原因，只给一行 `collect2.exe: error: ld returned 1 exit status`，很难查。

图标缺失时用 `python tools/make_icon.py` 重新生成。

这个脚本用 **Pillow**（`pip install pillow`）画图，是整个项目里唯一需要额外装包的地方 ——
程序本身仍然零依赖，只有改图标才用得到它。`python tools/make_icon.py preview`
会额外导一张各尺寸对比图，方便确认 16px 下还能不能看。

### 显示配置诊断工具 `tools/probe_ccd.cpp`

排查「切换失败」时用它，**全程只读**（所有调用都带 `SDC_VALIDATE`，不会改动任何显示设置）：

```bash
Y:/msys64/ucrt64/bin/g++.exe -std=c++17 -O2 -DUNICODE -D_UNICODE -static -s \
    tools/probe_ccd.cpp -o build/probe_ccd.exe -luser32 -lgdi32
cd D:/DisplaySwitch && ./build/probe_ccd.exe
```

它会打印：当前活动的显示路径（LUID / source id / target id / GDI 名）、
`daily.ccd` 里的 LUID 与当前是否一致、以及各组 CCD flag 组合的返回码。
本项目那几个「必然返回 87」的 flag 组合就是这么找出来的。

> ⚠️ 所有 `.bat` 脚本都**必须保持纯 ASCII**（连 `rem` 注释都不能有中文）。
> `cmd.exe` 是按系统 OEM 代码页（中文系统是 GBK）读 `.bat` 的，UTF-8 中文会被解析成乱码，
> 直接报 `'岄潰' 不是内部或外部命令`，而且会**打断 `^` 行续接**，让整段命令散架。
> 中文说明写在 `README.md` 里就好。

---

## 11. 技术要点

- **显示拓扑 / 分辨率**：`QueryDisplayConfig` / `SetDisplayConfig` / `ChangeDisplaySettingsExW`
- **适配器 LUID 不可跨重启缓存**：`DISPLAYCONFIG_PATH_INFO` 的 `adapterId` 是 LUID，
  每次重启都会变；存档里的旧 LUID 必须重映射成当前值，否则 `SetDisplayConfig` 直接返回 `87`。
  这是本项目最大的一个坑，`core.cpp` 的 `RemapSnapshotAdapters()` 专门处理它
- **CCD flag 有互斥关系**：`SDC_VALIDATE` 与 `SDC_APPLY` 互斥；`SDC_TOPOLOGY_*` 不能配 `SDC_SAVE_TO_DATABASE`；
  `SDC_PATH_PERSIST_IF_REQUIRED` / `SDC_ALLOW_PATH_ORDER_CHANGES` 与 `SDC_USE_SUPPLIED_DISPLAY_CONFIG` 同用会失败。
  全都在 `SDC_VALIDATE` 下实测过（`tools/probe_ccd.cpp`）
- **监视器设备开关**：`SetupDiGetClassDevs(GUID_DEVCLASS_MONITOR)` + `CM_Disable_DevNode` / `CM_Enable_DevNode`
- **内置屏识别**：现代笔记本的内屏报 `DISPLAYPORT_EMBEDDED`(11) 而不是 `INTERNAL`，所以判断要覆盖 INTERNAL / LVDS / DISPLAYPORT_EMBEDDED / UDI_EMBEDDED 四种
- **提权**：`ShellExecuteExW("runas")`，子进程带 `--elevated` 标记避免无限递归；父进程等待子进程退出并回传退出码
- **图形界面**：全部手写 Win32 + `comctl32`，`-mwindows`，无 MFC/Qt。操作跑在工作线程里，日志通过 `PostMessage` 回主线程，界面不会卡死
