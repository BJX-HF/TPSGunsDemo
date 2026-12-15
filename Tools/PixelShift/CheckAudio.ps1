[CmdletBinding()]
param([Parameter(Mandatory)][string]$WindowsRoot, [ValidateRange(1,9999)][int]$Number=975)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$Base=Join-Path $Root 'Saved\PixelShift'
$Log=Join-Path $Base "Audio$Number.log"
$Meter=Join-Path $Base "Audio$Number.csv"
if ((Test-Path -LiteralPath $Log) -or (Test-Path -LiteralPath $Meter) -or
    (Get-Process -Name LyraGame -ErrorAction SilentlyContinue)) {throw 'Game busy or existing test ID'}
$Options=@('-RenderOffscreen','-windowed','-ResX=1280','-ResY=720','-ForceRes','-NoVSync','-unattended','-nosplash',
    '-nopause','-NoCrashDialog','-NoPhotos','-PixelSeed=710371',"-PixelSet=$Number",'-PixelPilot','-PixelAudioTrace',
    '-PixelPass=Audio',"-abslog=""$Log""",'-ExecCmds="au.DisableAppVolume 1,t.MaxFPS 60"')
$Game=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $WindowsRoot -ArgumentList $Options
python -X utf8 -B (Join-Path $PSScriptRoot 'AudioMeter.py') $Game.Id $Number
$Result=$LASTEXITCODE
if (-not $Game.WaitForExit(90000) -or $Game.ExitCode -ne 0 -or $Result -ne 0 -or
    -not (Test-Path -LiteralPath $Meter -PathType Leaf)) {throw "Audio test failed, inspect $Log"}
$Data=Get-Content -LiteralPath $Log -Raw -Encoding utf8
if ($Data -notmatch 'PixelShift END AUDIO ' -or $Data -match 'PixelShift missing audio|Fatal error:|: Error:|Ensure condition failed:') {throw "Audio path incomplete, inspect $Log"}
Write-Output "Verified cue playback on the game's Windows session, see Audio$Number.csv"
