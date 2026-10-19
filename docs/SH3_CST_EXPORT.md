# SH3 CST 正式导出

2026-10-20。正式桌面“烘焙到新 PLY”与 `splatlight_export` 使用同一 `sl::exportPly` 实现，不再要求通过实验导出器处理 SH3。Mac 应用已重新构建、打包到 `dist/SplatLight.app`。

## 保存语义

- 处理全部 48 个 SH 浮点属性：3 个 `f_dc_*` 和 45 个 `f_rest_*`。
- 全局、纯线性 CST 且 primary controls 中性时，解析变换每组 RGB 系数，包含节点 mix、串联矩阵、白点适配。对于 `C(d)=0.5+Σ a[k]Y[k](d)`，高阶系数为 `M*a[k]`，DC 为 `M*a[0]+(M*0.5-0.5)/Y[0]`。
- 每个中间阶段用全方向保守界检查 ±60000 工作范围；可能触发裁剪时改走拟合，不把裁剪曲线误判为线性。此保守界可能多触发拟合，但不会仅凭离散采样宣称没有裁剪。
- 非线性 CST 或其他 primary adjustments 使用 128 个 Fibonacci 球面方向，调用现有 CPU 曲线/矩阵和调色逻辑，以重正交 QR 最小二乘投影回 SH3。矩阵预计算后复用；按块并行计算并写出 float32。
- 中性、旁路、禁用节点保留原系数；只写颜色属性，源文件、几何、运动、不透明度、未知属性、头部和尾部不变。
- 生产导出仍拒绝有效 Window。时间相关选区拟合属于实验功能，不会在这里隐式冻结。
- 导出界面显示进度、解析/拟合高斯数量和抽样误差；非线性导出完成后明确提示近似及重新打开时不要重复应用原调色。

PLY 保存的是颜色系数，不保存可编辑的 CST 节点，也没有新增色彩空间标签。节点、输入输出编码仍应保存到工程。其他播放器的 SH 负值处理、合成范围和显示处理可能不同。

## 误差报告

在全文件最多 1024 个均匀分布记录上，以另一个 257 方向球面检查 float32 输出，报告 RGB RMSE 和最大采样绝对误差。该指标包含不可见方向，不是渲染像素误差，不是连续方向的最大误差保证，也没有自动感知画质通过阈值。是否适合交付必须另查实际机位。

## 实际素材验证

使用完整 `cook_spinach_full_sh3_opt.ply`，12,876,097 个高斯、3,296,310,539 字节。两组都是**全文件、全局 CST**，没有 Window，也没有其他调色。转换组合是明确指定的数值测试，未推断素材实际训练色彩空间：

1. Rec.709 / Linear → Rec.2020 / Linear。
2. Rec.709 / Linear → Rec.2020 / sRGB。

每组用同一个桌面 Metal 渲染器、相同相机/FOV、1080p、6% 投影上限，比较“源文件 + 实时 CST”与“重新载入导出 PLY + 全局旁路”。相机为训练参考机位与左右各 15°，时间为 0、0.5、1、2、3、4、5、6、7、8、9、9.966667 秒；每组 36 对，合计 72 对显示范围 RGB8 帧。不是 HDR 浮点图像或全片时域无闪烁验收。

数值汇总见同目录 `SH3_CST_EXPORT_RESULTS.json`。本地完整输出、工程、报告及差异图在 `artifacts/sh3-cst-export-validation/`。

### 实测结果与交付判断

| 指标 | 纯线性 CST | 含 sRGB 曲线 CST |
|---|---:|---:|
| 解析 / 拟合高斯数 | 12,876,097 / 0 | 0 / 12,876,097 |
| 导出计算与写出（不含载入） | 5.66 秒 | 28.66 秒 |
| 抽样全方向高斯 RGB RMSE | 1.92e-08 | 0.14986 |
| 最差采样整帧 RGB8 RMSE | 0.00335/255 | 18.896/255 |
| 全部帧中最大单通道差 | 1/255 | 255/255 |

两个文件都通过逐字段检查：全部非 SH 字节、头部和尾部与源文件相同。纯线性组的画面差异接近浮点与最终显示量化误差。

**本次非线性组不能视为高保真导出。** 最差帧在 +15°、5 秒，40.42% 的像素存在大于 2/255 的通道差，26.21% 存在大于 8/255 的通道差。对比图可见局部明暗、颜色和边缘差异。全方向 signed RGB 中的负值与 sRGB 分段曲线使拟合更困难；全方向有限阶 SH3 不能精确保留这些非线性目标。这里确认的是“正确执行了有损 SH3 投影并保存”，没有把成功写文件作为画质通过。

局部 Window + 小幅 Gamma 的历史实验不能代替这次全局 CST 验证。交付需逐素材、逐编码验证；若必须保留实时 CST 的准确效果，应保存原 SH3 和工程，在支持该管线的渲染器中运行。单纯增加方向采样不解除 SH3 阶数限制。

本地差异图：`artifacts/sh3-cst-export-validation/linear/comparison-worst.png` 与 `nonlinear/comparison-worst.png`；第三列为绝对差异 ×8，前两列为实际画面。

## 复现

构建生产导出不需要实验开关；渲染验证辅助程序需要开启：

```sh
cmake -S . -B build/app -DSPLATLIGHT_BUILD_SH3_EXPERIMENT=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/app --parallel 6
ctest --test-dir build/app --output-on-failure
build/app/splatlight_export PROJECT.splatlight NEW.ply NEW.report.json
python3 tools/validate_sh3_export.py PROJECT.splatlight NEW.ply NEW-validation-directory
```

Python 验证工具需要 NumPy、Pillow；读取项目定义，逐字节检查非 SH 字段，再生成 36 组实际渲染对比及 `comparison-worst.png`。导出 CLI 拒绝已有输出或报告路径。桌面入口还沿用原有播放元数据复制行为。

## 自动测试

12 项 CTest 通过。扩展 core 测试涵盖：乱序 PLY 属性；48 系数变换；DC 偏置；串联 CST 和 mix；独立方向与实时 CPU 调色比较；非线性拟合相较未转换结果的误差改善；全部传递函数的预计算管线与 CPU 参考一致；非颜色字节保持；中性/禁用/旁路/相同编码的字节保持；极端值裁剪回退；Window 拒绝及不产生输出。实验拟合继续复用提取到生产模块的 SH 基函数和 QR 投影，原有时间策略测试仍通过。
