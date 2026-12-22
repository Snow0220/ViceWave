<p align="center"><img src="docs/banner.png" alt="ViceWave · 罪城声浪" width="100%"></p>

<div align="center">

**听清街头对白，跟上电台歌词，看懂警方掌握的线索。**

[![3.0 Beta 2 R3](https://img.shields.io/badge/3.0_Beta_2_R3-公开测试-ffabd1?style=flat-square&labelColor=20283c)](https://github.com/Snow0220/ViceWave/releases/tag/v3.0.0-beta.2.3) [![Windows x64](https://img.shields.io/badge/Windows-x64-9fceff?style=flat-square&labelColor=20283c)](https://github.com/Snow0220/ViceWave/releases/tag/v3.0.0-beta.2.3) [![VISE](https://img.shields.io/badge/VISE-0.9.0-85efdb?style=flat-square&labelColor=20283c)](https://github.com/letilav0/VISE/releases/tag/v0.9.0)

**[下载 3.0 Beta 2 R3 · Windows 完整包](https://github.com/Snow0220/ViceWave/releases/download/v3.0.0-beta.2.3/ViceWave-3.0-Beta2-R3-Windows-x64.zip)**　·　[源码包](https://github.com/Snow0220/ViceWave/releases/download/v3.0.0-beta.2.3/ViceWave-3.0-Beta2-R3-Source.zip)　·　[2.1 正式版](https://github.com/Snow0220/ViceWave/releases/tag/v2.1)　·　[更新说明](https://github.com/Snow0220/ViceWave/releases/tag/v3.0.0-beta.2.3)　·　[反馈问题](https://github.com/Snow0220/ViceWave/issues)

**本版更新**　支持管理器原地升级和 VODKA Nexus 外层目录识别。已安装 R2 的玩家无需重装字幕。

</div>

<p align="center"><img src="https://github.com/user-attachments/assets/4758e418-9a40-4338-904f-9e6ee57663d5" width="48%" alt="警情卡按嫌犯分别显示外貌、上衣和下装">&nbsp;<img src="https://github.com/user-attachments/assets/c8438152-c790-4db1-84ef-f565416bfd7b" width="48%" alt="右侧双语歌词与对称频谱"></p>

<p align="center"><sub>双人警情卡　·　右侧双语歌词与对称频谱　｜　均为 3.0 界面示例</sub></p>

## 3.0 有哪些变化？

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

## 第一次安装

适用于 **Windows x64 · 游戏 1.0.2.1 · .NET Framework 4.8**。3.0 完整包已包含字幕运行库，无需另外安装 Python 或 Qt。

1. **下载并完整解压** [Windows 玩家包](https://github.com/Snow0220/ViceWave/releases/download/v3.0.0-beta.2.3/ViceWave-3.0-Beta2-R3-Windows-x64.zip)，先退出游戏和启动器。请将压缩包解压到独立文件夹。
2. **检查 VISE。** 已装且可用就跳过。没有安装时，参照包内《VISE安装教程》自行安装随附的 [VISE 0.9.0 官方包](https://github.com/letilav0/VISE/releases/tag/v0.9.0)。罪城声浪只检测前置，不会替换 VISE 或其他模组。
3. **运行 `罪城声浪.exe`**，选择平时使用的启动器 EXE 或其所在文件夹。支持 bin 子目录。VODKA Nexus 用户可以直接选外层目录或 VODKA Nexus.exe。请勿选择游戏本体目录。
4. 核对目标和变更清单，确认安装。用原启动器进游戏，按 **F1** 打开 HUD 设置。

> [!IMPORTANT]
> **Beta 1 用户首次升级请手动下载上方完整包。** 原版 Beta 1 缺少发布公钥，无法在线升级。
>
> R1、R2 可直接在线升级。下载后点击「打开新版」，在 R3 的「在线更新」中选「更新已有的 R1 / R2 管理器」，选中原来的罪城声浪 EXE，核对后点「确认更新并重启」。从 R3 起可直接选择「原地更新并重启」。 R1 用户还需核对目录并确认字幕更新。
>
> **从旧版升级前，先备份个人配置和自定义字幕库。** 普通修复保留配置。若安装器显示「干净升级」，继续后会重置字幕设置。请先看清变更范围。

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

## 参与 Beta 测试

部分电台可能缺曲目信息、歌词或主持人字幕。双人警情、HDR 可读性、帧生成和长时间运行也欢迎反馈。遇到问题时，记下**本地时间、操作步骤、预期和实际表现**，通过 [GitHub Issues](https://github.com/Snow0220/ViceWave/issues) 提交。包内提供《反馈模板》和《给AI的提示词》。

<details>
<summary>没有字幕、歌词停住或警情不同步，该提供什么？</summary>

- **无法安装或完全没有字幕**　先检查启动器与 VISE 版本。打开「更多选项 → 运行诊断」，读取启动器目录内 `vise.log` 的摘要，再导出 TXT 报告。
- **歌词卡顿、F1 异常、退出残留**　提供出问题前后约 30 秒的 `%LOCALAPPDATA%\ViceWave.log` 片段。说明分辨率、显卡、HDR 和帧生成状态。
- **警情或电台内容缺失**　附相关时间、画面和 `vise.log` 的对应片段。无需额外安装诊断插件。

报告只包含检查结果和已选日志摘要，不会自动上传。提交前请遮盖账号、个人路径和其他隐私信息。

</details>

<details>
<summary>如何卸载或回退？</summary>

退出游戏后，在安装器的「更多选项」中使用卸载字幕或恢复备份。备份目录为 `%LOCALAPPDATA%\ViceWave\Backups`。不要直接删除整个 `plugins` 文件夹。VISE 由其自身工具独立管理。

</details>

## 源码与致谢

**[3.0 Beta 2 R3 对应源码与构建说明](https://github.com/Snow0220/ViceWave/releases/download/v3.0.0-beta.2.3/ViceWave-3.0-Beta2-R3-Source.zip)** · [SHA-256 校验](https://github.com/Snow0220/ViceWave/releases/download/v3.0.0-beta.2.3/SHA256SUMS.txt) · [GPL-3.0](LICENSE) · [上游声明](mod/overlay/GameSub-NOTICE.md)

轻量源码包包含代码和构建说明。重建安装器还需要本版 Windows 完整包，运行源码包内的 `tools/restore_content.py` 即可离线恢复安装资源。仓库主分支仍保留早期实现，GitHub 自动生成的 Source code 是该分支的标签快照。

感谢 [VISE](https://github.com/letilav0/VISE)、[GameSub 与 LocalizationPlus](https://github.com/liusihang/Veyra-LocalizationPlus)、[GTAVI 简繁字幕项目](https://github.com/liusihang/GTAVI-LocalizationPlus-Translations)、[GTA VI Rich Presence](https://github.com/michaelpopi1/GTA-VI-Rich-Presence) 和所有参与测试的玩家。

这是独立社区模组，在线更新清单已签名，安装器本身未做 Windows 代码签名。第三方字幕、歌词、字体等内容的权利归各自权利人所有。
