<p align="center"><img src="docs/banner.png" alt="ViceWave · 罪城声浪" width="100%"></p>

<div align="center">

**听清街头的对话，跟上电台的每一句歌词。**

![Windows x64](https://img.shields.io/badge/Windows-x64-24283b?style=flat-square&labelColor=39334e)
![VISE](https://img.shields.io/badge/VISE-0.7.1-87e6d7?style=flat-square&labelColor=24283b)
![Game](https://img.shields.io/badge/游戏版本-1.0.2.1-ffb4d3?style=flat-square&labelColor=24283b)

[**下载 V2.0 正式版**](https://github.com/yang17666416696-hub/ViceWave/releases/download/v2.0/ViceWave-v2.0-Smart-Windows.zip)　·　[更新说明](https://github.com/yang17666416696-hub/ViceWave/releases/tag/v2.0)　·　[反馈问题](https://github.com/yang17666416696-hub/ViceWave/issues)

</div>

## 从街头到电台

| 频道 | 游戏内效果 |
| --- | --- |
| 路人对白 | 中英双语、说话人标识，可选自动避让 |
| 警方调度 | 警情卡与警方对白可分别移动、调整字号和文字颜色。卡片背景透明度可单独调节 |
| 电台节目 | 独立调整位置、颜色和可见度 |
| 歌曲歌词 | 可调色的滚动歌词、曲名和动态音柱，支持左右贴边与底部布局 |

字幕通过独立 Qt 叠加层显示。游戏会自动启动 ViceWave，无需单独安装 Python 或 Qt。

## 从 V1.0 升级

退出游戏和启动器，选择原安装目录，直接覆盖安装。保留原有设置，升级时请勿勾选「恢复安装前的字幕版本」。

按 **F1** 后直接点警情卡，可调整文字颜色和背景不透明度。点「调度中心」所在的对白区可单独调整对白正文颜色。调度中心、警员和空中支援的身份标签仍按角色自动换色。

## 第一次安装

1. 退出游戏和启动器。下载并解压 **ViceWave-v2.0-Smart-Windows.zip**，运行 **ViceWave-v2.0-Smart-Setup.exe**。
2. 选择启动器或所在文件夹，安装器会向下查找最多 5 层，无需 bin。若找到多个版本或只在相邻目录找到游戏，请核对完整路径。跨盘安装可点「选择游戏本体」，直接选 `game_scarlett_master.exe`。
3. 核对游戏路径和 VISE 提示，点击「开始安装」。完成后用原启动器进入游戏，按 **F1** 调整布局。

> 找不到启动器？右键桌面快捷方式，选择「打开文件所在的位置」。下载时请选择 Windows 安装包，GitHub 自动生成的 Source code 只包含源码。

<p align="center"><img src="docs/setup.png" width="720" alt="ViceWave 中文安装器"></p>

## 调成你喜欢的位置

<p align="center"><img src="docs/panel.png" width="720" alt="HUD 布局和快捷键设置"></p>

| 默认按键 | 功能 |
| --- | --- |
| **F1** | 打开 HUD 设置 |
| **F2** | 在编辑器中显示或收起键位提示 |
| **1 – 4** | 切换频道，再按 2 切换警情卡与警方对白 |
| **方向键** / **Shift + 方向键** | 微调 / 大步移动 |
| **Ctrl + Z** / **Ctrl + Y** | 撤销 / 重做 |
| **Enter** / **Esc** | 保存退出 / 取消 |
| **Ctrl + Alt + H** | 隐藏或恢复字幕 |

点击面板底部的键位按钮即可改键。启动提醒会跟随保存的键位。

<details>
<summary><b>已有 VISE 或其他模组，怎么升级？</b></summary>

全新安装可同时安装 VISE 0.7.1。识别到兼容的旧版时可选择升级。相同或更高版本会保留。无法识别加载器时，仅装字幕不会修复 VISE。更新共享依赖可能影响第三方模组，安装前请备份游戏目录。

安装器会在游戏目录创建 ViceWave-Backup- 开头的备份文件夹。重跑安装器并勾选恢复选项可还原安装前的字幕状态。此操作保留当前 VISE。

</details>

<details>
<summary><b>快捷键冲突、录屏缺字幕或自动避让误判？</b></summary>

- 退出游戏，在 plugins/ViceWave/settings.ini 的 [Hotkeys] 下分两行填写 Editor=F8 和 Guide=F9，再启动游戏。
- 录制时选择显示器捕获。独占全屏下看不到叠加层时，可试无边框窗口。
- 自动避让在本机检测游戏底部小区域。退出游戏后，将 plugins/ViceWave/Overlay68/AutoDetect.on 改名为 AutoDetect.off 可停用。
- 反馈时请提供游戏版本、VISE 版本、分辨率和复现步骤。日志位于 %LOCALAPPDATA% 下的 ViceWave.log 和 ViceWave-Setup.log，分享前请隐藏个人路径。

</details>

## 开发与致谢

[构建说明](docs/BUILD.md) · [GPL-3.0](LICENSE) · [VISE](https://github.com/letilav0/VISE) · [GameSub 与 LocalizationPlus](https://github.com/liusihang/Veyra-LocalizationPlus) · [上游声明](mod/overlay/GameSub-NOTICE.md)

本项目是独立社区模组。代码许可不涵盖第三方字幕、歌词、字体等内容。安装包未签名，兼容性仍需在不同 Windows 和游戏环境下验证。
