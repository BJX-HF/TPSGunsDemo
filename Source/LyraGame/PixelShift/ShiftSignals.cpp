#include "PixelRun.h"
#include "ShiftCoin.h"

#include "PixelShiftDepot.h"
#include "PixelShiftStage.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace Shift;

namespace ShiftInk
{
	using EForm=FShiftBurst::EForm;
	const FColor White(255,250,231), Mint(88,255,223), Amber(255,198,53), Red(255,65,52);
	const FColor Ice(170,240,255), Blue(55,154,242), Coral(255,115,83);
	const FColor Honey(255,232,134), Copper(228,106,24), Surf(25,166,178), Foam(187,255,242);
	const FColor Shell(38,55,78);
	const FColor Voltage(255,222,26), Violet(102,48,203), Flame(255,103,15), Ember(198,45,12), Charcoal(75,28,42);

	void Stroke(FPixelRun& Run,FVector From,FVector To,double Width,FColor Tint)
	{
		const FVector Delta=To-From;
		if (Delta.SizeSquared()<1. || Width<.35) { return; }
		Run.Mark(TEXT("Chip"),(From+To)*.5,FVector(Delta.Size(),Width,Width),Tint,Delta.Rotation());
	}

	// Each wave tile is centred 100 cm above its pivot. Offset it back
	// onto the authored radius when thinning the rim at long range.
	void DrawCrest(FPixelRun& Run,FVector Center,FRotator Face,double Radius,double Width,double Thickness)
	{
		const FVector Pivot=Center+Face.Quaternion().GetAxisZ()*(Radius-100.*Thickness);
		Run.Mark(TEXT("TideCrest"),Pivot,FVector(1.,Width,Thickness),FColor::Transparent,Face);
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

	// A short strip of observed positions distinguishes actual turns from a
	// straight shot with the same card. Never draw from the live muzzle.
	void SampleWake(FPixelRun& Run,const FFlight& F)
	{
		const bool Split=F.bSecondary && !F.bEcho;
		const bool LargeTag=F.Type==EShot::Tag && F.SizeScale>1.f && !F.bSecondary;
		if (!F.bTurned && !Split && !LargeTag) { return; }
		auto* Trail=Run.Particles.FindByPredicate([&F](const FShiftBurst& B)
		{
			return B.Form==EForm::Wake && B.Recipient==F.Id;
		});
		if (!Trail)
		{
			Trail=&Run.Particles.AddDefaulted_GetRef();
			Trail->Form=EForm::Wake;
			Trail->Recipient=F.Id;
			Trail->bSecondary=F.bSecondary;
			Trail->End=F.Type==EShot::Wave?.050f:(LargeTag?.096f:.082f);
			Trail->Path.Reserve(8);
			Trail->Path.Add(F.Landing);
		}
		const double Spacing=F.Type==EShot::Coin?38.:(F.Type==EShot::Wave?90.:72.);
		if (Trail->Path.Num()>1 && FVector::DistSquared(Trail->Path.Last(1),Trail->Path.Last())<Spacing*Spacing)
		{
			Trail->Path.Last()=F.Pos;
		}
		else
		{
			if (Trail->Path.Num()==8) { Trail->Path.RemoveAt(0,1,EAllowShrinking::No); }
			Trail->Path.Add(F.Pos);
		}
		Trail->Ink=F.bTurned?Mint:(LargeTag?Amber:Coral);
		Trail->Scale.X=(F.bSecondary?3.6:(LargeTag?4.3:5.2))*F.SizeScale;
		Trail->T=0;
	}

	void Wake(FPixelRun& Run,const FShiftBurst& B,float T)
	{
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
		// Coral lines already identify the two split shots on either side.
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

	void Shock(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		// Project the sphere onto the deck once. The chips moving towards
		// its edge stop at solid cover and leave the middle open for tells.
		const double Open=1.-FMath::Square(1.-FMath::Min(1.,T*1.45));
		const double Fade=1.-T*T;
		const double Radius=B.Scale.X;
		for (int I=0;I<12;++I)
		{
			const FRotator Angle(0,I*30.,0);
			const FVector Dir=Angle.Vector();
			const FVector Edge=B.Pos+Dir*Radius;
			if (!Run.Sim.Visible(B.Velocity,Edge)) { continue; }
			// Enemy tells already use a yellow dotted circle. The player's
			// kick propagates outwards as cold, broken arrows, no countdown.
			const double Reach=Radius*(.1+.9*Open);
			const double Step=FMath::Min(22.,Reach*.18);
			const FVector Tip=B.Pos+Dir*Reach;
			const FVector Side=Angle.Quaternion().GetAxisY();
			for (double Sign:{-1.,1.})
			{
				Stroke(Run,Tip,Tip+(Side*Sign-Dir)*Step,9.*Fade,Ice);
			}
			Run.Mark(TEXT("Chip"),Tip-Dir*Step*1.15,FVector(Step*2.,11,5)*Fade,Blue,Angle);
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

	void Arc(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		// A fixed set of kinks, a short yellow after-image, then a smaller
		// return stroke. Both discharges end on the same recorded victim.
		const FVector Axis=B.Rot.Vector();
		const FVector Side=FVector::CrossProduct(Axis,B.Velocity).GetSafeNormal(UE_SMALL_NUMBER,B.Rot.Quaternion().GetAxisZ());
		const bool Second=T>.49f;
		const double U=Second?(T-.49)/.51:T/.49;
		const double Power=(Second?.80:1.)*(1.-U*U);
		const double S=B.Scale.X;
		const double Bend=FMath::Min(58.*S,B.Velocity.Size()*.175)*(Second?-.70:1.);
		constexpr double Steps[]={0.,.20,.37,.55,.73,1.};
		constexpr double Bends[]={0.,.79,-.54,.96,-.61,0.};
		FVector From=B.Pos;
		for (int I=1;I<=5;++I)
		{
			const FVector To=B.Pos+B.Velocity*Steps[I]+Side*(Bends[I]*Bend);
			const double W=S*(Second?Power:.34+.66*Power);
			Stroke(Run,From,To,15.*W,Violet);
			const FVector Offset=-Axis*(7.*W);
			Stroke(Run,From+Offset,To+Offset,9.5*W,(I%2==0 && U<.44)?White:Voltage);
			if (U<.78 && I==(Second?2:3))
			{
				const FVector Root=To+Offset;
				const FVector Joint=Root+Side*(.53*Bend)-B.Velocity*.036;
				Stroke(Run,Root,Joint,6.*W,Voltage);
				Stroke(Run,Joint,Joint+B.Velocity*.076+Side*(.19*Bend),4.*W,White);
			}
			From=To;
		}
		FRotator Face=B.Rot;
		Face.Roll=Second?-29.:24.;
		Spark(Run,From-Axis*8.,Face,4.6*S*Power,Voltage,.64);
	}

	void Blast(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		// A compact pixel fireball splits into separate hot lobes, then
		// cools to dark debris. Leave space between outward-moving streaks.
		const FQuat Frame=B.Rot.Quaternion();
		const FVector Front=-Frame.GetAxisX(),Right=Frame.GetAxisY(),Up=Frame.GetAxisZ();
		const double R=B.Scale.X;
		const double Open=1.-FMath::Square(1.-T);
		const double Heat=1.-FMath::SmoothStep(.19,.86,double(T));
		if (T<.50f)
		{
			const double Flash=R*(1.-2.*T);
			Run.Mark(TEXT("Chip"),B.Pos,FVector(.23,.41,.36)*Flash,Flame,B.Rot);
			Spark(Run,B.Pos+Front*(.16*Flash),B.Rot,Flash*.029,Amber,1.52);
		}
		for (int I=0;I<7;++I)
		{
			const double Angle=I*(2.*UE_DOUBLE_PI/7.)+.22;
			const FVector Dir=Right*FMath::Cos(Angle)+Up*FMath::Sin(Angle);
			const double Reach=R*(I%2?.84:1.);
			const FVector At=B.Pos+Dir*(Reach*(.09+.28*Open))+Up*(R*.18*T);
			const double Puff=Reach*(.11+.09*Open)*(1.-T*T);
			Run.Mark(TEXT("Chip"),At,FVector(.63,1.,.91)*Puff,T<.37f?Ember:(T<.64f?Charcoal:Shell),B.Rot);
			if (Heat>.02)
			{
				Run.Mark(TEXT("Chip"),At+Front*(.38*Puff)-Dir*(.14*Puff),FVector(.45,.80,.81)*Puff*Heat,
					T<.26f?(I%2?White:Honey):(T<.48f?Flame:Ember),B.Rot);
			}
			if (T>.66f) { continue; }
			const FVector Tip=B.Pos+Dir*(Reach*(.31+.55*Open));
			if (Tip.Z>0. && Run.Sim.Visible(B.Pos,Tip))
			{
				Stroke(Run,Tip-Dir*(Reach*.24*Heat),Tip,Reach*.055*Heat,T<.25f?Honey:Flame);
			}
		}
	}

	void SplashHit(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const double S=B.Scale.X*(1.-T*T);
		const FVector Direction=B.Velocity.GetSafeNormal();
		const FVector At=B.Pos+Direction*(T*26.*B.Scale.X);
		Spark(Run,At,B.Rot,3.15*S,B.Ink,.70);
		Stroke(Run,At-Direction*(52.*S),At,9.*S,B.Ink);
	}

	void Fracture(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		// The body has left the stage. A compact jagged cut outlines the
		// two halves only until their physical fragments have separated.
		const FVector Right=B.Rot.Quaternion().GetAxisY(),Up=B.Rot.Quaternion().GetAxisZ();
		const double R=B.Scale.X;
		const double Width=R*.17*(1.-T*T);
		for (double Sign:{-1.,1.})
		{
			const FVector Edge=B.Pos+Right*(Sign*R*(.08+.72*T));
			const FVector A=Edge+Up*(R*.92)+Right*(R*.27);
			const FVector D=Edge-Up*(R*.93)-Right*(R*.32);
			Stroke(Run,A,Edge-Right*(R*.16),Width,White);
			Stroke(Run,Edge-Right*(R*.16),Edge+Right*(R*.22),Width,B.Ink);
			Stroke(Run,Edge+Right*(R*.22),D,Width,White);
		}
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
		// Dense water occupies the bottom half. Even a triple cast should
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
		const FVector Right=FVector::CrossProduct(FVector::UpVector,F.LaunchAxis).GetSafeNormal();
		const double Tilt=F.bStationary?0.:FMath::DegreesToRadians(10.);
		const FQuat Spin=FRotator(0,-Angle,0).Quaternion();
		const FQuat Frame=Right.IsNearlyZero()?Spin:FQuat(Right,Tilt)*Spin;
		if (Depth>90.)
		{
			Run.Mark(TEXT("Vortex"),Eye,FVector(Width,Width,Height),FColor::Transparent,Frame.Rotator());
		}
		if (F.bStationary && !F.bSecondary && F.StationaryTime<.10f)
		{
			Run.Sfx(TEXT("Gather"),.31f,1.f,.28f);
		}
		if (Depth<110. || Scale<.21) { return; }
		// A pair of swept-back whitecaps makes the moving column read as
		// a projectile. Do not leave a long trail behind a guided turn.
		if (!F.bStationary && !F.bSecondary)
		{
			const FVector Forward=F.Velocity.GetSafeNormal();
			const FVector Side=FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal();
			const double SpeedLine=FMath::Min(double(F.Travelled)*.72,F.bTurned?62.:131.);
			const double Reach=Width*86.;
			for (double Sign:{-1.,1.})
			{
				const FVector Tip=Eye+Side*(Sign*Reach)+Forward*(Reach*.51);
				const FVector Joint=Eye+Side*(Sign*Reach*1.28)-Forward*(SpeedLine*.45)+FVector(0,0,Sign*13.*Scale);
				const FVector Tail=Eye+Side*(Sign*Reach*1.43)-Forward*SpeedLine+FVector(0,0,Sign*22.*Scale);
				Stroke(Run,Tip,Joint,10.*Scale,Foam);
				Stroke(Run,Joint,Tail,7.*Scale,Blue);
			}
		}
		if (F.bStationary && F.StationaryTime<.19f && !F.bSecondary)
		{
			// A single splash on braking. The middle stays open and the
			// jets stay inside the simulated radius, even beside cover.
			const double U=F.StationaryTime/.19;
			const double Open=1.-FMath::Square(1.-U);
			const double Kick=Scale*(.42+.58*Near);
			const FVector ViewSide=FromView.Rotation().Quaternion().GetAxisY();
			for (double Sign:{-1.,1.})
			{
				const FVector Dir=ViewSide*Sign;
				const FVector Edge=Eye+Dir*(Radius*(.31+.33*Open)*Kick);
				const FVector Tip=Edge+(Dir*.21+FVector::UpVector*.47)*(Radius*Kick);
				if (!Run.Sim.Visible(Eye,Tip)) { continue; }
				const double Strength=Kick*(1.-U*U);
				Stroke(Run,Edge,Tip,16.*Strength,Blue);
				Stroke(Run,Edge+Dir*(9.*Kick),Tip+Dir*(9.*Kick),9.*Strength,Foam);
				Run.Mark(TEXT("Chip"),Tip+FVector(0,0,18.*Kick),FVector(12.)*Strength,Mint);
			}
		}
		// A couple of loose spray pixels turn independently of the body.
		// The long-lived version keeps its whitecap after normal tides end.
		const bool Extended=F.bStorm && F.StationaryTime>VortexHold;
		const int32 Chips=F.bSecondary?2:(F.bStorm?4:3);
		for (int32 I=0;I<Chips;++I)
		{
			const FRotator Orbit(0,-Angle*2.+360.*I/Chips,0);
			const FVector Axis=Orbit.Vector();
			const double Crest=FMath::Sin(FMath::DegreesToRadians(Angle*2.+I*83.));
			const FVector Point=F.Pos+Axis*(Radius*.96)+FVector(0,0,Crest*Radius*.10);
			const double Unit=F.bSecondary?4.:6.;
			if (FVector::DotProduct(Point-Run.Sim.Input.View,Run.Sim.Input.Ray)>185. && Run.Sim.Visible(F.Pos,Point))
			{
				Run.Mark(TEXT("Chip"),Point,FVector(Unit,Unit*2.4,Unit)*Scale,Extended?White:(I%2?Ice:Mint),Orbit);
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
				Run.Mark(TEXT("Chip"),Base,FVector(5.,FMath::Min(Reach*.22,32.),3.)*Scale,Extended?Ice:Surf,Orbit);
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
			const double S=B.Scale.X>1.?1.24:1.;
			const FVector Scale(.68,.68+.33*Open,.65*Fade);
			const FVector Rise=B.Rot.Quaternion().GetAxisZ()*((9.+6.*Open)*S);
			FRotator Under=B.Rot;
			Under.Roll+=180.;
			Run.Mark(TEXT("RushWing"),Hinge+Rise,Scale*S,Coral,B.Rot);
			Run.Mark(TEXT("RushWing"),Hinge-Rise,Scale*S,FColor(216,48,70),Under);
			Face.Roll=16.;
			Spark(Run,Hinge,Face,1.64*Fade*S,Coral,1.57);
			Stroke(Run,Hinge,Hinge+Axis*((52.-29.*Open)*S),8.*Fade*S,White);
			if (B.Scale.X>1.)
			{
				FRotator Burst=B.Rot;
				Burst.Roll=45.;
				Rim(Run,Hinge+Burst.Vector()*10.,Burst,12.+10.*Open,FVector(6,5,9)*Fade,Honey);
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

	void Contact(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const double Open=1.-FMath::Square(1.-T);
		const double Size=B.Scale.X;
		const double Fade=Size*(1.-T*T);
		FRotator Face=B.Rot;
		if (B.bSecondary)
		{
			// Side hits must not resemble a full solar splash or a second
			// primary hit. Echoes close in cyan and split hits in coral.
			const FColor Tint=B.bEcho?Foam:Coral;
			Face.Roll=31.;
			Run.Mark(TEXT("Glint"),B.Pos,FVector(.6,2.25,2.25)*Fade,Tint,Face);
			for (double Side:{-1.,1.})
			{
				const FVector Offset=Face.RotateVector(FVector(0,Side*(16.+Open*21.),Open*13.-3.)*Size);
				Run.Mark(TEXT("Chip"),B.Pos+Offset,FVector(5,9,13)*Fade,Tint,Face);
			}
			return;
		}
		if (B.Device==ETool::Gemini)
		{
			// Land supplies the full solar seal on both scenery and enemies.
			// A direct core adds only a brief central diamond.
			if (B.bCore)
			{
				Face.Roll=45.;
				Spark(Run,B.Pos-Face.Vector()*10.,Face,5.55*Fade,Amber);
				Rim(Run,B.Pos,Face,Size*(51.+48.*Open),FVector(9,12,31)*Fade,Honey);
				return;
			}
			Face.Roll=8+24*Open;
			const double Radius=(.74+.43*Open)*Size;
			if (T<.65f) { Run.Mark(TEXT("SunSeal"),B.Pos,FVector(Radius),FColor::Transparent,Face); }
			else { Rim(Run,B.Pos,Face,(60+23*Open)*Size,FVector(7,8,24)*Fade,Honey); }
			if (T<.43f) { Spark(Run,B.Pos,Face,5.6*Fade,Flame,1.48); }
			for (int I=0;I<6;++I)
			{
				Face.Roll+=60.;
				const FVector Dir=Face.Quaternion().GetAxisZ();
				const FVector A=B.Pos+Dir*((32.+54.*Open)*Size);
				Stroke(Run,A,A+(Dir-Face.Vector()*.35)*(49.*Fade),11.*Fade,I%2?Amber:Honey);
			}
		}
		else if (B.Device==ETool::Tide)
		{
			// Two short banks of spray peel up and out. The moving wave
			// already describes the coverage, so don't add a second circle.
			FRotator Tilt=Face;
			Tilt.Roll=-18.;
			Spark(Run,B.Pos,Tilt,4.45*Fade,Blue,1.18);
			for (double Side:{-1.,1.})
			{
				const double Offset=FMath::Min(B.Scale.Y*.72,53.*Size)+27.*Open*Size;
				const FVector Edge=B.Pos+Face.RotateVector(FVector(0,Side*Offset,(27*Open-16)*Size));
				const FVector Tip=Edge+Face.RotateVector(FVector(-18,Side*29,48)*Size);
				Stroke(Run,Edge,Tip,14.*Fade,Mint);
				Stroke(Run,Tip,Tip+Face.RotateVector(FVector(-9,Side*4,19)*Size),9.*Fade,Foam);
				Run.Mark(TEXT("Chip"),Tip+Face.RotateVector(FVector(0,Side*12,34*Open)*Size),FVector(11)*Fade,Foam,Face);
			}
		}
		else
		{
			const FVector Spread(Size,(2.08+1.33*Open)*Size,1.8*Fade);
			Run.Mark(TEXT("RushWing"),B.Pos,Spread,FColor::Transparent,Face);
			Face.Roll=23.;
			Spark(Run,B.Pos-Face.Vector()*8.,Face,3.61*Fade,Coral,1.37);
			for (double Sign:{-1.,1.})
			{
				const FVector Dir=Face.Quaternion().GetAxisZ()*Sign;
				const FVector Start=B.Pos+Dir*((17.+35.*Open)*Size);
				Stroke(Run,Start,Start+Dir*(44.*Fade),8.5*Fade,Ice);
			}
		}
		if (B.bCore)
		{
			Face.Roll=45.;
			Rim(Run,B.Pos,Face,Size*(39+57*Open),FVector(8,12,31)*Fade,Amber);
			Spark(Run,B.Pos-Face.Vector()*14.,Face,4.8*Fade,Amber);
		}
	}

	// Ease in screen space so a distant receipt does not spend the whole
	// return hiding under the reticle, then jump into the player's hand.
	void Receipt(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const FVector Eye=Run.Sim.Input.View;
		const FVector End=Run.Sim.Input.Origin;
		const double Far=FMath::Max(1.,FVector::Distance(Eye,B.Pos));
		const double Near=FMath::Max(1.,FVector::Distance(Eye,End));
		// Bend towards the hand, away from the column of rising amounts.
		const FVector Bend=B.Rot.RotateVector(FVector(0,B.Spin*.67,.71))*FMath::Min(79.,FVector::Distance(B.Pos,End)*.12);
		const auto Point=[&](double Step)
		{
			const double U=FMath::Clamp(Step,0.,1.);
			const double Alpha=U*Far/((1.-U)*Near+U*Far);
			return FMath::Lerp(B.Pos,End,Alpha)+Bend*(4.*Alpha*(1.-Alpha));
		};
		const double U=FMath::Lerp(double(T),FMath::SmoothStep(0.,1.,double(T)),.45);
		const FVector Here=Point(U);
		const double Size=FMath::Clamp(FVector::Distance(Eye,Here)/945.,.2,1.62);
		const double Fade=1.-FMath::SmoothStep(.72,1.,double(T));
		FRotator Face=(Eye-Here).Rotation();
		Face.Roll=B.Spin*(13.-24.*U);
		Run.Mark(TEXT("ReturnSlip"),Here,FVector(Size*Fade),FColor::Transparent,Face);
		for (int I=0;I<3;++I)
		{
			const double Back=U-.045-I*.14;
			if (Back<=0.) { break; }
			Stroke(Run,Point(Back),Point(Back-.10),B.Scale.Y*Size*Fade*(1.-I*.18),I?B.Ink:Foam);
		}
	}

	// Special events carry the actual beneficiary's parcel id. Follow its
	// moving outside edge, and retire a stamp as soon as it has been posted.
	void Special(FPixelRun& Run,const FShiftBurst& B,float T)
	{
		const FParcel* Parcel=Run.Sim.Mobs.FindByPredicate([&B](const FParcel& P){ return P.Id==B.Recipient; });
		const bool bEbb=B.Form==EForm::Ebb;
		if (!bEbb && (!Parcel || Parcel->Stamps<B.StampEnd || B.StampFirst>=B.StampEnd)) { return; }
		const FVector Eye=Run.Sim.Input.View;
		const FVector Center=Parcel?Parcel->Center():B.Pos;
		const double Radius=B.Scale.X;
		if (FVector::DotProduct(Center-Eye,Run.Sim.Input.Ray)<=Radius+48.) { return; }
		const FRotator Face=(Center-Eye).Rotation();
		const FQuat Frame=Face.Quaternion();
		const FVector Surface=Center-Frame.GetAxisX()*(Radius+7.);
		const double Size=FMath::Clamp(FVector::Distance(Surface,Eye)/1100.,.32,1.65);
		const double Side=B.Spin;
		const FVector Stop=Surface+Frame.RotateVector(FVector(0,Side*(Radius*.94+9.*Size),15.*Size));
		const double Arrive=B.Device==ETool::Tide?.48:(B.Device==ETool::Falcon?.34:.46);
		const double U=FMath::SmoothStep(0.,Arrive,double(T));
		const double Fade=1.-FMath::SmoothStep(.69,1.,double(T));
		if (B.Device==ETool::Tide)
		{
			// Only a single resolved contact may call the crests back.
			// The two banks converge beside the face, never across it.
			const bool bRepeated=bEbb && Run.Numbers.ContainsByPredicate([&B](const FShiftLabel& N)
			{
				return N.bEbb && N.ParcelId==B.Recipient && N.T<.24f && N.Hits>1;
			});
			const double R=Radius+(4.+(bRepeated?26.:41.)*(1.-U))*Size;
			for (double Sign:{-1.,1.})
			{
				FRotator Arc=Face;
				Arc.Roll=Sign*90.;
				DrawCrest(Run,Surface,Arc,R,(.78-.23*U)*Size*Fade,(bRepeated?.63:.94)*Size*Fade);
			}
			if (bRepeated || T<Arrive-.09) { return; }
		}
		else if (T<Arrive)
		{
			const bool bForward=B.Device==ETool::Falcon;
			const FVector Start=B.Pos-Frame.GetAxisX()*(bForward?55.:8.);
			const double Distance=FVector::Distance(Start,Stop);
			const FVector Lift=Frame.GetAxisZ()*FMath::Min(39.*Size,Distance*.24);
			const FVector Fold=(Start+Stop)*.5+Lift;
			const auto Path=[&](double Step)
			{
				const double A=FMath::Clamp(Step,0.,1.);
				if (!bForward) { return FMath::Lerp(Start,Stop,A)+Lift*(4.*A*(1.-A)); }
				return A<.5?FMath::Lerp(Start,Fold,A*2.):FMath::Lerp(Fold,Stop,A*2.-1.);
			};
			// A broken paper trail points back to the previous recipient.
			// Gemini releases one fleck from the seal, never a second coin.
			// A recall can happen on the next tick. Begin at the fold so the
			// first frame already shows a direction outside the impact.
			const double Step=FMath::Min(.17,64.*Size/FMath::Max(1.,Distance));
			const double Lead=.5+.5*U;
			const FVector Head=Path(Lead);
			Stroke(Run,Head,Path(Lead-Step),7.*Size,bForward?Coral:Amber);
			Stroke(Run,Path(Lead-Step*1.35),Path(Lead-Step*2.15),4.3*Size,bForward?Ice:Honey);
			const double Tip=.83+.17*U;
			Stroke(Run,Path(Tip),Path(Tip-Step*.64),4.*Size*(1.-U),bForward?Coral:Amber);
			FRotator Tilt=Face;
			Tilt.Roll=Side*(bForward?61.:45.);
			Run.Mark(TEXT("Chip"),Head,FVector(5,18,12)*Size,bForward?Coral:Honey,Tilt);
			if (bForward)
			{
				Run.Mark(TEXT("Chip"),Head+Tilt.RotateVector(FVector(-2,5,4)*Size),FVector(4,8,6)*Size,Ice,Tilt);
			}
		}
		if (bEbb)
		{
			FRotator Tilt=Face;
			Tilt.Roll=45.;
			Run.Mark(TEXT("Glint"),Stop,FVector(1.46*Size*Fade),White,Tilt);
			return;
		}
		// One perforation for one added stamp. No new amount or cast cue.
		const double Pulse=Size*Fade*(.86+.32*FMath::Sin(U*UE_DOUBLE_PI*.5));
		const int32 Added=B.StampEnd-B.StampFirst;
		for (int32 I=0;I<Added;++I)
		{
			const FVector Tooth=Stop+Frame.GetAxisZ()*((I-.5*(Added-1))*23.*Pulse);
			Run.Mark(TEXT("Chip"),Tooth,FVector(3,20,20)*Pulse,Shell,Face);
			Run.Mark(TEXT("Chip"),Tooth-Frame.GetAxisX()*(2.*Pulse),FVector(3,14,14)*Pulse,Mint,Face);
			Run.Mark(TEXT("Chip"),Tooth-Frame.GetAxisX()*(4.*Pulse),FVector(3,6,6)*Pulse,Surf,Face);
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
		Split.End=bBoss?.24f:.14f;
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
	}
}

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
	if (Use>=300) { return; }
	if (Use>=Buffer.Num()) { Buffer.Add(Part(Name,nullptr,false)); }
	auto* Component=Buffer[Use++];
	auto* Mesh=Depot.Meshes.FindChecked(Name).Get();
	if (Component->GetStaticMesh()!=Mesh) { Component->SetStaticMesh(Mesh); }
	UMaterialInterface* M=Color.A==0?Mesh->GetMaterial(0):Ink(Color);
	if (Component->GetMaterial(0)!=M) { Component->SetMaterial(0,M); }
	Component->SetWorldTransform(FTransform(Rot,Pos,Scale));
	if (!Component->IsVisible()) { Component->SetVisibility(true); }
}

void FPixelRun::Beam(FVector From,FVector To,float Width,FColor Color,float Span)
{
	if (From.Equals(To)) { return; }
	auto& B=Particles.AddDefaulted_GetRef();
	B.Form=ShiftInk::EForm::Receipt;
	B.Pos=From;
	B.Rot=(From-Sim.Input.View).Rotation();
	B.Spin=FVector::DotProduct(To-From,B.Rot.Quaternion().GetAxisY())<0.?-1.f:1.f;
	B.Scale=FVector(Width);
	B.Ink=Color;
	B.End=Span;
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
	// Keep the opening frame of a cast, an incoming hit or an upgrade
	// readable even when several split shots break a crowd in one tick.
	const auto DrawSignal=[&](FShiftBurst& B)
	{
		const float T=B.T/B.End;
		switch (B.Form)
		{
			case EForm::Launch: Launch(*this,B,T); break;
			case EForm::Contact: Contact(*this,B,T); break;
			case EForm::Receipt: Receipt(*this,B,T); break;
			case EForm::Wake: Wake(*this,B,T); break;
			case EForm::Pierce: Pierce(*this,B,T); break;
			case EForm::Shock: Shock(*this,B,T); break;
			case EForm::Arc: Arc(*this,B,T); break;
			case EForm::Blast: Blast(*this,B,T); break;
			case EForm::SplashHit: SplashHit(*this,B,T); break;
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
			case EForm::ExtraStamp:
			case EForm::Ebb: Special(*this,B,T); break;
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
	for (bool Priority:{true,false})
	{
		for (auto& B:Particles)
		{
			if (B.Form==EForm::Fragment) { continue; }
			const bool Important=B.Form==EForm::Launch || B.Form==EForm::Hurt || B.Form==EForm::Block ||
				B.Form==EForm::Arc || B.Form==EForm::Blast || (B.Form==EForm::Contact && !B.bSecondary);
			if (Priority==Important) { DrawSignal(B); }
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
	for (const auto& F:Sim.Flights)
	{
		if (F.Delay>0.f) { continue; }
		if (!F.bStationary) { SampleWake(*this,F); }
		if (F.Type==EShot::Drop)
		{
			// Outer border is the actual blast radius. Only the inner dotted ring contracts.
			Mark(Disc,F.Landing,FVector(2.6,2.6,2),Red);
			const float R=FMath::Max(.07f,2.58f*(1-F.Progress()));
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
			for(int i=1;i<=3;++i)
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
			const float Travel=FVector::Distance(F.Pos,F.Landing);
			const FRotator Face=Along.Rotation();
			if (Coin)
			{
				const FQuat Axis=Face.Quaternion();
				const FQuat Turn=Axis*CoinMotion::Rotation(Travel,F.SpinSide);
				const double Size=.95*CoinMotion::Scale(Travel)*SizeScale;
				Mark(TEXT("Coin"),F.Pos,FVector(Size),FColor::Transparent,Turn.Rotator());
				// A hot nick rides the gold rim. It flashes as the spinning
				// face turns edge-on, keeping the face itself unobstructed.
				if (!F.bSecondary && Travel>44.f)
				{
					const double Shine=.42+.24*FMath::Abs(FVector::DotProduct(Turn.GetAxisY(),Along));
					Mark(TEXT("Glint"),F.Pos+Turn.GetAxisZ()*(3.4*Size),FVector(Shine*Size*.64),White,Turn.Rotator());
				}
				// Sample the actual rolling edge. The two ribbons splay as
				// they cool, keeping the envelope visible between them.
				const auto Edge=[&](float Back)
				{
					const float Then=Travel-Back;
					return (Axis*CoinMotion::Rotation(Then,F.SpinSide)).GetAxisZ()*
						((3.18f+.016f*Back)*CoinMotion::Scale(Then)*SizeScale);
				};
				const int32 Ribbons=F.bSecondary?2:(F.bTurned?3:5);
				for (int I=0;I<Ribbons;++I)
				{
					const float A=5.f+I*34.f;
					const float B=FMath::Min(Travel,A+27.f-I*2.f);
					if (B<=A) { break; }
					const FVector Start=F.Pos-Along*A, End=F.Pos-Along*B;
					const FVector Outer=Edge(A), Inner=Edge(B);
					const double W=(7.2f-I*1.02f)*SizeScale;
					Stroke(*this,Start+Outer,End+Inner,W,I==0?White:(I<3?Honey:Amber));
					Stroke(*this,Start-Outer,End-Inner,W,I<2?Amber:Flame);
				}
			}
			else
			{
				const double Open=FMath::SmoothStep(5.f,110.f,Travel);
				Mark(TEXT("Tag"),F.Pos,(FVector(.82)+FVector(1.58,1.17,1.04)*Open)*SizeScale,FColor::Transparent,Face);
				if (!F.bSecondary && F.SizeScale>1.f)
				{
					FRotator Tilt=Face;
					Tilt.Roll=45.;
					Rim(*this,F.Pos,Tilt,12.*Open,FVector(8,6,5)*Open,Honey);
				}
				if (F.bSecondary || F.bTurned || F.SizeScale>1.f) { continue; }
				const float Tail=FMath::Min(Travel,305.f);
				const FVector Side=Face.Quaternion().GetAxisY();
				for (int32 I=0;I<3;++I)
				{
					const FVector At=F.Pos-Along*Tail*(.19+.34*I);
					const FVector Offset=Side*((5.2+I*1.6)*Open*SizeScale);
					const FVector Strip(Tail*(.31-I*.05),(6.4-I*1.4)*SizeScale,(4.9-I*.95)*SizeScale);
					const FColor Tone=I==0?White:(I==1?Coral:Flame);
					Mark(TEXT("Chip"),At+Offset,Strip,Tone,Face);
					Mark(TEXT("Chip"),At-Offset,Strip,Tone,Face);
				}
			}
		}
	}
	for (const auto& P:Sim.Mobs)
	{
		if (P.Act==EAct::Arrive)
		{
			const float Scale=Kind(P.Type).Radius*.0135f;
			Mark(Dots,P.Pos+FVector(0,0,4),FVector(Scale,Scale,1.4),Amber,FRotator(0,Sim.Age*165,0));
		}
		else if (P.Act==EAct::Tell)
		{
			const bool bCrab=P.Type==EKind::Crab;
			const bool bDrop=P.Type==EKind::Whale || (P.Type==EKind::Boss && P.Shots%2);
			if (bCrab || P.Type==EKind::Runner)
			{
				FVector End=P.Target;
				for (const auto& Box:Sim.Boxes)
				{
					float T=0;
					if (FSimulation::TraceBlock(P.Pos,End,Box,Kind(P.Type).Radius*.83f,T))
					{
						End=P.Pos+P.Heading()*T;
					}
				}
				const FVector Half=(End-P.Pos)*.5;
				const FVector Side=FVector::CrossProduct(FVector::UpVector,P.Heading())*(bCrab?133:95);
				for(int32 S:{-1,1})
				{
					Mark(TEXT("Chip"),P.Pos+Half+Side*S+FVector(0,0,5),FVector(Half.Size()*2,5.5,2),Red,FRotator(0,P.Yaw,0));
				}
				const int32 Steps=bCrab?5:2;
				for (int32 I=0;I<Steps;++I)
				{
					const double A=FMath::Fmod(P.Progress()*2+double(I)/Steps,1.);
					Mark(TEXT("Chip"),P.Pos+Half*(A*2)+FVector(0,0,5),FVector(9,bCrab?136:74,3),Amber,FRotator(0,P.Yaw,0));
				}
			}
			if (bDrop)
			{
				Mark(Dots,FVector(P.Target.X,P.Target.Y,5),FVector(2.6,2.6,1),Amber);
			}
			Mark(TEXT("Glint"),P.Core()+P.Heading()*12,FVector(1.f+P.Progress()*2),Red,FRotator(10,0,Sim.Age*220));
		}
	}
	// From straight behind the character a metre of travel can project to
	// very few pixels. Leave a short, broken wake at the moving feet. Draw
	// after all enemy warnings, and keep it out of the face and stamp area.
	for (const auto& P:Sim.Mobs)
	{
		if (!P.Alive()) { continue; }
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
	Use=0;
	bCancelNotice=false;
	Banner=Flash=Ouch=Kill=Stamp=Reticle=0;
	ShieldTime=ShieldGain=0;
}

void FShiftLabel::Push(TArray<FShiftLabel>& Notes,const FFeedback& E,FString Value,FColor Color,float FontSize)
{
	// One uninterrupted run is one floating label. Releasing the control
	// freezes the total until it fades, so 10 x 5 never counts back to 1.
	int32 Count=1;
	for (int32 I=Notes.Num()-1;I>=0 && E.Who!=INDEX_NONE;--I)
	{
		const auto& Prior=Notes[I];
		if (Prior.ParcelId!=E.Who || Prior.Cause!=E.What || Prior.Device!=E.Device || Prior.bEbb!=E.bEbb ||
			Prior.Copy!=Value || Prior.Ink!=Color || Prior.Size!=FontSize) { continue; }
		if (Prior.T<.24f)
		{
			Count=Prior.Hits+1;
			Notes.RemoveAt(I);
		}
		break;
	}
	if (Notes.Num()>=24) { Notes.RemoveAt(0); }
	Notes.Add({E.Pos+FVector(0,0,25),MoveTemp(Value),Color,0,.65f,FontSize,E.Who,
		E.What==EPulse::Link,Count,E.Device,E.What,E.bEbb});
}

void FPixelRun::ProcessEvents()
{
	using namespace ShiftInk;
	for (const FFeedback& E:Sim.Events)
	{
		if (E.FlightId!=INDEX_NONE && E.Device!=ETool::Tide &&
			(E.What==EPulse::Hit || E.What==EPulse::Core || E.What==EPulse::BoxHit || E.What==EPulse::Land))
		{
			// End the sampled path at the world contact, including when the
			// flight left the simulation before this frame was rendered.
			auto* Path=Particles.FindByPredicate([&E](const FShiftBurst& B)
			{
				return B.Form==EForm::Wake && B.Recipient==E.FlightId;
			});
			if (Path && !Path->Path.IsEmpty() && !Path->Path.Last().Equals(E.Pos,.25))
			{
				if (Path->Path.Num()==8) { Path->Path.RemoveAt(0,1,EAllowShrinking::No); }
				Path->Path.Add(E.Pos);
				Path->T=0;
			}
		}
		auto Label=[this,&E](FString Value,FColor C,float Size)
		{
			// Keep the label above the hit even when two parcels cross paths.
			// The HUD resolves collisions after projecting into screen space.
			FShiftLabel::Push(Numbers,E,MoveTemp(Value),C,Size);
		};
		const auto& Type=Kind(E.Source);
		const FVector Foot=E.Pos+FVector(0,0,5-Type.Eye.Z);
		const auto AddSpecial=[&]()
		{
			auto& Extra=Particles.AddDefaulted_GetRef();
			Extra.Form=E.bEbb?EForm::Ebb:EForm::ExtraStamp;
			Extra.Device=E.Device;
			Extra.Recipient=E.Who;
			Extra.StampEnd=E.StampEnd;
			Extra.StampFirst=E.bEbb?0:E.StampEnd-int32(E.Amount);
			// The sound follows the originating cast, including after a switch.
			// On repeated receding waves, let warning cues through between pulses.
			if (E.bEbb) { Sfx(TEXT("Ebb"),.22f,1.f,.26f); }
			else if (E.Device==ETool::Tide) { Sfx(TEXT("Gather"),.24f,1.f,.22f); }
			else if (E.Device==ETool::Gemini) { Sfx(TEXT("TwinPost"),.31f,1.f,.19f); }
			else { Sfx(TEXT("Forward"),.28f,E.Amount>1.f?1.1f:1.f,.14f); }
			Extra.Pos=E.bEbb?E.Pos:E.End;
			Extra.Scale=FVector(Type.Radius);
			const FVector Right=(E.Pos-Sim.Input.View).Rotation().Quaternion().GetAxisY();
			Extra.Spin=E.Device!=ETool::Tide && FVector::DotProduct(E.End-E.Pos,Right)<0.?-1.f:1.f;
			Extra.End=E.Device==ETool::Tide?.084f:(E.Device==ETool::Gemini?.18f:.20f);
		};
		const auto AddContact=[&](FVector Direction,double Depth,bool bCore)
		{
			auto& Touch=Particles.AddDefaulted_GetRef();
			Touch.Form=EForm::Contact;
			Touch.Device=E.Device;
			Touch.bCore=bCore;
			Touch.bSecondary=E.bSecondary;
			Touch.bEcho=E.bEcho;
			Touch.Pos=E.Pos-Direction*Depth;
			Touch.Rot=Direction.Rotation();
			Touch.Scale=FVector(FMath::Clamp(FVector::Distance(Sim.Input.View,Touch.Pos)/1220.,.39,1.36));
			Touch.Scale.Y=Type.Radius;
			Touch.End=E.bSecondary?.103f:(E.Device==ETool::Gemini?(bCore?.14f:.205f):(E.Device==ETool::Tide?.17f:.128f));
		};
		const auto AddSplash=[&](FVector Origin,FColor Tint)
		{
			const FVector Axis=(E.Pos-Sim.Input.View).GetSafeNormal();
			auto& Impact=Particles.AddDefaulted_GetRef();
			Impact.Form=EForm::SplashHit;
			Impact.Pos=E.Pos-Axis*(Type.Radius+6.);
			Impact.Scale=FVector(FMath::Clamp(FVector::Distance(Impact.Pos,Sim.Input.View)/1030.,.36,1.5));
			Impact.Velocity=E.Pos-Origin;
			Impact.Rot=Axis.Rotation();
			Impact.Rot.Roll=32.;
			Impact.Ink=Tint;
			Impact.End=.149f;
		};
		switch (E.What)
		{
			case EPulse::Fire:
			{
				// A previous receipt cannot confirm a new, unresolved delivery.
				Stamp=0;
				if (bCancelNotice) { Banner=0; bCancelNotice=false; }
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
					Flare.Scale.X=Sim.Has(EPerk::HeavyShot)?HeavyScale:1.f;
					Flare.End=Flare.Scale.X>1.?.092f:.076f;
					Sfx(TEXT("Staple"),.50f,V);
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
			case EPulse::Explosion:
			{
				// One burst per source. A miss still plays the card's effect,
				// while the individual victims receive separate local hits.
				auto& Pop=Particles.AddDefaulted_GetRef();
				Pop.Form=EForm::Blast;
				Pop.Pos=E.Pos;
				Pop.End=.315f;
				Pop.Rot=(E.Pos-Sim.Input.View).Rotation();
				Pop.Scale=FVector(FMath::Min(double(E.Amount),FVector::Distance(E.Pos,Sim.Input.View)*.32));
				Debris(E.Pos,13,Flame,750,13);
				Sfx(TEXT("Blast"),.50f,1.f,.16f);
				break;
			}
			case EPulse::Guard:
				if (E.bBlocked)
				{
					auto& Block=Particles.AddDefaulted_GetRef();
					Block.Form=EForm::Block;
					Block.End=.27f;
					SetMessage(TEXT("已挡下攻击"),Ice,.88f);
					Sfx(TEXT("Guard"),.43f,1.18f,.20f);
					break;
				}
				ShieldGain=E.Amount;
				ShieldTime=.55f;
				Sfx(TEXT("Guard"),.39f,1,.20f);
				break;
			case EPulse::Special:
				AddSpecial();
				break;
			case EPulse::Hit:
			case EPulse::Core:
			case EPulse::Burst:
			case EPulse::Link:
			{
				if (!E.bVortexTick)
				{
					if (auto* Rig=Rigs.Find(E.Who)) { Rig->React(E,Sim.Input.Origin); }
				}
				const bool bCore=E.What==EPulse::Core;
				const bool bPost=E.What==EPulse::Link;
				const bool bSide=E.What==EPulse::Burst;
				if (E.bArc || E.bDeathBurst)
				{
					Label(FString::FromInt(FMath::RoundToInt(E.Amount)),E.bArc?Voltage:Coral,21);
					if (E.bArc)
					{
						// Pull the endpoints out of the two opaque bodies,
						// including when the source has already shattered.
						const FParcel* Source=Sim.Mobs.FindByPredicate([&E](const FParcel& P)
						{
							return P.Id!=E.Who && P.Center().Equals(E.End,24.);
						});
						const FVector Start=E.End-(E.End-Sim.Input.View).GetSafeNormal()*(Source?Kind(Source->Type).Radius+8.:69.);
						const FVector End=E.Pos-(E.Pos-Sim.Input.View).GetSafeNormal()*(Type.Radius+8.);
						auto* Jump=Particles.FindByPredicate([&E,&Start](const FShiftBurst& B)
						{
							return B.Form==EForm::Arc && B.Recipient==E.Who && B.Pos.Equals(Start,60.);
						});
						if (!Jump) { Jump=&Particles.AddDefaulted_GetRef(); }
						Jump->Form=EForm::Arc;
						Jump->Recipient=E.Who;
						Jump->Pos=Start;
						Jump->Velocity=End-Start;
						const FVector ToMid=(Start+End)*.5-Sim.Input.View;
						Jump->Rot=ToMid.Rotation();
						Jump->Scale=FVector(FMath::Clamp(ToMid.Size()/1070.,.45,1.65));
						Jump->T=0;
						Jump->End=.242f;
						Sfx(TEXT("Arc"),.42f,1.f,.11f);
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
					Label(FString::FromInt(FMath::RoundToInt(E.Amount)),E.bSecondary?Surf:Ice,17);
					if (!E.bSecondary) { Sfx(TEXT("Ebb"),.12f,.95f,.45f); }
					break;
				}
				const auto Color=E.bSecondary?(E.bEcho?Ice:Coral):E.bEbb?Foam:(bPost?Mint:((bCore||bSide)?Amber:White));
				const auto Value=FString::FromInt(FMath::RoundToInt(E.Amount));
				Label(Value,Color,E.bSecondary?17:(bCore||bPost?28:20));
				if (!E.bSecondary || Reticle<=0)
				{
					CrossColor=Color;
					Reticle=E.bSecondary?.085f:.155f;
					HitValue=E.Amount;
				}
				const FVector ViewAxis=(E.Pos-Sim.Input.View).GetSafeNormal();
				if (E.bPierced && E.Device==ETool::Falcon && E.FlightId!=INDEX_NONE && !E.Pos.Equals(E.End))
				{
					auto& Line=Particles.AddDefaulted_GetRef();
					Line.Form=EForm::Pierce;
					Line.Pos=E.End;
					Line.Velocity=E.Pos-E.End;
					Line.End=.178f;
					Sfx(TEXT("Forward"),.24f,1.16f,.11f);
				}
				if (E.bEbb)
				{
					AddSpecial();
				}
				else if (bPost)
				{
					Beam(E.Pos-ViewAxis*Type.Radius,Sim.Input.Origin,4.9f,Mint,.305f);
					Ring(Foot,Sim.Has(EPerk::NextDoor)?380:93,Mint,.27f);
				}
				else if (!bSide)
				{
					if (E.Device!=ETool::Gemini || bCore || E.bSecondary)
					{
						AddContact(ViewAxis,E.Device==ETool::Tide && !bCore?Type.Radius:9.f,bCore);
					}
					if (E.bEcho) { Sfx(TEXT("Ebb"),.19f,1.13f,.175f); }
					else if (E.bSecondary) { Sfx(TEXT("Tap"),.12f,1.2f,.10f); }
					else { Sfx(bCore?TEXT("Core"):TEXT("Hit"),bCore?.36f:.31f,Visual.FRandRange(.97f,1.05f),.067f); }
				}
				else if (E.Device==ETool::Gemini && E.FlightId!=INDEX_NONE && E.Pos.Equals(E.End,.5))
				{
					const auto* Land=Sim.Events.FindByPredicate([&E](const FFeedback& Other)
					{
						return Other.What==EPulse::Land && Other.FlightId==E.FlightId;
					});
					if (Land) { AddSplash(Land->Pos,Amber); }
				}
				const int32 First=Particles.Num();
				const FVector At=E.Pos-ViewAxis*((E.Device==ETool::Tide && !bCore) || bSide?Type.Radius:9.f);
				Debris(At,E.bSecondary?1:(bCore||bPost?7:4),bPost?Mint:Type.Color,415,bCore?9:6);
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
				Sfx(TEXT("Pop"),.41f,Visual.FRandRange(.84f,1.13f),.067f);
				break;
			}
			case EPulse::Recall:
				CurrentBatch=E.Who; CurrentMarks=FMath::RoundToInt(E.Amount);
				Stamp=.9f;
				Flash=.135f;
				Sfx(TEXT("Stamp"),.58f,CurrentBatch>=2?1.1f:1.f);
				break;
			case EPulse::BoxHit:
				if (!E.bSecondary || Reticle<=0)
				{
					Reticle=.12f;
					CrossColor=Amber;
				}
				Debris(E.Pos,E.bSecondary?2:5,Amber,225,5);
				if (E.bSecondary) { Sfx(TEXT("Tap"),.12f,.92f,.12f); }
				else { Sfx(TEXT("Hit"),.31f,.73f); }
				break;
			case EPulse::Open:
				Debris(E.Pos,30,Copper,462,18);
				Ring(FVector(E.Pos.X,E.Pos.Y,5),E.Amount,Amber,.34f);
				Sfx(TEXT("Crush"),.44f);
				Flash=.11f;
				break;
			case EPulse::Reload:
				Sfx(E.Device==ETool::Falcon?TEXT("ClickIn"):(E.Device==ETool::Gemini?TEXT("Ding"):TEXT("Spin")),.4f);
				break;
			case EPulse::Switch:
				// Only the equipment preview allows switching. It plays its own cue.
				break;
			case EPulse::Wave:
				Sfx(TEXT("Spawn"),.37f,1,.32f);
				break;
			case EPulse::Telegraph:
				if (E.Source!=EKind::Runner) { Sfx(TEXT("Warn"),.44f,E.Source==EKind::Boss?.78f:1.f,.52f); }
				else { Sfx(TEXT("Warn"),.23f,1.33f,.59f); }
				break;
			case EPulse::Dash: Sfx(TEXT("Dash"),.4f*E.Amount,1,.23f); break;
			case EPulse::Bee: Sfx(TEXT("Beep"),.32f,1,.15f); break;
			case EPulse::Land:
				if (E.Who<0)
				{
					AddContact(E.End,12,false);
					// Draw the sphere's deck intersection below the solar seal.
					// A high airborne impact leaves no false mark on the floor.
					const double Section=double(E.Amount)*E.Amount-FMath::Square(E.Pos.Z);
					if (Section>0.)
					{
						const FVector Center(E.Pos.X,E.Pos.Y,7);
						const double Radius=FMath::Sqrt(Section);
						if (E.Amount>260.f)
						{
							auto& Shockwave=Particles.AddDefaulted_GetRef();
							Shockwave.Form=EForm::Shock;
							Shockwave.Pos=Center;
							Shockwave.Velocity=E.Pos;
							Shockwave.Scale=FVector(Radius);
							Shockwave.End=.31f;
						}
						else { Ring(Center,float(Radius),Ice,.21f); }
					}
					if (E.Amount>260.f) { Sfx(TEXT("TwinPost"),.24f,.82f,.18f); }
				}
				else { Ring(E.Pos+FVector(0,0,6),E.Amount,Red,.3f); }
				Sfx(TEXT("Slam"),E.Who<0?.51f:.41f,E.Who<0?1.07f:.94f,.15f);
				{
					const int First=Particles.Num();
					Debris(E.Pos,E.Who<0?8:12,E.Who<0?Amber:Red,395,10);
					// When the parcel breaks immediately there is no surviving
					// body to slide. Carry the impact through its gold fragments.
					if (E.Who<0)
					{
						for (int I=First;I<Particles.Num();++I) { Particles[I].Velocity+=E.End*290.f; }
					}
				}
				break;
			case EPulse::Alarm:
				Sfx(TEXT("Alarm"),.48f);
				SetMessage(E.Amount==2?TEXT("首领的攻击范围变宽了"):TEXT("首领召唤了更多敌人"),FColor(255,150,85),2.25f);
				break;
			case EPulse::Clear: HealthBonus=E.Amount; Sfx(TEXT("Clear"),.49f); break;
			case EPulse::Pick: Sfx(TEXT("Choice"),.46f); break;
			case EPulse::Sort: Sfx(TEXT("Sort"),.41f); break;
			case EPulse::Start: Sfx(TEXT("Start"),.44f); break;
			case EPulse::Win: Sfx(TEXT("Victory"),.51f); break;
			case EPulse::Lose: Sfx(TEXT("Defeat"),.50f); break;
		}
	}
	if (bCancelNotice && (Sim.bPending || Sim.Refill>0 || Banner<=0))
	{
		Banner=0;
		bCancelNotice=false;
	}
	Sim.Events.Reset();
}
