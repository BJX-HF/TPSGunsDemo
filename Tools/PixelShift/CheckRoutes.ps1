[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$WindowsRoot,
    [ValidateRange(1,9992)][int]$Start=1460,
    [ValidateRange(720,2160)][int]$Height=900,
    [ValidateSet(16,17,18,19,27,28,29,30)][int[]]$Cards=@(16,17,18,19,27,28,29,30),
    [ValidateSet(8,9,10)][int]$Weapon=8,
    [switch]$AuditOnly
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
$Dir=(Resolve-Path -LiteralPath $WindowsRoot).Path
$Logs=Join-Path $Root 'Saved\PixelShift'
$Width=[int][math]::Round(16*$Height/9)
$Names=@('orbit','trail','thunder','drone','frost','summonPower','summonHaste','summonBounce')
# PixelShift.Perks.NaturalOffers: Heavy Shot, Turret, Turret upgrade, target card.
$Seeds=@(710456,712251,712164,711093,710752,710205,710411,710214)
$Rows=@()
foreach ($Card in $Cards) {
    $Index=if ($Card -ge 27) {$Card-27+4} else {$Card-16}
    $Id=$Start+$Index
    $Name=$Names[$Index]
    $Seed=$Seeds[$Index]
    $File=Join-Path $Logs "Route$Id.log"
    $Folder=Join-Path $Dir ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
    if (!$AuditOnly) {
        if ((Test-Path -LiteralPath $File) -or (Test-Path -LiteralPath $Folder)) { throw "Run already exists $Id" }
        $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
            '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
            '-PixelPass=Perk',"-PixelTool=$($Weapon-8)",'-PixelOpening=6',"-PixelRoute=$Card","-abslog=""$File""")
        Write-Output "Running $Name ($Id) seed $Seed"
        $Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Dir -ArgumentList $Options -Wait
        if ($Proc.ExitCode -ne 0) {throw "Game failed to exit cleanly. Inspect $File"}
    }
    $Text=Get-Content -LiteralPath $File -Raw -Encoding UTF8
    if ($Text -notmatch 'Log file closed' -or $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1' -or
        $Text -notmatch "PixelShift BEGIN seed=$Seed tool=$($Weapon-8)" -or $Text -notmatch "PixelShift OPENING perk=6 tool=$($Weapon-8)" -or
        $Text -notmatch 'PixelShift END ROUTE zone=' -or $Text -notmatch "PixelShift BUILD perk=20 tool=$($Weapon-8) " -or
        $Text -notmatch "PixelShift ENTER zone=2 perk=20 rush=0 " -or
        $Text -notmatch "PixelShift ENTER zone=3 perk=$Card rush=0 ") {throw "Invalid route or exit $File"}
    $Draft=[regex]::Match($Text,"PixelShift DRAFT after=2 available=(\d+/\d+/\d+) selected=$Card preferred=$Card")
    if (!$Draft.Success -or "$Card" -notin ($Draft.Groups[1].Value -split '/')) {throw "Missing natural offer $File"}
    if ($Card -eq 27) {
        $Hit=[regex]::Match($Text,"PixelShift ROUTE_FREEZE card=27 room=(\d+) age=([\d.]+) who=(\d+) duration=([\d.]+) onscreen=1")
        $Summary=[regex]::Match($Text,'PixelShift ROUTES .*?\bfrost_procs=(\d+)')
        if (!$Hit.Success -or !$Summary.Success -or [int]$Summary.Groups[1].Value -le 0 -or [double]$Hit.Groups[4].Value -ne 1.2) {
            throw "No verified freeze $File"
        }
        $Who=$Hit.Groups[3].Value
        $Damage=0
        $Freeze=$Hit.Groups[4].Value
    } else {
        $Hit=[regex]::Match($Text,"PixelShift ROUTE_HIT card=$Card room=(\d+) age=([\d.]+) effect=(-?\d+) who=(\d+) amount=([\d.]+) onscreen=1")
        if ($Card -ge 28) {
            $Summary=[regex]::Match($Text,"PixelShift SUMMON route=$Card hits=(\d+) damage=([\d.]+)")
            $Proof=switch ($Card) {
                28 {'link=0 power=1\.25 speed=1\.00'}
                29 {'link=0 power=1\.00 speed=1\.20'}
                30 {'link=4 power=1\.00 speed=1\.00'}
            }
            if (!$Hit.Success -or $Text -notmatch ([regex]::Escape($Hit.Value)+' '+$Proof)) {throw "Invalid summon event $File"}
        } else {
            $Summary=[regex]::Match($Text,"PixelShift ROUTES .*?\b$($Name)_hits=(\d+) $($Name)_damage=([\d.]+)")
        }
        if (!$Hit.Success -or !$Summary.Success -or [int]$Summary.Groups[1].Value -le 0 -or [double]$Summary.Groups[2].Value -le 0) {
            throw "No verified damage $File"
        }
        $Who=$Hit.Groups[4].Value
        $Damage=$Summary.Groups[2].Value
        $Freeze=0
    }
    $Offer="offer_$Card"
    if (!(Test-Path -LiteralPath "$Folder\$Offer.png")) {throw "Missing offer image $Folder"}
    $Frames=@(Get-ChildItem -LiteralPath $Folder -Filter "fx_route$($Card)_*.png" -File)
    if ($Frames.Count -lt 3) {throw "Insufficient frames for $Card in $Folder"}
    $Rows+=[pscustomobject]@{run=$Id;card=$Card;seed=$Seed;weapon=$Weapon-8;offered=$Draft.Groups[1].Value;
        room=$Hit.Groups[1].Value;at=$Hit.Groups[2].Value;who=$Who;hits=$Summary.Groups[1].Value;
        damage=$Damage;freeze_seconds=$Freeze;frames=$Frames.Count;hash=(Get-FileHash -LiteralPath $File).Hash}
}
$Rows | Format-Table run,card,seed,weapon,offered,room,at,hits,damage,freeze_seconds,frames
if (!$AuditOnly) { $Rows | Export-Csv -NoTypeInformation -LiteralPath "$Logs\RouteResults$Start.csv" -Encoding UTF8 -NoClobber }
