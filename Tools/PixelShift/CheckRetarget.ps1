[CmdletBinding()]
param(
    [string] $WindowsRoot,
    [ValidateRange(1,9998)][int] $Start=290,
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
$Failed=@()
$Open=@()
foreach ($Mode in 'HOLD','RETARGET') {
    $Folder=Join-Path $Directory ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
    $Log=Join-Path $Out "Retarget$Id.log"
    if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Id" }
    $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
        '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
        '-PixelPass=Retarget','-PixelPerk=12',"-abslog=""$Log""")
    if ($Mode -eq 'HOLD') { $Options+='-PixelHold' }
    Write-Output "Starting $Id $Mode"
    $Process=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Directory -ArgumentList $Options -Wait
    $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
    Select-String -Path $Log -Pattern 'PixelShift (TRANSFER|RETARGET|END|SPECIAL|RELOADS)' | ForEach-Object {$_.Line}
    if ($Process.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or $Text -match 'Fatal error:|: Error:|Ensure condition failed:' -or
        $Text -notmatch "PixelShift END $Mode zone=2 " -or $Text -notmatch "PixelShift ENTER zone=2 perk=12 rush=0" -or
        $Text -notmatch 'PixelShift CARDS page=common tickets=1' -or $Text -notmatch 'PixelShift TRANSFER fired=2 .*tickets=1') {
        $Failed+=$Id
    }
    if ($Mode -eq 'HOLD') {
        if ($Text -match 'PixelShift RETARGET id=' -or $Text -notmatch 'live=1 stamps=2 posts=0 added=0') { $Failed+=$Id }
    } else {
        if ($Text -notmatch 'PixelShift RETARGET id=\d+ room=2 canForward=1' -or
            $Text -notmatch 'live=2 stamps=4 posts=1 added=2' -or
            -not (Test-Path -LiteralPath "$Folder\88_manual.png")) { $Failed+=$Id }
    }
    $Open+=[regex]::Match($Text,'PixelShift STATE=4 seed=\d+ zone=1 .+').Value.Trim()
    $Id++
}
if ($Open[0] -ne $Open[1] -or -not $Open[0]) { throw 'Opening runs differed' }
if ($Failed.Count) { throw "Review the two live results for runs $($Failed | Sort-Object -Unique)" }
Write-Output 'Same opening, same card and two casts. Only the active route selected a new recipient. Ticket preserved.'
