## 罪城声浪 3.2.4 正式版 · Windows x64

**[下载独立安装包](https://github.com/Snow0220/ViceWave/releases/download/v3.2.4/ViceWave-3.2.4-Windows-x64.zip)** · [反馈问题](https://github.com/Snow0220/ViceWave/issues) · [作者 @Snow0220](https://github.com/Snow0220)

### 本次更新
- 修复独立版出现警情卡却缺少警方对白的问题。调度中心、警员和空中支援的字幕可在音乐电台关闭时显示。
- 追捕结束、切换案件或关闭警用电台字幕时清除旧对白。保留 3.2.3 的音乐电台修复。
- 安装器标题栏新增 GitHub 项目入口。在「关于罪城声浪」中可以打开作者主页、项目仓库和反馈页面。

### 安装与升级
适用于游戏 1.0.2.1，启动器需支持原生 DLL 模组，无需 VISE 或 ViceHook。退出游戏和启动器，解压到独立文件夹，运行 `ViceWave.Manager.exe`。3.2.x 用户也可检查在线更新，再选择原目录检查与修复，保留个人设置。2.x 或 3.0 Beta 用户请下载完整包，先停用内置旧组件，再按提示清理旧版。其他模组仍需 VISE 时请保留它。

### 请帮忙反馈
警情对白已通过离线模拟和界面渲染测试，实际追捕中的漏句、多人同时讲话、时序与性能仍待验证。遇到问题，请在 [Issues](https://github.com/Snow0220/ViceWave/issues) 附上启动器版本、场景、时间，以及当时能否看到警情卡。日志在 `%LOCALAPPDATA%\VWCoreProbe`，请检查并仅分享相关片段。

在线更新使用签名清单。`ViceWave.delta` 和单独的 EXE 供管理器使用。EXE 未做 Windows 代码签名，可用 SHA256SUMS.txt 核验文件。
