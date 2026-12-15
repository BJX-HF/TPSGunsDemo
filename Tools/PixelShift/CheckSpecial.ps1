[CmdletBinding()]
param(
    [string] $WindowsRoot,
    [ValidateRange(1,9994)][int] $Start=180,
    [ValidateRange(1,999999)][int] $Seed=740711,
    [ValidateRange(720,2160)][int] $Height=900,
    [ValidateSet(8,9,10)][int[]] $Cards=@(8,9,10),
    [switch] $SpecialOnly,
    [switch] $NoPhotos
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
$First=@{}
$Record=Join-Path $Out "PerkResults$Start.csv"
if (Test-Path -LiteralPath $Record) { throw 'Choose an unused start for these runs.' }
$Id=$Start
$Runs=if ($SpecialOnly) { @('personal') } else { @('personal','common') }
foreach ($Run in $Runs) {
    foreach ($Card in $Cards) {
        $Folder=Join-Path $Directory ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
        $Log=Join-Path $Out "Perk$Id.log"
        if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Id" }
        $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
            '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
            '-PixelPass=Perk',"-PixelPerk=$Card","-abslog=""$Log""")
        if ($Run -eq 'common') { $Options+='-PixelCommon' }
        if ($NoPhotos) { $Options+='-NoPhotos' }
        Write-Output "Starting $Id $Run, equipment $($Card-8)"
        $Process=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Directory -ArgumentList $Options -Wait
        $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
        $End=[regex]::Match($Text,'PixelShift END (WON|LOST) zone=(\d+) play=([\d.]+) hp=([\d.]+) score=(\d+).*?hitsTaken=(\d+)')
        $Stats=[regex]::Match($Text,'PixelShift SPECIAL perk=(-?\d+) first=([\d.]+)')
        $Use=[regex]::Match($Text,'PixelShift END .*? F=(\d+)/(\d+)/(\d+)')
        $Reload=[regex]::Match($Text,'PixelShift RELOADS filled=(\d+) cancelled=(\d+)')
        $Direct=[regex]::Match($Text,'PixelShift DIRECT split=(\d+) heavy=(\d+) turns=(\d+) guided=(\d+) pierce=(\d+) bounce=(\d+) extra=(\d+) pierceDamage=([\d.]+) bounceDamage=([\d.]+) extraDamage=([\d.]+)')
        $Draft=[regex]::Match($Text,'PixelShift OPENING perk=(\d+) tool=(\d+)')
        $Campaign=[regex]::Match($Text,'PixelShift CAMPAIGN tool=(\d+) bosses=(\d+) endless=0 owned=(\d+) vortex=(\d+) ticks=(\d+) water=(\S+) storms=(\d+) extended=(\S+) slow=(\d+) arc=(\d+) electric=(\S+) burst=(\d+) splash=(\S+) blocks=(\d+)')
        $Choices=[regex]::Matches($Text,'PixelShift ENTER zone=(\d+) perk=(\d+) rush=0')
        if ($Process.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or
            $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1' -or
            -not ($End.Success -and $Direct.Success -and $Draft.Success -and $Stats.Success -and $Reload.Success -and $Use.Success -and $Campaign.Success) -or $Choices.Count -lt 2 -or
            $Text -notmatch "PixelShift BEGIN seed=$Seed tool=$($Card-8)" -or
            $Text -notmatch 'PixelShift CARDS page=personal tickets=1' -or $Text -notmatch 'PixelShift CARDS page=common tickets=1') {
            throw "Inspect $Log for the completed input path, menus and assistance settings."
        }
        $List=@($Choices | ForEach-Object { [int]$_.Groups[2].Value })
        $Perk=[int]$Stats.Groups[1].Value
        $Effects=if ($Card -eq 10) { [int]$Campaign.Groups[7].Value } else { [int]$Direct.Groups[$Card-3].Value }
        $Bonus=if ($Card -eq 10) { [double]$Campaign.Groups[8].Value } else { [double]$Direct.Groups[$Card].Value }
        if ($Bonus -lt 0 -or ($Run -eq 'common' -and $Bonus -ne 0) -or
            [double]$Campaign.Groups[8].Value -gt [double]$Campaign.Groups[6].Value -or ($Card -ne 10 -and [int]$Campaign.Groups[9].Value -ne 0)) { throw "Invalid attribution in $Log" }
        $FirstPick=[int]$Draft.Groups[1].Value
        if ($FirstPick -ne @(6,5,7)[$Card-8] -or [int]$Direct.Groups[$FirstPick-4].Value -le 0) { throw "Missing direct opening effect in $Log" }
        if ($End.Groups[1].Value -eq 'WON' -and ($Choices.Count -ne 14 -or $Campaign.Groups[2].Value -ne '3')) { throw "Incomplete win in $Log" }
        $Fired=1..3 | ForEach-Object { [int]$Use.Groups[$_].Value }
        if ($Fired[$Card-8] -le 0 -or ($Fired | Measure-Object -Sum).Sum -ne $Fired[$Card-8]) {
            throw "An unintended switch invalidated the comparison in $Log."
        }
        $Opening=$Stats.Groups[2].Value
        if ($Run -eq 'personal') {
            if ($Perk -ne $Card -or $List[1] -ne $Card -or @($List | Where-Object { $_ -in 8,9,10 }).Count -ne 1) {
                throw "Expected exactly one equipment card $Card in $Log"
            }
            if ($Effects -eq 0) { Write-Warning "No bonus in $Log. Review this route before using it as a positive sample." }
            $First[$Card]=@{seconds=$Opening;cards=$List}
        } else {
            if ($Perk -ne -1 -or $List[0] -ne $First[$Card].cards[0] -or $Effects -ne 0 -or $First[$Card].seconds -ne $Opening) {
                throw "Unmatched controls in $Log"
            }
        }
        if (-not $NoPhotos) {
            $Required=@('30_opening','31_offer','35_personal','36_back')
            if ($Run -eq 'personal' -and $Choices.Count -gt 2) { $Required+='37_owned' }
            if ($Effects -gt 0) { $Required+='71_bonus' }
            foreach ($Key in $Required) {
                if (-not (Test-Path -LiteralPath (Join-Path $Folder "$Key.png"))) { throw "Missing $Key in $Folder" }
            }
        }
        $Row=[PSCustomObject]@{set=$Id;seed=$Seed;device=$Card-8;run=$Run;cards=$List -join '/';outcome=$End.Groups[1].Value;
            zone=$End.Groups[2].Value;first=$Opening;seconds=$End.Groups[3].Value;health=$End.Groups[4].Value;
            score=$End.Groups[5].Value;hurt=$End.Groups[6].Value;
            filled=$Reload.Groups[1].Value;cancelled=$Reload.Groups[2].Value;
            opening=$FirstPick;effects=$Effects;bonus=$Bonus;casts=$Fired[$Card-8];
            split=$Direct.Groups[1].Value;heavy=$Direct.Groups[2].Value;turns=$Direct.Groups[3].Value;
            guided=$Direct.Groups[4].Value;pierce=$Direct.Groups[5].Value;bounce=$Direct.Groups[6].Value;
            secondary=$Direct.Groups[7].Value;secondaryDamage=$Direct.Groups[10].Value;
            bosses=$Campaign.Groups[2].Value;owned=$Campaign.Groups[3].Value;vortex=$Campaign.Groups[4].Value;
            ticks=$Campaign.Groups[5].Value;water=$Campaign.Groups[6].Value;storms=$Campaign.Groups[7].Value;
            extended=$Campaign.Groups[8].Value;slow=$Campaign.Groups[9].Value;arc=$Campaign.Groups[10].Value;
            burst=$Campaign.Groups[12].Value;blocks=$Campaign.Groups[14].Value}
        $LegacyCsv=@{}
        if ($PSVersionTable.PSVersion.Major -lt 6) { $LegacyCsv.NoTypeInformation=$true }
        $Row | Export-Csv -LiteralPath $Record -Append -Encoding UTF8 @LegacyCsv
        $Row | Format-Table set,device,run,cards,outcome,seconds,filled,effects,bonus
        $Id++
    }
}
Write-Output "Gameplay comparisons saved to $Record"
