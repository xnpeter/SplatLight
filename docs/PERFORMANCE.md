# 性能与回归记录 · 2026-10-12

本机 MacBook Pro / Apple M1 Max / 64 GB / macOS 15.6.1 / Metal / Qt 6.10.2 / Release 构建，样例 `cook_spinach_web_sh0_2m_opt.ply`，1,802,399 个高斯。固定 960×540 渲染附件，预热 10 帧，采样 90 帧，遍历素材时间。原版数据由改动前代码的独立副本采集；新版以同一基准程序顺序运行。未同时运行多个 GPU 基准。

| 路径 | CPU 准备中位数 ms | CPU 准备 P95 ms | 帧提交间隔中位数 ms | 帧提交间隔 P95 ms |
|---|---:|---:|---:|---:|
| 原版：全量 CPU 扫描／排序 | 4.28 | 7.14 | 10.21 | 15.39 |
| 时间索引 + CPU 排序 | 2.91 | 7.55 | 8.92 | 14.39 |
| 时间索引 + GPU 排序 | 1.01 | 2.36 | 8.43 | 12.92 |
| 默认自动选择 | 1.12 | 2.22 | 8.77 | 12.09 |

CPU 准备耗时包含候选查询、CPU 排序或 compute 命令录制、上传命令及绘制命令录制，**不等于 GPU 执行时间**。帧提交间隔包含 Qt 调度及 GPU 背压，**不是单独 GPU 绘制耗时或显示器实际呈现帧率**。该基准没有 UI 示波器请求；帧率会随素材、机位、调色节点和分辨率变化。表格为单次顺序测量，不能视为所有场景的保证。

默认候选少于 131,072 时 CPU 排序，否则在 compute 可用时使用 GPU；这是当前设备的保守经验阈值，不是跨设备普适分界。CPU 回退保留完整精度和顺序，不降低颜色精度。GPU 排序新增约 24.5 字节/源高斯的工作缓冲；时间索引也占用额外内存，换取播放时减少扫描。

## 全尺寸 GPU 示波器

RGB Parade、Waveform、Vectorscope、Histogram、CIE xy 均读取 Viewer 的完整 RGBA16F 颜色附件。每个源像素参加统计；RGB 数值使用 1024 档，Waveform 横向采用 min(源宽度, 1024) 个有效档并保留 1024 档存储步长，Vectorscope 和 CIE xy 使用 512×512 密度格。显示像素汇总其完整整数档位区间：缩小不跳过任何档位，放大重复完整档位；Parade 各通道面板独立映射全宽。显示图像按面板物理尺寸生成，支持单／双／四格，上限 2048×1024。统计精度与显示像素尺寸是不同的指标，浮点输入不先转换成 8-bit 图像。

GPU 顺序执行清零、全图统计、五类示波图生成，然后只异步读回示波图和 3072 个直方图计数。回调直接让 QImage 持有读回数据的共享所有权，不在 GUI 线程遍历源图或复制五幅图像。正常更新最多一个请求在途，不调用 `QRhi::finish()`；资源销毁时才排空在途读回。界面以 33 ms 间隔请求，完成速度低于请求速度时合并请求，实际刷新率需要测量。

RGB 档位将小于 0 和大于 1 的值计入端点，另显示越界像素数；非有限像素被排除并单独计数。Vectorscope 使用 Rec.709 数值亮度系数计算 Cb/Cr。CIE xy 明确假定输入为线性 Rec.709 RGB；源素材没有色彩标定时不代表准确的物理色度。Histogram 纵向使用对数高度。 CIE 参考光谱轨迹来自 [CIE 2019 官方 2° 色度坐标](https://doi.org/10.25039/CIE.DS.mifmy4x4)，从原始 1 nm 数据每 5 nm 取样生成折线；数值数据单独保存在 `src/cie1931_locus.h`，采用 [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) 并保留原 CSV 校验值。坐标网格及 Rec.709 参考三角形均保持 xy 单位比例，Vectorscope 采用正方形显示区域。

### 合成精度与管线测试

`sl_scopes_tests` 用完整 RGBA16F 渐变、恒定红色、0.5005 这样的低于 8-bit 间隔的差异、负值、超过 1 和 NaN 做精确验证。另覆盖 513×293 源图、277×310 非整除显示尺寸、256×256 小图、512×288 源图放大及落在非对齐档位的恒定颜色：每个 Waveform／Parade 显示列均保留信号，Histogram 不漏档，Vectorscope／CIE xy 的主要信号出现在预期位置。3072 个 RGB 档计数逐项匹配 CPU 参考，总数等于有效像素数；另检查红色 Cb/Cr、CIE xy 位置、重复请求抑制、图像跨后续帧及 ScopeReadback 销毁的生命周期。以下是本机一次运行中，排除前 2 次预热后的 10 次测量，包含 compute、异步读回完成及回调，单位 ms。验证程序在每次帧结束后等待，不能据此宣称实际 UI 刷新率。

| 完整浮点源图 | 五幅显示图尺寸 | 平均完成延迟 | P95 |
|---|---|---:|---:|
| 1024×512 渐变 | 1024×512 | 2.55 | 5.23 |
| 1920×1080 渐变 | 1024×512 | 4.78 | 5.81 |
| 1920×1080 恒定红色 | 1024×512 | 6.94 | 9.37 |
| 3840×2160 渐变 | 2048×1024 | 20.52 | 22.42 |

测量包含 CPU／GPU 调度与读回，不能当作纯 GPU 执行耗时；不同运行的 4K 平均值约为 20–26 ms。这些结果也不能保证任意场景、设备或分辨率达到 30 Hz。

### 真实 180 万高斯场景的持续播放

`artifacts/scopes-live-performance.json` 使用 `cook_spinach_web_sh0_2m_opt.ply` 的 1,802,399 个高斯，在同一台 M1 Max 上顺序测量关闭／开启示波器的四种配置。渲染器或第一幅示波图完成后，每种配置预热 2 秒，测量 8 秒；16 ms 定时推进素材时间，开启示波器时每 33 ms 请求五幅 1024×512 图像。颜色附件固定为表中完整尺寸，并通过实际 `colorTexture()` 和 ScopeFrame 尺寸核对。测量路径不调用 finish、grabFramebuffer 或同步全图读回。

| 完整 Viewer 尺寸 | 示波器 | 帧提交 FPS | 示波器完成 Hz | CPU 录制中位数 ms | 示波器延迟平均 ms | 延迟 P95 ms |
|---|---|---:|---:|---:|---:|---:|
| 1440×810 | 关闭 | 58.63 | — | 1.40 | — | — |
| 1440×810 | 开启 | 58.38 | 30.13 | 1.27 | 12.87 | 18.52 |
| 1920×1080 | 关闭 | 56.75 | — | 1.79 | — | — |
| 1920×1080 | 开启 | 54.38 | 30.38 | 1.21 | 15.68 | 21.20 |

该原生基准在 macOS 上持有 `NSActivityUserInitiatedAllowingIdleSystemSleep` 活动标记，并在结束时释放；这个标记只用于基准，不修改系统偏好或应用产品行为。Apple 对用户发起的长任务推荐此[活动 API](https://developer.apple.com/library/archive/documentation/Performance/Conceptual/power_efficiency_guidelines_osx/PrioritizeWorkAtTheAppLevel.html)。JSON 的 `nativeUserInitiatedActivityHeld` 确认为 true；同时记录每帧的 Qt 应用／窗口活动状态，不能据此假定全部测量时间都在前台。

未持有该标记的终端测试出现约 30 秒之后的调度异常：正序最后的 1080p 开启配置只有约 19 Hz，而反序时首先测量同一配置达到 30 Hz，最后的 1440p **关闭**配置也降至约 19 FPS。这说明异常与顺序／运行时间有关，不能归因于示波器。`artifacts/scopes-live-performance-foreground-unbounded.json`、`scopes-live-performance-reversed.json` 保留这些原始对照；根因没有进一步证明，不将其描述为已确认的 App Nap 故障。基准支持 `--reverse` 或 `--case=N`（0–3）用于重现实验，`tests/bench_scopes_live.py` 可在独立进程中比较四种配置。

帧提交 FPS 表示 QRhiWidget 的 frameSubmitted 次数，不能等同于显示器呈现 FPS。示波器延迟包含前面的渲染队列、GPU 统计和读回回调；不同于前一表的合成测试。这个基准包含连续播放和五幅示波图读回，不包含 ScopesWidget 的面板绘制。Qt 合并更新和调度会改变每帧 CPU 录制组成，不能把某一配置 CPU 数值变小解释成示波器使渲染加速。测量窗口边界可能计入前一个请求的完成，因此完成数可比窗口内请求数多一帧。原始 JSON 保留每帧的实例数、CPU 分项和提交间隔。

最终实际界面验收包含四格 ScopesWidget 绘制、8 秒连续播放与完整窗口刷新，没有基准专用活动标记。`artifacts/windows-scopes-ui/smoke.json` 记录示波器 23.40 Hz、帧提交 60.05 FPS、示波器延迟 P95 26.69 ms；同一版本前一次界面运行测得 27.84 Hz。此次 1440×900 应用窗口中，Viewer 的实际颜色附件是 512×288，统计全部像素；此值由 Viewer 布局决定，不能作为完整 1080p 界面性能测量。上表完整 1080p 管线基准也不能当成所有界面、素材和负载下的刷新率保证。

## 正确性

- 核心测试通过；时间索引 2,181 项检查通过，覆盖随机跳转、浮点边界、静态／稀疏／密集、异常数据及重建缓存。
- 真实 Metal GPU 排序验证覆盖 0–1,000,003 个候选、跨线程组相同深度、非整组长度、稀疏源索引及先大后小的容量复用；输出索引逐项匹配 CPU 稳定排序。测试读回仅在验证程序中使用。
- 7 个时间点、机位变化、Window 调色、遮罩及旁路的 CPU/GPU 图像对比通过。平均通道差最大低于 0.0001/255，没有像素的 RGB 绝对差之和超过 8。
- 异步预览与旧 CPU 缩图的平均通道差约 0.69/255。GPU 双线性采样和 Qt 面积缩图不同，因此不宣称逐像素相同。此项验证的是节点缩略图预览；示波器现已使用独立的全尺寸 RGBA16F 统计管线。
- 异步预览生命周期测试通过：12 轮读回在途销毁、源纹理尺寸变化和重建，验证旧回调抑制及新内容正确。
- 实际桌面键盘验证：Option+S 新建节点、Cmd+D 停用节点、两次 Cmd+Z 撤销，以及节点菜单可用状态均正确。
- 完整 UI smoke 通过：新增节点操作、Window/关键帧复制、颜色复位、撤销重做、旁路还原、工程保存及重开。
- Windows D3D12 未实机验证；构建时已生成 HLSL shader 包。

## 复现

```bash
./scripts/build.sh
SPLATLIGHT_SORT=auto build/app/splatlight_bench \
  web_renderer/data/cook_spinach_web_sh0_2m_opt.ply artifacts/performance-auto.json 90
build/app/sl_gpu_sort_tests
build/app/sl_preview_tests
build/app/sl_scopes_tests
SPLATLIGHT_SORT=auto build/app/splatlight_scopes_bench \
  web_renderer/data/cook_spinach_web_sh0_2m_opt.ply artifacts/scopes-live-performance.json
build/app/splatlight_verify \
  web_renderer/data/cook_spinach_web_sh0_2m_opt.ply artifacts/render-verification.json
build/app/SplatLight.app/Contents/MacOS/SplatLight \
  web_renderer/data/cook_spinach_web_sh0_2m_opt.ply --smoke-test artifacts/performance-ui
```

真实窗口／Metal 测试需要正常桌面会话。无法访问 Metal 的无头环境中，CTest 的 GPU 排序项会明确标记为 skipped；这不代表已验证 GPU。

详细原始记录保存在 `artifacts/performance-{baseline,cpu,gpu,auto}.json`、`artifacts/render-verification.json`、`artifacts/gpu-sort-validation.log` 和 `artifacts/performance-ui/smoke.json`，新增真实播放示波器记录为 `artifacts/scopes-live-performance.json`，浮点精度／合成管线测量为 `artifacts/scopes-precision-validation.log`。
