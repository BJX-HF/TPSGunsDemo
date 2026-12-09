# 正式接入与最终验证记录

## 当前结论

2026-10-24，**17 个槽位已正式接入 Siris 专用动画层，源码编译、正式 apply、实际 runtime、fresh 路由和独立姿态检查均已通过**。完整 deployed pose 检查 17/17；仅修正根属性的两个 Unarmed 循环另做 targeted pose 2/2，报告与进程均成功。最终汇总 success true、errors 空，52 个当前资产哈希一致。报告已归档并校验于 [Validation/Final-20261024](Validation/Final-20261024/archive-validation-manifest.json)；视觉验收未执行。

本报告将源码/编译、数值运行检查、源数据归档和视觉检查分开。所有 UE 命令由主集成流程使用 UE **5.8.2 build 56702186** 执行；本次文档和资料整理未启动 UE。

## 正式修改范围

`Saved/SirisYouyouAnimation/deployment-result.json` 已记录 `mode=apply`、`success=true`，主流程确认进程 exit 0。

| 范围 | 实际结果 |
| --- | --- |
| 新部署动作 | `SnowbreakManny/SF_*` 下 17 条，来自 9 条不同原生源序列 |
| 新 Siris 动画层 | `SnowbreakLayers/ABP_Siris_Rifle`、`ABP_Siris_Unarmed` |
| 修改既有资产 | `B_Siris_CharacterPart`、`B_WeaponInstance_ak47`、`B_WeaponInstance_Rifle`，共 3 个 |
| 备份 | `Saved/SirisSnowbreakDeploy_20261023T235656Z_612209ae`，含 manifest 与原文件 |
| 原 Lyra 动作 | fresh 路由审计确认全部 132 条序列 SHA256 未变 |
| 初始 740 项资产保护 | 739 项哈希未变，1 项为预期的 `B_Siris_CharacterPart` 修改；两个武器规则位于该初始集合之外，见完整性报告 |

17 槽位构成为 idle 3、idle break 2、四向 jog 8、空中循环 4；具体来源和上身/下身适配见 `08-runtime-adaptation.md`。原 start/stop、turn/pivot、crouch、landing、AK/rifle 换弹与相关真实曲线/武器 Montage 继续回退。

## 已通过的检查

| 检查 | 结果与边界 | 主要证据 |
| --- | --- | --- |
| UE5.8.2 源码编译 | LyraEditor Win64 Development 成功；含 routing、MontagesOnly 根锁定与 provider 检查入口 | `Saved/SirisYouyouAnimation/final-runtime-build.stdout.txt` |
| V4 Prepared fresh 姿态验证 | 全 17 条、errors 0、success true、进程 exit 0；位置 0.25cm、旋转 0.5° 阈值未放宽 | `prepared-pose-verification.json` |
| 正式 apply | 17 clips + 2 layers，3 既有资产已保存，exit 0 | `deployment-result.json`、`deployment-apply.stdout.txt` |
| 实际 runtime + ValidateSnowbreakRouting | 138 项断言、Failures 0、exit 0；实际 cosmetic merged tag、PickBestAnimLayer、linked class 实例、Manny/Quinn 默认选择通过 | `Saved/SirisSnowbreakRuntimeValidation.txt`、`deployed-runtime.stdout.txt` |
| 17 目标数值运行链 | 经真实 Siris 重定向、动态骨与蒙皮；540 骨目标、49,525 顶点检查，有限且未坍缩 | 同上 runtime 报告 |
| 8 循环根属性与根锁定 | 8 provider、8 MontagesOnly root lock、8 跨 loop 根属性通过，属性速度高于 stride 阈值 | 同上 runtime 报告 |
| fresh routing | 165 checks、0 errors、success true、exit 0；实际替换、fallback 引用、属性及受保护原资产检查通过 | `deployed-routing-verification.json`、`deployed-routing.stdout.txt` |
| 完整 deployed pose | 17/17、success true、errors 空、进程 exit 0 | `deployed-pose-verification.json` |
| 根属性修改后 targeted pose | 仅修改属性的 2 条重新比较 Prepared/source，2/2、success true、errors 空、进程 exit 0 | `post-root-adaptation-pose-verification.json` |
| 原资产完整性 | 初始 740 项：739 不变、1 项预期 Siris part 修改；132 条 Lyra 原序列未变 | `final-original-asset-integrity.json` |
| 最终汇总 | success true、errors 空、脚本 exit 0；52 当前资产哈希确认 | `final-validation-summary.json` |

Prepared 的前版 V3 曾有 10 项仅帧间 IK helper 位置超过 0.25cm（最大约 1.8cm），不是下身、握持或 loop 检查失败。V4 cycle 120Hz、idle break 60Hz 重烘后通过相同阈值，未靠放宽阈值掩盖差异。

## 根运动检查与修复

首轮 runtime 仅明确覆盖 **6 条** provider/MontagesOnly/跨 loop 检查：Rifle 四向、Unarmed 前/后；该发现已修复。最终重跑明确覆盖 **8 条循环**，全部 provider 可用、MontagesOnly 序列输出根锁定、根属性与源轨跨 loop 一致，属性速度高于 stride warping 默认最小阈值，位移误差最大约 0.000031cm。

原因是原 Lyra Unarmed 左/右同名循环 `root_motion=false`，Prepared 最初复制原属性，使 C++ provider 检查 guard 跳过两条。主流程仅对这两个新副本显式启用 root motion，保留 MontagesOnly 与 force root lock，更新映射语义和计划规则并重新验证；原 Lyra 资产未改。修改记录见 `cycle-provider-adaptation.json`。

此调整为 stride warping 提供实际提取属性，不由动画推进角色 capsule。八条完整运行复测与两条修改目标的额外姿态比较都已通过。

## 最后一轮姿态比较

`Saved/SirisYouyouAnimation/deployed-pose-verification.json` 全部 **17/17 通过**，独立比较 Prepared 与源下身/骨盆、rifle 相对握持、IK helpers、循环端点与图编译等。随后只对根属性发生修改的 Unarmed 左/右执行 targeted pose，`post-root-adaptation-pose-verification.json` **2/2 通过**。两轮均 errors 空、success true，进程 exit 0；位置 0.25cm/旋转 0.5° 阈值未放宽。

最终汇总 `final-validation-summary.json` 已运行 exit 0、success true、errors 空；确认 52 当前资产哈希、138 runtime 断言、17 mesh/17 skin、8 provider/8 root lock 和 165 routing 检查。

## 原始动作与 additive 资料

官方资源 206 文件、14,332,775,511 字节，原始 manifest 217 条。普通身体 FBX 99 条；追加 additive 重新解码 17 条 raw delta，11 条参考姿势还原/FBX，6 条 raw only，总计 **110 条独立身体 FBX**。参考还原版不是运行时 additive layer，没有纳入本轮 AK47 射击/换弹替换。详细语义、依赖限制及数值检查见 [09-additive-repair.md](09-additive-repair.md)。

## 最终资料归档

归档命令已运行 exit 0，输出 `Docs/SirisYouyouAnimation/Validation/Final-20261024`：**19 个来源文件、9 项成功 JSON 门槛、83 处引用重写、24 个保留的 Saved 引用**。19 组原字节与阅读副本均与 manifest 各自记录的 SHA256 一致；24 个保留引用的文件仍全部存在，无丢失。它们包含备份/临时来源，不能声称所有来源都已迁移。manifest 列出重写与保留项。

脚本拒绝缺失、`success!=true` 或含 errors 的 report；support/evidence 只作为来源保存。以下为已执行命令的记录，目录已经存在，脚本会拒绝覆盖；再次归档需使用新的输出目录。

```powershell
python SourceArt/Characters/Siris_Youyou/AnimationTools/archive_final_validation.py `
  --report Saved/SirisYouyouAnimation/lyra-preparation-report.json `
  --report Saved/SirisYouyouAnimation/prepared-pose-verification.json `
  --report Saved/SirisYouyouAnimation/deployment-result.json `
  --report Saved/SirisYouyouAnimation/deployed-routing-verification.json `
  --report Saved/SirisYouyouAnimation/deployed-pose-verification.json `
  --report Saved/SirisYouyouAnimation/post-root-adaptation-pose-verification.json `
  --report Saved/SirisYouyouAnimation/cycle-provider-adaptation.json `
  --report Saved/SirisYouyouAnimation/final-original-asset-integrity.json `
  --report Saved/SirisYouyouAnimation/final-validation-summary.json `
  --support Saved/SirisYouyouAnimation/snowbreak-deployment-mapping.json `
  --support Saved/SirisYouyouAnimation/lyra-preparation-input.json `
  --support Saved/SirisYouyouAnimation/source-import-retarget-report.json `
  --evidence Saved/SirisSnowbreakRuntimeValidation.txt `
  --evidence Saved/SirisYouyouAnimation/deployed-runtime.stdout.txt `
  --evidence Saved/SirisYouyouAnimation/deployment-apply.stdout.txt `
  --evidence Saved/SirisYouyouAnimation/deployed-routing.stdout.txt `
  --evidence Saved/SirisYouyouAnimation/deployed-pose-verification.stdout.txt `
  --evidence Saved/SirisYouyouAnimation/post-root-adaptation-pose-verification.stdout.txt `
  --evidence Saved/SirisYouyouAnimation/final-runtime-build.stdout.txt `
  --out Docs/SirisYouyouAnimation/Validation/Final-20261024
```

主要入口：[最终汇总](Validation/Final-20261024/final-validation-summary.json)、[165 项路由检查](Validation/Final-20261024/deployed-routing-verification.json)、[17 条完整姿态检查](Validation/Final-20261024/deployed-pose-verification.json)、[2 条根属性修改后姿态检查](Validation/Final-20261024/post-root-adaptation-pose-verification.json)、[实际 runtime](Validation/Final-20261024/Evidence/SirisSnowbreakRuntimeValidation.txt)。原字节位于 `Originals/`，阅读副本中的正式路径改写不等同原始报告字节。

## 视觉检查

未启动编辑器进入项目检查实际画面。用户尚未明确要求视觉验收；当前通过项均为源码、编译、资产引用、骨骼/姿态/属性与蒙皮数值检查，不能代替画面、足底接触或交互视觉结果。
