# Weather_Start — Windows 11 原生 XAML 天气文字实验

本项目支持两种编译方式：**模块化源码 `src/`** 与**整合后的根目录 `main.cpp` / `main.h`**。后者是独立 C++ 源码，绝不通过 include 或链接调用 `src/`；所有业务修改优先写入 `src/`，再使用 `build_main.bat` 更新两个根文件。

## 目录结构

```text
Weather_Start/
├─ src/
│  ├─ shared/        common.h、all.h（共享常量与依赖汇总）
│  ├─ diagnostics/   diagnostics.h、async_log.h、xaml_logging.inc
│  ├─ ui/            layout_policy.h、weather_state.h、greeting.h、weather_watch.inc
│  ├─ launcher/      launcher.cpp
│  ├─ xaml/          weather_xaml.cpp、observer.inc、tap.inc
│  └─ unload/        cleanup_request.h、cleanup_runtime.h、unload_xaml.cpp
├─ scripts/          build_main.ps1、build_mingw.bat、WeatherSecurityReport.ps1
├─ tests/
├─ out/build/build_mingw/   输出二进制与 SHA256 校验
├─ build_main.bat
├─ main.cpp          由 src 合成的自包含实现
├─ main.h            由 src 合成的自包含头文件
└─ CMakeLists.txt
```

`src/xaml/weather_xaml.cpp` 是 XAML DLL 的入口翻译单元，按顺序引入各个 `.inc` 逻辑片段。这些片段故意不作为独立 C++ 翻译单元：保留了原本匿名命名空间、事件回调、COM 工厂与 thread_local 状态的关系，同时按职责放进不同目录。启动器与卸载工具则分别是独立的 `.cpp`。

## A：整合后的根目录双文件构建（默认）

在 Windows MSVC x64 开发命令行中执行：

```bat
build_main.bat
build_main.bat --check
cmake -S . -B out/build/x64-release -A x64 -DBUILD_TESTING=ON
cmake --build out/build/x64-release --config Release
ctest --test-dir out/build/x64-release -C Release --output-on-failure
```

根目录 `CMakeLists.txt` 默认直接使用 **`main.cpp` / `main.h` 编译 Weather_Start.exe 和 WeatherXaml.dll**，独立编译 `src/unload/unload_xaml.cpp` 得到卸载工具。根目录的整合文件可以脱离 `src/` 单独构建启动器及 DLL；请保留对应的 Windows SDK、MSVC 链接设置。

`build_main.bat` 调用系统自带 PowerShell 将 `src/` 中相关 `.h`/`.cpp`/`.inc` 按固定依赖次序展开，输出 UTF-8 无 BOM 的 `main.cpp` / `main.h`，不会添加对 `src` 的调用或新依赖。`--check` 验证两份文件是否最新，不改写文件。只修改 `main.cpp` 或 `main.h` 会在下次生成时被覆盖。

## B：直接构建模块化 src

```bat
cmake -S . -B out/build/x64-modular -A x64 -DBUILD_TESTING=ON -DWEATHER_BUILD_MODULAR=ON -DWEATHER_PUBLISH_BINARIES=OFF
cmake --build out/build/x64-modular --config Release
ctest --test-dir out/build/x64-modular -C Release --output-on-failure
```

可执行 `scripts\build_mingw.bat` 一键完成生成、默认编译与 CTest。

**关于 MinGW：** `build_mingw` 是指定的目录和脚本名称；当前 CMake 明确要求 Windows + **MSVC x64**，并未实现 MinGW GCC 兼容性。切勿根据名称误判编译器。

默认构建完成后，三个可供视觉验证的文件位于 `out/build/build_mingw/`：

- `Weather_Start.exe`：连接 XAML 诊断端点；
- `WeatherXaml.dll`：观察原生天气卡片并在旁边绘制“你好。”；
- `WeatherXamlUnload.exe`：卸载文字和观察者，或显式请求重启 Explorer。

每个文件还附带同名 `.sha256`。旧的 `delivery/` 已移除。

## UI 与卸载约束

现有逻辑保持不变：每 250ms 测量天气卡片状态，四次布局采样一致后安装不会截获鼠标事件的文字。空间不足时文字透明，模板替换后重新安装；原生天气 Grid 的 children、列定义不修改。日志仍有边界与批量写入机制。

双击 `WeatherXamlUnload.exe` 或无参数运行，会移除自己的文字并结束观察；DLL 仍固定在 Explorer 进程中，只有退出 Explorer 才能真正解除加载。传入 `--restart-explorer` 才会弹窗确认并通过 Restart Manager 尝试安全重启，不会强制结束进程。

只读安全报告：

```powershell
./scripts/WeatherSecurityReport.ps1 -Hours 2
```

报告默认写入 `out/build/build_mingw/WeatherSecurity.log`，不改变 Defender 设置。

## 双轨验证与已知边界

GitHub Actions 检查 `build_main.bat --check`、根目录双文件编译和 CTest、模块化编译和 CTest、安全诊断自测、SHA256；即使 CI 失败也生成 `test_report.md`。通过后上传 CI artifacts，并将验证后的二进制和报告提交到 PR 分支。生成报告/产物的提交不触发 CI 循环。

**CI 并不能替代真实 Windows 11 Explorer 天气按钮的视觉验证。** 请在本地测试显示/隐藏天气控件、更新天气、重复卸载与重新启动、任务栏尺寸改变和再次加载 DLL。
