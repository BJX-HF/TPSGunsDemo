#include "ShiftRules.h"

namespace Shift
{
	bool FSimulation::TraceBlock(const FVector& A,const FVector& B,const FBlock& Box,float Pad,float& Distance)
	{
		if (!Box.Active()) { return false; }
		const FVector D=B-A;
		double Min=0, Max=1;
		for (int32 Axis=0;Axis<3;++Axis)
		{
			double Half=Box.Half[Axis]+Pad;
			const double Offset=Box.Center[Axis]-A[Axis];
			if (FMath::Abs(D[Axis])<.00001)
			{
				if (FMath::Abs(Offset)>Half) { return false; }
				continue;
			}
			double L=(Offset-Half)/D[Axis];
			double R=(Offset+Half)/D[Axis];
			if (L>R) { Swap(L,R); }
			Min=FMath::Max(Min,L);
			Max=FMath::Min(Max,R);
			if (Max<Min) { return false; }
		}
		Distance=float(Min*D.Size());
		return true;
	}

	bool FSimulation::ViewVisible(const FVector& From,const FVector& To) const
	{
		float Distance=0;
		for (const FBlock& Box:Boxes)
		{
			if (!Box.bCameraCut && TraceBlock(From,To,Box,0,Distance)) { return false; }
		}
		return true;
	}

	bool FSimulation::Visible(const FVector& A,const FVector& B) const
	{
		float Out=0;
		for (const auto& Box:Boxes)
		{
			if (TraceBlock(A,B,Box,0,Out)) { return false; }
		}
		return true;
	}

	bool FSimulation::Passable(const FVector& P,float Radius,const TArray<FBlock>& Walls)
	{
		if (FMath::Abs(P.X)>1800-Radius || FMath::Abs(P.Y)>1600-Radius) { return false; }
		for (const auto& Box : Walls)
		{
			if (Box.Active() && !Box.bSharedGround && FMath::Abs(P.X-Box.Center.X)<=Box.Half.X+Radius &&
				FMath::Abs(P.Y-Box.Center.Y)<=Box.Half.Y+Radius) { return false; }
		}
		return true;
	}

	float FSimulation::Runway(const FVector& From,const FVector& Direction,float Reach,float Radius) const
	{
		const FVector End=From+Direction*Reach;
		float Free=Reach;
		for (const FBlock& B:Boxes)
		{
			float Hit=0;
			if (TraceBlock(From,End,B,Radius,Hit)) { Free=FMath::Min(Free,Hit-1.f); }
		}
		for (int32 Axis=0;Axis<2;++Axis)
		{
			const double Speed=Direction[Axis];
			if (FMath::Abs(Speed)<.00001) { continue; }
			const double Edge=((Axis==0?1800.:1600.)-Radius-1.)*(Speed>0.?1.:-1.);
			Free=FMath::Min(Free,float((Edge-From[Axis])/Speed));
		}
		return FMath::Max(0.f,Free);
	}

	FVector FSimulation::Route(const FVector& From,const FVector& To,float Radius) const
	{
		// Small visibility graph. Recomputed on demand so broken seals open the short route immediately.
		FVector A(From.X,From.Y,50), Goal(To.X,To.Y,50);
		const auto Clear = [this,Radius](const FVector& X,const FVector& Y)
		{
			float Hit=0;
			for (const FBlock& Box : Boxes)
			{
				if (!Box.bSharedGround && TraceBlock(X,Y,Box,FMath::Max(0.f,Radius-.5f),Hit)) { return false; }
			}
			return true;
		};
		if (Passable(Goal,Radius,Boxes) && Clear(A,Goal)) { return Goal; }
		TArray<FVector,TInlineAllocator<32>> Nodes;
		Nodes.Add(A);
		Nodes.Add(Goal);
		for (const auto& B : Boxes)
		{
			if (!B.Active() || B.bSharedGround) { continue; }
			for(int32 X : {-1,1}) for(int32 Y : {-1,1})
			{
				const FVector Corner(B.Center.X+X*(B.Half.X+Radius+12),B.Center.Y+Y*(B.Half.Y+Radius+12),50);
				if (Passable(Corner,Radius,Boxes)) { Nodes.Add(Corner); }
			}
		}
		// Relax a terminal at most a few centimetres inside the expanded barrier. A small
		// player can get closer to a wall than a charging machine can.
		if (!Passable(Goal,Radius,Boxes))
		{
			double Best=DBL_MAX;
			for (int32 I=0;I<16;++I)
			{
				const FVector P=Goal+FRotator(0,I*22.5f,0).Vector()*(Radius+15);
				if (Passable(P,Radius,Boxes) && Visible(P,Goal) && FVector::DistSquared(P,A)<Best)
				{
					Best=FVector::DistSquared(P,A);
					Nodes[1]=P;
				}
			}
		}
		struct FPath { bool Used=false; double Cost=DBL_MAX; int32 First=INDEX_NONE; };
		TArray<FPath,TInlineAllocator<32>> Paths;
		Paths.SetNum(Nodes.Num());
		Paths[0].Cost=0;
		for (;;)
		{
			int32 Here=INDEX_NONE;
			double Best=DBL_MAX;
			for (int32 I=0;I<Nodes.Num();++I)
			{
				if (!Paths[I].Used && Paths[I].Cost<Best)
				{
					Best=Paths[I].Cost; Here=I;
				}
			}
			if (Here<0 || Here==1) { break; }
			Paths[Here].Used=true;
			for (int32 I=1;I<Nodes.Num();++I)
			{
				if (Paths[I].Used) { continue; }
				const double C=Best+FVector::Distance(Nodes[I],Nodes[Here]);
				if (C<Paths[I].Cost && Clear(Nodes[Here],Nodes[I]))
				{
					Paths[I].Cost=C;
					Paths[I].First=Here==0 ? I : Paths[Here].First;
				}
			}
		}
		if (Paths[1].First>=0) { return Nodes[Paths[1].First]; }
		// If an expanded goal is inaccessible, advance to the closest reachable
		// corner instead of repeatedly walking straight into the same obstacle.
		int32 Nearest=0;
		for (int32 I=2;I<Nodes.Num();++I)
		{
			if (Paths[I].First>=0 && FVector::DistSquared(Nodes[I],Goal)<FVector::DistSquared(Nodes[Nearest],Goal))
			{
				Nearest=I;
			}
		}
		return Nearest>0?Nodes[Paths[Nearest].First]:Nodes[1];
	}

	static float SphereAlong(const FVector& A,const FVector& Unit,const FVector& Center,float Radius)
	{
		const FVector Diff=Center-A;
		const double T=FVector::DotProduct(Diff,Unit);
		const double Square=Radius*Radius-(Diff.SizeSquared()-T*T);
		if (Square<0) { return FLT_MAX; }
		const double Len=FMath::Sqrt(Square);
		if (T+Len<0) { return FLT_MAX; }
		return FMath::Max(0.f,float(T-Len));
	}

	FPick FSimulation::Intersect(const FVector& From,const FVector& Dir,float Range,FShotRadii Radii,bool bCamera,
		const FFlight* Flight) const
	{
		FPick Out;
		Out.Distance=Range;
		if (Dir.Z<-.00001 && From.Z>0) { Out.Distance=FMath::Min(Out.Distance,float(-From.Z/Dir.Z)); }
		const FVector End=From+Dir*Out.Distance;
		// An enlarged edge may reach a target long before the centre reaches
		// cover. Check the path from the actual contact, including cutaway cargo.
		const auto Exposed=[&](float Distance,const FVector& Target,int32 Ignore=INDEX_NONE)
		{
			if (Radii.Target<=Radii.Cargo) { return true; }
			const FVector Contact=From+Dir*Distance;
			float T=0;
			for (int32 I=0;I<Boxes.Num();++I)
			{
				if (I!=Ignore && TraceBlock(Contact,Target,Boxes[I],0,T)) { return false; }
			}
			return true;
		};
		for (int32 i=0;i<Boxes.Num();++i)
		{
			float Distance=0;
			const FBlock& Box=Boxes[i];
			if (bCamera && Box.bCameraCut) { continue; }
			const bool bSupply=Box.Supply!=ESupply::None;
			const float Padding=bSupply?Radii.Target:Radii.Cargo;
			if (TraceBlock(From,End,Box,Padding,Distance) && Distance<Out.Distance &&
				(!bSupply || Exposed(Distance,Box.Center,i)))
			{
				Out.Distance=Distance;
				Out.Box=i;
			}
		}
		for (int32 i=0;i<Mobs.Num();++i)
		{
			const FParcel& P=Mobs[i];
			if (!P.Alive() || (bCamera && BetweenHeroAndCamera(P)) || (Flight && Flight->Crossed(P.Id))) { continue; }
			const auto& Spec=Kind(P.Type);
			const FVector Center=P.Center();
			// Two overlapping lobes follow the actual bob and hop. Empty air above the body
			// is excluded even on the tall-eared runner.
			const float R=Spec.Radius+Radii.Target;
			const bool bBoss=P.Type==EKind::Boss;
			const bool bRunner=P.Type==EKind::Runner;
			float Body=SphereAlong(From,Dir,Center,R);
			if (bRunner || bBoss)
			{
				Body=FMath::Min(Body,SphereAlong(From,Dir,Center+FVector(0,0,bBoss?95:30),R*(bBoss?.78f:.82f)));
			}
			const bool bFront=FVector::DotProduct(P.Heading(),-Dir)>.04;
			const float Core=bFront ? SphereAlong(From,Dir,P.Core(),Spec.Core+Radii.Target*.6f) : FLT_MAX;
			const float Dist=FMath::Min(Body,Core);
			if (Dist<Range && (Dist<Out.Distance || (Dist==Out.Distance && Out.Box==INDEX_NONE)) && Exposed(Dist,Center))
			{
				Out.Distance=Dist;
				Out.Mob=i;
				Out.Box=INDEX_NONE;
				// A homing path or enlarged hit volume cannot turn a body lock into a critical.
				Out.bCore=Core<FLT_MAX && Core<=Dist+R &&
					(!Flight || !Flight->bSeeking || Flight->CoreTarget==P.Id);
			}
		}
		Out.Point=From+Dir*Out.Distance;
		return Out;
	}

	FPick FSimulation::PierceBehind(const FFlight& Flight,float Range,FShotRadii Radii) const
	{
		const FVector& From=Flight.PiercePoint;
		const FVector Forward=Flight.Velocity.GetSafeNormal();
		const FPick Straight=Intersect(From,Forward,Range,Radii,false,&Flight);
		if (Straight.Mob>=0) { return Straight; }

		// A redirected follow-up keeps the same target and cargo radii.
		FPick Best=Straight;
		double BestAlignment=FMath::Cos(FMath::DegreesToRadians(24.));
		const float Reach=FMath::Min(Range,1200.f);
		for (int32 Index=0;Index<Mobs.Num();++Index)
		{
			const FParcel& P=Mobs[Index];
			if (!P.Alive() || Flight.Crossed(P.Id)) { continue; }
			const FVector Delta=P.Center()-From;
			if (Delta.SizeSquared()>FMath::Square(Reach)) { continue; }
			const FVector Direction=Delta.GetSafeNormal();
			const double Alignment=FVector::DotProduct(Direction,Forward);
			if (Alignment<BestAlignment) { continue; }
			const FPick Candidate=Intersect(From,Direction,Reach,Radii,false,&Flight);
			if (Candidate.Mob!=Index) { continue; }
			if (Alignment==BestAlignment && Best.Mob>=0 &&
				(Candidate.Distance>Best.Distance || (Candidate.Distance==Best.Distance && P.Id>Mobs[Best.Mob].Id))) { continue; }
			Best=Candidate;
			BestAlignment=Alignment;
		}
		return Best;
	}

	// Camera cutaway only. The HUD sends hidden contacts to its direction cues;
	// movement, live contacts and damage still run against the original actors.
	bool FSimulation::BetweenHeroAndCamera(const FParcel& P) const
	{
		const FVector Forward=Input.Ray.GetSafeNormal2D();
		const FVector Offset=P.Pos-Input.Hero;
		// A runner can finish its leap 23 cm past the player in either
		// direction. Test the whole overlap, even if its centre has just
		// crossed the shoulder plane. The hovering kiosk is much larger:
		// its underside can cover the camera with its centre still ahead.
		// Keep normal front targets visible at the edge of the walkable area.
		const double Overlap=P.Type==EKind::Boss ? Kind(P.Type).Radius : 48.;
		if (FVector::DotProduct(Offset,Forward)>=0. && Offset.SizeSquared2D()>FMath::Square(Overlap)) { return false; }

		// Rounded local bounds of the assembled Cast models, including the
		// ears, wings and claws that extend beyond the combat hit volumes.
		struct FProfile { double Back,Front,Side,Height; };
		static constexpr FProfile Profiles[]={
			{90,46,67,158}, {107,50,115,120}, {135,89,136,202},
			{98,95,135,181}, {139,144,317,518}, {107,50,115,120},
			{62,50,62,116}, {75,69,102,160}, {110,108,126,224}
		};
		static_assert(UE_ARRAY_COUNT(Profiles)==KindCount);
		const FProfile& Size=Profiles[int32(P.Type)];
		const FBlock Hull={FVector((Size.Front-Size.Back)*.5,0,Size.Height*.5),
			FVector((Size.Front+Size.Back)*.5,Size.Side,Size.Height*.5),-1.f};
		const FVector Base=P.Base(); // Follows hover and lunge height.
		const FQuat Rotation=FRotator(0,P.Yaw,0).Quaternion();
		const FVector Eye=Rotation.UnrotateVector(Input.View-Base);
		const FVector Right=FVector::CrossProduct(FVector::UpVector,Forward);
		const double Side=FMath::Clamp(FVector::DotProduct(Input.Origin-Input.Hero,Right),-34.,34.);
		const FVector Shoulder=Input.Hero+Right*Side+FVector(0,0,38);
		// The two finite segments cover the torso and the raised hand. Do
		// not extend the test beyond the player to the crosshair target.
		float Unused=0;
		return TraceBlock(Eye,Rotation.UnrotateVector(Input.Hero-Base),Hull,14.f,Unused) ||
			TraceBlock(Eye,Rotation.UnrotateVector(Shoulder-Base),Hull,14.f,Unused);
	}

	FVector FSimulation::SweepAxis(const FPick& Hit) const
	{
		// An even fan is centred on the crosshair, including a graze on the
		// side of a large enemy. Do not snap both rays towards its centre.
		const FVector Point=SplitCount()%2==0 && Mobs.IsValidIndex(Hit.Mob)?Mobs[Hit.Mob].Center():Hit.Point;
		const FVector Direction=(Point-Input.Origin).GetSafeNormal();
		return Direction.IsNearlyZero()?Input.Ray:Direction;
	}

	float FSimulation::SweepReach(const FPick& Hit,const FVector& From) const
	{
		// The surface on the centre line can lie between the two winds.
		// Let each ray test its own obstruction, including the edge of a crate.
		if (SplitCount()>0 && Hit.Box!=INDEX_NONE) { return SweepRange; }
		const FVector Goal=Mobs.IsValidIndex(Hit.Mob)?Mobs[Hit.Mob].Center():Hit.Point;
		return FMath::Min(SweepRange,float(FVector::Distance(From,Goal)));
	}

	// Predict the straight path at the current positions. Skip empty space analytically,
	// then check the same visible eye-to-body contact used by the moving vortex.
	static float VortexEntry(const FSimulation& S,const FParcel& P,const FVector& From,const FVector& Dir,float Limit,float Radius)
	{
		if (!P.Alive()) { return FLT_MAX; }
		const FVector Center=P.Center();
		const double Touch=P.VortexReach(Radius);
		const float Entry=SphereAlong(From,Dir,Center,float(Touch));
		if (Entry>Limit) { return FLT_MAX; }
		constexpr float Step=VortexSpeed*MaxStepSeconds;
		float D=FMath::Min(Limit,Step*FMath::Max(1,FMath::CeilToInt(Entry/Step)));
		for (;;)
		{
			const FVector Eye=From+Dir*D;
			if (FVector::DistSquared(Center,Eye)>Touch*Touch) { return FLT_MAX; }
			if (S.Visible(Eye,Center)) { return D; }
			if (D>=Limit) { return FLT_MAX; }
			D=FMath::Min(Limit,D+Step);
		}
	}

	static float VortexStop(const FSimulation& S,const FVector& From,const FVector& Dir,float Limit,float Radius)
	{
		for (const FParcel& Other:S.Mobs)
		{
			if (Limit<=VortexBrakeDistance) { break; }
			const float Entry=VortexEntry(S,Other,From,Dir,Limit,Radius);
			if (Entry<Limit) { Limit=FMath::Min(Limit,Entry+VortexBrakeDistance); }
		}
		return Limit;
	}

	bool FSimulation::InWave(const FParcel& P,const FVector& From,const FVector& Dir,float Reach,float SizeScale) const
	{
		if (!P.Alive() || FVector::DotProduct(P.Center()-From,Dir)<0.) { return false; }
		const float Radius=VortexBaseRadius*SizeScale;
		float Limit=FMath::Min(Reach,SweepRange);
		if (SphereAlong(From,Dir,P.Center(),float(P.VortexReach(Radius)))>Limit) { return false; }
		if (Dir.Z<0.) { Limit=FMath::Min(Limit,FMath::Max(0.f,float(-From.Z/Dir.Z)-1.f)); }
		const FVector End=From+Dir*Limit;
		for (const FBlock& B:Boxes)
		{
			float Hit=0.f;
			if (TraceBlock(From,End,B,0,Hit)) { Limit=FMath::Min(Limit,FMath::Max(0.f,Hit-1.f)); }
		}
		Limit=VortexStop(*this,From,Dir,Limit,Radius);
		return VortexEntry(*this,P,From,Dir,Limit,Radius)<=Limit;
	}

	bool FSimulation::CanSweep(const FParcel& P) const
	{
		if (BetweenHeroAndCamera(P) || !Visible(Input.Hero+FVector(0,0,33),Input.Origin)) { return false; }
		const FPick Pick=Aim();
		return InWaveFan(P,SweepAxis(Pick),SweepReach(Pick,Input.Origin),&Pick);
	}

	bool FSimulation::InWaveFan(const FParcel& P,const FVector& Axis,float Reach,const FPick* Pick) const
	{
		if (!P.Alive() || FVector::DotProduct(P.Center()-Input.Origin,Axis)<0.) { return false; }
		if (SplitCount()==0 && !Has(EPerk::SeekingShot))
		{
			return InWave(P,Input.Origin,Axis,Reach,ProjectileScale());
		}
		return PredictVortex(&P,INDEX_NONE,Input.Origin,Axis,Reach,Pick);
	}

	bool FSimulation::CanReachBox(const FPick& B) const
	{
		if (!Boxes.IsValidIndex(B.Box) || !Boxes[B.Box].Sealed()) { return false; }
		if (Current!=ETool::Tide) { return true; }
		const FVector Anchor=Input.Hero+FVector(0,0,33);
		const FVector From=Visible(Anchor,Input.Origin)?Input.Origin:Anchor;
		const FVector To=B.Point-From;
		if (SplitCount()>0)
		{
			const FVector Axis=From.Equals(Input.Origin)?SweepAxis(B):To.GetSafeNormal();
			return PredictVortex(nullptr,B.Box,From,Axis,SweepRange,nullptr);
		}
		const float Distance=float(To.Size());
		const float Radius=VortexBaseRadius*(ProjectileScale());
		return Distance<=SweepRange && VortexStop(*this,From,To.GetSafeNormal(),Distance,Radius)>=Distance;
	}

	FPick FSimulation::Aim() const
	{
		const FVector Anchor=Input.Hero+FVector(0,0,33);
		const FVector Offset=Input.Origin-Anchor;
		// When walking into a wall the hand can be inside it. Test the short arm segment first.
		if (!Visible(Anchor,Input.Origin))
		{
			FPick Contact=Intersect(Anchor,Offset.GetSafeNormal(),Offset.Size()+1);
			if (Contact.Mob>=0 && Contact.bCore)
			{
				const FPick Camera=Intersect(Input.View,Input.Ray,6800,{},true);
				Contact.bAimedCore=Camera.Mob==Contact.Mob && Camera.bCore;
			}
			return Contact;
		}
		const FPick Camera=Intersect(Input.View,Input.Ray,6800,{},true);
		FVector ToAim=Camera.Point-Input.Origin;
		if (FVector::DotProduct(Input.Ray,ToAim)<-5 && Camera.Mob<0)
		{
			return Intersect(Input.Origin,Input.Ray,6800);
		}
		// Recheck from the actual tool so shoulder peeking cannot pass through solid cover.
		const FPick Line=Intersect(Input.Origin,ToAim.GetSafeNormal(),ToAim.Size()+120);
		if (Camera.Mob>=0 && Line.Mob==Camera.Mob)
		{
			FPick Resolved=Line;
			Resolved.bAimedCore=Resolved.bCore=Camera.bCore;
			return Resolved;
		}
		return Line;
	}

	const FParcel* FSimulation::Focus(bool bNearest) const
	{
		const FParcel* Best=nullptr;
		double Lowest=DBL_MAX;
		for (const auto& P:Mobs)
		{
			if (!P.Alive() || !ViewVisible(Input.View,P.Center()) || !Visible(Input.Hero+FVector(0,0,30),P.Center())) { continue; }
			const FVector To=P.Center()-Input.View;
			const double Dot=FVector::DotProduct(To.GetSafeNormal(),Input.Ray);
			const double R=FVector::Dist2D(P.Pos,Input.Hero);
			const double Score=(1-Dot)*(bNearest?150:1150)+R;
			if (Score<Lowest) { Best=&P; Lowest=Score; }
		}
		return Best;
	}

	const FParcel* FSimulation::AssistTarget(int32 Id) const
	{
		if (State!=EState::Fight || Id==INDEX_NONE) { return nullptr; }
		const int32 Index=Mobs.IndexOfByPredicate([Id](const FParcel& P){ return P.Id==Id; });
		if (Index==INDEX_NONE) { return nullptr; }
		const FParcel& P=Mobs[Index];
		const FVector Anchor=Input.Hero+FVector(0,0,33);
		const FVector Centre=P.Center();
		if (!P.Alive() || BetweenHeroAndCamera(P) ||
			FVector::DotProduct(Centre-Input.View,Input.Ray)<=0. ||
			FVector::DotProduct(P.Pos-Input.Hero,Input.Ray.GetSafeNormal2D())<-10. ||
			!ViewVisible(Input.View,Centre) || !Visible(Anchor,Centre) || !Visible(Anchor,Input.Origin)) { return nullptr; }

		// Check the proposed sightline before rotating the view. A nearer parcel
		// can hide the target even when neither segment crosses a solid crate.
		const FVector Spot=Current==ETool::Tide ? Centre : P.Core();
		const FVector ToSpot=Spot-Input.View;
		const FPick Camera=Intersect(Input.View,ToSpot.GetSafeNormal(),6800,{},true);
		if (Camera.Mob!=Index) { return nullptr; }
		const FVector ToAim=Camera.Point-Input.Origin;
		if (Current==ETool::Tide)
		{
			const FVector Delta=Centre-Input.Origin;
			const FVector Axis=(SplitCount()%2?ToAim:Delta).GetSafeNormal();
			return InWaveFan(P,Axis,float(Delta.Size())) ? &P : nullptr;
		}
		const FPick Line=Intersect(Input.Origin,ToAim.GetSafeNormal(),ToAim.Size()+120);
		return Line.Mob==Index ? &P : nullptr;
	}

	const FParcel* FSimulation::FocusAfterLook() const
	{
		if (State!=EState::Fight) { return nullptr; }
		// Preserve the player's choice on a direct pick, including a body
		// hit just outside the small cone around the face of a large parcel.
		const int32 Under=Aim().Mob;
		if (Mobs.IsValidIndex(Under))
		{
			if (const FParcel* Picked=AssistTarget(Mobs[Under].Id)) { return Picked; }
		}
		// A slight miss after a deliberate turn must not send the view back
		// across the room to a closer target from the previous selection.
		const FParcel* Best=nullptr;
		double Cosine=FMath::Cos(FMath::DegreesToRadians(5.));
		for (const FParcel& P:Mobs)
		{
			if (!P.Alive()) { continue; }
			const FVector Spot=Current==ETool::Tide ? P.Center() : P.Core();
			const double Facing=FVector::DotProduct((Spot-Input.View).GetSafeNormal(),Input.Ray);
			if (Facing<Cosine || (Best && Facing==Cosine && P.Id>Best->Id) || !AssistTarget(P.Id)) { continue; }
			Best=&P;
			Cosine=Facing;
		}
		return Best;
	}

	const FParcel* FSimulation::NextFocus(int32 FromId,
		const TFunction<bool(const FParcel&)>& OnScreen) const
	{
		if (State!=EState::Fight) { return nullptr; }
		const FParcel* Selected=AssistTarget(FromId);
		const int32 AimIndex=Aim().Mob;
		const FParcel* Under=Mobs.IsValidIndex(AimIndex) ? &Mobs[AimIndex] : nullptr;
		const FParcel* Active=Selected ? Selected : (Under ? Under : Focus());
		const FParcel* Best=nullptr;
		double BestTurn=DBL_MAX;
		double BestDistance=DBL_MAX;
		const double StartYaw=Selected ? (Selected->Center()-Input.View).Rotation().Yaw : 0.;
		for (const FParcel& P:Mobs)
		{
			// A second press during the pan must not bounce back to the old reticle.
			if (&P==Active || &P==Under || !P.Alive() || (OnScreen && !OnScreen(P)) || !AssistTarget(P.Id)) { continue; }
			const FVector To=P.Center()-Input.View;
			// Start with a small turn. Repeated requests cycle around the chosen
			// direction rather than oscillating between the closest two candidates.
			const double Turn=Selected ? FRotator::ClampAxis(To.Rotation().Yaw-StartYaw) :
				1.-FVector::DotProduct(To.GetSafeNormal(),Input.Ray);
			const double Distance=To.SizeSquared();
			if (!Best || Turn<BestTurn ||
				(Turn==BestTurn && (Distance<BestDistance || (Distance==BestDistance && P.Id<Best->Id))))
			{
				Best=&P;
				BestTurn=Turn;
				BestDistance=Distance;
			}
		}
		return Best;
	}
}
