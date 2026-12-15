#pragma once

#include "CoreMinimal.h"
#include "ShiftRules.h"
#include "InputCoreTypes.h"

class ACameraActor;
class APixelShiftController;
class APixelShiftStage;
class UAudioComponent;
class UBoxComponent;
class UCanvas;
class ULyraRangedWeaponInstance;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPixelShiftDepot;
class UStaticMeshComponent;
class USkeletalMeshComponent;
struct FShiftPilot;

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
	void DisplayCharge(const Shift::FSimulation& State,UMaterialInterface* Cursor);
	void Pose(FName Piece,FRotator Angle=FRotator::ZeroRotator,FVector Offset=FVector::ZeroVector);
	void Reset();
};

struct FShiftBurst
{
	enum class EForm : uint8
	{
		Ring, Fragment, Launch, Contact, Wake, Pierce, Bounce,
		Arc, Block, Blast, SplashHit, Fracture, Hurt, PerkHit, Thunder
	};
	FVector Pos=FVector::ZeroVector;
	FVector Velocity=FVector::ZeroVector;
	FVector Scale=FVector::OneVector;
	FRotator Rot=FRotator::ZeroRotator;
	FColor Ink=FColor::White;
	float T=0, End=.2f, Spin=0;
	int32 Recipient=INDEX_NONE;
	EForm Form=EForm::Fragment;
	Shift::ETool Device=Shift::ETool::Falcon;
	bool bCore=false;
	// Only a guided or split flight allocates a short strip of actual positions.
	TArray<FVector> Path;
	bool bSecondary=false;
	Shift::EPerkSource PerkSource=Shift::EPerkSource::None;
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
	bool bArc=false, bDeathBurst=false, bVortexTick=false;
	int32 Hits=1;
	Shift::ETool Device=Shift::ETool::Falcon;
	Shift::EPulse Cause=Shift::EPulse::Hit;
	Shift::EPerkSource PerkSource=Shift::EPerkSource::None;
	static void Push(TArray<FShiftLabel>& Notes,const Shift::FFeedback& E,FString Value,FColor Color,float FontSize);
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
	void Start(Shift::ETool Id,int32 Seed);
	void ResetPose();
	void ShowLobby();
	void Pause(bool Paused);
	void Activate(int32 Which);
	void ProcessEvents();
	void Assist(float Dt);
	const Shift::FParcel* NextAssist() const;
	void ResetAssistSelection();
	void CycleAssist();
	void SetMessage(const FString& Text,FColor Tint,float Duration);
	Shift::FInput GetInput() const;
	FVector2D Mouse() const;
	int32 Hover() const;

	void BuildRoom(int Room,bool bDisplay=false);
	void ClearRoom();
	void Present(float Dt);
	void PoseMob(FShiftRig& Rig,const Shift::FParcel& P);
	void PoseTool();
	void UpdateStageProps(float Dt);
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
	bool bSpecialPage=false;
	float ShelfAngle=118, ShelfTilt=0, ShelfScale=1;


	APixelShiftStage& Scene;
	UPixelShiftDepot& Depot;
	TWeakObjectPtr<APixelShiftController> Player;
	TWeakObjectPtr<APawn> Hero;
	TWeakObjectPtr<AActor> Holder;
	TWeakObjectPtr<USkeletalMeshComponent> HandMesh;
	TWeakObjectPtr<ULyraRangedWeaponInstance> Driver;
	TWeakObjectPtr<ACameraActor> Portrait;
	TWeakObjectPtr<UAudioComponent> Track;
	FName MusicCue=NAME_None;
	TMap<FName,double> LastSfx;
	Shift::FSimulation Sim;
	Shift::ETool Initial=Shift::ETool::Falcon;
	TArray<USceneComponent*> Site;
	TArray<UBoxComponent*> Volumes;
	TArray<UStaticMeshComponent*> Cargo;
	TMap<int32,FShiftRig> Rigs;
	TArray<Shift::FParcel> Showcase;
	FShiftRig Appliance;
	TMap<FColor,TWeakObjectPtr<UMaterialInstanceDynamic>> Inks;
	TArray<UStaticMeshComponent*> Buffer;
	TArray<FShiftBurst> Particles;
	TArray<FShiftLabel> Numbers;
	TArray<FVector> ExtraPositions;
	FRandomStream Visual{719};
	TSharedPtr<FShiftPilot> Pilot;

	FVector2D Viewport=FVector2D(1600,900);
	FVector2D Layout=FVector2D(1600,900);
	float Unit=1.f;
	float Elapsed=0, Life=0, Banner=0, Flash=0, Ouch=0, Kill=0, Reticle=0, StartDelay=0;
	float HitValue=0, Incoming=0, HealthBonus=0;
	float ShieldGain=0, ShieldTime=0;
	FColor CrossColor=FColor::White, BannerColor=FColor::White;
	int32 Use=0, Selection=0, Record=0;
	FString Message;
	bool bReady=false, bFiring=false, bTap=false, bAuto=false, bAssist=false, bAssisted=false;
	int32 AssistId=INDEX_NONE;
	float AssistHold=0, AssistTurn=0, LookGrace=0, LookSearch=0, NoAssistTime=0;
	float AssistBeat=0;
	TOptional<FRotator> LastAssistView;
	bool bPause=false, bMenu=false, bFrozen=false, bMuted=false, bStarted=false;
	bool bFocused=true;
};
