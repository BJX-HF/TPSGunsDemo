# Cycle → Stop 上身过渡专项记录（2026-12-09）

负责子任务：`repair_stop_blending`。本专项仅后台读取动画采样和状态机记录、编写分析模块；未操作桌面、启动编辑器或修改 Lyra 状态机。

## 问题与证据

- 初版修正候选在单个 Rifle `decelerate_stop` 时刻中，右手组件角速度明显高于该时刻的 stock。差异发生于 Cycle/Stop 混合期间。后续跨相位包络证明不能将这一同时间点差异直接定性为整体回归。
- Stop 权重达到 1 后，初版候选与 stock 的输出一致。因此不能将问题归因于 stock Stop 动画损坏。
- 右手相对 `spine_03` 的角速度也明显增大，不能仅以原生骨盆摆动解释。
- 初版模板截取始终选择第一个完整 L → R → L 周期。MM Rifle Fwd 第一周期右手组件首尾旋转差约 17°，第二周期约 3.5°。强行闭合首周期的较大偏移，可能加剧肩腕姿态与 Stop 入口的不匹配。

## 独立模块

`SourceArt/Characters/Siris_Youyou/AnimationTools/select_upper_gait_cycle.py`

- 接口 `select_cycle(markers, length, sample)`：比较所有完整的同脚周期，返回 `selected_interval`、各周期评分和逐骨诊断。
- 以 root 相对旋转比较胸部、头和双手的首尾旋转差，以及两端角速度差。评分为加权均值 `旋转差 + 0.05 秒 × 角速度差`。
- 保留 L/R 接触语义，不改变 Lyra 状态机、过渡时长、Distance 曲线或持枪分层。
- 离线运行成功，输出 `Saved/SirisAnimationReview_20261209/upper-cycle-selection.json`，记录输入 SHA-256。
- Rifle Fwd 第二周期 `[0.81726563, 1.10764301, 1.37912011]` 的评分为 5.90，第一周期为 19.36。建议先仅验证该显著改进；其他方向的小幅变化不能视为有价值修复。
- 本评分是候选筛选，不能单独证明实际停止效果已修复。生成器集成由 `audit_animation_quality` 负责，需以精确 UE 采样和相同刺激下的实际状态机输出复核。

`SourceArt/Characters/Siris_Youyou/AnimationTools/compare_stop_phase_sweeps.py`

- 读取 stock/V1/V2 的七个停止相位（偏移 0、0.1、0.2、0.3、0.4、0.5、0.6 秒）。
- 对每组检查完全相同的刺激序列以及停止前连续至少 0.5 秒的 Cycle 权重 > 0.99。
- 只比较实际 Cycle/Stop 重叠区间，并纳入最后重叠帧到纯 Stop 的边界。
- 独立记录胸部、双手组件角速度和双手相对胸部角速度；保留各相位、p95、峰值、峰值帧和最差相位，避免均值掩盖异常。
- 首批 0/0.1 秒数据确认 Rifle 右手组件峰值相对 stock 分别 +32.1% / +37.4%，相对胸部约 +21.6% / +21.6%。两组均满足稳定 Cycle 前置条件。

## 完整七相位包络及结论修正

报告：`Saved/SirisAnimationReview_20261209/StopSweep/comparison-v1-stock.json`。十四组（七相位 × 双风格）均通过相同刺激、稳定 Cycle 前置条件和有效 Stop 重叠检查。

原生步态与 stock 步态周期不同，同一个停止时间偏移不代表相同脚相位。因此必须将跨相位的绝对角速度/角步包络作为主要依据，不能只依据单个 offset 的百分比定性。

| 指标 | stock 峰值 °/s | V1 峰值 °/s | stock 最大角步 ° | V1 最大角步 ° | stock pooled p95 °/s | V1 pooled p95 °/s |
|---|---:|---:|---:|---:|---:|---:|
| Rifle 右手组件 | 496.27 | 502.03 | 8.27 | 8.37 | 460.37 | 448.75 |
| Rifle 右手相对胸部 | 408.16 | 407.80 | 6.80 | 6.80 | 354.44 | 378.90 |
| Unarmed 左手组件 | 774.78 | 784.95 | 12.91 | 13.08 | 681.14 | 699.45 |
| Unarmed 左手相对胸部 | 579.53 | 589.84 | 9.66 | 9.83 | 501.58 | 531.60 |
| Unarmed 右手相对胸部 | 870.71 | 840.10 | 14.51 | 14.00 | 773.23 | 698.18 |

Unarmed 个别相同 offset 出现的 +90% 左手组件角速度差，在跨相位绝对峰值上只剩 +1.3%；不能据此认定新增严重问题。Rifle 右手组件峰值只增加 1.2%，相对胸部峰值基本相同，p95 增加约 6.9%。目前证据支持“不同脚相位造成不同过渡速度”，不支持“停止存在已证实的全局大幅回归”。V2 周期候选仍可验证，但无需为了单个 offset 比值改变 Unarmed 或 Lyra 过渡逻辑。

额外检查：全部十四组在纯 Stop 权重达到 1 后都有 25 个对应帧；V1 与 stock 右手、胸部组件旋转一致。这进一步将差异限定于进入 Stop 时的源 Cycle 姿态，而非 Stop 动画内容。

比较器自基线校验通过：同一个 trace 作为 stock 和比较对象，两种风格的峰值与 p95 差均精确为零。

## V2 七相位复验

最终报告：`Saved/SirisAnimationReview_20261209/StopSweep/comparison-v2-stock-v1.json`。统一输入清单：同目录 `stop-sweep-manifest.json`。包含 stock、V1、V2 共 21 个 UE 5.8.2 后台进程输出；全部成功。V2 与两个基线的同刺激检查、稳定 Cycle 前置条件、真实 Cycle/Stop 重叠以及相位覆盖均有效。

| 指标 | stock 峰值 °/s | V1 峰值 °/s | V2 峰值 °/s | stock pooled p95 °/s | V1 pooled p95 °/s | V2 pooled p95 °/s |
|---|---:|---:|---:|---:|---:|---:|
| Rifle 胸部组件 | 244.02 | 246.56 | 260.61 | 218.69 | 220.37 | 234.73 |
| Rifle 左手组件 | 440.51 | 460.12 | 402.45 | 406.86 | 424.16 | 349.85 |
| Rifle 左手相对胸部 | 363.37 | 387.40 | 279.61 | 325.15 | 346.93 | 248.49 |
| Rifle 右手组件 | 496.27 | 502.03 | 453.04 | 460.37 | 448.75 | 394.97 |
| Rifle 右手相对胸部 | 408.16 | 407.80 | 325.13 | 354.44 | 378.90 | 287.12 |

V2 Rifle 双手组件与相对胸部峰值、p95 均低于 stock 与 V1。右手相对胸部峰值较 V1 降低约 20.3%，p95 降低约 24.2%；左手相对胸部峰值降低约 27.8%。改善没有依赖延长 Lyra 过渡、静态上身替代或移除正常摆动。

胸部峰值由 stock 244.02°/s 增至 V2 260.61°/s（约 +6.8%，最大角步 4.07° → 4.34°），没有出现手臂峰值随之放大的情况，作为剩余观察项记录。Unarmed V2 与 V1 的全部上述指标一致；其左手峰值仅略高于 stock，右手低于 stock 包络，无依据继续为同 offset 百分比修改它。

**专项结论：Cycle → Stop 上身过渡的后台数值复验不再构成 V2 接入阻塞。** 这是本专项的有限结论，最终接入仍取决于其它方向、接地、空中和完整资产验证；它不等于实际画面与交互验收完成。

复现命令：

```powershell
python SourceArt/Characters/Siris_Youyou/AnimationTools/compare_stop_phase_sweeps.py Saved/SirisAnimationReview_20261209/StopSweep/stop-sweep-manifest.json --out Saved/SirisAnimationReview_20261209/StopSweep/comparison-v2-stock-v1.json
```

## 验收边界

V3 在校准 Rifle 左移/后退腿部后，再次完成全部七个前向停止相位、双风格复验。三方报告为 `StopSweep/comparison-v3-stock-v2.json`，输入清单 `StopSweep/stop-sweep-manifest-v3.json`。V3 与 V2 的全部十组胸部/双手指标之 pooled 峰值、最大角步、p95 **精确一致**；十四组刺激与稳定 Cycle/真实 Stop 重叠检查全部有效。该有界腿部调整保留 V2 的本专项改善，Stop 检查不阻塞 V3 接入。

源码与离线分析、V1/V2/V3/stock 七相位对比已运行。本专项没有实际画面证据，不能将角速度指标等同于最终视觉验收通过；也不能将未出现 NaN、编译成功或状态覆盖齐全等同于表现正确。七个采样相位的包络也不证明未采样的全部相位均已覆盖。
