#include "ShiftRules.h"
#include "ShiftBalance.h"

namespace Shift
{
	float FParcel::ChargeRadius() const
	{
		switch (Type)
		{
			case EKind::Runner: return 127.f;
			case EKind::Crab: return 148.f;
			case EKind::Skater: return 93.f;
			case EKind::Ram: return 138.f;
			default: return 0.f;
		}
	}

	bool FParcel::IsDropAttack() const
	{
		if (Type!=EKind::Boss) { return Type==EKind::Whale; }
		// Insert the ring without consuming either of the two original cross rotations.
		return BossForm==EBossForm::Press?Shots%3==1:!IsShockRing() && PatternIndex()%2!=0;
	}

	EBossMove FParcel::BossMove() const
	{
		if (Type!=EKind::Boss) { return EBossMove::None; }
		if (IsLowSweep()) { return EBossMove::PressSweep; }
		if (IsShockRing()) { return EBossMove::OverlordRing; }
		if (BossForm==EBossForm::Sorter) { return IsDropAttack()?EBossMove::SorterRow:EBossMove::SorterFan; }
		if (BossForm==EBossForm::Press) { return IsDropAttack()?EBossMove::PressLine:EBossMove::PressFan; }
		return IsDropAttack()?EBossMove::OverlordCross:EBossMove::OverlordFan;
	}

	FVector FParcel::DropAxis() const
	{
		if (BossForm==EBossForm::Sorter) { return FVector::CrossProduct(FVector::UpVector,Heading()); }
		if (BossForm==EBossForm::Overlord && PatternIndex()%4==3) { return Heading().RotateAngleAxis(45.,FVector::UpVector); }
		return Heading();
	}

	TArray<FVector> FParcel::DropTargets() const
	{
		TArray<FVector> Points;
		if (!IsDropAttack()) { return Points; }
		const FVector Center(FMath::Clamp(Target.X,-1770.,1770.),FMath::Clamp(Target.Y,-1570.,1570.),4);
		Points.Add(Center);
		if (Type!=EKind::Boss) { return Points; }
		auto Pair=[&Points,Center](const FVector& Axis)
		{
			for (const double Side:{-1.,1.})
			{
				const FVector Point=Center+Axis*(Side*535.);
				// Omit out-of-arena circles rather than collapsing several onto an edge.
				if (FMath::Abs(Point.X)<=1770. && FMath::Abs(Point.Y)<=1570.) { Points.Add(Point); }
			}
		};
		const FVector Axis=DropAxis();
		Pair(Axis);
		if (BossForm==EBossForm::Overlord) { Pair(FVector::CrossProduct(FVector::UpVector,Axis)); }
		return Points;
	}

	float FSimulation::LowReach(const FParcel& P,float WorldYaw) const
	{
		return Runway(P.Origin+FVector(0,0,LowHeight),FRotator(0,WorldYaw,0).Vector(),
			P.IsLowSweep()?LowSweepRange:ShockRingRange,0.f);
	}

	void FSimulation::TickLowAttack(FParcel& P)
	{
		if (P.bHitPlayer || Input.Hero.Z-P.Origin.Z>=LowJumpZ) { return; }
		const FVector Offset=Input.Hero-P.Origin;
		const float Bearing=float(Offset.Rotation().Yaw);
		const double Radius=Offset.Size2D();
		const float Clear=LowReach(P,Bearing);
		if (Radius>Clear) { return; }
		FVector Axis;
		double Along;
		if (P.IsLowSweep())
		{
			const float Yaw=P.SweepYaw(P.Progress());
			Axis=FRotator(0,Yaw,0).Vector();
			Along=FMath::Clamp(FVector::DotProduct(Offset,Axis),0.,double(LowReach(P,Yaw)));
			if ((Offset-Axis*Along).SizeSquared2D()>FMath::Square(LowHalfWidth)) { return; }
		}
		else
		{
			const float Ring=P.RingRadius(P.Progress());
			if (Ring>Clear || FMath::Abs(Radius-Ring)>LowHalfWidth ||
				FMath::Abs(FMath::FindDeltaAngleDegrees(P.GapYaw(),Bearing))<=RingGapHalfAngle) { return; }
			Axis=FRotator(0,Bearing,0).Vector();
			Along=Ring;
		}
		P.bHitPlayer=true;
		Event(EPulse::BossContact,P.Origin+Axis*Along+FVector(0,0,LowHeight),0,P.Id,P.Type,Axis).BossMove=P.BossMove();
		Hurt(P.IsLowSweep()?Balance::LowSweepDamage:Balance::ShockRingDamage,P.Type,P.Origin,P.Id);
	}

	void FSimulation::BossAttack(FParcel& P)
	{
		if (P.IsLowSweep() || P.IsShockRing())
		{
			// The caster owns the entire effect, including its hit latch. Removing it
			// leaves no timer, delayed projectile or independent damage source behind.
			P.bHitPlayer=false;
			P.Action(EAct::Cast,P.IsLowSweep()?Balance::LowSweepDuration:ShockRingRange/ShockRingSpeed);
			++Stats.Attacks[int32(P.Type)];
			Event(EPulse::Dash,P.Origin,P.Span,P.Id,P.Type,P.Target).BossMove=P.BossMove();
			TickLowAttack(P);
			return;
		}
		if (P.IsDropAttack())
		{
			for (const FVector& Point:P.DropTargets()) { SpawnDrop(P,Point); }
			return;
		}
		for (const FBossRay& Ray:P.BossRays((BossFlags&2)!=0))
		{
			SpawnBolt(P,Ray.Yaw);
			if (Ray.bFollowup)
			{
				Flights.Last().Delay=PressFollowupDelay;
				Flights.Last().bFollowup=true;
			}
		}
		Event(EPulse::Bee,P.Core(),0,P.Id,P.Type).BossMove=P.BossMove();
	}

	// One pattern list for the warning spokes and the actual muzzle directions.
	FBossRays FParcel::BossRays(bool bRage) const
	{
		FBossRays Rays;
		if (Type!=EKind::Boss || IsDropAttack() || IsLowSweep() || IsShockRing()) { return Rays; }
		if (BossForm==EBossForm::Sorter)
		{
			const int32 Fan=bRage?3:2;
			for (int32 I=-Fan;I<=Fan;++I) { Rays.Add({10.5f*I}); }
		}
		else if (BossForm==EBossForm::Press)
		{
			// Two offset salvos leave a central seam, then a second volley down the seam.
			const float Offset=Shots%3==0?1.f:-1.f;
			for (int32 I=0;I<(bRage?4:3);++I)
			{
				Rays.Add({Offset*(9.f+I*9.f)});
				Rays.Add({-Offset*(9.f+I*9.f)});
			}
			for (const float Angle:{0.f,-13.5f,13.5f}) { Rays.Add({Angle,true}); }
		}
		else
		{
			// Alternate which side of the facing direction has a wide escape lane.
			const float Sign=PatternIndex()%4==0?1.f:-1.f;
			const int32 Count=bRage?20:16;
			for (int32 I=0;I<Count;++I)
			{
				if (I==1 || I==2) { continue; }
				Rays.Add({Sign*I*(360.f/Count)});
			}
		}
		return Rays;
	}

	FVector FParcel::BoltAxis(float YawOffset) const
	{
		return (Target-Core()).GetSafeNormal().RotateAngleAxis(YawOffset,FVector::UpVector);
	}

	float FSimulation::BoltReach(const FVector& From,const FVector& UnitAxis) const
	{
		const float Reach=Runway(From,UnitAxis,5.f*Balance::BossBoltSpeed,8.f);
		return UnitAxis.Z<-.0001?FMath::Min(Reach,float(-From.Z/UnitAxis.Z)):Reach;
	}

	void FSimulation::BossRayEnds(const FParcel& P,TArray<FVector>& Out) const
	{
		Out.Reset();
		if (!P.Alive() || P.Act!=EAct::Tell) { return; }
		const FVector From=P.Core();
		for (const FBossRay& Ray:P.BossRays((BossFlags&2)!=0))
		{
			const FVector Axis=P.BoltAxis(Ray.Yaw);
			Out.Add(From+Axis*BoltReach(From,Axis));
		}
	}

	void FSimulation::FormCharge(FParcel& Leader)
	{
		// Early stages alternate the group dash and the whale's ground denial.
		// A player should have a genuine exit after committing to a lateral dodge.
		if (Room<3 && (Mobs.ContainsByPredicate([](const FParcel& P)
			{ return P.Alive() && P.Act==EAct::Tell && P.Type==EKind::Whale; }) ||
			Flights.ContainsByPredicate([](const FFlight& F){ return F.Type==EShot::Drop && F.Life>0; })))
		{
			Leader.Ready=.14f;
			return;
		}
		const FVector Axis=(Input.Hero-Leader.Pos).GetSafeNormal2D();
		const FVector Side(-Axis.Y,Axis.X,0);
		const FVector Lead=(HeroVelocity*.27f).GetClampedToMaxSize2D(145.f);
		const float Tell=Balance::Windup[int32(EKind::Skater)];
		int32 Committed=0;
		for (FParcel& P:Mobs)
		{
			if (!P.Alive() || P.Type!=EKind::Skater || P.Squad!=Leader.Squad ||
				(P.Id!=Leader.Id && !Leader.Squad) || P.Ready>0 || P.PushLeft>0 || P.FrozenLeft>0 ||
				(P.Act!=EAct::Chase && !(P.Act==EAct::Arrive && P.Timer<=MaxStepSeconds)) ||
				FVector::DistSquared2D(P.Pos,Input.Hero)>1375.*1375. || !Visible(P.Center(),Input.Hero)) { continue; }
			const float Lane=P.Squad?float((P.Id%3)-1)*145.f:0.f;
			const FVector Aim=Input.Hero+Lead+Side*Lane;
			const FVector Forward=(Aim-P.Pos).GetSafeNormal2D();
			const float Length=float(FVector::Dist2D(P.Pos,Aim));
			const float Reach=Runway(P.Pos,Forward,FMath::Min(Length+225.f,1470.f),Kind(P.Type).Radius*.83f);
			if (Forward.IsNearlyZero() || Reach+68.f<Length) { continue; }
			P.Origin=P.Pos;
			P.Target=P.Pos+Forward*Reach;
			P.Yaw=float(Forward.Rotation().Yaw);
			P.NoProgress=0;
			P.Action(EAct::Tell,Tell);
			Event(EPulse::Telegraph,P.Center(),Tell,P.Id,P.Type,P.Target);
			++Committed;
		}
		if (Committed>=2)
		{
			++Stats.GroupCharges;
			if (Room<3) { NextWhaleAt=FMath::Max(NextWhaleAt,Age+Tell+.78f); }
		}
	}
}
