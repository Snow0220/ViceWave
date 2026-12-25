## 罪城声浪 3.2.5 正式版 · Windows x64

**[下载独立安装包](https://github.com/Snow0220/ViceWave/releases/download/v3.2.5/ViceWave-3.2.5-Windows-x64.zip)** · [反馈问题](https://github.com/Snow0220/ViceWave/issues) · [作者 @Snow0220](https://github.com/Snow0220)

### 本次更新
- 通缉期间可以只看警方对白。在 F1 中隐藏警情卡，保持「警方对白」开启，调度、警员和空中支援字幕仍能显示。
- 警情卡和警方对白各自使用设置的不透明度，警方对白背景透明度也会在退出设置后生效。
- 关闭歌词频道后，F1 预览不再残留独立频谱。歌词文字完全透明且频谱关闭时，停止该频道的无效刷新。
- 修正启动提示结束时的计时状态。

### 安装与升级
适用于游戏 1.0.2.1，启动器需支持原生 DLL 模组，无需 VISE 或 ViceHook。退出游戏和启动器，解压到独立文件夹，运行 `ViceWave.Manager.exe`。3.2.x 用户也可检查在线更新，再选择原目录检查与修复，保留个人设置。2.x 或 3.0 Beta 用户请下载完整包，先停用内置旧组件，再按提示清理旧版。其他模组仍需 VISE 时请保留它。

### 请帮忙反馈
本版已通过离线模拟、界面渲染和安装回归，尚未实机验证，实际追捕中的漏句、多人同时讲话、时序与性能仍待验证。遇到问题，请在 [Issues](https://github.com/Snow0220/ViceWave/issues) 附上启动器版本、场景、时间，以及当时能否看到警情卡。日志在 `%LOCALAPPDATA%\VWCoreProbe`，请检查并仅分享相关片段。

在线更新使用签名清单。`ViceWave.delta` 和单独的 EXE 供管理器使用。EXE 未做 Windows 代码签名，可用 SHA256SUMS.txt 核验文件。
