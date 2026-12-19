#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ProjectFile,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateSet('Shipping','Development')][string]$Configuration = 'Shipping',
    [switch]$SkipBuild,
    [string]$ReuseBuildDirectory,
    [switch]$IncludeBrowserRuntime,
    [switch]$StageOnly
)

$ErrorActionPreference = 'Stop'
$Engine = 'E:\UE_5.9\Engine'
$Version = Get-Content -Raw -LiteralPath "$Engine\Build\Build.version" | ConvertFrom-Json
if ($Version.MajorVersion -ne 5 -or $Version.MinorVersion -ne 9 -or $Version.Changelist -ne 60738873) {
    throw 'Expected UE 5.9.0 Preview 2, changelist 60738873.'
}
$Rules = Get-Content -Raw -LiteralPath "$PSScriptRoot\PlaytestRules.json" -Encoding utf8 | ConvertFrom-Json
$KeepBrowserRuntime = $IncludeBrowserRuntime -or $Rules.includeBrowserRuntime
$AppLocalDirectory = Join-Path $Engine 'Binaries\ThirdParty\AppLocalDependencies'
if (!(Test-Path -LiteralPath "$AppLocalDirectory\Win64\x64")) {
    throw "Missing app-local Windows runtime at $AppLocalDirectory"
}
$Project = (Resolve-Path -LiteralPath $ProjectFile).Path
$ProjectRoot = Split-Path $Project
$SourceRoot = (Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
if ($ProjectRoot -eq $SourceRoot -or (Split-Path -Leaf $Project) -ne 'TPSGunsDemo.uproject') {
    throw 'Pass a disposable copy of TPSGunsDemo.uproject outside the active project root. This build changes its config and plugin list.'
}
foreach ($Entry in 'Config','Content','Source','Plugins','Platforms','Build') {
    $Folder = Get-Item -LiteralPath (Join-Path $ProjectRoot $Entry)
    if (-not $Folder.PSIsContainer -or $Folder.Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) {
        throw "Expected an independent project directory at $Folder"
    }
}
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
if (Test-Path -LiteralPath $Out) { throw "Build output already exists: $Out" }
[IO.Directory]::CreateDirectory($Out) | Out-Null

function Assert-PlaytestCommand ([string]$Name) {
    if ($LASTEXITCODE -ne 0) { throw "$Name exited with $LASTEXITCODE. See $Out." }
}

if ($ReuseBuildDirectory) {
    $BuildDirectory = (Resolve-Path -LiteralPath $ReuseBuildDirectory).Path
    Copy-Item -LiteralPath "$BuildDirectory\CookRoots.txt" -Destination $Out
}
else {
    $BuildDirectory = $Out
    $Descriptor = Get-Content -Raw -LiteralPath $Project -Encoding utf8 | ConvertFrom-Json
    foreach ($Name in $Rules.disabledPlugins) {
        $Plugin = $Descriptor.Plugins | Where-Object Name -eq $Name
        if ($Plugin) { $Plugin.Enabled = $false }
        else { $Descriptor.Plugins += [pscustomobject]@{Name=$Name; Enabled=$false} }
    }
    $Descriptor | ConvertTo-Json -Depth 100 | Set-Content -LiteralPath $Project -Encoding utf8

    $GameIni = Join-Path $ProjectRoot 'Config\DefaultGame.ini'
    $GameText = Get-Content -Raw -LiteralPath $GameIni -Encoding utf8
    $GameText = $GameText -replace '(?m)^[!+-]CulturesToStage=[^\r\n]*\r?\n', ''
    $CultureConfig = @('!CulturesToStage=ClearArray') + @($Rules.cultures | ForEach-Object { "+CulturesToStage=$_" })
    $GameText = $GameText -replace '(?m)^InternationalizationPreset=[^\r\n]*', ("InternationalizationPreset=EFIGSCJK`n" + ($CultureConfig -join "`n"))
    $GameText = $GameText -replace '(?m)^bGenerateChunks=.*$', 'bGenerateChunks=False'
    $GameText = $GameText -replace '(?m)^bSkipMovies=.*$', 'bSkipMovies=True'
    $GameText = $GameText -replace '(?m)^\+MapsToCook=[^\r\n]*\r?\n', ''
    $MapReference = "$($Rules.map).$(Split-Path -Leaf $Rules.map)"
    foreach ($AssetType in 'Map','LyraExperienceDefinition') {
        $Reference = if ($AssetType -eq 'Map') { $MapReference } else { '/Game/System/Experiences/B_PixelShift.B_PixelShift' }
        $GameText = $GameText -replace "(?m)^(\+PrimaryAssetTypesToScan=\(PrimaryAssetType=`"$AssetType`"[^\r\n]*?,)SpecificAssets=.*?,Rules=", ('${1}' + "SpecificAssets=(`"$Reference`"),Rules=")
    }
    $GameText = $GameText -replace '(?m)^\+DirectoriesToNeverCook=\(Path="(?:/Game/System/FrontEnd|/Game/System/DefaultEditorMap)"\)\r?\n', ''
    $ExcludedDirectoryConfig = $Rules.excludedDirectories | ForEach-Object { "+DirectoriesToNeverCook=(Path=`"$_`")" }
    $GameText = $GameText -replace '(?m)^(\[/Script/UnrealEd.ProjectPackagingSettings\])', ('${1}' + "`n" + ($ExcludedDirectoryConfig -join "`n"))
    Set-Content -LiteralPath $GameIni -Value $GameText -Encoding utf8 -NoNewline
    $EngineIni = Join-Path $ProjectRoot 'Config\DefaultEngine.ini'
    $EngineText = Get-Content -Raw -LiteralPath $EngineIni -Encoding utf8
    $EngineText = $EngineText -replace '(?m)^\+VulkanTargetedShaderFormats=.*$', '!VulkanTargetedShaderFormats=ClearArray'
    Set-Content -LiteralPath $EngineIni -Value $EngineText -Encoding utf8 -NoNewline
    if ((Get-Content -Raw -LiteralPath "$ProjectRoot\Config\Windows\WindowsEngine.ini") -notmatch '(?m)^AudioMixerModuleName=AudioMixerXAudio2\s*$') {
        throw 'Windows playtests require the XAudio2 output routing fix.'
    }

    # Keep both hard and soft references reachable from L_PixelShift and DA_07.
    # Asset paths in runtime config and code can require an explicit cook root.
    $Roots = @($Rules.map) + @($Rules.runtimePackages)
    foreach ($Config in $Rules.runtimeConfig.PSObject.Properties) {
        $Section = ''
        foreach ($Line in Get-Content -LiteralPath (Join-Path "$ProjectRoot\Config" $Config.Name) -Encoding utf8) {
            if ($Line -match '^\[([^\]]+)\]') { $Section = $Matches[1] }
            elseif ($Section -in $Config.Value -and $Line -notmatch '^\s*;') {
                $Roots += [regex]::Matches($Line, '/(?:Game|ShooterCore)/[A-Za-z0-9_/]+(?=\.)').Value
            }
        }
    }
    $PackageList = Join-Path $Out 'CookRoots.txt'
    $CookRoots = @($Roots | Sort-Object -Unique)
    $CookRoots | Set-Content -LiteralPath $PackageList -Encoding utf8
    $CookOptions = "-NoGameAlwaysCook -ForceGenerateAllChunksInfo -PACKAGE=$($CookRoots -join '+')"

    Push-Location -LiteralPath $ProjectRoot
    try {
        # A clean isolated source copy has no editor receipt. UAT needs the
        # project editor and its matching modules even when the player is Shipping.
        # Validate on every cook so a changed header cannot reuse another snapshot.
        & "$Engine\Build\BatchFiles\Build.bat" LyraEditor Win64 Development "-Project=$Project" -WaitMutex -DisableAdaptiveUnity -NoHotReloadFromIDE -MaxParallelActions=5 "-Log=$Out\UnrealBuildTool-Editor.log" *> "$Out\Editor.log"
        Assert-PlaytestCommand 'LyraEditor cook host'
        if (!(Test-Path -LiteralPath "$ProjectRoot\Binaries\Win64\LyraEditor.target" -PathType Leaf)) {
            throw 'No LyraEditor.target receipt was generated by the isolated build.'
        }
        if (!$SkipBuild) {
            & "$Engine\Build\BatchFiles\Build.bat" LyraGame Win64 $Configuration "-Project=$Project" -WaitMutex -DisableAdaptiveUnity -NoHotReloadFromIDE -MaxParallelActions=5 "-Log=$Out\UnrealBuildTool.log" *> "$Out\Build.log"
            Assert-PlaytestCommand 'LyraGame build'
        }
        $Cook = Join-Path $Out 'Cooked\Windows'
        & "$Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -unattended -utf8output -target=LyraGame -platform=Win64 "-clientconfig=$Configuration" -skipbuild -cook "-map=$($Rules.map)" -pak -iostore -stage -nodebuginfo "-applocaldirectory=$AppLocalDirectory" "-additionalcookeroptions=$CookOptions" "-cookoutputdir=$Cook" "-stagingdirectory=$Out\Staged" *> "$Out\Package.log"
        Assert-PlaytestCommand 'BuildCookRun'
    }
    finally { Pop-Location }
}

$Stage = Join-Path $BuildDirectory 'Staged\Windows'
$Chunks = Join-Path $BuildDirectory 'Cooked\Windows\TPSGunsDemo\Metadata\AllChunksInfo.csv'
$ContainerList = Join-Path $Out 'IoStore.csv'
$Paks = Join-Path $Stage 'TPSGunsDemo\Content\Paks'
& "$Engine\Binaries\Win64\UnrealPak.exe" IoStore "-List=$Paks\*.utoc" "-CSV=$ContainerList" "-AllChunksInfo=$Chunks" -unattended "-abslog=$Out\ListIoStore.log" *> "$Out\ListIoStore.txt"
Assert-PlaytestCommand 'List staged IoStore'
$IoRows = @(Import-Csv -LiteralPath $ContainerList)
$ListedContainers = @($IoRows.ContainerName | ForEach-Object Trim | Sort-Object -Unique)
foreach ($Toc in Get-ChildItem -LiteralPath $Paks -Filter '*.utoc' -File) {
    if ($Toc.BaseName -notin $ListedContainers) { throw "Missing IoStore listing for $($Toc.Name)" }
}
$CookRows = @($IoRows | Where-Object { $_.ChunkType.Trim() -eq 'ExportBundleData' })
$CookedPackages = @($CookRows.PackageName | ForEach-Object Trim | Where-Object { $_ -match '^/' } | Sort-Object -Unique)
if (!$CookedPackages.Count) { throw 'Cook did not produce a package list.' }
$RequiredPackages = @($Rules.map) + @($Rules.runtimePackages) + @($Rules.requiredCookedPackages)
$Content = Join-Path $ProjectRoot 'Content'
foreach ($Group in $Rules.requiredAssetGroupsWhenPresent) {
    $Directory = Join-Path $Content $Group.contentDirectory
    if (Test-Path -LiteralPath $Directory -PathType Container) {
        $RequiredPackages += Get-ChildItem -LiteralPath $Directory -Filter $Group.fileFilter -Recurse -File | ForEach-Object {
            '/Game/' + $_.FullName.Substring($Content.Length + 1, $_.FullName.Length - $Content.Length - 1 - $_.Extension.Length).Replace('\','/')
        }
    }
}
foreach ($Required in $RequiredPackages) {
    if ($Required -notin $CookedPackages) { throw "Required asset was not cooked: $Required" }
}
foreach ($Package in $CookedPackages) {
    if (($Package.Split('/')[1] -in $Rules.disabledPlugins) -or
        ($Package -in $Rules.excludedMaps) -or
        ($Rules.excludedDirectories | Where-Object { $Package.StartsWith("$_/", [StringComparison]::OrdinalIgnoreCase) })) {
        throw "Excluded content was cooked: $Package"
    }
}
$PluginPattern = ($Rules.disabledPlugins | ForEach-Object { [regex]::Escape($_) }) -join '|'
if ($CookRows.Filename -match "/Plugins/(?:[^/]+/)*(?:$PluginPattern)/Content/") {
    throw 'An excluded plugin has assets in the staged containers.'
}
if ($IoRows.Filename -match 'ShaderArchive-.*VULKAN') {
    throw 'Unexpected Windows Vulkan shader library.'
}
$CookedPackages | Set-Content -LiteralPath "$Out\CookedPackages.txt" -Encoding utf8
Write-Output "Cooked $($CookedPackages.Count) packages in $Out"

if ($StageOnly) { return }
if ($Configuration -ne 'Shipping') { throw 'Use -StageOnly for Development validation builds.' }
$Payload = Join-Path $Out 'Playtest'
[IO.Directory]::CreateDirectory($Payload) | Out-Null
$ExcludedDirectories = @('Saved')
$ExcludedFiles = @('*.pdb','*.map','*.sym')
if (!$KeepBrowserRuntime) {
    $ExcludedDirectories += (Join-Path $Stage 'Engine\Binaries\ThirdParty\CEF3')
    $ExcludedFiles += 'EpicWebHelper.exe'
}
foreach ($Folder in 'Engine','TPSGunsDemo') {
    & robocopy.exe "$Stage\$Folder" "$Payload\$Folder" /E /R:1 /W:1 /XD @ExcludedDirectories /XF @ExcludedFiles /NFL /NDL /NJH /NJS
    if ($LASTEXITCODE -ge 8) { throw "Copy from stage failed for $Folder" }
}
$Launcher = "$($Rules.displayName).exe"
Copy-Item -LiteralPath "$Stage\LyraGame.exe" -Destination "$Payload\$Launcher"
Copy-Item -LiteralPath "$Stage\NOTICES.txt" -Destination $Payload
$Zip = Join-Path $Out "$($Rules.displayName)-Win64-试玩.zip"
$TempZip = "$Zip.partial"
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory(
    $Payload, $TempZip, [IO.Compression.CompressionLevel]::Optimal, $false, [Text.Encoding]::UTF8
)
$Archive = [IO.Compression.ZipFile]::OpenRead($TempZip)
try { $Files = @($Archive.Entries.FullName) }
finally { $Archive.Dispose() }
if ($Launcher -notin $Files -or
    'TPSGunsDemo/Binaries/Win64/LyraGame-Win64-Shipping.exe' -notin $Files -or
    'TPSGunsDemo/Binaries/Win64/vcruntime140.dll' -notin $Files -or
    'TPSGunsDemo/Content/Paks/global.utoc' -notin $Files -or
    $Files -match '(^|/)(Saved|Docs|SourceArt|Source|Tools)(/|$)|\.pdb$') {
    throw "Unexpected contents in $Zip"
}
if (!$KeepBrowserRuntime -and ($Files -match '/CEF3/|/EpicWebHelper\.exe$')) {
    throw 'Browser runtime present in the offline package.'
}
Move-Item -LiteralPath $TempZip -Destination $Zip
$Hash = (Get-FileHash -LiteralPath $Zip).Hash
"$Hash  $(Split-Path -Leaf $Zip)" | Set-Content -LiteralPath "$Zip.sha256" -Encoding utf8NoBOM
Get-Item -LiteralPath $Zip | Select-Object FullName, Length
