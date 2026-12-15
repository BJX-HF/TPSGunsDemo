[CmdletBinding()]
param(
    [string] $WindowsRoot,
    [ValidateRange(1,9997)][int] $Start=235,
    [ValidateRange(1,999999)][int] $Seed=740711,
    [ValidateRange(720,2160)][int] $Height=900
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Out=Join-Path $Root 'Saved\PixelShift'
[IO.Directory]::CreateDirectory($Out) | Out-Null
if (-not $WindowsRoot) {
    $WindowsRoot=if (Test-Path -LiteralPath (Join-Path $Root 'LyraGame.exe')) { $Root } else { Join-Path $Out 'Development\Windows' }
}
$Directory=(Resolve-Path -LiteralPath $WindowsRoot).Path
$Width=[int][Math]::Round(16*$Height/9)
$Id=$Start
$Summary=@()
foreach ($Mode in 'DispatchPlain','DispatchRed') {
    $Folder=Join-Path $Directory ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
    $Log=Join-Path $Out "Dispatch$Id.log"
    if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Id" }
    $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
        '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
        "-PixelPass=$Mode","-abslog=""$Log""")
    Write-Output "Starting $Id $Mode"
    $Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Directory -ArgumentList $Options -Wait
    $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
    $End=[regex]::Match($Text,'PixelShift END (WON|LOST) zone=(\d+) play=([\d.]+) hp=([\d.]+) score=(\d+)')
    $Fee=[regex]::Match($Text,'PixelShift DISPATCH redFirst=(\d+) cleared=(\d+) paid=(\d+)')
    $Stops=[regex]::Matches($Text,'PixelShift ENTER zone=(\d+) perk=(\d+) rush=(\d+)')
    if ($Proc.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or
        $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1' -or
        -not ($End.Success -and $Fee.Success) -or $Stops.Count -lt 2 -or
        $Stops[0].Groups[3].Value -ne '1' -or $Stops[1].Groups[3].Value -ne '1' -or
        ($Stops.Count -gt 2 -and $Stops[2].Groups[3].Value -ne '0')) {
        throw "Missing express inputs, result or game exit in $Log"
    }
    $RedFirst=[int]$Fee.Groups[1].Value
    $Clears=[int]$Fee.Groups[2].Value
    $Total=[int]$Fee.Groups[3].Value
    $Won=$End.Groups[1].Value -eq 'WON'
    $FinalZone=[int]$End.Groups[2].Value
    $ExpectedClears=0
    $ExpectedPoints=0
    for ($i=0; $i -lt $Stops.Count; $i++) {
        $Zone=[int]$Stops[$i].Groups[1].Value
        $Requested=[int]$Stops[$i].Groups[3].Value
        if ($Zone -ne $i+2 -or $Requested -ne [int]($Zone -in 2,3)) {
            throw "Unexpected challenge or route at zone $Zone in $Log"
        }
        if ($Requested -and ($Zone -lt $FinalZone -or $Won)) {
            $ExpectedClears++
            $ExpectedPoints+=300
            if ($Zone -eq 3 -and $RedFirst) { $ExpectedPoints+=200 }
        }
    }
    if ($FinalZone -ne $Stops.Count+1 -or ($Won -and $FinalZone -ne 15) -or $RedFirst -notin 0,1 -or
        $Clears -ne $ExpectedClears -or $Total -ne $ExpectedPoints) {
        throw "Unexpected fees in $Log"
    }
    foreach ($Photo in '81_requested','82_opportunity',$(if($RedFirst){'83_first'}else{'84_missed'})) {
        if (-not (Test-Path -LiteralPath (Join-Path $Folder "$Photo.png"))) { throw "Missing $Photo.png in $Folder" }
    }
    $Summary+=[pscustomobject]@{set=$Id;strategy=$Mode;redFirst=$RedFirst;paid=$Total;outcome=$End.Groups[1].Value;
        zone=$End.Groups[2].Value;seconds=$End.Groups[3].Value;hp=$End.Groups[4].Value;score=$End.Groups[5].Value}
    $Id++
}
$Summary | Format-Table
if (@($Summary.redFirst | Sort-Object -Unique).Count -ne 2) {
    Write-Warning 'The two strategies found the same outcome. Capture another seed for a visual comparison.'
}
