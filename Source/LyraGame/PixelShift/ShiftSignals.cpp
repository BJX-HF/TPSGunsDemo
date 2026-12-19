#include "PixelRun.h"
#include "ShiftCoin.h"
#include "ShiftBalance.h"

#include "PixelShiftDepot.h"
#include "PixelShiftStage.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"
#endif

using namespace Shift;

FShiftSteering::FShiftSteering(const FFlight& F)
{
	if (!F.bSeeking || !F.bTurned || F.bStationary || F.Velocity.IsNearlyZero()) { return; }
	const auto& Arc=F.SplitPath;
	const FVector Axis=Arc.Length>0.f?Arc.Direction(Arc.Length):F.LaunchAxis.GetSafeNormal();
	if (Axis.IsNearlyZero()) { return; }
	const FVector Origin=Arc.Length>0.f?Arc.Point(Arc.Length):F.Landing;
	const double Alignment=FVector::DotProduct(Axis,F.Velocity.GetSafeNormal());
	Angle=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Alignment,-1.,1.)));
	SideCm=FVector::CrossProduct(F.Pos-Origin,Axis).Size();
	bVisible=Angle>=2.5 || SideCm>=8.;
}

namespace ShiftInk
{
	using EForm=FShiftBurst::EForm;
	constexpr int32 MaxSignals=300;
	const FColor White(255,250,231), Mint(88,255,223), Amber(255,198,53), Red(255,65,52);
	const FColor Ice(170,240,255), Blue(55,154,242), Coral(255,115,83);
	const FColor Honey(255,232,134), Copper(228,106,24), Surf(25,166,178), Foam(187,255,242);
	const FColor Shell(38,55,78);
	const FColor Voltage(100,221,255), Indigo(49,43,171), Peach(255,167,116), Mist(201,210,225);
	const FColor Flame(255,103,15), Charcoal(75,28,42);
	const FColor Lilac(211,180,255), Violet(118,67,232);

	void Stroke(FPixelRun& Run,FVector From,FVector To,double Width,FColor Tint)
	{
		const FVector Delta=To-From;
		if (Delta.SizeSquared()<1. || Width<.35) { return; }
		Run.Mark(TEXT("Chip"),(From+To)*.5,FVector(Delta.Size(),Width,Width),Tint,Delta.Rotation());
	}

	// The break between these four highlights keeps the face visible even
	// when a seal and a second contact occupy the same part of the screen.
	void Rim(FPixelRun& Run,FVector Center,FRotator Face,double Radius,FVector Size,FColor Tint)
	{
		for (int I=0;I<4;++I)
		{
			const FVector Edge=Center+Face.Quaternion().GetAxisZ()*Radius;
			Run.Mark(TEXT("Chip"),Edge,Size,Tint,Face);
			Face.Roll+=90.;
		}
	}

	// Use distance along the original branch, including the section after the
	// bend. A lock can end the bend early. Never extrapolate its discarded arc.
	struct FTravelFrame
	{
		FVector Pos;
		FVector Direction;
	};

	double TrailDistance(const FFlight& F)
	{
		const auto& Arc=F.SplitPath;
		if (F.bBounced || Arc.Length<=0.f) { return FVector::Distance(F.Pos,F.Landing); }
		return Arc.Length+FVector::Distance(F.Pos,Arc.Point(Arc.Length));
	}

	FTravelFrame Behind(const FFlight& F,double Travel,double Back)
	{
		const auto& Arc=F.SplitPath;
		const double At=FMath::Max(0.,Travel-Back);
		if (!F.bBounced && Arc.Length>0.f && At<=Arc.Length)
		{
			return {Arc.Point(At),Arc.Direction(At)};
		}
		const FVector Along=F.Velocity.GetSafeNormal();
		return {F.Pos-Along*FMath::Min(Travel,Back),Along};
	}

	bool TurnedVortex(const FFlight& F)
	{
		return F.bSeeking && F.bTurned && FShiftSteering(F).bVisible;
	}

	// Reconstruct only the portion traversed by the simulation. A fast cast
	// may cross all four metres, or hit cover, before its first rendered frame.
	void SampleWake(TArray<FShiftBurst>& Particles,const FFlight& F)
	{
		const bool Split=F.bSecondary;
		const bool GuidedWave=F.Type==EShot::Wave && F.bSeeking;
		const bool LargeShot=F.Type==EShot::Shot && F.SizeScale>1.f && !Split;
		const auto& Arc=F.SplitPath;
		if (!GuidedWave && !F.bTurned && !Split && !LargeShot && Arc.Length<=0.f) { return; }
		auto* Trail=Particles.FindByPredicate([&F](const FShiftBurst& B)
		{
			return B.Form==EForm::Wake && B.Recipient==F.Id;
		});
		if (!Trail)
		{
			Trail=&Particles.AddDefaulted_GetRef();
			Trail->Form=EForm::Wake;
			Trail->Recipient=F.Id;
			Trail->bSecondary=Split;
			Trail->End=F.Type==EShot::Wave?.050f:(LargeShot?.096f:.082f);
			Trail->Path.Reserve(8);
			Trail->Path.Add(F.Landing);
		}
		auto& Path=Trail->Path;
		const bool NewArc=Arc.Length>Trail->SampledArc;
		if (NewArc)
		{
			Trail->SampledArc=Arc.Length;
			const int32 Segments=FMath::Clamp(FMath::CeilToInt(6.f*Arc.Length/SplitLength),2,6);
			Path.Reset();
			for (int32 I=0;I<=Segments;++I) { Path.Add(Arc.Point(double(Arc.Length)*I/Segments)); }
		}
		const double Spacing=GuidedWave?49.:(F.Type==EShot::Coin?38.:(F.Type==EShot::Wave?90.:72.));
		const bool AtTangent=!NewArc && Arc.Length>0.f && Path.Last().Equals(Arc.Point(Arc.Length),.25);
		if (Path.Last().Equals(F.Pos,.25) || (!NewArc && !AtTangent && Path.Num()>1 &&
			FVector::DistSquared(Path.Last(1),Path.Last())<Spacing*Spacing))
		{
			Path.Last()=F.Pos;
		}
		else
		{
			if (Path.Num()==8) { Path.RemoveAt(0,1,EAllowShrinking::No); }
			Path.Add(F.Pos);
		}
		Trail->Ink=F.bTurned?Mint:(LargeShot?Amber:Coral);
		if (GuidedWave)
		{
			const bool Bent=TurnedVortex(F);
			Trail->Device=ETool::Tide;
			Trail->Velocity=F.Velocity.GetSafeNormal();
			Trail->Ink=Bent?Mint:((Split || Arc.Length>0.f)?Coral:FColor::Transparent);
			Trail->End=Bent?.14f:.050f;
		}
		Trail->Scale.X=(Split?3.6:(LargeShot?4.3:5.2))*F.SizeScale;
		Trail->T=0;
	}

	void FinishWakes(TArray<FShiftBurst>& Particles,const FSimulation& Sim)
	{
		for (const FSplitTrace& Trace:Sim.CompletedSplits)
		{
			// The same id may still represent a stationary vortex or a bounce.
			// Only the initial leg belongs to this strip.
			FFlight F;
			F.Id=Trace.Id;
			F.Type=Trace.Type;
			F.SizeScale=Trace.SizeScale;
			F.bSecondary=Trace.bSecondary;
			F.SplitPath=Trace.SplitPath;
			F.Landing=Trace.SplitPath.Origin;
			F.Pos=Trace.End;
			F.bTurned=Trace.bTurned;
			SampleWake(Particles,F);
		}
	}

	void VortexWake(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		const int32 Last=B.Path.Num()-1;
		if (Last<1) { return; }
		const auto& Input=Run.Sim.Input;
		const FVector Drop(0,0,12.);
		const FVector Tip=B.Path.Last()-Drop;
		const FVector FromView=Tip-Input.View;
		const double Depth=FVector::DotProduct(FromView,Input.Ray);
		if (Depth<=185. || Tip.Z<20.) { return; }
		const double Scale=FMath::Clamp(Depth/660.,.35,1.15)*(1.-T*T);
		const int32 Segments=B.bSecondary && Compact?1:3;
		const bool Outline=!Compact && !B.bSecondary;
		for (int32 I=Last;I>0 && Last-I<Segments;--I)
		{
			const FVector A=B.Path[I]-Drop,C=B.Path[I-1]-Drop;
			if (C.Z<20. || FVector::DotProduct(C-Input.View,Input.Ray)<140.) { break; }
			const double W=Scale*(1.-.22*(Last-I))*(B.bSecondary?.61:1.);
			const FVector End=FMath::Lerp(A,C,.92);
			const FVector Lift=Outline?(Input.View-(A+C)*.5).GetSafeNormal()*(5.*W):FVector::ZeroVector;
			if (Outline) { Stroke(Run,A,End,10.*W,Shell); }
			Stroke(Run,A+Lift,End+Lift,5.5*W,Mint);
		}
		if (!Outline) { return; }
		// Only project the observed tangent. A head-on track has no
		// meaningful screen direction and gets no arrow.
		const FVector Eye=FromView.GetSafeNormal();
		const FVector Tangent=B.Velocity-Eye*FVector::DotProduct(Eye,B.Velocity);
		if (Tangent.SizeSquared()<.005) { return; }
		const FVector Dir=Tangent.GetSafeNormal();
		const FVector Side=FVector::CrossProduct(Eye,Dir);
		const FVector Head=Tip-Eye*(7.*Scale);
		for (double Sign:{-1.,1.})
		{
			Stroke(Run,Head,Head+(Side*(Sign*10.)-Dir*14.)*Scale,5.6*Scale,Foam);
		}
	}

	void Wake(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		if (B.Ink==FColor::Transparent) { return; }
		if (B.Device==ETool::Tide && B.Ink==Mint) { VortexWake(Run,B,T,Compact); return; }
		const int32 Last=B.Path.Num()-1;
		for (int32 I=Last;I>0;--I)
		{
			const double Strength=double(I)/Last;
			const FVector A=B.Path[I],C=B.Path[I-1];
			const double Width=B.Scale.X*(1.-T*T)*(.36+.64*Strength);
			const bool Guided=B.Ink==Mint;
			Stroke(Run,A,FMath::Lerp(A,C,.50+.35*Strength),Width,
				I!=Last?B.Ink:(B.Ink==Mint?Ice:Honey));
			// Wet floor reflections can swallow the pale guidance track. A
			// stepped teal pixel at the sampled bends preserves the direction.
			if (Guided && !B.bSecondary && I!=Last && (Last-I)%2==1)
			{
				const FRotator Facing=(A-C).Rotation();
				Run.Mark(TEXT("Chip"),A,FVector(7.,9.,9.)*(1.-T),Surf,Facing);
			}
		}
	}

	void Pierce(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		// These endpoints come from two real contacts by a single shot.
		const FVector Start=B.Pos,End=B.Pos+B.Velocity;
		const double Fade=1.-T*T;
		const FVector Head=FMath::Lerp(Start,End,FMath::Clamp(T*2.35f,0.f,1.f));
		// Reserve a blue-white double chevron for a confirmed pass through.
		// Coral lines already identify the extra side shots.
		Stroke(Run,Start,End,3.7*Fade,Blue);
		Stroke(Run,Head,FMath::Lerp(Start,Head,.76),6.4*Fade,Ice);
		FRotator Face=B.Velocity.Rotation();
		const double Size=FMath::Clamp(FVector::Distance(End,Run.Sim.Input.View)/900.,.30,1.36);
		const FQuat Frame=(End-Run.Sim.Input.View).Rotation().Quaternion();
		const FVector Right=Frame.GetAxisY(),Up=Frame.GetAxisZ();
		for (int I=0;I<2;++I)
		{
			const FVector Tip=End-Frame.GetAxisX()*12.+Right*((29.+I*16.+9.*T)*Size);
			for (int Side:{-1,1})
			{
				Stroke(Run,Tip,Tip+(-Right+Up*Side)*(11.*Size),6.*Size*Fade,I?Ice:Blue);
			}
		}
		Face.Roll=45;
		Run.Mark(TEXT("Glint"),Head,FVector(.75,1.1,1.1)*Fade,Ice,Face);
	}

	void CoinTrace(FPixelRun& Run,const FVector& Origin,const FVector& End,double Scale,bool Compact)
	{
		// The second leg is a straight physical flight. A dark rim and a
		// gold centre preserve that line across white decks and blue arcs.
		const FVector Delta=End-Origin;
		const FVector Front=(Run.Sim.Input.View-(Origin+End)*.5).GetSafeNormal();
		const int32 Steps=Compact?2:4;
		for (int I=0;I<Steps;++I)
		{
			const double W=Scale*(.66+.34*(I+1)/Steps);
			const FVector A=Origin+Delta*(double(I)/Steps);
			const FVector D=Origin+Delta*((I+.90)/Steps);
			if (!Compact) { Stroke(Run,A,D,16.*W,Charcoal); }
			const FVector Lift=Front*(8.*W);
			Stroke(Run,A+Lift,D+Lift,10.*W,I==Steps-1?Honey:Amber);
		}
	}

	void Bounce(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		// The coin already arrived. Keep its final face at the true hit
		// while the trace clears from the first contact towards the second.
		const FVector End=B.Pos+B.Velocity;
		const double Fade=B.Scale.X*(1.-FMath::SmoothStep(.22,1.,double(T)));
		CoinTrace(Run,B.Pos+B.Velocity*(.79*T*T),End,Fade,Compact);
		FRotator Face=(End-Run.Sim.Input.View).Rotation();
		Face.Roll=19.+T*91.;
		const FVector At=End-Face.Vector()*(14.*B.Scale.X);
		if (B.Device!=ETool::Gemini)
		{
			// Other payloads share the rebound trail but never flash a coin face.
			Run.Mark(TEXT("Glint"),At,FVector(1.7,2.4,1.7)*Fade,B.Device==ETool::Tide?Ice:Amber,Face);
			return;
		}
		Run.Mark(TEXT("Coin"),At,FVector(2.75*CoinMotion::LaunchScale*Fade),FColor::Transparent,Face);
		if (!Compact)
		{
			Run.Mark(TEXT("Glint"),At+Face.Quaternion().GetAxisZ()*(18.*Fade),
				FVector(.48,2.4,1.6)*Fade,White,Face);
		}
	}

	// Nested voxel stars use a smaller, nearer white cut and a saturated
	// edge. Flat white alone disappears against the ice and sky.
	void Spark(FPixelRun& Run,FVector Point,FRotator Face,double Scale,FColor Tint,double Stretch=1.)
	{
		if (Scale<.08) { return; }
		Run.Mark(TEXT("Glint"),Point,FVector(.5,Stretch,1.)*Scale,Tint,Face);
		Run.Mark(TEXT("Glint"),Point-Face.Vector()*(2.5*Scale),FVector(.35,.64*Stretch,.66)*Scale,White,Face);
	}

	// Only actual splash victims and removed bolts emit these signals. Neither
	// endpoint is an emitter pose. Forks use the two normal rays instead.
	FShiftBurst LinkSignal(const FFeedback& E)
	{
		const bool bCut=E.What==EPulse::Intercept;
		FShiftBurst B;
		B.Form=bCut?EForm::Intercept:EForm::Spread;
		B.Pos=E.Pos;
		B.Velocity=E.Pos-E.End;
		B.Recipient=bCut?E.FlightId:E.Who;
		B.PerkSource=E.PerkSource;
		B.Emitter=E.EffectId;
		B.Ink=FShiftLabel::Tone(E);
		B.Scale.Y=bCut?0.:Kind(E.Source).Radius+5.;
		B.End=.17f;
		return B;
	}

	void DrawLink(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const FVector View=B.Pos-Run.Sim.Input.View;
		const double Depth=FVector::DotProduct(View,Run.Sim.Input.Ray);
		if (Depth<=75.) { return; }
		const FRotator Face=View.Rotation();
		const double Scale=FMath::Clamp(Depth/950.,.29,1.45);
		const double Fade=Scale*(1.-T*T);
		const FVector From=B.Pos-B.Velocity;
		if (B.Form==EForm::Intercept)
		{
			Stroke(Run,FMath::Lerp(From,B.Pos,double(T)),B.Pos,5.*Fade,B.Ink);
			Run.Mark(TEXT("InterceptChip"),B.Pos,FVector(Scale*(1.-T*T)),FColor::Transparent,Face);
			return;
		}
		// The radial streaks originate at the shared landing point. Draw
		// only the spokes that reached another enemy, never a warning ring.
		const FVector Edge=B.Pos-Face.Vector()*FMath::Min(B.Scale.Y,Depth*.16);
		Stroke(Run,FMath::Lerp(From,Edge,double(T)),Edge,8.*Fade,B.Ink);
		Spark(Run,Edge,Face,2.*Fade,B.Ink);
	}

	void Arc(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		// Strike immediately. The brief second pulse begins at 214 ms,
		// after even the longest coin impact (205 ms) has cleared.
		const FVector Axis=B.Rot.Vector();
		const FQuat Frame=B.Rot.Quaternion();
		const FVector Side=FVector::CrossProduct(Axis,B.Velocity).GetSafeNormal(UE_SMALL_NUMBER,Frame.GetAxisZ());
		const bool Second=T>=.62f;
		const double U=Second?(T-.62)/.38:T/.62;
		const double Power=Second?.94*(1.-FMath::SmoothStep(.28,1.,U)):1.-.85*FMath::SmoothStep(.14,.80,U);
		const double S=B.Scale.X;
		const double Length=B.Velocity.Size();
		const double Bend=FMath::Min(54.*S,Length*.18)*(Second?-.86:1.);
		// A depth-aligned arc would otherwise collapse to a single line
		// on the target. Lift the middle while keeping both true endpoints.
		const double Overlap=FMath::Abs(FVector::DotProduct(Axis,B.Velocity))/FMath::Max(Length,1.);
		const double Depth=FMath::SmoothStep(.54,.98,Overlap);
		const FVector Arch=Frame.GetAxisZ()*.52+Frame.GetAxisY()*(B.Spin*.85);
		// Give a simultaneous coin its own straight lane between targets.
		// Only the middle bends of the electricity move out of its way.
		const double Clear=B.Device==ETool::Gemini?FMath::Min(82.*S,.27*Length)*(1.-Depth):0.;
		const FVector Lift=Arch*(FMath::Min(155.*S,.58*Length)*Depth)+Side*(B.Spin*Clear);
		const double W=S*Power;
		constexpr double Steps[]={0.,.20,.37,.55,.73,1.};
		constexpr double Bends[]={0.,.79,-.54,.96,-.61,0.};
		FVector From=B.Pos;
		for (int I=1;I<=5;++I)
		{
			const FVector To=B.Pos+B.Velocity*Steps[I]+Side*(Bends[I]*Bend)+Lift*(4.*Steps[I]*(1.-Steps[I]));
			if (!Compact) { Stroke(Run,From,To,18.*W,Indigo); }
			const FVector Offset=-Axis*(9.*W);
			Stroke(Run,From+Offset,To+Offset,11.*W,(I==(Second?4:2) && U<.44)?White:Voltage);
			if (!Compact && U<.78 && I==(Second?2:3))
			{
				const FVector Root=To+Offset;
				const FVector Joint=Root+Side*(.53*Bend)-B.Velocity*.036;
				Stroke(Run,Root,Joint,6.*W,Voltage);
				Stroke(Run,Joint,Joint+B.Velocity*.076+Side*(.19*Bend),4.*W,White);
			}
			From=To;
		}
		// A socket at the source and a taller spark at the receiving end.
		Run.Mark(TEXT("Chip"),B.Pos-Axis*(9.*W),FVector(12,17,17)*W,Voltage,B.Rot);
		FRotator Face=B.Rot;
		Face.Roll=Second?-23.:17.;
		Run.Mark(TEXT("ArcFork"),From-Axis*(12.*W),FVector(W),FColor::Transparent,Face);
	}

	// One vertical discharge per real weak-point strike. The source is
	// independent of the number of neighbours caught in the discharge.
	void Thunder(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		const FVector ToEye=Run.Sim.Input.View-B.Pos;
		const double Depth=FVector::DotProduct(-ToEye,Run.Sim.Input.Ray);
		if (Depth<=110.) { return; }
		const FVector Front=ToEye.GetSafeNormal();
		const FVector Side=FVector::CrossProduct(Front,B.Velocity).GetSafeNormal();
		const double Scale=FMath::Clamp(Depth/1120.,.32,1.6);
		const double Power=1.-FMath::SmoothStep(.14,.83,double(T));
		const double Width=Scale*Power;
		// A single angular kink near the contact reads differently from
		// the long, horizontal repeating zigzag of a chain arc.
		const double Length=FMath::Max(1.,B.Velocity.Size());
		const double Bend=FMath::Min(Length*.38,FMath::Min(B.Scale.X*.64,127.*Scale));
		const FVector Corner=B.Pos+B.Velocity*(Bend/Length);
		const FVector Edges[]={B.Pos,Corner-Side*(Bend*.32),
			Corner+B.Velocity*(.26*Bend/Length)+Side*(Bend*.31),B.Pos+B.Velocity};
		for (int32 I=0;I<3 && Width>.035;++I)
		{
			const FVector A=Edges[I],C=Edges[I+1];
			if (!Compact) { Stroke(Run,A,C,19.*Width,Violet); }
			const FVector Lift=Front*(10.*Width);
			Stroke(Run,A+Lift,C+Lift,9.*Width,Compact?Lilac:White);
		}
		// The diamond remains briefly after the stem fades. Keep the
		// main hit and its damage number visible below the final bend.
		const double Size=Scale*(1.-T*T);
		const FVector SparkPos=B.Pos+Front*(11.*Size)+FVector(0,0,19.*Size);
		Run.Mark(TEXT("SkySpark"),SparkPos,FVector(1.69*Size),FColor::Transparent,(-Front).Rotation());
	}

	void BladeCut(FPixelRun& Run,FShiftBurst& B,float T,bool Compact)
	{
		// Keep the cut on a charging target, even if it crosses the camera
		// in a few frames. A lethal hit uses the last real contact instead.
		const auto& S=Run.Sim;
		const auto* Target=S.Mobs.FindByPredicate([&B](const FParcel& P){ return P.Id==B.Recipient; });
		if (Target)
		{
			B.Pos=Target->Center();
			if (S.BetweenHeroAndCamera(*Target)) { return; }
		}
		const FVector View=B.Pos-S.Input.View;
		const double Depth=FVector::DotProduct(View,S.Input.Ray);
		if (Depth<=115. || !S.ViewVisible(S.Input.View,B.Pos)) { return; }

		// The tangent is fixed at contact. Only project it into the new
		// view, never infer the stroke direction from the camera or aim.
		const FVector Eye=View.GetSafeNormal();
		const FVector Tangent=B.Rot.Vector();
		const FQuat Face=View.Rotation().Quaternion();
		const FVector Up=Face.GetAxisZ(),Right=Face.GetAxisY();
		const double Along=FVector::DotProduct(Eye,Tangent);
		const FVector Across=Tangent-Eye*Along;
		const double Projection=Across.Size();
		const FVector Side=-B.Velocity.GetSafeNormal();
		const double Radius=FMath::Min(B.Scale.Y,Depth*.25);
		const double X=FVector::DotProduct(Side,Right)*.64;
		const double Z=FMath::Clamp(FVector::DotProduct(Side,Up)*.41-.22,-.51,-.12);
		const FVector At=B.Pos-Eye*(Radius+8.)+(Right*X+Up*Z)*Radius;
		const double Sweep=1.-FMath::Square(1.-T);
		// Trim only the decorative slash when a living face crosses the
		// reticle. The rotating mesh stays at its actual contact radius.
		const double AimGap=FVector::CrossProduct(View,S.Input.Ray).Size();
		const double Clear=Target && Target->Alive()?1.-FMath::SmoothStep(.5*Radius,1.25*Radius,AimGap):0.;
		const double Width=B.Scale.X*FMath::Clamp(Depth/680.,.28,1.12)*(1.-FMath::SmoothStep(.29,1.,double(T)))*
			(1.-.51*Clear);
		if (Projection<.065)
		{
			// A head-on blade has no reliable direction in the image.
			Run.Mark(TEXT("Glint"),At,FVector(.52,1.8,1.8)*Width,Mint,Face.Rotator());
			return;
		}
		const FVector Dir=Across/Projection;
		const FVector Normal=FVector::CrossProduct(Eye,Dir);
		const double Length=B.Scale.X*FMath::Min(Depth*.156,Radius*1.22)*FMath::Clamp(Projection*1.85,.18,1.);
		const FVector Tip=At+Dir*(Length*(.79*Sweep+.21));
		const FVector Tail=FMath::Lerp(At+Dir*(Length*(1.22*Sweep-.68)),Tip,.63*Clear);
		// A dark edge survives both pale flash and mint-coloured armour.
		// The narrow hot tip leads two much smaller, directional chips.
		const FVector Lift=-Eye*(9.*Width);
		Stroke(Run,Tail,Tip,17.*Width,Shell);
		Stroke(Run,Tail+Lift,Tip+Lift,9.5*Width,Mint);
		const FVector Hot=Lift-Eye*(5.*Width);
		Stroke(Run,FMath::Lerp(Tail,Tip,.56+.22*Clear)+Hot,Tip+Hot,5.5*Width,White);
		if (Compact || B.Scale.X<1. || Projection<.12 || Clear>.5) { return; }
		for (double Sign:{-1.,1.})
		{
			const FVector Out=Dir+Normal*(Sign*.51);
			const FVector Chip=Tip+Lift+Out*((6.+29.*Sweep)*Width);
			Stroke(Run,Chip,Chip+Out*((Sign>0?18.:11.)*Width),6.4*Width,Sign>0?Honey:Ice);
		}
	}

	void PerkHit(FPixelRun& Run,FShiftBurst& B,float T,bool Compact)
	{
		if (B.PerkSource==EPerkSource::Orbit) { BladeCut(Run,B,T,Compact); return; }
		if (B.PerkSource==EPerkSource::Trail)
		{
			// Stay at the victim's feet as it leaves the patch. A lethal
			// tick retains the last real foot position.
			if (const auto* Target=Run.Sim.Mobs.FindByPredicate([&B](const FParcel& P){ return P.Id==B.Recipient; }))
			{
				B.Pos=Target->Base();
			}
		}
		const FVector View=B.Pos-Run.Sim.Input.View;
		const double Depth=FVector::DotProduct(View,Run.Sim.Input.Ray);
		if (Depth<=85.) { return; }
		const FRotator Face=View.Rotation();
		const FVector Right=Face.Quaternion().GetAxisY(),Up=Face.Quaternion().GetAxisZ();
		const double Size=FMath::Clamp(Depth/1140.,.27,1.43);
		const double Fade=Size*(1.-T*T);
		const double Open=1.-FMath::Square(1.-T);
		const FVector At=B.Pos-Face.Vector()*FMath::Min(B.Scale.Y+5.,Depth*.16);
		if (B.PerkSource==EPerkSource::Trail)
		{
			// Bias the sparks towards the patch that dealt damage. Keep
			// them above the floor lines, clear of the yellow warning ring.
			const double Side=FMath::Clamp(FVector::DotProduct(-B.Velocity,Right),-.55*B.Scale.Y,.55*B.Scale.Y);
			const FVector Foot=B.Pos-View.GetSafeNormal2D()*(B.Scale.Y*.82)+Right*Side;
			for (int I=0;I<(Compact?2:3);++I)
			{
				const double Sign=I==2?0.:(I?1.:-1.);
				const FVector Ash=Foot+Right*(Sign*(11.+24.*Open)*Size)+
					FVector(0,0,13.+(I==2?62.:I?36.:46.)*Open*Size);
				Run.Mark(TEXT("Chip"),Ash,FVector(9,10,22)*Fade,I==2?Flame:Red,FRotator(0,Face.Yaw,Sign*19.));
			}
		}
		else if (B.PerkSource==EPerkSource::Thorns)
		{
			// A short reverse fan at the attacker. It is independent of the
			// equipped tool, with no additional damage or simulated projectile.
			const FVector Axis=B.Velocity.GetSafeNormal();
			for (int Side:{-1,1})
			{
				const FVector End=At+Right*(Side*(6.+22.*Open)*Size)+Up*(16.*Open*Size);
				Stroke(Run,End-Axis*(32.*Fade)-Right*(Side*17.*Fade),End,6.*Fade,Mint);
			}
			Run.Mark(TEXT("Glint"),At,FVector(.65,2.1,1.3)*Fade,Ice,Face);
		}
		else if (B.PerkSource==EPerkSource::Thunder)
		{
			// Only actual victims receive the small secondary spark.
			const FVector Edge=At+Right*(B.Scale.Y*.53)+Up*(Open*16.*Size);
			Run.Mark(TEXT("SkySpark"),Edge,FVector(1.08*Fade),FColor::Transparent,Face);
		}
		else if (B.PerkSource==EPerkSource::Drone || B.PerkSource==EPerkSource::Turret)
		{
			// A grounded support pulse is a short, warm streak. The flight
			// group uses thin cyan rays so their origins remain distinct.
			const FVector Source=B.Pos-B.Velocity;
			if (B.PerkSource==EPerkSource::Turret)
			{
				const double Retract=FMath::SmoothStep(.16,.84,double(T));
				const FVector Axis=B.Velocity.GetSafeNormal();
				const FVector Head=Source+B.Velocity*Retract;
				const FVector Tail=Head+Axis*FMath::Min(116.*Size,(Head-B.Pos).Size());
				const FRotator Along=B.Velocity.Rotation();
				// The long boss shot still connects to its real body contact when ten turrets fire.
				if (!Compact || !B.bSecondary) { Stroke(Run,Head,B.Pos,(Compact?2.5:4.3)*Fade,Copper); }
				Stroke(Run,Head,Tail,8.*Fade,Honey);
				if (T<.5f && !B.bSecondary) { Run.Mark(TEXT("Glint"),Source+Axis*8.,FVector(1.3,1.,1.)*Fade,Amber,Along); }
				Run.Mark(TEXT("Glint"),At,FVector(.57,1.8,1.8)*Fade,Peach,Face);
				return;
			}
			const FVector Start=Source+B.Velocity*(.83*FMath::SmoothStep(.45,1.,double(T)));
			if (!Compact) { Stroke(Run,Start,B.Pos,6.3*Fade,Surf); }
			const FVector Lift=-Face.Vector()*(3.5*Fade);
			Stroke(Run,Start+Lift,B.Pos+Lift,3.5*Fade,Ice);
			Run.Mark(TEXT("Glint"),At,FVector(.45,1.7,1.7)*Fade,Honey,Face);
		}
	}

	void Blast(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		// Broken hot fronts, never a filled fireball. The elevated wave
		// leaves the reticle, nearby feet and floor warnings unobstructed.
		const FQuat Frame=B.Rot.Quaternion();
		const FVector Right=Frame.GetAxisY(),Up=Frame.GetAxisZ(),Front=-Frame.GetAxisX();
		const double Depth=FVector::Distance(B.Pos,Run.Sim.Input.View);
		const double Radius=FMath::Min(B.Scale.X,Depth*.34);
		const double Open=1.-FMath::Square(1.-T);
		const double Reach=Radius*(.26+.69*Open);
		const double Heat=1.-FMath::SmoothStep(.29,1.,double(T));
		const double Width=FMath::Min(Radius*.084,Depth*.016)*Heat;
		const double Lower=FMath::SmoothStep(675.,1050.,Depth);
		const int32 Count=Compact?6:12;
		for (int32 I=0;I<Count;++I)
		{
			const double A=2.*UE_DOUBLE_PI*I/Count+.12;
			const double X=FMath::Cos(A),Y=FMath::Sin(A);
			if (Y<-.12 && Lower<.18) { continue; }
			const double Height=Y>0.?.62:.34+.06*Lower;
			const FVector Direction=Right*X+Up*(Y*Height);
			const FVector Tangent=-Right*Y+Up*(X*Height);
			const FVector Edge=B.Pos+Direction*Reach;
			const FVector Half=Tangent*(Reach*(Compact?.31:.184));
			if (Edge.Z-FMath::Abs(Half.Z)<35.+Width || !Run.Sim.Visible(B.Pos,Edge) ||
				!Run.Sim.Visible(B.Pos,Edge-Half) || !Run.Sim.Visible(B.Pos,Edge+Half)) { continue; }
			Stroke(Run,Edge-Half,Edge+Half,Width,Flame);
			if (!Compact)
			{
				const FVector Lip=Edge+Front*(Width*.49)+Direction*(Width*.35);
				Stroke(Run,Lip-Half*.86,Lip+Half*.65,Width*.57,T<.34f?Honey:Amber);
			}
		}
	}

	void SplashHit(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		const double S=B.Scale.X*(1.-T*T);
		const FVector Direction=B.Velocity.GetSafeNormal();
		const FVector At=B.Pos+Direction*(T*26.*B.Scale.X);
		if (B.Ink==Flame)
		{
			// Only an actual explosion victim lights up. Both edges flash on
			// the damage frame, independently of the expanding wave's age.
			const FVector Right=B.Rot.Quaternion().GetAxisY();
			const FVector Up=B.Rot.Quaternion().GetAxisZ();
			for (double Side:{-1.,1.})
			{
				const FVector Edge=B.Pos+Right*(Side*B.Scale.Y*(.72+.27*T));
				Stroke(Run,Edge-Up*(21.*S),Edge+Up*(21.*S),13.*S,Flame);
				if (!Compact) { Stroke(Run,Edge,Edge-Right*(Side*17.*S),10.*S,Honey); }
			}
			if (!Compact) { Stroke(Run,At-Direction*(54.*S),At,9.*S,Flame); }
			return;
		}
		Spark(Run,At,B.Rot,3.15*S,B.Ink,.70);
		Stroke(Run,At-Direction*(52.*S),At,9.*S,B.Ink);
	}

	void Fracture(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const double R=FMath::Min(B.Scale.X,FVector::Distance(B.Pos,Run.Sim.Input.View)*.13);
		const double Open=1.-FMath::Square(1.-T);
		FRotator Face=B.Rot;
		Face.Roll=23.*Open;
		const FVector At=B.Pos+FVector::UpVector*(R*(.5*Open-.85*T*T));
		Run.Mark(TEXT("BreakShards"),At,FVector(R*(.65+1.16*Open)/48.),FColor::Transparent,Face);
	}

	void Hurt(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const FRotator Face=Run.Sim.Input.Ray.Rotation();
		const FVector Right=Face.Quaternion().GetAxisY()*B.Spin,Up=Face.Quaternion().GetAxisZ();
		const FVector Start=Run.Sim.Input.Hero+Right*(28.+28.*T)+Up*18.;
		for (int I=0;I<3;++I)
		{
			const FVector A=Start+Right*(I*7.)+Up*((1.-I)*18.-15.*T);
			const FVector Tip=A+(Right*.8+Up*.45)*((27.-5.*I)*(1.-T*T));
			Stroke(Run,A,Tip,6.*(1.-T*T),I==1 && T<.36f?White:Red);
		}
	}

	// One bent sheet and a detached droplet. Carry the velocity along
	// the lip first, then kick upwards and break into foam.
	void Spray(FPixelRun& Run,FVector Base,FVector Out,FVector Curl,double Reach,double Strength,double Open)
	{
		const FVector Joint=Base+(Out*.52+Curl*.21+FVector::UpVector*.16)*Reach;
		const FVector Tip=Joint+(Out*.22+Curl*.32+FVector::UpVector*.51)*Reach;
		const FVector Drop=Tip+(Out*.31+Curl*.17+FVector::UpVector*(.19+.31*Open))*Reach;
		if (!Run.Sim.Visible(Base,Drop)) { return; }
		Stroke(Run,Base,Joint,15.*Strength,Surf);
		Stroke(Run,Joint,Tip,11.*Strength,Mint);
		Run.Mark(TEXT("Chip"),Drop,FVector(11.,11.,14.)*Strength,Foam);
	}

	void Vortex(FPixelRun& Run,const FFlight& F)
	{
		const double Radius=F.VortexRadius();
		const double Travel=F.Travelled+F.StationaryTime*VortexSpeed;
		const double Rise=FMath::Lerp(.08,1.,FMath::SmoothStep(0.,F.bSecondary?370.:305.,Travel));
		const double Fade=FMath::SmoothStep(0.,.13,double(F.Life));
		const double Scale=FMath::Max(.015,Rise*Fade);
		const FVector FromView=F.Pos-Run.Sim.Input.View;
		const double Depth=FVector::DotProduct(FromView,Run.Sim.Input.Ray);
		const double Near=FMath::SmoothStep(90.,565.,Depth);
		// Dense water occupies the bottom half. Split casts should
		// leave the reticle and a weak point behind the current readable.
		// Range is carried separately by foam at the real boundary below.
		const double Size=FMath::Sqrt(Radius/145.);
		const double HeightLimit=FMath::Clamp((F.Pos.Z-9.)/183.,.29,.89);
		const double Height=Scale*FMath::Min(HeightLimit,.24+.42*Near)*Size;
		const double Waist=(F.bSecondary?.385:.46)*FMath::Lerp(.53,1.,Near);
		const double Width=FMath::Min(Scale*Radius*Waist,Height*128.*Size)*.01;
		const double Drop=FMath::Min(Radius*.54*Scale,96.*Height+Scale*(F.bSecondary?18.:10.));
		const FVector Eye(F.Pos.X,F.Pos.Y,FMath::Max(92.*Height,F.Pos.Z-Drop));
		const float Angle=FMath::Fmod(Run.Sim.Age*492.f+float(F.Id%16)*83.f,360.f);
		const FVector Right=FVector::CrossProduct(FVector::UpVector,F.Velocity).GetSafeNormal();
		const double Tilt=F.bStationary?0.:FMath::DegreesToRadians(10.);
		const FQuat Spin=FRotator(0,-Angle,0).Quaternion();
		const FQuat Frame=Right.IsNearlyZero()?Spin:FQuat(Right,Tilt)*Spin;
		if (Depth>90.)
		{
			Run.Mark(TEXT("Vortex"),Eye,FVector(Width,Width,Height),FColor::Transparent,Frame.Rotator());
		}
		if (F.bStationary && !F.bSecondary && F.StationaryTime<.10f)
		{
			Run.Sfx(TEXT("Gather"),.24f,1.f,.28f);
		}
		if (Depth<110. || Scale<.21) { return; }
		// A pair of swept-back whitecaps makes the moving column read as
		// a projectile. Do not leave a long trail behind a guided turn.
		if (!F.bStationary && !F.bSecondary)
		{
			const FVector Forward=F.Velocity.GetSafeNormal();
			const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal();
			const double SpeedLine=FMath::Min(double(F.Travelled)*.72,TurnedVortex(F)?62.:131.);
			const double Reach=Width*86.;
			const auto JointAt=Behind(F,F.Travelled,SpeedLine*.45);
			const auto TailAt=Behind(F,F.Travelled,SpeedLine);
			for (double Sign:{-1.,1.})
			{
				const FVector Tip=Eye+Side*(Sign*Reach)+Forward*(Reach*.51);
				const FVector Joint=Eye+(JointAt.Pos-F.Pos)+Side*(Sign*Reach*1.28)+FVector(0,0,Sign*13.*Scale);
				const FVector Tail=Eye+(TailAt.Pos-F.Pos)+Side*(Sign*Reach*1.43)+FVector(0,0,Sign*22.*Scale);
				Stroke(Run,Tip,Joint,10.*Scale,Foam);
				Stroke(Run,Joint,Tail,7.*Scale,Blue);
			}
		}
		if (F.bStationary && F.StationaryTime<.19f && !F.bSecondary)
		{
			// Follow the two broken lips of the Blender mesh, not the much
			// larger damage radius. This keeps heavy, close splashes attached.
			const double U=F.StationaryTime/.19;
			const double Open=1.-FMath::Square(1.-U);
			const double Strength=FMath::Min(Scale,Depth/600.)*(1.-U*U);
			const double Reach=FMath::Min(Width*71.,Depth*.058)*(.71+.29*Open);
			for (int I=0;I<2;++I)
			{
				const FVector Out=Frame.RotateVector(FRotator(0,I?225.:79.5,0).Vector());
				const FVector Curl=FVector::CrossProduct(Out,FVector::UpVector);
				const FVector Lip=Eye+Out*((I?88.:80.)*Width)+FVector(0,0,(I?83.:74.5)*Height);
				if (Run.Sim.Visible(Eye,Lip)) { Spray(Run,Lip,Out,Curl,Reach,Strength,Open); }
			}
		}
		// A couple of loose spray pixels turn independently of the body.
		const int32 Chips=F.bSecondary?2:3;
		for (int32 I=0;I<Chips;++I)
		{
			const FRotator Orbit(0,-Angle*2.+360.*I/Chips,0);
			const FVector Axis=Orbit.Vector();
			const double Crest=FMath::Sin(FMath::DegreesToRadians(Angle*2.+I*83.));
			const FVector Point=F.Pos+Axis*(Radius*.96)+FVector(0,0,Crest*Radius*.10);
			const double Unit=F.bSecondary?4.:6.;
			if (FVector::DotProduct(Point-Run.Sim.Input.View,Run.Sim.Input.Ray)>185. && Run.Sim.Visible(F.Pos,Point))
			{
				Run.Mark(TEXT("Chip"),Point,FVector(Unit,Unit*2.4,Unit)*Scale,I%2?Ice:Mint,Orbit);
			}
		}
		if (!F.bStationary) { return; }
		const double Section=Radius*Radius-F.Pos.Z*F.Pos.Z;
		if (Section<=0.) { return; }
		const double Reach=FMath::Sqrt(Section);
		const int32 Flow=F.bSecondary?2:4;
		for (int32 I=0;I<Flow;++I)
		{
			const FRotator Orbit(0,-Angle+360.*I/Flow,0);
			const FVector Base=FVector(F.Pos.X,F.Pos.Y,5.)+Orbit.Vector()*(Reach*.96);
			if (Run.Sim.Visible(F.Pos,Base))
			{
				Run.Mark(TEXT("Chip"),Base,FVector(5.,FMath::Min(Reach*.22,32.),3.)*Scale,Surf,Orbit);
			}
		}
	}

	void Launch(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const float Open=1.f-FMath::Square(1.f-T);
		const float Fade=1.f-T*T;
		const FVector Axis=B.Rot.Vector();
		FRotator Face=B.Rot;
		if (B.Device==ETool::Falcon)
		{
			const FVector Hinge=B.Pos+Axis*(9.+10.*Open);
			const double S=B.Scale.X>1.?.89:.76;
			const FVector Scale(.68,.68+.33*Open,.65*Fade);
			Run.Mark(TEXT("RushWing"),Hinge,Scale*S,FColor::Transparent,B.Rot);
			Face.Roll=16.;
			Spark(Run,Hinge,Face,1.32*Fade*S,Coral,1.28);
			Stroke(Run,Hinge,Hinge+Axis*((52.-29.*Open)*S),8.*Fade*S,White);
			if (B.Scale.X>1.)
			{
				FRotator Burst=B.Rot;
				Burst.Roll=45.;
				Rim(Run,Hinge+Burst.Vector()*10.,Burst,(12.+10.*Open)*S,FVector(6,5,9)*Fade*S,Honey);
			}
			return;
		}
		const FVector Point=B.Pos+Axis*(13+31*Open);
		if (B.Device==ETool::Gemini)
		{
			Face.Roll=B.Spin*(8+53*Open);
			const double Size=.23+.131*Open;
			if (T<.62f) { Run.Mark(TEXT("SunSeal"),Point,FVector(Size),FColor::Transparent,Face); }
			Spark(Run,Point-Axis*9.,Face,1.91*Fade,Amber,1.27);
			for (int I=0;I<4;++I)
			{
				Face.Roll+=90.;
				const FVector Dir=Face.Quaternion().GetAxisZ();
				const FVector Base=Point+Dir*(7.+14.*Open);
				const FVector Tip=Base+Dir*(13.+7.*Open)+Axis*(18.+13.*Open);
				Stroke(Run,Base,Tip,5.4*Fade,I%2?Honey:Amber);
			}
			return;
		}
		// Three helical jets squeeze the flow into a bright leading point.
		// They break apart before the upright vortex finishes unfolding.
		const FVector Tip=B.Pos+Axis*(64.+78.*Open);
		const FVector Throat=B.Pos+Axis*(5.+62.*Open);
		Stroke(Run,Throat,Tip,13.*Fade,Ice);
		Spark(Run,Throat,Face,1.82*Fade,Blue,1.23);
		for (int I=0;I<3;++I)
		{
			Face.Roll=I*120.+Open*101.;
			const FVector Jet=Face.Quaternion().GetAxisZ();
			const FVector Twist=Face.Quaternion().GetAxisY();
			const FVector Edge=FMath::Lerp(Throat,Tip,.52)+Jet*(18.+10.*Open);
			Stroke(Run,Throat+Twist*9.,Edge,7.8*Fade,I?Mint:Blue);
			Stroke(Run,Edge,Tip-Twist*8.,6.*Fade,I?Foam:Ice);
			Run.Mark(TEXT("Chip"),Edge+Jet*(11.+11.*Open),FVector(11.,6.,6.)*Fade,I==1?Foam:Mint,Face);
		}
	}

	struct FContactArt
	{
		const TCHAR* Mesh;
		const TCHAR* Cue;
		float Duration;
		float Roll;
	};

	static FContactArt ContactArt(ETool Device,bool bCore)
	{
		if (bCore) { return {TEXT("CoreBurst"),TEXT("Core"),.14f,8.f}; }
		if (Device==ETool::Gemini) { return {TEXT("GeminiChips"),TEXT("GeminiImpact"),.205f,17.f}; }
		if (Device==ETool::Tide) { return {TEXT("TideSpray"),TEXT("TideImpact"),.17f,0.f}; }
		return {TEXT("FalconSnap"),TEXT("Hit"),.096f,4.f};
	}

	void Contact(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		const double Open=1.-FMath::Square(1.-T);
		const double Size=B.Scale.X;
		const double Fade=Size*(1.-T*T);
		FRotator Face=B.Rot;
		if (B.bSecondary)
		{
			// A split shot has a smaller coral spark than the main impact.
			Face.Roll=31.;
			Run.Mark(TEXT("Glint"),B.Pos,FVector(.5,1.35,1.35)*Fade,Coral,Face);
			if (Compact) { return; }
			for (double Side:{-1.,1.})
			{
				const FVector Offset=Face.RotateVector(FVector(0,Side*(16.+Open*21.),Open*13.-3.)*Size);
				Run.Mark(TEXT("Chip"),B.Pos+Offset,FVector(5,9,13)*Fade,Coral,Face);
			}
			return;
		}
		const FContactArt Art=ContactArt(B.Device,B.bCore);
		Face.Roll=Art.Roll*Open;
		// The mesh has an open centre. Keep it on the hit, including on a kill.
		const double Span=Size*(.84+.52*Open);
		const FVector Point=B.Pos+FVector::UpVector*((B.Device==ETool::Tide && !B.bCore)?Open*Size*20.:0.);
		Run.Mark(Art.Mesh,Point,FVector(Span),FColor::Transparent,Face);
	}

	// The warning and its live front use the attacker's locked pose. The HUD,
	// ground effects and labels all consume these same clipped segments.
	void LowBandsFor(const FSimulation& S,const FParcel& P,TArray<FShiftLowBand>& Out)
	{
		using Phase=FShiftLowBand::EPhase;
		if (!P.Alive() || (P.Act!=EAct::Tell && P.Act!=EAct::Cast) ||
			(!P.IsLowSweep() && !P.IsShockRing())) { return; }
		const FVector Base=P.Origin+FVector(0,0,4);
		const bool Live=P.Act==EAct::Cast;
		const float T=P.Progress();
		const auto Point=[Base](float Yaw,float Distance){return Base+FRotator(0,Yaw,0).Vector()*Distance;};
		const auto Add=[&Out](FVector A,FVector B,float Width,Phase Kind)
		{
			if (FVector::DistSquared2D(A,B)>1.) { Out.Add({A,B,Width,Kind}); }
		};
		if (P.IsLowSweep())
		{
			const float Yaw=P.SweepYaw(Live?T:0.f);
			Add(Base,Point(Yaw,S.LowReach(P,Yaw)),2*LowHalfWidth,Live?Phase::Live:Phase::Lead);
			if (Live) { return; }
			// Fixed spokes bound the fan. The brighter moving ray previews
			// the direction of travel, including alternate right-to-left casts.
			for (int32 I=1;I<=12;++I)
			{
				const float Angle=P.SweepYaw(I/12.f);
				const float Reach=S.LowReach(P,Angle);
				Add(Point(Angle,Reach*(I==12?0.f:.22f)),Point(Angle,Reach),I==12?13.f:5.f,Phase::Guide);
			}
			const float Ahead=P.SweepYaw(T);
			Add(Base,Point(Ahead,S.LowReach(P,Ahead)),23.f,Phase::Lead);
			return;
		}

		const float Begin=P.GapYaw()+RingGapHalfAngle;
		const float End=P.GapYaw()+360.f-RingGapHalfAngle;
		if (!Live)
		{
			for (float Angle:{Begin,End})
			{
				Add(Base,Point(Angle,S.LowReach(P,Angle)),13.f,Phase::Lead);
			}
			// The travelling ticks move away from the boss. The empty sector
			// is already in its final position while the attack charges.
			for (int32 I=0;I<30;++I)
			{
				const float Angle=FMath::Lerp(Begin,End,(I+.5f)/30.f);
				const float Reach=S.LowReach(P,Angle);
				const float At=Reach*(.12f+.74f*T);
				Add(Point(Angle,At),Point(Angle,FMath::Min(At+95.f,Reach)),16.f,Phase::Guide);
			}
		}
		const float Radius=Live?P.RingRadius(T):FMath::Lerp(215.f,410.f,T);
		if (Radius<1.f) { return; }
		// Never join across the safe gap. At a cover edge, refine only the
		// crossing sector so an occluded endpoint cannot paint through a box.
		const int32 Segments=Live?60:30;
		const auto Open=[&S,&P,Radius](float Yaw){ return S.LowReach(P,Yaw)>=Radius; };
		for (int32 I=0;I<Segments;++I)
		{
			const float A=FMath::Lerp(Begin,End,float(I)/Segments);
			const float B=FMath::Lerp(Begin,End,float(I+1)/Segments);
			const float Mid=(A+B)*.5f;
			const bool First=Open(A), Center=Open(Mid), Last=Open(B);
			if (!First && !Center && !Last) { continue; }
			const auto Draw=[&](float From,float To)
			{
				Add(Point(From,Radius),Point(To,Radius),Live?2*LowHalfWidth:21.f,Live?Phase::Live:Phase::Lead);
			};
			if (First && Center && Last) { Draw(A,B); continue; }
			for (int32 Half=0;Half<2;++Half)
			{
				float Start=Half?Mid:A, Finish=Half?B:Mid;
				const bool Left=Half?Center:First, Right=Half?Last:Center;
				if (Left==Right) { if (Left) { Draw(Start,Finish); } continue; }
				const float Limit=Left?Start:Finish;
				for (int32 Step=0;Step<5;++Step)
				{
					const float Probe=(Start+Finish)*.5f;
					if (Open(Probe)==Left) { Start=Probe; } else { Finish=Probe; }
				}
				Draw(Limit,Left?Start:Finish);
			}
		}
	}

	#include "ShiftBossArt.h"

	void DrawLowBands(FPixelRun& Run)
	{
		Run.LowBands.Reset();
		for (const FParcel& P:Run.Sim.Mobs)
		{
			const int32 First=Run.LowBands.Num();
			LowBandsFor(Run.Sim,P,Run.LowBands);
			for (int32 I=First;I<Run.LowBands.Num();++I)
			{
				BossArt::Band(Run,P,Run.LowBands[I],P.Progress());
			}
		}
	}

	static FShiftBurst BossImpact(const FFeedback& Hit)
	{
		FShiftBurst B;
		B.Form=FShiftBurst::EForm::BossImpact;
		B.BossMove=Hit.BossMove;
		B.Pos=Hit.Pos;
		B.Velocity=Hit.End;
		B.bSecondary=Hit.bFollowup;
		B.End=Hit.What==EPulse::Land?.21f:
			(Hit.BossMove==EBossMove::PressSweep || Hit.BossMove==EBossMove::OverlordRing)?.14f:.13f;
		return B;
	}

	bool FloorWarning(const FPixelRun& Run,const FVector& At)
	{
		const auto& S=Run.Sim;
		for (const auto& Band:Run.LowBands)
		{
			if (FVector::DistSquared2D(At,FMath::ClosestPointOnSegment(At,Band.A,Band.B))<
				FMath::Square(Band.Width*.5f+40.f)) { return true; }
		}
		for (const auto& F:S.Flights)
		{
			if (F.Type==EShot::Drop && F.Delay<=0.f &&
				FVector::DistSquared2D(F.Landing,At)<FMath::Square(DangerRadius+40.f)) { return true; }
		}
		for (const auto& P:S.Mobs)
		{
			if (P.Act!=EAct::Tell) { continue; }
			if (P.IsCharger())
			{
				const FVector Span=P.Target-P.Pos;
				const FVector Axis=Span.GetSafeNormal2D();
				const double Along=FMath::Clamp(FVector::DotProduct(At-P.Pos,Axis),0.,Span.Size2D());
				const FVector Closest=P.Pos+Axis*Along;
				if (FVector::DistSquared2D(At,Closest)<FMath::Square(P.ChargeRadius()+40.f)) { return true; }
			}
			else if (P.IsDropAttack())
			{
				for (const FVector& Landing:P.DropTargets())
				{
					if (FVector::DistSquared2D(Landing,At)<FMath::Square(DangerRadius+40.f)) { return true; }
				}
			}
		}
		return false;
	}

	// A primary coin reports the sphere it actually used, including when it was
	// fired before a weapon change. Only the intersection with z=0 reaches the floor.
	double CoinSection(const FFeedback& Land)
	{
		if (Land.What!=EPulse::Land || Land.Device!=ETool::Gemini || Land.Who>=0 ||
			Land.bSecondary || Land.bBounced || Land.bPierced || Land.Amount<=0.f) { return 0.; }
		return FMath::Sqrt(FMath::Max(0.,FMath::Square(double(Land.Amount))-FMath::Square(Land.Pos.Z)));
	}

	// Each pair is one unobstructed edge segment. Reuse those same segments for
	// HUD avoidance so labels behind cargo need not dodge an invisible circle.
	void CoinFootprint(FShiftBurst& B,const FSimulation& S,float Time,bool Compact)
	{
		B.Path.Reset();
		const double Phase=FMath::Clamp(double(Time)/.64,0.,1.);
		const double Radius=B.Scale.X*(1.-FMath::Square(1.-Phase));
		if (Radius<1.) { return; }
		const int32 Count=Compact?24:48;
		const FVector Center(B.Pos.X,B.Pos.Y,0.);
		const auto Clear=[&](const FVector& P)
		{
			return FMath::Abs(P.X)<=1800. && FMath::Abs(P.Y)<=1600. && S.Visible(B.Pos,P);
		};
		FVector Prev=Center+FVector(Radius,0.,0.);
		bool bPrevious=Clear(Prev);
		for (int32 I=1;I<=Count;++I)
		{
			const double Angle=I*(2.*UE_DOUBLE_PI/Count);
			const FVector Next=Center+FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,0.);
			const bool bNext=Clear(Next);
			if (bPrevious && bNext && Clear((Prev+Next)*.5))
			{
				B.Path.Add(Prev+FVector(0,0,7));
				B.Path.Add(Next+FVector(0,0,7));
			}
			Prev=Next;
			bPrevious=bNext;
		}
	}

	FColor SupplyInk(ESupply Supply)
	{
		switch (Supply)
		{
			case ESupply::Health: return Mint;
			case ESupply::Shield: return Ice;
			case ESupply::Blast: return FColor(255,122,24);
			case ESupply::Pulse: return FColor(161,132,255);
			case ESupply::None: break;
		}
		return Amber;
	}

	// Capture the footprint at the instant of opening. The outer purge reaches
	// through cover. Only the ground blast and the inner push need sight lines.
	FShiftBurst SupplySignal(const FSimulation& S,const FFeedback& E)
	{
		FShiftBurst B;
		B.Emitter=E.EffectId;
		B.Ink=SupplyInk(E.Supply);
		if (E.What==EPulse::Intercept)
		{
			B.Form=EForm::Dispel;
			B.Pos=E.Pos;
			B.Recipient=E.FlightId;
			B.End=.16f;
			return B;
		}

		const bool Pulse=E.Supply==ESupply::Pulse;
		B.Form=Pulse?EForm::PulseZone:EForm::BlastZone;
		B.Pos=E.End;
		B.End=Pulse?.38f:.31f;
		B.Scale=FVector(E.Amount,Pulse?Balance::SupplyPushRadius:E.Amount,1.);
		// Ground dashes sample a runner's centre. Raised targets and individual
		// interceptions always flash at the simulation's actual contact points.
		const FVector Plane(B.Pos.X,B.Pos.Y,Kind(EKind::Runner).Eye.Z);
		for (int32 I=0;I<36;++I)
		{
			const FRotator Radial(0,I*10.,0);
			const FVector Edge=Plane+Radial.Vector()*B.Scale.Y;
			const FVector Half=Radial.Quaternion().GetAxisY()*(B.Scale.Y*.055);
			if (S.Visible(B.Pos,Edge) && S.Visible(B.Pos,Edge-Half) && S.Visible(B.Pos,Edge+Half))
			{
				B.Path.Add(FVector(Edge.X,Edge.Y,3.));
			}
		}
		return B;
	}

	void DrawSupplyZone(FPixelRun& Run,const FShiftBurst& B,float T,bool Compact)
	{
		const bool Pulse=B.Form==EForm::PulseZone;
		const double Fade=1.-T*T;
		const FVector Ground(B.Pos.X,B.Pos.Y,3.);
		const double Expand=1.-FMath::Square(1.-FMath::Min(1.,T*2.4));
		if (Pulse)
		{
			// The dotted rim uses the world radius of the clear, even when the
			// player has already moved or jumped away from the activation point.
			const double Radius=B.Scale.X/100.;
			Run.Mark(TEXT("DottedRing"),Ground,FVector(Radius,Radius,1.8*Fade),Voltage);
			if (T<.42f)
			{
				const double Wave=Radius*(.18+.82*Expand);
				Run.Mark(TEXT("Radius"),Ground,FVector(Wave,Wave,1.6*Fade),B.Ink);
			}
		}
		else if (T<.52f)
		{
			const FRotator Face=(B.Pos-Run.Sim.Input.View).Rotation();
			Spark(Run,B.Pos,Face,3.6*(1.-T),Honey);
			for (int I=0;I<8;I+=Compact?2:1)
			{
				const FVector Ray=Face.RotateVector(FRotator(0,0,I*45.).RotateVector(FVector::UpVector));
				const FVector Tip=B.Pos+Ray*((I%2?84.:126.)*(.45+.55*Expand));
				if (Tip.Z>4. && Run.Sim.Visible(B.Pos,Tip))
				{
					Stroke(Run,FMath::Lerp(B.Pos,Tip,.28+T),Tip,12.*Fade,B.Ink);
				}
			}
		}
		for (int32 I=0;I<B.Path.Num();I+=Compact?2:1)
		{
			const FVector Edge=B.Path[I];
			if (FloorWarning(Run,Edge)) { continue; }
			const FVector Axis=(Edge-Ground).GetSafeNormal2D();
			const FVector Tangent=FVector::CrossProduct(FVector::UpVector,Axis);
			const FVector Half=Tangent*(B.Scale.Y*.055*Fade);
			Stroke(Run,Edge-Half,Edge+Half,(Pulse?5.:7.)*Fade,B.Ink);
			if (!Pulse && !Compact && T<.42f && I%3==0)
			{
				const FVector Tip=Ground+Axis*(B.Scale.Y*(.48+.52*Expand));
				if (!FloorWarning(Run,Tip)) { Stroke(Run,Tip-Axis*(42.*Fade),Tip,6.*Fade,Honey); }
			}
		}
	}

	// The simulation owns every origin and lifetime. No decorative copies
	// across gaps, behind closed blades, or in a guessed direction of fire.
	void DrawPickups(FPixelRun& Run)
	{
		const auto& S=Run.Sim;
		// Leave both the hazard lanes and the centre of the model open.
		if (S.WeaponCard.IsSet())
		{
			const FWeaponCard& Drop=S.WeaponCard.GetValue();
			const auto Frame=FPixelRun::PickupFrame(S,Drop);
			const bool Near=S.CanPickWeapon();
			const FColor Trim=Near?White:(Drop.Tool==ETool::Gemini?Amber:Drop.Tool==ETool::Tide?Mint:Coral);
			for (double Side:{-1.,1.})
			{
				const FVector A=Frame.TransformPosition(FVector(47.*Side,-17,26.*Side));
				Run.Mark(TEXT("Chip"),A,FVector(22,5,5),Trim,Frame.Rotator());
				Run.Mark(TEXT("Chip"),A+Frame.TransformVector(FVector(9.*Side,0,-6.*Side)),FVector(5,5,16),Trim,Frame.Rotator());
			}
			if (!FloorWarning(Run,Drop.Pos))
			{
				Run.Mark(TEXT("Chip"),Drop.Pos+FVector(0,0,5),FVector(74,16,4),Trim,Frame.Rotator());
			}
		}
		for (const auto& Orb:S.ShieldOrbs)
		{
			if (Run.Use>=MaxSignals-12) { break; }
			const FVector Center=Orb.Pos+FVector(0,0,34.+4.*FMath::Sin(S.Age*4.f+Orb.Id));
			const FVector Ray=Center-S.Input.View;
			if (FVector::DotProduct(Ray,S.Input.Ray)<50.) { continue; }
			const double Scale=Orb.Life<1.5f?.76+.22*FMath::Sin(Orb.Life*17.f):1.;
			const FRotator Face=Ray.Rotation();
			const FQuat Axes=Face.Quaternion();
			const FVector Up=Axes.GetAxisZ(),ToEye=-Axes.GetAxisX();
			// A stepped blue orb with a bright, shield-shaped centre. It cannot
			// be mistaken for the red incoming bolts or the larger weapon card.
			Run.Mark(TEXT("Chip"),Center,FVector(21,23,33)*Scale,Blue,Face);
			Run.Mark(TEXT("Chip"),Center,FVector(21,33,23)*Scale,Blue,Face);
			const FVector Front=Center+ToEye*(11.5*Scale);
			Run.Mark(TEXT("Chip"),Front+Up*(2.*Scale),FVector(3,17,13)*Scale,White,Face);
			Run.Mark(TEXT("Chip"),Front-Up*(6.*Scale),FVector(3,10,6)*Scale,White,Face);
		}
	}

	void DrawIce(FPixelRun& Run,const FParcel& P)
	{
		const double Extent=Kind(P.Type).Radius*.84;
		const double Size=FMath::Clamp(P.FrozenLeft/.15f,.25f,1.f);
		const FVector Side=(P.Pos-Run.Sim.Input.View).Rotation().Quaternion().GetAxisY();
		const float Yaw=float(Side.Rotation().Yaw)-90.f;
		for (double Sign:{-1.,1.})
		{
			const FVector Point=P.Base()+Side*(Extent*Sign);
			Run.Mark(TEXT("Chip"),Point+FVector(0,0,Extent*.53),FVector(18,23,Extent*1.18)*Size,Blue,FRotator(0,Yaw,Sign*19.));
			Run.Mark(TEXT("Chip"),Point+FVector(0,0,Extent*1.19),FVector(12,16,23)*Size,Ice,FRotator(0,Yaw,Sign*42.));
		}
	}


	void PerkActors(FPixelRun& Run,bool Compact)
	{
		const FSimulation& S=Run.Sim;
		if (!S.Playing()) { return; }
		const auto Depth=[&S](const FVector& At){ return FVector::DotProduct(At-S.Input.View,S.Input.Ray); };
		if (const int32 Blades=S.OrbitCount(); Blades>0)
		{
			// The authored blade spans 75.71 cm. Match the active contact
			// radius, including the large-projectile upgrade, before near fade.
			const double Radius=OrbitBladeRadius*S.AreaScale();
			for (int32 Blade=0;Blade<Blades;++Blade)
			{
				if (!S.OrbitOpen(Blade)) { continue; }
				const FVector At=S.OrbitPoint(Blade);
				const double Distance=Depth(At);
				if (Distance<90.) { continue; }
				const double Scale=(2.*Radius/75.71)*FMath::Clamp(Distance/340.,.32,1.);
				const FRotator Spin(0,FMath::Fmod(S.Age*672.f+Blade*43.f,360.f),0);
				Run.Mark(TEXT("OrbitBlade"),At,FVector(Scale),FColor::Transparent,Spin);
			}
		}
		// Companions and sentries have persistent, individually posed rigs.
		const double Lifetime=S.TrailLifetime();
		for (const auto& Patch:S.FirePatches)
		{
			if (Run.Use>=MaxSignals-8) { break; }
			const double Age=S.Age-Patch.Born;
			if (Age<0. || Age>=Lifetime || Depth(Patch.Pos)<76.) { continue; }
			const bool Warning=FloorWarning(Run,Patch.Pos);
			const double Beat=FMath::Sin(Age*21.+Patch.Id*2.73);
			const double Heat=(1.-FMath::SmoothStep(Lifetime-.31,Lifetime,Age))*
				(.72+.28*FMath::SmoothStep(0.,.08,Age));
			// Ground coverage follows the actual patch radius. Cap only its
			// height so a larger footprint does not hide a charge warning.
			const double Size=double(Patch.Radius)/72.*Heat;
			const double Width=Size*(Warning?.64:1.);
			const double Height=FMath::Min(Size,1.38)*(Warning?.23:(Compact?.63:.91))*(1.+.14*Beat);
			const FRotator Face(0,FMath::Fmod(Patch.Id*137.,360.),0);
			Run.Mark(TEXT("Ember"),FVector(Patch.Pos.X,Patch.Pos.Y,1.5),FVector(Width*(1.-.09*Beat),Width,Height),
				FColor::Transparent,Face);
		}
	}

	// A closer enemy can break directly in front of a second, surviving
	// target. Finish only the old shell pieces projected over its face.
	// Fracture lines and fragments in the first four frames stay intact.
	void ClearContactView(TArray<FShiftBurst>& Bursts,FVector View,FVector Center,double Radius)
	{
		const FVector Axis=Center-View;
		const double Depth=Axis.Size();
		if (Depth<=Radius) { return; }
		const FVector Forward=Axis/Depth;
		for (auto& B:Bursts)
		{
			if (B.Form!=EForm::Fragment || B.Recipient==INDEX_NONE || B.T<.065f) { continue; }
			const FVector ToPiece=B.Pos-View;
			const double Z=FVector::DotProduct(ToPiece,Forward);
			if (Z<=0. || Z>Depth+Radius) { continue; }
			const double Width=Radius*1.32*Z/Depth+B.Scale.GetMax()*.65;
			if ((ToPiece-Forward*Z).SizeSquared()<=Width*Width)
			{
				B.End=FMath::Min(B.End,B.T+.036f);
			}
		}
	}

	void BreakApart(FPixelRun& Run,const FFeedback& E)
	{
		const auto& Type=Kind(E.Source);
		const bool bBoss=E.Source==EKind::Boss;
		const float Size=FMath::Min(36.f,Type.Radius*.29f);
		// Crack the shell at its own width, then let the smaller pieces
		// outrun it. Heavy plates stay low and retain patches of dark trim.
		const FRotator Face=(E.Pos-Run.Sim.Input.View).Rotation();
		const FVector Side=Face.Quaternion().GetAxisY();
		auto& Split=Run.Particles.AddDefaulted_GetRef();
		Split.Form=EForm::Fracture;
		Split.Pos=E.Pos-Face.Vector()*(Type.Radius*.31);
		Split.Rot=Face;
		Split.Scale=FVector(Type.Radius);
		Split.Ink=Type.Color;
		Split.End=bBoss?.20f:.121f;
		const int First=Run.Particles.Num();
		Run.Debris(E.Pos,bBoss?22:8,Type.Color,310,Size);
		for (int I=First;I<Run.Particles.Num();++I)
		{
			auto& Piece=Run.Particles[I];
			const int Index=I-First;
			const double Sign=Index%2?-1.:1.;
			const double Row=(Index/2)%3-1.;
			Piece.Pos+=Side*(Sign*Type.Radius*.45)+FVector(0,0,Type.Radius*Row*.42);
			Piece.Scale=FVector(1.13,1.38,.82)*Size;
			Piece.Ink=Index%3?Type.Color:Shell;
			Piece.Velocity+=Side*(Sign*255.)+Face.Vector()*(E.Device==ETool::Gemini?295.:105.)+FVector(0,0,Row*94.);
			Piece.End=.41f+.073f*(Index%4);
		}
		Run.Debris(E.Pos,bBoss?56:12,Type.Color,670,Size*.65f);
		for (int I=First;I<Run.Particles.Num();++I) { Run.Particles[I].Recipient=E.Who; }
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftBossFXMapping,"PixelShift.Feedback.BossFXMapping",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftBossFXMapping::RunTest(const FString&)
{
	using namespace ShiftInk;
	TSet<FName> Heads, Tells, Contacts;
	for (const auto Move:{EBossMove::SorterFan,EBossMove::PressFan,EBossMove::OverlordFan,
		EBossMove::SorterRow,EBossMove::PressLine,EBossMove::OverlordCross,EBossMove::PressSweep,EBossMove::OverlordRing})
	{
		const bool Drop=BossArt::IsDrop(Move);
		const bool Low=Move==EBossMove::PressSweep || Move==EBossMove::OverlordRing;
		for (bool Held:{false,true})
		{
			if (Held && Move!=EBossMove::PressFan) { continue; }
			const FVector At(76,121,40), Axis(0,1,0);
			FFeedback Hit{Drop?EPulse::Land:EPulse::BossContact,At,Axis,41,0,EKind::Boss,ETool::Tide};
			Hit.BossMove=Move;
			Hit.bFollowup=Held;
			const FShiftBurst B=BossImpact(Hit);
			TestTrue(TEXT("Contact preserves the flight identity, point, axis and release"),
				B.Form==EForm::BossImpact && B.Pos==At && B.Velocity==Axis && B.BossMove==Move &&
				B.bSecondary==Held && B.End==(Drop?.21f:Low?.14f:.13f));
			if (Low) { continue; }
			if (Drop)
			{
				const auto Art=BossArt::DropLook(Move);
				Heads.Add(Art.Body); Tells.Add(Art.Aim); Contacts.Add(Art.Break);
			}
			else
			{
				const auto Art=BossArt::ShotLook(Move,Held);
				Heads.Add(Art.Body); Tells.Add(Art.Sight); Contacts.Add(Art.Break);
			}
		}
	}
	TestTrue(TEXT("Seven distinct heads, tells and contacts including the second press salvo"),
		Heads.Num()==7 && Tells.Num()==7 && Contacts.Num()==7);
	FParcel P;
	P.Type=EKind::Boss;
	P.BossForm=EBossForm::Overlord;
	P.Origin=FVector(-200,150,0);
	for (const int32 Shot:{3,7})
	{
		P.Shots=Shot;
		P.Yaw=178.f;
		for (const float ShiftAngle:{-30.f,0.f,30.f,47.f})
		{
			const FVector Point=P.Origin+FRotator(0,P.GapYaw()+ShiftAngle,0).Vector()*810.;
			TestEqual(TEXT("Only the true opening gets end caps, never a cover cut"),
				BossArt::GapEdge(P,Point),FMath::Abs(ShiftAngle)==30.f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftGeminiFootprint,"PixelShift.Feedback.GeminiFootprint",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftGeminiFootprint::RunTest(const FString&)
{
	using namespace ShiftInk;
	FFeedback Land{EPulse::Land,FVector::ZeroVector,FVector::ForwardVector,INDEX_NONE,260.f,EKind::Runner,ETool::Gemini};
	for (int32 Level=0;Level<=MaxHeavy;++Level)
	{
		Land.Amount=GeminiSplashRadius(HeavyMultiplier(Level));
		TestEqual(TEXT("rim uses the full ground splash for every rank"),CoinSection(Land),260.+130.*Level);
	}
	Land.Amount=390.f;
	Land.Pos=FVector(120.,-35.,150.);
	TestEqual(TEXT("the 3D splash cuts a smaller circle below an elevated hit"),CoinSection(Land),360.);
	FSimulation S;
	S.Current=ETool::Falcon; // Retain the flight's original event after a pickup.
	FShiftBurst B;
	B.Pos=Land.Pos;
	B.Scale.X=CoinSection(Land);
	for (const bool Compact:{false,true})
	{
		CoinFootprint(B,S,.8f,Compact);
		TestTrue(TEXT("full flash and compact flash reach the actual rim"),B.Path.Num()==(Compact?48:96) &&
			!B.Path.ContainsByPredicate([&](const FVector& At)
			{
				return !FMath::IsNearlyEqual(FVector::Dist2D(At,Land.Pos),360.,.01);
			}));
	}
	// A lowered camera prop still blocks the effect. The opposite side stays open.
	S.Boxes.Add({FVector(300,-35,128),FVector(30,70,128),-1.f,true});
	CoinFootprint(B,S,.8f,false);
	TestTrue(TEXT("omit the wall's shadow and retain exposed arcs"),B.Path.Num()>0 && B.Path.Num()<96 &&
		B.Path.ContainsByPredicate([](const FVector& At){return At.X<0.;}) &&
		!B.Path.ContainsByPredicate([](const FVector& At){return At.X>400. && FMath::Abs(At.Y+35.)<75.;}));
	Land.Pos.Z=390.;
	TestEqual(TEXT("an airborne sphere above the floor leaves no ground rim"),CoinSection(Land),0.);
	Land.Pos.Z=0.;
	Land.bSecondary=true;
	TestEqual(TEXT("no independent side coin blast"),CoinSection(Land),0.);
	Land.bSecondary=false;
	Land.bBounced=true;
	TestEqual(TEXT("no extra bounce blast"),CoinSection(Land),0.);
	Land.bBounced=false;
	Land.Who=5;
	TestEqual(TEXT("an enemy slam uses its own warning"),CoinSection(Land),0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTacticalSupply,"PixelShift.Feedback.TacticalSupply",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftTacticalSupply::RunTest(const FString&)
{
	using namespace ShiftInk;
	FSimulation S;
	TSet<uint32> Inks;
	for (auto K:{ESupply::Health,ESupply::Shield,ESupply::Blast,ESupply::Pulse}) { Inks.Add(SupplyInk(K).DWColor()); }
	TestEqual(TEXT("four independent landing signals"),Inks.Num(),4);
	const FVector Box(120,-80,43);
	const FVector Hero(-130,270,173);
	FFeedback E{EPulse::Open,Box,Box,4,Balance::SupplyBlastRadius,EKind::Runner,ETool::Gemini};
	E.Supply=ESupply::Blast;
	E.EffectId=69;
	const FShiftBurst Hot=SupplySignal(S,E);
	TestTrue(TEXT("blast outline uses the actual crate and radius"),Hot.Form==EForm::BlastZone &&
		Hot.Pos==Box && Hot.Scale.X==E.Amount && Hot.Emitter==69 && Hot.Path.Num()==36);
	const auto CheckRadius=[](const FShiftBurst& B,double Range)
	{
		return !B.Path.IsEmpty() && !B.Path.ContainsByPredicate([&](const FVector& V)
		{
			return !FMath::IsNearlyEqual(FVector::Dist2D(V,B.Pos),Range,.01);
		});
	};
	TestTrue(TEXT("all blast dashes are at the horizontal edge"),CheckRadius(Hot,E.Amount));
	E.Supply=ESupply::Pulse;
	E.End=Hero;
	E.Amount=Balance::SupplyPulseRadius;
	const FShiftBurst Wave=SupplySignal(S,E);
	S.Input.Hero=Hero+FVector(200,200,0);
	TestTrue(TEXT("pulse freezes on the player with separate purge and push ranges"),Wave.Form==EForm::PulseZone &&
		Wave.Pos==Hero && Wave.Scale.X==E.Amount && CheckRadius(Wave,Balance::SupplyPushRadius));
	for (auto K:{ESupply::Blast,ESupply::Pulse})
	{
		E.Supply=K;
		E.End=K==ESupply::Pulse?Hero:Box;
		E.Amount=K==ESupply::Pulse?Balance::SupplyPulseRadius:Balance::SupplyBlastRadius;
		S.Boxes.Reset();
		S.Boxes.Add({E.End+FVector(200,0,0),FVector(40,80,280),-1.f,true});
		const FShiftBurst Cut=SupplySignal(S,E);
		TestTrue(TEXT("even a camera cut clips the ground outline, not the purge radius"),
			Cut.Scale.X==E.Amount && Cut.Path.Num()<36 && !Cut.Path.IsEmpty() &&
			!Cut.Path.ContainsByPredicate([&](const FVector& V){ return V.X>Cut.Pos.X+400. && FMath::Abs(V.Y-Cut.Pos.Y)<70.; }));
	}
	E.What=EPulse::Intercept;
	E.Pos=FVector(250,180,4);
	E.Amount=0;
	E.FlightId=83;
	E.Who=INDEX_NONE;
	const FShiftBurst Chip=SupplySignal(S,E);
	TArray<FShiftLabel> Notes;
	FShiftLabel::Push(Notes,E,22);
	TestTrue(TEXT("purged drop has no link, number or directional beam"),Chip.Form==EForm::Dispel &&
		Chip.Pos==E.Pos && Chip.Recipient==E.FlightId && Chip.Path.IsEmpty() && Chip.Velocity.IsZero() && Notes.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSplitWake,"PixelShift.Feedback.SplitWake",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftSplitWake::RunTest(const FString&)
{
	// An entire short shot can exist only in the completion list on its first frame.
	const FVector Start(20.,-16.,108.);
	FSimulation Run;
	TArray<FShiftBurst> Wakes;
	for (const float Yaw:{-7.f,7.f})
	{
		const FSplitPath Bend{Start,FVector::ForwardVector,Yaw,275.f};
		const bool Side=Yaw>0.f;
		Run.CompletedSplits.Add({Side?2:1,EShot::Shot,Side,1.f,Bend,Bend.Point(275.),false});
	}
	ShiftInk::FinishWakes(Wakes,Run);
	ShiftInk::FinishWakes(Wakes,Run);
	if (!TestEqual(TEXT("one trail per original flight"),Wakes.Num(),2)) { return false; }
	for (int32 I=0;I<2;++I)
	{
		const auto& Points=Wakes[I].Path;
		const auto& Trace=Run.CompletedSplits[I];
		if (!TestTrue(TEXT("close contact keeps a curved path"),Points.Num()>=3 && Points.Num()<=8)) { return false; }
		TestTrue(TEXT("the path starts at launch and stops exactly at contact"),
			Points[0].Equals(Start) && Points.Last().Equals(Trace.End) && Wakes[I].bSecondary==Trace.bSecondary);
		TestTrue(TEXT("even a 7 degree split resolves away from the straight chord"),
			FVector::Distance(Points[1],FMath::Lerp(Start,Trace.End,1./(Points.Num()-1)))>1.);
		TestTrue(TEXT("the two flights mirror across the original aim"),
			FMath::IsNearlyEqual(Points[1].Y+Wakes[1-I].Path[1].Y,2.*Start.Y,.001));
	}

	for (EShot KindId:{EShot::Shot,EShot::Coin,EShot::Wave})
	{
		Wakes.Reset();
		FFlight F;
		F.Id=42;
		F.Type=KindId;
		F.bSeeking=true;
		F.Landing=Start;
		F.SplitPath={Start,FVector::ForwardVector,35.f,SplitLength};
		const auto& Path=F.SplitPath;
		F.LaunchAxis=Path.Direction(0.);
		F.Velocity=Path.Direction(SplitLength)*2500.;
		F.Pos=Path.Point(SplitLength);
		ShiftInk::SampleWake(Wakes,F);
		F.Pos=Path.Point(490.);
		ShiftInk::SampleWake(Wakes,F);
		if (!TestEqual(TEXT("live trail remains one record"),Wakes.Num(),1)) { return false; }
		const auto& Points=Wakes[0].Path;
		TestTrue(TEXT("parallel tail begins at the tangent at 4 m"),
			Points.Num()==8 && Points.Last(1).Equals(Path.Point(400.)) && (Points.Last()-Points.Last(1)).Equals(Path.Axis*90.));
		TestTrue(TEXT("natural bend is not a homing turn"),!FShiftSteering(F).bVisible && Wakes[0].Ink!=ShiftInk::Mint);
		const auto At=ShiftInk::Behind(F,ShiftInk::TrailDistance(F),150.);
		TestTrue(TEXT("ribbon on the bend follows the local tangent"),At.Pos.Equals(Path.Point(340.)) &&
			At.Direction.Equals(Path.Direction(340.)));
		Wakes.Reset();
		F.SplitPath.Length=116.f;
		F.SplitPath.bCaptured=true;
		F.bTurned=true;
		F.Velocity=Path.Direction(116.)*2500.;
		F.Pos=Path.Point(116.)+Path.Direction(116.)*95.;
		TestFalse(TEXT("a straight lock does not count the earlier arc"),FShiftSteering(F).bVisible);
		F.Velocity=F.Velocity.RotateAngleAxis(12.,FVector::UpVector);
		F.Pos=Path.Point(116.)+F.Velocity.GetSafeNormal()*95.;
		ShiftInk::SampleWake(Wakes,F);
		TestTrue(TEXT("real steering starts at the point of acquisition"),FShiftSteering(F).bVisible &&
			Wakes.Num()==1 && Wakes[0].Path.Num()==4 && Wakes[0].Path.Last(1).Equals(Path.Point(116.)) &&
			Wakes[0].Path.Last().Equals(F.Pos) && Wakes[0].Ink==ShiftInk::Mint);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftLowFootprints,"PixelShift.Feedback.LowFootprints",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftLowFootprints::RunTest(const FString&)
{
	FSimulation Sim;
	Sim.Boxes.Reset();
	FParcel Boss;
	Boss.Type=EKind::Boss;
	Boss.BossForm=EBossForm::Press;
	Boss.Shots=2;
	Boss.Yaw=0.f;
	Boss.Origin=FVector::ZeroVector;
	TArray<FShiftLowBand> Bands;
	const auto Render=[&]()
	{
		Bands.Reset();
		ShiftInk::LowBandsFor(Sim,Boss,Bands);
	};
	Boss.Action(EAct::Tell,1.f);
	Render();
	TestTrue(TEXT("start edge and direction of the fan"),Bands.Num()>2 &&
		FMath::IsNearlyEqual(float(Bands[0].B.Rotation().Yaw),Boss.SweepYaw(0.f),.01f));
	Sim.Boxes.Add({FVector(600,0,110),FVector(80,90,110),-1.f});
	Boss.Action(EAct::Cast,1.f);
	Boss.Timer=.5f;
	Render();
	TestTrue(TEXT("only the live sweep is drawn and it stops at the container"),
		Bands.Num()==1 && Bands[0].Width==2*LowHalfWidth && Bands[0].B.X<520. &&
		FMath::IsNearlyEqual(float(Bands[0].B.X),Sim.LowReach(Boss,0.f),.01f));

	Boss.BossForm=EBossForm::Overlord;
	for (int32 Shot:{3,7})
	{
		Boss.Shots=Shot;
		Boss.Yaw=Shot==3?105.f:175.f;
		for (EAct Phase:{EAct::Tell,EAct::Cast})
		{
			Boss.Action(Phase,1.f);
			Boss.Timer=.7f;
			Render();
			TestTrue(TEXT("ring leaves a bounded warning footprint"),!Bands.IsEmpty() && Bands.Num()*2<ShiftInk::MaxSignals);
			for (const auto& Band:Bands)
			{
				const auto Mid=(Band.A+Band.B)*.5;
				const float Yaw=float(Mid.Rotation().Yaw);
				TestTrue(TEXT("gap remains open through angle wrap"),FMath::Abs(FMath::FindDeltaAngleDegrees(Boss.GapYaw(),Yaw))>=RingGapHalfAngle-.01f);
				if (Phase==EAct::Cast)
				{
					TestTrue(TEXT("ring radius and obstruction use combat geometry"),Band.Phase==FShiftLowBand::EPhase::Live &&
						FMath::IsNearlyEqual(float(Band.B.Size2D()),Boss.RingRadius(Boss.Progress()),.01f) &&
						Mid.Size2D()<=Sim.LowReach(Boss,Yaw)+.1);
				}
			}
		}
	}
	Boss.HP=0;
	Render();
	TestTrue(TEXT("no lingering lines after defeat"),Bands.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftImpactBindings,"PixelShift.Feedback.ImpactBindings",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftImpactBindings::RunTest(const FString&)
{
	using namespace ShiftInk;
	const auto* Depot=LoadObject<UPixelShiftDepot>(nullptr,TEXT("/Game/PixelShift/DA_07.DA_07"));
	if (!TestNotNull(TEXT("Map depot"),Depot)) { return false; }
	for (const TCHAR* Key:{TEXT("RushWing"),TEXT("SunSeal"),TEXT("Vortex"),TEXT("FalconSnap"),TEXT("GeminiChips"),
		TEXT("TideSpray"),TEXT("CoreBurst"),TEXT("BreakShards"),TEXT("ArcFork"),TEXT("InterceptChip")})
	{
		const auto* Mesh=Depot->Meshes.Find(Key);
		TestTrue(Key,Mesh && Mesh->Get() && Mesh->Get()->GetOutermost()->GetName()==FString(TEXT("/Game/PixelShift/Signals/SM_"))+Key);
	}
	for (const TCHAR* Key:{TEXT("Staple"),TEXT("Launch"),TEXT("Puff"),TEXT("Hit"),TEXT("GeminiImpact"),
		TEXT("TideImpact"),TEXT("Core"),TEXT("Pop"),TEXT("Arc"),TEXT("InterceptSnap"),TEXT("Slam")})
	{
		const auto* Sound=Depot->Sounds.Find(Key);
		TestTrue(Key,Sound && Sound->Get() && Sound->Get()->GetDuration()>0.f &&
			Sound->Get()->GetOutermost()->GetName()==FString(TEXT("/Game/PixelShift/Sound/A_"))+Key);
	}
	const TCHAR* Meshes[]={TEXT("FalconSnap"),TEXT("GeminiChips"),TEXT("TideSpray")};
	const TCHAR* Sounds[]={TEXT("Hit"),TEXT("GeminiImpact"),TEXT("TideImpact")};
	for (const auto Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
	{
		const auto Normal=ContactArt(Device,false);
		const auto Core=ContactArt(Device,true);
		TestTrue(TEXT("Primary contact pair"),FString(Normal.Mesh)==Meshes[int32(Device)] &&
			FString(Normal.Cue)==Sounds[int32(Device)]);
		TestTrue(TEXT("Weak point replaces normal impact"),FString(Core.Mesh)==TEXT("CoreBurst") && FString(Core.Cue)==TEXT("Core"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftLinkSignals,"PixelShift.Feedback.LinkSignals",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftLinkSignals::RunTest(const FString&)
{
	using namespace ShiftInk;
	for (EPerkSource Source:{EPerkSource::Drone,EPerkSource::Turret,EPerkSource::None})
	{
		FFeedback E{EPulse::Burst,FVector(520,90,90),FVector(480,0,90),7,12.f,EKind::Runner,ETool::Falcon};
		E.PerkSource=Source;
		E.bArc=Source==EPerkSource::None;
		E.Link=ELink::Splash;
		const FShiftBurst Hit=LinkSignal(E);
		TestTrue(TEXT("splash starts at contact, never at an emitter"),Hit.Form==EForm::Spread &&
			Hit.Recipient==E.Who && Hit.Pos==E.Pos && Hit.Pos-Hit.Velocity==E.End);
		TArray<FShiftLabel> Notes;
		FShiftLabel::Push(Notes,E,18);
		TestTrue(TEXT("one number in the original source colour"),Notes.Num()==1 &&
			Notes[0].Copy==TEXT("12") && Notes[0].Ink==Hit.Ink);
		E.What=EPulse::Intercept;
		E.Link=ELink::Intercept;
		E.Who=INDEX_NONE;
		E.FlightId=39;
		E.Amount=0;
		const FShiftBurst Cut=LinkSignal(E);
		FShiftLabel::Push(Notes,E,18);
		TestTrue(TEXT("bolt removal preserves its endpoints without damage text"),
			Cut.Form==EForm::Intercept && Cut.Recipient==E.FlightId && Cut.Pos==E.Pos &&
			Cut.Pos-Cut.Velocity==E.End && Cut.Ink==Hit.Ink && Notes.Num()==1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftContactView,"PixelShift.Feedback.ContactView",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftContactView::RunTest(const FString&)
{
	TArray<FShiftBurst> Bits;
	const FVector View(200,110,160);
	auto Add=[&](double Side,double Depth)
	{
		auto& B=Bits.AddDefaulted_GetRef();
		B.T=.19f;
		B.End=.55f;
		B.Recipient=12;
		B.Scale=FVector(12.);
		B.Pos=View+FVector(Side,Depth,0.);
	};
	Add(26,500); // inside the near half of the projection
	Add(50,500); // same depth, outside the face
	Add(0,1200);
	Add(0,-250);
	Add(0,500); Bits.Last().T=.05f;
	Add(0,500); Bits.Last().Recipient=INDEX_NONE;
	Add(0,500); Bits.Last().Form=FShiftBurst::EForm::Fracture;
	Add(0,500); Bits.Last().End=.20f;
	ShiftInk::ClearContactView(Bits,View,View+FVector(0,1000,0),50.);
	TestTrue(TEXT("old foreground chip fades within three frames"),FMath::IsNearlyEqual(Bits[0].End,.226f));
	for (int I=1;I<=6;++I) { TestEqual(TEXT("preserve other effects and fresh fragments"),Bits[I].End,.55f); }
	TestEqual(TEXT("do not extend a dying fragment"),Bits.Last().End,.20f);
	return true;
}
#endif

UMaterialInterface* FPixelRun::Ink(FColor Color)
{
	auto& Weak=Inks.FindOrAdd(Color);
	if (!Weak.IsValid())
	{
		UMaterialInstanceDynamic* MID=UMaterialInstanceDynamic::Create(Depot.Surfaces.FindChecked(TEXT("Ink")),&Scene);
		MID->SetVectorParameterValue(TEXT("Ink"),FLinearColor::FromSRGBColor(Color)*1.62f);
		Weak=MID;
	}
	return Weak.Get();
}

void FPixelRun::Mark(FName Name,FVector Pos,FVector Scale,FColor Color,FRotator Rot)
{
	if (Use>=ShiftInk::MaxSignals) { return; }
	if (Use>=Buffer.Num()) { Buffer.Add(Part(Name,nullptr,false)); }
	auto* Component=Buffer[Use++];
	auto* Mesh=Depot.Meshes.FindChecked(Name).Get();
	if (Component->GetStaticMesh()!=Mesh) { Component->SetStaticMesh(Mesh); }
	UMaterialInterface* M=Color.A==0?Mesh->GetMaterial(0):Ink(Color);
	if (Component->GetMaterial(0)!=M) { Component->SetMaterial(0,M); }
	Component->SetWorldTransform(FTransform(Rot,Pos,Scale));
	if (!Component->IsVisible()) { Component->SetVisibility(true); }
}

void FPixelRun::Ring(FVector Center,float Radius,FColor Tint,float Length)
{
	auto& B=Particles.AddDefaulted_GetRef();
	B.Form=ShiftInk::EForm::Ring;
	B.Pos=Center;
	B.End=Length;
	B.Scale=FVector(Radius/100,Radius/100,3);
	B.Ink=Tint;
}

void FPixelRun::Debris(FVector Pos,int32 Amount,FColor Tint,float Force,float Size)
{
	for(int32 i=0;i<Amount && Particles.Num()<215;++i)
	{
		auto& B=Particles.AddDefaulted_GetRef();
		B.Pos=Pos+Visual.VRand()*Size*1.5;
		B.Velocity=Visual.VRand()*Visual.FRandRange(.43f,1.f)*Force;
		B.Velocity.Z+=Force*.46;
		B.Scale=FVector(Visual.FRandRange(.46f,1.22f)*Size);
		B.Ink=i%6==0?ShiftInk::White:(i%5==0?ShiftInk::Shell:Tint);
		B.Rot=Visual.VRand().Rotation();
		B.Spin=Visual.FRandRange(-400,490);
		B.End=Visual.FRandRange(.26f,.79f)*(Size<7?.55f:1.f);
	}
}

void FPixelRun::Trail(float Dt)
{
	using namespace ShiftInk;
	// When a whole group breaks on the same frame, simplify completed
	// effects together instead of dropping the last few impacts entirely.
	int32 Cost=Use;
	Cost+=Sim.FirePatches.Num()+Sim.OrbitCount();
	for (const auto& B:Particles)
	{
		if (B.Form==EForm::Blast) { Cost+=24; }
		else if (B.Form==EForm::PulseZone || B.Form==EForm::BlastZone) { Cost+=B.Path.Num()+12; }
		else if (B.Form==EForm::CoinSplash) { Cost+=48; }
		else if (B.Form==EForm::Dispel) { Cost+=1; }
		else if (B.Form==EForm::BossImpact) { Cost+=1; }
		else if (B.Form==EForm::Arc) { Cost+=14; }
		else if (B.Form==EForm::Thunder) { Cost+=7; }
		else if (B.Form==EForm::Spread) { Cost+=3; }
		else if (B.Form==EForm::Intercept) { Cost+=2; }
		else if (B.Form==EForm::PerkHit)
		{
			Cost+=B.PerkSource==EPerkSource::Orbit?5:
				(B.PerkSource==EPerkSource::Thunder?1:B.PerkSource==EPerkSource::Turret?4:3);
		}
		else if (B.Form==EForm::Contact) { Cost+=B.bSecondary?3:1; }
		else if (B.Form==EForm::Launch) { Cost+=12; }
		else if (B.Form==EForm::Fracture) { Cost+=1; }
		else if (B.Form==EForm::Bounce) { Cost+=10; }
		else if (B.Form==EForm::SplashHit) { Cost+=B.Ink==Flame?5:3; }
		else if (B.Form==EForm::Pierce) { Cost+=8; }
		else if (B.Form==EForm::Wake && B.Ink!=FColor::Transparent)
		{
			if (B.Device==ETool::Tide && B.Ink==Mint) { Cost+=B.bSecondary?3:8; }
			else { Cost+=B.Path.Num()-1+(B.Ink==Mint && !B.bSecondary?(B.Path.Num()-1)/2:0); }
		}
	}
	const bool Compact=Cost>MaxSignals-12;
	const auto DrawSignal=[&](FShiftBurst& B)
	{
		const float T=B.T/B.End;
		switch (B.Form)
		{
			case EForm::Launch: Launch(*this,B,T); break;
			case EForm::Contact: Contact(*this,B,T,Compact); break;
			case EForm::BossImpact: BossArt::Impact(*this,B.BossMove,B.Pos,B.Velocity,T,Compact,B.bSecondary); break;
			case EForm::Wake: Wake(*this,B,T,Compact); break;
			case EForm::Pierce: Pierce(*this,B,T); break;
			case EForm::Bounce: Bounce(*this,B,T,Compact); break;
			case EForm::Arc: Arc(*this,B,T,Compact); break;
			case EForm::Spread:
			case EForm::Intercept: DrawLink(*this,B,T); break;
			case EForm::Thunder: Thunder(*this,B,T,Compact); break;
			case EForm::PerkHit: PerkHit(*this,B,T,Compact); break;
			case EForm::Blast: Blast(*this,B,T,Compact); break;
			case EForm::PulseZone:
			case EForm::BlastZone: DrawSupplyZone(*this,B,T,Compact); break;
			case EForm::Dispel:
			{
				const FVector View=B.Pos-Sim.Input.View;
				if (FVector::DotProduct(View,Sim.Input.Ray)>55.)
				{
					const double Size=FMath::Clamp(View.Size()/950.,.32,1.24)*(1.-T*T);
					Mark(TEXT("InterceptChip"),B.Pos,FVector(Size),T<.3f?Ice:B.Ink,View.Rotation());
				}
				break;
			}
			case EForm::SplashHit: SplashHit(*this,B,T,Compact); break;
			case EForm::Fracture: Fracture(*this,B,T); break;
			case EForm::Hurt: Hurt(*this,B,T); break;
			case EForm::Block:
			{
				const FRotator Facing=Sim.Input.Ray.Rotation();
				for (int Side:{-1,1})
				{
					const FVector At=Sim.Input.Hero+Facing.RotateVector(FVector(0,Side*(48.+34.*T),14.));
					Mark(TEXT("Chip"),At,FVector(7,13,62)*(1.-T*T),Blue,Facing);
					Mark(TEXT("Chip"),At+FVector(0,0,23),FVector(11,16,20)*(1.-T*T),Ice,Facing);
				}
				break;
			}
			case EForm::CoinSplash:
			{
				CoinFootprint(B,Sim,T+Dt/B.End,Compact);
				const double Width=6.*(1.-T*T);
				int32 Drawn=0;
				for (int32 I=0;I+1<B.Path.Num() && Use<MaxSignals;I+=2)
				{
					const FVector A=B.Path[I], C=B.Path[I+1];
					if (FloorWarning(*this,(A+C)*.5)) { continue; }
					const int32 Before=Use;
					Stroke(*this,A,C,Width,B.Ink);
					if (Use>Before)
					{
						B.Path[Drawn++]=A;
						B.Path[Drawn++]=C;
					}
				}
				B.Path.SetNum(Drawn,EAllowShrinking::No);
				break;
			}
			case EForm::Ring:
			{
				const float R=1.f-FMath::Square(1.f-FMath::Min(1.f,T+Dt/B.End));
				Mark(TEXT("Radius"),B.Pos,B.Scale*FVector(R,R,1-T),B.Ink);
				break;
			}
			case EForm::Fragment: break;
		}
		B.T+=Dt;
	};
	for (int32 Pass=0;Pass<4;++Pass)
	{
		// Enemy warnings and primary hits have already claimed their slots.
		if (Pass==2) { PerkActors(*this,Compact); }
		for (auto& B:Particles)
		{
			if (B.Form==EForm::Fragment) { continue; }
			const bool Immediate=B.Form==EForm::Launch || B.Form==EForm::Hurt || B.Form==EForm::Block || B.Form==EForm::BossImpact ||
				(B.Form==EForm::Ring && B.Ink==Red);
			const bool Strike=B.Form==EForm::Arc || B.Form==EForm::Blast || B.Form==EForm::Bounce ||
				B.Form==EForm::PulseZone || B.Form==EForm::BlastZone ||
				B.Form==EForm::Pierce || (B.Form==EForm::Contact && !B.bSecondary) ||
				(B.Form==EForm::SplashHit && B.Ink==Flame);
			const bool Extra=B.Form==EForm::Thunder || B.Form==EForm::PerkHit ||
				B.Form==EForm::Spread || B.Form==EForm::Intercept || B.Form==EForm::Dispel;
			if (Pass==(Immediate?0:(Strike?1:(Extra?2:3)))) { DrawSignal(B); }
		}
	}
	for (auto& B:Particles)
	{
		if (B.Form!=EForm::Fragment) { continue; }
		B.T+=Dt;
		if (B.T>=B.End) { continue; }
		const float Fraction=B.T/B.End;
		B.Velocity.Z-=1230*Dt;
		B.Pos+=B.Velocity*Dt;
		if (B.Pos.Z<B.Scale.Z*.5 && B.Velocity.Z<0)
		{
			B.Pos.Z=B.Scale.Z*.5;
			B.Velocity*=.61;
			B.Velocity.Z*=-.55;
			B.Spin*=.55f;
		}
		B.Rot+=FRotator(.8f,1.f,.4f)*(B.Spin*Dt);
		Mark(TEXT("Chip"),B.Pos,B.Scale*(1-Fraction*Fraction*Fraction),B.Ink,B.Rot);
	}
	Particles.RemoveAllSwap([](const FShiftBurst& B){return B.T>=B.End;},EAllowShrinking::No);
	for (auto& Note:Numbers) { Note.T+=Dt; }
	Numbers.RemoveAll([](const FShiftLabel& N){return N.T>N.Duration;});
}

void FPixelRun::RenderSignals()
{
	using namespace ShiftInk;
	const FName Dots(TEXT("DottedRing"));
	const FName Disc(TEXT("Radius"));
	// Reserve visible warnings before drawing friendly shots or debris.
	DrawLowBands(*this);
	TArray<FVector> Rays;
	for (const auto& P:Sim.Mobs)
	{
		if (P.Type==EKind::Boss && P.Alive() && (P.Act==EAct::Tell || P.Act==EAct::Cast))
		{
			Sim.BossRayEnds(P,Rays);
			BossArt::Tell(*this,P,Rays);
		}
		else if (P.Act==EAct::Arrive)
		{
			const float Scale=Kind(P.Type).Radius*.0135f;
			Mark(Dots,P.Pos+FVector(0,0,4),FVector(Scale,Scale,1.4),Amber,FRotator(0,P.Age*165,0));
		}
		else if (P.Act==EAct::Tell)
		{
			if (P.IsCharger())
			{
				// A group dash uses parallel lanes. The simulation fixes both
				// endpoints when telling, so the painted path cannot chase the player.
				const FVector Forward=(P.Target-P.Origin).GetSafeNormal2D();
				const FRotator Face=Forward.Rotation();
				const bool Heavy=P.Type==EKind::Ram || P.Type==EKind::Crab;
				const float Width=P.ChargeRadius();
				const auto Base=P.Origin+FVector(0,0,5.);
				const double Distance=FVector::Dist2D(P.Origin,P.Target);
				const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward);
				const double Start=P.Type==EKind::Runner?.40*Distance:0.;
				for (double Sign:{-1.,1.})
				{
					const FVector Center=Base+Forward*((Distance+Start)*.5)+Side*(Sign*Width);
					Mark(TEXT("Chip"),Center,FVector(Distance-Start,Heavy?7.:5.5,2.),Red,Face);
				}
				const int32 Steps=Heavy?4:P.Squad>0?3:2;
				for (int32 I=0;I<Steps;++I)
				{
					const double K=FMath::Fmod(P.Progress()*1.5+double(I)/Steps,1.);
					const FVector Point=Base+Forward*(Start+K*(Distance-Start));
					Mark(TEXT("Chip"),Point,FVector(10,Width*(Heavy?.85:.67),3),Amber,Face);
				}
			}
			else if (P.IsDropAttack())
			{
				for (const FVector& Where:P.DropTargets())
				{
					const float Radius=DangerRadius*.01f;
					Mark(Dots,Where,FVector(Radius,Radius,1.8),Amber,FRotator(0,P.Progress()*34.f,0));
				}
			}
			const bool Fork=P.Type==EKind::Fork;
			if (Fork)
			{
				const FVector Across=FVector::CrossProduct(FVector::UpVector,P.Heading());
				for (int32 Sign:{-1,1})
				{
					Mark(TEXT("Glint"),P.Core()+Across*(Sign*31.),FVector(.65f+P.Progress()*1.2f),Amber,
						FRotator(0,P.Yaw,P.Age*194.));
				}
			}
			else { Mark(TEXT("Glint"),P.Core()+P.Heading()*12,FVector(1.f+P.Progress()*2),Red,FRotator(10,0,P.Age*220)); }
		}
	}
	for (const FSupply& Package:Sim.Supplies)
	{
		// A small square with two bright corners. Circular ground warnings
		// stay exclusive to incoming hazards during combat.
		if (FloorWarning(*this,Package.Landing)) { continue; }
		const auto Center=FVector(Package.Landing.X,Package.Landing.Y,4.);
		const auto Tone=SupplyInk(Package.Kind);
		const double Offset=61.+13.*(1.-Package.Progress());
		for (double Sign:{-1.,1.})
		{
			const auto Corner=Center+FVector(Sign*Offset,Sign*Offset,0);
			Mark(TEXT("Chip"),Corner-FVector(19.*Sign,0,0),FVector(44,6,3),Tone);
			Mark(TEXT("Chip"),Corner-FVector(0,19.*Sign,0),FVector(6,44,3),Tone);
		}
	}
	for (const auto& P:Sim.Mobs)
	{
		if (P.Alive() && P.FrozenLeft>0.f && !Sim.BetweenHeroAndCamera(P)) { DrawIce(*this,P); }
	}
	FinishWakes(Particles,Sim);
	const bool Dense=Sim.Flights.Num()>=16;
	for (bool Friendly:{false,true})
	for (const auto& F:Sim.Flights)
	{
		if (F.PlayerCast()!=Friendly || F.Life<=0.f) { continue; }
		if (F.BossMove!=EBossMove::None)
		{
			BossArt::Flight(*this,F,Dense);
			continue;
		}
		if (F.Delay>0.f) { continue; }
		if (!F.bStationary && !F.bBounced) { SampleWake(Particles,F); }
		if (F.Type==EShot::Drop)
		{
			// Outer border is the actual blast radius. Only the inner dotted ring contracts.
			Mark(Disc,F.Landing,FVector(DangerRadius*.01f,DangerRadius*.01f,2),Red);
			const float R=FMath::Max(.07f,DangerRadius*.00992f*(1-F.Progress()));
			Mark(Dots,F.Landing+FVector(0,0,2),FVector(R,R,2),Amber,FRotator(0,Sim.Age*39,0));
			const FVector Parcel=FMath::Lerp(F.Pos,F.Landing,F.Progress())+FVector(0,0,FMath::Sin(F.Progress()*PI)*675);
			Mark(TEXT("Mail"),Parcel,FVector(1.52),FColor::Transparent,FRotator(0,180+F.Progress()*320,0));
			Mark(TEXT("Chip"),F.Landing,FVector(33,6,3),Amber);
			Mark(TEXT("Chip"),F.Landing,FVector(6,33,3),Amber);
		}
		else if (F.Type==EShot::Bolt)
		{
			FRotator Face=F.Velocity.Rotation();
			Face.Roll=F.Life*335;
			Mark(TEXT("Bolt"),F.Pos,FVector(1.13),FColor::Transparent,Face);
			for(int i=1;i<=(Dense?1:3);++i)
			{
				Mark(TEXT("Chip"),F.Pos-F.Velocity*i*.032f,FVector(13-i*2),Red,Face);
			}
		}
		else if (F.Type==EShot::Wave)
		{
			Vortex(*this,F);
		}
		else
		{
			const bool Coin=F.Type==EShot::Coin;
			const double SizeScale=F.SizeScale*(F.bSecondary?.62:1.);
			const FVector Along=F.Velocity.GetSafeNormal();
			const float Travel=float(TrailDistance(F));
			const FRotator Face=Along.Rotation();
			if (Coin)
			{
				const FQuat Axis=Face.Quaternion();
				const FQuat Turn=Axis*CoinMotion::Rotation(Travel,F.SpinSide);
				const double Bloom=CoinMotion::Scale(Travel);
				const double Size=(F.bBounced?FMath::Max(Bloom,3.1*CoinMotion::LaunchScale):Bloom)*SizeScale;
				Mark(TEXT("Coin"),F.Pos,FVector(Size),FColor::Transparent,Turn.Rotator());
				// A hot nick rides the gold rim. It flashes as the spinning
				// face turns edge-on, keeping the face itself unobstructed.
				if (!F.bSecondary && Travel>44.f)
				{
					const double Shine=.42+.24*FMath::Abs(FVector::DotProduct(Turn.GetAxisY(),Along));
					Mark(TEXT("Glint"),F.Pos+Turn.GetAxisZ()*(3.4*Size),FVector(Shine*Size*.64),White,Turn.Rotator());
				}
				if (F.bBounced)
				{
					// Trace only the distance this coin has actually covered,
					// even if a box intercepts the shot before its next target.
					const double Weight=FMath::Clamp(FVector::Distance(F.Pos,Sim.Input.View)/1120.,.28,1.4);
					CoinTrace(*this,F.Landing,F.Pos,Weight,Use>=MaxSignals-70);
					continue;
				}
				// Sample the actual rolling edge. The two ribbons splay as
				// they cool, keeping the envelope visible between them.
				const auto Edge=[&](const FTravelFrame& At,float Back)
				{
					const float Then=Travel-Back;
					return (At.Direction.Rotation().Quaternion()*CoinMotion::Rotation(Then,F.SpinSide)).GetAxisZ()*
						((3.18f+.016f*Back)*CoinMotion::Scale(Then)*SizeScale);
				};
				const int32 Ribbons=F.bSecondary?2:(F.bTurned?3:5);
				for (int I=0;I<Ribbons;++I)
				{
					const float A=5.f+I*34.f;
					const float B=FMath::Min(Travel,A+27.f-I*2.f);
					if (B<=A) { break; }
					const auto Start=Behind(F,Travel,A), End=Behind(F,Travel,B);
					const FVector Outer=Edge(Start,A), Inner=Edge(End,B);
					const double W=(7.2f-I*1.02f)*SizeScale;
					Stroke(*this,Start.Pos+Outer,End.Pos+Inner,W,I==0?White:(I<3?Honey:Amber));
					Stroke(*this,Start.Pos-Outer,End.Pos-Inner,W,I<2?Amber:Flame);
				}
			}
			else
			{
				const double Open=FMath::SmoothStep(5.f,110.f,Travel);
				Mark(TEXT("Shot"),F.Pos,(FVector(.82)+FVector(1.58,1.17,1.04)*Open)*SizeScale,FColor::Transparent,Face);
				if (!F.bSecondary && F.SizeScale>1.f)
				{
					FRotator Tilt=Face;
					Tilt.Roll=45.;
					Rim(*this,F.Pos,Tilt,12.*Open,FVector(8,6,5)*Open,Honey);
				}
				if (F.bSecondary || F.bTurned || F.SizeScale>1.f) { continue; }
				const float Tail=FMath::Min(Travel,305.f);
				for (int32 I=0;I<3;++I)
				{
					const auto At=Behind(F,Travel,Tail*(.19+.34*I));
					const FRotator Tangent=At.Direction.Rotation();
					const FVector Offset=Tangent.Quaternion().GetAxisY()*((5.2+I*1.6)*Open*SizeScale);
					const FVector Strip(Tail*(.31-I*.05),(6.4-I*1.4)*SizeScale,(4.9-I*.95)*SizeScale);
					const FColor Tone=I==0?White:(I==1?Coral:Flame);
					Mark(TEXT("Chip"),At.Pos+Offset,Strip,Tone,Tangent);
					Mark(TEXT("Chip"),At.Pos-Offset,Strip,Tone,Tangent);
				}
			}
		}
	}
	DrawPickups(*this);
	// From straight behind the character a metre of travel can project to
	// very few pixels. Leave a short, broken wake at the moving feet. Draw
	// after all enemy warnings, and keep it below the weak point.
	for (const auto& P:Sim.Mobs)
	{
		if (!P.Alive()) { continue; }
		if (P.FrozenLeft>0.f) { continue; }
		if (P.SlowLeft>0)
		{
			const float Strength=FMath::Min(1.f,P.SlowLeft*6.f);
			for (int I=0;I<2;++I)
			{
				const FRotator Orbit(0,Sim.Age*238.f+I*180.f,0);
				const FVector Dot=P.Base()+Orbit.Vector()*Kind(P.Type).Radius+FVector(0,0,11);
				Mark(TEXT("Chip"),Dot,FVector(8,22,7)*Strength,I?Surf:Mint,Orbit);
			}
		}
		if (P.PushLeft<=0 || P.CoinPush.SizeSquared2D()<40.*40.) { continue; }
		const double Left=P.PushLeft/CoinMotion::PushTime;
		const double Travelled=1.-Left*Left;
		const double Strength=FMath::Min(1.,Left*2.5);
		const FVector Axis=P.CoinPush.GetSafeNormal2D();
		const FVector Side=FVector::CrossProduct(FVector::UpVector,Axis);
		const double Width=Kind(P.Type).Radius*.73;
		const double Length=P.CoinPush.Size2D()*Travelled;
		const FVector Foot=P.Base()+FVector(0,0,6);
		const FRotator Face=Axis.Rotation();
		for (double Sign:{-1.,1.})
		{
			for (int I=0;I<3;++I)
			{
				const double Along=Length*(.2+.31*I);
				const double Lift=FMath::Sin(Travelled*UE_DOUBLE_PI*.5)*(9.+I*7.);
				const FVector Point=Foot-Axis*Along+Side*(Sign*(Width+Lift*1.6))+FVector(0,0,Lift);
				const double Size=(12.-2.5*I)*Strength;
				Mark(TEXT("Chip"),Point,FVector(FMath::Min(Length*.27,33.)+2.,Size,Size),
					I==0?White:(I==1?Amber:FColor(231,101,29)),Face);
			}
		}
	}
}

void FPixelRun::ClearFX()
{
	for (auto* C:Buffer) { C->SetVisibility(false); }
	Particles.Reset(); Numbers.Reset();
	DamageOffsets.Reset();
	Use=0;
	Flash=Ouch=Kill=Reticle=0;
	SupplyTime=SupplyRewardTime=SupplyHeal=SupplyShield=LeechFlash=OrbFlash=0;
}

FColor FShiftLabel::Tone(const FFeedback& E)
{
	using namespace ShiftInk;
	// Keep the highest-frequency pairs distinct: primary/weak point,
	// electric/thermal, moving/stationary support and direct/periodic.
	switch (E.PerkSource)
	{
		case EPerkSource::Orbit: return FColor(164,255,104);
		case EPerkSource::Trail: return FColor(255,140,68);
		case EPerkSource::Thunder: return Lilac;
		case EPerkSource::Drone: return FColor(242,249,131);
		case EPerkSource::Turret: return FColor(255,153,194);
		case EPerkSource::Thorns: return FColor(60,242,164);
		case EPerkSource::None: break;
	}
	if (E.Supply==ESupply::Blast) { return SupplyInk(E.Supply); }
	if (E.bArc) { return FColor(74,194,255); }
	if (E.bDeathBurst) { return FColor(255,91,76); }
	if (E.bVortexTick) { return E.bSecondary?FColor(116,211,186):Mint; }
	if (E.bBounced) { return Peach; }
	if (E.bPierced) { return Ice; }
	if (E.bSecondary) { return FColor(255,150,129); }
	if (E.What==EPulse::Core) { return Amber; }
	return E.What==EPulse::Burst?Mist:White;
}

void FShiftLabel::Push(TArray<FShiftLabel>& Notes,const FFeedback& E,float FontSize)
{
	// Keep fractions until the final rounding. Consecutive hits on the
	// same target and channel get a single number, without a multiplier.
	if (!(E.Amount>0) || !FMath::IsFinite(E.Amount)) { return; }
	const FColor Color=Tone(E);
	double Sum=E.Amount;
	int32 Count=1;
	for (int32 I=Notes.Num()-1;I>=0 && E.Who!=INDEX_NONE;--I)
	{
		const auto& Prior=Notes[I];
		if (Prior.ParcelId!=E.Who || Prior.Cause!=E.What || Prior.Device!=E.Device ||
			Prior.PerkSource!=E.PerkSource || Prior.bSecondary!=E.bSecondary ||
			Prior.bPierced!=E.bPierced || Prior.bBounced!=E.bBounced || Prior.bArc!=E.bArc ||
			Prior.bDeathBurst!=E.bDeathBurst || Prior.bVortexTick!=E.bVortexTick ||
			Prior.Ink!=Color || Prior.Size!=FontSize) { continue; }
		if (Prior.T<.24f)
		{
			Count=Prior.Hits+1;
			Sum+=Prior.Total;
			Notes.RemoveAt(I);
		}
		break;
	}
	if (Notes.Num()>=24)
	{
		const int32 Extra=Notes.IndexOfByPredicate([](const FShiftLabel& N)
		{
			return N.PerkSource!=EPerkSource::None;
		});
		if (Extra==INDEX_NONE && E.PerkSource!=EPerkSource::None) { return; }
		Notes.RemoveAt(Extra==INDEX_NONE?0:Extra);
	}
	auto& Note=Notes.AddDefaulted_GetRef();
	Note.Point=E.Pos+FVector(0,0,25);
	Note.Total=Sum;
	Note.Copy=FString::FromInt(FMath::Max(1,FMath::RoundToInt(Sum)));
	Note.Ink=Color;
	Note.Duration=E.bVortexTick || E.PerkSource==EPerkSource::Trail?.34f:
		(E.PerkSource!=EPerkSource::None?.51f:.65f);
	Note.Size=FontSize;
	Note.ParcelId=E.Who;
	Note.Hits=Count;
	Note.Device=E.Device;
	Note.Cause=E.What;
	Note.PerkSource=E.PerkSource;
	Note.bPierced=E.bPierced;
	Note.bBounced=E.bBounced;
	Note.bArc=E.bArc;
	Note.bDeathBurst=E.bDeathBurst;
	Note.bVortexTick=E.bVortexTick;
	Note.bSecondary=E.bSecondary;
}

void FPixelRun::ProcessEvents()
{
	using namespace ShiftInk;
	const bool bBossBreak=Sim.Events.ContainsByPredicate([](const FFeedback& E)
	{
		return E.What==EPulse::Kill && E.Source==EKind::Boss;
	});
	const auto SurvivingTarget=[this](const FFeedback& Hit)
	{
		return Sim.Mobs.FindByPredicate([&Hit](const FParcel& P){return P.Id==Hit.Who && P.Alive();});
	};
	for (const FFeedback& E:Sim.Events)
	{
		if (E.FlightId!=INDEX_NONE && E.Device!=ETool::Tide && !E.bBounced && !E.bPierced &&
			(E.What==EPulse::Hit || E.What==EPulse::Core || E.What==EPulse::BoxHit || E.What==EPulse::Land))
		{
			// End the sampled path at the world contact, including when the
			// flight left the simulation before this frame was rendered.
			auto* Path=Particles.FindByPredicate([&E](const FShiftBurst& B)
			{
				return B.Form==EForm::Wake && B.Recipient==E.FlightId;
			});
			if (Path && Path->SampledArc<=0.f && !Path->Path.IsEmpty() && !Path->Path.Last().Equals(E.Pos,.25))
			{
				if (Path->Path.Num()==8) { Path->Path.RemoveAt(0,1,EAllowShrinking::No); }
				Path->Path.Add(E.Pos);
				Path->T=0;
			}
		}
		auto Label=[this,&E](float Size)
		{
			// Keep the label above the hit even when two parcels cross paths.
			// The HUD resolves collisions after projecting into screen space.
			FShiftLabel::Push(Numbers,E,Size);
		};
		const auto& Type=Kind(E.Source);
		const auto AddContact=[&](const FVector& Direction,double Depth,bool bCore,const FParcel* Surviving)
		{
			if (Surviving)
			{
				ClearContactView(Particles,Sim.Input.View,Surviving->Center(),Kind(Surviving->Type).Radius);
			}
			auto& Touch=Particles.AddDefaulted_GetRef();
			Touch.Form=EForm::Contact;
			Touch.Device=E.Device;
			Touch.bCore=bCore;
			Touch.bSecondary=E.bSecondary;
			Touch.Recipient=E.Who;
			Touch.Pos=E.Pos-Direction*Depth;
			Touch.Rot=Direction.Rotation();
			Touch.Scale=FVector(FMath::Clamp(FVector::Distance(Sim.Input.View,Touch.Pos)/1220.,.39,1.36));
			Touch.End=E.bSecondary?.103f:ContactArt(E.Device,bCore).Duration;
		};
		const auto AddSplash=[&](FVector Origin,FColor Tint)
		{
			const FVector Axis=(E.Pos-Sim.Input.View).GetSafeNormal();
			auto& Impact=Particles.AddDefaulted_GetRef();
			Impact.Form=EForm::SplashHit;
			Impact.Pos=E.Pos-Axis*(Type.Radius+6.);
			Impact.Scale=FVector(FMath::Clamp(FVector::Distance(Impact.Pos,Sim.Input.View)/1030.,.36,1.5));
			Impact.Scale.Y=Type.Radius;
			Impact.Velocity=E.Pos-Origin;
			Impact.Rot=Axis.Rotation();
			Impact.Rot.Roll=Tint==Flame?0.:32.;
			Impact.Ink=Tint;
			Impact.End=Tint==Flame?.193f:.149f;
		};
		switch (E.What)
		{
			case EPulse::Fire:
			{
				const float V=Visual.FRandRange(.96f,1.06f);
				// This records the cast, not the next port selected by the counter.
				auto& Flare=Particles.AddDefaulted_GetRef();
				Flare.Form=EForm::Launch;
				Flare.Device=E.Device;
				Flare.Pos=E.Pos;
				Flare.Rot=(E.End-E.Pos).GetSafeNormal(UE_SMALL_NUMBER,Sim.Input.Ray).Rotation();
				Flare.End=.141f;
				if (E.Device==ETool::Falcon)
				{
					Flare.Scale.X=Sim.ProjectileScale();
					Flare.End=Flare.Scale.X>1.?.062f:.054f;
					Sfx(TEXT("Staple"),.37f,V);
				}
				else if (E.Device==ETool::Gemini)
				{
					Flare.End=.126f;
					Flare.Spin=Sim.Input.TwinRight.IsSet() && E.Pos.Equals(Sim.Input.TwinRight.GetValue(),.1)?-1.f:1.f;
					Sfx(TEXT("Launch"),.55f,FMath::Max(.95f,V*.98f));
				}
				else
				{
					Sfx(TEXT("Puff"),.55f,V,.15f);
				}
				break;
			}
			case EPulse::Miss:
				// The same wall contact can also emit Land. Let that event
				// supply the main coin's chips without adding a second spray.
				if (E.Device==ETool::Gemini && Sim.Events.ContainsByPredicate([&E](const FFeedback& Land)
				{
					return Land.What==EPulse::Land && Land.Who<0 && Land.Pos.Equals(E.Pos,1.);
				})) { break; }
				if (FVector::DistSquared2D(E.Pos,Sim.Input.Hero)<4000.*4000.) { Debris(E.Pos,3,FColor(132,179,216),157,4); }
				break;
			case EPulse::Hurt:
			{
				Ouch=.64f;
				Incoming=E.Amount;
				auto& Blink=Particles.AddDefaulted_GetRef();
				Blink.Form=EForm::Hurt;
				const FVector Right=Sim.Input.Ray.Rotation().Quaternion().GetAxisY();
				Blink.Spin=FVector::DotProduct(Right,E.Pos-Sim.Input.Hero)<0.?-1.f:1.f;
				Blink.End=.19f;
				Debris(Sim.Input.Hero+Right*(Blink.Spin*32.)+FVector(0,0,22),5,Red,250,5);
				Sfx(TEXT("Hurt"),.54f);
				break;
			}
			case EPulse::Intercept:
				if (E.Supply==ESupply::Pulse)
				{
					// Purged projectiles are not homing links. Leave one chip per
					// removal; the crate itself owns the single sound.
					Particles.Add(SupplySignal(Sim,E));
					break;
				}
				Particles.Add(LinkSignal(E));
				Sfx(TEXT("InterceptSnap"),.20f,1.f,.035f);
				break;
			case EPulse::Thunder:
			{
				auto& Bolt=Particles.AddDefaulted_GetRef();
				Bolt.Form=EForm::Thunder;
				Bolt.PerkSource=EPerkSource::Thunder;
				Bolt.Pos=E.Pos;
				Bolt.Velocity=E.End-E.Pos;
				Bolt.Scale=FVector(E.Amount);
				Bolt.T=FMath::Clamp(float(Sim.Age-E.EffectTime),0.f,.030f);
				Bolt.End=.234f;
				Sfx(TEXT("Thunder"),.33f,1.f,.40f);
				break;
			}
			case EPulse::Explosion:
			{
				// One burst per source. A miss still plays the card's effect,
				// while the individual victims receive separate local hits.
				auto& Pop=Particles.AddDefaulted_GetRef();
				Pop.Form=EForm::Blast;
				Pop.Pos=E.Pos;
				Pop.End=.304f;
				Pop.Rot=(E.Pos-Sim.Input.View).Rotation();
				Pop.Scale=FVector(E.Amount);
				Debris(E.Pos,6,Flame,715,9);
				Sfx(TEXT("Blast"),.50f,1.f,.16f);
				break;
			}
			case EPulse::Guard:
				if (E.bBlocked)
				{
					auto& Block=Particles.AddDefaulted_GetRef();
					Block.Form=EForm::Block;
					Block.End=.27f;
					Sfx(TEXT("Guard"),.43f,1.18f,.20f);
					break;
				}
				SupplyShield=E.Amount;
				SupplyHeal=0;
				SupplyRewardTime=1.25f;
				Sfx(TEXT("Guard"),.39f,1,.20f);
				break;
			case EPulse::Hit:
			case EPulse::Core:
			case EPulse::Burst:
			{
				if (E.Supply==ESupply::Blast)
				{
					if (auto* Rig=Rigs.Find(E.Who)) { Rig->React(E,E.End); }
					Label(22);
					AddSplash(E.End,Flame);
					Debris(E.Pos,4,SupplyInk(E.Supply),390,9);
					break;
				}
				if (E.Link==ELink::Splash)
				{
					if (auto* Rig=Rigs.Find(E.Who)) { Rig->React(E,E.End); }
					Label(E.bArc?21.f:18.f);
					Particles.Add(LinkSignal(E));
					break;
				}
				if (E.PerkSource!=EPerkSource::None)
				{
					// Supplementary hits have their own small marks and sounds.
					// Leave the reticle, primary flinch and main impact cue alone.
					if (E.Amount<=0.f) { break; }
					const bool bFirePatch=E.PerkSource==EPerkSource::Trail;
					// OrbitPoint increases its yaw around the hero. At this
					// exact simulation step Z cross radius is its velocity axis.
					const bool bBlade=E.PerkSource==EPerkSource::Orbit;
					const FVector Cut=bBlade?FVector::CrossProduct(FVector::UpVector,E.End-Sim.Input.Hero).GetSafeNormal2D():
						FVector::ZeroVector;
					if (auto* Rig=Rigs.Find(E.Who))
					{
						if (!bFirePatch || Rig->HitAge>.36f) { Rig->React(E,bBlade?E.Pos-Cut*OrbitBladeRadius:E.End); }
					}
					float Duration=.142f;
					switch (E.PerkSource)
					{
						case EPerkSource::Orbit:
							Sfx(TEXT("Slash"),.24f,1.f,.16f);
							break;
						case EPerkSource::Trail:
							Duration=.166f;
							if (!bBossBreak) { Sfx(TEXT("Cinder"),.14f,1.f,.34f); }
							break;
						case EPerkSource::Thunder:
							Duration=.174f;
							// The source event carries the only thunderclap.
							break;
						case EPerkSource::Drone:
							Duration=.115f;
							if (E.Link==ELink::None) { Sfx(TEXT("Bot"),.21f,1.03f+.024f*E.EffectId,.135f); }
							break;
						case EPerkSource::Turret:
							Duration=.135f;
							if (E.Link!=ELink::None) { break; }
							Sfx(TEXT("Bot"),.24f,.70f,.095f);
							Sfx(TEXT("Tap"),.14f,1.15f,.12f);
							break;
						case EPerkSource::Thorns:
							Sfx(TEXT("Slash"),.26f,.81f,.10f);
							break;
						case EPerkSource::None: break;
					}
					Label(bFirePatch?16.f:(E.PerkSource==EPerkSource::Thunder?20.f:18.f));
					// The source diamond already represents this target. Avoid
					// covering the primary weak point with a second flash.
					if (E.PerkSource==EPerkSource::Thunder && Sim.Events.ContainsByPredicate([&E](const FFeedback& Strike)
					{
						return Strike.What==EPulse::Thunder && Strike.EffectId==E.EffectId && Strike.Who==E.Who;
					})) { break; }
					auto& Impact=Particles.AddDefaulted_GetRef();
					Impact.Form=EForm::PerkHit;
					Impact.bSecondary=E.Link==ELink::Fork || E.Link==ELink::SummonBounce;
					Impact.PerkSource=E.PerkSource;
					Impact.Recipient=E.Who;
					Impact.Emitter=E.EffectId;
					Impact.Pos=E.Pos;
					Impact.Velocity=E.Pos-E.End;
					if (bFirePatch) { Impact.Pos.Z-=Type.Eye.Z; }
					if (bBlade)
					{
						Impact.Rot=Cut.Rotation();
						const bool Primary=Sim.Events.ContainsByPredicate([&E](const FFeedback& Other)
						{
							return Other.Who==E.Who && (Other.What==EPulse::Hit || Other.What==EPulse::Core) &&
								!Other.bSecondary && !Other.bVortexTick;
						});
						Impact.Scale.X=Primary?.70:1.;
					}
					Impact.Scale.Y=Type.Radius;
					Impact.T=FMath::Clamp(float(Sim.Age-E.EffectTime),0.f,.030f);
					Impact.End=Duration;
					break;
				}
				if (!E.bVortexTick)
				{
					if (auto* Rig=Rigs.Find(E.Who)) { Rig->React(E,Sim.Input.Origin); }
				}
				const bool bCore=E.What==EPulse::Core;
				const bool bSide=E.What==EPulse::Burst;
				if (E.bArc || E.bDeathBurst)
				{
					Label(21);
					if (E.bArc)
					{
						// Pull the endpoints out of the two opaque bodies,
						// including when the source has already shattered.
						const FParcel* Source=Sim.Mobs.FindByPredicate([&E](const FParcel& P)
						{
							return P.Id!=E.Who && P.Center().Equals(E.End,24.);
						});
						const double StartRadius=Source?Kind(Source->Type).Radius:61.;
						const FVector ToMid=(E.End+E.Pos)*.5-Sim.Input.View;
						const FRotator Face=ToMid.Rotation();
						const FVector Right=Face.Quaternion().GetAxisY();
						const float Side=FVector::DotProduct(E.Pos-E.End,Right)>=0.?1.f:-1.f;
						// Let the bolt leave the near shoulder and arrive at the
						// opposite shoulder, clear of the gold centre and reticle.
						const FVector Start=E.End-(E.End-Sim.Input.View).GetSafeNormal()*(StartRadius+8.)-
							Right*(Side*StartRadius*.48);
						const FVector End=E.Pos-(E.Pos-Sim.Input.View).GetSafeNormal()*(Type.Radius+8.)+
							Right*(Side*Type.Radius*.54);
						auto* Jump=Particles.FindByPredicate([&E,&Start](const FShiftBurst& B)
						{
							return B.Form==EForm::Arc && B.Recipient==E.Who && B.Pos.Equals(Start,60.);
						});
						if (!Jump) { Jump=&Particles.AddDefaulted_GetRef(); }
						Jump->Form=EForm::Arc;
						Jump->Device=E.Device;
						Jump->Recipient=E.Who;
						Jump->Pos=Start;
						Jump->Velocity=End-Start;
						Jump->Rot=Face;
						Jump->Spin=Side;
						Jump->Scale=FVector(FMath::Clamp(ToMid.Size()/1070.,.45,1.65));
						Jump->T=0;
						Jump->End=.345f;
						Sfx(TEXT("Arc"),.44f,1.f,.11f);
					}
					else
					{
						AddSplash(E.End,Flame);
						const int32 First=Particles.Num();
						Debris(E.Pos,5,Flame,320,9);
						const FVector Out=(E.Pos-E.End).GetSafeNormal();
						for (int32 I=First;I<Particles.Num();++I) { Particles[I].Velocity+=Out*420.; }
					}
					break;
				}
				if (E.bVortexTick)
				{
					Label(16);
					if (!E.bSecondary && !bBossBreak) { Sfx(TEXT("Drip"),.105f,.95f,.45f); }
					break;
				}
				const FColor Color=FShiftLabel::Tone(E);
				Label(E.bSecondary?17:(bCore?30:(bSide?18:21)));
				if ((!E.bSecondary && !E.bBounced && !E.bPierced && !bSide) || Reticle<=0)
				{
					CrossColor=Color;
					Reticle=E.bSecondary?.085f:.155f;
					HitValue=E.Amount;
				}
				const FVector ViewAxis=(E.Pos-Sim.Input.View).GetSafeNormal();
				if (E.bBounced && !E.Pos.Equals(E.End))
				{
					auto& Ribbon=Particles.AddDefaulted_GetRef();
					Ribbon.Form=EForm::Bounce;
					Ribbon.Device=E.Device;
					Ribbon.Pos=E.End;
					Ribbon.Velocity=E.Pos-E.End;
					const FVector Mid=(E.Pos+E.End)*.5-Sim.Input.View;
					Ribbon.Rot=Mid.Rotation();
					Ribbon.Scale=FVector(FMath::Clamp(Mid.Size()/1120.,.34,1.4));
					Ribbon.End=.205f;
					Sfx(TEXT("Bounce"),.36f,1.f,.115f);
				}
				if (E.bPierced && !E.Pos.Equals(E.End))
				{
					auto& Line=Particles.AddDefaulted_GetRef();
					Line.Form=EForm::Pierce;
					Line.Pos=E.End;
					Line.Velocity=E.Pos-E.End;
					Line.End=.178f;
					Sfx(TEXT("Pierce"),.30f,1.12f,.11f);
				}
				const auto* Body=!bSide && !E.bSecondary && !E.bPierced && !E.bBounced?SurvivingTarget(E):nullptr;
				if (!bSide)
				{
					// A coin can report Hit, Land and several splash victims in one
					// step. Only the actual direct hit owns its mesh and sound.
					if (!E.bBounced && !E.bPierced)
					{
						AddContact(ViewAxis,E.Device==ETool::Tide && !bCore?Type.Radius:9.f,bCore,Body);
						if (E.bSecondary) { Sfx(TEXT("Tap"),.12f,1.2f,.10f); }
						else
						{
							const float Gain=bCore?.44f:(E.Device==ETool::Gemini?.51f:E.Device==ETool::Falcon?.42f:.40f);
							Sfx(ContactArt(E.Device,bCore).Cue,Gain,Visual.FRandRange(.97f,1.05f),.067f);
						}
					}
				}
				else if (E.Device==ETool::Gemini && E.FlightId!=INDEX_NONE && E.Pos.Equals(E.End,.5))
				{
					const auto* Land=Sim.Events.FindByPredicate([&E](const FFeedback& Other)
					{
						return Other.What==EPulse::Land && Other.FlightId==E.FlightId;
					});
					if (Land) { AddSplash(Land->Pos,Amber); }
				}
				if (Body) { break; }
				const int32 First=Particles.Num();
				const FVector At=E.Pos-ViewAxis*((E.Device==ETool::Tide && !bCore) || bSide?Type.Radius:9.f);
				Debris(At,E.bSecondary?1:(bCore?7:4),Type.Color,415,bCore?9:6);
				for (int32 I=First;I<Particles.Num();++I)
				{
					Particles[I].Velocity-=ViewAxis*(bCore?245.:135.);
				}
				break;
			}
			case EPulse::Kill:
			{
				Kill=.3f;
				BreakApart(*this,E);
				const float ScatterPitch=Visual.FRandRange(.88f,1.08f);
				if (E.Source==EKind::Boss)
				{
					// Do not let an earlier splash or crate silence the boss's
					// one-off collapse. Break first, then the falling panels.
					Sfx(TEXT("Blast"),.57f,.84f,0.f);
					Sfx(TEXT("Crush"),.41f,.90f,0.f);
				}
				else { Sfx(TEXT("Pop"),E.Device==ETool::Falcon?.34f:.42f,ScatterPitch,.067f); }
				break;
			}
			case EPulse::BoxHit:
				if (IsTactical(E.Supply))
				{
					Reticle=.12f;
					CrossColor=SupplyInk(E.Supply);
					break;
				}
				if (!E.bSecondary || Reticle<=0)
				{
					Reticle=.12f;
					CrossColor=Amber;
				}
				Debris(E.Pos,E.bSecondary?2:5,Amber,225,5);
				if (E.bSecondary) { Sfx(TEXT("Tap"),.12f,.92f,.12f); }
				else { Sfx(TEXT("Hit"),.31f,.73f); }
				break;
			case EPulse::SupplyDrop:
				SupplyTime=1.7f;
				Sfx(TEXT("Ding"),.41f,1.22f,.20f);
				break;
			case EPulse::SupplyLand:
				Debris(E.Pos-FVector(0,0,34),5,SupplyInk(E.Supply),135,5);
				Sfx(TEXT("Tap"),.31f,.82f,.17f);
				break;
			case EPulse::Open:
			{
				if (IsTactical(E.Supply))
				{
					Particles.Add(SupplySignal(Sim,E));
					const bool bBlast=E.Supply==ESupply::Blast;
					Debris(E.Pos,bBlast?14:9,SupplyInk(E.Supply),bBlast?612:357,9);
					if (bBlast) { Sfx(TEXT("Blast"),.52f,.92f,0.f); }
					else { Sfx(TEXT("Guard"),.45f,1.31f,0.f); }
					break;
				}
				const FColor Tint=E.Heal>0.f?Mint:Ice;
				SupplyHeal=E.Heal;
				SupplyShield=E.ShieldGain;
				SupplyRewardTime=(SupplyHeal>0 || SupplyShield>0)?1.25f:0.f;
				Debris(E.Pos,11,Tint,296,10);
				// A pickup is a short upward glint, never another warning circle.
				for (int32 Side:{-1,1})
				{
					auto& Chip=Particles.AddDefaulted_GetRef();
					Chip.Pos=E.Pos+FVector(0,Side*30.,12);
					Chip.Scale=FVector(10,10,32);
					Chip.Ink=Tint;
					Chip.Velocity=FVector(0,Side*15.,348.);
					Chip.End=.27f;
				}
				Sfx(TEXT("Ding"),.44f,E.Heal>0.f?1.45f:1.06f,.10f);
				break;
			}
			case EPulse::Reload:
				Sfx(E.Device==ETool::Falcon?TEXT("ClickIn"):(E.Device==ETool::Gemini?TEXT("Ding"):TEXT("Spin")),.4f);
				break;
			case EPulse::Freeze:
				Debris(E.Pos,7,Ice,198.f,7.f);
				Sfx(TEXT("Ding"),.31f,1.48f,.10f);
				break;
			case EPulse::OrbDrop:
				Debris(E.Pos+FVector(0,0,32),3,Blue,125.f,5.f);
				break;
			case EPulse::OrbPickup:
				if (E.ShieldGain>0.f)
				{
					Debris(E.Pos+FVector(0,0,40),5,Ice,185.f,5.f);
					Sfx(TEXT("Ding"),.26f,1.14f,.10f);
					OrbFlash=.28f;
				}
				break;
			case EPulse::Leech:
				if (E.Heal>0.f) { LeechFlash=.16f; }
				break;
			case EPulse::WeaponDrop:
				Debris(E.Pos+FVector(0,0,55),7,Amber,170.f,6.f);
				Sfx(TEXT("Choice"),.35f,1.18f,.24f);
				break;
			case EPulse::Switch:
				Sfx(TEXT("ClickIn"),.48f,1.04f);
				break;
			case EPulse::Wave:
				Sfx(TEXT("Spawn"),.37f,1,.32f);
				break;
			case EPulse::Telegraph:
				if (E.Source!=EKind::Runner) { Sfx(TEXT("Warn"),.44f,E.Source==EKind::Boss?.78f:1.f,.52f); }
				else { Sfx(TEXT("Warn"),.23f,1.33f,.59f); }
				break;
			case EPulse::Dash:
				// Boss events store the lifetime in Amount, not a sound gain.
				if (E.Source==EKind::Boss) { Sfx(TEXT("Dash"),.58f,.78f,0.f); }
				else { Sfx(TEXT("Dash"),.4f*E.Amount,1,.23f); }
				break;
			case EPulse::Bee:
				if (E.bFollowup) { Sfx(TEXT("Tap"),.39f,.82f,.12f); }
				else { Sfx(TEXT("Beep"),.32f,1,.15f); }
				break;
			case EPulse::BossContact:
				Particles.Add(BossImpact(E));
				break;
			case EPulse::Land:
				if (E.BossMove!=EBossMove::None)
				{
					Particles.Add(BossImpact(E));
					Sfx(TEXT("Slam"),.41f,.94f,.15f);
				}
				else if (E.Who<0)
				{
					const double Radius=CoinSection(E);
					if (Radius>0.)
					{
						auto& Footprint=Particles.AddDefaulted_GetRef();
						Footprint.Form=EForm::CoinSplash;
						Footprint.Pos=E.Pos;
						Footprint.Scale.X=Radius;
						Footprint.End=.19f;
						Footprint.Ink=Ice;
					}
					const auto* Direct=E.FlightId==INDEX_NONE?nullptr:Sim.Events.FindByPredicate([&E](const FFeedback& Hit)
					{
						return (Hit.What==EPulse::Core || Hit.What==EPulse::Hit || Hit.What==EPulse::BoxHit) &&
							Hit.FlightId==E.FlightId && Hit.Pos.Equals(E.Pos,1.);
					});
					if (!Direct)
					{
						Debris(E.Pos,3,Copper,245,5);
						Sfx(TEXT("Tap"),.16f,.93f,.08f);
						break;
					}
					// Hit, Core and BoxHit already emitted their contact effects.
				}
				else
				{
					Ring(E.Pos+FVector(0,0,6),E.Amount,Red,.3f);
					Sfx(TEXT("Slam"),.41f,.94f,.15f);
					Debris(E.Pos,12,Red,395,10);
				}
				break;
			case EPulse::Alarm:
				Sfx(TEXT("Alarm"),.48f);
				break;
			case EPulse::Clear: Sfx(TEXT("Clear"),.49f); break;
			case EPulse::Pick: Sfx(TEXT("Choice"),.46f); break;
			case EPulse::Sort: Sfx(TEXT("Sort"),.41f); break;
			case EPulse::Start: Sfx(TEXT("Start"),.44f); break;
			case EPulse::Win: Sfx(TEXT("Victory"),.51f); break;
			case EPulse::Lose: Sfx(TEXT("Defeat"),.50f); break;
		}
	}
	Sim.Events.Reset();
}
