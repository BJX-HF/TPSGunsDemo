#include "ShiftRules.h"
#include "ShiftBalance.h"

namespace Shift
{
	void FSimulation::PrepareArena()
	{
		// At a room boundary there are no remaining weapon flights with box indices.
		// Keep unclaimed drops in world space and make the new scenery yield to them.
		TArray<FBlock> Walls=Layout(Room);
		Walls.RemoveAll([this](const FBlock& Wall)
		{
			const auto Overlaps=[&Wall](const FVector& At,float Pad)
			{
				return FMath::Abs(At.X-Wall.Center.X)<=Wall.Half.X+Pad &&
					FMath::Abs(At.Y-Wall.Center.Y)<=Wall.Half.Y+Pad;
			};
			if (Overlaps(Input.Hero,85.f)) { return true; }
			for (const FTurret& T:Turrets) { if (Overlaps(T.Pos,65.f)) { return true; } }
			for (const FSupply& S:Supplies) { if (Overlaps(S.Landing,95.f)) { return true; } }
			for (const FBlock& B:Boxes)
			{
				if (B.Supply!=ESupply::None && B.Sealed() && Overlaps(B.Center,95.f)) { return true; }
			}
			return false;
		});
		for (const FBlock& B:Boxes)
		{
			if (B.Supply==ESupply::None || !B.Sealed()) { continue; }
			FBlock& Kept=Walls.Add_GetRef(B);
			Kept.bCameraCut=false;
		}
		Boxes=MoveTemp(Walls);
		PlaceRewards();
	}

	void FSimulation::ScheduleSupply()
	{
		Dispatched=0;
#if WITH_DEV_AUTOMATION_TESTS
		if (bDisableSupplies) { return; }
#endif
		// Count real waves, not rooms, batches or draft screens. The first wave
		// (both groups of 4 and 8) is always quiet, so wave two is guaranteed.
		if (bShowroom || Stats.WavesStarted<=1) { return; }
		// If the entire floor was unavailable, retry that order first. It takes
		// this wave's slots instead of building an unbounded backlog of orders.
		if (!Deliveries.IsEmpty()) { return; }
		// Mix the room and wave before the first draw. Linear seeds otherwise
		// make consecutive endless rolls advance by a nearly fixed fraction.
		const uint32 Sample=HashCombine(uint32(Seed),uint32(Room)*7919u+uint32(Wave)*193u+311u);
		FRandomStream R{int32(Sample)};
		const bool bConsecutive=R.FRand()<Balance::SupplyChance;
		if (LastDeliveryWave==Stats.WavesStarted-1 && !bConsecutive) { return; }
		const bool bExtra=R.FRand()<Balance::SupplyExtraChance;
		const float Due=Stats.Time+R.FRandRange(Balance::SupplyDelayMin,Balance::SupplyDelayMax);
		Deliveries.Add({Due,Sample,ESupply::None});
		if (bExtra)
		{
			const float Later=Due+R.FRandRange(Balance::SupplyTacticalDelayMin,Balance::SupplyTacticalDelayMax);
			Deliveries.Add({Later,Sample^0xe344716bu,R.FRand()<.5f?ESupply::Blast:ESupply::Pulse});
		}
	}

	static bool Occupied(const FSimulation& Sim,const FVector& At,float Extra)
	{
		for (const FParcel& P:Sim.Mobs)
		{
			if (!P.Alive()) { continue; }
			const double Pad=Kind(P.Type).Radius*.83+52.+Extra;
			if (FMath::Abs(P.Pos.X-At.X)<=Pad && FMath::Abs(P.Pos.Y-At.Y)<=Pad) { return true; }
		}
		for (const FTurret& T:Sim.Turrets)
		{
			if (FVector::DistSquared2D(T.Pos,At)<FMath::Square(112.+Extra)) { return true; }
		}
		return false;
	}

	static bool CargoFree(const FSimulation& Sim,const FVector& At)
	{
		for (const FBlock& B:Sim.Boxes)
		{
			if (B.Active() && B.Supply==ESupply::None &&
				FMath::Abs(B.Center.X-At.X)<=B.Half.X+48. && FMath::Abs(B.Center.Y-At.Y)<=B.Half.Y+48.) { return false; }
		}
		return true;
	}

	bool FSimulation::FindSupplyGround(uint32 Sample,int32 Ignore,FVector& Landing,bool& bShared) const
	{
		bShared=false;
		FRandomStream R{int32(HashCombine(Sample,0x834b278du))};
		const FVector Here(Input.Hero.X,Input.Hero.Y,43.);
		const auto Free=[&](const FVector& At,bool bNearby)
		{
			// Passable uses the full footprint, even for cargo lowered for the camera.
			if (!Passable(At,bNearby?140.f:52.f,Boxes) || Occupied(*this,At,bNearby?85.f:0.f)) { return false; }
			if (FVector::DistSquared2D(At,Here)<155.*155.) { return false; }
			for (const FSupply& S:Supplies)
			{
				if (S.Id!=Ignore && FVector::DistSquared2D(S.Landing,At)<FMath::Square(bNearby?280.:146.)) { return false; }
			}
			return !bNearby || Visible(Input.Hero,At);
		};
		for (int32 Attempt=0;Attempt<72;++Attempt)
		{
			const float Yaw=R.FRandRange(-180.f,180.f);
			const FVector At=Here+FRotator(0,Yaw,0).Vector()*R.FRandRange(390.f,980.f);
			if (Free(At,true)) { Landing=At; return true; }
		}

		// Visit the entire arena, starting at a random cell. Proximity and line of
		// sight are preferences. Never substitute the top of a cargo container.
		constexpr int32 Columns=35, Rows=31, Count=Columns*Rows;
		const int32 Start=R.RandRange(0,Count-1);
		for (int32 I=0;I<Count;++I)
		{
			const int32 Cell=(Start+I*137)%Count;
			const FVector At(100.*(Cell%Columns-Columns/2),100.*(Cell/Columns-Rows/2),43.);
			if (Free(At,false)) { Landing=At; return true; }
		}
		// Unlimited unopened parcels can fill the floor in endless play. Only
		// then allow another shootable parcel to share ground without adding a
		// navigation obstacle. A cargo footprint is never eligible.
		for (int32 I=0;I<Count;++I)
		{
			const int32 Cell=(Start+I*137)%Count;
			const FVector At(100.*(Cell%Columns-Columns/2),100.*(Cell/Columns-Rows/2),43.);
			if (FVector::DistSquared2D(At,Here)<155.*155. || !CargoFree(*this,At) || Occupied(*this,At,0.f)) { continue; }
			bShared=true;
			Landing=At;
			return true;
		}
		return false;
	}

	void FSimulation::DispatchSupplies(bool bFinishWave)
	{
#if WITH_DEV_AUTOMATION_TESTS
		if (bDisableSupplies) { Deliveries.Reset(); return; }
#endif
		// Close short waves before advancing the wave counter. A physically
		// unavailable floor leaves the same order queued, without rolling again.
		while (!Deliveries.IsEmpty() && Dispatched<2)
		{
			FDelivery& Order=Deliveries[0];
			if (!bFinishWave && Stats.Time<Order.At) { return; }
			FVector Ground;
			bool bShared=false;
			if (!FindSupplyGround(Order.Sample,INDEX_NONE,Ground,bShared))
			{
				Order.At=Stats.Time+.15f;
				return;
			}
			FSupply& Drop=Supplies.AddDefaulted_GetRef();
			Drop.Id=++NextEffectId;
			Drop.bSharedGround=bShared;
			Drop.Landing=Ground;
			Drop.Pos=Ground+FVector(0,0,770);
			Drop.Span=Drop.Life=Balance::SupplyFall;
			Drop.Kind=Order.Kind;
			if (Drop.Kind==ESupply::None)
			{
				FRandomStream Type{int32(HashCombine(Order.Sample,0x94d049bbu))};
				Drop.Kind=Type.FRand()<(HP<MaxHP*.6f?.82f:.42f)?ESupply::Health:ESupply::Shield;
			}
			PlaceRewards();
			FFeedback& Pulse=Event(EPulse::SupplyDrop,Drop.Pos,Drop.Span,Drop.Id,EKind::Runner,Ground);
			Pulse.Supply=Drop.Kind;
			Pulse.EffectId=Drop.Id;
			++Stats.SupplyDrops;
			++Dispatched;
			LastDeliveryWave=Stats.WavesStarted;
			Deliveries.RemoveAt(0,1,EAllowShrinking::No);
		}
	}

	void FSimulation::CollectSupply(int32 Index,ETool Device)
	{
		FBlock& B=Boxes[Index];
		const float OldHP=HP, OldShield=Shield;
		B.Health=0;
		if (B.Supply==ESupply::Health)
		{
			HP=FMath::Min(MaxHP,HP+Balance::SupplyHealth);
			// A player who recovered during the descent still benefits from the spare medicine.
			const float Unused=FMath::Max(0.f,Balance::SupplyHealth-(HP-OldHP));
			if (Unused>0.f) { Restore(FMath::Min(Unused,Balance::SupplyShield)); }
		}
		else
		{
			Restore(Balance::SupplyShield);
			const float Unused=FMath::Max(0.f,Balance::SupplyShield-(Shield-OldShield));
			HP=FMath::Min(MaxHP,HP+Unused);
		}
		++Stats.Seals;
		++Stats.SupplyTaken;
		FFeedback& Open=Event(EPulse::Open,B.Center,0,Index);
		Open.Device=Device;
		Open.Supply=B.Supply;
		Open.EffectId=B.SupplyId;
		Open.Heal=HP-OldHP;
		Open.ShieldGain=Shield-OldShield;
		Stats.SupplyHeal+=Open.Heal;
		Stats.SupplyShield+=Open.ShieldGain;
		for (FParcel& P:Mobs) { P.Repath=0; }
	}

	void FSimulation::TriggerSupply(int32 Index,ETool Device)
	{
		const FBlock& Box=Boxes[Index];
		const bool bBlast=Box.Supply==ESupply::Blast;
		const FVector Center=bBlast?Box.Center:Input.Hero;
		++Stats.Seals;
		++Stats.SupplyTaken;
		FFeedback& Open=Event(EPulse::Open,Box.Center,bBlast?Balance::SupplyBlastRadius:Balance::SupplyPulseRadius,
			Index,EKind::Runner,Center);
		Open.Supply=Box.Supply;
		Open.EffectId=Box.SupplyId;
		Open.Device=Device;
		if (!bBlast)
		{
			// Flights may be in the middle of iteration. Retire in place, including
			// delayed shots, so a later drop cannot resolve after being cleared.
			for (FFlight& F:Flights)
			{
				if (F.PlayerCast() || F.Life<=0.f) { continue; }
				const FVector At=F.Type==EShot::Drop?F.Landing:F.Pos;
				if (FVector::DistSquared2D(At,Center)>FMath::Square(Balance::SupplyPulseRadius)) { continue; }
				F.Life=0.f;
				FFeedback& Cut=Event(EPulse::Intercept,At,0,INDEX_NONE,F.Sender,Center);
				Cut.Device=Device;
				Cut.Supply=ESupply::Pulse;
				Cut.EffectId=Box.SupplyId;
				Cut.FlightId=F.Id;
			}
		}
		const float Range=bBlast?Balance::SupplyBlastRadius:Balance::SupplyPushRadius;
		for (FParcel& P:Mobs)
		{
			P.Repath=0;
			if (!P.Alive() || FVector::DistSquared2D(P.Pos,Center)>FMath::Square(Range) || !Visible(Center,P.Center())) { continue; }
			if (bBlast)
			{
				Impact(P,Balance::SupplyBlastDamage,EPulse::Burst,P.Center(),Device,
					nullptr,&Center,false,EPerkSource::None,Box.SupplyId,ELink::None,ESupply::Blast);
				continue;
			}
			if (P.Type==EKind::Boss || P.Type==EKind::Ram) { continue; }
			// A forced displacement cancels the old locked dash. It must never
			// resume at a point along its old lane or hit without another tell.
			if (P.Act==EAct::Lunge || (P.Act==EAct::Tell && P.IsCharger()))
			{
				P.Hop=0;
				P.Action(EAct::Chase,1.f);
				P.Ready=Balance::Cooldown[int32(P.Type)];
			}
			const FVector Away=P.Pos-Center;
			PushParcel(P,Away.SizeSquared2D()>UE_SMALL_NUMBER?Away:-P.Heading(),1.f);
		}
	}

	void FSimulation::TickSupplies(float Dt)
	{
#if WITH_DEV_AUTOMATION_TESTS
		if (bDisableSupplies) { Deliveries.Reset(); return; }
#endif
		if (State==EState::Fight) { DispatchSupplies(false); }
		for (int32 I=Supplies.Num()-1;I>=0;--I)
		{
			FSupply& Drop=Supplies[I];
			if (Stats.Time<Drop.RetryAt) { continue; }
			if (Drop.Life<=.40f && (Occupied(*this,Drop.Landing,0.f) ||
				!(Drop.bSharedGround?CargoFree(*this,Drop.Landing):Passable(Drop.Landing,48.f,Boxes))))
			{
				// Reserve a new patch of real ground rather than balancing an
				// unopened parachute over a stationary enemy for the whole fight.
				FVector Ground;
				bool bShared=false;
				if (!FindSupplyGround(HashCombine(uint32(Seed),uint32(Drop.Id)),Drop.Id,Ground,bShared))
				{
					Drop.RetryAt=Stats.Time+.15f;
					continue;
				}
				Drop.Landing=Ground;
				Drop.bSharedGround=bShared;
				PlaceRewards();
			}
			Drop.Life=FMath::Max(0.f,Drop.Life-Dt);
			Drop.Pos=Drop.Landing+FVector(0,0,770.*(1.-Drop.Progress()));
			if (Drop.Life>0) { continue; }
			// Live projectiles may keep a box index. Only append until a room change.
			const int32 Index=Boxes.Add({Drop.Landing,FVector(48,48,43),1.f,false,Drop.Kind,Drop.Id,Drop.bSharedGround});
			FFeedback& Land=Event(EPulse::SupplyLand,Drop.Landing,0,Index);
			Land.Supply=Drop.Kind;
			Land.EffectId=Drop.Id;
			++Stats.SupplyLanded;
			Supplies.RemoveAt(I);
			for (FParcel& P:Mobs) { P.Repath=0; }
		}
		for (int32 I=0;I<Boxes.Num();++I)
		{
			const FBlock& B=Boxes[I];
			if (!B.Sealed() || B.Supply==ESupply::None || IsTactical(B.Supply) || Input.Hero.Z>195. ||
				(HP>=MaxHP && Shield>=60.f) || FVector::DistSquared2D(Input.Hero,B.Center)>148.*148.) { continue; }
			CollectSupply(I,Current);
		}
	}
}
