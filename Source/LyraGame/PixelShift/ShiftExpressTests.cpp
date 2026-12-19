#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftExpressTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static bool HasRedBee(const FSimulation& S)
	{
		return S.Mobs.ContainsByPredicate([](const FParcel& P){ return P.Alive() && P.Type==EKind::Rush; });
	}

	static void FinishStop(FSimulation& S)
	{
		S.Wave=WavesInRoom(S.Room)-1;
		S.Pending.Reset();
		S.Mobs.Reset();
		S.Tick(.02f,S.Input);
	}

	static int32 Target(FSimulation& S,EKind Type,double Y,float HP=1.f)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=Type;
		P.Pos=FVector(560,Y,0);
		P.Yaw=0.f;
		P.HP=HP;
		P.Action(EAct::Rest,20.f);
		return P.Id;
	}

	static bool Shoot(FSimulation& S,int32 TargetId)
	{
		const FParcel* P=S.Mobs.FindByPredicate([TargetId](const FParcel& Enemy){ return Enemy.Id==TargetId; });
		if (!P) { return false; }
		const int32 Kills=S.Stats.Kills;
		FInput Controls;
		Controls.Hero=FVector(-60,0,92);
		Controls.Origin=FVector(0,0,120);
		Controls.View=FVector(-120,0,120);
		Controls.Ray=(P->Center()-Controls.View).GetSafeNormal();
		Controls.bFire=true;
		S.Tick(1.f/120.f,Controls);
		Controls.bFire=false;
		for (int32 Step=0;Step<100;++Step) { S.Tick(1.f/120.f,Controls); }
		return S.Stats.Kills==Kills+1;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftRushRequests,"PixelShift.Express.Eligibility",Flags)
	bool FShiftRushRequests::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			S.Start(740711,Device);
			TestFalse(TEXT("requests are not accepted during combat"),S.CanRequest());
			FinishStop(S);
			for (int32 I=0;I<20 && S.State!=EState::Choice;++I) { S.Tick(.1f,S.Input); }
			TestTrue(TEXT("every weapon can request the red bee between stops"),S.CanRequest());
			S.bRequest=true;
			S.Enter(1);
			TestTrue(TEXT("the request adds one red bee to the next stop"),S.bExpress && !S.bRequest && HasRedBee(S));
			TestEqual(TEXT("normal challenge value"),S.RushScore(),300);
			FinishStop(S);
			TestTrue(TEXT("finishing pays the requested challenge once"),S.Stats.RushPoints==300 &&
				S.Stats.Rushes==1 && S.Stats.Score==300);
			S.Enter(3);
			TestTrue(TEXT("the next stop needs a new request"),!S.bExpress && !HasRedBee(S) && S.RushScore()==0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftRushFirst,"PixelShift.Express.RedBeeFirst",Flags)
	bool FShiftRushFirst::RunTest(const FString&)
	{
		for (const bool bFirst:{true,false})
		{
			FSimulation S;
			S.Start(740711,ETool::Falcon);
			S.bRequest=true;
			S.Enter(2);
			S.Pending.Reset();
			S.bDisableSupplies=true;
			S.Boxes.Reset();
			S.Mobs.Reset();
			const int32 Red=Target(S,EKind::Rush,0);
			const int32 Other=Target(S,EKind::Runner,510);
			Target(S,EKind::Runner,-630,900.f);
			TestTrue(TEXT("the third stop offers the first defeat before firing"),S.RushFirstAvailable() && S.RushScore()==300);
			if (!TestTrue(TEXT("ordinary gunfire resolves the first defeat"),Shoot(S,bFirst?Red:Other))) { return false; }
			TestTrue(TEXT("the first defeat locks the outcome"),S.bRushFirst==bFirst && !S.RushFirstAvailable());
			TestTrue(TEXT("ordinary gunfire resolves the second defeat"),Shoot(S,bFirst?Other:Red));
			TestTrue(TEXT("the possible bonus is held until the stop is cleared"),S.Stats.RushPoints==0 &&
				S.Stats.Rushes==0 && S.Stats.Score==200);
			const int32 Payment=bFirst?500:300;
			TestEqual(TEXT("the displayed total includes the first defeat bonus only when earned"),S.RushScore(),Payment);
			FinishStop(S);
			TestTrue(TEXT("clearance pays the challenge once"),S.Stats.RushPoints==Payment && S.Stats.Rushes==1 &&
				S.Stats.Score==200+Payment && S.Stats.RushFirsts==int32(bFirst));
			S.Enter(3);
			TestTrue(TEXT("the next stop clears the result while retaining the score"),!S.bRushFirst &&
				!S.RushFirstAvailable() && S.Stats.RushPoints==Payment);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftRushDefeat,"PixelShift.Express.DefeatAndRestart",Flags)
	bool FShiftRushDefeat::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(740711,ETool::Falcon);
		S.bRequest=true;
		S.Enter(2);
		S.Pending.Reset();
		S.bDisableSupplies=true;
		S.Boxes.Reset();
		S.Mobs.Reset();
		const int32 Red=Target(S,EKind::Rush,0);
		Target(S,EKind::Runner,650,900.f);
		if (!TestTrue(TEXT("the red bee falls first"),Shoot(S,Red) && S.bRushFirst)) { return false; }
		FFlight& Drop=S.Flights.AddDefaulted_GetRef();
		Drop.Type=EShot::Drop;
		Drop.Landing=S.Input.Hero;
		Drop.Damage=S.HP*2.f;
		Drop.Life=.001f;
		S.Tick(.02f,S.Input);
		TestTrue(TEXT("defeat awards no clearance points"),S.State==EState::Defeat && S.Stats.Rushes==0 &&
			S.Stats.RushPoints==0 && S.Stats.Score==100);
		S.Start(S.Seed,ETool::Falcon);
		TestTrue(TEXT("retry resets the challenge and run totals"),!S.bRushFirst && !S.bExpress &&
			S.Stats.RushFirsts==0 && S.Stats.RushPoints==0 && S.RushScore()==0);
		return true;
	}
}
#endif
