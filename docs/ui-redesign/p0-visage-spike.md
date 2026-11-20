# P0：Visage 嵌入技术验证 — 构建与验收手册

状态（2026-11-20）：代码已写完，**尚未编译、尚未运行**。写代码时本机没有 C++ 工具链，Visual Studio 由负责人另行安装。
计划见 [visage-migration-plan.md](visage-migration-plan.md) §5 的 P0 一行。

## 1. 改了什么

默认构建不受影响：`MS_ENABLE_VISAGE` 默认 OFF，此时仍然是 C++17，现有源码、编辑器和 9 个 CTest 都和原来一样。

| 文件 | 作用 |
|---|---|
| `CMakeLists.txt` | 新增 `MS_ENABLE_VISAGE`、`MS_VISAGE_SOURCE_DIR`、`MS_VISAGE_GIT_TAG`（默认 `v1.0.0`）。开启后：整个工程改为 C++20；通过 FetchContent 引入 Visage；新建静态库 `MasterSparkVisageUi`；给插件加上 `MS_ENABLE_VISAGE=1`；新增 `MasterSparkVisageSnapshot` 工具和 CTest `visage_shell_snapshots` |
| `plugins/DualResonator/ui/visage_shell/VisageView.h` | 框架边界。不包含 JUCE 头，也不包含 Visage 头，只有状态快照、回调和 pimpl 接口 |
| `ui/visage_shell/Widgets.*` | 组件库的 P0 子集：旋钮、交叉推子、LED 开关、命令按钮、引擎 tab、可双击编辑的数值读数；两套皮肤的 token，与设计稿 1:1 对应 |
| `ui/visage_shell/ShellFrame.*` | 设计稿第 01 张的外壳：顶栏、预设栏、信号流、Master 模块、状态栏。页面区暂时放一个占位，用来显示实时弦频 |
| `ui/visage_shell/VisageView.cpp` | 管理 `ApplicationWindow`：插件子窗口、改尺寸、关闭；离屏截图走 `setWindowless` + `takeScreenshot` |
| `plugins/DualResonator/ui/VisageHostComponent.*` | JUCE 一侧：自建一个子 HWND，用 `juce::HWNDComponent` 定位和缩放，Visage 再填满它。负责参数 gesture、命令、原生 EDIT 文本输入，并以 15 Hz 刷新状态 |
| `DualResonatorEditor.*` | 全部改动都在 `#if MS_ENABLE_VISAGE` 内：持有 host 组件；Settings 菜单新增 “Renderer” 一节；读取环境变量 `MASTER_SPARK_RENDERER=visage`；预设载入后显示预设名 |
| `tools/visage_snapshot/main.cpp` | 离屏渲染 2 个皮肤 × 2 个页面 × 2 种缩放，共 8 张 PNG，并检查尺寸是否正确、画面是否非空 |

**关键设计决定**
- **JUCE 编辑器原封不动。** Visage 窗口盖在它上面，88 个 `ParameterControl` 仍是唯一的真值来源。合同测试照旧跑 JUCE 路径：测试既不设环境变量，也不打开菜单，所以永远不会创建 GPU 窗口。
- **数值输入复用 `ParameterControl::commitText`**：单位解析、拒绝规则、只发一对 gesture，都和现在的合同测试一致。输入框仍是原生 Win32 `EDIT`，置于 Visage 窗口之上。
- **命令通过 `MessageManager::callAsync` 延后执行。** 切换渲染器会销毁 Visage 窗口，不能在它自己的鼠标回调里做这件事。
- **圆弧用 `visage::Path` 折线描边**，不用 SDF arc，因为 SDF arc 的角度约定没有验证过。

## 2. 构建（装好 VS 2026 Build Tools 之后）

在 “x64 Native Tools” 终端里执行：

```powershell
cmake -S . -B build/visage-p0 -G "Visual Studio 18 2026" -A x64 -DBUILD_TESTING=ON -DMS_ENABLE_VISAGE=ON -DMS_VISAGE_SOURCE_DIR=E:/_visage_research/visage
```

```powershell
cmake --build build/visage-p0 --config Release --parallel --target MiawyResonator_Standalone MiawyResonator_VST3 MasterSparkVisageSnapshot ResonatorUiContractTest DualResonatorContractTest
```

```powershell
ctest --test-dir build/visage-p0 -C Release --output-on-failure
```

另外两种构建：
- 去掉 `MS_VISAGE_SOURCE_DIR`，改为从 GitHub 拉取 `v1.0.0`。
- 先跑一次原有的默认构建，确认零回归：`pwsh -File ./scripts/build_source.ps1 -Generator 'Visual Studio 18 2026'`。

注意：
- Visage 首次配置会拉取 freetype、glslang、SPIRV-Cross、Vulkan-Headers，并编译它自己的 `shader_compiler`，耗时较长。
- Visage 的 AGENTS.md 提到，全新的 VS 环境上 spirv_cross 首次配置可能失败；遇到时重新配置一次即可。

## 3. 验收清单（P0 的 go/no-go 判据）

| # | 检查 | 方法 |
|---|---|---|
| 1 | 默认构建零回归，9 个 CTest 全绿 | `build_source.ps1` |
| 2 | Visage 构建下原有的 9 个测试仍然全绿 | `ctest`，见上 |
| 3 | 离屏截图正常 | `visage_shell_snapshots` 通过；8 张 PNG 位于 `build/visage-p0/Testing/visage-shell/`，对照 `docs/ui-redesign/mockups/png/shell-*.png` |
| 4 | Standalone 中能显示 | 设置 `$env:MASTER_SPARK_RENDERER='visage'` 后启动 Standalone，或在 Settings → Renderer → Visage preview 中切换。外壳应铺满编辑器，没有白边、没有错位 |
| 5 | 参数双向同步 | 拖 Blend、Dry/Wet、Output：宿主自动化能收到；切回 JUCE 渲染器，值一致。在宿主里自动化 Blend，Visage 端每秒约 15 帧跟着动 |
| 6 | 文本输入 | 双击 Output 数值，弹出原生 EDIT：`-6` + Enter 生效；`13 dB` 被拒绝，状态栏显示 Invalid；Esc 取消 |
| 7 | 命令 | Load/Save 打开 JUCE 文件对话框；Clear 能切断尾音；Settings 弹出 JUCE 菜单；两个 tab 能切页，并与 JUCE 页面同步 |
| 8 | DPI 与缩放 | Windows 100%、125%、150% 缩放 × 插件 UI 缩放 75%、100%、150%：Visage 内容与编辑器边界对齐，字体清晰 |
| 9 | 生命周期 | 关闭、重开编辑器 20 次；同时打开两个实例；在实例之间来回切换渲染器。不能崩溃，不能残留窗口 |
| 10 | 宿主 | Reaper、Ableton Live、Bitwig、Cubase 中加载 VST3，重复 4–9。键盘快捷键（空格播放）不能被吞掉 |
| 11 | pluginval | strictness 10，开启 GUI 测试；先在环境变量设为 visage 的情况下跑 |

任意一项出现无法绕过的问题，就记为 no-go，并在本文件第 5 节写明。

## 4. 没有编译验证、最可能需要调整的地方

1. **`juce::HWNDComponent` 与编辑器 `setTransform`（UI 缩放）是否配合正确。** 如果不正确，改为在 `VisageHostComponent::resized()` 里用 `peer->getAreaCoveredBy(*this)` × 平台缩放系数自己 `SetWindowPos`。
2. **`setNativeWindowDimensionsFromHost` 的物理像素单位**：WM_SIZE 送来的已经是物理像素。
3. **`paint::text` 的基线换算**：用 Visage 的垂直居中文本框模拟 SVG 基线，可能整体偏 1–2 px，对照截图微调 `top = baseline - 1.05·size` 即可。
4. **Visage 的 `Brush::vertical/horizontal`** 是按每个形状自己的包围盒计算，还是按区域计算。若是按区域，旋钮帽的渐变会不对，改用纯色即可。
5. **Visage 在本线程挂的 `WH_GETMESSAGE` 钩子与 JUCE 键盘焦点的关系**：重点看第 6、10 项。
6. **MSVC C++20 下 JUCE 9 与本工程原有代码的警告或报错**：本工程此前一直按 C++17 编译。

## 5. 结果记录

### 2026-11-20 第一轮（VS 2026 Community 18.12，MSVC 19.52，SDK 10.0.26100，Visage 本地 `f5b6292`）

| # | 结果 |
|---|---|
| 1 | ✅ 默认构建（`build/master-spark`，C++17）9/9 CTest 通过，零回归 |
| 2 | ✅ Visage 构建（`build/visage-p0`，C++20）10/10 通过：原有 9 项 + `visage_shell_snapshots`。修复 1 处编译错误：`IDC_ARROW` 在非 UNICODE 目标下是 ANSI 形式（VisageHostComponent.cpp） |
| 3 | ✅ 离屏渲染 8/8：1080×720 与 2160×1440，两个皮肤，两个页面；画面与设计稿 v1 第 01 张一致（文字基线、旋钮帽渐变、交叉推子、LED 都正确） |
| 4–11 | ⏳ 未做：需要人工打开 Standalone 和各宿主（界面交互、DPI、宿主矩阵、pluginval） |

观察到的问题：Inter 的 “·” 字形两侧间距偏大，可接受，P2 统一处理分隔符。
配置耗时约 4.5 分钟（首次拉取依赖）；Visage 依赖 spirv_cross 有一条无害的 C5051 警告。
