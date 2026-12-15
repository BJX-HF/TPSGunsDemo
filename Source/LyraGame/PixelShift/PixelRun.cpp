#include "PixelRun.h"

#include "PixelShiftStage.h"
#include "PixelShiftDepot.h"
#include "PixelShiftPlayer.h"
#include "ShiftPilot.h"
#include "ShiftLens.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/LyraCameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Sound/SoundWave.h"

using namespace Shift;

FPixelRun::FPixelRun(APixelShiftStage& Stage) : Scene(Stage), Depot(*Stage.Depot)
{
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(),TEXT("PixelPilot")) || FParse::Param(FCommandLine::Get(),TEXT("PixelDesk")))
	{
		Pilot=MakeShared<FShiftPilot>();
	}
#endif
	// Register the display meshes during BeginPlay while the player is still loading.
	BuildRoom(0,true);
	for (const FParcel& Parcel:Showcase)
	{
		PoseMob(Rigs.Add(Parcel.Id,MakeRig(Kind(Parcel.Type).Mesh)),Parcel);
	}
}

void FPixelRun::Finish()
{
	if (Track.IsValid()) { Track->Stop(); }
	if (Holder.IsValid()) { Holder->SetActorHiddenInGame(false); }
}

void FPixelRun::EnterMenu(bool Menu)
{
	if (!Player.IsValid()) { return; }
	auto& PC=*Player.Get();
	bMenu=Menu;
	PC.ResetIgnoreMoveInput();
	PC.ResetIgnoreLookInput();
	PC.SetShowMouseCursor(Menu);
	if (Menu)
	{
		bFiring=bTap=false;
		PC.SetIgnoreMoveInput(true);
		PC.SetIgnoreLookInput(true);
		PC.SetInputMode(FInputModeGameAndUI().SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock).SetHideCursorDuringCapture(false));
		if (!bPause && Hero.IsValid() && Hero->GetMovementComponent()) { Hero->GetMovementComponent()->StopMovementImmediately(); }
	}
	else
	{
		PC.SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false));
	}
}

void FPixelRun::ShowLobby()
{
	if (bPause) { UGameplayStatics::SetGamePaused(&Scene,false); }
	bInspecting=false;
	bLeftTurn=bRightTurn=false;
	bPause=false;
	bStarted=false;
	bSpecialPage=false;
	Sim=FSimulation();
	if (Showcase.IsEmpty()) { BuildRoom(0,true); }
	Elapsed=0;
	ACameraActor* Camera=Portrait.Get();
	if (!Camera)
	{
		Camera=Scene.GetWorld()->SpawnActor<ACameraActor>(FVector(-1080,-205,143),FRotator(-2,0,0));
		Portrait=Camera;
	}
	if (Camera)
	{
		Camera->SetActorLocationAndRotation(FVector(-1080,-205,143),FRotator(-2,0,0));
		Camera->GetCameraComponent()->PostProcessBlendWeight=0.f;
		Camera->GetCameraComponent()->FieldOfView=65.f;
		Camera->GetCameraComponent()->bConstrainAspectRatio=false;
		Camera->GetCameraComponent()->bOverrideAspectRatioAxisConstraint=false;
		Player->SetViewTarget(Camera);
		// The stage ticks after the normal camera update. Draw the lobby from its own camera this frame.
		if (APlayerCameraManager* Manager=Player->PlayerCameraManager)
		{
			Manager->SetGameCameraCutThisFrame();
			Manager->UpdateCamera(0.f);
		}
	}
	EnterMenu(true);
	Music(TEXT("Lobby"));
}

void FPixelRun::ResetPose()
{
	ResetAssistSelection();
	if (!Hero.IsValid()) { return; }
	auto* Pawn=Hero.Get();
	float High=96;
	if (auto* Character=Cast<ACharacter>(Pawn))
	{
		High=Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3;
		Character->GetCharacterMovement()->StopMovementImmediately();
	}
	Pawn->SetActorLocationAndRotation(FVector(-1260,0,High),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
	Player->SetViewTarget(Pawn);
	Player->SetControlRotation(FRotator(-3.7,-1.1,0));
	StartDelay=.14f;
}

void FPixelRun::Start(ETool Id,int32 Seed)
{
	if (bPause) { UGameplayStatics::SetGamePaused(&Scene,false); }
	bInspecting=bLeftTurn=bRightTurn=false;
	Initial=Id;
	bStarted=true;
	bSpecialPage=false;
	bPause=false;
	bAssisted=bAuto||bAssist;
	Elapsed=0;
	Sim.Start(Seed,Id);
	BuildRoom(0);
	ResetPose();
	EnterMenu(false);
	Music(TEXT("Shift"));
	UE_LOG(LogTemp,Display,TEXT("PixelShift BEGIN seed=%d tool=%d"),Seed,int32(Id));
}

void FPixelRun::Pause(bool Paused)
{
	// Freeze gravity, character and camera animation as well as encounter time.
	// InputKey still receives pause/menu controls while the world is paused.
	if (!UGameplayStatics::SetGamePaused(&Scene,Paused))
	{
		UE_LOG(LogTemp,Warning,TEXT("PixelShift could not change engine pause to %d"),Paused);
	}
	bPause=Paused;
	EnterMenu(Paused);
	if (Track.IsValid()) { Track->SetPaused(Paused || bMuted); }
	Sfx(TEXT("Tap"),.4f);
}

void FPixelRun::Activate(int32 Which)
{
	if (!bReady || Which<0 || Which>2 || bPause) { return; }
	if (Sim.State==EState::Lobby)
	{
		int32 Seed=FMath::RandRange(100000,999999);
		FParse::Value(FCommandLine::Get(),TEXT("PixelSeed="),Seed);
		Start(ETool(Which),FMath::Clamp(Seed,1,999999));
	}
	else if (Sim.State==EState::Choice)
	{
		if (Elapsed<.16f || (bSpecialPage && Which!=0)) { return; }
		const bool bInRoom=Sim.FirstWaveDraft();
		const int32 Perk=bSpecialPage?SpecialFirst+int32(Sim.Current):Sim.Offer[Which];
		if (bSpecialPage ? Sim.ChooseSpecial(int32(Sim.Current)) : Sim.Choose(Which))
		{
			bSpecialPage=false;
			Elapsed=0;
			if (bInRoom)
			{
				ResetAssistSelection();
				// Restore the same track from its ducked menu volume.
				Music(MusicCue);
			}
			else
			{
				BuildRoom(Sim.Room);
				ResetPose();
				Music(IsBossRoom(Sim.Room)? TEXT("Overtime"):TEXT("Shift"));
			}
			EnterMenu(false);
			const int32 Rank=Sim.Rank(EPerk(Perk));
			const FString Notice=Rank>1?FString::Printf(TEXT("%s  升至 %d 级"),Card(Perk).Title,Rank)
				:FString(TEXT("获得强化   "))+Card(Perk).Title;
			SetMessage(Notice,FColor(103,255,213),1.5f);
			if (bInRoom)
			{
				UE_LOG(LogTemp,Display,TEXT("PixelShift OPENING perk=%d tool=%d ammo=%d hp=%.0f shield=%.0f hero=%s"),
					Perk,int32(Sim.Current),Sim.Count(),Sim.HP,Sim.Shield,*Sim.Input.Hero.ToString());
				return;
			}
			UE_LOG(LogTemp,Display,TEXT("PixelShift ENTER zone=%d perk=%d rush=%d hp=%.0f shield=%.0f rank=%d tool=%d ammo=%d endless=%d"),
				Sim.Room+1,Perk,Sim.bExpress,Sim.HP,Sim.Shield,Rank,int32(Sim.Current),Sim.Count(),Sim.EndlessWave());
		}
	}
}

FVector2D FPixelRun::Mouse() const
{
	float X=0,Y=0;
	return Player.IsValid() && Player->GetMousePosition(X,Y) ? FVector2D(X/Unit,Y/Unit) : FVector2D(-100,-100);
}

int32 FPixelRun::Hover() const
{
	const auto P=Mouse()-Layout*.5;
	const int32 Idx=FMath::FloorToInt((P.X+645)/430.);
	if (bInspecting)
	{
		if (P.Y>=207 && P.Y<=288)
		{
			const int32 Id=FMath::FloorToInt((P.X+567)/386.);
			if (Id>=0 && Id<3 && P.X+567-386*Id<=362) { return Id; }
		}
		if (P.Y>=316 && P.Y<=383 && P.X>=292 && P.X<=567) { return 9; }
		if (P.Y>=-393 && P.Y<=-339 && P.X>=346 && P.X<=567) { return 8; }
		return INDEX_NONE;
	}
	if (Sim.State==EState::Lobby && !bPause)
	{
		if (P.X>=-536 && P.X<=-380 && P.Y>284 && P.Y<334) { return 8; }
		if (P.X>=-714 && P.X<=-146 && P.Y>=-14 && P.Y<253)
		{
			const int32 Id=FMath::FloorToInt((P.Y+14)/89.);
			if (P.Y+14-Id*89<=76) { return Id; }
		}
	}
	if (Sim.State==EState::Choice)
	{
		if (P.Y>=-162 && P.Y<=153 && Idx>=0 && Idx<3 && P.X+645-430*Idx<406)
		{
			if (!bSpecialPage) { return Idx; }
			return Idx==1 ? 0 : INDEX_NONE;
		}
		if (!Sim.FirstWaveDraft() && P.Y>199 && P.Y<283)
		{
			if (P.X>=-645 && P.X<-216 && Sim.CanSpecialize()) { return 3; }
			if (P.X>=-194 && P.X<65 && !bSpecialPage && Sim.CanReroll()) { return 10; }
			if (P.X>=87 && P.X<623 && Sim.CanRequest()) { return 4; }
		}
	}
	if ((Sim.WonOrLost()||bPause) && P.Y>=171 && P.Y<=249)
	{
		if (P.X>=-405 && P.X<-146) { return 5; }
		if (P.X>=-128 && P.X<=131) { return 6; }
		if (P.X>=148 && P.X<=407) { return 7; }
	}
	return INDEX_NONE;
}

bool FPixelRun::HandleKey(FKey Key,EInputEvent Event)
{
	if (!bReady) { return false; }
	if (bInspecting && Key!=EKeys::M && Key!=EKeys::Q) { return ShelfKey(Key,Event); }
	if (Key==EKeys::RightMouseButton || Key==EKeys::Gamepad_LeftTrigger || Key==EKeys::Gamepad_LeftTriggerAxis) { return true; }
	const bool bDown=Event==IE_Pressed || Event==IE_DoubleClick;
	const bool bUp=Event==IE_Released;
	const bool bLeft=(Key==EKeys::LeftMouseButton);
	const bool bWheel=(Key==EKeys::MouseScrollUp || Key==EKeys::MouseScrollDown || Key==EKeys::MouseWheelAxis);
	if (bLeft && bUp) { bFiring=false; return true; }
	if (bLeft && bDown && !bMenu && !bFrozen)
	{
		bFiring=bTap=true; return true;
	}
	if (bDown)
	{
		const int32 Hot=bLeft?Hover():INDEX_NONE;
		const bool bConfirm=Key==EKeys::Enter || Hot==5;
		const bool bNew=Key==EKeys::N || Hot==6;
		const bool bBack=Key==EKeys::Escape || Key==EKeys::P;
		const bool bHome=Key==EKeys::H || Hot==7;
		if (Key==EKeys::M)
		{
			bMuted=!bMuted;
			if (!bMuted)
			{
				if (!MusicCue.IsNone()) { Music(MusicCue); }
				Sfx(TEXT("Tap"),.42f,1.08f);
			}
			if (Track.IsValid())
			{
				const float Volume=Sim.State==EState::Choice?.15f:(IsBossRoom(Sim.Room)?.30f:(bStarted?.32f:.41f));
				Track->SetVolumeMultiplier(bMuted?0.f:Volume);
				Track->SetPaused(bMuted || bPause);
			}
			UE_LOG(LogTemp,Display,TEXT("PixelShift AUDIO enabled=%d cue=%s playing=%d"),!bMuted,*MusicCue.ToString(),Track.IsValid() && Track->IsPlaying());
			return true;
		}
		if (Key==EKeys::F1 || Key==EKeys::J)
		{
			if (Key==EKeys::F1) { bAssist=!bAssist; ResetAssistSelection(); }
			else { bAuto=!bAuto; }
			bAssisted|=bAssist||bAuto;
			Sfx(TEXT("Tap"),.4f); return true;
		}
		if (bMenu && Key==EKeys::Q)
		{
			UKismetSystemLibrary::QuitGame(&Scene,Player.Get(),EQuitPreference::Quit,false);
			return true;
		}
		if (bPause)
		{
			if (bBack||bConfirm) { Pause(false); }
			else if (bNew) { Start(Initial,Sim.Seed); }
			else if (bHome) { ShowLobby(); }
			return true;
		}
		if (Sim.WonOrLost())
		{
			if (!bLeft || Elapsed>.35f)
			{
				if (bConfirm && Sim.CanStartEndless())
				{
					if (Sim.StartEndless())
					{
						Elapsed=0;
						bSpecialPage=false;
						BuildRoom(Sim.Room);
						ResetPose();
						EnterMenu(false);
						Music(TEXT("Shift"));
						SetMessage(TEXT("无尽模式   第 1 波"),FColor(103,255,213),1.5f);
						UE_LOG(LogTemp,Display,TEXT("PixelShift ENDLESS wave=%d seed=%d score=%d tool=%d perks=%d hp=%.0f ammo=%d"),
							Sim.EndlessWave(),Sim.Seed,Sim.Stats.Score,int32(Sim.Current),Sim.Owned.Num(),Sim.HP,Sim.Count());
					}
				}
				else if (bConfirm||bNew) { Start(Initial,bNew?FMath::RandRange(100000,999999):Sim.Seed); }
				else if (bHome || bBack) { ShowLobby(); }
			}
			return true;
		}
		if (bBack && Sim.Playing()) { Pause(true); return true; }
		if (Key==EKeys::Tab && bAssist && Sim.Playing() && !bMenu)
		{
			CycleAssist();
			return true;
		}
		if (Sim.State==EState::Choice)
		{
			if (Key==EKeys::V || Hot==3 || (bBack && bSpecialPage))
			{
				if (Sim.CanSpecialize() && Elapsed>=.16f)
				{
					bSpecialPage=!bSpecialPage;
					Sfx(TEXT("Tap"),.45f,bSpecialPage?1.14f:.91f);
					UE_LOG(LogTemp,Display,TEXT("PixelShift CARDS page=%s tickets=%d"),
						bSpecialPage?TEXT("personal"):TEXT("common"),Sim.Tickets);
				}
				return true;
			}
			if (Key==EKeys::Tab || Hot==10) { if (!bSpecialPage && Sim.CanReroll()) { Sim.Reroll(); } return true; }
			if (Key==EKeys::G || Hot==4)
			{
				if (Sim.CanRequest()) { Sim.bRequest=!Sim.bRequest; Sfx(TEXT("Tap")); }
				return true;
			}
		}
		if ((Key==EKeys::V || Hot==8) && Sim.State==EState::Lobby) { ShowKit(); return true; }
		if (bConfirm && Sim.State==EState::Lobby) { Activate(0); return true; }
		const int32 Slot=Key==EKeys::One?0:(Key==EKeys::Two?1:(Key==EKeys::Three?2:Hot));
		if (Slot>=0 && Slot<3) { Activate(Slot); return true; }
		if (Key==EKeys::R && Sim.Playing()) { Sim.Reload(); return true; }
	}
	if (bLeft || bWheel || Key==EKeys::One || Key==EKeys::Two || Key==EKeys::Three ||
		Key==EKeys::R || Key==EKeys::Tab || Key==EKeys::Escape || Key==EKeys::P || Key==EKeys::F1 ||
		Key==EKeys::J || Key==EKeys::G || Key==EKeys::M) { return true; }
	// Keep Lyra's movement, camera rotation and stance. Always release movement keys.
	return (bMenu && !bUp) || Key==EKeys::Q || Key==EKeys::E || Key==EKeys::MiddleMouseButton;
}

void FPixelRun::SetMessage(const FString& Text,FColor Tint,float Duration)
{
	Message=Text;
	Banner=Duration;
	BannerColor=Tint;
}

FInput FPixelRun::GetInput() const
{
	FInput Controls;
	Controls.Hero=Hero->GetActorLocation();
	FRotator Angles;
	Player->GetPlayerViewPoint(Controls.View,Angles);
	Controls.Ray=Angles.Vector();
	// Port locations come from the same pivot list as the visible charged glyphs.
	const FTransform Held=Grip();
	Controls.Origin=Held.TransformPosition(Depot.Hinges.FindChecked(Sim.Port()));
	if (Sim.Current==ETool::Gemini)
	{
		Controls.TwinLeft=Held.TransformPosition(Depot.Hinges.FindChecked(TEXT("Gemini_SunL")));
		Controls.TwinRight=Held.TransformPosition(Depot.Hinges.FindChecked(TEXT("Gemini_SunR")));
	}
	// Let a deliberate click through, even when the optional continuous
	// input is waiting for the camera to finish a player-requested change.
	bool bReadyToFire=bAuto && AssistTurn<=0 && AssistBeat<=0;
	if (bReadyToFire && Sim.Current==ETool::Tide && !bFiring && !bTap)
	{
		// Use the same range and cover checks as the reticle. Manual casts
		// may still seal an empty lane ahead of a moving target.
		const FPick Aim=Sim.Aim();
		bReadyToFire=Sim.CanReachBox(Aim) || Sim.Mobs.ContainsByPredicate([this](const FParcel& P)
		{
			return P.Alive() && Sim.CanSweep(P);
		});
	}
	Controls.bFire=bTap||bFiring||bReadyToFire;
	return Controls;
}

void FPixelRun::ResetAssistSelection()
{
	AssistId=INDEX_NONE;
	AssistHold=AssistTurn=LookGrace=LookSearch=NoAssistTime=AssistBeat=0;
	LastAssistView.Reset();
}

const FParcel* FPixelRun::NextAssist() const
{
	if (!Player.IsValid() || !Sim.Playing()) { return nullptr; }
	int32 W=0,H=0;
	Player->GetViewportSize(W,H);
	if (W<=0 || H<=0) { return nullptr; }
	return Sim.NextFocus(AssistId,[this,W,H](const FParcel& P)
	{
		FVector2D At;
		const FVector Spot=Sim.Current==ETool::Tide?P.Center():P.Core();
		return Player->ProjectWorldLocationToScreen(Spot,At) &&
			At.X>=W*.018 && At.X<=W*.982 && At.Y>=H*.035 && At.Y<=H*.965;
	});
}

void FPixelRun::CycleAssist()
{
	const FParcel* Next=NextAssist();
	if (!Next)
	{
		NoAssistTime=.72f;
		Sfx(TEXT("Tap"),.21f,.82f,.15f);
		return;
	}
	NoAssistTime=LookGrace=LookSearch=AssistBeat=0;
	AssistId=Next->Id;
	AssistHold=1.65f;
	AssistTurn=.40f;
	LastAssistView.Reset();
	Sfx(TEXT("Tap"),.35f,1.18f,.08f);
#if !UE_BUILD_SHIPPING
	if (Pilot)
	{
		UE_LOG(LogTemp,Display,TEXT("PixelShift RETARGET id=%d room=%d count=%d time=%.3f"),
			AssistId,Sim.Room+1,Sim.Count(),Sim.Age);
	}
#endif
}

void FPixelRun::Assist(float Dt)
{
	NoAssistTime=FMath::Max(0.f,NoAssistTime-Dt);
	const FRotator Now=Player->GetControlRotation().GetNormalized();
	// Camera movement between our own writes belongs to the player. Release
	// any chosen recipient and leave the view alone until their turn ends.
	if (LastAssistView.IsSet())
	{
		const FRotator Manual=(Now-LastAssistView.GetValue()).GetNormalized();
		if (FMath::Abs(Manual.Yaw)+FMath::Abs(Manual.Pitch)>.035)
		{
			ResetAssistSelection();
			LookGrace=.32f;
			LookSearch=.36f;
		}
	}
	LastAssistView=Now;
	if (LookGrace>0)
	{
		LookGrace=FMath::Max(0.f,LookGrace-Dt);
		if (LookGrace>0) { return; }
	}
	if (LookSearch>0)
	{
		if (const FParcel* Picked=Sim.FocusAfterLook())
		{
			AssistId=Picked->Id;
			AssistHold=1.2f;
		}
		else if (bFiring && LookSearch>Dt)
		{
			// A held manual press can be aimed at cover or empty space.
			// Give it a short chance to finish before searching the room.
			LookSearch-=Dt;
			return;
		}
#if !UE_BUILD_SHIPPING
		if (Pilot)
		{
			UE_LOG(LogTemp,Display,TEXT("PixelShift REACQUIRE room=%d at=%.4f id=%d hold=%d view=%.2f/%.2f"),
				Sim.Room+1,Sim.Age,AssistId,bFiring,Now.Yaw,Now.Pitch);
		}
#endif
		LookSearch=0;
	}
	AssistHold=FMath::Max(0.f,AssistHold-Dt);
	// Let a centred defeat read before the optional camera changes targets.
	// Manual input and a requested focus change always take precedence.
	if (bFiring || bTap || AssistTurn>0) { AssistBeat=0; }
	else if (Sim.Events.ContainsByPredicate([this](const FFeedback& E)
	{
		return E.What==EPulse::Kill && FVector::DotProduct((E.Pos-Sim.Input.View).GetSafeNormal(),Sim.Input.Ray)>.996;
	}))
	{
		AssistBeat=.09f;
		return;
	}
	if (AssistBeat>0)
	{
		AssistBeat=FMath::Max(0.f,AssistBeat-Dt);
		if (AssistBeat>0) { return; }
		if (const auto* NextFocus=Sim.Focus())
		{
			AssistId=NextFocus->Id;
			AssistHold=.36f;
			AssistTurn=.26f;
		}
	}
	const auto* P=AssistHold>0?Sim.AssistTarget(AssistId):nullptr;
	if (!P)
	{
		AssistId=INDEX_NONE;
		AssistTurn=AssistHold=0;
		P=Sim.Focus();
	}
	if (!P) { return; }
	const FVector Spot=Sim.Current==ETool::Tide?P->Center():P->Core();
	const FRotator Look=Sim.Input.Ray.Rotation();
	const bool bRear=FVector::DotProduct(P->Pos-Sim.Input.Hero,Sim.Input.Ray.GetSafeNormal2D())<-10;
	const FRotator Desired=bRear? FRotator(-4,(P->Pos-Sim.Input.Hero).Rotation().Yaw,0) : (Spot-Sim.Input.View).Rotation();
	const auto Delta=(Desired-Look).GetNormalized();
	if (AssistTurn>0)
	{
		const FPick Hit=Sim.Aim();
		const bool bOnTarget=Sim.Mobs.IsValidIndex(Hit.Mob) && Sim.Mobs[Hit.Mob].Id==AssistId;
		// The first grazing frame on the silhouette can still miss a moving
		// recipient. Resume J closer to its centre, or after the bounded delay.
		const bool bSettled=Hit.bCore || FMath::Abs(Delta.Yaw)+FMath::Abs(Delta.Pitch)<.68;
		AssistTurn=bOnTarget && bSettled ? 0.f:FMath::Max(0.f,AssistTurn-Dt);
	}
	auto Next=Now;
	Next.Yaw+=FMath::Clamp(Delta.Yaw*Dt*12.,-Dt*270.,Dt*270.);
	Next.Pitch=FMath::Clamp(Next.Pitch+Delta.Pitch*FMath::Min(1.f,13.f*Dt),-72.,65.);
	Player->SetControlRotation(Next);
	LastAssistView=Player->GetControlRotation().GetNormalized();
}

void FPixelRun::Tick(float Dt)
{
	Life+=Dt;
	if (!Player.IsValid()) { Player=Cast<APixelShiftController>(Scene.GetWorld()->GetFirstPlayerController()); }
	if (!Player.IsValid()) { return; }
	if (!Hero.IsValid() || Hero.Get()!=Player->GetPawn())
	{
		Hero=Player->GetPawn();
		if (!Hero.IsValid()) { return; }
		bReady=true;
		ShowLobby();
		UE_LOG(LogTemp,Display,TEXT("PixelShift READY pawn=%s startup=%.3f"),*GetNameSafe(Hero.Get()),Life);
	}
	if (!bReady || !Hero.IsValid()) { return; }
	UpdateGear();
#if !UE_BUILD_SHIPPING
	if (Pilot) { Pilot->Tick(*this,Dt); }
#endif
	if (!Pilot && !FApp::IsUnattended())
	{
		const bool Now=FApp::HasFocus();
		if (!Now && bFocused && !bMenu && Sim.Playing()) { Pause(true); }
		bFocused=Now;
	}
	if (bFrozen || bPause) { return; }
	if (bInspecting) { UpdateShelf(FMath::Min(Dt,.10f)); return; }
	Dt=FMath::Min(Dt,.15f);
	Elapsed+=Dt;
	StartDelay-=Dt;
	Banner=FMath::Max(0.f,Banner-Dt);
	Reticle=FMath::Max(0.f,Reticle-Dt);
	Flash=FMath::Max(0.f,Flash-Dt);
	Ouch=FMath::Max(0.f,Ouch-Dt);
	Kill=FMath::Max(0.f,Kill-Dt);
	ShieldTime=FMath::Max(0.f,ShieldTime-Dt);
	if (Sim.State!=EState::Lobby && StartDelay<=0)
	{
		const auto Before=Sim.State;
		const FInput Controls=GetInput();
		for (FBlock& Box:Sim.Boxes)
		{
			Box.bCameraCut=ObscuresShoulder(Box,Controls);
		}
		Sim.Tick(Dt,Controls);
		if (bAssist && Sim.Playing()) { Assist(Dt); }
		bTap=false;
		if (Before!=Sim.State)
		{
			Elapsed=0;
			if (Sim.State==EState::Choice || Sim.WonOrLost())
			{
				EnterMenu(true);
				Music(Sim.WonOrLost()?NAME_None:MusicCue);
				if (Track.IsValid()) { Track->SetVolumeMultiplier(bMuted?0.f:.15f); }
				Record=FMath::Max(Record,Sim.Stats.Score);
				UE_LOG(LogTemp,Display,TEXT("PixelShift STATE=%d seed=%d zone=%d hp=%.1f shield=%.1f score=%d kills=%d time=%.2f filled=%d hurt=%d taken=%.1f boxes=%d assist=%d tool=%d bosses=%d endless=%d"),
					int32(Sim.State),Sim.Seed,Sim.Room+1,Sim.HP,Sim.Shield,Sim.Stats.Score,Sim.Stats.Kills,Sim.Stats.Time,
					Sim.Stats.Filled,Sim.Stats.Hurt,Sim.Stats.DamageTaken,Sim.Stats.Seals,bAssisted,int32(Sim.Current),Sim.Stats.BossKills,Sim.EndlessWave());
			}
		}
	}
#if !UE_BUILD_SHIPPING
	if (Pilot && Pilot->bArt) { Pilot->TraceArt(*this); }
	if (Pilot && Pilot->bPerk) { Pilot->PerkEvents(*this); }
#endif
	ProcessEvents();
	// Camera accents are a one-frame cosmetic property. They cannot accumulate
	// into a persistent horizon change, even during a long burst or a retry.
	if (Sim.Playing() && Sim.LastFire<.112f)
	{
		if (auto* Lens=ULyraCameraComponent::FindCameraComponent(Hero.Get()))
		{
			const float Punch[]={.32f,.85f,.17f};
			Lens->AddFieldOfViewOffset(Punch[int32(Sim.Current)]*FMath::Square(1-Sim.LastFire/.112f));
		}
	}
	Present(Dt);
}

void FPixelRun::Sfx(FName Cue,float Volume,float Pitch,float Wait)
{
	if (bMuted) { return; }
	const auto* Audio=Depot.Sounds.Find(Cue);
	if (!Audio || !Audio->Get())
	{
		UE_LOG(LogTemp,Warning,TEXT("PixelShift missing audio cue %s"),*Cue.ToString());
		return;
	}
	if (const auto* Last=LastSfx.Find(Cue))
	{
		if (Life-*Last<Wait) { return; }
	}
	LastSfx.Add(Cue,Life);
#if !UE_BUILD_SHIPPING
	// Offline capture uses a fixed timestep. Wall-clock audio would drift when
	// the renderer waits for a full-resolution frame to be saved to disk.
	if (Pilot && Pilot->bCaptureAudio && Pilot->FilmIndex>0 && !Pilot->bExited)
	{
		UE_LOG(LogTemp,Display,TEXT("PixelShift SOUND frame=%d cue=%s gain=%.4f pitch=%.4f"),
			Pilot->FilmIndex-1,*Cue.ToString(),Volume,Pitch);
	}
#endif
	UGameplayStatics::PlaySound2D(&Scene,Audio->Get(),Volume,Pitch);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(),TEXT("PixelAudioTrace")))
	{
		UE_LOG(LogTemp,Display,TEXT("PixelShift AUDIT cue=%s gain=%.3f pitch=%.3f app=%.3f focus=%d time=%.3f"),
			*Cue.ToString(),Volume,Pitch,FApp::GetVolumeMultiplier(),FApp::HasFocus(),Life);
	}
#endif
}

void FPixelRun::Music(FName Cue)
{
	const float Volume=Cue==TEXT("Lobby")?.41f:(Cue==TEXT("Overtime")?.30f:.32f);
	if (Track.IsValid() && Cue==MusicCue && Track->GetPlayState()!=EAudioComponentPlayState::Stopped)
	{
		Track->SetPaused(bMuted || bPause);
		Track->SetVolumeMultiplier(bMuted?0.f:Volume);
		return;
	}
	if (Track.IsValid())
	{
		Track->SetPaused(false);
		Track->FadeOut(.45f,0.f);
		Track.Reset();
	}
	MusicCue=Cue;
	if (bMuted) { return; }
	if (const auto* Audio=Depot.Sounds.Find(Cue))
	{
		Track=UGameplayStatics::CreateSound2D(&Scene,Audio->Get(),Volume,1.f,0.f,nullptr,false,true);
		if (Track.IsValid()) { Track->FadeIn(.65f); }
	}
}
