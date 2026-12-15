[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$WindowsRoot,
    [ValidateRange(1,9995)][int]$Start=1460,
    [ValidateRange(720,2160)][int]$Height=900,
    [ValidateSet(17,18,19,20)][int[]]$Cards=@(17,18,19,20),
    [ValidateSet(8,9,10)][int]$Weapon=8,
    [switch]$AuditOnly
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
$Dir=(Resolve-Path -LiteralPath $WindowsRoot).Path
$Logs=Join-Path $Root 'Saved\PixelShift'
$Width=[int][math]::Round(16*$Height/9)
$Names=@('orbit','trail','thunder','drone')
$Seeds=@(710014,710018,710001,710005)
$Rows=@()
foreach ($Card in $Cards) {
    $Id=$Start+$Card-17
    $Name=$Names[$Card-17]
    $Seed=$Seeds[$Card-17]
    $File=Join-Path $Logs "Route$Id.log"
    $Folder=Join-Path $Dir ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
    if (!$AuditOnly) {
        if ((Test-Path -LiteralPath $File) -or (Test-Path -LiteralPath $Folder)) { throw "Run already exists $Id" }
        $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
            '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
            '-PixelPass=Perk',"-PixelPerk=$Weapon",'-PixelCommon','-PixelOpening=6',"-PixelRoute=$Card","-abslog=""$File""")
        Write-Output "Running $Name ($Id) seed $Seed"
        $Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Dir -ArgumentList $Options -Wait
        if ($Proc.ExitCode -ne 0) {throw "Game failed to exit cleanly. Inspect $File"}
    }
    $Text=Get-Content -LiteralPath $File -Raw -Encoding UTF8
    if ($Text -notmatch 'Log file closed' -or $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1' -or
        $Text -notmatch "PixelShift BEGIN seed=$Seed tool=$($Weapon-8)" -or $Text -notmatch "PixelShift OPENING perk=6 tool=$($Weapon-8)" -or
        $Text -notmatch 'PixelShift END ROUTE zone=' -or $Text -notmatch "PixelShift ENTER zone=3 perk=$Card rush=0 ") {throw "Invalid route or exit $File"}
    $Draft=[regex]::Match($Text,"PixelShift DRAFT after=2 available=(\d+/\d+/\d+) selected=$Card special=0 preferred=$Card")
    if (!$Draft.Success -or "$Card" -notin ($Draft.Groups[1].Value -split '/')) {throw "Missing natural offer $File"}
    $Hit=[regex]::Match($Text,"PixelShift ROUTE_HIT card=$Card room=(\d+) age=([\d.]+) effect=(-?\d+) who=(\d+) amount=([\d.]+) onscreen=1")
    $Summary=[regex]::Match($Text,"PixelShift ROUTES .*?\b$($Name)_hits=(\d+) $($Name)_damage=([\d.]+)")
    if (!$Hit.Success -or !$Summary.Success -or [int]$Summary.Groups[1].Value -le 0 -or [double]$Summary.Groups[2].Value -le 0) {
        throw "No verified damage $File"
    }
    if (!(Test-Path -LiteralPath "$Folder\offer_$Card.png")) {throw "Missing offer image $Folder"}
    $Frames=@(Get-ChildItem -LiteralPath $Folder -Filter "fx_route$($Card)_*.png" -File)
    if ($Frames.Count -lt 3) {throw "Insufficient frames for $Card in $Folder"}
    $Rows+=[pscustomobject]@{run=$Id;card=$Card;seed=$Seed;weapon=$Weapon-8;offered=$Draft.Groups[1].Value;
        room=$Hit.Groups[1].Value;at=$Hit.Groups[2].Value;who=$Hit.Groups[4].Value;hits=$Summary.Groups[1].Value;
        damage=$Summary.Groups[2].Value;frames=$Frames.Count;hash=(Get-FileHash -LiteralPath $File).Hash}
}
$Rows | Format-Table run,card,seed,weapon,offered,room,at,hits,damage,frames
if (!$AuditOnly) { $Rows | Export-Csv -NoTypeInformation -LiteralPath "$Logs\RouteResults$Start.csv" -Encoding UTF8 -NoClobber }
