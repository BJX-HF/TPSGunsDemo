# 瑟瑞斯·悠游原生动画源文件

来源：官方国服 Production 3.6.0.215，PublishId `6a56e9da7014a79c03c0b119`。下载包保留原文件名，并通过官方分块及整文件 SHA256 校验。

包内确认链为 `card.girl133`（瑟瑞斯／悠游、Siris／Freefin）→ `AppearID/CharacterID=1213` → `BP_Girl013b`。默认皮肤行 `瑟瑞斯-悠游-DLC32`、ID 721301，使用 `girl013b_body01_skm` 与 `ABP_Girl013b_Phy`。不是其他 Siris 装甲或泳装皮肤。

`UEFormat/Base` 保存 167 条 AnimSequence：116 条战斗身体、20 条菜单身体、31 条脸部序列；`UEFormat/Props` 另保存动力翼板46条AnimSequence及3个Montage的转换输出，配套真实mesh与独立Skeleton；`UEFormat/CorrectivePoses` 保存4条修正姿态序列与4个PoseAsset的metadata及raw。合计217条AnimSequence均有导出伴随文件，来源、帧数、原始时长、Skeleton、notifies和SHA256见 `source-animation-manifest.json`。这不等同于217条全身动作；不同身体、菜单、脸部和道具使用不同Skeleton。

`Cooked/Base`、`Cooked/Props` 保留233组从官方Pak实际解密提取的原始包及配套数据。这些是回溯依据；cooked包不等同于UE5.8编辑器可编辑资产。4个PoseAsset的UEFormat转换实测不支持，已保留其原始包与metadata。

`FBX/BodyArchive` 有99个可直接播放的身体动作FBX，并在 `conversion-report.json` 记录另外17个明确additive身体动作的跳过原因及base引用；`FBX/Locomotion` 与 `FBX/LocomotionAdditional` 是其中23条优先接入用的便捷副本。因此FBX文件共122份，对应99个独立源动作。未把菜单、面部或翼板动作当成人形重定向输入。

实际转换保留真实body mesh的224骨bind pose，并追加完整原生Skeleton中191个未加权骨，得到415骨；没有排除骨轨。3个非Bip001 helper的bind差异通过逐帧原生绝对pose重新烘焙，并在首/中/末帧对原完整Skeleton做矩阵比较。FBX时间按原始 `.uasset.json` 的 `(NumFrames-1)/SequenceLength` 保留；CUE4Parse导出的 `NumFrames/SequenceLength` 帧率只作为原始记录保留。

已发现固定版CUE4Parse对部分additive序列的UEAnim metadata与原始JSON矛盾（原始明确additive，UEAnim却标为None），直接转换会产生零scale/不可逆矩阵。故原始cooked包和metadata是这些序列的依据，不声称它们的UEAnim已完成无损解码，也不将它们混入普通FBX。原始217序列中有23条明确序列化additive类型；字段未序列化时清单保留unknown。

`archive-integrity.json` 记录所有工作文件到归档的相对路径、字节数及SHA256；当前1309份复制文件（879,463,486字节）全部与Saved来源一致。归档内的conversion-report保留当次Saved绝对路径作为运行证据，最终归档路径以integrity/source manifest为准。Saved工作目录继续保留。

完整过程、工具版本、校验和项目接入结果见项目 `Docs/SirisYouyouAnimation/README.md`。

后续独立修复追加于 `AdditiveRepair`：17条身体增量均从原Pak重新解码为带原语义的raw-delta UEAnim，其中11条具有明确普通base，另生成reference-reconstructed UEAnim与FBX；6条基准自引用或依赖自引用的片段没有伪造absolute。现有Blender插件不应用additive元数据，不能直接播放raw-delta。新增70份复制文件由其独立manifest逐一SHA256核对，原1309份归档重新核对无变化。上述11份FBX是参考姿势还原版，没有替换项目AK47武器动作；方法、依赖及验证边界见 `Docs/SirisYouyouAnimation/09-additive-repair.md`。
