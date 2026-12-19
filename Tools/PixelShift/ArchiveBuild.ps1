[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^Direct[A-Z][a-zA-Z0-9]*$')][string]$Round,
    [ValidateSet('Development','Shipping')][string]$Configuration='Development',
    [ValidateSet('Editor','Game','Test','Validation','Special','Lineup','Dispatch','Package','Source')][string[]]$Steps,
    [string]$ReuseCook
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
$Work=Join-Path $Root 'Saved\PixelShift'
$Engine='E:\UE_5.9\Engine'
$Project=Join-Path $Root 'TPSGunsDemo.uproject'
$Version=Get-Content -Raw -LiteralPath "$Engine\Build\Build.version" | ConvertFrom-Json
if ($Version.MajorVersion -ne 5 -or $Version.MinorVersion -ne 9 -or $Version.Changelist -ne 60738873) {
    throw 'Expected UE 5.9.0 Preview 2, changelist 60738873.'
}
$Archive=Join-Path $Work $Round
$Shipping=$Configuration -eq 'Shipping'
if ($Shipping -and $ReuseCook) {throw 'Use a fresh cook for Shipping.'}
if (!$Steps) {
    $Steps=if ($Shipping) { 'Game','Source','Package' }
        else { 'Editor','Game','Test','Validation','Special','Lineup','Dispatch','Source','Package' }
}
[IO.Directory]::CreateDirectory($Archive) | Out-Null
$TestReports=@{Test='Tests';Validation='Validation';Special='Special';Lineup='Lineup';Dispatch='Dispatch'}
$Tables=@{Test=@('Trials','VortexEdge','PerkRoutes','BuildRoutes','SupplyPairs','MovementPairs');Validation='Validation';Special='SpecialTrials';Lineup='Lineup';Dispatch='Dispatch'}
function Confirm-PixelShiftSource {
    if (!(Test-Path -LiteralPath "$Archive\SourceRun")) {throw 'Save the source snapshot before staging.'}
    $Source=Join-Path $Root 'Source\LyraGame\PixelShift'
    $Saved=Join-Path $Archive 'SourceRun'
    $A=Get-ChildItem -LiteralPath $Source -Recurse -File
    $B=Get-ChildItem -LiteralPath $Saved -Recurse -File
    if ($A.Count -ne $B.Count) {throw 'The source file list changed.'}
    foreach ($File in $A) {
        $Peer=Join-Path $Saved $File.FullName.Substring($Source.Length+1)
        if ((Get-FileHash -LiteralPath $File.FullName).Hash -ne (Get-FileHash -LiteralPath $Peer).Hash) {
            throw "The source changed during the build: $($File.Name)"
        }
    }
}
Push-Location -LiteralPath $Root
try {
    foreach ($Step in $Steps) {
        Write-Output "$(Get-Date -Format HH:mm:ss) $Round $Step ($Configuration)"
        if ($Step -eq 'Source') {
            if (!(Test-Path -LiteralPath "$Archive\SourceRun")) {
                Copy-Item -LiteralPath "$Root\Source\LyraGame\PixelShift" -Destination "$Archive\SourceRun" -Recurse
            }
            Confirm-PixelShiftSource
            continue
        }
        $Log=Join-Path $Archive "$Step.log"
        if (Test-Path -LiteralPath "$Archive\Staged.sha256") {throw "Already staged in $Archive"}
        if ($Step -eq 'Package') {
            Confirm-PixelShiftSource
            $CookFlag='-cook'
            $Cook=Join-Path $Work ($Round+'Cooked\Windows')
            if ($ReuseCook) {
                $Cook=(Resolve-Path -LiteralPath $ReuseCook).Path
                if (!(Test-Path -LiteralPath "$Cook\TPSGunsDemo\Metadata\DevelopmentAssetRegistry.bin")) {
                    throw 'No cooked registry to reuse.'
                }
                $CookFlag='-skipcook'
            }
            & "$Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Project" -noP4 -unattended -utf8output -target=LyraGame -platform=Win64 "-clientconfig=$Configuration" -skipbuild $CookFlag -map=/Game/Maps/L_PixelShift -pak -iostore -stage -nodebuginfo "-cookoutputdir=$Cook" "-stagingdirectory=$Archive\Staged" *> $Log
            if ($LASTEXITCODE -ne 0) {throw "Stage failed, see $Log"}
            Confirm-PixelShiftSource
            $Dir=(Resolve-Path -LiteralPath "$Archive\Staged\Windows").Path
            $Lines=foreach ($File in Get-ChildItem -LiteralPath $Dir -Recurse -File) {
                "$((Get-FileHash -LiteralPath $File.FullName).Hash)  $($File.FullName.Substring($Dir.Length+1))"
            }
            if ($Lines.Count -lt 1) {throw 'Empty stage.'}
            $Lines | Set-Content -LiteralPath "$Archive\Staged.sha256" -Encoding utf8
            Write-Output "Hashed $($Lines.Count) staged files."
            continue
        }
        if ($Shipping -and $Step -ne 'Game') {throw "Not a Shipping target: $Step"}
        $Started=(Get-Date).AddSeconds(-2)
        & "$PSScriptRoot\Build.ps1" -Step $Step -Configuration $Configuration *> $Log
        if ($LASTEXITCODE -ne 0) {throw "Failed $Step. Inspect $Log"}
        if ($TestReports.ContainsKey($Step)) {
            $Report=if ($Step -eq 'Test') { 'Automation' } else { 'Automation'+$Step }
            $Result=Get-Item -LiteralPath "$Work\$Report\index.json"
            if ($Result.LastWriteTime -lt $Started) {throw "Stale report: $Result"}
            Copy-Item -LiteralPath $Result.FullName -Destination "$Archive\$($TestReports[$Step]).json"
            foreach ($Table in $Tables[$Step]) {
                $Csv=Get-Item -LiteralPath "$Work\$Table.csv"
                if ($Csv.LastWriteTime -lt $Started) {throw "Stale table: $Csv"}
                Copy-Item -LiteralPath $Csv.FullName -Destination $Archive
            }
        }
        Get-Content -LiteralPath $Log -Tail 2
    }
}
finally { Pop-Location }
