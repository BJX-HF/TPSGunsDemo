#include "ShiftShowcaseDeck.h"

#if !UE_BUILD_SHIPPING && WITH_DEV_AUTOMATION_TESTS
#include "ShiftRules.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShowcaseDeckTest,"PixelShift.Feedback.ShowcaseDeck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShowcaseDeckTest::RunTest(const FString&)
{
	using namespace Shift;
	struct FExpected
	{
		ETool Device;
		int32 Room,Split,Heavy,Seek,Pierce,Bounce,Arc,Drone,Turret,Magazine,Power,Close,Haste;
	};
	constexpr FExpected Cases[]={
		{ETool::Falcon, 7,4,0,0,0,0,3,0,0,1,1,0,0},
		{ETool::Gemini, 6,0,2,0,0,2,0,0,2,2,0,0,0},
		{ETool::Tide,   8,4,0,1,0,0,0,3,0,0,2,0,0},
		{ETool::Falcon,10,0,0,1,3,0,0,4,0,1,3,0,1},
		{ETool::Gemini,11,6,0,0,0,0,3,0,0,2,2,1,0},
		{ETool::Tide,   9,0,3,0,0,0,0,0,3,1,3,0,1}
	};
	FSimulation S;
	S.Start(3401,ETool::Gemini);
	for (int32 Invalid:{-1,0,7})
	{
		TestTrue(TEXT("unknown presets leave the active run untouched"),!FShiftShowcaseDeck::Prepare(S,Invalid,1) &&
			S.Seed==3401 && S.Current==ETool::Gemini && S.Room==0 && S.Owned.IsEmpty());
	}
	for (int32 Preset=1;Preset<=int32(UE_ARRAY_COUNT(Cases));++Preset)
	{
		const FExpected& C=Cases[Preset-1];
		const int32 Seed=96173+Preset;
		if (!TestTrue(TEXT("prepare a supported preset"),FShiftShowcaseDeck::Prepare(S,Preset,Seed))) { return false; }
		TestTrue(TEXT("the default spawn is kept in a fresh combat room"),S.State==EState::Fight &&
			S.Current==C.Device && S.StartingTool==C.Device && S.Seed==Seed && S.Room==C.Room && S.Wave==0 &&
			S.Input.Hero==FInput().Hero && S.Age==0 && S.HP==S.MaxHP && S.Shield==0);
		TestTrue(TEXT("selected ranks match the advertised build"),S.SplitCount()==C.Split &&
			S.Rank(EPerk::HeavyShot)==C.Heavy && S.Rank(EPerk::SeekingShot)==C.Seek &&
			S.Rank(EPerk::Pierce)==C.Pierce && S.Rank(EPerk::Bounce)==C.Bounce &&
			S.ArcCount()==C.Arc && S.DroneCount()==C.Drone && S.TurretCount()==C.Turret &&
			S.Rank(EPerk::Magazine)==C.Magazine && S.Rank(EPerk::Power)==C.Power &&
			S.Rank(EPerk::Close)==C.Close && S.Rank(EPerk::Haste)==C.Haste && S.Rank(EPerk::Fast)==1);
		int32 Total=0;
		for (int32 Id:S.Owned)
		{
			if (!TestTrue(TEXT("valid perk id"),Id>=0 && Id<CardCount)) { return false; }
			const int32 Rank=S.Rank(EPerk(Id));
			TestTrue(TEXT("rank is within its normal purchase limit"),Rank>0 && Rank<=RankLimit(Id));
			Total+=Rank;
		}
		TestEqual(TEXT("no more picks than the campaign grants by this stage"),Total,2+C.Room+C.Room/5);
		TestTrue(TEXT("normal expanded capacity and support counts"),S.Full() &&
			S.Count()==Tool(C.Device).Capacity*(2+C.Magazine)/2 && S.Stats.DroneCount==C.Drone &&
			S.Stats.ArcCount==C.Arc && S.Stats.TurretCount==C.Turret && S.Turrets.IsEmpty());
		TestTrue(TEXT("no synthetic actions or rewards"),!S.Stats.Kills && !S.Stats.BossKills && S.Stats.Damage==0.f &&
			!S.Stats.Hurt && !S.Stats.Score && S.Stats.Time==0.f && !S.Stats.Deployments && !S.Stats.SupplyDrops &&
			!S.bDisableSupplies && S.Flights.IsEmpty() && S.Supplies.IsEmpty() && !S.WeaponCard.IsSet() &&
			!S.Events.ContainsByPredicate([](const FFeedback& E){ return E.What!=EPulse::Start && E.What!=EPulse::Wave; }));

		FSimulation Normal;
		Normal.Seed=Seed;
		Normal.StartingTool=Normal.Current=C.Device;
		Normal.Enter(C.Room);
		if (!TestTrue(TEXT("one real full wave with the campaign queue and formation"),S.Stats.WavesStarted==1 &&
			S.Remaining()==WaveList(C.Room,0).Num() && S.Stats.WaveBudget==S.Remaining() &&
			S.Stats.Spawned==S.Mobs.Num() && !S.Mobs.IsEmpty() && S.Mobs.Num()==Normal.Mobs.Num() &&
			S.Pending==Normal.Pending && S.Formation==Normal.Formation && S.Boxes.Num()==Normal.Boxes.Num())) { return false; }
		for (int32 I=0;I<S.Mobs.Num();++I)
		{
			const FParcel& A=S.Mobs[I];
			const FParcel& B=Normal.Mobs[I];
			TestTrue(TEXT("enemies use the real spawns, full health and encounter speed"),
				A.Type==B.Type && A.Pos==B.Pos && A.HP==B.MaxHP && A.MaxHP==B.MaxHP && A.Pace==B.Pace);
		}
		if (Preset==6)
		{
			TestTrue(TEXT("the press enters with both escorts"),S.Boss() && S.Boss()->BossForm==EBossForm::Press &&
				S.Mobs.Num()==3 && S.Mobs[1].Type==EKind::Runner && S.Mobs[2].Type==EKind::Runner);
		}
		TestEqual(TEXT("only the turret decks support a real first E placement"),S.DeployTurret(),C.Turret>0);
		S.Input.bFire=true;
		S.Tick(MaxStepSeconds,S.Input);
		TestTrue(TEXT("one real trigger consumes one round and emits the normal fan"),
			S.Stats.Fired[int32(C.Device)]==1 && S.Count()==S.Capacity()-1 && S.Stats.SplitFlights==C.Split);
	}
	S.Start(3402,ETool::Falcon);
	TestTrue(TEXT("an ordinary start forgets the demonstration"),S.Room==0 && S.Owned.IsEmpty() &&
		S.Turrets.IsEmpty() && S.Count()==Tool(ETool::Falcon).Capacity);
	return true;
}
#endif
