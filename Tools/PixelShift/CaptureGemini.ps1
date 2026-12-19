[CmdletBinding()]
param(
    [string] $WindowsRoot,
    [ValidateRange(1,9998)][int] $Start=70,
    [ValidateRange(1,999999)][int] $Seed=740711,
    [ValidateSet(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,21,22,23,24,25,26)][int] $TideOpening=6,
    [ValidateSet('Coin','Shelf','ArtFalcon','ArtGemini','ArtTide','ArtFalconNear','ArtGeminiNear','ArtTideNear','ArtFree','ArtBox','Perk8','Perk9','Perk10')]
    [string[]] $Modes=@('Coin','Shelf')
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Out=Join-Path $Root 'Saved\PixelShift'
if (-not $WindowsRoot) {
    $WindowsRoot=if (Test-Path -LiteralPath (Join-Path $Root 'LyraGame.exe')) { $Root } else { Join-Path $Out 'Development\Windows' }
}
$Directory=(Resolve-Path -LiteralPath $WindowsRoot).Path
$FFmpeg=(Get-Command ffmpeg.exe -ErrorAction Stop).Source
[IO.Directory]::CreateDirectory($Out) | Out-Null
if ($Start+$Modes.Count -gt 10000) { throw 'The capture ID must be below 10000.' }
foreach ($Mode in $Modes) {
    $Id=$Start++
    $Folder=Join-Path $Directory ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
    $Log=Join-Path $Out "Film$Id.log"
    $Clip=Join-Path $Out "Film$Id-$Mode.mp4"
    if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Clip) -or (Test-Path -LiteralPath $Log)) { throw 'Choose an unused -Start.' }
    $PerkRun=$Mode.StartsWith('Perk')
    $Pass=if ($PerkRun) { 'Perk' } else { $Mode }
    $ArgsList=@('-RenderOffscreen','-windowed','-ResX=1600','-ResY=900','-ForceRes','-NoVSync','-deterministic','-fps=60',
        '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
        '-PixelFilm',"-PixelPass=$Pass","-abslog=""$Log""")
    if ($PerkRun) { $ArgsList+="-PixelTool=$([int]$Mode.Substring(4)-8)" }
    if ($Mode -eq 'Perk10') {
        $ArgsList+='-PixelEndless=2'
        if ($PSBoundParameters.ContainsKey('TideOpening')) { $ArgsList+="-PixelOpening=$TideOpening" }
    }
    Write-Output "Rendering $Mode as take $Id"
    $Proc=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Directory -ArgumentList $ArgsList -Wait
    $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
    $Reason=if ($Mode.StartsWith('Art')) { 'ART' } elseif ($Mode -eq 'Perk10') { 'ENDLESS' } elseif ($PerkRun) { '(?:WON|LOST)' } else { $Mode }
    if ($Proc.ExitCode -ne 0 -or $Text -match 'Fatal error:|: Error:|Ensure condition failed:' -or
        $Text -notmatch "PixelShift END $Reason " -or $Text -notmatch 'PixelShift FILM frames=(\d+)') {
        throw "Review $Log"
    }
    $Expected=[int]$Matches[1]
    if ($PerkRun) {
        $Need=if ($Mode -eq 'Perk10') { @('Opening','Choice','Upgrade','Platform','Machine','Final','Win','Endless') } else { @('Choice','Opening','Upgrade') }
        foreach ($Section in $Need) {
            if ($Text -notmatch "PixelShift SECTION frame=\d+ part=$Section ") { throw "Missing $Section in $Log" }
        }
        $Cue=@{'Perk8'='Staple';'Perk9'='Launch';'Perk10'='Puff'}[$Mode]
        if ($Mode -eq 'Perk10' -and ($Text -notmatch "PixelShift BEGIN seed=$Seed tool=2" -or
            $Text -notmatch 'PixelShift OPENING perk=\d+ tool=2' -or
            ($PSBoundParameters.ContainsKey('TideOpening') -and $Text -notmatch "PixelShift OPENING perk=$TideOpening tool=2") -or
            $Text -notmatch 'PixelShift SOUND frame=\d+ cue=Victory ' -or
            $Text -notmatch 'PixelShift ENDLESS_EXIT wave=2 .*boss=3')) {
            throw "Missing verified Tide campaign or victory audio in $Log"
        }
        if ($Text -notmatch "PixelShift SOUND frame=\d+ cue=$Cue " -or $Text -match 'PixelShift STATE=.*assist=1') {
            throw "Check original $Mode feedback and assist in $Log"
        }
    }
    if ($Reason -eq 'ART') {
        $Events=[regex]::Matches($Text,'PixelShift ART \w+ frame=(\d+) age=[\d.]+ event=(\w+) device=(\d+) who=(-?\d+) amount=([\d.]+) distance=([\d.]+)')
        $Timeline=foreach ($Event in $Events) {
            $G=$Event.Groups
            [PSCustomObject]@{ Mode=$Mode; Frame=[int]$G[1].Value; Event=$G[2].Value; Tool=$G[3].Value;
                Object=$G[4].Value; Amount=$G[5].Value; DistanceCm=$G[6].Value }
        }
        if ('cast' -notin $Timeline.Event) { throw "Missing cast in $Log." }
        if ($Mode -eq 'ArtBox') {
            $Openings=@($Timeline | Where-Object Event -eq 'open')
            $Broken=@($Timeline | Where-Object Event -eq 'crate' | ForEach-Object { $_.Object })
            if (!@($Openings | Where-Object { $_.Object -in $Broken }).Count -or
                $Text -notmatch 'event=open [^\r\n]* supply=(?:hp|shield|blast|pulse) waveNo=(?:[2-9]|[1-9]\d+)\b') {
                throw "No direct hit and opening after the supply-free first wave in $Log."
            }
        } elseif ($Mode.StartsWith('ArtTide')) {
            if ('filled' -notin $Timeline.Event -or
                ('hit' -notin $Timeline.Event -and 'core' -notin $Timeline.Event)) { throw "Check vortex in $Log" }
        } elseif ($Mode -ne 'ArtFree') {
            if ('hit' -notin $Timeline.Event -and 'core' -notin $Timeline.Event) { throw "No direct hit in $Log" }
            foreach ($EventName in 'filled') {
                if ($EventName -notin $Timeline.Event) { throw "Missing $EventName in $Log." }
            }
        }
        $LegacyCsv=@{}
        if ($PSVersionTable.PSVersion.Major -lt 6) { $LegacyCsv.NoTypeInformation=$true }
        $Timeline | Export-Csv (Join-Path $Out "Film$Id.csv") -Encoding utf8 @LegacyCsv
        $Timeline | Format-Table
    }
    $Files=@(Get-ChildItem -LiteralPath $Folder -Filter 'film_*.png' -File | Sort-Object Name)
    if ($Expected -lt 60 -or $Files.Count -ne $Expected) { throw "Expected $Expected frames in $Folder, found $($Files.Count)" }
    for ($Index=0; $Index -lt $Expected; $Index++) {
        if ($Files[$Index].Name -ne ('film_{0:D4}.png' -f $Index)) { throw "Missing frame $Index of $Mode" }
    }
    & $FFmpeg -nostdin -loglevel error -n -framerate 60 -start_number 0 -i (Join-Path $Folder 'film_%04d.png') -an -c:v libx264 -threads 5 -crf 15 -pix_fmt yuv420p -movflags +faststart $Clip
    if ($LASTEXITCODE -ne 0) { throw "Encoding failed for $Clip" }
    & $FFmpeg -nostdin -v error -xerror -i $Clip -f null -
    if ($LASTEXITCODE -ne 0) { throw "Decode failed for $Clip" }
    Write-Output "$Clip -- $Expected frames, 60 FPS, no audio"
}
