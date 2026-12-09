# Siris 玩家模型与 Lyra 动画

`L_ShooterPerf` 保留共享 `B_Hero_ShooterMannequin`。玩家控制器通过
`B_Siris_PlayerAppearance` 装配 `B_Siris_CharacterPart`；Bot 控制器继续通过
`B_PickRandomCharacter` 装配原版 Manny/Quinn。

角色主 Mesh 使用 `SKM_Manny_Invis` 和原版 `ABP_Mannequin_Base`，包括原有方向移动、
起停、转向、跳跃、瞄准及武器 Linked Anim Layers。主 Mesh 始终刷新骨骼。
Siris 部件的 `ABP_Siris_Youyou` 从父级主 Mesh 实时重定向最终姿态，随后运行
31 条 AnimDynamics。Siris 没有另建移动状态机，也不依赖单段待机或烘焙动画驱动游戏。

## 导入与修复

- 原 FBX 的 Armature 根骨有 100 倍缩放，曾导致重定向后骨盆位于几十米外。
  `normalize_siris_fbx.py` 使用 Blender 后台生成厘米单位、根骨缩放为 1 的
  `Converted/SK_Siris_Youyou_Centimeters.fbx`。
- `import_siris_centimeters.py` 更新绑定和骨架参考姿态，保留材质槽。
- `fix_siris_retarget_setup.py` 配置骨盆、22 条身体/手指/脚趾链和 4 个手脚 IK 求解器。
  腿部使用真正有蒙皮权重的 `足D/ひざD/足首D` 骨链，不能使用无权重的 MMD 控制腿骨。
  Siris 专用源 Rig `IKR_Manny_SirisSource` 将腿链截到脚踝，与目标脚踝 IK 一致；
  原版共享 `IK_Mannequin` 保持不变。脚趾独立重定向，保留高跟鞋参考角度，
  脚踝目标在原版足部 IK 上增加 7.322 cm 鞋底高度差。
  手臂 IK 从锁骨开始，排除 MMD 扭转辅助骨，避免蹲姿前握把超出手臂可达范围。
- `restore_lyra_siris_runtime.py` 配置玩家与 Bot 的部件规则及实时重定向图，修改前备份资源到 `Saved/SirisRuntimeBackup_*`。
- `repair_siris_materials.py` 设置 27 个材质槽、默认纹理和 Skeletal Mesh 用途。
- `configure_siris_weapon_fit.py` 仅给 Siris 部件添加 `SirisWeaponFit` 标签。
  `LyraCosmeticWeaponAttachment.h` 建立隐藏的 `CosmeticWeaponDriver`，直接跟随原版
  Lyra 最终姿态，武器缩放为 0.82、相对主 Mesh 的 Z 偏移为 12 cm。
  重定向器的手部目标使用完全相同的缩放和偏移；相对于原版握点，实际握枪高度降低。
  不缩放身体、胶囊、原版动画驱动或 Bot 武器。换枪继续使用该挂接组件；更换回普通
  外观时挂接变换恢复为单位变换。不要只调整枪尺寸而不更新手部目标。
- 重新导入后运行 `-run=LyraSirisPhysics -RebuildPhysics` 以匹配规范化后的骨架单位。
- `retarget_siris_anims.py` 与 `retarget_locomotion.py` 可重建离线预览动画；游戏运行时使用原 Lyra 动画的实时重定向。

旧的 `rebuild_siris_blueprint*`、`reparent_siris_blueprint.py`、`remove_random_character_component.py`
是已废弃的直接替换共享 Pawn 方案，不应再用于部署。

## 无窗口验证

编译目标：`LyraEditor Win64 Development`。

使用 `UnrealEditor-Cmd.exe TPSGunsDemo.uproject -run=pythonscript
-script=<绝对路径>/Tools/validate_siris_fix.py -unattended -nullrhi -NoSound` 检查
资源重载、蓝图编译、原状态机、玩家/Bot 配置、材质与骨链。

使用 `-run=LyraSirisPhysics -ValidateRuntime -unattended -nullrhi -NoSound`
在临时世界内测试实际角色部件装配和 RetargetPoseFromMesh 的跨 ChildActor 父级查找，
以原版前进、左移、跳跃、持枪前进动画作为输入，检查骨骼和全部蒙皮顶点。
这些测试不会打开编辑器窗口、播放用户场景或执行视觉验收。

报告：`Saved/SirisFixValidation.txt`、`Saved/SirisRuntimeValidation.txt`。
`validate_siris_weapon_runtime.py` 在已运行的性能地图 PIE 中检查真实玩家的武器挂接、
0.82 缩放、原版状态机以及 Bot 未使用 Siris 武器组件。

2026-10-16 经用户授权做了运行时截图与动作抽查：站立、瞄准、前进、左移、蹲姿、
持枪跳跃共六段原版动作；握点误差最大约 2 cm，站立/瞄准小于 0.1 cm，
蹲姿左手约 1.1 cm。脚趾到脚踝长度保持约 14.09 cm；截图确认高跟鞋不再反折、
缩小后的枪托移出头部。尚未穷举所有武器、换弹蒙太奇及联网场景。
