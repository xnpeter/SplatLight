# Prototype architecture

## Layers

- `model.h/.cpp`: source scene, PLY I/O, camera, serial grade document, RGB reference math and project serialization. No graphics backend dependency.
- `project.h/.cpp`: versioned project envelope, explicit legacy color-model validation, relative asset resolution and atomic saves; project payloads are captured by each asset-loading request.
- `renderparameters.h/.cpp`: pure CPU document-to-GPU packing with structure validation and ABI size/offset assertions. Persistent document structure is independent of this GPU layout.
- `viewport.h/.cpp`: Qt QRhiWidget lifecycle, GPU resources, instance index upload, temporal index queries, CPU/GPU adaptive radix sort, camera gestures and shape-aware Window guide overlay. Metal on Mac, D3D12 on Windows.
- `shaders/splat.vert`: linear motion, temporal opacity, anisotropic covariance projection, sequential RGB node evaluation and 3D window weight. `splat.frag`: Gaussian footprint and premultiplied alpha.
- `windowgizmo.h/.cpp`: projected Window outlines, separate inner/outer feather contours and world-move/local-size hit-test handles, shared between drawing and manipulation.
- `scopes.h/.cpp` and `shaders/scopes_*.comp`: full-resolution floating-point Viewer analysis, GPU histogram accumulation/plotting and asynchronous scope readback. `preview.h/.cpp` supplies the independent small node thumbnail.
- `widgets.h/.cpp`: color wheels, master-value arc feedback, per-wheel reset and serial node graph.
- `mainwindow.h/.cpp`: application UI, asynchronous loading/export, history, project workflows and GPU smoke test.

Each source Gaussian occupies five RGBA32F texels (80 bytes). A dynamic per-instance float index selects the source record. The six-million-record limit remains below float's exact integer range and the common 16k texture dimension limit. Actual GPU limits and allocation failures are checked.

Scene data is uploaded once. Changing a grade updates only the uniform buffer. Changing camera/time rebuilds the visible index list; same-time camera moves reuse cached temporal candidates. CPU and GPU stable radix sorting use the complete positive float depth key, back to front. GPU sorting writes float indices plus -1 sentinels without CPU readback. The overlay projects Ellipsoid, Box or Cylinder contours with the same camera but does not participate in Gaussian alpha blending or depth occlusion. The shape silhouette, inner and outer feather contours and interaction handles share the same evaluated Window transform. Each node can contain up to eight independently animated Windows; only the selected slot has strong interactive handles, while other enabled contours remain faint.

## Color definition

The prototype preserves source training RGB encoding, without assuming scene linearity. The controls use explicit source-RGB approximations shared by `sl::grade()` and `splat.vert`; they do not reproduce Resolve's proprietary processing or a camera RAW white balance transform.

Let `L = [0.2126, 0.7152, 0.0722]`, `Y(c) = dot(c,L)`, and `gray(y) = [y,y,y]`. The node order is:

1. Decode the source as `c = 0.5 + SH_C0 * f_dc`, retaining signed and above-one values. Limit only the extreme working range to ±60000.
2. For temperature `T` and tint `t`, calculate `g = exp2([.0025*T + .00125*t, -.0025*t, -.0025*T + .00125*t])`; apply `c *= g / dot(g,L)`. Positive temperature warms, positive tint adds magenta. This is a relative RGB balance, not Kelvin or chromatic adaptation in a known color space.
3. Apply exposure: `c *= 2^exposure`.
4. Apply the existing signed LGG/Offset definition: `x = c * 2^gain + lift * (1-c)`, then `c = sign(x) * abs(x)^(2^(-gamma)) + offset`. The signed-power upper bound prevents overflow.
5. For Lum Mix `m < 100`, evaluate LGG/Offset a second time using only the four wheel masters on the same input. Add the gray correction `(Y(masterOnly)-Y(fullRGB)) * (1-m/100)` to the full result. Thus 100 retains the existing full RGB behavior; 0 removes wheel color-balance-induced luma changes while retaining the masters' tone adjustments. It does not cancel exposure, temperature, contrast, shadows or highlights.
6. Apply contrast around pivot: `c = (c-pivot)*contrast + pivot`.
7. Let `y = max(0,Y(c))`. Shadows weight is `1-smoothstep(0,.5,y)`; highlights weight is `smoothstep(.5,1,y)`. Apply the common RGB gain `exp2(2*(shadows*.01*shadowWeight + highlights*.01*highlightWeight))`. The reference thresholds are source-RGB values, not measured scene exposure stops.
8. Recalculate luma and chroma `v = c-gray(Y(c))`. Hue rotates `v` around `normalize(L)` by the stored angle in degrees, preserving the numerical luma convention.
9. Color Boost multiplies saturation by `1 + colorBoost*.01*(1-clamp(length(v)/max(abs(Y(c)),.0001),0,1))`, emphasizing low-chroma colors. Output is `gray(Y(c)) + v*saturation`, limited to ±60000.

LGG/Gain/Gamma/Offset neutral master and opponent controls are all zero. Identity preserves negative and above-one source values within the working range. Rec.709 weights here are a numerical luma convention, not a claim about source gamut. A color wheel maps x/y to `[x, -0.5x + 0.866y, -0.5x - 0.866y]`, removes weighted luma, and adds its master equally to each RGB channel. Each node interpolates input and graded color by `mix * windowWeight`; node order is significant.

| Parameter | UI range / neutral | Stored/model units |
|---|---|---|
| Temperature, Tint | −100…100 / 0 | Relative RGB adjustments, not Kelvin |
| Color Boost, Shadows, Highlights | −100…100 / 0 | Relative source-RGB amounts |
| Saturation | 0…150 / 50 | UI × .02; 0…3 / 1 |
| Hue | 0…100 / 50 | `(UI-50)*3.6`; −180°…180° / 0° |
| Lum Mix | 0…100 / 100 | Percent of full wheel RGB luma behavior |
| Exposure | −8…8 / 0 | Multiplicative EV in the source encoding |
| Contrast, Pivot | 0…3 / 1; .01…1 / .18 | Multiplier; source-RGB value |
| Key Output | 0…1 / 1 | Node output blend weight |

New JSON keys are `temperature`, `tint`, `colorBoost`, `shadows`, `highlights`, `hue`, and `lumMix`. Missing keys read as neutral, including Lum Mix 100; existing projects retain their original result. Presets, copy/paste, reset, history and global PLY baking use the same model fields. The shader node uniform is 896 bytes: a 128-byte header stores wheel RGB in `.xyz` and master in `.w`, `basic`, `balanceTone`, `chroma`, and node state (enabled, mix, Window count, selected slot); eight 96-byte Window records store state, shape and inverse transform. The complete 16-node uniform is 14,560 bytes, below the 16 KiB minimum uniform-buffer limit.

Mid/Detail is visibly disabled. Blackmagic describes Midtone Detail as changing edge-detail contrast and perceived definition, and its Colorist Guide demonstrates sharpening beach/water detail. Implementing that requires neighborhood or image-space information beyond an independent Gaussian's SH0 color; changing per-Gaussian brightness would not provide that operation. See the [official panel control descriptions](https://www.blackmagicdesign.com/products/davinciresolve/panels) and [Resolve 20 Colorist Guide, lesson 7](https://documents.blackmagicdesign.com/UserManuals/DaVinci-Resolve-20-Colorist-Guide.pdf). The implemented similarly named primaries are SplatLight approximations, not numerical Resolve interchange.

Each node owns one to eight Window volumes. Transform the current Gaussian center into normalized local coordinates `q = worldToWindow * p(t)`, then use a shape-specific distance:

| Window shape | Normalized distance `d` | Meaning of `radius` |
|---|---|---|
| Ellipsoid | `length(q)` | Local X/Y/Z radii |
| Box | `max(abs(q.x), abs(q.y), abs(q.z))` | Local X/Y/Z half-extents |
| Cylinder | `max(length(q.xy), abs(q.z))` | Elliptical XY radii and local Z half-height |

For each Window the inside weight is `smoothstep(0,1, clamp((1+featherOut-d)/max(feather+featherOut,0.0001),0,1))`; invert uses `1-weight`. The shape boundary is `d=1`, the fully selected inner boundary is `d=1-feather`, and the zero-weight outer boundary is `d=1+featherOut`. Inner and outer feather are independent normalized bands in 0…1, not world-space Euclidean distances or pixel widths. Setting outer feather to zero reproduces the legacy formula. A node grades through the union (maximum weight) of enabled Windows; disabled slots are ignored, and no enabled Windows means a global weight of one. Mask display intentionally shows the selected slot alone. CPU evaluation and GPU shading use the same distance definitions. Coordinates are evaluated at the current time. No artificial persistent object identity is inferred.

CPU and GPU limit extreme input, signed-power and final per-Gaussian values to the ±60000 working range for half-float rendering safety. Final display conversion is separate from the Float32 source and half-float intermediate. This is not an HDR mastering path. Very extreme grades can still saturate the display.

## Export semantics

Project format `.splatlight`, JSON version 4 (versions 1–3 remain readable; version 4 adds immutable feature sidecars and alpha graph identities, version 3 stores SH preview semantics and preview.maxProjectedSigma), contains a relative asset path, nodes, windows, view state and camera. `window.shape` is serialized as `ellipsoid`, `box` or `cylinder`; missing or unrecognized values fall back to Ellipsoid, preserving legacy ellipsoid/sphere projects. Slot zero retains the legacy `window` and `windowKeys` keys. Additional slots serialize as `extraWindows` entries with their own `window` and `windowKeys`; `selectedWindow` stores the active slot. Missing `extraWindows` reads as a single Window, missing `featherOut` defaults to zero, and selection is clamped to available slots. PLY remains unchanged. One project references one scene; no packed asset library or relocation UI yet.

Only global, time-independent grades can bake into SH0 in this version. A disabled/zero-mix Window does not block export; effective Windows do. Baking writes a new file atomically through QSaveFile, patches only f_dc float32 bytes, preserves all other properties and trailer data, and copies the associated `.4dv.json` from the UI export path. The source is never overwritten. Scenes with quarantined invalid records are refused for baking.

## Next extension points

`gpusort.cpp` implements compute key generation and eight 4-bit stable radix passes, selected for at least 131,072 temporal candidates when supported. `visibility.cpp` supplies conservative exact temporal candidates; `sortVisible()` remains the CPU fallback. AI workers should produce selection weights / object IDs, not overwrite source colors. Add a distinct image-space output stage if later grade behavior requires it; do not silently change node meaning. Add OCIO only once source encoding is explicit and CPU/GPU transform parity is tested.

The prototype requires Qt 6.7 or later and is currently verified with 6.10.2; GuiPrivate requires matching build/runtime Qt libraries. It does not depend on a browser, CUDA, or a Python runtime at launch. Windows requires a real GPU test run before claiming support. The future-feature assessment and staged migration plan are in [ROADMAP.md](ROADMAP.md).


## Resolve 风格交互更新

UI 使用原生 Qt 自绘 ColorWheel、NodeGraph、ClipTimeline、TrackerGraph 和 ScopesWidget。上方 Viewer / Nodes；下方三种 palette 与 Scopes。色环方位与鼠标坐标统一旋转，底层 opponent RGB 定义保持不变。外圈为黑色轨道与渐变白弧：中性时 Lift、Gamma、Offset 占右半圈，Gain 占左半圈。暗端固定，只有亮端随主控变化；增加数值时顺时针移动，减少时逆时针移动。这是界面视觉适配，不声称匹配 Resolve 的内部映射。右上角复位按钮把当前轮的 x/y/master 同时恢复为 0，并形成独立撤销事务；双击色盘仍只复位 x/y。节点画布位置不改变串行处理顺序。

Window 工具栏添加独立的 Ellipsoid / Box / Cylinder 槽；新槽采用当前选区姿态但不复制关键帧，以独立历史事务保存。`shape`、`feather`、`featherOut` 和 `inverted` 不写入变换关键帧，而是各 Window 独立的固定参数；`windowAt(time, index)` 在插值变换时保留这些参数。

每个 Window 的 keys 存 time / center / radius / rotation；兼容槽零的 Node.windowKeys 和额外槽的 WindowSlot.keys。windowAt(time) 默认读取 selectedWindow，显式 index 可读取任意槽。变换在关键帧外保持端点，中心和半径线性插值，旋转使用 quaternion slerp。CPU 评价、GPU uniform 与线框均读取相同时间姿态；变换编辑写当前帧关键帧。旧工程缺少 windowKeys 时为静态窗口。工程历史包含关键帧。

视口控制器以白色中心手柄在相机平面内移动，Shift+中心拖动沿相机前向调整深度。蓝色角点统一缩放；红、绿、蓝 X/Y/Z 箭头分别沿世界坐标轴平移，即使 Window 和相机已旋转，也只改变所选世界中心分量。SX/SY/SZ 手柄分别改变一个局部半尺寸。与视线近乎平行、无法稳定操作的平移轴不显示。顶部蓝色手柄绕当前相机前向旋转，品红手柄向内拖动增加内羽化，橙色手柄向外拖动增加外羽化。两种羽化都不创建变换关键帧。Alt+拖动移动、Alt+滚轮缩放继续可用；隐藏 guides 时不命中可视手柄，Alt 操作仍可编辑已启用的 Window。拖动开始/结束回调分隔历史事务，正常变换编辑遵循已有关键帧规则；中途切换节点、Window 槽或文档会停止写入原手势。所有手柄只编辑当前选中槽。

Tracker 的取样与权重也使用 Window 的形状距离，空间搜索边界按形状调整外包半径，避免遗漏 Box 角落或 Cylinder 端部。形状会改变进入模板的高斯集合；切换形状保留旧轨迹，但随后重新跟踪的结果可能不同。

三维 Window tracker（`trackWindow`）每帧两步：(1) 预测——取相邻两帧都可见的窗口内高斯，按各自线性轨迹得到点对，用 IRLS + Horn 四元数做稳健相似变换拟合；(2) 校正——把起始帧窗口内高斯作为模板，与当前帧可见高斯做点对点稳健 ICP（网格最近邻，匹配半径按模板点间距自适应），分别从"速度预测"和"保持不动"两个初值出发，取残差较小者。模板对齐到固定参考而非上一帧，所以不累积速度偏差；匹配率降到 50% 以下时在当前位姿重新锚定，低于 30% 连续 5 帧判定主体丢失。旋转 / 缩放为可选项（`TrackOptions`），每帧限幅 4° / 3%。跟踪按帧保留源节点的半径/旋转动画；GUI 在后台运行并用 scene / revision 防止把旧结果应用到已修改工程。跟踪进度包含已完成帧的临时关键帧与时间；GUI 以约 33 ms 合并进度通知，将独立的 trackingDocument 交给 Viewer 和 TrackerGraph 展示实时中间结果。进度不写入原工程、撤销历史或已创作的关键帧。跟踪期间禁用 Window 编辑，仍允许相机导航；结束后恢复原文档指针，仅有效的最终结果以一次历史事务写入目标 Window 槽。取消或过期结果丢弃临时文档，保留原工程。

Scopes 通过独立的 ScopeReadback 直接分析 Viewer 的完整 RGBA16F attachment，逐像素 texelFetch，不先缩小或转换为 RGBA8。GPU 清零、累积直方图，再生成 Waveform、RGB Parade、Vectorscope、Histogram 和 CIE xy 五种图；波形使用 1024 个数值分箱和最多 1024 个横向分箱。图像尺寸根据单/双/四视图的实际像素尺寸与 DPR 请求，输出范围 256…2048 × 256…1024。一个异步读回承载五张显示图、RGB 直方图和负值/超范围/非有限值计数；显示图量化为 RGBA8 不影响先前的浮点统计。默认约 30 Hz 请求，仅允许一个任务在途，繁忙时合并请求，不阻塞 Viewer。分析对象是完成调色和高斯混合后的 Viewer，不是原始场景 Gaussian 分布；0–1023 是归一化显示刻度，源编码未知时不能声称广播或 HDR 色彩校准。节点缩略图继续使用 preview.cpp 的独立 420×240 异步路径。

为保持合法极端参数有限，调色输入、signed power 上界及输出使用 ±60000 的工作范围，零权重节点提前跳过。CPU 与 shader 使用相同约束；正常范围公式保持原定义。


## Performance lifecycle

`ScopeReadback` and `PreviewReadback` each own one pending result. Scope requests analyze the full floating-point attachment and read back GPU-generated plots; thumbnail requests use a small GPU-resampled image. Neither path schedules a GPU wait during normal sampling; pending work is drained only on resource teardown/replacement. QRhiWidget reinitialization rebuilds the sampler bindings to handle resized attachments. CPU recording, temporal queries, sort recording and upload recording are measured separately. GPU sort recording time does not measure compute execution; end-to-end benchmark submission intervals include Qt scheduling and GPU backpressure. GPU correctness tests use explicit readback outside normal rendering.

Primaries and Window position/size/rotation/feather parameter labels and values form one horizontal scrub target. Shift reduces drag sensitivity by 10×; clicking enters direct numeric editing. A drag is one history transaction, including when paused during the gesture. Display-unit conversions for Saturation/Hue happen only at the UI boundary. Mid/Detail stays disabled with an explicit unsupported spatial-filter explanation.

Node operations in MainWindow commit independent history transactions. NodeGraph owns layout/pan/zoom and focus, while the Nodes menu owns shared commands. Graph-only shortcuts avoid intercepting text copy/paste/delete; other node shortcuts are removed while editing numeric/text fields. Node paste restores values through Node::fromJson, preserving the target label and enabled state; colors-only paste also preserves the target Window and keys.


## Primary grading verification

`tests/verify_viewport.cpp` includes 70 synthetic single-Gaussian grade comparisons, including 51 primary-control fixtures: neutral, both directions of all six new color/tone parameters, three Lum Mix values with non-neutral wheel masters/color balance, and combined adjustments. Each runs on three input colors, including a signed HDR fixture. GPU node output is compared with a second render containing the CPU `evaluate()` result baked into Float32 source and grading bypassed. Both use identical Gaussian coverage, alpha blending and framebuffer conversion, so the test does not assume the framebuffer is linear or sRGB. A second node brings the HDR/negative fixture back into visible range, exposing premature clipping. Additional fixtures test multi-Window unions at two and eight slots, disabled/inverted slots, and animated extra-slot isolation. The 197 mask fixtures cover all three shapes, inner/outer feather, inversion, selected slots and independent animation. This verifies CPU/GPU agreement for our formulas; it does not validate a Resolve match.


The local Metal full verification report (`artifacts/windows-scopes-parity.json`) passed all 70 grade comparisons, all 197 Window comparisons, seven full-scene CPU/GPU sorting comparisons and asynchronous thumbnail verification. The observed grade maximum absolute channel difference was 0.000122071 in the floating-point framebuffer; the test limits are 0.002 maximum and 0.0005 mean channel difference. Maximum calibrated Window channel error was 0.000488281 against a 0.008 limit. Despite its report name, scope statistics and throughput are checked separately by the scope-specific tests and benchmark, not by this grade/mask verifier. For unattended desktop verification, the verifier explicitly renders a frame while waiting for its asynchronous preview result so an occluded window cannot stall the test; this does not add synchronization to production sampling.


## Built-in CST effect (2026-10-15)

The Resolve-style effects library attaches an optional typed CST to a regular Primary node. This replaces the earlier proposal to make CST a mutually exclusive node kind: the UI now keeps Primary controls and an effect together. One CST slot is intentional; a future effect stack must explicitly migrate its order and capabilities. No generic OpenFX binary host is claimed.

`colortransform.cpp` owns stable gamut/transfer IDs, official transfer equations, matrices and strict effect JSON. `Node::grade` evaluates Primary, then CST; the existing node Window and Mix blend this result. All transforms are per-Gaussian, before alpha compositing. An image-stage output transform remains separate future work. Scene encoding is never inferred. No effect is inserted when migrating a v1 project.

A separate binding-2 UBO holds 16 × 80-byte CST records, with precomputed gamut matrices and transfer IDs. The existing 14560-byte main UBO stays unchanged. CPU and GPU skip exact identity transforms, preserve signed/HDR values within the existing ±60000 working safety range, and use the same documented curves. Normal rendering adds no readback or per-Gaussian CPU conversion. `qsb` dependency files track the shared GLSL include.

Version 2 prevents old readers from silently ignoring the effect. Effect JSON declares type, version and Gaussian stage; malformed/unknown values fail before replacing the current project. History remains synchronous whole-document snapshots; a stable-ID graph and session-owned edit commands are still required before asynchronous graph/selection work, and are not claimed implemented here.


### Magic Mask prototype

See [MAGIC_MASK_PROTOTYPE.md](MAGIC_MASK_PROTOTYPE.md) for the verified boundary,
interchange format and reproducible commands. `selection.cpp` owns immutable
feature queries, contribution picking and the CPU alpha DAG. `viewport.cpp`
queries features asynchronously, cancels stale work and uploads only changed
selection planes. An additional 1616-byte uniform and RGBA32F weight texture
keep the existing grade uniform below the minimum GPU uniform-buffer limit.
The shader evaluates the same topological alpha graph before serial RGB grading;
selection never changes Gaussian opacity. Version 5 projects embed losslessly compressed float32 selections keyed by source SHA-256 and query signature. Matching snapshots render without a feature sidecar. Missing analysis and missing matching snapshots propagate an invalid
state through the DAG and closes the resulting grade, including inverted masks.
The alpha graph has stable IDs independent of node order and rejects cycles.

Positive/negative viewer strokes are collected on the UI thread and sampled/picked on a worker after release. A stroke commits as one document history transaction; reference camera/time/path are serialized for display. Snapshot payloads live outside document history to avoid copying millions of weights on each edit.

Local automatic analysis is initiated by the first stroke, never by an SSH service. `automatic_local.py` bootstraps a pinned isolated MPS runtime/model. `metal_renderer.py` uses frozen-geometry projection/tiling plus an arbitrary-channel Metal compositor and its exact feature-only adjoint; static and FreeTimeGS share it. Pending strokes retain node identity, selection snapshot, camera and timestamp, and are replayed after validated asynchronous field loading. Generation tokens invalidate cancelled/stale jobs. Results are cached by asset SHA and embedded into projects as before. The macOS package includes uv and Metal source/licenses; first use downloads only runtime dependencies and model weights.
