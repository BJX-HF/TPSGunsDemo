[CmdletBinding()]
param([string] $WindowsRoot)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
if (-not $WindowsRoot) {
    $WindowsRoot=if (Test-Path -LiteralPath (Join-Path $Root 'LyraGame.exe')) { $Root } else { Join-Path $Root 'Saved\PixelShift\Development\Windows' }
}
$Out=Join-Path $Root 'Saved\PixelShift'
[IO.Directory]::CreateDirectory($Out) | Out-Null
$Log=Join-Path $Out 'Startup.log'
# Use the packaged default map and the real loading manager. No map or loading overrides.
$Options=@('-nullrhi','-unattended','-nosound','-nopause','-NoCrashDialog','-PixelPilot','-PixelPass=Lobby','-NoPhotos',"-abslog=""$Log""")
$Game=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $WindowsRoot -ArgumentList $Options
if (-not $Game.WaitForExit(90000)) {
    $Game.Kill()
    throw "Timed out waiting for the main menu. See $Log"
}
$Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
if ($Game.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or $Text -match 'Fatal error:|: Error:|Ensure condition failed:') {
    throw "Game did not exit cleanly. See $Log"
}
if ($Text -notmatch 'LogLoad: LoadMap: /Game/Maps/L_PixelShift\b' -or $Text -notmatch 'PixelShift END lobby ' -or
    $Text -match 'L_LyraFrontEnd|LogLoadingScreen: Showing loading screen|Keeping loading screen up|PixelShift BEGIN ') {
    throw "Expected direct startup in the Pixel Shift lobby. See $Log"
}
$Lobby=[regex]::Match($Text,'\[\s*(\d+)\]LogTemp: Display: PixelShift READY ')
$Input=[regex]::Match($Text,'\[\s*(\d+)\]LogLoadingScreen: Direct entry: viewport and input ready')
if (-not $Lobby.Success -or -not $Input.Success -or $Lobby.Groups[1].Value -ne $Input.Groups[1].Value) {
    throw "The viewport and input must be ready on the first lobby frame. See $Log"
}
Write-Output "Direct entry passed. Main menu and input ready on frame $($Lobby.Groups[1].Value)."
