# ViceWave 3.2.5 独立版源码

Windows x64，游戏 1.0.2.1。核心使用 Zig 的 C 编译器，管理器使用 .NET Framework 4.8。以下命令在本目录执行。

~~~powershell
zig cc -target x86_64-windows-gnu -mcpu=baseline -Wall -Wextra -Werror -std=c17 -O2 -Iengine core/layout.c engine/catalog.c engine/playback.c engine/police.c -luser32 -lcabinet -shared -s core/native.c -o ViceWave.dll
~~~

重建管理器需要从同版 Windows 完整包中解压原始 ViceWave.Manager.exe。Restore.ps1 会先校验官方文件哈希，再离线复制内嵌资源。完整包内含第三方运行库、字体和字幕数据。仓库不重复分发这些大型资源。

~~~powershell
./Restore.ps1 -ManagerExe 'C:\ViceWave325\ViceWave.Manager.exe'
./Build.ps1
~~~

以上会使用原始资源。要替换自行编译的核心或修改后的 overlay，先运行 Restore.ps1，再使用 Python 3 执行 python repack.py，最后重新执行 Build.ps1。自编译版本不具备官方更新签名。请在隔离的测试目录验证。

核心与管理器按 GPL-3.0 发布，详见 engine/LICENSE。字幕、字体和运行库各自适用随包许可。电台元数据见 engine/RADIO-NOTICE.md。长节目 TRACKID 标记解析参考 [RadioSimulator](https://github.com/CherryXIV/GTA-VI-RadioSimulator) 的格式说明。core/markers.inc 只保存数字标记、曲库键与毫秒位置，不含音乐。
