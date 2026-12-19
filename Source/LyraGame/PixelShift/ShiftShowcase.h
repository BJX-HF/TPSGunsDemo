#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "ShiftShowcaseHands.h"
#include "ShiftShowcaseMove.h"

struct FPixelRun;
struct FShiftLive;

struct FShiftShowcaseOptions
{
	static constexpr int32 Front=0, Draft=1;
	int32 Scene=INDEX_NONE, Seed=740711, FPS=60, Frames=0, Side=0;
	float Turn=1.f, Stride=1.f, Burst=1.f;
	bool bRecord=false, bLive=false;
	FString Directory;
	bool Parse(const TCHAR* Args);
};

// A take lives with one local stage. Front and Draft go through the real UI.
// Combat previews only supply an initial deck; from then on they send input.
struct FShiftShowcase
{
	static TSharedPtr<FShiftShowcase> Open(const TCHAR* Args);
	bool Prepare(Shift::FSimulation& Sim,int32 Seed);
	void ReturnHome() { StopLive(TEXT("home")); Preset=0; }
	void StopLive(const TCHAR* Reason);
	bool LivePending() const { return Live.IsValid() && !bReady; }
	bool IsLive() const { return Live.IsValid(); }
	void BeforeFrame(FPixelRun& Run,float Dt);
	void AfterFrame(const FPixelRun& Run);
	void Sound(FName Cue,float Gain,float Pitch) const;
	bool Recording() const { return Options.bRecord; }
	FVector2D Pointer=FVector2D(-100,-100);
	static float LineSeconds(int32 Page);
	static int32 Choice(const Shift::FSimulation& S);

private:
	FShiftShowcaseOptions Options;
	TSharedPtr<FShiftLive> Live;
	int32 Preset=0, Frame=0, FiredBefore=0;
	bool bReady=false, bStarted=false, bInFrame=false, bDone=false, bClicked=false;
	float Warmup=0;
	FName Track=NAME_None;
	float TrackStart=0, PreviousGain=-1;
	FShiftShowcaseHands Hands;
	FShiftShowcaseMove Footwork;
	FShiftShowcaseHands::FAction Input;
	FVector2D Motion=FVector2D::ZeroVector;
	void Stop(const TCHAR* Failure=nullptr);
	void Menu(FPixelRun& Run);
	void Play(FPixelRun& Run,float Dt);
};
#endif
