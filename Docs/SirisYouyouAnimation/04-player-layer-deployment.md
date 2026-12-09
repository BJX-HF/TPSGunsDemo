# Siris 专用动画层部署脚本与实际接入

脚本：`SourceArt/Characters/Siris_Youyou/AnimationTools/deploy_snowbreak_animation_layers.py`。默认 **plan**，只有明确传入 `-SirisMode=apply` 才执行资产修改。

**2026-10-24 最终状态：正式 apply 已成功 exit 0**，新增 17 动作、2 个 Siris 专用动画层，修改 `B_Siris_CharacterPart` 与 AK47/rifle 路由规则共 3 个既有资产。最终 runtime 138 断言、17 mesh/17 skin、8 provider/8 root lock，Failures 0；fresh routing 165 checks/0 errors，17 full + 2 targeted pose 均通过且进程 exit 0。132 条原版 Lyra 序列哈希未变，初始 740 项资产中 739 未变、1 项预期 Siris part 修改。报告已归档于 `Validation/Final-20261024`，详见 [10-final-validation.md](10-final-validation.md)。未执行视觉验收。

下文 API 探针和 detached 值测试是 **2026-10-24 正式 apply 之前的历史阶段**，当时没有运行 apply；后续实际接入和最终检查以本节及 10 报告为准。

## 初期接口调查（正式 apply 前）

- `B_Siris_CharacterPart` 继承 `ALyraTaggedActor`。`StaticGameplayTags` 通过 `IGameplayTagAssetInterface::GetOwnedGameplayTags` 进入 `FLyraCharacterPartList::CollectCombinedTags`；初期包含 `Cosmetic.AnimationStyle.Masculine` 和 `Cosmetic.BodyStyle.Medium`，正式 apply 后另追加 Siris 动画风格标签并保留原标签。Actor 的 `Tags`/`SirisWeaponFit` 是另一条接口。
- Rifle/Unarmed 具体层是继承 `ABP_ItemAnimLayersBase` 的数据蓝图，本地图只有 EventGraph、没有本地动画图节点。实际动作引用存于 CDO 的 `Idle_Hipfire`、`Idle_ADS`、`Jump_Start` 等直接属性、`Idle_Breaks` 数组，以及 `Jog_Cardinals` 等用户定义方向结构体。
- `BlueprintEditorLibrary.list_member_variable_names` 返回完整继承变量名，例如 `...ABP_ItemAnimLayersBase_C.Jog_Cardinals`。读取 CDO 时必须取最后一个点之后的变量名；`dir(CDO)` 不会列出这些蓝图变量。
- UE 5.8 Python 暴露 `StructBase.copy/export_text/import_text`。已实际在 detached 方向结构体副本上把一条动作引用替换成另一条已存在的 Manny 动作引用，并确认原 CDO 完全未变。用户结构体 GUID 字段名通过序列化 roundtrip 原样保留，不猜字段名。
- `LyraAnimLayerSelectionEntry`、`LyraAnimLayerSelectionSet` 可通过 Python 创建/复制，在 detached 选择集前插规则并保留原默认层与其余规则的测试已通过。
- `GameplayTagLibrary.break_gameplay_tag_container`、`make_gameplay_tag_container_from_array/from_tag` 可构建保留现有标签的新容器。未注册标签 `Cosmetic.AnimationStyle.SirisYouyou` 通过 `GameplayTag.import_text` 会变为空标签，不能假造。

## 映射清单

根对象要求：`schema_version=1`、`character="Siris-Freefin"`、非空 `mappings` 数组。每条映射须有：

| 字段 | 含义 |
|---|---|
| `replace` | 真正被当前 Rifle/Unarmed CDO 引用的原版 Lyra AnimSequence 包路径 |
| `source` | 已实际导入/烘焙到 **同一个 Manny Skeleton 资产**的新原生动作包路径 |
| `destination` | 将复制生成的 Siris 专用动作路径，必须位于 `/Game/Characters/Siris_Youyou/Animations/SnowbreakManny/`，且尚不存在 |
| `original_game_asset` | 原游戏导出对象身份/路径 |
| `source_file` | 现存原始导出片段的绝对文件路径，支持 FBX/PSA/UEANIM/UASSET |
| `source_file_sha256` | 此导出文件的真实 SHA256；脚本现场比对 |
| `semantic_review.role` | 与目标匹配的 `idle/aim/cycle/start/stop/pivot/turn/jump/transition` |
| `semantic_review.source_weapon` | 原动作使用 `none/pistol/rifle/wingboard` 中哪种装备 |
| `semantic_review.reviewed` | 完成动作语义核对后设为 true |
| `semantic_review.evidence` | 来源/动作含义核对的证据说明或报告路径 |
| `semantic_review.timing_and_markers_reviewed` | 已检查来源动作 Notify、Sync Marker 与状态机时序，完成后设为 true |
| `semantic_review.rifle_pose_fit_evidence` | 当来源并非 rifle、但映射进 Rifle 层时必填，记录上身/双手/当前0.82枪体适配的实际检查证据 |

不能用本地 Lyra 自身作为“原生替换”的同名源；脚本拒绝 `source == replace`。本脚本拒绝把手枪的 reload/fire/equip/melee、additive 或 AimOffset 当作普通步枪层序列。未支持的动作保留原版回退，另行实现 Montage/能力事件与武器语义适配，不能假装已全量替换。

## Plan 与 Apply 流程

Plan 会加载明确清单中的资产并预检：路径安全/唯一性、源资源存在且为 AnimSequence、源与原目标均绑定精确 Manny Skeleton、时长有效、additive/root-motion 语义兼容、原版使用的曲线/SyncMarker名称/Notify名称在新来源中存在，以及 manifest 明确记载动作与时序审核。没有映射、缺资产或不兼容立即失败。最终对原 Lyra root_motion=false 的 Unarmed 左/右循环采用明确的适配例外：仅新副本启用根属性供 stride warping，保留 MontagesOnly 与 force root lock；记录和八循环实际属性检查见 10 报告。

之后扫描当前层 CDO 的真实引用，只为被映射命中的层规划新副本；原生来源和层目的路径都禁止覆盖。输出 `Saved/SirisYouyouAnimation/deployment-plan.json`，包含原属性/资产引用、即将改动的 WeaponInstance/部件、精确默认层/规则和文件 SHA256。没有映射命中的条目会失败，不接受“复制了资产但没有驱动引用”的空部署。

Apply 前必须先在 `Config/DefaultGameplayTags.ini` 的 GameplayTagsSettings 区段注册：

```ini
+GameplayTagList=(Tag="Cosmetic.AnimationStyle.SirisYouyou",DevComment="Siris Freefin animation layers")
```

随后启动一个新的无窗口命令行进程，使标签表确实加载该标签。脚本拒绝未注册标签；它不会通过运行时瞬态标签掩盖配置缺失，也不自动改配置再假设当前进程已刷新。

Apply 仅允许运行在 `-run=pythonscript -unattended -nullrhi` 的独立进程，预检相关资产没有未保存修改并复核文件 hash。然后：

1. 将即将改动的共享 AK47/Rifle WeaponInstance、Siris 部件的 uasset/uexp/ubulk 及标签配置备份到新的 `Saved/SirisSnowbreakDeploy_<UTC>_<id>`，附逐文件 hash 和完整计划。
2. 复制 Manny 兼容新来源动作到明确 Siris 目的资产。
3. 复制当前具体 Rifle/Unarmed 层为 `SnowbreakLayers/ABP_Siris_Rifle`/`ABP_Siris_Unarmed`，保留当前父类及其项目后坐力/IK逻辑；只修改这些新副本的 CDO 引用。
4. 编译复制层，逐属性比对全部动作引用，确认映射生效且每个未映射引用仍保留，再保存新资产。
5. 仅在当前两个 WeaponInstance 的对应 LayerRules 第一项加入 Siris 标签规则，保留原默认层和既有规则；向部件 StaticGameplayTags 追加新标签并保留原标签。
6. 编译/保存选择资产，核对共享基础层、主 AnimBP、实时重定向器及 Siris 动态骨蓝图文件均未变化。实际数字姿态回归和新进程资源重载是后续必须完成的验收，不由这个脚本冒充。

若 apply 中失败，脚本从本次备份恢复既有共享资产文件，不删除任何文件。新生成的资产可能保留为无引用资源，列在 `deployment-result.json`，供后续明确处理。不要在现有交互编辑器进程内运行 apply。

```powershell
$project = 'D:\TPSGunsDemo\TPSGunsDemo\TPSGunsDemo.uproject'
$script = 'D:\TPSGunsDemo\TPSGunsDemo\SourceArt\Characters\Siris_Youyou\AnimationTools\deploy_snowbreak_animation_layers.py'
$editorCmd = 'D:\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
# 清单须已经填入真实源资产；示例不创建虚假的游戏动作清单。
& $editorCmd $project -run=pythonscript "-script=$script" '-SirisMapping=E:\SnowbreakResourceWork\real-deployment-mapping.json' -SirisMode=plan -unattended -nullrhi -NoSound -stdout
# 只有明确决定实际接入、备份和源动作/标签准备完毕后才使用 -SirisMode=apply。
```

## Python 能力边界与最小 C++ 辅助需求

当前具体层的实际 CDO 引用不需要新增 C++ 即可更改；初期 detached 测试先证明接口可用。后续已经完成资产复制、编译后持久化、新进程重载与真实路由/姿态运行验收；具体最终证据见 10 报告。新增窄 C++ 辅助用于资产编译同步与数值运行验证，不通过全局替换共享资产接入。

`UAnimBlueprint::ParentAssetOverrides` 在本机 Python `get_editor_property("parent_asset_overrides")` 明确不可访问。若将来具体层新增本地动画节点或需要 inherited node GUID 资产覆盖，脚本会失败，不能继续只改 CDO。最小编辑器辅助应暴露：读取指定 `UAnimBlueprint` 的 `ParentAssetOverrides` 与父节点 GUID、仅在该副本内建立覆盖、标记修改并编译；不得使用全局 ConsolidateAssets 替换共享引用。

若要求单进程自动注册标签，可用已存在的 LyraEditor 模块增加窄 UFUNCTION：调用 `IGameplayTagsEditorModule::AddNewGameplayTagToINI`，然后 `UGameplayTagsManager::EditorRefreshGameplayTagTree` 并返回 `RequestGameplayTag(..., false)` 的验证结果。初期只核实该接口，未添加这项标签注册辅助；最终使用“先配置、再新进程 apply”，不依赖瞬态标签注册。

## 初期验证记录（正式 apply 前的历史）

- Python 编译检查通过。
- UE 5.8.2 的 `probe_deployment_api.py` 执行成功，0 errors；输出 `deployment-api-probe.json`。部署模块自身的 detached Struct/数组替换、Idle_Hipfire角色识别、真实层32个有动画引用的CDO属性、空映射拒绝、武器规则前插/标签追加不修改原值均通过。
- 缺 `-SirisMapping` 的部署入口执行作为负例，预期拒绝且不启动 apply；日志 `deployment-empty-map-test.stdout.txt` 与 `deployment-preflight-error.json`。这是拒绝路径验证，不代表真实映射已通过预检。
- 在这个初期测试阶段没有运行 apply，未由这些探针改 Content/Source/Config；后续正式修改、编译和运行验证已完成，见文首最终状态。视觉检查始终未执行。
