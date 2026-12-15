#include "ShiftRules.h"

namespace Shift
{
	void FSimulation::LaunchVortex(FFlight& F,const FPick& Hit)
	{
		F.Type=EShot::Wave;
		F.bStorm=Has(EPerk::TideStorm);
		const FParcel* Target=Mobs.IsValidIndex(Hit.Mob)?&Mobs[Hit.Mob]:nullptr;
		const FVector Goal=Target?Target->Center():Hit.Point;
		const FVector Direction=(Goal-F.Pos).GetSafeNormal();
		F.Velocity=(Direction.IsNearlyZero()?Input.Ray:Direction)*VortexSpeed;
		F.CoreTarget=Target && Hit.bCore?Target->Id:INDEX_NONE;
		F.TravelLeft=FMath::Min(SweepRange,float(FVector::Distance(F.Pos,Goal)));
		F.Life=F.Span=F.TravelLeft/VortexSpeed+VortexHold+(F.bStorm?VortexExtension:0.f);
	}

	void FSimulation::AdvanceVortex(FFlight& F,float Dt)
	{
		if (!F.bStationary)
		{
			const bool bBraking=F.BrakeLeft>0;
			if (F.bSeeking && !bBraking) { SteerFlight(F,Dt); }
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
			else if (F.bSeeking && F.SeekTarget!=INDEX_NONE)
			{
				const FParcel* Target=Mobs.FindByPredicate([&F](const FParcel& P){ return P.Id==F.SeekTarget && P.Alive(); });
				if (Target)
				{
					// Follow a retreating target only during flight. Turns also consume range.
					const FVector To=Target->Center()-F.Pos;
					F.TravelLeft=FMath::Min(float(To.Size()),FMath::Max(0.f,SweepRange-F.Travelled));
					const double Along=FVector::DotProduct(Dir,To);
					if (Along>=0. && Along<=StepLength && To.SizeSquared()<=FMath::Square(double(F.VortexRadius())))
					{
						F.TravelLeft=FMath::Min(F.TravelLeft,float(Along));
					}
					F.Span=(F.Travelled+F.TravelLeft)/VortexSpeed+VortexHold+(F.bStorm?VortexExtension:0.f);
					F.Life=F.Span-F.Travelled/VortexSpeed;
				}
			}
			float Travel=FMath::Min(F.TravelLeft,StepLength);
			const FVector Next=F.Pos+Dir*Travel;
			int32 Obstacle=INDEX_NONE;
			for (int32 I=0;I<Boxes.Num();++I)
			{
				float Distance=0;
				if (TraceBlock(F.Pos,Next,Boxes[I],0,Distance) && Distance<=Travel+.001f)
				{
					Travel=Distance;
					Obstacle=I;
				}
			}
			if (Obstacle!=INDEX_NONE || Next.Z<=0)
			{
				if (Obstacle!=INDEX_NONE && Boxes[Obstacle].Sealed())
				{
					Crack(Obstacle,F.Damage,F.Pos+Dir*Travel,ETool::Tide,&F);
				}
				else if (Next.Z<=0 && Dir.Z<0.) { Travel=FMath::Min(Travel,float(-F.Pos.Z/Dir.Z)); }
				// Keep the eye on the near side for visibility checks on subsequent ticks.
				Travel=F.TravelLeft=FMath::Max(0.f,Travel-1.f);
			}
			F.Pos+=Dir*Travel;
			F.Travelled+=Travel;
			F.TravelLeft-=Travel;
			F.Life-=Dt;
			if (F.TravelLeft<=.001f)
			{
				F.bStationary=true;
				F.BrakeLeft=0;
				F.Velocity=FVector::ZeroVector;
				F.Life=F.Span=VortexHold+(F.bStorm?VortexExtension:0.f);
				Stats.Storms+=F.bStorm;
			}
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
			if (bBossDown) { break; }
			const FVector Center=P.Center();
			// The range limits the eye's path, not the edge of the planted vortex.
			if (!P.Alive() || FVector::DistSquared(Center,F.Pos)>FMath::Square(P.VortexReach(F.VortexRadius())) ||
				!Visible(F.Pos,Center)) { continue; }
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
					F.BrakeLeft=VortexBrakeTime;
					F.TravelLeft=FMath::Min(F.TravelLeft,VortexBrakeDistance);
				}
				F.VortexContacts.Add({P.Id,Age+VortexPeriod});
			}
			const bool bGuided=!bTick && !F.bSecondary && F.bSeeking && P.Id==F.SeekTarget && F.StationaryTime==0.f &&
				FVector::DistSquared(F.Pos,P.Core())<=FMath::Square(double(F.VortexRadius())+Kind(P.Type).Core);
			const bool bCore=!bTick && !F.bSecondary && (P.Id==F.CoreTarget || bGuided) &&
				FVector::DotProduct(P.Heading(),-F.LaunchAxis)>.04 && Visible(F.Pos,P.Core());
			const float ImpactScale=bGuided && bCore?VortexSeekingCoreScale:1.f;
			const float Damage=F.Damage*(bTick?VortexTickScale:ImpactScale);
			const float Dealt=HitDirect(P,ETool::Tide,bCore?P.Core():Center,bCore,Damage,&F,bTick);
			++Stats.VortexHits;
			Stats.VortexDamage+=Dealt;
			Stats.GuidedCores+=bCore && P.Id!=F.CoreTarget;
			if (bTick) { ++Stats.VortexTicks; Stats.VortexTickDamage+=Dealt; }
			Stats.SeekingHits+=F.bTurned;
			if (F.bStorm && F.StationaryTime>VortexHold) { Stats.StormDamage+=Dealt; }
			if (P.Alive() && P.Type!=EKind::Boss)
			{
				P.SlowLeft=.34f;
				++Stats.SlowHits;
			}
		}
	}
}
