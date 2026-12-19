#include "ShiftRules.h"

namespace Shift
{
	void FSimulation::LaunchVortex(FFlight& F,const FPick& Hit)
	{
		F.Type=EShot::Wave;
		const FVector Direction=F.Pos.Equals(Input.Origin)?SweepAxis(Hit):(Hit.Point-F.Pos).GetSafeNormal();
		F.Velocity=(Direction.IsNearlyZero()?Input.Ray:Direction)*VortexSpeed;
		F.TravelLeft=SweepReach(Hit,F.Pos);
		F.Life=F.Span=F.TravelLeft/VortexSpeed+VortexHold;
	}

	// Advance a single eye without changing the arena. Aim prediction uses the
	// same steering, distance budget, braking and obstacle contacts as live shots.
	FPick FSimulation::MoveVortex(FFlight& F,float Dt,int32* Turns) const
	{
		const bool bBraking=F.BrakeLeft>0;
		TOptional<FVector> SeekPoint;
		if (F.bSeeking && !bBraking) { SeekPoint=SteerFlight(F,Dt,Turns); }
		const FVector Dir=F.Velocity.GetSafeNormal();
		float StepLength=VortexSpeed*Dt;
		if (bBraking)
		{
			const float Time=FMath::Min(Dt,F.BrakeLeft);
			const float StartSpeed=VortexSpeed*F.BrakeLeft/VortexBrakeTime;
			F.BrakeLeft=FMath::Max(0.f,F.BrakeLeft-Time);
			const float EndSpeed=VortexSpeed*F.BrakeLeft/VortexBrakeTime;
			StepLength=(StartSpeed+EndSpeed)*.5f*Time;
			F.Velocity=Dir*EndSpeed;
			if (F.BrakeLeft<=.00001f) { F.TravelLeft=FMath::Min(F.TravelLeft,StepLength); }
		}
		else if (SeekPoint.IsSet())
		{
			// Use the same point for steering and arrival. Turns consume range.
			const FVector To=SeekPoint.GetValue()-F.Pos;
			F.TravelLeft=FMath::Min(float(To.Size()),FMath::Max(0.f,SweepRange-F.Travelled));
			const double Along=FVector::DotProduct(Dir,To);
			if (Along>=0. && Along<=StepLength && To.SizeSquared()<=FMath::Square(double(F.VortexRadius())))
			{
				F.TravelLeft=FMath::Min(F.TravelLeft,float(Along));
			}
			F.Span=(F.Travelled+F.TravelLeft)/VortexSpeed+VortexHold;
			F.Life=F.Span-F.Travelled/VortexSpeed;
		}
		float Travel=FMath::Min(F.TravelLeft,StepLength);
		FSplitPath& Path=F.SplitPath;
		const bool bCurve=Path.Active() && !bBraking;
		const FVector Next=bCurve?Path.Point(Path.Length+Travel):F.Pos+Dir*Travel;
		const FVector Chord=Next-F.Pos;
		FPick Hit;
		Hit.Distance=Chord.Size();
		if (Next.Z<=0. && Chord.Z<0.) { Hit.Distance*=FMath::Clamp(-F.Pos.Z/Chord.Z,0.,1.); }
		for (int32 I=0;I<Boxes.Num();++I)
		{
			float Distance=0;
			if (TraceBlock(F.Pos,Next,Boxes[I],0,Distance) && Distance<=Hit.Distance+.001f)
			{
				Hit.Distance=Distance;
				Hit.Box=I;
			}
		}
		if (Hit.Box!=INDEX_NONE || Next.Z<=0)
		{
			Hit.Point=F.Pos+Chord.GetSafeNormal()*Hit.Distance;
			// Keep the eye on the near side for subsequent visibility checks.
			Travel=F.TravelLeft=FMath::Max(0.f,Hit.Distance-1.f);
		}
		if (bCurve)
		{
			F.Pos=Path.Point(Path.Length+Travel);
			Path.Length=FMath::Min(SplitLength,Path.Length+Travel);
			F.Velocity=Path.Direction(Path.Length)*VortexSpeed;
		}
		else { F.Pos+=Dir*Travel; }
		F.Travelled+=Travel;
		F.TravelLeft-=Travel;
		F.Life-=Dt;
		if (F.TravelLeft<=.001f)
		{
			F.bStationary=true;
			F.BrakeLeft=0;
			F.Velocity=FVector::ZeroVector;
			F.Life=F.Span=VortexHold;
		}
		return Hit;
	}

	static bool TouchesEye(const FSimulation& Sim,const FFlight& F,const FParcel& P)
	{
		const FVector Center=P.Center();
		return P.Alive() && FVector::DistSquared(Center,F.Pos)<=FMath::Square(P.VortexReach(F.VortexRadius())) &&
			Sim.Visible(F.Pos,Center);
	}

	static void BrakeEye(FFlight& F)
	{
		F.BrakeLeft=VortexBrakeTime;
		F.TravelLeft=FMath::Min(F.TravelLeft,VortexBrakeDistance);
	}

	bool FSimulation::PredictVortex(const FParcel* Victim,int32 Box,const FVector& From,const FVector& Axis,
		float Reach,const FPick* Pick) const
	{
		const int32 SideCount=SplitCount();
		const bool bSeek=Victim && Has(EPerk::SeekingShot) && !(Pick && CanReachBox(*Pick));
		for (int32 Slot=INDEX_NONE;Slot<SideCount;++Slot)
		{
			FFlight F;
			F.Type=EShot::Wave;
			F.Pos=F.Landing=From;
			F.SplitPath={From,Axis,SplitYaw(Slot,SideCount)};
			F.LaunchAxis=F.SplitPath.Direction(0.);
			F.Velocity=F.LaunchAxis*VortexSpeed;
			F.TravelLeft=FMath::Min(Reach,SweepRange);
			F.SizeScale=ProjectileScale();
			F.bSecondary=Slot!=INDEX_NONE;
			F.bSeeking=bSeek;
			if (Pick && Mobs.IsValidIndex(Pick->Mob))
			{
				if (bSeek && !F.bSecondary) { F.SeekTarget=Mobs[Pick->Mob].Id; }
				if (Pick->bAimedCore) { F.CoreTarget=Mobs[Pick->Mob].Id; }
			}
			if (Victim && FVector::Distance(Victim->Center(),From)>SweepRange+Victim->VortexReach(F.VortexRadius())) { continue; }
			while (!F.bStationary)
			{
				const FPick Hit=MoveVortex(F,MaxStepSeconds,nullptr);
				if (Box!=INDEX_NONE && Hit.Box==Box) { return true; }
				if (Victim && TouchesEye(*this,F,*Victim)) { return true; }
				if (F.bStationary || F.BrakeLeft>0.f) { continue; }
				for (const FParcel& P:Mobs)
				{
					if (TouchesEye(*this,F,P)) { BrakeEye(F); break; }
				}
			}
		}
		return false;
	}

	void FSimulation::AdvanceVortex(FFlight& F,float Dt)
	{
		if (!F.bStationary)
		{
			const FPick Hit=MoveVortex(F,Dt,&Stats.SeekingTurns);
			if (Hit.Box!=INDEX_NONE && Boxes[Hit.Box].Sealed())
			{
				Crack(Hit.Box,F.Damage,Hit.Point,ETool::Tide,&F);
			}
			if (F.bStationary) { FinishSplit(F,F.Pos); }
		}
		else
		{
			F.StationaryTime+=Dt;
			F.Life=F.Span-F.StationaryTime;
		}
		if (F.Life>0) { ApplyVortex(F); }
	}

	void FSimulation::ApplyVortex(FFlight& F)
	{
		for (FParcel& P:Mobs)
		{
			// The range limits the eye's path, not the edge of the planted vortex.
			if (!TouchesEye(*this,F,P)) { continue; }
			const FVector Center=P.Center();
			FVortexContact* Contact=F.VortexContacts.FindByPredicate([&P](const FVortexContact& C){return C.Id==P.Id;});
			const bool bTick=Contact!=nullptr;
			if (Contact)
			{
				if (Age+.0001f<Contact->NextHit) { continue; }
				Contact->NextHit=Age+VortexPeriod;
			}
			else
			{
				// A real first contact cuts the flight short, including a grazing hit.
				if (!F.bStationary && F.VortexContacts.IsEmpty())
				{
					BrakeEye(F);
				}
				F.VortexContacts.Add({P.Id,Age+VortexPeriod});
			}
			const bool bCore=!bTick && !F.bSecondary && P.Id==F.CoreTarget &&
				FVector::DotProduct(P.Heading(),-F.LaunchAxis)>.04 && Visible(F.Pos,P.Core());
			const float Damage=F.Damage*(bTick?VortexTickScale:1.f);
			const float Dealt=HitDirect(P,ETool::Tide,bCore?P.Core():Center,bCore,Damage,&F,bTick);
			if (!bTick && !F.bSecondary && F.VortexContacts.Num()==1 && (F.bPiercing || F.bBounce))
			{
				VortexLinks(F,P);
			}
			++Stats.VortexHits;
			Stats.VortexDamage+=Dealt;
			if (bTick) { ++Stats.VortexTicks; Stats.VortexTickDamage+=Dealt; }
			Stats.SeekingHits+=F.bTurned;
			if (P.Alive() && P.Type!=EKind::Boss)
			{
				P.SlowLeft=.34f;
				++Stats.SlowHits;
			}
		}
	}
}
