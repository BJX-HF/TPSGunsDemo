#include "ShiftRules.h"
#include "ShiftCoin.h"
#include "ShiftBalance.h"

namespace Shift
{
	static constexpr double HeroSpacingSq=110.*110.;

	void FSimulation::PushParcel(FParcel& P,const FVector& Direction,float Strength)
	{
#if !UE_BUILD_SHIPPING
		if (GM.bActive && GM.bFrozen) { return; }
#endif
		// A dash follows a locked warning line. Do not teleport the actor off
		// that line for one frame, then snap back to its previous trajectory.
		if (!P.Alive() || P.Type==EKind::Boss || P.Act==EAct::Lunge) { return; }
		if (P.Act==EAct::Tell && P.IsCharger()) { return; }
		float Distance=96.f;
		switch (P.Type)
		{
			case EKind::Runner: Distance=115.f; break;
			case EKind::Rush: Distance=78.f; break;
			case EKind::Whale: Distance=55.f; break;
			case EKind::Crab: Distance=32.f; break;
			case EKind::Ram: Distance=46.f; break;
			default: break;
		}
		const FVector Vector=Direction.GetSafeNormal2D();
		if (Vector.IsNearlyZero()) { return; }
		P.CoinPush=Vector*Distance*Strength;
		P.PushLeft=CoinMotion::PushTime;
		P.Repath=0;
	}

	void FSimulation::SlideParcel(FParcel& P,float Dt)
	{
		const float Was=P.PushLeft/CoinMotion::PushTime;
		P.PushLeft=FMath::Max(0.f,P.PushLeft-Dt);
		const float Now=P.PushLeft/CoinMotion::PushTime;
		const FVector Step=P.CoinPush*(Was*Was-Now*Now);
		const float Pad=Kind(P.Type).Radius*.83f;
		// Test the same shape and bounds as navigation. Only move as far as
		// the last free position, even when a crate sits just behind a target.
		if (Passable(P.Pos+Step,Pad,Boxes)) { P.Pos+=Step; return; }
		float Lo=0,Hi=1;
		for (int I=0;I<7;++I)
		{
			const float Mid=(Lo+Hi)*.5f;
			if (Passable(P.Pos+Step*Mid,Pad,Boxes)) { Lo=Mid; }
			else { Hi=Mid; }
		}
		P.Pos+=Step*Lo;
		P.PushLeft=0;
	}

	void FSimulation::MoveMob(FParcel& P,const FVector& Desired,float Dt)
	{
		const auto& Data=Kind(P.Type);
		const float Pad=Data.Radius*.83f;
		FVector Step=Desired.GetClampedToMaxSize2D(1.f);
		Step.Z=0;
		Step*=P.Pace;
		for (const auto& Other:Mobs)
		{
			if (Other.Id==P.Id || !Other.Alive() || P.SlipLeft>0) { continue; }
			const float Personal=(Data.Radius+Kind(Other.Type).Radius)*1.09f;
			const FVector Delta=P.Pos-Other.Pos;
			const float Distance=float(Delta.Size2D());
			if (Distance<Personal)
			{
				Step+=Delta.GetSafeNormal2D()*(Personal-Distance)*6;
			}
		}
		if (Desired.IsNearlyZero() && FVector::DistSquared2D(P.Pos,Input.Hero)<HeroSpacingSq)
		{
			Step+=(P.Pos-Input.Hero).GetSafeNormal2D()*140;
		}
		const FVector Delta=Step*Dt;
		const FVector TestX=P.Pos+FVector(Delta.X,0,0);
		if (Passable(TestX,Pad,Boxes)) { P.Pos=TestX; }
		else { P.Repath=0; }
		const FVector TestY=P.Pos+FVector(0,Delta.Y,0);
		if (Passable(TestY,Pad,Boxes)) { P.Pos=TestY; }
		else { P.Repath=0; }
	}

	void FSimulation::UpdateMob(FParcel& P,float Dt)
	{
		P.SinceHit+=Dt;
		P.Flash=FMath::Max(0.f,P.Flash-Dt);
#if !UE_BUILD_SHIPPING
		if (GM.bActive && GM.bFrozen) { return; }
#endif
		if (P.FrozenLeft>0)
		{
			P.FrozenLeft-=Dt;
			if (P.FrozenLeft>.00001f) { return; }
			P.FrozenLeft=0;
			P.FrostImmunity=3.f;
			// Resume a locked lane from the actual stop. An attack which already
			// made contact must not be rearmed by its thaw.
			if (P.Act==EAct::Lunge)
			{
				P.Hop=0;
				if (P.bHitPlayer)
				{
					++P.Shots;
					P.Action(EAct::Rest,P.Type==EKind::Crab?1.22f:.46f);
					P.Ready=Balance::Cooldown[int32(P.Type)];
					return;
				}
				P.Origin=P.Pos;
				P.Action(EAct::Tell,.35f);
			}
			if (P.Act==EAct::Tell)
			{
				P.Timer=FMath::Max(.35f,P.Timer);
				Event(EPulse::Telegraph,P.Center(),P.Timer,P.Id,P.Type,P.Target);
			}
			return;
		}
		P.FrostImmunity=FMath::Max(0.f,P.FrostImmunity-Dt);
		P.Age+=Dt;
		const float MovementRate=P.SlowLeft>0?.6f:1.f;
		P.SlowLeft=FMath::Max(0.f,P.SlowLeft-Dt);
		P.Timer-=P.Act==EAct::Lunge?Dt*MovementRate:Dt;
		P.Ready-=Dt;
		P.Repath-=Dt;
		P.SlipLeft=FMath::Max(0.f,P.SlipLeft-Dt);
		// Timers and ranged tells keep advancing during displacement.
		const bool bSliding=P.PushLeft>0;
		if (bSliding) { SlideParcel(P,Dt); }
		const FType& Data=Kind(P.Type);
		const bool bBoss=P.Type==EKind::Boss, bCrab=P.Type==EKind::Crab;
		const bool bRunner=P.Type==EKind::Runner, bWhale=P.Type==EKind::Whale;
		const bool bRam=P.Type==EKind::Ram, bSkater=P.Type==EKind::Skater;
		const bool bBee=P.Type==EKind::Bee || P.Type==EKind::Rush || P.Type==EKind::Fork;
		const bool bDrop=P.IsDropAttack();
		const int32 K=int32(P.Type);
		const FVector Delta=Input.Hero-P.Pos;
		const float D=Delta.Size2D();
		const FVector Normal=Delta.GetSafeNormal2D();
		if (P.Act==EAct::Arrive || P.Act==EAct::Rest)
		{
			if (P.Timer<=0) { P.Action(EAct::Chase,1); }
			else { return; }
		}
		if (P.Act==EAct::Lunge)
		{
			// A runner finishes its hop at contact. Continuing along the lane
			// would put it behind the player for the entire landing recovery.
			const FVector Previous=P.Pos;
			const FVector Proposed=bRunner && P.bHitPlayer ? P.Pos : FMath::Lerp(P.Origin,P.Target,P.Progress());
			const bool bFree=Passable(Proposed,Data.Radius*.83f,Boxes);
			if (bFree) { P.Pos=Proposed; }
			P.Hop=bRunner? float(67*FMath::Sin(P.Progress()*PI)) : 0;
			const double DistanceSq=FVector::DistSquared2D(Input.Hero,P.Pos);
			if (!P.bHitPlayer && DistanceSq<FMath::Square(P.ChargeRadius()) && Input.Hero.Z<210 &&
				Visible(P.Center(),Input.Hero))
			{
				// At close range the body can reach the player before the damage
				// window opens. Keep the last clear step without moving the tell.
				if (bRunner && DistanceSq<HeroSpacingSq) { P.Pos=Previous; }
				if (!bRunner || P.Progress()>.40f)
				{
					Hurt(Balance::AttackDamage[K],P.Type,P.Origin,P.Id);
					P.bHitPlayer=true;
				}
			}
			if (!bFree || P.Timer<=0)
			{
				P.Hop=0;
				++P.Shots;
				const bool bReturnCharge=bRam && P.Shots%2;
				P.Action(EAct::Rest,bReturnCharge?.23f:(bCrab?1.22f:.46f));
				P.Ready=bReturnCharge?.23f:Balance::Cooldown[K];
				P.Repath=0;
				if (bCrab || bRam) { Event(EPulse::Land,P.Pos+FVector(0,0,16),125,P.Id,P.Type); }
			}
			return;
		}
		if (P.Act==EAct::Cast)
		{
			TickLowAttack(P);
			if (P.Timer>0) { return; }
			++P.Shots;
			P.Ready=Balance::BossCooldown[int32(P.BossForm)]*((BossFlags&2)?.78f:1.f);
			P.Action(EAct::Rest,.32f);
			return;
		}
		if (P.Act==EAct::Tell)
		{
			if (P.Timer>0) { return; }
			if (P.IsCharger())
			{
				P.bHitPlayer=false;
				++Stats.Attacks[int32(P.Type)];
				P.Action(EAct::Lunge,bCrab?.49f:bRam?.50f:bSkater?.42f:.28f);
				Event(EPulse::Dash,P.Pos,(bCrab || bRam)?1.f:.45f,P.Id,P.Type);
				return;
			}
			if (bBoss)
			{
				BossAttack(P);
				if (P.Act==EAct::Cast) { return; }
			}
			else if (bDrop) { SpawnDrop(P,P.Target); }
			else
			{
				if (P.Type==EKind::Fork)
				{
					SpawnBolt(P,-6.f);
					SpawnBolt(P,6.f);
					P.Turn*=-1.f;
				}
				else { SpawnBolt(P,0.f); }
				Event(EPulse::Bee,P.Core(),0,P.Id,P.Type);
			}
			P.Shots++;
			P.Ready=bBoss?Balance::BossCooldown[int32(P.BossForm)]*((BossFlags&2)?.78f:1.f):Balance::Cooldown[K];
			P.Action(EAct::Rest,bBoss?.32f:bDrop?.8f:.42f);
			return;
		}

		if (bSliding) { return; }
		P.Yaw=FMath::FixedTurn(P.Yaw,float(Delta.Rotation().Yaw),Dt*(bBoss?95.f:315.f));
		const bool bCanSee=Visible(P.Center(),Input.Hero);
		const bool bMelee=P.IsCharger();
		const bool bClose=bRunner?D<342:bCrab?D<1040:bRam?D<1210:bSkater?D<1260:bBee?D<2080:true;
		if (bSkater && P.Ready<=0 && bClose && bCanSee)
		{
			FormCharge(P);
			if (P.Act==EAct::Tell) { return; }
		}
		if (!bSkater && P.Ready<=0 && bClose && (!bWhale || Age>=NextWhaleAt) && (bCanSee || bBoss || bWhale))
		{
			const float Windup=P.IsLowSweep()?Balance::LowSweepWindup:
				P.IsShockRing()?Balance::ShockRingWindup:Balance::Windup[K];
			// Keep the whale's landing close to the position visible at its windup.
			const float Lead=bMelee?(bRunner?.32f:.29f):(bWhale?.12f:(bDrop?.42f:.70f));
			const FVector Offset=(HeroVelocity*Lead).GetClampedToMaxSize2D(bMelee?135.f:265.f);
			FVector AimPoint=(P.IsLowSweep() || P.IsShockRing())?Input.Hero:Input.Hero+Offset;
			if (bDrop)
			{
				AimPoint.X=FMath::Clamp(AimPoint.X,-1770.,1770.);
				AimPoint.Y=FMath::Clamp(AimPoint.Y,-1570.,1570.);
			}
			bool bCanCommit=true;
			if (bMelee)
			{
				// Check the swept body, not just a sightline through the corner.
				auto TryLane=[&](const FVector& Aim)
				{
					const FVector Axis=(Aim-P.Pos).GetSafeNormal2D();
					const float Length=float(FVector::Dist2D(Aim,P.Pos));
					const float Desired=bCrab?1040.f:bRam?1280.f:FMath::Min(Length+72.f,425.f);
					const float Free=Runway(P.Pos,Axis,Desired,Data.Radius*.83f);
					if (Free+65.f<Length || Axis.IsNearlyZero()) { return false; }
					AimPoint=P.Pos+Axis*Free;
					return true;
				};
				bCanCommit=TryLane(Input.Hero+Offset) || TryLane(Input.Hero);
			}
			else if (!bDrop && !Visible(P.Core(),AimPoint)) { AimPoint=Input.Hero; }
			if (bCanCommit)
			{
				P.Target=AimPoint;
				P.Origin=P.Pos;
				P.Yaw=(AimPoint-P.Pos).Rotation().Yaw;
				P.NoProgress=0;
				P.Action(EAct::Tell,Windup);
				if (bWhale) { NextWhaleAt=Age+(Room<3?Windup+Balance::DropFlight+.34f:1.15f); }
				Event(EPulse::Telegraph,P.Center(),Windup,P.Id,P.Type,P.Target).BossMove=P.BossMove();
				return;
			}
		}
		if (bBoss) { return; }
		FVector Desired=FVector::ZeroVector;
		const bool bSeek=bMelee || (bBee && !bCanSee) || D>1620;
		if (bSeek)
		{
			if (P.Repath<=0 || FVector::DistSquared2D(P.Pos,P.Waypoint)<FMath::Square(20.))
			{
				P.Waypoint=Route(P.Pos,Input.Hero,Data.Radius*.83f);
				P.Repath=.18f;
			}
			if (D>125 || !bCanSee) { Desired=(P.Waypoint-P.Pos).GetSafeNormal2D(); }
			if (D>165 || !bCanSee)
			{
				if (P.NoProgress<=0) { P.ChaseAnchor=P.Pos; }
				P.NoProgress+=Dt;
				if (FVector::DistSquared2D(P.Pos,P.ChaseAnchor)>=32.*32.) { P.NoProgress=0; }
				else if (P.NoProgress>=.42f && P.SlipLeft<=0.f)
				{
					P.SlipLeft=.65f;
					P.Repath=0;
				}
				if (P.NoProgress>=1.5f) { ++Stats.Stalls; P.NoProgress=0; }
			}
			else { P.NoProgress=0; }
		}
		else
		{
			P.NoProgress=0;
			const FVector Side(-Normal.Y,Normal.X,0);
			if (D<685) { Desired=-Normal*.63f; }
			Desired+=Side*P.Turn*(bWhale?.33f:.53f);
			if (!Passable(P.Pos+Desired*74,Data.Radius*.83f,Boxes)) { P.Turn*=-1; }
		}
		MoveMob(P,Desired,Dt*MovementRate);
	}
}
