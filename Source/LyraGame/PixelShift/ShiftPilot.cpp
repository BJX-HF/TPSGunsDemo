#include "ShiftPilot.h"

#if !UE_BUILD_SHIPPING
#include "ShiftCoin.h"
#include "PixelRun.h"
#include "PixelShiftPlayer.h"
#include "PixelShiftStage.h"
#include "InputKeyEventArgs.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "UnrealClient.h"

using namespace Shift;

FShiftPilot::FShiftPilot()
{
	const TCHAR* Args=FCommandLine::Get();
	bDesk=FParse::Param(Args,TEXT("PixelDesk"));
	bPhotos=!FParse::Param(Args,TEXT("NoPhotos"));
	FParse::Value(Args,TEXT("PixelPass="),Mode);
	bArt=Mode.StartsWith(TEXT("Art"));
	bPerk=(Mode==TEXT("Perk") || Mode==TEXT("Direct")) && FParse::Value(Args,TEXT("PixelPerk="),Perk)
		&& Perk>=SpecialFirst && Perk<SpecialFirst+SpecialCount;
	FParse::Value(Args,TEXT("PixelOpening="),Opening);
	FParse::Value(Args,TEXT("PixelRoute="),PreferredRoute);
	if (PreferredRoute<int32(EPerk::Orbit) || PreferredRoute>int32(EPerk::Drone)) { PreferredRoute=INDEX_NONE; }
	FParse::Value(Args,TEXT("PixelEndless="),EndlessGoal);
	EndlessGoal=FMath::Clamp(EndlessGoal,0,50);
	if (Opening<int32(EPerk::SplitShot) || Opening>int32(EPerk::SeekingShot))
	{
		Opening=int32((Perk==SpecialFirst+1 || Mode==TEXT("Gemini")) ? EPerk::SplitShot :
			(Perk==SpecialFirst+2 || Mode==TEXT("Tide")) ? EPerk::SeekingShot : EPerk::HeavyShot);
	}
	bCommon=FParse::Param(Args,TEXT("PixelCommon"));
	bFilm=FParse::Param(Args,TEXT("PixelFilm")) && (bArt || bPerk || Mode==TEXT("Coin") || Mode==TEXT("Shelf"));
	int32 Number=0;
	FParse::Value(Args,TEXT("PixelSet="),Number);
	Directory=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("PixelShift")/
		FString::Printf(TEXT("%s_%02d"),bDesk?TEXT("Desk"):TEXT("Pilot"),FMath::Clamp(Number,0,9999)));
	IFileManager::Get().MakeDirectory(*Directory,true);
	Started=LastFrame=FPlatformTime::Seconds();
	UE_LOG(LogTemp,Display,TEXT("PixelShift INPUT %s"),*Directory);
}

void FShiftPilot::Capture(const FString& Label)
{
	if (bFilm && !Label.StartsWith(TEXT("film_"))) { return; }
	if (!bPhotos || Taken.Contains(Label) || FScreenshotRequest::IsScreenshotRequested()) { return; }
	Taken.Add(Label);
	bCaptureAudio=bFilm;
	FScreenshotRequest::RequestScreenshot(Directory/(Label+TEXT(".png")),false,false);
}

void FShiftPilot::Tap(FPixelRun& R,FKey Key,bool bRelease)
{
	// Lyra filters input by platform user. Supply the local player's actual
	// device, otherwise the base controller drops all movement and look keys.
	auto& Devices=IPlatformInputDeviceMapper::Get();
	FInputDeviceId Device=Devices.GetPrimaryInputDeviceForUser(R.Player->GetPlatformUserId());
	if (!Device.IsValid()) { Device=Devices.GetDefaultInputDevice(); }
	R.Player->InputKey(FInputKeyEventArgs::CreateSimulated(Key,bRelease?IE_Released:IE_Pressed,bRelease?0.f:1.f,-1,Device));
}

void FShiftPilot::Move(FPixelRun& R,float Fwd,float Strafe)
{
	if (R.bMenu) { return; }
	auto Rot=R.Player->GetControlRotation();
	Rot.Pitch=Rot.Roll=0;
	const FVector Aim=Rot.Vector();
	R.Hero->AddMovementInput(Aim,Fwd);
	R.Hero->AddMovementInput(FVector::CrossProduct(FVector::UpVector,Aim),Strafe);
}

void FShiftPilot::Stop(FPixelRun& R,const TCHAR* Reason,const FSimulation* Completed)
{
	if (bExited) { return; }
	bExited=true;
	if (bFilm) { UE_LOG(LogTemp,Display,TEXT("PixelShift FILM frames=%d"),FilmIndex); }
	FrameTimes.Sort();
	auto FPS=[this](float Q)
	{
		if (!FrameTimes.Num()) { return 0.f; }
		return 1.f/FMath::Max(.00001f,FrameTimes[FMath::Clamp(FMath::FloorToInt(Q*FrameTimes.Num()),0,FrameTimes.Num()-1)]);
	};
	const auto& Run=Completed?*Completed:R.Sim;
	const auto& S=Run.Stats;
	double Total=0;
	for (const float T:FrameTimes) { Total+=T; }
	UE_LOG(LogTemp,Display,TEXT("PixelShift END %s zone=%d play=%.1f hp=%.1f score=%d total=%.0f F=%d/%d/%d H=%d/%d/%d crit=%d hitsTaken=%d crates=%d"),
		Reason,Run.Room+1,S.Time,Run.HP,S.Score,S.Damage,
		S.Fired[0],S.Fired[1],S.Fired[2],S.Hits[0],S.Hits[1],S.Hits[2],S.Criticals,S.Hurt,S.Seals);
	UE_LOG(LogTemp,Display,TEXT("PixelShift PERF measured=%d meanFPS=%.2f p99FPS=%.2f p999FPS=%.2f hitches=%d worstMS=%.2f wall=%.1f"),Frames,Frames/FMath::Max(.001,Total),FPS(.99f),FPS(.999f),Slow,1000.f*Longest,FPlatformTime::Seconds()-Started);
	UE_LOG(LogTemp,Display,TEXT("PixelShift RELOADS filled=%d cancelled=%d"),S.Filled,S.Cancelled);
	UE_LOG(LogTemp,Display,TEXT("PixelShift SPECIAL perk=%d first=%.4f"),Run.Specialization(),S.Seconds[0]);
	UE_LOG(LogTemp,Display,TEXT("PixelShift DIRECT split=%d heavy=%d turns=%d guided=%d pierce=%d bounce=%d extra=%d pierceDamage=%.1f bounceDamage=%.1f extraDamage=%.1f"),
		S.SplitFlights,S.HeavyFlights,S.SeekingTurns,S.SeekingHits,S.PierceHits,S.BounceHits,
		S.SecondaryHits,S.PierceDamage,S.BounceDamage,S.SecondaryDamage);
	UE_LOG(LogTemp,Display,TEXT("PixelShift DISPATCH redFirst=%d cleared=%d paid=%d"),S.RushFirsts,S.Rushes,S.RushPoints);
	UE_LOG(LogTemp,Display,TEXT("PixelShift CAMPAIGN tool=%d bosses=%d endless=%d owned=%d vortex=%d ticks=%d water=%.1f storms=%d extended=%.1f slow=%d arc=%d electric=%.1f burst=%d splash=%.1f blocks=%d"),
		int32(Run.Current),S.BossKills,Run.EndlessWave(),Run.Owned.Num(),S.VortexShots,S.VortexHits,S.VortexDamage,
		S.Storms,S.StormDamage,S.SlowHits,S.ArcHits,S.ArcDamage,S.BurstHits,S.BurstDamage,S.BlockedHits);
	UE_LOG(LogTemp,Display,TEXT("PixelShift PRESSURE stalls=%d lost=%.1f explosions=%d"),S.Stalls,double(S.DamageTaken),S.Explosions);
	UE_LOG(LogTemp,Display,TEXT("PixelShift ROUTES orbit_hits=%d orbit_damage=%.2f trail_hits=%d trail_damage=%.2f thunder_hits=%d thunder_damage=%.2f drone_hits=%d drone_damage=%.2f"),
		S.OrbitHits,S.OrbitDamage,S.TrailHits,S.TrailDamage,S.ThunderHits,S.ThunderDamage,S.DroneHits,S.DroneDamage);
	for (int32 Index=0;Index<6;++Index)
	{
		UE_LOG(LogTemp,Display,TEXT("PixelShift FOE kind=%d attacks=%d hits=%d damage=%.1f"),Index,S.Attacks[Index],S.AttackHits[Index],double(S.AttackDamage[Index]));
	}
	FPlatformMisc::RequestExit(false);
}

void FShiftPilot::Desk(FPixelRun& R,float Dt)
{
	if (Wait>0)
	{
		Wait-=Dt;
		Move(R,Forward,Right);
		return;
	}
	if (!R.bFrozen)
	{
		for (auto Key:Held) { Tap(R,Key,true); }
		Held.Reset();
		Forward=Right=0;
		R.Hero->GetMovementComponent()->StopMovementImmediately();
		R.bFrozen=true;
		Capture(FString::Printf(TEXT("%04d"),Sequence));
		UE_LOG(LogTemp,Display,TEXT("PixelShift DESK frame=%04d"),Sequence);
		if (R.bAssist && R.Sim.Playing())
		{
			const FRotator Control=R.Player->GetControlRotation().GetNormalized();
			const FRotator View=R.Sim.Input.Ray.Rotation();
			const int32 AimIndex=R.Sim.Aim().Mob;
			const int32 Pick=R.Sim.Mobs.IsValidIndex(AimIndex)?R.Sim.Mobs[AimIndex].Id:INDEX_NONE;
			UE_LOG(LogTemp,Display,TEXT("PixelShift LOOK step=%04d at=%.4f control=%.2f/%.2f view=%.2f/%.2f selected=%d pick=%d grace=%.3f"),
				Sequence,R.Sim.Age,Control.Yaw,Control.Pitch,View.Yaw,View.Pitch,R.AssistId,Pick,R.LookGrace);
		}
	}
	Poll-=Dt;
	if (Poll>0) { return; }
	Poll=.075f;
	const FString File=Directory/TEXT("move.txt");
	if (IFileManager::Get().FileSize(*File)>256) { return; }
	FString Line;
	if (!FFileHelper::LoadFileToString(Line,*File)) { return; }
	TArray<FString> Words;
	Line.ToLower().ParseIntoArrayWS(Words);
	if (Words.Num()<4 || FCString::Atoi(*Words[0])!=Sequence+1) { return; }
	++Sequence;
	R.bFrozen=false;
	Wait=FMath::Clamp(FCString::Atof(*Words[1]),.04f,20.f);
	FRotator Angle=R.Player->GetControlRotation().GetNormalized();
	Angle.Yaw+=FMath::Clamp(FCString::Atof(*Words[2]),-180.f,180.f);
	Angle.Pitch=FMath::Clamp(Angle.Pitch+FCString::Atof(*Words[3]),-75.,75.);
	R.Player->SetControlRotation(Angle);
	const TMap<FString,FKey> Keys={{TEXT("1"),EKeys::One},{TEXT("2"),EKeys::Two},{TEXT("3"),EKeys::Three},
		{TEXT("r"),EKeys::R},{TEXT("enter"),EKeys::Enter},{TEXT("p"),EKeys::P},{TEXT("tab"),EKeys::Tab},
		{TEXT("g"),EKeys::G},{TEXT("n"),EKeys::N},{TEXT("h"),EKeys::H},{TEXT("f1"),EKeys::F1},{TEXT("j"),EKeys::J},
		{TEXT("fire"),EKeys::LeftMouseButton},{TEXT("aim"),EKeys::RightMouseButton},{TEXT("jump"),EKeys::SpaceBar},
		{TEXT("v"),EKeys::V},{TEXT("esc"),EKeys::Escape},{TEXT("m"),EKeys::M},
		{TEXT("up"),EKeys::MouseScrollUp},{TEXT("down"),EKeys::MouseScrollDown}};
	for(int32 I=4;I<Words.Num();++I)
	{
		const FString& K=Words[I];
		if (K==TEXT("stop")) { Stop(R,TEXT("desk")); return; }
		if (R.bInspecting && (K==TEXT("a") || K==TEXT("d") || K==TEXT("w") || K==TEXT("s")))
		{
			const FKey Key=K==TEXT("a")?EKeys::A:K==TEXT("d")?EKeys::D:K==TEXT("w")?EKeys::W:EKeys::S;
			Tap(R,Key);
			Held.Add(Key);
			continue;
		}
		if (K==TEXT("w")) { Forward=1; }
		if (K==TEXT("a")) { Right=-1; }
		if (K==TEXT("s")) { Forward=-1; }
		if (K==TEXT("d")) { Right=1; }
		if (const auto* Mapped=Keys.Find(K)) { Tap(R,*Mapped); Held.Add(*Mapped); }
	}
	Move(R,Forward,Right);
}

// An input-only studio rehearsal. Each picture is taken on a live frame with
// the speed, direction and rounds left to the same code used by players.
void FShiftPilot::Shelf(FPixelRun& R,float Dt)
{
	if (bFilm && ((Stage>=11 && Stage<=29) || Stage==100))
	{
		Capture(FString::Printf(TEXT("film_%04d"),FilmIndex++));
	}
	Wait-=FMath::Min(Dt,.12f);
	if (Wait>0) { return; }
	auto Snap=[&](const TCHAR* Name,float Pause=.26f)
	{
		const auto& S=R.bInspecting?R.Preview:R.Sim;
		Capture(Name);
		UE_LOG(LogTemp,Display,TEXT("PixelShift SHELF %s tool=%d remain=%d reload=%.3f progress=%.3f commits=%d cancelled=%d yaw=%.2f"),
			Name,int32(S.Current),S.Count(),S.Refill,S.Progress(),S.Stats.Filled,S.Stats.Cancelled,R.ShelfAngle);
		Wait=Pause;
	};
	auto Press=[&](FKey K,float Pause=.34f) { Tap(R,K); Tap(R,K,true); Wait=Pause; };
	const auto& S=R.Preview;
	switch(Stage)
	{
		case 0: Snap(TEXT("00_lobby")); break;
		case 1: Press(EKeys::V,.75f); break;
		case 2: Snap(TEXT("01_falcon")); break;
		case 3: Tap(R,EKeys::SpaceBar); Wait=.20f; break;
		case 4: Snap(TEXT("02_shot"),.15f); break;
		case 5: if (S.Count()>13) { return; } Tap(R,EKeys::SpaceBar,true); Wait=.78f; break;
		case 6: Snap(TEXT("03_falcon_used")); break;
		case 7: Press(EKeys::R,.48f); break;
		case 8: Snap(TEXT("04_falcon_fill"),.76f); break;
		case 9: Snap(TEXT("05_falcon_ready")); break;
		case 10: Press(EKeys::Two); break;
		case 11: Snap(TEXT("10_gemini")); break;
		case 12: Tap(R,EKeys::D); Wait=.38f; break;
		case 13: Tap(R,EKeys::D,true); Wait=.11f; break;
		case 14: Snap(TEXT("11_two")); break;
		case 15: Press(EKeys::SpaceBar,.16f); break;
		case 16: Snap(TEXT("12_left"),.75f); break;
		case 17: Snap(TEXT("13_right_only")); break;
		case 18: Press(EKeys::R,.65f); break;
		case 19: Snap(TEXT("14_half")); break;
		case 20: Press(EKeys::Three); break;
		case 21: Snap(TEXT("15_interrupted")); break;
		case 22: Press(EKeys::Two); break;
		case 23: Snap(TEXT("16_restore")); break;
		case 24: Press(EKeys::SpaceBar,.04f); Stage=99; break;
		case 100: Snap(TEXT("16_right_exit"),.13f); Stage=24; break;
		case 25: Snap(TEXT("17_right"),.43f); break;
		case 26: Snap(TEXT("18_empty"),.18f); break;
		case 27: if (S.Progress()<.57f && S.Count()==0) { return; } Snap(TEXT("19_both"),.73f); break;
		case 28: Snap(TEXT("20_confirm")); break;
		case 29: Press(EKeys::RightMouseButton); break;
		case 30: Tap(R,EKeys::A); Wait=.88f; break;
		case 31: Tap(R,EKeys::A,true); Wait=.2f; break;
		case 32: Snap(TEXT("21_rear")); break;
		case 33: Press(EKeys::SpaceBar,.71f); break;
		case 34: Snap(TEXT("22_rear_used")); break;
		case 35: Press(EKeys::R,.61f); break;
		case 36: Snap(TEXT("23_rear_fill"),.75f); break;
		case 37: Snap(TEXT("24_rear_ready")); break;
		case 38: Press(EKeys::RightMouseButton); break;
		case 39: Press(EKeys::Three); break;
		case 40: Snap(TEXT("30_tide")); break;
		case 41: Tap(R,EKeys::SpaceBar); Wait=.20f; break;
		case 42: Snap(TEXT("31_wave")); break;
		case 43: if (S.Count()>3) { return; } Tap(R,EKeys::SpaceBar,true); Wait=.78f; break;
		case 44: Snap(TEXT("32_tide_used")); break;
		case 45: Press(EKeys::R,.62f); break;
		case 46: Snap(TEXT("33_tide_fill"),.8f); break;
		case 47:
			if (S.Count()!=6 || S.Stats.VortexShots!=3) { Stop(R,TEXT("SHELF_VORTEX_FAIL")); return; }
			Snap(TEXT("34_tide_confirm")); break;
		case 48: Tap(R,EKeys::D); Wait=2.13f; break;
		case 49: Tap(R,EKeys::D,true); Wait=.1f; break;
		case 50: Snap(TEXT("41_tide_other")); break;
		case 51: Press(EKeys::Two); break;
		case 52: Snap(TEXT("42_gemini_other")); break;
		case 53: Press(EKeys::One); break;
		case 54: Snap(TEXT("43_falcon_other")); Stage=199; break;
		case 200:
			Press(EKeys::RightMouseButton);
			for (int I=0;I<3;++I) { Press(EKeys::MouseScrollUp,.25f); }
			break;
		case 201: Snap(TEXT("50_falcon_zoom")); break;
		case 202: Press(EKeys::Two); break;
		case 203: Snap(TEXT("51_gemini_zoom")); break;
		case 204: Press(EKeys::Three); break;
		case 205: Snap(TEXT("52_tide_zoom")); break;
		case 206:
			for (int I=0;I<5;++I) { Press(EKeys::W,.19f); }
			break;
		case 207: Snap(TEXT("53_tilt")); break;
		case 208: Press(EKeys::SpaceBar,.13f); break;
		case 209: Snap(TEXT("54_first"),.11f); break;
		case 210: Snap(TEXT("55_second"),.11f); break;
		case 211: Snap(TEXT("56_last"),.45f); Stage=54; break;
		case 55: Press(EKeys::V,.6f); break;
		case 56: Snap(TEXT("44_home")); break;
		case 57: Press(EKeys::V); break;
		case 58: Press(EKeys::Two); break;
		case 59: Press(EKeys::SpaceBar,.18f); break;
		case 60: Press(EKeys::R,.1f); break;
		case 61: Snap(TEXT("45_reload")); break;
		case 62: Press(EKeys::Enter,1.20f); break;
		case 63: Snap(TEXT("46_play")); break;
		default:
			Stop(R,R.Sim.Playing() && R.Sim.Current==ETool::Gemini && R.Sim.Full()? TEXT("SHELF"):TEXT("SHELF_FAIL"));
			return;
	}
	++Stage;
}

void FShiftPilot::ReloadPass(FPixelRun& R,float Dt)
{
	auto& S=R.Sim;
	Wait-=FMath::Min(Dt,.10f);
	if (Wait>0) { return; }
	auto Snap=[&](const TCHAR* Label,float Pause=.12f)
	{
		Capture(Label);
		UE_LOG(LogTemp,Display,TEXT("PixelShift ACTION %s tool=%d remain=%d pct=%.4f filled=%d cancel=%d hero=%s cam=%s paused=%d span=%.3f"),
			Label,int32(S.Current),S.Count(),S.Progress(),S.Stats.Filled,S.Stats.Cancelled,
			*R.Hero->GetActorLocation().ToString(),*S.Input.View.ToString(),R.bPause,S.Refill>0?S.RefillSpan:0.f);
		Wait=Pause;
	};
	auto Press=[&](FKey K,float Pause=.29f) { Tap(R,K); Tap(R,K,true); Wait=Pause; };
	switch (Stage)
	{
		case 0: Snap(TEXT("01_start")); break;
		case 1: Tap(R,EKeys::D); Wait=.28f; Stage=109; break;
		case 110: Snap(TEXT("01_move_only"),.04f); Tap(R,EKeys::D,true); break;
		case 111:
			HipFov=R.Player->PlayerCameraManager->GetFOVAngle();
			Tap(R,EKeys::RightMouseButton); Wait=.40f; Stage=1; break;
		case 2:
		{
			const float HeldFov=R.Player->PlayerCameraManager->GetFOVAngle();
			UE_LOG(LogTemp,Display,TEXT("PixelShift HIP base=%.3f held=%.3f"),HipFov,HeldFov);
			if (FMath::Abs(HipFov-HeldFov)>.05f) { Stop(R,TEXT("ADS_FAIL")); return; }
			Snap(TEXT("02_strafe")); break;
		}
		case 3: Tap(R,EKeys::D,true); Tap(R,EKeys::RightMouseButton,true); Tap(R,EKeys::SpaceBar); Wait=.14f; break;
		case 4: Snap(TEXT("03_jump")); Tap(R,EKeys::P); Wait=.36f; Stage=99; break;
		case 100: Snap(TEXT("04_air_wait")); Wait=.46f; break;
		case 101: Snap(TEXT("05_air_pause")); Tap(R,EKeys::P); Tap(R,EKeys::SpaceBar,true); Wait=.11f; break;
		case 102: Snap(TEXT("06_air_resume")); Stage=4; break;
		case 5: R.Player->SetControlRotation(FRotator(7,0,0)); Press(EKeys::One,.42f); break;
		case 6: Snap(TEXT("10_gemini_ready")); break;
		case 7: Press(EKeys::LeftMouseButton,.05f); break;
		case 8: Press(EKeys::R,.05f); break;
		case 9: Snap(TEXT("11_refill")); break;
		case 10: Press(EKeys::Three,.04f); break;
		case 11: Snap(TEXT("12_locked"),.04f); break;
		case 12: Press(EKeys::MouseScrollUp,.04f); break;
		case 13: Snap(TEXT("13_one_left"),.04f); break;
		case 14: Press(EKeys::MouseScrollDown,.04f); break;
		case 15:
			if (S.Current!=ETool::Gemini || S.Count()!=1 || S.Stats.Cancelled || S.Refill<=0)
			{ Stop(R,TEXT("LOCK_FAIL")); return; }
			if (S.Progress()<.26f) { return; }
			Snap(TEXT("14_mid"),.02f); break;
		case 16: Tap(R,EKeys::SpaceBar); Wait=.13f; Stage=119; break;
		case 120: Press(EKeys::P,.19f); break;
		case 121:
			FrozenHero=R.Hero->GetActorLocation(); FrozenRefill=S.Refill;
			Snap(TEXT("14_air_fill"),.49f); Stage=16; break;
		case 17:
			if (!R.bPause || FrozenRefill<=0 || S.Refill!=FrozenRefill || !FrozenHero.Equals(R.Hero->GetActorLocation(),.01))
			{ Stop(R,TEXT("PAUSE_FAIL")); return; }
			Snap(TEXT("15_pause")); break;
		case 18: Tap(R,EKeys::SpaceBar,true); Press(EKeys::P,.07f); break;
		case 19: Snap(TEXT("16_resume")); break;
		case 20: Press(EKeys::One); break;
		case 21: Press(EKeys::Two); break;
		case 22:
			if (S.Refill>0) { return; }
			if (!S.Full() || S.Stats.Filled!=1) { Stop(R,TEXT("MANUAL_FAIL")); return; }
			Snap(TEXT("17_after_lock")); break;
		case 23: Tap(R,EKeys::LeftMouseButton); Wait=.18f; break;
		case 24:
			if (S.Count()>0) { return; }
			Tap(R,EKeys::LeftMouseButton,true); Snap(TEXT("18_empty")); break;
		case 25: if (S.Count()==0 && S.Progress()<.46f) { return; } Snap(TEXT("19_auto"),.91f); break;
		case 26: Snap(TEXT("20_ready")); break;
		default:
			Stop(R,S.Full() && S.Stats.Filled==2 && !S.Stats.Cancelled && S.Current==ETool::Gemini?
				TEXT("RELOAD"):TEXT("AUTO_FAIL")); return;
	}
	++Stage;
}

void FShiftPilot::VortexPass(FPixelRun& R)
{
	const auto& S=R.Sim;
	if (S.Age>5.f || S.Current!=ETool::Tide)
	{ Stop(R,TEXT("VORTEX_FAIL")); return; }
	auto Water=[this](const FFlight& F) { return F.Type==EShot::Wave && (WaterId==INDEX_NONE || F.Id==WaterId); };
	const auto* F=S.Flights.FindByPredicate(Water);
	if (Stage==0)
	{
		Capture(TEXT("00_ready"));
		Tap(R,EKeys::LeftMouseButton); Tap(R,EKeys::LeftMouseButton,true);
		Stage=1;
		return;
	}
	if (Stage==1)
	{
		if (!F || F->bStationary || S.Count()!=5) { Stop(R,TEXT("VORTEX_LAUNCH_FAIL")); return; }
		WaterId=F->Id;
		Capture(TEXT("01_flight")); Stage=2;
	}
	else if (Stage==2)
	{
		if (!F) { Stop(R,TEXT("VORTEX_LOST")); return; }
		if (!F->bStationary)
		{
			if (S.Age>1.31f) { Capture(TEXT("02_travel")); }
			return;
		}
		EyeOfStorm=F->Pos;
		UE_LOG(LogTemp,Display,TEXT("PixelShift VORTEX id=%d center=%s radius=%.2f travel=%.1f"),F->Id,*F->Pos.ToString(),F->VortexRadius(),FVector::Dist(F->Pos,F->Landing));
		Capture(TEXT("03_stationary"));
		Tap(R,EKeys::R); Tap(R,EKeys::R,true);
		Stage=3;
	}
	else if (Stage==3)
	{
		if (!F || !F->bStationary || !F->Pos.Equals(EyeOfStorm,.1) || S.Refill<=0 )
		{ Stop(R,TEXT("VORTEX_RELOAD_FAIL")); return; }
		if (F->StationaryTime>.24f) { Capture(TEXT("04_reload")); }
		if (F->StationaryTime>.71f)
		{
			UE_LOG(LogTemp,Display,TEXT("PixelShift VORTEX_HOLD id=%d center=%s age=%.3f refill=%.3f"),F->Id,*F->Pos.ToString(),F->StationaryTime,S.Refill);
			Capture(TEXT("05_spin")); Stage=4;
		}
	}
	else if (Stage==4 && !F)
	{
		Capture(TEXT("06_fade")); Stage=5;
	}
	else if (Stage==5 && S.Full())
	{
		Capture(TEXT("07_full")); Stage=6;
	}
	else if (Stage==6)
	{
		Stop(R,!F && S.Count()==6 && S.Stats.Filled==1 && S.Stats.VortexShots==1?TEXT("VORTEX"):TEXT("VORTEX_FULL_FAIL"));
	}
}

// A single normal hit from the spawn position. This only moves the view
// and sends input, leaving the fixture, health and timers untouched.
void FShiftPilot::CoinPass(FPixelRun& R,float Dt)
{
	auto& S=R.Sim;
	if (bFilm && Stage<5) { Capture(FString::Printf(TEXT("film_%04d"),FilmIndex++)); }
	const FParcel* P=S.Mobs.FindByPredicate([this](const FParcel& M){return CoinTarget<0 || M.Id==CoinTarget;});
	if (Stage==1 && !P && S.Stats.Hits[1]==1 && S.Stats.Kills==1)
	{
		bCoinDefeat=true;
		Capture(TEXT("65_defeat"));
		UE_LOG(LogTemp,Display,TEXT("PixelShift COIN defeated id=%d damage=%.2f"),CoinTarget,S.Stats.Damage);
		Stage=3;
		Wait=.17f;
		return;
	}
	if (S.Age>5.f || (!P && Stage<3)) { Stop(R,TEXT("COIN_MISS")); return; }
	if (Stage==0)
	{
		CoinTarget=P->Id;
		const auto Goal=P->Core()+FVector(0,0,43);
		const auto Delta=((Goal-S.Input.View).Rotation()-S.Input.Ray.Rotation()).GetNormalized();
		R.Player->SetControlRotation((R.Player->GetControlRotation()+Delta).GetNormalized());
		if (S.Age<1.38f) { return; }
		Capture(TEXT("60_ready"));
		Tap(R,EKeys::LeftMouseButton);
		Tap(R,EKeys::LeftMouseButton,true);
		Stage=1;
		return;
	}
	if (Stage==1)
	{
		for (const auto& F:S.Flights)
		{
			if (F.Type!=EShot::Coin) { continue; }
			const float Travel=float(FVector::Distance(F.Pos,F.Landing));
			const TCHAR* Frame=Travel>=670?TEXT("64_far"):Travel>=425?TEXT("63_spin"):Travel>=206?TEXT("62_bloom"):TEXT("61_lift");
			if (!bFilm && !Taken.Contains(Frame))
			{
				Capture(Frame);
				UE_LOG(LogTemp,Display,TEXT("PixelShift COIN %s travel=%.2f size=%.3f pose=%s"),Frame,Travel,
					CoinMotion::Scale(Travel),*CoinMotion::Rotation(Travel,F.SpinSide).Rotator().ToString());
			}
		}
		if (P->PushLeft<=0 || S.Stats.Hits[1]==0) { return; }
		ContactPoint=P->Pos;
		Capture(TEXT("65_contact"));
		UE_LOG(LogTemp,Display,TEXT("PixelShift COIN contact hp=%.2f start=%s"),P->HP,*ContactPoint.ToString());
		Stage=2;
		return;
	}
	if (Stage==2)
	{
		Slide=FMath::Max(Slide,FVector::Dist2D(P->Pos,ContactPoint));
		if (P->PushLeft>0)
		{
			if (P->PushLeft<.10f) { Capture(TEXT("66_push")); }
			return;
		}
		Capture(TEXT("67_settle"));
		UE_LOG(LogTemp,Display,TEXT("PixelShift COIN settle slide=%.2f end=%s"),Slide,*P->Pos.ToString());
		Wait=.17f;
		Stage=3;
		return;
	}
	Wait-=Dt;
	if (Wait>0) { return; }
	if (Stage==3) { Tap(R,EKeys::R); Tap(R,EKeys::R,true); Wait=.14f; ++Stage; return; }
	if (Stage==4)
	{
		Capture(TEXT("68_reload"));
		UE_LOG(LogTemp,Display,TEXT("PixelShift COIN reload remain=%d span=%.3f"),S.Count(),S.Refill>0?S.RefillSpan:0.f);
		Wait=1.08f;
		++Stage;
		return;
	}
	if (Stage==5) { Capture(TEXT("69_ready")); Wait=.25f; ++Stage; return; }
	Stop(R,S.Stats.Filled==1 && S.Stats.Hits[1]==1 && S.Full() && (bCoinDefeat || (Slide>80 && Slide<117)) ? TEXT("COIN"):TEXT("COIN_FAIL"));
}

// Selected windows of a normal, uninterrupted order (740711 at 60 Hz).
// Do not change the route, camera, draft timings, player or encounter state.
void FShiftPilot::FilmPerk(const FPixelRun& R)
{
	const auto& S=R.Sim;
	FName Cut=NAME_None;
	if (S.Playing())
	{
		if (S.Room==0 && S.Wave && ShotAge>=0 && ShotAge<210) { Cut=TEXT("Opening"); }
		if (S.Room==2 && S.Age>=1.1f && S.Age<5.6f) { Cut=TEXT("Personal"); }
		if (S.Room==6 && S.Age>=1.4f && S.Age<5.4f) { Cut=TEXT("Platform"); }
		if (S.Room==9 && S.Age>=1.3f && S.Age<6.3f) { Cut=TEXT("Machine"); }
		if (S.Room==CampaignRooms-1 && S.BossFlags>=3 && S.Boss() && S.Boss()->Ratio()<.25f) { Cut=TEXT("Final"); }
		if (S.EndlessWave()==1 && S.Age<4.5f) { Cut=TEXT("Endless"); }
	}
	else if (S.Room==CampaignRooms-1 && S.State==EState::Cleared) { Cut=TEXT("Finish"); }
	else if (S.FirstWaveDraft() && S.State==EState::Choice) { Cut=TEXT("Choice"); }
	else if (S.State==EState::Victory && R.Elapsed<1.80f) { Cut=TEXT("Win"); }
	if (Cut!=FilmSection)
	{
		FilmSection=Cut;
		UE_LOG(LogTemp,Display,TEXT("PixelShift SECTION frame=%d part=%s room=%d at=%.4f"),FilmIndex,*Cut.ToString(),S.Room+1,S.Age);
	}
	if (!Cut.IsNone()) { Capture(FString::Printf(TEXT("film_%04d"),FilmIndex++)); }
}

static int32 PilotPick(const FSimulation& S,int32 Preferred=INDEX_NONE)
{
	static constexpr int32 Fresh[]={2,1,6,5,19,13,20,4,0,12,11,17,18,7,16,3,14,15};
	static constexpr int32 Repeat[]={14,3,11,12,16,15};
	int32 Slot=0, Best=-1;
	for (int32 I=0;I<3;++I)
	{
		const int32 Id=S.Offer[I];
		if (Id==Preferred && Preferred!=INDEX_NONE) { return I; }
		int32 Priority=0;
		if (S.Has(EPerk(Id)))
		{
			for (int32 J=0;J<int32(UE_ARRAY_COUNT(Repeat));++J) { if (Repeat[J]==Id) { Priority=20-J; } }
		}
		else
		{
			for (int32 J=0;J<int32(UE_ARRAY_COUNT(Fresh));++J) { if (Fresh[J]==Id) { Priority=60-J; } }
			if (S.Current==ETool::Tide && (Id==0 || Id==6)) { Priority+=5; }
		}
		if (Id==3 && S.HP<S.MaxHP*.55f) { Priority=80; }
		if (S.Room==0 && (Id==11 || Id==12)) { Priority=90; }
		if (Priority>Best) { Best=Priority; Slot=I; }
	}
	return Slot;
}

void FShiftPilot::PerkDraft(FPixelRun& R)
{
	const auto& S=R.Sim;
	if (R.Elapsed>.35f) { Capture(FString::Printf(TEXT("3%d_offer"),S.Room+1)); }
	if (R.Elapsed>.42f && !R.bSpecialPage && (S.Room!=1 || (bCommon && DraftStep>=4)))
	{
		for (int32 Card:S.Offer)
		{
			if (Card>=int32(EPerk::Orbit) && Card<=int32(EPerk::Drone))
			{
				Capture(FString::Printf(TEXT("offer_%d"),Card));
			}
		}
	}
	if (S.Room==1)
	{
		// Both runs inspect the page in the same order. Tab cannot consume
		// the free redraw while reading a specialization. Esc must go back.
		if (DraftStep==0 && R.Elapsed>.51f) { Tap(R,EKeys::V); ++DraftStep; }
		else if (DraftStep==1 && R.Elapsed>.62f)
		{
			if (!R.bSpecialPage) { Stop(R,TEXT("PERK_OPEN_FAIL")); return; }
			Tap(R,EKeys::Tab); Tap(R,EKeys::Two); Tap(R,EKeys::Three);
			if (S.State!=EState::Choice || !R.bSpecialPage) { Stop(R,TEXT("PERK_EXTRA_FAIL")); return; }
			if (!S.CanRequest())
			{
				Tap(R,EKeys::G);
				if (S.bRequest) { Stop(R,TEXT("REQUEST_FAIL")); return; }
			}
			Capture(TEXT("35_personal"));
			++DraftStep;
		}
		else if (DraftStep==2 && R.Elapsed>.90f)
		{
			if (S.Tickets!=1) { Stop(R,TEXT("PERK_TICKET_FAIL")); return; }
			Tap(R,EKeys::Escape);
			++DraftStep;
		}
		else if (DraftStep==3 && R.Elapsed>1.15f)
		{
			if (R.bSpecialPage) { Stop(R,TEXT("PERK_ESCAPE_FAIL")); return; }
			Capture(TEXT("36_back"));
			++DraftStep;
		}
		else if (DraftStep==4 && R.Elapsed>1.32f)
		{
			if (!bCommon) { Tap(R,EKeys::V); }
			++DraftStep;
		}
	}
	else if (S.Room==2 && !bCommon && DraftStep==5 && R.Elapsed>.71f)
	{
		Tap(R,EKeys::V);
		if (R.bSpecialPage || S.CanSpecialize()) { Stop(R,TEXT("PERK_LIMIT_FAIL")); return; }
		Capture(TEXT("37_owned"));
		++DraftStep;
	}
	if (R.Elapsed<=1.60f) { return; }
	const bool bPersonal=S.Room==1 && !bCommon;
	const int32 Slot=bPersonal?0:((PreferredRoute!=INDEX_NONE && S.Room==0)?2:PilotPick(S,PreferredRoute));
	UE_LOG(LogTemp,Display,TEXT("PixelShift DRAFT after=%d available=%d/%d/%d selected=%d special=%d preferred=%d"),
		S.Room+1,S.Offer[0],S.Offer[1],S.Offer[2],bPersonal?Perk:S.Offer[Slot],bPersonal,PreferredRoute);
	Tap(R,Slot==0?EKeys::One:(Slot==1?EKeys::Two:EKeys::Three));
	if (bPersonal && S.Specialization()!=Perk) { Stop(R,TEXT("PERK_SELECT_FAIL")); return; }
	bWasFiring=false;
}

void FShiftPilot::PerkEvents(const FPixelRun& R)
{
	if (bExited) { return; }
	const auto& S=R.Sim;
	if (S.Current==ETool::Gemini && S.State==EState::Fight)
	{
		const auto* Tracked=S.Mobs.FindByPredicate([this](const FParcel& P){ return P.Id==TrackingId && P.Alive(); });
		if (Tracked && Tracked->PushLeft<=0.f)
		{
			const double SlideDistance=FVector::Dist2D(Tracked->Pos,TrackingStart);
			UE_LOG(LogTemp,Display,TEXT("PixelShift SLIDE room=%d id=%d kind=%d hp=%.1f distance=%.2f expected=%.2f"),
				S.Room+1,TrackingId,int32(Tracked->Type),Tracked->HP,SlideDistance,TrackingDistance);
			if (SlideDistance>10.) { Capture(TEXT("67_settle")); }
			TrackingId=INDEX_NONE;
		}
		else if (!Tracked)
		{
			TrackingId=INDEX_NONE;
			for (const FParcel& Mob:S.Mobs)
			{
				if (!Mob.Alive() || Mob.PushLeft<=.10f) { continue; }
				TrackingId=Mob.Id;
				TrackingStart=Mob.Pos;
				TrackingDistance=Mob.CoinPush.Size2D()*FMath::Square(double(Mob.PushLeft)/CoinMotion::PushTime);
				Capture(TEXT("66_push"));
				break;
			}
		}
	}
	else { TrackingId=INDEX_NONE; }
	if (S.Room==0 && S.Wave>0 && Mode==TEXT("Direct"))
	{
		for (const auto& E:S.Events)
		{
			if (E.What==EPulse::Hit || E.What==EPulse::Core || E.What==EPulse::BoxHit)
			{
				const FString Key=E.bSecondary?TEXT("53_side"):TEXT("52_impact");
				if (!Taken.Contains(Key))
				{
					UE_LOG(LogTemp,Display,TEXT("PixelShift FIRST %s at=%.4f flight=%d who=%d amount=%.2f"),
						*Key,S.Age,E.FlightId,E.Who,E.Amount);
					Capture(Key);
				}
			}
		}
	}
	const auto& M=S.Stats;
	if (bPhotos && !bFilm && S.Current==ETool::Tide && S.Has(EPerk::SeekingShot))
	{
		for (const FFlight& F:S.Flights)
		{
			if (F.Type!=EShot::Wave || !F.bSeeking || F.bSecondary || F.Delay>0.f) { continue; }
			const FVector Axis=F.LaunchAxis.GetSafeNormal();
			const double Angle=F.bStationary || F.Velocity.IsNearlyZero()?0.:
				FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Axis,F.Velocity.GetSafeNormal()),-1.,1.)));
			const double ShiftCm=FVector::CrossProduct(F.Pos-F.Landing,Axis).Size();
			if (F.bTurned && !F.bStationary && (Angle>=2.5 || ShiftCm>=8.) && !Taken.Contains(TEXT("fx_steer")))
			{
				UE_LOG(LogTemp,Display,TEXT("PixelShift STEER room=%d flight=%d angle=%.2f side=%.2f"),S.Room+1,F.Id,Angle,ShiftCm);
				SteerAge=0;
				Capture(TEXT("fx_steer"));
			}
			if (!Taken.Contains(TEXT("fx_precision")))
			{
				for (const auto& Hit:S.Events)
				{
					if (Hit.FlightId==F.Id && Hit.What==EPulse::Core && !Hit.bVortexTick && Hit.Who==F.SeekTarget)
					{
						UE_LOG(LogTemp,Display,TEXT("PixelShift PRECISION room=%d flight=%d who=%d amount=%.2f side=%.2f turned=%d"),
							S.Room+1,F.Id,Hit.Who,Hit.Amount,ShiftCm,F.bTurned);
						Capture(TEXT("fx_precision"));
						break;
					}
				}
			}
		}
	}
	const int32 Contacts=M.PierceHits+M.BounceHits+M.Storms;
	if (Contacts>Observed)
	{
		Observed=Contacts;
		if (PersonalAge==INDEX_NONE)
		{
			PersonalAge=0;
			UE_LOG(LogTemp,Display,TEXT("PixelShift ACTION perk=%d room=%d at=%.4f pierce=%d bounce=%d storms=%d"),
				S.Specialization(),S.Room+1,S.Age,M.PierceHits,M.BounceHits,M.Storms);
		}
	}
	if (PersonalAge!=INDEX_NONE)
	{
		switch (PersonalAge++)
		{
		case 0: Capture(TEXT("71_bonus")); break;
		case 1: Capture(TEXT("76_next")); break;
		case 2: Capture(TEXT("77_follow")); break;
		case 4: Capture(TEXT("72_travel")); break;
		case 8: Capture(TEXT("79_again")); break;
		case 13: Capture(TEXT("73_impact")); break;
		case 16: Capture(TEXT("80_streak")); break;
		}
	}
	auto OnScreen=[&R,&S](const FVector& Pos)
	{
		FVector2D Screen;
		int32 Width=0, Height=0;
		R.Player->GetViewportSize(Width,Height);
		return R.Player->ProjectWorldLocationToScreen(Pos,Screen) && Screen.X>Width*.12 && Screen.X<Width*.88 &&
			Screen.Y>Height*.20 && Screen.Y<Height*.78 && S.ViewVisible(S.Input.View,Pos);
	};
	if (S.Playing() && S.Has(EPerk::Drone) && !Taken.Contains(TEXT("fx_drone_bee")) &&
		OnScreen(S.DronePoint()) && S.Mobs.ContainsByPredicate([&OnScreen,&S](const FParcel& P)
			{ return P.Alive() && P.Act!=EAct::Arrive && P.Type==EKind::Bee && OnScreen(P.Center()) &&
				S.Visible(S.Input.Hero,P.Center()) && S.Visible(S.DronePoint(),P.Center()) &&
				S.Visible(S.Input.View,P.Center()) && FVector::DistSquared(P.Center(),S.Input.Hero)<1400.*1400.; }))
	{ Capture(TEXT("fx_drone_bee")); }
	for (const auto& E:S.Events)
	{
		if (E.What==EPulse::Burst && E.PerkSource!=EPerkSource::None)
		{
			const int32 Index=int32(E.PerkSource)-1;
			if (Index>=0 && Index<int32(UE_ARRAY_COUNT(RouteAges)) && RouteAges[Index]==INDEX_NONE)
			{
				UE_LOG(LogTemp,Display,TEXT("PixelShift ROUTE_HIT card=%d room=%d age=%.3f effect=%d who=%d amount=%.2f onscreen=%d"),
					int32(EPerk::Orbit)+Index,S.Room+1,E.EffectTime,E.EffectId,E.Who,E.Amount,OnScreen(E.Pos));
				if (OnScreen(E.Pos))
				{
					RouteAges[Index]=0;
					Capture(FString::Printf(TEXT("fx_route%d_00"),Index+int32(EPerk::Orbit)));
				}
			}
		}
		if (E.bArc)
		{
			if (ArcAge<0) { ArcAge=0; }
			Capture(TEXT("86_arc"));
			if (bPhotos && !bFilm && OnScreen(E.End) && OnScreen(E.Pos))
			{
				if (VisibleArcAge<0) { VisibleArcAge=0; Capture(TEXT("fx_chain_00")); }
				if (OverlapAge<0 && S.Events.ContainsByPredicate([](const FFeedback& Hit){ return Hit.bBounced; }))
				{ OverlapAge=0; Capture(TEXT("fx_together_00")); }
			}
		}
		if (E.What==EPulse::Explosion)
		{
			if (BlastAge<0) { BlastAge=0; }
			Capture(TEXT("87_explosion"));
			if (bPhotos && !bFilm && VisibleBlastAge<0 && OnScreen(E.Pos))
			{ VisibleBlastAge=0; Capture(TEXT("fx_flare_00")); }
		}
		if (E.bDeathBurst) { Capture(TEXT("87_burst")); }
		if (E.bBlocked) { Capture(TEXT("88_blocked")); }
		if (!E.bPierced && !E.bVortexTick && !E.bBounced) { continue; }
		FVector2D Screen;
		int32 Width=0,Height=0;
		R.Player->GetViewportSize(Width,Height);
		if (R.Player->ProjectWorldLocationToScreen(E.Pos,Screen) && Screen.X>Width*.08 && Screen.X<Width*.92 &&
			Screen.Y>Height*.20 && Screen.Y<Height*.79 && S.ViewVisible(S.Input.View,E.Pos))
		{
			Capture(TEXT("75_visible"));
		}
		if (E.bVortexTick) { Capture(TEXT("74_vortex")); }
	}
	// Follow a surviving target. Earlier checks keep priority over these extra stills.
	if (!bPhotos || bFilm || Mode!=TEXT("Perk") || PreferredRoute!=INDEX_NONE || !S.Playing()) { return; }
	for (int32 Index=0; Index<int32(UE_ARRAY_COUNT(ReactionSamples)); ++Index)
	{
		auto& Sample=ReactionSamples[Index];
		if (Sample.Frame>=12) { continue; }
		const TCHAR* Group=Index?TEXT("boss"):TEXT("mob");
		const FParcel* Focus=nullptr;
		if (Sample.Who==INDEX_NONE)
		{
			if (FScreenshotRequest::IsScreenshotRequested()) { continue; }
			for (const FFeedback& Hit:S.Events)
			{
				if (Hit.What!=EPulse::Hit || Hit.bSecondary || Hit.bVortexTick || Hit.bBounced || Hit.Amount<=0.f) { continue; }
				Focus=S.Mobs.FindByPredicate([&](const FParcel& P)
				{
					return P.Id==Hit.Who && P.Alive() && (P.Type==EKind::Boss)==(Index!=0) && OnScreen(P.Center());
				});
				if (Focus) { Sample.Who=Focus->Id; break; }
			}
			if (!Focus) { continue; }
		}
		else
		{
			Focus=S.Mobs.FindByPredicate([&Sample](const FParcel& P){ return P.Id==Sample.Who && P.Alive(); });
			if (!Focus) { Sample.Frame=12; continue; }
		}
		const int32 Frame=++Sample.Frame;
		if (Frame!=0 && Frame!=1 && Frame!=2 && Frame!=3 && Frame!=5 && Frame!=8 && Frame!=12) { continue; }
		if (!OnScreen(Focus->Center()) || FScreenshotRequest::IsScreenshotRequested()) { continue; }
		const FString Key=FString::Printf(TEXT("fx_contact_%s_%02d"),Group,Frame);
		Capture(Key);
		if (Taken.Contains(Key))
		{
			UE_LOG(LogTemp,Display,TEXT("PixelShift REACTION frame=%s room=%d age=%.4f who=%d kind=%d hp=%.2f"),
				*Key,S.Room+1,S.Age,Sample.Who,int32(Focus->Type),Focus->HP);
		}
	}
}

void FShiftPilot::TraceArt(const FPixelRun& R) const
{
	if (FilmIndex==0 || bExited) { return; }
	for (const auto& E:R.Sim.Events)
	{
		const TCHAR* Name=nullptr;
		switch (E.What)
		{
			case EPulse::Fire: Name=TEXT("cast"); break;
			case EPulse::Hit: Name=TEXT("hit"); break;
			case EPulse::Core: Name=TEXT("core"); break;
			case EPulse::Burst: Name=TEXT("splash"); break;
			case EPulse::Explosion: Name=TEXT("explosion"); break;
			case EPulse::Kill: Name=TEXT("break"); break;
			case EPulse::BoxHit: Name=TEXT("crate"); break;
			case EPulse::Open: Name=TEXT("open"); break;
			case EPulse::Reload: Name=TEXT("filled"); break;
			case EPulse::Land: Name=TEXT("land"); break;
			default: continue;
		}
		UE_LOG(LogTemp,Display,TEXT("PixelShift ART %s frame=%04d age=%.4f event=%s device=%d who=%d amount=%.1f distance=%.1f"),
			*Mode,FilmIndex-1,R.Sim.Age,Name,int32(E.Device),E.Who,E.Amount,FVector::Dist(E.Pos,R.Sim.Input.Origin));
	}
}

void FShiftPilot::ArtPass(FPixelRun& R,float Dt)
{
	// Only normal controls. Keep the shoulder camera, hit boxes and encounter live.
	auto& S=R.Sim;
	const bool bBox=Mode==TEXT("ArtBox");
	const bool bFree=Mode==TEXT("ArtFree");
	const bool bNear=Mode.EndsWith(TEXT("Near"));
	const float Begin=bFree?2.2f:(bNear?2.62f:((S.Current==ETool::Tide)?1.78f:1.38f));
	if (S.Age>Begin+3) { Stop(R,TEXT("ART_TIMEOUT")); return; }
	if (Stage==3 && Wait<=0)
	{
		const bool bOK=bBox ? S.Stats.Seals>0 : bFree ? S.Stats.Damage==0 :
			S.Stats.Filled>=1 && S.Full() && S.Stats.Hits[int32(S.Current)]>0;
		Stop(R,bOK?TEXT("ART"):TEXT("ART_FAIL"));
		return;
	}
	if (S.Age>=Begin-.22f && bFilm) { Capture(FString::Printf(TEXT("film_%04d"),FilmIndex++)); }
	const auto* Target=S.Mobs.FindByPredicate([this](const FParcel& P){ return CoinTarget<0 || P.Id==CoinTarget; });
	if (Stage<=1 && Target)
	{
		CoinTarget=Target->Id;
		FVector Point=S.Current==ETool::Tide?Target->Center():Target->Core()+FVector(0,0,43);
		if (bBox)
		{
			const auto* Box=S.Boxes.FindByPredicate([](const FBlock& B){ return B.Sealed(); });
			if (Box) { Point=Box->Center; }
		}
		if (bFree) { Point=S.Input.Hero+FVector(2200.,0.,750.); }
		const FRotator Delta=((Point-S.Input.View).Rotation()-S.Input.Ray.Rotation()).GetNormalized();
		if (!bFree || S.Age<Begin-.27f)
		{
			R.Player->SetControlRotation((R.Player->GetControlRotation()+Delta*(bFree?.45f:1.f)).GetNormalized());
		}
	}
	if (Stage==0 && S.Age>=Begin)
	{
		Tap(R,EKeys::LeftMouseButton);
		Stage=1;
	}
	if (Stage==1)
	{
		const int32 Goal=S.Current==ETool::Falcon?3:1;
		if (S.Stats.Fired[int32(S.Current)]>=Goal)
		{
			Tap(R,EKeys::LeftMouseButton,true);
			Stage=(bBox || bFree)?3:2;
			Wait=Stage==3?1.f:.22f;
		}
	}
	else if (Stage==2 && !S.InTransit())
	{
		Wait-=Dt;
		if (Wait<=0)
		{
			Tap(R,EKeys::R);
			Stage=3;
			Wait=S.Current==ETool::Tide?1.62f:1.32f;
		}
	}
	else if (Stage==3) { Wait-=Dt; }
}

void FShiftPilot::ContactPass(FPixelRun& R,float Dt)
{
	const FVector Pos=R.Hero->GetActorLocation();
	const FVector Goal(1040,0,0);
	const double Gap=FVector::Dist2D(Pos,Goal);
	ClosestBoss=FMath::Min(ClosestBoss,Gap);
	if (Stage<=3) { R.Hero->AddMovementInput((Goal-Pos).GetSafeNormal2D()); }
	if (Stage==0)
	{
		if (bWasFiring) { Tap(R,EKeys::LeftMouseButton,true); bWasFiring=false; }
		if (!R.bAssist) { Tap(R,EKeys::F1); }
		if (Gap>270 && R.Sim.Age<12) { return; }
	}
	Wait-=FMath::Min(Dt,.10f);
	if (Wait>0) { return; }
	auto Picture=[&](const TCHAR* Name,float Delay)
	{
		Capture(Name);
		UE_LOG(LogTemp,Display,TEXT("PixelShift CONTACT %s distance=%.3f min=%.3f hero=%s camera=%s assist=%d"),
			Name,Gap,ClosestBoss,*Pos.ToString(),*R.Sim.Input.View.ToString(),R.bAssist);
		Wait=Delay;
	};
	switch (Stage)
	{
		case 0: Picture(TEXT("70_approach"),.52f); break;
		case 1: Picture(TEXT("71_hold"),.42f); break;
		case 2: Tap(R,EKeys::SpaceBar); Wait=.29f; break;
		case 3: Picture(TEXT("72_jump"),.78f); Tap(R,EKeys::SpaceBar,true); break;
		case 4:
			if (R.bAssist) { Tap(R,EKeys::F1); }
			R.Player->SetControlRotation(FRotator(-4,180,0));
			Wait=.45f;
			break;
		case 5: Picture(TEXT("73_turn"),.25f); break;
		case 6: R.Player->SetControlRotation(FRotator(-4,0,0)); Wait=.44f; break;
		case 7: Picture(TEXT("74_return"),.35f); break;
		default: Stop(R,ClosestBoss>=260 && ClosestBoss<275?TEXT("CONTACT"):TEXT("CONTACT_FAIL")); return;
	}
	++Stage;
}

void FShiftPilot::Tick(FPixelRun& R,float Dt)
{
	bCaptureAudio=false;
	if (bExited) { return; }
	const double Now=FPlatformTime::Seconds();
	const float Wall=Now-LastFrame;
	LastFrame=Now;
	if (R.bPause) { Dt=FMath::Clamp(Wall,.001f,.08f); }
	Clock+=FMath::Min(Dt,.12f);
	auto& S=R.Sim;
	if (S.Playing() && !R.bPause && !bDesk)
	{
		++Frames;
		FrameTimes.Add(Wall);
		Slow+=Wall>.10f;
		Longest=FMath::Max(Longest,Wall);
	}
	if ((Now-Started)>(bDesk?5400:3600)) { Stop(R,TEXT("TIMEOUT")); return; }
	if (Clock<3.6f) { return; }
	if (bFilm && bPerk) { FilmPerk(R); }
	if (bPerk && !bFilm)
	{
		auto Follow=[this](int32& Age,const TCHAR* Effect)
		{
			if (Age<0 || Age>18) { return; }
			++Age;
			if (Age==2 || Age==5 || Age==8 || Age==12 || Age==17)
			{ Capture(FString::Printf(TEXT("fx_%s_%02d"),Effect,Age)); }
		};
		Follow(ArcAge,TEXT("arc"));
		Follow(BlastAge,TEXT("blast"));
		Follow(VisibleArcAge,TEXT("chain"));
		Follow(VisibleBlastAge,TEXT("flare"));
		Follow(OverlapAge,TEXT("together"));
		Follow(SteerAge,TEXT("steer"));
		for (int32 Id=0;Id<int32(UE_ARRAY_COUNT(RouteAges));++Id)
		{
			if (RouteAges[Id]>=0 && RouteAges[Id]<19) { Follow(RouteAges[Id],*FString::Printf(TEXT("route%d"),Id+int32(EPerk::Orbit))); }
		}
		if (PreferredRoute!=INDEX_NONE && Mode==TEXT("Perk") && S.Room>=2)
		{
			const int32 RouteIndex=PreferredRoute-int32(EPerk::Orbit);
			const bool bShown=RouteAges[RouteIndex]>=19;
			const bool bShowBoth=PreferredRoute!=int32(EPerk::Drone) || Taken.Contains(TEXT("fx_drone_bee")) || S.Room>=4;
			if (bShown && bShowBoth) { Stop(R,TEXT("ROUTE")); return; }
			if (S.Room>=6) { Stop(R,TEXT("ROUTE_MISSED")); return; }
		}
	}
	if (bDesk)
	{
		if (Sequence<0) { Sequence=0; }
		Desk(R,Dt);
		return;
	}
	if (Mode==TEXT("Shelf")) { Shelf(R,Dt); return; }
	if (Mode==TEXT("Audio"))
	{
		// Isolate the actual cooked cues on the device, then exercise mute across a map change.
		if (Clock<4.9f) { return; }
		Wait-=Dt;
		if (Wait>0) { return; }
		static const FName Cues[]={TEXT("Staple"),TEXT("Launch"),TEXT("Puff"),TEXT("Hit"),TEXT("Core"),
			TEXT("Arc"),TEXT("Blast"),TEXT("Hurt"),TEXT("Gather"),TEXT("Drip"),TEXT("Pierce"),TEXT("Bounce"),TEXT("Pop"),
			TEXT("Slash"),TEXT("Cinder"),TEXT("Thunder"),TEXT("Bot")};
		// Hit and Pop use the Falcon's direct, non-piercing mix.
		static constexpr float Gains[]={.37f,.55f,.55f,.42f,.44f,.44f,.50f,.54f,.24f,.105f,.30f,.36f,.34f,
			.24f,.14f,.33f,.20f};
		static_assert(UE_ARRAY_COUNT(Cues)==UE_ARRAY_COUNT(Gains));
		constexpr int32 Total=int32(UE_ARRAY_COUNT(Cues));
		UE_LOG(LogTemp,Display,TEXT("PixelShift LISTEN step=%d muted=%d music=%d volume=%.2f time=%.3f isolated=%d mix=2"),
			Stage,R.bMuted,R.Track.IsValid() && R.Track->IsPlaying(),FApp::GetVolumeMultiplier(),Clock,Total);
		Wait=.95f;
		if (Stage==0) { R.Music(NAME_None); }
		else if (Stage<=Total) { R.Sfx(Cues[Stage-1],Gains[Stage-1]); }
		else if (Stage==Total+1) { Tap(R,EKeys::M); Tap(R,EKeys::Three); }
		else if (Stage==Total+2)
		{
			if (!R.bMuted || R.Track.IsValid() || !S.Playing()) { Stop(R,TEXT("MUTE_FAIL")); return; }
			Tap(R,EKeys::M);
		}
		else if (Stage==Total+3)
		{
			if (R.bMuted || !R.Track.IsValid() || !R.Track->IsPlaying()) { Stop(R,TEXT("RESTORE_FAIL")); return; }
			Tap(R,EKeys::LeftMouseButton); Tap(R,EKeys::LeftMouseButton,true);
		}
		else { Stop(R,S.Stats.VortexShots==1?TEXT("AUDIO"):TEXT("AUDIO_FAIL")); return; }
		++Stage;
		return;
	}
	if (S.State==EState::Lobby)
	{
		Capture(TEXT("00_lobby"));
		if (Clock<4.6f) { return; }
		if (Mode==TEXT("Lobby")) { Stop(R,TEXT("lobby")); return; }
		const bool bCoin=Mode==TEXT("Gemini") || Mode==TEXT("Coin") || Mode==TEXT("Reload") || Mode.StartsWith(TEXT("ArtGemini")) ||
			Mode==TEXT("ArtBox") || Mode==TEXT("ArtFree");
		const bool bTide=Mode==TEXT("Tide") || Mode==TEXT("Vortex") || Mode.StartsWith(TEXT("ArtTide"));
		if (bPerk) { Tap(R,Perk==SpecialFirst?EKeys::One:(Perk==SpecialFirst+1?EKeys::Two:EKeys::Three)); }
		else { Tap(R,bCoin?EKeys::Two:(bTide?EKeys::Three:EKeys::One)); }
		return;
	}
	if (S.Current!=R.Initial) { Stop(R,TEXT("LOCK_FAIL")); return; }
	if (S.WonOrLost())
	{
		if (S.State==EState::Victory && R.Elapsed>.25f) { Capture(TEXT("89_pop")); }
		if (R.Elapsed>.95f) { Capture(S.State==EState::Victory?TEXT("90_victory"):TEXT("91_loss")); }
		if (R.Elapsed>2.f)
		{
			if (S.CanStartEndless() && EndlessGoal>0)
			{
				const auto Owned=S.Owned;
				const int32 Seed=S.Seed, Score=S.Stats.Score;
				const auto Tool=S.Current;
				Tap(R,EKeys::Enter);
				if (!S.Playing() || S.EndlessWave()!=1 || S.HP!=S.MaxHP || !S.Full() || R.bMenu ||
					Owned!=S.Owned || Seed!=S.Seed || Score!=S.Stats.Score || Tool!=S.Current || S.Stats.BossKills!=3)
				{
					Stop(R,TEXT("CONTINUE_FAIL")); return;
				}
				bWasFiring=false;
				return;
			}
			if (Mode==TEXT("Fail") && Stage==0)
			{
				Tap(R,EKeys::Enter); Stage=1;
				return;
			}
			Stop(R,S.State==EState::Victory?TEXT("WON"):TEXT("LOST"));
		}
		return;
	}
	if (S.State==EState::Choice)
	{
		if (S.FirstWaveDraft())
		{
			if (R.Elapsed>.30f && !bDraftChecked)
			{
				Tap(R,EKeys::V); Tap(R,EKeys::Tab); Tap(R,EKeys::G);
				if (R.bSpecialPage || S.Tickets!=1 || S.bRequest || S.Offer[0]!=5 || S.Offer[1]!=6 || S.Offer[2]!=7)
				{
					Stop(R,TEXT("OPENING_MENU_FAIL")); return;
				}
				bDraftChecked=true;
				Capture(TEXT("30_opening"));
			}
			if (R.Elapsed>.80f)
			{
				const FInput Before=S.Input;
				const float HP=S.HP,Shield=S.Shield;
				const auto Tool=S.Current;
				const int32 Count=S.Count();
				const auto Crates=S.Boxes;
				Tap(R,Opening==5?EKeys::One:Opening==6?EKeys::Two:EKeys::Three);
				if (S.Room || S.State!=EState::Between || !S.Has(EPerk(Opening)) || S.Owned.Num()!=1 || R.bMenu ||
					S.HP!=HP || S.Shield!=Shield || S.Current!=Tool || S.Count()!=Count || S.Input.Hero!=Before.Hero ||
					!S.Input.Ray.Equals(Before.Ray) || Crates.Num()!=S.Boxes.Num())
				{
					Stop(R,TEXT("OPENING_KEEP_FAIL")); return;
				}
				for (int32 I=0;I<Crates.Num();++I)
				{
					if (Crates[I].Health!=S.Boxes[I].Health) { Stop(R,TEXT("OPENING_CRATE_FAIL")); return; }
				}
				bWasFiring=false;
			}
			return;
		}
		if (S.IsEndless() && R.Elapsed>.4f)
		{
			Tap(R,EKeys::G);
			if (S.bRequest || S.CanRequest() || S.CanStartEndless()) { Stop(R,TEXT("ENDLESS_REQUEST_FAIL")); return; }
			Capture(TEXT("94_endless_draft"));
		}
		if (bPerk) { PerkDraft(R); return; }
		if (S.Room==1 && Mode.StartsWith(TEXT("Dispatch")) && R.Elapsed>.54f)
		{
			if (!S.bRequest) { Tap(R,EKeys::G); }
			if (R.Elapsed>.69f) { Capture(TEXT("81_requested")); }
		}
		if (R.Elapsed>.35f) { Capture(FString::Printf(TEXT("3%d_offer"),S.Room+1)); }
		if (S.Room==0 && S.Tickets && R.Elapsed>.85f) { Tap(R,EKeys::Tab); Tap(R,EKeys::G); }
		if (S.Room==0 && !S.Tickets && R.Elapsed>1.10f) { Capture(TEXT("34_reroll")); }
		if (R.Elapsed>1.6f)
		{
			const int32 Slot=PilotPick(S);
			Tap(R,Slot==0?EKeys::One:(Slot==1?EKeys::Two:EKeys::Three));
			bWasFiring=false;
		}
		return;
	}
	if (S.State==EState::Cleared)
	{
		if (R.Elapsed>.21f) { Capture(S.FirstWaveDraft()?TEXT("20_wave"):TEXT("21_clear")); }
		return;
	}
	if (!S.Playing()) { return; }
	if (S.IsEndless() && EndlessGoal>0)
	{
		if (S.Age>1.15f) { Capture(TEXT("93_endless")); }
		if (S.EndlessWave()>=EndlessGoal && S.Age>2.1f)
		{
			if (!R.bPause) { Tap(R,EKeys::P); Wait=.32f; return; }
			Capture(TEXT("95_endless_pause"));
			Wait-=Dt;
			if (Wait<=0)
			{
				UE_LOG(LogTemp,Display,TEXT("PixelShift ENDLESS_EXIT wave=%d score=%d boss=%d owned=%d tool=%d kills=%d time=%.2f hp=%.1f"),
					S.EndlessWave(),S.Stats.Score,S.Stats.BossKills,S.Owned.Num(),int32(S.Current),S.Stats.Kills,S.Stats.Time,S.HP);
				const auto Completed=S;
				Tap(R,EKeys::H);
				Stop(R,S.State==EState::Lobby && !R.bStarted && !R.bPause && R.bMenu?TEXT("ENDLESS"):TEXT("HOME_FAIL"),&Completed);
			}
			return;
		}
	}
	if (S.Room==2 && S.bExpress && Mode.StartsWith(TEXT("Dispatch")))
	{
		if (S.bRushFirst) { Capture(TEXT("83_first")); }
		else if (S.RushFirstAvailable() && S.Age>1.00f) { Capture(TEXT("82_opportunity")); }
		else if (!S.RushFirstAvailable() && S.Age>1.43f) { Capture(TEXT("84_missed")); }
	}
	if (S.Age>.84f) { Capture(FString::Printf(TEXT("1%d_open"),S.Room+1)); }
	if (S.Age<1.05f) { return; }
	if (S.Room==0 && S.Wave && S.State==EState::Fight && S.Owned.Num())
	{
		if (R.Banner>0) { Capture(TEXT("38_applied")); }
		if (ShotAge<0 && S.Flights.ContainsByPredicate([](const FFlight& F){return F.PlayerCast() && F.Delay<=0;})) { ShotAge=0; }
		if (ShotAge>=0)
		{
			switch (ShotAge++)
			{
			case 0: Capture(TEXT("39_launch")); break;
			case 1: Capture(TEXT("40_shot")); break;
			case 2: Capture(TEXT("51_mid")); break;
			case 3: Capture(TEXT("41_arc")); break;
			case 7: Capture(TEXT("46_land")); break;
			case 14: Capture(TEXT("47_burst")); break;
			case 35: Capture(TEXT("48_sustain")); break;
			}
		}
		if (Mode==TEXT("Direct") && ShotAge>37) { Stop(R,TEXT("DIRECT")); return; }
	}
	if (S.Flights.ContainsByPredicate([&S](const FFlight& F)
		{ return F.Type==EShot::Drop && F.Life>0 && FVector::DistSquared2D(S.Input.Hero,F.Landing)<FMath::Square(DangerRadius); }))
	{
		Capture(TEXT("49_warning"));
		if (IsBossRoom(S.Room)) { Capture(TEXT("50_warning")); }
	}
	if (bArt) { ArtPass(R,Dt); return; }
	if (Mode==TEXT("Reload")) { ReloadPass(R,Dt); return; }
	if (Mode==TEXT("Vortex")) { VortexPass(R); return; }
	if (Mode==TEXT("Coin")) { CoinPass(R,Dt); return; }
	if (Mode==TEXT("Contact") && IsBossRoom(S.Room)) { ContactPass(R,Dt); return; }
	if (Mode==TEXT("Still"))
	{
		if (S.Age>6.f) { Capture(TEXT("06_six")); }
		if (S.Age>8.f) { Capture(TEXT("08_eight")); }
		if (S.Age>9.f) { Capture(TEXT("09_nine")); }
		if (S.Age>10.f) { Capture(TEXT("10_ten")); }
		if (S.Age>11.f) { Capture(TEXT("11_eleven")); }
		if (S.Age>12.f) { Capture(TEXT("12_twelve")); }
		if (S.Age>13.f) { Capture(TEXT("13_thirteen")); }
		if (S.Age>13.7f) { Stop(R,TEXT("STILL")); }
		return;
	}
	if (Mode==TEXT("Fail"))
	{
		if (R.Ouch>.35f) { Capture(TEXT("28_hurt")); }
		if (Stage==1 && S.Age>2) { Stop(R,TEXT("RETRY")); }
		return;
	}
	if (Mode==TEXT("Look"))
	{
		if (S.Age>1.2f && Stage==0) { Tap(R,EKeys::P); Stage=1; }
		if (Stage==1)
		{
			Capture(TEXT("04_pause"));
			if (Clock>6.6f) { Tap(R,EKeys::P); Stage=2; }
			return;
		}
		if (S.Age>1.8f && Stage==2) { Tap(R,EKeys::Two); Stage=3; }
		if (S.Age>2.26f) { Capture(TEXT("06_locked_two")); }
		if (S.Age>2.6f && Stage==3) { Tap(R,EKeys::Three); Stage=4; }
		if (S.Age>3.01f) { Capture(TEXT("07_locked_three")); }
		if (R.Ouch>.35f) { Capture(TEXT("09_hurt")); }
		if (S.Age>6.1f) { Stop(R,TEXT("LOOK")); }
		return;
	}

	if (S.Room!=LastRoom)
	{
		LastRoom=S.Room;
		UE_LOG(LogTemp,Display,TEXT("PixelShift CHECK zone=%d tool=%d endless=%d mobs=%d health=%.3f attack=%.3f"),
			S.Room+1,int32(S.Current),S.EndlessWave(),S.Mobs.Num(),HealthScale(S.Room,EKind::Runner),DamageScale(S.Room));
	}
	if (!bPauseShot && S.Room==CampaignRooms-1 && S.Age>2.f)
	{
		if (!R.bPause) { Tap(R,EKeys::P); Wait=.38f; return; }
		Capture(TEXT("85_late_pause")); Wait-=Dt;
		if (Wait<=0) { Tap(R,EKeys::P); bPauseShot=true; bWasFiring=false; }
		return;
	}
	if (R.Ouch>.35f) { Capture(TEXT("26_hurt")); }
	if (S.Refill>.2f) { Capture(TEXT("27_reload")); }
	if (S.Mobs.ContainsByPredicate([&S](const FParcel& P){return S.BetweenHeroAndCamera(P);})) { Capture(TEXT("29_cutaway")); }
	if (S.Age>6.f) { Capture(FString::Printf(TEXT("5%d_six"),S.Room+1)); }
	if (S.Age>14.f) { Capture(FString::Printf(TEXT("6%d_mid"),S.Room+1)); }
	if (S.Stats.Kills>0 && R.Kill>.16f) { Capture(TEXT("24_kill")); }
	if (R.Reticle>0) { Capture(TEXT("22_hit")); }
	for (const FBlock& Box:S.Boxes)
	{
		if (Box.bCameraCut && Box.Active())
		{
			Capture(Box.Sealed()?TEXT("30_crate_cut"):TEXT("31_cargo_cut"));
			if (S.Room==1) { Capture(TEXT("32_cold_cut")); }
			break;
		}
	}
	if (S.BossFlags>0) { Capture(TEXT("42_wave")); }
	if (S.BossFlags>=3 && S.Mobs.Num()>1) { Capture(TEXT("43_boss")); }
	if (bPhotos && IsBossRoom(S.Room))
	{
		// The phase-change shot can coincide with a warning. Keep a separate
		// pair of live frames to check the boss silhouette during a hit.
		if (const FParcel* Boss=S.Boss(); Boss && Boss->Act!=EAct::Arrive)
		{
			if (Boss->Flash>.07f) { Capture(TEXT("44_boss_hit")); }
			else if (Taken.Contains(TEXT("44_boss_hit")) && Boss->Flash<=0) { Capture(TEXT("45_boss_rest")); }
		}
	}
	if (S.Flights.ContainsByPredicate([](auto& F){return F.Type==EShot::Drop && F.Progress()>.4f;})) { Capture(TEXT("25_zone")); }

	const FParcel* Target=S.Focus(true);
	const bool bOrder=S.RushFirstAvailable() && Mode.StartsWith(TEXT("Dispatch"));
	if (bOrder && Mode!=TEXT("DispatchPlain"))
	{
		const auto* Red=S.Mobs.FindByPredicate([](const FParcel& P){ return P.Alive() && P.Type==EKind::Rush; });
		if (Red && S.Visible(S.Input.Hero,Red->Center()) && S.ViewVisible(S.Input.View,Red->Center())) { Target=Red; }
	}
	// A projectile can only chain through the live encounter. Use identical
	// steering with and without a specialization in the paired trials.
	if (bPerk && S.Room>0 && S.Current==ETool::Gemini && S.Refill<=0)
	{
		double Best=DBL_MAX;
		for (const auto& P:S.Mobs)
		{
			if (!P.Alive() || !S.ViewVisible(S.Input.View,P.Center()) || !S.Visible(S.Input.Hero,P.Center())) { continue; }
			const double D=FVector::DistSquared2D(P.Pos,S.Input.Hero);
			if (D>=Best) { continue; }
			for (const auto& N:S.Mobs)
			{
				if (N.Id!=P.Id && N.Alive() && FVector::DistSquared(P.Center(),N.Center())<600.*600. &&
					S.Visible(P.Center(),N.Center())) { Best=D; Target=&P; break; }
			}
		}
	}
	const bool bBox=S.Room==0 && S.Age<2.5f && !S.Stats.Seals;
	FVector AimPoint(0);
	bool bHasPoint=false;
	if (bBox)
	{
		for (const auto& Box:S.Boxes) { if (Box.Sealed()) { AimPoint=Box.Center; bHasPoint=true; break; } }
	}
	if (!bHasPoint && Target)
	{
		AimPoint=S.Current==ETool::Tide && Target->Type!=EKind::Boss?Target->Center():Target->Core();
		bHasPoint=true;
	}
	if (bHasPoint)
	{
		const FRotator Delta=((AimPoint-S.Input.View).Rotation()-S.Input.Ray.Rotation()).GetNormalized();
		auto A=R.Player->GetControlRotation().GetNormalized();
		A.Yaw+=FMath::Clamp(Delta.Yaw,-300.*Dt,300.*Dt);
		A.Pitch=FMath::Clamp(A.Pitch+FMath::Clamp(Delta.Pitch,-235.*Dt,235.*Dt),-65.,52.);
		R.Player->SetControlRotation(A);
	}
	const float Dist=Target?float(FVector::Dist2D(Target->Pos,S.Input.Hero)):0;
	const bool bShort=S.Current==ETool::Tide;
	if (!bBox)
	{
		const float Toward=!Target? .77f:(Dist>(bShort?700:1300)?.83f:(Dist<355?-.55f:0));
		const float Across=FMath::Sin(Clock*1.65f)>.0f?1.f:-1.f;
		Move(R,Toward,Across*(Target?.74f:.92f));
	}
	if (!bHasPoint && S.Count()>0 && !S.Full() && S.Refill<=0.f && !S.InTransit() && S.LastFire>.45f) { Tap(R,EKeys::R); }
	const bool bAligned=bHasPoint &&
		FVector::DotProduct((AimPoint-S.Input.View).GetSafeNormal(),S.Input.Ray)>(bPerk && S.Room>0?.997:.979);
	const bool bWant=bAligned && (!bShort || (bBox?S.CanReachBox(S.Aim()):(Target && S.CanSweep(*Target))));
	if (bWant!=bWasFiring) { Tap(R,EKeys::LeftMouseButton,!bWant); bWasFiring=bWant; }
	if (S.Age>200.f || S.Stats.Time>2400.f) { Capture(TEXT("stalled")); Stop(R,TEXT("STALLED")); }
}
#endif
