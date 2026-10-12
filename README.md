# SplatLight — 原生 4D Gaussian 调色原型

Qt 6 / C++20 原生桌面程序。Mac 使用 Metal，Windows 后端选用 Direct3D 12；界面不依赖浏览器。
当前为 **SH0 / RGB 高斯** 原型，支持 FreeTimeGS 风格的 `t / t_scale / motion_0..2` 单文件动画。

## 在这台 Mac 上打开

- 双击 `启动 SplatLight.command`：打开原型并加载目录内的 cook_spinach 素材。
- 或打开 `dist/SplatLight.app`，再通过“Media Pool”选择 PLY。
- 没有素材时显示一个程序生成的彩色高斯测试场景。

## 已实现

- 浮点 RGB / SH0；时间透明度和线性运动；各向异性高斯投影与透明合成。
- Resolve Color 页风格布局：Viewer / Nodes、素材时间线、Primaries / Window / Tracker、Scopes。
- 最多 16 个串行节点：前插／后插／末尾追加、复制节点、复制粘贴调色与 Window、删除、重排、改名、启停、调色复位与全局旁路；顶部节点菜单和右键菜单。
- Lift / Gamma / Gain / Offset 四色轮，独立明暗主控、Y/R/G/B 数值输入、主控刻度拖轮；曝光、对比度、枢轴、饱和度。
- 每个节点一个三维椭球 Window：中心、半径、旋转、向内羽化、反选、线框及遮罩预览。
- 视口拖动 Window 中心、Alt 拖动移动、Alt 滚轮缩放。
- Window 位置/半径/旋转关键帧，线性位置/半径插值、四元数旋转插值；工程保存及撤销。
- 世界坐标三维 Window 跟踪：高斯自身轨迹预测 + 起始帧主体点云模板配准（不累积漂移），可选旋转 / 缩放；主体丢失会停止，可取消。
- 预览图像 Waveform / RGB Parade（0.5 秒请求更新、GPU 缩小至 420×240 后异步读回、8 bit 采样、0–1023 显示标尺）。
- 动态播放、逐帧、时间拖动、轨道相机。
- 工程保存/重开、100 步参数历史撤销/重做。
- 无有效 Window 的全局调色可以烘焙为新 PLY，保留原始运动、形状、透明度等属性。

## 操作

| 操作 | 输入 |
|---|---|
| 旋转相机 | 左键拖动 |
| 平移相机 | 右键 / 中键 / Shift+左键拖动 |
| 推拉 | 滚轮 |
| 重置机位 | F |
| 播放 / 暂停 | Space |
| 逐帧 | 左右方向键 |
| 当前节点树 / 全局旁路 | Alt/Option+D / Shift+D |
| Window 遮罩预览 | Shift+H |
| 移动 Window | 拖动中心十字，或 Alt+左拖 |
| 缩放 Window | Alt+滚轮 |
| 后插 / 前插 / 末尾追加串行节点 | Alt/Option+S / Shift+S / Alt/Option+K |
| 改节点名称 | 双击节点，或右键菜单 |
| 复制 / 粘贴节点设置 | 节点图获得焦点时 Cmd+C / Cmd+V（Windows Ctrl） |
| 删除当前节点 | 节点图获得焦点时 Delete / Backspace |
| 复位当前调色 / 全部调色 | Shift+Home / Cmd+Shift+Home（Windows Ctrl），保留 Window |
| 复位全部调色与节点 | Cmd+Home（Windows Ctrl），支持撤销 |
| 启停当前节点 | Cmd+D（Windows Ctrl+D），或“Enable” |
| 色轮复位偏色 | 双击色轮 |
| 色轮精调 | Shift 拖动 |
| 保存 / 撤销 / 重做 | 系统标准快捷键 |

Window 的“Center on view”按钮适合快速定位。启用 Window 后，在同一个节点上调整颜色即可。
实线代表外边界，虚线代表羽化内边界。遮罩预览以绿色显示选区，并保持高斯的可见性合成。

## Window / Tracker

下方三个图标依次切换色轮、Window、Tracker。Window 面板里的 Position / Radius / Rotate 分别对应世界坐标中的中心、三轴半径和旋转。

- Window 列表行内图标依次为：启用（橙框为激活）、反选、遮罩高亮、视口控制器。Window 关闭时右侧参数变灰。所有数值框可左右拖动调整（Shift 精调），单击后可直接输入。
- Tracker 右上角 `Clip / Frame` 切换模式。Frame 模式：`◆` 添加当前时间的变换关键帧，`‹ ◆` / `◆ ›` 跳转，`− Key` 删除当前帧附近关键帧，`Clear` 清空动画并保留当前姿态。
- `Auto key` 会让首次编辑自动建关键帧；已有动画时，变换编辑始终更新当前时间的关键帧。羽化/反选目前为整个节点的固定参数。
- Clip 模式：在主体上放好 Window，`|◀` / `▶|` 跟踪一帧，`◀` / `▶` 跟踪到片头 / 片尾，`◀▶` 双向跟踪，`■` 取消。`Pan X / Tilt Y / Depth Z` 勾选参与跟踪的轴，未勾选的轴保持原位置并在曲线中隐藏。`Rotate` / `Zoom` 默认关闭（保留手动的旋转 / 缩放关键帧），勾选后同时估计旋转 / 缩放，属实验项：平面、稀疏或很小的区域容易转偏。结果有低置信度中止时只保留有效片段，务必检查轨迹。
- 节点可拖动布局；空白拖动画布、滚轮缩放，Arrange 或双击空白重置。缩略图共用当前 Viewer 预览，不是各节点单独输出。布局当前仅保存在本次会话。

## 原型的明确边界

- **高斯级调色**：曲线、色轮在合成前作用于每个高斯。结果不等同于对最终视频帧进行相同调色。
- **训练 RGB 编码**：没有推断输入是线性、Log 或 ACES。曝光滑块是该编码中的 `2^EV` 倍率。尚未接 OCIO、HDR、显示器校准或视频导出。
- LGG 数值是本工具的定义，不承诺与 DaVinci Resolve 完全对应。公式见 `docs/ARCHITECTURE.md`。
- 极端调色运算在正负 60000 的工作范围内限幅，防止超出 FP16 合成范围并产生非有限数；零混合/零遮罩权重直接跳过调色。
- 源数据 Float32；GPU 数据 RGBA32F，颜色合成 RGBA16F，屏幕显示仍受系统合成和显示设备限制。未在素材载入阶段裁剪到 8 bit。
- **默认启用“预览巨点过滤”**：投影标准差超过画面高度 6% 的高斯被隐藏，以处理样例素材中的近相机大面积遮挡；这也可能隐藏合法高斯。可在视口顶部的 Filter 关闭。此预览设置不烘焙进 PLY，当前也不写入工程。
- 椭球选区根据高斯中心计算；大高斯跨边界、头发和透明区域可能串色。跟踪在三维点云上进行，不能识别"主体是谁"，不是 AI 或 Resolve 的光流跟踪。FreeTimeGS 的单个高斯通常只存在约 1 秒且会边淡出边滑动，因此速度只用于预测，位置以模板配准为准；外观变化大时模板会自动重新锚定，这一步可能带来少量漂移。样例素材的静止区域 9 秒内平移漂移约 0.02–0.10 单位。
- 固定空间 Window 随时间覆盖不同高斯，不能完整写入一个固定 SH0，因此只支持保存工程，不提供误导性的 Window 静态烘焙。
- **时间索引 + CPU/GPU 自适应精确 32 bit 基数排序，GPU 渲染**。当前时间的候选少于 131,072 个时采用 CPU 排序，较多时采用 GPU compute 排序；不支持 compute 或资源分配失败会回退 CPU。编辑色轮时不重新排序，同一时间移动相机复用时间候选。没有 AI Mask、调色曲线或场景浮点示波器。
- 当前加载器支持 binary little-endian、全 float32 顶点属性、SH0、最多 600 万高斯。明确拒绝高阶 SH，避免静默丢失数据。普通静态 SH0 PLY 也可读取。
- Mac Metal 已用 1,802,399 个高斯的样例通过实际渲染、调色、遮罩、时间变化、旁路与工程重开检查。Windows 分支与 HLSL 着色器保留，但未在 Windows/NVIDIA 实机上验证。

## 构建

需要 CMake 3.24+、C++20 编译器、Qt 6.7+ 的 Core/Gui/Widgets/Concurrent/ShaderTools 及 GuiPrivate 开发头文件。
这台机器使用 Qt **6.10.2**；QRhi 属于版本相关接口，编译与运行应使用相同 Qt 构建。

```bash
./scripts/build.sh
./scripts/package-mac.sh
```

本机 ShaderTools 为匹配 Qt 6.10.2 从 Qt 官方源码在 `build/deps/qtshadertools` 构建的工具。
其他机器安装完整匹配版本的 Qt 后，无需该目录，直接设置 `CMAKE_PREFIX_PATH` 指向 Qt 安装位置即可。

Windows（MSVC 2022，Qt 对应 MSVC 套件，包含 ShaderTools）：

```powershell
cmake -S . -B build/windows -DCMAKE_PREFIX_PATH="C:/Qt/6.10.2/msvc2022_64"
cmake --build build/windows --config Release --parallel
ctest --test-dir build/windows -C Release --output-on-failure
windeployqt build/windows/Release/SplatLight.exe
```

Qt Shader Tools 在构建时生成 Metal / HLSL / GLSL shader 包。Windows 的图形驱动和浮点混合行为还需要实机验证。

## 验证

```bash
ctest --test-dir build/app --output-on-failure
build/app/SplatLight.app/Contents/MacOS/SplatLight \
  web_renderer/data/cook_spinach_web_sh0_2m_opt.ply \
  --smoke-test "$PWD/artifacts/smoke"
```

Smoke test 需要桌面会话和真实 GPU，会保存渲染画面、UI 截图、工程文件和 JSON 结果，然后退出。
它检查可见图像、调色变化、遮罩变化、旁路还原、时间变化、撤销重做、关键帧 Window 的 GPU 等价性和实际工程保存/重开。
测试素材与源 PLY 保持不变。

## 性能与节点操作更新（2026-10-12）

- 时间索引保守处理浮点边界，候选保持原始编号顺序。动态图使用区间树，密集场景回退紧凑扫描。
- GPU 使用 8 轮 4-bit 稳定基数排序；时间／近裁剪剔除后输出索引。正常绘制没有索引读回；不可见项用哨兵跳过，状态栏显示的是提交的“高斯实例”，不是精确可见数量。
- 示波器不再同步抓取整个 Viewer。每次异步读回 403,200 字节，最多一个请求在途。仍是 SDR 预览示波器，GPU 双线性缩放与旧 CPU 缩图会有细节差异。
- Option+D 和 Shift+D 在当前单节点树工程中效果一致，保留每个节点原有的启停状态。复制包含 Window／跟踪关键帧；“仅粘贴颜色”保留目标 Window。输入文字／数值时暂停节点快捷键。
- 目前只有串行处理；并行、Layer Mixer、Outside、任意连线、多选节点尚未实现。图中拖动只改变布局，处理顺序由前移／后移命令改变。布局仍只在当前会话中保存。
- 快捷键参考 [Resolve 20 Colorist Guide](https://documents.blackmagicdesign.com/UserManuals/DaVinci-Resolve-20-Colorist-Guide.pdf) 及 [Blackmagic 官方快捷键表](https://documents.blackmagicdesign.com/SupportNotes/DaVinci_Resolve_11_Mac_Keyboard_Shortcuts.pdf)，不是完整 Resolve 功能复刻。

性能数据和复现说明见 [docs/PERFORMANCE.md](docs/PERFORMANCE.md)。诊断可设置 `SPLATLIGHT_SORT=cpu`、`gpu`、`auto`（默认）或 `legacy`；`legacy` 仅用于原始全扫描路径对比。Windows 分支仅完成跨平台 shader 编译，仍需实机验证。
