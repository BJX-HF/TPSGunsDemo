# 原生 girl013b 全身动作导入与 Manny 离线重定向

2026-10-24。身份由资源调查确认 girl013b 对应 Siris/Freefin；本步骤只导入其实际战斗 body 骨架配对 FBX，没有把旧 girl013/girl013a 探针作为目标。

## 输入与资产边界

- 原始 UEFormat Base 已另行归档到 `SourceArt/Characters/Siris_Youyou/ExtractedAnimations/UEFormat/Base`。原生清单为 `Saved/SirisYouyouAnimation/siris-freefin-base-animation-manifest.json`（另有最终归档清单）；167 项包含 116 战斗 body、20 菜单 body、31 脸部序列，不能全称为 167 个全身动作。
- 本次使用已验证的 23 条非 additive 战斗 body FBX：`Saved/SirisYouyouAnimation/SirisFreefinFBX/Locomotion` 的 10 条和 `LocomotionAdditional` 的 13 条。合并清单为同父目录 `combined-locomotion-conversion-report.json`，保留两份原转换报告路径。
- 转换器以真实 `girl013b_body01_skm.uemodel` 与完整原骨架配对，415 骨（蒙皮 Mesh 原有 224 骨及源 Skeleton 的 191 条额外骨），未排除动作轨。3 条非 Bip001 helper 的参考绑定差异由转换器逐帧保持绝对 pose 重新烘焙，并记录首/中/尾验证；身体/手指核心绑定保持。
- FBX 保留厘米量值，Blender scene unit 0.01，FBX_SCALE_UNITS/global_scale=1、-Y/Z、无额外 leaf bones。帧率按原 JSON 的 `(frames-1)/SequenceLength` 校正，避免 CUE 的 N/N-1 帧率偏差改变时长。

导入脚本 `SourceArt/Characters/Siris_Youyou/AnimationTools/import_retarget_snowbreak_source.py` 将新资源隔离在：

| 内容 | UE 路径 |
|---|---|
| 原生 Mesh/Skeleton | `/Game/Characters/Siris_Youyou/Animations/SnowbreakSource/Mesh/SK_Snowbreak_Freefin` 及其 `_Skeleton` |
| 23 条原生骨架序列 | `/Game/Characters/Siris_Youyou/Animations/SnowbreakSource/Animations/SB_girl013b_wp04a_*` |
| 原生 Rig | `/Game/Characters/Siris_Youyou/Animations/SnowbreakSource/Rig/IKR_Snowbreak_Freefin` |
| 专用 Manny 目标 Rig | 同目录 `IKR_Manny_SnowbreakTarget` |
| 当前 V2 retargeter | 同目录 `RTG_Freefin_To_Manny_ContactV2` |
| 当前 23 条 Manny 结果 | `/Game/Characters/Siris_Youyou/Animations/SnowbreakManny/ContactV2/SB_girl013b_wp04a_*_Manny` |

V1 retargeter 和最初 10 条 `SnowbreakManny` 根目录结果保留用于调查，**当前应使用 ContactV2**。全部当前路径见 `Saved/SirisYouyouAnimation/snowbreak-manny-runtime-list.txt`，每行一个完整 `/Game` 包路径。

## 导入与重定向设置

脚本要求明确 `-SirisIdentityConfirmed=girl013b`，且转换模型名称必须为确认的战斗 body。逐片段核对原始 UEAnim SHA256、元数据骨架引用、FBX SHA256，拒绝旧探针、脸部/菜单骨架或有排除轨的转换报告。

Mesh 新建独立 Skeleton，不导入材质/纹理/PhysicsAsset，不更新现有 MMD/Manny 骨架参考姿态。动画使用同一新 Skeleton，保留局部变换、自动采样率和导出时域；逐片段检查时长和源 JSON 一致。当前 UE 导入实际为 415 骨，源 pelvis 参考全局 Z=92.7763 cm、根缩放1，单位检查通过。

源和目标均为新建 22 链：Root、Spine、Neck、Head、双侧腿/足趾/锁骨/手臂及十指。源 Root=`root_01`，pelvis=`Bip001-Pelvis`；Bip001 的连字符/下划线差异通过无歧义规范化查找处理。Manny 使用其原 Skeleton，专用目标 Rig 有四个 Limb IK Solver，腿终点为 `foot_l/r`，手终点为 `hand_l/r`；没有改共享 `IK_Mannequin` 或现有 Manny→MMD 设置。

源侧 RetargetPose 自动对齐到 Manny；Root/Pelvis 运动与 FK 链按名称显式映射。当前 V2 在 RunIKRig 下另设仅限双脚的三项操作：

- BlendToSource：双脚使用原生脚部轨迹，位置权重1，旋转权重0。
- ScaleGoals：水平/垂直统一高度比 `1.0336344891`，由双方 pelvis 参考高度计算。
- OffsetGoals：按双方平均参考足踝高度差补偿 Z `-5.639897 cm`，源足踝参考均值13.426244 cm，Manny均值8.237932 cm。

这组操作解决初始 FK+IK 重建在快步动作中的左右足高不对称。手臂不加入这组足部补偿；后续实际 AK47 上身握持融合由主流程另做。

## 数值结果

V1 的 rush 左/右最低足高为1.30/10.87 cm，相差9.57 cm；V2为6.36/5.88 cm，相差0.47 cm。按23条当前实际动画采样：

| 片段 | 左足最低Z cm | 右足最低Z cm | 左右差 cm |
|---|---:|---:|---:|
| base_rush_loop | 6.36 | 5.88 | 0.47 |
| base_run_loop | 5.98 | 5.72 | 0.26 |
| base_walk_loop | 8.42 | 8.51 | 0.09 |
| shoot_run_f | 7.24 | 7.91 | 0.67 |
| shoot_run_b | 8.50 | 7.98 | 0.53 |
| shoot_run_l | 7.37 | 7.98 | 0.61 |
| shoot_run_r | 8.97 | 9.15 | 0.19 |

这些量是骨骼足踝位置，不能直接解释为网格鞋底接地高度。它们证明 V1 的明显左右偏差已收敛，实际蒙皮/现有 Manny→MMD 链由后续 runtime 数值验证覆盖。

23 条 Manny 结果的 root 位移均为0；原生仍是原位轨迹，没有擅自添加根运动。后续 Lyra StrideWarping 若需要非零速度，必须根据真实步态重建根运动，而不能只开启 `EnableRootMotion`。

部分源片段语义需要另做处理：`base_idle01` 是7.2秒 idle break，骨盆摆动约20 cm，不等于普通 `base_stand`；`base_jump_end` 骨盆Z范围约74.98 cm，`base_fall_start/end` 约47 cm，不能未经接触/角色移动适配直接作为普通地面落地。循环/转场所需 Distance/DisableLegIK/GroundDistance、Sync Marker 和 Notify 不在本步骤伪造或照搬旧时刻。

每个源动作的原生与 Manny **所有采样帧**坐标位于 `Saved/SirisYouyouAnimation/PoseSamples/SB_<原生名称>.json`。包括帧号、秒、component_cm 和 relative_root_cm；原生覆盖 root_01/Bip001/Pelvis/双脚，Manny覆盖 root/pelvis/双手/双脚。主报告为 `source-import-retarget-report.json`。V1 的原始报告与采样保存于 `RetargetContactV1Evidence`。

## 编译与进程稳定性

最初 V1 导入在 Main 成功后 shutdown 时触发 UE 5.8 `AnimSequence.cpp:5266` 的 CacheTasksByKeyHash in-flight 压缩断言。已新增窄编辑器接口：

- `Source/LyraEditor/Siris/LyraSirisAnimationEditorLibrary.h`
- `Source/LyraEditor/Siris/LyraSirisAnimationEditorLibrary.cpp`

接口只调用 `FAssetCompilingManager::Get().FinishAllCompilation()`。导入脚本在 FBX import、批量 retarget、保存及最终采样前后等待完成，没有引入运行逻辑。`LyraEditor Win64 Development` 使用匹配UE5.8.2编译成功，35秒，日志 `asset-compilation-helper-build.log`。

V2 的23条实际导入/重定向 commandlet **退出码0、0 errors**，完成正常 shutdown，没有再次触发压缩断言。47条 warning主要来自新复制 FBX ImportData 的依赖 PostLoad 及没有原生动画曲线；原始动作曲线/事件资料另行保留，不能据“无曲线”推定不需要 Lyra契约适配。

脚本对旧 Manny Skeleton/共享IKRig、现有 MMD Skeleton、现有 Manny→MMD retargeter 做前后 SHA256 比对，`changed_protected_assets=[]`。仅复用本脚本 journal 中记录且文件hash完全一致的己方输出，不覆盖用户资产。`source-import-journal.json` 当前记录62个本流程新资产：含源Mesh/Skeleton、23源序列、4个Rig/RTG、V1的10条和V2的23条结果。

独立新进程重载/主状态机与最终 Linked Layer 验证交给主流程继续；本步骤没有执行视觉检查，没有改现有玩家动画层或角色选择路由。

## 可复现命令

```powershell
$project = 'D:\TPSGunsDemo\TPSGunsDemo\TPSGunsDemo.uproject'
$editorCmd = 'D:\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
& $editorCmd $project -run=pythonscript '-script=D:\TPSGunsDemo\TPSGunsDemo\SourceArt\Characters\Siris_Youyou\AnimationTools\import_retarget_snowbreak_source.py' '-SirisFBXReport=D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisYouyouAnimation\SirisFreefinFBX\combined-locomotion-conversion-report.json' '-SirisSourceManifest=D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisYouyouAnimation\siris-freefin-base-animation-manifest.json' -SirisIdentityConfirmed=girl013b -unattended -nullrhi -NoSound -stdout
```

若 FBX 后续归档，先更新转换清单中绝对路径并保留旧文件 SHA；不要在新导入命令中默默使用已移动/被替换的源文件。复用已有输出时以 journal 的输入/输出hash为准。
