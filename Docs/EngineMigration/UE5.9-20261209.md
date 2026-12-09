# UE 5.9 migration — 2026-12-09

## Engine and rollback

- Engine: `E:\UE_5.9`, **5.9.0 Preview 2**, build `60738873`.
- Project association uses `E:/UE_5.9`; moving the engine requires updating the association.
- Epic installation stopped after an E: USB device I/O interruption. The complete selected engine manifest was independently checked: **279,451 files / 38,133,764,721 bytes, all SHA-1 matched**, no read failures. Epic's installation registration still reports incomplete; no launcher records were fabricated.
- Fresh pre-migration backup: `D:\TPSGunsDemo\MigrationBackups\Before-UE59-20261209-2210` (17,653 files, 3.882 GiB, no copy failures). It contains current source/content including uncommitted changes, excluding rebuildable Binaries/Intermediate/DerivedDataCache/Saved/.vs and .git. Separate staged and unstaged binary patches and status are next to the backup.

## Changes

- Updated the project engine association, current version documentation and active build/asset tool paths and version gates. Historical validation reports retain their original versions.
- Switched Lyra target defaults to `BuildSettingsVersion.V8` for UE 5.9's shared installed-engine build settings.
- Kept `LyraGame`'s `Tests` sources enabled at module scope: runtime PlayerController includes the RPC registration class in that folder. Editor tests remain enabled by the engine's editor target rule.
- Updated the MCP settings section to `/Script/ModelContextProtocol.ModelContextProtocolSettings`.
- Original content and plugin files matched the fresh backup during independent review. No asset conversion/resave was performed.

## Verified results

- Project generation: succeeded with UE 5.9 UBT.
- `LyraEditor Win64 Development`: succeeded after final changes.
- `LyraGame Win64 Development`: succeeded.
- MSVC: 14.44.35230; Windows SDK: 10.0.26100.0.
- Final automation: **92 succeeded, 0 failed, 0 not run**, exit 0, queue empty. Two tests that open asset editors were excluded explicitly; all 92 exact names are in `Saved/UE59Migration/automation-allowlist.json`.
- Siris runtime validation: exit 0, 35 assertions passed, `Failures=0`.
- Siris transition validation: exit 0, JSON `success=true`, no errors; rifle and unarmed transitions were exercised without rendering.
- Content validation: 4,180 primary assets / 4,809 associated objects; 4,082 valid, 1 valid with warnings, 97 invalid. Blueprint validator covered 522 assets with no blueprint compiler errors. The content check **did not pass**.
- No visual review, interactive playthrough, GPU rendering or packaged-game launch was performed.

## Content validation investigation

The initial UE 5.9 run reported 100 errors: 96 old package-trailer failures, 2 reference-rule failures on `BP_Siris_Youyou`, and 2 unsupported DualShock audio endpoint warnings promoted to errors. Each affected asset matched the pre-migration backup. An isolated copy of the fresh pre-migration backup was compiled and validated with UE 5.8.2. Both engines validated the **same set of 4,180 asset paths** and returned the **same 97 invalid assets and all 100 normalized error messages**. UE 5.9 introduced **zero additional validation errors** in this scope. The full content check remains failed due to these pre-existing issues; it is not represented as a clean pass.

The initial MCP section deprecation warning was fixed and its new module/class/config identity was checked against UE 5.9 source. `GA_Grenade` also reports a deprecated replicated Gameplay Ability property; it was not changed as part of the engine migration.

## Evidence

Full logs, exact arguments, JSON reports, original manifest integrity results and migration delta are under `Saved/UE59Migration/`. `migration-summary.json` records the final verification status. `baseline-vs-ue59-validation.json` and `baseline-vs-ue59-coverage.json` record the exact comparison. The independent 5.8 baseline lives outside this project in `D:\TPSGunsDemo\UE58-Validation-Baseline`.

The stock UE 5.9 UBT `-Help` path showed a TimeSpan formatting exception. Actual project generation and both builds succeeded with the stock tool; no modified UBT was installed.
