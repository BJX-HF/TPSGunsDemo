#requires -Version 5.1
<#
.SYNOPSIS
Launch a local PixelShift showcase in the UE 5.9 development editor.
.EXAMPLE
.\Showcase.ps1 -Scene Front -PlanOnly
.EXAMPLE
.\Showcase.ps1 -Scene GeminiBank -Out 'D:\Captures\Take 01' -Fps 30
.EXAMPLE
.\Showcase.ps1 -Scene TideBoss -Interactive
.EXAMPLE
.\Showcase.ps1 -Scene FalconArc -Interactive -Live -Fps 60
.DESCRIPTION
Every launch uses a new output directory and an empty UserDir. Offline
recording logs the audio timeline without playing it through the speakers.
Interactive mode uses manual input. Add -Live for real-time recording of
one of the six combat scenes at 60 fps. Live ignores -Seconds. Use F8,
pause with Esc/P, or exit to finish. Close the game manually after saving.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Front','Draft','FalconArc','GeminiBank','TideSeek','FalconPierce','GeminiArc','TideBoss')]
    [string]$Scene,
    [ValidateRange(1,999999)][int]$Seed=740711,
    [ValidateRange(1,90)][int]$Seconds,
    [ValidateNotNullOrEmpty()][string]$Out,
    [ValidateRange(1,16384)][int]$Width=1920,
    [ValidateRange(1,16384)][int]$Height=1080,
    [ValidateSet(30,60)][int]$Fps=60,
    [ValidateRange(0.6,1.4)][double]$Turn=1,
    [ValidateRange(0.6,1.4)][double]$Stride=1,
    [ValidateRange(0.6,1.4)][double]$Burst=1,
    [ValidateSet(-1,0,1)][int]$Side=0,
    [switch]$Interactive,
    [switch]$Live,
    [switch]$NoSound,
    [switch]$PlanOnly
)
$ErrorActionPreference='Stop'
$SceneIds=@{Front=0; Draft=1; FalconArc=2; GeminiBank=3; TideSeek=4; FalconPierce=5; GeminiArc=6; TideBoss=7}
if ($Live) {
    if (!$Interactive) { throw '-Live requires -Interactive.' }
    if ($SceneIds[$Scene] -lt 2) { throw '-Live requires a combat scene.' }
    if ($NoSound) { throw '-Live requires game audio. Remove -NoSound.' }
    if ($Fps -ne 60) { throw '-Live supports 60 fps only.' }
    foreach ($Option in 'Turn','Stride','Burst','Side') {
        if ($PSBoundParameters.ContainsKey($Option)) { throw "-$Option cannot be used with -Live." }
    }
    # PowerShell accepts mixed case; pass the exact scene name to the recorder.
    $Scene=$SceneIds.Keys | Where-Object { $_ -eq $Scene }
}
if (!$PSBoundParameters.ContainsKey('Seconds')) {
    $Seconds=switch ($Scene) { 'Front' {31} 'Draft' {8} default {10} }
}
$Count=$Seconds*$Fps
$Root=(Resolve-Path -LiteralPath "$PSScriptRoot\..\..").ProviderPath
$Project=Join-Path $Root 'TPSGunsDemo.uproject'
$Engine='E:\UE_5.9\Engine'
$Editor=Join-Path $Engine 'Binaries\Win64\UnrealEditor.exe'
$VersionFile=Join-Path $Engine 'Build\Build.version'
foreach ($File in $Project,$Editor,$VersionFile) {
    if (!(Test-Path -LiteralPath $File -PathType Leaf)) { throw "Missing required file: $File" }
}
$Version=Get-Content -LiteralPath $VersionFile -Raw -Encoding UTF8 | ConvertFrom-Json
if ($Version.MajorVersion -ne 5 -or $Version.MinorVersion -ne 9 -or
    $Version.PatchVersion -ne 0 -or $Version.Changelist -ne 60738873) {
    throw 'Expected UE 5.9.0 Preview 2, CL 60738873.'
}

if (!$PSBoundParameters.ContainsKey('Out')) {
    $Id='{0}_{1}_{2}' -f $Scene,(Get-Date -Format 'yyyyMMdd_HHmmss'),[guid]::NewGuid().ToString('N')
    $Parent=if ($Live) { 'Saved\PixelShift\Promotion\Live' } else { 'Saved\PixelShift\Showcase' }
    $Out=Join-Path $Root "$Parent\$Id"
}
# Resolve relative names against the caller's location, without creating files.
# Avoid ambiguous Windows filenames, wildcards and embedded UE command switches.
if ([string]::IsNullOrWhiteSpace($Out) -or $Out -match '[\x00-\x1f"<>|*?=\[\]]|[\s\\/]-[a-z]') {
    throw 'Specify a fresh local output folder with a plain Windows path.'
}
$Folder=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
if ($Folder -notmatch '^[a-z]:\\' -or $Folder.Substring(2).Contains(':') -or
    $Folder -match '([. ](\\|$)|\\(con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|\\|$))') {
    throw "Invalid output directory: $Folder"
}
if (Test-Path -LiteralPath $Folder) { throw "Output already exists: $Folder" }
$Frames=Join-Path $Folder 'Frames'
$UserDir=Join-Path $Folder 'UserDir'
$Log=Join-Path $Folder 'Run.log'
$Culture=[Globalization.CultureInfo]::InvariantCulture
$Options=@(
    ('"{0}"' -f $Project),'/Game/Maps/L_PixelShift','-game','-NoLiveCoding',('-UserDir="{0}"' -f $UserDir),('-abslog="{0}"' -f $Log),
    '-windowed','-ForceRes',"-ResX=$Width","-ResY=$Height",'-nosplash',
    "-PixelShowcase=$($SceneIds[$Scene])","-PixelSeed=$Seed",('-ShowcaseDir="{0}"' -f $Frames),
    "-ShowcaseFPS=$Fps"
)
if ($Live) {
    $Options+='-ShowcaseLive'
} else {
    $Options+=@("-ShowcaseFrames=$Count","-ShowcaseTurn=$($Turn.ToString($Culture))",
        "-ShowcaseStride=$($Stride.ToString($Culture))","-ShowcaseBurst=$($Burst.ToString($Culture))","-ShowcaseSide=$Side")
}
if (!$Interactive) {
    $Options+=@('-ShowcaseRecord','-RenderOffscreen','-unattended','-nopause','-NoCrashDialog','-NoVSync','-deterministic',"-fps=$Fps")
}
if (!$Interactive -or $NoSound) { $Options+='-NoSound' }
if ($PlanOnly) {
    Write-Output ('"{0}" {1}' -f $Editor,($Options -join ' '))
    return
}
if ($Live) {
    $Recorder=Join-Path $PSScriptRoot 'live_recorder.py'
    if (!(Test-Path -LiteralPath $Recorder -PathType Leaf)) { throw "Missing recorder: $Recorder" }
    foreach ($Tool in 'ffmpeg.exe','ffprobe.exe','python.exe') {
        $Command=Get-Command -Name $Tool -CommandType Application -ErrorAction Stop | Select-Object -First 1
        if ($Tool -eq 'python.exe') { $Python=$Command.Source }
    }
}

# No -Force: even a concurrent launch with the same -Out must fail closed.
foreach ($Path in $Folder,$Frames,$UserDir) {
    New-Item -ItemType Directory -Path $Path -ErrorAction Stop | Out-Null
}
Write-Output "Showcase $Scene  seed=$Seed  output=$Folder"
$Launch=@{FilePath=$Editor; WorkingDirectory=$Root; ArgumentList=$Options; PassThru=$true}
if (!$Interactive) { $Launch.WindowStyle='Hidden' }
$Game=$null
try {
    $Game=Start-Process @Launch
    if ($Live) {
        # Hold the process handle for this launch. Never search for a player window by name.
        $null=$Game.Handle
        $RecorderArgs=@('-B','-X','utf8',$Recorder,'--pid',$Game.Id,'--dir',$Folder,'--scene',$Scene,
            '--seed',$Seed,'--width',$Width,'--height',$Height,'--fps',$Fps)
        & $Python @RecorderArgs
        if ($LASTEXITCODE -ne 0) { throw "Live recorder exited with $LASTEXITCODE. Inspect $Folder" }
        foreach ($Name in 'Live.mkv','Live.json','Live.log') {
            $Result=Join-Path $Folder $Name
            if (!(Test-Path -LiteralPath $Result -PathType Leaf) -or (Get-Item -LiteralPath $Result).Length -eq 0) {
                throw "Missing or empty recording output: $Result"
            }
        }
        Write-Output "Saved $Folder\Live.mkv. Close the game window when ready."
    }
    $Game.WaitForExit()
    if ($Game.ExitCode -ne 0) { throw "Editor exited with $($Game.ExitCode). Inspect $Log" }
} catch {
    if ($Live) {
        $Marker=Join-Path $Folder 'Live.failed'
        if (!(Test-Path -LiteralPath $Marker)) {
            $Message=[Text.Encoding]::ASCII.GetBytes('Live launch or capture failed. Check Run.log and Live.log.')
            $File=[IO.File]::Open($Marker,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
            try { $File.Write($Message,0,$Message.Length) } finally { $File.Dispose() }
        }
    }
    throw
} finally {
    if ($null -ne $Game) { $Game.Dispose() }
}
if ($Interactive) { return }

$Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
if ($Text -match 'Fatal error:|Ensure condition failed:' -or
    $Text -notmatch "PixelShift SHOWCASE_END frames=$Count\b" -or $Text -notmatch 'PixelShift MUSIC\b') {
    throw "Incomplete capture or missing music timeline. Inspect $Log"
}
if ($Text -notmatch 'PixelShift SOUND\b') { Write-Warning "No sound cues in this clip. Inspect $Log" }

# Check every frame's PNG signature, IHDR size and IEND without decoding pixels.
$Actual=@(Get-ChildItem -LiteralPath $Frames -File -Filter '*.png').Count
if ($Actual -ne $Count) { throw "Expected $Count PNGs, found $Actual in $Frames" }
for ($Index=0; $Index -lt $Count; ++$Index) {
    $Path=Join-Path $Frames ('film_{0:D6}.png' -f $Index)
    $Reader=[IO.BinaryReader]::new([IO.File]::OpenRead($Path))
    try {
        $Header=[BitConverter]::ToString($Reader.ReadBytes(16))
        $W=[Net.IPAddress]::NetworkToHostOrder($Reader.ReadInt32())
        $H=[Net.IPAddress]::NetworkToHostOrder($Reader.ReadInt32())
        $null=$Reader.BaseStream.Seek(-12,[IO.SeekOrigin]::End)
        $End=[BitConverter]::ToString($Reader.ReadBytes(12))
        if ($Header -ne '89-50-4E-47-0D-0A-1A-0A-00-00-00-0D-49-48-44-52' -or
            $W -ne $Width -or $H -ne $Height -or $End -ne '00-00-00-00-49-45-4E-44-AE-42-60-82') {
            throw "Invalid PNG or unexpected dimensions ($W x $H): $Path"
        }
    } finally { $Reader.Dispose() }
}
Write-Output "Verified $Count frames ($Width x $Height, $Fps fps) in $Frames. Audio timeline: $Log"
