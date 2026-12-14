[CmdletBinding()]
param(
    [string] $WindowsRoot,
    [ValidateRange(1,9999)][int] $Set=58,
    [ValidateRange(720,2160)][int] $Height=900,
    [switch] $PlayerReplay,
    [switch] $Order710001,
    [switch] $Revisit710001,
    [ValidateSet('0.10','0.30','0.36','0.52')][string] $TurnAt,
    [ValidateRange(0,360)][int] $FixedFPS=0
)
$ErrorActionPreference='Stop'
if (($PlayerReplay -and ($Order710001 -or $Revisit710001)) -or ($Order710001 -and $Revisit710001)) {
    throw 'Choose one recording at a time.'
}
if ($TurnAt -and -not $Revisit710001) { throw '-TurnAt requires -Revisit710001.' }
$Seed=740711
if ($Order710001 -or $Revisit710001) {
    $Seed=710001
    if (-not $PSBoundParameters.ContainsKey('Height')) { $Height=720 }
    if (-not $PSBoundParameters.ContainsKey('FixedFPS')) { $FixedFPS=120 }
}
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Out=Join-Path $Root 'Saved\PixelShift'
[IO.Directory]::CreateDirectory($Out) | Out-Null
if (-not $WindowsRoot) {
    $WindowsRoot=if (Test-Path -LiteralPath (Join-Path $Root 'LyraGame.exe')) { $Root } else { Join-Path $Out 'Development\Windows' }
}
$GameDir=(Resolve-Path -LiteralPath $WindowsRoot).Path
$Dir=Join-Path $GameDir ('TPSGunsDemo\Saved\PixelShift\Desk_{0:D2}' -f $Set)
$Log=Join-Path $Out "PackPlay$Set.log"
if ((Test-Path -LiteralPath $Dir) -or (Test-Path -LiteralPath $Log)) { throw 'Choose a new -Set for this check.' }
$Width=[int][math]::Round(16*$Height/9)
# First: inspect the rear ring after spending six charges, then reload and return to the lobby.
# Next: let the game's optional assist acquire the nearest target and test the first quick-return prompt.
$Steps=@('0.7 0 0 v','0.45 0 0 3','1.02 0 0 a','3.3 0 0 fire','0.9 0 0','0.56 0 0 r','1.1 0 0',
    '0.38 0 0 aim','0.38 0 0 v','0.97 0 0 1','0.27 0 0 f1','0.30 0 0 fire','0.38 0 0',
    '0.17 0 0 r','0.62 0 0','0.10 0 0 stop')
if ($PlayerReplay -or $Order710001 -or $Revisit710001) {
    # Raw movement, aim deltas and buttons from the blind playtest. Replaying
    # inputs is not a save state: different frame times can change the outcome.
    $File=if ($Revisit710001) { 'Desk295.moves' } elseif ($Order710001) { 'Desk240.moves' } else { 'Desk131.moves' }
    $Total=if ($Revisit710001) { 49 } elseif ($Order710001) { 61 } else { 47 }
    $Recorded=Get-Content -LiteralPath (Join-Path $PSScriptRoot $File) -Encoding ASCII
    $Steps=for ($N=0; $N -lt $Recorded.Count; $N++) {
        $Line=$Recorded[$N] -split ' ',2
        if ($Line.Count -ne 2 -or [int]$Line[0] -ne $N+1) { throw "Bad input sequence at $N" }
        $Line[1]
    }
    if ($Steps.Count -ne $Total -or $Steps[-1] -notmatch ' stop$') { throw 'Incomplete replay' }
    if ($TurnAt) {
        # Cut the single press at different instants, without releasing and
        # tapping the button again between samples or editing the simulation.
        if ($Steps[31] -ne '0.52 -27 5 fire') { throw 'Expected the original manual turn' }
        $Steps=@($Steps[0..30]) + @("$TurnAt -27 5 fire",'0.1 0 0 stop')
        $Total=$Steps.Count
    }
}
$Switches=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Set",'-PixelDesk',"-abslog=""$Log""")
if ($FixedFPS) { $Switches+=@('-deterministic',"-fps=$FixedFPS") }
$Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $GameDir -ArgumentList $Switches
$Index=0
foreach ($Cue in $Steps) {
    $Limit=(Get-Date).AddSeconds(90)
    $Frame=Join-Path $Dir ('{0:D4}.png' -f $Index)
    while (-not (Test-Path -LiteralPath $Frame)) {
        if ((Get-Date) -gt $Limit) { throw "No screenshot at $Frame" }
        Start-Sleep -Milliseconds 150
    }
    $Index++
    $Stage=Join-Path $Dir 'move.tmp'
    [IO.File]::WriteAllText($Stage,"$Index $Cue",[Text.Encoding]::ASCII)
    # The game can briefly have the previous move open while polling for input.
    # Retry the rename without ever exposing a partially written command.
    $Target=Join-Path $Dir 'move.txt'
    $Deadline=(Get-Date).AddSeconds(5)
    while ($true) {
        try {
            Move-Item -LiteralPath $Stage -Destination $Target -Force -ErrorAction Stop
            break
        }
        catch {
            if ((Get-Date) -ge $Deadline -or -not (Test-Path -LiteralPath $Stage)) { throw }
            Start-Sleep -Milliseconds 50
        }
    }
}
$Limit=(Get-Date).AddSeconds(60)
do {
    Start-Sleep -Milliseconds 350
    if ((Get-Date) -gt $Limit) { throw "Inspect $Log for a shutdown delay" }
} until ((Get-Content -LiteralPath $Log -Tail 5) -match "Log file closed")
$Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
Select-String -LiteralPath $Log -Pattern 'PixelShift (DESK|STATE=|END|RELOADS)|Error:' | ForEach-Object { $_.Line }
if ($PlayerReplay -or $Order710001 -or $Revisit710001) {
    $Last='{0:D4}' -f ($Total-1)
    if ($Text -match 'Fatal error:|: Error:|Ensure condition failed:' -or $Text -notmatch 'PixelShift END desk ' -or
        $Text -notmatch "PixelShift DESK frame=$Last" -or $Text -notmatch "PixelShift BEGIN seed=$Seed tool=1") {
        throw "Inspect player replay in $Log"
    }
    if ($Revisit710001) {
        if ($Text -notmatch 'PixelShift RETARGET id=\d+ room=2' -or
            $Text -notmatch 'PixelShift SPECIAL perk=12 posted=[1-9]') {
            throw "Inspect the second visit to the cold room in $Log"
        }
        Write-Output "Review steps 27 to 32 in $Dir. Step 32 is one left turn and one uninterrupted hold."
        return
    }
    if ($Order710001) {
        Write-Output "Review the clear at step 24 and the changes of view at 27-30 in $Dir. Input replay does not guarantee the previous result."
        return
    }
    Write-Output "Review actual hits and label placement in $Dir. The original neighbouring parcels appeared at steps 39 and 40."
    return
}
if ($Text -match 'Fatal error:|: Error:|Ensure condition failed:' -or $Text -notmatch 'PixelShift END desk ' -or
    $Text -notmatch 'PixelShift RELOADS .*quick=1 returns=1 stamps=3') { throw "Inspect the three-stamp return in $Log" }
Write-Output "Check the ring in frames 3, 5, 6, 7 and the prompt and return in frames 13, 14, 15 of $Dir."
