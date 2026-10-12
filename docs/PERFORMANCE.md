# 性能与回归记录 · 2026-10-12

本机 macOS 15.6.1 / Metal / Qt 6.10.2 / Release 构建，样例 `cook_spinach_web_sh0_2m_opt.ply`，1,802,399 个高斯。固定 960×540 渲染附件，预热 10 帧，采样 90 帧，遍历素材时间。原版数据由改动前代码的独立副本采集；新版以同一基准程序顺序运行。未同时运行多个 GPU 基准。

| 路径 | CPU 准备中位数 ms | CPU 准备 P95 ms | 帧提交间隔中位数 ms | 帧提交间隔 P95 ms |
|---|---:|---:|---:|---:|
| 原版：全量 CPU 扫描／排序 | 4.28 | 7.14 | 10.21 | 15.39 |
| 时间索引 + CPU 排序 | 2.91 | 7.55 | 8.92 | 14.39 |
| 时间索引 + GPU 排序 | 1.01 | 2.36 | 8.43 | 12.92 |
| 默认自动选择 | 1.12 | 2.22 | 8.77 | 12.09 |

CPU 准备耗时包含候选查询、CPU 排序或 compute 命令录制、上传命令及绘制命令录制，**不等于 GPU 执行时间**。帧提交间隔包含 Qt 调度及 GPU 背压，**不是单独 GPU 绘制耗时或显示器实际呈现帧率**。该基准没有 UI 示波器请求；帧率会随素材、机位、调色节点和分辨率变化。表格为单次顺序测量，不能视为所有场景的保证。

默认候选少于 131,072 时 CPU 排序，否则在 compute 可用时使用 GPU；这是当前设备的保守经验阈值，不是跨设备普适分界。CPU 回退保留完整精度和顺序，不降低颜色精度。GPU 排序新增约 24.5 字节/源高斯的工作缓冲；时间索引也占用额外内存，换取播放时减少扫描。

## 正确性

- 核心测试通过；时间索引 2,181 项检查通过，覆盖随机跳转、浮点边界、静态／稀疏／密集、异常数据及重建缓存。
- 真实 Metal GPU 排序验证覆盖 0–1,000,003 个候选、跨线程组相同深度、非整组长度、稀疏源索引及先大后小的容量复用；输出索引逐项匹配 CPU 稳定排序。测试读回仅在验证程序中使用。
- 7 个时间点、机位变化、Window 调色、遮罩及旁路的 CPU/GPU 图像对比通过。平均通道差最大低于 0.0001/255，没有像素的 RGB 绝对差之和超过 8。
- 异步预览与旧 CPU 缩图的平均通道差约 0.69/255。GPU 双线性采样和 Qt 面积缩图不同，因此不宣称逐像素相同。示波器仍是 8-bit SDR 预览，不是场景浮点示波器。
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
build/app/splatlight_verify \
  web_renderer/data/cook_spinach_web_sh0_2m_opt.ply artifacts/render-verification.json
build/app/SplatLight.app/Contents/MacOS/SplatLight \
  web_renderer/data/cook_spinach_web_sh0_2m_opt.ply --smoke-test artifacts/performance-ui
```

真实窗口／Metal 测试需要正常桌面会话。无法访问 Metal 的无头环境中，CTest 的 GPU 排序项会明确标记为 skipped；这不代表已验证 GPU。

详细原始记录保存在 `artifacts/performance-{baseline,cpu,gpu,auto}.json`、`artifacts/render-verification.json`、`artifacts/gpu-sort-validation.log` 和 `artifacts/performance-ui/smoke.json`。
