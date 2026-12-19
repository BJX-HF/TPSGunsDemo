[CmdletBinding()]
param(
    [string]$WindowsRoot,
    [ValidateRange(1,9990)][int]$Start=750,
    [ValidateRange(1,999999)][int]$Seed=740711,
    [ValidateRange(720,2160)][int]$Height=720,
    [ValidateSet(8,9,10)][int[]]$Weapons=@(8,9,10),
    [ValidateSet(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,21,22,23,24,25,26)][int[]]$Opening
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
$Index=$Start
$Issues=@()
# By default play all three real positions for this seed. A requested
# card is checked against the logged deal, never injected by the pilot.
$BySlot=!$PSBoundParameters.ContainsKey('Opening')
$Requests=if ($BySlot) {0,1,2} else {$Opening}
$Deal=$null
foreach ($Weapon in $Weapons) {
    foreach ($Requested in $Requests) {
        $Selector=if ($BySlot) {"-PixelOpeningSlot=$Requested"} else {"-PixelOpening=$Requested"}
        $Id=$Index++
        $Folder=Join-Path $Win ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
        $Log=Join-Path $Out "Direct$Id.log"
        if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Id" }
        $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
            '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
            '-PixelPass=Direct',$Selector,"-PixelTool=$($Weapon-8)","-abslog=""$Log""")
        $Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Win -ArgumentList $Options -Wait
        $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
        $Pick=[regex]::Match($Text,"PixelShift OPENING_SLOT requested=\d+ actual=(\d+) seed=$Seed slot=(\d+) available=(\d+/\d+/\d+)")
        if (!$Pick.Success) {throw "No verified first offer in $Log"}
        $Card=[int]$Pick.Groups[1].Value
        $Position=[int]$Pick.Groups[2].Value
        $Page=$Pick.Groups[3].Value
        if (!$Deal) {$Deal=$Page}
        if ($Page -ne $Deal -or $Position -notin 0,1,2 -or $Card -ne [int]($Page -split '/')[$Position] -or
            ($BySlot -and $Position -ne $Requested) -or (!$BySlot -and $Card -ne $Requested)) {
            throw "Unexpected selection for seed $Seed in $Log. Offered $Page, selected $Card."
        }
        $Stats=[regex]::Match($Text,'PixelShift DIRECT split=(\d+) heavy=(\d+) turns=(\d+) guided=(\d+) pierce=(\d+) bounce=(\d+)')
        Write-Output "$Id $Weapon $Card $($Stats.Value)"
        $Passed=$Stats.Success -and $Proc.ExitCode -eq 0 -and $Text -match 'Log file closed' -and
            $Text -notmatch 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1|PixelShift ENTER zone=' -and
            $Text -match 'PixelShift END DIRECT zone=1' -and $Text -match "PixelShift OPENING perk=$Card tool=$($Weapon-8) "
        if (-not $Passed) { $Issues+="Issue $Id, inspect $Log"; continue }
        foreach ($Slot in 1,2,3) {
            $Count=[int]$Stats.Groups[$Slot].Value
            if ($Slot -ne $Card-4 -and $Count -ne 0) { $Issues+="Unexpected effect $Slot in $Id" }
            if ($Slot -eq $Card-4 -and $Count -eq 0) { $Issues+="No observed effect $Slot in $Id" }
        }
        if ($Card -in 8,9) {
            $HitGroup=$Card-3
            if ($Text -notmatch "PixelShift CHAINS pierce=$([int]($Card -eq 8)) bounce=$([int]($Card -eq 9)) ") {
                $Issues+="Unexpected chain ranks in $Id"
            }
            if ([int]$Stats.Groups[$HitGroup].Value -eq 0) {
                Write-Warning "Opening $Card selected, no second target hit in the short capture $Id."
            }
        }
        foreach ($Frame in '20_wave','30_opening','38_applied','39_launch','40_shot','41_arc','46_land','47_burst','48_sustain') {
            if (-not (Test-Path -LiteralPath (Join-Path $Folder "$Frame.png"))) { $Issues+="$Id missing $Frame" }
        }
    }
}
if ($Issues.Count) { throw ($Issues -join [Environment]::NewLine) }
Write-Output "Verified $($Index-$Start) opening paths."
