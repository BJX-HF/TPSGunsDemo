[CmdletBinding()]
param(
    [string] $WindowsRoot,
    [ValidateRange(1,9997)][int] $Start=360,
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
$Open=@()
$Failed=@()
$Id=$Start
foreach ($Mode in 'EbbStop','EbbQueue','EbbFourth') {
    $Folder=Join-Path $Directory ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
    $Log=Join-Path $Out "Ebb$Id.log"
    if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Id" }
    $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
        '-unattended','-nosplash','-nopause','-NoCrashDialog','-PixelSeed=740711',"-PixelSet=$Id",'-PixelPilot',
        "-PixelPass=$Mode",'-PixelPerk=14',"-abslog=""$Log""")
    Write-Output "Starting $Id $Mode"
    $Process=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Directory -ArgumentList $Options -Wait
    $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
    Select-String -Path $Log -Pattern 'PixelShift (EBB|END|SPECIAL|RELOADS)' | ForEach-Object {$_.Line}
    $Open+=[regex]::Match($Text,'PixelShift STATE=4 seed=740711 zone=1 .+').Value.Trim()
    $Late=$Mode -eq 'EbbFourth'
    $Queued=[int]($Mode -ne 'EbbStop')
    $Left=if ($Late) {26} else {27}
    $Stats=if ($Late) {'echoes=3 queued=1 returned=0 quick=0 span=1\.300 lost=1'} else {"echoes=2 queued=$Queued returned=3 quick=1 span=0\.455 lost=0"}
    if ($Process.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1' -or
        $Text -notmatch "PixelShift END $Mode zone=2 " -or $Text -notmatch 'PixelShift ENTER zone=2 perk=14 rush=0' -or
        $Text -notmatch "PixelShift EBB 91_outgoing .*left=$Left .*live=1 marks=3 flying=1 canQuick=0" -or
        $Text -notmatch "PixelShift EBB 93_request .*pending=$Queued " -or $Text -notmatch "PixelShift EBB 94_settle .*$Stats" -or
        $Text -notmatch "PixelShift EBB 95_confirm .*$Stats" -or
        $Text -notmatch 'PixelShift EBB 96_full .*left=30 .*lost=0' -or
        ($Mode -eq 'EbbStop' -and $Text -notmatch 'PixelShift EBB 92_ready .+hp=24 live=1 marks=3 flying=0 canQuick=1')) {
        $Failed+=$Id
    }
    $Shots=@('91_outgoing','93_request','94_settle','95_confirm','96_full')
    if ($Mode -eq 'EbbStop') { $Shots+='92_ready' }
    foreach ($Name in $Shots) {
        if (-not (Test-Path -LiteralPath (Join-Path $Folder "$Name.png"))) {
            $Failed+=$Id
            Write-Output "Missing frame $Name"
        }
    }
    $Id++
}
if (($Open | Sort-Object -Unique).Count -ne 1 -or -not $Open[0]) { throw 'Opening runs differed' }
if ($Failed.Count) { throw "Review the return windows for runs $($Failed | Sort-Object -Unique)" }
Write-Output 'Same opening and same card. Three waves left a recipient in both cases. The fourth removed it before the return.'
