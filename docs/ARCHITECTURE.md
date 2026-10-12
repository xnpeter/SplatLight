# Prototype architecture

## Layers

- `model.h/.cpp`: source scene, PLY I/O, camera, serial grade document, RGB reference math and project serialization. No graphics backend dependency.
- `viewport.h/.cpp`: Qt QRhiWidget lifecycle, GPU resources, instance index upload, temporal index queries, CPU/GPU adaptive radix sort, camera gestures and ellipsoid guide overlay. Metal on Mac, D3D12 on Windows.
- `shaders/splat.vert`: linear motion, temporal opacity, anisotropic covariance projection, sequential RGB node evaluation and 3D window weight. `splat.frag`: Gaussian footprint and premultiplied alpha.
- `widgets.h/.cpp`: color wheels and serial node graph.
- `mainwindow.h/.cpp`: application UI, asynchronous loading/export, history, project workflows and GPU smoke test.

Each source Gaussian occupies five RGBA32F texels (80 bytes). A dynamic per-instance float index selects the source record. The six-million-record limit remains below float's exact integer range and the common 16k texture dimension limit. Actual GPU limits and allocation failures are checked.

Scene data is uploaded once. Changing a grade updates only the uniform buffer. Changing camera/time rebuilds the visible index list; same-time camera moves reuse cached temporal candidates. CPU and GPU stable radix sorting use the complete positive float depth key, back to front. GPU sorting writes float indices plus -1 sentinels without CPU readback. The overlay projects ellipsoid rings with the same camera but does not participate in alpha blending or depth occlusion.

## Color definition

The prototype preserves source training RGB encoding, without assuming scene linearity:

```
c = 0.5 + SH_C0 * f_dc
c = c * 2^exposure
x = c * 2^gain + lift * (1 - c)
c = sign(x) * abs(x)^(2^(-gamma)) + offset
c = (c - pivot) * contrast + pivot
Y = dot(c, [0.2126, 0.7152, 0.0722])
c = Y + saturation * (c - Y)
```

LGG/Gain/Gamma/Offset neutral master and opponent controls are all zero. Identity must preserve negative and above-one source values. Signed power avoids undefined fractional powers on negative colors. Rec.709 weights here are a numerical luma convention, not a claim about source gamut.

A color wheel maps x/y to `[x, -0.5x + 0.866y, -0.5x - 0.866y]`, removes weighted luma, and adds its master equally to each RGB channel. Each node interpolates original and graded color by `mix * windowWeight`; node order is significant.

For ellipsoid local radius `d = length(worldToWindow * p(t))`, the inside weight is `smoothstep(0,1, clamp((1-d)/max(feather,0.0001),0,1))`. Invert uses `1-weight`. Coordinates are evaluated at the current time. No artificial persistent object identity is inferred.

The GPU clamps only extreme final per-Gaussian values to ±60000 as a half-float safety range before rendering. Final display conversion is separate from the Float32 source and half-float intermediate. This is not an HDR mastering path. Very extreme grades can still saturate the display.

## Export semantics

Project format `.splatlight`, JSON version 1, contains a relative asset path, nodes, windows, view state and camera. PLY remains unchanged. One project references one scene; no packed asset library or relocation UI yet.

Only global, time-independent grades can bake into SH0 in this version. A disabled/zero-mix Window does not block export; effective Windows do. Baking writes a new file atomically through QSaveFile, patches only f_dc float32 bytes, preserves all other properties and trailer data, and copies the associated `.4dv.json` from the UI export path. The source is never overwritten. Scenes with quarantined invalid records are refused for baking.

## Next extension points

`gpusort.cpp` implements compute key generation and eight 4-bit stable radix passes, selected for at least 131,072 temporal candidates when supported. `visibility.cpp` supplies conservative exact temporal candidates; `sortVisible()` remains the CPU fallback. AI workers should produce selection weights / object IDs, not overwrite source colors. Add a distinct image-space output stage if later grade behavior requires it; do not silently change node meaning. Add OCIO only once source encoding is explicit and CPU/GPU transform parity is tested.

The prototype pins Qt for its QRhi private API. It does not depend on a browser, CUDA, or a Python runtime at launch. Windows requires a real GPU test run before claiming support.


## Resolve 风格交互更新

UI 使用原生 Qt 自绘 ColorWheel、NodeGraph、ClipTimeline、TrackerGraph 和 ScopesWidget。上方 Viewer / Nodes；下方三种 palette 与 Scopes。色环方位与鼠标坐标统一旋转，底层 opponent RGB 定义保持不变。节点画布位置不改变串行处理顺序。

Node.windowKeys 存 time / center / radius / rotation。windowAt(time) 在关键帧外保持端点，中心和半径线性插值，旋转使用 quaternion slerp。CPU 评价、GPU uniform 与线框均读取相同时间姿态；变换编辑写当前帧关键帧。旧工程缺少 windowKeys 时为静态窗口。工程历史包含关键帧。

三维 Window tracker（`trackWindow`）每帧两步：(1) 预测——取相邻两帧都可见的窗口内高斯，按各自线性轨迹得到点对，用 IRLS + Horn 四元数做稳健相似变换拟合；(2) 校正——把起始帧窗口内高斯作为模板，与当前帧可见高斯做点对点稳健 ICP（网格最近邻，匹配半径按模板点间距自适应），分别从"速度预测"和"保持不动"两个初值出发，取残差较小者。模板对齐到固定参考而非上一帧，所以不累积速度偏差；匹配率降到 50% 以下时在当前位姿重新锚定，低于 30% 连续 5 帧判定主体丢失。旋转 / 缩放为可选项（`TrackOptions`），每帧限幅 4° / 3%。跟踪按帧保留源节点的半径/旋转动画；GUI 在后台运行并用 scene / revision 防止把旧结果应用到已修改工程。取消时 GUI 丢弃本次结果。

Scopes 通过 preview.cpp 将 Viewer 的 RGBA16F attachment 在 GPU 上双线性缩小至 420×240 RGBA8，异步读回后生成密度波形，不代表场景浮点/HDR 测量。0–1023 只是显示刻度。节点缩略图共用当前 Viewer 帧。

为保持合法极端参数有限，调色输入、signed power 上界及输出使用 ±60000 的工作范围，零权重节点提前跳过。CPU 与 shader 使用相同约束；正常范围公式保持原定义。


## Performance lifecycle

`PreviewReadback` owns a single small pending result. It schedules no GPU wait during normal sampling; pending work is drained only on resource teardown/replacement. QRhiWidget reinitialization rebuilds the sampler bindings to handle resized attachments. CPU recording, temporal queries, sort recording and upload recording are measured separately. GPU sort recording time does not measure compute execution; end-to-end benchmark submission intervals include Qt scheduling and GPU backpressure. GPU correctness tests use explicit readback outside normal rendering.

Node operations in MainWindow commit independent history transactions. NodeGraph owns layout/pan/zoom and focus, while the Nodes menu owns shared commands. Graph-only shortcuts avoid intercepting text copy/paste/delete; other node shortcuts are removed while editing numeric/text fields. Node paste restores values through Node::fromJson, preserving the target label and enabled state; colors-only paste also preserves the target Window and keys.
