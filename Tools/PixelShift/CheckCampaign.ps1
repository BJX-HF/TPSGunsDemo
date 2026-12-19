[CmdletBinding()]
param(
    [string]$WindowsRoot,
    [ValidateRange(1,9999)][int]$Set=930,
    [ValidateRange(1,999999)][int]$Seed=740711,
    [ValidateRange(720,2160)][int]$Height=900,
    [ValidateSet(8,9,10)][int]$Weapon=8,
    [ValidateRange(0,50)][int]$Endless=3,
    [ValidateSet(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,21,22,23,24,25,26)][int]$Opening,
    [ValidateRange(30,120)][int]$Fps=60,
    [switch]$NoPhotos,
    [switch]$Film,
    [switch]$Explore
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Out=Join-Path $Root 'Saved\PixelShift'
[IO.Directory]::CreateDirectory($Out) | Out-Null
if (-not $WindowsRoot) {
    $WindowsRoot=if (Test-Path -LiteralPath (Join-Path $Root 'LyraGame.exe')) { $Root } else { Join-Path $Out 'Development\Windows' }
}
$Win=(Resolve-Path -LiteralPath $WindowsRoot).Path
$Width=[int][Math]::Round(16*$Height/9)
$Folder=Join-Path $Win ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Set)
$Log=Join-Path $Out "Campaign$Set.log"
if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Set" }
$Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic',"-fps=$Fps",
    '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Set",'-PixelPilot',
    '-PixelPass=Perk',"-PixelTool=$($Weapon-8)","-PixelEndless=$Endless","-abslog=""$Log""")
if ($PSBoundParameters.ContainsKey("Opening")) { $Options+="-PixelOpening=$Opening" }
if ($NoPhotos) { $Options+='-NoPhotos' }
if ($Film) { $Options+='-PixelFilm' }
$Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Win -ArgumentList $Options -Wait
$Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
Select-String -LiteralPath $Log -Pattern 'PixelShift (END |PERF|ENDLESS|CAMPAIGN|FILM|DIRECT)' | ForEach-Object { $_.Line }
if ($Proc.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or
    $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1') { throw "Bad exit or assist in $Log" }
$Id=$Weapon-8
if ($Text -notmatch "PixelShift BEGIN seed=$Seed tool=$Id" -or
    $Text -match "PixelShift (?:CHECK|STATE|ENTER).*? tool=(?!$Id\b)\d") { throw "Changed weapon in $Log" }
if ($Explore -and $Text -match 'PixelShift END LOST ') { Write-Output 'Defeat recorded.'; return }
$Rooms=15+$Endless
$Checks=[regex]::Matches($Text,'PixelShift CHECK zone=(\d+) tool=(\d+) endless=(\d+) mobs=(\d+) health=(\S+) attack=(\S+)')
if ($Checks.Count -ne $Rooms) { throw "Expected $Rooms combat starts in $Log" }
for ($I=0; $I -lt $Rooms; $I++) {
    $Values=$Checks[$I].Groups
    if ([int]$Values[1].Value -ne $I+1 -or [int]$Values[3].Value -ne [math]::Max(0,$I-14)) { throw "Wrong room $I" }
    if ($I -ge 16) {
        $Prev=$Checks[$I-1].Groups
        if ([int]$Values[4].Value -lt [int]$Prev[4].Value -or [int]$Values[4].Value -gt 16 -or
            [double]$Values[5].Value -le [double]$Prev[5].Value -or [double]$Values[6].Value -le [double]$Prev[6].Value) {
            throw "Incorrect endless scaling in $Log"
        }
    }
}
if ($Text -notmatch "PixelShift STATE=6 seed=$Seed zone=15 .*assist=0 tool=$Id bosses=3 endless=0" -or
    $Text -notmatch "PixelShift BUILD perk=(?:10|19|20) tool=$Id " -or
    $Text -notmatch "PixelShift OPENING perk=\d+ tool=$Id ") { throw "Missing victory or opening drafts in $Log" }
if ($PSBoundParameters.ContainsKey("Opening") -and $Text -notmatch "PixelShift OPENING perk=$Opening tool=$Id ") {
    throw "The seed did not offer the requested opening. Inspect OPENING_SLOT in $Log"
}
$BossPicks=[regex]::Matches($Text,'PixelShift BOSS_PICK zone=(\d+) pick=(\d+) perk=(\d+) state=(\d+)')
$Order=@($BossPicks | ForEach-Object { $_.Groups[1].Value+'/'+$_.Groups[2].Value })
if (($Order -join ',') -ne '5/1,5/2,10/1,10/2,15/1,15/2' -or
    $BossPicks[5].Groups[4].Value -ne '6' -or $Text.IndexOf('PixelShift STATE=6 ') -lt $BossPicks[5].Index) {
    throw "Expected both rewards before each boss exit and before victory in $Log."
}
$Required=@('30_opening','30_build','85_late_pause','90_victory')
if ($Endless) {
    if ($Text -notmatch "PixelShift ENDLESS wave=1 seed=$Seed " -or $Text -notmatch "ENDLESS_EXIT wave=$Endless .*boss=3" -or
        $Text -notmatch 'PixelShift END ENDLESS ') { throw "Missing continue or return to lobby in $Log" }
    $Required+=@('93_endless','95_endless_pause')
    if ($Endless -ge 2) { $Required+='94_endless_draft' }
} elseif ($Text -notmatch 'PixelShift END WON ') { throw "Missing result in $Log" }
if (-not $Film -and -not $NoPhotos) {
    foreach ($Frame in $Required) {
        if (-not (Test-Path -LiteralPath (Join-Path $Folder "$Frame.png"))) { throw "Missing $Frame in $Folder" }
    }
}
Write-Output "Verified $Rooms rooms for seed $Seed and weapon $Id."
