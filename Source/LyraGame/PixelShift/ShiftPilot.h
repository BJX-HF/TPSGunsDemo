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
	void TraceArt(const FPixelRun& Run);
	void PerkDraft(FPixelRun& Run);
	void PerkEvents(const FPixelRun& Run);
	void RememberIntermission(const FPixelRun& Run);
	void CheckResume(FPixelRun& Run,int32 Chosen,int32 Gain=0);
	void FilmPerk(const FPixelRun& Run);
	void Tap(FPixelRun& Run,FKey Key,bool bRelease=false);
	void Capture(const FString& Label);
	void Stop(FPixelRun& Run,const TCHAR* Reason,const Shift::FSimulation* Completed=nullptr);
	void Move(FPixelRun& Run,float Fwd,float Right);
	void ReadAndMove(FPixelRun& Run,FVector Intent);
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
	bool bPerk=false;
	int32 ToolIndex=INDEX_NONE;
	float NextPlacement=0.f;
	int32 ChainAge=INDEX_NONE, Observed=0,Opening=INDEX_NONE,ShotAge=INDEX_NONE;
	bool bDraftChecked=false,bBuildChecked=false;
	float SupplyAimAt=-1.f, SupplyWaitAt=-1.f;
	int32 SupplyFired=0, SupplyTarget=INDEX_NONE;
	bool bSupplyOpened=false;
	float HipFov=0, FrozenRefill=0;
	FVector FrozenHero=FVector::ZeroVector;
	int32 EndlessGoal=0;
	struct FIntermission
	{
		int32 Zone=0, Wave=0, Count=0;
		float HP=0, MaxHP=0, Shield=0, Refill=0, Wait=0, Protection=0;
		FVector Location=FVector::ZeroVector, Speed=FVector::ZeroVector;
		FRotator Look=FRotator::ZeroRotator;
		bool bObserved=false;
	} Intermission;
	bool bPauseShot=false;
	int32 ArcAge=INDEX_NONE, BlastAge=INDEX_NONE;
	int32 VisibleArcAge=INDEX_NONE, VisibleBlastAge=INDEX_NONE, OverlapAge=INDEX_NONE;
	int32 PreferredRoute=INDEX_NONE;
	// Cards 16..20 and 27..30. Log a summon bounce separately from the original shot.
	int32 RouteAges[9]={INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE,INDEX_NONE};
	int32 SummonSamples=0;
	float SummonDamage=0.f;
	int32 FrostProcs=0;
	bool bGrowth=false;
	bool bDodge=false;
	float ChooseAt=-1.f;
	int32 Dodges=0, AvoidedWalls=0, StepsToSupply=0;
	FVector ChosenDirection=FVector::ZeroVector;
	int32 LastSpawned=0, LastWave=-1, LastZone=-1;
	void ObserveArena(const FPixelRun& Run);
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
