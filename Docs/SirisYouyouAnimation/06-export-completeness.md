# 原生动画导出完整性独立复核

本报告为只读复核，未修改导出源、未重复转换动画。身份依据见 `05-character-identity.md`；初始 167 项检查结果见 `export-completeness-audit.json`，执行脚本保存在 `Saved/SirisYouyouAnimation/IdentityAudit/audit_export_completeness.py`。其后完成 Props/CorrectivePoses 正式归档，当前根 manifest 为 **217 条 AnimSequence**；初始检查快照不代表当前根 manifest 仍只有 167 条。

## 初始 Base 清单已通过

| 检查 | 实际结果 |
| --- | --- |
| 根 `source-animation-manifest.json` 的 AnimSequence | 167 项 |
| `source_object` 唯一性 | 167 / 167 唯一 |
| 规范化源包路径唯一性 | 167 / 167 唯一 |
| `UEFormat/Base` 与 `Saved/SirisYouyouAnimation/SirisFreefinUEFormat/Base` | 517 个文件逐项 SHA256 完全一致 |
| 167 项元数据 `Type`、帧数、Skeleton 与 manifest | 全部一致，Type 均为 AnimSequence |
| `.ueanim` 配套文件存在、长度与 manifest SHA256 | 167 / 167 通过 |
| 基础 `girl013b/(Anim|AnimPartNN)` 索引覆盖 | 167 个候选全部在 manifest，缺失 0 |
| 同 basename UI 片段 | 6 组均保留独立源对象和输出路径，没有覆盖 |
| 基础 Hero 直接引用的 95 个不同 AnimSequence | 全部覆盖：基础身体目录 90，动力翼板目录 5 |
| 其他装甲混入检查 | 未发现 `girl013`、`girl013a`、`girl013b_02`、`girl013b_03` 动画混入当前默认 Base 清单 |

167 项绑定分布为 116 个战斗身体、20 个展示身体、20 个 face01、11 个 face02。face02 Skeleton 的对象路径位于 `girl013b_face02_skm.9` 包内；不能因为包名不以 `_Skeleton` 结束便将其误判为身体骨架。展示身体、战斗身体、脸部和道具动作需要按各自实际 Skeleton 处理。

## 95 个直接引用的闭合情况

该集合只统计已解析 Hero metadata 中属性目标类型明确为 `AnimSequence` 的引用，经源包路径规范化后去重。Montage、BlendSpace、函数对象及蓝图引用不计入这 95 项。

- 90 项基础动作在归档后的 `UEFormat/Base` 和根 manifest 中找到；源 metadata Type、目标 Skeleton、`.ueanim` 文件和 SHA256 均已核对。
- 5 项动力翼板动作在 `Saved/SirisYouyouAnimation/SirisFreefinUEFormat/Props` 找到：`girl013b_prop01_wp04a_skill01_base_add`、`skill01_move_loop`、`skill01_start`、`skill01_turn_l`、`skill01_turn_r`。5 项均为 AnimSequence，配套 `.ueanim` 存在，绑定 `girl013b_prop01` 道具骨架；机器报告保存各自 SHA256。
- Props 本批 metadata 中共有 46 个 AnimSequence。这里仅检查上述有限的 5 项直接引用闭合，不追踪无关场景和环境演出。

原始导出器保存的 `results.json` 内文件路径仍指向 Saved 原输出；Base 归档文件与 Saved 已逐个哈希比对，根 manifest 则提供归档后的绝对路径。不能只读旧 results 中的路径便误判归档缺文件。

## 发现的额外范围缺口

初始导出筛选为 `Anim/AnimPart00`，因此 **`Characters/Girl/girl013b/Pose/` 的 8 个支持资产不在167项 Base清单中**。独立 metadata 读取 8 / 8 成功，确切类型如下：

| 资源 | Type | 帧数 |
| --- | --- | ---: |
| `girl013b_Calf_L_POSE` | AnimSequence | 12 |
| `girl013b_Calf_R_POSE` | AnimSequence | 12 |
| `girl013b_Forearm_L_POSE` | AnimSequence | 10 |
| `girl013b_Forearm_R_POSE` | AnimSequence | 10 |
| 以上4项各自的 `_PoseAsset` | PoseAsset | 不按普通逐帧动作统计 |

这些是绑定同一战斗身体 Skeleton 的小腿/前臂纠正姿态支持资源。它们不是缺失的 locomotion，也不混进167项初始 Base 清单；最终已作为独立 CorrectivePoses 归档，见下节。

## 最终归档收尾复核

已读取正式根 manifest、`archive-integrity.json` 和 BodyArchive 转换报告，确认以下最终状态：

| 范围 | 最终状态 |
| --- | --- |
| `UEFormat/Base` | 167 条 AnimSequence，517 个文件 |
| `UEFormat/Props` | 46 条 AnimSequence，另有 3 条 Montage，154 个文件 |
| `UEFormat/CorrectivePoses` | 4 条 AnimSequence + 4 条 PoseAsset 的 metadata/raw 支持数据，35 个文件 |
| 根 `source-animation-manifest.json` | 217 条 AnimSequence，217 条伴随导出，errors 为空 |
| `Cooked/Base`、`Cooked/Props` | 分别保留 182、51 个原始包，用于保留 cooked 原始语义和后续复核 |
| `FBX/BodyArchive` | 99 条绝对身体动画已转换；17 条明确 additive 身体动画保留源数据、暂不烘焙 FBX |
| 23 条优先 locomotion FBX | 在独立目录提供便捷取用副本，不额外计为源动作 |
| `archive-integrity.json` | 1309 个文件、879,463,486 字节的 Saved→正式归档 SHA256 一致，errors 为空 |

17 条 additive 的源 JSON 与 CUE UEAnim additive 标记存在矛盾；不能据 UEAnim 头部将它们当普通绝对姿态直接转换。原 cooked、metadata、UEAnim 均保留，但没有声称这些 UEAnim 已完整无损解码 additive/base-pose 语义。PoseAsset metadata/raw 的保存也不等于已恢复 UE5 可编辑 PoseAsset。

正式支持资源路径为 `SourceArt/Characters/Siris_Youyou/ExtractedAnimations/UEFormat/Props` 和 `CorrectivePoses`；旧 `Pose` 探针不作为最终交付。前述 95 个直接 AnimSequence 引用已由最终 Base+Props 覆盖。

## 审阅边界

- 未转换为可编辑 UE5 动画蓝图的 Montage/BlendSpace 配置不作为动作丢失。真实动作帧数据、图配置、通知、additive语义及物理层是不同验收项。
- `.ueanim` 配套文件和复制完整性通过，不代表所有压缩/additive语义均已无损解码，也不代表已验证所有 FBX、重定向、UE5运行时驱动或视觉表现。
- 角色身份、导出完整性、项目编译/自动测试、视觉验收分别记录；本审阅未启动编辑器做视觉检查。
