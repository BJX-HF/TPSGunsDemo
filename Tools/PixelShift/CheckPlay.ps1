[CmdletBinding()]
param(
    [ValidateSet('Look','Reload','Fail','Shelf','Run','Perf','Contact','Coin','Vortex','All')][string] $Step='All',
    [int] $Start=30,
    [int] $Seed=740711,
    [string] $WindowsRoot
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Out=Join-Path $Root 'Saved\PixelShift'
if (-not $WindowsRoot) {
    $WindowsRoot=if (Test-Path -LiteralPath (Join-Path $Root 'LyraGame.exe')) { $Root } else { Join-Path $Out 'Development\Windows' }
}
$Directory=(Resolve-Path -LiteralPath $WindowsRoot).Path
[IO.Directory]::CreateDirectory($Out) | Out-Null
$Cases=@(
    @{ Name='Look'; Width=2560; Height=1080; End='LOOK' },
    @{ Name='Reload'; Width=1280; Height=720; End='RELOAD' },
    @{ Name='Fail'; Width=1600; Height=900; End='RETRY' },
    @{ Name='Shelf'; Width=1600; Height=900; End='SHELF' },
    @{ Name='Run'; Width=1600; Height=900; End='WON' },
    @{ Name='Perf'; Width=1920; Height=1080; End='WON' },
    @{ Name='Contact'; Width=1600; Height=900; End='CONTACT' },
    @{ Name='Coin'; Width=1600; Height=900; End='COIN' },
    @{ Name='Vortex'; Width=1600; Height=900; End='VORTEX' }
)
foreach ($Task in $Cases) {
    $Id=$Start++
    if ($Step -ne 'All' -and $Task.Name -ne $Step) { continue }
    $Log=Join-Path $Out "PackPlay$Id.log"
    $Mode=$Task.Name
    $Switches=@('-RenderOffscreen','-windowed',"-ResX=$($Task.Width)","-ResY=$($Task.Height)",'-ForceRes','-NoVSync',
        '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',"-abslog=""$Log""")
    if ($Mode -eq 'Perf') { $Switches+='-NoPhotos'; $Mode='Run' }
    else { $Switches+=@('-deterministic','-fps=60') }
    $Switches+="-PixelPass=$Mode"
    Write-Output "Starting $Id $($Task.Name)"
    $Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Directory -ArgumentList $Switches -Wait
    $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
    if ($Proc.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or $Text -match 'Fatal error:|: Error:|Ensure condition failed:') {
        throw "Unexpected error in $Log"
    }
    if ($Text -notmatch "PixelShift END $($Task.End) ") { throw "Expected $($Task.End) in $Log" }
    if ($Mode -eq 'Run' -and ($Text -notmatch 'PixelShift STATE=6 .*zone=15 .*assist=0 tool=0 bosses=3' -or
        $Text -notmatch 'PixelShift END WON .*F=[1-9]\d*/0/0 ')) {
        throw "Check 15 rooms, three bosses, weapon lock and assist in $Log"
    }
    if ($Mode -eq 'Fail' -and ([regex]::Matches($Text,"PixelShift BEGIN seed=$Seed ")).Count -lt 2) {
        throw "Missing same-order retry in $Log"
    }
    if ($Mode -eq 'Reload') {
        $Air=[regex]::Matches($Text,'ACTION (?:14_air_fill|15_pause) .*?pct=(\S+).*?hero=(.*?) cam=.*?paused=1')
        if ($Air.Count -ne 2 -or $Air[0].Groups[1].Value -ne $Air[1].Groups[1].Value -or
            $Air[0].Groups[2].Value -ne $Air[1].Groups[2].Value -or
            $Text -notmatch 'ACTION 11_refill .*?remain=1 .*?span=1\.080' -or
            $Text -notmatch 'ACTION 18_empty .*?remain=0 .*?span=(?:0\.000|1\.080)' -or
            $Text -notmatch 'ACTION 19_auto .*?remain=0 .*?span=1\.080' -or
            $Text -notmatch 'ACTION 12_locked tool=1 remain=1 ' -or $Text -notmatch 'PixelShift HIP base=' -or
            $Text -notmatch 'ACTION 20_ready .*?remain=2 .*?filled=2 cancel=0') {
            throw "Verify hip fire, pause and locked manual/automatic reload in $Log"
        }
    }
    if ($Mode -eq 'Vortex') {
        $Jet=[regex]::Match($Text,'VORTEX id=(\d+) center=(.*?) radius=(\S+) travel=(\S+)')
        $Held=[regex]::Match($Text,'VORTEX_HOLD id=(\d+) center=(.*?) age=(\S+) refill=(\S+)')
        if (-not $Jet.Success -or -not $Held.Success -or $Jet.Groups[1].Value -ne $Held.Groups[1].Value -or
            $Jet.Groups[2].Value -ne $Held.Groups[2].Value -or [double]$Jet.Groups[4].Value -gt 1100.1 -or
            [double]$Held.Groups[4].Value -le 0 -or $Text -notmatch 'filled=1 cancelled=0') {
            throw "Verify stationary water, flight identity and R reload in $Log"
        }
    }
    if ($Mode -eq 'Shelf' -and ($Text -notmatch 'SHELF 16_restore tool=1 remain=1 ' -or
        $Text -notmatch 'SHELF 32_tide_used tool=2 remain=3 ' -or $Text -notmatch 'SHELF 34_tide_confirm tool=2 remain=6 ' -or
        $Text -notmatch 'SHELF 46_play tool=1 remain=2 reload=0')) {
        throw "Verify reservation and lobby reset in $Log"
    }
    if ($Mode -eq 'Coin') {
        # ShiftPilot logs the base CoinMotion scale before card multipliers.
        $CoinLaunchScale=4.0
        $CoinFullScale=4.0*$CoinLaunchScale
        $Flight=[regex]::Matches($Text,'COIN 6[1-4]_\w+ travel=([\d.]+) size=([\d.]+) pose=.*? R=(-?[\d.]+)')
        $Push=[regex]::Match($Text,'COIN settle slide=([\d.]+)')
        $Defeated=$Text -match 'COIN defeated id=\d+ damage=[1-9][\d.]*' -and $Text -match 'END COIN .*?score=[1-9]\d+ .*? H=0/1/0'
        $Shoved=$Text -match 'COIN contact hp=[\d.]+ start=' -and $Push.Success -and
            [double]$Push.Groups[1].Value -ge 95 -and [double]$Push.Groups[1].Value -le 115
        if ($Flight.Count -ne 4 -or [double]$Flight[0].Groups[2].Value -le $CoinLaunchScale -or
            [double]$Flight[0].Groups[2].Value -ge $CoinFullScale -or [double]$Flight[1].Groups[2].Value -ne $CoinFullScale -or
            [math]::Abs([double]$Flight[2].Groups[3].Value - [double]$Flight[1].Groups[3].Value) -lt 45 -or
            -not ($Defeated -or $Shoved) -or
            $Text -notmatch 'COIN reload remain=1 span=1\.080' -or $Text -notmatch 'RELOADS filled=1 cancelled=0') {
            throw "Verify coin growth, spin, direct impact and reload in $Log"
        }
    }
    Select-String -LiteralPath $Log -Pattern 'PixelShift (END|PERF|RELOADS|COIN)' | ForEach-Object { $_.Line }
}
