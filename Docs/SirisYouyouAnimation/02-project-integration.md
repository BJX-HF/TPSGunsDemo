# 瑟瑞丝·悠游动作替换：项目接入调查

调查日期：2026-10-24。范围：源码、既有脚本与 UE 命令行只读资产审计；不执行视觉检查。

## 引擎与已有工作保护

- 项目 `TPSGunsDemo.uproject` 的 `EngineAssociation` 为 `5.8`。
- 本机 `D:\UE_5.8\Engine\Build\Build.version`：5.8.2 / Changelist 56702186。
- 工作区存在大量用户已有修改，包括共享 Pawn/Experience、AK47 模型/材质/图标/枪声、后坐力与武器源码，以及未跟踪的 Siris 全套资产。不得重置、覆盖或把它们当作本次新建内容。
- 本次仅新增 `AnimationTools` 下审计/检查/映射准备脚本和此调查文档；不修改 Content 或运行逻辑。

## 当前实际接入结构

```text
B_ShooterGame_Perf -> HeroData_ShooterGame -> B_Hero_ShooterMannequin
  LyraPlayerController -> B_Siris_PlayerAppearance -> B_Siris_CharacterPart
  LyraPlayerBotController -> B_PickRandomCharacter -> Manny / Quinn

Pawn主Mesh: SKM_Manny_Invis + ABP_Mannequin_Base（原Lyra状态机/武器层）
  -> Siris子Actor: SK_Siris_Youyou + ABP_Siris_Youyou
       -> RetargetPoseFromMesh(RTG_Siris_Youyou)
       -> 31个AnimDynamics节点
```

关键资产路径：

| 用途 | UE资源路径 |
|---|---|
| 玩家外观选择 | `/Game/Characters/Siris_Youyou/Blueprints/B_Siris_PlayerAppearance` |
| 可见部件 | `/Game/Characters/Siris_Youyou/Blueprints/B_Siris_CharacterPart` |
| 可见Mesh/骨架 | `/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou`、`SK_Siris_Youyou_Skeleton` |
| 可见动画蓝图 | `/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou` |
| 实时重定向器 | `/Game/Characters/Siris_Youyou/Animations/RTG_Siris_Youyou` |
| 专用Manny源Rig | `/Game/Characters/Siris_Youyou/Rig/IKR_Manny_SirisSource` |
| Siris目标Rig | `/Game/Characters/Siris_Youyou/Rig/IKR_Siris_Youyou` |
| 实际原版动画驱动 | `/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base` |
| 武器共享层 | `/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase` |
| 步枪具体层 | `/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers` |
| 既有离线预览动作 | `/Game/Characters/Siris_Youyou/Animations/Retargeted/*` |

`Retargeted` 内现有动作由 Lyra 离线烘焙得到，用于预览；运行时蓝图消费父级 Manny 最终姿态。因此只替换这些预览动画不会替换玩家游戏内动作。

## 当前骨架与自定义约束

模型来自 `SourceArt/Characters/Siris_Youyou/MMD/瑟瑞斯-悠游/瑟瑞斯-悠游a1.0.pmx`，经 Blender 转为 FBX。当前 FBX 是 MMD 日文骨架；不能把尘白禁区原生动作直接指定到该骨架并假设兼容。

- 厘米规范化文件为 `Converted/SK_Siris_Youyou_Centimeters.fbx`，额外 Armature 根 `SirisYouyou_Skeleton` 已消除 100 倍缩放。
- 重定向根为 `腰`；身体根为 `全ての親`；躯干起点 `上半身`。
- 真正蒙皮的腿链为 `足D_L/R -> ひざD_L/R -> 足首D_L/R`。无 D 的 MMD 腿骨为控制骨，不应作为最终蒙皮驱动链。
- 足趾独立 `足先EX_L/R`；高跟鞋保留参考姿态，脚目标比 Manny 高 7.322 cm。
- 手链为 `腕_L/R -> 手首_L/R`，IK 从 `肩P_L/R` 开始；排除 `腕捩_`、`手捩_` 扭转辅助骨。
- 10 条指链由 `親指０/親指２`、`人指１/人指３`、`中指１/中指３`、`薬指１/薬指３`、`小指１/小指３` 的 L/R 对应组成。
- `LyraCosmeticWeaponAttachment.h` 识别部件 Actor 标签 `SirisWeaponFit`，创建隐藏 `CosmeticWeaponDriver` 继承 Manny 最终姿态；武器整体缩放 0.82、相对主 Mesh Z 偏移 +12 cm。现有手部 IK 目标使用同样变换。此标签与动画层选择用的 GameplayTags 是不同系统。
- `LyraWeaponInstance` 的 `EquippedAnimSet`/`UneuippedAnimSet` 通过 `FLyraAnimLayerSelectionSet` 按 Cosmetic GameplayTags 选择具体 Linked Anim Layer；无匹配时使用默认层。
- `ABP_ItemAnimLayersBase` 已有项目后坐力和双手 IK 适配；应复制并沿用当前工作区版本，不从 Lyra 原版重新覆盖。

## 可落地替换路线

1. **先获得来源骨架与动作的成对导出。** 原生动作、SkeletalMesh/骨架、参考姿态、帧率、时长、root motion/additive 语义及原路径全部保留。记录原文件 SHA256。来源骨架需与动作匹配；单独导出 animation 文件不足以建立可靠重定向。
2. **独立导入命名空间。** 建议 `/Game/Characters/Siris_Youyou/Animations/SnowbreakSource`，原生 Mesh/Skeleton/Rig 与现有 MMD Mesh/Skeleton 分开。先验根缩放、方向、参考姿态、实际蒙皮骨；任何导入都禁止更新现有 MMD Skeleton 的参考姿态或合并未知骨树。
3. **优先接到现有驱动链。** 为原生骨架创建专用源 Rig，先把待机/移动/跳跃/持枪动作离线重定向到 Manny Skeleton，输出到新的 `SnowbreakManny` 目录。继续使用现有 Manny -> MMD 实时转换和 31 条动态骨逻辑。这会形成两次骨架转换，必须按关节/握点/足底实际采样判断是否满足动作保真要求。
4. **玩家专用动画层。** 复制当前武器/无武器 Linked Anim Layers 到 Siris 专用目录，替换其中真实引用的序列。给 Siris 外观增加专用 Cosmetic GameplayTag，并在所用武器层选择规则中优先选 Siris 层。Bot 仍命中原默认层。具体标签选择接口需结合角色部件蓝图当前结构实现，不能只加 `SirisWeaponFit` Actor 标签。
5. **补足 Lyra 动画语义。** Lyra 的 Start/Stop/Pivot/Jump/瞄准/换弹并非只靠几个循环动作；逐项映射来源动作和状态机用途。处理距离匹配曲线、TurnYaw/足锁曲线、Sync Markers、根运动设置、additive 基准、Montage Slots 和 gameplay Notify；来源动作缺失时明确保留 Lyra 对应动作，不能把待机复制成所有状态。
6. **挂枪与反冲回归。** 来源持枪姿态与 AK47 握把布局不同，重定向后仍需按当前 0.82/+12 cm 驱动定位。只换动作可能产生左手握点漂移、枪托穿头或高跟鞋反折，应检查手部目标/握把接口。
7. **后续如需直接驱动 MMD。** 可另建 Siris 原生状态机、直接使用已重定向到 MMD 的动作，并保留末端动态骨；同时补齐 Lyra 数据访问、武器层、根运动、IK 和双手武器变换。这是更大改动，不能以给现有 RetargetPoseFromMesh 替换单个 SequencePlayer 完成。

## 不应复用的部署脚本

`rebuild_siris_blueprint*`、`reparent_siris_blueprint.py`、`remove_random_character_component.py` 是废弃的共享 Pawn 直接替换方案。`restore_lyra_siris_runtime.py` 是修复现有 Lyra 驱动的脚本，可能重建玩家/Bot 路由并恢复原版驱动，不能在新动画接入后无条件执行。`retarget_siris_anims.py` 的方向是 Lyra -> MMD 离线预览，不能替代 Snowbreak -> Manny 的新流程。

## 验证命令

以下使用匹配引擎，无窗口、无 PIE、无视觉验收。

```powershell
$project = 'D:\TPSGunsDemo\TPSGunsDemo\TPSGunsDemo.uproject'
$editorCmd = 'D:\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$tools = 'D:\TPSGunsDemo\TPSGunsDemo\SourceArt\Characters\Siris_Youyou'
& $editorCmd $project -run=pythonscript "-script=$tools\AnimationTools\audit_project_animation.py" -unattended -nullrhi -NoSound -stdout

# 现有基线的蓝图编译与骨架/材质/路由验证（脚本不会保存资产）
& $editorCmd $project -run=pythonscript "-script=$tools\Tools\validate_siris_fix.py" -unattended -nullrhi -NoSound -stdout

# 真实临时World内的角色部件装配与姿态/蒙皮数值验证
& $editorCmd $project -run=LyraSirisPhysics -ValidateRuntime -unattended -nullrhi -NoSound -stdout

# 仅在运行源码发生变化后需要编译
& 'D:\UE_5.8\Engine\Build\BatchFiles\Build.bat' LyraEditor Win64 Development $project -WaitMutex -NoHotReloadFromIDE
```

新审计输出 `Saved/SirisYouyouAnimation/project-animation-audit.json`：精确骨架层级/局部与全局参考变换、当前图节点/序列引用、武器动画层规则、玩家/Bot路由、预览动画引用者，以及被审计资产前后哈希。现有检查报告 `Saved/SirisFixValidation.txt`、`Saved/SirisRuntimeValidation.txt` 会覆盖同名旧报告；交付时须注明执行日期。现有验证器硬编码“原版 Lyra 驱动”和旧测试动作，新动作接入后必须相应扩展，不能将旧测试通过解释为已验证新来源动作。

本次没有原生来源动作可用于实际重定向验证。没有启动编辑器窗口、运行用户地图或执行视觉验收。

## 2026-10-24 实际执行结果

- `audit_project_animation.py` 在匹配的 UE 5.8.2-56702186 命令行执行成功，退出码 0；报告 `errors=[]`。740 个被审计既有 uasset 的执行前后 SHA256 一致，`changed_asset_files=[]`。
- 当前 UE Siris Mesh 为 540 骨；Manny 为 161 骨。Siris AnimBP 为 1 个 RetargetPoseFromMesh、31 个 AnimDynamics、0 个 SequencePlayer、0 个状态机。驱动 `ABP_Mannequin_Base` 保留 1 个状态机。
- `Retargeted` 中有 64 个 AnimSequence，审计的 AssetRegistry 引用者列表全部为空。
- AK47 实际使用 `/ShooterCore/Weapons/Rifle/B_WeaponInstance_ak47`，其 `equipped_anim_set.default_layer` 是 `ABP_RifleAnimLayers`；命中 `Cosmetic.AnimationStyle.Feminine` 时选 `ABP_RifleAnimLayers_Feminine`。未装备对应 `ABP_UnarmedAnimLayers` 及其 Feminine 变体。`B_ak47` 本身是武器 Actor，不包含角色动画层选择属性。
- 本机 `D:\Blender\blender.exe` 是 Blender 4.2.23 LTS，已有 `D:\Blender\4.2\scripts\addons_core\io_scene_psk_psa` 7.1.0，无需安装插件即可准备 PSK/PSA 路线。
- `inspect_fbx_skeleton_blender.py` 对当前厘米 FBX 的无窗口检查成功，退出码 0。FBX 有 1 个 Armature、539 骨、2 个根（`操作中心`/`全ての親`），0 个动作；UE 导入额外 Armature 根后为 540 骨。骨矩阵全部为有限数。该检查证明工具可读当前目标参考模型，不构成新来源动画兼容性验证。
- `prepare_animation_mapping.py` 成功生成 134 个待映射的原版动作/AimOffset等依赖候选；当前 `mapped_count=0`。输出包含 Siris 专用层复制目标、AK47/Rifle 动画层现有规则及插入专用标签规则的提案，保留原默认层与原规则。它只写 JSON，尚不修改任何资产。

补充无窗口命令：

```powershell
& 'D:\Blender\blender.exe' --background --factory-startup --python-exit-code 1 --python "$tools\AnimationTools\inspect_fbx_skeleton_blender.py" -- --input "$tools\Converted\SK_Siris_Youyou_Centimeters.fbx" --output 'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisYouyouAnimation\current-mmd-fbx-inspection.json' --project-audit 'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisYouyouAnimation\project-animation-audit.json'

& 'D:\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe' "$tools\AnimationTools\prepare_animation_mapping.py" --audit 'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisYouyouAnimation\project-animation-audit.json' --output 'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisYouyouAnimation\animation-mapping-plan.json'
```

`inspect_fbx_skeleton_blender.py` 可对工具链导出的新来源 FBX 再运行，输出骨层级、局部矩阵、单位/Armature缩放、动作帧范围及骨轨道清单，并和项目审计比较骨名/父子关系。骨名一致并不足以判定参考姿态、轴向、单位或动作语义兼容。

映射文件格式为从原版 UE 包路径到已导入 Manny 骨架新动画包路径的 JSON 对象，传给 `prepare_animation_mapping.py --mapping <文件>`。只接受审计中已发现的原版资源，以及 `/Game/Characters/Siris_Youyou/Animations/SnowbreakManny/` 内的新来源路径；实际资产存在性、Skeleton与曲线语义仍由后续 UE 导入/数值验证检查。
