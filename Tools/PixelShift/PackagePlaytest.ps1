#Requires -Version 7.0
[CmdletBinding()]
param(
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9_-]{0,39}$')][string]$Version = 'Playtest',
    [string]$WorkDirectory,
    [string]$FrozenSourceManifest,
    [switch]$VerifyStartup,
    [switch]$KeepWork
)

$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath "$PSScriptRoot\..\..").ProviderPath
$ProjectName = 'TPSGunsDemo'
$RulesFile = Join-Path $PSScriptRoot 'PlaytestRules.json'
$Rules = Get-Content -LiteralPath $RulesFile -Raw -Encoding utf8 | ConvertFrom-Json
$LauncherName = "$($Rules.displayName).exe"
$ZipName = "$($Rules.displayName)-Win64-试玩.zip"
$ShippingRelativePath = "$ProjectName\Binaries\Win64\LyraGame-Win64-Shipping.exe"
$BuildId = "$Version-$(Get-Date -Format yyyyMMdd-HHmmss)"
$ReleaseRoot = Join-Path $Root 'Saved\PixelShift\Release'
$ProjectFolders = 'Build','Config','Content','Source','Plugins','Platforms','Binaries'
if (!$WorkDirectory) { $WorkDirectory = Join-Path $Root 'Saved\PixelShift\PackageWork' }

function Assert-RegularPath([string]$Path) {
    $Item = Get-Item -LiteralPath $Path -Force
    while ($Item) {
        if ($Item.Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) {
            throw "Reparse point in packaging path: $($Item.FullName)"
        }
        $Item = if ($Item.PSIsContainer) { $Item.Parent } else { $Item.Directory }
    }
}

function Confirm-FrozenSource([string]$ProjectRoot, [string]$Manifest) {
    $Source = Join-Path $ProjectRoot 'Source\LyraGame\PixelShift'
    $Verified = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($Line in Get-Content -LiteralPath $Manifest -Encoding utf8) {
        if ($Line -notmatch '^([A-Fa-f0-9]{64})\s{2}([A-Za-z0-9_]+\.(?:h|cpp))$') {
            throw "Invalid frozen source manifest line: $Line"
        }
        $Expected = $Matches[1]
        $Name = $Matches[2]
        if (!$Verified.Add($Name) -or (Get-FileHash -LiteralPath "$Source\$Name").Hash -ne $Expected) {
            throw "Frozen source check failed: $Name"
        }
    }
    $Sources = @(Get-ChildItem -LiteralPath $Source -File -Recurse)
    if (!$Verified.Count -or $Sources.Count -ne $Verified.Count) { throw 'Frozen source file count changed.' }
}

function Test-ExtractedPlaytest([string]$Zip, [string]$BuiltFiles, [string]$Work, [string]$Log) {
    $Extract = Join-Path $Work '验证 解压'
    $Files = @(Get-ChildItem -LiteralPath $BuiltFiles -Recurse -File)
    $Names = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($File in $Files) {
        $null = $Names.Add([IO.Path]::GetRelativePath($BuiltFiles, $File.FullName).Replace('\','/'))
    }
    $Archive = [IO.Compression.ZipFile]::OpenRead($Zip)
    try {
        foreach ($Entry in $Archive.Entries) {
            if ($Entry.Name -and !$Names.Remove($Entry.FullName)) { throw "Unexpected ZIP member: $($Entry.FullName)" }
        }
        if ($Names.Count) { throw 'The ZIP is missing staging files.' }
    }
    finally { $Archive.Dispose() }
    [IO.Compression.ZipFile]::ExtractToDirectory($Zip, $Extract, [Text.Encoding]::UTF8)
    if (@(Get-ChildItem -LiteralPath $Extract -Recurse -File).Count -ne $Files.Count) {
        throw 'ZIP and staging file counts differ.'
    }
    foreach ($File in $Files) {
        $Relative = [IO.Path]::GetRelativePath($BuiltFiles, $File.FullName)
        if ((Get-FileHash -LiteralPath (Join-Path $Extract $Relative)).Hash -ne (Get-FileHash -LiteralPath $File.FullName).Hash) {
            throw "ZIP and staging file differ: $Relative"
        }
    }
    "Verified $($Files.Count) extracted files by SHA-256." | Set-Content -LiteralPath $Log -Encoding utf8NoBOM

    $LauncherPath = Join-Path $Extract $LauncherName
    $ShippingPath = Join-Path $Extract $ShippingRelativePath
    $Profile = Join-Path $Work 'StartupProfile'
    $Launcher = Start-Process -FilePath $LauncherPath -WorkingDirectory $Extract -WindowStyle Hidden -PassThru -ArgumentList @(
        '-RenderOffscreen','-windowed','-ResX=800','-ResY=450','-NoSplash','-unattended','-NoCrashDialog',('"-UserDir=' + $Profile + '"')
    )
    $Game = $null
    try {
        $Deadline = [Diagnostics.Stopwatch]::StartNew()
        do {
            if ($Launcher.HasExited) { throw "Playtest launcher exited early with code $($Launcher.ExitCode)." }
            $Child = Get-CimInstance Win32_Process -Filter "ParentProcessId=$($Launcher.Id) AND Name='LyraGame-Win64-Shipping.exe'" |
                Where-Object ExecutablePath -eq $ShippingPath | Select-Object -First 1
            if (!$Child) { Start-Sleep -Milliseconds 300 }
        } until ($Child -or $Deadline.Elapsed.TotalSeconds -ge 40)
        if (!$Child) { throw 'The Chinese launcher did not start its packaged Shipping executable.' }
        $Game = Get-Process -Id $Child.ProcessId -ErrorAction Stop
        Add-Content -LiteralPath $Log -Value "Started $ShippingPath (PID $($Game.Id))." -Encoding utf8
        for ($Seconds = 3; $Seconds -le 18; $Seconds += 3) {
            Start-Sleep -Seconds 3
            if ($Game.HasExited) { throw "Packaged game exited after $Seconds seconds with code $($Game.ExitCode)." }
        }
        $Game.Refresh()
        $Graphics = @($Game.Modules | Where-Object ModuleName -in @('d3d12.dll','D3D12Core.dll') | ForEach-Object ModuleName)
        if ('d3d12.dll' -notin $Graphics -or 'D3D12Core.dll' -notin $Graphics) { throw 'Packaged game did not load DirectX 12.' }
        Add-Content -LiteralPath $Log -Value "Offscreen startup passed for 18 seconds. Loaded $($Graphics -join ', ')." -Encoding utf8
    }
    finally {
        if ($Game -and !$Game.HasExited -and $Game.Path -eq $ShippingPath) {
            Stop-Process -Id $Game.Id -ErrorAction SilentlyContinue
            $null = $Game.WaitForExit(5000)
        }
        if (!$Launcher.WaitForExit(5000) -and !$Launcher.HasExited -and $Launcher.Path -eq $LauncherPath) {
            Stop-Process -Id $Launcher.Id -ErrorAction SilentlyContinue
            $null = $Launcher.WaitForExit(5000)
        }
    }
}

[IO.Directory]::CreateDirectory($WorkDirectory) | Out-Null
$WorkParent = (Resolve-Path -LiteralPath $WorkDirectory).ProviderPath
Assert-RegularPath $WorkParent
if (($WorkParent + '\').StartsWith("$ReleaseRoot\", [StringComparison]::OrdinalIgnoreCase)) {
    throw "The build scratch directory must be outside the release directory: $WorkParent"
}
foreach ($Part in $ProjectFolders) {
    $Source = Join-Path $Root $Part
    if (!(Test-Path -LiteralPath $Source -PathType Container)) { throw "Project folder missing: $Source" }
    Assert-RegularPath $Source
    if (($WorkParent + '\').StartsWith("$Source\", [StringComparison]::OrdinalIgnoreCase)) {
        throw "The build scratch directory is inside a folder copied into the project: $WorkParent"
    }
}
$Work = Join-Path $WorkParent $BuildId
$Project = Join-Path $Work 'Project'
$Shipping = Join-Path $Work 'Shipping'
$Release = Join-Path $ReleaseRoot $BuildId
$PendingRelease = Join-Path $ReleaseRoot ".$BuildId.partial"
foreach ($Directory in $Work,$Release,$PendingRelease) {
    if (Test-Path -LiteralPath $Directory) { throw "Packaging destination already exists: $Directory" }
}
if ($FrozenSourceManifest) { $FrozenSourceManifest = (Resolve-Path -LiteralPath $FrozenSourceManifest).ProviderPath }

New-Item -Path $Work -ItemType Directory | Out-Null
[IO.Directory]::CreateDirectory($Project) | Out-Null
Write-Output "Build scratch directory: $Work"
try {
    foreach ($Part in $ProjectFolders) {
        & robocopy.exe "$Root\$Part" "$Project\$Part" /E /XJ /SL /MT:8 /R:1 /W:1 /XD Saved Intermediate DerivedDataCache /XF '*.pdb' '*.ilk' /NP /NFL /NDL /NJH /NJS
        if ($LASTEXITCODE -ge 8) { throw "Could not copy project folder $Part (Robocopy $LASTEXITCODE)." }
    }
    if (Get-ChildItem -LiteralPath $Project -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1) {
        throw 'The isolated project contains a linked file or directory.'
    }
    Copy-Item -LiteralPath "$Root\$ProjectName.uproject" -Destination $Project
    if ($FrozenSourceManifest) { Confirm-FrozenSource $Project $FrozenSourceManifest }

    & "$PSScriptRoot\BuildPlaytest.ps1" -ProjectFile "$Project\$ProjectName.uproject" -OutputDirectory $Shipping
    $Zip = Join-Path $Shipping $ZipName
    $Checksum = "$Zip.sha256"
    $Expected = (Get-Content -LiteralPath $Checksum -Encoding utf8).Split(' ')[0]
    if ($Expected -notmatch '^[A-Fa-f0-9]{64}$') { throw 'The build did not write a valid SHA-256.' }
    $Evidence = "$Shipping\Startup.txt"
    if ($VerifyStartup) { Test-ExtractedPlaytest $Zip "$Shipping\Playtest" $Work $Evidence }

    [IO.Directory]::CreateDirectory($ReleaseRoot) | Out-Null
    Assert-RegularPath $ReleaseRoot
    New-Item -Path $PendingRelease -ItemType Directory | Out-Null
    Copy-Item -LiteralPath $Zip,$Checksum -Destination $PendingRelease
    if ((Get-FileHash -LiteralPath (Join-Path $PendingRelease $ZipName)).Hash -ne $Expected) { throw 'Copied ZIP checksum differs from the build output.' }
    Copy-Item -LiteralPath "$Shipping\Editor.log","$Shipping\Build.log","$Shipping\Package.log","$Shipping\CookedPackages.txt", $RulesFile -Destination $PendingRelease
    if ($VerifyStartup) { Copy-Item -LiteralPath $Evidence -Destination $PendingRelease }
    Rename-Item -LiteralPath $PendingRelease -NewName $BuildId
}
catch {
    throw "Playtest build stopped. Files for diagnosis are in $Work. $($_.Exception.Message)"
}

if (!$KeepWork) {
    try {
        $ResolvedWork = (Resolve-Path -LiteralPath $Work).ProviderPath
        if ($ResolvedWork -cne [IO.Path]::GetFullPath((Join-Path $WorkParent $BuildId))) { throw 'Scratch path changed.' }
        Assert-RegularPath $ResolvedWork
        if (Get-ChildItem -LiteralPath $ResolvedWork -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1) { throw 'Scratch directory contains a reparse point.' }
        Remove-Item -LiteralPath $ResolvedWork -Recurse -Force
    }
    catch { Write-Warning "Playtest ZIP is available. Could not clean build scratch directory $Work. $($_.Exception.Message)" }
}
Get-Item -LiteralPath (Join-Path $Release $ZipName) | Select-Object FullName,Length
