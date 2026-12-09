# 2026-12-09 编译环境恢复

## 初始发现

本轮动画验收的初始 `LyraEditor Win64 Development` 编译在工具链探测阶段失败，未进入项目源码编译：缺少有效 Visual C++ 工具链。

- `vswhere -all -products * -format json` 返回空数组。
- Windows SDK `10.0.22621.0` 和 `10.0.26100.0` 目录仍存在。
- UE `5.8.2-56702186` 的 `Engine/Config/Windows/Windows_SDK.json` 将 MSVC `14.50`、`14.44` 列为首选族，其中 `14.44.0–14.44.35210` 被禁用。选择官方 VS2022 17.14 当前发布的 Build Tools，不修改引擎版本限制。
- 安装前可用空间约 C: 37.6 GB、D: 282.4 GB；编译工具安装至 D:。

## 官方来源与后台执行

- 组件文档：<https://learn.microsoft.com/en-us/visualstudio/install/workload-component-id-vs-build-tools?view=vs-2022>
- 安装器：<https://aka.ms/vs/17/release/vs_BuildTools.exe>
- 文件：`D:/Tools/VisualStudioBuildTools/vs_BuildTools.exe`
- SHA256：`93BADD0A5CD03CF0CD91B881A9C2E1F7513B5E7A8A698A2468BC2FA8B3DE4F96`
- Authenticode：Valid，Microsoft Corporation。
- Bootstrapper 报告版本：`17.14.37930.15`。
- 网络搜索工具返回 503，改为直接读取 Microsoft Learn 官方网页，确认组件 ID 后从官方链接下载。

安装命令使用 `--quiet --wait --norestart --nocache`，通过隐藏窗口的 `Start-Process` 在后台执行。未使用 UI 自动化、截图或前台输入；遵循用户随后强调的“只在后台跑”。

```text
vs_BuildTools.exe --quiet --wait --norestart --nocache
  --installPath D:\VSBuildTools2022
  --add Microsoft.VisualStudio.Workload.VCTools
  --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64
  --add Microsoft.VisualStudio.Component.VC.ATL
  --add Microsoft.VisualStudio.Component.Windows11SDK.22621
```

## 当前结果

官方后台安装已完成，退出码 **0**；`vswhere` 返回完整可用实例，`isComplete=true`、`isLaunchable=true`、`isRebootRequired=false`。

- VS Build Tools：17.14.46（installationVersion `17.14.37930.15`）。
- 实例：`D:/VSBuildTools2022`。
- 工具链目录：`D:/VSBuildTools2022/VC/Tools/MSVC/14.44.35207`；目录是 family 号，实际 `cl.exe` 版本为 **19.44.35230.0**，`link.exe` 为 **14.44.35230.0**，高于 UE 禁用范围。
- SDK 资源编译器：`C:/Program Files (x86)/Windows Kits/10/bin/10.0.22621.0/x64/rc.exe`，版本 `10.0.22621.5040`。
- 安装状态：`D:/Tools/VisualStudioBuildTools/installed-instance.json`；退出码：同目录 `install-exit-code.txt`。
- 安装日志：`C:/Users/Administrator/AppData/Local/Temp/dd_setup_20261209105244.log`、`dd_bootstrapper_20261209104751.log`。

工具链子 agent 仅执行 `cl /Bv` 探测版本，该命令在打印版本后因没有源文件返回 D8003，属于版本探测而非编译测试。未启动 Unreal、未修改项目源码或引擎配置，避免和主集成流程同时编译。项目编译与动画验证由主 agent 在此环境上继续执行。
