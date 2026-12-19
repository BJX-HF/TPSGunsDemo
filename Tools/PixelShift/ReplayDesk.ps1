[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$BuildName,
    [Parameter(Mandatory)][ValidateRange(1,9999)][int]$Number,
    [string]$Path=(Join-Path $PSScriptRoot 'desk967.moves'),
    [ValidateRange(1,999999)][int]$Seed=710371,
    [ValidateRange(1,9998)][int]$LastFrame=9998,
    [switch]$AudioTrace
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$Base=Join-Path $Root 'Saved\PixelShift'
$Win=(Resolve-Path -LiteralPath (Join-Path $Base "$BuildName\Staged\Windows")).Path
$Folder=Join-Path $Win "TPSGunsDemo\Saved\PixelShift\Desk_$Number"
$Log=Join-Path $Base "Desk$Number.log"
if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log) -or
    (Get-Process -Name LyraGame -ErrorAction SilentlyContinue)) {throw 'Game is busy or the test ID is already in use'}
$Lines=Get-Content -LiteralPath $Path -Encoding ascii
$Actions=@()
foreach ($Line in $Lines) {
    if ($Line -notmatch '^(\d+) [0-9.]+ -?[0-9.]+ -?[0-9.]+( [a-zA-Z0-9]+)*$' -or
        [int]$Matches[1] -ne ($Actions.Count+1)) {throw "Bad input $Line"}
    if ($Line.EndsWith(' stop') -or $Actions.Count -ge $LastFrame) {break}
    $Actions+=$Line
}
if ($Actions.Count -eq 0) {throw 'No input in recording'}
$Options=@('-RenderOffscreen','-windowed','-ResX=1280','-ResY=720','-ForceRes','-NoVSync','-unattended','-nosplash',
    '-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Number",'-PixelDesk',"-abslog=""$Log""",'-deterministic','-fps=120')
if ($AudioTrace) { $Options+='-PixelAudioTrace' }
$Process=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Win -ArgumentList $Options
$Next=Join-Path $Folder 'move.txt'
$Scratch=Join-Path $Folder 'move.tmp'
function Send-DeskAction([string]$Line) {
    [IO.File]::WriteAllText($Scratch,$Line,[Text.Encoding]::ASCII)
    $Limit=(Get-Date).AddSeconds(5)
    while ($true) {
        try {
            Move-Item -LiteralPath $Scratch -Destination $Next -Force -ErrorAction Stop
            return
        } catch {
            if ((Get-Date) -gt $Limit) {throw}
            Start-Sleep -Milliseconds 40
        }
    }
}
for ($I=0; $I -le $Actions.Count; $I++) {
    $Expected=Join-Path $Folder ('{0:D4}.png' -f $I)
    $Limit=(Get-Date).AddSeconds(110)
    while (-not (Test-Path -LiteralPath $Expected) -or (Get-Item -LiteralPath $Expected).Length -lt 3000) {
        if ($Process.HasExited -or (Get-Date) -gt $Limit) {throw "Frame $I unavailable"}
        Start-Sleep -Milliseconds 90
    }
    if ($I -eq $Actions.Count) { Send-DeskAction "$($I+1) 0.10 0 0 stop" }
    else { Send-DeskAction $Actions[$I] }
}
if (-not $Process.WaitForExit(45000) -or $Process.ExitCode -ne 0) {throw "Replay did not finish, check $Log"}
$Text=Get-Content -LiteralPath $Log -Encoding utf8 -Raw
if ($Text -notmatch 'PixelShift END desk ' -or $Text -notmatch 'Log file closed' -or
    $Text -match 'Fatal error:|: Error:|Ensure condition failed:') {throw "Review $Log"}
Select-String -LiteralPath $Log -Pattern 'PixelShift (STATE|END |CAMPAIGN)' | ForEach-Object {$_.Line}
