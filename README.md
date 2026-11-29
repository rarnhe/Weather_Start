# Weather_Start

Windows 11 x64 原生 XAML 天气区域文字实验。仅保留 XAML 架构，在原天气内容旁显示固定文字“你好。”。这是技术验证，不是受支持的第三方任务栏扩展接口。

## 构建和验证

使用 Visual Studio x64-release，或在 x64 Native Tools 命令行运行：

```powershell
cmake -S . -B out/test -A x64 -DBUILD_TESTING=ON
cmake --build out/test --config Release
ctest --test-dir out/test -C Release --output-on-failure
```

构建完成自动将三个运行产物及 SHA256 清单复制至 `tests/`。GitHub Actions 每个 PR 运行编译、CTest、只读诊断自测及交付校验，并发布 `test_report.md`（失败也生成）。真实 Explorer 桌面视觉测试须人工执行。保持系统安全防护启用。

详细使用方法、兼容性限制及清理说明见 [XAML 实验](xaml_experiment/README.md)。
