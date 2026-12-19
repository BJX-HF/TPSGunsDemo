#include "ShiftRules.h"
#include "ShiftBalance.h"
#include "ShiftCoin.h"

namespace Shift
{
	FVector FSplitPath::Direction(double Distance) const
	{
		return Axis.RotateAngleAxis(Yaw*(1.-FMath::Clamp(Distance/SplitLength,0.,1.)),FVector::UpVector);
	}

	FVector FSplitPath::Point(double Distance) const
	{
		if (Yaw==0.f || Distance<=0.) { return Origin+Axis*Distance; }
		// Integrate the horizontal tangent over the arc. Pitch stays constant,
		// so the vertical component uses the full distance, not the chord.
		const double Arc=FMath::Min(Distance,double(SplitLength));
		const double HalfAngle=FMath::DegreesToRadians(double(Yaw))*.5*Arc/SplitLength;
		FVector Delta=Direction(Arc*.5)*(Arc*FMath::Sin(HalfAngle)/HalfAngle);
		Delta.Z=Axis.Z*Arc;
		return Origin+Delta+Axis*(Distance-Arc);
	}

	void FSimulation::FinishSplit(const FFlight& F,const FVector& End)
	{
		if (!F.bBounced && F.SplitPath.Length>0.f)
		{
			CompletedSplits.Add({F.Id,F.Type,F.bSecondary,F.SizeScale,F.SplitPath,End,F.bTurned});
		}
	}

	static void SetFlightSource(FFeedback& Event,const FFlight* Flight)
	{
		if (!Flight) { return; }
		Event.FlightId=Flight->Id;
		Event.bSecondary=Flight->bSecondary;
	}

	void FSimulation::Impact(FParcel& To,float Amount,EPulse Type,const FVector& Where,ETool Device,
		const FFlight* Flight,const FVector* Origin,bool bTick,EPerkSource PerkSource,int32 EffectId,ELink Link,ESupply Supply)
	{
		if (!To.Alive() || Amount<=0) { return; }
		const float Applied=AppliedDamage(To,Amount);
		Stats.Damage+=Applied;
		if (Link==ELink::Fork) { ++Stats.ForkHits; Stats.ForkDamage+=Applied; }
		if (Link==ELink::Splash) { ++Stats.SplashHits; Stats.SplashDamage+=Applied; }
		if (To.Type==EKind::Boss)
		{
			Stats.BossDamage+=Applied;
			if (Type==EPulse::Core) { ++Stats.BossCoreHits; Stats.BossCoreDamage+=Applied; }
		}
#if !UE_BUILD_SHIPPING
		if (GM.bActive) { GM.Damage+=Applied; }
		if (!GM.bActive || !GM.bInfinite)
#endif
		{
			To.HP=FMath::Max(0.f,To.HP-Amount);
		}
		// Ticks should neither restart the hit animation nor cut short another impact.
		const bool bQuiet=bTick || PerkSource==EPerkSource::Trail;
		To.Flash=bQuiet?FMath::Max(To.Flash,.022f):.082f;
		if (!bQuiet) { To.SinceHit=0; }
		// Resolve feedback from the flight that actually made contact.
		auto& Hit=Event(Type,Where,Amount,To.Id,To.Type,To.Center());
		Hit.Device=Device;
		Hit.Supply=Supply;
		Hit.bVortexTick=bTick;
		Hit.PerkSource=PerkSource;
		Hit.EffectId=EffectId;
		Hit.Link=Link;
		SetFlightSource(Hit,Flight);
		if (Origin)
		{
			Hit.bArc=PerkSource==EPerkSource::None && Flight!=nullptr;
			Hit.bDeathBurst=PerkSource==EPerkSource::None && !Flight && Supply==ESupply::None;
			Hit.End=*Origin;
		}
		else if (Type!=EPulse::Burst && Flight && (Flight->Pierced() || Flight->bBounced))
		{
			Hit.bPierced=Flight->Pierced();
			Hit.bBounced=Flight->bBounced;
			Hit.End=Flight->PiercePoint;
		}
		const bool bDirect=Type==EPulse::Hit || Type==EPulse::Core;
		// An unowned, unlinked burst with no projectile or origin is crate damage.
		const bool bCanLeech=Supply==ESupply::None && PerkSource!=EPerkSource::Thorns &&
			(bDirect || Flight || Origin || PerkSource!=EPerkSource::None);
		OnDamageDealt(To,Applied,bCanLeech,bDirect && !bTick);
		if (To.Alive()) { return; }
		const bool bBoss=To.Type==EKind::Boss;
		if (bExpress && Room==2 && Wave==0 && To.Type==EKind::Rush && Stats.Kills==RoomStartKills)
		{
			bRushFirst=true;
			++Stats.RushFirsts;
		}
		Stats.Score+=bBoss ? 2000 : 100;
		++Stats.Kills;
		Stats.BossKills+=bBoss;
		if (bBoss)
		{
			bBossDown=!InGM();
			// The lethal shot or a support tick can run after an older boss flight
			// has already stepped. Expire it before this frame's removal pass.
			for (FFlight& F:Flights)
			{
				if (!F.PlayerCast() && F.Sender==EKind::Boss && (!InGM() || F.SenderId==To.Id)) { F.Life=0; }
			}
		}
		auto& Kill=Event(EPulse::Kill,To.Center(),bBoss?2.8f:1.f,To.Id,To.Type);
		Kill.Device=Device;
		Kill.Supply=Supply;
		Kill.PerkSource=PerkSource;
		Kill.EffectId=EffectId;
		Kill.Link=Link;
		OnDefeatEnemy(To);
		if (Supply==ESupply::None && Link==ELink::None && PerkSource==EPerkSource::None && (!Origin || Flight) && Has(EPerk::DeathBurst))
		{
			BurstFrom(To,Device);
		}
	}

	void FSimulation::BurstFrom(const FParcel& From,ETool Device)
	{
		const FVector Center=From.Center();
		const float Amount=60.f*Rank(EPerk::DeathBurst);
		++Stats.Explosions;
		Event(EPulse::Explosion,Center,300.f,From.Id,From.Type).Device=Device;
		for (FParcel& P:Mobs)
		{
			if (!P.Alive() || FVector::DistSquared(P.Center(),Center)>300.*300. || !Visible(Center,P.Center())) { continue; }
			++Stats.BurstHits;
			Stats.BurstDamage+=AppliedDamage(P,Amount);
			Impact(P,Amount,EPulse::Burst,P.Center(),Device,nullptr,&Center);
		}
	}

	void FSimulation::ArcFrom(const FParcel& From,ETool Device,const FFlight& Flight)
	{
		FVector Center=From.Center();
		TArray<int32,TInlineAllocator<MaxArcs+1>> Visited;
		Visited.Add(From.Id);
		const int32 Jumps=ArcCount();
		const float Amount=Tool(Device).Base*Balance::ArcScale;
		for (int32 Jump=0;Jump<Jumps;++Jump)
		{
			FParcel* Target=nullptr;
			double Best=FMath::Square(double(ArcRange));
			for (FParcel& P:Mobs)
			{
				if (!P.Alive() || Visited.Contains(P.Id)) { continue; }
				const double D=FVector::DistSquared(Center,P.Center());
				if (D>Best || (D==Best && Target && Target->Id<P.Id) || !Visible(Center,P.Center())) { continue; }
				Target=&P;
				Best=D;
			}
			if (!Target) { break; }
			Visited.Add(Target->Id);
			++Stats.ArcHits;
			Stats.ArcDamage+=AppliedDamage(*Target,Amount);
			const FVector Contact=Target->Center();
			Impact(*Target,Amount,EPulse::Burst,Contact,Device,&Flight,&Center);
			Center=Contact;
		}
		// Resolve the normal chain first. A side arc cannot take away a full jump.
		FinishLinks(From.Center(),Center,Device,EPerkSource::None,INDEX_NONE,Amount,Visited,&Flight);
	}

	float FSimulation::HitDirect(FParcel& To,ETool Which,const FVector& At,bool bCore,float Damage,const FFlight* Flight,bool bTick)
	{
		if (!To.Alive()) { return 0.f; }
		const bool bSide=Flight && Flight->bSecondary;
		const float HitAmount=Direct(Damage,To,bCore && !bSide);
		const float Applied=AppliedDamage(To,HitAmount);
		if (bSide)
		{
			++Stats.SecondaryHits;
			Impact(To,HitAmount,EPulse::Hit,At,Which,Flight,nullptr,bTick);
			Stats.SecondaryDamage+=Applied;
			return Applied;
		}
		Stats.Hits[int32(Which)]++;
		Stats.Criticals+=bCore;
		Impact(To,HitAmount,bCore?EPulse::Core:EPulse::Hit,At,Which,Flight,nullptr,bTick);
		if (bCore && Flight && !Flight->bBounced && !Flight->Pierced() && !bTick && Has(EPerk::Thunder))
		{
			ThunderAt(To,At,*Flight);
		}
		if (Flight && !Flight->bBounced && !Flight->Pierced() && !bTick && Has(EPerk::Arc)) { ArcFrom(To,Which,*Flight); }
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

	void FSimulation::Hurt(float Amount,EKind Source,const FVector& Where,int32 InstigatorId)
	{
		if (Input.bDodging || Protection>0 || State!=EState::Fight || HP<=0 || !Remaining()) { return; }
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
		if (Room<2) { Stats.EarlySources[Room][int32(Source)]+=Applied; }
		if (Room==0)
		{
			const int32 Phase=Wave>0?2:Stats.OpeningCard==INDEX_NONE?0:1;
			++Stats.OpeningHurt[Phase];
			Stats.OpeningDamage[Phase]+=Applied;
		}
		if (Source==EKind::Whale && Room<UE_ARRAY_COUNT(Stats.WhaleDamage)) { Stats.WhaleDamage[Room]+=Applied; }
		Stats.DamageTaken+=Applied;
		const float Used=FMath::Min(Shield,Loss);
#if !UE_BUILD_SHIPPING
		if (GM.bActive) { GM.GrantedShield=FMath::Max(0.f,GM.GrantedShield-Used); }
#endif
		Shield-=Used;
		HP=FMath::Max(0.f,HP-(Loss-Used));
		Protection=.62f;
		LastSource=Where;
		LastHurt=Source;
		++Stats.Hurt;
		Event(EPulse::Hurt,Where,Loss,-1,Source);
		ReflectDamage(InstigatorId,Applied);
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
		if (IsTactical(B.Supply) && (!Flight || !Flight->PlayerCast())) { return; }
		B.Health=IsTactical(B.Supply)?0.f:FMath::Max(0.f,B.Health-Amount);
		auto& Hit=Event(EPulse::BoxHit,Where,Amount,Box);
		Hit.Device=Device;
		Hit.Supply=B.Supply;
		SetFlightSource(Hit,Flight);
		if (B.Active()) { return; }
		if (IsTactical(B.Supply)) { TriggerSupply(Box,Device); return; }
		if (B.Supply!=ESupply::None) { CollectSupply(Box,Device); return; }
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

	bool FSimulation::InTransit() const
	{
		return Flights.ContainsByPredicate([](const FFlight& F)
		{
			return F.Life>0 && F.PlayerCast() && !F.bSecondary && !F.bStationary;
		});
	}

	bool FSimulation::Reload(bool Automatic)
	{
		if (!Playing() || Full() || Refill>0 || SwitchDelay>0 || (!Count() && Wait>0)) { return false; }
		if (Automatic && Count()>0) { return false; }
		Refill=RefillSpan=RefillTime();
		LastFilled=100;
		return true;
	}

	void FSimulation::Fire()
	{
		const FPick Hit=Aim();
		const auto& Data=Tool(Current);
		const bool bSeeking=Has(EPerk::SeekingShot);
		const bool bCore=bSeeking?Hit.bAimedCore:Hit.bCore;
		const float PrimaryDamage=Data.Base*BulletScale();
		const bool bRight=Current==ETool::Gemini && RightCoin();
		Count()--;
		++Stats.Fired[int32(Current)];
		const float Carry=LastFire<=Interval()+.010f ? FMath::Clamp(Wait,-MaxStepSeconds,0.f) : 0.f;
		if (Has(EPerk::Frenzy)) { FrenzyShots=FMath::Min(FrenzyCount()+1,4); }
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
				if (Current==ETool::Gemini)
				{
					// The obstructed hand may still touch an enemy on the near side.
					// Resolve that single contact here, without spawning coins beyond cover.
					FFlight Contact;
					Contact.Id=++NextId;
					Contact.Type=EShot::Coin;
					Contact.SizeScale=ProjectileScale();
					Contact.Velocity=(Input.Origin-Anchor).GetSafeNormal()*CoinSpeed;
					HitDirect(P,Current,Hit.Point,bCore,PrimaryDamage,&Contact);
					PushParcel(P,P.Pos-Input.Hero,1.f);
					LandCoin(Contact,Hit);
				}
				else { HitDirect(P,Current,Hit.Point,bCore,PrimaryDamage); }
			}
			else if (Boxes.IsValidIndex(Hit.Box) && IsTactical(Boxes[Hit.Box].Supply))
			{
				// Aim traced the blocked arm segment. This direct contact is on
				// the near face, with no flight allowed to start beyond the box.
				FFlight Contact;
				Contact.Id=++NextId;
				Contact.Type=Current==ETool::Gemini?EShot::Coin:EShot::Shot;
				Crack(Hit.Box,PrimaryDamage,Hit.Point,Current,&Contact);
			}
			else { Crack(Hit.Box,PrimaryDamage,Hit.Point,Current); }
			return;
		}
		FFlight F;
		F.Pos=Start;
		F.Landing=Start;
		F.Damage=PrimaryDamage;
		F.SizeScale=ProjectileScale();
		F.PierceLeft=FMath::Min(MaxChain,Rank(EPerk::Pierce));
		F.BounceLeft=FMath::Min(MaxChain,Rank(EPerk::Bounce));
		F.bPiercing=F.PierceLeft>0;
		F.bBounce=F.BounceLeft>0;
		F.bSeeking=bSeeking && !CanReachBox(Hit);
		if (Mobs.IsValidIndex(Hit.Mob))
		{
			if (F.bSeeking) { F.SeekTarget=Mobs[Hit.Mob].Id; }
			if (bCore) { F.CoreTarget=Mobs[Hit.Mob].Id; }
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
			F.SpinSide=bRight?-1.f:1.f;
			F.Velocity=Direction*CoinSpeed;
			F.Life=F.Span=1.95f;
		}
		else
		{
			F.Type=EShot::Shot;
			// Leave a short visible arc before the accelerated shot reaches its target.
			F.Velocity=Direction*(F.bSeeking?7800.f:ShotSpeed);
			F.Life=F.Span=.43f;
		}
		const int32 SideCount=SplitCount();
		// Always rotate from the unmodified aim ray, never from the offset primary.
		const auto Launch=[this,SideCount](FFlight Shot)
		{
			const float Yaw=SplitYaw(Shot.SplitSlot,SideCount);
			Shot.SplitPath={Shot.Pos,Shot.Velocity.GetSafeNormal(),Yaw};
			if (Yaw!=0.f) { Shot.Velocity=Shot.SplitPath.Direction(0.)*Shot.Velocity.Size(); }
			if (Shot.Type==EShot::Wave && Yaw!=0.f) { Shot.SpinSide=Yaw<0?-1.f:1.f; }
			Shot.Id=++NextId;
			Shot.LaunchAxis=Shot.Velocity.GetSafeNormal();
			if (Shot.Type==EShot::Wave)
			{
				int32 Same=0;
				for (int32 I=Flights.Num()-1;I>=0;--I)
				{
					const FFlight& Other=Flights[I];
					if (Other.Type!=EShot::Wave || Other.bSecondary!=Shot.bSecondary ||
						(Shot.bSecondary && Other.SplitSlot!=Shot.SplitSlot)) { continue; }
					if (++Same>=(Shot.bSecondary?2:3)) { Flights.RemoveAt(I); break; }
				}
				Stats.VortexShots+=!Shot.bSecondary;
			}
			Flights.Add(Shot);
			Stats.HeavyFlights+=Shot.SizeScale>1.f;
		};
		Launch(F);
		for (int32 Slot=0;Slot<SideCount;++Slot)
		{
			FFlight Side=F;
			Side.bSecondary=true;
			Side.SplitSlot=Slot;
			// Preserve the aimed weak point, but acquire independently along this ray.
			Side.bPiercing=Side.bBounce=false;
			Side.PierceLeft=Side.BounceLeft=0;
			Side.SeekTarget=Side.Crate=INDEX_NONE;
			Side.Damage=Data.Base*SplitDamageScale*BulletScale();
			Launch(Side);
			++Stats.SplitFlights;
		}
	}

	TOptional<FVector> FSimulation::SteerFlight(FFlight& F,float Dt,int32* Turns) const
	{
		const bool bWave=F.Type==EShot::Wave;
		if (F.bBounced || F.Contacts>0) { return {}; }
		const double Capture=FMath::Cos(FMath::DegreesToRadians(bWave?38.:22.));
		const double Speed=F.Velocity.Size();
		const FVector Heading=F.Velocity.GetSafeNormal();
		const auto InSight=[this,&F,Heading,Capture,bWave](const FParcel& P,const FVector& Point)
		{
			if (bWave && FVector::DistSquared(P.Center(),F.Landing)>FMath::Square(SweepRange)) { return false; }
			const FVector To=Point-F.Pos;
			return P.Alive() && !F.Crossed(P.Id) &&
				FVector::DotProduct(To,Heading)>0. &&
				FVector::DotProduct((Point-F.Landing).GetSafeNormal(),F.LaunchAxis)>=Capture &&
				Visible(F.Landing,Point) && Visible(F.Pos,Point);
		};
		const auto CanFollowCore=[&F,&InSight](const FParcel& P)
		{
			return P.Id==F.CoreTarget && FVector::DotProduct(P.Heading(),(F.Pos-P.Center()).GetSafeNormal())>.04 &&
				InSight(P,P.Core());
		};
		const FParcel* Target=F.SeekTarget==INDEX_NONE?nullptr:
			Mobs.FindByPredicate([&F](const FParcel& P){return P.Id==F.SeekTarget;});
		F.bSeekCore=Target && CanFollowCore(*Target);
		if (!Target || (!F.bSeekCore && !InSight(*Target,Target->Center())))
		{
			Target=nullptr;
			double BestHeading=-1.;
			for (const FParcel& P:Mobs)
			{
				const bool bCore=CanFollowCore(P);
				const FVector Point=bCore?P.Core():P.Center();
				const double Alignment=FVector::DotProduct((Point-F.Pos).GetSafeNormal(),Heading);
				if (Target && (Alignment<BestHeading || (Alignment==BestHeading && P.Id>Target->Id))) { continue; }
				if (FVector::DistSquared(Point,F.Pos)>FMath::Square(1250.) || (!bCore && !InSight(P,Point))) { continue; }
				Target=&P;
				F.bSeekCore=bCore;
				BestHeading=Alignment;
			}
			F.SeekTarget=Target?Target->Id:INDEX_NONE;
		}
		if (!Target) { return {}; }
		const FVector Point=F.bSeekCore?Target->Core():Target->Center();
		const FVector Offset=Point-F.Pos;
		if (Offset.SizeSquared()>FMath::Square(1250.)) { return {}; }
		// Even a lock straight ahead ends the fan. Losing it keeps the last tangent.
		F.SplitPath.bCaptured=true;
		const FVector Direction=Offset.GetSafeNormal();
		const FVector TurnAxis=FVector::CrossProduct(Heading,Direction).GetSafeNormal();
		if (TurnAxis.IsNearlyZero()) { return Point; }
		const double Angle=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Heading,Direction),-1.,1.)));
		const double TurnSpeed=bWave?280.:(F.Type==EShot::Coin?145.:165.);
		const FVector Turned=Heading.RotateAngleAxis(FMath::Min(Angle,TurnSpeed*Dt),TurnAxis);
		F.Velocity=Turned*Speed;
		F.bTurned=true;
		if (Turns) { ++*Turns; }
		return Point;
	}

	void FSimulation::LandCoin(FFlight& F,const FPick& Hit)
	{
		const float SplashRadius=GeminiSplashRadius(F.SizeScale);
		auto& Land=Event(EPulse::Land,Hit.Point,SplashRadius,-1,EKind::Runner,F.Velocity.GetSafeNormal());
		Land.Device=ETool::Gemini;
		SetFlightSource(Land,&F);
		for (int32 I=0;I<Mobs.Num();++I)
		{
			FParcel& P=Mobs[I];
			if (I==Hit.Mob || !P.Alive() || FVector::DistSquared(P.Center(),Hit.Point)>=FMath::Square(SplashRadius) ||
				!Visible(Hit.Point,P.Center())) { continue; }
			Impact(P,38.f*BulletScale(),EPulse::Burst,P.Center(),ETool::Gemini,&F);
			PushParcel(P,P.Center()-Hit.Point,.32f);
		}
	}

	// A shot owns one finite list of distinct direct targets, including its original target.
	// Exhaust forward penetration first. A deflection spends the next bounce, never a new chain.
	bool FSimulation::AimBounce(FFlight& F,const FVector& From,const FVector& Center) const
	{
		if (F.BounceLeft<=0) { return false; }
		const FParcel* Next=nullptr;
		double Best=600.*600.;
		for (const FParcel& Candidate:Mobs)
		{
			if (!Candidate.Alive() || F.Crossed(Candidate.Id)) { continue; }
			const double D=FVector::DistSquared(Center,Candidate.Center());
			if (D>Best || (D==Best && Next && Candidate.Id>Next->Id) || !Visible(From,Candidate.Center())) { continue; }
			Next=&Candidate;
			Best=D;
		}
		if (!Next) { return false; }
		const FVector Delta=Next->Center()-From;
		if (Delta.IsNearlyZero()) { return false; }
		--F.BounceLeft;
		F.bBounced=true;
		F.SplitPath.bCaptured=true;
		F.bSeeking=F.bSeekCore=false;
		F.SeekTarget=INDEX_NONE;
		F.PiercePoint=F.Pos=F.Landing=From;
		F.SpinSide*=-1.f;
		F.LaunchAxis=Delta.GetSafeNormal();
		const float Speed=F.Type==EShot::Coin?CoinSpeed:F.Type==EShot::Wave?VortexSpeed:ShotSpeed;
		F.Velocity=F.LaunchAxis*Speed;
		F.Damage*=BounceScale;
		F.Life=F.Span=float(Delta.Size())/Speed;
		return true;
	}

	void FSimulation::TouchChain(FFlight& F,FParcel& P,const FVector& Where,ETool Device,bool bCore)
	{
		const float Applied=HitDirect(P,Device,Where,bCore,F.Damage,&F);
		if (F.bBounced) { ++Stats.BounceHits; Stats.BounceDamage+=Applied; }
		else { ++Stats.PierceHits; Stats.PierceDamage+=Applied; }
		if (Device==ETool::Tide)
		{
			++Stats.VortexHits;
			Stats.VortexDamage+=Applied;
			if (P.Alive() && P.Type!=EKind::Boss) { P.SlowLeft=.34f; ++Stats.SlowHits; }
		}
		if (Device==ETool::Gemini) { PushParcel(P,F.Velocity,1.f); }
	}

	void FSimulation::ContinueShot(FFlight& F,const FPick& Hit,FShotRadii Radii,float Remaining)
	{
		if (F.bSecondary || (!F.bPiercing && !F.bBounce) || !Mobs.IsValidIndex(Hit.Mob)) { return; }
		const ETool Device=F.Type==EShot::Coin?ETool::Gemini:F.Type==EShot::Wave?ETool::Tide:ETool::Falcon;
		F.PiercePoint=Hit.Point;
		int32 Last=Hit.Mob;
		F.Touched[F.Contacts++]=Mobs[Last].Id;
		while (F.PierceLeft>0 && Remaining>0.f)
		{
			const FPick Rear=PierceBehind(F,Remaining,Radii);
			if (!Mobs.IsValidIndex(Rear.Mob))
			{
				if (Rear.Box>=0) { Crack(Rear.Box,F.Damage*PierceScale,Rear.Point,Device,&F); }
				break;
			}
			--F.PierceLeft;
			F.Damage*=PierceScale;
			Last=Rear.Mob;
			TouchChain(F,Mobs[Last],Rear.Point,Device,Rear.bCore);
			F.Touched[F.Contacts++]=Mobs[Last].Id;
			F.PiercePoint=Rear.Point;
			Remaining-=Rear.Distance;
		}
		F.PierceLeft=0;
		F.bSeeking=F.bSeekCore=false;
		F.SeekTarget=INDEX_NONE;
		// Coins and pellets must physically fly to the next target. A vortex sends
		// a single visible ray per link so its eye can stay where it first touched.
		while (AimBounce(F,F.PiercePoint,Mobs[Last].Center()))
		{
			if (Device!=ETool::Tide) { return; }
			const FPick Hop=Intersect(F.Pos,F.LaunchAxis,F.Span*VortexSpeed+1.f,Radii,false,&F);
			if (!Mobs.IsValidIndex(Hop.Mob)) { break; }
			Last=Hop.Mob;
			TouchChain(F,Mobs[Last],Hop.Point,Device,false);
			F.Touched[F.Contacts++]=Mobs[Last].Id;
			F.PiercePoint=Hop.Point;
		}
	}

	void FSimulation::VortexLinks(FFlight& F,FParcel& First)
	{
		FFlight Ray=F;
		// Do not copy the large area radius into a wall test for a narrow water jet.
		if (Ray.Velocity.IsNearlyZero()) { Ray.Velocity=F.LaunchAxis*VortexSpeed; }
		FPick Start;
		Start.Mob=int32(&First-Mobs.GetData());
		Start.Point=First.Center();
		ContinueShot(Ray,Start,{1.f,1.f},SweepRange);
		// The jet and the eye belong to the same cast. A linked victim inside
		// the eye must wait for the normal tick instead of taking two impacts.
		for (int32 I=1;I<Ray.Contacts;++I)
		{
			F.VortexContacts.Add({Ray.Touched[I],Age+VortexPeriod});
		}
	}

	void FSimulation::AdvanceFlight(FFlight& F,float Dt)
	{
		// A link can retire a later entry during this same iteration. Keep its slot
		// stable until the normal end-of-step removal.
		if (!F.PlayerCast() && F.Life<=0.f) { return; }
		if (F.Delay>0)
		{
			const float Paused=FMath::Min(F.Delay,Dt);
			F.Delay-=Paused;
			Dt-=Paused;
			if (F.Delay<=0 && F.bFollowup)
			{
				auto& Released=Event(EPulse::Bee,F.Pos,0,F.SenderId,F.Sender);
				Released.BossMove=F.BossMove;
				Released.bFollowup=true;
			}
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
				auto& Landing=Event(EPulse::Land,F.Landing,DangerRadius,F.Id,F.Sender,F.LaunchAxis);
				Landing.BossMove=F.BossMove;
				if (FVector::DistSquared2D(Input.Hero,F.Landing)<FMath::Square(DangerRadius))
				{
					Hurt(F.Damage,F.Sender,F.Pos,F.SenderId);
				}
			}
			return;
		}
		if (F.bSeeking && F.Crate==INDEX_NONE) { SteerFlight(F,Dt,&Stats.SeekingTurns); }
		FVector Next=F.Pos+F.Velocity*Dt;
		if (F.Type==EShot::Coin || F.Type==EShot::Shot)
		{
			const bool bCoin=F.Type==EShot::Coin;
			const double Speed=F.Velocity.Size();
			const double Travel=Speed*Dt;
			// One fast pellet can cover 137.5 cm per simulation step. Sweep short
			// chords along the arc, then a single segment along the parallel tail.
			double Walked=0.;
			FShotRadii Radii;
			FPick Hit;
			while (Travel-Walked>UE_SMALL_NUMBER)
			{
				FSplitPath& Path=F.SplitPath;
				const bool bCurve=Path.Active();
				const double Step=bCurve?FMath::Min(15.,Travel-Walked):Travel-Walked;
				Next=bCurve?Path.Point(Path.Length+Step):F.Pos+F.Velocity.GetSafeNormal()*Step;
				const FVector Chord=Next-F.Pos;
				const double Length=Chord.Size();
				// Containers see the original projectile, including a coin's natural
				// expansion and a side shot's narrower rim. Enemies and supply
				// crates still see the enlarged projectile.
				const float Natural=bCoin?CoinMotion::BaseRadius*CoinMotion::Scale(
					float(FVector::Distance(F.Pos,F.Landing)+Step*.5)):1.f;
				const float Side=F.bSecondary?.62f:1.f;
				Radii.Cargo=Natural*Side;
				Radii.Target=(!bCoin && F.SizeScale>1.f?8.f:Natural)*F.SizeScale*Side;
				Hit=Intersect(F.Pos,Chord.GetSafeNormal(),Length+(bCurve?.0001:1.),Radii,false,&F);
				const bool bStop=Hit.Mob>=0 || Hit.Box>=0 || Next.Z<=0;
				const double Used=bStop && Length>0.?Step*FMath::Min(1.,Hit.Distance/Length):Step;
				if (bCurve)
				{
					Path.Length=FMath::Min(SplitLength,float(Path.Length+Used));
					F.Velocity=Path.Direction(Path.Length)*Speed;
				}
				Walked+=Used;
				if (bStop) { break; }
				F.Pos=Next;
			}
			const ETool Device=bCoin?ETool::Gemini:ETool::Falcon;
			const float Damage=F.Damage>0?F.Damage:Tool(Device).Base;
			if (Hit.Mob>=0 || Hit.Box>=0 || Next.Z<=0)
			{
				const float Remaining=FMath::Max(0.f,float((F.Life+Dt)*Speed-Walked));
				FinishSplit(F,Hit.Point);
				F.Life=0;
				if (Hit.Mob>=0)
				{
					auto& P=Mobs[Hit.Mob];
					if (F.bBounced) { TouchChain(F,P,Hit.Point,Device,false); }
					else
					{
						HitDirect(P,Device,Hit.Point,Hit.bCore,Damage,&F);
						Stats.SeekingHits+=F.bTurned;
						if (bCoin && !F.bSecondary) { PushParcel(P,F.Velocity,1.f); }
					}
				}
				else if (Hit.Box>=0) { Crack(Hit.Box,Damage,Hit.Point,Device,&F); }
				if (bCoin && !F.bSecondary && !F.bBounced) { LandCoin(F,Hit); }
				ContinueShot(F,Hit,Radii,Remaining);
				return;
			}
		}
		else
		{
			const auto Contact=[this,&F](const FVector& Point)
			{
				if (F.BossMove==EBossMove::None) { return; }
				auto& Touch=Event(EPulse::BossContact,Point,0.f,F.Id,F.Sender,F.Velocity.GetSafeNormal());
				Touch.BossMove=F.BossMove;
				Touch.bFollowup=F.bFollowup;
			};
			for (const FBlock& Wall:Boxes)
			{
				float T=0;
				if (TraceBlock(F.Pos,Next,Wall,8,T))
				{
					if (F.BossMove!=EBossMove::None) { Contact(F.Pos+F.Velocity.GetSafeNormal()*T); }
					else { Event(EPulse::Miss,F.Pos); }
					F.Life=0; return;
				}
			}
			const FVector Offset=Next-Input.Hero;
			if (Offset.SizeSquared2D()<62.*62. && FMath::Abs(Offset.Z)<102)
			{
				Contact(Next);
				Hurt(F.Damage,F.Sender,F.Landing,F.SenderId);
				F.Life=0; return;
			}
			if (Next.Z<=0) { Contact(Next); }
		}
		F.Pos=Next;
		if (F.Pos.Z<=0 || FMath::Abs(F.Pos.X)>2300 || FMath::Abs(F.Pos.Y)>2100) { F.Life=0; }
		if (F.Life<=0.f) { FinishSplit(F,F.Pos); }
	}
}
