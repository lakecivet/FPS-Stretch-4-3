// 版本号：rc 资源脚本和 C++ 代码共用，改动只改这一处
#pragma once

#define APP_VERSION_MAJOR  1
#define APP_VERSION_MINOR  1
#define APP_VERSION_PATCH  0
#define APP_VERSION_BUILD  0

#define APP_VERSION_STR    "1.1.0"
#define APP_VERSION_STR_W  L"1.1.0"

// 对外显示名（窗口标题 / 托盘 / 关于 / 版本信息）
// 注意：InternalName / OriginalFilename 仍然用 ASCII 的 DisplaySwitch，
// 因为 exe 文件名保持英文（中文路径会让 .bat 和快捷方式出问题）。
#define APP_NAME_STR       "赛琳娜真实拉伸"
#define APP_NAME_STR_W     L"赛琳娜真实拉伸"
#define APP_TITLE_STR_W    APP_NAME_STR_W L" " APP_VERSION_STR_W
