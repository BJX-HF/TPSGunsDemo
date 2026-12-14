#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftExpressTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FParcel Parcel(EKind Type,int32 Id,int32 Y,int32 Stamps=0)
	{
		FParcel P;
		P.Id=Id;
		P.Type=Type;
		P.HP=Kind(Type).Life;
		P.Pos=FVector(0,Y,0);
		P.Stamps=Stamps;
		P.Action(EAct::Rest,10);
		return P;
	}

	static void Platform(FSimulation& S)
	{
		S.Start(740711,ETool::Falcon);
		S.bRequest=true;
		S.Enter(2);
		S.Boxes.Reset();
		S.Mobs={Parcel(EKind::Rush,1,250),Parcel(EKind::Runner,2,0)};
	}

	static void FinishStop(FSimulation& S)
	{
		S.Wave=1;
		S.Mobs.Reset();
		S.Tick(.02f,S.Input);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftRushEligibility,"PixelShift.Express.Eligibility",Flags)
	bool FShiftRushEligibility::RunTest(const FString&)
	{
		FSimulation S;
		Platform(S);
		TestTrue(TEXT("offered even before the first mark"),S.RushPairAvailable());
		TestEqual(TEXT("base fee at the platform"),S.RushScore(),300);
		S.State=EState::Between;
		TestFalse(TEXT("only during a fight"),S.RushPairAvailable());
		S.State=EState::Fight;
		S.Mobs[1].HP=0;
		S.Mobs[1].Stamps=1;
		S.Mobs[0].Stamps=3;
		TestFalse(TEXT("one live recipient cannot pair"),S.RushPairAvailable());
		TestTrue(TEXT("post three stamps on the red parcel"),S.Reload());
		TestFalse(TEXT("a dead neighbour cannot join the return"),S.bRushPaired);

		Platform(S);
		S.Owned.Add(int32(EPerk::NextDoor));
		S.Mobs[1].Stamps=1;
		S.Mobs.Add(Parcel(EKind::Runner,3,500,1));
		TestTrue(TEXT("two ordinary returns"),S.Reload());
		TestTrue(TEXT("red parcel received spread only"),S.Mobs[0].HP<Kind(EKind::Rush).Life && S.Stats.Multi==1);
		TestTrue(TEXT("spread leaves the challenge open"),!S.bRushPaired && S.RushPairAvailable());
		S.Mobs[0].HP=0;
		S.Mobs[0].Stamps=S.Mobs[1].Stamps=S.Mobs[2].Stamps=1;
		TestFalse(TEXT("no live red parcel"),S.RushPairAvailable());
		TestTrue(TEXT("post the remaining pair"),S.Reload());
		TestEqual(TEXT("stale red stamp does not count"),S.Stats.RushPairs,0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftRushSnapshot,"PixelShift.Express.QueuedSnapshot",Flags)
	bool FShiftRushSnapshot::RunTest(const FString&)
	{
		// The last tag either adds the second stamp or removes a marked recipient.
		for (bool bSurvives : {false,true})
		{
			FSimulation S;
			Platform(S);
			S.Mobs[0].Stamps=1;
			S.Mobs[0].HP=bSurvives?1.f:200.f;
			S.Mobs[1].Stamps=bSurvives?0:1;
			S.Mobs[1].HP=bSurvives?30.f:1.f;
			FFlight& Tag=S.Flights.AddDefaulted_GetRef();
			Tag.Id=++S.NextId;
			Tag.Type=EShot::Tag;
			Tag.Pos=S.Mobs[1].Center()-FVector(300,0,0);
			Tag.Velocity=FVector(TagSpeed,0,0);
			--S.Count();
			TestTrue(TEXT("queued while a tag is travelling"),S.Reload() && S.bPending);
			TestTrue(TEXT("queueing grants no credit"),!S.bRushPaired && S.Stats.RushPairs==0);
			S.Tick(.10f,S.Input);
			TestTrue(TEXT("exactly one resolved return"),!S.bPending && S.Stats.Recalls==1);
			TestEqual(TEXT("only survivors at posting count"),S.Stats.MaxBatch,bSurvives?2:1);
			TestEqual(TEXT("use the final stamp snapshot"),S.bRushPaired,bSurvives);
			TestEqual(TEXT("count the pair at posting"),S.Stats.RushPairs,bSurvives?1:0);
			TestEqual(TEXT("no fee for the first wave"),S.Stats.RushPoints,0);
			if (bSurvives)
			{
				TestTrue(TEXT("both recipients removed by the same return"),S.Stats.Kills==2 && S.State==EState::Between);
				TestEqual(TEXT("only parcel points so far"),S.Stats.Score,200);
				S.Delay=0;
				S.Tick(.02f,S.Input);
				TestTrue(TEXT("second wave keeps credit"),S.Wave==1 && S.bRushPaired && S.RushScore()==500);
				FinishStop(S);
				TestTrue(TEXT("paid on clearance"),S.Stats.Score==700 && S.Stats.RushPoints==500 && S.Stats.Rushes==1);
				S.Enter(3);
				TestTrue(TEXT("next stop clears the flag but retains the ledger"),
					!S.bRushPaired && S.Stats.RushPairs==1 && S.Stats.RushPoints==500);
			}
			else
			{
				TestFalse(TEXT("the last partner was lost before posting"),S.RushPairAvailable());
				TestEqual(TEXT("only the base fee remains"),S.RushScore(),300);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftRushDefeat,"PixelShift.Express.DefeatAndRestart",Flags)
	bool FShiftRushDefeat::RunTest(const FString&)
	{
		FSimulation S;
		Platform(S);
		for (int32 I=0;I<2;++I)
		{
			S.Mobs[0].Stamps=S.Mobs[1].Stamps=1;
			S.Count()=0;
			TestTrue(TEXT("automatic posting qualifies"),S.Reload(true));
			TestTrue(TEXT("a qualifying pair can count only once"),S.bRushPaired && S.Stats.RushPairs==1);
			TestFalse(TEXT("do not offer a second pair"),S.RushPairAvailable());
			S.Refill=0;
		}
		FFlight& Drop=S.Flights.AddDefaulted_GetRef();
		Drop.Type=EShot::Drop;
		Drop.Landing=S.Input.Hero;
		Drop.Damage=S.HP;
		Drop.Life=.001f;
		S.Tick(.02f,S.Input);
		TestTrue(TEXT("defeat after a pair"),S.State==EState::Defeat && S.Stats.RushPairs==1);
		TestTrue(TEXT("no unpaid contract credited"),S.Stats.Rushes==0 && S.Stats.RushPoints==0 && S.Stats.Score==0);
		S.Start(S.Seed,ETool::Falcon);
		TestTrue(TEXT("retry clears the pair and contract"),!S.bRushPaired && !S.bExpress && S.Stats.RushPairs==0);
		TestTrue(TEXT("retry starts without fees"),S.Stats.RushPoints==0 && S.RushScore()==0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftRushFees,"PixelShift.Express.StopFees",Flags)
	bool FShiftRushFees::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(740711,ETool::Falcon);
		S.Enter(2);
		TestTrue(TEXT("ordinary platform has no contract"),!S.RushPairAvailable() && S.RushScore()==0);
		FinishStop(S);
		TestTrue(TEXT("ordinary clearance pays no fee"),S.Stats.RushPoints==0 && S.Stats.Score==0 && S.Stats.Rushes==0);

		S.Start(740711,ETool::Falcon);
		S.bRequest=true;
		S.Enter(1);
		TestTrue(TEXT("cold storage keeps the flat fee"),!S.RushPairAvailable() && S.RushScore()==500);
		FinishStop(S);
		TestEqual(TEXT("cold storage paid"),S.Stats.RushPoints,500);
		S.bRequest=true;
		S.Enter(2);
		FinishStop(S);
		TestTrue(TEXT("unpaired platform adds only 300"),S.Stats.RushPoints==800 && S.Stats.Score==800);
		S.bRequest=true;
		S.Enter(CampaignRooms-1);
		TestTrue(TEXT("final gate keeps the flat fee"),!S.RushPairAvailable() && S.RushScore()==500);
		if (!TestTrue(TEXT("boss and red parcel present"),S.Boss()!=nullptr && S.Remaining()==2)) { return false; }
		for (FParcel& P:S.Mobs)
		{
			if (P.Type==EKind::Boss) { P.HP=1; P.Stamps=1; }
		}
		S.Reload();
		S.Tick(.02f,S.Input);
		S.Tick(.02f,S.Input);
		TestTrue(TEXT("boss alone settles the final stop once"),S.State==EState::Victory && S.Stats.Kills==1 &&
			S.Stats.Rushes==3 && S.Stats.RushPoints==1300 && S.Stats.RushPairs==0 && S.Stats.Score==3300);
		S.Start(S.Seed,ETool::Falcon);
		TestTrue(TEXT("retry clears paid fees"),S.Stats.RushPoints==0 && S.Stats.Rushes==0 && S.Stats.Score==0);
		return true;
	}
}
#endif
