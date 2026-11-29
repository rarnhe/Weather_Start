# Weather_Start — Windows 11 原生 XAML 天气文字实验

本项目仅保留原生 XAML 架构，不包含传统 Win32 跑马灯。核心源码为根目录 `main.cpp` 和 `main.h`：启动器与 DLL 由 CMake 独立构建目标选择各自入口。`tools/` 保存清理和只读诊断工具，`tests/` 保存测试源码，`delivery/` 保存可供本地视觉验证的构建产物与 SHA256 校验清单。

P0 and P1 validation: [P0](https://github.com/rarnhe/Weather_Start/actions/runs/46262924141), [P1](https://github.com/rarnhe/Weather_Start/actions/runs/46263821511). Current validation: [test_report.md](test_report.md).

Open repository root in Visual Studio, choose x64-release and Build All.
CLI (x64 Native Tools): cmake --preset x64-release; cmake --build --preset x64-release; ctest --preset x64-release.
The default build copies Weather_Start.exe (XAML launcher), WeatherXaml.dll, WeatherXamlUnload.exe into delivery with SHA256 manifests. Close programs and restart Explorer before rebuilding if Windows locks the DLL.
Keep Weather_Start.exe and WeatherXaml.dll together. Run Weather_Start.exe in a Windows 11 session with Widgets enabled. This experiment displays the native greeting 你好。 beside the weather card.

## Weather layout

The UI thread samples the named root panel, content grid and measured Adaptive Cards at 250 ms intervals. Four matching samples allow one TextBlock to be appended beside the content grid. The greeting uses a 12-DIP font and a gap of 2–6 DIPs according to the available space. Only the greeting receives a render transform. It stays transparent while measuring or when the button has insufficient room to its right. Existing weather children, columns and hit testing retain their original values.

Template replacement and button reloads restart the same stability check. A live layout update moves the existing greeting as space changes. WeatherXaml.log records state changes and placement. XamlTree.txt contains a bounded weather snapshot at a stable insertion attempt. File output runs in batches.

## Remove the greeting

From the repository root, run `.\delivery\WeatherXamlUnload.exe` without arguments or double-click `delivery/WeatherXamlUnload.exe`. The launcher accepts no operational arguments; cleanup is exclusively handled by the separate tool. The command asks the active Weather_Start receiver in the current taskbar session to stop observing, cancel UI work and remove its own TextBlock. It returns success after the active dispatchers acknowledge cleanup. An absent receiver is reported separately. A timeout or incomplete cleanup returns a failure code and can be retried. Launch Weather_Start.exe again to enable the greeting.

The loaded experiment DLL remains pinned until Explorer exits. To replace a locked DLL or clear a version predating the cleanup command, `.\delivery\WeatherXamlUnload.exe --restart-explorer` offers the original confirmed Explorer restart.

## Visual checks on Windows 11

1. Open Widgets from the weather button, hover over it, and watch it update with the greeting displayed.
2. Resize the available taskbar area. The greeting should only appear when the full text fits to the right of the weather.
3. Disable and re-enable Widgets. After the card settles, check for a single greeting.
4. Run `WeatherXamlUnload.exe` without arguments twice. Check the weather remains usable, then launch again and verify a single greeting returns.

CI exercises the native XAML objects in its own process and checks the release file hashes. The live shell appearance, custom panel arrangement and weather flyout need an interactive Windows 11 session.

## Read-only security diagnostics
The earlier visual baseline was f34f302b4a3f30731fd9db7b4d738ff135bc8f87. Keep Defender real-time protection enabled. From PowerShell run `./tools/WeatherSecurityReport.ps1 -Hours 2` after an attempted normal launch. If access to Defender queries is denied, run the report in an administrator PowerShell; the script never elevates itself. It writes delivery/WeatherSecurity.log (overwritten each run), including Defender status, binary hashes/signatures, product-related detections/events, and recent XAML milestones. Review paths and event messages before sharing. No protection changes, exclusions, remediation, execution of binaries, or network uploads. CI self-test uses synthetic data and does not query Defender. An empty result is not proof of no detection. Submit suspected false positives to Microsoft for review.


## Naming and cleanup semantics

Only the cleanup tool removes the greeting and stops observations; it does not unload the pinned DLL. An Explorer restart is required to unload it. Before switching from a prior JinJu-named experimental build, remove its greeting with that build and restart Explorer. Keep real-time protection enabled.
