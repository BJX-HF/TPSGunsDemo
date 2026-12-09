# 运行适配候选与准备状态

## 当前状态

本文件记录 2026-10-24 的适配方案与准备过程。**17 个槽位已正式应用**：新增 17 条 clip 与 2 个 Siris 动画层，角色 part 与 AK47/rifle 路由规则共 3 个既有资产已保存；apply exit 0。源导入、Manny ContactV2、Prepared 与最终部署资产分开保留，原版 Lyra 资源继续保留。

早期准备流程曾在退出/shutdown 阶段发生 Python access violation，重试也触发过 prepared 输出所有权/哈希保护（拒绝覆盖 `SF_Rifle_Idle_ADS`）。这些为历史故障；后续 **V3 全部 17 条已生成并 exit 0**。报告有 success 字段仍不等于部署或运行验收成功，需分别记录报告、进程退出与实际引用验证。

对 V3 的独立 17 条验证发现 **10 条仅帧间 helper 位置超过 0.25cm 阈值，最大约 1.8cm**；失败项不是下身保留、rifle 握持或循环端点检查。原因指向较低采样率下 helper 轨与真实手脚轨的帧间插值差异。已采用 **V4 cycle 120Hz、idle break 60Hz** 重烘，V4 生成 exit 0；随后 fresh 独立验证 `prepared-pose-verification.json` 全部 **17 条、errors 0、success true，进程 exit 0**。位置 0.25cm、旋转 0.5° 保持原阈值，没有放宽。

最终实际 runtime 138 项断言、17 mesh/17 skin、8 provider/8 root lock，Failures 0、exit 0；fresh 路由检查 165 checks/0 errors、exit 0。完整 deployed pose 17/17 和根属性修正后 targeted pose 2/2 均成功、进程 exit 0。132 条原版 Lyra 序列哈希不变；初始 740 项中 739 未变、1 项预期 Siris part 修改，52 当前资产哈希通过汇总。详细证据见 `10-final-validation.md`。

最终报告已归档于 `Validation/Final-20261024`，原字节、阅读副本与 SHA256 分开保存；19 个来源文件、9 项成功 JSON 门槛、83 引用重写，24 个 Saved 引用在 manifest 明确保留。本次文档工作没有启动 UE、没有做视觉验收。额外 additive 修复不纳入这 17 个运行槽位，见 `09-additive-repair.md`：17 raw delta、11 参考还原 FBX、6 raw only；连同原 99 条，合计 110 条独立身体 FBX。

## 17 个目标槽位

下表源名均省略 `girl013b_wp04a_` 前缀。运行目标是 Manny 的 Rifle/Unarmed 动画层实际槽位；它们随后仍经现有 Siris 外观重定向链驱动模型，不是旧离线预览资产。

| 类别 | 数量 | 目标槽位 | 原始悠游来源 |
| --- | ---: | --- | --- |
| idle | 3 | Rifle Idle Hipfire、Rifle Idle ADS、Unarmed Idle Ready | `base_stand` |
| idle break | 2 | Rifle/Unarmed IdleBreak Fidget | `base_idle01` |
| Rifle 四向 jog | 4 | Rifle Jog Fwd/Bwd/Left/Right | `shoot_run_f/b/l/r` |
| Unarmed 四向 jog | 4 | Unarmed Jog Fwd/Bwd/Left/Right | 前向 `base_run_loop`；后/左/右 `shoot_run_b/l/r` |
| 空中循环 | 4 | Rifle/Unarmed Jump Start Loop、Jump Fall Loop | `base_jump_loop`、`base_fall_loop` |

合计 3 + 2 + 8 + 4 = **17 个替换目标，实际使用 9 条不同原生源序列**。已有 23 条优先动作导入/重定向不意味着 23 条全部适合当前状态机契约；start/end、步行等未纳入本轮目标。

源资产路径保留在 `/Game/Characters/Siris_Youyou/Animations/SnowbreakManny/ContactV2/`。准备副本位于 `SnowbreakPrepared/SF_*`；映射中的 `SnowbreakManny/SF_*` 是部署目标路径，不能仅因存在映射便宣称已接入运行引用。

## Rifle 上身与原生骨盆/下身

悠游源动作的武器语义为 pistol，不能将原生双手姿态直接当作 Lyra rifle 握枪。准备脚本 `SourceArt/Characters/Siris_Youyou/AnimationTools/prepare_lyra_source_clips.py` 对 Rifle 候选保留 Lyra rifle 的 `spine_01` 子树局部姿态；ADS 使用 ADS 模板，其余使用 Hipfire 模板。当前模板采用 cosine 往返采样，使循环端点姿态和模板时间速度连续。

骨盆、大腿、小腿、足部保留 ContactV2 的悠游重定向局部轨，保留原作步态和骨盆运动；这里的“原生下身”指这条来源链，不表示 Manny 骨架上直接使用未经转换的游戏骨骼。Unarmed 候选不叠加 rifle 上身。

为使 Lyra 现有 IK/武器图继续工作，按实际手脚变换烘焙 `ik_hand_gun`、`ik_hand_l/r`、`ik_foot_l/r`，并检查 rifle 双手相对位置/旋转、下身局部位置/旋转未改变。准备阶段下身位置差为 0、双手相对位置误差约 1e−13cm；最终 17 full + 2 targeted 独立姿态比较也已通过。这些是数值约束证据，不代替武器贴合或画面验收。

## ContactV2 足高修复

23 条优先动作已用 source-contact、统一身高比 ScaleGoals 和参考足踝高度偏移重定向。rush 的左右最低踝高差从 V1 的 9.571cm 降为 0.473cm；11 条平面循环均低于 0.68cm。V1 保留为历史证据，当前不混用 V1 与 V2 PoseSamples。

具体足部轨迹与支撑分析见 `07-foot-contact-and-root-motion.md` 和 `foot-support-estimates.json`。该报告是独立分析快照；本文件说明准备阶段采用的双脚等权汇总，两者不能混称同一种速度统计。

## 推断事件与根速度

每条循环仅添加一左一右 L/R marker，marker 使用足踝移动轴前极值反向相位；FootPlant 和配对 `LyraContextEffects` 使用踝高进入支撑带的推断时刻。保留 Lyra notify 对象的 socket/trace/effect 配置，不只复制名字；也不将原 Lyra 多步态 clip 的六组事件全部缩入源单周期。

事件来自踝轨推断，未取得 authored sole contact。尤其后跑、左跑的低支撑时刻和左右脚速度不完全对称，仍需后续运行检查及用户要求时的视觉验收。

原始循环根轨基本为零，不能只启用 root motion 属性便满足 Stride Warping。UE5.8 的步幅缩放需要 `LocomotionSpeed / RootMotionSpeed`，缺少根速度时默认停用。因此准备阶段以稳定支撑样本的反向足速度估算移动速度，**先求每脚稳健中位数，再对左右两脚等权平均**，避免支撑样本较多的一脚支配结果，最后沿对应移动轴重建线性 root translation = velocity × time。

| 候选循环 | 准备阶段轴速度(cm/s) | 一个 .666667s 周期根位移(cm，约) |
| --- | ---: | ---: |
| Rifle Jog Fwd | +400.848 X | +267.232 X |
| Rifle/Unarmed Jog Bwd | −350.572 X | −233.714 X |
| Rifle/Unarmed Jog Left | −356.231 Y | −237.487 Y |
| Rifle/Unarmed Jog Right | +427.243 Y | +284.828 Y |
| Unarmed Jog Fwd | +424.300 X | +282.866 X |

等权平均是为 Lyra stride warping 提供非零标定根速度的工程适配，**不是恢复原作真实行程**。后/左跑的两脚估速差仍约 33%/39%，平均并未消除该证据限制。不得将表内位移当作真实 Distance 曲线。最终八循环实际提取速度非零、MontagesOnly 根锁与跨 loop 属性检查已通过。Unarmed 左/右新副本显式启用根属性以供 stride warping，保持 force root lock，原 Lyra 片段未改。

## 保留的运行回退

本轮保留原 Lyra 的 start、stop、pivot/turn、crouch、landing，以及 AK/rifle 换弹和相关武器 Montage；其它未列入 17 目标的槽位也不凭名称批量替换。

这些状态依赖真实 `Distance`、`RemainingTurnYaw`、`TurnYawWeight`、`GroundDistance` 或复杂通知/武器握持语义。目前没有足够来源证据生成等价源曲线，不能用常量、线性猜测或按时长缩放原片行程来填充。空中持续循环仅保留常量 `DisableLegIK=1` 的已知契约；起跳/落地过渡继续使用回退。

## 最终非视觉检查与归档

V4 Prepared、正式 apply、实际 runtime、fresh routing、17 full + 2 targeted pose 和最终完整性汇总均已通过。位置 0.25cm、旋转 0.5° 阈值未放宽。源码/编译与自动化/运行结果见 `10-final-validation.md`；视觉验收未执行。

`archive_final_validation.py` 已执行 exit 0。它只接受显式传入且 `success=true`、无 errors 的 JSON 报告；其它日志作为单独 evidence 保存。阅读副本把已归档 source/mapping/report 引用改为正式位置，`/Game/` 对象路径保持原样。24 个无法/不应迁移的 Saved 引用仍保留并列入 manifest；归档成功不表示全部临时来源已迁移，也不代替上述 UE 行为验证。
