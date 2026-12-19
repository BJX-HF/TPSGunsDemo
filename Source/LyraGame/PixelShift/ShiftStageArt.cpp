#include "PixelRun.h"
#include "ShiftCoin.h"
#include "ShiftHarbour.h"

#include "PixelShiftDepot.h"
#include "PixelShiftPlayer.h"
#include "PixelShiftStage.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Cosmetics/LyraCosmeticWeaponAttachment.h"
#include "Engine/StaticMesh.h"
#include "Equipment/LyraEquipmentManagerComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Weapons/LyraRangedWeaponInstance.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

using namespace Shift;

namespace ShiftMotion
{
	// Quick compression, one smaller counter-motion, then rest. Sampling the
	// curve directly keeps the timing independent of the camera frame rate.
	static float Pulse(float Age,float Delay,float Span)
	{
		const float T=(Age-Delay)/Span;
		return T<=0.f || T>=1.f ? 0.f : FMath::Square(FMath::Sin(UE_PI*T));
	}

	static float Give(EKind Type,EAct Act)
	{
		float Mass=1.f;
		switch (Type)
		{
			case EKind::Boss: Mass=.22f; break;
			case EKind::Ram: Mass=.42f; break;
			case EKind::Crab: Mass=.48f; break;
			case EKind::Whale: Mass=.62f; break;
			case EKind::Fork: Mass=.82f; break;
			default: break;
		}
		return Mass*((Act==EAct::Tell || Act==EAct::Lunge)?.32f:1.f);
	}

	enum class ERigStyle : uint8 { Plain, Parcel, Machine };

	static ERigStyle RigStyle(FName Model)
	{
		if (Model==TEXT("Boss") || Model==TEXT("Press") || Model==TEXT("Overlord")) { return ERigStyle::Machine; }
		for (int32 I=0;I<KindCount;++I)
		{
			if (Model==Kind(EKind(I)).Mesh) { return ERigStyle::Parcel; }
		}
		return ERigStyle::Plain;
	}

	// Keep the shell compressed while the first two frames of the hit are
	// visible. The hinge and the loose parts peak later, in that order.
	struct FImpactPose
	{
		float Snap,Spring,Flop,Lag;
		float Squeeze,Rock;
	};

	static FImpactPose ImpactPose(float Age,float Force,EKind Type,EAct Act,float Slide)
	{
		const float Weight=Force*Give(Type,Act);
		const float Snap=Weight*(1.f-FMath::SmoothStep(.019f,.065f,Age));
		const float Spring=Weight*(Pulse(Age,0,.096f)-.32f*Pulse(Age,.081f,.078f));
		const float Flop=Weight*(Pulse(Age,.009f,.093f)-.36f*Pulse(Age,.089f,.090f));
		const float Lag=Weight*(Pulse(Age,.025f,.092f)-.29f*Pulse(Age,.104f,.088f));
		const float Squeeze=Snap-.24f*Weight*Pulse(Age,.055f,.071f);
		// The coin already moves the whole body. Keep the impact itself
		// intact, easing just the extra tilt as the physical slide peaks.
		const float Rock=(.44f*Snap+.92f*Spring)*(1.f-.40f*Slide);
		return {Snap,Spring,Flop,Lag,Squeeze,Rock};
	}

	// The visor, eyes and shell share one vertex-colour mesh. Keep the visor
	// dark on the very first frame, including contacts during a warning.
	struct FHitLight
	{
		float Trim,Shell;
	};

	static FHitLight HitLight(EKind Type,float Hit,float Tell,float Age)
	{
		if (Type==EKind::Boss) { return {Hit*.16f+Tell*.03f,Hit*.061f+Tell*.016f}; }
		const float Peak=Hit*(1.f-.86f*FMath::SmoothStep(.014f,.050f,Age));
		const float Trim=Type==EKind::Runner?.038f:(Type==EKind::Whale?.055f:.094f);
		// Do not add two flashes on a telegraph. The moving fins, lid and
		// ears carry the warning while the contact fades before the backswing.
		return {FMath::Max(Peak*Trim,Tell*Trim*.39f),FMath::Max(Peak*.005f,Tell*.0015f)};
	}

	static FRotator FollowThrough(EKind Type,float Spring,float Front,float Side,float Slide)
	{
		if (Type!=EKind::Runner && Type!=EKind::Whale) { return FRotator::ZeroRotator; }
		// Carry the hit through the upper silhouette. A straight-on impact
		// still cants the ear line, without rotating the attack heading.
		const float Hinge=FMath::Clamp(Spring*(Type==EKind::Runner?7.f:10.f),-3.5f,9.f)*(1.f-.35f*Slide);
		return FRotator(Front*Hinge,0,(Side+.60f*Front)*Hinge);
	}

	struct FBossImpact
	{
		float Left,Right,Chest;

		FVector Shoulder(bool bLeft,float Front) const
		{
			const float Pull=bLeft?Left:Right;
			return FVector(-Front*(14.f*Pull+9.f*Chest),(bLeft?21.f:-21.f)*Pull,-15.f*Pull);
		}

		void TiltChest(float Front,float Side,FVector& Base,FRotator& Angle) const
		{
			Angle.Pitch+=Front*Chest*4.5f;
			Angle.Roll+=Side*Chest*5.f;
			Base.Z-=7.f*Chest;
		}
	};

	// The floating cabinet has considerable mass but its shoulder hinges give
	// immediately. The cabinet follows after one frame, then settles once.
	static FBossImpact BossImpact(float Age,float Force,EAct Act,float Side)
	{
		const float Strength=FMath::Clamp(Force*.90f,0.f,1.22f);
		const bool bBraced=Act==EAct::Tell || Act==EAct::Lunge;
		const float Close=1.f-FMath::SmoothStep(.024f,.081f,Age)-.30f*Pulse(Age,.079f,.090f);
		const float Pull=Strength*(bBraced?.66f:1.f)*Close;
		// A positive impulse along local Y arrives from the left (-Y).
		const float Bias=.40f*FMath::Clamp(Side,-1.f,1.f);
		const float Chest=Strength*(bBraced?.32f:1.f)*(Pulse(Age,.015f,.105f)-.31f*Pulse(Age,.103f,.087f));
		return {Pull*(.84f+Bias),Pull*(.84f-Bias),Chest};
	}

	static FTransform ShellPose(const FParcel& P,const FImpactPose& Impact,
		FVector Base,FRotator Angle,float Squash,float Arrival,FVector EyeOffset)
	{
		// Compress the front silhouette as well as the depth. Even a head-on
		// hit must read when the view hides most of the backward rotation.
		const float Width=1.f+.37f*(1.f-Squash);
		const FVector Scale=FVector(Width,Width,Squash)*Arrival*
			(FVector::OneVector-FVector(.105,.125,.16)*Impact.Squeeze);
		FTransform Pose(Angle,Base,Scale);
		// Bound the visible lens to the inner third of the same sphere used
		// by Intersect. Allow a little travel on contact and pivot the rest of
		// the shell around it. An arriving mesh grows from the floor as before.
		const FType& Shape=Kind(P.Type);
		const FVector Anchor=Arrival==1.f?P.Core():FMath::Lerp(P.Base(),P.Core(),double(Arrival));
		const FVector Drift=Pose.TransformPosition(Shape.Eye+EyeOffset)-Anchor;
		Pose.AddToTranslation(Drift.GetClampedToMaxSize(Shape.Core*.32*Arrival)-Drift);
		return Pose;
	}

	static float KeyWind(EAct Act,float Phase)
	{
		// Wind the key with the squad's warning clock, unwind on its dash.
		// Both ends are whole turns, so the joints meet at either transition.
		if (Act==EAct::Tell) { return 720.f*Phase*Phase; }
		if (Act==EAct::Lunge) { return 720.f*FMath::Square(1.f-Phase); }
		return 0.f;
	}

	static float CrownHeading(const FParcel& P,bool bRage)
	{
		// A shock ring has a fixed world-space gap. The other volleys still
		// use the omitted rays, indexed without counting inserted rings.
		if (P.BossForm!=EBossForm::Overlord || (P.Act!=EAct::Tell && P.Act!=EAct::Cast && P.Act!=EAct::Rest)) { return 0.f; }
		const int32 Shot=P.Shots-int32(P.Act==EAct::Rest);
		if (Shot<0) { return 0.f; }
		const float Fade=P.Act==EAct::Tell?FMath::SmoothStep(0.f,.32f,P.Progress()):
			P.Act==EAct::Rest?1.f-FMath::SmoothStep(.2f,1.f,P.Progress()):1.f;
		if (Shot%4==3)
		{
			const float Gap=P.Act==EAct::Rest?(Shot/4%2?-45.f:45.f):P.GapYaw()-P.Yaw;
			return Gap*Fade;
		}
		const int32 Volley=Shot-Shot/4;
		if (Volley%2!=0) { return 0.f; }
		return (Volley%4==0?1.f:-1.f)*(bRage?27.f:33.75f)*Fade;
	}

	static FVector GroundPivot(const FTransform& Body,const FVector& Pivot,double Floor,float Lift)
	{
		// Correct the height after the body has pivoted around its lens.
		// Both wheel centres stay level even when their chassis rolls.
		FVector Centre=Body.TransformPosition(Pivot);
		Centre.Z=Floor+(Pivot.Z+Lift)*Body.GetScale3D().Z;
		return Body.InverseTransformPosition(Centre);
	}

	static void GroundPart(FShiftRig& Rig,FName Piece,const FParcel& P,const FTransform& Body,
		float Pitch,float Lift,float StepX=0,float StepY=0,float Roll=0)
	{
		const auto* Joint=Rig.Parts.Find(Piece);
		if (!Joint) { return; }
		const FVector Pivot=GroundPivot(Body,Joint->Pivot+FVector(StepX,StepY,0),P.Base().Z,Lift);
		const FQuat Rotation=Body.GetRotation().Inverse()*FRotator(Pitch,P.Yaw,Roll).Quaternion();
		Joint->Mesh->SetRelativeLocationAndRotation(Pivot,Rotation);
	}

	static FTransform CastPose(const FTransform& Palm,ETool ToolId,float Age)
	{
		// Start exactly at the socket. This offset is visual only and never
		// enters the hand transform used for aiming, cover, or flight origins.
		if (Age<=0.f || Age>=.22f) { return Palm; }
		const bool bWater=ToolId==ETool::Tide;
		const bool bWheel=ToolId==ETool::Gemini;
		const float Duration=bWater?.096f:(bWheel?.081f:.046f);
		const float Beat=Pulse(Age,0,Duration)-.24f*Pulse(Age,Duration*.73f,Duration*1.32f);
		const float Lift=Beat*(bWater?4.25f:(bWheel?3.6f:1.7f));
		const float Roll=Beat*(bWater?-4.8f:(bWheel?2.3f:-.9f));
		FTransform Shown=Palm;
		Shown.AddToTranslation(Palm.GetRotation().RotateVector(FVector(-Beat*(bWater?1.12f:.8f),0,0)));
		Shown.SetRotation(Palm.GetRotation()*FRotator(Lift,0,Roll).Quaternion());
		return Shown;
	}
}

void FShiftRig::React(const FFeedback& Event,const FVector& Origin)
{
	if (Event.bVortexTick || Event.PerkSource==EPerkSource::Trail || Event.Amount<=0.f) { return; }
	const bool bRelay=Event.bArc || Event.bDeathBurst || Event.bPierced || Event.bBounced;
	const FVector Direction=(Event.Pos-(bRelay?Event.End:Origin)).GetSafeNormal2D();
	float Strength=Event.Device==ETool::Falcon?.86f:(Event.Device==ETool::Gemini?1.28f:1.14f);
	if (Event.bBounced) { Strength=1.07f; }
	if (Event.What==EPulse::Core) { Strength*=1.26f; }
	// Indirect contacts never outrank even a normal direct hit. Protect its
	// return stroke from a late side hit without suppressing the next shot.
	const bool bIndirect=Event.What==EPulse::Burst || Event.bSecondary;
	if (Event.What==EPulse::Burst) { Strength=Event.bDeathBurst?.84f:(Event.bArc?.76f:.68f); }
	if (Event.bSecondary) { Strength*=.48f; }
	if (HitAge<(bIndirect?.133f:.078f) && HitForce>=Strength) { return; }
	bBladeContact=Event.PerkSource==EPerkSource::Orbit;
	HitForce=Strength;
	HitDirection=Direction;
	if (Event.Source==EKind::Boss && !bRelay && Event.What==EPulse::Hit)
	{
		// Direct contacts carry the target centre in End. A grazing shot can
		// hit either shoulder even when the flight is nearly straight ahead.
		const FVector Inward=(Event.End-Event.Pos).GetSafeNormal2D();
		HitDirection=(Direction*.32+Inward*.68).GetSafeNormal2D(UE_SMALL_NUMBER,Direction);
	}
	HitAge=0;
}

void FShiftRig::Pose(FName Piece,FRotator Angle,FVector Offset)
{
	if (const FLink* Link=Parts.Find(Piece)) { Link->Mesh->SetRelativeLocationAndRotation(Link->Pivot+Offset,Angle); }
}

void FShiftRig::Reset()
{
	for (auto& KV:Parts) { KV.Value.Mesh->DestroyComponent(); }
	Parts.Reset();
	if (Root) { Root->DestroyComponent(); Root=nullptr; }
	Glow=nullptr;
	ShellGlow=nullptr;
	Model=NAME_None;
	WheelDegrees=0;
	HitDirection=FVector::ZeroVector;
	HitAge=100;
	HitForce=0;
	bBladeContact=false;
}

UStaticMeshComponent* FPixelRun::Part(FName Name,USceneComponent* Parent,bool bShadow)
{
	UStaticMeshComponent* C=NewObject<UStaticMeshComponent>(&Scene);
	C->SetupAttachment(Parent?Parent:Scene.GetRootComponent());
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Depot.Meshes.FindChecked(Name));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetGenerateOverlapEvents(false);
	C->SetCastShadow(bShadow);
	if (!bShadow)
	{
		C->SetVisibleInRayTracing(false);
		C->SetAffectDistanceFieldLighting(false);
		C->SetAffectDynamicIndirectLighting(false);
	}
	C->RegisterComponent();
	return C;
}

FShiftRig FPixelRun::MakeRig(FName Model)
{
	FShiftRig Rig;
	Rig.Model=Model;
	Rig.Root=Part(Model);
	const auto Style=ShiftMotion::RigStyle(Model);
	const bool bBoss=Style==ShiftMotion::ERigStyle::Machine;
	const bool bParcel=Style==ShiftMotion::ERigStyle::Parcel;
	if (bParcel) { Rig.ShellGlow=Rig.Root->CreateDynamicMaterialInstance(0); }
	else if (!bBoss) { Rig.Glow=Rig.Root->CreateDynamicMaterialInstance(0); }
	const FString Prefix=Model.ToString()+TEXT("_");
	for (const auto& KV:Depot.Meshes)
	{
		const FString Name=KV.Key.ToString();
		if (!Name.StartsWith(Prefix)) { continue; }
		auto* C=Part(KV.Key,Rig.Root);
		if (bParcel)
		{
			// Foot contact and the dark facial plate stay readable at peak flash.
			if (Name.Contains(TEXT("_Foot")) || Name.Contains(TEXT("_Wheel"))) { C->SetMaterial(0,Rig.ShellGlow); }
			else if (!Rig.Glow) { Rig.Glow=C->CreateDynamicMaterialInstance(0); }
			else { C->SetMaterial(0,Rig.Glow); }
		}
		else if (!bBoss) { C->SetMaterial(0,Rig.Glow); }
		const FVector Pivot=Depot.Hinges.FindChecked(KV.Key);
		C->SetRelativeLocation(Pivot);
		Rig.Parts.Add(FName(*Name.RightChop(Prefix.Len())),{C,Pivot});
	}
	if (bBoss)
	{
		// The shoulders occupy much more screen space than the crown. Give them
		// a dimmer response so a sustained ripple preserves the red shell.
		if (const auto* Crown=Rig.Parts.Find(TEXT("Crown"))) { Rig.Glow=Crown->Mesh->CreateDynamicMaterialInstance(0); }
		for (bool bLeft:{true,false})
		{
			const auto* Arm=Rig.Parts.Find(bLeft?TEXT("ArmL"):TEXT("ArmR"));
			if (!Arm) { continue; }
			if (!Rig.ShellGlow) { Rig.ShellGlow=Arm->Mesh->CreateDynamicMaterialInstance(0); }
			else { Arm->Mesh->SetMaterial(0,Rig.ShellGlow); }
			if (auto* Claw=Rig.Parts.Find(bLeft?TEXT("ClawL"):TEXT("ClawR")))
			{
				Claw->Pivot-=Arm->Pivot;
				Claw->Mesh->AttachToComponent(Arm->Mesh,FAttachmentTransformRules::KeepRelativeTransform);
				Claw->Mesh->SetRelativeLocation(Claw->Pivot);
			}
		}
	}
	return Rig;
}

void FPixelRun::ClearRoom()
{
	for (auto& Entry:Rigs) { Entry.Value.Reset(); }
	Rigs.Reset();
	for (auto& Entry:Airdrops) { Entry.Value.Reset(); }
	Airdrops.Reset();
	for (auto& Entry:Sentries) { Entry.Value.Reset(); }
	Sentries.Reset();
	for (auto& Companion:Companions) { Companion.Reset(); }
	Companions.Reset();
	Appliance.Reset();
	DroppedTool.Reset();
	for (auto* C:Site) { C->DestroyComponent(); }
	Site.Reset(); Cargo.Reset(); Volumes.Reset(); Showcase.Reset();
	for (auto& Pair:BossFootprints) { Pair.Value->DestroyComponent(); }
	BossFootprints.Reset();
	ClearFX();
}

namespace
{
	FName SupplyModel(ESupply Kind)
	{
		switch (Kind)
		{
			case ESupply::Health: return TEXT("SupplyHealth");
			case ESupply::Shield: return TEXT("SupplyShield");
			case ESupply::Blast: return TEXT("SupplyBlast");
			case ESupply::Pulse: return TEXT("SupplyPulse");
			case ESupply::None: break;
		}
		return NAME_None;
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSupplyBindings,"PixelShift.Feedback.SupplyBindings",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftSupplyBindings::RunTest(const FString&)
{
	const auto* Depot=LoadObject<UPixelShiftDepot>(nullptr,TEXT("/Game/PixelShift/DA_07.DA_07"));
	if (!TestNotNull(TEXT("Supply depot"),Depot)) { return false; }
	const TCHAR* Names[]={TEXT("SupplyHealth"),TEXT("SupplyShield"),TEXT("SupplyBlast"),TEXT("SupplyPulse")};
	TestTrue(TEXT("Scenery has no supply model"),SupplyModel(ESupply::None).IsNone());
	for (int32 I=0;I<UE_ARRAY_COUNT(Names);++I)
	{
		const FName Model=SupplyModel(ESupply(I+1));
		TestTrue(Names[I],Model==Names[I]);
		for (bool bChute:{false,true})
		{
			const FString Piece=Model.ToString()+(bChute?TEXT("_Chute"):TEXT(""));
			const FName Key(*Piece);
			const auto* Mesh=Depot->Meshes.Find(Key);
			const FVector* Pivot=Depot->Hinges.Find(Key);
			TestTrue(*Piece,Mesh && Mesh->Get() && Mesh->Get()->GetOutermost()->GetName()==
				FString(TEXT("/Game/PixelShift/Crew/SM_"))+Piece && Pivot && Pivot->Equals(FVector(0,0,bChute?86:0)));
		}
	}
	return true;
}
#endif

void FPixelRun::AddCargo(const FBlock& B,int32 Arena,bool bDisplay)
{
	// A landed package gets the same index as its simulation box. It can be
	// shot and cuts a sight line, but must never trap a pawn on arrival.
	if (B.Supply!=ESupply::None)
	{
		auto* Package=Part(SupplyModel(B.Supply));
		Package->SetRelativeLocation(B.Center-FVector(0,0,B.Half.Z));
		Package->SetVisibility(B.Active() && !bDisplay);
		Cargo.Add(Package);
		Site.Add(Package);
		Volumes.Add(nullptr);
		return;
	}
	const bool bTall=B.Half.Y>B.Half.X;
	auto* Mesh=Part(FName(*FString::Printf(TEXT("Cargo%d"),Arena+1)));
	Mesh->SetRelativeLocationAndRotation(FVector(B.Center.X,B.Center.Y,0),FRotator(0,bTall?90:0,0));
	Mesh->SetRelativeScale3D(bTall ? FVector(B.Half.Y/250.,B.Half.X/135.,1) : FVector(B.Half.X/250.,B.Half.Y/135.,1));
	Mesh->SetVisibility(B.Active() && !bDisplay);
	Cargo.Add(Mesh);
	Site.Add(Mesh);

	UBoxComponent* Collision=NewObject<UBoxComponent>(&Scene);
	Collision->SetMobility(EComponentMobility::Movable);
	Collision->SetupAttachment(Scene.GetRootComponent());
	Collision->SetBoxExtent(B.Half);
	Collision->SetRelativeLocation(B.Center);
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collision->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
	Collision->SetCanEverAffectNavigation(false);
	Collision->SetGenerateOverlapEvents(false);
	Collision->SetHiddenInGame(true);
	if (bDisplay || !B.Active()) { Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
	Collision->RegisterComponent();
	Volumes.Add(Collision);
	Site.Add(Collision);
}

// Bosses are stationary. Keep each blocking capsule until its own owner dies,
// including simultaneous targets in the development range. Never index by mob order.
void FPixelRun::SyncBossFootprints()
{
	ReconcileFootprints(Sim,BossFootprints,[this](const FParcel& Station)
	{
		// The fixed kiosk has a floating skirt. Walking through the centre
		// lets an upward shoulder view sit directly underneath the mesh.
		// Keep the round footprint stable while the art turns and bobs.
		const float Radius=Kind(Station.Type).Radius+20.f;
		auto* Footprint=NewObject<UCapsuleComponent>(&Scene);
		Footprint->SetMobility(EComponentMobility::Movable);
		Footprint->SetupAttachment(Scene.GetRootComponent());
		// The vertical side, not the sloped end caps, spans the walk and jump.
		Footprint->InitCapsuleSize(Radius,Radius+260.f);
		Footprint->SetRelativeLocation(Station.Pos+FVector(0,0,240));
		Footprint->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Footprint->SetCollisionObjectType(ECC_WorldDynamic);
		Footprint->SetCollisionResponseToAllChannels(ECR_Ignore);
		Footprint->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
		Footprint->CanCharacterStepUpOn=ECB_No;
		Footprint->SetCanEverAffectNavigation(false);
		Footprint->SetGenerateOverlapEvents(false);
		Footprint->SetHiddenInGame(true);
		Footprint->RegisterComponent();
		return Footprint;
	},[](UCapsuleComponent* Old){ Old->DestroyComponent(); });
}

void FPixelRun::BuildRoom(int Room,bool bDisplay)
{
	ClearRoom();
	const int32 Arena=Shift::ArenaIndex(Room);
	const int32 Act=Shift::Harbour::ActForRoom(Room);
	Scene.SetHarbourAct(Act);
	const FString Suffix=FString::FromInt(Arena+1);
	const FString ZoneMesh=Act==0 ? TEXT("Zone")+Suffix : FString::Printf(TEXT("Act%dZone%s"),Act+1,*Suffix);
	Site.Add(Part(FName(*ZoneMesh)));
	UE_LOG(LogTemp,Display,TEXT("PixelShift ARENA zone=%d mesh=%s display=%d"),Room+1,*ZoneMesh,bDisplay);
	const TArray<FBlock> Blocks=bDisplay?Shift::Layout(0):Sim.Boxes;
	for (const auto& B:Blocks) { AddCargo(B,Arena,bDisplay); }
	if (!bDisplay) { SyncBossFootprints(); }
	auto Accent = [this](FVector At,FColor Color,float Power,float Range)
	{
		auto* Light=NewObject<UPointLightComponent>(&Scene);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(Scene.GetRootComponent());
		Light->SetRelativeLocation(At);
		Light->SetCastShadows(false);
		Light->SetLightColor(FLinearColor::FromSRGBColor(Color));
		Light->SetAttenuationRadius(Range);
		Light->SetSourceRadius(45);
		Light->SetSoftSourceRadius(85);
		Light->SetSpecularScale(Shift::Harbour::AccentSpecular);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Power);
		Light->RegisterComponent();
		Site.Add(Light);
	};
	static const FColor Lanes[]={FColor(83,238,200),FColor(112,213,255),FColor(255,153,92),FColor(191,145,255)};
	const FColor Rim=Act==1?FColor(255,197,153):(Act==2?FColor(132,239,227):Lanes[Arena]);
	Accent(FVector(1610,0,550),Rim,440,1800);
	if (Act!=0) { Accent(FVector(-320,1540,530),Lanes[Arena],215,1280); }
	if (bDisplay)
	{
		Accent(FVector(-1050,-230,530),FColor(255,221,198),96,935);
		Accent(FVector(-175,640,445),FColor(92,236,255),130,1020);
		auto Exhibit=[this](EKind Type,FVector Pos,float Yaw)
		{
			FParcel& P=Showcase.AddDefaulted_GetRef();
			P.Id=1000+Showcase.Num(); P.Type=Type; P.Pos=Pos; P.Yaw=Yaw; P.HP=P.MaxHP=Kind(Type).Life;
			P.Action(EAct::Chase,1);
		};
		Exhibit(EKind::Runner,FVector(-654,-134,0),161);
		Exhibit(EKind::Bee,FVector(-424,45,0),217);
		Exhibit(EKind::Whale,FVector(-222,128,0),206);
		Exhibit(EKind::Crab,FVector(120,-348,0),165);
		Exhibit(EKind::Boss,FVector(733,-98,0),184);
	}
}

void FPixelRun::UpdateStageProps(float Dt)
{
	if (Sim.State==EState::Lobby) { return; }
	if (!BossFootprints.IsEmpty()) { SyncBossFootprints(); }
	for (auto It=Airdrops.CreateIterator();It;++It)
	{
		if (!Sim.Supplies.ContainsByPredicate([Id=It.Key()](const FSupply& Drop){return Drop.Id==Id;}))
		{
			It.Value().Reset();
			It.RemoveCurrent();
		}
	}
	for (const FSupply& Drop:Sim.Supplies)
	{
		auto* Rig=Airdrops.Find(Drop.Id);
		if (!Rig) { Rig=&Airdrops.Add(Drop.Id,MakeRig(SupplyModel(Drop.Kind))); }
		const FVector Root=Drop.Pos-FVector(0,0,Drop.Landing.Z);
		const float Fold=1.f-FMath::SmoothStep(.85f,1.f,Drop.Progress());
		// Only the canopy sways. The box follows the physical descent exactly.
		Rig->Root->SetRelativeLocation(Root);
		Rig->Pose(TEXT("Chute"),FRotator(0,0,4.f*Fold*FMath::Sin(Drop.Life*3.5f)));
		const FVector ToEye=Sim.Input.View-Drop.Pos;
		const bool bVisible=ToEye.Size2D()>94. || ToEye.Z>257. || ToEye.Z<-55.;
		if (bVisible!=Rig->Root->IsVisible()) { Rig->Root->SetVisibility(bVisible,true); }
	}
	while (Cargo.Num()<Sim.Boxes.Num()) { AddCargo(Sim.Boxes[Cargo.Num()],ArenaIndex(Sim.Room),false); }
	for (int32 Index=0;Index<Sim.Boxes.Num();++Index)
	{
		const auto& B=Sim.Boxes[Index];
		if (B.Active())
		{
			auto* Mesh=Cargo[Index];
			const double Floor=B.bCameraCut ? FMath::Min(0.,14.-2.*B.Half.Z) : 0.;
			const FVector Previous=Mesh->GetRelativeLocation();
			if (Previous.Z!=Floor)
			{
				// Expose the shoulder immediately, then restore the full silhouette.
				const double Height=B.bCameraCut ? Floor : FMath::FInterpConstantTo(Previous.Z,0.,double(Dt),3100.);
				Mesh->SetRelativeLocation(FVector(B.Center.X,B.Center.Y,Height));
			}
			continue;
		}
		if (!B.Active() && Cargo[Index]->IsVisible())
		{
			Cargo[Index]->SetVisibility(false);
			if (auto* Collision=Volumes[Index]) { Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		}
	}
}

void FPixelRun::UpdateGear()
{
	// The retargeted body is a child actor and can arrive after the equipment.
	// Bind this run's surface overrides once. Keep the original sockets and anim graph.
	if (!HandMesh.IsValid())
	{
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Hero.Get(),true);
		for (USkeletalMeshComponent* Mesh:Meshes)
		{
			if (Mesh->GetBoneIndex(TEXT("手首_R"))!=INDEX_NONE && Mesh->GetBoneIndex(TEXT("手首_L"))!=INDEX_NONE)
			{
				HandMesh=Mesh;
				PortraitBinding.Apply(*Mesh,Depot);
				UE_LOG(LogTemp,Display,TEXT("PixelShift PALMS %s"),*GetNameSafe(Mesh->GetOwner()));
				break;
			}
		}
	}
	if (Holder.IsValid() && Driver.IsValid()) { return; }
	auto* Equipment=Hero->FindComponentByClass<ULyraEquipmentManagerComponent>();
	if (!Equipment) { return; }
	Driver=Equipment->GetFirstInstanceOfType<ULyraRangedWeaponInstance>();
	if (!Driver.IsValid()) { return; }
	for (AActor* Obj:Driver->GetSpawnedActors())
	{
		if (!IsValid(Obj)) { continue; }
		// Only the old equipment actor is hidden, never the body or its cosmetic part.
		Obj->SetActorHiddenInGame(true);
		Holder=Obj;
	}
	if (Holder.IsValid())
	{
		UE_LOG(LogTemp,Display,TEXT("PixelShift GRIP actor=%s anchor=%s"),
			*Holder->GetName(),*Holder->GetActorTransform().ToString());
	}
}

namespace
{
	FVector ShiftPalm(const USkeletalMeshComponent& Mesh,FName Wrist,FName Knuckle,FName Finger,FName Thumb)
	{
		const FVector Hand=Mesh.GetSocketLocation(Wrist);
		if (Mesh.GetBoneIndex(Knuckle)==INDEX_NONE || Mesh.GetBoneIndex(Finger)==INDEX_NONE ||
			Mesh.GetBoneIndex(Thumb)==INDEX_NONE) { return Hand; }
		// The centre of the closed fingers remains stable even as the wrist bends.
		return (Hand+Mesh.GetSocketLocation(Knuckle)+Mesh.GetSocketLocation(Finger)+Mesh.GetSocketLocation(Thumb))*.25;
	}
}

FTransform FPixelRun::Grip() const
{
	const FVector Body=Hero->GetActorLocation();
	FVector Eye;
	FRotator Look;
	Player->GetPlayerViewPoint(Eye,Look);
	const FVector Gaze=Look.Vector();
	FVector Base=Body+Hero->GetActorRightVector()*21+Gaze*29+FVector(0,0,32);
	FVector Support=FVector::ZeroVector;
	if (Holder.IsValid() && FVector::DistSquared(Body,Holder->GetActorLocation())<120.*120.)
	{
		Base=Holder->GetActorLocation();
	}
	else if (auto* DriverMesh=LyraCosmeticWeaponAttachment::FindDriver(Hero.Get()))
	{
		if (DriverMesh->DoesSocketExist(TEXT("hand_r")))
		{
			const FVector Hand=DriverMesh->GetSocketLocation(TEXT("hand_r"));
			if (FVector::DistSquared(Body,Hand)<120.*120.) { Base=Hand; }
		}
	}
	if (const auto* Mesh=HandMesh.Get())
	{
		const FVector Right=ShiftPalm(*Mesh,TEXT("手首_R"),TEXT("中指１_R"),TEXT("中指２_R"),TEXT("親指２_R"));
		const FVector Left=ShiftPalm(*Mesh,TEXT("手首_L"),TEXT("中指１_L"),TEXT("中指２_L"),TEXT("親指２_L"));
		// During spawn or teleport a child pose can briefly belong to the previous location.
		if (FVector::DistSquared(Body,Right)<120.*120. && FVector::DistSquared(Right,Left)>8.*8.)
		{
			Base=Right;
			Support=(Left-Right).GetSafeNormal();
		}
	}
	// The movement pose can turn the supporting hand sideways. Let it influence the
	// tool gently while the camera sets its principal direction. No world-space lag.
	const FVector TowardCentre=FVector::VectorPlaneProject(Eye-Base,Gaze).GetClampedToMaxSize(58.);
	const FVector Sway=FVector::VectorPlaneProject(Support,Gaze);
	const FVector Forward=(Gaze+TowardCentre/320.+Sway*.11).GetSafeNormal();
	FRotator Rotation=Forward.Rotation();
	// Rotate around the retained palm anchor during the refill, not around
	// the tool's centre. The front stays level when the last light commits.
	const float Lift=FMath::Square(FMath::Sin(PI*Sim.Progress()));
	Rotation.Roll=-18.f*Lift;
	Rotation.Pitch+=7.f*Lift;
	const float Change=FMath::Clamp(Sim.SwitchDelay/.22f,0.f,1.f);
	Rotation.Pitch-=Change*22;
	return FTransform(Rotation,Base,FVector(.82));
}

void FPixelRun::PoseTool()
{
	if (Sim.State==EState::Lobby) { return; }
	const FName ID=Tool(Sim.Current).Mesh;
	if (Appliance.Model!=ID)
	{
		Appliance.Reset();
		Appliance=MakeRig(ID);
	}
	Appliance.Root->SetWorldTransform(ShiftMotion::CastPose(Grip(),Sim.Current,Sim.LastFire));
	Appliance.DisplayCharge(Sim,Ink(FColor(255,159,49)));

	// The pickup is a separate instance of the actual model. Never reparent
	// the player's tool or copy its partially spent magazine onto the card.
	if (!Sim.WeaponCard.IsSet())
	{
		if (DroppedTool.Root) { DroppedTool.Reset(); }
		return;
	}
	const auto& Drop=Sim.WeaponCard.GetValue();
	const FName DropID=Tool(Drop.Tool).Mesh;
	if (DroppedTool.Model!=DropID)
	{
		DroppedTool.Reset();
		DroppedTool=MakeRig(DropID);
	}
	const bool bNear=Sim.CanPickWeapon();
	const FTransform Frame=PickupFrame(Sim,Drop);
	const float Size=bNear?.94f:.79f;
	const FVector Pivot(17,0,7);
	DroppedTool.Root->SetWorldTransform(FTransform(Frame.GetRotation(),Frame.TransformPosition(-Pivot*Size),FVector(Size)));
	if (DroppedTool.Glow) { DroppedTool.Glow->SetScalarParameterValue(TEXT("Flash"),bNear?.16f:.035f); }
}

void FPixelRun::PoseMob(FShiftRig& Rig,const FParcel& P)
{
	const bool bTell=P.Act==EAct::Tell;
	const bool bRunning=P.Act==EAct::Chase;
	const bool bRest=P.Act==EAct::Rest;
	// Simulation time and tell progress both stop for a frozen parcel.
	// Only the impact flash and the brief recoil use the independent hit clock.
	const float Time=P.Age;
	const float Beat=FMath::Sin(P.Id+Time*14);
	const float Breath=FMath::Sin(P.Id+Time*3.4f);
	const float H=FMath::Clamp(P.Flash/.082f,0.f,1.f);
	// Store the impact vector in world space. Turning toward the player during
	// recovery must not drag an earlier side hit around with the face.
	const FVector Forward=P.Heading();
	const FVector Direction=Rig.HitDirection.IsNearlyZero()?-Forward:Rig.HitDirection;
	const float Side=float(FVector::DotProduct(Direction,FVector::CrossProduct(FVector::UpVector,Forward)));
	const float Front=float(-FVector::DotProduct(Direction,Forward));
	const bool bFlying=P.Type==EKind::Bee || P.Type==EKind::Rush;
	const float Lean=P.PushLeft>0?FMath::Sin(UE_PI*P.PushLeft/CoinMotion::PushTime):0.f;
	const auto Impact=ShiftMotion::ImpactPose(Rig.HitAge,Rig.HitForce,P.Type,P.Act,Lean);
	const float Snap=Impact.Snap,Spring=Impact.Spring,Flop=Impact.Flop,Lag=Impact.Lag,Rock=Impact.Rock;
	const bool bRanged=!P.IsCharger();
	const float Released=bRest && bRanged?FMath::Max(0.f,P.Span-P.Timer):1.f;
	const float Launch=ShiftMotion::Pulse(Released,0,.16f);
	const float Charge=bTell?P.Progress():FMath::Square(FMath::Max(0.f,1.f-Released/.096f));
	float Arrival=1;
	if (P.Act==EAct::Arrive) { Arrival=FMath::Clamp(P.Progress()*2.f,.03f,1.f); }
	FVector Base=P.Base();
	FRotator Angle(Front*Rock*9.f,P.Yaw+Side*Rock*4.f,Side*Rock*9.f);
	float Squash=1.f;
	FVector EyeOffset=FVector::ZeroVector;
	if (P.Type==EKind::Runner)
	{
		const float Brace=FMath::Clamp(.88f*Snap+Spring*.96f+(P.PushLeft>0?P.PushLeft/CoinMotion::PushTime:0.f),0.f,1.f);
		const float Stride=bRunning?Beat*(1-Brace):0;
		// Keep the feet on the ground when folding into the warning stance.
		// Most of the wind-up comes from the long ears above the lens.
		Squash-=Charge*.13f;
		Base.Z+=FMath::Abs(Stride)*8;
		Angle.Pitch-=Charge*4.5f;
		Angle.Roll+=Stride*5+Rock*3;
		// Fold the ear roots in with the lid, then let the tips whip back
		// out of phase. Their outline remains visible above the contact FX.
		const float Fold=Snap*11.f;
		Rig.Pose(TEXT("EarL"),FRotator(-10+Breath*5-26*Charge+Flop*34,0,Beat*5+Fold+Flop*(17-12*Side)));
		Rig.Pose(TEXT("EarR"),FRotator(-8+Breath*7-26*Charge+Lag*29,0,-Beat*5-Fold-Lag*(16+12*Side)));
		Rig.Pose(TEXT("FootL"),FRotator(Stride*13-Brace*10,0,0),FVector(Stride*17+Brace*8,-Brace*4,FMath::Max(0.f,Stride*10)));
		Rig.Pose(TEXT("FootR"),FRotator(-Stride*13-Brace*6,0,0),FVector(-Stride*17-Brace*6,Brace*4,FMath::Max(0.f,-Stride*10)));
	}
	else if (bFlying)
	{
		const float Wing=FMath::Sin(Time*27)*26*(1-Charge)+16*Charge+Launch*19;
		Rig.Pose(TEXT("WingL"),FRotator(0,Charge*29+Spring*21,Wing-37*Flop));
		Rig.Pose(TEXT("WingR"),FRotator(0,-Charge*29-Spring*21,-Wing+34*Lag));
		Angle.Roll+=Breath*5+Rock*(P.Type==EKind::Bee?6:-5);
		Base.Z-=Rock*6;
		Angle.Pitch+=Charge*12-Launch*6;
	}
	else if (P.Type==EKind::Whale)
	{
		const float Lift=bRest?1-P.Progress():Charge;
		Rig.Pose(TEXT("Lid"),FRotator(Lift*52+FMath::Max(0.f,Flop)*27+Launch*9,0,0));
		Rig.Pose(TEXT("FinL"),FRotator(0,Breath*16,Beat*11+Flop*(37-12*Side)));
		Rig.Pose(TEXT("FinR"),FRotator(0,-Breath*16,-Beat*11-Lag*(37+12*Side)));
		Base.Z+=4+Breath*4+Launch*5;
		Angle.Pitch+=Breath*2+Charge*8;
	}
	else if (P.Type==EKind::Crab)
	{
		const float Open=(bRest?41:6*Breath-18*Charge)+Flop*24;
		Rig.Pose(TEXT("ClawL"),FRotator(25*Charge+Spring*(32-13*Side),-Open,Flop*11));
		Rig.Pose(TEXT("ClawR"),FRotator(25*Charge+Spring*(32+13*Side),Open,-Lag*11));
		Angle.Pitch+=bRest?-7:0;
	}
	else if (P.Type==EKind::Skater)
	{
		const float Wind=ShiftMotion::KeyWind(P.Act,P.Progress());
		const float Drive=P.Act==EAct::Lunge?FMath::Sin(UE_PI*P.Progress()):0.f;
		Squash-=.11f*Charge+.05f*Drive;
		Angle.Pitch+=Charge*6.f-Drive*7.f;
		Rig.Pose(TEXT("Key"),FRotator(Flop*17.f,Wind+Lag*28.f,Side*Lag*18.f));
	}
	else if (P.Type==EKind::Fork)
	{
		// The gull shuffles on the ground. The wings open as a pair, then
		// snap back together on the actual two-shot release.
		const float Open=7.f+Breath*4.f+Charge*26.f-Launch*13.f;
		// Mirror the authored 10 degree splay back to parallel at rest,
		// then open to the actual six-degree pair at full warning.
		const float Converge=10.f-6.f*Charge;
		const float Bank=bRunning?P.Turn*4.f:0.f;
		Angle.Roll+=Bank;
		Angle.Pitch+=Charge*5.f+Launch*6.f;
		Rig.Pose(TEXT("WingL"),FRotator(7*Launch+Flop*17,Converge,Open*.45f+Flop*21),
			FVector(-9*Launch,-4*Charge,0));
		Rig.Pose(TEXT("WingR"),FRotator(7*Launch+Lag*17,-Converge,-Open*.45f-Lag*21),
			FVector(-9*Launch,4*Charge,0));
	}
	else if (P.Type==EKind::Ram)
	{
		// Reuse each real warning for the second charge. The horns dip,
		// the plates spread and the feet brace without yawing off the lane.
		const float Drive=P.Act==EAct::Lunge?1.f:Charge;
		const float Spread=6.f+Drive*18.f;
		Squash-=Drive*.10f;
		Angle.Pitch-=Drive*7.f;
		const FVector Retract(-10*Snap-5*Spring,0,0);
		Rig.Pose(TEXT("HornL"),FRotator(-16*Drive+Flop*22,-3*Drive,-Lag*9),Retract);
		Rig.Pose(TEXT("HornR"),FRotator(-16*Drive+Lag*22,3*Drive,Flop*9),Retract);
		for (bool bLeft:{true,false})
		{
			const float Sign=bLeft?-1.f:1.f;
			const float Pull=(Snap+.48f*Spring)*(1.f-.45f*Side*Sign);
			Rig.Pose(bLeft?TEXT("ArmL"):TEXT("ArmR"),FRotator(7*Drive+13*Spring,Sign*(Spread+8*Pull),Sign*Flop*8),
				FVector(-14*Pull,0,-8*Pull));
		}
	}
	else if (P.Type==EKind::Boss)
	{
		const auto Recoil=ShiftMotion::BossImpact(Rig.HitAge,Rig.HitForce,P.Act,Side);
		Recoil.TiltChest(Front,Side,Base,Angle);
		const bool bSecond=bRest && P.BossForm==EBossForm::Press && P.Shots%3==1;
		const bool bCast=P.Act==EAct::Cast;
		const float Sweep=P.IsLowSweep() && (bCast || bTell)?
			(P.SweepYaw(bCast?P.Progress():0.f)-P.Yaw)*(bCast?1.f:Charge):0.f;
		const float SpreadRing=bCast && P.IsShockRing()?1.f-FMath::SmoothStep(0.f,.38f,P.Progress()):0.f;
		const float ReturnFire=bSecond?ShiftMotion::Pulse(Released,.24f,.08f):0.f;
		const float CrossLift=bTell && P.BossForm==EBossForm::Overlord && P.IsDropAttack()?
			12.f*FMath::Sin(2.f*UE_PI*Charge):0.f;
		const float Tilt=6*Breath+Charge*31+Spring*24-Launch*8-ReturnFire*11;
		const float Reach=Charge*16+SpreadRing*27;
		Rig.Pose(TEXT("ArmL"),FRotator(Tilt+CrossLift,Sweep-Reach,-5*Breath-Flop*12-Recoil.Left*6),
			Recoil.Shoulder(true,Front)+FVector(0,0,Breath*12));
		Rig.Pose(TEXT("ArmR"),FRotator(Tilt-CrossLift,Sweep+Reach,5*Breath+Lag*12+Recoil.Right*6),
			Recoil.Shoulder(false,Front)-FVector(0,0,Breath*12));
		Rig.Pose(TEXT("ClawL"),FRotator(-Tilt*.74f,Reach,Beat*5));
		Rig.Pose(TEXT("ClawR"),FRotator(-Tilt*.74f,-Reach,Beat*5));
		const float Heading=ShiftMotion::CrownHeading(P,(Sim.BossFlags&2)!=0);
		Rig.Pose(TEXT("Crown"),FRotator(Flop*8,Heading,Side*Lag*9),FVector(0,0,Breath*3+Charge*21+Flop*51));
		EyeOffset.X=Charge*12-Rock*12;
		Rig.Pose(TEXT("Core"),FRotator::ZeroRotator,EyeOffset);
	}
	if (P.PushLeft>0)
	{
		const FVector Tilt=P.CoinPush*(Lean*.06f);
		Angle.Pitch-=FVector::DotProduct(P.Heading(),Tilt);
		Angle.Roll+=FVector::DotProduct(FVector::CrossProduct(FVector::UpVector,P.Heading()),Tilt);
	}
	Angle+=ShiftMotion::FollowThrough(P.Type,Spring,Front,Side,Lean);
	const FTransform BodyPose=ShiftMotion::ShellPose(P,Impact,Base,Angle,Squash,Arrival,EyeOffset);
	if (P.Type==EKind::Crab || P.Type==EKind::Skater)
	{
		// Compare two displayed poses so pivot correction cannot accumulate
		// extra wheel rotation when the shell tips and returns in place.
		if (Sim.State!=EState::Lobby && P.Act!=EAct::Arrive)
		{
			const double Travel=FVector::DotProduct(BodyPose.GetLocation()-Rig.Root->GetComponentLocation(),Forward);
			const double Radius=P.Type==EKind::Skater?18.:34.;
			if (P.FrozenLeft<=0.f) { Rig.WheelDegrees=float(FRotator::NormalizeAxis(Rig.WheelDegrees-FMath::RadiansToDegrees(Travel/Radius))); }
		}
		if (P.Type==EKind::Skater)
		{
			ShiftMotion::GroundPart(Rig,TEXT("WheelL"),P,BodyPose,Rig.WheelDegrees,0);
			ShiftMotion::GroundPart(Rig,TEXT("WheelR"),P,BodyPose,Rig.WheelDegrees,0);
		}
		else
		{
			Rig.Pose(TEXT("WheelL"),FRotator(Rig.WheelDegrees,0,0));
			Rig.Pose(TEXT("WheelR"),FRotator(Rig.WheelDegrees,0,0));
		}
	}
	else if (P.Type==EKind::Fork || P.Type==EKind::Ram)
	{
		const bool bGull=P.Type==EKind::Fork;
		const float Step=bRunning?FMath::Sin(P.Id+Time*(bGull?15.f:8.f))*(1.f-FMath::Clamp(Snap+Spring,0.f,1.f)):0.f;
		for (bool bLeft:{true,false})
		{
			const float Stride=bLeft?Step:-Step;
			const float Lift=FMath::Max(0.f,Stride);
			ShiftMotion::GroundPart(Rig,bLeft?TEXT("FootL"):TEXT("FootR"),P,BodyPose,bGull?0.f:Lift*9.f,Lift*(bGull?9.f:13.f),
				Stride*(bGull?5.f:15.f),bGull?P.Turn*Stride*4.f:0.f,bGull?-P.Turn*Lift*4.f:0.f);
		}
	}
	Rig.Root->SetWorldTransform(BodyPose);
	// The primary hit lights the silhouette before the limbs spring back.
	// Water ticks may use the small flash but never restart the pose.
	const float Contact=FMath::Clamp((.079f-Rig.HitAge)/.054f,0.f,1.f);
	const float Hit=Rig.ContactLight()*FMath::Max(FMath::Square(H)*.63f,FMath::Square(Contact)*FMath::Min(Rig.HitForce,1.24f));
	const float Tell=bTell?1+Beat:0.f;
	const auto Light=ShiftMotion::HitLight(P.Type,Hit,Tell,Rig.HitAge);
	if (Rig.Glow) { Rig.Glow->SetScalarParameterValue(TEXT("Flash"),Light.Trim); }
	if (Rig.ShellGlow)
	{
		Rig.ShellGlow->SetScalarParameterValue(TEXT("Flash"),Light.Shell);
	}
}

void FPixelRun::Present(float Dt)
{
	UpdateStageProps(Dt);
	PoseTool();
	if (Sim.State==EState::Lobby)
	{
		for (auto& P:Showcase)
		{
			P.Age+=Dt;
			P.Yaw=FMath::Fmod(P.Yaw+FMath::Sin(Life*.8f+P.Id)*Dt*4.f,360.f);
		}
	}
	const auto& Visible=Sim.State==EState::Lobby?Showcase:Sim.Mobs;
	for (auto It=Rigs.CreateIterator();It;++It)
	{
		if (!Visible.ContainsByPredicate([Id=It.Key()](const FParcel& P){return P.Id==Id;}))
		{
			It.Value().Reset();
			It.RemoveCurrent();
		}
	}
	for (const auto& P:Visible)
	{
		FShiftRig* Rig=Rigs.Find(P.Id);
		if (!Rig) { Rig=&Rigs.Add(P.Id,MakeRig(P.MeshName())); }
		PoseMob(*Rig,P);
		Rig->HitAge=FMath::Min(1.f,Rig->HitAge+Dt);
		const bool bShow=Sim.State==EState::Lobby || !Sim.BetweenHeroAndCamera(P);
		if (Rig->Root->IsVisible()!=bShow) { Rig->Root->SetVisibility(bShow,true); }
	}
	Use=0;
	UpdateCrew(Dt);
	RenderSignals();
	Trail(Dt);
	for (int32 I=Use;I<Buffer.Num();++I)
	{
		if (Buffer[I]->IsVisible()) { Buffer[I]->SetVisibility(false); }
	}
}

#if WITH_DEV_AUTOMATION_TESTS
namespace ShiftMotion
{
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftImpactMotion,"PixelShift.Automation.ImpactMotion",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FShiftImpactMotion::RunTest(const FString&)
	{
		const FTransform Palm(FRotator(-5,63,0),FVector(125,44,67),FVector(.82));
		for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			TestTrue(TEXT("Cast starts on the visible port"),CastPose(Palm,ToolId,0).Equals(Palm));
			const auto Fired=CastPose(Palm,ToolId,.031f);
			TestFalse(TEXT("Every cast has a distinct launch pose"),Fired.Equals(Palm));
			TestTrue(TEXT("Hand retains the grip"),FVector::Dist(Fired.GetLocation(),Palm.GetLocation())<1.2);
			TestTrue(TEXT("Cast recovers before next shot"),CastPose(Palm,ToolId,Tool(ToolId).Interval*.78f).Equals(Palm));
		}
		FShiftRig Rig;
		FFeedback Event{};
		Event.What=EPulse::Hit;
		Event.Device=ETool::Falcon;
		Event.Pos=FVector(80,0,40);
		Event.Amount=17;
		Rig.React(Event,FVector::ZeroVector);
		const float First=Rig.HitForce;
		TestTrue(TEXT("Direction follows the projectile in world space"),Rig.HitDirection.Equals(FVector::ForwardVector));
		Event.What=EPulse::Core;
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("A weak point is stronger"),Rig.HitForce>First);
		const auto Normal=[First](float Age)
		{
			return ImpactPose(Age,First,EKind::Runner,EAct::Chase,0.f);
		};
		const auto Strike=Normal(0),Tilt=Normal(.048f),Return=Normal(.120f),Rest=Normal(.20f);
		const auto Heavy=ImpactPose(.048f,Rig.HitForce,EKind::Runner,EAct::Chase,0.f);
		FParcel Runner;
		Runner.Action(EAct::Chase,1);
		const FVector Scale=ShellPose(Runner,Strike,Runner.Base(),FRotator(0,Runner.Yaw,0),1,1,FVector::ZeroVector).GetScale3D();
		TestTrue(TEXT("Normal contact compresses the visible width and height immediately"),
			Scale.Y<.90 && Scale.Z<.87 && Scale.X<1.);
		TestTrue(TEXT("Compression survives a 30 Hz frame before the hinge peaks"),
			Normal(1.f/60).Squeeze==Strike.Squeeze && Normal(1.f/30).Squeeze>Strike.Squeeze*.70f &&
			Tilt.Squeeze<Strike.Squeeze*.4f && Tilt.Rock>Strike.Rock*2.f);
		TestTrue(TEXT("Heavy tilt exceeds normal tilt and the tips follow the shell"),
			Heavy.Rock>Tilt.Rock*1.2f && Tilt.Flop>Tilt.Lag && Normal(.070f).Lag>Normal(.070f).Flop);
		TestTrue(TEXT("One counter-motion then complete rest"),
			Normal(.09f).Squeeze<0 && Return.Rock<0 && -Return.Rock<Tilt.Rock*.4f &&
			Rest.Squeeze==0 && Rest.Rock==0 && Rest.Flop==0 && Rest.Lag==0);
		for (const EKind Type:{EKind::Runner,EKind::Whale})
		{
			const auto Direct=HitLight(Type,First,0,0),Bright=HitLight(Type,1.24f,2,0);
			const auto Arm=HitLight(Type,0,2,0),Late=HitLight(Type,First,0,.05f);
			TestTrue(TEXT("The face stays dark even at peak contact during a warning"),
				Direct.Trim>Direct.Shell*6 && Bright.Shell<.0063f && Bright.Trim<.07f &&
				Bright.Trim>Direct.Trim && Arm.Trim>0 && Arm.Shell<Bright.Shell &&
				Late.Trim<Direct.Trim*.15f && Late.Shell<Direct.Shell*.15f);
			const auto LeanAt=[Type](float Age,float Force)
			{
				const auto P=ImpactPose(Age,Force,Type,EAct::Chase,0);
				return FollowThrough(Type,P.Spring,1,0,0);
			};
			const auto Peak=LeanAt(.048f,First);
			TestTrue(TEXT("Face compression leads a legible backswing without changing attack heading"),
				LeanAt(0,First).IsZero() && Peak.Pitch>5 && Peak.Roll>3 && Peak.Yaw==0 &&
				LeanAt(.048f,First*1.26f).Pitch>Peak.Pitch && LeanAt(.12f,First).Pitch<0 &&
				LeanAt(.20f,First).IsZero());
		}
		const auto Crown=HitLight(EKind::Boss,1,1,0);
		TestTrue(TEXT("The arm and crown retain their previous response"),
			FMath::IsNearlyEqual(Crown.Trim,.19f) && FMath::IsNearlyEqual(Crown.Shell,.077f) &&
			FollowThrough(EKind::Boss,1,1,0,0).IsZero());
		for (const EBossForm Form:{EBossForm::Sorter,EBossForm::Press,EBossForm::Overlord})
		{
			FParcel Machine;
			Machine.Type=EKind::Boss;
			Machine.BossForm=Form;
			TestTrue(TEXT("Every boss uses independent crown, arm and protected lens materials"),
				RigStyle(FName(Machine.MeshName()))==ERigStyle::Machine);
		}
		FParcel Beacon;
		Beacon.Type=EKind::Boss;
		Beacon.BossForm=EBossForm::Overlord;
		Beacon.Yaw=167.f;
		for (int32 Shot=0;Shot<8;++Shot)
		{
			Beacon.Shots=Shot;
			Beacon.Action(EAct::Tell,1);
			Beacon.Timer=.2f;
			const float Sign=Shot==0 || Shot==5?1.f:Shot==2?-1.f:0.f;
			const float Gap=Shot==3?45.f:Shot==7?-45.f:0.f;
			const float Heading=Sign*33.75f+Gap;
			TestTrue(TEXT("Beacon distinguishes ring gaps, omitted rays and drops"),
				CrownHeading(Beacon,false)==Heading && CrownHeading(Beacon,true)==Sign*27.f+Gap);
			if (Beacon.IsShockRing())
			{
				Beacon.Action(EAct::Cast,3.6f);
				TestEqual(TEXT("live gap remains aligned"),CrownHeading(Beacon,true),Gap);
			}
			++Beacon.Shots;
			Beacon.Action(EAct::Rest,.32f);
			TestTrue(TEXT("Beacon does not switch sides at release"),CrownHeading(Beacon,false)==Heading);
		}
		TestTrue(TEXT("Support and supply parts do not use enemy hit materials"),
			RigStyle(TEXT("Drone"))==ERigStyle::Plain && RigStyle(TEXT("Turret"))==ERigStyle::Plain &&
			RigStyle(TEXT("SupplyShield"))==ERigStyle::Plain && RigStyle(TEXT("SupplyHealth"))==ERigStyle::Plain &&
			RigStyle(TEXT("SupplyBlast"))==ERigStyle::Plain && RigStyle(TEXT("SupplyPulse"))==ERigStyle::Plain);
		TestTrue(TEXT("A skater winds and unwinds from the same squad phase"),
			KeyWind(EAct::Tell,0)==0 && KeyWind(EAct::Tell,.5f)==180.f &&
			KeyWind(EAct::Tell,1)==KeyWind(EAct::Lunge,0) && KeyWind(EAct::Lunge,1)==0);
		TestTrue(TEXT("The ram braces more heavily than a skater and keeps its charge line"),
			Give(EKind::Ram,EAct::Chase)<Give(EKind::Skater,EAct::Chase)*.5f &&
			Give(EKind::Ram,EAct::Lunge)==Give(EKind::Ram,EAct::Tell));
		for (int32 I=0;I<KindCount;++I)
		{
			const EKind Type=EKind(I);
			FParcel Target;
			Target.Type=Type;
			Target.Yaw=137.f;
			Target.Pos=FVector(85,-222,31);
			Target.Action(EAct::Chase,1);
			const auto& Shape=Kind(Type);
			if (Type!=EKind::Boss)
			{
				TestTrue(TEXT("Every mob separates its dark face from moving lights"),
					RigStyle(FName(Target.MeshName()))==ERigStyle::Parcel);
			}
			for (float Age:{0.f,.033f,.048f,.09f,.12f,.20f})
			{
				const auto Pose=ImpactPose(Age,1.28f*1.26f,Type,Target.Act,0.f);
				const FVector Offset=Type==EKind::Boss?FVector(-12*Pose.Rock,0,0):FVector::ZeroVector;
				FRotator Lean(9*Pose.Rock,Target.Yaw,9*Pose.Rock);
				Lean+=FollowThrough(Type,Pose.Spring,1,1,0);
				FVector Base=Target.Base();
				if (Type==EKind::Boss) { BossImpact(Age,1.28f*1.26f,Target.Act,1.f).TiltChest(1.f,1.f,Base,Lean); }
				const FTransform Body=ShellPose(Target,Pose,Base,Lean,1,1,Offset);
				TestTrue(TEXT("Even combined pitch and roll keep the visible lens inside the core"),
					FVector::Dist(Body.TransformPosition(Shape.Eye+Offset),Target.Core())<=Shape.Core*.321);
				if (Type==EKind::Skater || Type==EKind::Fork || Type==EKind::Ram)
				{
					const double Height=Type==EKind::Skater?18.:(Type==EKind::Fork?39.:42.);
					for (double Side:{-1.,1.})
					{
						const FVector Pivot(0,34*Side,Height);
						const FVector Ground=GroundPivot(Body,Pivot,Target.Base().Z,0);
						const double Floor=Body.TransformPosition(Ground).Z-Height*Body.GetScale3D().Z;
						TestTrue(TEXT("Ground contacts remain level after body compression"),
							FMath::Abs(Floor-Target.Base().Z)<.001);
					}
				}
			}
		}
		Rig.HitAge=.035f;
		Event.bSecondary=true;
		Rig.React(Event,FVector(80,40,0));
		TestTrue(TEXT("Same volley cannot erase primary contact"),Rig.HitAge==.035f && Rig.HitDirection.Equals(FVector::ForwardVector));
		Event.bSecondary=false;
		Event.Device=ETool::Tide;
		Event.What=EPulse::Hit;
		Event.bVortexTick=true;
		Rig.HitAge=.25f;
		Rig.React(Event,FVector::ZeroVector);
		TestEqual(TEXT("Sustained water does not replay the full motion"),Rig.HitAge,.25f);
		Event.bVortexTick=false;
		Event.What=EPulse::Burst;
		Event.PerkSource=EPerkSource::Trail;
		Rig.React(Event,FVector::ZeroVector);
		TestEqual(TEXT("A fire tick leaves a resting rig alone"),Rig.HitAge,.25f);
		Event.PerkSource=EPerkSource::None;
		Event.End=FVector(80,-15,40);
		Event.bArc=true;
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("Electricity travels from its previous recipient"),Rig.HitDirection.Equals(FVector::RightVector));
		Event.bArc=false;
		Event.bDeathBurst=true;
		Event.End=FVector(80,15,40);
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("Blast travels away from the defeated target"),Rig.HitDirection.Equals(-FVector::RightVector));
		Event.bDeathBurst=false;
		Event.PerkSource=EPerkSource::Orbit;
		Rig.HitAge=.25f;
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("Blade contact leaves the shell readable without losing force"),Rig.ContactLight()==.40f && Rig.HitForce==.68f);
		Event.What=EPulse::Hit;
		Event.PerkSource=EPerkSource::None;
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("A simultaneous projectile gets its full light"),Rig.ContactLight()==1.f);
		Event.PerkSource=EPerkSource::Orbit;
		Event.What=EPulse::Burst;
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("A following blade cannot dim that hit"),Rig.ContactLight()==1.f);
		FFeedback Plain{};
		Plain.Device=ETool::Falcon;
		Plain.What=EPulse::Hit;
		Plain.Pos=FVector(100,0,0);
		Plain.Amount=26;
		Rig.HitAge=.25f;
		Rig.React(Plain,FVector::ZeroVector);
		Rig.HitAge=.092f;
		Event.PerkSource=EPerkSource::None;
		Event.bDeathBurst=true;
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("A late blast cannot flatten the primary rebound"),
			Rig.HitAge==.092f && Rig.HitForce==First && Rig.HitDirection.Equals(FVector::ForwardVector));
		Rig.React(Plain,FVector::ZeroVector);
		TestEqual(TEXT("The next rapid direct hit can still start immediately"),Rig.HitAge,0.f);
		Rig.HitAge=.25f;
		Plain.bBounced=true;
		Plain.Device=ETool::Gemini;
		Plain.End=FVector(100,55,0);
		Rig.React(Plain,FVector::ZeroVector);
		TestTrue(TEXT("A bounce leans away from the first recipient"),Rig.HitDirection.Equals(-FVector::RightVector));
		TestTrue(TEXT("Boss resists displacement"),Give(EKind::Boss,EAct::Chase)<.25f);
		const auto BossFront=[](float Age) { return BossImpact(Age,1.28f,EAct::Chase,0.f); };
		const auto Contact=BossFront(0),Follow=BossFront(.067f),Settled=BossFront(.20f);
		const FVector Left=Contact.Shoulder(true,1.f),Right=Contact.Shoulder(false,1.f);
		TestTrue(TEXT("A central hit pulls both shoulders in and down on the contact frame"),
			Left.Y>18. && Left.Z<-12. && Left.X<-10. && Right.Equals(Left*FVector(1,-1,1)) &&
			Contact.Chest==0.f && BossFront(1.f/30).Left>.85f*Contact.Left);
		TestTrue(TEXT("Shoulders lead the chest and recover in the same order"),
			Follow.Left<Contact.Left*.25f && Follow.Chest>1.f && BossFront(.124f).Left<-.25f*Contact.Left &&
			BossFront(.146f).Chest<-.25f*Follow.Chest && Settled.Left==0 && Settled.Right==0 && Settled.Chest==0);
		const auto Warning=BossImpact(.067f,1.28f,EAct::Tell,0.f);
		TestTrue(TEXT("Heavy contacts are stronger while the warning keeps its aim"),
			Contact.Left>BossImpact(0,First,EAct::Chase,0.f).Left*1.4f &&
			Warning.Chest<.35f*Follow.Chest && BossImpact(0,1.28f,EAct::Tell,0.f).Left>.6f*Contact.Left);
		for (float Sign:{-1.f,1.f})
		{
			FShiftRig Machine;
			FFeedback Edge{};
			Edge.Source=EKind::Boss;
			Edge.Device=ETool::Gemini;
			Edge.What=EPulse::Hit;
			Edge.Amount=125;
			Edge.End=FVector(12,38,22);
			Edge.Pos=Edge.End+FVector(123,Sign*164,0);
			Machine.React(Edge,Edge.Pos+FVector(1000,0,0));
			const auto Graze=BossImpact(0,Machine.HitForce,EAct::Chase,float(Machine.HitDirection.Y));
			TestTrue(TEXT("A straight grazing shot folds the struck shoulder further than the far one"),
				Sign<0 ? Graze.Left>Graze.Right*1.6f : Graze.Right>Graze.Left*1.6f);
			const auto Limit=BossImpact(0,100.f,EAct::Chase,Sign);
			TestTrue(TEXT("Even the strongest side hit leaves the shoulder outside the eye plates"),
				FMath::Abs(Limit.Shoulder(Sign<0,1.f).Y)<32.);
		}
		TestTrue(TEXT("Warning and lunge retain their line"),
			Give(EKind::Crab,EAct::Lunge)==Give(EKind::Crab,EAct::Tell) &&
			Give(EKind::Crab,EAct::Lunge)<Give(EKind::Crab,EAct::Chase)*.4f);
		return true;
	}
}
#endif
