#include "ShiftRules.h"
#include "ShiftBalance.h"

namespace Shift
{
	bool FSimulation::EntryClear(EKind Type,const FVector& P,float Distance) const
	{
		const float Radius=Kind(Type).Radius;
		if (!Passable(P,Type==EKind::Boss?312.f:Radius+5,Boxes) || FVector::DistSquared2D(Input.Hero,P)<Distance*Distance) { return false; }
		for (const FParcel& Other:Mobs)
		{
			if (Other.Alive() && FVector::DistSquared2D(P,Other.Pos)<FMath::Square(Radius+Kind(Other.Type).Radius+65.f)) { return false; }
		}
		for (const FSupply& S:Supplies)
		{
			if (!S.bSharedGround && FVector::DistSquared2D(P,S.Landing)<FMath::Square(Radius+115.f)) { return false; }
		}
		for (const FTurret& T:Turrets)
		{
			if (FVector::DistSquared2D(P,T.Pos)<FMath::Square(Radius+80.f)) { return false; }
		}
		return true;
	}

	bool FSimulation::AddMob(EKind Type,FVector Requested,bool bExact)
	{
		const bool bBoss=Type==EKind::Boss;
		FRandomStream Random(int32(uint32(Seed)+uint32(Room)*7919u+uint32(Wave)*281u+uint32(SpawnIndex+1)*523u));
		FVector Position=Requested;
		bool bPlaced=false;
		for (int32 Attempt=0;Attempt<210;++Attempt)
		{
			if (Attempt==0 && (bExact || bBoss || (SpawnIndex==0 && Room==0 && !Wave))) { Position=Requested; }
			else if (Attempt<25)
			{
				const float R=42+Attempt*14;
				Position=Requested+FVector(Random.FRandRange(-R,R),Random.FRandRange(-R,R),0);
			}
			else
			{
				Position=FVector(Random.FRandRange(-1510,1510),Random.FRandRange(-1320,1320),0);
			}
			if (EntryClear(Type,Position,Attempt<130?860.f:570.f)) { bPlaced=true; break; }
		}
		// A failed placement stays in the budget. Retrying is preferable to embedding a
		// body in the player or placing a stationary boss against a cargo wall.
		if (!bPlaced) { return false; }
		InitMob(Type,Position,Random);
		return true;
	}

	void FSimulation::InitMob(EKind Type,FVector Position,FRandomStream& Random)
	{
		const bool bBoss=Type==EKind::Boss;
		FParcel& P=Mobs.AddDefaulted_GetRef();
		P.Type=Type;
		if (bBoss) { P.BossForm=EBossForm(FMath::Clamp(Room/5,0,2)); }
		P.Id=++NextId;
		P.Pos=Position;
		P.Yaw=(Input.Hero-Position).Rotation().Yaw;
		P.MaxHP=FMath::RoundToFloat(Kind(Type).Life*HealthScale(Room,Type));
		P.HP=P.MaxHP;
		const float Speed=1.f+.008f*FMath::Clamp(Room-2,0,12)+.012f*FMath::Min(EndlessWave(),12);
		P.Pace=Kind(Type).Pace*Speed*Random.FRandRange(.94f,1.045f);
		P.Turn=Random.RandRange(0,1)?-1:1;
		P.Ready=P.IsCharger()?.40f:Random.FRandRange(.85f,1.55f);
		P.Action(EAct::Arrive,bBoss?1.12f:(Type==EKind::Skater?.66f:.57f+.09f*(Mobs.Num()%4)));
		++SpawnIndex;
		++Stats.Spawned;
		Stats.PeakLive=FMath::Max(Stats.PeakLive,Mobs.Num());
	}

	void FSimulation::ReleaseBatch(bool bFirst)
	{
		if (Pending.IsEmpty()) { return; }
		const int32 Band=FMath::Clamp(Room,0,3);
		const bool bOpening=Room==0 && !Wave && bFirst;
		const int32 Headroom=Balance::MaxLive[Band]-Mobs.Num();
		int32 Slots=FMath::Min(Headroom,bOpening?4:Balance::Batch[Band]);
		FRandomStream Stream(int32(uint32(Seed)+uint32(Room)*51u+uint32(Wave)*163u+uint32(SpawnIndex)*859u));
		const double Sign=Stream.RandRange(0,1)==1?-1.:1.;
		const FVector Starts[]={FVector(185,-48,0),FVector(736,-1060,0),FVector(765,964,0),FVector(1250,108,0)};
		const FVector Other[]={FVector(174,960*Sign,0),FVector(300,-1010*Sign,0),FVector(890,0,0),
			FVector(1210,-765*Sign,0),FVector(1360,735*Sign,0),FVector(1450,150,0),FVector(910,-1300*Sign,0),FVector(880,1320*Sign,0)};
		const FVector Backup[]={FVector(-215,-1100*Sign,0),FVector(420,1120*Sign,0),FVector(1390,-1130*Sign,0),FVector(1340,1070*Sign,0)};
		const FVector Ground(Input.Hero.X,Input.Hero.Y,0);
		const FVector Inward=Ground.IsNearlyZero()?FVector::ForwardVector:-Ground.GetSafeNormal2D();
		FVector Front[3];
		const bool bFront=bFirst && Slots>=3 && Formation!=EFormation::Standard &&
			FindFront(Ground,Inward,Sign,Front);
		if (bFront) { bFormationPlaced=true; }
		int32 Released=0;
		while (Slots>0 && !Pending.IsEmpty())
		{
			const int32 I=SpawnIndex;
			const EKind Type=Pending[0];
			// A pack enters from a common flank. Save its three slots until there is room.
			if (Type==EKind::Skater && Pending.Num()>=3 && Pending[1]==Type && Pending[2]==Type)
			{
				if (Slots<3) { break; }
				const FVector Axis=Inward.RotateAngleAxis(Sign*Stream.FRandRange(12.f,58.f),FVector::UpVector);
				const FVector Lane(-Axis.Y,Axis.X,0);
				const FVector Center=Ground+Axis*1050.;
				const int32 Squad=++NextSquad;
				for (int32 Column=-1;Column<=1;++Column)
				{
					if (!AddMob(Type,Center+Lane*(Column*210.))) { break; }
					Mobs.Last().Squad=Squad;
					Pending.RemoveAt(0,1,EAllowShrinking::No);
					--Slots;
					++Released;
				}
				if (SpawnIndex==I) { break; }
				continue;
			}
			FVector Requested=Other[I%8];
			const bool bPlanned=bFront && I<3;
			if (bPlanned) { Requested=Front[I]; }
			else if (bOpening) { Requested=Starts[I%4]; }
			else if (Type==EKind::Boss) { Requested=FVector(1040,0,0); }
			else if (IsBossRoom(Room)) { Requested=Backup[I%4]; }
			else if (!bFirst || (Wave && I==1))
			{
				const float Side=(I%2==0?1.f:-1.f)*Stream.FRandRange(35.f,115.f);
				Requested=Ground+Inward.RotateAngleAxis(Side,FVector::UpVector)*Stream.FRandRange(950.f,1380.f);
			}
			if (!AddMob(Type,Requested,bPlanned)) { break; }
			Pending.RemoveAt(0,1,EAllowShrinking::No);
			--Slots;
			++Released;
		}
		NextBatchAt=Age+(Released?Balance::SpawnPeriod[Band]:.20f);
	}

	void FSimulation::SpawnWave()
	{
		TArray<EKind> Types=WaveList(Room,Wave);
		Formation=bShowroom?EFormation::Standard:FormationFor(Seed,Room,Wave);
		bFormationPlaced=false;
		if (Formation!=EFormation::Standard) { OrderFront(Types); }
		if (bShowroom) { Types.SetNum(FMath::Min(4,Types.Num())); }
		if (Wave==0 && bExpress) { Types.Insert(EKind::Rush,1); }
		++Stats.WavesStarted;
		Stats.WaveBudget+=Types.Num();
		Pending.Append(Types);
		SpawnIndex=0;
		ReleaseBatch(true);
		ScheduleSupply();
		Event(EPulse::Wave);
	}

	void FSimulation::CheckBoss()
	{
		if (!IsBossRoom(Room) || BossFlags==7) { return; }
		const auto* P=Boss();
		if (!P && !bBossDown) { return; }
		// An unusually large final hit can cross both thresholds at once.
		const float T=P?P->Ratio():0.f;
		const FVector Where=P?P->Center():Input.Hero;
		if (T<=.7f && !(BossFlags&1))
		{
			DispatchSupplies(true);
			BossFlags|=1;
			Wave=1; SpawnWave();
			Event(EPulse::Alarm,Where,1);
		}
		if (T<=.5f && !(BossFlags&2))
		{
			BossFlags|=2;
			Event(EPulse::Alarm,Where,2);
		}
		if (T<=.35f && !(BossFlags&4))
		{
			DispatchSupplies(true);
			BossFlags|=4;
			Wave=2; SpawnWave();
			Event(EPulse::Alarm,Where,3);
		}
	}

	void FSimulation::NextBatch()
	{
		// The first four are a break inside wave one. Its remaining eight and the
		// original supply roll stay in place while the player chooses a perk.
		if (!HoldingFirstBatch()) { DispatchSupplies(true); }
		FirePatches.Reset();
		bTrailStarted=false;
		TrailTravel=0;
		Flights.Reset();
		Mobs.Reset();
		if (!IsBossRoom(Room) && Wave+1<WavesInRoom(Room))
		{
			if (Room==0)
			{
				State=EState::Cleared;
				Delay=.45f;
				BeginDraft();
				return;
			}
			State=EState::Between;
			Delay=1.35f;
			return;
		}
		WeaponCard.Reset();
		if (bExpress)
		{
			const int32 Points=RushScore();
			Stats.Score+=Points;
			Stats.RushPoints+=Points;
			++Stats.Rushes;
		}
		// Settle the room once. The second boss choice never re-enters this path.
		const float Old=HP;
		if (Room!=CampaignRooms-1)
		{
			HP=FMath::Min(HP+6.f*Rank(EPerk::Repair),MaxHP);
			if (Has(EPerk::Foam)) { Restore(15); }
		}
		BossPick=IsBossRoom(Room)?1:0;
		State=EState::Cleared;
		Delay=1.05f;
		BeginDraft();
		Event(EPulse::Clear,Input.Hero,HP-Old);
	}

	void FSimulation::Tick(float Dt,const FInput& Controls)
	{
		CompletedSplits.Reset();
		if (State==EState::Fight && Dt>.0001f)
		{
			FVector Velocity=(Controls.Hero-LastHero)/Dt;
			Velocity.Z=0;
			// Teleports and room changes are not movement to anticipate.
			if (Velocity.SizeSquared2D()>950.*950.) { HeroVelocity=FVector::ZeroVector; }
			else { HeroVelocity=FMath::Lerp(HeroVelocity,Velocity,FMath::Min(1.f,Dt*12.f)); }
		}
		else { HeroVelocity=FVector::ZeroVector; }
		LastHero=Controls.Hero;
		Input=Controls;
		ResolvePort();
		if (State==EState::Fight && Dt>.0001f && Has(EPerk::Trail)) { LayTrail(); }
		// Short substeps keep rapid shots, sweeps and dart timing consistent across frame rates.
		Dt=FMath::Clamp(Dt,0.f,.15f);
		while (Dt>0)
		{
			const float Slice=FMath::Min(Dt,MaxStepSeconds);
			Step(Slice);
			Dt-=Slice;
		}
	}

	void FSimulation::Step(float Dt)
	{
		if (State==EState::Cleared)
		{
			Delay-=Dt;
			if (Delay<=0) { State=EState::Choice; }
			return;
		}
		if (!Playing()) { return; }
		Age+=Dt;
		Stats.Time+=Dt;
		if (IsEndless()) { Stats.EndlessTime+=Dt; }
		else { Stats.Seconds[Room]+=Dt; }
		Protection=FMath::Max(0.f,Protection-Dt);
		SwitchDelay=FMath::Max(0.f,SwitchDelay-Dt);
		Wait-=Dt;
		LastFire+=Dt;
		LastFilled+=Dt;
		TickRewards(Dt);
		if (Refill>0)
		{
			Refill=FMath::Max(0.f,Refill-Dt);
			if (Refill<=0)
			{
				Count()=Capacity();
				ResolvePort();
				LastFilled=0;
				++Stats.Filled;
				Event(EPulse::Reload);
			}
		}
		if (State==EState::Between)
		{
			Delay-=Dt;
			if (Delay<=0)
			{
				State=EState::Fight;
				if (Room==0 && Wave==0 && Stats.OpeningCard!=INDEX_NONE && Stats.BuildCard==INDEX_NONE)
				{
					ReleaseBatch(false);
				}
				else
				{
					++Wave;
					SpawnWave();
				}
			}
		}
		if (!InGM() && State==EState::Fight && (Remaining()==0 || (Mobs.IsEmpty() && HoldingFirstBatch()))) { NextBatch(); return; }
		if (State==EState::Fight && !HoldingFirstBatch() && !Pending.IsEmpty() && (Age>=NextBatchAt || Mobs.IsEmpty())) { ReleaseBatch(false); }
		TickSupplies(Dt);
		if (Count()==0 && Refill<=0 && Wait<=0) { Reload(true); }
		if (Input.bFire && Wait<=0 && SwitchDelay<=0 && Refill<=0 && Count()>0 && State==EState::Fight)
		{
			Fire();
			ResolvePort();
		}
		if (State!=EState::Fight) { return; }
		for (auto& P:Mobs)
		{
			if (P.Alive()) { UpdateMob(P,Dt); }
			if (State==EState::Defeat) { break; }
		}
		for (auto& F:Flights)
		{
			if (State!=EState::Fight) { break; }
#if !UE_BUILD_SHIPPING
			if (GM.bActive && GM.bFrozen && !F.PlayerCast()) { continue; }
#endif
			if (bBossDown && !F.PlayerCast() && F.Sender==EKind::Boss) { F.Life=0; continue; }
			AdvanceFlight(F,Dt);
		}
		if (State==EState::Fight) { TickPerks(); }
#if !UE_BUILD_SHIPPING
		if (GM.bActive && GM.Damage>0.) { GM.Seconds+=Dt; }
#endif
		if (State==EState::Defeat) { EndActions(); return; }
		Flights.RemoveAll([](const FFlight& F){return F.Life<=0;});
		Mobs.RemoveAll([](const FParcel& P){return !P.Alive();});
		if (InGM()) { return; }
		CheckBoss();
		if (Mobs.IsEmpty() && (Pending.IsEmpty() || HoldingFirstBatch())) { NextBatch(); }
	}

	void FSimulation::SpawnBolt(const FParcel& P,float Angle)
	{
		++Stats.Attacks[int32(P.Type)];
		FFlight& F=Flights.AddDefaulted_GetRef();
		F.Id=++NextId;
		F.Sender=P.Type;
		F.SenderId=P.Id;
		F.Type=EShot::Bolt;
		F.Pos=P.Core();
		F.Landing=F.Pos;
		// Fan spreads sideways in world space, retaining the height difference to the player.
		F.BossMove=P.BossMove();
		F.Velocity=P.BoltAxis(Angle)*
			(P.Type==EKind::Boss?Balance::BossBoltSpeed:Balance::BoltSpeed);
		F.Damage=Balance::AttackDamage[int32(P.Type)];
		F.Life=F.Span=5.f;
	}

	void FSimulation::SpawnDrop(const FParcel& P,const FVector& Landing)
	{
		++Stats.Attacks[int32(P.Type)];
		FFlight& F=Flights.AddDefaulted_GetRef();
		F.Id=++NextId;
		F.Sender=P.Type;
		F.SenderId=P.Id;
		F.Type=EShot::Drop;
		F.BossMove=P.BossMove();
		if (P.Type==EKind::Boss) { F.LaunchAxis=P.DropAxis(); }
		F.Pos=P.Base()+FVector(0,0,Kind(P.Type).Height-24);
		F.Landing=FVector(FMath::Clamp(Landing.X,-1770.,1770.),FMath::Clamp(Landing.Y,-1570.,1570.),4);
		F.Life=F.Span=P.Type==EKind::Boss?Balance::BossDropFlight:Balance::DropFlight;
		F.Damage=P.Type==EKind::Boss?Balance::BossDropDamage:Balance::AttackDamage[int32(P.Type)];
	}
}
