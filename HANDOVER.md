# 交接文档 · 截至 v1.1.0

> 写给「隔一段时间回来继续改」的自己，或者下一个接手的人。
> 目标是：**五分钟搞清楚现在是什么状态、从哪下手，以及哪些地方别乱动。**

最后更新：2026-12-05 · 版本 **v1.1.0** · 仓库 <https://github.com/lakecivet/FPS-Stretch-4-3>

---

## 1. 一句话现状

工具已经可用、已发布、已在自用。核心功能（4:3 拉伸切换）稳定，界面经过三轮重做定稿。
**v1.1.0 是一轮审查驱动的质量迭代**：模式判定一致性、原子写、GUI 补 save/emergency 入口、
启动自愈、绘制缓存、单测 + CI。切换核心流程一行没动。

| 项目 | 状态 |
|---|---|
| 版本 | v1.1.0（2026-12-05） |
| Releases | v1.0.0 ~ v1.0.2；v1.1.0 待发 |
| 代码量 | core 2400 行 + GUI 3200 行 + CLI 105 行 + 单测 100 行 ≈ 5800 行 |
| 依赖 | 运行时零第三方依赖（gdiplus/ole32 是系统组件）；改图标要 Python + Pillow |
| 单测 | `build\test_core.exe`（build.bat 自动编译运行），CI 也跑 |
| 实测范围 | **只有单屏笔记本**（作者机器），外接屏路径未验证 |

---

## 2. 现在它能干什么

- 点「切换为真实拉伸」→ 弹出偏好列表 → 选一档 4:3 分辨率 → 自动禁用监视器设备 + 切分辨率
- 点「回到日常」→ 弹列表 → 选一档 → 恢复监视器设备 + 切回原分辨率
- 偏好（两组分辨率）可在界面里增删改、调顺序，存进 `display.cfg`
- 每次切换前自动落盘回滚点，失败自动还原
- 黑屏急救：`DisplaySwitchCLI.exe emergency`（托盘/主菜单里也有入口）
- **保存日常基准**：托盘/主菜单里有了（原来只有 CLI）
- **启动自愈**：监视器设备残留禁用（切换中断导致）时弹窗一键恢复（`enablemon`）
- `display.cfg` 支持热重载：手改后点「刷新状态」即生效，不用重启
- 点 X 是**收到托盘**，真正退出走托盘/菜单的「退出」
- 托盘 + 菜单 + 独立日志窗口

**已经删掉的功能**（别再想不起来找）：
- 全局热键 `Ctrl+Alt+S` —— v1.0.1 移除，原因是"没必要"。要恢复的话代码在 git 历史 `15ccc4c^` 里
- 主界面的「只切拉伸 / 只切日常 / 存为日常基准 / 紧急恢复」四个按钮 —— 收进 CLI 和偏好系统了
- 「可用分辨率」列表 —— 换成偏好列表

---

## 3. 代码地图

```
src/
├─ core.h / core.cpp    ← 所有 Win32 系统调用（CCD / GDI / 设备管理器）+ 配置/存档/判定
├─ main_gui.cpp         ← 全部界面：自绘按钮、卡片、列表、设置窗口
├─ main_cli.cpp         ← 只做参数解析，~105 行
├─ version.h            ← 版本号，改版本只动这里（所有标题/托盘都引用宏，别再硬编码）
├─ gui.rc / cli.rc      ← 资源：清单、图标、VERSIONINFO、壁纸 PNG(102)、界面图标(201~204)
├─ icon.ico             ← 脚本生成，别手改
├─ wallpaper.png        ← 界面壁纸源图（PNG 编进 exe；wallpaper.bmp 是换图用的母本）
└─ icons/*.bin          ← 界面小图标，脚本生成，别手改
tests/
└─ test_core.cpp        ← core 纯逻辑单测（ParsePreset/MatchesAnyPreset/QuoteArg/Fmt/TrimW）
.github/workflows/
└─ build.yml            ← CI：编译两版 + 跑单测（windows-latest + msys2）
```

**唯一铁律：界面上不许直接调 Win32 显示 API。** 两个前端都只调用 core 里的命令函数，
这样 CLI 和 GUI 行为永远一致。**模式判定同理**：只准用 core 的 `MatchesAnyPreset`，
别再写「内置屏亮不亮」之类的第二套判定（status 曾经因为这个报错状态）。

**op 字符串可以带分辨率后缀**（`stretch@1568x1080[@hz]` / `daily@2560x1600[@hz]`）：
凡是「用户从偏好列表里选的档」都必须编码进 op，因为要提权时会拉起一个全新的
`--op` 子进程，子进程内存里只有 display.cfg 的默认值 —— 不带后缀用户的选择就被丢掉
（v1.1.0 前的真实 bug，选 1568x1080 实际切到了 1280x882）。解析在 `DispatchOp`，
拼装用 `OpWithRes()`，GUI 主进程和提权子进程走的是同一条解析路径。

**GUI 链接注意**：壁纸走 GDI+ 解码，链接要多 `-lole32 -lgdiplus`，漏了会报
`CreateStreamOnHGlobal` 未定义。

---

## 4. 几个关键设计决策（以及为什么）

改之前先看这几条，否则容易改坏。

### 4.1 模式判定只有一条依据

**当前分辨率是否命中某个「拉伸偏好」。** 命中 = 拉伸模式，不命中 = 日常模式。

不引入"上次是哪个模式"这种状态。好处是开机停在哪就是哪，永远不需要用户先"存一次基准"。
之前那版靠存档判断，结果重启后 LUID 变了就误判。

### 4.2 为什么必须禁用「监视器设备」

内置屏的 EDID 写死了面板支持的时序，NVIDIA 控制面板里建的自定义分辨率只要 EDID 还在，
就未必能应用。禁用设备管理器里那个"监视器"节点，系统不读 EDID 了，自定义分辨率才生效。

代价：需要管理员权限，每次切换弹 UAC。**这是产品固有的，不是 bug。**

### 4.3 界面为什么全是透明的

定稿方向是「卡片只留 1px 描边，底下直接是壁纸」。三条必须守住的：
- 控件一律**不铺底色**（STATIC 返回 `NULL_BRUSH`，ListView 设 `CLR_NONE`）
- 表头必须手动贴窗口快照（`PaintCellBackdrop`），因为它拦不住自己刷底
- 壁纸压暗 `SCRIM_ALPHA = 216`（85%），低于这个值文字会糊

### 4.4 外接屏为什么标着「未实测」

作者只有单屏笔记本，`SDC_TOPOLOGY_EXTERNAL`、`ApplyDeactivateInternal` 这些分支
在本机永远返回 31，**从来没真正跑过**。所以：
- 界面上的「在外接显示器上拉伸」勾选后会自动关掉 `keep_external_only`，
  强制走"只改分辨率、不动拓扑"的安全路径
- 拉伸前加了两道干跑：`SDC_VALIDATE` 和 `CDS_TEST`，不通过就退出、一次都不改

**如果哪天有了外接屏 / EDID 假负载，把这两条路径验掉，就能把 README 里那句
"没有硬件实测"删掉。** 这是当前最大的待办。

---

## 5. 下次想改什么，从哪下手

| 想做的事 | 动哪里 |
|---|---|
| 改界面配色 | `main_gui.cpp` 顶部 `COL_*` 宏，唯一入口 |
| 改布局 / 间距 | `Layout()`（主窗口）、`SetLayout()`（偏好设置窗口），全部用 `Sc()` 缩放 |
| 加一个新按钮 | `CreateControls()` 里 `MakeButton` + `Layout()` 里 `MoveWindow` + `OnCommand` 里分支 |
| 加界面图标 | `tools/make_icons.py` 加个 `icon_xxx()`，`gui.rc` 加资源号，`IconOf()` 加映射 |
| 换程序图标 | `tools/make_icon.py`，跑一遍即可 |
| 加一档默认偏好 | `wWinMain` 里 `stretchPresets` 的兜底，或直接改 `display.cfg` |
| 改切换等待时间 | `display.cfg` 的 `settle_ms`（200~10000ms 自动 clamp） |
| 恢复全局热键 | 见 git `15ccc4c^` 那个提交，整段抄回来 |
| 改模式判定 | core 的 `MatchesAnyPreset`（唯一入口，CLI/GUI/测试共用） |
| 加新的落盘文件 | 必须走 core 的 `WriteFileAtomic`，别直接 ofstream trunc |
| 跑单测 | `build\test_core.exe`（build.bat 自动编译运行） |
| 加新功能到右卡空白区 | `Layout()` 里注释标了「以后加新功能就往这儿放」 |

---

## 6. 发布流程（可照抄）

```bash
# 1. 改版本号
#    src/version.h 里的 PATCH 和两个 STR

# 2. 重新编译（CLI 千万不要加 -municode）
Y:/msys64/ucrt64/bin/windres.exe -I src src/gui.rc -O coff -o build/gui.res
Y:/msys64/ucrt64/bin/windres.exe -I src src/cli.rc -O coff -o build/cli.res
Y:/msys64/ucrt64/bin/g++.exe -std=c++17 -O2 -DUNICODE -D_UNICODE -Wall -Wextra \
  -Wno-unused-parameter -static -s -mwindows -municode \
  src/core.cpp src/main_gui.cpp build/gui.res -o DisplaySwitch.exe \
  -luser32 -lgdi32 -lmsimg32 -lshell32 -lsetupapi -lcfgmgr32 -lcomctl32
Y:/msys64/ucrt64/bin/g++.exe -std=c++17 -O2 -DUNICODE -D_UNICODE -Wall -Wextra \
  -Wno-unused-parameter -static -s \
  src/core.cpp src/main_cli.cpp build/cli.res -o DisplaySwitchCLI.exe \
  -luser32 -lgdi32 -lshell32 -lsetupapi -lcfgmgr32
# 或者直接双击 build.bat

# 3. 打包
mkdir -p dist/DisplaySwitch-vX.Y.Z
cp DisplaySwitch.exe DisplaySwitchCLI.exe display.cfg README.md ARCHITECTURE.md \
   LICENSE build.bat run-*.bat make-desktop-shortcut.bat dist/DisplaySwitch-vX.Y.Z/
/c/Windows/System32/tar.exe -a -c -f dist/DisplaySwitch-vX.Y.Z-win64.zip \
   -C dist DisplaySwitch-vX.Y.Z

# 4. 提交 + 打 tag + 推
git add -A && git commit -m "..." && git tag -a vX.Y.Z -m "..." 
git push origin main && git push origin vX.Y.Z

# 5. 发 Release（API，附件三个）
#    见项目记忆里的 curl 命令，注意所有 curl 都要加 --ssl-no-revoke
```

> exe **不进 git**（`.gitignore` 里有），只放 Release。这样历史不会每次编译都涨 5MB。

---

## 7. 踩过的坑（浓缩版，别再踩）

1. **存档跨重启失效**：`DISPLAYCONFIG_PATH_INFO.adapterId` 是 LUID，每次重启都变，
   旧存档直接给 `SetDisplayConfig` 会返回 **87**。必须走 `RemapSnapshotAdapters()`。
2. **`SDC_VALIDATE` 和 `SDC_APPLY` 互斥**，同传就是 87。干跑要写
   `(flags & ~SDC_APPLY) | SDC_VALIDATE`。
3. **ListView 不能开 `LVS_EX_DOUBLEBUFFER` 再搞透明**：双缓冲画在离屏位图上，
   跳过底色就是未初始化内存 → 雪花噪点。关掉直接画到窗口 DC 才行。
4. **表头拦不住**：`WM_ERASEBKGND` 子类没用，它自己在主题绘制里刷底。
   解法是在 `CDDS_PREPAINT` 里主动贴窗口快照。
5. **表头右侧白斑**：那是"最后一列右边"的空白带，控件按主题色刷白。
   解法是把最后一列拉满到右边缘，从结构上消掉，不是补画。
6. **CLI 版加 `-municode` 会链接失败**（入口是 `main` 不是 `wmain`）。
7. **从 Bash 起的常驻进程会被作业对象回收**：`cmd //c start explorer.exe` 会跟着命令一起死。
   必须用 `subprocess.Popen(..., creationflags=0x8)`（`DETACHED_PROCESS`）。
   `CREATE_BREAKAWAY_FROM_JOB` 会被系统拒绝（WinError 5）。
8. **`.bat` 里只能写 ASCII**，中文注释会让 cmd 按 GBK 解析直接崩。
9. **GUI 链接要 `-lole32 -lgdiplus`**（PNG 壁纸走 GDI+ / CreateStreamOnHGlobal），
   漏了 collect2 只给一句 "ld returned 1 exit status"，不提示缺哪个符号 ——
   用 `nm -u xxx.o` 查未定义符号。
10. **清死 ID 会移动控件编号**：`tools/ui_check.py` 里硬编码了控件 ID
    （IDC_BTN_MENU=1020 / IDC_LB_DAILY=1023 / IDC_SET_CHK_EXTERNAL=1038 /
    IDC_SET_APPLY=1040），增删 enum 项后记得同步，否则脚本拉起界面点不到东西。
11. **写配置/存档必须走 `WriteFileAtomic`**（先 .tmp 再 rename），直接 trunc 写
    崩溃时会截断文件。新加落盘函数一律用它。

---

## 8. 已知限制

| 限制 | 影响 | 有没有救 |
|---|---|---|
| 外接屏路径未实测 | 用外接屏的用户可能遇到没覆盖的情况 | 有硬件就能验，待办 |
| 切换会弹 UAC | 禁用监视器设备必须提权 | 产品固有，无解 |
| 只支持 NVIDIA 自定义分辨率流程 | AMD / Intel 没验证 | 理论通用，未测 |
| 没有多语言 | 全是中文 | 没需求 |
| 界面用 150% DPI 调过 | 其他缩放比可能挤 | `Sc()` 统一缩放，问题不大 |

---

## 9. 相关文档

- `README.md` —— 用户视角：怎么用、配置项、原理
- `ARCHITECTURE.md` —— 代码视角：调用链、改哪里、坑的详细版
- `DESIGN.md` —— 界面规矩：改 UI 前必读，违反会立刻变丑
- `CHANGELOG.md` —— 每个版本改了什么、为什么

---

## 10. 下次开工的第一步

```bash
cd /d/DisplaySwitch
git status          # 应该是干净的
git log --oneline -3
python tools/ui_check.py main    # 拉起程序 + 截图，确认现在长什么样
```

如果 `ui_check.py` 报找不到窗口，多半是程序已经在跑——先 `taskkill /F /IM DisplaySwitch.exe`。
