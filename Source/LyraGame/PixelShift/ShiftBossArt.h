// Included by ShiftSignals.cpp inside ShiftInk. BossFX meshes are centimetres,
// +X along travel (or the locked drop axis). No independent hazard timers.
#pragma once

namespace BossArt
{
	using EMove=Shift::EBossMove;
	using EPhase=FShiftLowBand::EPhase;

	// Chosen at the source and carried by the flight, even after the caster
	// has advanced to a different attack. Both the tell and the landing
	// continue to use the same locked axis.
	struct FDropLook
	{
		const TCHAR* Aim;
		const TCHAR* Body;
		const TCHAR* Break;
		FColor Tick;
	};

	inline FDropLook DropLook(EMove Move)
	{
		if (Move==EMove::SorterRow) { return {TEXT("BXFinAim"),TEXT("BXFin"),TEXT("BXFinBreak"),Peach}; }
		if (Move==EMove::PressLine) { return {TEXT("BXMaulAim"),TEXT("BXMaul"),TEXT("BXMaulBreak"),Amber}; }
		return {TEXT("BXMeteorAim"),TEXT("BXMeteor"),TEXT("BXMeteorBreak"),FColor(255,119,148)};
	}

	struct FShotLook
	{
		const TCHAR* Sight;
		const TCHAR* Body;
		const TCHAR* Break;
	};

	inline FShotLook ShotLook(EMove Move,bool bFollowup)
	{
		if (Move==EMove::SorterFan) { return {TEXT("BXWingRay"),TEXT("BXWing"),TEXT("BXWingBreak")}; }
		if (Move==EMove::OverlordFan) { return {TEXT("BXStarRay"),TEXT("BXStar"),TEXT("BXStarBreak")}; }
		if (bFollowup) { return {TEXT("BXFuseRay"),TEXT("BXFuse"),TEXT("BXFuseBreak")}; }
		return {TEXT("BXRivetRay"),TEXT("BXRivet"),TEXT("BXRivetBreak")};
	}

	inline bool IsDrop(EMove Move)
	{
		return Move==EMove::SorterRow || Move==EMove::PressLine || Move==EMove::OverlordCross;
	}

	// The sleeve is hollow and never travels down the lane. Before the first
	// volley, the three sleeves open. During the remaining delay they close
	// against the real origin, and the actual rounds replace them on release.
	inline void Sleeve(FPixelRun& Run,FVector From,FVector Axis,double Reach,double Charge,bool bHeld)
	{
		if (Reach<28. || Axis.IsNearlyZero()) { return; }
		const double At=FMath::Min(Reach-12.,bHeld?157.-48.*Charge:182.-25.*Charge);
		const double Size=bHeld?1.+.18*Charge:.58+.42*Charge;
		const double Width=FMath::Min(Size,At*.0066);
		Run.Mark(TEXT("BXCock"),From+Axis*At,FVector(.95,Width,Size),FColor::Transparent,Axis.Rotation());
	}

	inline void Tell(FPixelRun& Run,const FParcel& P,TConstArrayView<FVector> Rays)
	{
		if (!P.Alive() || P.Act!=EAct::Tell) { return; } // Cast uses the clipped Band geometry only.
		const EMove Move=P.BossMove();
		const float T=P.Progress();
		const double Charge=FMath::SmoothStep(0.f,1.f,T);
		if (IsDrop(Move))
		{
			const auto Look=DropLook(Move);
			const FRotator Face=P.DropAxis().Rotation();
			const double R=DangerRadius*.01;
			// The one head on the raised crown is readable when the deck is
			// below the camera. It seats at the real release point, where
			// the separate flights take over. No proxy sites on the floor.
			const FVector Socket=P.Base()+FVector(0,0,Kind(P.Type).Height-24.);
			const FVector Head=Socket+FVector(0,0,51.*(1.-Charge));
			const double Latch=.30+.70*Charge;
			Run.Mark(Look.Body,Head,FVector(Latch,Latch,.48+.52*Charge),FColor::Transparent,Face);
			for (const FVector& Point:P.DropTargets())
			{
				// Never connect independent sites. At the arena edge there may
				// be just one site, still cut on the correct formation axis.
				Run.Mark(TEXT("DottedRing"),Point,FVector(R,R,1.8),Look.Tick,FRotator(0,27.*T,0));
				const double Width=R*(.52+.26*Charge);
				Run.Mark(Look.Aim,Point+FVector(0,0,1),FVector(Width,Width,1.),FColor::Transparent,Face);
			}
			return;
		}
		if (Move!=EMove::PressFan && Move!=EMove::SorterFan && Move!=EMove::OverlordFan) { return; }
		const FVector From=P.Core();
		for (int32 I=0;I<Rays.Num();++I)
		{
			// The simulator retains even completely obstructed indices.
			const FVector Delta=Rays[I]-From;
			const double Reach=Delta.Size();
			if (Reach<8.) { continue; }
			const FVector Axis=Delta/Reach;
			const bool Held=Move==EMove::PressFan && I>=Rays.Num()-3;
			const bool Lip=Move==EMove::OverlordFan && I<2; // actual rays 0 and 3
			const double Start=FMath::Min(Reach*.23,76.);
			const double Thick=(.82+.44*Charge)*(Lip?1.48:Held?1.08:1.);
			const FRotator Face=Axis.Rotation();
			Run.Mark(ShotLook(Move,Held).Sight,From+Axis*((Reach+Start)*.5),
				FVector((Reach-Start)*.01,Thick,Thick),FColor::Transparent,Face);
			if (Held)
			{
				Sleeve(Run,From,Axis,Reach,Charge,false);
			}
			else if (Reach>113. && (Move!=EMove::OverlordFan || Lip))
			{
				// Draw energy inward on occupied spokes. No green 'safe' stripe,
				// no invented ray where an outer projectile was omitted.
				const double At=FMath::Min(Reach-16.,300.-133.*Charge);
				const double Width=(Lip?17.:11.)*(.7+.3*Charge);
				Run.Mark(TEXT("Chip"),From+Axis*At,FVector(19,Width,Width),Lip?FColor(255,142,166):Honey,Face);
			}
		}
	}

	// End bars are inside the active arc. An edge exposed by cover must never
	// look like one of these two authored gates. In local space the fingers
	// start at x=1 and extend to x=43, always away from the opening.
	inline bool GapEdge(const FParcel& P,const FVector& Point)
	{
		const float Yaw=float((Point-P.Origin).Rotation().Yaw);
		return FMath::Abs(FMath::Abs(FMath::FindDeltaAngleDegrees(P.GapYaw(),Yaw))-RingGapHalfAngle)<.004f;
	}

	inline void Band(FPixelRun& Run,const FParcel& P,const FShiftLowBand& Segment,float T)
	{
		if (!P.Alive() || (P.Act!=EAct::Cast && P.Act!=EAct::Tell)) { return; }
		const FVector Delta=Segment.B-Segment.A;
		const double Length=Delta.Size2D();
		if (Length<1. || Segment.Width<=0.f) { return; }
		const FVector Dir=Delta/Length;
		const FVector At=(Segment.A+Segment.B)*.5;
		const bool Live=Segment.Phase==EPhase::Live;
		const bool Guide=Segment.Phase==EPhase::Guide;
		const EMove Move=P.BossMove();
		if (Move==EMove::PressSweep)
		{
			// Reversing local X also turns local +Y, the toothed cutting edge,
			// to the actual leading side of the next sweep.
			const bool Reverse=P.SweepYaw(1.f)<P.SweepYaw(0.f);
			const FRotator Facing=(Reverse?-Dir:Dir).Rotation();
			if (Live)
			{
				Run.Mark(TEXT("BXBlade"),At,FVector(Length*.01,Segment.Width*.01,1.),FColor::Transparent,Facing);
			}
			else if (Guide)
			{
				Run.Mark(TEXT("Chip"),At,FVector(Length,Segment.Width,2.),Copper,Facing);
			}
			else
			{
				// The start has a wide bank of arrows. A narrower preview runs
				// across the fan. Neither is a live strip or a vertical wall.
				const bool Anchor=Segment.Width>=LowHalfWidth;
				const double W=Anchor?1.32:.68;
				Run.Mark(TEXT("BXBladeGuide"),At+FVector(0,0,Anchor?1.:6.),
					FVector(Length*.01,W,1.),FColor::Transparent,Facing);
			}
			return;
		}
		if (Move!=EMove::OverlordRing) { return; }
		if (Guide)
		{
			// The outermost ticks are five degrees from the gap. Even with
			// short cover, the 2.5 cm stem and 14.5 cm fins must fit inside
			// that angle. Both ratios bound tan(theta) below .08.
			const double Stem=FVector::Dist2D(P.Origin,Segment.A)*.032;
			const double Fins=FVector::Dist2D(P.Origin,At)*.0055;
			const double Width=FMath::Min(.8,FMath::Min(Stem,Fins));
			if (Width>.01)
			{
				Run.Mark(TEXT("BXBreakerGuide"),At,FVector(Length*.01,Width,1.),FColor::Transparent,Dir.Rotation());
			}
			return;
		}
		const FVector Radial=(At-P.Origin).GetSafeNormal2D();
		if (!Live && FMath::Abs(FVector::DotProduct(Radial,Dir))>.9)
		{
			// Offset each boundary into the danger side, keeping all 60 degrees
			// unpainted. Start a little way out so the two rails never overlap.
			const float Sign=FMath::FindDeltaAngleDegrees(P.GapYaw(),float(Dir.Rotation().Yaw))>0.f?1.f:-1.f;
			const FVector Side=FVector::CrossProduct(FVector::UpVector,Dir)*Sign;
			const double Skip=FMath::Min(Length*.3,145.);
			Run.Mark(TEXT("Chip"),At+Dir*(Skip*.5)+Side*(.5*Segment.Width+1.),
				FVector(Length-Skip,Segment.Width,3.),FColor(255,139,167),Dir.Rotation());
			return;
		}

		// Subdivision against cover can reverse a half segment. Reorient the
		// asymmetric crest so its bright edge is still on the advancing side.
		const bool Flip=FVector::CrossProduct(Radial,Dir).Z<0.;
		const FRotator Face=(Flip?-Dir:Dir).Rotation();
		// A chord with square ends would paint its inner corners beyond the
		// clipped sector. Trim that projection, including at the natural gate.
		const double Distance=FVector::Dist2D(P.Origin,At);
		const double Margin=Segment.Width*.25*Length/FMath::Max(1.,Distance);
		const double Span=Length-2.*Margin;
		if (Span<.5) { return; }
		if (Live)
		{
			Run.Mark(TEXT("BXBreaker"),At,FVector(Span*.01,Segment.Width*.01,1.),FColor::Transparent,Face);
		}
		else
		{
			Run.Mark(TEXT("Chip"),At,FVector(Span,Segment.Width,3.5),FColor(255,92,141),Face);
		}
		if (Span<6.) { return; }
		for (int32 I=0;I<2;++I)
		{
			const FVector Point=I?Segment.B:Segment.A;
			if (!GapEdge(P,Point)) { continue; }
			const FVector In=I?-Dir:Dir;
			const double Height=Live?1.:.46+.39*T;
			Run.Mark(TEXT("BXGate"),Point+In*Margin,FVector(FMath::Min(1.,Span/44.),1.,Height),
				FColor::Transparent,In.Rotation());
		}
	}

	inline void Flight(FPixelRun& Run,const FFlight& F,bool Dense)
	{
		const EMove Move=F.BossMove;
		if (Move==EMove::None || F.Life<=0.f) { return; }
		if (F.Delay>0.f)
		{
			if (Move==EMove::PressFan && F.bFollowup)
			{
				const FVector Axis=F.Velocity.GetSafeNormal();
				const double Charge=1.-FMath::Clamp(F.Delay/PressFollowupDelay,0.f,1.f);
				Sleeve(Run,F.Pos,Axis,Run.Sim.BoltReach(F.Pos,Axis),Charge,true);
			}
			return;
		}
		if (F.Type==EShot::Drop && IsDrop(Move))
		{
			const auto Look=DropLook(Move);
			const FRotator Face=F.LaunchAxis.Rotation();
			const double T=F.Progress();
			const double R=DangerRadius*.01;
			// This red edge never shrinks. These attacks test 2D distance only:
			// neither a jump nor a crate cuts a hole in the landing footprint.
			Run.Mark(TEXT("BXLimit"),F.Landing,FVector(R,R,1.5),FColor::Transparent,Face);
			const double Inner=R*(.10+.79*(1.-T));
			Run.Mark(TEXT("DottedRing"),F.Landing+FVector(0,0,4),FVector(Inner,Inner,1.5),
				Look.Tick,FRotator(0,T*54.,0));
			const double Closing=R*(.28+.50*(1.-T*T));
			Run.Mark(Look.Aim,F.Landing+FVector(0,0,7),FVector(Closing,Closing,1.),
				FColor::Transparent,Face);

			// Throw, hang over the locked site, then drop the last metres
			// vertically. The mesh base is zero at the plane of contact.
			const bool Hammer=Move==EMove::PressLine;
			const bool Cross=Move==EMove::OverlordCross;
			const double Travel=FMath::Min(1.,T/(Hammer?.70:Cross?.77:.83));
			const double Rise=FMath::Sin(UE_DOUBLE_PI*T);
			const double Fall=Hammer?T*T:T;
			FVector At=FMath::Lerp(F.Pos,F.Landing,Travel*(2.-Travel));
			At.Z=FMath::Lerp(F.Pos.Z,F.Landing.Z,Fall)+Rise*(Hammer?490.:Cross?675.:565.);
			const double Spin=Cross?90.*FMath::SmoothStep(.03,.80,T):0.;
			const double StrokeZ=1.+(Hammer?.34:Cross?.19:.12)*FMath::SmoothStep(.77,.98,T);
			Run.Mark(Look.Body,At,FVector(1.,1.,StrokeZ),FColor::Transparent,FRotator(0,Face.Yaw+Spin,0));
			return;
		}
		if (F.Type!=EShot::Bolt) { return; }
		const auto Look=ShotLook(Move,F.bFollowup);
		const FVector Axis=F.Velocity.GetSafeNormal();
		const double Dist=FVector::Distance(F.Pos,F.Landing);
		const double Kick=1.-FMath::SmoothStep(0.,96.,Dist);
		FRotator Face=Axis.Rotation();
		if (Move==EMove::OverlordFan) { Face.Roll=FMath::Fmod(Dist*.33,360.); }
		// Birth compresses the rear fins instead of projecting a false trail
		// through the emitter. The nose stays within the 8 cm collision skin.
		const double Expand=1.+.16*Kick;
		Run.Mark(Look.Body,F.Pos,FVector(.47+.53*FMath::Min(1.,Dist/74.),Expand,Expand),
			FColor::Transparent,Face);
		if (!Dense && Kick>.06 && Dist>18.)
		{
			// Brief release flash at the true emitter. Leave the core clear.
			const FVector Start=F.Landing+Axis*(Dist*.31);
			Run.Mark(TEXT("Chip"),Start,FVector(7.,(F.bFollowup?9.:38.)*Kick,(F.bFollowup?38.:9.)*Kick),
				F.bFollowup?White:Honey,Face);
		}
	}

	inline void Impact(FPixelRun& Run,EMove Move,FVector Point,FVector Axis,float T,bool Compact,bool bFollowup=false)
	{
		if (Move==EMove::None || T<0.f || T>=1.f) { return; }
		const FRotator Face=Axis.Rotation();
		// Begin with a visible strike on the actual contact frame. Only the
		// fragments travel afterwards. Discard the footprint immediately.
		const double Open=1.-FMath::Square(1.-double(T));
		const double Fade=1.-FMath::SmoothStep(.51,1.,double(T));
		const double Size=(Compact?.83:1.)*Fade;
		if (Size<.025) { return; }
		if (IsDrop(Move))
		{
			const double Reach=(.55+.66*Open)*Size;
			const double Lift=(Move==EMove::PressLine?1.19:.95)*Size*(1.-.6*Open);
			const FVector Center=Point+FVector(0,0,64.*T*(1.-T));
			Run.Mark(DropLook(Move).Break,Center,FVector(Reach,Reach,Lift),FColor::Transparent,Face);
			return;
		}
		if (Move==EMove::PressSweep || Move==EMove::OverlordRing)
		{
			const FName Key=Move==EMove::PressSweep?TEXT("BXBladeBreak"):TEXT("BXBreakerBreak");
			Run.Mark(Key,Point,FVector(.62+.34*Open,.67+.39*Open,1.-.56*Open)*Size,FColor::Transparent,Face);
			return;
		}
		const double Width=(.46+.56*Open)*Size;
		Run.Mark(ShotLook(Move,bFollowup).Break,Point,FVector((.32+.74*Open)*Size,Width,Width),
			FColor::Transparent,Face);
	}
}
