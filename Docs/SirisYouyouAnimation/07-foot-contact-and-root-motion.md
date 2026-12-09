# 足部支撑、根运动与 Lyra 契约分析

## 数据范围与结论

本分析只读取 `Saved/SirisYouyouAnimation/PoseSamples` 的 23 条原生/Manny 姿态采样，以及 `lyra-animation-contracts.json` 的 132 条现有 Lyra 契约。23 条 Manny 资产路径均含 `/ContactV2/`；不混用 V1，不调用 UE、不修改动画资产、不进行视觉验收。完整数值、输入 SHA256 与路径见 `foot-support-estimates.json`；重算工具为 `Tools/SirisYouyouAnimation/analyze_foot_support.py`。

11 条稳定平面循环可以估算支撑脚反向速度。其余 12 条 idle、jump、start、stop、fall 不满足该模型，不能由本估计器生成线性根位移或 Distance 曲线。

ContactV2 的 11 条循环左右足踝最低高度差均不超过 **0.673 cm**，rush 从 V1 的 **9.571 cm** 降至 **0.473 cm**。这证明先前左右高度偏差已在采样中修复；足底是否穿地、真实接触时刻仍需独立验收，踝关节高度不能代替足底碰撞证据。

## 估计方法与限制

使用根相对足踝位置，去掉循环重复终点，用环形中心差分计算速度。低高度、较低垂直速度（≤30 cm/s）、与预期移动方向相反且横向偏移受限的样本作为支撑候选；每脚以 median/MAD 剔除离群值，再汇总反向足速。轴投影去掉步态侧摆，原始二维向量也保留在 JSON。

物理假设是支撑脚世界速度近零，因此角色根速度近似等于根相对足速度的相反数。这里的速度是**推断标定初值**，不是游戏原作记录的根运动。采样约 30 Hz，run/shoot/rush 只有每脚 1–3 个稳定样本，不能用小数位数表达真实精度。循环终点足踝闭合误差最大 0.131 cm，使用循环差分是合理近似。

表中相位均为 `[0,1)`，时间等于相位乘周期；前为 +X，后为 −X，左为 −Y，右为 +Y。`marker L/R` 为足踝在移动轴前极值的速度反向初值；`支撑 L/R` 为踝高进入支撑带的初值。二者都不是认证的 authored contact，不能视为精确脚底落地。

| 源片段后缀 | 周期(s) | 轴速度(cm/s) | 周期根位移(cm) | marker L/R | 支撑 L/R | 稳定样本 L/R | 两脚速度差 |
|---|---:|---:|---:|---|---|---|---:|
| aim_walk_f | .93333 | +151.37 X | +141.28 X | .5183 / .9967 | .5357 / .0171 | 5 / 13 | 28.5% |
| aim_walk_b | .93333 | −139.07 X | −129.79 X | .9049 / .4071 | .1878 / .4874 | 6 / 13 | 25.1% |
| aim_walk_l | .93333 | −119.83 Y | −111.84 Y | .8707 / .4608 | .1818 / .5210 | 6 / 8 | 9.9% |
| aim_walk_r | .93333 | +119.01 Y | +111.08 Y | .4588 / .9699 | .4442 / .0084 | 5 / 8 | 8.7% |
| base_walk_loop | .66667 | +183.18 X | +122.12 X | .5053 / .9936 | .5500 / .0442 | 4 / 7 | 29.5% |
| base_run_loop | .66667 | +424.30 X | +282.87 X | .3133 / .8150 | .3517 / .8823 | 1 / 1 | 2.1% |
| base_rush_loop | .60000 | +560.23 X | +336.14 X | .7845 / .2803 | .8333 / .3069 | 2 / 1 | 9.0% |
| shoot_run_f | .66667 | +400.95 X | +267.30 X | .3271 / .8296 | .3342 / .8589 | 1 / 2 | 0.05% |
| shoot_run_b | .66667 | −285.63 X | −190.42 X | .1708 / .6925 | .3624 / .7491 | 2 / 3 | 32.7% |
| shoot_run_l | .66667 | −271.58 Y | −181.05 Y | .1547 / .6700 | .3654 / .7564 | 1 / 3 | 39.1% |
| shoot_run_r | .66667 | +427.24 Y | +284.83 Y | .3262 / .8256 | .3500 / .8500 | 1 / 1 | 2.8% |

shoot_run_b/l 的原生两脚速度差已分别约 19.6%/22.3%，V2 后为 32.7%/39.1%，因此不能声称存在唯一可信的平地速度。两条必须保留标定限制；后、左与前、右速度也不能为了数值对称而统一。前跑、右跑与普通跑左右脚较一致，但因样本少，仍标记低采样置信。`root_motion_speed_calibration_required` 明确记录少样本或两脚差 ≥15% 的条目。

## 实际 Lyra 资产契约

- 132 条已采集契约中，72 条含 `Distance`，10 条含 `DisableLegIK`，2 条含 `GroundDistance`，8 条各含 `RemainingTurnYaw`、`TurnYawWeight`。
- `MM_Rifle_Jog_Fwd`、`MM_Rifle_Walk_Fwd` 均启用根运动、`force_root_lock`、REF_POSE 根锁，**不含 Distance 曲线**。稳态循环无需为了匹配 Lyra 而捏造 Distance。
- Rifle Jog Fwd 原片长 1.7s，有 6 个 L/R marker 与 6 次 FootPlant；源单循环仅一左一右。不能把原片的三轮脚步全按时长缩放进源的一轮。
- 原 Jog Fwd 的 marker L/R 首组相位约 `.160/.321`，FootPlant 约 `.125/.279`，二者不是同一事件。建议各循环一对 marker 用表中反向初值、一对 FootPlant 用支撑初值，并保留可调配置。
- FootPlant 需要真正的 `AN_FootPlant_Left/Right` notify 对象，以及对应的 `LyraContextEffects` 对象。单复制字符串名称不等价。后者需要保留 foot socket、trace、effect tag 等配置；`AnimNotify_LyraContextEffects.cpp:70` 直接按 `bAttached/SocketName` 选取 trace 起点。
- 原 Jog Fwd Start 的 Distance 约 −0.595→1149.697cm；Stop 约 −105.429→0cm。它们是原片独有的行程数据，不能直接缩放、套用到源原地 start/end。
- Jump Start 的 `DisableLegIK` 为常量 1；Landing 含 `DisableLegIK/GroundDistance`。源 jump/fall 不能仅凭同名替换、丢失这些图逻辑所依赖的曲线。

## 推荐适配边界

稳态跑步可用实际 `shoot_run_f/b/l/r`，普通 run 可用 `base_run_loop`；步行可用实际 aim_walk 四向。循环需要非零根运动速度才能满足当前 Stride Warping 的图契约。UE 5.8 的 `AnimNode_StrideWarping.h:55` 明确 `StrideScale = LocomotionSpeed / RootMotionSpeed`，默认 `MinRootMotionSpeedThreshold=10`，且默认 `bDisableIfMissingRootMotion=true`。

如果用本次估计重建线性根轨，令 root translation = velocity × time，并按照现有 Lyra 的提取/根锁设置使用，使根位移供 stride warping 计算，同时角色仍由移动组件驱动。必须检查根运动属性实际提取为非零，且循环 mesh 不产生累积位移或回跳；只打开 enable_root_motion 而保留全零根轨不足以修复该问题。

起步、急停、转向、landing 的距离匹配暂留原 Lyra fallback；后续只有取得可验证的真实根轨/接触数据并重建相关契约后，才扩大替换。不能从本稳态速度估计虚构这些片段的 Distance/GroundDistance 曲线。

## 本轮验证范围

纯 Python 分析命令 Exit 0，23 条全部 ContactV2，11 条循环数值有效，全部输入 SHA256 已记录。没有运行 UE 编译或自动化测试，没有启动编辑器或进行视觉检查；资产写入、图绑定、运行验证由主集成流程另行记录。
