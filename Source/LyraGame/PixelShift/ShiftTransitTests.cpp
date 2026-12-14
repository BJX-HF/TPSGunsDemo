#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftTransitTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static void VortexLane(FSimulation& S)
	{
		S.Start(740711,ETool::Tide);
		S.Boxes.Reset();
		S.Mobs.Reset();
		for (const int32 Y:{0,850})
		{
			FParcel& P=S.Mobs.AddDefaulted_GetRef();
			P.Id=++S.NextId;
			P.Type=EKind::Whale;
			P.Pos=FVector(900,Y,0);
			P.HP=1200.f;
			P.Yaw=0;
			P.Action(EAct::Rest,20.f);
		}
		S.Input.Hero=FVector(-60,0,92);
		S.Input.View=FVector(-120,0,96);
		S.Input.Origin=FVector(0,0,96);
		S.Input.Ray=FVector::ForwardVector;
	}

	static void Advance(FSimulation& S,int32 Steps,bool bHeld=false)
	{
		FInput Controls=S.Input;
		Controls.bFire=bHeld;
		for (int32 I=0;I<Steps;++I) { S.Tick(1.f/120.f,Controls); }
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexReloadWindow,"PixelShift.Special.VortexReloadWindow",Flags)
	bool FShiftVortexReloadWindow::RunTest(const FString&)
	{
		FSimulation S;
		VortexLane(S);
		S.Mobs[1].Stamps=3;
		const float UnrelatedHP=S.Mobs[1].HP;
		TestFalse(TEXT("R at six charges leaves the unrelated mark untouched"),S.Reload());
		Advance(S,1,true);
		if (!TestTrue(TEXT("one charge launches one traveling vortex"),S.Count()==5 && S.Flights.Num()==1 &&
			S.Flights[0].Type==EShot::Wave && !S.Flights[0].bStationary)) { return false; }
		const int32 FlightId=S.Flights[0].Id;
		TestFalse(TEXT("a traveling vortex never holds the refill window"),S.InTransit() || S.CanQuickRecall());
		TestTrue(TEXT("R starts a normal 1.35s refill immediately"),S.Reload() && !S.bPending &&
			FMath::IsNearlyEqual(S.RefillSpan,1.35f) && !S.bQuickRefill && !S.bPostedInRefill);
		TestFalse(TEXT("a second R cannot start another refill"),S.Reload());
		S.Equip(ETool::Falcon);
		TestTrue(TEXT("a run cannot switch away or cancel the refill"),S.Current==ETool::Tide && S.Refill>0);
		Advance(S,91);
		TestTrue(TEXT("the same vortex is now planted and continues to deal damage"),S.Flights.Num()==1 &&
			S.Flights[0].Id==FlightId && S.Flights[0].bStationary && S.Stats.VortexHits>=2 && S.Refill>0);
		TestEqual(TEXT("the vortex deals no marks"),S.Mobs[0].Stamps,0);
		TestEqual(TEXT("R does not touch other marks"),S.Mobs[1].Stamps,3);
		TestEqual(TEXT("R does not detonate another enemy"),S.Mobs[1].HP,UnrelatedHP,.01f);
		TestTrue(TEXT("no queued refill, recall, or link event was generated"),S.Stats.Queued==0 && S.Stats.Recalls==0 &&
			S.Stats.Returned==0 && !S.Events.ContainsByPredicate([](const FFeedback& E)
			{
				return E.What==EPulse::Recall || E.What==EPulse::Link;
			}));
		Advance(S,75);
		TestTrue(TEXT("one full refill completes while the vortex is still active"),S.Full() && S.Stats.Filled==1 &&
			S.Flights.Num()==1 && S.Flights[0].Id==FlightId);

		FSimulation Cleared=S;
		Cleared.Mobs.Reset();
		Advance(Cleared,1);
		TestTrue(TEXT("finishing a wave removes deployed effects before the next encounter"),
			Cleared.State==EState::Cleared && Cleared.Flights.IsEmpty());
		S.Enter(1);
		TestTrue(TEXT("the next room starts with no previous wind"),S.Room==1 && S.Flights.IsEmpty());
		FSimulation Shelf;
		Shelf.Start(740711,ETool::Tide,true);
		Shelf.Equip(ETool::Gemini);
		TestTrue(TEXT("the inspection simulation can switch weapons"),Shelf.Current==ETool::Gemini);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexCadence,"PixelShift.Special.VortexCadence",Flags)
	bool FShiftVortexCadence::RunTest(const FString&)
	{
		FSimulation S;
		VortexLane(S);
		S.Mobs[0].Pos.Y=1350;
		S.Owned={int32(EPerk::SplitShot),int32(EPerk::TideStorm)};
		TestEqual(TEXT("six charges per refill"),S.Count(),6);
		TestEqual(TEXT("0.70 second base interval"),S.Interval(),.7f,.001f);
		Advance(S,1,true);
		if (!TestEqual(TEXT("one primary and two side vortices per trigger"),S.Flights.Num(),3)) { return false; }
		Advance(S,81,true);
		TestTrue(TEXT("holding fire cannot fire a second shot before the interval"),S.Stats.VortexShots==1 &&
			S.Stats.Fired[int32(ETool::Tide)]==1 && S.Count()==5);
		Advance(S,6,true);
		TestTrue(TEXT("the next interval spends just one more charge"),S.Stats.VortexShots==2 &&
			S.Stats.Fired[int32(ETool::Tide)]==2 && S.Count()==4);
		bool bExceededLimit=false;
		int32 PeakMain=0;
		int32 PeakLeft=0;
		int32 PeakRight=0;
		for (int32 I=0;I<400 && S.Count()>0;++I)
		{
			Advance(S,1,true);
			int32 Main=0,Left=0,Right=0;
			for (const FFlight& F:S.Flights)
			{
				if (F.Type!=EShot::Wave) { continue; }
				if (!F.bSecondary) { ++Main; }
				else if (F.Pos.Y<0.) { ++Left; }
				else { ++Right; }
			}
			bExceededLimit|=Main>3 || Left>2 || Right>2;
			PeakMain=FMath::Max(PeakMain,Main);
			PeakLeft=FMath::Max(PeakLeft,Left);
			PeakRight=FMath::Max(PeakRight,Right);
		}
		TestTrue(TEXT("rapid firing replaces older winds independently of each other"),!bExceededLimit &&
			PeakMain==3 && PeakLeft==2 && PeakRight==2);
		TestTrue(TEXT("one held burst uses exactly the six available charges"),S.Count()==0 &&
			S.Stats.Fired[int32(ETool::Tide)]==6 && S.Stats.VortexShots==6);
		Advance(S,91);
		TestTrue(TEXT("empty magazine also refills without a mark transaction or waiting for deployed wind"),
			S.Refill>0 && !S.bPending && S.Stats.Queued==0 && S.Stats.Recalls==0 && !S.Flights.IsEmpty());
		return true;
	}
}
#endif
