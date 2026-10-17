# SH3 桌面预览与完整菠菜素材验证（2026-10-18）

分支 `codex/explore-sh3-window-bake`。桌面现在支持 SH0 和完整 SH3（45 个 `f_rest_*`）。高阶系数按 float32 保留，视线方向使用运动后的高斯位置减相机位置，先计算 SH 再运行调色节点。载入上限提高至 16,777,216 个高斯；实际可用规模仍受显存限制。RGBA32F 纹理使用设备支持的宽度并分块上传，排序着色器不再硬编码纹理宽度。

## 实际操作与结果

完整载入 `/Users/macbook/Downloads/cook_spinach_full_sh3_opt.ply`：12,876,097 个高斯，3,296,310,539 字节。通过软件界面添加椭球 Window，并把控制柄拖到人物胸前，用遮罩确认空间选区。保持半径、旋转和羽化不变，启用三轴位置跟踪，完成 300 个关键帧（0–9.966667 秒）。随后通过界面设置固定曝光 +0.5 和 Gamma master +0.3，保存工程。

完整 PLY 导出采用单节点的 alpha² 寿命加权平均选区权重，再进行 128 个方向的 SH3 拟合；时间积分至少 64 个子区间，并在 Window 关键帧处分段。对于单个固定调色节点，`E[c+w(t)(grade(c)-c)] = c+E[w](grade(c)-c)`，因此平均权重的加速不额外改变这个拟合目标；这不适用于一般多节点串联。工具明确限制为单节点。

导出改变了 168,153 个高斯的 SH，保留全部 12,876,097 个高斯。逐字段核验原始与烘焙文件：头部、全部非 SH 字段、尾部和总字节数完全一致。原始 PLY 未修改。拟合与输出阶段约 10.96 秒，不含载入。

## 遮挡问题与对比设置

最初为了取“无过滤”画面，关闭了桌面 Filter，近相机的大投影高斯随即形成明显的棕色遮挡。这个设置与 webrender 默认不同：web 默认投影标准差上限为画面高度的 6%。恢复 6% 后，所检查机位的整屏遮挡消失。原有投影上限算法并未重写；界面改为明确显示“屏幕上限 6.0%”的数值控件，并保存在版本 3 工程的 `preview.maxProjectedSigma` 中。版本 1/2 工程继续可读，默认 6%。

桌面自动机位原本来自高斯质心；web 的配套文件保存了训练相机机位。本轮另存一个工程，使用 `web_renderer/data/cook_spinach_full_sh3.4dv.json` 的 eye/target/up 和 web 的 55° FOV。作者绘制 Window 时的机位工程也保留。

最终对比使用同一个桌面 Metal 渲染器、相同相机、时间、1080p 分辨率及 6% 屏幕上限。左侧原始 SH3 + 实时节点，右侧重新载入完整烘焙 PLY + 节点旁路。不是 web/desktop 逐像素一致性测试；web 仍有其他差异，如 alpha 门限 0.02、SH 负值截断以及深度排序量化，桌面维持已有 signed source RGB 调色语义和 0.01 门限。

## 画面误差

训练机位、左右各偏转 15°，各取 12 个时间点，总计 36 对画面。时间点为 0、0.5、1、2、3、4、5、6、7、8、9、9.966667 秒。比较的是显示范围 RGB8 截图，未做对齐、曝光补偿或色调映射匹配。

最大整帧误差出现在 +15°、6 秒：

| 测量 | 结果 |
|---|---:|
| 整帧 RGB RMSE | 0.479 / 255 |
| 整帧 RGB MAE | 0.071 / 255 |
| PSNR | 54.52 dB |
| 任一通道误差 > 2 的像素 | 0.971% |
| 任一通道误差 > 8 的像素 | 0.075% |
| 最大通道差 | 18 / 255 |
| 调色影响区域 RMSE | 2.310 / 255 |

影响区域定义为实时或烘焙画面相对无调色原始画面，任一通道变化 > 2 的像素并集。该指标只计算了提供无调色参考的中间和右侧机位，不将大面积未修改背景计入局部误差。

直接观察：正常尺寸的两侧很接近；放大对照时，肩部、胸前和选区羽化边缘有轻微亮度差。8 倍差异图清楚显示误差集中在人物局部。这个结果支持“可用的近似导出”，不能说无损，也不能据 36 个静帧宣称全片没有时域闪烁。

## 可打开的本地结果

均在 `artifacts/sh3-render-validation/`（大文件和图像未提交 Git）：

- `spinach-tracked-sh3.splatlight`：实际界面绘制、跟踪、调色的工程，原绘制机位。
- `spinach-webview-sh3.splatlight`：同一 Window 与调色，换为 web 配套训练机位、6% 屏幕上限。
- `spinach-baked-sh3.ply`：完整烘焙 PLY，直接打开时不要重复应用原调色。
- `compare.html`：36 组逐帧滑动对比。
- `comparison-worst.png`、`worst-blink.webp`：误差最大样本的原图、局部放大和差异。
- `app-window-tracked.png`：实际界面操作现场（此时过滤尚未恢复，画面有遮挡，保留为过程记录）。
- `render-errors.json`、`full-bake-report.json`、`payload-integrity.json`、`sh-preview-gpu.json`：数值与完整性验证。
- `live/` 是中途停止的无过滤采集，未用于最终结论。

## 验证与边界

12 项 CTest 全部通过。新增完整 SH3、乱序字段和通道/填充布局检查，防止 SH3 误用 DC-only 导出；增加工程预览参数往返验证。

真实 GPU 上做了 18 组独立 CPU SH 求值对照（3 个机位、移动高斯、各 SH 基函数、signed RGB、Window 和非线性调色），全部通过，最大通道误差 0.00048828125。GPU 和 CPU 使用相同覆盖与 framebuffer 读取，参考颜色由 CPU double SH 基函数计算后写成 SH0。

内置 Export PLY 仍只提供旧 SH0 导出。SH3 拟合导出由实验工具完成，界面会明确提示；不会将只改 DC 的文件冒充 SH3 烘焙。软件的 SH3 预览、跟踪和工程保存可直接使用。版本 3 工程不能交给旧版软件读取。

复现（先启用 `-DSPLATLIGHT_BUILD_SH3_EXPERIMENT=ON`）：

```sh
build/app/splatlight_full_bake PROJECT.splatlight NEW.ply NEW.report.json
build/app/splatlight_render_project --verify-sh NEW.gpu-report.json
build/app/splatlight_render_project PROJECT.splatlight live-dir live
build/app/splatlight_render_project PROJECT.splatlight baked-dir bypass NEW.ply
```
