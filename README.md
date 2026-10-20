# SplatLight — 原生 4D Gaussian 调色原型

Qt 6 / C++20 原生桌面程序。Mac 使用 Metal，Windows 后端选用 Direct3D 12；界面不依赖浏览器。
当前为 **SH0 / SH3 浮点 RGB 高斯** 原型，支持 FreeTimeGS 风格的 `t / t_scale / motion_0..2` 单文件动画。

## 在这台 Mac 上打开

- 双击 `启动 SplatLight.command`：打开原型并加载目录内的 cook_spinach 素材。
- 或打开 `dist/SplatLight.app`，再通过“Media Pool”选择 PLY。
- 没有素材时显示一个程序生成的彩色高斯测试场景。

## Magic Mask 验证分支

新增统一的点选／正负笔画，以及节点蓝色虚线 alpha 连线和布尔运算。静态 3DGS 支持官方 SAGA 特征导入及 SAGA 风格分析原型；FreeTimeGS 使用 Split4D 思路的时序特征原型。Mac 首次点选会自动在本机 Metal / PyTorch MPS 上分析；无需手动准备特征、选择 Python 或连接服务器。首次使用自动安装隔离环境并下载 SAM 2.1 Small，素材不上传。Magic Mask 默认加选笔，支持整笔撤销；实际选区权重与笔画内嵌工程，缺少分析文件也能恢复已保存的选区调色。

本工作区可双击 `验证 Magic Mask.command` 打开动态示例；命令行传入 `static` 打开静态示例。

使用步骤、示例工程、实测结果和实现边界见 [Magic Mask 原型说明](docs/MAGIC_MASK_PROTOTYPE.md)。

## 已实现

- 浮点 RGB / SH0 / SH3（按视角求值后调色）；时间透明度和线性运动；各向异性高斯投影与透明合成。
- Resolve Color 页风格布局：Viewer / Nodes、素材时间线、Primaries / Window / Tracker、Scopes。
- 最多 16 个串行节点：前插／后插／末尾追加、复制节点、复制粘贴调色与 Window、删除、重排、改名、启停、调色复位与全局旁路；顶部节点菜单和右键菜单。
- 节点 Effects / FX 效果库：搜索、双击或拖放 Color Space Transform；输入／输出色域与 Gamma、CAT02 白点适配、效果启停／复位／移除，支持保存和撤销。
- Lift / Gamma / Gain / Offset 四色轮，独立明暗主控、Y/R/G/B 数值输入、主控刻度拖轮和单轮复位按钮；曝光、对比度、枢轴、饱和度，以及 Temp / Tint / Color Boost / Shadows / Highlights / Hue / Lum Mix。
- 每个节点最多 8 个独立三维 Window：椭球（Ellipsoid）、长方体（Box）或椭圆柱（Cylinder）；各自保存中心、局部半尺寸、旋转、内外羽化、反选与动画，启用选区按权重最大值并集合并。
- 视口控制器支持平面移动、深度移动、世界 XYZ 轴平移、统一或局部单轴缩放、旋转、内外羽化；保留 Alt 拖动移动和 Alt 滚轮缩放。
- 每个 Window 独立的位置/半尺寸/旋转关键帧，线性位置/半尺寸插值、四元数旋转插值；工程保存及撤销。
- 世界坐标三维 Window 跟踪：高斯自身轨迹预测 + 起始帧主体点云模板配准（不累积漂移），可选旋转 / 缩放；主体丢失会停止，可取消。
- 全尺寸 RGBA16F 示波器：Waveform、RGB Parade、Vectorscope、Histogram、CIE xy；RGB 使用 1024 档，每 33 ms 请求 GPU 统计／异步示波图读回，不经过 8-bit 缩图。支持单／双／四格独立类型菜单，CIE 明确采用线性 Rec.709 参考假设。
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
| 平面移动 Window | 拖动白色中心手柄，或 Alt+左拖 |
| 调整 Window 深度 | Shift+拖动白色中心手柄 |
| 统一缩放 Window | 拖动蓝色角点，或 Alt+滚轮 |
| 世界单轴平移 Window | 拖动红 X / 绿 Y / 蓝 Z 箭头；与视线平行的轴会隐藏 |
| 调整局部单轴半尺寸 | 拖动 SX / SY / SZ 手柄 |
| 旋转 Window | 拖动顶部蓝色手柄，绕相机视线方向旋转 |
| 调整向内羽化 | 拖动品红手柄；向内增加、向外减少 |
| 调整向外羽化 | 拖动橙色手柄；向外增加、向内减少 |
| 后插 / 前插 / 末尾追加串行节点 | Alt/Option+S / Shift+S / Alt/Option+K |
| 改节点名称 | 双击节点，或右键菜单 |
| 复制 / 粘贴节点设置 | 节点图获得焦点时 Cmd+C / Cmd+V（Windows Ctrl） |
| 删除当前节点 | 节点图获得焦点时 Delete / Backspace |
| 复位当前调色 / 全部调色 | Shift+Home / Cmd+Shift+Home（Windows Ctrl），保留 Window |
| 复位全部调色与节点 | Cmd+Home（Windows Ctrl），支持撤销 |
| 启停当前节点 | Cmd+D（Windows Ctrl+D），或“Enable” |
| 色轮复位偏色 | 双击色轮，保留明暗主控 |
| 色轮完整复位 | 点击该轮右上角 ↶，同时复位偏色和主控 |
| 色轮精调 | Shift 拖动 |
| Primaries 数值调整 | 名称或数值上左右拖动；Shift 精调；单击输入 |
| 保存 / 撤销 / 重做 | 系统标准快捷键 |

Window 的“Center on view”按钮适合快速定位。启用 Window 后，在同一个节点上调整颜色即可。
白色轮廓代表选中体积的原始边界，内部细线和橙色虚线分别表示内、外羽化边界。其他启用 Window 显示淡色轮廓。遮罩预览只以绿色显示当前选中的 Window，实际调色使用本节点全部启用 Window 的并集，并保持高斯的可见性合成。

## Color Space Transform

点击节点区右上角 `Effects / FX`，搜索 `Color Space Transform`，双击加入当前节点，或拖到目标节点。右侧分别设置 Input / Output Color Space 与 Gamma；新效果默认 Linear → Linear，不自动改变画面。节点出现 FX 标记，每个节点目前容纳一个 CST；需要多次转换时使用多个串行节点。

支持 Rec.709/sRGB、Rec.2020、ACES AP0/AP1、ARRI Wide Gamut 3/4、Sony S-Gamut3.Cine、Canon Cinema Gamut，以及对应常用 Log 曲线。曲线与色域分开选择，输入应依据**训练图像实际编码**，不只看相机拍摄设置。转换在 Primaries 后、Window／节点混合前作用于高斯颜色；标准全局转换建议使用独立中性节点、100% Mix、关闭 Window。

这是内置效果库工作流，尚不加载第三方 `.ofx` 插件。没有自动 tone mapping / gamut mapping、合成后的输出 CST、HDR 显示管理；Z-Log2 尚未加入选择列表。曲线版本、码值范围、负值策略和官方来源见 [COLOR_TRANSFORM.md](docs/COLOR_TRANSFORM.md)。工程升级保存为版本 2，旧版本 1 工程可读，旧版应用会拒绝版本 2，避免忽略 CST 导致画面变化。

## Window / Tracker

下方三个图标依次切换色轮、Window、Tracker。Window 面板顶部的 `+ Ellipsoid / + Box / + Cylinder` **添加新的独立 Window**，每个节点最多 8 个；首次添加可复用空白占位。新 Window 采用当前选区的当前姿态，不复制其关键帧。点击左侧纵向列表选择一个 Window，橙框表示当前选择，右侧参数、视口手柄和 Tracker 随之切换。

列表每行独立启用／停用、反选。顶部 `Delete` 仅删除当前 Window；删除最后一个后保留停用的空白占位。选区的添加、删除与修改支持撤销。`Center on View` 只移动当前选区到视图中心并设置一个便于操作的初始尺寸。

同一节点内，启用 Window 的权重取最大值形成并集，不把重叠区重复叠加调色。反选先作用于各个 Window，再参与并集；因此一个反选体积可能覆盖很广的区域。全部 Window 停用时，该节点恢复全局调色。`Shift+H` 在普通 Window 节点显示当前选中 Window；节点使用 Magic Mask 或 alpha 连线时，显示布尔运算后的有效 alpha。

`Pos X/Y/Z` 是世界坐标中心；`Rot X/Y/Z` 是体积旋转。`Size X/Y/Z` 随形状有不同含义：

| 形状 | Size X/Y/Z |
|---|---|
| Ellipsoid | 沿局部 X/Y/Z 轴的半径；三个值相等时为球 |
| Box | 沿局部 X/Y/Z 轴的半边长 |
| Cylinder | 局部 X/Y 为椭圆截面半径，局部 Z 为半高；柱轴沿局部 Z |

视口的彩色 `X / Y / Z` 箭头沿**世界轴移动中心**，`SX / SY / SZ` 手柄沿**体积局部轴改变半尺寸**，两组控件含义不同。白色中心手柄在相机平面内移动，Shift+中心拖动改变深度；蓝色角点统一缩放，顶部蓝色手柄绕相机视线方向旋转。Alt+拖动和 Alt+滚轮仍可移动／缩放当前选区。

`Inside`、`Outside` 独立控制向内、向外羽化，范围均为 0…1。它们在归一化体积中计算，并非固定像素或世界单位宽度：原始边界为距离 1，权重在 `[1−Inside, 1+Outside]` 间从 1 平滑过渡至 0；反选时方向相反。品红手柄向内拖动增加 Inside，橙色手柄向外拖动增加 Outside。旋转后仍按体积自身局部形状计算。

每个 Window 的形状、内外羽化、启停、反选及变换关键帧随工程保存。旧工程的单一 Window 作为第一个选区载入；缺少形状时按 Ellipsoid 读取，缺少 Outside 时为 0，保留原有椭球／球形选区和向内羽化。形状、羽化和反选是各 Window 的固定参数，目前不逐帧动画。

- Window 停用时，其右侧参数变灰。位置、大小、旋转、Inside / Outside 的名称和数值都可左右拖动调整（Shift 精调），单击后可直接输入；交互与 Primaries 一致。
- Tracker 只编辑当前选中 Window。右上角 `Clip / Frame` 切换模式。Frame 模式：`◆` 添加当前时间的变换关键帧，`‹ ◆` / `◆ ›` 跳转，`− Key` 删除当前帧附近关键帧，`Clear` 清空当前选区动画并保留当前姿态。
- `Auto key` 会让首次变换编辑自动建关键帧；当前 Window 已有动画时，变换编辑始终更新当前时间的关键帧。羽化编辑不添加变换关键帧。
- Clip 模式：在主体上放好当前 Window，`|◀` / `▶|` 跟踪一帧，`◀` / `▶` 跟踪到片头 / 片尾，`◀▶` 双向跟踪，`■` 取消。`Pan X / Tilt Y / Depth Z` 勾选参与跟踪的轴，未勾选的轴保持原位置并在曲线中隐藏。`Rotate` / `Zoom` 默认关闭，保留手动的旋转／缩放关键帧；勾选后同时估计，属实验项，平面、稀疏或很小的区域容易转偏。
- 后台逐帧计算，界面约每 33 ms 读取已完成帧的快照；Viewer、曲线、进度和播放头共同推进。快照不写入原有关键帧。当前跟踪运行完成后一次性应用结果，形成一次撤销；取消时丢弃该次运行的临时预览。跟踪期间暂停播放、时间跳转及选区操作。低置信度中止时只保留有效片段，需检查轨迹。
- 跟踪样本由当前体积形状决定；不同形状与羽化会选中不同高斯，重新跟踪的结果可能不同。其他 Window 的变换和动画保持独立。
- 节点可拖动布局；空白拖动画布、滚轮缩放，Arrange 或双击空白重置。缩略图共用当前 Viewer 预览，不是各节点单独输出。布局当前仅保存在本次会话。

色轮外圈使用黑色轨道与渐变白弧：中性状态下 Lift、Gamma、Offset 占右半圈，Gain 占左半圈。暗端固定，只有亮端随明暗主控移动；增加数值顺时针移动，减少数值逆时针移动。这是参考界面样式的视觉适配。四色轮的主控和偏色中性值仍为 0，颜色计算未因外观变化而改变。

## Primaries 参数

色轮上方为 Temp、Tint、Contrast、Pivot；下方为 Color Boost、Shadows、Highlights、Saturation、Hue、Lum Mix。Exposure（EV）和 Key Output 单独排列。Primaries 与 Window 参数采用统一交互：每个参数的**名称和数值都可左右拖动**，Shift 将灵敏度降为十分之一，单击后可输入。一次完整拖动形成一次撤销，拖动中停顿也不会拆成多步。Primaries 名称和数值紧邻排列；双击名称或数值框恢复该参数的默认值，可一次撤销。Window 未配置双击复位，仍保留数值输入行为。

飞书看板对应的架构评估、CST／节点图／选区／静态资产实施顺序及第一阶段进度见 [docs/ROADMAP.md](docs/ROADMAP.md)。

| 参数 | 范围；中性值 | 本工具中的含义 |
|---|---|---|
| Temp / Tint | −100…100；0 | 输入 RGB 的相对冷暖／绿品红偏移。Temp 正值偏暖，Tint 正值偏品红；不是相机 RAW 白平衡或开尔文温度 |
| Color Boost | −100…100；0 | 优先改变低饱和度颜色，降低对高饱和度颜色的影响 |
| Shadows / Highlights | −100…100；0 | 按输入编码中的亮度柔和加权，分别调整暗部／亮部明暗 |
| Saturation | 0…150；50 | 50 对应原来的内部倍率 1，0 为黑白；存储值仍为 0…3 |
| Hue | 0…100；50 | 50 为不旋转，两端对应 −180°／+180°；工程中保存角度 |
| Lum Mix | 0…100；100 | 100 保留色轮完整 RGB 效果；0 抑制色轮偏色引起的亮度变化，同时保留各轮主控的明暗调整 |
| Exposure / Key Output | −8…8 EV；0 / 0…1；1 | 源 RGB 倍率／节点调色混合比例 |

这些参数会保存到工程，支持节点复制粘贴、复位、撤销和有效全局调色的 PLY 烘焙。旧工程缺少新字段时采用中性值，保留原有调色结果。Lum Mix 不是旁路，也不会撤消曝光、对比度或阴影／高光调整。

**Mid/Detail 暂不可用，界面明确置灰。** Blackmagic 将 Midtone Detail 定义为调整边缘细节的局部对比度与清晰感；这种效果需要邻域或图像空间滤波，单独改变一个高斯的 SH0 颜色无法实现。见 [官方面板参数说明](https://www.blackmagicdesign.com/products/davinciresolve/panels) 和 [Resolve 20 Colorist Guide](https://documents.blackmagicdesign.com/UserManuals/DaVinci-Resolve-20-Colorist-Guide.pdf)。本工具已实现参数的数值公式也属于自己的近似定义，不承诺与 Resolve 相同数值产生相同画面。

## 原型的明确边界

- **高斯级调色**：曲线、色轮在合成前作用于每个高斯。结果不等同于对最终视频帧进行相同调色。
- **训练 RGB 编码**：没有推断输入是线性、Log 或 ACES。曝光滑块是该编码中的 `2^EV` 倍率。尚未接 OCIO、HDR、显示器校准或视频导出。
- LGG、白平衡、色调和亮度混合均是本工具的源 RGB 定义，不承诺与 DaVinci Resolve 完全对应。公式见 `docs/ARCHITECTURE.md`。
- 极端调色运算在正负 60000 的工作范围内限幅，防止超出 FP16 合成范围并产生非有限数；零混合/零遮罩权重直接跳过调色。
- 源数据 Float32；GPU 数据 RGBA32F，颜色合成 RGBA16F，屏幕显示仍受系统合成和显示设备限制。未在素材载入阶段裁剪到 8 bit。
- **默认启用“预览巨点过滤”**：投影标准差超过画面高度 6% 的高斯被隐藏，以处理样例素材中的近相机大面积遮挡；这也可能隐藏合法高斯。可在视口顶部的 Filter 关闭。此预览设置不烘焙进 PLY，当前也不写入工程。
- 三维体积选区根据高斯中心计算；大高斯跨边界、头发和透明区域可能串色。跟踪在三维点云上进行，不能识别"主体是谁"，不是 AI 或 Resolve 的光流跟踪。FreeTimeGS 的单个高斯通常只存在约 1 秒且会边淡出边滑动，因此速度只用于预测，位置以模板配准为准；外观变化大时模板会自动重新锚定，这一步可能带来少量漂移。样例素材的静止区域 9 秒内平移漂移约 0.02–0.10 单位。
- 固定空间 Window 随时间覆盖不同高斯，不能完整写入一组固定 SH 系数，因此只支持保存工程，不提供误导性的 Window 静态烘焙。
- **时间索引 + CPU/GPU 自适应精确 32 bit 基数排序，GPU 渲染**。当前时间的候选少于 131,072 个时采用 CPU 排序，较多时采用 GPU compute 排序；不支持 compute 或资源分配失败会回退 CPU。编辑色轮时不重新排序，同一时间移动相机复用时间候选。没有 AI Mask 或调色曲线。
- 当前加载器支持 binary little-endian、全 float32 顶点属性、SH0 或完整 SH3、最多 16,777,216 个高斯（实际受显存限制）。工程保存跟踪与屏幕上限；正式导出支持全局 SH3 CST：纯线性转换解析改写全部系数，非线性效果使用 128 方向拟合，并显示独立方向抽样误差。见 [SH3 CST 正式导出与实测](docs/SH3_CST_EXPORT.md)。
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

`build/app/splatlight_verify <素材.ply> <报告.json>` 另验证 CPU/GPU 排序画面、异步预览、96 种变换 Window 遮罩取样，以及 51 种 Primaries CPU/GPU 数值组合（含 HDR／负值输入经过后续节点恢复的情况）。该验证需要真实 Metal 桌面会话；它验证本工具两条计算路径一致，并非与 Resolve 做画面匹配。

## 性能与节点操作更新（2026-10-12）

- 时间索引保守处理浮点边界，候选保持原始编号顺序。动态图使用区间树，密集场景回退紧凑扫描。
- GPU 使用 8 轮 4-bit 稳定基数排序；时间／近裁剪剔除后输出索引。正常绘制没有索引读回；不可见项用哨兵跳过，状态栏显示的是提交的“高斯实例”，不是精确可见数量。
- 示波器直接统计完整 Viewer 的 RGBA16F 纹理：RGB Parade、Waveform、Vectorscope、Histogram、CIE xy，支持单／双／四格显示。RGB 统计使用 1024 档，输入不经过 420×240 或 8-bit 预览；GPU 生成与面板物理像素尺寸相应的图像，再异步读回，最多一个请求在途。节点缩略图仍使用独立的小尺寸 SDR 预览。
- 示波器以约 30 Hz 请求更新；实际刷新率取决于渲染负载和读回完成速度。M1 Max 上，180 万高斯持续播放、完整 1920×1080 输入及五幅 1024×512 示波图的实测刷新为 30.38 Hz，完成延迟平均 15.68 ms、P95 21.20 ms（基准持有 macOS 用户发起活动标记，详见性能文档）；不是所有设备／场景的保证。负值、超过 1 的值和非有限值分别计数，RGB 图中前两者归入端点档，非有限值不参与统计。CIE xy 明确假定线性 Rec.709 原色；没有素材色彩标定时，这只是参考色度转换。Histogram 的纵向高度使用对数刻度。
- CIE 光谱轨迹参考取自 [CIE 2019 官方 2° 数据集](https://doi.org/10.25039/CIE.DS.mifmy4x4)，每 5 nm 采样为折线，数值数据采用 [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)；不代表源素材已完成色彩标定。
- Option+D 和 Shift+D 在当前单节点树工程中效果一致，保留每个节点原有的启停状态。复制包含 Window／跟踪关键帧；“仅粘贴颜色”保留目标 Window。输入文字／数值时暂停节点快捷键。
- 目前只有串行处理；并行、Layer Mixer、Outside、任意连线、多选节点尚未实现。图中拖动只改变布局，处理顺序由前移／后移命令改变。布局仍只在当前会话中保存。
- 快捷键参考 [Resolve 20 Colorist Guide](https://documents.blackmagicdesign.com/UserManuals/DaVinci-Resolve-20-Colorist-Guide.pdf) 及 [Blackmagic 官方快捷键表](https://documents.blackmagicdesign.com/SupportNotes/DaVinci_Resolve_11_Mac_Keyboard_Shortcuts.pdf)，不是完整 Resolve 功能复刻。

性能数据和复现说明见 [docs/PERFORMANCE.md](docs/PERFORMANCE.md)。诊断可设置 `SPLATLIGHT_SORT=cpu`、`gpu`、`auto`（默认）或 `legacy`；`legacy` 仅用于原始全扫描路径对比。Windows 分支仅完成跨平台 shader 编译，仍需实机验证。
