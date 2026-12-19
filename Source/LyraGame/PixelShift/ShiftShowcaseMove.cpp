#include "ShiftShowcaseMove.h"

#if !UE_BUILD_SHIPPING
#include "ShiftRules.h"

namespace ShiftShowcase
{
	using namespace Shift;

	static bool InView(const FSimulation& S,const FVector& Front,const FVector& Point)
	{
		return (Point-S.Input.View).GetSafeNormal2D().Dot(Front)>.35 &&
			S.ViewVisible(S.Input.View,Point) && S.Visible(S.Input.Hero,Point);
	}

	static bool ClearStep(const FSimulation& S,const FVector& Direction)
	{
		for (double Distance : {45.,100.,165.})
		{
			if (!FSimulation::Passable(S.Input.Hero+Direction*Distance,43.f,S.Boxes)) { return false; }
		}
		return true;
	}

	// Only react after a tell has been visible for a moment. Commit to one
	// short sidestep instead of solving every projectile's future trajectory.
	static FVector Evade(const FSimulation& S,const FVector& Front,const FVector& Side)
	{
		const FVector Here=S.Input.Hero;
		for (const FFlight& F:S.Flights)
		{
			if (F.PlayerCast() || F.Delay>0 || F.Life<=0 || F.Span-F.Life<.18f) { continue; }
			if (F.Type==EShot::Drop && FVector::Dist2D(Here,F.Landing)<DangerRadius+30. &&
				S.Visible(Here,F.Landing))
			{
				const FVector Away=(Here-F.Landing).GetSafeNormal2D();
				return Away.IsNearlyZero()?Side:Away;
			}
			if (F.Type==EShot::Bolt && InView(S,Front,F.Pos))
			{
				const FVector Delta=Here-F.Pos;
				const FVector Axis=F.Velocity.GetSafeNormal2D();
				const double Ahead=Delta.Dot(Axis);
				if (Ahead>0. && Ahead<550. && (Delta-Axis*Ahead).Size2D()<95. &&
					FMath::Abs(Delta.Z)<150.) { return Side; }
			}
		}
		for (const FParcel& P:S.Mobs)
		{
			if (!P.Alive() || !P.IsCharger() || P.Act!=EAct::Tell || P.FrozenLeft>0 ||
				P.Span-P.Timer<.18f || !InView(S,Front,P.Center())) { continue; }
			const FVector Closest=FMath::ClosestPointOnSegment(Here,P.Origin,P.Target);
			if (FVector::Dist2D(Here,Closest)>P.ChargeRadius()+30.) { continue; }
			const FVector Across=FVector::CrossProduct(FVector::UpVector,(P.Target-P.Origin).GetSafeNormal2D());
			return Across.Dot(Side)<0.?-Across:Across;
		}
		return FVector::ZeroVector;
	}
}

void FShiftShowcaseMove::Init(int32 Seed,int32 Side,float Stride)
{
	Random.Initialize(Seed);
	Pace=FMath::Clamp(Stride,.6f,1.4f);
	Bias=Side==0?(Random.FRand()<.5f?-1.f:1.f):(Side<0?-1.f:1.f);
	Intent=Motion=FVector::ZeroVector;
	Hold=Listen=0.f;
	bRestNext=false;
}

FVector2D FShiftShowcaseMove::Step(const Shift::FSimulation& S,int32 FocusId,float Dt)
{
	using namespace Shift;
	using namespace ShiftShowcase;
	if (S.State!=EState::Fight || Dt<=0.f)
	{
		Intent=Motion=FVector::ZeroVector;
		Hold=Listen=0.f;
		bRestNext=false;
		return FVector2D::ZeroVector;
	}
	const FVector Front=S.Input.Ray.GetSafeNormal2D(UE_SMALL_NUMBER,FVector::ForwardVector);
	const FVector Right(-Front.Y,Front.X,0);
	Hold-=Dt;
	Listen-=Dt;
	if (Listen<=0.f)
	{
		Listen=Random.FRandRange(.13f,.21f);
		const FVector Side=Right*Bias;
		const FVector Dodge=Evade(S,Front,Side);
		const FParcel* Focus=FocusId==INDEX_NONE?nullptr:S.Mobs.FindByPredicate([&](const FParcel& P)
		{
			return P.Id==FocusId && P.Alive() && InView(S,Front,P.Center());
		});
		if (!Dodge.IsNearlyZero())
		{
			Intent=Dodge;
			Hold=Random.FRandRange(.28f,.42f);
			bRestNext=true;
		}
		else if (Hold<=0.f)
		{
			Intent=FVector::ZeroVector;
			if (!Focus) { bRestNext=false; }
			else
			{
				const FVector Delta=Focus->Pos-S.Input.Hero;
				const double Range=Delta.Size2D();
				const bool bReload=S.Refill>0 || S.Count()==0;
				const double Far=S.Current==ETool::Tide?SweepRange*.82:S.Current==ETool::Gemini?1100.:1350.;
				const double Near=bReload?900.:S.Current==ETool::Tide?410.:570.;
				const bool bRetreat=Range<Near;
				if (bRestNext && !bRetreat)
				{
					Hold=Random.FRandRange(.18f,.52f)/Pace;
					bRestNext=false;
					if (Random.FRand()<.35f) { Bias=-Bias; }
				}
				else
				{
					const double Forward=bRetreat?-1.:(!bReload && Range>Far?1.:Random.FRandRange(-.25f,.25f));
					const FVector Wish=Delta.GetSafeNormal2D()*Forward+Side*Random.FRandRange(.28f,.64f);
					Intent=Wish.GetSafeNormal2D()*FMath::Min(1.f,Pace*Random.FRandRange(.65f,.92f));
					Hold=Random.FRandRange(.26f,.58f);
					bRestNext=true;
				}
			}
		}
		// Probe short local lanes only. Never ask the navigation graph where
		// an occluded opponent is or drive toward a hidden destination.
		if (!Intent.IsNearlyZero() && !ClearStep(S,Intent.GetSafeNormal2D()))
		{
			const FVector Wanted=Intent;
			Intent=FVector::ZeroVector;
			for (float Angle : {45.f,-45.f,90.f,-90.f,180.f})
			{
				const FVector Option=Wanted.RotateAngleAxis(Angle*Bias,FVector::UpVector);
				if (!ClearStep(S,Option.GetSafeNormal2D())) { continue; }
				Intent=Option;
				break;
			}
		}
	}
	// Keep short commitments in world space as the camera turns. Only the
	// final pair of input axes is camera relative.
	Motion=FMath::VInterpConstantTo(Motion,Intent,Dt,6.f);
	if (!FSimulation::Passable(S.Input.Hero+Motion*55.,43.f,S.Boxes)) { Motion=FVector::ZeroVector; }
	return FVector2D(Motion.Dot(Front),Motion.Dot(Right)).GetClampedToMaxSize(1.);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftShowcaseMoveTest,"PixelShift.Feedback.ShowcaseMove",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FShiftShowcaseMoveTest::RunTest(const FString&)
{
	using namespace Shift;
	FSimulation S;
	S.State=EState::Fight;
	S.Input.Hero=FVector(0,0,92);
	S.Input.View=FVector(-120,0,110);
	S.Input.Ray=FVector::ForwardVector;
	FParcel& P=S.Mobs.AddDefaulted_GetRef();
	P.Id=17;
	P.Pos=FVector(1450,0,0);
	constexpr float Dt=1.f/60.f;
	const auto Start=[&](int32 Side,float Pace=1.f,int32 Id=17)
	{
		FShiftShowcaseMove Plan;
		Plan.Init(147,Side,Pace);
		FVector2D Result=FVector2D::ZeroVector;
		for (int32 I=0;I<12;++I) { Result=Plan.Step(S,Id,Dt); }
		return Result;
	};
	const FVector2D Left=Start(-1), Right=Start(1);
	TestTrue(TEXT("Distant focus invites approach with the requested initial side"),
		Left.X>0 && Left.Y<0 && Right.X>0 && Right.Y>0);
	TestTrue(TEXT("Stride changes commitment without exceeding input limits"),
		Start(1,.6f).Size()<Start(1,1.4f).Size() && Start(1,1.4f).Size()<=1.000001);
	TestTrue(TEXT("No assigned target means no pursuit"),Start(1,1.f,INDEX_NONE).IsNearlyZero());
	S.Boxes.Add({FVector(500,0,120),FVector(25,200,120),-1.f});
	TestTrue(TEXT("No pursuit through a wall even with a stale ID"),Start(1).IsNearlyZero());
	S.Boxes.Reset();
	P.Pos.X=700;
	S.Refill=.8f;
	TestTrue(TEXT("Make space while reloading"),Start(1).X<0);
	S.Refill=0;
	P.Pos.X=1050;
	S.Current=ETool::Tide;
	TestTrue(TEXT("Tide closes from the edge of its reach"),Start(1).X>.45);
	S.Current=ETool::Falcon;
	FShiftShowcaseMove A,B;
	A.Init(37,0,1.f);
	B.Init(37,0,1.f);
	bool bStopped=false, bResumed=false, bRepeatable=true;
	for (int32 I=0;I<180;++I)
	{
		const FVector2D Input=A.Step(S,P.Id,Dt);
		bRepeatable&=Input.Equals(B.Step(S,P.Id,Dt)) && Input.Size()<=1.000001;
		bStopped|=Input.IsNearlyZero();
		bResumed|=bStopped && Input.Size()>.3;
	}
	TestTrue(TEXT("Seeded steps alternate movement and rest"),bRepeatable && bStopped && bResumed);
	S.State=EState::Choice;
	TestTrue(TEXT("Choosing cards clears movement"),A.Step(S,P.Id,Dt).IsNearlyZero());
	S.State=EState::Fight;
	FFlight& Warning=S.Flights.AddDefaulted_GetRef();
	Warning.Type=EShot::Drop;
	Warning.Landing=FVector(0,0,4);
	Warning.Span=1;
	Warning.Life=.95f;
	TestTrue(TEXT("A new warning does not cause an instant dodge"),Start(1,1.f,INDEX_NONE).IsNearlyZero());
	Warning.Life=.65f;
	TestTrue(TEXT("A nearby visible warning can interrupt rest"),Start(1,1.f,INDEX_NONE).Y>.8);
	S.Boxes.Add({FVector(0,115,100),FVector(250,20,100),-1.f});
	TestTrue(TEXT("A blocked sidestep selects a clear lane"),Start(1,1.f,INDEX_NONE).Y<.01);
	S.Boxes.Reset();
	Warning.Type=EShot::Bolt;
	Warning.Pos=FVector(350,0,92);
	Warning.Velocity=FVector(-750,0,0);
	TestTrue(TEXT("Approaching visible bolt prompts a sidestep"),Start(-1,1.f,INDEX_NONE).Y<-.8);
	Warning.Velocity=-Warning.Velocity;
	TestTrue(TEXT("Receding bolt does not prompt a dodge"),Start(-1,1.f,INDEX_NONE).IsNearlyZero());
	S.Flights.Reset();
	P.Origin=P.Pos;
	P.Target=FVector(-100,0,0);
	P.Action(EAct::Tell,.8f);
	P.Timer=.48f;
	TestTrue(TEXT("Visible charge line prompts a lateral move"),Start(1,1.f,INDEX_NONE).Y>.8);
	S.Boxes.Add({FVector(500,0,120),FVector(25,200,120),-1.f});
	TestTrue(TEXT("Hidden charge line is ignored"),Start(1,1.f,INDEX_NONE).IsNearlyZero());
	S.Boxes.Reset();
	P.Action(EAct::Rest,1.f);
	A.Init(147,1,1.f);
	const FVector2D Original=A.Step(S,P.Id,Dt);
	S.Input.Ray=FVector::RightVector;
	const FVector2D Rotated=A.Step(S,P.Id,Dt);
	TestTrue(TEXT("Camera turn preserves the committed world direction"),
		Rotated.GetSafeNormal().Equals(FVector2D(Original.Y,-Original.X).GetSafeNormal(),.0001));
	return true;
}
#endif
#endif
