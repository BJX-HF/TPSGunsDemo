#include "ShiftRules.h"

namespace Shift
{
	// Each effect owns its own samples. In particular, an extra hit must never
	// change the weapon offered in another room, or advance the draft stream.
	static FRandomStream RewardStream(int32 Seed,uint32 Salt,int32 Ordinal)
	{
		return FRandomStream(int32(HashCombine(uint32(Seed)^Salt,uint32(Ordinal))));
	}

	void FSimulation::OnDamageDealt(FParcel& P,float Applied,bool bCanLeech,bool bCanFreeze)
	{
		if (Applied<=0.f) { return; }
		const int32 Leech=Rank(EPerk::Leech);
		if (bCanLeech && Leech && HP>0.f && HP<MaxHP)
		{
			// Start a one-second window on the first actual recovery. Ticks and
			// companions share the cap, and idle time cannot bank healing.
			const float Gain=FMath::Min3(MaxHP-HP,Applied*.005f*Leech,2.f*Leech-LeechUsed);
			if (Gain>0.f)
			{
				if (LeechTime<=0.f) { LeechTime=1.f; }
				LeechUsed+=Gain;
				HP+=Gain;
				// Coalesce simultaneous contacts from one shot or a support volley.
				FFeedback* Recovery=nullptr;
				for (int32 I=Events.Num()-1;I>=0 && Events[I].EffectTime==Age;--I)
				{
					if (Events[I].What==EPulse::Leech) { Recovery=&Events[I]; break; }
				}
				if (!Recovery) { Recovery=&Event(EPulse::Leech,Input.Hero); }
				Recovery->Amount+=Gain;
				Recovery->Heal+=Gain;
			}
		}
		const int32 Frost=Rank(EPerk::Frost);
		if (!bCanFreeze || !Frost || !P.Alive() || P.Type==EKind::Boss || P.Type==EKind::Ram ||
			P.FrozenLeft>0.f || P.FrostImmunity>0.f) { return; }
		if (RewardStream(Seed,0x46525354u,FrostRoll++).RandRange(1,100)<=1+2*Frost)
		{
			P.FrozenLeft=1.2f;
			Event(EPulse::Freeze,P.Center(),P.FrozenLeft,P.Id,P.Type);
		}
	}

	void FSimulation::ReflectDamage(int32 InstigatorId,float Applied)
	{
		const int32 Level=Rank(EPerk::Thorns);
		if (!Level || Applied<=0.f || InstigatorId<=0) { return; }
		FParcel* Source=Mobs.FindByPredicate([InstigatorId](const FParcel& P)
		{
			return P.Id==InstigatorId && P.Alive();
		});
		if (!Source) { return; }
		Impact(*Source,Applied*3.f*Level,EPulse::Burst,Source->Center(),Current,
			nullptr,&Input.Hero,false,EPerkSource::Thorns,++NextEffectId);
	}

	static bool ReachableDrop(const FSimulation& S,const FVector& Ground)
	{
		constexpr float Pad=43.f;
		if (!S.Passable(Ground,Pad,S.Boxes)) { return false; }
		FVector From(S.Input.Hero.X,S.Input.Hero.Y,50.);
		// Route may return a nearest reachable corner for a disconnected goal.
		// Verify the whole path rather than accepting that fallback as success.
		for (int32 I=0;I<=4*S.Boxes.Num();++I)
		{
			const FVector Next=S.Route(From,Ground,Pad);
			if (!S.Visible(From,Next)) { return false; }
			if (FVector::DistSquared2D(Next,Ground)<1.) { return true; }
			if (Next.Equals(From,1.)) { return false; }
			From=Next;
		}
		return false;
	}

	void FSimulation::PlaceRewards()
	{
		// Existing pickups yield to new cargo and supply landings. Neither the
		// arena layout nor future spawn rolls depend on which rewards were taken.
		const auto Place=[this](FVector& Pos,int32 Slot)
		{
			const bool bWeapon=Slot==INDEX_NONE;
			const auto Available=[&](const FVector& At)
			{
				if (!bWeapon && WeaponCard.IsSet() &&
					FVector::DistSquared2D(WeaponCard->Pos,At)<90.*90.) { return false; }
				for (int32 I=0;I<Slot;++I)
				{
					if (FVector::DistSquared2D(ShieldOrbs[I].Pos,At)<52.*52.) { return false; }
				}
				for (const FSupply& Drop:Supplies)
				{
					if (FVector::DistSquared2D(Drop.Landing,At)<140.*140.) { return false; }
				}
				for (const FTurret& T:Turrets)
				{
					if (FVector::DistSquared2D(T.Pos,At)<FMath::Square(bWeapon?90.:65.)) { return false; }
				}
				return ReachableDrop(*this,At);
			};
			if (Available(Pos)) { return; }
			const FVector Hero(Input.Hero.X,Input.Hero.Y,0);
			const double Toward=(Hero-Pos).Rotation().Yaw;
			for (const FVector& Center:{Pos,Hero})
			{
				for (int32 Ring=1;Ring<=4;++Ring) for (int32 I=0;I<12;++I)
				{
					const FVector Try=Center+FRotator(0,Toward+30.*I,0).Vector()*(96.*Ring);
					if (Available(Try)) { Pos=Try; return; }
				}
			}
			Pos=Hero;
		};
		if (WeaponCard.IsSet()) { Place(WeaponCard->Pos,INDEX_NONE); }
		for (int32 I=0;I<ShieldOrbs.Num();++I) { Place(ShieldOrbs[I].Pos,I); }
	}

	void FSimulation::OnDefeatEnemy(const FParcel& P)
	{
		if (bShowroom) { return; }
		const FVector Ground(P.Pos.X,P.Pos.Y,0);
		if (Room>=1 && Stats.Kills==RoomStartKills+1)
		{
			FRandomStream Weapon=RewardStream(Seed,0x5745504Eu,Room);
			if (Weapon.RandRange(1,100)<=20)
			{
				const ETool Other=ETool((int32(Current)+Weapon.RandRange(1,2))%3);
				WeaponCard=FWeaponCard{Other,Ground};
				PlaceRewards();
				Event(EPulse::WeaponDrop,WeaponCard->Pos,0,P.Id,P.Type).Device=Other;
			}
		}
		const int32 Level=Rank(EPerk::ShieldOrb);
		if (Level && RewardStream(Seed,0x4F524253u,OrbRoll++).RandRange(1,100)<=4+4*Level)
		{
			if (ShieldOrbs.Num()>=12) { ShieldOrbs.RemoveAt(0,1,EAllowShrinking::No); }
			FShieldOrb& Orb=ShieldOrbs.Add_GetRef({++NextEffectId,Ground,12.f});
			PlaceRewards();
			Event(EPulse::OrbDrop,Orb.Pos,Orb.Life,P.Id,P.Type).EffectId=Orb.Id;
		}
	}

	static bool InPickupRange(const FSimulation& S,const FVector& Pos,double Distance)
	{
		return FVector::DistSquared2D(S.Input.Hero,Pos)<=Distance*Distance &&
			S.Visible(S.Input.Hero,Pos+FVector(0,0,30));
	}

	void FSimulation::TickRewards(float Dt)
	{
		if (LeechTime>0.f)
		{
			LeechTime-=Dt;
			if (LeechTime<=.00001f) { LeechTime=LeechUsed=0.f; }
		}
		for (int32 I=ShieldOrbs.Num()-1;I>=0;--I)
		{
			FShieldOrb& Orb=ShieldOrbs[I];
			Orb.Life-=Dt;
			if (Orb.Life<=.0001f) { ShieldOrbs.RemoveAt(I); continue; }
			if (Shield>=60.f || !InPickupRange(*this,Orb.Pos,150.)) { continue; }
			const float Change=FMath::Min(5.f,60.f-Shield);
			Shield+=Change;
			FFeedback& Pickup=Event(EPulse::OrbPickup,Orb.Pos,Change,Orb.Id,EKind::Runner,Input.Hero);
			Pickup.ShieldGain=Change;
			Pickup.EffectId=Orb.Id;
			ShieldOrbs.RemoveAt(I);
		}
	}

	bool FSimulation::CanPickWeapon() const
	{
		return Playing() && !bShowroom && WeaponCard.IsSet() && WeaponCard->Tool!=Current &&
			InPickupRange(*this,WeaponCard->Pos,180.);
	}

	bool FSimulation::PickWeapon()
	{
		if (!CanPickWeapon()) { return false; }
		Current=WeaponCard->Tool;
		WeaponCard.Reset();
		Stats.Cancelled+=Refill>0.f;
		Refill=0.f;
		RefillSpan=1.f;
		LastFilled=100.f;
		Count()=Capacity();
		ResolvePort();
		Event(EPulse::Switch,Input.Origin,0,0);
		return true;
	}
}
