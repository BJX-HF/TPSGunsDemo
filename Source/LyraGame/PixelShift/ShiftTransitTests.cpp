#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftTransitTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static void Lane(FSimulation& S,ETool Device=ETool::Tide)
	{
		S.Start(740711,Device);
		S.Pending.Reset();
		S.bDisableSupplies=true;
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftImmediateReload,"PixelShift.Gear.ImmediateReload",Flags)
	bool FShiftImmediateReload::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			Lane(S,Device);
			const float HP=S.Mobs[0].HP;
			TestFalse(TEXT("full magazine needs no refill"),S.Reload());
			Advance(S,1,true);
			if (!TestTrue(TEXT("a single shot remains in flight before R"),S.InTransit() && S.Flights.Num()==1 &&
				S.Count()==Tool(Device).Capacity-1 && S.Mobs[0].HP==HP)) { return false; }
			const int32 FlightId=S.Flights[0].Id;
			TestTrue(TEXT("R starts the full reload duration immediately"),S.Reload() && S.Refill>0 &&
				FMath::IsNearlyEqual(S.Refill,S.RefillTime()) && S.Flights.Num()==1 && S.Flights[0].Id==FlightId);
			TestTrue(TEXT("R itself changes neither the target HP nor damage totals"),S.Mobs[0].HP==HP && S.Stats.Damage==0.f);
			TestFalse(TEXT("cannot reload twice during the same animation"),S.Reload());
			for (int32 I=0;I<120 && S.Stats.Damage==0.f;++I) { Advance(S,1); }
			TestEqual(TEXT("the fired shot still deals damage during reload"),S.Mobs[0].HP,HP-Tool(Device).Base,.01f);
			TestTrue(TEXT("the first impact happens before refill completes"),S.Refill>0.f && S.Stats.Filled==0);
			Advance(S,FMath::CeilToInt(S.RefillTime()*120.f)+2);
			TestTrue(TEXT("the magazine fills once"),S.Full() && S.Stats.Filled==1);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexReloadWindow,"PixelShift.Gear.VortexReloadWindow",Flags)
	bool FShiftVortexReloadWindow::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S);
		const float UnrelatedHP=S.Mobs[1].HP;
		TestFalse(TEXT("R at six charges leaves the full magazine alone"),S.Reload());
		Advance(S,1,true);
		if (!TestTrue(TEXT("one charge launches one traveling vortex"),S.Count()==5 && S.Flights.Num()==1 &&
			S.Flights[0].Type==EShot::Wave && !S.Flights[0].bStationary)) { return false; }
		const int32 FlightId=S.Flights[0].Id;
		TestTrue(TEXT("R starts a normal 1.35s refill with a vortex traveling"),S.InTransit() && S.Reload() &&
			FMath::IsNearlyEqual(S.RefillSpan,1.35f));
		TestFalse(TEXT("a second R cannot start another refill"),S.Reload());
		S.Equip(ETool::Falcon);
		TestTrue(TEXT("a run cannot switch away or cancel the refill"),S.Current==ETool::Tide && S.Refill>0);
		Advance(S,91);
		TestTrue(TEXT("the same vortex is now planted and continues to deal damage"),S.Flights.Num()==1 &&
			S.Flights[0].Id==FlightId && S.Flights[0].bStationary && S.Stats.VortexHits>=2 && S.Refill>0);
		TestEqual(TEXT("enemies outside the vortex are unaffected"),S.Mobs[1].HP,UnrelatedHP,.01f);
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
		--Shelf.Count();
		TestTrue(TEXT("the showcase can start a refill"),Shelf.Reload());
		Shelf.Equip(ETool::Gemini);
		TestTrue(TEXT("switching in the showcase cancels the active refill without granting ammo"),
			Shelf.Current==ETool::Gemini && Shelf.Refill==0.f && Shelf.Stats.Cancelled==1 &&
			Shelf.Ammo[int32(ETool::Tide)]==Tool(ETool::Tide).Capacity-1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexCadence,"PixelShift.Gear.VortexCadence",Flags)
	bool FShiftVortexCadence::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S);
		S.Mobs[0].Pos.Y=1350;
		S.Owned={int32(EPerk::SplitShot)};
		S.ExtraRanks[int32(EPerk::SplitShot)]=1;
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
		TestTrue(TEXT("the empty magazine refills while the deployed wind stays active"),
			S.Refill>0 && !S.Flights.IsEmpty());
		return true;
	}
}
#endif
