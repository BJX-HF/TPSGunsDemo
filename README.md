Lyra Sample Game
===

项目须知
----
本项目当前使用 **Unreal Engine 5.9.0 Preview 2**（Build `5.9.0-60738873`）。运行编辑器命令行、资产导入脚本和验证命令时，请使用 UE 5.9，不要混用其他引擎版本。引擎位于 `E:\UE_5.9`，项目使用绝对路径关联；引擎移动后需更新 `.uproject`。

迁移检查和回退信息见 [UE 5.9 迁移记录](Docs/EngineMigration/UE5.9-20261209.md)。

视觉检查约定
----
Codex 可以执行本项目的实际视觉检查。只有当用户明确提出需要视觉检查时，完成修改和必要的编译/测试后，才启动 **Unreal Engine 5.9.0 Preview 2** 编辑器并进入项目进行画面验证。视觉结果由 Codex 自行检查；如果发现画面、布局、动画、材质或交互表现存在问题，应直接开始修复，并重新编译、启动和检查，直到问题解决或明确记录阻塞原因。交付时将视觉检查结果与源码、编译和自动化测试结果分开说明。

并行协作约定
----
接到任务后，Codex 先评估是否可以拆分为相互独立的工作。适合并行时，应考虑派出多个子 agent 同时处理，以提高效率；所有子 agent 的结果由主 agent 汇总、整合并完成最终源码、编译、测试和视觉检查验收。

Content Information
----
When downloading Lyra Source code from git, the content folders are not included.

To make use of the Lyra source code, you will need to download the content from the Unreal Marketplace through the Epic Games Launcher.

For more information please visit the [Unreal Engine Lyra documentation](https://docs.unrealengine.com/5.0/en-US/lyra-sample-game-in-unreal-engine/)

Once installed, copy the "Content" folder and any other folders named "Content" from the Marketplace project you downloaded to the project in your solution, and you should be good to go.


Additional Information
----
See the [Unreal Engine README](../../../README.md) at the root of the repository for [Licensing](../../../README.md#licensing) and [Contributing](../../../README.md#contributions) information.
