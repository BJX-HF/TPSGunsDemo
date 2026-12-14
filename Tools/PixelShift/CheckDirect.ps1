[CmdletBinding()]
param(
    [string]$WindowsRoot,
    [ValidateRange(1,9990)][int]$Start=750,
    [ValidateRange(1,999999)][int]$Seed=740711,
    [ValidateRange(720,2160)][int]$Height=720,
    [ValidateSet(18,19,20)][int[]]$Weapons=@(18,19,20),
    [ValidateSet(15,16,17)][int[]]$Opening=@(15,16,17)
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
foreach ($Weapon in $Weapons) {
    foreach ($Card in $Opening) {
        $Id=$Index++
        $Folder=Join-Path $Win ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
        $Log=Join-Path $Out "Direct$Id.log"
        if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Id" }
        $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
            '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
            '-PixelPass=Direct',"-PixelOpening=$Card","-PixelPerk=$Weapon","-abslog=""$Log""")
        $Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Win -ArgumentList $Options -Wait
        $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
        $Stats=[regex]::Match($Text,'PixelShift DIRECT split=(\d+) heavy=(\d+) turns=(\d+) guided=(\d+)')
        Write-Output "$Id $Weapon $Card $($Stats.Value)"
        $Passed=$Stats.Success -and $Proc.ExitCode -eq 0 -and $Text -match 'Log file closed' -and
            $Text -notmatch 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1|PixelShift ENTER zone=' -and
            $Text -match 'PixelShift END DIRECT zone=1' -and $Text -match "PixelShift OPENING perk=$Card tool=$($Weapon-18) "
        if (-not $Passed) { $Issues+="Issue $Id, inspect $Log"; continue }
        foreach ($Slot in 1,2,3) {
            $Count=[int]$Stats.Groups[$Slot].Value
            if ($Slot -ne $Card-14 -and $Count -ne 0) { $Issues+="Unexpected effect $Slot in $Id" }
            if ($Slot -eq $Card-14 -and $Count -eq 0) { $Issues+="No observed effect $Slot in $Id" }
        }
        foreach ($Frame in '20_wave','30_opening','38_applied','39_launch','40_shot','41_arc','46_land','47_burst','48_sustain') {
            if (-not (Test-Path -LiteralPath (Join-Path $Folder "$Frame.png"))) { $Issues+="$Id missing $Frame" }
        }
    }
}
if ($Issues.Count) { throw ($Issues -join [Environment]::NewLine) }
Write-Output "Verified $($Index-$Start) opening paths."
