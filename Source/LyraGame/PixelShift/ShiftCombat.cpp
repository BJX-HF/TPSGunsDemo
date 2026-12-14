#include "ShiftRules.h"
#include "ShiftCoin.h"

namespace Shift
{
	static void SetFlightSource(FFeedback& Event,const FFlight* Flight)
	{
		if (!Flight) { return; }
		Event.FlightId=Flight->Id;
		Event.bSecondary=Flight->bSecondary;
		Event.bEcho=Flight->bEcho;
	}

	void FSimulation::Impact(FParcel& To,float Amount,EPulse Type,const FVector& Where,ETool Device,int32 NewStamps,bool bEbb,
		const FFlight* Flight,const FVector* Origin,bool bTick)
	{
		if (!To.Alive() || Amount<=0) { return; }
		const float Applied=FMath::Min(Amount,To.HP);
		Stats.Damage+=Applied;
		if (Type==EPulse::Link) { Stats.StampDamage+=Applied; }
		if (To.Type==EKind::Boss)
		{
			Stats.BossDamage+=Applied;
			if (Type==EPulse::Core) { ++Stats.BossCoreHits; Stats.BossCoreDamage+=Applied; }
		}
		To.HP=FMath::Max(0.f,To.HP-Amount);
		// Ticks should neither restart the hit animation nor cut short another impact.
		To.Flash=bTick?FMath::Max(To.Flash,.022f):.082f;
		if (!bTick) { To.SinceHit=0; }
		To.Stamps=To.Alive()? FMath::Min(To.Stamps+NewStamps,3) : 0;
		// An in-flight cast retains its artwork even if the player has switched.
		auto& Hit=Event(Type,Where,Amount,To.Id,To.Type,To.Center());
		Hit.Device=Device;
		Hit.bEbb=bEbb;
		Hit.bVortexTick=bTick;
		SetFlightSource(Hit,Flight);
		if (Origin)
		{
			Hit.bArc=Flight!=nullptr;
			Hit.bDeathBurst=!Flight;
			Hit.End=*Origin;
		}
		else if (Type!=EPulse::Burst && Flight && Flight->Pierced())
		{
			Hit.bPierced=true;
			Hit.End=Flight->PiercePoint;
		}
		if (To.Alive()) { return; }
		const bool bBoss=To.Type==EKind::Boss;
		Stats.Score+=bBoss ? 2000 : 100;
		++Stats.Kills;
		Stats.BossKills+=bBoss;
		bBossDown |= bBoss;
		Event(EPulse::Kill,To.Center(),bBoss?2.8f:1.f,To.Id,To.Type).Device=Device;
		if (!bBossDown && (!Origin || Flight) && Has(EPerk::DeathBurst)) { BurstFrom(To,Device); }
	}

	void FSimulation::BurstFrom(const FParcel& From,ETool Device)
	{
		const FVector Center=From.Center();
		const float Amount=60.f*Rank(EPerk::DeathBurst);
		++Stats.Explosions;
		Event(EPulse::Explosion,Center,300.f,From.Id,From.Type).Device=Device;
		for (FParcel& P:Mobs)
		{
			if (bBossDown) { break; }
			if (!P.Alive() || FVector::DistSquared(P.Center(),Center)>300.*300. || !Visible(Center,P.Center())) { continue; }
			++Stats.BurstHits;
			Stats.BurstDamage+=FMath::Min(P.HP,Amount);
			Impact(P,Amount,EPulse::Burst,P.Center(),Device,0,false,nullptr,&Center);
		}
	}

	void FSimulation::ArcFrom(const FParcel& From,ETool Device,const FFlight& Flight)
	{
		const FVector Center=From.Center();
		FParcel* Target=nullptr;
		double Best=600.*600.;
		for (FParcel& P:Mobs)
		{
			if (!P.Alive() || P.Id==From.Id) { continue; }
			const double D=FVector::DistSquared(Center,P.Center());
			if (D>Best || (D==Best && Target && Target->Id<P.Id) || !Visible(Center,P.Center())) { continue; }
			Target=&P;
			Best=D;
		}
		if (!Target) { return; }
		const float Amount=Tool(Device).Base*.5f*Rank(EPerk::Arc);
		++Stats.ArcHits;
		Stats.ArcDamage+=FMath::Min(Target->HP,Amount);
		Impact(*Target,Amount,EPulse::Burst,Target->Center(),Device,0,false,&Flight,&Center);
	}

	void FSimulation::AddSpecialStamp(FParcel& To,ETool Device,const FVector& From)
	{
		if (!To.Alive() || To.Stamps>=3) { return; }
		const int32 Added=Device==ETool::Falcon?3-To.Stamps:1;
		To.Stamps+=Added;
		++Stats.SpecialPosts;
		Stats.SpecialStamps+=Added;
		auto& Mark=Event(EPulse::Special,To.Center(),Added,To.Id,To.Type,From);
		Mark.Device=Device;
		Mark.StampEnd=To.Stamps;
	}

	float FSimulation::HitDirect(FParcel& To,ETool Which,const FVector& At,bool bCore,float Damage,const FFlight* Flight,bool bTick)
	{
		if (!To.Alive()) { return 0.f; }
		const float Before=To.HP;
		if (Flight && Flight->bSecondary)
		{
			++Stats.SecondaryHits;
			Impact(To,Direct(Damage,To,false),EPulse::Hit,At,Which,0,false,Flight,nullptr,bTick);
			const float Dealt=Before-To.HP;
			Stats.SecondaryDamage+=Dealt;
			if (Flight->bEcho)
			{
				++Stats.EchoHits;
				Stats.EchoDamage+=Dealt;
			}
			return Dealt;
		}
		Stats.Hits[int32(Which)]++;
		Stats.Criticals+=bCore;
		const FMachine& Data=Tool(Which);
		const bool bFresh=To.Stamps==0;
		Impact(To,Direct(Damage,To,bCore),bCore?EPulse::Core:EPulse::Hit,At,Which,Data.Stamps,false,Flight,nullptr,bTick);
		const float Applied=Before-To.HP;
		if (Flight && !bBossDown && !bTick && Has(EPerk::Arc)) { ArcFrom(To,Which,*Flight); }
		if (Which==ETool::Falcon && Has(EPerk::ForwardTag))
		{
			// Keep only the last direct hit, never a chain of former recipients.
			// A finishing hit can post back to its predecessor, but cannot receive.
			if (bFresh && PreviousTag!=INDEX_NONE && PreviousTag!=To.Id && Age-PreviousTagAge<=1.5f)
			{
				FParcel* Prior=Mobs.FindByPredicate([this](const FParcel& P){ return P.Id==PreviousTag; });
				if (Prior && Prior->Alive() && Prior->Stamps>0 && Prior->Stamps<3 && Visible(To.Center(),Prior->Center()))
				{
					AddSpecialStamp(*Prior,Which,To.Center());
				}
			}
			PreviousTag=To.Alive()?To.Id:INDEX_NONE;
			PreviousTagAge=Age;
		}
		return Applied;
	}

	void FSimulation::Restore(float Value)
	{
		const float Change=FMath::Min(Value,60-Shield);
		if (Change>0)
		{
			Shield+=Change;
			Event(EPulse::Guard,Input.Hero,Change);
		}
	}

	void FSimulation::Hurt(float Amount,EKind Source,const FVector& Where)
	{
		if (Protection>0 || State!=EState::Fight || HP<=0 || bBossDown || !Remaining()) { return; }
		if (bBarrierReady)
		{
			bBarrierReady=false;
			++Stats.BlockedHits;
			Protection=.62f;
			Event(EPulse::Guard,Input.Hero).bBlocked=true;
			return;
		}
		const float Loss=Amount*DamageScale(Room)*(Has(EPerk::Cover)?.82f:1.f);
		const float Applied=FMath::Min(HP+Shield,Loss);
		++Stats.AttackHits[int32(Source)];
		Stats.AttackDamage[int32(Source)]+=Applied;
		Stats.DamageTaken+=Applied;
		const float Used=FMath::Min(Shield,Loss);
		Shield-=Used;
		HP=FMath::Max(0.f,HP-(Loss-Used));
		Protection=.62f;
		LastSource=Where;
		LastHurt=Source;
		++Stats.Hurt;
		Event(EPulse::Hurt,Where,Loss,-1,Source);
		if (HP<=0)
		{
			State=EState::Defeat;
			Event(EPulse::Lose,Input.Hero,0,-1,Source);
		}
	}

	void FSimulation::Crack(int32 Box,float Amount,const FVector& Where,ETool Device,const FFlight* Flight)
	{
		if (!Boxes.IsValidIndex(Box) || !Boxes[Box].Sealed()) { Event(EPulse::Miss,Where).Device=Device; return; }
		FBlock& B=Boxes[Box];
		B.Health=FMath::Max(0.f,B.Health-Amount);
		auto& Hit=Event(EPulse::BoxHit,Where,Amount,Box);
		Hit.Device=Device;
		SetFlightSource(Hit,Flight);
		if (B.Active()) { return; }
		++Stats.Seals;
		Event(EPulse::Open,B.Center,450,Box).Device=Device;
		Restore(10);
		for (auto& P : Mobs)
		{
			P.Repath=0;
			if (P.Alive() && FVector::DistSquared2D(P.Pos,B.Center)<=450.*450.)
			{
				Impact(P,90,EPulse::Burst,P.Center(),Device);
			}
		}
	}

	// Reward reading a finishing threshold or spreading stamps. Empty tools use their
	// normal recovery, and tapping R without an outstanding return gives no advantage.
	bool FSimulation::InTransit() const
	{
		// Deployed water vortices and side shots are independent of the magazine.
		return Flights.ContainsByPredicate([](const FFlight& F)
		{
			return F.Life>0 && (F.Type==EShot::Tag || F.Type==EShot::Coin) && !F.bSecondary;
		});
	}

	bool FSimulation::CanQuickRecall() const
	{
		// An outgoing cast can still remove the last recipient, or add one.
		// Reload() queues in that case and checks the actual batch on arrival.
		if (Current==ETool::Tide || !Playing() || Refill>0 || SwitchDelay>0 || !Count() || Full() || bPending || InTransit()) { return false; }
		int32 Pending=0;
		for (const auto& P:Mobs)
		{
			if (!P.Alive() || !P.Stamps) { continue; }
			if (++Pending>=2 || P.Stamps==3 || P.HP<=Refund(P.Stamps,1)) { return true; }
		}
		return false;
	}

	bool FSimulation::Reload(bool Automatic)
	{
		if (!Playing() || Refill>0 || SwitchDelay>0 || bPending) { return false; }
		if (Current==ETool::Tide)
		{
			if (Full() || (!Count() && Wait>0)) { return false; }
			Refill=RefillSpan=RefillTime();
			LastFilled=100;
			return true;
		}
		// Once the last charge has gone, tapping R has exactly the same
		// release time as waiting, including when the last coin lands nearby.
		if (!Count())
		{
			if (Wait>0) { return false; }
			Automatic=true;
		}
		// The R request is latched until the last outgoing visual resolves.
		// A switch before that point cancels the request, never the cast itself.
		if (InTransit())
		{
			bPending=true;
			bPendingAuto=Automatic;
			bPendingMarked=!Automatic && TotalMarked()>0;
			++Stats.Queued;
			return true;
		}
		int32 Stamps=0;
		const int32 Batch=TotalMarked(&Stamps);
		if (Full() && !Batch) { return false; }
		bPostedInRefill=Batch>0 && !Full();
		bQuickRefill=!Automatic && CanQuickRecall();
		Stats.Quick+=bQuickRefill;
		if (!Full())
		{
			Refill=RefillSpan=RefillTime()*(bQuickRefill?.35f:1.f);
			LastFilled=100;
		}
		else
		{
			// A full alternate slot may post marks, but has no missing charges.
			Wait=FMath::Max(Wait,.16f);
		}
		LastRecall=0;
		if (Batch)
		{
			PreviousTag=INDEX_NONE;
			++Stats.Recalls;
			Stats.Early+=!Automatic && Count()>0 && !Full();
			Stats.Multi+=Batch>=2;
			Stats.MaxBatch=FMath::Max(Stats.MaxBatch,Batch);
			Stats.Returned+=Stamps;
			Event(EPulse::Recall,Input.Origin,Stamps,Batch);
			// Resolve from a snapshot. No order-dependent cascade, no re-stamping.
			TArray<int32,TInlineAllocator<16>> Sources;
			for (int32 i=0;i<Mobs.Num();++i)
			{
				if (Mobs[i].Alive() && Mobs[i].Stamps) { Sources.Add(i); }
			}
			// Evaluate the optional order on the same live snapshot as the
			// return itself. The clear pays once, even across two waves.
			if (Room==2 && bExpress && !bRushPaired && Sources.Num()>=2 &&
				Sources.ContainsByPredicate([this](int32 I){ return Mobs[I].Type==EKind::Rush; }))
			{
				bRushPaired=true;
				++Stats.RushPairs;
			}
			for (int32 I:Sources)
			{
				auto& P=Mobs[I];
				const float Value=Refund(P.Stamps,Batch);
				P.Stamps=0;
				Impact(P,Value,EPulse::Link,P.Center(),Current);
			}
			if (Has(EPerk::NextDoor))
			{
				for (int32 i=0;i<Mobs.Num();++i)
				{
					if (!Mobs[i].Alive()) { continue; }
					int32 Nearby=0;
					for(int32 Other:Sources)
					{
						Nearby+=(i!=Other && FVector::DistSquared2D(Mobs[i].Pos,Mobs[Other].Pos)<=380.*380.);
					}
					if (Nearby) { Impact(Mobs[i],FMath::Min(2,Nearby)*24.f,EPulse::Burst,Mobs[i].Center(),Current); }
				}
			}
			if (Has(EPerk::Receipt) && Insurance<=0)
			{
				Restore(6);
				Insurance=2.5f;
			}
		}
		return true;
	}

	void FSimulation::Fire()
	{
		const FPick Hit=Aim();
		const auto& Data=Tool(Current);
		const bool bHeavy=Has(EPerk::HeavyShot);
		const bool bSeeking=Has(EPerk::SeekingShot);
		const float PrimaryDamage=Data.Base*(bHeavy?1.25f:1.f);
		Count()--;
		++Stats.Fired[int32(Current)];
		const float Carry=LastFire<=Interval()+.010f ? FMath::Clamp(Wait,-1.f/120.f,0.f) : 0.f;
		LastFire=0;
		Wait=Interval()+Carry;
		const FVector Anchor=Input.Hero+FVector(0,0,33);
		const bool bFree=Visible(Anchor,Input.Origin);
		// Never create a pulse on the far side of a solid obstruction.
		const FVector Start=bFree?Input.Origin:(Current==ETool::Tide?Anchor:Hit.Point);
		Event(EPulse::Fire,Start,0,Hit.Mob,EKind::Runner,Hit.Point);
		if (!bFree && Current!=ETool::Tide)
		{
			if (Hit.Mob>=0)
			{
				auto& P=Mobs[Hit.Mob];
				HitDirect(P,Current,Hit.Point,Hit.bCore && Current!=ETool::Tide,PrimaryDamage);
				if (Current==ETool::Gemini) { PushParcel(P,P.Pos-Input.Hero,1.f); }
			}
			else { Crack(Hit.Box,PrimaryDamage,Hit.Point,Current); }
			return;
		}
		FFlight F;
		F.Pos=Start;
		F.Landing=Start;
		F.Damage=PrimaryDamage;
		F.SizeScale=bHeavy?HeavyScale:1.f;
		F.bSeeking=bSeeking && !CanReachBox(Hit);
		if (F.bSeeking && Mobs.IsValidIndex(Hit.Mob))
		{
			F.SeekTarget=Mobs[Hit.Mob].Id;
			F.bSeekCore=Hit.bCore && Current!=ETool::Tide;
		}
		FVector Direction=(Hit.Point-F.Pos).GetSafeNormal();
		if (Direction.IsNearlyZero()) { Direction=Input.Ray; }
		if (Current==ETool::Tide)
		{
			LaunchVortex(F,Hit);
		}
		else if (Current==ETool::Gemini)
		{
			F.Type=EShot::Coin;
			F.bShockwave=Has(EPerk::GeminiShockwave);
			F.SpinSide=Count()==1?1.f:-1.f;
			F.Velocity=Direction*CoinSpeed;
			F.Life=F.Span=1.95f;
		}
		else
		{
			F.Type=EShot::Tag;
			F.bPiercing=Has(EPerk::FalconPierce);
			// Leave a short visible arc before the accelerated shot reaches its target.
			F.Velocity=Direction*(F.bSeeking?7800.f:TagSpeed);
			F.Life=F.Span=.43f;
		}
		const auto Launch=[this](FFlight Shot)
		{
			Shot.Id=++NextId;
			Shot.LaunchAxis=Shot.Velocity.GetSafeNormal();
			if (Shot.Type==EShot::Wave)
			{
				int32 Same=0;
				for (int32 I=Flights.Num()-1;I>=0;--I)
				{
					const FFlight& Other=Flights[I];
					if (Other.Type!=EShot::Wave || Other.bSecondary!=Shot.bSecondary ||
						(Shot.bSecondary && Other.SpinSide!=Shot.SpinSide)) { continue; }
					if (++Same>=(Shot.bSecondary?2:3)) { Flights.RemoveAt(I); break; }
				}
				Stats.VortexShots+=!Shot.bSecondary;
			}
			Flights.Add(Shot);
			Stats.HeavyFlights+=Shot.SizeScale>1.f;
		};
		Launch(F);
		if (Has(EPerk::SplitShot))
		{
			FFlight Side=F;
			Side.bSecondary=true;
			Side.bSeeking=bSeeking;
			Side.bPiercing=Side.bShockwave=Side.bSeekCore=false;
			Side.SeekTarget=Side.Crate=Side.CoreTarget=INDEX_NONE;
			Side.bStorm=false;
			Side.Damage=Data.Base*.35f;
			for (const float Angle:{-SplitAngle,SplitAngle})
			{
				if (Side.Type==EShot::Wave) { Side.SpinSide=Angle<0?-1.f:1.f; }
				Side.Velocity=F.Velocity.RotateAngleAxis(Angle,FVector::UpVector);
				Launch(Side);
				++Stats.SplitFlights;
			}
		}
	}

	void FSimulation::SteerFlight(FFlight& F,float Dt)
	{
		const bool bWave=F.Type==EShot::Wave;
		const double Capture=FMath::Cos(FMath::DegreesToRadians(F.bSecondary && !F.bEcho?10.:(bWave?38.:22.)));
		const double Speed=F.Velocity.Size();
		const FVector Heading=F.Velocity.GetSafeNormal();
		const auto InSight=[this,&F,Heading,Capture,bWave](const FParcel& P,const FVector& Point)
		{
			if (bWave && FVector::DistSquared(Point,F.Landing)>FMath::Square(SweepRange)) { return false; }
			const FVector To=Point-F.Pos;
			return P.Alive() && !F.Crossed(P.Id) &&
				FVector::DotProduct(To,Heading)>0. &&
				FVector::DotProduct((Point-F.Landing).GetSafeNormal(),F.LaunchAxis)>=Capture &&
				Visible(F.Landing,Point) && Visible(F.Pos,Point);
		};
		const FParcel* Target=F.SeekTarget==INDEX_NONE?nullptr:
			Mobs.FindByPredicate([&F](const FParcel& P){return P.Id==F.SeekTarget;});
		if (!Target || !InSight(*Target,F.bSeekCore?Target->Core():Target->Center()))
		{
			Target=nullptr;
			F.bSeekCore=false;
			double BestHeading=-1.;
			for (const FParcel& P:Mobs)
			{
				const FVector Point=P.Center();
				const double Alignment=FVector::DotProduct((Point-F.Pos).GetSafeNormal(),Heading);
				if (Target && (Alignment<BestHeading || (Alignment==BestHeading && P.Id>Target->Id))) { continue; }
				if (FVector::DistSquared(Point,F.Pos)>FMath::Square(1250.) || !InSight(P,Point)) { continue; }
				Target=&P;
				BestHeading=Alignment;
			}
			F.SeekTarget=Target?Target->Id:INDEX_NONE;
		}
		if (!Target) { return; }
		const FVector Point=F.bSeekCore?Target->Core():Target->Center();
		const FVector Offset=Point-F.Pos;
		if (Offset.SizeSquared()>FMath::Square(1250.)) { return; }
		const FVector Direction=Offset.GetSafeNormal();
		const FVector TurnAxis=FVector::CrossProduct(Heading,Direction).GetSafeNormal();
		if (TurnAxis.IsNearlyZero()) { return; }
		const double Angle=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Heading,Direction),-1.,1.)));
		const double TurnSpeed=bWave?280.:(F.Type==EShot::Coin?145.:165.);
		const FVector Turned=Heading.RotateAngleAxis(FMath::Min(Angle,TurnSpeed*Dt),TurnAxis);
		F.Velocity=Turned*Speed;
		F.bTurned=true;
		++Stats.SeekingTurns;
	}

	void FSimulation::LandCoin(const FFlight& F,const FPick& Hit)
	{
		const float SplashRadius=F.bShockwave?420.f:260.f;
		const float SplashDamage=F.bShockwave?48.f:38.f;
		constexpr float PostRadius=500.f;
		Stats.Shockwaves+=F.bShockwave;
		auto& Land=Event(EPulse::Land,Hit.Point,SplashRadius,-1,EKind::Runner,F.Velocity.GetSafeNormal());
		Land.Device=ETool::Gemini;
		SetFlightSource(Land,&F);
		if (F.bShockwave && Mobs.IsValidIndex(Hit.Mob) && Mobs[Hit.Mob].Alive())
		{
			FParcel& Main=Mobs[Hit.Mob];
			Stats.ShockDirectDamage+=FMath::Min(12.f,Main.HP);
			Impact(Main,12.f,EPulse::Burst,Hit.Point,ETool::Gemini,0,false,&F);
		}
		const bool bTwinPost=Hit.Mob>=0 && Has(EPerk::TwinPost);
		FParcel* Neighbour=nullptr;
		double Nearest=DBL_MAX;
		for (int32 i=0;i<Mobs.Num();++i)
		{
			auto& P=Mobs[i];
			if (i==Hit.Mob || !P.Alive()) { continue; }
			const double D=FVector::DistSquared(P.Center(),Hit.Point);
			const bool bSplash=D<FMath::Square(SplashRadius);
			const bool bRecipient=bTwinPost && !P.Stamps && D<=FMath::Square(PostRadius);
			if ((!bSplash && !bRecipient) || !Visible(Hit.Point,P.Center())) { continue; }
			if (bSplash)
			{
				if (F.bShockwave) { Stats.ShockwaveDamage+=FMath::Min(SplashDamage,P.HP); }
				Impact(P,SplashDamage,EPulse::Burst,P.Center(),ETool::Gemini,0,false,&F);
				PushParcel(P,P.Center()-Hit.Point,.32f);
			}
			if (bRecipient && P.Alive() && (!Neighbour || D<Nearest || (D==Nearest && P.Id<Neighbour->Id)))
			{
				Neighbour=&P;
				Nearest=D;
			}
		}
		if (Neighbour) { AddSpecialStamp(*Neighbour,ETool::Gemini,Hit.Point); }
	}

	void FSimulation::AdvanceFlight(FFlight& F,float Dt)
	{
		if (F.Delay>0)
		{
			const float Paused=FMath::Min(F.Delay,Dt);
			F.Delay-=Paused;
			Dt-=Paused;
			if (Dt<=0) { return; }
		}
		if (F.Type==EShot::Wave)
		{
			AdvanceVortex(F,Dt);
			return;
		}
		F.Life-=Dt;
		if (F.Type==EShot::Drop)
		{
			if (F.Life<=0)
			{
				Event(EPulse::Land,F.Landing,DangerRadius,F.Id,F.Sender);
				if (FVector::DistSquared2D(Input.Hero,F.Landing)<FMath::Square(DangerRadius))
				{
					Hurt(F.Damage,F.Sender,F.Pos);
				}
			}
			return;
		}
		if (F.bSeeking && F.Crate==INDEX_NONE) { SteerFlight(F,Dt); }
		const FVector Next=F.Pos+F.Velocity*Dt;
		if (F.Type==EShot::Coin || F.Type==EShot::Tag)
		{
			const bool bCoin=F.Type==EShot::Coin;
			const double Travel=F.Velocity.Size()*Dt;
			const float Radius=bCoin?CoinMotion::BaseRadius*CoinMotion::Scale(float(FVector::Distance(F.Pos,F.Landing)+Travel*.5)):
				(F.SizeScale>1.f?8.f:1.f);
			const float Padding=Radius*F.SizeScale*(F.bSecondary?.62f:1.f);
			const ETool Device=bCoin?ETool::Gemini:ETool::Falcon;
			const float Damage=F.Damage>0?F.Damage:Tool(Device).Base;
			const FVector Heading=F.Velocity.GetSafeNormal();
			const FPick Hit=Intersect(F.Pos,Heading,Travel+1.,Padding);
			if (Hit.Mob>=0 || Hit.Box>=0 || Next.Z<=0)
			{
				if (Hit.Mob>=0)
				{
					auto& P=Mobs[Hit.Mob];
					HitDirect(P,Device,Hit.Point,Hit.bCore,Damage,&F);
					Stats.SeekingHits+=F.bTurned;
					if (bCoin && !F.bSecondary) { PushParcel(P,F.Velocity,1.f); }
					if (F.bPiercing && !bBossDown)
					{
						// Resolve the flash now so R sees both contacts, and never waits
						// on an empty stretch of air after the initial impact.
						F.PiercePoint=Hit.Point;
						F.Touched[F.Contacts++]=P.Id;
						const float RemainingRange=FMath::Max(0.f,float((F.Life+Dt)*F.Velocity.Size()-Hit.Distance));
						const FPick Rear=PierceBehind(F,RemainingRange,Padding);
						if (Rear.Mob>=0)
						{
							++Stats.PierceHits;
							Stats.SeekingHits+=F.bTurned;
							Stats.PierceDamage+=HitDirect(Mobs[Rear.Mob],Device,Rear.Point,Rear.bCore,Damage*.65f,&F);
						}
						else if (Rear.Box>=0) { Crack(Rear.Box,Damage,Rear.Point,Device,&F); }
					}
				}
				else if (Hit.Box>=0) { Crack(Hit.Box,Damage,Hit.Point,Device,&F); }
				F.Life=0;
				if (bCoin && !F.bSecondary) { LandCoin(F,Hit); }
				return;
			}
		}
		else
		{
			for (const FBlock& Wall:Boxes)
			{
				float T=0;
				if (TraceBlock(F.Pos,Next,Wall,8,T))
				{
					Event(EPulse::Miss,F.Pos);
					F.Life=0; return;
				}
			}
			const FVector Offset=Next-Input.Hero;
			if (Offset.SizeSquared2D()<62.*62. && FMath::Abs(Offset.Z)<102)
			{
				Hurt(F.Damage,F.Sender,F.Landing);
				F.Life=0; return;
			}
		}
		F.Pos=Next;
		if (F.Pos.Z<=0 || FMath::Abs(F.Pos.X)>2300 || FMath::Abs(F.Pos.Y)>2100) { F.Life=0; }
	}
}
