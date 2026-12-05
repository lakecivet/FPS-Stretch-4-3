# 赛琳娜真实拉伸

**笔记本打 FPS 想用 4:3 拉伸？一键切过去，打完一键切回来。**

![界面截图](screenshot-gui.png)

[![Release](https://img.shields.io/github/v/release/lakecivet/FPS-Stretch-4-3)](https://github.com/lakecivet/FPS-Stretch-4-3/releases/latest)
[![Build](https://github.com/lakecivet/FPS-Stretch-4-3/actions/workflows/build.yml/badge.svg)](https://github.com/lakecivet/FPS-Stretch-4-3/actions/workflows/build.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)

## 它解决什么问题

笔记本屏幕出厂自带一份「支持的分辨率清单」（EDID），显卡照着清单限制选项——
所以你在 NVIDIA 控制面板里建好 4:3 自定义分辨率，往往**还是切不过去**。

这个工具干两件事：

1. 暂时「合上」这份清单（禁用系统的监视器设备节点，画面不受影响）
2. 把分辨率切到你选的那一档，比如 `1280×882`

打完游戏点「回到日常」，一切还原。整个过程不碰游戏、不碰驱动，纯系统 API，免安装、零依赖。

## 快速上手

> 前提：Windows 10/11 + NVIDIA 显卡。

1. 从 [Releases](https://github.com/lakecivet/FPS-Stretch-4-3/releases/latest) 下载 `DisplaySwitch-vX.X.X-win64.zip`，解压到**英文路径**（如 `D:\DisplaySwitch`）
2. 在 NVIDIA 控制面板里**建一次 4:3 自定义分辨率**（显示 → 更改分辨率 → 自定义 → 新建 `1280x882`）。
   找不到入口的话，程序菜单里有「NVIDIA 控制面板」一键打开
3. 双击 `DisplaySwitch.exe`：
   - 点 **「切换为真实拉伸」** → 选一档分辨率 → 开打
   - 打完点 **「回到日常」** → 切回日常分辨率

第一次切换会弹一次 UAC（管理员确认），点允许即可——禁用/启用监视器设备需要这个权限。

## 想一键切换？

| 方式 | 做法 |
|---|---|
| 桌面快捷方式 | 双击 `make-desktop-shortcut.bat`，之后桌面双击即切 |
| 托盘 | 右键托盘图标 → 一键切换 |
| 命令行 | `DisplaySwitchCLI.exe toggle` |

托盘菜单里还有：保存日常基准、紧急恢复（黑屏自救）、运行日志。主窗口的 X 是**最小化到托盘**，真正退出走托盘菜单的「退出」。

## 配置

界面里点「编辑偏好…」就能改分辨率档位和开关。想手改也行，记事本打开 `display.cfg`，**改完点主界面「刷新状态」立即生效**：

```ini
stretch_presets=1280x882,1568x1080,1280x1080   # 拉伸档位（弹菜单里的顺序）
daily_presets=2560x1600                        # 日常档位
stretch_target=internal                        # internal=内置屏 / external=外接屏
settle_ms=1500                                 # 切换后等待毫秒数
```

## 用外接显示器？

默认配置只针对笔记本内置屏。外接屏玩法：先 `Win+P` 选「仅第二屏幕」，然后把 `stretch_target` 改成 `external`（或界面里勾「在外接显示器上拉伸」），4:3 分辨率要在 NVIDIA 控制面板里**给外接屏单独建一份**。

> ⚠️ 外接屏这条路作者没有硬件实测过，遇到问题欢迎 [提 issue](https://github.com/lakecivet/FPS-Stretch-4-3/issues)，附上 `DisplaySwitch.log`。

## 常见问题

**点了切换没反应？** 打开菜单里的「运行日志」，或双击 `run-check.bat` 看状态。

**又弹 UAC 了？** 正常——有一步需要管理员权限就弹一次。你的屏幕如果平时监视器设备就是禁用的，日常往返不会弹。

**NVIDIA 面板里没有 1280×882？** 先确认监视器设备处于禁用状态再建（程序拉伸模式下就是禁用的），建完直接切。

**画面比例不对（被拉伸成 16:9）？** NVIDIA 控制面板 → 调整桌面尺寸和位置 → 缩放模式选**「全屏」**，并勾选「覆盖游戏和程序设置的缩放模式」。

**想彻底卸载？** `DisplaySwitchCLI.exe daily` 切回日常 → 删掉整个文件夹。没有别的残留。

## 从源码构建

双击 `build.bat`（需要 [MSYS2](https://www.msys2.org) 的 MinGW-w64 g++，C++17）。纯 Win32 API，无第三方库。

| 文档 | 内容 |
|---|---|
| [ARCHITECTURE.md](ARCHITECTURE.md) | 代码结构、切换调用链、踩坑记录（想改代码先读它） |
| [DESIGN.md](DESIGN.md) | 界面设计规则 |
| [CHANGELOG.md](CHANGELOG.md) | 每个版本改了什么 |
| [HANDOVER.md](HANDOVER.md) | 交接文档：现状、待办 |

## 已知限制

- 外接屏路径未经硬件实测；AMD / Intel 显卡未验证（理论上通用）
- 界面只有中文

## License

[MIT](LICENSE)
