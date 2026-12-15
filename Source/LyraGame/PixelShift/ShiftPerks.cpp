#include "ShiftRules.h"

namespace Shift
{
	FVector FSimulation::OrbitPoint(int32 Blade) const
	{
		const float Angle=Age*300.f+180.f*Blade;
		return Input.Hero+FVector(0,0,-8)+FRotator(0,Angle,0).Vector()*OrbitRadius;
	}

	bool FSimulation::OrbitOpen(int32 Blade) const
	{
		if (Blade<0 || Blade>=2 || !Has(EPerk::Orbit)) { return false; }
		const FVector Point=OrbitPoint(Blade);
		return FMath::Abs(Point.X)<=1800. && FMath::Abs(Point.Y)<=1600. && Visible(Input.Hero,Point);
	}

	FVector FSimulation::DronePoint() const
	{
		const FVector Side=FVector::CrossProduct(FVector::UpVector,Input.Ray.GetSafeNormal2D());
		const FVector Above=Input.Hero+FVector(0,0,78.f+6.f*FMath::Sin(Age*4.f));
		const FVector Offset=Above-Side*76.;
		return FMath::Abs(Offset.X)<=1800. && FMath::Abs(Offset.Y)<=1600. && Visible(Input.Hero,Offset)?Offset:Above;
	}

	void FSimulation::PerkHit(FParcel& Target,float Amount,EPerkSource Source,const FVector& Origin,int32 EffectId)
	{
		if (bBossDown || !Target.Alive() || Amount<=0.f) { return; }
		const float Applied=FMath::Min(Target.HP,Amount);
		switch (Source)
		{
			case EPerkSource::Orbit: ++Stats.OrbitHits; Stats.OrbitDamage+=Applied; break;
			case EPerkSource::Trail: ++Stats.TrailHits; Stats.TrailDamage+=Applied; break;
			case EPerkSource::Thunder: ++Stats.ThunderHits; Stats.ThunderDamage+=Applied; break;
			case EPerkSource::Drone: ++Stats.DroneHits; Stats.DroneDamage+=Applied; break;
			default: return;
		}
		Impact(Target,Amount,EPulse::Burst,Target.Center(),Current,nullptr,&Origin,false,Source,EffectId);
	}

	void FSimulation::ThunderAt(const FParcel& Target,const FVector& At,const FFlight& Flight)
	{
		// A single bolt can still reach neighbours if the direct hit was lethal.
		const int32 Id=++NextEffectId;
		FFeedback& Bolt=Event(EPulse::Thunder,At,ThunderRadius,Target.Id,Target.Type,At+FVector(0,0,580));
		Bolt.PerkSource=EPerkSource::Thunder;
		Bolt.EffectId=Id;
		Bolt.FlightId=Flight.Id;
		for (FParcel& P:Mobs)
		{
			if (bBossDown) { break; }
			if (!P.Alive()) { continue; }
			const FVector Center=P.Center();
			if (P.Id!=Target.Id && FVector::DistSquared(At,Center)>FMath::Square(double(ThunderRadius))) { continue; }
			if (Visible(At,Center)) { PerkHit(P,Flight.Damage*.5f,EPerkSource::Thunder,At,Id); }
		}
	}

	void FSimulation::LayTrail()
	{
		constexpr float Spacing=85.f;
		constexpr int32 MaxPatches=18;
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
		const float Radius=86.f*(Has(EPerk::HeavyShot)?HeavyScale:1.f);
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
			const float Radius=OrbitBladeRadius*(Has(EPerk::HeavyShot)?HeavyScale:1.f);
			for (int32 Blade=0;Blade<2;++Blade)
			{
				if (!OrbitOpen(Blade)) { continue; }
				const FVector Point=OrbitPoint(Blade);
				for (FParcel& P:Mobs)
				{
					if (bBossDown) { return; }
					if (!P.Alive() || Age<P.NextOrbitHit) { continue; }
					const FVector Center=P.Center();
					if (FVector::DistSquared(Point,Center)>FMath::Square(double(Radius)+Kind(P.Type).Radius) ||
						!Visible(Point,Center) || !Visible(Input.Hero,Center)) { continue; }
					P.NextOrbitHit=Age+.45f;
					PerkHit(P,38.f,EPerkSource::Orbit,Point,++NextEffectId);
				}
			}
		}
		if (!FirePatches.IsEmpty())
		{
			FirePatches.RemoveAll([this](const FFirePatch& Patch){ return Age-Patch.Born>=TrailDuration; });
			for (FParcel& P:Mobs)
			{
				if (bBossDown) { return; }
				if (!P.Alive() || Age<P.NextTrailHit || P.Base().Z>55.) { continue; }
				const FVector Foot(P.Pos.X,P.Pos.Y,6.);
				for (const FFirePatch& Patch:FirePatches)
				{
					if (FVector::DistSquared2D(Patch.Pos,Foot)>FMath::Square(double(Patch.Radius)+Kind(P.Type).Radius*.5) ||
						!Visible(Patch.Pos,Foot)) { continue; }
					P.NextTrailHit=Age+.35f;
					PerkHit(P,22.f,EPerkSource::Trail,Patch.Pos,Patch.Id);
					break;
				}
			}
		}
		if (!bBossDown && Has(EPerk::Drone) && Age>=DroneReady)
		{
			const FVector Origin=DronePoint();
			if (!Visible(Input.Hero,Origin)) { return; }
			FParcel* Target=nullptr;
			double Closest=FMath::Square(double(DroneRange));
			for (FParcel& P:Mobs)
			{
				if (!P.Alive()) { continue; }
				const FVector Center=P.Center();
				const double D=FVector::DistSquared(Origin,Center);
				if (D>Closest || (D==Closest && Target && P.Id>Target->Id) ||
					!Visible(Input.Hero,Center) || !Visible(Origin,Center)) { continue; }
				Closest=D;
				Target=&P;
			}
			if (Target)
			{
				DroneReady=Age+.8f*(Has(EPerk::Fast)?.78f:1.f);
				PerkHit(*Target,24.f,EPerkSource::Drone,Origin,++NextEffectId);
			}
		}
	}
}
