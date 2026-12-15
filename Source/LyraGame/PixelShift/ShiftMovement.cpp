#include "ShiftRules.h"
#include "ShiftCoin.h"

namespace Shift
{
	void FSimulation::PushParcel(FParcel& P,const FVector& Direction,float Strength)
	{
		// A dash follows a locked warning line. Do not teleport the actor off
		// that line for one frame, then snap back to its previous trajectory.
		if (!P.Alive() || P.Type==EKind::Boss || P.Act==EAct::Lunge) { return; }
		if (P.Act==EAct::Tell && (P.Type==EKind::Crab || P.Type==EKind::Runner)) { return; }
		float Distance=96.f;
		switch (P.Type)
		{
			case EKind::Runner: Distance=115.f; break;
			case EKind::Rush: Distance=78.f; break;
			case EKind::Whale: Distance=55.f; break;
			case EKind::Crab: Distance=32.f; break;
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
		if (Desired.IsNearlyZero() && FVector::DistSquared2D(P.Pos,Input.Hero)<110.*110.)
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
		P.Age+=Dt;
		P.SinceHit+=Dt;
		P.Flash=FMath::Max(0.f,P.Flash-Dt);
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
		const bool bBee=P.Type==EKind::Bee || P.Type==EKind::Rush;
		const bool bFast=bBoss && (BossFlags&2)!=0;
		const bool bDrop=bWhale || (bBoss && P.Shots%2);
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
			const FVector Proposed=FMath::Lerp(P.Origin,P.Target,P.Progress());
			const bool bFree=Passable(Proposed,Data.Radius*.83f,Boxes);
			if (bFree) { P.Pos=Proposed; }
			P.Hop=bRunner? float(67*FMath::Sin(P.Progress()*PI)) : 0;
			const bool bReached=FVector::DistSquared2D(Input.Hero,P.Pos)<FMath::Square(bRunner?127.:148.);
			if (bReached && !P.bHitPlayer && (bCrab || P.Progress()>.40f) && Input.Hero.Z<210 &&
				Visible(P.Center(),Input.Hero))
			{
				Hurt(bCrab?25.f:15.f,P.Type,P.Origin);
				P.bHitPlayer=true;
			}
			if (!bFree || P.Timer<=0)
			{
				P.Hop=0;
				P.Action(EAct::Rest,bCrab?1.48f:.60f);
				P.Ready=bCrab?2.28f:.92f;
				P.Repath=0;
				if (bCrab) { Event(EPulse::Land,P.Pos+FVector(0,0,16),125,P.Id,P.Type); }
			}
			return;
		}
		if (P.Act==EAct::Tell)
		{
			if (P.Timer>0) { return; }
			if (bRunner || bCrab)
			{
				P.bHitPlayer=false;
				++Stats.Attacks[int32(P.Type)];
				P.Action(EAct::Lunge,bCrab?.52f:.30f);
				Event(EPulse::Dash,P.Pos,bCrab?1.f:.45f,P.Id,P.Type);
				return;
			}
			if (bDrop)
			{
				SpawnDrop(P,P.Target);
				if (bBoss)
				{
					const FVector Offset=FVector::CrossProduct(P.Heading(),FVector::UpVector)*465;
					SpawnDrop(P,P.Target+Offset);
					SpawnDrop(P,P.Target-Offset);
				}
			}
			else
			{
				const int32 Fan=bBoss ? (bFast?3:2) : 0;
				for (int32 i=-Fan;i<=Fan;++i) { SpawnBolt(P,10.5f*i); }
				Event(EPulse::Bee,P.Core(),0,P.Id,P.Type);
			}
			P.Shots++;
			P.Ready=bBoss ? (bFast?1.16f:1.78f) : (bBee?2.06f:3.58f);
			P.Action(EAct::Rest,bDrop?.8f:.46f);
			return;
		}

		if (bSliding) { return; }
		P.Yaw=FMath::FixedTurn(P.Yaw,float(Delta.Rotation().Yaw),Dt*(bBoss?95.f:315.f));
		const bool bCanSee=Visible(P.Center(),Input.Hero);
		const bool bMelee=bRunner || bCrab;
		const bool bClose=bRunner? D<259 : (bCrab ? D<1040 : (bBee ? D<2080 : true));
		if (P.Ready<=0 && bClose && (bCanSee || bBoss || bWhale))
		{
			const float Windup=bRunner?.48f:(bCrab?.86f:(bDrop?.61f:(bBoss?.90f:.73f)));
			// Keep the whale's landing close to the position visible at its windup.
			const float Lead=bMelee?(bCrab?.27f:.13f):(bWhale?.12f:(bDrop?.42f:.70f));
			const FVector Offset=(HeroVelocity*Lead).GetClampedToMaxSize2D(bMelee?105.f:265.f);
			FVector AimPoint=Input.Hero+Offset;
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
					const float Desired=bCrab?1040.f:FMath::Min(Length+30.f,290.f);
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
				Event(EPulse::Telegraph,P.Center(),Windup,P.Id,P.Type,P.Target);
				return;
			}
		}
		if (bBoss) { return; }
		FVector Desired=FVector::ZeroVector;
		const bool bSeek=bRunner || bCrab || (bBee && !bCanSee) || D>1620;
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
