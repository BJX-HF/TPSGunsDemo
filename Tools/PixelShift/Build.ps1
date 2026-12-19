[CmdletBinding()]
param(
    [ValidateSet('Editor','Art','Import','Test','Validation','Special','Lineup','Dispatch','Game','Package','All')][string]$Step='Editor',
    [ValidateSet('Shipping','Development')][string]$Configuration='Shipping'
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$Engine='E:\UE_5.9\Engine'
$Project=Join-Path $Root 'TPSGunsDemo.uproject'
$Build=Join-Path $Engine 'Build\BatchFiles\Build.bat'
$Editor=Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$Out=Join-Path $Root 'Saved\PixelShift'
$Version=Get-Content -Raw -LiteralPath (Join-Path $Engine 'Build\Build.version') | ConvertFrom-Json
if ($Version.MajorVersion -ne 5 -or $Version.MinorVersion -ne 9 -or $Version.Changelist -ne 60738873) {
    throw 'Expected UE 5.9.0 Preview 2, changelist 60738873.'
}
[IO.Directory]::CreateDirectory($Out) | Out-Null
function Assert-PixelShiftStep ([string]$Label) {
    if ($LASTEXITCODE -ne 0) { throw "$Label exited with code $LASTEXITCODE" }
}
Push-Location -LiteralPath $Root
try {
    if ($Step -in 'Editor','All') {
        & $Build LyraEditor Win64 Development "-Project=$Project" -WaitMutex -NoHotReloadFromIDE -MaxParallelActions=5
        Assert-PixelShiftStep 'LyraEditor'
    }
    if ($Step -in 'Art','All') {
        foreach ($Asset in 'port_art','mascot_art','signal_art','crew_art','boss_fx_art') {
            & 'D:\Blender\blender.exe' --background --factory-startup --python-exit-code 1 --python (Join-Path $PSScriptRoot "$Asset.py")
            Assert-PixelShiftStep $Asset
        }
        & 'D:\Blender\blender.exe' --background (Join-Path $Root 'SourceArt\PixelShift\Cast.blend') --python-exit-code 1 --python (Join-Path $PSScriptRoot 'audit_cast.py')
        Assert-PixelShiftStep 'Cast side panels, mesh and export'
        & 'D:\Blender\blender.exe' --background (Join-Path $Root 'SourceArt\PixelShift\Signals.blend') --python-exit-code 1 --python (Join-Path $PSScriptRoot 'audit_signals.py') -- plate
        Assert-PixelShiftStep 'Effect motifs, mesh, export and framing'
        & 'D:\Blender\blender.exe' --background (Join-Path $Root 'SourceArt\PixelShift\Crew.blend') --python-exit-code 1 --python (Join-Path $PSScriptRoot 'audit_crew.py')
        Assert-PixelShiftStep 'Enemy and ally models, pivots and export'
        & 'D:\Blender\blender.exe' --background --factory-startup --disable-autoexec (Join-Path $Root 'SourceArt\PixelShift\BossFX.blend') --python-exit-code 1 --python (Join-Path $PSScriptRoot 'audit_boss_fx.py')
        Assert-PixelShiftStep 'Boss attack models, pivots and export'
        python -X utf8 -B (Join-Path $PSScriptRoot 'audit_act.py')
        Assert-PixelShiftStep 'Campaign layouts and scenery'
        python (Join-Path $PSScriptRoot 'sound.py')
        Assert-PixelShiftStep 'sound'
        python (Join-Path $PSScriptRoot 'sound.py') --check
        Assert-PixelShiftStep 'Sound validation'
    }
    if ($Step -in 'Import','All') {
        & $Editor $Project -run=PixelShiftImport -NoP4 -nullrhi -NoAsyncLoadingThread -unattended -nopause -nosound -nosplash -culture=en "-abslog=$Out\Import.log"
        Assert-PixelShiftStep 'PixelShiftImport'
    }
    # Keep automation in UE 5.9 on the synchronous loader. Some preview
    # editor launches failed while reconstructing the pre-existing Lyra
    # Niagara graph NS_ImactSparksCharacter before the tests had started.
    # This only affects headless checks, never the game, cook or stage.
    if ($Step -in 'Test','All') {
        & $Editor $Project -NoP4 -nullrhi -NoAsyncLoadingThread -unattended -nopause -nosound -nosplash -culture=en "-ExecCmds=Automation RunTests Lyra.Recoil+PixelShift" "-TestExit=Automation Test Queue Empty" "-ReportExportPath=$Out\Automation" "-abslog=$Out\Test.log"
        Assert-PixelShiftStep 'Automation'
        $Result=Get-Content -Raw -LiteralPath "$Out\Automation\index.json" | ConvertFrom-Json
        $ShiftPassed=@($Result.tests | Where-Object { $_.fullTestPath -like 'PixelShift.*' -and $_.state -eq 'Success' }).Count
        $OriginalPassed=@($Result.tests | Where-Object { $_.fullTestPath -like 'Lyra.Recoil.*' -and $_.state -eq 'Success' }).Count
        $DirectPassed=@($Result.tests | Where-Object { $_.fullTestPath -like 'PixelShift.Direct.*' -and $_.state -eq 'Success' }).Count
        if ($Result.failed -ne 0 -or $Result.succeededWithWarnings -ne 0 -or $ShiftPassed -lt 78 -or $OriginalPassed -lt 94 -or $DirectPassed -lt 22) {
            throw "Incomplete automation run. PixelShift=$ShiftPassed, Lyra.Recoil=$OriginalPassed"
        }
        foreach ($Name in 'Gear.RunWeaponLock','Rules.CampaignAndEndless','Rules.EndlessScaling',
                'Direct.VortexPrecision','Direct.VortexCover','Direct.VortexIndependentTicks','Direct.VortexCoreAndSlow',
                'Direct.GuidedVortex','Direct.VortexHold','Gear.VortexCadence','Gear.VortexReloadWindow',
                'Gear.ReloadOnly','Gear.ImmediateReload','Express.RedBeeFirst','Direct.GeminiBounce',
                'Direct.FalconPierce','Pressure.EarlyRoomLedger','Automation.CargoSight',
                'Direct.VortexArrival','Direct.VortexRim','Direct.VortexGuidedCore','Direct.VortexFeedback',
                'Direct.VortexBrake','Pressure.AttackWindows','Pressure.CrabPursuit','Pressure.ExplosionOrigin',
                'Direct.OpeningDamage','Direct.VortexScreen','Automation.ImpactMotion','Balance.VortexEdge',
                'Feedback.DamageReadout','Feedback.DamageLayout','Feedback.ContactView','Feedback.DigitColors','Feedback.HitLabelLifetime',
                'Feedback.SupplyAndRanks','Feedback.DenseInventory','Feedback.DraftReadouts','Feedback.LowFootprints','Feedback.NoticeLayout','Feedback.ExpandedMagazine','Feedback.DropPresentation','Balance.BuildRoutes','Balance.SupplyPairs',
                'Feedback.GeminiFootprint','Direct.GeminiRadius','Direct.GeminiSplashSnapshot','Direct.GeminiPierceSplash',
                'Direct.GeminiArmSplash','Direct.CargoPassage','Direct.CargoFront','Direct.CargoRim','Direct.CargoLinks',
                'Feedback.SupplyBindings','Feedback.TacticalSupply','Feedback.DashBinding','Rules.SupplyShortWave','Rules.SupplyEndless',
                'Rules.SupplyPlacement','Rules.TacticalContact','Rules.TacticalBlast','Rules.TacticalPulse','Rules.TacticalSources',
                'Feedback.SplitWake','Feedback.DraftReroll','Direct.CurvedSplit','Direct.ArcTakeover',
                'Direct.ArcOuterContact','Direct.ArcCoverContact','Direct.ArcSealPrediction',
                'Rules.DraftPayment','Rules.DraftAllowance','Rules.DraftExhaustion','Rules.SupplyRoll','Rules.SupplyOverflow',
                'Rules.BossDraftPayment','Rules.BossDraftPool','Rules.BossDraftCampaign',
                'Balance.MovementPairs','Pressure.MovementDecisions',
                'Rules.ContinuousRun','Pressure.TripleWaveBudgets','Rules.AirSupply','Rules.SupplyPickup',
                'Pressure.GroupAndReturnCharge','Pressure.ThreeBossPatterns','Perks.SupportFormation',
                'Direct.VortexBossSpread','Balance.PerkRoutes','Perks.NaturalOffers','Perks.Orbit',
                'Perks.Trail','Perks.Drone','Perks.Thunder','Perks.FirstBossDraft') {
            if (@($Result.tests | Where-Object { $_.fullTestPath -eq "PixelShift.$Name" -and $_.state -eq 'Success' }).Count -ne 1) {
                throw "Missing campaign test PixelShift.$Name"
            }
        }
        $Rows=@(Import-Csv -LiteralPath "$Out\Trials.csv")
        if ($Rows.Count -ne 180 -or 'port15' -notin $Rows[0].PSObject.Properties.Name -or
            'vortex_damage' -notin $Rows[0].PSObject.Properties.Name) { throw 'Expected 180 campaign trials with vortex data' }
        foreach ($Field in 'damage_taken','stalls','explosions','crab_attacks','boss_attack_hits','rush_attack_damage',
                'hurt1','taken_damage2','stalls3','bounce_hits','bounce_damage','first_hit_time','first_kill_time',
                'orbit_hits','orbit_damage','trail_hits','trail_damage','thunder_hits','thunder_damage','drone_hits','drone_damage',
                'skater_attacks','fork_attack_hits','ram_attack_damage','turret_hits','turret_damage',
                'drone_count','arc_count','turret_count','deployments','group_charges','waves_started','wave_budget',
                'spawned','peak_live','supply_drops','supply_landed','supply_taken','supply_heal','supply_shield','planned_opening',
                'build','build_rank','intro_hurt','rest_hurt','wave2_hurt','intro_damage','rest_damage','wave2_damage',
                'intro_time','build_time','runner_damage1','bee_damage1','skater_damage1','runner_damage2','bee_damage2','skater_damage2','fork_damage2',
                'preferred_from','preferred_pick','preferred_hits','pierce_rank','bounce_rank') {
            if ($Field -notin $Rows[0].PSObject.Properties.Name) { throw "Missing pressure column $Field" }
        }
        Write-Output "PixelShift=$ShiftPassed, Lyra.Recoil=$OriginalPassed"
        $EdgeTrials=@(Import-Csv -LiteralPath "$Out\VortexEdge.csv")
        if ($EdgeTrials.Count -ne 288) { throw 'Expected 288 paired vortex range trials' }
        $Routes=@(Import-Csv -LiteralPath "$Out\PerkRoutes.csv")
        if ($Routes.Count -ne 720) { throw 'Expected 720 matched perk route trials' }
        foreach ($TrialFile in 'BuildRoutes','SupplyPairs','MovementPairs') {
            $Modes=switch ($TrialFile) {
                'BuildRoutes' { 'baseline','swarm','lightning','engineer' }
                'SupplyPairs' { 'natural','no_supply' }
                'MovementPairs' { 'baseline','dodge','pickup','both' }
            }
            $Runs=@(Import-Csv -LiteralPath "$Out\$TrialFile.csv")
            $Pairs=@($Runs | Group-Object seed,weapon)
            if ($Runs.Count -ne 144*$Modes.Count -or $Pairs.Count -ne 144 -or
                @($Runs.seed | Sort-Object -Unique).Count -ne 48 -or @($Runs.weapon | Sort-Object -Unique).Count -ne 3) {
                throw "Missing $TrialFile rows."
            }
            if ($TrialFile -eq 'MovementPairs') {
                foreach ($Field in 'intro_damage','rest_damage','wave2_damage','build_time','dodge_moves','pickup_moves','pickup_shots') {
                    if ($Field -notin $Runs[0].PSObject.Properties.Name) {throw "Missing movement column $Field"}
                }
            }
            foreach ($Pair in $Pairs) {
                if ($Pair.Count -ne $Modes.Count -or (Compare-Object $Modes $Pair.Group.strategy) -or
                    @($Pair.Group.planned_opening | Sort-Object -Unique).Count -ne 1) {
                    throw "Mismatched $TrialFile pair $($Pair.Name)."
                }
            }
            Write-Output "Verified $($Runs.Count) records in $TrialFile."
        }
    }
    if ($Step -in 'Validation','All') {
        & $Editor $Project -NoP4 -nullrhi -NoAsyncLoadingThread -unattended -nopause -nosound -nosplash -culture=en -PixelValidation "-ExecCmds=Automation RunTests PixelShift.Balance.Strategies" "-TestExit=Automation Test Queue Empty" "-ReportExportPath=$Out\AutomationValidation" "-abslog=$Out\Validation.log"
        Assert-PixelShiftStep 'Additional strategy tests'
        $Result=Get-Content -Raw -LiteralPath "$Out\AutomationValidation\index.json" | ConvertFrom-Json
        $Rows=@(Import-Csv -LiteralPath "$Out\Validation.csv")
        if ($Result.failed -or $Result.succeeded -ne 1 -or $Rows.Count -ne 540 -or @($Rows.seed | Sort-Object -Unique).Count -ne 36) {
            throw 'Missing policy validation data.'
        }
        Write-Output "Validation passed: $($Rows.Count) simulation rows"
    }
    $OpeningEffects=5,6,7,8,9,10,11
    $OpeningFirepower=0,1,13,14,22,23,24
    $OpeningDefense=2,3,4,12,15,21,25,26
    $OpeningPool=$OpeningEffects+$OpeningFirepower+$OpeningDefense
    if ($Step -in 'Special','All') {
        & $Editor $Project -NoP4 -nullrhi -NoAsyncLoadingThread -unattended -nopause -nosound -nosplash -culture=en -PixelSpecialTrials "-ExecCmds=Automation RunTests PixelShift.Balance.Strategies" "-TestExit=Automation Test Queue Empty" "-ReportExportPath=$Out\AutomationSpecial" "-abslog=$Out\Special.log"
        Assert-PixelShiftStep 'Shared projectile comparisons'
        $Result=Get-Content -Raw -LiteralPath "$Out\AutomationSpecial\index.json" | ConvertFrom-Json
        $Rows=@(Import-Csv -LiteralPath "$Out\SpecialTrials.csv")
        if ($Result.failed -or $Result.succeededWithWarnings -or $Result.succeeded -ne 1 -or $Rows.Count -ne 480 -or @($Rows.seed | Sort-Object -Unique).Count -ne 48) {
            throw 'Missing paired projectile data.'
        }
        foreach ($Pair in ($Rows | Group-Object strategy,seed)) {
            if ($Pair.Count -ne 2 -or $Pair.Group[0].requested_special -ne '-1' -or
                [int]$Pair.Group[1].requested_special -notin 8,9 -or $Pair.Group[0].port1 -ne $Pair.Group[1].port1 -or
                [int]$Pair.Group[0].planned_opening -notin $OpeningPool -or $Pair.Group[0].planned_opening -ne $Pair.Group[1].planned_opening -or
                $Pair.Group[0].opening -ne $Pair.Group[1].opening) {
                throw "Mismatched pair $($Pair.Name)."
            }
        }
        Write-Output "Shared projectile comparisons passed: $($Rows.Count) simulation rows"
    }
    if ($Step -in 'Lineup','All') {
        & $Editor $Project -NoP4 -nullrhi -NoAsyncLoadingThread -unattended -nopause -nosound -nosplash -culture=en -PixelLineup "-ExecCmds=Automation RunTests PixelShift.Balance.Strategies" "-TestExit=Automation Test Queue Empty" "-ReportExportPath=$Out\AutomationLineup" "-abslog=$Out\Lineup.log"
        Assert-PixelShiftStep 'Lineup comparisons'
        $Result=Get-Content -Raw -LiteralPath "$Out\AutomationLineup\index.json" | ConvertFrom-Json
        $Rows=@(Import-Csv -LiteralPath "$Out\Lineup.csv")
        if ($Result.failed -or $Result.succeededWithWarnings -or $Result.succeeded -ne 1 -or $Rows.Count -ne 2304 -or
            @($Rows.seed | Sort-Object -Unique).Count -ne 96) {
            throw 'Missing lineup data.'
        }
        foreach ($LineupSeed in ($Rows | Group-Object seed)) {
            $Deal=@($LineupSeed.Group.planned_opening | ForEach-Object { [int]$_ } | Sort-Object -Unique)
            if ($LineupSeed.Count -ne 24 -or $Deal.Count -ne 3 -or
                @($Deal | Where-Object {$_ -in $OpeningEffects}).Count -ne 1 -or
                @($Deal | Where-Object {$_ -in $OpeningFirepower}).Count -ne 1 -or
                @($Deal | Where-Object {$_ -in $OpeningDefense}).Count -ne 1) {
                throw "Unexpected opening slots for seed $($LineupSeed.Name)"
            }
        }
        foreach ($Pair in ($Rows | Group-Object strategy,seed,planned_opening)) {
            if ($Pair.Count -ne 2 -or $Pair.Group[0].requested_special -ne '-1' -or
                [int]$Pair.Group[1].requested_special -notin 8,9 -or $Pair.Group[0].port1 -ne $Pair.Group[1].port1 -or
                $Pair.Group[0].first_card -ne $Pair.Group[1].first_card -or [int]$Pair.Group[0].planned_opening -notin $OpeningPool -or
                $Pair.Group[0].opening -ne $Pair.Group[1].opening -or
                $Pair.Group[0].port2 -ne $Pair.Group[1].port2) { throw "Mismatched loadout $($Pair.Name)." }
        }
        Write-Output "Lineup comparisons passed: $($Rows.Count) simulation rows"
    }
    if ($Step -in 'Dispatch','All') {
        & $Editor $Project -NoP4 -nullrhi -NoAsyncLoadingThread -unattended -nopause -nosound -nosplash -culture=en -PixelDispatchTrials "-ExecCmds=Automation RunTests PixelShift.Balance.Strategies" "-TestExit=Automation Test Queue Empty" "-ReportExportPath=$Out\AutomationDispatch" "-abslog=$Out\Dispatch.log"
        Assert-PixelShiftStep 'Express comparisons'
        $Result=Get-Content -Raw -LiteralPath "$Out\AutomationDispatch\index.json" | ConvertFrom-Json
        $Rows=@(Import-Csv -LiteralPath "$Out\Dispatch.csv")
        if ($Result.failed -or $Result.succeededWithWarnings -or $Result.succeeded -ne 1 -or $Rows.Count -ne 192 -or
            @($Rows.seed | Sort-Object -Unique).Count -ne 48 -or @($Rows.strategy | Sort-Object -Unique).Count -ne 4) {
            throw 'Missing express comparison data.'
        }
        foreach ($Pair in ($Rows | Group-Object seed)) {
            if ($Pair.Count -ne 4 -or @($Pair.Group.port1 | Sort-Object -Unique).Count -ne 1 -or
                @($Pair.Group.port2 | Sort-Object -Unique).Count -ne 1) { throw "Changed opening in $($Pair.Name)." }
        }
        Write-Output "Express order comparisons passed: $($Rows.Count) simulation rows"
    }
    if ($Step -in 'Game','All') {
        & $Build LyraGame Win64 $Configuration "-Project=$Project" -WaitMutex -NoHotReloadFromIDE -MaxParallelActions=5
        Assert-PixelShiftStep 'LyraGame'
    }
    if ($Step -in 'Package','All') {
        # Development enables the UE Trace listener and PixelPilot. Keep it out of the player's launcher.
        $Stage=if ($Configuration -eq 'Shipping') { 'Playable' } else { 'Development' }
        & (Join-Path $Engine 'Build\BatchFiles\RunUAT.bat') BuildCookRun "-project=$Project" -noP4 -unattended -utf8output -target=LyraGame -platform=Win64 "-clientconfig=$Configuration" -build -cook -map=/Game/Maps/L_PixelShift -pak -iostore -stage -nodebuginfo "-cookoutputdir=$Out\Cooked\$Configuration\Windows" "-stagingdirectory=$Out\$Stage"
        Assert-PixelShiftStep 'BuildCookRun'
    }
}
finally {
    Pop-Location
}
