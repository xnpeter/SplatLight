# SplatLight 开发约定

本文件适用于整个仓库，供参与项目的编码代理使用。与用户沟通默认使用中文；代码标识符沿用现有英文命名。先理解相关实现，再做范围明确的修改，避免顺带重构无关模块。

## 项目定位与入口

- SplatLight 是 Qt 6 / C++20 原生 3D/4D Gaussian 调色桌面原型，支持 SH0 / SH3 和 FreeTimeGS 动态素材；主界面不是网页。
- 渲染使用 Qt QRhi：macOS 为 Metal，Windows 为 D3D12。Windows 路径不能因为只在 Mac 开发就被删除，也不能把 Mac 验证结果当作 Windows 实测。
- 先读 `README.md`，按任务查阅 `docs/ARCHITECTURE.md`、`docs/ROADMAP.md`、`docs/COLOR_TRANSFORM.md`、`docs/SH3_CST_EXPORT.md` 或 `docs/MAGIC_MASK_PROTOTYPE.md`。
- 文档可能记录较早的原型状态。当前功能、工程版本、容量和 GPU 布局以实现及测试为准；遇到矛盾先核实，修改行为时同步相关文档。

## 代码地图

| 路径 | 职责 |
| --- | --- |
| `src/model.*` | 场景与调色模型、PLY 读写、CPU 参考计算 |
| `src/project.*` | 工程格式、旧版本兼容、素材路径和保存 |
| `src/colortransform.*`、`src/shbake.*` | CST 与生产用 SH 烘焙 |
| `src/selection.*` | Magic Mask 特征、选区与 alpha 运算 |
| `src/renderparameters.*` | 文档状态到 GPU 参数的转换和布局约束 |
| `src/viewport.*`、`src/visibility.*`、`src/gpusort.*` | 渲染、时间候选和排序 |
| `src/preview.*`、`src/scopes.*` | 异步缩略图与浮点示波器 |
| `src/mainwindow*`、`src/widgets.*`、`src/windowgizmo.*` | 界面、交互、撤销与三维 Window 控制器 |
| `shaders/` | 通过 Qt ShaderTools 编译的跨平台 shader |
| `tools/magic_mask/` | Python 分析、特征导入、本机 Metal/MPS 后端及测试 |
| `tools/export_project.cpp` | 生产导出器的命令行入口 |
| `tests/` | C++ 回归测试、真实 GPU 验证和性能工具 |
| `experiments/sh3_bake/` | 可选研究工具，不等同于生产导出路径 |
| `web_renderer/` | 独立网页原型及本机示例数据，不是桌面主程序 |

## 构建与验证

从仓库根目录执行。依赖 CMake 3.24+、C++20、Qt 6.7+ 的 Core / Gui / GuiPrivate / Widgets / Concurrent / ShaderTools。QRhi 使用私有接口，Qt 开发库、ShaderTools 和运行库应匹配；本机已记录的版本是 Qt 6.10.2，不要为普通修改随意升级。

```bash
# 配置、Release 构建并运行 CTest；脚本已包含测试，不必随后重复整套测试。
./scripts/build.sh

# 已构建时单独验证，或用 -R 选择与修改相关的测试。
ctest --test-dir build/app --output-on-failure
ctest --test-dir build/app -R '^(core|project_codec|render_parameters|selection)$' --output-on-failure

# 需要交付 macOS 应用时，在成功构建后打包。
./scripts/package-mac.sh
```

- 构建脚本会检测 `build/deps/qtshadertools` 的本机依赖；其他机器可通过 `CMAKE_PREFIX_PATH` 指向匹配的 Qt。不要将本机绝对路径写死进源代码或通用构建配置。
- 打包脚本依赖 `uv`、`macdeployqt` 和 `codesign`，输出 `dist/SplatLight.app`，包含 Magic Mask 脚本、Metal 源码和许可证。
- 常用 CTest 名称还包括 `color_transform`、`parameter_control`、`scopes_widget`、`visibility`、`gpu_sort`、`scopes`、`preview_lifecycle`、`windowgizmo`、`selection_gpu`；以 `CMakeLists.txt` 为准。
- 真实 GPU 测试需要对应设备和桌面会话。返回码 77 表示跳过，不是通过；不要用 offscreen 测试代替真实渲染验证。
- 修改 Python 分析代码时，在具备相应依赖的隔离环境运行对应的 `tools/magic_mask/test_*.py`。Metal 数值验证入口为 `python tools/magic_mask/test_metal_renderer.py`，需要 Apple Metal / PyTorch MPS。不要为了文档或无关 UI 修改触发模型下载与训练。
- 修改渲染、遮罩或交互行为时，除相关自动测试外，按需要使用 README 的 `--smoke-test` 或 `splatlight_verify` 做真实画面验证。示例 PLY 不随代码完整分发，先检查素材是否存在；报告及截图写入 `artifacts/`。
- 纯文档修改检查命令、路径及差异即可。交付说明应区分实际通过、跳过、未运行的验证及原因，不把历史报告当成本次测试。

## 关键实现约束

- **保持浮点颜色语义。** 不推断源素材一定是线性、Log 或 ACES；不要把负值或大于 1 的工作值提前裁剪成 SDR。调色发生在高斯合成前，不宣称与 Resolve 数值或画面完全一致。
- **CPU / GPU 路径保持一致。** 改动调色、CST、Window、选区或参数打包时，同时检查 CPU 参考实现、shader、结构大小/偏移断言和相关测试。中性值、旁路、零混合、负值及 HDR 输入是重要边界。
- **区分持久化模型与 GPU 布局。** 新增用户参数需检查保存/载入、缺省值、撤销/重做、复制/粘贴、复位和导出。工程格式变化应明确版本与兼容策略，旧工程不能静默改变画面。
- **保留非破坏性。** 不覆盖原始 PLY；导出保留不应变化的属性。遇到不支持的 Window、Magic Mask 或 alpha 图烘焙，明确拒绝，不能静默丢弃选区生成错误结果。
- **保持选区身份与数据校验。** 特征及保存选区与素材哈希、点数、布局及查询状态的绑定不可随意放宽；alpha 图使用稳定身份并验证循环和无效引用。缺失分析不能因反选变成全画面调色。
- **保持异步生命周期正确。** 加载、导出、分析与 GPU 读回不能阻塞 UI；取消、切换素材或删除节点后，旧任务不得回写新状态。连续拖动等一次用户操作应保持合理的单步撤销。
- **保持渲染性能。** 改颜色不应重载整个场景、重新排序或重跑特征分析；避免在热路径增加同步 GPU 读回。性能结论记录设备、素材、参数和测量方法。
- 遵循所改文件现有风格，优先复用现有模型和参数转换层。新增源文件或 shader 时更新 `CMakeLists.txt` 中所有相关目标。

## 仓库与交付

- `AGENTS.md` 是可提交的项目文档，应与代码一起版本管理，不加入 `.gitignore`。
- 开始编辑和提交前检查 Git 状态，保留用户已有修改；提交时只暂存本次任务文件。
- `build/`、`dist/`、`artifacts/`、分析缓存与大体积 PLY 不属于常规源码提交。不要强行提交被忽略的生成物、模型权重、虚拟环境或凭据。
- 保留 `tools/magic_mask/metal/vendor/` 等第三方代码的来源及许可证。
- 用户要求提交或推送时，先核对分支、远端和待提交差异，再执行；不默认强推或重写历史。新增工作分支默认使用 `codex/` 前缀。
- 最终简要说明修改内容、验证结果与实际提交/推送状态；功能边界变化同步用户文档。
