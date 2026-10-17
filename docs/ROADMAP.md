# 4DGS 调色系统：架构决策与分阶段路线

需求来源：[飞书《4DGS测试》内调色看板](https://my.feishu.cn/wiki/YleUwwjPYih9W3kUXVgc3Utfn3f)。2026-10-13 读取调色表 `tbla0jr3fZENzWLd` revision 48 全部 13 条记录，`has_more=false`。六条已完成、六条未开始、一条无任务名的进行中记录。下表只列具名待办；云端状态本轮未改。

## 架构判断

现有 C++/Qt/Metal 基础可保留。GPU 排序、时间索引和异步示波器无需因新功能重新实现。当前 `Document.nodes` 是串行列表，节点只有 Primary 一种含义，颜色在每个高斯上处理；UI 连线不构成可执行节点图。这不足以直接承载看板中的 CST、并行分支、智能选区和多种静态资产。

先分离工程格式、编辑事务、渲染参数等边界，再通过具体功能推进模型升级。不提前引入通用插件系统、完整 RenderGraph、多素材时间线或分布式任务调度器。

## 需求与依赖

| 看板任务 | 当前事实 | 必要边界／实施顺序 |
|---|---|---|
| 色彩管理系统（CST 节点，不做全局色管） | 源 RGB 编码未知，Primary 是既有数学定义 | 稳定节点 ID、节点类型、版本迁移；显式输入／输出原色和传递函数；CPU/GPU 一致性 |
| 示波器改进 | 已有五种类型、各格独立菜单和标题；尚无浮动面板，样式需改 | 独立 ScopesPanel 的 dock/float 生命周期，共享一次统计；圆形矢量网格、连续直方图展示 |
| 对比度等参数交互修正 | 拖动和单次撤销已有 | 明确控件 UI 默认值、标签与数值靠近、双击复位及撤销测试；本阶段交付 |
| 静态 3DGS：PLY/SOG/LCC2 | 静态 SH0 / SH3 PLY 已支持；SH1/2 与新容器未支持 | 分开解码格式、运动模型、SH 阶数和驻留／LOD 能力；不得静默丢弃 SH |
| Magic Mask 式选区 | 当前仅几何 Window 与三维跟踪 | 独立 selection asset 与 Mask(g,t) 权重；资产身份、时间语义、取消与过期防护；先小样研究 |
| 并行节点、alpha式选区与 Window 组合 | 仅串行；多个 Window 当前取 max 并集 | Color/Mask 类型连接、图验证、执行计划、明确的混合器和软选区运算；再接 AI 权重 |

## 第一阶段：建立边界并交付一个小功能

本阶段实现：

- `ProjectCodec` 统一 `.splatlight` 外壳、版本、颜色模型、相对素材路径和原子写入。版本仍为 1，颜色模型仍为 `training-rgb-sh0`。缺少颜色标签按旧版解释；显式未知标签拒绝打开，不偷偷换公式。旧工程 fixture 验证颜色不变。
- 素材加载请求携带自己的已解码工程，去掉 `MainWindow.pendingProject` 可变 JSON 中转；解析、素材加载失败不替换当前文档。
- `packRenderParameters()` 从 Viewport 分离，GPU ABI 用大小／offset 断言锁定。渲染入口拒绝超限节点、Window 或非法选择，避免未来编辑入口绕过 UI 上限导致越界写入。
- Primaries 名称／数值紧邻；默认值使用 UI 单位；双击复位复用编辑事务，保持一次撤销。未声明默认值的 Window 控件不擅自重置变换。

旧颜色与 shader 公式、16 节点／8 Window 上限、保存格式、串行执行保持原义。这里只把边界做实，**不表示节点图、CST、智能选区已完成**。

验证：10 项 CTest 在真实 Metal 环境全部通过；新增纯 CPU GPU 参数检查 308 项。`artifacts/foundation-stage1-ui/smoke.json` 验证保存／重开、参数复位一次撤销、节点事务、Window 和跟踪取消／过期场景均通过。旧工程 fixture 来自此前版本的实际 smoke 输出。

`artifacts/foundation-stage1-parity.json` 的真实 Metal 对照也通过：70 组调色、197 组 Window 遮罩、7 个完整场景排序对照，以及异步缩略图。此验证证明参数打包提取后的 CPU/GPU 结果一致，不是与达芬奇私有公式逐像素匹配。

## 第二阶段：节点身份、编辑边界与 CST

1. 为 Node/Window 引入文档内稳定 ID，选择状态与处理顺序分开。复制节点分配新 ID，旧项目通过明确迁移获得 ID；未知新节点类型必须报错。
2. 引入 `Primary` 与 `CST` 类型及对应参数，仍串行执行。将编辑事务、历史保存点和内容变更从 MainWindow 收敛到具体 session 操作，避免每个回调自行管理 revision/history/dirty。不急于改成通用命令框架。
3. CST 分别表示 primaries、white point、transfer。`Linear` 不是完整色域；`Log` 不是某个具体公式；BT.709 源 OETF 与 gamma 2.4/BT.1886 显示解释需不同选项。旧训练 RGB 不自动当成 sRGB 或 Linear，也不自动插入节点。
4. 用户明确需要常见 ARRI LogC3/LogC4、Sony S-Log3/S-Gamut3.Cine、Canon C-Log 组合，并强调 Z CAM Z-Log/Z-Log2 阵列输入。逐项核对官方曲线、矩阵、版本与负值策略，不把机型／曲线差异合成含糊预设。
5. 明确区分纯编码转换、tone mapping、gamut mapping。CST 是否允许局部选区与部分混合需要明示：混合两种编码的数值属于额外创意运算，不能假装仍是标准转换。
6. CPU 参考、GPU 输出和工程迁移同时验证；暗部、负值、超 1、高光、往返及官方采样点纳入 fixture。

当前 uniform 为 14560 字节，接近 16 KiB 兼容预算。加类型前评估紧凑参数／独立资源布局，不能只提高 `MaxNodes` 或一直向 NodeGPU 塞字段。持久模型不应受 GPU 字节布局绑定。

必须区分节点的处理阶段：当前逐高斯颜色变换发生在 alpha 混合前，非线性 CST 与混合顺序不能互换。输入解码节点可作用于高斯颜色；最终显示编码或邻域处理若要求对合成图像执行，应成为明确的图像阶段。界面仍可采用节点工作流，不因此强迫引入全局色彩管理。首个 CST 的阶段与导出能力必须在实现时写清，不能把合成前数值转换宣传成与达芬奇最终像素转换等价。

### Z CAM 资料核实与实现边界

2026-10-13 核实[官方资源页](https://www.z-cam.com/resources/)、[ACES 参考包](https://www.z-cam.com/wp-content/uploads/2019/08/zlog2_color.zip)和 [Resolve DCTL 包](https://www.z-cam.com/wp-content/uploads/2019/11/Z-CAM_Zlog2_to_acesap0_resolve.zip)：Z-Log2 参考使用 4096 点 1D LUT，再乘增益及到 AP0/AP1 的矩阵。逐通道查表加矩阵适合 GPU；AP0 可作为数学中间空间，不要求全局 ACES 工程。

官方 Nuke 示例增益 7.416，Resolve DCTL 增益 8×3.7=29.6，后者注释允许按实际要求调整；相差约两档。应明确采用的参考版本并用实际阵列的灰卡、曝光阶梯确认，不能任选其一声称唯一标准标定。2019 LUT 定义域为 0…1，低端有重复零值，无法严格逆恢复；负值／超范围外推也需明确策略。官网当前单独曲线与旧包的逐点版本比对尚未完成。

Z-Log、Z-Log2、Z-Log2Cine 不自动合并。官方 [E2 文档](https://github.com/imaginevision/Z-Camera-Doc/blob/master/E2/intro.md)明确 Z-Log2Cine 有机型／高光差异。官网包未发现明确重分发许可；内置其文件前需核实，不套用其他 ACES 仓库的许可。当前阶段仅研究，未把 LUT 加入产品。

最关键的输入是**训练图像实际编码**：相机拍 Z-Log2，但若提帧／训练前已转 709 或 linear，不能按拍摄格式再转换一次。后续需确认阵列机型、固件、Picture Profile、WDR、码值范围与预处理链路。

### 第二阶段首批交付：CST 内置效果（2026-10-15）

根据用户新增的 Resolve FX 参考截图，本批采用普通节点挂载可选 CST 效果，而不是将 Primary 与 CST 设为互斥节点类型。效果库可搜索、双击添加、拖到目标节点，参数面板提供输入／输出色域与传递函数、CAT02 白点适配、启停、复位与移除。每节点一个 CST；多次转换可串联节点。此功能不等于通用第三方 OpenFX 插件宿主。

完成严格效果 schema、版本 2 工程外壳及版本 1 无效果迁移；保存、撤销、复制粘贴均包含效果。源颜色仍未知，不自动新增转换。原 14560 字节主 uniform 保留，新 CST 使用独立 1280 字节 uniform。解析后矩阵在 CPU 参数打包时生成，实际逐高斯转换留在 GPU，无新增渲染读回。

具体曲线／色域、参考来源和负值／HDR 策略见 [COLOR_TRANSFORM.md](COLOR_TRANSFORM.md)。常用 ARRI／Sony／Canon 曲线及 Rec.709、sRGB、Rec.2020、ACES 已实现；Z CAM 仍待官方 LUT 版本／标定与分发方式确认。当前 CST 在 Primaries 后、Window／Mix 前，作用于合成前的高斯颜色。Tone mapping、gamut mapping、图像阶段输出转换未实现。

验证：11 项 CTest 全部通过，其中 CST 数学参考 896 项检查、渲染参数 448 项检查；真实 Metal 完整回归通过 197 个 Window 遮罩与 7 组排序场景，对所有输入／输出曲线、极端值、效果启停、节点混合等追加的 169 组调色对照全部通过。`artifacts/cst-effects-ui/smoke.json` 的效果拖放、错误粘贴拒绝、保存／重开、撤销与原有 Tracker 流程均通过；界面截图为 `00-cst-effects.png`。GPU 结果是与本应用 CPU 参考对照，不声称等同于 Resolve 私有 CST 的所有行为。

稳定 Node／Window ID、Session 编辑边界、真实连线图仍属于后续阶段，不把本批的同步单效果槽当作这些架构工作已经完成。当前拖放立即命中节点，未新增异步按索引写入；未来图连线、效果栈或异步选区必须引入稳定身份及明确迁移，不能沿用数组下标作为持久引用。

## 第三阶段：可执行节点图与选区权重

- 颜色端口传 RGB；选区端口传 `[0,1]` 权重。选区不修改 Gaussian opacity，不改变原始时间可见性；高斯透明合成和调色覆盖率是不同量。
- 连接按 ID 指向节点，验证类型、端点、环和输出可达性，再编译执行计划。旧串行文档迁移为相邻链，结果应一致。
- 并行颜色合并需明确算法，不能把“并行”直接当作加法；不同分支的颜色编码要兼容。
- 软选区的 max 并集、min 交集、相乘、反选和相减有明确名称与公式；先用合成权重验证 Window 组合和源 opacity 不变，再接智能选区。
- 大规模权重独立保存，文档／历史保存引用与参数，不能每次撤销复制几百万权重。绑定来源 asset fingerprint、规范解码索引域、算法版本和时间；禁止持久化当前 draw/sort index。
- 跟踪／分割任务按对象 ID、资产和相关 revision 管理。保留临时预览不进历史、成功后一次提交、取消／过期丢弃的契约。

4D 研究目标应是跨帧对象一致性，不能假定对象永远等于同一组高斯。当前高斯有时间生命周期；静态 membership、随时间权重和可重算空间选区分别评估。先用一个短片段确定质量、遮挡、主体丢失及人工修正的验收标准。

## 静态资产支线

建立 decoder → 规范资产表示 → renderer 边界，能力分别描述容器、运动、SH、resident/LOD 和导出。高阶 SH 在视线求值后才能一般性施加非线性 CST；不能只变换 DC 或逐系数转换就宣称等价。导出能力应按操作与颜色表示判断，而不一直只检查 Window。

- **PLY**：保留静态 SH0 支持，逐步支持常见高阶 SH，明确属性／类型范围。
- **SOG**：官方规格有 DC、opacity、可选高阶 SH，以及目录／ZIP 两种包装；编码图像当原始数值读取，不能额外做 gamma。先官方小样解码验证，再评估原格式导出。
- **LCC2**：面向大场景的 LOD 格式，先确认实际版本与样例；不能保证展开成当前最多 16,777,216 个高斯即可完整支持。流式驻留在实际规模需要时引入。

参考：[PlayCanvas SOG 规格](https://developer.playcanvas.com/user-manual/gaussian-splatting/formats/sog/)、[XGRIDS LCC2 白皮书仓库](https://github.com/xgrids/LCC2Whitepaper)、[XGRIDS SDK](https://cdn-docs.xgrids.cloud/en-us/07-plugin-sdk/03-web/latest/001-introduction.html)、[ITU-R BT.709](https://www.itu.int/dms_pubrec/itu-r/rec/bt/R-REC-BT.709-6-201506-I%21%21PDF-E.pdf)。LCC2 正文编码细节本轮尚未逐项验证。

## 交付原则

每阶段有可验证的功能或具体修复的边界，不以将来扩展为由无限重构。旧工程画面与撤销语义是兼容基线；依赖阶段完成后再提高格式版本。Qt 最低要求 6.7，当前验证 6.10.2；GuiPrivate 要求部署匹配的 Qt，不等于 CMake 已钉死版本。Windows D3D12 仍待实机验收。
