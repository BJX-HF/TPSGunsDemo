$ErrorActionPreference = 'Stop'
$projectDirectory = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
Set-Location -LiteralPath $projectDirectory
$clipRoot = 'Saved\SirisYouyouAnimation\SirisFreefinUEFormat\Base\Game\Content\Characters\Girl\girl013b'
$bodyAnimations = @()
Get-ChildItem -LiteralPath $clipRoot -Recurse -Filter '*.uasset.json' | ForEach-Object {
    $sourceJsonPath = $_.FullName
    foreach ($sourceExport in (Get-Content -LiteralPath $sourceJsonPath -Raw | ConvertFrom-Json)) {
        if ($sourceExport.Type -eq 'AnimSequence' -and $sourceExport.Properties.Skeleton.ObjectName -eq "Skeleton'girl013b_body01_skm_Skeleton'") {
            $bodyAnimations += $sourceJsonPath.Replace('.uasset.json', '.ueanim')
        }
    }
}
if ($bodyAnimations.Count -eq 0) { throw 'No verified base body animations found.' }
$blenderArguments = @('--factory-startup', '--background', '--python-exit-code', '1',
    '--python', 'Tools\SirisYouyouAnimation\ueformat_to_fbx.py', '--',
    '--model', "$clipRoot\girl013b_body01_skm.uemodel",
    '--skeleton', "$clipRoot\girl013b_body01_skm_Skeleton.uemodel",
    '--append-missing-skeleton-bones', '--skip-additive', '--preserve-subdirectories',
    '--out', 'Saved\SirisYouyouAnimation\SirisFreefinFBX\BodyArchive')
foreach ($animationPath in $bodyAnimations) { $blenderArguments += @('--anim', $animationPath) }
& D:\Blender\blender.exe @blenderArguments
exit $LASTEXITCODE
