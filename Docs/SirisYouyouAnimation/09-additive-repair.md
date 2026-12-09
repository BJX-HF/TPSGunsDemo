# Additive 语义恢复与参考姿势还原

17 条战斗身体 additive 已从官方 Pak 重新解码，追加到 `SourceArt/Characters/Siris_Youyou/ExtractedAnimations/AdditiveRepair`。原来的 UEFormat、FBX、Cooked 与 217 序列来源清单没有覆盖。原归档 `archive-integrity.json` 中 1309 个文件重新核对，SHA256 全部一致。

## 结果与边界

| 输出 | 数量 | 含义 |
| --- | ---: | --- |
| `*.raw-delta.ueanim` | 17 | 重新解码的原始增量轨道，恢复原始 additive 类型、基准引用、基准类型、帧索引与原时长 |
| `*.reference-reconstructed.ueanim` | 11 | 对明确的普通参考动画应用 delta，得到可普通播放的参考姿势还原版 |
| `FBX/*.reference-reconstructed.fbx` | 11 | 上述还原版在实际 body mesh、415 骨架上转换的 FBX |
| 未生成 absolute / FBX | 6 | 基准自引用，或依赖本身自引用的 additive，保留原值和未解决的依赖 |

11 条还原版是 4 条 `001/002_[aim_]shoot_add` 与 7 条 `skill01` 增量动作。射击使用 `aim_stand` / `shoot_stand` 的归一化时间基准；技能使用 `skill01_move_loop` 的指定基准帧。

6 条未建立绝对基准的是 `base_run_pose_add`、其 b/f/l/r 四条增量和 `hit_add`。前者及后者直接自引用，四方向引用前者。输出保留解压轨道和原始 additive 标记；不推断它们存在可直接播放的绝对姿势。

参考姿势还原版不等于运行时 additive layer：运行时仍需将 delta 施加到实际输入姿势。它们没有替换项目 AK47 的射击、换弹或装备动作，也没有导入或修改项目 Content。原 99 个普通身体 FBX 外，现另有 11 个明确命名的参考还原 FBX；原来的 122 份普通 FBX 文件保持不变。

## 为什么不能只修 header

固定 CUE4Parse `990d4d7d4e0340a75a14323436d55568f1415e00` 的 `Legacy/AnimConverter.cs` 在转换时先调用 `ConvertAdditive`，并把 `OriginalSequence` 换成基准序列。UEAnim writer 因此写出了基准的 None/空引用，但轨道已经经过一次烘焙。

其 `FAnimationRuntime.LoadAsPoses(sequence,skeleton)` 把没有键的 rotation/translation/scale 初始化为 identity/zero/zero。这个 overload 同时被用于 `ABPT_AnimScaled` 普通基准，导致基准缺省 scale 变为 0。随后 `base.scale*(1+delta.scale)` 仍为 0。普通基准的缺省平移同样需要原生 reference pose，不能用 additive 的 0 替代。按帧取模选择 `AnimScaled` 基准也不等于按归一化时间采样。

固定 UEFormat Blender 插件 `d858fe38b2b5b8c63ac4b7481b4386ebfabbf935` 只在 DTO 读取 additive/refpose 字段；`importer/create/anim.py` 没有应用这些字段的逻辑。因此给旧 UEAnim 改 header 不会恢复正确姿势，更不能把零 scale delta 当 absolute 导入。

## 隔离算法

独立工具 `Tools/SirisYouyouAnimation/SnowbreakAdditiveRepair` 引用固定的 CUE4Parse，未修改其源码。17 条原始压缩均为 `FUECompressedAnimData` per-track；工具仅在内存中临时禁止自动 additive 烘焙，解码后立即恢复原属性。ACL 的缺省 scale 依赖 additive 状态，因此这个 bypass 明确拒绝 ACL，不能推广到其他 codec。带 float curve 的未支持片段也明确拒绝，避免静默丢曲线；这 17 条均无此阻塞。

delta 的未储存通道使用 rotation identity、translation 0、scale 0；普通参考动画的未储存通道使用完整原 Skeleton 的 reference pose。`AnimScaled` 按 `frame/(N-1)*(baseN-1)` 采样，`AnimFrame` 按有效范围夹住的原基准帧采样。

LocalSpace 使用 `q=delta.q*base.q`、`t=base.t+delta.t`、`s=base.s*(1+delta.s)`。RotationOffsetMeshSpace 先求参考姿势的 component rotation，施加每骨 mesh-space rotation delta，再按父旋转逆转回 local；平移和缩放仍按 local 增量应用。所有四元数使用独立标量乘法及精确范数归一化，避免把 CUE 的近似 inverse-square-root 范数误差带入数值判定。

raw-delta 文件保持原始局部增量和 scale=0 的中性语义，不供现有 Blender importer 直接播放。absolute 文件按原 Skeleton 的 parent scale / rest scale 编码成普通 UEFormat。FBX 转换沿用已验证的 mesh bind pose 保留及 3 个 helper bind 差异重烘焙流程。

## 验证

- C# 重新解码输出：17 条记录、0 个失败；11 条还原版全部有限且没有零缩放，最小绝对 scale 为 0.8853493。每键逆运算检查平移最大误差 `0.000003801 cm`。
- `verify_additive_repair.py` 使用独立 Python stdlib UEAnim 解析器及 double 精度四元数算法，以原归档中普通基准 UEAnim 为对照，逐键验证 11 条还原版。最大误差为 `0.001223 cm`、`0.058675°`、scale 小于 `0.000001`。限值为 `0.002 cm / 0.1° / 0.001`；原归档省略连续相同键，分数帧重采样与直接采样原压缩基准存在已记录的小偏差。17 条原 metadata、帧数、base 类型及原时长全部一致。
- Blender 4.2.23 后台转换：11 个 FBX、0 个跳过、没有排除骨轨。3 个存在 bind 差异的 helper 在首/中/末帧对完整原 Skeleton 做矩阵检查，最大 local 差 `0.000020028`、component 差 `0.000976563`。
- `AdditiveRepair/manifest.json` 对 70 个复制文件、69,446,313 字节逐一记录并复核 SHA256；包括 28 个 UEAnim、11 个 FBX、3 个普通基准、原 metadata、Skeleton metadata、报告与工具源码。manifest 自身单独保存。
- 未启动 UE 编辑器或进行视觉检查。这些结果是源数据、姿势数值、文件完整性和离线转换检查。

## 复现

先构建独立工具，再输出到一个不存在的新实验目录（工具拒绝覆盖旧实验、原始归档或 Content）：

```powershell
dotnet build Tools/SirisYouyouAnimation/SnowbreakAdditiveRepair/SnowbreakAdditiveRepair.csproj -c Release
Tools/SirisYouyouAnimation/SnowbreakAdditiveRepair/bin/Release/net10.0/SnowbreakAdditiveRepair.exe --paks E:/SnowbreakResourceWork/Downloaded/game/Game/Content/Paks --out Saved/SirisYouyouAnimation/AdditiveRepairNewRun --keys Tools/SirisYouyouAnimation/candidate-keys.json
python Tools/SirisYouyouAnimation/verify_additive_repair.py --repair Saved/SirisYouyouAnimation/AdditiveRepairNewRun --archive SourceArt/Characters/Siris_Youyou/ExtractedAnimations --out Saved/SirisYouyouAnimation/AdditiveRepairNewRun/independent-verification.json
```

当前最终运行证据为 `Saved/SirisYouyouAnimation/AdditiveRepairExperimentV3`；V1/V2 实验保留。FBX 使用 `ueformat_to_fbx.py`，仅传入 `*.reference-reconstructed.ueanim`，并使用真实 body model、完整 Skeleton 与 `--append-missing-skeleton-bones`。复制归档工具 `archive_additive_repair.py` 同样拒绝覆盖已有 `AdditiveRepair`，追加完整复现时应使用新的归档根目录。
