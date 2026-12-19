#include "PixelRun.h"

#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace Shift;

namespace ShiftCrew
{
	// Real rays cross in a swarm. The source id, rather than proximity to an
	// endpoint, determines which actor turns and flashes on that frame.
	static const FShiftBurst* LastShot(const TArray<FShiftBurst>& Bursts,EPerkSource Kind,int32 Id)
	{
		const FShiftBurst* Newest=nullptr;
		for (const auto& B:Bursts)
		{
			if (B.Form==FShiftBurst::EForm::PerkHit && !B.bSecondary && B.PerkSource==Kind && B.Emitter==Id &&
				(!Newest || Newest->T>B.T)) { Newest=&B; }
		}
		return Newest;
	}

	static void Expose(FShiftRig& Rig,bool Visible,const FShiftBurst* Shot)
	{
		if (Rig.Root->IsVisible()!=Visible) { Rig.Root->SetVisibility(Visible,true); }
		const float Hit=Shot?1.f-FMath::SmoothStep(.012f,.075f,Shot->T):0.f;
		if (Rig.Glow) { Rig.Glow->SetScalarParameterValue(TEXT("Flash"),.009f*Hit); }
	}

	static double Pulse(float Age,int32 Index)
	{
		return FMath::Sin(Age*12.+Index*2.291);
	}
}

void FPixelRun::UpdateCrew(float Dt)
{
	using namespace ShiftCrew;
	const bool bInArena=Sim.State!=EState::Lobby && !bInspecting;
	const int32 Count=bInArena?Sim.DroneCount():0;
	const FInput& Camera=Sim.Input;
	while (Companions.Num()>Count)
	{
		Companions.Last().Reset();
		Companions.Pop(EAllowShrinking::No);
	}
	while (Companions.Num()<Count)
	{
		FShiftRig& Newcomer=Companions.Add_GetRef(MakeRig(TEXT("Drone")));
		Newcomer.Root->SetRelativeRotation(Camera.Ray.Rotation());
	}
	for (int32 Slot=0;Slot<Count;++Slot)
	{
		auto& Rig=Companions[Slot];
		const FVector At=Sim.DronePoint(Slot);
		const FVector Offset=At-Camera.View;
		const double Depth=FVector::DotProduct(Offset,Camera.Ray);
		const double Side=FVector::CrossProduct(Offset,Camera.Ray).Size();
		const bool bShow=Depth>72. && Side>24.;
		const FShiftBurst* Shot=LastShot(Particles,EPerkSource::Drone,Slot);
		Expose(Rig,bShow,Shot);
		if (!bShow) { continue; }
		const double Wing=Pulse(Sim.Age,Slot);
		FRotator Aim=Shot ? Shot->Velocity.Rotation() :
			FMath::RInterpTo(Rig.Root->GetRelativeRotation(),Camera.Ray.Rotation(),Dt,4.5f);
		Aim.Roll=Wing*3.;
		const double Size=FMath::Clamp(Depth/405.,.29,.94)*FMath::SmoothStep(12.,51.,Side);
		// +X faces the target. The lens is the local origin even when a near
		// camera forces a smaller silhouette to keep the reticle clear.
		Rig.Root->SetRelativeTransform(FTransform(Aim,At,FVector(Size)));
		const double Pull=Shot?1.-FMath::SmoothStep(.01,.11,double(Shot->T)):0.;
		for (int Sign:{-1,1})
		{
			Rig.Pose(Sign<0?TEXT("WingL"):TEXT("WingR"),FRotator(0,Sign*Pull*21.,Sign*(Wing*8.+Pull*13.)));
		}
	}
	for (auto It=Sentries.CreateIterator();It;++It)
	{
		if (!bInArena || !Sim.Turrets.ContainsByPredicate([Id=It.Key()](const FTurret& T){return T.Id==Id;}))
		{
			It.Value().Reset();
			It.RemoveCurrent();
		}
	}
	if (!bInArena) { return; }
	for (const FTurret& T:Sim.Turrets)
	{
		auto* Rig=Sentries.Find(T.Id);
		if (!Rig) { Rig=&Sentries.Add(T.Id,MakeRig(TEXT("Turret"))); }
		const auto* Shot=LastShot(Particles,EPerkSource::Turret,T.Id);
		const double Depth=FVector::DotProduct(T.Pos-Camera.View,Camera.Ray);
		Expose(*Rig,Depth>70.,Shot);
		if (Depth<=70.) { continue; }
		const float Age=FMath::Max(0.f,Sim.Age-T.Born);
		const double Settle=Shot?1.:FMath::SmoothStep(0.,.17,double(Age));
		// Base stays planted. When active the lens remains exactly 38 cm in
		// front of the head pivot and 74 cm above the ground.
		Rig->Root->SetRelativeLocation(T.Pos);
		Rig->Pose(TEXT("Head"),FRotator(0,T.Yaw,0),FVector(0,0,-10.*(1.-Settle)));
	}
}
