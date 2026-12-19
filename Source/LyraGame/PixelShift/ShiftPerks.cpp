#include "ShiftRules.h"
#include "ShiftBalance.h"

namespace Shift
{
	FVector FSimulation::OrbitPoint(int32 Blade) const
	{
		const float Angle=Age*300.f+360.f*Blade/FMath::Max(1,OrbitCount());
		return Input.Hero+FVector(0,0,-8)+FRotator(0,Angle,0).Vector()*OrbitRadius;
	}

	bool FSimulation::OrbitOpen(int32 Blade) const
	{
		if (Blade<0 || Blade>=OrbitCount()) { return false; }
		const FVector Point=OrbitPoint(Blade);
		return FMath::Abs(Point.X)<=1800. && FMath::Abs(Point.Y)<=1600. && Visible(Input.Hero,Point);
	}

	FVector FSimulation::DronePoint(int32 Slot) const
	{
		// Pawn-local centimetres. Grow from the left shoulder outwards, then
		// fill the inner column above and below without moving earlier slots.
		static const FVector Offsets[]={
			{-24,-56,78}, {-18,-100,106}, {-18,-100,50}, {-24,-56,134}, {-24,-56,22}
		};
		static_assert(UE_ARRAY_COUNT(Offsets)==MaxDrones);
		return Input.Hero+FRotator(0,Input.HeroYaw,0).RotateVector(Offsets[FMath::Clamp(Slot,0,MaxDrones-1)]);
	}

	void FSimulation::PerkHit(FParcel& Target,float Amount,EPerkSource Source,const FVector& Origin,int32 EffectId,ELink Link)
	{
		if (!Target.Alive() || Amount<=0.f) { return; }
		const float Applied=AppliedDamage(Target,Amount);
		switch (Source)
		{
			case EPerkSource::Orbit: ++Stats.OrbitHits; Stats.OrbitDamage+=Applied; break;
			case EPerkSource::Trail: ++Stats.TrailHits; Stats.TrailDamage+=Applied; break;
			case EPerkSource::Thunder: ++Stats.ThunderHits; Stats.ThunderDamage+=Applied; break;
			case EPerkSource::Drone: ++Stats.DroneHits; Stats.DroneDamage+=Applied; break;
			case EPerkSource::Turret: ++Stats.TurretHits; Stats.TurretDamage+=Applied; break;
			default: return;
		}
		Impact(Target,Amount,EPulse::Burst,Target.Center(),Current,nullptr,&Origin,false,Source,EffectId,Link);
	}

	void FSimulation::ThunderAt(const FParcel& Target,const FVector& At,const FFlight& Flight)
	{
		// A single bolt can still reach neighbours if the direct hit was lethal.
		const int32 Id=++NextEffectId;
		const int32 Level=Rank(EPerk::Thunder);
		const float Reach=ThunderReach(Level);
		FFeedback& Bolt=Event(EPulse::Thunder,At,Reach,Target.Id,Target.Type,At+FVector(0,0,580));
		Bolt.PerkSource=EPerkSource::Thunder;
		Bolt.EffectId=Id;
		Bolt.FlightId=Flight.Id;
		for (FParcel& P:Mobs)
		{
			if (!P.Alive()) { continue; }
			const FVector Center=P.Center();
			if (P.Id!=Target.Id && FVector::DistSquared(At,Center)>FMath::Square(double(Reach))) { continue; }
			if (Visible(At,Center)) { PerkHit(P,Flight.Damage*ThunderScale(Level),EPerkSource::Thunder,At,Id); }
		}
	}

	void FSimulation::LayTrail()
	{
		constexpr float Spacing=85.f;
		// Enough to store the whole five-second route even at the high end of sprint speed.
		constexpr int32 MaxPatches=96;
		const FVector Foot(Input.Hero.X,Input.Hero.Y,6.);
		if (!bTrailStarted || Input.Hero.Z>125. || FVector::DistSquared2D(Foot,LastFoot)>180.*180. ||
			!Visible(LastFoot,Foot))
		{
			LastFoot=Foot;
			bTrailStarted=Input.Hero.Z<=125.;
			TrailTravel=0;
			return;
		}
		const FVector Offset=Foot-LastFoot;
		const float Distance=float(Offset.Size());
		if (Distance<=.001f) { return; }
		const FVector Direction=Offset/Distance;
		const float Radius=TrailRadius();
		// Sample distance, not frame count. Overlap between footprints cannot multiply damage.
		for (float D=Spacing-TrailTravel;D<=Distance;D+=Spacing)
		{
			if (FirePatches.Num()>=MaxPatches) { FirePatches.RemoveAt(0); }
			FirePatches.Add({++NextEffectId,LastFoot+Direction*D,Age,Radius});
		}
		TrailTravel=FMath::Fmod(TrailTravel+Distance,Spacing);
		LastFoot=Foot;
	}

	void FSimulation::TickPerks()
	{
		if (Owned.IsEmpty()) { return; }
		if (Has(EPerk::Orbit))
		{
			const float Radius=OrbitBladeRadius*AreaScale();
			const int32 Blades=OrbitCount();
			// A later blade can hit on its own pass, without damaging every frame during contact.
			const float Retouch=FMath::Min(.45f,1.08f/Blades);
			for (int32 Blade=0;Blade<Blades;++Blade)
			{
				if (!OrbitOpen(Blade)) { continue; }
				const FVector Point=OrbitPoint(Blade);
				for (FParcel& P:Mobs)
				{
					if (!P.Alive() || Age<P.NextOrbitHit) { continue; }
					const FVector Center=P.Center();
					if (FVector::DistSquared(Point,Center)>FMath::Square(double(Radius)+Kind(P.Type).Radius) ||
						!Visible(Point,Center) || !Visible(Input.Hero,Center)) { continue; }
					P.NextOrbitHit=Age+Retouch;
					PerkHit(P,38.f,EPerkSource::Orbit,Point,++NextEffectId);
				}
			}
		}
		if (!FirePatches.IsEmpty())
		{
			FirePatches.RemoveAll([this](const FFirePatch& Patch){ return Age-Patch.Born>=TrailLifetime(); });
			for (FParcel& P:Mobs)
			{
				if (!P.Alive() || Age<P.NextTrailHit || P.Base().Z>55.) { continue; }
				const FVector Foot(P.Pos.X,P.Pos.Y,6.);
				for (const FFirePatch& Patch:FirePatches)
				{
					if (FVector::DistSquared2D(Patch.Pos,Foot)>FMath::Square(double(Patch.Radius)+Kind(P.Type).Radius*.5) ||
						!Visible(Patch.Pos,Foot)) { continue; }
					P.NextTrailHit=Age+.35f;
					PerkHit(P,TrailHit(),EPerkSource::Trail,Patch.Pos,Patch.Id);
					break;
				}
			}
		}
		if (Has(EPerk::Drone) || Has(EPerk::Turret)) { TickSupport(); }
	}

	bool FSimulation::DeployTurret()
	{
		const int32 Capacity=TurretCount();
		if (!Playing() || bShowroom || Capacity<=0 || DeployWait()>0.f || Input.Hero.Z>128.) { return false; }
		const FVector Forward=Input.Ray.GetSafeNormal2D();
		if (Forward.IsNearlyZero()) { return false; }
		const FVector At=FVector(Input.Hero.X,Input.Hero.Y,0)+Forward*TurretForward;
		// One key press, one exact location. Reject an obstructed spot rather than
		// scattering a replacement elsewhere or consuming the oldest turret.
		if (!Passable(At,65.f,Boxes) || !Visible(Input.Hero,At+FVector(0,0,32)) ||
			Turrets.ContainsByPredicate([&At](const FTurret& T){ return FVector::DistSquared2D(At,T.Pos)<150.*150.; }) ||
			(WeaponCard.IsSet() && FVector::DistSquared2D(At,WeaponCard->Pos)<90.*90.) ||
			ShieldOrbs.ContainsByPredicate([&At](const FShieldOrb& O){ return FVector::DistSquared2D(At,O.Pos)<65.*65.; }) ||
			Supplies.ContainsByPredicate([&At](const FSupply& S){ return FVector::DistSquared2D(At,S.Landing)<150.*150.; }) ||
			Mobs.ContainsByPredicate([&At](const FParcel& P)
			{
				return P.Alive() && FVector::DistSquared2D(At,P.Pos)<FMath::Square(58.+Kind(P.Type).Radius);
			})) { return false; }
		if (Turrets.Num()>=Capacity) { Turrets.RemoveAt(0,1,EAllowShrinking::No); }
		Turrets.Add({++NextEffectId,At,float(Forward.Rotation().Yaw),Age,Age});
		++Stats.Deployments;
		TurretReady=Age+TurretCooldown;
		return true;
	}

	void FSimulation::TickSupport()
	{
		const float PeriodScale=(Has(EPerk::Fast)?.78f:1.f)/SummonSpeed();
		const float Power=SummonScale();
		const int32 Companions=DroneCount();
		TArray<int32,TInlineAllocator<MaxDrones>> Claimed;
		for (int32 Slot=0;Slot<Companions;++Slot)
		{
			if (Age<DroneReady[Slot]) { continue; }
			const FVector Origin=DronePoint(Slot);
			DroneReady[Slot]=Age+.05f;
			// Check the sightlines to each target, never the line back to the player.
			FParcel* Target=nullptr;
			double Best=DBL_MAX;
			for (FParcel& P:Mobs)
			{
				if (!P.Alive()) { continue; }
				const FVector Center=P.Center();
				const double Distance=FVector::DistSquared(Origin,Center);
				if (Distance>FMath::Square(double(DroneRange))) { continue; }
				// Split the volley across visible targets when possible. All companions
				// may fire at the same target if only one is exposed.
				const double Cost=Distance+(Claimed.Contains(P.Id)?FMath::Square(double(DroneRange)):0.);
				if (Cost>Best || (Cost==Best && Target && P.Id>Target->Id) ||
					!Visible(Input.Hero,Center) || !Visible(Origin,Center)) { continue; }
				Best=Cost;
				Target=&P;
			}
			if (Target)
			{
				Claimed.Add(Target->Id);
				DroneReady[Slot]=Age+Balance::DronePeriod*PeriodScale;
				SupportShot(*Target,EPerkSource::Drone,Origin,Slot,Balance::DroneDamage*Power);
			}
		}

		// Resolve the boss independently of the nearest-enemy search. A turret
		// earlier in the same volley may have killed it, so recheck before firing.
		if (Turrets.IsEmpty()) { return; }
		FParcel* Priority=Mobs.FindByPredicate([](const FParcel& P){ return P.Type==EKind::Boss && P.Alive(); });
		for (FTurret& T:Turrets)
		{
			if (Age<T.Ready) { continue; }
			T.Ready=Age+.075f;
			const FVector Eye=T.Pos+FVector(0,0,74);
			const auto AimPort=[this,&T,&Eye](const FVector& Center)
			{
				FTurret Pose=T;
				Pose.Yaw=float((Center-Eye).Rotation().Yaw);
				const FVector Port=Pose.Muzzle();
				if (!Visible(Eye,Port) || !Visible(Port,Center)) { return false; }
				T.Yaw=Pose.Yaw;
				return true;
			};
			FParcel* Target=nullptr;
			if (Priority && Priority->Alive() && AimPort(Priority->Center())) { Target=Priority; }
			else
			{
				double Closest=FMath::Square(double(TurretRange));
				for (FParcel& P:Mobs)
				{
					if (!P.Alive() || P.Type==EKind::Boss) { continue; }
					const FVector Center=P.Center();
					const double Distance=FVector::DistSquared(Eye,Center);
					if (Distance>Closest || (Distance==Closest && Target && P.Id>Target->Id) ||
						!Visible(Eye,Center) || !AimPort(Center)) { continue; }
					Closest=Distance;
					Target=&P;
				}
			}
			if (Target)
			{
				T.Ready=Age+Balance::TurretPeriod*PeriodScale;
				SupportShot(*Target,EPerkSource::Turret,T.Muzzle(),T.Id,Balance::TurretDamage*Power);
			}
		}
	}
}
