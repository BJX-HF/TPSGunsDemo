# Generates the recoil profile data assets (P1 deliverables).
#
# Creates /Game/Weapons/Recoil/DA_Recoil_Rifle, _Pistol, _Shotgun.
# Idempotent: existing assets are SKIPPED unless -Force is passed.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\gen-recoil-assets.ps1
#   powershell -ExecutionPolicy Bypass -File .\gen-recoil-assets.ps1 -Force

param(
    [string]$EngineRoot = "E:\UE_5.9",
    [string]$Project    = ([System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\..\..\TPSGunsDemo.uproject"))),
    [switch]$Force
)

$editorCmd = Join-Path $EngineRoot "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

if (-not (Test-Path -LiteralPath $editorCmd) -or -not (Test-Path -LiteralPath $Project)) {
    Write-Error "Unreal editor or project not found: $editorCmd / $Project"
    exit 1
}

$extraArgs = @()
if ($Force.IsPresent) {
    $extraArgs += "-force"
    Write-Host "Force mode: existing assets will be overwritten."
}

& $editorCmd $Project -run=LyraRecoilAssetGen -unattended -nopause -nullrhi -nosplash -log @extraArgs

$exitCode = $LASTEXITCODE
Write-Host ""
Write-Host "UnrealEditor-Cmd exit code: $exitCode"
exit $exitCode
