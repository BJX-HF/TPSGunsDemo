# V3 有界支撑强度试验

目的：修复 V2 在 Rifle 左移转后退时新增的右脚水平速度高尾，同时保留恒定方向的支撑改善。不修改 Lyra 图，不扩大到 Z 循环接缝。

新增 `calibrate_support_strength_v3.py` 与 `support_strength_v3.json`。只有 Rifle 的 `shoot_run_b_Manny` / `shoot_run_l_Manny` 右脚使用 `original + 0.5 * (V2_target - original)`。左脚、Unarmed 和其他来源保持 V2；strength=1 的目标精确返回 V2 原目标。root、pelvis、Z 和足踝朝向的约束保持。

纯 Python 几何报告 `support-strength-v3-validation.json`：320 个脚帧全部可达，所有 Z 修改为 0。Rifle 右脚最大水平修正后退 2.019cm、左移 2.549cm；最小伸直裕量分别 1.004cm、1.542cm。该检查只覆盖已有 60Hz 样本，不等于 UE 烘焙/压缩姿态已经通过。

集成接口：`apply_to_pose(model,time,local,names,parents,style)`，style 必须为 `Rifle` 或 `Unarmed`。原 V2 module、模型 JSON 均保持不变；生成器须将新 wrapper、config 和依赖的 V2 module 纳入身份哈希。

`analyze_v2_support_tail.py` 已支持命令行选择 comparison / before / after / out，并校验比较报告与 trace 的 SHA256 一致。V3 运行完成后，分别比较 V2→V3 与 V1→V3，在共同脚帧上同时报告恒定速度和变化速度的中位数、p95、峰值。不得用整体中位数变好掩盖方向过渡的局部回归。

当前状态：独立模块及数值几何检查完成；尚未执行 UE，也未宣称 V3 运行效果通过。运行图及压缩姿态验证由主 agent 串行执行。

## 首轮生成硬失败及数值修复

主 agent 首轮 UE 生成在 Rifle Bwd 失败：腿部 IK 残差超过原有 0.001cm 阈值。现有 `between()` 在方向点积超过 0.99999999 时跳过旋转，约 43cm 的腿段因此可保留高于残差阈值的误差。半强度修正更容易落入这一区间。

独立复现：真实 `MM_Rifle_Jog_Bwd` 第 0 帧的右脚目标仅移动 `[0.001,-0.0005,0]cm`，旧算法残差为 0.001118cm。441 个真实姿态小位移检查中旧算法出现 158 次残差失败。

仅在 V3 Rifle 后退/左移右脚采用独立的小角度精确求解器，以 `atan2(|cross|,dot)` 计算半角，保留原本被跳过的小旋转。腿部几何、可达区间、膝盖平面和 0.001cm 验收阈值不变；V2、左脚、Unarmed 路径不动。441 个检查全部通过，最大残差 2.31e-13cm，root/pelvis 完全不变。当前异常还附加实际 source、time、side、target、original 和 strength，便于后续真实烘焙失败定位。
