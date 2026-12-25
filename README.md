<p align="center"><img src="docs/banner.png" alt="ViceWave · 罪城声浪" width="100%"></p>

<div align="center">

**听清街头对白，跟上电台歌词，看懂警方掌握的线索。**

[![3.2.5](https://img.shields.io/badge/3.2.5-正式版-ffabd1?style=flat-square&labelColor=20283c)](https://github.com/Snow0220/ViceWave/releases/tag/v3.2.5) ![Windows x64](https://img.shields.io/badge/Windows-x64-9fceff?style=flat-square&labelColor=20283c) ![独立版](https://img.shields.io/badge/独立版-无需_VISE-85efdb?style=flat-square&labelColor=20283c)

**[下载 3.2.5 · Windows 完整包](https://github.com/Snow0220/ViceWave/releases/download/v3.2.5/ViceWave-3.2.5-Windows-x64.zip)**　·　[更新说明](https://github.com/Snow0220/ViceWave/releases/tag/v3.2.5)　·　[安装与升级](native325/INSTALL.md)　·　[源码包](https://github.com/Snow0220/ViceWave/releases/download/v3.2.5/ViceWave-3.2.5-Source.zip)　·　[反馈问题](https://github.com/Snow0220/ViceWave/issues)

**本版更新**　隐藏警情卡后仍可显示警方对白，两者的不透明度可以分别调整。修复歌词频谱预览残留，减少隐藏时的无效刷新。已通过离线回归，欢迎[反馈实机表现](https://github.com/Snow0220/ViceWave/issues)。

</div>

## 功能展示与安装教程

https://github.com/user-attachments/assets/040323d6-a43c-4fe7-a17d-7d2a85b4dcd3

演示录制于 3.2.4，安装步骤同样适用于 3.2.5。

**00:00** 路人对白、电台歌词与警情卡　·　**00:25** 下载与安装　·　**00:59** F1 设置

<p align="center"><img src="https://github.com/user-attachments/assets/4758e418-9a40-4338-904f-9e6ee57663d5" width="48%" alt="警情卡按嫌犯分别显示外貌、上衣和下装">&nbsp;<img src="https://github.com/user-attachments/assets/c8438152-c790-4db1-84ef-f565416bfd7b" width="48%" alt="右侧双语歌词与对称频谱"></p>

<p align="center"><sub>双人警情卡　·　右侧双语歌词与对称频谱　｜　均为 3.0 界面示例</sub></p>

## 游戏里能看到什么？

追捕时，左侧警情卡把两名嫌犯的线索分开，方便你看出警方认出了谁、记住了哪辆车。开车听歌时，歌名留在原位，插播的电台节目字幕会移开。你可以只看歌词，也可以让一条细小的频谱跟着画面律动。

| 频道 | 游戏里能看到什么 | 可以怎么调 |
| --- | --- | --- |
| 人物对白 | 路人和剧情对白自然切换，支持中英双语和说话人标识 | 调整路人字幕范围、位置、字号、字色和不透明度 |
| 警情卡 | 追捕与搜索状态、位置、外貌、衣着、载具和双人线索 | 独立摆放，分开调整卡片背景与文字 |
| 警方对白 | 调度中心、警员和空中支援用不同颜色标识，圆角对白框随内容变化 | 与警情卡分开移动和缩放，调整正文与背景 |
| 电台节目 | DJ、广告和节目对白，在有歌曲信息时自动避让 | 单独开关和定位 |
| 歌曲歌词 | 歌名、歌手、当前句与上下句，支持双语滚动 | 左右贴边或上下居中，任选波浪、细柱、峰线、对称频谱或关闭 |

<details>
<summary>查看 F1 频谱设置与自定义 RGB 配色</summary>

<p align="center"><img src="https://github.com/user-attachments/assets/33bd4f80-c729-4108-b7ca-50d4c0ab7970" width="490" alt="歌曲歌词设置页展开自定义 RGB 后的界面"></p>

</details>

## 安装与升级

适用于 **Windows x64 · 游戏 1.0.2.1 · .NET Framework 4.8**。启动器需支持原生 DLL 模组。无需另装 VISE、ViceHook、Python 或 Qt。

1. 退出游戏和启动器，将完整包解压到独立文件夹，运行 **ViceWave.Manager.exe**。
2. 选择启动器目录或实际加载的 `mod`、`mods` 目录。核对变更清单，确认安装。
3. 重开启动器，启用原生模组和 **ViceWave.dll**。进入可操作场景后按 **F1**。

**已有 3.2.x 独立版**　可在管理器中检查更新，再对原目录执行检查与修复，保留个人设置。在线检查失败时可下载完整包。

**仍在使用 2.x 或 3.0 Beta**　请下载完整包。先停用启动器内置的旧版 ViceWave，再按提示卸载旧组件。旧版设置不迁移。其他模组需要 VISE 时请保留它。[查看详细说明](native325/INSTALL.md)

## 进游戏后怎么调？

| 默认按键 | 用法 |
| --- | --- |
| **F1** | 打开设置，再按一次保存退出 |
| **Tab / Shift + Tab** | 向后或向前切换频道，最后一页是「通用设置」 |
| **↑ ↓ / ← →** | 选择项目 / 调整数值或切换样式 |
| **Enter** | 确认选项。在「位置调整」中进入移动模式，用方向键移动，再按 Enter 确认 |
| **Esc** | 在移动模式中返回，在设置主界面中保存退出 |
| **F2** | 在编辑器里切换按键提示 |

**路人字幕范围**　按 F1，进入「人物对白 → 路人字幕范围」，用左右键选择近距离 5 米、沉浸 8 米（默认）、标准 12 米或远距离 20 米，按 Esc 保存。只影响普通路人的字幕，游戏音量、警员对白和电台字幕保持不变。

**切换简繁体**　打开「通用设置」，分别调整字幕语言和界面语言。设置和帮助快捷键也可以在这里更改。

**自定义频谱**　打开「歌曲歌词」，切换频谱样式。颜色可选渐变、跟随歌词、预设色或自定义 RGB。亮度和不透明度独立于文字。频谱为模拟律动，不采集音频。

## 反馈问题

请提供游戏版本、启动器、模组版本和复现步骤。反馈电台字幕时请附电台名、曲名和大致时间。日志位于 `%LOCALAPPDATA%\VWCoreProbe`，分享前请检查内容，只附相关片段。

## 源码与致谢

[3.2.5 独立版源码与构建说明](native325/) · [SHA-256 校验](https://github.com/Snow0220/ViceWave/releases/download/v3.2.5/SHA256SUMS.txt) · [GPL-3.0](LICENSE) · [上游声明](mod/overlay/GameSub-NOTICE.md)

当前代码在 `native325/`，根目录的 `mod/` 和 `installer/` 保留早期实现。轻量源码包不含大型资源，重建管理器时请配合同版 Windows 完整包使用。长混音时间标记的解析参考了 [RadioSimulator](https://github.com/CherryXIV/GTA-VI-RadioSimulator)。

感谢 [VISE](https://github.com/letilav0/VISE)、[GameSub 与 LocalizationPlus](https://github.com/liusihang/Veyra-LocalizationPlus)、[GTAVI 简繁字幕项目](https://github.com/liusihang/GTAVI-LocalizationPlus-Translations)、[GTA VI Rich Presence](https://github.com/michaelpopi1/GTA-VI-Rich-Presence) 和所有参与测试的玩家。

这是独立社区模组，在线更新清单已签名，安装器本身未做 Windows 代码签名。第三方字幕、歌词、字体等内容的权利归各自权利人所有。
