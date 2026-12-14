#include "PixelRun.h"
#include "ShiftCoin.h"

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
		const float Mass=Type==EKind::Boss?.22f:(Type==EKind::Crab?.48f:(Type==EKind::Whale?.62f:1.f));
		return Mass*((Act==EAct::Tell || Act==EAct::Lunge)?.32f:1.f);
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
	if (Event.bVortexTick || Event.Amount<=0.f) { return; }
	const bool bRelay=Event.bArc || Event.bDeathBurst || Event.bPierced;
	const FVector Direction=(Event.Pos-(bRelay?Event.End:Origin)).GetSafeNormal2D();
	float Strength=Event.Device==ETool::Falcon?.86f:(Event.Device==ETool::Gemini?1.28f:1.14f);
	if (Event.What==EPulse::Core) { Strength*=1.18f; }
	if (Event.What==EPulse::Link) { Strength=1.07f; }
	if (Event.What==EPulse::Burst) { Strength=Event.bDeathBurst?1.12f:(Event.bArc?.84f:.68f); }
	if (Event.bSecondary) { Strength*=.48f; }
	// A weaker side contact must not restart the larger impact. Equal hits
	// from the same simulation slice share the first direction.
	if (HitAge<.078f && HitForce>=Strength) { return; }
	HitForce=Strength;
	HitDirection=Direction;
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
	const bool bBoss=Model==TEXT("Boss");
	const bool bParcel=Model==TEXT("Runner") || Model==TEXT("Bee") || Model==TEXT("Rush")
		|| Model==TEXT("Whale") || Model==TEXT("Crab");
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
		Rig.Glow=Rig.Parts.FindChecked(TEXT("Crown")).Mesh->CreateDynamicMaterialInstance(0);
		Rig.ShellGlow=Rig.Parts.FindChecked(TEXT("ArmL")).Mesh->CreateDynamicMaterialInstance(0);
		Rig.Parts.FindChecked(TEXT("ArmR")).Mesh->SetMaterial(0,Rig.ShellGlow);
		for (bool bLeft:{true,false})
		{
			const auto& Arm=Rig.Parts.FindChecked(bLeft?TEXT("ArmL"):TEXT("ArmR"));
			auto& Claw=Rig.Parts.FindChecked(bLeft?TEXT("ClawL"):TEXT("ClawR"));
			Claw.Pivot-=Arm.Pivot;
			Claw.Mesh->AttachToComponent(Arm.Mesh,FAttachmentTransformRules::KeepRelativeTransform);
			Claw.Mesh->SetRelativeLocation(Claw.Pivot);
		}
	}
	return Rig;
}

void FPixelRun::ClearRoom()
{
	for (auto& Entry:Rigs) { Entry.Value.Reset(); }
	Rigs.Reset();
	Appliance.Reset();
	for (auto* C:Site) { C->DestroyComponent(); }
	Site.Reset(); Cargo.Reset(); Volumes.Reset(); Showcase.Reset();
	ClearFX();
}

void FPixelRun::BuildRoom(int Room,bool bDisplay)
{
	ClearRoom();
	const int32 Arena=Shift::ArenaIndex(Room);
	const int32 Act=Room<CampaignRooms ? Room/5 : ((Room-CampaignRooms)/4)%3;
	const FString Suffix=FString::FromInt(Arena+1);
	const FString ZoneMesh=Act==0 ? TEXT("Zone")+Suffix : FString::Printf(TEXT("Act%dZone%s"),Act+1,*Suffix);
	Site.Add(Part(FName(*ZoneMesh)));
	UE_LOG(LogTemp,Display,TEXT("PixelShift ARENA zone=%d mesh=%s display=%d"),Room+1,*ZoneMesh,bDisplay);
	const TArray<FBlock> Blocks=bDisplay?Shift::Layout(0):Sim.Boxes;
	for (const auto& B:Blocks)
	{
		const bool bTall=B.Half.Y>B.Half.X;
		const FVector Scale=bTall ? FVector(B.Half.Y/250.,B.Half.X/135.,1) : FVector(B.Half.X/250.,B.Half.Y/135.,1);
		auto* C=Part(B.Sealed()?FName(TEXT("SealCrate")):FName(*(TEXT("Cargo")+Suffix)));
		C->SetRelativeLocationAndRotation(FVector(B.Center.X,B.Center.Y,0),FRotator(0,bTall?90:0,0));
		if (!B.Sealed()) { C->SetRelativeScale3D(Scale); }
		if (bDisplay) { C->SetVisibility(false); }
		Cargo.Add(C);
		Site.Add(C);

		UBoxComponent* Collision=NewObject<UBoxComponent>(&Scene);
		Collision->SetMobility(EComponentMobility::Movable);
		Collision->SetupAttachment(Scene.GetRootComponent());
		Collision->SetBoxExtent(B.Half);
		Collision->SetRelativeLocation(B.Center);
		Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Collision->SetCanEverAffectNavigation(false);
		Collision->SetGenerateOverlapEvents(false);
		Collision->SetHiddenInGame(true);
		if (bDisplay) { Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		Collision->RegisterComponent();
		Volumes.Add(Collision);
		Site.Add(Collision);
	}
	if (const FParcel* Station=Sim.Boss(); Station && !bDisplay)
	{
		// The fixed kiosk has a floating skirt. Walking through the centre
		// lets an upward shoulder view sit directly underneath the mesh.
		// Keep the round footprint stable while the art turns and bobs.
		const float Radius=Kind(Station->Type).Radius+20.f;
		auto* Footprint=NewObject<UCapsuleComponent>(&Scene);
		Footprint->SetMobility(EComponentMobility::Movable);
		Footprint->SetupAttachment(Scene.GetRootComponent());
		// The vertical side, not the sloped end caps, spans the walk and jump.
		Footprint->InitCapsuleSize(Radius,Radius+260.f);
		Footprint->SetRelativeLocation(Station->Pos+FVector(0,0,240));
		Footprint->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Footprint->SetCollisionObjectType(ECC_WorldDynamic);
		Footprint->SetCollisionResponseToAllChannels(ECR_Ignore);
		Footprint->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
		Footprint->CanCharacterStepUpOn=ECB_No;
		Footprint->SetCanEverAffectNavigation(false);
		Footprint->SetGenerateOverlapEvents(false);
		Footprint->SetHiddenInGame(true);
		Footprint->RegisterComponent();
		// Keep Volumes aligned with the destructible cargo list. ClearRoom
		// independently owns the footprint and tears it down on every exit.
		Site.Add(Footprint);
	}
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
	for (int32 Index=0;Index<Sim.Boxes.Num() && Index<Cargo.Num();++Index)
	{
		const auto& B=Sim.Boxes[Index];
		if (!B.Active() && Cargo[Index]->IsVisible())
		{
			Cargo[Index]->SetVisibility(false);
			Volumes[Index]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Volumes[Index]->RecreatePhysicsState();
		}
	}
}

void FPixelRun::UpdateGear()
{
	// The retargeted body is a child actor and can arrive after the equipment.
	// Read the final pose without changing the cosmetic mesh, sockets or anim graph.
	if (!HandMesh.IsValid())
	{
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(Hero.Get(),true);
		for (USkeletalMeshComponent* Mesh:Meshes)
		{
			if (Mesh->GetBoneIndex(TEXT("手首_R"))!=INDEX_NONE && Mesh->GetBoneIndex(TEXT("手首_L"))!=INDEX_NONE)
			{
				HandMesh=Mesh;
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
}

void FPixelRun::PoseMob(FShiftRig& Rig,const FParcel& P)
{
	const bool bTell=P.Act==EAct::Tell;
	const bool bRunning=P.Act==EAct::Chase;
	const bool bRest=P.Act==EAct::Rest;
	const float Time=P.Age;
	const float Beat=FMath::Sin(P.Id+Time*14);
	const float Breath=FMath::Sin(P.Id+Time*3.4f);
	const float H=FMath::Clamp(P.Flash/.082f,0.f,1.f);
	// Store the impact vector in world space. Turning toward the player during
	// recovery must not drag an earlier side hit around with the face.
	const auto Pulse=[&Rig](float Delay,float Span)
	{
		return ShiftMotion::Pulse(Rig.HitAge,Delay,Span);
	};
	const FVector Forward=P.Heading();
	const FVector Direction=Rig.HitDirection.IsNearlyZero()?-Forward:Rig.HitDirection;
	const float Side=float(FVector::DotProduct(Direction,FVector::CrossProduct(FVector::UpVector,Forward)));
	const float Front=float(-FVector::DotProduct(Direction,Forward));
	const float Give=Rig.HitForce*ShiftMotion::Give(P.Type,P.Act);
	const float Snap=Give*FMath::Square(FMath::Max(0.f,1.f-Rig.HitAge/.072f));
	const float Spring=Give*(Pulse(0,.083f)-.33f*Pulse(.074f,.102f));
	const float Flop=Give*(Pulse(.014f,.097f)-.38f*Pulse(.095f,.115f));
	const float Lag=Give*(Pulse(.038f,.099f)-.32f*Pulse(.119f,.106f));
	// The physical slide is already in P.Base(). Limit the second, purely
	// visual tilt so the face stays on its target while the limbs follow through.
	const bool bFlying=P.Type==EKind::Bee || P.Type==EKind::Rush;
	const float Lean=P.PushLeft>0?FMath::Sin(UE_PI*P.PushLeft/CoinMotion::PushTime):0.f;
	const float Body=(1.f-.4f*Lean)*FMath::Min(1.f,(bFlying?.70f:.98f)/FMath::Max(.01f,Give));
	const float Rock=(Snap*.55f+Spring)*Body;
	const bool bRanged=P.Type!=EKind::Runner && P.Type!=EKind::Crab;
	const float Released=bRest && bRanged?FMath::Max(0.f,P.Span-P.Timer):1.f;
	const float Launch=ShiftMotion::Pulse(Released,0,.16f);
	const float Charge=bTell?P.Progress():FMath::Square(FMath::Max(0.f,1.f-Released/.096f));
	float Arrival=1;
	if (P.Act==EAct::Arrive) { Arrival=FMath::Clamp(P.Progress()*2.f,.03f,1.f); }
	FVector Base=P.Base()+Direction*((Snap*3.3f+Spring*4.6f)*Body);
	FRotator Angle(Front*Rock*4.7f,P.Yaw+Side*Rock*3.4f,Side*Rock*5.8f);
	float Squash=1-.105f*Snap+.046f*Spring;
	if (P.Type==EKind::Runner)
	{
		const float Brace=FMath::Clamp(.88f*Snap+Spring*.96f+(P.PushLeft>0?P.PushLeft/CoinMotion::PushTime:0.f),0.f,1.f);
		const float Stride=bRunning?Beat*(1-Brace):0;
		Squash-=Charge*.3f;
		Base.Z+=FMath::Abs(Stride)*8;
		Angle.Pitch-=Charge*9;
		Angle.Roll+=Stride*5+Spring*2*Body;
		Rig.Pose(TEXT("EarL"),FRotator(-10+Breath*5-26*Charge+Flop*34,0,Beat*5+Flop*(17-12*Side)));
		Rig.Pose(TEXT("EarR"),FRotator(-8+Breath*7-26*Charge+Lag*29,0,-Beat*5-Lag*(16+12*Side)));
		Rig.Pose(TEXT("FootL"),FRotator(Stride*13-Brace*10,0,0),FVector(Stride*17+Brace*8,-Brace*4,FMath::Max(0.f,Stride*10)));
		Rig.Pose(TEXT("FootR"),FRotator(-Stride*13-Brace*6,0,0),FVector(-Stride*17-Brace*6,Brace*4,FMath::Max(0.f,-Stride*10)));
	}
	else if (bFlying)
	{
		const float Wing=FMath::Sin(Time*27)*26*(1-Charge)+16*Charge+Launch*19;
		Rig.Pose(TEXT("WingL"),FRotator(0,Charge*29+Spring*21,Wing-37*Flop));
		Rig.Pose(TEXT("WingR"),FRotator(0,-Charge*29-Spring*21,-Wing+34*Lag));
		Angle.Roll+=Breath*5+Spring*Body*(P.Type==EKind::Bee?7:-6);
		Base.Z-=Spring*9*Body;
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
		// The Blender wheel radius is 34 cm. Integrate signed travel rather than
		// multiplying age by a state-dependent speed, which snaps at each transition.
		if (Sim.State!=EState::Lobby && P.Act!=EAct::Arrive)
		{
			const double Travel=FVector::DotProduct(Base-Rig.Root->GetComponentLocation(),P.Heading());
			Rig.WheelDegrees=float(FRotator::NormalizeAxis(Rig.WheelDegrees-FMath::RadiansToDegrees(Travel/34.)));
		}
		const float Open=(bRest?41:6*Breath-18*Charge)+Flop*24;
		Rig.Pose(TEXT("WheelL"),FRotator(Rig.WheelDegrees,0,0));
		Rig.Pose(TEXT("WheelR"),FRotator(Rig.WheelDegrees,0,0));
		Rig.Pose(TEXT("ClawL"),FRotator(25*Charge+Spring*(32-13*Side),-Open,Flop*11));
		Rig.Pose(TEXT("ClawR"),FRotator(25*Charge+Spring*(32+13*Side),Open,-Lag*11));
		Angle.Pitch+=bRest?-7:0;
	}
	else if (P.Type==EKind::Boss)
	{
		const float Tilt=6*Breath+Charge*31+Spring*24-Launch*8;
		const float Reach=Charge*16;
		Rig.Pose(TEXT("ArmL"),FRotator(Tilt,-Reach,-5*Breath-Flop*12),FVector(0,0,Breath*12));
		Rig.Pose(TEXT("ArmR"),FRotator(Tilt,Reach,5*Breath+Lag*12),FVector(0,0,-Breath*12));
		Rig.Pose(TEXT("ClawL"),FRotator(-Tilt*.74f,Reach,Beat*5));
		Rig.Pose(TEXT("ClawR"),FRotator(-Tilt*.74f,-Reach,Beat*5));
		Rig.Pose(TEXT("Crown"),FRotator(Flop*8,0,Side*Lag*9),FVector(0,0,Breath*3+Charge*21+Flop*51));
		Rig.Pose(TEXT("Core"),FRotator::ZeroRotator,FVector(Charge*12-Rock*12,0,0));
		Squash=1-.050f*Snap+.018f*Spring;
	}
	if (P.PushLeft>0)
	{
		const FVector Tilt=P.CoinPush*(Lean*.06f);
		Angle.Pitch-=FVector::DotProduct(P.Heading(),Tilt);
		Angle.Roll+=FVector::DotProduct(FVector::CrossProduct(FVector::UpVector,P.Heading()),Tilt);
	}
	const float Width=1+.37f*(1-Squash);
	Rig.Root->SetWorldTransform(FTransform(Angle,Base,FVector(Width,Width,Squash)*Arrival));
	const bool bMachine=P.Type==EKind::Boss;
	// The primary hit lights the silhouette before the limbs spring back.
	// Water ticks may use the small flash but never restart the pose.
	const float Contact=FMath::Clamp((.079f-Rig.HitAge)/.054f,0.f,1.f);
	const float Hit=FMath::Max(FMath::Square(H)*.63f,FMath::Square(Contact)*FMath::Min(Rig.HitForce,1.24f));
	const float Tell=bTell?1+Beat:0.f;
	Rig.Glow->SetScalarParameterValue(TEXT("Flash"),Hit*(bMachine?.16f:.21f)+Tell*(bMachine?.03f:.045f));
	if (Rig.ShellGlow)
	{
		Rig.ShellGlow->SetScalarParameterValue(TEXT("Flash"),Hit*(bMachine?.083f:.056f)+Tell*(bMachine?.016f:.009f));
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
		if (!Rig) { Rig=&Rigs.Add(P.Id,MakeRig(Kind(P.Type).Mesh)); }
		PoseMob(*Rig,P);
		Rig->HitAge=FMath::Min(1.f,Rig->HitAge+Dt);
		const bool bShow=Sim.State==EState::Lobby || !Sim.BetweenHeroAndCamera(P);
		if (Rig->Root->IsVisible()!=bShow) { Rig->Root->SetVisibility(bShow,true); }
	}
	Use=0;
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
		Event.End=FVector(80,-15,40);
		Event.bArc=true;
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("Electricity travels from its previous recipient"),Rig.HitDirection.Equals(FVector::RightVector));
		Event.bArc=false;
		Event.bDeathBurst=true;
		Event.End=FVector(80,15,40);
		Rig.React(Event,FVector::ZeroVector);
		TestTrue(TEXT("Blast travels away from the defeated target"),Rig.HitDirection.Equals(-FVector::RightVector));
		TestTrue(TEXT("Boss resists displacement"),Give(EKind::Boss,EAct::Chase)<.25f);
		TestTrue(TEXT("Warning and lunge retain their line"),
			Give(EKind::Crab,EAct::Lunge)==Give(EKind::Crab,EAct::Tell) &&
			Give(EKind::Crab,EAct::Lunge)<Give(EKind::Crab,EAct::Chase)*.4f);
		return true;
	}
}
#endif
