# 致谢与来源 / Notice

本项目基于以下开源项目，`upstream/` 目录中的代码原样来自上游，版权归原作者所有：

- **GameSub / LocalizationPlus** 识别后端、原生检索库与 HUD：
  [liusihang/Veyra-LocalizationPlus](https://github.com/liusihang/Veyra-LocalizationPlus)（GPL-3.0）。
  具体提交见 `upstream/UPSTREAM.json`。
- 上游项目是 [Likely7/Veyra-NRVideo](https://github.com/Likely7/Veyra-NRVideo)（GPL-3.0）的分支。
- 字幕数据库由 LocalizationPlus 作者制作并在其 GitHub Release 中发布。为防止原链接失效，本仓库的 Releases
  里保存了各版本未经修改的副本（附 SHA-256，由 `.github/workflows/mirror-database.yml` 自动同步），源代码树中不包含这些数据。
  The subtitle database is made by the LocalizationPlus author; unmodified copies are attached to this
  repository's releases so the download keeps working. If you are a rights holder and want a copy removed,
  please open an issue.
- HUD 字体：思源黑体（Source Han Sans）与 Roboto Condensed，SIL Open Font License，见 `upstream/hud/fonts/`。
- 简繁转换：[OpenCC](https://github.com/BYVoid/OpenCC) 的词典，经 opencc-python-reimplemented（Apache-2.0）。
- 运行时会在本机把上游 HUD 的 QML 复制一份并打上翻译补丁（`src/gamesub_overlay/hud_patch.py`），`upstream/` 本身不改。

本项目整体以 GPL-3.0 发布，见 [LICENSE](LICENSE)。

本项目与 Rockstar Games、Take-Two Interactive 以及 Veyra 官方均无关联。
