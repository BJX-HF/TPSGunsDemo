# Input-only playthroughs. All controls come from the game's own development-only pilot.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^Direct[A-Z][a-zA-Z0-9]*$')][string]$Round,
    [Parameter(Mandatory)][ValidateRange(1,9999)][int]$Number,
    [ValidateRange(1,999999)][int]$Seed=710001,
    [ValidateRange(0,2)][int]$Tool=0,
    [ValidateSet(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,21,22,23,24,25,26)][int]$Opening=6,
    [ValidateSet(-1,10,16,17,18,19,20,27,28,29,30)][int]$Route=-1,
    [ValidateRange(0,50)][int]$Endless=0,
    [ValidateRange(720,2160)][int]$Height=900,
    [ValidateRange(24,120)][int]$Rate=60,
    [ValidateSet('Perk','Direct','Still','Look','Supply','DispatchPlain','DispatchRed','Fail','ArtBox')][string]$Mode='Perk',
    [switch]$Common,
    [switch]$NoPhotos,
    [switch]$Silent,
    [switch]$Dodge,
    [switch]$Film
)
$ErrorActionPreference='Stop'
$OutputRoot=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..\Saved\PixelShift").Path
$Archive=Join-Path $OutputRoot $Round
$Stage=(Resolve-Path -LiteralPath "$Archive\Staged\Windows").Path
$Folder=Join-Path $Stage ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Number)
$Log=Join-Path $Archive "Field$Number.log"
$Exe='TPSGunsDemo\Binaries\Win64\LyraGame.exe'
$Line=(Get-Content -LiteralPath "$Archive\Staged.sha256" | Where-Object { $_.EndsWith("  $Exe") })
if (!$Line -or (Get-FileHash -LiteralPath "$Stage\$Exe").Hash -ne $Line.Substring(0,64)) {throw 'Not the recorded Development binary.'}
if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) {throw "Select another run id. $Number exists."}
$Width=[int][Math]::Round($Height*16/9)
$Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic',"-fps=$Rate",
   '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Number",'-PixelPilot',
   "-PixelPass=$Mode","-PixelTool=$Tool","-PixelOpening=$Opening","-PixelEndless=$Endless","-abslog=""$Log""")
if ($Route -ge 0) {$Options+=@("-PixelRoute=$Route",'-PixelGrowth')}
if ($NoPhotos) {$Options+='-NoPhotos'}
if ($Silent) {$Options+='-nosound'}
# -Common remains accepted for existing callers. All cards are shared.
if ($Dodge) {$Options+='-PixelDodge'}
if ($Film) {$Options+='-PixelFilm'}
Write-Output "$(Get-Date -Format HH:mm:ss) $Round $Number seed=$Seed tool=$Tool opening=$Opening route=$Route"
$Game=& "$PSScriptRoot\Start-ValidationGame.ps1" -WindowsRoot $Stage -ArgumentList $Options -Wait
$Text=Get-Content -Raw -Encoding utf8 -LiteralPath $Log
$Match=[regex]::Match($Text,'PixelShift END (\S+) zone=(\d+) play=(\S+) hp=(\S+) score=(\d+)')
if (!$Match.Success -or $Game.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or
    $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift RESUME [^\n]+ok=0|PixelShift STATE=[^\n]+assist=1' -or
    $Text -notmatch "PixelShift BEGIN seed=$Seed tool=$Tool" -or $Match.Groups[1].Value -match 'FAIL|MISSED|STALLED|TIMEOUT') {
    throw "Input validation failed. Inspect $Log"
}
if ($PSBoundParameters.ContainsKey('Opening') -and $Text -match 'PixelShift OPENING_SLOT ' -and
    $Text -notmatch "PixelShift OPENING_SLOT requested=$Opening actual=$Opening seed=$Seed\b") {
    throw "Requested opening $Opening was not available for seed $Seed. Inspect $Log."
}
Select-String -LiteralPath $Log -Pattern 'PixelShift (END |OPENING_SLOT |BOSS_PICK |DEPLOY |CROWD |CREW |CAMPAIGN |PRESSURE |PERF |STEPS )' | ForEach-Object { $_.Line.Split('PixelShift ')[-1] }
