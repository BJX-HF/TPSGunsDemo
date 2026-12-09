# 瑟瑞斯-悠游原游戏动画提取与替换

## 目标与状态

**最新状态：2026-12-09 动画质量修复 V3 已接入，并完成后台复验。** 保持 Lyra 架构，只更新现有两个 Siris 动画层引用。修正来源坐标、空手/持枪上身适配和慢跑周期，改善左移/后退支撑与停止衔接；17 槽现为 **13 个适配动作 + 4 个原 Lyra 配套空中回退**。656 项压缩检查、252 项部署检查及 151 项运行断言通过，部署层与候选的约 119 万个采样数值一致。实际视觉验收未执行，部分滑步与变向高尾仍有残差。详见 [本轮过程与结果](11-animation-quality-review.md)、[V3 选择及限制](15-v3-selection-review.md) 和 [本轮证据归档](Validation/QualityReview-20261209/archive-manifest.json)。

2026-10-24 开始。目标：提取《尘白禁区》瑟瑞丝·悠游的原始动作，保存可复现的导出结果与来源记录，适配当前工程骨架，并替换游戏中实际驱动该玩家角色的动作。

提取阶段归档：官方所需资源 **206 个文件、14,332,775,511 字节**已下载并逐块/整文件校验；悠游身份确认对应默认 `girl013b`。正式归档覆盖 **217 条原始 AnimSequence**。99 条普通身体 FBX 外，additive 修复已保留 17 条 raw delta、还原 11 条参考绝对姿态 FBX、6 条 raw only，合计 **110 条独立身体 FBX**，详见 `09-additive-repair.md`。23 条优先动作已导入并完成 ContactV2 重定向，先前 rush 左右足高偏差已修复。

**2026-10-24 首次接入历史记录**：17 个运行槽位为 idle 3、idle break 2、四向 jog 8、空中循环 4，使用 9 条不同原生源序列。首次 apply 新增 17 clips + 2 动画层，修改角色 part 与两条武器规则共 3 个既有资产。当时 runtime 138 断言、17 mesh/17 skin、8 provider/8 root lock，Failures 0；fresh routing 165 checks/0 errors；完整 deployed pose 17/17 与根属性修正后 targeted pose 2/2 均通过、进程 exit 0，位置 0.25cm/旋转 0.5° 阈值未放宽。132 条原版 Lyra 序列哈希未变，初始 740 项资产中 739 未变、1 项为预期 Siris part 修改；当时汇总确认 52 资产哈希。详见 `10-final-validation.md` 和 [首次接入报告归档](Validation/Final-20261024/archive-validation-manifest.json)。该历史报告不能代替本轮质量验收；当时也未执行视觉验收。

## 交付范围与证据索引

| 范围 | 当前记录 |
| --- | --- |
| 官方资源 | 205 个 Pak + Game.exe，版本 3.6.0.215；`01-resource-extraction.md`、下载收据与 acquisition audit |
| 角色身份 | `girl133 → AppearID 1213 → girl013b`，默认装甲 721301；`05-character-identity.md` |
| 原始序列 | 战斗身体 120（含 4 条纠正姿态）、展示身体 20、face01 20、face02 11、动力翼板道具 46，共 217 |
| 正式归档 | `SourceArt/Characters/Siris_Youyou/ExtractedAnimations`；根 source-animation-manifest 与 archive-integrity，详见 `06-export-completeness.md` |
| FBX | 普通身体 99 + additive 参考还原 11 = 110 条独立身体 FBX；17 raw delta、6 raw only，见 `09-additive-repair.md` |
| 导入/重定向 | 23 条优先动作；原生轨与 Manny ContactV2 分开保留，见 `02-project-integration.md` 与源导入报告 |
| 足部分析 | 23 条姿态、11 条平面循环；左右踝高差均 <0.68cm，接触事件和速度是推断值；`07-foot-contact-and-root-motion.md` |
| 正式接入 | 17 个目标槽位、2 个独立动画层，rifle 上身保留、原生下身/骨盆与必要 IK 适配；`08-runtime-adaptation.md` |
| 最终应用/检查 | apply/runtime/routing、17 full + 2 targeted pose、完整性与汇总均通过；`10-final-validation.md` |
| 最终报告归档 | `Validation/Final-20261024`：19 个来源文件、9 项成功报告门槛，原字节/SHA256及阅读副本；83 引用重写、24 Saved 引用明确保留 |

## 分工

| 执行者 | 模型 / 思考强度 | 工作与记录 |
| --- | --- | --- |
| 主 agent | 当前会话模型 | 统筹、下载协调、整合、备份与最终验证；本文件 |
| locate_extract | GPT-6.1 Sol / high | 本机客户端定位、包识别、提取；01-resource-extraction.md |
| project_animation | GPT-6.1 Sol / high | 实际运行引用、骨架、导入和替换路线；02-project-integration.md |
| export_toolchain | GPT-6.1 Sol / high | 工具兼容性、一手来源、导出格式；03-export-toolchain.md |

## 环境与保护

- 项目：`D:\TPSGunsDemo\TPSGunsDemo`。
- 已核验 `D:\UE_5.8\Engine\Build\Build.version`：UE 5.8.2，Changelist 56702186。
- 开始时已有大量未提交改动，记录在 `initial-git-status.txt`。不回滚、不覆盖无关改动。
- 当前玩家使用隐藏 Manny + 原版 Lyra AnimBP，Siris 外观实时重定向；旧离线预览动画不是实际运行替换点。
- 依据项目 AGENTS.md，当前仅做源码、编译和无窗口验证；用户明确要求视觉检查后才打开项目检查画面。
- 原始提取输出已保存于 `SourceArt/Characters/Siris_Youyou/ExtractedAnimations`；中间格式和导入资产分开保存。实际替换前记录目标路径、备份和原引用。

## 完成标准

1. 记录客户端来源、版本、资源包及工具版本；确认目标角色和动作对应关系。
2. 导出动画及所需源骨架，保留动作清单、帧数、时长、采样率和根运动信息。
3. 明确原游戏骨架与现有 MMD 骨架差异，完成单位、朝向和重定向适配。
4. 接入实际运行链路，保留没有源动作对应项的明确回退；不将其他角色动作冒充目标角色动作。
5. 完成必要编译、资产加载/蓝图及运行时非视觉验证；分别记录检查通过项、未验证项和阻塞。

## 过程日志

- 已创建持续 goal，启动三个独立 agent。
- 已保存工作区初始 Git 状态，核对 UE 版本。
- 初始 Siris 源资产为 MMD 模型及转换 FBX；本机未找到原游戏客户端，后续改用官方安装器清单取得所需资源。
- 已定位官方国服站点 <https://www.cbjq.com/>，准备在本机没有客户端时通过官方渠道取得客户端资源。
- 官网实际脚本基址为 `https://www.cbjq.com/p/zt/2023/04/13/index/`。PC 下载 API 为 `https://py-api.cbjq.com/ws/cbjq/sendcode/get_pc_downlink_setting`；网页与返回数据已归档。
- 下载官方安装器到 `D:\Tools\SnowbreakAcquisition\SeasunGameInstaller-CBJQos-cbjq.exe`，长度 164,138,680 字节，SHA256 `11E44B6498652546CC6F16D6119C593628F27DE9939092D6D67360DB0B15B94B`。Authenticode 状态 Valid，签名方 Chengdu Westhouse Interactive Entertainment Co., Ltd.。
- 安装器窗口可显示但暂未响应 Computer Use 输入；未据此宣称安装成功。资源 agent 通过 7-Zip 读取 NSIS 安装内容和官方远程配置，改为解析官方客户端下载清单。
- 官方 SyncEntry 返回 Production `3.6.0.215`、PublishId `6a56e9da7014a79c03c0b119`，完整下载约 53.34 GB、安装约 54.24 GB。拟在 `E:\SnowbreakResourceWork` 取得需要的包，优先按清单缩小范围。
- 已解析官方发布清单的 794 项文件记录，包含相对路径、体积、校验哈希：`E:\SnowbreakResourceWork\Metadata\publish-table.json`。
- 初始只读审计完成：0 errors，当时 740 项 uasset 前后哈希未变。正式部署后的最终复核为 739 未变、1 项预期 Siris part 修改；这与初始只读阶段的结果分别记录。当前 MMD/Siris 骨架 540 骨、Manny 161 骨；64 个离线预览序列未被运行资产引用。
- 完成资产备份：位置见 `backup-location.txt`，包含现有 Siris 109 项资产（约 81 MB）、标签配置及相关部件源码，并附逐文件 SHA256。
- 新增 `AnimationTools/validate_actorx_exports.py`，独立检查 PSA 块边界、骨架层级、帧/键数量、四元数数值、根位移和 SCALEKEYS。已用明确标记 synthetic 的 1 骨/2 帧/30 fps/10 cm 根位移样本验证，报告 `Saved/SirisYouyouAnimation/actorx-synthetic-validation.json`。这只验证工具，不代表已经导出或验收真实角色动画。
- 资源 agent 经官方 DLL 下载日志确认内容分块 URL：`/PublishFiles/v4.1/{crc32(filehash)%100}/{filehash}/{base32(chunkSHA256)}.vbin`。首个 1 MiB 分块已下载、gzip 解压，并与官方 SHA256 一致；继续组装小 Pak，随后取 Characters/Blueprints 与必要依赖。
- 工具 agent 已验证 UEFormat 合成样本经 Blender 4.2 导入、FBX 导出后保留 1→2 缩放轨。旧 PSA 插件会忽略 SCALEKEYS，转换脚本已对非单位缩放明确拒绝，实际动画优先考虑 UEFormat。
- 真实官方包读取成功：`Patch_NonUFS_3_P`、`APP_Game_Blueprints_0`、`PAK_Starter_Game_Blueprints_1` 共 7594 个索引文件，Pak version 12，unmounted=0，CLI exit=0。报告 `Saved/SirisYouyouAnimation/RealPakInventory-KeyCandidate/inventory.json`。公开候选主密钥已实际验证可用，密钥不嵌入源码。
- 角色/蓝图相关 163 包约 11.64 GB 开始批量下载，保留原 basename：`E:\SnowbreakResourceWork\Downloaded\game\Game\Content\Paks`。游戏 EXE 130 MB 已完成逐块及整文件 SHA256 校验，仅供静态分析。
- 第一阶段官方下载扩展到依赖：190 个 Pak + Game.exe，共 13,420,053,631 字节；191 项校验通过。后续补齐至 **205 个 Pak + Game.exe、206 个文件、14,332,775,511 字节**，全部逐块和整文件 SHA256 校验通过。收据见 `official-download-receipts.jsonl`、`acquisition-audit.json`，完整资源位于 `E:\SnowbreakResourceWork\Downloaded`；不要混用 `Client` 下未完成探针文件。
- 包内身份链：`Settings/all_language/ui/card.txt` 的 girl133/title/suits 对应瑟瑞斯/悠游/Siris-Freefin；`item/templates/card.txt` 的 `I18n=card.girl133`、`AppearID=1213`；`PreloadConfig/Characters/1213.uasset` 进一步引用 `BP_Girl013b` 及其技能 Montage。详细证据见身份审计。
- `LyraSirisRuntimeValidation.cpp` 新增可选 `-SirisAnimationList=<文本路径>`，可使用每行一个完整资源路径的列表测试新的 Manny 动作，仍在临时 World 内经真实 Siris 重定向/动态骨和蒙皮链验证，默认旧用例保持。新路径逐20个采样检查骨骼有限性/范围，静止脚手的位移仅记录，不错误要求 idle 移动。该入口不验证实际状态机选择，后者须另做资产/运行规则验证。
- UE 5.8.2 `LyraEditor Win64 Development` 编译成功，15.64 秒；新名单入口以2条原版序列 smoke 验证 exit=0、Failures=0，49,525个蒙皮顶点检查通过。报告 `Saved/SirisYouyouAnimation/runtime-harness-smoke-report.txt`。这是测试入口验证，不等价于新源动作验收。
- 工具 agent 完成悠游基础装甲正式导出：167 `.ueanim`，实际基础身体模型与完整 Skeleton；338 项导出结果成功、0失败。开始供重定向使用的 FBX 转换，原始 UEFormat 保留。
- 独立复核保留 6 组 UI 同 basename 的不同源路径；95 条 Hero 直接 AnimSequence 依赖由 Base 90 + Props 5 全部覆盖。
- 最终归档补齐 Props 46 条和 CorrectivePoses 4 条，根清单达到 217 条/217 配套、0 errors；另保留 3 条道具 Montage 和 4 条 PoseAsset metadata/raw。归档 1309 个文件、879,463,486 字节的复制 SHA256 一致。
- BodyArchive 完成 99 条绝对身体动画 FBX；17 条 additive 因元数据语义矛盾和 base-pose 依赖暂不烘焙，保留原始 cooked/metadata/UEAnim。不把保存文件冒称为全部压缩/additive语义无损恢复。
- 23 条优先源动作已导入 UE 5.8.2 并重定向至 Manny ContactV2；source-contact、身高比和参考足踝高度偏移使 rush 左右最低踝高差从 9.571cm 降至 0.473cm。11 条循环最大差 0.673cm；未进行视觉验收。
- 读取现有 132 条 Lyra 契约，确定稳态循环无需捏造 Distance；起步/急停/转身/蹲伏/换弹及真实距离曲线保留回退。17 个候选采用源下身/骨盆，rifle 保留 Lyra 上身握枪姿态，四向 jog 重建推断根速度供 stride warping。
- 候选准备报告与部署 API 探测已取得输出；早期 Python shutdown access violation 与 prepared 覆盖保护保留为历史记录。V3 全 17 条生成 exit 0；独立验证的 10 项失败均为帧间 helper 位置超过 0.25cm（最大约 1.8cm），不是下身/握持/loop 保留检查失败。
- V4 将 cycle 重烘为 120Hz、idle break 为 60Hz，生成 exit 0；fresh 独立验证 `prepared-pose-verification.json` 全部 17 条 errors 0、success true、process exit 0，位置 0.25cm/旋转 0.5° 阈值未放宽。17 个槽位实际来自 9 条不同源序列。
- 已补充 MontagesOnly 根锁定、RootMotionProvider 真实属性的源码检查入口并完成编译；最终八条循环均有 provider、root lock 与跨 loop PASS。Unarmed 左/右两个新副本显式启用根属性，原 Lyra 同名片段不改，见 `10-final-validation.md`。
- AdditiveRepair 完成 17 条 raw delta 重新解码、11 条参考绝对姿态/FBX、6 条 raw only；不将参考还原版当作运行时 additive layer，不修改本轮 AK47 射击/换弹。独立身体 FBX 总计 110；详见 `09-additive-repair.md`。
- 正式 apply exit 0：17 clips + 2 layers，修改 Siris part、AK47/rifle 规则共 3 个既有资产，已保存备份。真实 cosmetic merged tag、PickBestAnimLayer、linked class 实例与 Manny/Quinn 默认选择通过；17 目标经实际重定向/动态骨/蒙皮检查 Failures 0、exit 0。
- 最终 fresh 路由验证增至 165 checks/0 errors、exit 0，132 条原 Lyra 序列哈希未变。17 条完整 deployed pose 与仅修改根属性的 2 条 targeted pose 均成功；最终 runtime 138 断言、17 mesh/17 skin、8 provider/8 root lock、Failures 0。汇总脚本确认 52 当前资产哈希，success true/errors 空。
- `archive_final_validation.py` 已成功执行 exit 0，输出 `Docs/SirisYouyouAnimation/Validation/Final-20261024`：19 selected files、9 successful JSON gates、83 引用重写。24 个 Saved 引用在 manifest 明确保留，含备份/临时来源，不能声称所有来源已迁移。原字节与阅读副本分别保存 SHA256；归档不触发 UE 或部署。
