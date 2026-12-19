#pragma once

#include "CoreMinimal.h"
#include "ShiftIntro.h"
#include "ShiftPortrait.h"
#include "ShiftRules.h"
#include "InputCoreTypes.h"

class ACameraActor;
class APixelShiftController;
class APixelShiftStage;
class UAudioComponent;
class UBoxComponent;
class UCapsuleComponent;
class UCanvas;
class ULyraRangedWeaponInstance;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPixelShiftDepot;
class UPawnMovementComponent;
class UStaticMeshComponent;
class USkeletalMeshComponent;
struct FShiftPilot;
struct FShiftShowcase;
struct FShiftStoryArt;

struct FShiftRig
{
	struct FLink
	{
		UStaticMeshComponent* Mesh=nullptr;
		FVector Pivot=FVector::ZeroVector;
	};
	UStaticMeshComponent* Root=nullptr;
	UMaterialInstanceDynamic* Glow=nullptr;
	UMaterialInstanceDynamic* ShellGlow=nullptr;
	TMap<FName,FLink> Parts;
	FName Model=NAME_None;
	float WheelDegrees=0;
	FVector HitDirection=FVector::ZeroVector;
	float HitForce=0, HitAge=100;
	bool bBladeContact=false;
	float ContactLight() const { return bBladeContact && HitAge<.082f?.40f:1.f; }
	void React(const Shift::FFeedback& Event,const FVector& Origin);
	static bool CoinReady(const Shift::FSimulation& S,int32 Side)
	{
		return S.Count()>=2 || (S.Count()==1 && Side==int32(S.RightCoin()));
	}
	static int32 LitGroups(const Shift::FSimulation& S)
	{
		return FMath::Clamp(FMath::DivideAndRoundUp(S.Count()*6,S.Capacity()),0,6);
	}
	void DisplayCharge(const Shift::FSimulation& State,UMaterialInterface* Cursor);
	void Pose(FName Piece,FRotator Angle=FRotator::ZeroRotator,FVector Offset=FVector::ZeroVector);
	void Reset();
};

// Compare homing against the tangent at handoff, never against the fan's initial yaw.
struct FShiftSteering
{
	explicit FShiftSteering(const Shift::FFlight& F);
	double Angle=0;
	double SideCm=0;
	bool bVisible=false;
};

struct FShiftBurst
{
	enum class EForm : uint8
	{
		Ring, Fragment, Launch, Contact, Wake, Pierce, Bounce,
		Arc, Block, Blast, SplashHit, Fracture, Hurt, PerkHit, Thunder, Spread, Intercept, BlastZone, PulseZone, Dispel, CoinSplash,
		BossImpact
	};
	FVector Pos=FVector::ZeroVector;
	FVector Velocity=FVector::ZeroVector;
	FVector Scale=FVector::OneVector;
	FRotator Rot=FRotator::ZeroRotator;
	FColor Ink=FColor::White;
	float T=0, End=.2f, Spin=0;
	int32 Recipient=INDEX_NONE;
	int32 Emitter=INDEX_NONE;
	EForm Form=EForm::Fragment;
	Shift::ETool Device=Shift::ETool::Falcon;
	bool bCore=false;
	// Arc samples stop at the last distance reached before a lock or collision.
	float SampledArc=0;
	TArray<FVector> Path;
	bool bSecondary=false;
	Shift::EPerkSource PerkSource=Shift::EPerkSource::None;
	Shift::EBossMove BossMove=Shift::EBossMove::None;
};

// One frame's clipped footprint, shared by world effects and HUD avoidance.
struct FShiftLowBand
{
	enum class EPhase : uint8 { Guide, Lead, Live };
	FVector A,B;
	float Width;
	EPhase Phase;
};

struct FShiftLabel
{
	FVector Point;
	FString Copy;
	FColor Ink;
	float T=0;
	float Duration=.67f;
	float Size=18.f;
	int32 ParcelId=INDEX_NONE;
	bool bPierced=false, bBounced=false;
	bool bArc=false, bDeathBurst=false, bVortexTick=false, bSecondary=false;
	int32 Hits=1;
	Shift::ETool Device=Shift::ETool::Falcon;
	Shift::EPulse Cause=Shift::EPulse::Hit;
	Shift::EPerkSource PerkSource=Shift::EPerkSource::None;
	double Total=0.;
	static FColor Tone(const Shift::FFeedback& E);
	static void Push(TArray<FShiftLabel>& Notes,const Shift::FFeedback& E,float FontSize);
};

/** Interface between the deterministic encounter and the running Lyra map. All component
 * owners are the map stage, never the original cosmetic actor or animation instances. */
struct FPixelRun
{
	explicit FPixelRun(APixelShiftStage& Stage);
	void Tick(float Dt);
	void Finish();
	bool HandleKey(FKey Key,EInputEvent Event);
	void Paint(UCanvas* Canvas);
	void EnterMenu(bool Menu);
	void OpenDecision();
	void Start(Shift::ETool Id,int32 Seed);
	void ResetPose();
	void KeepMovement(bool bHold);
	void ChangeArena();
	void ShowLobby();
	void OpenIntro();
	void Pause(bool Paused);
	void Activate(int32 Which);
	void ProcessEvents();
	void Assist(float Dt);
	const Shift::FParcel* NextAssist() const;
	void ResetAssistSelection();
	void CycleAssist();
	Shift::FInput GetInput() const;
	FVector2D Mouse() const;
	static FBox2D TrialBounds(const FVector2D& Size)
	{
		const FVector2D Top=Size*.5+FVector2D(-714,284);
		return FBox2D(Top,Top+FVector2D(174,50));
	}
	static FBox2D RerollBounds(const FVector2D& Size)
	{
		const FVector2D Top=Size*.5+FVector2D(-645,199);
		return FBox2D(Top,Top+FVector2D(394,84));
	}
	static bool TryReroll(Shift::FSimulation& Run,FKey Key,EInputEvent Event,int32 Hot);
	int32 Hover() const;

	void BuildRoom(int Room,bool bDisplay=false);
	void ClearRoom();
	void Present(float Dt);
	void PoseMob(FShiftRig& Rig,const Shift::FParcel& P);
	void PoseTool();
	static FTransform PickupFrame(const Shift::FSimulation& S,const Shift::FWeaponCard& Drop)
	{
		const FRotator Face(0,(Drop.Pos-S.Input.View).Rotation().Yaw+90.f,0);
		return FTransform(Face,Drop.Pos+FVector(0,0,67.+FMath::Sin(S.Age*3.4f)*4.));
	}
	void UpdateStageProps(float Dt);
	void SyncBossFootprints();
	template<typename T,typename Add,typename Remove>
	static void ReconcileFootprints(const Shift::FSimulation& State,TMap<int32,T>& Current,Add&& Create,Remove&& Destroy)
	{
		for (auto It=Current.CreateIterator();It;++It)
		{
			if (!State.Mobs.ContainsByPredicate([Id=It.Key()](const Shift::FParcel& P)
				{ return P.Id==Id && P.Type==Shift::EKind::Boss && P.Alive(); }))
			{
				Destroy(It.Value());
				It.RemoveCurrent();
			}
		}
		for (const auto& P:State.Mobs)
		{
			if (P.Type==Shift::EKind::Boss && P.Alive() && !Current.Contains(P.Id)) { Current.Add(P.Id,Create(P)); }
		}
	}
	void UpdateCrew(float Dt);
	void AddCargo(const Shift::FBlock& Block,int32 Arena,bool bDisplay);
	FTransform Grip() const;
	FShiftRig MakeRig(FName Model);
	UStaticMeshComponent* Part(FName Name,USceneComponent* Parent=nullptr,bool bShadow=true);
	UMaterialInterface* Ink(FColor Color);
	void Mark(FName Name,FVector Pos,FVector Scale,FColor Color=FColor::Transparent,FRotator Rot=FRotator::ZeroRotator);
	void Debris(FVector Pos,int32 Amount,FColor Tint,float Force,float Size);
	void Ring(FVector Center,float Radius,FColor Tint,float Length);
	void Trail(float Dt);
	void RenderSignals();
	void ClearFX();
	void Sfx(FName Cue,float Volume=.42f,float Pitch=1.f,float Wait=.035f);
	void Music(FName Cue);
	void UpdateGear();

	// The interactive shelf uses the same simulation, rig and assets as the stage.
	void ShowKit();
	bool ShelfKey(FKey Key,EInputEvent Event);
	void UpdateShelf(float Dt);
	void SelectShelf(Shift::ETool Which);
	Shift::FSimulation Preview;
	bool bInspecting=false, bLeftTurn=false, bRightTurn=false;
	float ShelfAngle=118, ShelfTilt=0, ShelfScale=1;


	APixelShiftStage& Scene;
	UPixelShiftDepot& Depot;
	TWeakObjectPtr<APixelShiftController> Player;
	TWeakObjectPtr<APawn> Hero;
	TWeakObjectPtr<UPawnMovementComponent> HeldMovement;
	TWeakObjectPtr<AActor> Holder;
	TWeakObjectPtr<USkeletalMeshComponent> HandMesh;
	FShiftPortraitBinding PortraitBinding;
	TWeakObjectPtr<ULyraRangedWeaponInstance> Driver;
	TWeakObjectPtr<ACameraActor> Portrait;
	TWeakObjectPtr<UAudioComponent> Track;
	TWeakObjectPtr<UAudioComponent> StoryVoice;
	FName MusicCue=NAME_None;
	TMap<FName,double> LastSfx;
	Shift::FSimulation Sim;
	TArray<USceneComponent*> Site;
	TArray<UBoxComponent*> Volumes;
	TMap<int32,UCapsuleComponent*> BossFootprints;
	TArray<UStaticMeshComponent*> Cargo;
	TMap<int32,FShiftRig> Rigs;
	TMap<int32,FShiftRig> Airdrops;
	TMap<int32,FShiftRig> Sentries;
	TArray<FShiftRig> Companions;
	TArray<Shift::FParcel> Showcase;
	FShiftRig Appliance;
	FShiftRig DroppedTool;
	TMap<FColor,TWeakObjectPtr<UMaterialInstanceDynamic>> Inks;
	TArray<UStaticMeshComponent*> Buffer;
	TArray<FShiftBurst> Particles;
	TArray<FShiftLowBand> LowBands;
	float LeechFlash=0.f, OrbFlash=0.f;
	TArray<FShiftLabel> Numbers;
	// Keep a target's column anchored when a short burst replaces its last label.
	TMap<int32,FVector2f> DamageOffsets;
	TArray<FVector> ExtraPositions;
	FRandomStream Visual{719};
	TSharedPtr<FShiftPilot> Pilot;
#if !UE_BUILD_SHIPPING
	TSharedPtr<FShiftShowcase> ShowcaseTake;
	bool bGMRequested=false;
	bool bGMPanel=false;
	bool bBlockGMClick=false;
	FString GMStatus;
	void ToggleGMPanel(bool bOpen);
	bool GMInput(FKey Key,EInputEvent Event);
#endif
	TSharedPtr<FShiftStoryArt> StoryArt;
	FShiftIntro Intro{TEXT("PixelShiftFirstVisit")};

	FVector2D Viewport=FVector2D(1600,900);
	FVector2D Layout=FVector2D(1600,900);
	float Unit=1.f;
	float Elapsed=0, Life=0, Flash=0, Ouch=0, Kill=0, Reticle=0, StartDelay=0;
	float HitValue=0, Incoming=0;
	float SupplyTime=0, SupplyRewardTime=0, SupplyHeal=0, SupplyShield=0;
	FColor CrossColor=FColor::White;
	int32 Use=0, Selection=0, Record=0;
	bool bReady=false, bFiring=false, bTap=false, bAuto=false, bAssist=false, bAssisted=false;
	int32 AssistId=INDEX_NONE;
	float AssistHold=0, AssistTurn=0, LookGrace=0, LookSearch=0, NoAssistTime=0;
	float AssistBeat=0;
	TOptional<FRotator> LastAssistView;
	bool bPause=false, bMenu=false, bFrozen=false, bMuted=false, bStarted=false;
	bool bFocused=true;
};
