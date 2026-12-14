[CmdletBinding()]
param([string] $Destination)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Windows=(Resolve-Path (Join-Path $Root 'Saved\PixelShift\Playable\Windows')).Path
$Release=Join-Path $Root 'Saved\PixelShift\Release'
[IO.Directory]::CreateDirectory($Release) | Out-Null
if (-not $Destination) { $Destination=Join-Path $Release 'PixelShift-Win64.zip' }
$Archive=[IO.Path]::GetFullPath($Destination)
if ([IO.Path]::GetExtension($Archive) -ne '.zip') { throw 'Use a ZIP destination.' }
if (Test-Path -LiteralPath $Archive) { throw "Archive already exists. Use a distinct destination: $Archive" }
foreach ($Name in 'LyraGame.exe','Engine','TPSGunsDemo\Binaries\Win64\LyraGame-Win64-Shipping.exe','TPSGunsDemo\Content\Paks','NOTICES.txt') {
    if (-not (Test-Path -LiteralPath (Join-Path $Windows $Name))) { throw "Missing $Name" }
}
& python (Join-Path $PSScriptRoot 'atlas.py') --check
if ($LASTEXITCODE -ne 0) { throw 'Offline documentation contains broken links.' }
$DocFiles=@('Docs/PixelShift','SourceArt/PixelShift','Tools/PixelShift','Source/LyraGame/PixelShift',
    'Source/LyraEditor/Commandlets/PixelShiftImportCommandlet.cpp','Source/LyraEditor/Commandlets/PixelShiftImportCommandlet.h',
    'Source/LyraEditor/Commandlets/PixelShiftMaterials.cpp','Source/LyraEditor/Commandlets/PixelShiftMaterials.h')
& tar.exe -a -cf $Archive --exclude 'TPSGunsDemo/Saved' --exclude 'Engine/Saved' --exclude '__pycache__' --exclude '*.pdb' --exclude '*.blend1' -C $Windows LyraGame.exe Engine TPSGunsDemo NOTICES.txt -C $Root PlayPixelShift.cmd @DocFiles
if ($LASTEXITCODE -ne 0) { throw 'Packaging failed.' }
$Items=@(& tar.exe -tf $Archive)
if ($LASTEXITCODE -ne 0 -or $Items -notcontains 'LyraGame.exe' -or $Items -notcontains 'PlayPixelShift.cmd' -or
    $Items -notcontains 'SourceArt/PixelShift/Sound/Lobby.wav' -or $Items -notcontains 'SourceArt/PixelShift/Cast.blend' -or
    $Items -notcontains 'TPSGunsDemo/Binaries/Win64/LyraGame-Win64-Shipping.exe' -or $Items -notcontains 'NOTICES.txt' -or
    $Items -notcontains 'TPSGunsDemo/Content/Paks/global.utoc' -or $Items -notcontains 'Docs/PixelShift/index.html' -or
    ($Items -match '/Saved/|\.pdb$|(^|/)\.\./|^/|^[A-Za-z]:|__pycache__|\.blend1$')) {
    throw 'Unexpected archive contents.'
}
$Digest=Get-FileHash -Algorithm SHA256 -LiteralPath $Archive
Write-Output "Archive: $Archive"
Write-Output "Entries: $($Items.Count)"
Write-Output "SHA256: $($Digest.Hash)"
