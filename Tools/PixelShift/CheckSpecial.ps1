[CmdletBinding()]
param(
    [string] $WindowsRoot,
    [ValidateRange(1,9994)][int] $Start=180,
    [ValidateRange(1,999999)][int] $Seed=740711,
    [ValidateRange(720,2160)][int] $Height=900,
    # Legacy selectors for the three lobby weapons, never used as card IDs.
    [Alias('Cards')][ValidateSet(8,9,10)][int[]] $Weapons=@(8,9,10),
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
# Same seed, same weapon, two real opening choices. Only the first
# four enemies are shared before the runs diverge.
$Deal=$null
$First=@{}
$Record=Join-Path $Out "PerkResults$Start.csv"
if (Test-Path -LiteralPath $Record) { throw 'Choose an unused start for these runs.' }
$Id=$Start
$Runs=if ($SpecialOnly) { @('third') } else { @('third','second') }
foreach ($Run in $Runs) {
    foreach ($Weapon in $Weapons) {
        $Tool=$Weapon-8
        $Slot=if ($Run -eq 'third') { 2 } else { 1 }
        $Folder=Join-Path $Directory ('TPSGunsDemo\Saved\PixelShift\Pilot_{0:D2}' -f $Id)
        $Log=Join-Path $Out "Perk$Id.log"
        if ((Test-Path -LiteralPath $Folder) -or (Test-Path -LiteralPath $Log)) { throw "Existing run $Id" }
        $Options=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-ForceRes','-NoVSync','-deterministic','-fps=60',
            '-unattended','-nosplash','-nopause','-NoCrashDialog',"-PixelSeed=$Seed","-PixelSet=$Id",'-PixelPilot',
            '-PixelPass=Perk',"-PixelTool=$Tool","-PixelOpeningSlot=$Slot","-abslog=""$Log""")
        if ($NoPhotos) { $Options+='-NoPhotos' }
        Write-Output "Starting $Id $Run, tool=$Tool openingSlot=$Slot"
        $Process=& (Join-Path $PSScriptRoot 'Start-ValidationGame.ps1') -WindowsRoot $Directory -ArgumentList $Options -Wait
        $Text=Get-Content -Raw -Encoding UTF8 -LiteralPath $Log
        $End=[regex]::Match($Text,'PixelShift END (WON|LOST) zone=(\d+) play=([\d.]+) hp=([\d.]+) score=(\d+).*?hitsTaken=(\d+)')
        $Stats=[regex]::Match($Text,'PixelShift CHAINS pierce=(\d+) bounce=(\d+) first=([\d.]+)')
        $Use=[regex]::Match($Text,'PixelShift END .*? F=(\d+)/(\d+)/(\d+)')
        $Reload=[regex]::Match($Text,'PixelShift RELOADS filled=(\d+) cancelled=(\d+)')
        $Direct=[regex]::Match($Text,'PixelShift DIRECT split=(\d+) heavy=(\d+) turns=(\d+) guided=(\d+) pierce=(\d+) bounce=(\d+) extra=(\d+) pierceDamage=([\d.]+) bounceDamage=([\d.]+) extraDamage=([\d.]+)')
        $Draft=[regex]::Match($Text,'PixelShift OPENING perk=(\d+) tool=(\d+)')
        $Campaign=[regex]::Match($Text,'PixelShift CAMPAIGN tool=(\d+) bosses=(\d+) endless=0 owned=(\d+) vortex=(\d+) ticks=(\d+) water=(\S+) slow=(\d+) arc=(\d+) electric=(\S+) burst=(\d+) splash=(\S+) blocks=(\d+)')
        # Includes both choices after a boss, including the last boss before Victory.
        $Choices=[regex]::Matches($Text,'PixelShift DRAFT after=(\d+) available=\d+/\d+/\d+ selected=(\d+) ')
        $StartDraft=[regex]::Match($Text,'PixelShift OPENING_SLOT requested=(\d+) actual=(\d+) seed=(\d+) slot=(\d+) available=(\d+/\d+/\d+)')
        if (!$StartDraft.Success) {throw "No first offer in $Log"}
        $Page=$StartDraft.Groups[5].Value
        if (!$Deal) { $Deal=$Page }
        $Card=[int]($Page -split '/')[$Slot]
        if ($Process.ExitCode -ne 0 -or $Text -notmatch 'Log file closed' -or
            $Text -match 'Fatal error:|: Error:|Ensure condition failed:|PixelShift STATE=.*assist=1' -or
            !$End.Success -or !$Stats.Success -or !$Use.Success -or !$Reload.Success -or !$Direct.Success -or
            !$Draft.Success -or !$Campaign.Success -or $Page -ne $Deal -or [int]$StartDraft.Groups[4].Value -ne $Slot -or
            $Text -notmatch "PixelShift BEGIN seed=$Seed tool=$Tool\b" -or
            [int]$Draft.Groups[1].Value -ne $Card -or [int]$Draft.Groups[2].Value -ne $Tool -or
            $Text -notmatch "PixelShift OPENING_SLOT requested=$Card actual=$Card seed=$Seed\b") {
            throw "Inspect $Log for the input path and actual selected card."
        }
        $List=@($Choices | ForEach-Object { [int]$_.Groups[2].Value })
        $FirstPick=[int]$Draft.Groups[1].Value
        $Pierce=[int]$Stats.Groups[1].Value
        $Bounce=[int]$Stats.Groups[2].Value
        if ($Pierce -gt 5 -or $Bounce -gt 5 -or
            $Pierce -ne @(@($FirstPick)+$List | Where-Object { $_ -eq 8 }).Count -or
            $Bounce -ne @(@($FirstPick)+$List | Where-Object { $_ -eq 9 }).Count -or
            ($Tool -ne 2 -and [int]$Campaign.Groups[7].Value -ne 0)) { throw "Invalid rank or slow in $Log" }
        $Effects=[int]$Direct.Groups[5].Value+[int]$Direct.Groups[6].Value
        $Bonus=[double]$Direct.Groups[8].Value+[double]$Direct.Groups[9].Value
        if (($Pierce -eq 0 -and [int]$Direct.Groups[5].Value) -or ($Bounce -eq 0 -and [int]$Direct.Groups[6].Value) -or
            ($Effects -eq 0 -and $Bonus -ne 0)) { throw "Unowned effect in $Log" }
        if ($End.Groups[1].Value -eq 'WON' -and ($Choices.Count -ne 18 -or $Campaign.Groups[2].Value -ne '3')) { throw "Incomplete win in $Log" }
        $Fired=1..3 | ForEach-Object { [int]$Use.Groups[$_].Value }
        if ($Fired[$Tool] -le 0 -or ($Fired | Measure-Object -Sum).Sum -ne $Fired[$Tool]) { throw "Unintended switch in $Log." }
        if ($Run -eq 'third') { $First[$Tool]=$StartDraft.Groups[3].Value }
        elseif ($First[$Tool] -ne $StartDraft.Groups[3].Value) { throw "Unmatched seeds in $Log" }
        if (-not $NoPhotos) {
            $Required=@('30_opening')
            if ($Effects -gt 0) { $Required+='71_bonus' }
            foreach ($Key in $Required) {
                if (-not (Test-Path -LiteralPath (Join-Path $Folder "$Key.png"))) { throw "Missing $Key in $Folder" }
            }
        }
        $Row=[PSCustomObject]@{set=$Id;seed=$Seed;device=$Tool;run=$Run;cards=$List -join '/';outcome=$End.Groups[1].Value;
            zone=$End.Groups[2].Value;first=$Stats.Groups[3].Value;seconds=$End.Groups[3].Value;health=$End.Groups[4].Value;
            score=$End.Groups[5].Value;hurt=$End.Groups[6].Value;
            filled=$Reload.Groups[1].Value;cancelled=$Reload.Groups[2].Value;
            opening=$FirstPick;effects=$Effects;bonus=$Bonus;casts=$Fired[$Tool];
            split=$Direct.Groups[1].Value;heavy=$Direct.Groups[2].Value;turns=$Direct.Groups[3].Value;
            guided=$Direct.Groups[4].Value;pierce=$Direct.Groups[5].Value;bounce=$Direct.Groups[6].Value;
            secondary=$Direct.Groups[7].Value;secondaryDamage=$Direct.Groups[10].Value;
            bosses=$Campaign.Groups[2].Value;owned=$Campaign.Groups[3].Value;vortex=$Campaign.Groups[4].Value;
            ticks=$Campaign.Groups[5].Value;water=$Campaign.Groups[6].Value;
            pierce_rank=$Pierce;bounce_rank=$Bounce;slow=$Campaign.Groups[7].Value;arc=$Campaign.Groups[8].Value;
            burst=$Campaign.Groups[10].Value;blocks=$Campaign.Groups[12].Value}
        $LegacyCsv=@{}
        if ($PSVersionTable.PSVersion.Major -lt 6) { $LegacyCsv.NoTypeInformation=$true }
        $Row | Export-Csv -LiteralPath $Record -Append -Encoding UTF8 @LegacyCsv
        $Row | Format-Table set,device,run,cards,outcome,seconds,filled,effects,bonus
        $Id++
    }
}
Write-Output "Gameplay comparisons saved to $Record"
