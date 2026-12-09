# 尘白禁区原生动作资源发现与提取

记录日期：2026-10-24。此文件记录实际发现；候选格式和工具支持说明与本机验证结果分开。

## 本机资源发现

- 已读取项目 `AGENTS.md`。项目工具使用 UE 5.8.2；未启动 UE 编辑器。
- 已枚举 C/D/E 文件系统、D/E 顶层目录、两个 Steam common 库、D/E WeGame 库、HKLM/HKCU 卸载项及用户/公共桌面快捷方式。
- 在 D/E 全盘可读取文件中搜索 `*.pak`、`*.utoc` 后，`Content/Paks` 目录去重结果只有 DeltaForce、Borderlands 3、Suicide Squad、Witchfire；未发现 Snowbreak/尘白禁区客户端。
- 已对 C 用户目录、D/E 的隐藏文件名搜索 `Snow`、`尘白`、`Seasun`、`FModel`、`umodel`、`UEViewer`。未发现对应游戏或提取工具。`Seasun Token Hub` 是另一应用，不能视为游戏安装。
- C Program Files、Program Files (x86)、ProgramData、用户 Local 扩展扫描数分钟未返回相关包；该扩展扫描已停止。因此结论是「未发现可读取现有客户端」，不是对所有盘受限/远程目录均不存在的断言。
- 项目现有 `SourceArt/Characters/Siris_Youyou` 为官方 MMD PMX 及转换 FBX、纹理和历史 Lyra 重定向脚本；没有本次已提取的尘白原生动作。

主要实际命令：

```powershell
Get-PSDrive -PSProvider FileSystem
Get-ChildItem -LiteralPath 'D:\steam\steamapps\common','E:\SteamLibrary\steamapps\common' -Directory
Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*','HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*','HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*'
rg --files --hidden -g '*Snow*' -g '*snow*' -g '*尘白*' -g '*Seasun*' -g '*seasun*' -g '*FModel*' -g '*umodel*' -g '*UEViewer*' 'C:\Users\Administrator' 'D:\' 'E:\'
rg --files --hidden -g '*.pak' -g '*.utoc' 'D:\' 'E:\' 'C:\Users\Administrator' | Where-Object {$_ -match '\\Content\\Paks\\'} | ForEach-Object {Split-Path $_ -Parent} | Sort-Object -Unique
```

## 格式和工具证据

- [UE Viewer 作者论坛的游戏支持页](https://www.gildor.org/smf/index.php?topic=7914.0)（正文于 2025-09-03 更新）将游戏标为 UE4.26，说明 AES 和近期自定义包；specific build 的 Snowbreak override 支持网格、纹理、动画直接导出。普通 UE Viewer build 或强制 UE4.27 不构成有效兼容性验证。
- 该论坛是工具维护方说明，不能替代对当前客户端下载的 Pak footer、索引及导出数据的实际检查。当前尚无本机游戏包，因此尚不能确定本次包的加密标志、压缩方式和角色内部 ID。
- 已确认可用 `D:\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe`、`C:\Program Files\7-Zip\7z.exe`、`D:\Blender\blender.exe` 与 Python 3.13。
- `inventory_snowbreak_resources.py` 只读枚举包，检查标准 UE Pak footer 和索引加密标志，并可对工具输出资产索引生成角色名/动作候选行。布局依据项目所用引擎 `Engine/Source/Runtime/PakFile/Public/IPlatformFilePak.h`。自定义 footer 不会被误报为未加密。

## 角色识别与提取规则

1. 等主 agent 官方客户端资源下载完成后，先生成原始包路径、体积、footer、版本、加密标志清单。
2. 将资产索引保存到本目录，再搜索 `Siris/Youyou/瑟瑞丝/瑟瑞斯/悠游`。如果游戏使用 `girlNNN` ID，必须依据骨架、角色装配引用、配置或导出网格验证 ID，不能猜测。
3. 对已验证角色骨架追踪 AnimSequence 和动画蓝图引用，覆盖共用 locomotion/weapon 动作；不要只导出名称含角色 ID 的片段。
4. 原始提取及动作导出仅写入 `SourceArt/Characters/Siris_Youyou/ExtractedAnimations`；记录工具版本、override、输入包和导出结果。此 agent 不修改 Content/Source。
5. 导出验证至少核对动作数、骨架、轨道数、帧数/时长与采样率。工具报错、空导出、缺 uexp/ubulk 都不能算成功。

## 当前状态

本机原有客户端未发现，随后已从官方分发 CDN 成功下载真实游戏包。动作导出由工具 agent 继续执行，本文当前不宣称动作替换完成。

## 官方客户端获取（已实际执行）

1. 主 agent 从官网 API 返回链接下载 `D:\Tools\SnowbreakAcquisition\SeasunGameInstaller-CBJQos-cbjq.exe`，签名有效，SHA256 为 `11E44B6498652546CC6F16D6119C593628F27DE9939092D6D67360DB0B15B94B`。
2. 7-Zip 识别为 NSIS-Park-3 Unicode，LZMA，CLI 解包 202 个文件至 `D:\Tools\SnowbreakAcquisition\InstallerExtracted`。未由此 agent 安装或启动游戏。
3. 从安装器 `Cache/xlauncher_remote_v15.json` 的 cbjq 条目确认官方配置及下载清单端点；实时响应已保存本目录 `official-Remote.json`、`official-InstallEntry.json`、`official-SyncEntry.json`、`official-RepairEntry.json`。
4. 官方 Production SyncEntry 返回游戏版本 `3.6.0.215`，PublishId `6a56e9da7014a79c03c0b119`，完整下载 53,342,197,339 字节、安装 54,242,390,753 字节。
5. 下载官方 `https://cbjq-client.xoyocdn.com/games/cbjq/PublishVFS/6a56e9da7014a79c03c0b119.vbt`。该文件为 gzip 包装的 protobuf。其 schema 从同一官方安装器 `ssgvfsdownloader.dll` 内的 `vfspak.proto` 描述符读取，没有推测字段或改写官方清单。
6. 已解析完整 794 文件清单，包含 624 个 Content/Paks 包；官方 manifest 使用 1,048,576 字节块、SHA256 base32 哈希、SubPath `v4.1`。元数据保存在 `E:\SnowbreakResourceWork\Metadata`。
7. 为确认真实请求，使用 ctypes 调用官方 `ssgvfsdownloader.dll` 下载 API，设置专用 `E:\SnowbreakResourceWork\Client` 输出、8 MiB/s 限速，25 秒后 Abort。该探测只下载文件，未启动游戏；日志 `Metadata/official-dll-probe.log` 给出确切分块 URL。临时探测目录中的 `.vfspre/.vfsdl` 是占位/部分文件，不可作为完整资产使用。
8. 最终下载器使用纯 Python 获取指定块；每块 gzip 解压并比对官方块 SHA256，组装后再次比对完整 SHA256 和长度，再将 `.official-download` 改为原始文件名。完整已校验资源位于 `E:\SnowbreakResourceWork\Downloaded`，包 basename 保持原样。

确切内容 URL 格式：

```text
https://cbjq-client.xoyocdn.com/games/cbjq/PublishFiles/v4.1/{crc32(file_hash)%100}/{file_hash}/{base32(chunk_sha256)}.vbin
```

补充元数据 `PublishVFS/{PublishId}.vbtchecksum` 是 gzip/protobuf，提供各文件每块 SHA256、偏移和压缩长度。`{PublishId}.vhmp` 记录压缩哈希映射；当前分块下载不依赖该映射。

实际执行命令：

```powershell
& 'C:\Program Files\7-Zip\7z.exe' x 'D:\Tools\SnowbreakAcquisition\SeasunGameInstaller-CBJQos-cbjq.exe' '-oD:\Tools\SnowbreakAcquisition\InstallerExtracted' -y
python 'D:\Tools\SnowbreakAcquisition\decode_official_manifest.py'
python 'D:\Tools\SnowbreakAcquisition\official_downloader_probe_log.py'
python 'D:\Tools\SnowbreakAcquisition\decode_checksums.py'
python 'SourceArt\Characters\Siris_Youyou\Tools\read_official_snowbreak_manifest.py' --launcher-dll 'D:\Tools\SnowbreakAcquisition\InstallerExtracted\ssgvfsdownloader.dll' --output 'E:\SnowbreakResourceWork\MetadataReproduction'
python 'SourceArt\Characters\Siris_Youyou\Tools\download_official_snowbreak.py' --metadata 'E:\SnowbreakResourceWork\Metadata' --out 'E:\SnowbreakResourceWork\Downloaded' --select 'Patch_NonUFS-WindowsNoEditor_3_P.pak$'
python 'SourceArt\Characters\Siris_Youyou\Tools\download_official_snowbreak.py' --metadata 'E:\SnowbreakResourceWork\Metadata' --out 'E:\SnowbreakResourceWork\Downloaded' --select 'Game/Binaries/Win64/Game.exe$' --workers 20
python 'SourceArt\Characters\Siris_Youyou\Tools\download_official_snowbreak.py' --metadata 'E:\SnowbreakResourceWork\Metadata' --out 'E:\SnowbreakResourceWork\Downloaded' --select 'Characters|Blueprints|Animation' --workers 20
python 'SourceArt\Characters\Siris_Youyou\Tools\download_official_snowbreak.py' --metadata 'E:\SnowbreakResourceWork\Metadata' --out 'E:\SnowbreakResourceWork\Downloaded' --select 'Patch_.*\.pak$|Mod_.*\.pak$' --workers 20
python 'SourceArt\Characters\Siris_Youyou\Tools\download_official_snowbreak.py' --metadata 'E:\SnowbreakResourceWork\Metadata' --out 'E:\SnowbreakResourceWork\Downloaded' --select 'Content/Paks/[^/]*Engine[^/]*\.pak$' --workers 20
python 'SourceArt\Characters\Siris_Youyou\Tools\download_official_snowbreak.py' --metadata 'E:\SnowbreakResourceWork\Metadata' --out 'E:\SnowbreakResourceWork\Downloaded' --select 'Settings|Script|PreloadConfig' --workers 20
```

已交接给工具 agent 的真实小包：`Downloaded/game/Game/Content/Paks/Patch_NonUFS-WindowsNoEditor_3_P.pak`（1,189,814 字节）；Game.exe 为 130,198,520 字节。工具 agent 已回报真实包以 Pak v12 成功挂载，2024 年候选 AES 主 key 对该批包有效。AES 成功与否以工具实际 mount/read 结果为准；footer 清单不能替代正确解密。

目标角色别名线索已加入 Siris / Freefin / Youyou / girl133 / 瑟瑞斯 / 瑟瑞丝 / 悠游；`girl133` 目前仅外部线索，需要继续用游戏内引用验证。不能混用 Siris-Ksana。

`read_official_snowbreak_manifest.py` 已独立重跑，重建的 `publish-table.json` 与初次解析结果逐字节一致。该脚本依赖当前已安装的 `google.protobuf`；主下载器及 footer 检查器均只用 Python 标准库。

补齐的依赖：4 个 Engine 包（合计 743,625,584 字节），用于 UE4.26 默认动画压缩 codec 设置；20 个 Patch/Mod 包（807,275,570 字节），用于最新配置/替换文件；Settings/Script/PreloadConfig 三包（94,061,740 字节），用于角色 ID、模型/装甲配置引用验证。上述依赖已下载且完整 SHA256 校验成功。

原始 `official-Remote.json` 实际由服务器按 GBK 编码发出；字节原件保留为 `official-Remote.raw`，可读 JSON 已准确转换为 UTF-8（AppName 为「尘白禁区」）。没有使用乱码字符串作为路径或角色识别依据。

## 下载最终验收

- 首批选定 191 个官方文件已全部下载完成：190 个 Pak 与 1 个 Game.exe，总计 13,420,053,631 字节。后续身份/引用审计发现动力翼板依赖，补下载 15 个 Props 包（912,721,880 字节）。**当前合计 206 文件、205 个 Pak 与 1 个 Game.exe，总计 14,332,775,511 字节**；205 个 Pak 为 14,202,576,991 字节。
- 每个文件均依官方块校验表验证每块 SHA256，随后验证整文件 SHA256 与长度；最终目录审计无缺失、无错误长度。
- 完整结果路径：`E:\SnowbreakResourceWork\Downloaded\game\Game\Content\Paks`；Game.exe 路径：`E:\SnowbreakResourceWork\Downloaded\game\Game\Binaries\Win64\Game.exe`。
- 本目录保存 `official-publish-table.json`（完整官方文件清单）、`official-download-receipts.jsonl`（本次成功校验收据）、`acquisition-audit.json`（206 项最终审计）、`pak-footer-inventory.json`（205 个真实包清单）。完整大体积块校验元数据保存在 E 盘 Metadata，不复制到项目。
- 最终审计发现并发下载进程的共享收据日志漏了一条 `PAK_Engine-WindowsNoEditor.pak`；该文件重新执行完整 SHA256 后补齐收据。下载器已加入跨进程日志锁并通过实际写入检查，避免后续并发丢失收据；资源文件本身没有校验失败。
- 角色包、蓝图、补丁、Engine codec 依赖、Settings/Script/PreloadConfig 现均到齐，已向导出工具 agent 交接。工具 agent 负责后续资产类型、角色引用、动作转换验证及导出报告。
- 本 agent 没有修改项目 Content/Source，没有启动游戏或 UE 编辑器，没有进行视觉检查。
