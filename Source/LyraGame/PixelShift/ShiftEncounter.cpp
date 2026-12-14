#include "ShiftRules.h"

namespace Shift
{
	void FSimulation::AddMob(EKind Type,FVector Requested)
	{
		const float Radius=Kind(Type).Radius;
		FRandomStream Random(int32(uint32(Seed)+uint32(Room)*7919u+uint32(Wave)*281u+uint32(Mobs.Num()+1)*523u));
		auto Acceptable=[this,Radius](const FVector& P,float Distance)
		{
			if (!Passable(P,Radius+5,Boxes) || FVector::DistSquared2D(Input.Hero,P)<Distance*Distance) { return false; }
			for (const auto& Other:Mobs)
			{
				if (Other.Alive() && FVector::Dist2D(P,Other.Pos)<Radius+Kind(Other.Type).Radius+65) { return false; }
			}
			return true;
		};
		FVector Position=Requested;
		if (Type!=EKind::Boss)
		{
			for (int32 Attempt=0;Attempt<250;++Attempt)
			{
				if (Attempt==0 && Mobs.IsEmpty() && Room==0 && !Wave) { Position=Requested; }
				else if (Attempt<25)
				{
					const float R=42+Attempt*14;
					Position=Requested+FVector(Random.FRandRange(-R,R),Random.FRandRange(-R,R),0);
				}
				else
				{
					Position=FVector(Random.FRandRange(-1510,1510),Random.FRandRange(-1320,1320),0);
				}
				if (Acceptable(Position,Attempt<130 ? 860.f:530.f)) { break; }
			}
		}
		FParcel& P=Mobs.AddDefaulted_GetRef();
		P.Type=Type;
		P.Id=++NextId;
		P.Pos=Position;
		P.Yaw=(Input.Hero-Position).Rotation().Yaw;
		P.MaxHP=FMath::RoundToFloat(Kind(Type).Life*HealthScale(Room,Type));
		P.HP=P.MaxHP;
		const float Speed=1.f+.008f*FMath::Clamp(Room-2,0,12)+.012f*FMath::Min(EndlessWave(),12);
		P.Pace=Kind(Type).Pace*Speed*Random.FRandRange(.94f,1.045f);
		P.Turn=Random.RandRange(0,1)? -1 : 1;
		P.Ready=Type==EKind::Runner ? .4f : Random.FRandRange(1.05f,2.05f);
		P.Action(EAct::Arrive, Type==EKind::Boss ? 1.35f : (.62f+.11f*(Mobs.Num()%4)));
	}

	void FSimulation::SpawnWave()
	{
		TArray<EKind> Types=WaveList(Room,Wave);
		if (Wave==0 && bExpress) { Types.Add(EKind::Rush); }
		FRandomStream Stream(int32(uint32(Seed)+uint32(Room)*51u+uint32(Wave)*163u));
		const double Sign=(Stream.RandRange(0,1)==1) ? -1 : 1;
		const FVector Starts[4]={FVector(185,-48,0),FVector(736,-1060,0),FVector(765,964,0),FVector(1250,108,0)};
		const FVector Other[8]={FVector(174,960*Sign,0),FVector(300,-1010*Sign,0),FVector(890,0,0),
			FVector(1210,-765*Sign,0),FVector(1360,735*Sign,0),FVector(1450,150,0),FVector(910,-1300*Sign,0),FVector(880,1320*Sign,0)};
		const FVector Backup[4]={FVector(-215,-1100*Sign,0),FVector(420,1120*Sign,0),FVector(1390,-1130*Sign,0),FVector(1340,1070*Sign,0)};
		for (int32 I=0;I<Types.Num();++I)
		{
			FVector Requested=Other[I%8];
			if (Room==0 && !Wave) { Requested=Starts[I%4]; }
			if (Types[I]==EKind::Boss) { Requested=FVector(1040,0,0); }
			else if (IsBossRoom(Room)) { Requested=Backup[I%4]; }
			else if (Wave && Room>0 && I==1) { Requested=FVector(-1270,-1060*Sign,0); }
			AddMob(Types[I],Requested);
		}
		Event(EPulse::Wave);
	}

	void FSimulation::CheckBoss()
	{
		if (!IsBossRoom(Room) || bBossDown) { return; }
		const auto* P=Boss();
		if (!P) { return; }
		const float T=P->Ratio();
		const FVector Where=P->Center();
		if (T<=.7f && !(BossFlags&1))
		{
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
			BossFlags|=4;
			Wave=2; SpawnWave();
			Event(EPulse::Alarm,Where,3);
		}
	}

	void FSimulation::NextBatch()
	{
		Flights.Reset();
		Mobs.Reset();
		if (!IsBossRoom(Room) && Wave+1<WavesInRoom(Room))
		{
			if (Room==0)
			{
				State=EState::Cleared;
				Delay=.45f;
				OfferCards(false);
				return;
			}
			State=EState::Between;
			Delay=1.35f;
			return;
		}
		EndActions();
		if (bExpress)
		{
			const int32 Points=RushScore();
			Stats.Score+=Points;
			Stats.RushPoints+=Points;
			++Stats.Rushes;
		}
		if (IsBossRoom(Room)) { ++Tickets; }
		if (Room==CampaignRooms-1)
		{
			State=EState::Victory;
			Event(EPulse::Win);
		}
		else
		{
			const float Old=HP;
			const float Recovery=IsBossRoom(Room)?40.f:(IsEndless()?12.f:24.f);
			HP=FMath::Min(HP+Recovery+6.f*Rank(EPerk::Repair),MaxHP);
			if (Has(EPerk::Foam)) { Restore(15); }
			State=EState::Cleared;
			Delay=1.05f;
			OfferCards(false);
			Event(EPulse::Clear,Input.Hero,HP-Old);
		}
	}

	void FSimulation::Tick(float Dt,const FInput& Controls)
	{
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
		// Short substeps keep rapid shots, sweeps and dart timing consistent across frame rates.
		Dt=FMath::Clamp(Dt,0.f,.15f);
		while (Dt>0)
		{
			const float Slice=FMath::Min(Dt,1.f/120.f);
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
		Insurance=FMath::Max(0.f,Insurance-Dt);
		SwitchDelay=FMath::Max(0.f,SwitchDelay-Dt);
		Wait-=Dt;
		LastFire+=Dt;
		LastRecall+=Dt;
		LastFilled+=Dt;
		if (Refill>0)
		{
			Refill=FMath::Max(0.f,Refill-Dt);
			if (Refill<=0)
			{
				Count()=Tool(Current).Capacity;
				ResolvePort();
				bQuickRefill=bPostedInRefill=bLostBatch=false;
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
				++Wave;
				State=EState::Fight;
				SpawnWave();
			}
		}
		if (State==EState::Fight && (bBossDown || Remaining()==0)) { NextBatch(); return; }
		if (bPending && !InTransit())
		{
			const bool Automatic=bPendingAuto;
			const bool HadRecipients=bPendingMarked;
			bPending=bPendingAuto=bPendingMarked=false;
			const bool Settled=Reload(Automatic);
			bLostBatch=Settled && HadRecipients && Refill>0 && !bPostedInRefill;
		}
		if (Count()==0 && !bPending && Refill<=0 && Wait<=0) { Reload(true); }
		if (Input.bFire && !bPending && Wait<=0 && SwitchDelay<=0 && Refill<=0 && Count()>0 && State==EState::Fight)
		{
			Fire();
			ResolvePort();
		}
		if (State!=EState::Fight) { return; }
		for (auto& P:Mobs)
		{
			if (P.Alive() && !bBossDown) { UpdateMob(P,Dt); }
			if (State==EState::Defeat) { break; }
		}
		for (auto& F:Flights)
		{
			if (State!=EState::Fight || bBossDown) { break; }
			AdvanceFlight(F,Dt);
		}
		if (State==EState::Defeat) { EndActions(); return; }
		Flights.RemoveAll([](const FFlight& F){return F.Life<=0;});
		Mobs.RemoveAll([](const FParcel& P){return !P.Alive();});
		if (bBossDown || Mobs.IsEmpty()) { NextBatch(); return; }
		CheckBoss();
	}

	void FSimulation::SpawnBolt(const FParcel& P,float Angle)
	{
		++Stats.Attacks[int32(P.Type)];
		FFlight& F=Flights.AddDefaulted_GetRef();
		F.Id=++NextId;
		F.Sender=P.Type;
		F.Type=EShot::Bolt;
		F.Pos=P.Core();
		F.Landing=F.Pos;
		// Fan spreads sideways in world space, retaining the height difference to the player.
		F.Velocity=(P.Target-P.Core()).GetSafeNormal().RotateAngleAxis(Angle,FVector::UpVector)*
			(P.Type==EKind::Boss?1120.:1080.);
		F.Damage=P.Type==EKind::Boss?16:13;
		F.Life=F.Span=5.f;
	}

	void FSimulation::SpawnDrop(const FParcel& P,const FVector& Landing)
	{
		++Stats.Attacks[int32(P.Type)];
		FFlight& F=Flights.AddDefaulted_GetRef();
		F.Id=++NextId;
		F.Sender=P.Type;
		F.Type=EShot::Drop;
		F.Pos=P.Base()+FVector(0,0,Kind(P.Type).Height-24);
		F.Landing=FVector(FMath::Clamp(Landing.X,-1770.,1770.),FMath::Clamp(Landing.Y,-1570.,1570.),4);
		F.Life=F.Span=1.36f;
		F.Damage=P.Type==EKind::Boss?23:21;
	}
}
