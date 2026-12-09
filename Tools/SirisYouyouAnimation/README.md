# Siris 动画提取工具

本目录保存项目自有提取、转换和验证源码。第三方仓库、编译输出、缓存、测试容器与本地解密材料不入库。游戏运行使用 `Content/Characters/Siris_Youyou` 中已接入的资产，不需要先运行这些提取工具。

## 复现工具依赖

在本目录分别克隆以下仓库，并检出固定版本。版本记录同时保存在 `toolchain-lock.json`。

| 目录 | 仓库 | Commit |
| --- | --- | --- |
| CUE4Parse | https://github.com/FabianFG/CUE4Parse.git | `990d4d7d4e0340a75a14323436d55568f1415e00` |
| UEFormat | https://github.com/h4lfheart/UEFormat.git | `d858fe38b2b5b8c63ac4b7481b4386ebfabbf935` |
| io_scene_psk_psa | https://github.com/DarklightGames/io_scene_psk_psa.git | `3863e4edcce4748ecd776edf4abb22f1284e006b` |

例如，在克隆后执行 `git -C CUE4Parse checkout 990d4d7d4e0340a75a14323436d55568f1415e00`。按各仓库说明初始化需要的子模块。

两个 C# 工程使用 .NET 10，并通过相对路径引用 CUE4Parse。`build-native.cmd` 保留最初的本机 VS 路径；重新构建原生库前，应将其中 `VsDevCmd.bat` 路径改为本机安装位置。FBX 转换使用 Blender 后台模式，具体流程见 [工具链记录](../../Docs/SirisYouyouAnimation/03-export-toolchain.md)。

`candidate-keys.json` 仅为本地输入，已忽略，不随仓库分发。原始客户端包也不在仓库中。已提取的角色动画来源记录与导出文件保存在 `SourceArt/Characters/Siris_Youyou/ExtractedAnimations`。
