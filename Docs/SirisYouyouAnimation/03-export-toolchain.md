# 瑟瑞丝·悠游：导出工具链调查与运行记录

核查日期：2026-10-24。本文区分源码支持、工具冒烟验证和真实游戏资产验证。后者须以实际 Pak 和导出清单为准，不能由示例文件通过推定。

## 1. 格式与引擎选择

游戏读取侧采用 `GAME_Snowbreak`。已下载的 CUE4Parse 源码在 `EGame.cs` 将该枚举定义在 UE4.26 分支；其游戏特定代码还处理 Pak 索引偏移、entry offset、按 Pak 名称派生 AES，以及 SkeletalMesh section 的额外字段。因此不能用“UE4.27 大概兼容”或“目标项目 UE5.8”替代游戏 override。[CUE4Parse 枚举源码](https://github.com/FabianFG/CUE4Parse/blob/990d4d7d4e0340a75a14323436d55568f1415e00/CUE4Parse/UE4/Versions/EGame.cs)、[Snowbreak AES 源码](https://github.com/FabianFG/CUE4Parse/blob/990d4d7d4e0340a75a14323436d55568f1415e00/CUE4Parse/GameTypes/Snowbreak/Encryption/Aes/SnowbreakAes.cs)。

保留下载后的原始 `.pak` 文件名。当前实现将小写 Pak basename 纳入 AES 派生；任意重命名可能让正确主 key 也无法解密。索引加密时仍需匹配版本的 AES 主 key；游戏 override 并不提供 key。本工具从外部 JSON 或 `SNOWBREAK_AES` 环境变量接收 key，输出记录只含所需 GUID。

UEViewer 维护者的游戏专帖将其列为 UE4.26，报告模型、贴图、动画可读，但新版本须使用其 specific build 与游戏特定 override。该帖也明确提及自定义包和替代 QuickBMS 脚本；不能将普通上游 UModel 的成功率与专用构建混为一谈。[维护者游戏专帖](https://www.gildor.org/smf/index.php?topic=7914.0)、[专用构建说明](https://www.gildor.org/smf/index.php/topic,7906.0.html)。

## 2. 固定版本、来源和许可

| 组件 | 本次状态 / 固定版本 | 许可及用途 |
| --- | --- | --- |
| [CUE4Parse](https://github.com/FabianFG/CUE4Parse) | 已下载并构建；`990d4d7d4e0340a75a14323436d55568f1415e00`，项目标记 1.2.2 / net10.0 | Apache-2.0；读取包与动画转换 |
| `SnowbreakExport` | 本次新增 CLI，引用上述固定源码 | 本项目工具源码；无窗口索引/JSON/raw/动画与骨架导出 |
| CUE4Parse-Natives / ACL | 已用 VS2026 x64 编译；ACL 子模块 `414689d5cff4286a7898487a46dc5e48005d38da` | 随源码许可；实际探测 ACL=true，Oodle=false |
| [FModel](https://github.com/4sval/FModel/releases/tag/aug-2026) | 已核查官方最新发布 `aug-2026`，本次未下载GUI | GPL-3.0；CUE4Parse GUI，候选备用 |
| [UEViewer](https://github.com/gildor2/UEViewer) | 上游MIT源码可查；本次未下载维护者专用二进制 | 上游MIT；专用build需另外记录来源/校验值 |
| Blender | 本机 `D:\Blender\blender.exe`，4.2.23 LTS，hash `d0cbe84903e8` | GPL；无窗口转换FBX |
| [io_scene_psk_psa](https://github.com/DarklightGames/io_scene_psk_psa/releases/tag/7.1.0) | 已下载固定 7.1.0 / `3863e4edcce4748ecd776edf4abb22f1284e006b`；本机也有同版 | GPL-3.0-or-later；传统PSK/PSA中转 |
| [UEFormat](https://github.com/h4lfheart/UEFormat) | 已下载 `d858fe38b2b5b8c63ac4b7481b4386ebfabbf935`；Blender插件0.10.0、格式v10 | 插件GPL-3.0-or-later；保留scale/float curves的推荐中间格式 |

FModel 2026夏季版改为 Export Session 批量导出流程，旧教程菜单不完全适用；它新增 USD 动画导出，但发布说明本身也提示其动画支持质量有限。本次选择可复现的 ActorX/UEFormat CLI。[FModel发布说明](https://github.com/4sval/FModel/releases/tag/aug-2026)。

构建环境为现有 .NET10 SDK 及 VS18 MSVC x64。CMake 未出现在已定位安装中，因此提供 `Tools\SirisYouyouAnimation\build-native.cmd` 直接调用 VS18 `cl` 构建 ACL native DLL。构建目录保留 `build.log`、`native-build.log`。本次构建成功；依赖审计同时报告上游 Microsoft.Bcl.Memory 9.0.0、ImageSharp 3.1.12 的 NU1902/NU1903 警告，未以更新上游依赖改变固定版本。

## 3. 动画支持边界

源码转换入口支持 `UAnimSequence`、`UAnimMontage`、`UAnimComposite`。普通 UE 压缩轨在托管代码中转换；ACL 需已构建的 native DLL。Montage/Composite 转换会遍历引用的片段，不能等同于将其 slots、sections、分支、notifies、运行时蓝图行为完整还原。BlendSpace、AnimBlueprint 状态机、Control Rig、物理布料等也不应伪装为独立可导入的 AnimSequence。[转换源码](https://github.com/FabianFG/CUE4Parse/blob/990d4d7d4e0340a75a14323436d55568f1415e00/CUE4Parse-Conversion/Legacy/AnimConverter.cs)。

* `ActorX` 输出骨架网格 `.psk/.pskx` 和骨骼动画 `.psa`。当前 CUE writer 会写 `SCALEKEYS`。本机Blender4.2用的7.1.0 PSA导入器跳过该chunk，因此 `psa_to_fbx.py` 在非单位scale时主动报错，避免静默丢轨。最新版PSK/PSA 9.1.3要求Blender5.0；本次不升级全局Blender。[现版manifest](https://github.com/DarklightGames/io_scene_psk_psa/blob/master/io_scene_psk_psa/blender_manifest.toml)。
* `UEFormat` 输出 `.uemodel/.ueanim`，当前双方格式版本均为10。它保留 position、rotation、scale keys 和 float curves；Blender插件最低4.2，与现有程序匹配。`ueformat_to_fbx.py` 使用它作为推荐路线。[插件支持清单](https://github.com/h4lfheart/UEFormat/blob/main/plugins/blender/README.md)。
* 浮点曲线只有与模型 morph target 对应的部分能在当前Blender导入器中转成shape key动画；其他游戏参数必须保留原 `.ueanim` 与属性JSON。Additive动作还依赖正确base pose，转换脚本会要求先处理该信息再导FBX。
* Cooked `.uasset/.uexp/.ubulk` 的raw导出是证据/回溯备份，不能直接当作UE5.8编辑器可编辑资产迁移。材质、特效、音效、镜头、武器和身体动画可能是独立资源；单条身体PSA不代表完整演出。

## 4. 可运行命令

以下在项目根目录的PowerShell执行，实际Pak路径和筛选表达式以取得的文件为准。

```powershell
# 重建CLI；上游源码已固定在 Tools\SirisYouyouAnimation\CUE4Parse。
dotnet build Tools\SirisYouyouAnimation\SnowbreakExport\SnowbreakExport.csproj -c Release -p:CUE4PARSE_SKIP_NATIVE=true
& Tools\SirisYouyouAnimation\build-native.cmd

# 首先只索引；不会解析每个资产。
dotnet Tools\SirisYouyouAnimation\SnowbreakExport\bin\Release\net10.0\SnowbreakExport.dll --paks E:\SnowbreakResourceWork\Paks --out Saved\SirisYouyouAnimation\Inventory --mode inventory --match 'girl133|siris|youyou|common'

# key需要时通过 --keys 外部JSON，格式 {"00000000000000000000000000000000":"0x..."}。
# unversioned property错误时才提供与此游戏版本匹配的 --mappings xxx.usmap。
# 先导JSON检查动画类型、Skeleton引用，再导源模型/源骨架/目标动作。
dotnet Tools\SirisYouyouAnimation\SnowbreakExport\bin\Release\net10.0\SnowbreakExport.dll --paks E:\SnowbreakResourceWork\Paks --out Saved\SirisYouyouAnimation\Metadata --mode metadata --match 'girl133.*\.uasset$'
dotnet Tools\SirisYouyouAnimation\SnowbreakExport\bin\Release\net10.0\SnowbreakExport.dll --paks E:\SnowbreakResourceWork\Paks --out Saved\SirisYouyouAnimation\UEFormat --mode export --format UEFormat --match 'girl133.*\.uasset$'

# UEFormat→FBX；模型与动作必须来自同一源骨架。
& D:\Blender\blender.exe --factory-startup --background --python-exit-code 1 --python Tools\SirisYouyouAnimation\ueformat_to_fbx.py -- --model path\source.uemodel --anim path\clip.ueanim --out path\FBX

# 无animated scale的传统PSA备用路线。
& D:\Blender\blender.exe --factory-startup --background --python-exit-code 1 --python Tools\SirisYouyouAnimation\psa_to_fbx.py -- --psk path\source.psk --psa path\clip.psa --out path\FBX
```

CLI每次写 `inventory.json`（mounted/unmounted包、所需key GUID、筛选文件）；解析/导出再写 `results.json`（逐对象成功、输出、错误），同时保留 `runs/<UTC时间>/` 的逐次清单避免后续覆盖证据。`metadata` 同时保留完整属性JSON及独立骨架JSON。无匹配/输入为空退出2，资产解析失败退出1，参数错误退出3。候选ID `girl133` 仍需游戏资源自身的属性/名称证明，不能仅凭网页ID认定“悠游”。

## 5. 到当前项目UE5.8.2的适配

目标工程使用MMD来源的日文骨架（审计540骨），已有 Manny（161骨）→MMD 的实时重定向。游戏源骨架与该MMD版本并不是已证明相同的Skeleton，不能将PSA直接指定到现有日文骨架。应先导出游戏原生mesh/skeleton与动作成对，保留骨名、层级、rest pose、帧率、root轨和单位信息。

在UE5.8.2导入独立源Skeleton，先验证帧数/时长和骨架尺度，再用源→Manny的IK Rig/IK Retargeter离线导出动作，进入现有驱动链；或在确需保留源角色特有骨骼时建立源→MMD专用链。手指、武器、胸/裙/发等附属骨骼须分别核对，不能以二足骨链通过替代全部映射。Epic文档确认IK重定向可处理不同骨名/数量/方向的骨架，但仍需要双方骨链与合适的retarget pose。[UE5.8 IK Retargeting](https://dev.epicgames.com/documentation/unreal-engine/ik-rig-animation-retargeting-in-unreal-engine?lang=en-US)。

FBX仅作为导入中间件。Epic FBX pipeline文档使用FBX2020.2；Blender导出的文件须由实际UE5.8.2导入结果验证。厘米场景和骨架root缩放必须审计，尤其本工程已有100倍尺度修正背景。[FBX pipeline](https://dev.epicgames.com/documentation/unreal-engine/fbx-content-pipeline)。本任务未启动UE编辑器做视觉验收。

## 6. 已执行验证及待验证

已完成：CLI Release构建、`--help`、空输入返回2且写清单、native ACL功能探测、两个Blender插件注册、传统ActorX 1骨/2帧/30fps/10cm根平移合成样例→FBX；UEFormat v10合成样例→FBX→Blender回读确认scale从(1,1,1)到(2,2,2)。这些文件均在 `Tools\SirisYouyouAnimation\synthetic-smoke`，文件名有 `Synthetic`，不是游戏动作。主agent另执行独立PSA结构验证。

真实包阶段已验证：官方客户端下载文件按原Pak文件名、使用作者公开的2024主key候选成功挂载（来源：[作者解包记录](https://qiyun71.github.io/Project/Unpack%20Snowbreak%20File/)）；该候选现已由真实索引解密和数据提取证明适用于本次取得的包。第一次3包共7594个索引文件，记录在 `Saved\SirisYouyouAnimation\RealPakInventory-KeyCandidate\inventory.json`。未提供key时返回2并记录未挂载包，未冒认成功。

真实动画探针 `girl013_01_house_feedfish02_idle01` 已解析：缺Engine包时报告默认compression codec缺失；补齐Engine依赖后导出 `.ueanim`（1.09MB）和其完整USkeleton `.uemodel`（9.70KB），2项成功/0失败。另导出对应真实body mesh `.uemodel`（1.98MB）。日志分别为 `Saved\SirisYouyouAnimation\real-animation-export.log`、`real-mesh-export.log`。此探针仅验证工具链，不代表已选定“悠游”。

实际转换探针同时暴露了原生Skeleton/mesh差异：完整Skeleton多4条 `Bone_yujin1..4`，且共有的4条 `Bone_head_09/10/11/16` rest pose与body mesh不完全相同。转换脚本因此拒绝丢轨或直接重绑。新增 `--skeleton` 可用于共有rest pose一致的源mesh/full Skeleton组合，并记录比较；不一致组合仍报错。目标装甲应以其正确mesh/动作配对继续验证。UE5.8导入与重定向尚未在此阶段执行。

针对重定向时确需排除的附属轨，`ueformat_to_fbx.py` 另接受 `--allow-missing-bones path.json`，文件必须是逐骨名到具体理由的JSON对象；没有全局“忽略缺骨”开关。Bip001*、root、pelvis、hips、hip核心名禁止排除，未列出的缺失骨仍失败。输出报告保存该审计清单路径/SHA256和逐clip排除轨/原因；此类FBX不能称为所有骨轨无损。完整 `.ueanim` 与原生Skeleton仍保留。

## 7. 正式悠游导出、转换与归档

身份最终由包内 `card.girl133`（瑟瑞斯-悠游/Siris-Freefin）→1213→`BP_Girl013b`确认，默认皮肤为721301，独立证据见 `05-character-identity.md`。不是仅凭第三方网站推定。

正式归档根目录为 `SourceArt/Characters/Siris_Youyou/ExtractedAnimations`。Base有167条AnimSequence（116身体、20菜单、31面部）；Props有46条AnimSequence及3个Montage输出；CorrectivePoses有4条修正序列及4个PoseAsset metadata/raw。217条AnimSequence均有伴随导出，统一source manifest无重复或错误。Cooked目录保留233组实际解密包和配套数据。4个PoseAsset转换实测失败，按原始包+metadata保存，未伪造UEPose成功输出。

身体mesh的224个原始骨bind pose保持，完整Skeleton中的191个未加权骨由 `--append-missing-skeleton-bones` 追加，得到415骨。仅3条非Bip001 helper的ref pose有差异；工具将原完整Skeleton的逐帧绝对pose烘焙回真实mesh bind空间，再对首/中/末帧local与armature-space矩阵复核，才允许输出。99个身体FBX通过；没有附属轨排除。此前尝试中的直接绑定会产生明显helper误差，已被验证门槛拦截并修正。

实测也发现上游时间计算按 `NumFrames/SequenceLength` 导致N样本的末帧时间略短。转换从原始JSON读取时长，以 `(NumFrames-1)/SequenceLength` 计算FBX采样率；原始UEAnim不改写。所有转换报告保留两种帧率及原始时长。

另一个实际限制是additive：原JSON明确 `AAT_LocalSpaceBase` 或 `AAT_RotationOffsetMeshSpace` 的部分动作，当前CUE4Parse导出的UEAnim却将其标为None，并可能包含零scale。转换以原JSON为优先依据，将17个明确additive身体动作保留为源包/metadata/UEAnim并跳过普通FBX。全部217条源序列中有23条明确序列化additive类型；这些UEAnim不宣称已完成无损解码。原始cooked包确保仍可修复或切换工具重新解码。

99个独立身体FBX位于 `FBX/BodyArchive`，按源目录保留相同basename的区分；23条首批接入副本另在 `FBX/Locomotion` 与 `FBX/LocomotionAdditional`。`archive-integrity.json` 实测1309份复制文件/879,463,486字节与Saved源SHA256全部一致。`convert-body-archive.ps1` 和 `archive_verified_exports.py` 可重复转换与校验归档；工作目录保留。游戏运行和UE5.8编辑器视觉检查不在本工具链任务中执行。
