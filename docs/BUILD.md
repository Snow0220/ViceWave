# 构建 ViceWave V2.0

原生插件采用 Zig C/C++ 工具链，目标为 Windows x64。在 mod 目录运行以下 Bash 命令。

```bash
zig cc -target x86_64-windows-gnu -std=c++17 -fno-exceptions -fno-rtti -mcpu=baseline -O2 -c src/police_dw.cpp -o dw.obj
zig cc -target x86_64-windows-gnu -mcpu=baseline -O2 -s -shared -std=c17 -DVSN_VERSION='"2.0.0"' -Ithird_party/vise -Isrc src/*.c dw.obj -lcabinet -lgdi32 -luser32 -o ViceWave.asi
```

## Windows 安装器

安装器使用 NSIS 3.11，界面使用 Python 3.12 与 PySide6。使用 7-Zip 打开已发布的安装器 EXE，将 $PLUGINSDIR 下的 payload 和 dependencies 目录复制到 installer 目录。第三方数据文件不存放在 Git 仓库。仅在具有相应授权时分发。

1. 将原生插件放入 installer/payload/ViceWave.asi，更新 payload/ViceWave/program.json 中的 SHA-256。
2. 将 mod/overlay 中的界面、脚本和许可文件复制至 payload/ViceWave/Overlay68，保留 runtime 和 fonts。
3. 在 installer 下执行 makensis -INPUTCHARSET UTF8 setup.nsi。

test_ui.py 在 Linux Qt 离屏环境使用临时目录验证界面流程。test.py 还需要将旧版安装包的解压内容放入 installer/base，模拟版本仅验证安装器分支。Windows 实机仍需验证启动、回退和其他模组共存。
