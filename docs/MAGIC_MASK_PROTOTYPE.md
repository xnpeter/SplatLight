# Magic Mask 原型：3DGS / FreeTimeGS

2026-10-20；分支 `codex/magic-mask-prototype`。开始前的工作保存于 `2e71387`。

## 当前结论

已经打通 **首次点选 → 本机 Metal 自动分析 → 应用保留的笔画 → 节点 alpha 布尔运算 → 原有调色渲染 → 工程保存**。首次使用由应用自动安装隔离的 PyTorch MPS 环境并下载 SAM 2.1 Small；无需用户选择解释器、权重或分析文件，不连接 GPU 服务器、不上传素材。普通浏览／已保存选区渲染仍无需启动 Python。

必须区分实现范围：

- **官方 SAGA 接入**：`import_saga.py` 导入官方保存的平滑 32 维特征 PLY 与自适应 `scale_gate.pt`，逐行验证位置、尺度、旋转、不透明度一致，拒绝点数变化或重排。导入格式与尺度门控契约有测试；本轮没有运行官方完整 SAGA 训练环境或复现论文成绩。
- **本轮静态实测**：独立编写的 SAGA 风格 gsplat 分析器，具有多视角 SAM 掩膜监督、尺度门控、空间邻域平滑、渲染特征亲和训练。采样和损失简化，明确标为 `SAGA-style gsplat prototype`，不冒充官方训练输出。
- **本轮动态实测**：参考 Split4D 的冻结 FreeTimeGS 几何、32 维逐高斯特征、时间顺序采样、生命周期邻接正则。明确标为 `Split4D-inspired prototype`。尚未实现 DINOv2 预热、论文完整损失和完整采样策略，也没有 SAM 视频实例 ID 跟踪。

这些差异保存在分析文件 provenance，界面也显示分析方法。主程序协议不依赖某个训练器，后续可替换分析后端。

## 直接体验

本工作区可以双击根目录的 `验证 Magic Mask.command` 打开动态示例；运行 `./验证\ Magic\ Mask.command static` 打开静态示例。原始机器可直接体验，新的仓库 checkout 需要自行生成旁车和素材。

本工作区的验证结果位于忽略 Git 的 `artifacts/magic-mask/`，不把数百 MB 特征、素材或模型权重提交到仓库。

- `artifacts/magic-mask/validation/cook-static.splatlight`：真实 Cook Spinach 在 t=3 秒导出的静态快照，141,905 个高斯。
- `artifacts/magic-mask/validation/cook-dynamic.splatlight`：原有 `cook_spinach_web_sh0_2m.ply`，1,844,948 个高斯，约 9.97 秒。
- `artifacts/magic-mask/ui-static/`、`ui-dynamic/`：原生界面截图、操作报告。
- `artifacts/magic-mask/validation/validation-dynamic/contact-sheet.png`：t=0、3、6、9.96 的原图／选区／调色对照。

```bash
./scripts/build.sh
./scripts/package-mac.sh
open -a "$PWD/dist/SplatLight.app" --args "$PWD/artifacts/magic-mask/validation/cook-dynamic.splatlight"
```

进入底部 **Magic Mask**：

1. 打开 PLY，进入 Magic Mask 后直接下笔。已有分析自动复用；新素材自动准备本机分析环境并计算，面板显示进度。笔画保留，计算完成自动应用；可取消／失败重试。
2. 选择一个节点，默认就是“＋ 加选笔”。在主体上单击或拖动画一笔，松开后计算；“− 减选笔”排除误选。Shift 临时加选，Ctrl / ⌘ 临时减选。
3. 改曝光、色轮或 CST，选区直接限制该节点的调色。`Shift+H` 检查有效 alpha。
4. 将节点右侧蓝色输出拖到另一节点左侧蓝色输入，出现蓝色虚线。在目标节点的 Magic Mask 面板选择布尔运算。
5. 用“仅输出选区”创建纯遮罩节点；目标调色节点可引用多个选区源。保存工程包含实际 float32 选区权重、笔画、提示、连接、运算与分析路径；一整笔支持一次撤销／重做。

Magic Mask 中不再有“浏览”模式。左键点选或画笔，右键旋转、中键平移、滚轮缩放；其他面板保持原相机操作。笔画在松开后按路径等距采样（最多 32 个），在工作线程拾取可见高斯，转成语义正负提示，不是直接覆盖像素的涂抹工具。笔画只在其来源相机和时间显示，选区本身仍跨视角／时间有效。当前提示对整段素材生效，提示时间用于记录来源，不是局部时间关键帧。

## 本机 Metal 分析实现

- SAM 2.1 Hiera Small 在 PyTorch MPS 上推理；未启用 CUDA connected-components 后处理。个别未实现的 PyTorch 算子允许 CPU 回退，核心高斯投影、合成、特征梯度与学习在 Apple GPU 上执行。
- `metal_renderer.py` 缓存冻结几何投影；投影、分块、SH 内核使用 MIT 授权的 metalsplat 固定提交（许可随应用打包）。SplatLight 新增任意通道特征合成与精确转置梯度 Metal 内核。训练只渲染抽样像素的 32 维特征，不反传几何。
- 静态保留 SAGA 风格尺度门控、邻域平滑；FreeTimeGS 按时间更新线性运动／时间透明度，保留生命周期邻接正则。没有把原论文完整 CUDA 训练器原样移植，仍是已有独立原型的本机后端。
- 在 Apple M1 Max、64 GB、macOS 15.6.1 实测：141,905 点静态，384×216、3 视角、350 步，约 **28.6 秒**；1,802,399 点 FreeTimeGS，12 时间×3 视角、450 步，约 **115.4 秒**。包括 SAM 分割与训练，不含首次依赖／模型下载；单样例测量，不是性能或精度保证。
- `automatic_local.py` 使用打包的 uv 管理独立 Python，依赖固定在 `requirements-metal.txt`，SAM 源码固定提交，官方权重 SHA-256 校验。环境、模型、分析缓存位于 macOS Application Support 的 SplatLight 目录，特征文件仍与素材 SHA-256／数量严格绑定。
- 首笔保存目标节点 UUID、选择快照、相机、时间和路径；最多暂存 32 笔。分析完成只回放仍存在、未被另行修改选区的节点。切换素材／清除／取消会使旧任务失效；进程组取消包含安装器子任务，失败保留笔画以便重试。
- 结果与既有 `.slfeatures` / v5 工程兼容；保存工程内嵌实际遮罩。尚有未完成分析的笔画时，保存会提示等待或取消，避免默默丢失。
- 当前应用导入器支持静态／FreeTimeGS 的 SH0 或完整 SH3 float32 PLY；其他封装格式仍需先实现导入器，不宣称所有高斯格式已支持。

本机数值验证：`python tools/magic_mask/test_metal_renderer.py`，独立 CPU 合成 oracle 对照 32 通道前向与梯度，同时验证采样／整图、动态位置／透明度、SH3。

## Alpha 定义

RGB 仍按串行节点顺序处理；alpha 按独立的无环图拓扑顺序求值，可以反向引用 RGB 顺序靠后的节点。稳定 UUID 避免重排后接错源；循环、悬空引用、重复连接均拒绝。

节点的局部选区 = Magic Mask × 本节点启用 Window 的并集。没有局部选区时，第一个 alpha 输入作为起始值；有局部选区时先取局部选区，再按连接顺序组合所有输入。无局部选区、无输入的节点默认 alpha=1。

| 运算 | 软权重定义 |
|---|---|
| 交集 | `min(a,b)` |
| 并集 | `max(a,b)` |
| 相减 | `max(a-b,0)` |
| 异或 | `abs(a-b)` |
| 相乘 | `a*b` |

最后进行节点反选，再乘原有节点 Key Output / mix 控制调色。节点 Enable 和“仅输出选区”控制颜色处理，**不会关闭作为其他节点输入的 alpha**。要改变下游选区，需要断开输入或编辑遮罩。右键蓝色输入可断开全部连接，也可在输入列表中逐个断开。

这是一套明确的原型运算规则，并未声称逐项复刻 Resolve 的内部数学。alpha 不改变高斯透明度、几何和排序。已保存选区与当前查询一致时无需分析文件；没有匹配的已保存结果且分析缺失、查询未完成或特征不匹配时，依赖它的整条 alpha 分支关闭；反选也不会让缺失分析变成全画面调色。

## 数据和后端

`.slfeatures` 文件布局：

1. 8 字节 ASCII `SLFEAT01`。
2. 4 字节 little-endian 无符号 JSON 字节长度；上限 1 MiB。
3. UTF-8 JSON：`id`, `asset_sha256`, `count`, `dimensions`, `dynamic`, `gate_count`, `method` 以及 provenance。
4. 原始 PLY 顺序的 float32 little-endian `features[N,D]`。
5. float32 `support[N]`（有效监督覆盖标记，非像素羽化／置信度概率）。
6. 可选 float32 `scale_gates[G,D]`，在归一化尺度 [0,1] 等间距采样。

主程序要求 SHA-256、点数、动态属性完全匹配，检查负载长度、非有限数、维数和门控范围。查询在工作线程运行，新提示取消旧任务。仅上传变化后的逐高斯选择权重；改颜色和播放时间不重跑特征查询。GPU 在原有窗口和 CST 后续流程中使用权重，保持 RGB 浮点处理。

工程版本升为 **5**；旧版 1–4 可以读取。选区权重以 zlib 压缩的 little-endian float32 内嵌在工程中，不损失软边精度；通过原始素材 SHA-256、点数和查询签名校验。无需外部分析即可恢复已保存的选区／调色；继续画笔或修改相似度仍需原分析。分析文件通过相对路径引用。原始 PLY 仍为外部素材，不嵌入工程。首次保存旧工程会计算并嵌入结果。PLY 输出目前仍只支持全局调色；带选区／alpha 图时阻止烘焙，避免默默漏掉选区。请保存工程。

### 官方 SAGA 导入

在官方环境完成训练后，使用其保存的平滑特征 PLY，不要自行按最近点重排。这里支持默认的自适应 `Linear(1,32) + Sigmoid` 门控；固定维数门控训练需要另外的导出器。

```bash
python tools/magic_mask/import_saga.py \
  --ply exact_original_3dgs.ply \
  --features /path/to/contrastive_feature_point_cloud.ply \
  --scale-gate /path/to/scale_gate.pt \
  --output scene.slfeatures
```

已核对官方仓库提交 `2d4c5d77c857c956d747e4775d3d72c4ec5dfe16` 的保存格式。仓库顶层为 Apache-2.0，但部分继承文件和 rasterizer 有单独许可头；本原型未复制或分发这些 CUDA 实现。生产分发应按实际采用的依赖逐项确认。

### 可选的独立 CUDA 分析 CLI（旧后端保留）

在隔离的 NVIDIA/CUDA Python 环境安装匹配的 torch/torchvision，再安装 `tools/magic_mask/requirements.txt`。本轮使用 L40、torch 2.10.0+cu128、gsplat 1.5.3，SAM 2.1 Hiera Small。这只是旧 CLI 的复测环境；Mac 界面现在使用下述本机 Metal 后端。

```bash
python tools/magic_mask/analyze.py \
  --ply scene.ply --camera camera.json --method saga \
  --sam-checkpoint sam_vit_b_01ec64.pth --output scene.slfeatures

python tools/magic_mask/analyze.py \
  --ply dynamic.ply --camera camera.json --method split4d \
  --sam-kind sam2 --sam-checkpoint sam2.1_hiera_small.pt \
  --frames 16 --views 3 --start 0 --end 10 --steps 1000 \
  --output dynamic.slfeatures
```

`camera.json` 为 `{ "eye": [x,y,z], "target": [x,y,z], "up": [x,y,z], "fov": 50 }`。没有显式相机时读取 `.4dv.json` 的 `view`。动态片段必须提供结束时间或 `clip_seconds`，不从高斯寿命范围猜片长。默认围绕给定相机小角度采样 3 个视角，不承诺补全从未观察过的背面。

分析器缓存渲染图片和 SAM 掩膜，可肉眼检查；缓存 manifest 绑定源 SHA、相机、时间、分辨率和分割器权重。支持 SH0 / 完整 SH3 的监督渲染；实际训练只优化特征和静态尺度门控，不修改 PLY。输出原子替换，失败／取消不会发布半截特征文件。

Mac 界面的自动分析不会调用 CUDA。CLI 可增加 `--device mps --sam-kind sam2` 使用相同本机路径。

## 已执行的验证

### 原生端

- 启用现有 `SPLATLIGHT_BUILD_SH3_EXPERIMENT=ON` 配置时 14 项 CTest 全部通过（默认关闭实验工具时为 13 项）：原有 12 项，以及 selection 核心测试、真实 Metal GPU 对照测试。
- GPU 测试覆盖五种布尔运算、软权重、反选、Window 组合、缺失分析传播、后生高斯；与 CPU 求值烘入源颜色后的画面对照，像素通道误差不超过 1/255。
- 原有完整 GUI smoke 在 1,844,948 高斯 Cook 素材通过：CST、示波器、Window、跟踪、保存重开、撤销等未回归。
- 静态与动态两轮新 UI smoke 均通过；动态本次点选 24 ms、特征查询 46 ms（单场景单次测量，非性能保证）。使用实际鼠标事件验证点选与蓝色端口拖线；验证加减选、撤销／重做、拒绝循环、复制节点 ID、删除连线、重开路径。
- Python 测试验证文件身份与坏输入拒绝、官方 SAGA 格式与门控导入、生命周期交接和外观门限、相机轴向。

完整机器可读结果保存在 [MAGIC_MASK_VALIDATION.json](MAGIC_MASK_VALIDATION.json)。

复测命令：

```bash
cmake -S . -B build/app -DSPLATLIGHT_BUILD_SH3_EXPERIMENT=ON
./scripts/build.sh
python3 tools/magic_mask/test_field.py
# 下列两项使用分析环境的 Python（需要 scipy / torch）
python tools/magic_mask/test_lifetime.py
python tools/magic_mask/test_import_saga.py
build/app/SplatLight.app/Contents/MacOS/SplatLight \
  artifacts/magic-mask/validation/cook-static.splatlight \
  --selection-smoke-test artifacts/magic-mask/ui-static
```

### 实际素材

静态：由真实动态素材在 t=3 导出的 **141,905 点静态 PLY**，350 次更新、384×216、3 视角。动态：**1,844,948 点完整片段**，450 次更新、384×216、12 时间点×3 视角。两者同用 SAM2.1 自动掩膜；这是小分辨率功能验证，不是生产质量配置或官方 SAGA / Split4D 性能复现。

动态从 t=0 的人物点选查询整段特征，在 t=9.96 时选中且存活的 3,347 个高斯中，3,312 个在初始帧不可见。选区渲染总权重约 8,497；只保留首帧可见高斯 ID 的对照约 544。这个量只说明选区跨越了高斯生命周期，**不是 IoU 或准确率**。

也运行了同配置取消生命周期正则的消融：末帧总权重约 8,570，人物选区外观差异较小。该单人物片段上的重叠寿命和多时刻掩膜监督已经提供很强的联系，因此本轮不能证明邻接正则带来明显提升。还需要无重叠寿命、长遮挡和多人交叉素材验证它的价值。

已观察到人物主体选择可以跨时间使用、调色能局限于主体；边缘、手和灶台接触处仍有散点／少量泄漏。SAM 生成的训练掩膜没有被当作独立真值，未声称得到人工标注 IoU。

## 下一阶段

1. 加入独立静态数据和人工标注的多主体动态素材，验证衣服／皮肤等部件粒度、长遮挡重现及身份切换。
2. 对比官方 SAGA 导入结果与当前静态分析器；动态加入 DINO 预热和更可靠的轨迹／可见性门限，做明确消融。
3. 增加补充视角／时段分析、时间局部修正、空间边缘精修。当前“过渡”是特征相似度过渡，不是像素级羽化或 matting。
4. 处理千万点资产的特征压缩、增量查询、纹理内存上限和大规模时序训练；目前真实验证到约 184 万点。

毛发、半透明物体以及跨多个物体边界的大高斯仍受表示能力限制。单一逐高斯权重不能表达一个 footprint 内任意像素级选区，不能只靠替换 SAM 版本解决。

## 正负笔画与工程内选区验证

本轮新增真实鼠标按下／移动／释放测试：正笔画、负笔画、整笔撤销／重做，以及工程内权重在无分析时恢复。静态与动态报告分别在 `artifacts/magic-mask/strokes-static/` 和 `strokes-dynamic/`。单元测试覆盖权重精确 float32 往返、错误素材／过期查询／损坏数据拒绝。Metal 测试增加两个无分析恢复用例，对比 CPU 调色结果。

“素材分析”保留为可折叠的高级导入工具，导入的是特征数据，不是用户选区。普通下笔不需要展开它。本机自动训练已经接入，尚未实现 Resolve 所有的跟踪／形态学修整控件。

重新启动独立原生渲染进程，以动态工程中的选区（分析路径故意指向不存在的文件）与重新加载分析计算的选区对比：12 个时间点、1920×1080 RGB 图像的最大像素差均为 0。报告：`artifacts/magic-mask/restore-dynamic/comparison.json`。更新后的本机示例工程已包含选区权重（静态约 28 KB、动态约 189 KB，大小依选区复杂度变化）。

### 优化布局的严格分析转接

普通启动器打开的是 `_opt.ply`，与示例分析的原始 PLY 顺序／数量不同，不能直接复用原分析。`tools/magic_mask/rebind_layout.py` 支持完整顶点记录逐字节相同的子集／排列，拒绝修改过的顶点和歧义重复记录；输出新身份与目标文件 SHA-256，记录来源。不是最近邻或位置近似匹配。本机已为 `cook_spinach_web_sh0_2m_opt.ply` 生成同名 `.ply.slfeatures` 并在当前用户窗口导入。现在打开 PLY 或缺少分析引用的工程，会自动发现同目录的 `素材.ply.slfeatures` 或 `素材.slfeatures`，通过原有 SHA-256 等校验后加载。新素材没有旁车或本机缓存时，首次下笔自动启动 Metal 分析。

### 触控板点选与就绪状态修复

触控板单击（按下后松开）和鼠标单击走同一条选取路径，无需拖动。已有分析随单独打开 PLY 自动加载，载入中／失败在面板显示；画笔不再因缺少分析禁用，笔画会排队等待本机分析。选区叠加按钮显示当前开关，与 Shift+H 和 Window 面板同步；成功点选保持原型自动开启叠加的行为，因此再按一次 Shift+H 会关闭。`artifacts/magic-mask/autoload-ui/selection-ui.json` 验证优化后 1,802,399 个高斯的自动加载、物理单击、笔画、叠加按钮与 Shift+H 均通过。

### 本机端到端验证（2026-10-20）

新增 `--selection-auto-smoke-test`：以没有特征文件的新素材从真实鼠标按下／释放开始，验证自动建立本机环境、分析完成后应用首笔、加减笔画、alpha 连线、Shift+H、撤销、保存及无分析恢复。静态 `local-auto/ui-static-v2` 与完整安装包的动态 `local-auto/ui-packaged-dynamic` 均通过；同时验证切换节点／时间后仍回放到原节点／时间，选区被另行清除时丢弃旧笔画，取消清空待处理笔画。12 项 Python 测试、14 项 CTest 通过。报告汇入 `MAGIC_MASK_VALIDATION.json`。GUI smoke 应串行运行，否则窗口失活会导致快捷键测试假失败。

最终安装包 `local-auto/ui-packaged-final` 再次通过首笔自动分析、后台 Window 跟踪期间延迟回放等测试；执行分析后 `codesign --verify --deep --strict` 通过。运行器禁止 Python 向签名应用包写入字节码缓存，下载模型和运行时仍保留在 Application Support。
