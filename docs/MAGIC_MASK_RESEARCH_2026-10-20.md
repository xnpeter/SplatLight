# SplatLight 智能选区调研：静态 3DGS 与 FreeTimeGS

调研日期：2026-10-20。范围是现有高斯资产上的对象选区与局部调色。本文依据论文、官方项目页、公开仓库及本地代码阅读；没有运行模型或测量 SplatLight 上的分割质量、速度。下文“建议”是工程判断，不是论文复现实验结论。

## 结论与选型

两种资产可以共用用户交互、选区资产、节点接口和调色渲染路径。区别放在后台的多视角融合与时间传播中。未找到一个已经产品化、可直接嵌入当前 Qt/Metal 应用、同时适配静态 3DGS 与 FreeTimeGS 的完整 SDK，也没有统一基准能证明某方案在这两个任务上全面最好。

建议采用两层能力：

- 即时选择：预训练 SAM 图像/视频模型 + 可见贡献加权的 2D→Gaussian 映射 + 用户修正。3D 和 FreeTimeGS 首帧都走这条链路；FreeTimeGS 再沿时间建立证据、传播身份。
- 可选后台预分析：静态资产参考 SAGA 特征学习；FreeTimeGS 优先研究 Split4D 的 Freetime FeatureGS 与跨生命周期特征衔接。预分析结果用于加快选择、改善补全，不改变用户的操作方式。

二维模型应可替换：SAM 2.1 作为工程基线，SAM 3.1 作为必须对比的较新候选，按点选质量、延迟、内存、平台和分发条件选择。SAM 3.1 的多目标跟踪改进不等于解决三维一致性或 FreeTimeGS 身份问题。[SAM 2](https://github.com/facebookresearch/sam2)、[SAM 3](https://github.com/facebookresearch/sam3)、[SAM 3.1 发布说明](https://github.com/facebookresearch/sam3/blob/main/RELEASE_SAM3p1.md)。

## 现有方案与可用程度

| 方案 | 核心能力 | 对本项目的价值与限制 |
|---|---|---|
| [SAGA / Segment Any 3D Gaussians](https://github.com/Jumpat/SegAnyGAussians)，AAAI 2025 | SAM 掩膜监督高斯亲和特征，支持尺度与交互选取 | 有训练、GUI、逐高斯二值选区输出；适合作为静态 3DGS 可复现基线。需要每场景特征预处理；毫秒级选择不包含预处理时间 |
| [Gaussian Grouping](https://github.com/lkeab/gaussian-grouping)，ECCV 2024 | 实例编码、多视角分组、编辑 | 有公开训练与编辑流程；更适合离线语义化资产，不是任意导入 PLY 后即可使用的完整 Magic Mask |
| [FlashSplat](https://github.com/florinshen/FlashSplat)，ECCV 2024 | 利用 alpha 合成贡献，将一致的 2D 标签快速映射到高斯 | 最值得做第一轮复现的直接映射基线之一。有代码，但安装说明和若干功能仍在 TODO；不负责保证所有输入掩膜身份一致 |
| [GaussianCut](https://github.com/umangi-jain/gaussiancut)，NeurIPS 2024 | 多视角掩膜结合高斯图割 | 可在已有 3DGS 上工作，有代码；适合与贡献投票比较空间清理质量、额外耗时和内存 |
| [iSegMan](https://github.com/Zhao-Yian/iSegMan)，CVPR 2025 | 极线引导交互传播、可见性投票 | 算法与编辑器需求接近；核查时官方仓库只有 README、assets 等，仍写 code will be released soon，不能当现成库 |
| [ArtisanGS](https://research.nvidia.com/labs/sil/projects/ArtisanGS/)，2026 | AI 与手工协作、2D 与 3D 选区修正 | 很适合借鉴交互和补选设计。核查的项目页没有提供可确认的公开实现入口 |
| [B³-Seg](https://openaccess.thecvf.com/content/CVPR2026/papers/Kamata_B3-Seg_Camera-Free_Training-Free_3DGS_Segmentation_via_Analytic_EIG_and_Beta-Bernoulli_CVPR_2026_paper.pdf)，CVPR 2026 | 不依赖训练相机集，主动选视角、累计概率证据 | 值得借鉴裸 PLY 的观察规划和置信度设计；论文把动态场景扩展留作后续工作，不是 FreeTimeGS 已验证方案 |
| [SA4D](https://jsxzs.github.io/sa4d/)，2024 | 时间身份特征场处理高斯漂移 | 是重要概念先例，但采用 canonical/deformation 路线；[官方仓库](https://github.com/jsxzs/SA4D)核查时仍未提供完整可运行流程 |
| [TRASE](https://github.com/yunjinli/TRASE)，3DV 2026 | 用逐图 SAM 掩膜学习 4D 特征，不要求跟踪标签 | 已发布训练、GUI、渲染、评估和 Docker，适合 4D 对照实验；其 Deformable-3DGS 表示不是 FreeTimeGS，需适配 |
| [Split4D](https://arxiv.org/html/2512.22745v1)，TOG / SIGGRAPH Asia 2025 | Freetime FeatureGS、流式特征学习 | 本次查到与 FreeTimeGS 最直接相关的分割研究；未确认公开实现，不能直接承诺接入 |

Click-Gaussian 的两级特征也值得参考，但项目页的约 10 ms/click 是训练后查询；不能与导入一个新资产到第一次可用选择的耗时直接比较。[项目页](https://seokhunchoi.github.io/Click-Gaussian/)。

质量前沿还包括 [COB-GS](https://arxiv.org/abs/2503.19443)、[Trace3D](https://github.com/trace-3d/Trace3D) 和 [BEA-GS](https://arxiv.org/html/2605.09662v1)：它们涉及边界高斯拆分、剔除或几何优化。BEA-GS 的主要实现以 2DGS 为基础。这些结果不能直接解释为“冻结任意 3DGS / FreeTimeGS 资产也有同等效果”，更适合作为可选资产精修方向。

2026 年的 [Intrinsic-GS](https://github.com/KurbanIntelligenceLab/intrinsic-gs) 从几何、外观和运动等内部信息构图，提供无掩膜分组思路；当前仍是预印本，自动分组也未必符合用户指定的衣服、皮肤、局部部件粒度，不建议作为唯一选区后端。

## FreeTimeGS 的特殊性与 Split4D 的启示

FreeTimeGS 允许高斯分布在任意时间、位置，带局部线性运动和时间不透明度窗口。原始表示不提供永久物体身份。[FreeTimeGS 原始项目](https://zju3dv.github.io/freetimegs/)。

本项目 shader 使用 `p(t)=p0+v*(t-t0)` 与时间高斯衰减；静态素材由零速度、极长时间尺度统一进入渲染。源高斯编号可以稳定，但它不是物体编号。初始帧选中的高斯消失后，同一件衣服可能由另一批高斯承担。

需要区分两件事：固定“首帧高斯集合”一般无法覆盖整段对象；如果预先为整段所有高斯建立了可靠身份，固定逐高斯标签仍然可能有效。只有存在身份冲突、漂移或时间局部修正时才必须使用时变权重。因此接口统一为 `Mask(selection, gaussian, time)`，实现允许静态权重和时变残差并存，避免无条件建立全片逐帧稠密表。

Split4D 保持预训练 4D 重建固定，学习 32 维实例特征，按时间流式采样；还对即将消失与下一时刻匹配的高斯施加特征一致性。论文报告 RTX 4090 上约 30 分钟/场景的特征学习，不能理解成即时选择延迟。其 Neural3DV mIoU 为 0.801，对比 SA4D 的 0.668；这是作者协议内结果，评估掩膜借助 SAM2/Grounded-SAM-2 生成，不能外推为本工具效果。该研究支持“给既有 FreeTimeGS 增加分割侧信息”的可行性；对 Vanilla 导出资产的适配仍待验证。[论文](https://arxiv.org/html/2512.22745v1)。

## 统一的用户体验

| 用户动作 | 静态 3DGS | FreeTimeGS |
|---|---|---|
| 点选、框选、正负笔刷 | 当前视图预览，然后融合其他视角证据 | 当前时间同样预览，再补充其他视角和时间证据 |
| 转相机、补选、减选 | 修正同一个选区 | 修正同一个选区在当前时刻的证据，按可靠性传播 |
| 点击“完善选区” | 补充看不到的面、清理误选 | 执行同样空间补全，并覆盖视频时间范围 |
| 播放、拖动时间轴 | 对象选区保持 | 显示缓存结果与分析覆盖情况；低置信区段可补笔 |
| 调色、反选、羽化、与 Window 组合 | 共用节点行为 | 共用节点行为 |
| 撤销、保存、重开 | 恢复选区及修正 | 恢复选区、时间范围及修正 |

两类素材都不要求用户选择算法。动态素材自然多出“向前、向后、全片”的分析范围；静态素材不显示无意义的时间跟踪按钮。选择语义默认是物体/部件，笔刷默认仅影响可见贡献，另设明确的穿透选择模式。

交互应先显示当前观察的预览，再后台完善。未分析或被遮挡的区域应保留“未知”，不要直接当成未选中。用户负提示优先，任何后台优化都必须保留人工纠正。多视角视频的跟踪 ID 需要通过三维重叠与用户锚点合并；不能把不同相机恰好相同的数字 ID 当成同一对象。

## 推荐实现链路（工程设计）

1. 从未受创意调色影响的场景渲染稳定的模型输入图，使用固定的显示映射；保留相机、时间、资产版本及渲染过滤参数。原始视频与标定存在时可用于高质量监督；只有 PLY 时使用有效观察范围内的渲染视图，承认重建缺失的信息不能恢复。
2. SAM 图像预测器处理点击/框/笔刷提示；视频预测器用于固定观察相机下的时间传播。避免让相机与时间同时大幅变化，把视角关联和时间跟踪分开处理。
3. 通过实际像素贡献提升到高斯：前向合成顺序下，贡献为 `a_i(pixel)*product(1-a_j(pixel))`，其中包含 footprint、基础 opacity 和 FreeTimeGS 时间衰减。分别累计选中、未选中证据，并保存可见支持量。遮挡后没有贡献的高斯保持未知。单一 nearest-ID/depth buffer 可以帮助拾取，不能替代完整贡献分配。
4. 静态场景做多视角证据融合、局部连通约束及人工修正。可比较 FlashSplat 风格投票与 GaussianCut 风格图优化，必要时主动选择信息量大的视角。
5. FreeTimeGS 在每个时刻执行相同的提升，再使用视频对象关联、同时刻跨视角验证、运动预测及出生/消失邻接构建时间联系。单纯最近邻或速度一致性在手与锅、两个人交叉时会串对象，需要外观和掩膜共同约束，低置信时停止传播并允许补笔。
6. 后台预分析可比较逐对象掩膜传播与 Split4D 风格特征学习。两者通过同一选区接口输出，不让用户迁移工作流。

贡献累计需要新增 GPU 工作，并非当前颜色 render target 自带。当前 Qt/QRhi 后向 alpha 合成可保留用于预览；分析通道需要明确的贡献计算、遮挡顺序和结果归约方案，先以小规模正确性参考验证，再做 Metal/D3D 优化。

## 与 SplatLight 的接入边界

本地代码证据：`src/model.h` 定义 Scene/Splat/Node/Document；`shaders/splat.vert` 按源 `splatIndex` 读取数据并在合成前逐高斯调色；`docs/ROADMAP.md` 已提出独立 selection asset 与 `Mask(g,t)`。

- 新增独立 SelectionAsset，包含稳定 UUID、资产指纹、源高斯映射、提示观察、人工修正、分析覆盖区间、版本和缓存。节点引用 Selection UUID，不以节点数组下标或排序后的绘制序号作为持久标识。
- 后台任务提交时核对 asset、selection、revision，切片写入临时结果；取消或过期任务不覆盖用户的新编辑。缓存采用不可变分块，撤销不复制整套特征。
- 调色权重 `w=selectionWeight*windowWeight*nodeMix`；选区不修改 Gaussian opacity。选择置信度、用户羽化和调色混合强度是三个不同概念。
- 输入模型时使用稳定的基准画面；否则用户改变色相可能改变模型重新识别结果，形成反馈。
- 着色器通过源高斯索引读取选区纹理/缓冲。稠密权重不放进现有节点 uniform。CPU evaluate、GPU、预览和导出必须共享选区时间语义。
- 若 1500 万高斯每个保存 32 维 FP16 特征，仅特征为约 960 MB；单个 FP16 权重表约 30 MB。训练特征可留在后台，交互端缓存选择结果；不必随每个项目完整复制特征。
- 固定逐高斯权重且与时间无关时，局部烘焙存在实现可能；时间变化权重和非线性 SH3 调色仍受导出表达能力限制，不能把某一帧的结果冒充整片效果。

## 边界质量与可行性分级

静态物体、人物主体、衣服等大区域：适合作为首版目标。FreeTimeGS 的同类对象跨时间选择：可行但需要时间分析与纠正机制。头发、薄片、手指接触、半透明物体、强遮挡和高速交互：高风险测试项。

一个高斯可能同时贡献到衣服和背景，单一高斯权重无法表达其 footprint 内任意像素级边界。更强 SAM 不能消除这一表示限制。高级选项可采用边界高斯精修或屏幕空间补充遮罩，后者必须明确其视角依赖性。前期只做选区与调色，几何精修应生成新资产版本。

## 平台与代码复用

当前应用为 C++/Qt/QRhi，Mac 走 Metal。上述多数研究代码使用 PyTorch/CUDA，不能直接链接成一个 Mac 原生模块。建议先使用独立推理/预处理进程，协议固定输入图、提示、相机和输出掩膜；主程序继续完成可视化与调色。原型可使用 NVIDIA 工作站运行后台，随后单独验证 Apple Silicon 本地后端与打包体验。

SAM 2 官方模型、训练和 demo 代码采用 Apache 2.0；SAM 3 使用单独的 SAM License，并要求申请权重访问。FlashSplat 仓库的 LICENSE 明确限研究/评估用途，不能视为可直接商用的宽松库。其他研究仓库即使顶层是 MIT/Apache，也要逐项看继承文件与 CUDA 子模块。优先自行实现通用选区接口与贡献计算；具体依赖在确定版本后核对分发条件。[SAM 2 许可说明](https://github.com/facebookresearch/sam2#license)、[SAM 3 LICENSE](https://github.com/facebookresearch/sam3/blob/main/LICENSE)、[FlashSplat LICENSE](https://github.com/florinshen/FlashSplat/blob/master/LICENSE.md)。

## 原型验证顺序

1. 同一套点选/正负笔刷，完成静态 3DGS 与 FreeTimeGS 单时刻的选区、调色、撤销和重开。用遮挡合成场景验证贡献映射，确认背景不会因中心投影被穿透选中。
2. 对静态资产做多视角留出验证。比较贡献投票、图优化与离线特征基线；记录首次响应、补全耗时、GPU 内存和实际人工修正次数。
3. 对 FreeTimeGS 先跑有出生/消失与遮挡的短片段，再覆盖完整素材。固定首帧编号作为失败对照；比较视频掩膜提升、带时间邻接的传播及离线特征方案。
4. 验证从未提示过的视角/时间、对象短暂消失后重现、多人交叉、手与道具接触、衣服与皮肤的部件粒度。SAM 生成的评估掩膜不能充当独立人工真值。
5. 指标同时包含 IoU、边界误差、时间闪烁、身份切换、调色泄漏、修正次数、等待时间和显存。论文榜单只作为基线参考，最终按我们的素材和交互任务选择。

原型成功标准是两种资产都能用相同操作形成可纠正、可保存、能跨视角使用的对象选区；FreeTimeGS 还须跨越多批高斯生命周期。实际耗时和可承诺质量要由上述实验给出。
