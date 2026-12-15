#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"

struct FPixelRun;
namespace Shift { struct FSimulation; }

#if !UE_BUILD_SHIPPING
/** Local development input harness. Never mutates gameplay state. The desk accepts only
 * the fixed list of gameplay controls, view deltas and time to hold them. No code or console. */
struct FShiftPilot
{
	FShiftPilot();
	void Tick(FPixelRun& Run,float Dt);
	void Desk(FPixelRun& Run,float Dt);
	void Shelf(FPixelRun& Run,float Dt);
	void ReloadPass(FPixelRun& Run,float Dt);
	void VortexPass(FPixelRun& Run);
	void ContactPass(FPixelRun& Run,float Dt);
	void CoinPass(FPixelRun& Run,float Dt);
	void ArtPass(FPixelRun& Run,float Dt);
	void TraceArt(const FPixelRun& Run) const;
	void PerkDraft(FPixelRun& Run);
	void PerkEvents(const FPixelRun& Run);
	void FilmPerk(const FPixelRun& Run);
	void Tap(FPixelRun& Run,FKey Key,bool bRelease=false);
	void Capture(const FString& Label);
	void Stop(FPixelRun& Run,const TCHAR* Reason,const Shift::FSimulation* Completed=nullptr);
	void Move(FPixelRun& Run,float Fwd,float Right);
	TSet<FString> Taken;
	TArray<FKey> Held;
	FString Directory;
	FString Mode;
	int32 Sequence=-1, Stage=0, LastRoom=-1;
	bool bDesk=false,bPhotos=false,bExited=false,bWasFiring=false;
	float Clock=0,Wait=0,Look=0,Right=0,Forward=0,Poll=0;
	float Longest=0;
	double ClosestBoss=1.e6;
	FVector ContactPoint=FVector::ZeroVector;
	double Slide=0;
	int32 CoinTarget=-1;
	int32 WaterId=INDEX_NONE;
	FVector EyeOfStorm=FVector::ZeroVector;
	bool bFilm=false,bCaptureAudio=false;
	bool bArt=false;
	bool bPerk=false,bCommon=false;
	int32 Perk=INDEX_NONE,DraftStep=0;
	int32 PersonalAge=INDEX_NONE, Observed=0,Opening=INDEX_NONE,ShotAge=INDEX_NONE;
	bool bDraftChecked=false;
	float HipFov=0, FrozenRefill=0;
	FVector FrozenHero=FVector::ZeroVector;
	int32 EndlessGoal=0;
	bool bPauseShot=false;
	int32 ArcAge=INDEX_NONE, BlastAge=INDEX_NONE;
	int32 VisibleArcAge=INDEX_NONE, VisibleBlastAge=INDEX_NONE, OverlapAge=INDEX_NONE;
	int32 PreferredRoute=INDEX_NONE;
	int32 RouteAges[4]={INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE};
	int32 SteerAge=INDEX_NONE;
	struct FReactionSample
	{
		int32 Who=INDEX_NONE;
		int32 Frame=INDEX_NONE;
	};
	FReactionSample ReactionSamples[2];
	int32 TrackingId=INDEX_NONE;
	FVector TrackingStart=FVector::ZeroVector;
	double TrackingDistance=0.;
	bool bCoinDefeat=false;
	int32 FilmIndex=0;
	FName FilmSection=NAME_None;
	int32 Frames=0,Slow=0;
	double Started=0,LastFrame=0;
	TArray<float> FrameTimes;
};
#endif
