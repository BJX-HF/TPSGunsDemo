#include "ShiftShowcase.h"

#if !UE_BUILD_SHIPPING
#include "PixelRun.h"
#include "PixelShiftPlayer.h"
#include "ShiftShowcaseDeck.h"
#include "ShiftLive.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

using namespace Shift;

bool FShiftShowcaseOptions::Parse(const TCHAR* Args)
{
	FString UserPath,Id;
	if (!FParse::Value(Args,TEXT("-PixelShowcase="),Id) || Id.Len()!=1 || Id[0]<'0' || Id[0]>'7' ||
		!FParse::Value(Args,TEXT("-UserDir="),UserPath,false) || !FParse::Value(Args,TEXT("-ShowcaseDir="),Directory,false) ||
		FParse::Param(Args,TEXT("PixelPilot")) || FParse::Param(Args,TEXT("PixelDesk"))) { return false; }
	Scene=Id[0]-'0';
	FPaths::NormalizeDirectoryName(UserPath);
	FPaths::NormalizeDirectoryName(Directory);
	// The launcher allocates a new, empty pair of sibling directories for each take.
	if (FPaths::IsRelative(UserPath) || FPaths::IsRelative(Directory) ||
		FPaths::GetCleanFilename(Directory)!=TEXT("Frames") ||
		!FPaths::IsSamePath(UserPath,FPaths::GetPath(Directory)/TEXT("UserDir"))) { return false; }
	FParse::Value(Args,TEXT("-PixelSeed="),Seed);
	if (Seed<1 || Seed>999999) { return false; }
	bRecord=FParse::Param(Args,TEXT("ShowcaseRecord"));
	bLive=FParse::Param(Args,TEXT("ShowcaseLive"));
	FParse::Value(Args,TEXT("-ShowcaseFPS="),FPS);
	if (bLive)
	{
		return !bRecord && Scene>Draft && FPS==60 && FParse::Param(Args,TEXT("game")) &&
			!FParse::Param(Args,TEXT("RenderOffscreen")) && !FParse::Param(Args,TEXT("unattended")) &&
			!FParse::Param(Args,TEXT("deterministic")) && !FParse::Param(Args,TEXT("NoSound"));
	}
	if (!bRecord) { return true; }
	FParse::Value(Args,TEXT("-ShowcaseFrames="),Frames);
	FParse::Value(Args,TEXT("-ShowcaseSide="),Side);
	FParse::Value(Args,TEXT("-ShowcaseTurn="),Turn);
	FParse::Value(Args,TEXT("-ShowcaseStride="),Stride);
	FParse::Value(Args,TEXT("-ShowcaseBurst="),Burst);
	return FParse::Param(Args,TEXT("RenderOffscreen")) && FParse::Param(Args,TEXT("unattended")) &&
		FParse::Param(Args,TEXT("deterministic")) && (FPS==30 || FPS==60) && Frames>=FPS && Frames<=90*FPS &&
		Side>=-1 && Side<=1 && Turn>=.6f && Turn<=1.4f && Stride>=.6f && Stride<=1.4f && Burst>=.6f && Burst<=1.4f;
}

TSharedPtr<FShiftShowcase> FShiftShowcase::Open(const TCHAR* Args)
{
	if (!FCString::Strifind(Args,TEXT("-PixelShowcase="))) { return {}; }
	auto Take=MakeShared<FShiftShowcase>();
	const auto& Config=Take->Options;
	if (!Take->Options.Parse(Args))
	{
		if (FParse::Param(Args,TEXT("ShowcaseRecord")) && FParse::Param(Args,TEXT("RenderOffscreen")) &&
			FParse::Param(Args,TEXT("unattended"))) { Take->Stop(TEXT("invalid capture parameters")); }
		return {};
	}
	Take->Preset=FMath::Max(0,Config.Scene-1);
	if (Config.bLive) { Take->Live=MakeShared<FShiftLive>(FPaths::GetPath(Config.Directory)); }
	if (Config.bRecord)
	{
		Take->Hands.Init(Config.Seed,Config.Side,Config.Turn,Config.Burst);
		Take->Footwork.Init(Config.Seed,Config.Side,Config.Stride);
	}
	UE_LOG(LogTemp,Display,TEXT("PixelShift SHOWCASE scene=%d record=%d seed=%d fps=%d limit=%d turn=%.2f stride=%.2f burst=%.2f side=%d"),
		Config.Scene,int32(Config.bRecord),Config.Seed,Config.FPS,Config.Frames,Config.Turn,Config.Stride,Config.Burst,Config.Side);
	return Take;
}

bool FShiftShowcase::Prepare(FSimulation& Sim,int32 Seed)
{
	if (!Preset) { return false; }
	if (FShiftShowcaseDeck::Prepare(Sim,Preset,Seed)) { return true; }
	if (Recording()) { Stop(TEXT("invalid preset")); }
	return false;
}

void FShiftShowcase::Stop(const TCHAR* Failure)
{
	if (bDone) { return; }
	bDone=true;
	bInFrame=false;
	if (Failure) { UE_LOG(LogTemp,Error,TEXT("PixelShift SHOWCASE_FAIL frame=%d reason=%s"),Frame,Failure); }
	else { UE_LOG(LogTemp,Display,TEXT("PixelShift SHOWCASE_END frames=%d fps=%d"),Frame,Options.FPS); }
	FPlatformMisc::RequestExit(false);
}

float FShiftShowcase::LineSeconds(int32 Page)
{
	static constexpr float Durations[]={2.9f,3.45f,3.2f,3.1f,3.3f,3.45f,2.9f,3.35f};
	static_assert(UE_ARRAY_COUNT(Durations)==FShiftIntro::PageCount);
	return Durations[Page];
}

int32 FShiftShowcase::Choice(const FSimulation& S)
{
	for (EPerk CardId:{EPerk::SplitShot,EPerk::Arc,EPerk::HeavyShot,EPerk::SeekingShot,EPerk::Pierce,
		EPerk::Bounce,EPerk::Fast,EPerk::Haste,EPerk::Power})
	{
		for (int32 Slot=0;Slot<3;++Slot) { if (S.Offer[Slot]==int32(CardId)) { return Slot; } }
	}
	return 1;
}

void FShiftShowcase::Menu(FPixelRun& R)
{
	const auto Middle=R.Layout*.5;
	const auto Slide=[](double Time,double Begin,double End,FVector2D From,FVector2D To)
	{
		return FMath::Lerp(From,To,FMath::SmoothStep(Begin,End,Time));
	};
	bool bConfirm=false;
	if (R.Intro.Active())
	{
		const double Age=R.Intro.PageAge;
		const auto Next=FShiftIntro::NextBounds(R.Layout).GetCenter();
		Pointer=Slide(Age,.28,.99,Middle+FVector2D(-341,21),Next);
		if (R.Intro.Page>0) { Pointer=Next; }
		bConfirm=Age>=LineSeconds(R.Intro.Page);
	}
	else if (R.Sim.State==EState::Lobby)
	{
		const double Time=double(Frame)/Options.FPS;
		Pointer=Slide(Time,1.42,2.45,Middle+FVector2D(12,287),Middle+FVector2D(-341,21));
		bConfirm=Time>=3.;
	}
	else if (R.Sim.State==EState::Choice)
	{
		const int32 Pick=Choice(R.Sim);
		const FVector2D CardCenter=Middle+FVector2D(-442+430*Pick,30);
		const FVector2D Other=Middle+FVector2D(-442+430*((Pick+1)%3),59);
		Pointer=R.Elapsed<1.f?Slide(R.Elapsed,.21,.67,Middle+FVector2D(18,173),Other):
			Slide(R.Elapsed,1.,1.48,Other,CardCenter);
		bConfirm=R.Elapsed>=2.34f && R.Hover()==Pick;
	}
	if (bConfirm)
	{
		bClicked=true;
		R.HandleKey(EKeys::LeftMouseButton,IE_Pressed);
		R.HandleKey(EKeys::LeftMouseButton,IE_Released);
	}
}

void FShiftShowcase::Play(FPixelRun& R,float Dt)
{
	auto& Controller=*R.Player.Get();
	const double Fov=Controller.PlayerCameraManager?Controller.PlayerCameraManager->GetFOVAngle():80.;
	Input=Hands.Step(R.Sim,Dt,Fov,R.Viewport.X/R.Viewport.Y);
	Motion=Footwork.Step(R.Sim,Input.FocusId,Dt);
	FRotator Facing=Controller.GetControlRotation().GetNormalized()+Input.Turn;
	Facing.Pitch=FMath::Clamp(Facing.Pitch,-55.,42.);
	Facing.Roll=0;
	Controller.SetControlRotation(Facing);
	const FVector Front=R.Sim.Input.Ray.GetSafeNormal2D();
	R.Hero->AddMovementInput(Front,float(Motion.X));
	R.Hero->AddMovementInput(FVector(-Front.Y,Front.X,0),float(Motion.Y));
	if (R.bFiring!=Input.bFire) { R.HandleKey(EKeys::LeftMouseButton,Input.bFire?IE_Pressed:IE_Released); }
	if (Input.bDeploy || Input.bReload)
	{
		const FKey Key=Input.bDeploy?EKeys::E:EKeys::R;
		R.HandleKey(Key,IE_Pressed);
		R.HandleKey(Key,IE_Released);
	}
}

void FShiftShowcase::BeforeFrame(FPixelRun& R,float Dt)
{
	if (bDone) { return; }
	if (Live)
	{
		// No script clock, movement, mouse input or screenshots on this path.
		if (!bReady && Live->Arm(R))
		{
			bReady=true;
			R.Start(ETool::Falcon,Options.Seed);
		}
		else if (!bReady && Live->Finished()) { bReady=true; Preset=0; }
		return;
	}
	if (!bReady)
	{
		Warmup+=Dt;
		if (Warmup<.85f) { return; }
		bReady=true;
		if (Options.Scene!=FShiftShowcaseOptions::Front && !R.bStarted)
		{
			R.Start(ETool::Falcon,Options.Seed);
		}
	}
	if (!Recording()) { return; }
	if (Frame>=Options.Frames) { Stop(); return; }
	if (FMath::Abs(Dt-1.f/Options.FPS)>.0002f) { Stop(TEXT("expected fixed time step")); return; }
	if (!bStarted)
	{
		// Draft is played from spawn until the real choice appears. Nothing
		// from its lead-in is written to the take or the sound timeline.
		const bool bDraft=Options.Scene==FShiftShowcaseOptions::Draft;
		if (bDraft && (R.Sim.WonOrLost() || R.Sim.Stats.Time>60.f)) { Stop(TEXT("draft not reached")); return; }
		bStarted=bDraft?R.Sim.State==EState::Choice:R.StartDelay<=0;
	}
	bInFrame=bStarted;
	bClicked=false;
	FiredBefore=R.Sim.Stats.Fired[int32(R.Sim.Current)];
	Input={};
	Motion=FVector2D::ZeroVector;
	if (R.bMenu) { Menu(R); }
	else if (R.StartDelay<=0 && R.Sim.Playing()) { Play(R,Dt); }
}

void FShiftShowcase::Sound(FName Cue,float Gain,float Pitch) const
{
	if (Live) { Live->Trace.Sound(Cue,Gain,Pitch); return; }
	if (!bInFrame) { return; }
	UE_LOG(LogTemp,Display,TEXT("PixelShift SOUND frame=%d cue=%s gain=%.4f pitch=%.4f"),Frame,*Cue.ToString(),Gain,Pitch);
}

void FShiftShowcase::AfterFrame(const FPixelRun& R)
{
	if (Live) { Live->Update(R); return; }
	if (!Recording() || bDone) { return; }
	const auto& S=R.Sim;
	const bool Changed=Track!=R.MusicCue;
	if (Changed) { Track=R.MusicCue; TrackStart=R.Life; }
	if (!bInFrame) { return; }
	// This runs after simulation and sound dispatch, before the viewport draws
	// its Canvas HUD. A pending previous screenshot invalidates the whole take.
	if (FScreenshotRequest::IsScreenshotRequested()) { Stop(TEXT("screenshot already pending")); return; }
	const FString File=Options.Directory/FString::Printf(TEXT("film_%06d.png"),Frame);
	if (IFileManager::Get().FileExists(*File)) { Stop(TEXT("frame already exists")); return; }
	const float Gain=Track.IsNone()?0.f:S.State==EState::Choice?.15f:Track==TEXT("Lobby")?.41f:Track==TEXT("Overtime")?.30f:.32f;
	if (Changed || Gain!=PreviousGain)
	{
		UE_LOG(LogTemp,Display,TEXT("PixelShift MUSIC frame=%d cue=%s gain=%.4f offset=%.5f fadeIn=%.2f fadeOut=%.2f"),
			Frame,*Track.ToString(),Gain,R.Life-TrackStart,Changed && !Track.IsNone()?.65f:0.f,Changed && Frame>0?.45f:0.f);
		PreviousGain=Gain;
	}
	const FRotator View=S.Input.Ray.Rotation();
	UE_LOG(LogTemp,Display,TEXT("PixelShift TAKE frame=%d time=%.5f state=%d page=%d zone=%d tool=%d yaw=%.3f pitch=%.3f moveX=%.3f moveY=%.3f trigger=%d fired=%d reload=%.3f focus=%d click=%d hover=%d ammo=%d kills=%d deploy=%d turrets=%d"),
		Frame,double(Frame)/Options.FPS,int32(S.State),R.Intro.Page,S.Room+1,int32(S.Current),View.Yaw,View.Pitch,
		Motion.X,Motion.Y,int32(R.bFiring),S.Stats.Fired[int32(S.Current)]-FiredBefore,S.Refill,Input.FocusId,
		int32(bClicked),R.bMenu?R.Hover():INDEX_NONE,S.Count(),S.Stats.Kills,int32(Input.bDeploy),S.Turrets.Num());
	FScreenshotRequest::RequestScreenshot(File,false,false);
	bInFrame=false;
	++Frame;
}

void FShiftShowcase::StopLive(const TCHAR* Reason)
{
	if (Live) { Live->Stop(Reason); }
}
#endif
