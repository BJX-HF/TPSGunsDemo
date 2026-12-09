# 版本绑定的动画层接入与只读复验（2026-12-09）

负责子任务：`repair_stop_blending`。主 agent 已后台执行 V3 接入和全新进程只读复验，均 exit code 0、success true。实际执行结果见 `Saved/SirisAnimationReview_20261209/quality-deployment.json` 和 `quality-deployment-verification.json`；本页不声明最终画面已验收。

## 工具与边界

- `apply_animation_quality_layers.py`：仅修改现有两个 Siris 具体动画层 CDO 的动画引用；继续继承 Lyra 原有父类和状态机。修改前保存 CDO 快照、输入报告哈希以及角色部件/武器/共享 Lyra 基类哈希。
- `animation_quality_deployment_contract.py`：共享的只读版本、哈希与证据检查，不执行部署。
- `verify_animation_quality_deployment.py`：重新加载持久化层，比较候选层 CDO、修改前快照和资产哈希；无 save、compile、import、set_editor_property 调用。
- 三者要求 UE 5.8.2 Build 56702186、`-run=pythonscript -unattended -nullrhi` 和明确的 `-SirisQualityVersion=2` 或 `3`。缺少版本参数时拒绝，避免默认采用旧候选。

## 接入前检查

要求 17 个对应版本的候选动画和两个对应版本的候选层。实际资产哈希必须同时符合 preparation 和独立压缩采样 verification，两个报告的资产集合必须一致。

| 证据 | V2 | V3 |
|---|---|---|
| Preparation | `quality-candidate-preparation.json` | `quality-candidate-preparation-v3.json` |
| 压缩采样 | `candidate-verification.json` | `candidate-verification-v3.json` |
| 扩展状态机 | `extended-candidate-v2.json` | `extended-v3.json` |
| 七相位进程 | `StopSweep/v2-processes.json` | `StopSweep/v3-processes.json` |
| 三方停止比较 | `StopSweep/comparison-v2-stock-v1.json` | `StopSweep/comparison-v3-stock-v2.json` |

所有成功标识、版本路径、图层类、无缺骨/非有限数检查、完整七相位、稳定 Cycle 前置条件、比较报告的输入哈希都必须匹配。七相位进程的 exit code 必须为 0。V3 还检查 `prepare-v3-process.json`、`verify-v3-process.json`、`extended-v3-process.json` 的 stage、version 和真实 exit code。

V2 前三阶段的进程成功由主 agent 工具结果记录，文件 gate 检查这些阶段的成功报告；不伪造缺失的历史进程 JSON。

补充端到端审查后，V3 的 extended 和每个 stop phase 必须具有 runner 记录的运行前后 preparation SHA-256、19 个候选资产 SHA-256、输入未变标识，以及该次输出 JSON 的 SHA-256 和新鲜度。Gate 将这些记录与当前选定 V3 内容再次核对，拒绝“同 LayersV3 路径但重新生成过资产、仍使用旧 trace”的情况。`quality_candidate_evidence.py` 为不导入 Unreal 的只读证据 helper；两种 runner 均使用它。

V3 gate 只采用 V3 preparation 的配置快照，不递归要求历史 V2 preparation 的旧配置哈希仍然有效。V1/V2 保留资产作为对照输入的哈希仍按 V3 当前快照检查。静态审查时实际读取 V3 的 19 个候选以及全部 protected/configuration 输入，未发现哈希不匹配。

另外修复了：验证报告和 trace 重复行的遗漏检查；图层 kind 与 destination 的对应关系；必须读到 root-motion 策略；部署前置失败时写出本次失败报告，避免保留旧成功状态；V2 runner 的扩展输出文件名与历史 gate 约定保持一致。

## 接入后的只读复验

- 两个实际运行层的每个动画引用必须与对应候选层完全一致。
- 父类必须等于候选和修改前父类；没有新增本地动画图节点。
- 比较能够通过 Python 反射读取的图清单；未暴露的清单明确记为 `null`，不声称检查了引擎未暴露的信息。部署代码自身不含图创建或修改操作。
- 所有可读取的非引用配置同时与候选和修改前快照一致，含包含动画引用的结构体内其它数值；动画引用本身单独精确比较。Montage 委托要求相同类型且均为空绑定。
- 原 17 个动画仍与备份 SHA-256 完全一致；所选 19 个候选资产、角色部件、两武器和共享 Lyra 基类哈希不变。
- 复验前后再次检查读取资产的哈希，确认验证器没有修改资产。

子 agent 已完成三个脚本的 Python 语法编译检查；没有启动 UE、部署资产或控制桌面。后台执行及最终整合由主 agent 负责。

V3 七相位结束后，通过 AST 白名单提取实际 `prerequisites()` 及只读辅助函数，以文件系统路径/哈希适配器在不导入 Unreal 的环境运行完整文件 gate，19 个候选、8 个绑定报告全部通过，记录为 `deployment-gate-static-v3.json`。该检查发现并修正状态机报告的 `longest_stable_cycle_seconds` 实际为按刺激名分组的字典：现在检查 `phase_forward >= 0.5`。本预检不替代引擎内 CDO 快照或实际部署后只读复验。

## V3 实际执行结果

主 agent 执行 `apply-v3` 和 `deployment-verify-v3`，两个后台进程的实际 exit code 均为 0。部署仅修改既有 `SnowbreakLayers/ABP_Siris_Rifle`、`SnowbreakLayers/ABP_Siris_Unarmed` 两个运行层，指向已验证的 V3 候选引用。没有新增角色或全局动作选择架构。

全新进程的部署后只读复验 **252/252 项通过**，报告 success true、errors 为空。检查覆盖：

- 每个运行层 32 个动画引用属性，均与对应 V3 候选层一致。
- 每层 82 个可读取配置字段与部署前、候选一致，包括每层 6 个空绑定 Montage 委托。
- 父类保持一致，每层本地动画图节点数量仍为 0。
- 四类图清单均未向 Python 暴露，实际记录均为 `null`；未将不可读取信息误写成已完整检查。
- 原 17 个动画保留，19 个 V3 候选、角色部件、两武器和共享 Lyra 基类哈希符合前置证据。
- 验证器观察的 106 个资产文件前后 SHA-256 一致，验证过程没有修改这些资产。

接入、持久化资产验证和下述最终 runtime 复跑已完成；默认运行层状态机的综合结论由主 agent 汇总。图像/交互验收与这些后台数值证据分别记录。

## 运行时根运动测试适用范围修正

第一次最终 runtime 测试出现两项失败：`SF_Unarmed_Jump_Start_Loop` 和 `SF_Unarmed_Jump_Fall_Loop` 的根运动速度为 0。二者使用原 Lyra 配套空中回退；空中循环的身份根运动属性是合法输出。旧测试仅依据 `bForceRootLock && bEnableRootMotion` 就要求每段根运动速度 >10 cm/s，将“步幅扭曲最低驱动速度”错误地应用于空中动作。原始失败证据由主 agent 归档至 `Saved/SirisAnimationReview_20261209/RuntimeInitialScopeFailure`。

`Source/LyraEditor/Commandlets/LyraSirisRuntimeValidation.cpp` 现在按实际加载的 sequence 资产名中的 `_Jog_` 动作角色，仅对 Jog 执行原先的 **MinSpeed >10.0 cm/s** 阈值。未降低阈值、未修改动画资产、未给个别失败文件添加特判。

所有原先进入根运动检查的资产仍必须通过：provider 存在、输出根严格锁定、属性存在且有限、属性与源根轨道 delta 一致（包括循环接缝）。非 Jog 仅增加 INFO 说明 stride 最低速度不适用。新增 checked/expected 覆盖计数，若任何已加载 Jog 因 flags 或 provider 路径未执行速度阈值，覆盖检查也会失败。

对子 agent 当前实际 V3 runtime 清单的静态检查确认：17 个资产中，Rifle/Unarmed 四方向共 8 个 Jog 仍适用该阈值，4 个空中循环不属于 stride。`git diff --check` 通过。

主 agent 随后完成 UE 5.8.2 增量编译，exit code 0、耗时 13.45 秒（`build-runtime-scope.stdout.txt`），并在全新后台进程复跑 runtime，`runtime-v3-process.json` 的 exit code 为 0。

最终 `deployed-runtime-validation.txt` 为 **151 PASS、Failures=0**，包括全部 17 个动画的有限骨骼检查、17 个蒙皮网格检查，以及 12 组根运动属性与源轨道/接缝一致性检查。8 个 Jog 的速度检查实际执行且全部仍大于 10 cm/s，覆盖项明确为 `checked=8 expected=8`；两个零根速 Unarmed 空中回退仍通过锁根和属性一致性检查，仅不承担步幅最低速度要求。首次失败与最终通过证据分别保留，未修改资产来迎合测试。
