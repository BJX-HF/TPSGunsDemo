#include "ShiftRules.h"

#if !UE_BUILD_SHIPPING
#include "ShiftBalance.h"

namespace Shift
{
	void FSimulation::StartGM(int32 InSeed,ETool Initial)
	{
		*this=FSimulation();
		GM.bActive=true;
		Seed=InSeed;
		StartingTool=Current=Initial;
		PrepareArena();
		State=EState::Fight;
		Event(EPulse::Start);
	}

	bool FSimulation::GMRank(int32 Id,int32 Delta)
	{
		if (!GM.bActive || State!=EState::Fight || !Delta || Id<0 || Id>=CardCount) { return false; }
		const EPerk Perk=EPerk(Id);
		const int32 Old=Rank(Perk);
		const int32 Change=FMath::Clamp(Delta,-Old,RankLimit(Id)-Old);
		if (!Change) { return false; }
		if (Change>0)
		{
			const float Previous=Shield;
			GrantRanks(Id,Change);
			if (Perk==EPerk::Foam) { GM.GrantedShield=Shield-Previous; }
			return true;
		}

		const int32 Next=Old+Change;
		const int32 Spent=Capacity()-Count();
		if (!Next) { Owned.RemoveSingle(Id); }
		ExtraRanks[Id]=FMath::Max(Next-1,0);
		switch (Perk)
		{
		case EPerk::Magazine:
			Count()=FMath::Clamp(Capacity()-Spent,0,Capacity());
			break;
		case EPerk::Night:
			MaxHP=120.f+35.f*Next;
			HP=FMath::Min(HP,MaxHP);
			break;
		case EPerk::Barrier: bBarrierReady=false; break;
		case EPerk::Foam:
			Shield=FMath::Max(0.f,Shield-GM.GrantedShield);
			GM.GrantedShield=0;
			break;
		case EPerk::Drone:
			for (int32 Slot=Next;Slot<MaxDrones;++Slot) { DroneReady[Slot]=0; }
			break;
		case EPerk::Turret:
			if (Turrets.Num()>Next) { Turrets.RemoveAt(0,Turrets.Num()-Next); }
			if (!Next) { TurretReady=0; }
			break;
		case EPerk::Trail:
			if (!Next) { FirePatches.Reset(); bTrailStarted=false; TrailTravel=0; }
			break;
		case EPerk::Leech:
			if (!Next) { LeechUsed=LeechTime=0; }
			break;
		case EPerk::Frenzy:
			if (!Next) { FrenzyShots=0; }
			break;
		default: break;
		}
		Stats.DroneCount=DroneCount();
		Stats.TurretCount=TurretCount();
		Stats.ArcCount=ArcCount();
		return true;
	}

	bool FSimulation::GMEquip(ETool Device)
	{
		if (!GM.bActive || State!=EState::Fight || Device==Current || int32(Device)>=int32(UE_ARRAY_COUNT(Ammo))) { return false; }
		Current=Device;
		Count()=Capacity();
		Refill=SwitchDelay=0;
		RefillSpan=1;
		LastFilled=100;
		ResolvePort();
		Event(EPulse::Switch,Input.Origin);
		return true;
	}

	bool FSimulation::GMSpawn(EKind Type,EBossForm Form)
	{
		if (!GM.bActive || State!=EState::Fight || int32(Type)>=KindCount || Form>EBossForm::Overlord) { return false; }

		// Use the crosshair's ground intersection, or its line at eight metres
		// from the player for a level/upward look. Never scatter behind a wall.
		const FVector Forward=Input.Ray.GetSafeNormal2D();
		if (Forward.IsNearlyZero()) { return false; }
		const FVector Eye(Input.View.X,Input.View.Y,0);
		const FVector Hero(Input.Hero.X,Input.Hero.Y,0);
		const double Shoulder=FVector::DotProduct(Hero-Eye,Forward);
		const double Ground=Input.Ray.Z<-.001 ? -Input.View.Z*Input.Ray.Size2D()/Input.Ray.Z-Shoulder : 800.;
		const double Near=Kind(Type).Radius+100.;
		const double Distance=FMath::Clamp(Ground,Near,4600.);
		const FVector Side(-Forward.Y,Forward.X,0);
		const FVector Center=Eye+Forward*Shoulder;
		const auto Free=[&](const FVector& At)
		{
			const FVector Target=At+FVector(0,0,50);
			return EntryClear(Type,At,float(Near)) && Visible(Input.Hero,Target) && ViewVisible(Input.View,Target);
		};
		// Prefer the aim point. If occupied, search both sides of the same
		// corridor, staying in front of the player and within the arena.
		FVector Spot=Center+Forward*Distance;
		bool bFound=Free(Spot);
		for (int32 I=1;!bFound && I<=96;++I)
		{
			for (int32 Sign:{-1,1})
			{
				const double At=Distance+Sign*50.*I;
				if (At<Near || At>4600.) { continue; }
				for (int32 Offset:{0,1,-1,2,-2})
				{
					const double Width=FMath::Min(At*.2,Kind(Type).Radius+85.);
					Spot=Center+Forward*At+Side*(Width*Offset);
					if (Free(Spot)) { bFound=true; break; }
				}
				if (bFound) { break; }
			}
		}
		if (!bFound) { return false; }
		FRandomStream Random{int32(HashCombine(uint32(Seed),uint32(SpawnIndex)))};
		InitMob(Type,Spot,Random);
		FParcel& P=Mobs.Last();
		if (Type==EKind::Boss)
		{
			P.BossForm=Form;
			P.MaxHP=P.HP=Balance::BossLife[int32(Form)];
		}
		// Even an enemy born with AI paused must be fully visible and targetable.
		P.Action(EAct::Chase,1.f);
		return true;
	}

	void FSimulation::GMClear()
	{
		if (!GM.bActive) { return; }
		EndActions();
		Mobs.Reset();
		Pending.Reset();
		Turrets.Reset();
		Supplies.Reset();
		Deliveries.Reset();
		CompletedSplits.Reset();
		Events.Reset();
		NextWhaleAt=TurretReady=0;
		for (float& Ready:DroneReady) { Ready=0; }
	}

	bool FSimulation::GMRevive()
	{
		if (!GM.bActive || State!=EState::Defeat) { return false; }
		GMClear();
		HP=MaxHP;
		Shield=GM.GrantedShield=Has(EPerk::Foam)?30.f:0.f;
		bBarrierReady=Has(EPerk::Barrier);
		Count()=Capacity();
		Protection=LeechTime=LeechUsed=0.f;
		FrenzyShots=0;
		State=EState::Fight;
		return true;
	}
}
#endif
