# 瑟瑞斯·悠游 / Siris - Freefin：包内身份与动作范围审计

## 结论

当前官方客户端 `3.6.0.215` 的包内配置明确将 **Siris - Freefin / 瑟瑞斯-悠游** 映射到 **CharacterID 1213、资源名 girl013b、默认外观 ID 721301**。`girl133` 是本地化键，不是骨架/模型目录名；`girl013`、`girl013a` 以及 `girl013b_02/_03` 不能合并成默认外观动作来源。

审计仅静态读包、导出属性/配置；没有转换动画，没有启动游戏或 UE 编辑器，也没有修改项目 Content/Source。输出独立保存在 `Saved/SirisYouyouAnimation/IdentityAudit`。

## 可复核的身份链

| 包内文件或属性 | 实际值与意义 |
| --- | --- |
| `Settings/all_language/ui/card.txt` 行 173、175、177 | `girl133` = 瑟瑞斯 / Siris；`girl133_title` = 悠游 / Freefin；`girl133_suits` = 瑟瑞斯-悠游 / Siris - Freefin |
| `Settings/item/templates/card.txt` 行 39 | `Genre=1, Detail=13, Particular=3, Level=1`，`I18n=card.girl133`，`AppearID=1213` |
| `Blueprints/Character/CharacterTemplate` 的 `Rows["1213"]` | `ID=1213`，`ResNameDec="girl013b"`，`GirlType="girl013b"`，`Character_WwiseGroupName="youyou"`，`CharacterClass=/Game/Blueprints/Character/Hero/girl013b/BP_Girl013b.BP_Girl013b_C` |
| 同一 CharacterTemplate 行的 `Skeletal` | `/Game/Characters/Girl/girl013b/girl013b_body01_skm.girl013b_body01_skm` |
| `Settings/all_language/ui/cardskin.txt` 行 351 | `skin13301` = 瑟瑞斯-悠游 / Siris - Freefin；行 354 的 `skin13302` = 碧波浮游 / Azure Drift |
| `Settings/item/templates/card_skin.txt` 行 119 | 默认外观 `I18n=cardskin.skin13301`，`AppearID=721301` |
| `Blueprints/Character/CharacterSkinTemplate` 的行 `瑟瑞斯-悠游-DLC32` | `ID=721301`，`CharacterID=1213`，`CharacterAnimSuffix=""`，`bIsOrigin=true` |
| `PreloadConfig/Characters/1213` 的 `Properties.AssetsToPreLoad` | 明确引用 `BP_Girl013b`、`BP_Girl013b_Head` 与 `AM_girl013b_skill*`，与上述 ID、资源名一致 |

上述 TSV 全部来自成功解密的官方 Pak。UTF-8 本地化文本及 DataTable 的 Unicode 行名用于显示名证明；CharacterTemplate 中部分旧 ANSI 中文属性被当前解析器显示为乱码，因此没有以那些乱码字段作身份依据。

提炼的原始字段和值保存在本目录 `character-identity-evidence.json`，包含完整 TSV 行、源路径和行号、CharacterTemplate 核心字段、三个外观 DataTable 行。

## 默认服装与其他外观的边界

默认 `CharacterSkinTemplate` 行 721301：

- `CharacterSkinMesh_Body_Gameplay` = `girl013b/girl013b_body01_skm`；菜单/展示 `CharacterSkinMesh_Body` = `girl013b/girl013b_h_body01_skm`。
- `CharacterSkinAnimInstanceClass_Body_Gameplay` = `Hero/girl013b/ABP_Girl013b_Phy`。
- `CharacterSkinMesh_Head_Gameplay` = `girl013b/girl013b_face02_skm`；展示头部 = `girl013b_face01_skm`。
- `_AllAges` 字段指向同目录 `_a` 网格；它们是单独网格引用，不能由文件名相似直接替换。
- `瑟瑞斯-悠游-碧波浮游-DLC32` 是独立行 `ID=721302`、`CharacterAnimSuffix="_02"`；第三套外观为 `ID=721303`、后缀 `_03`。默认动作审计排除这两个外观目录。

## 骨架与动画蓝图链

已成功读取基础 Hero 目录 111 个资产的 metadata，无解析失败。另读取 CharacterTemplate、CharacterSkinTemplate、三个动画预加载资产、角色预加载资产、基础网格/骨架、共享动画蓝图。

1. `BP_Girl013b` 的 `SkeletalMeshComponent CharacterMesh0.Properties`：`SkeletalMesh=girl013b_body01_skm`，`AnimClass=ABP_Girl013b_Phy_C`。
2. `ABP_Girl013b_Phy` 的默认对象：`AnimGraphNode_LinkedAnimGraph.InstanceClass=ABP_Girl013b_C`，`Tag="MainAnimInstance"`。
3. `ABP_Girl013b` 的 `SuperStruct` = `ABP_GirlBaseEXSpine3_C`；共享 graph 的原生父类 = `/Script/Game.GameCharacterAnimInstance`。
4. `ABP_Girl013b` 与 `ABP_Girl013b_Phy` 的 `Properties.TargetSkeleton` 均为 `girl013b/girl013b_body01_skm_Skeleton`；基础网格 `girl013b_body01_skm.Properties.Skeleton` 也指向同一骨架。
5. Phy graph 额外链接 `ABP_Girl013b_SkillEffectLinkedAchieve`（技能层）与 `BS_girl013b_wp04a_lean_skill01`，并含 KawaiiPhysics/PhysicsControl 相关节点。这些是蓝图、IK、物理层依赖，不能因导出 AnimSequence 成功就认为它们已被离线动画重建。

共享 locomotion graph 本身主要依赖运行时变量和 linked layers；当前属性中未发现硬编码至另一装甲的身体 AnimSequence。默认 `PreloadConfig/CharacterAnims/girl013b_wp04a` 则明确列出 **205 个资产引用**，其中 **158 个在基础 `Characters/Girl/girl013b/` 目录**，涵盖方向移动、瞄准、射击、起停、跳跃、掩体及技能。该预加载列表没有引用 `girl013` / `girl013a` 的身体动画。

## 动作范围与独立查漏

完整基础目录 `Characters/Girl/girl013b/(Anim|AnimPartNN)` 的索引含 **167 个 uasset 候选**。按名字分类如下；这是索引审阅，最终资产类型仍以导出器 metadata 的 `Type=AnimSequence` 为准：

| 分类 | 候选数量 |
| --- | ---: |
| 技能 | 37 |
| 待机与姿态过渡 | 30 |
| 普通移动、起停、冲刺、转向 | 19 |
| UI/展示/胜利 | 16 |
| 掩体 | 14 |
| 射击 | 13 |
| 瞄准 | 11 |
| 受击/死亡 | 10 |
| 换弹 | 6 |
| 跳跃/下落 | 6 |
| 出场/特殊基础动作 | 4 |
| 其他 | 1 |

清单见 `default-animation-candidates.json`，逐项记录源路径、名字分类、是否在默认 wp04a 预加载列表、名字是否提示 additive。

查漏要点：

- 不应只把 158 项默认 wp04a 预加载身体引用当成全量白名单。基础目录另有 **wp04b 的 3 段换弹**，Hero 的 `AM_girl013b_wp04b_001_reload` 明确引用它们。
- 有 **6 组相同 basename 的 UI 动作**同时存在于 `Anim/` 和 `AnimPart00/`。导出和 FBX 转换须保留源目录/唯一键，不能仅按 basename 去重或覆盖。
- `_add` 的动作需结合实际 `AdditiveAnimType`、参考姿态及上层 graph 使用，不能一概当作完整身体动作。
- 已解析 Hero graph/Montage 共发现 **95 个不同 AnimSequence 目标**：90 个在基础身体目录，另外 5 个属于 `Props/Girl/girl013b_prop01/Anim` 的动力翼板（`skill01_start`、`skill01_turn_l/r`、`skill01_move_loop`、`skill01_base_add`）。未发现其他装甲身体动画混入。引用边及具体 JSON 字段保存在 `default-animation-reference-audit.json`。
- 翼板动作属于附属道具骨架，应独立保存。当前补下载 Props 包用于补齐引用，主体的人形重定向不能使用这些道具轨道。
- `_02` 泳装交互、`_03` 外观、其他装甲 `girl013/girl013a` 和脸部/道具骨架，均不能因为名字含 Siris 就混入默认身体动作集合。

## 原始审计输出

- `IdentityAudit/ConfigRaw`：5590 个原始配置/脚本文件提取成功，0 失败；包括本地化及 item 配置。
- `IdentityAudit/CharacterMetadata`：角色/动画预加载 4 个资产，0 失败。
- `IdentityAudit/HeroMetadata`：基础 Hero 111 个资产，0 失败。
- `IdentityAudit/BaseDependencies`：共享 graph、身体网格和骨架 3 个资产，0 失败。
- `IdentityAudit/CharacterTemplateMetadata`、`SkinMetadata`：角色表及外观表。
- `IdentityAudit/parsed-animation-reference-edges.json`：从上述已解析属性中收集的动画、Montage、BlendSpace、骨架及网格引用边。

实际使用 SnowbreakExport 的 `inventory`、`raw` 与 `metadata` 模式，固定 `GAME_Snowbreak`，每次均保留独立目录和 runs 清单；未执行 `export`。最终动画导出数量、格式与采样验证由导出工具报告单独记录。
