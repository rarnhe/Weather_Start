# Weather_Start — Windows 11 原生 XAML 天气文字

唯一业务源码为 **src/**。根目录 main.cpp 和 main.h 是可选生成产物，不再提交 Git。

## 目录

    src/
      diagnostics/   日志、异步队列、XAML 控件树诊断
      interface/     WM_COPYDATA 文本协议与 C++ 发送接口
      launcher/      启动与命令行发送
      ui/            XAML 接入、观察、布局、文字
      unload/        清理协议、生命周期与卸载入口
    scripts/
      build_mingw.bat
      create_main.bat
      create_main.ps1
      WeatherSecurityReport.ps1
    out/build/x64-mingw/    本地 GCC 编译输出（忽略）
    out/deps/cppwinrt/     可选本地编译期头文件（忽略）

## 1. 默认：直接编译 src

    scripts\build_mingw.bat

默认 GCC 路径为 C:\Users\User\Projects\smallTools\x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1\mingw64\bin，可用第一个参数覆盖。只编译 src，输出到 out/build/x64-mingw，不调用 create_main，不生成根目录文件。使用 MinGW Makefiles、g++.exe、windres.exe 和 CTest。

### 缺少 C++/WinRT 头文件

GCC 版本相同不代表头文件相同。独立 MinGW-Builds 工具链可能没有 winrt/base.h。CI 使用 MSYS2 UCRT64 的 mingw-w64-ucrt-x86_64-cppwinrt，并提供 cppwinrt-headers artifact（编译期头文件）。在 PR 的成功 Actions 运行中下载该 artifact，解压到 out/deps/cppwinrt，确认文件 out/deps/cppwinrt/include/winrt/base.h 存在，再运行 build_mingw.bat。也可设置：

    set WEATHER_CPPWINRT_INCLUDE=D:\cppwinrt\include

不必安装 MSYS2 或修改原 GCC 目录；如果独立 MinGW 缺少其他 Windows SDK 接口或导入库，仍需补齐兼容版本。CI 使用 MSYS2 GCC，不代表已测试所有 MinGW-Builds 发行包。无自动联网下载、无 MSVC 回退。

## 2. 可选：生成根目录双文件

    scripts\create_main.bat
    scripts\create_main.bat --check

生成 UTF-8 main.cpp/main.h，展开 src 的本地依赖；三个入口通过 WEATHER_BUILD_LAUNCHER、WEATHER_BUILD_DLL、WEATHER_BUILD_UNLOAD 宏选择。文件不引用 src，不提交 Git。需要整合模式时显式设置 WEATHER_BUILD_MODULAR=OFF，例如在 MSVC 开发命令行：

    cmake -S . -B out/build/x64-release -A x64 -DWEATHER_BUILD_MODULAR=OFF -DBUILD_TESTING=ON
    cmake --build out/build/x64-release --config Release
    ctest --test-dir out/build/x64-release -C Release --output-on-failure

默认 CMake 使用 src。整合模式在生成文件缺失时明确报错，不隐式生成。若只需要编译三种产物，可设 BUILD_TESTING=OFF。

## 3. 外部程序发送文字

可以直接发送文字，不需要预先运行无参数命令。若接收端不存在，启动器执行原有 XAML 接入流程，最多等待 5 秒发现接收端，再发送；已有接收端时不重复接入。无参数命令也等待接收端就绪。

    Weather_Start.exe --text "CPU 25%"
    Weather_Start.exe --text ""

空字符串恢复默认“你好。”。返回 0 表示接收端接受，不代表实际可见；3 表示接入返回成功但 5 秒内没有接收端；4 表示非法文字、拒绝或超时；5 表示接入失败（输出原启动错误码）。无需重复加载 DLL。若旧 DLL 仍固定在 Explorer 中，需手动运行 WeatherXamlUnload.exe --restart-explorer 并确认，再使用新版命令；不会自动重启 Explorer。日志记录接收端就绪、Explorer PID 和启动结果。C++ 程序也可包含 src/interface/text.h，调用 weather_ipc::sendToTaskbar(L"CPU 25%")。

协议：当前会话 Shell_TrayWnd 所属进程中的消息窗口 WeatherStart.Weather.Cleanup.v1，WM_COPYDATA，dwData=0x57535431，UTF-16LE 含 NUL 结尾，最多 512 个 UTF-16 code units（不含结尾）。拒绝控制字符、内嵌 NUL、无效代理对和非法长度。发送超时 2 秒。仅本机窗口消息，遵守 Windows UIPI，不放宽消息过滤；同一完整性级别的本地程序可更新文字，不是身份认证协议。最后一条有效消息覆盖前一条，卸载或 Explorer 重启后恢复默认。接收端只更新线程安全的文字状态，UI 线程通过 50ms 定时器更新显示区域与渲染器，天气初始稳定性仍每 250ms 采样。空间不足时仍隐藏，不覆盖原天气卡片。

## 4. 产物、卸载与诊断

本地编译在 out/build/x64-mingw 生成 Weather_Start.exe、WeatherXaml.dll、WeatherXamlUnload.exe。CI 通过后将模块化 GCC 产物及 SHA256 上传到 Actions artifact native-xaml-release，不再提交二进制或创建额外交付目录。

无参数运行 WeatherXamlUnload.exe 移除文字及观察者，关闭消息接收端；DLL 仍固定在 Explorer 中。显式 --restart-explorer 才会确认并尝试通过 Restart Manager 重启，不强制结束进程。只读诊断：

    powershell -File scripts\WeatherSecurityReport.ps1 -Hours 2

日志记录在原路径，诊断不改变 Defender 设置。

## 5. 双轨验证

GitHub Actions 分别测试 GCC 和 MSVC 的模块化及整合模式；模块化编译前后断言根目录生成文件不存在，整合模式检查重复生成确定性。测试覆盖文字协议、非法输入、卸载、XAML 布局和 COM 工厂。失败也生成 test_report.md；全部成功才上传 CI 二进制 artifact。真实 Explorer 视觉测试仍需本地完成。


## 6. 实时显示区域与两种模式

UI 分为 watcher（边界测量、原生父容器宽度管理）、normal（两行文字）、mosaic（点阵）。收到新文字时重新发现 StartButton，随后每 50ms 采样。在同一 XAML 树中取天气 ContentGrid 右边缘到开始按钮左边缘的距离，将原生 ExperienceToggleButtonRootPanel 的 Width 设置为天气卡片宽度 + 间距（含原有左侧偏移），等待实际布局完成。两种显示均为 ContentGrid 的同级 Canvas，不再挂载到共同 Grid；不修改天气卡片自身或任务栏列定义。若未找到开始按钮，不扩大容器，仅使用原有实测空间；空间不足或祖先裁剪则隐藏。卸载、模板重建、无间距时恢复原 Width（包括 Auto/未设置），不覆盖绑定或系统后续写入。Canvas 不截获鼠标。不同 Windows 版本可能使用不同私有名称，需要真实 Explorer 验证。

    Weather_Start.exe --normal "Title" "Message"
    Weather_Start.exe --mosaic "你好 Windows"
    Weather_Start.exe --text "你好。"

普通模式从天气卡片可见 TextBlock 分别采样上、下行的字体、字号、字重、颜色，缺失时按主题使用主/次文字回退。每行独立测量，超宽才以 24 DIP/s 循环滚动，短文字静止。旧 --text 映射到 Title，Message 为空。

点阵模式使用 GDI 一次性栅格化每个 Unicode 字符，列优先 uint16_t 的低 10 位表示 10 行。2×2 物理像素白点，行距 2px（40px 点阵区域，48px 时上下各 4px）；横向 2px 空列形成点间距，字符间额外增加一列（2px）。每 100ms 前进一列，循环索引而非移动数组，能完整容纳则不滚动。XAML WriteableBitmap 只在内容、尺寸或滚动帧变化时更新；不创建数千个 XAML Rectangle。高 DPI 下按 RasterizationScale 换算，固定物理像素尺寸。低于 48 物理像素时压缩行距至 1px 或 0px，保留 2×2 白点和 10 行；不足 20px 隐藏。GDI 字体链接支持常见中英文，复杂文字塑形、彩色 emoji 不保证。

新协议 WST2（dwData=0x57535432）：UTF-16 模式码 1=normal、2=mosaic，随后 Title、NUL、Message、NUL；每字段最多 512 UTF-16 单元，mosaic 的 Message 必须为空。C++ 调用 weather_ipc::sendDisplay({weather_ipc::Mode::normal,L"Title",L"Message"})。旧 WST1 不变，空字符串恢复默认。接收成功不等于视觉显示成功。
