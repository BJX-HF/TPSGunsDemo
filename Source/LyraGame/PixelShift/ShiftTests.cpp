#include "ShiftRules.h"
#include "ShiftCoin.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace ShiftTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FParcel Dummy(EKind KindId,FVector Position)
	{
		FParcel P;
		P.Type=KindId;
		P.HP=Kind(KindId).Life;
		P.Pos=Position;
		P.Ready=20;
		P.Action(EAct::Rest,20);
		return P;
	}

	static void Advance(FSimulation& S,float Seconds)
	{
		for (int32 I=0;I<FMath::RoundToInt(Seconds*60);++I) { S.Tick(1.f/60,S.Input); }
	}

	static bool IsProjectileCard(int32 Id)
	{
		return Id>=int32(EPerk::SplitShot) && Id<=int32(EPerk::SeekingShot);
	}

	static bool IsFirepowerCard(int32 Id)
	{
		return Id==int32(EPerk::Close) || Id==int32(EPerk::Fast) || Id==int32(EPerk::Power) || Id==int32(EPerk::Precision);
	}

	static bool IsDefenseCard(int32 Id)
	{
		return Id==int32(EPerk::Foam) || Id==int32(EPerk::Night) || Id==int32(EPerk::Cover) ||
			Id==int32(EPerk::Barrier) || Id==int32(EPerk::Repair);
	}

	static bool IsEffectCard(int32 Id)
	{
		return IsProjectileCard(Id) || Id==int32(EPerk::Arc) || Id==int32(EPerk::DeathBurst) ||
			(Id>=int32(EPerk::Orbit) && Id<=int32(EPerk::Drone));
	}

	static bool IsOrdinaryCard(int32 Id)
	{
		return IsEffectCard(Id) || IsFirepowerCard(Id) || IsDefenseCard(Id);
	}

	static void FinishWaveForDraft(FSimulation& S)
	{
		S.Mobs.Reset();
		S.Tick(.02f,S.Input);
		if (S.State==EState::Cleared)
		{
			S.Delay=0;
			S.Tick(.02f,S.Input);
		}
	}

	static bool ChooseOpeningCard(FSimulation& S,int32 Slot)
	{
		FinishWaveForDraft(S);
		if (!S.FirstWaveDraft() || !S.Choose(Slot) || S.State!=EState::Between) { return false; }
		S.Delay=0;
		S.Tick(.02f,S.Input);
		return S.State==EState::Fight && S.Room==0 && S.Wave==1;
	}


	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftEffects, "PixelShift.Rules.ImmediateCardModifiers", Flags)
	bool FShiftEffects::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(1947,ETool::Falcon);
		auto Crab=Dummy(EKind::Crab,FVector(-700,0,0));
		Crab.Act=EAct::Tell;
		TestEqual(TEXT("armor reduces ordinary damage"),S.Direct(100,Crab,false),55.f,.01f);
		TestEqual(TEXT("core bypasses armor"),S.Direct(100,Crab,true),165.f,.01f);
		S.Owned={int32(EPerk::Close),int32(EPerk::Fast),int32(EPerk::Cover)};
		TestEqual(TEXT("near hit increases damage through armor"),S.Direct(100,Crab,false),74.25f,.01f);
		TestEqual(TEXT("speed interval"),S.Interval(),.09984f,.0001f);
		TestEqual(TEXT("speed reload"),S.RefillTime(),.884f,.001f);
		S.State=EState::Choice; S.Wave=1; S.Offer[0]=int32(EPerk::Night);
		TestTrue(TEXT("life card can be picked"),S.Choose(0));
		TestEqual(TEXT("increased maximum health"),S.MaxHP,155.f);
		S.State=EState::Choice; S.Offer[0]=int32(EPerk::Foam);
		TestTrue(TEXT("shield card can be picked"),S.Choose(0));
		TestEqual(TEXT("shield gained immediately"),S.Shield,30.f);
		S.Mobs={Dummy(EKind::Bee,FVector(300,300,0))};
		for (int32 I=0;I<2;++I)
		{
			FFlight& F=S.Flights.AddDefaulted_GetRef();
			F.Pos=S.Input.Hero; F.Damage=20;
		}
		Advance(S,.05f);
		TestEqual(TEXT("damage lock and shield reduction"),S.Shield,13.6f,.02f);
		TestEqual(TEXT("armor takes damage before HP"),S.HP,155.f);
		S.Shield=0;
		S.Wave=1;
		FinishWaveForDraft(S);
		TestEqual(TEXT("shield card restores fifteen at a later room clear"),S.Shield,15.f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftOpeningDraft, "PixelShift.Rules.FirstWaveDraft", Flags)
	bool FShiftOpeningDraft::RunTest(const FString&)
	{
		for (int32 Slot=0;Slot<3;++Slot)
		{
			FSimulation S;
			S.Start(30003+Slot,ETool::Gemini);
			S.Count()=1;
			S.HP=86;
			TestFalse(TEXT("fight cannot offer a card"),S.FirstWaveDraft() || S.Choose(Slot));
			FinishWaveForDraft(S);
			TestTrue(TEXT("first wave opens a choice in the first room"),S.State==EState::Choice &&
				S.Room==0 && S.Wave==0 && S.FirstWaveDraft());
			TestTrue(TEXT("three different projectile changes in fixed order"),
				S.Offer[0]==int32(EPerk::SplitShot) && S.Offer[1]==int32(EPerk::HeavyShot) &&
				S.Offer[2]==int32(EPerk::SeekingShot));
			TestTrue(TEXT("first wave cannot spend the reroll or take a specialization"),
				!S.CanReroll() && !S.Reroll() && S.Tickets==1 && !S.CanSpecialize() && !S.ChooseSpecial(Slot));
			TestTrue(TEXT("one card becomes immediately owned"),S.Choose(Slot) &&
				S.Owned.Num()==1 && S.Owned[0]==int32(EPerk::SplitShot)+Slot);
			TestTrue(TEXT("selection resumes the current room with the same health, weapon and charge"),
				S.State==EState::Between && S.Room==0 && S.Wave==0 &&
				S.Current==ETool::Gemini && S.Count()==1 && S.HP==86);
			TestFalse(TEXT("the opening pick cannot be spent twice"),S.FirstWaveDraft() || S.Choose((Slot+1)%3));
			S.Delay=0;
			S.Tick(.02f,S.Input);
			TestTrue(TEXT("the second wave spawns in the first room with the card"),
				S.State==EState::Fight && S.Room==0 && S.Wave==1 && S.Remaining()>0 &&
				S.Has(EPerk(int32(EPerk::SplitShot)+Slot)));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDraws, "PixelShift.Rules.SeededOffers", Flags)
	bool FShiftDraws::RunTest(const FString&)
	{
		// 27 selection paths x 4 reroll points x 64 seeds x 3 rooms.
		int32 Fails=0, Deals=0;
		TSet<int32> Seen;
		for (int32 Seed=1;Seed<=64;++Seed) for(int32 Path=0;Path<27;++Path) for(int32 Retry=-1;Retry<3;++Retry)
		{
			FSimulation S;
			S.Start(Seed,ETool::Falcon);
			int32 Branch=Path;
			if (!ChooseOpeningCard(S,Seed%3)) { ++Fails; continue; }
			for (int32 Room=0;Room<3;++Room)
			{
				S.Wave=1;
				FinishWaveForDraft(S);
				if (S.State!=EState::Choice) { ++Fails; break; }
				uint32 Rejected=0;
				if (Retry==Room)
				{
					for (int32 Old:S.Offer)
					{
						if (!IsOrdinaryCard(Old)) { ++Fails; continue; }
						Rejected|=uint32(1u)<<Old;
					}
					if (!S.CanReroll() || !S.Reroll() || S.CanReroll() || S.Reroll()) { ++Fails; }
				}
				int32 Effects=0, Firepower=0, Defense=0;
				uint32 Page=0;
				for (int32 New:S.Offer)
				{
					if (!IsOrdinaryCard(New)) { ++Fails; continue; }
					const uint32 Bit=uint32(1u)<<New;
					Fails+=(S.Owned.Contains(New) && !Stackable(New)) || ((Page|Rejected)&Bit)!=0;
					Page|=Bit;
					Effects+=IsEffectCard(New);
					Firepower+=IsFirepowerCard(New);
					Defense+=IsDefenseCard(New);
					Seen.Add(New);
				}
				++Deals;
				Fails+=Effects!=1 || Defense!=1 || Firepower!=1;
				if (Room==0 && Retry!=Room)
				{
					Fails+=!(Page & ((1u<<int32(EPerk::Arc)) | (1u<<int32(EPerk::DeathBurst))));
				}
				const int32 Chosen=S.Offer[Branch%3];
				const int32 PriorCount=S.Owned.Num();
				const bool bNew=!S.Owned.Contains(Chosen);
				S.bRequest=Room%2==0;
				Fails+=!S.Choose(Branch%3);
				Fails+=S.bExpress!=(Room%2==0) || S.bRequest || S.Owned.Num()!=PriorCount+int32(bNew) ||
					S.Owned.IsEmpty() || S.Owned.Last()!=Chosen;
				Branch/=3;
			}
		}
		TestEqual(TEXT("all selection and reroll paths"),Fails,0);
		TestEqual(TEXT("deals"),Deals,20736);
		TestEqual(TEXT("all non-opening ordinary cards offered before a repeated projectile"),
			Seen.Num(),CardCount-SpecialCount-3);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftFreshOffers,"PixelShift.Special.FreshOffers",Flags)
	bool FShiftFreshOffers::RunTest(const FString&)
	{
		int32 Failures=0, Pages=0, AfterTicket=0;
		for (int32 Seed=1;Seed<=10000;++Seed) for (int32 Retry=0;Retry<3;++Retry) for (int32 At=-1;At<3;++At)
		{
			FSimulation S;
			S.Start(Seed,ETool(Seed%3));
			constexpr uint32 ProjectileMask=(1u<<int32(EPerk::SplitShot)) | (1u<<int32(EPerk::HeavyShot)) |
				(1u<<int32(EPerk::SeekingShot));
			constexpr uint32 ChoiceTypes[]={
				ProjectileMask | (1u<<int32(EPerk::Arc)) | (1u<<int32(EPerk::DeathBurst)) |
					(1u<<int32(EPerk::Orbit)) | (1u<<int32(EPerk::Trail)) | (1u<<int32(EPerk::Thunder)) | (1u<<int32(EPerk::Drone)),
				(1u<<int32(EPerk::Close)) | (1u<<int32(EPerk::Fast)) | (1u<<int32(EPerk::Power)) | (1u<<int32(EPerk::Precision)),
				(1u<<int32(EPerk::Foam)) | (1u<<int32(EPerk::Night)) | (1u<<int32(EPerk::Cover)) |
					(1u<<int32(EPerk::Barrier)) | (1u<<int32(EPerk::Repair))
			};
			if (!ChooseOpeningCard(S,Seed%3)) { ++Failures; continue; }
			uint32 Seen=ProjectileMask;
			Failures+=S.SeenMask!=Seen;
			auto CheckPage=[&](uint32 Rejected)
			{
				++Pages;
				uint32 Page=0;
				for (const int32 Id:S.Offer)
				{
					if (!IsOrdinaryCard(Id)) { ++Failures; continue; }
					const uint32 Bit=uint32(1u)<<Id;
					Failures+=(S.Owned.Contains(Id) && !Stackable(Id)) || ((Rejected|Page)&Bit)!=0;
					Page|=Bit;
				}
				uint32 Owned=0;
				for (int32 Id:S.Owned) { Owned|=uint32(1u)<<Id; }
				for (uint32 Type:ChoiceTypes)
				{
					const bool bRepeated=(Page&Seen&Type)!=0;
					const bool bLeftUnseen=(Type & ~(Seen|Owned|Rejected|Page))!=0;
					Failures+=bRepeated && bLeftUnseen;
				}
				Seen|=Page;
				Failures+=S.SeenMask!=Seen;
				AfterTicket+=!S.Tickets;
			};
			for (int32 Room=0;Room<3;++Room)
			{
				S.Wave=1;
				FinishWaveForDraft(S);
				if (S.State!=EState::Choice) { ++Failures; break; }
				CheckPage(0);
				if (Room==Retry)
				{
					uint32 Rejected=0;
					for (int32 Id:S.Offer)
					{
						if (IsOrdinaryCard(Id)) { Rejected|=uint32(1u)<<Id; }
					}
					Failures+=!S.Reroll() || S.Reroll();
					CheckPage(Rejected);
				}
				const int32 Slot=(Room+Seed)%3;
				Failures+=!(At==Room?S.ChooseSpecial(int32(S.Current)):S.Choose(Slot));
			}
		}
		TestEqual(TEXT("ten thousand seeds, three reroll stations, four specialization timings"),Failures,0);
		TestEqual(TEXT("regular pages including rejected and replacement pages"),Pages,480000);
		TestEqual(TEXT("replacement and all subsequent pages preserve seen history"),AfterTicket,240000);
		FSimulation Retry, Repeat;
		for (FSimulation* Sim:{&Retry,&Repeat})
		{
			Sim->Start(11,ETool::Falcon);
			TestTrue(TEXT("opening preceded the ordinary draft"),ChooseOpeningCard(*Sim,0));
			FinishWaveForDraft(*Sim);
		}
		for (int32 Slot=0;Slot<3;++Slot)
		{
			TestEqual(TEXT("same seed and route deal in the same order"),Retry.Offer[Slot],Repeat.Offer[Slot]);
		}
		TestTrue(TEXT("ordinary page recorded"),Retry.SeenMask!=0 && Retry.SeenMask==Repeat.SeenMask);
		TestTrue(TEXT("the repeated offer can be rerolled"),Retry.Reroll() && Repeat.Reroll());
		for (int32 Slot=0;Slot<3;++Slot)
		{
			TestEqual(TEXT("same seed and route reroll in the same order"),Retry.Offer[Slot],Repeat.Offer[Slot]);
		}
		Retry.Start(11,ETool::Falcon);
		TestTrue(TEXT("new run forgets prior pages"),Retry.SeenMask==0 && Retry.Tickets==1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPaths, "PixelShift.Rules.WorldAndWaves", Flags)
	bool FShiftPaths::RunTest(const FString&)
	{
		TestEqual(TEXT("fifteen campaign rooms"),CampaignRooms,15);
		TSet<int32> Arenas;
		int32 Bosses=0;
		for (int32 Room=0;Room<CampaignRooms;++Room)
		{
			FSimulation S;
			S.Enter(Room);
			const bool bBoss=(Room+1)%5==0;
			TestEqual(TEXT("boss every fifth room"),IsBossRoom(Room),bBoss);
			TestEqual(TEXT("two normal waves or three boss phases"),WavesInRoom(Room),bBoss?3:2);
			const int32 Arena=ArenaIndex(Room);
			TestTrue(TEXT("chooses one of the four authored arenas"),Arena>=0 && Arena<4);
			Arenas.Add(Arena);
			for (int32 Wave=0;Wave<WavesInRoom(Room);++Wave)
			{
				const TArray<EKind> Types=WaveList(Room,Wave);
				TestFalse(TEXT("campaign spawns a group in every wave or boss phase"),Types.IsEmpty());
				TestEqual(TEXT("a boss enters only in its first phase"),Types.Contains(EKind::Boss),bBoss && Wave==0);
				Bosses+=Types.Contains(EKind::Boss);
			}
			TestTrue(TEXT("hero start free"),S.Passable(S.Input.Hero,48,S.Boxes));
			for (const auto& P:S.Mobs)
			{
				TestTrue(TEXT("units not inside cargo"),S.Passable(P.Pos,Kind(P.Type).Radius,S.Boxes));
			}
		}
		TestEqual(TEXT("campaign uses every arena"),Arenas.Num(),4);
		TestEqual(TEXT("three campaign bosses"),Bosses,3);
		TestEqual(TEXT("endless combat uses one wave per stop"),WavesInRoom(CampaignRooms),1);
		FSimulation S;
		S.Start(88,ETool::Falcon);
		S.Mobs={Dummy(EKind::Whale,FVector(225,0,0))};
		S.Boxes={{FVector(0,0,95),FVector(95),3*Tool(ETool::Falcon).Base+1}};
		S.Input.Hero=FVector(-800,0,93);
		S.Input.Origin=FVector(-745,0,100);
		S.Input.View=FVector(-1050,0,100);
		S.Input.bFire=true;
		TestFalse(TEXT("blocks view"),S.Visible(S.Input.View,S.Mobs[0].Center()));
		const FVector Corner=S.Route(S.Input.Hero,S.Mobs[0].Pos,40);
		TestTrue(TEXT("routes around"),FMath::Abs(Corner.Y)>95);
		Advance(S,.45f);
		TestFalse(TEXT("repeated shots open the crate"),S.Boxes[0].Active());
		TestEqual(TEXT("pulse hits nearby unit once"),S.Mobs[0].HP,115.f);
		TestEqual(TEXT("seal grants shield"),S.Shield,10.f);
		TestTrue(TEXT("new line of sight"),S.Visible(S.Input.View,S.Mobs[0].Center()));
		TestTrue(TEXT("short route"),FMath::Abs(S.Route(S.Input.Hero,S.Mobs[0].Pos,40).Y)<.01);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftGear, "PixelShift.Rules.FlightAndCoverage", Flags)
	bool FShiftGear::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(91,ETool::Gemini,true);
		S.Mobs={Dummy(EKind::Whale,FVector(400,0,0)),Dummy(EKind::Whale,FVector(400,190,0))};
		S.Boxes.Reset();
		S.Input.Origin=FVector(-600,0,154);
		S.Input.View=FVector(-610,0,154);
		S.Input.bFire=true;
		Advance(S,.10f);
		TestEqual(TEXT("gemini actually travels"),S.Mobs[0].HP,205.f);
		TestEqual(TEXT("one slice in flight"),S.Flights.Num(),1);
		S.Input.bFire=false;
		S.Equip(ETool::Falcon);
		Advance(S,.4f);
		TestEqual(TEXT("projectile retains its firing weapon"),S.Stats.Hits[int32(ETool::Gemini)],1);
		TestEqual(TEXT("splash value"),S.Mobs[1].HP,167.f,.01f);
		TestEqual(TEXT("ordinary direct hit"),S.Mobs[0].HP,205.f-Tool(ETool::Gemini).Base,.01f);

		S.Start(92,ETool::Tide);
		S.Boxes.Reset();
		S.Mobs={Dummy(EKind::Whale,FVector(20,-100,0)),Dummy(EKind::Whale,FVector(20,100,0))};
		for (auto& P:S.Mobs) { P.Id=++S.NextId; P.HP=600; }
		S.Input.Hero=FVector(-900,0,96);
		S.Input.Origin=FVector(-840,0,96);
		S.Input.View=FVector(-1030,0,96);
		S.Input.Ray=FVector::ForwardVector;
		S.Input.bFire=true;
		Advance(S,.05f);
		S.Input.bFire=false;
		TestTrue(TEXT("tide launches one travelling vortex"),S.Stats.VortexShots==1 && S.Count()==5);
		TestTrue(TEXT("normal reload starts with the vortex in flight"),S.Reload() && S.Refill>0);
		Advance(S,1.f);
		TestTrue(TEXT("one vortex deals damage to both targets"),S.Stats.VortexHits>=2 &&
			S.Stats.VortexDamage>0.f);
		Advance(S,.45f);
		TestTrue(TEXT("normal reload replenishes six charges"),S.Count()==6 && S.Stats.Filled==1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCloseView, "PixelShift.Rules.CameraSelection", Flags)
	bool FShiftCloseView::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(740711,ETool::Falcon);
		S.Boxes.Reset();
		S.Input.View=FVector(-1540,40,135);
		S.Input.Ray=FVector::ForwardVector;
		S.Mobs={Dummy(EKind::Crab,FVector(-1435,20,0)),Dummy(EKind::Whale,FVector(-670,0,0))};
		TestTrue(TEXT("near crab removed from camera"),S.BetweenHeroAndCamera(S.Mobs[0]));
		TestFalse(TEXT("in front remains"),S.BetweenHeroAndCamera(S.Mobs[1]));
		TestEqual(TEXT("view pick passes rear unit"),S.Aim().Mob,1);
		S.Mobs[0].Pos.X=-970;
		TestFalse(TEXT("returns to view"),S.BetweenHeroAndCamera(S.Mobs[0]));
		S.Boxes.Add({FVector(-1080,0,100),FVector(35,90,100),-1});
		TestFalse(TEXT("blocked despite close distance"),S.Visible(S.Input.View,S.Mobs[0].Center()));
		return true;
	}

	static void FireAtBoss(FSimulation& S)
	{
		const FVector Target=S.Boss()->Center();
		S.Boxes.Reset();
		S.Input.Hero=Target-FVector(420,0,0);
		S.Input.View=Target-FVector(600,0,0);
		S.Input.Origin=Target-FVector(340,0,0);
		S.Input.Ray=FVector::ForwardVector;
		S.Input.bFire=true;
		S.Tick(.06f,S.Input);
		S.Input.bFire=false;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftEndings, "PixelShift.Rules.ThresholdsAndReset", Flags)
	bool FShiftEndings::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(313,ETool::Falcon);
		const int32 FirstBoss=4;
		S.Enter(FirstBoss);
		if (!TestTrue(TEXT("boss starts alone"),S.Boss() && S.Mobs.Num()==1)) { return false; }
		const float FullBossHP=S.Mobs[0].HP;
		S.Mobs[0].HP=FullBossHP*.69f;
		Advance(S,.03f);
		const int32 BackupA=WaveList(FirstBoss,1).Num();
		TestEqual(TEXT("backup A"),S.Remaining(),1+BackupA);
		S.Mobs[0].HP=FullBossHP*.49f;
		Advance(S,.03f);
		TestEqual(TEXT("phase 2"),S.BossFlags,3);
		S.Mobs[0].HP=FullBossHP*.34f;
		Advance(S,.1f);
		TestEqual(TEXT("backup B"),S.Remaining(),1+BackupA+WaveList(FirstBoss,2).Num());
		S.Mobs[0].HP=1;
		FireAtBoss(S);
		TestTrue(TEXT("boss ends its room immediately despite adds"),S.State==EState::Cleared);
		TestEqual(TEXT("no residual attacks"),S.Remaining()+S.Flights.Num(),0);
		TestEqual(TEXT("boss only"),S.Stats.Score,2000);
		TestEqual(TEXT("first boss award"),S.Stats.BossKills,1);
		TestFalse(TEXT("cannot reload after closure"),S.Reload());
		S.Start(313,ETool::Falcon);
		Advance(S,50);
		TestTrue(TEXT("passive play ends in failure"),S.State==EState::Defeat);
		S.Start(313,ETool::Tide);
		TestEqual(TEXT("HP restored"),S.HP,120.f);
		TestEqual(TEXT("shield and cards reset"),S.Shield+S.Owned.Num(),0.f);
		TestEqual(TEXT("new run"),S.Stats.Score,0);
		TestEqual(TEXT("room 1 opening"),S.Remaining(),4);
		const FVector Check=S.Mobs[1].Pos;
		S.Start(313,ETool::Falcon);
		TestTrue(TEXT("seed repeatable"),Check.Equals(S.Mobs[1].Pos));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCampaign, "PixelShift.Rules.CampaignAndEndless", Flags)
	bool FShiftCampaign::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(722022,ETool::Falcon);
		TestFalse(TEXT("only campaign victory unlocks the same-run endless start"),S.StartEndless());
		if (!TestTrue(TEXT("first wave draft resolved"),ChooseOpeningCard(S,0))) { return false; }
		for (int32 Room=0;Room<CampaignRooms;++Room)
		{
			if (!TestTrue(TEXT("the campaign enters its next room"),S.Room==Room && S.State==EState::Fight)) { return false; }
			S.HP=25.f;
			const int32 BeforeTickets=S.Tickets;
			if (IsBossRoom(Room))
			{
				const int32 BossIndex=S.Mobs.IndexOfByPredicate([](const FParcel& Parcel) { return Parcel.Type==EKind::Boss; });
				if (!TestTrue(TEXT("a boss room spawns its boss"),BossIndex!=INDEX_NONE)) { return false; }
				S.Mobs[BossIndex].HP=1;
				FireAtBoss(S);
				if (S.State==EState::Cleared)
				{
					S.Delay=0;
					S.Tick(.02f,S.Input);
				}
			}
			else
			{
				while (S.Wave+1<WavesInRoom(Room))
				{
					FinishWaveForDraft(S);
					if (!TestTrue(TEXT("normal wave stays in its room"),S.State==EState::Between)) { return false; }
					S.Delay=0;
					S.Tick(.02f,S.Input);
				}
				FinishWaveForDraft(S);
			}
			if (Room==CampaignRooms-1) { break; }
			if (!TestTrue(TEXT("all earlier clears offer an upgrade"),S.State==EState::Choice)) { return false; }
			const float Recovery=(IsBossRoom(Room)?40.f:24.f)+6.f*S.Rank(EPerk::Repair);
			TestEqual(TEXT("normal and boss clear restore their own HP amounts plus Repair"),S.HP,
				FMath::Min(S.MaxHP,25.f+Recovery));
			TestEqual(TEXT("a nonfinal boss awards its draft ticket"),S.Tickets,BeforeTickets+int32(IsBossRoom(Room)));
			TestTrue(TEXT("draft advances the campaign"),S.Choose(0));
		}
		TestTrue(TEXT("only the final boss completes the campaign"),S.State==EState::Victory && S.Room==CampaignRooms-1);
		TestEqual(TEXT("three confirmed boss kills"),S.Stats.BossKills,3);
		const auto Build=S.Owned;
		const int32 Score=S.Stats.Score;
		const float LastRoomTime=S.Stats.Seconds[CampaignRooms-1];
		TestTrue(TEXT("victory can continue into endless"),S.StartEndless());
		TestTrue(TEXT("endless starts at wave one with the same weapon and cards"),S.IsEndless() && S.Room==CampaignRooms &&
			S.EndlessWave()==1 && S.Current==ETool::Falcon && S.Owned==Build);
		TestTrue(TEXT("endless retains score and starts with full resources"),S.Stats.Score==Score && S.Full() && S.HP==S.MaxHP);
		FinishWaveForDraft(S);
		TestTrue(TEXT("endless has one wave before its next upgrade"),S.State==EState::Choice);
		TestFalse(TEXT("endless has no red-bee contract"),S.CanRequest());
		TestTrue(TEXT("endless time accumulates separately from campaign room time"),
			S.Stats.EndlessTime>0 && S.Stats.Seconds[CampaignRooms-1]==LastRoomTime);
		TestTrue(TEXT("endless advances without changing weapons"),S.Choose(0) && S.EndlessWave()==2 && S.Current==ETool::Falcon);
		S.Start(722022,ETool::Gemini);
		TestTrue(TEXT("starting a fresh run clears endless and its accumulated records"),
			!S.IsEndless() && S.Room==0 && S.Stats.EndlessTime==0 && S.Stats.BossKills==0 &&
			S.Owned.IsEmpty() && S.Stats.OpeningCard==INDEX_NONE && S.Current==ETool::Gemini);
		return true;
	}
	static void Lane(FSimulation& S,ETool ToolId,bool bShowcase=false)
	{
		S.Start(53022,ToolId,bShowcase);
		S.Mobs={Dummy(EKind::Whale,FVector(400,0,0))};
		S.Mobs[0].Id=++S.NextId;
		S.Mobs[0].HP=600;
		S.Boxes.Reset();
		S.Input.Hero=FVector(-660,0,118);
		S.Input.Origin=FVector(-600,0,154);
		S.Input.View=FVector(-900,0,154);
		S.Input.Ray=FVector::ForwardVector;
		if (ToolId==ETool::Gemini)
		{
			S.Input.TwinLeft=FVector(-600,-6,154);
			S.Input.TwinRight=FVector(-600,6,154);
		}
	}

	static void Once(FSimulation& S)
	{
		S.Input.bFire=true;
		S.Tick(.007f,S.Input);
		S.Input.bFire=false;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftWeaponLock,"PixelShift.Gear.RunWeaponLock",Flags)
	bool FShiftWeaponLock::RunTest(const FString&)
	{
		for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			const ETool Other=ETool((int32(ToolId)+1)%3);
			FSimulation S;
			Lane(S,ToolId);
			Once(S);
			const int32 Ammo=S.Count();
			const int32 FlightCount=S.Flights.Num();
			S.Equip(Other);
			TestTrue(TEXT("campaign equipment is locked even during a shot"),S.Current==ToolId && S.Count()==Ammo &&
				S.Flights.Num()==FlightCount && S.SwitchDelay==0);
			S.Enter(4);
			S.Equip(Other);
			TestTrue(TEXT("boss stage still uses the run's weapon"),S.Current==ToolId && S.Full());
			Lane(S,ToolId,true);
			S.Equip(Other);
			TestTrue(TEXT("showcase still demonstrates all three weapons"),S.Current==Other);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSpecPick,"PixelShift.Special.Pick",Flags)
	bool FShiftSpecPick::RunTest(const FString&)
	{
		for (int32 At=0;At<3;++At) for (int32 Slot=0;Slot<SpecialCount;++Slot)
		{
			FSimulation S;
			S.Start(711+At,ETool(Slot));
			TestFalse(TEXT("fight cannot grant a card"),S.ChooseSpecial(Slot));
			if (!TestTrue(TEXT("opening card stays separate from specialization"),ChooseOpeningCard(S,Slot))) { return false; }
			for (int32 Room=0;Room<3;++Room)
			{
				S.Wave=1;
				FinishWaveForDraft(S);
				TestEqual(TEXT("special page eligibility"),S.CanSpecialize(),Room<=At);
				TestTrue(TEXT("all three weapons can accept a red-bee contract"),S.CanRequest());
				TestFalse(TEXT("negative slot"),S.ChooseSpecial(-1));
				TestFalse(TEXT("outside special page"),S.ChooseSpecial(SpecialCount));
				TestFalse(TEXT("other weapons are unavailable in a locked run"),S.ChooseSpecial((Slot+1)%SpecialCount));
				S.bRequest=Room==At;
				if (Room==At)
				{
					TestTrue(TEXT("special after a regular reroll"),S.Reroll() && S.ChooseSpecial(Slot));
					TestTrue(TEXT("chosen card and contract persist"),
						S.bExpress && S.Tickets==0 &&
						S.Specialization()==SpecialFirst+Slot && S.Owned.Last()==SpecialFirst+Slot);
					TestTrue(TEXT("same slot stays equipped"),S.Current==ETool(Slot));
				}
				else
				{
					if (Room>At) { TestFalse(TEXT("one specialization per run"),S.ChooseSpecial(Slot)); }
					for (int32 Id:S.Offer)
					{
						TestTrue(TEXT("normal deck remains separate"),IsOrdinaryCard(Id));
					}
					TestTrue(TEXT("choose normal"),S.Choose(0));
				}
				TestFalse(TEXT("no second regular pick"),S.Choose(1));
				TestTrue(TEXT("one choice, one room"),S.Room==Room+1 && S.Stats.Cards[Room]!=INDEX_NONE);
			}
			TestEqual(TEXT("persists to boss"),S.Specialization(),SpecialFirst+Slot);
			S.Start(711,ETool::Falcon);
			TestEqual(TEXT("retry starts unspecialized"),S.Specialization(),INDEX_NONE);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCardRanks,"PixelShift.Rules.RepeatedCardRanks",Flags)
	bool FShiftCardRanks::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(42017,ETool::Falcon);
		if (!TestTrue(TEXT("opening preceded the regular deck"),ChooseOpeningCard(S,0))) { return false; }
		FinishWaveForDraft(S);
		S.Offer[0]=int32(EPerk::Arc);
		TestTrue(TEXT("first arc pick grants rank one"),S.Choose(0) && S.Rank(EPerk::Arc)==1 && S.Stats.Cards[0]==int32(EPerk::Arc));
		S.Wave=1;
		FinishWaveForDraft(S);
		S.Offer[0]=int32(EPerk::Power);
		TestTrue(TEXT("another card moves to the top of the build"),S.Choose(0) && S.Owned.Last()==int32(EPerk::Power));
		S.Wave=1;
		FinishWaveForDraft(S);
		S.Offer[0]=CardCount;
		TestFalse(TEXT("out-of-range perks cannot be bought"),S.Choose(0));
		S.Offer[0]=int32(EPerk::SplitShot);
		TestFalse(TEXT("a single-rank projectile card can't be bought twice"),S.Choose(0));
		S.Offer[0]=int32(EPerk::Arc);
		TestTrue(TEXT("a repeat raises its rank and updates recency"),Stackable(int32(EPerk::Arc)) && S.Choose(0) &&
			S.Rank(EPerk::Arc)==2 && S.Owned.Num()==3 && S.Owned.Last()==int32(EPerk::Arc));
		TestEqual(TEXT("room ledger preserves the second copy even when ownership is deduplicated"),
			S.Stats.Cards[2],int32(EPerk::Arc));
		const FParcel Target=Dummy(EKind::Whale,FVector(0,0,0));
		TestEqual(TEXT("one rank of direct damage scales the hit"),S.Direct(100,Target,false),115.f,.01f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftFirstBossDraft,"PixelShift.Perks.FirstBossDraft",Flags)
	bool FShiftFirstBossDraft::RunTest(const FString&)
	{
		const auto ClearRoom=[](FSimulation& S)
		{
			S.Wave=WavesInRoom(S.Room)-1;
			S.bBossDown=IsBossRoom(S.Room);
			FinishWaveForDraft(S);
			return S.State==EState::Choice;
		};
		const auto ProjectileSlot=[](const FSimulation& S)->int32
		{
			for (int32 I=0;I<3;++I) { if (IsProjectileCard(S.Offer[I])) { return I; } }
			return INDEX_NONE;
		};
		uint32 Alternatives[3]={};
		for (int32 Seed=1;Seed<=96;++Seed) for (int32 Opening=0;Opening<3;++Opening)
		{
			const int32 ToolSlot=Seed%3;
			FSimulation S;
			S.Start(Seed,ETool(ToolSlot));
			if (!ChooseOpeningCard(S,Opening)) { return false; }
			for (int32 Room=0;Room<4;++Room)
			{
				if (!TestTrue(TEXT("ordinary pages before the first boss still show fresh effects"),
					ClearRoom(S) && ProjectileSlot(S)==INDEX_NONE && S.Choose(0))) { return false; }
			}
			// The unrerolled deck does not naturally grant a second projectile this early.
			FSimulation Two=S;
			Two.Owned.Add(int32(EPerk::SplitShot)+(Opening+1)%3);
			TestTrue(TEXT("holding two keeps the ordinary unseen effect"),ClearRoom(Two) && ProjectileSlot(Two)==INDEX_NONE);
			const int32 Before=S.Owned.Num();
			if (!TestTrue(TEXT("clearing room five offers a projectile without granting it"),
				S.Room==4 && ClearRoom(S) && S.Tickets==2 && S.Owned.Num()==Before && ProjectileSlot(S)!=INDEX_NONE))
			{
				return false;
			}
			const int32 Slot=ProjectileSlot(S);
			const int32 Id=S.Offer[Slot];
			const int32 A=S.Offer[(Slot+1)%3], B=S.Offer[(Slot+2)%3];
			Alternatives[Opening]|=1u<<Id;
			TestTrue(TEXT("offer is unowned and leaves a firepower and a defense choice"),!S.Owned.Contains(Id) &&
				((IsFirepowerCard(A) && IsDefenseCard(B)) || (IsDefenseCard(A) && IsFirepowerCard(B))));
			FSimulation Skip=S;
			TestTrue(TEXT("skipping adds only the selected card and resumes fresh effects next room"),
				Skip.Choose((Slot+1)%3) && Skip.Room==5 && Skip.Owned.Last()==A && !Skip.Owned.Contains(Id) &&
				ClearRoom(Skip) && ProjectileSlot(Skip)==INDEX_NONE);
			FSimulation Special=S;
			TestTrue(TEXT("the player can take the current weapon special instead"),
				Special.ChooseSpecial(ToolSlot) && Special.Specialization()==SpecialFirst+ToolSlot &&
				!Special.Owned.Contains(Id));
			FSimulation Retry=S;
			for (int32 Ticket=1;Ticket>=0;--Ticket)
			{
				const uint32 Rejected=(1u<<Retry.Offer[0]) | (1u<<Retry.Offer[1]) | (1u<<Retry.Offer[2]);
				if (!TestTrue(TEXT("rerolls return to normal effects and spend just one ticket"),
					Retry.Reroll() && Retry.Tickets==Ticket && ProjectileSlot(Retry)==INDEX_NONE)) { return false; }
				for (const int32 Card:Retry.Offer)
				{
					TestTrue(TEXT("reroll excludes the previous page"),IsOrdinaryCard(Card) && !(Rejected & (1u<<Card)));
				}
			}
			TestTrue(TEXT("special remains available after both rerolls"),
				!Retry.Reroll() && Retry.ChooseSpecial(ToolSlot) && !Retry.Owned.Contains(Id));
			TestTrue(TEXT("accepting adds one new projectile and keeps the opening one"),
				S.Choose(Slot) && S.Room==5 && S.Owned.Num()==Before+1 && S.Owned.Last()==Id &&
				S.Has(EPerk(int32(EPerk::SplitShot)+Opening)) && S.Tickets==2);
		}
		for (int32 Opening=0;Opening<3;++Opening)
		{
			TestEqual(TEXT("each opening can see both alternatives across seeds"),
				Alternatives[Opening],(7u^(1u<<Opening))<<int32(EPerk::SplitShot));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPerkDeal,"PixelShift.Perks.NaturalOffers",Flags)
	bool FShiftPerkDeal::RunTest(const FString&)
	{
		struct FRoute { int32 Seed; EPerk Perk; int32 Slot; };
		const FRoute Routes[]={{710014,EPerk::Orbit,0},{710018,EPerk::Trail,0},
			{710001,EPerk::Thunder,0},{710005,EPerk::Drone,2}};
		for (const FRoute& Route:Routes) for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			S.Start(Route.Seed,ToolId);
			if (!TestTrue(TEXT("slot two still takes the larger opening projectile"),ChooseOpeningCard(S,1))) { return false; }
			FinishWaveForDraft(S);
			if (!TestTrue(TEXT("take the third visible card after the first room"),S.Choose(2) && S.Room==1)) { return false; }
			FinishWaveForDraft(S);
			S.Delay=0;
			S.Tick(.02f,S.Input);
			FinishWaveForDraft(S);
			TestEqual(TEXT("a natural second-room offer with no rerolls"),S.Offer[Route.Slot],int32(Route.Perk));
			TestFalse(TEXT("offered does not mean owned"),S.Has(Route.Perk));
			FSimulation Rerolled=S;
			TestTrue(TEXT("drawing a new page leaves the weapon special available"),Rerolled.Reroll() &&
				Rerolled.CanSpecialize() && Rerolled.ChooseSpecial(int32(ToolId)) &&
				Rerolled.Specialization()==SpecialFirst+int32(ToolId));
			TestTrue(TEXT("the selected route is active in room three"),S.Choose(Route.Slot) && S.Room==2 &&
				S.Has(Route.Perk) && S.Rank(Route.Perk)==1 && !Stackable(int32(Route.Perk)));
		}

		for (int32 Seed=1;Seed<=96;++Seed)
		{
			FSimulation S;
			S.Start(Seed,ETool(Seed%3));
			if (!ChooseOpeningCard(S,Seed%3)) { return false; }
			for (int32 Room=0;Room<CampaignRooms-1;++Room)
			{
				S.Wave=WavesInRoom(Room)-1;
				S.bBossDown=IsBossRoom(Room);
				FinishWaveForDraft(S);
				int32 Slot=0;
				for (int32 I=0;I<3;++I)
				{
					const int32 Id=S.Offer[I];
					if (Id>=int32(EPerk::Orbit))
					{
						TestFalse(TEXT("owned standalone effects are never dealt twice"),S.Owned.Contains(Id));
						Slot=I;
					}
				}
				if (!TestTrue(TEXT("ordinary draft remains usable"),S.Choose(Slot))) { return false; }
				if (Room==6)
				{
					TestTrue(TEXT("all four effects can be selected naturally by the seventh clear"),S.Has(EPerk::Orbit) &&
						S.Has(EPerk::Trail) && S.Has(EPerk::Thunder) && S.Has(EPerk::Drone));
				}
			}
			S.bBossDown=true;
			FinishWaveForDraft(S);
			if (!TestTrue(TEXT("the four perks survive entry to endless"),S.StartEndless() && S.Has(EPerk::Orbit) &&
				S.Has(EPerk::Trail) && S.Has(EPerk::Thunder) && S.Has(EPerk::Drone))) { return false; }
			for (int32 I=0;I<12;++I)
			{
				FinishWaveForDraft(S);
				TestTrue(TEXT("no endless duplicates, no weapon swap"),S.Current==ETool(Seed%3) &&
					S.Offer[0]<int32(EPerk::Orbit) && S.Offer[1]<int32(EPerk::Orbit) && S.Offer[2]<int32(EPerk::Orbit));
				if (!TestTrue(TEXT("a repeatable choice remains after saturation"),S.Choose(I%3))) { return false; }
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSynergy,"PixelShift.Special.CardPairHints",Flags)
	bool FShiftSynergy::RunTest(const FString&)
	{
		FSimulation S;
		int32 Displayed=0;
		for (int32 Id=0;Id<CardCount;++Id)
		{
			S.Owned.Reset();
			TestTrue(TEXT("never promises an unavailable synergy"),!*S.ComboHint(Id));
			for (int32 Other=0;Other<Id;++Other)
			{
				S.Owned={Other};
				const FString A=S.ComboHint(Id);
				S.Owned={Id};
				TestEqual(TEXT("both pick orders show the same interaction"),A,FString(S.ComboHint(Other)));
				if (!A.IsEmpty())
				{
					++Displayed;
					const bool bProjectile=IsProjectileCard(Other) &&
						(IsProjectileCard(Id) || (Id>=SpecialFirst && Id<SpecialFirst+SpecialCount));
					const bool bEnlarged=Other==int32(EPerk::HeavyShot) && Id>=int32(EPerk::Orbit) && Id<=int32(EPerk::Thunder);
					const bool bFaster=Other==int32(EPerk::Fast) && Id==int32(EPerk::Drone);
					TestTrue(TEXT("every hint corresponds to a working combination"),bProjectile || bEnlarged || bFaster);
				}
			}
		}
		TestEqual(TEXT("ten direct combinations have a hint"),Displayed,10);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftBarrier,"PixelShift.Rules.FirstHitBarrier",Flags)
	bool FShiftBarrier::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(42034,ETool::Falcon);
		S.Owned={int32(EPerk::Barrier)};
		const auto LandAtHero=[&S]()
		{
			FFlight& Drop=S.Flights.AddDefaulted_GetRef();
			Drop.Type=EShot::Drop;
			Drop.Landing=S.Input.Hero;
			Drop.Life=.001f;
			Drop.Damage=20.f;
			S.Tick(.02f,S.Input);
		};
		S.Enter(1);
		TestTrue(TEXT("room begins with a fresh barrier"),S.bBarrierReady);
		LandAtHero();
		TestTrue(TEXT("first attack consumes the barrier before it can hurt"),
			!S.bBarrierReady && S.HP==120.f && S.Stats.BlockedHits==1 && S.Stats.Hurt==0);
		Advance(S,.7f);
		LandAtHero();
		TestTrue(TEXT("a later attack in the same room costs health"),
			S.HP==100.f && S.Stats.Hurt==1 && S.Stats.BlockedHits==1);
		S.Enter(2);
		LandAtHero();
		TestTrue(TEXT("a new room restores the barrier"),
			S.HP==100.f && S.Stats.Hurt==1 && S.Stats.BlockedHits==2 && !S.bBarrierReady);
		return true;
	}

	static void ExtraParcel(FSimulation& S,int32 Y,int32 X=400)
	{
		FParcel P=Dummy(EKind::Whale,FVector(X,Y,0));
		P.Id=++S.NextId;
		S.Mobs.Add(P);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftImmediateEffects,"PixelShift.Rules.ArcAndDeathBurst",Flags)
	bool FShiftImmediateEffects::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Falcon);
		S.Owned={int32(EPerk::Arc)};
		S.ExtraRanks[int32(EPerk::Arc)]=1;
		ExtraParcel(S,180);
		ExtraParcel(S,320);
		const int32 Near=S.Mobs[1].Id;
		const FVector Source=S.Mobs[0].Center();
		S.Mobs[1].HP=9;
		Once(S);
		Advance(S,.2f);
		TestTrue(TEXT("one lightning strike hits the nearest enemy and caps damage at its remaining HP"),
			S.Stats.ArcHits==1 && S.Stats.Kills==1 && S.Stats.ArcDamage==9.f);
		TestTrue(TEXT("lightning identifies the direct hit position and struck enemy"),
			S.Events.ContainsByPredicate([Near,Source](const FFeedback& E)
			{
				return E.bArc && E.What==EPulse::Burst && E.Who==Near && E.End.Equals(Source);
			}));

		Lane(S,ETool::Falcon);
		S.Owned={int32(EPerk::DeathBurst)};
		ExtraParcel(S,220);
		ExtraParcel(S,450);
		S.Mobs[0].HP=1;
		S.Mobs[1].HP=10;
		const int32 Outside=S.Mobs[2].Id;
		Once(S);
		Advance(S,.2f);
		TestTrue(TEXT("death burst hits its near neighbour and does not start a second explosion"),
			S.Stats.Kills==2 && S.Stats.BurstHits==1 && S.Stats.BurstDamage==10.f &&
			S.Mobs.Num()==1 && S.Mobs[0].Id==Outside && S.Mobs[0].HP==Kind(EKind::Whale).Life);
		return true;
	}





	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTideStorm,"PixelShift.Special.TideStorm",Flags)
	bool FShiftTideStorm::RunTest(const FString&)
	{
		FSimulation Normal, Storm;
		for (FSimulation* Sim:{&Normal,&Storm})
		{
			Lane(*Sim,ETool::Tide);
			Sim->Input.Origin.Z=Sim->Input.View.Z=96;
			Sim->Mobs[0].Pos.X=-100;
			if (Sim==&Storm) { Sim->Owned={int32(EPerk::TideStorm)}; }
			Once(*Sim);
			TestTrue(TEXT("one vortex begins its travel with one charge spent"),
				Sim->Flights.Num()==1 && !Sim->Flights[0].bStationary && Sim->Count()==5);
			Advance(*Sim,.65f);
			TestTrue(TEXT("it stops near the target to apply damage and slow"),
				Sim->Flights.Num()==1 && Sim->Flights[0].bStationary && Sim->Mobs[0].HP<600 &&
				Sim->Stats.VortexDamage>0 && Sim->Stats.SlowHits>0);
		}
		TestEqual(TEXT("ordinary and specialized vortex deal the same opening damage"),
			Storm.Stats.VortexDamage,Normal.Stats.VortexDamage,.01f);
		TestTrue(TEXT("one specialized main vortex records one stationary storm"),Storm.Stats.Storms==1 && Normal.Stats.Storms==0);
		TestTrue(TEXT("specialized storm permits a normal reload while it persists"),Storm.Reload());
		Advance(Normal,1.7f);
		Advance(Storm,1.7f);
		TestTrue(TEXT("damage only accrues for the storm after the normal period"),
			Storm.Stats.StormDamage>0 && Normal.Stats.StormDamage==0 &&
			Storm.Stats.VortexDamage>Normal.Stats.VortexDamage && Storm.Stats.StormDamage<=Storm.Stats.VortexDamage);
		TestTrue(TEXT("the refill completes while the storm deals its own damage"),Storm.Count()==6 && Storm.Stats.Filled==1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftGeminiBounce,"PixelShift.Special.GeminiBounce",Flags)
	bool FShiftGeminiBounce::RunTest(const FString&)
	{
		for (const bool bHeavy:{false,true})
		{
			FSimulation S;
			Lane(S,ETool::Gemini);
			S.Input.TwinLeft=S.Input.Origin;
			S.Owned={int32(EPerk::GeminiBounce)};
			if (bHeavy) { S.Owned.Add(int32(EPerk::HeavyShot)); }
			ExtraParcel(S,390);
			ExtraParcel(S,555);
			const int32 First=S.Mobs[0].Id, Second=S.Mobs[1].Id;
			Once(S);
			Advance(S,.75f);
			const float Base=Tool(ETool::Gemini).Base*(bHeavy?1.25f:1.f);
			TestEqual(TEXT("one coin can score only one bounce"),S.Stats.BounceHits,1);
			TestEqual(TEXT("bounce inherits the enlarged or ordinary coin damage"),S.Stats.BounceDamage,Base*CoinBounceScale,.02f);
			TestEqual(TEXT("rebound damage reaches the second target"),S.Mobs[1].HP,Kind(EKind::Whale).Life-Base*CoinBounceScale,.02f);
			TestEqual(TEXT("a nearby third target receives no rebound splash or chain"),S.Mobs[2].HP,Kind(EKind::Whale).Life);
			const FFeedback* Direct=S.Events.FindByPredicate([First](const FFeedback& E)
			{
				return E.Who==First && (E.What==EPulse::Hit || E.What==EPulse::Core);
			});
			const FFeedback* Bounce=S.Events.FindByPredicate([Second](const FFeedback& E) { return E.bBounced && E.Who==Second; });
			TestTrue(TEXT("second hit event connects its contact to the first coin impact"),
				Direct && Bounce && Bounce->What==EPulse::Hit && Bounce->End.Equals(Direct->Pos,.05));
		}
		FSimulation Covered;
		Lane(Covered,ETool::Gemini);
		Covered.Owned={int32(EPerk::GeminiBounce)};
		ExtraParcel(Covered,390);
		Covered.Boxes.Add({FVector(362,190,105),FVector(105,18,105),-1});
		Once(Covered);
		Advance(Covered,.75f);
		TestTrue(TEXT("wall blocks the path to the second target"),
			Covered.Stats.Hits[1]==1 && Covered.Stats.BounceHits==0 && Covered.Mobs[1].HP==Kind(EKind::Whale).Life);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCastArt,"PixelShift.Gear.FeedbackAfterSwitch",Flags)
	bool FShiftCastArt::RunTest(const FString&)
	{
		for (const ETool Id:{ETool::Falcon,ETool::Gemini})
		{
			for (const bool bCrate:{false,true})
			{
				FSimulation S;
				Lane(S,Id,true);
				S.Mobs[0].HP=1;
				if (bCrate) { S.Boxes.Add({FVector(170,0,100),FVector(40,80,100),1}); }
				else if (Id==ETool::Gemini)
				{
					FParcel Adjacent=Dummy(EKind::Runner,FVector(330,150,0));
					Adjacent.Id=++S.NextId;
					S.Mobs.Add(Adjacent);
				}
				Once(S);
				S.Equip(Id==ETool::Falcon?ETool::Gemini:ETool::Falcon);
				S.Events.Reset();
				Advance(S,.45f);
				bool bHit=false, bSplash=false, bOpen=false, bKill=false, bLand=false;
				for (const auto& E:S.Events)
				{
					switch (E.What)
					{
						case EPulse::Hit:
						case EPulse::Core:
						case EPulse::BoxHit: bHit=true; break;
						case EPulse::Open: bOpen=true; break;
						case EPulse::Burst: bSplash=true; break;
						case EPulse::Kill: bKill=true; break;
						case EPulse::Land: bLand=true; break;
						default: continue;
					}
					TestTrue(TEXT("cast keeps its original visual identity"),E.Device==Id);
				}
				const FString Label=FString::Printf(TEXT("%d after switch, crate=%d"),int32(Id),bCrate);
				TestTrue(*Label,bHit && bKill && bOpen==bCrate && bLand==(Id==ETool::Gemini) &&
					bSplash==(bCrate || Id==ETool::Gemini));
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCoinForm,"PixelShift.Gear.CoinFlight",Flags)
	bool FShiftCoinForm::RunTest(const FString&)
	{
		TestEqual(TEXT("matching starting size"),CoinMotion::Scale(0),1.f);
		TestEqual(TEXT("full size in combat"),CoinMotion::Scale(140),4.f);
		TestEqual(TEXT("same size in studio"),CoinMotion::Scale(26,true),4.f);
		const FQuat A=CoinMotion::Rotation(155,1);
		const FQuat B=CoinMotion::Rotation(155,-1);
		TestTrue(TEXT("opposite spin from the two faces"),A.GetAxisZ().Y*B.GetAxisZ().Y<0);
		TestTrue(TEXT("reveals the rim, leaves the face visible"),A.GetAxisX().X<.92 && A.GetAxisX().X>.48);
		FSimulation S;
		Lane(S,ETool::Gemini);
		Once(S);
		if (!TestEqual(TEXT("one coin out"),S.Flights.Num(),1)) { return false; }
		TestEqual(TEXT("left coin turns clockwise"),S.Flights[0].SpinSide,1.f);
		Advance(S,.4f);
		Once(S);
		if (!TestEqual(TEXT("right coin in flight"),S.Flights.Num(),1)) { return false; }
		TestEqual(TEXT("right coin turns the other way"),S.Flights[0].SpinSide,-1.f);
		// A centreline missing a body by 9 cm now catches the rim. The
		// same line missing by 20 cm is outside the expanded radius.
		for (double Offset:{9.,20.})
		{
			Lane(S,ETool::Gemini,true);
			S.Input.Origin=FVector(-600,0,96);
			S.Input.TwinLeft.Reset();
			S.Input.View=FVector(-900,0,96);
			S.Mobs[0].Pos.Y=Kind(EKind::Whale).Radius+Offset;
			Once(S);
			Advance(S,.45f);
			TestEqual(TEXT("rim follows the expanded silhouette"),S.Stats.Hits[1],Offset<10?1:0);
		}
		return true;
	}


	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCoinPush,"PixelShift.Gear.CoinKnockback",Flags)
	bool FShiftCoinPush::RunTest(const FString&)
	{
		auto Create=[](FSimulation& S,EKind KindId)
		{
			Lane(S,ETool::Gemini,true);
			S.Mobs[0].Type=KindId;
			S.Mobs[0].HP=Kind(KindId).Life+600;
			S.Input.Origin=S.Input.View=FVector(-600,0,S.Mobs[0].Center().Z);
			S.Input.TwinLeft.Reset();
			S.Input.TwinRight.Reset();
		};
		const float Distances[]={115.f,96.f,55.f,32.f,0.f,78.f};
		for (int I=0;I<6;++I)
		{
			FSimulation S;
			Create(S,EKind(I));
			Once(S);
			S.Equip(ETool::Falcon);
			Advance(S,.63f);
			TestEqual(TEXT("one hit after switching"),S.Stats.Hits[1],1);
			TestEqual(TEXT("size-dependent displacement"),float(S.Mobs[0].Pos.X)-400.f,Distances[I],.15f);
			TestEqual(TEXT("no vertical drift"),float(S.Mobs[0].Pos.Z),0.f);
			TestEqual(TEXT("shove finished"),S.Mobs[0].PushLeft,0.f);
		}
		FSimulation S;
		Create(S,EKind::Whale);
		S.Mobs.Add(Dummy(EKind::Whale,FVector(400,190,0)));
		S.Mobs[1].Id=++S.NextId;
		Once(S);
		Advance(S,.37f);
		TestTrue(TEXT("visible motion over time"),S.Mobs[0].Pos.X>400 && S.Mobs[0].Pos.X<455);
		Advance(S,.30f);
		TestTrue(TEXT("nearby enemy moves a shorter distance away from contact"),
			S.Mobs[1].Pos.Y>195 && S.Mobs[1].Pos.Y<209 && S.Mobs[1].HP==167.f);
		Create(S,EKind::Whale);
		S.Boxes.Add({FVector(520,0,100),FVector(16,160,100),-1});
		Once(S);
		Advance(S,.65f);
		TestTrue(TEXT("stop at the crate"),S.Mobs[0].Pos.X>429 && S.Mobs[0].Pos.X<432 &&
			S.Passable(S.Mobs[0].Pos,Kind(EKind::Whale).Radius*.83f,S.Boxes));
		Create(S,EKind::Runner);
		S.Mobs[0].Pos.X=1700;
		Once(S);
		Advance(S,1.2f);
		TestTrue(TEXT("stop at stage limits"),S.Mobs[0].Pos.X>1753 && S.Mobs[0].Pos.X<1755);
		Create(S,EKind::Crab);
		auto& Crab=S.Mobs[0];
		Crab.Action(EAct::Tell,1.2f);
		Crab.Origin=Crab.Pos;
		Crab.Target=Crab.Origin-FVector(620,0,0);
		Once(S);
		Advance(S,.52f);
		TestTrue(TEXT("committed warning stays put"),Crab.Act==EAct::Tell && Crab.Origin.Equals(Crab.Pos));
		Crab.Action(EAct::Lunge,1.4f);
		Once(S);
		Advance(S,.46f);
		TestTrue(TEXT("no jump during dash"),Crab.PushLeft==0 && Crab.Pos.Equals(FMath::Lerp(Crab.Origin,Crab.Target,Crab.Progress()),.01));
		Lane(S,ETool::Falcon);
		Once(S);
		Advance(S,.5f);
		TestTrue(TEXT("falcon shots do not push"),FMath::IsNearlyEqual(S.Mobs[0].Pos.X,400.));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPorts,"PixelShift.Gear.Emission",Flags)
	bool FShiftPorts::RunTest(const FString&)
	{
		FSimulation S;
		const EShot Kinds[]={EShot::Shot,EShot::Coin,EShot::Wave};
		const FName Names[]={TEXT("Falcon_Port"),TEXT("Gemini_SunL"),TEXT("Tide_Port")};
		for (int32 Index=0;Index<3;++Index)
		{
			Lane(S,ETool(Index));
			TestTrue(TEXT("uses the correct Blender pivot"),S.Port()==Names[Index]);
			const FVector Start=S.Input.TwinLeft.Get(S.Input.Origin);
			Once(S);
			TestTrue(TEXT("one unique moving shape"),S.Flights.Num()==1 && S.Flights[0].Type==Kinds[Index]);
			if (S.Flights.Num()!=1) { return false; }
			TestTrue(TEXT("leaves from the lit face"),S.Flights[0].Landing.Equals(Start));
			TestEqual(TEXT("no early damage"),S.Mobs[0].HP,600.f);
			TestTrue(TEXT("travels forward"),S.Flights[0].Pos.X>Start.X);
			TestEqual(TEXT("single charge spent"),S.Count(),Tool(ETool(Index)).Capacity-1);
			if (Index==int32(ETool::Tide))
			{
				Advance(S,1.f);
				TestTrue(TEXT("water vortex damage is recorded on contact"),
					S.Stats.VortexHits>0 && S.Stats.VortexDamage>0);
				continue;
			}
			Advance(S,.4f);
			TestFalse(TEXT("no stray graphic"),S.InTransit());
			TestEqual(TEXT("only one direct contact"),S.Stats.Hits[Index],1);
			if (Index==1)
			{
				TestTrue(TEXT("remaining position is right"),S.Port()==TEXT("Gemini_SunR"));
				Once(S);
				TestTrue(TEXT("second coin leaves right"),S.Flights.Num()==1 && S.Flights[0].Landing.Equals(S.Input.TwinRight.GetValue()));
				TestEqual(TEXT("both dark"),S.Count(),0);
				Advance(S,.5f);
				TestTrue(TEXT("empty weapon reloads automatically"),S.Refill>0 && !S.Count());
				Advance(S,1.5f);
				TestTrue(TEXT("reload confirms both"),S.Count()==2 && S.Port()==TEXT("Gemini_SunL"));
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftReload, "PixelShift.Gear.ReloadOnly", Flags)
	bool FShiftReload::RunTest(const FString&)
	{
		for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			Lane(S,ToolId);
			TestFalse(TEXT("full magazine refuses reload"),S.Reload());
			Once(S);
			const int32 Charges=S.Count();
			const float EnemyHP=S.Mobs[0].HP;
			const int32 Casts=S.Flights.Num();
			TestTrue(TEXT("reload starts immediately with a projectile already travelling"),S.Reload() &&
				S.RefillSpan==S.RefillTime() && S.Count()==Charges && S.Flights.Num()==Casts);
			TestEqual(TEXT("pressing reload deals no damage"),S.Mobs[0].HP,EnemyHP);
			TestFalse(TEXT("reload cannot restart while in progress"),S.Reload());
			S.Input.bFire=true;
			Advance(S,.78f);
			TestEqual(TEXT("reload holds continuous fire input"),S.Stats.Fired[int32(ToolId)],1);
			TestTrue(TEXT("the original projectile deals damage on contact"),S.Mobs[0].HP<EnemyHP);
			S.Input.bFire=false;
			Advance(S,S.Refill+.06f);
			TestTrue(TEXT("one confirmed refill restores the magazine"),S.Full() && S.Stats.Filled==1);
		}
		// The same step that completes a right-side refill resolves the left port again.
		FSimulation S;
		Lane(S,ETool::Gemini);
		S.Count()=1;
		S.Reload();
		Advance(S,S.RefillTime()-.04f);
		TestTrue(TEXT("reload is still in progress"),S.Count()==1 && S.Refill>0);
		S.Input.bFire=true;
		S.Tick(.070f,S.Input);
		TestTrue(TEXT("same-frame refill fires from the left port"),S.Flights.Num()==1 &&
			S.Flights[0].Landing.Equals(S.Input.TwinLeft.GetValue()) && S.Count()==1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCancel,"PixelShift.Gear.ShowcaseSwitchCancelsReload",Flags)
	bool FShiftCancel::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Gemini,true);
		Once(S);
		TestTrue(TEXT("partly spent weapon starts reload"),S.Reload());
		S.Equip(ETool::Gemini);
		TestTrue(TEXT("selecting the same weapon preserves reload"),S.Refill>0);
		S.Equip(ETool::Falcon);
		TestTrue(TEXT("another showcase weapon cancels the refill and leaves the projectile travelling"),
			S.Refill==0 && S.InTransit() && S.Stats.Cancelled==1);
		Advance(S,.45f);
		const float AfterCoin=600.f-Tool(ETool::Gemini).Base;
		TestEqual(TEXT("travelling coin still deals its original damage"),S.Mobs[0].HP,AfterCoin);
		TestFalse(TEXT("full alternate weapon refuses reload"),S.Reload());
		S.Equip(ETool::Gemini);
		Advance(S,.28f);
		TestTrue(TEXT("left remains empty"),S.Count()==1 && S.Port()==TEXT("Gemini_SunR"));
		TestTrue(TEXT("reselected weapon can start a fresh reload"),S.Reload() && S.Refill==S.RefillTime());
		S.Enter(2);
		TestTrue(TEXT("room transition restores all ammunition"),S.Refill==0 && S.Flights.IsEmpty() &&
			S.Ammo[0]==Tool(ETool::Falcon).Capacity && S.Ammo[1]==Tool(ETool::Gemini).Capacity &&
			S.Ammo[2]==Tool(ETool::Tide).Capacity);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftOcclusion,"PixelShift.Gear.CoverAndPulses",Flags)
	bool FShiftOcclusion::RunTest(const FString&)
	{
		for (int32 i=0;i<2;++i)
		{
			FSimulation S; Lane(S,ETool(i));
			S.Boxes={{FVector(-145,0,98),FVector(95,140,98),-1}};
			Once(S);
			Advance(S,.58f);
			TestEqual(TEXT("blocked"),S.Mobs[0].HP,600.f);
			TestTrue(TEXT("wall stops the shot before any enemy damage"),S.Stats.Damage==0.f && !S.InTransit());
			S.Boxes={{FVector(-627,0,95),FVector(14,95,95),-1}};
			Once(S);
			Advance(S,.48f);
			TestEqual(TEXT("cannot peek through wall touching character"),S.Mobs[0].HP,600.f);
			S.Boxes.Reset();
			S.Input.Ray=FVector::UpVector;
			Once(S);
			S.Reload();
			Advance(S,3.6f);
			TestTrue(TEXT("a missed shot leaves the weapon fully loaded after reload"),!S.InTransit() && S.Full());
		}
		FSimulation S; Lane(S,ETool::Tide);
		S.Boxes={{FVector(-145,0,98),FVector(95,140,98),-1}};
		Once(S);
		Advance(S,.65f);
		TestTrue(TEXT("cover stops the vortex on the near side"),
			S.Flights.Num()==1 && S.Flights[0].bStationary && S.Flights[0].Pos.X < S.Boxes[0].Center.X);
		TestEqual(TEXT("vortex cannot damage through solid cover"),S.Mobs[0].HP,600.f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftAutomaticTime,"PixelShift.Gear.EmptyRecovery",Flags)
	bool FShiftAutomaticTime::RunTest(const FString&)
	{
		for (const ETool Id:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			const FMachine& Data=Tool(Id);
			FSimulation S;
			Lane(S,Id);
			S.Count()=1;
			Once(S);
			TestEqual(TEXT("last shot consumes the final charge"),S.Count(),0);
			Advance(S,Data.Interval+.06f);
			TestTrue(TEXT("empty weapon starts a normal automatic reload"),S.Count()==0 &&
				S.Refill>0 && S.RefillSpan==S.RefillTime() && S.Stats.Filled==0);
			Advance(S,S.Refill+.05f);
			TestTrue(TEXT("automatic reload completes exactly once"),S.Full() && S.Stats.Filled==1);
		}
		return true;
	}

	enum class ETrialChoice : uint8 { Effect, Firepower, Defense };

	static int32 TrialOfferSlot(const FSimulation& S,ETrialChoice Choice)
	{
		for (int32 Slot=0;Slot<UE_ARRAY_COUNT(S.Offer);++Slot)
		{
			const int32 Id=S.Offer[Slot];
			const bool bMatches=Choice==ETrialChoice::Effect ? IsEffectCard(Id) :
				(Choice==ETrialChoice::Firepower ? IsFirepowerCard(Id) : IsDefenseCard(Id));
			if (bMatches) { return Slot; }
		}
		return 0;
	}

	static int32 TrialCard(const FSimulation& S,int32 Slot)
	{
		return Slot==0 ? S.Stats.OpeningCard : S.Stats.Cards[Slot-1];
	}

	static constexpr TCHAR PerkEffectHeaders[]=TEXT(",orbit_hits,orbit_damage,trail_hits,trail_damage,thunder_hits,thunder_damage,drone_hits,drone_damage\n");

	static FString PerkEffectFields(const FStats& Stats)
	{
		return FString::Printf(TEXT(",%d,%.6f,%d,%.6f,%d,%.6f,%d,%.6f\n"),
			Stats.OrbitHits,Stats.OrbitDamage,Stats.TrailHits,Stats.TrailDamage,Stats.ThunderHits,Stats.ThunderDamage,
			Stats.DroneHits,Stats.DroneDamage);
	}

	static constexpr TCHAR DirectTrialHeaders[]=TEXT(",opening,split_flights,heavy_flights,seeking_turns,pierce_hits,secondary_hits,seeking_hits,pierce_damage,secondary_damage,split_hits,split_damage,boss_kills,vortex_shots,vortex_hits,vortex_damage,storms,storm_damage,slow_hits,arc_hits,arc_damage,burst_hits,burst_damage,blocked_hits,port5,port6,port7,port8,port9,port10,port11,port12,port13,port14,port15,vortex_first_hits,vortex_first_damage,vortex_ticks,vortex_tick_damage,guided_cores,boss_damage,boss_core_hits,boss_core_damage,damage_taken,stalls,explosions,runner_attacks,runner_attack_hits,runner_attack_damage,bee_attacks,bee_attack_hits,bee_attack_damage,whale_attacks,whale_attack_hits,whale_attack_damage,crab_attacks,crab_attack_hits,crab_attack_damage,boss_attacks,boss_attack_hits,boss_attack_damage,rush_attacks,rush_attack_hits,rush_attack_damage,bounce_hits,bounce_damage,first_hit_time,first_kill_time,hurt1,hurt2,hurt3,taken_damage1,taken_damage2,taken_damage3,stalls1,stalls2,stalls3");

	// Record only test-controller frames. Mid-room drafts and healing never reset the room totals.
	struct FTrialRun : FSimulation
	{
		struct FPressure
		{
			int32 Hurt=0;
			float Taken=0;
			int32 Stalls=0;
		};
		FPressure EarlyRooms[3]={};
		float FirstHitTime=-1.f;
		float FirstKillTime=-1.f;
		float FirstFireTime=-1.f;
		double FirstFireDistance=-1.;
		double FirstFireOriginDistance=-1.;
		int32 EarlyShots=0;
		int32 PerkOfferedRoom=0;
		int32 PerkAcquiredRoom=0;

		void AdvanceTrial(float Dt,const FInput& Controls)
		{
			const int32 At=Room;
			const FPressure Before={Stats.Hurt,Stats.DamageTaken,Stats.Stalls};
			Tick(Dt,Controls);
			if (FirstHitTime<0.f && Stats.Damage>0.f) { FirstHitTime=Stats.Time; }
			if (FirstKillTime<0.f && Stats.Kills>0) { FirstKillTime=Stats.Time; }
			if (At>=0 && At<UE_ARRAY_COUNT(EarlyRooms))
			{
				FPressure& Sample=EarlyRooms[At];
				Sample.Hurt+=Stats.Hurt-Before.Hurt;
				Sample.Taken+=Stats.DamageTaken-Before.Taken;
				Sample.Stalls+=Stats.Stalls-Before.Stalls;
			}
		}
	};

	static FString DirectTrialFields(const FTrialRun& S)
	{
		const auto& M=S.Stats;
		FString Fields=FString::Printf(TEXT(",%d,%d,%d,%d,%d,%d,%d,%.1f,%.1f,%d,%.1f"),TrialCard(S,0),
			M.SplitFlights,M.HeavyFlights,M.SeekingTurns,M.PierceHits,M.SecondaryHits,M.SeekingHits,
			M.PierceDamage,M.SecondaryDamage,M.SecondaryHits,M.SecondaryDamage);
		Fields+=FString::Printf(TEXT(",%d,%d,%d,%.1f,%d,%.1f,%d,%d,%.1f,%d,%.1f,%d"),
			M.BossKills,M.VortexShots,M.VortexHits,M.VortexDamage,M.Storms,M.StormDamage,M.SlowHits,M.ArcHits,M.ArcDamage,
			M.BurstHits,M.BurstDamage,M.BlockedHits);
		for (int32 Room=4;Room<CampaignRooms;++Room) { Fields+=FString::Printf(TEXT(",%.2f"),M.Seconds[Room]); }
		Fields+=FString::Printf(TEXT(",%d,%.1f,%d,%.1f,%d,%.1f,%d,%.1f"),
			M.VortexHits-M.VortexTicks,M.VortexDamage-M.VortexTickDamage,M.VortexTicks,M.VortexTickDamage,
			M.GuidedCores,M.BossDamage,M.BossCoreHits,M.BossCoreDamage);
		Fields+=FString::Printf(TEXT(",%.1f,%d,%d"),M.DamageTaken,M.Stalls,M.Explosions);
		for (int32 K=0;K<UE_ARRAY_COUNT(M.Attacks);++K)
		{
			Fields+=FString::Printf(TEXT(",%d,%d,%.1f"),M.Attacks[K],M.AttackHits[K],M.AttackDamage[K]);
		}
		Fields+=FString::Printf(TEXT(",%d,%.1f,%.3f,%.3f"),M.BounceHits,M.BounceDamage,S.FirstHitTime,S.FirstKillTime);
		for (const auto& R:S.EarlyRooms) { Fields+=FString::Printf(TEXT(",%d"),R.Hurt); }
		for (const auto& R:S.EarlyRooms) { Fields+=FString::Printf(TEXT(",%.1f"),R.Taken); }
		for (const auto& R:S.EarlyRooms) { Fields+=FString::Printf(TEXT(",%d"),R.Stalls); }
		return Fields+PerkEffectFields(M);
	}

	static bool DamageLedgerMatches(const FTrialRun& S)
	{
		const auto& M=S.Stats;
		if ((M.Damage>0.f)!=(S.FirstHitTime>=0.f) || (M.Kills>0)!=(S.FirstKillTime>=0.f) ||
			S.FirstHitTime>M.Time || S.FirstKillTime>M.Time ||
			(M.Kills>0 && (S.FirstHitTime<0.f || S.FirstKillTime<S.FirstHitTime))) { return false; }
		FTrialRun::FPressure Sum;
		for (int32 I=0;I<UE_ARRAY_COUNT(S.EarlyRooms);++I)
		{
			const auto& R=S.EarlyRooms[I];
			if (R.Hurt<0 || R.Taken<0 || R.Stalls<0 || (R.Hurt>0)!=(R.Taken>0) ||
				(I>S.Room && (R.Hurt || R.Stalls))) { return false; }
			Sum.Hurt+=R.Hurt;
			Sum.Taken+=R.Taken;
			Sum.Stalls+=R.Stalls;
		}
		if (Sum.Hurt>M.Hurt || Sum.Taken>M.DamageTaken+.05f || Sum.Stalls>M.Stalls) { return false; }
		if (S.Room<UE_ARRAY_COUNT(S.EarlyRooms) && (Sum.Hurt!=M.Hurt || Sum.Stalls!=M.Stalls ||
			!FMath::IsNearlyEqual(Sum.Taken,M.DamageTaken,.05f))) { return false; }
		int32 Hits=0;
		float Received=0;
		for (int32 K=0;K<UE_ARRAY_COUNT(M.Attacks);++K)
		{
			if (M.AttackHits[K]>M.Attacks[K] || (M.AttackDamage[K]>0)!=(M.AttackHits[K]>0)) { return false; }
			Hits+=M.AttackHits[K];
			Received+=M.AttackDamage[K];
		}
		if (Hits!=M.Hurt || !FMath::IsNearlyEqual(Received,M.DamageTaken,.05f) ||
			M.Explosions>M.Kills || (M.BurstHits && !M.Explosions) ||
			(S.Current!=ETool::Tide && M.SlowHits>0)) { return false; }
		if (M.VortexShots!=M.Fired[int32(ETool::Tide)] || M.VortexTicks>M.VortexHits ||
			M.VortexTickDamage>M.VortexDamage || M.VortexDamage>M.Damage+1.f ||
			M.GuidedCores>M.Criticals || M.GuidedCores>M.VortexHits-M.VortexTicks ||
			(M.GuidedCores>0 && !S.Has(EPerk::SeekingShot)) ||
			M.BossCoreHits>M.Criticals || M.BossCoreDamage>M.BossDamage || M.BossDamage>M.Damage+1.f) { return false; }
		float Cleared=0.f;
		for (int32 Room=4;Room<CampaignRooms;Room+=5)
		{
			if (S.Room<Room) { break; }
			const float HP=FMath::RoundToFloat(Kind(EKind::Boss).Life*HealthScale(Room,EKind::Boss));
			if (S.Room==Room && S.State!=EState::Victory)
			{
				return M.BossDamage>=Cleared-1.f && M.BossDamage<=Cleared+HP+1.f;
			}
			Cleared+=HP;
		}
		return FMath::IsNearlyEqual(M.BossDamage,Cleared,1.f);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTrialPressure,"PixelShift.Pressure.EarlyRoomLedger",Flags)
	bool FShiftTrialPressure::RunTest(const FString&)
	{
		FTrialRun S;
		S.Start(6632,ETool::Tide);
		const auto Land=[&S](float Damage)
		{
			FFlight& F=S.Flights.AddDefaulted_GetRef();
			F.Type=EShot::Drop;
			F.Sender=EKind::Whale;
			F.Landing=S.Input.Hero;
			F.Life=.001f;
			F.Damage=Damage;
			++S.Stats.Attacks[int32(F.Sender)];
			S.AdvanceTrial(.02f,S.Input);
		};
		S.Shield=10.f;
		Land(15.f);
		Land(15.f);
		TestTrue(TEXT("shield and life count once, damage lock does not count"),S.Shield==0.f && S.HP==115.f &&
			S.EarlyRooms[0].Hurt==1 && S.EarlyRooms[0].Taken==15.f);
		if (!TestTrue(TEXT("draft without leaving the room"),ChooseOpeningCard(S,2))) { return false; }
		S.Protection=0.f;
		Land(12.f);
		TestTrue(TEXT("wave two accumulates inside room one"),S.EarlyRooms[0].Hurt==2 && S.EarlyRooms[0].Taken==27.f);
		S.Enter(1);
		S.HP=7.f;
		S.Protection=0.f;
		Land(25.f);
		TestTrue(TEXT("lethal hit capped at remaining health, unvisited room zero"),
			S.State==EState::Defeat && S.EarlyRooms[1].Hurt==1 && S.EarlyRooms[1].Taken==7.f &&
			S.EarlyRooms[2].Hurt==0 && S.EarlyRooms[2].Taken==0.f && DamageLedgerMatches(S));
		const FString RoomAndPerkFields=FString(TEXT(",2,1,0,27.0,7.0,0.0,0,0,0"))+PerkEffectFields(S.Stats);
		TestTrue(TEXT("CSV keeps the nine room deltas before the effect fields"),DirectTrialFields(S).EndsWith(RoomAndPerkFields));
		return true;
	}

	// Comparative trials exercise real combat and the live draw logic, but use a simplified
	// point controller. Never interpret these values as human win rates or enjoyment data.
	enum class EVortexTrial : uint8 { None, Baseline, Edge };

	struct FTrial
	{
		const TCHAR* Name;
		ETool Initial;
		bool bTapFire;
		float Speed;
		float Error;
		bool bExpress=false;
		bool bBossFirst=false;
		bool bClusters=false;
		bool bSingleCoin=false;
		bool bSpecial=false;
		bool bRetarget=false;
		bool bWeakpoints=false;
		ETrialChoice FirstChoice=ETrialChoice::Firepower;
		int32 OpeningSlot=0;
		int32 SpecialAt=0;
		bool bKeepDistance=false;
		int32 Dispatch=0;
		EVortexTrial VortexTrial=EVortexTrial::None;
		int32 TargetPerk=INDEX_NONE;
	};

	static FTrial TideTrialProfile()
	{
		return {TEXT("tide"),ETool::Tide,false,263,39};
	}

	static int32 TrialSeed(int32 Index,bool bValidation)
	{
		return bValidation ? 510109+293*Index : 16237+101*Index;
	}

	static int32 SharedTrialSeed(int32 Index)
	{
		return Index<12 ? TrialSeed(Index,false) : TrialSeed(Index-12,true);
	}

	static void ChooseTrialCard(FTrialRun& Run,const FTrial& Profile,ETrialChoice Preference)
	{
		const int32 Room=Run.Room+1;
		if (Profile.TargetPerk!=INDEX_NONE)
		{
			for (int32 Slot=0;Slot<UE_ARRAY_COUNT(Run.Offer);++Slot)
			{
				if (Run.Offer[Slot]!=Profile.TargetPerk) { continue; }
				if (!Run.PerkOfferedRoom) { Run.PerkOfferedRoom=Room; }
				if (Room>=2 && !Run.PerkAcquiredRoom && Run.Choose(Slot))
				{
					Run.PerkAcquiredRoom=Room;
					return;
				}
				break;
			}
		}
		const int32 Slot=TrialOfferSlot(Run,Preference);
		const int32 Chosen=Run.Offer[Slot];
		if (Run.Choose(Slot) && Chosen==Profile.TargetPerk && !Run.PerkAcquiredRoom) { Run.PerkAcquiredRoom=Room; }
	}

	static bool InsideMainVortexEdge(const FSimulation& S,const FInput& Controls,const FParcel& Target)
	{
		const FVector Axis=(Target.Center()-Controls.Origin).GetSafeNormal();
		const float Scale=S.Has(EPerk::HeavyShot)?HeavyScale:1.f;
		return S.Visible(Controls.Hero+FVector(0,0,33),Controls.Origin) &&
			S.InWave(Target,Controls.Origin,Axis,SweepRange,Scale);
	}

	static FTrialRun Trial(int32 Seed,const FTrial& Profile)
	{
		FTrialRun S;
		S.Start(Seed,Profile.Initial);
		FInput C=S.Input;
		float T=0;
		float Side=1;
		FRandomStream Error(Seed+67);
		const float Phase=Error.FRandRange(-3,3);
		int32 Last=0;
		float TargetDelay=.32f;
		constexpr float Dt=1.f/30.f;
		while (!S.WonOrLost() && T<1800.f)
		{
			T+=Dt;
			if (S.State==EState::Choice)
			{
				if (S.FirstWaveDraft()) { S.Choose(Profile.OpeningSlot); }
				else
				{
					S.bRequest=S.CanRequest() && (Profile.bExpress || (Profile.Dispatch>0 && S.Room==1));
					const ETrialChoice Next=Profile.FirstChoice==ETrialChoice::Effect ?
						ETrialChoice::Firepower : ETrialChoice::Effect;
					const ETrialChoice Preference=S.Room==0?Profile.FirstChoice:(S.Room%3==1?Next:ETrialChoice::Defense);
					if (S.Room==Profile.SpecialAt && Profile.bSpecial) { S.ChooseSpecial(int32(Profile.Initial)); }
					else { ChooseTrialCard(S,Profile,Preference); }
				}
				C=S.Input;
				TargetDelay=.38f;
				continue;
			}
			const auto* Focus=S.Focus(true);
			if (!Focus)
			{
				float Closest=FLT_MAX;
				for (const auto& P:S.Mobs)
				{
					const float D=FVector::Dist2D(P.Pos,C.Hero);
					if (P.Alive() && D<Closest) { Focus=&P; Closest=D; }
				}
			}
			if (Profile.bBossFirst)
			{
				const FParcel* Boss=S.Boss();
				if (Boss && Boss->Alive() && S.Visible(C.Hero,Boss->Center())) { Focus=Boss; }
			}
			if (Profile.bClusters)
			{
				int32 BestCount=0;
				double BestDistance=DBL_MAX;
				for (const FParcel& Target:S.Mobs)
				{
					if (!Target.Alive() || !S.Visible(C.Hero,Target.Center())) { continue; }
					const double Distance=FVector::DistSquared2D(C.Hero,Target.Pos);
					if (Distance>FMath::Square(1300.)) { continue; }
					int32 Cluster=0;
					for (const FParcel& Nearby:S.Mobs)
					{
						Cluster+=Nearby.Alive() && FVector::DistSquared2D(Target.Pos,Nearby.Pos)<=FMath::Square(185.);
					}
					if (Cluster>BestCount || (Cluster==BestCount && Distance<BestDistance))
					{
						BestCount=Cluster;
						BestDistance=Distance;
						Focus=&Target;
					}
				}
			}
			if (Profile.bRetarget)
			{
				double BestDistance=DBL_MAX;
				for (const FParcel& Other:S.Mobs)
				{
					if (!Other.Alive() || !S.Visible(C.Hero,Other.Center())) { continue; }
					const double Distance=FVector::DistSquared2D(C.Hero,Other.Pos);
					if (Distance<BestDistance) { BestDistance=Distance; Focus=&Other; }
				}
			}
			bool bAimAtRedCore=false;
			if (Profile.Dispatch>=2 && S.RushFirstAvailable())
			{
				if (const auto* Red=S.Mobs.FindByPredicate([](const FParcel& P){return P.Type==EKind::Rush && P.Alive();}))
				{
					Focus=Red;
					bAimAtRedCore=Profile.Dispatch==3;
				}
			}
			C.bFire=false;
			bool bEarlyShot=false;
			double TargetDistance=-1.;
			FVector TargetCenter=FVector::ZeroVector;
			if (Focus)
			{
				if (Last!=Focus->Id) { TargetDelay=.23f; Last=Focus->Id; }
				const FVector Direction=(Focus->Pos-C.Hero).GetSafeNormal2D();
				const FVector Across(-Direction.Y,Direction.X,0);
				const float D=FVector::Dist2D(Focus->Pos,C.Hero);
				const bool bNear=S.Current==ETool::Tide;
				const float DesiredDistance=Profile.bKeepDistance?970.f:(bNear?690.f:1220.f);
				float Want=D>DesiredDistance?.88f:(D<(Profile.bKeepDistance?750.f:430.f)?-.57f:0);
				if (!S.Visible(C.Hero,Focus->Center())) { Want=.82f; }
				if (FMath::Fmod(T,2.6f)<Dt) { Side*=-1; }
				const FVector Step=(Direction*Want+Across*Side*.79f).GetClampedToMaxSize(1.f)*Profile.Speed*Dt;
				if (S.Passable(C.Hero+Step,43,S.Boxes)) { C.Hero+=Step; }
				else
				{
					if (S.Passable(C.Hero+FVector(Step.X,0,0),43,S.Boxes)) { C.Hero.X+=Step.X; }
					if (S.Passable(C.Hero+FVector(0,Step.Y,0),43,S.Boxes)) { C.Hero.Y+=Step.Y; }
					Side*=-1;
				}
				C.View=C.Hero-Direction*235+Across*53+FVector(0,0,72);
				if (!S.Visible(C.Hero,C.View)) { C.View=C.Hero+FVector(0,0,68); }
				C.Origin=C.Hero+Direction*78+Across*19+FVector(0,0,36);
				const FVector ErrorVector=Across*FMath::Sin(4.21f*T+Phase)+FVector(0,0,FMath::Sin(3.62f*T-Phase));
				const bool bAimAtCore=Profile.bWeakpoints || bAimAtRedCore || (Profile.bBossFirst && Focus->Type==EKind::Boss);
				const FVector TargetPoint=bAimAtCore ? Focus->Core() : Focus->Center();
				const FVector Goal=TargetPoint+ErrorVector*(Profile.Error*(.55f+D*.00035f));
				C.Ray=(Goal-C.View).GetSafeNormal();
				TargetDelay-=Dt;
				const bool bFireWindow=!Profile.bTapFire || FMath::Fmod(T,.22f)<.10f;
				const bool bInsideOriginalGate=!bNear || D<1100;
				if (TargetDelay<=0 && bFireWindow)
				{
					bEarlyShot=bNear && !bInsideOriginalGate && Profile.VortexTrial==EVortexTrial::Edge &&
						InsideMainVortexEdge(S,C,*Focus);
					C.bFire=bInsideOriginalGate || bEarlyShot;
					if (C.bFire && Profile.VortexTrial!=EVortexTrial::None)
					{
						TargetDistance=D;
						TargetCenter=Focus->Center();
					}
				}
				if (Profile.bSingleCoin && S.Current==ETool::Gemini && S.Count()==1)
				{
					// This route reloads after each coin to exercise a slower cadence.
					S.Reload();
				}
			}
			const int32 Before=S.Stats.VortexShots;
			S.AdvanceTrial(Dt,C);
			if (Profile.VortexTrial!=EVortexTrial::None && S.Stats.VortexShots>Before)
			{
				if (bEarlyShot) { S.EarlyShots+=S.Stats.VortexShots-Before; }
				if (S.FirstFireTime<0.f)
				{
					const FFeedback* Fire=S.Events.FindByPredicate([](const FFeedback& Event)
					{
						return Event.What==EPulse::Fire && Event.Device==ETool::Tide;
					});
					S.FirstFireTime=S.Stats.Time;
					S.FirstFireDistance=TargetDistance;
					S.FirstFireOriginDistance=FVector::Distance(Fire?Fire->Pos:C.Origin,TargetCenter);
				}
			}
			S.Events.Reset();
		}
		return S;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexEdge,"PixelShift.Balance.VortexEdge",Flags)
	bool FShiftVortexEdge::RunTest(const FString&)
	{
		FString Table=TEXT("strategy,seed,opening,opening_taken,won,zone,seconds,hp,hurt,damage,first_hit_time,first_kill_time,port1,port2,port3,port4,port5,hurt1,hurt2,hurt3,taken_damage1,taken_damage2,taken_damage3,stalls,vortex_shots,vortex_hits,vortex_first_hits,main_vortex_hits,hits_per_main_vortex,boss_kills,boss_damage,boss_core_hits,boss_core_damage,guided_cores,first_fire_time,first_fire_d,first_fire_origin_distance,early_shots");
		Table+=PerkEffectHeaders;
		int32 Rows=0, EarlierFirstFires=0, EarlierFirstHits=0;
		const auto WriteTrial=[&](const FTrial& Profile,const FTrialRun& Sim)
		{
			const auto& M=Sim.Stats;
			const int32 MainHits=M.Hits[int32(ETool::Tide)];
			const double HitsPerMainVortex=M.VortexShots>0 ? double(MainHits)/M.VortexShots : 0.;
			const bool bWon=Sim.State==EState::Victory;
			Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%.3f,%.6f,%d,%.1f,%.3f,%.3f"),Profile.Name,Sim.Seed,
				int32(EPerk::SplitShot)+Profile.OpeningSlot,M.OpeningCard,bWon,Sim.Room+1,M.Time,Sim.HP,M.Hurt,M.Damage,
				Sim.FirstHitTime,Sim.FirstKillTime);
			for (int32 Room=0;Room<5;++Room) { Table+=FString::Printf(TEXT(",%.2f"),M.Seconds[Room]); }
			for (const auto& Room:Sim.EarlyRooms) { Table+=FString::Printf(TEXT(",%d"),Room.Hurt); }
			for (const auto& Room:Sim.EarlyRooms) { Table+=FString::Printf(TEXT(",%.1f"),Room.Taken); }
			Table+=FString::Printf(TEXT(",%d,%d,%d,%d,%d,%.6f,%d,%.1f,%d,%.1f,%d,%.3f,%.3f,%.3f,%d"),
				M.Stalls,M.VortexShots,M.VortexHits,M.VortexHits-M.VortexTicks,MainHits,HitsPerMainVortex,M.BossKills,
				M.BossDamage,M.BossCoreHits,M.BossCoreDamage,M.GuidedCores,Sim.FirstFireTime,Sim.FirstFireDistance,
				Sim.FirstFireOriginDistance,Sim.EarlyShots);
			Table+=PerkEffectFields(M);
			++Rows;
		};

		for (int32 Slot=0;Slot<3;++Slot)
		{
			FTrial Baseline=TideTrialProfile();
			Baseline.Name=TEXT("distance_gate");
			Baseline.OpeningSlot=Slot;
			Baseline.VortexTrial=EVortexTrial::Baseline;
			FTrial Edge=Baseline;
			Edge.Name=TEXT("vortex_edge");
			Edge.VortexTrial=EVortexTrial::Edge;
			int32 EarlyShots=0;
			for (int32 Index=0;Index<48;++Index)
			{
				const int32 Seed=SharedTrialSeed(Index);
				const FTrialRun A=Trial(Seed,Baseline);
				const FTrialRun B=Trial(Seed,Edge);
				const int32 Opening=int32(EPerk::SplitShot)+Slot;
				TestTrue(TEXT("each pair shares a seed and the requested enhancement"),A.Seed==Seed && B.Seed==Seed &&
					(A.Stats.OpeningCard==INDEX_NONE || A.Stats.OpeningCard==Opening) &&
					(B.Stats.OpeningCard==INDEX_NONE || B.Stats.OpeningCard==Opening) &&
					A.Current==ETool::Tide && B.Current==ETool::Tide);
				TestTrue(TEXT("baseline obeys the original first-shot distance gate"),
					A.EarlyShots==0 && (A.FirstFireTime<0.f || A.FirstFireDistance<1100.));
				TestTrue(TEXT("the wider gate preserves or advances the first shot"),
					A.FirstFireTime<0.f || (B.FirstFireTime>=0.f && B.FirstFireTime<=A.FirstFireTime));
				for (const FTrialRun* Run:{&A,&B})
				{
					const bool bFired=Run->Stats.VortexShots>0;
					TestTrue(TEXT("first fire telemetry reflects actual main vortex launches"),
						bFired==(Run->FirstFireTime>=0.f) && bFired==(Run->FirstFireDistance>=0.) &&
						bFired==(Run->FirstFireOriginDistance>=0.) && Run->FirstFireTime<=Run->Stats.Time &&
						(Run->FirstHitTime<0.f || Run->FirstFireTime<=Run->FirstHitTime) &&
						Run->EarlyShots<=Run->Stats.VortexShots);
					TestTrue(TEXT("paired run preserves the damage and pressure ledger"),DamageLedgerMatches(*Run));
				}
				EarlyShots+=B.EarlyShots;
				const bool bEarlierFirstFire=B.FirstFireTime>=0.f && (A.FirstFireTime<0.f || B.FirstFireTime<A.FirstFireTime);
				TestTrue(TEXT("an advanced first shot uses the extension beyond the old gate"),
					!bEarlierFirstFire || (B.FirstFireDistance>=1100. && B.EarlyShots>0));
				EarlierFirstFires+=bEarlierFirstFire;
				EarlierFirstHits+=B.FirstHitTime>=0.f && (A.FirstHitTime<0.f || B.FirstHitTime<A.FirstHitTime);
				WriteTrial(Baseline,A);
				WriteTrial(Edge,B);
			}
			TestTrue(FString::Printf(TEXT("opening %d has actual shots outside the baseline gate"),Slot+1),EarlyShots>0);
		}
		TestEqual(TEXT("48 seeds x three openings x two firing policies"),Rows,288);
		TestTrue(TEXT("the wider gate permits an earlier shot on matched runs"),EarlierFirstFires>0);
		TestTrue(TEXT("at least one matched run turns its earlier firing opportunity into earlier damage"),EarlierFirstHits>0);
		AddInfo(FString::Printf(TEXT("VortexEdge earlier initial shots %d/144, earlier initial hits %d/144"),
			EarlierFirstFires,EarlierFirstHits));
		const FString Directory=FPaths::ProjectSavedDir()/TEXT("PixelShift");
		IFileManager::Get().MakeDirectory(*Directory,true);
		TestTrue(TEXT("matched vortex edge trials saved"),FFileHelper::SaveStringToFile(Table,*(Directory/TEXT("VortexEdge.csv")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPerkRoutes,"PixelShift.Balance.PerkRoutes",Flags)
	bool FShiftPerkRoutes::RunTest(const FString&)
	{
		struct FRoute
		{
			const TCHAR* Name;
			int32 Target;
		};
		static constexpr FRoute Routes[]={
			{TEXT("baseline"),INDEX_NONE},
			{TEXT("orbit"),int32(EPerk::Orbit)},
			{TEXT("trail"),int32(EPerk::Trail)},
			{TEXT("thunder"),int32(EPerk::Thunder)},
			{TEXT("drone"),int32(EPerk::Drone)}
		};
		FString Table=TEXT("strategy,seed,weapon,opening,opening_taken,first_card,target_perk,first_offered_room,acquired_room,acquired,target_hits,target_damage,won,lost,timed_out,zone,failed_room,seconds,hp,kills,boss_kills,damage,slow_hits");
		Table+=PerkEffectHeaders;
		int32 Rows=0;
		int32 Acquisitions[UE_ARRAY_COUNT(Routes)]={};
		for (int32 Index=0;Index<48;++Index)
		{
			const int32 Seed=SharedTrialSeed(Index);
			for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
			{
				FTrial Profile={Routes[0].Name,ToolId,false,263,39};
				Profile.FirstChoice=ETrialChoice::Firepower;
				Profile.OpeningSlot=Index%3;
				const int32 Opening=int32(EPerk::SplitShot)+Profile.OpeningSlot;
				const FTrialRun Baseline=Trial(Seed,Profile);
				for (int32 RouteIndex=0;RouteIndex<UE_ARRAY_COUNT(Routes);++RouteIndex)
				{
					const FRoute& Route=Routes[RouteIndex];
					Profile.Name=Route.Name;
					Profile.TargetPerk=Route.Target;
					const FTrialRun Sim=RouteIndex==0 ? Baseline : Trial(Seed,Profile);
					const auto& M=Sim.Stats;
					const int32 Hits[]={0,M.OrbitHits,M.TrailHits,M.ThunderHits,M.DroneHits};
					const float Damage[]={0.f,M.OrbitDamage,M.TrailDamage,M.ThunderDamage,M.DroneDamage};
					const bool bAcquired=Sim.PerkAcquiredRoom>0;
					const bool bWon=Sim.State==EState::Victory;
					const bool bLost=Sim.State==EState::Defeat;
					const FString Context=FString::Printf(TEXT("%s seed %d weapon %d"),Route.Name,Seed,int32(ToolId));

					TestTrue(Context+TEXT(" uses its paired seed, weapon and opening"),
						Sim.Seed==Seed && Sim.Current==ToolId && TrialCard(Sim,0)==TrialCard(Baseline,0) &&
						(M.OpeningCard==INDEX_NONE || M.OpeningCard==Opening) &&
						TrialCard(Sim,1)==TrialCard(Baseline,1) && M.Seconds[0]==Baseline.Stats.Seconds[0]);
					TestTrue(Context+TEXT(" reads acquisition from a naturally offered card"),
						(Route.Target==INDEX_NONE || bAcquired==Sim.Has(EPerk(Route.Target))) &&
						(Sim.PerkOfferedRoom<2 || bAcquired) &&
						(!bAcquired || (Sim.PerkAcquiredRoom>=2 && Sim.PerkAcquiredRoom<=CampaignRooms &&
							Sim.PerkOfferedRoom>0 && Sim.PerkOfferedRoom<=Sim.PerkAcquiredRoom &&
							M.Cards[Sim.PerkAcquiredRoom-1]==Route.Target)));
					TestTrue(Context+TEXT(" follows the baseline policy until the requested perk is acquired"),
						bAcquired || (Sim.State==Baseline.State && Sim.Room==Baseline.Room &&
							M.Time==Baseline.Stats.Time && M.Damage==Baseline.Stats.Damage && Sim.HP==Baseline.HP));

					float PerkDamage=0.f;
					bool bValidEffects=true;
					for (int32 Effect=1;Effect<UE_ARRAY_COUNT(Routes);++Effect)
					{
						const bool bOwned=Sim.Has(EPerk(Routes[Effect].Target));
						bValidEffects&=Hits[Effect]>=0 && FMath::IsFinite(Damage[Effect]) && Damage[Effect]>=0.f &&
							(Hits[Effect]>0)==(Damage[Effect]>0.f) && (bOwned || Hits[Effect]==0);
						PerkDamage+=Damage[Effect];
					}
					TestTrue(Context+TEXT(" records only damage actually dealt by owned perks"),
						bValidEffects && PerkDamage<=M.Damage+1.f);
					TestTrue(Context+TEXT(" records kills once and slows only with Tide"),
						M.BossKills>=0 && M.BossKills<=M.Kills && M.BossKills<=3 &&
						(!bWon || M.BossKills==3) && (ToolId==ETool::Tide || M.SlowHits==0) &&
						M.Score==100*M.Kills+1900*M.BossKills+M.RushPoints && DamageLedgerMatches(Sim));

					Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.6f,%d,%d,%d,%d,%d,%.3f,%.6f,%d,%d,%.6f,%d"),
						Route.Name,Seed,int32(ToolId),Opening,M.OpeningCard,TrialCard(Sim,1),Route.Target,
						Sim.PerkOfferedRoom,Sim.PerkAcquiredRoom,bAcquired,Hits[RouteIndex],Damage[RouteIndex],
						bWon,bLost,!Sim.WonOrLost(),Sim.Room+1,bLost?Sim.Room+1:0,M.Time,Sim.HP,M.Kills,M.BossKills,M.Damage,M.SlowHits);
					Table+=PerkEffectFields(M);
					Acquisitions[RouteIndex]+=bAcquired;
					++Rows;
				}
			}
		}
		TestEqual(TEXT("48 seeds x three weapons x five choices"),Rows,720);
		AddInfo(FString::Printf(TEXT("PerkRoutes acquired orbit=%d trail=%d thunder=%d drone=%d across 144 runs per route"),
			Acquisitions[1],Acquisitions[2],Acquisitions[3],Acquisitions[4]));
		const FString Directory=FPaths::ProjectSavedDir()/TEXT("PixelShift");
		IFileManager::Get().MakeDirectory(*Directory,true);
		TestTrue(TEXT("matched perk routes saved"),FFileHelper::SaveStringToFile(Table,*(Directory/TEXT("PerkRoutes.csv")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTrials, "PixelShift.Balance.Strategies", Flags)
	bool FShiftTrials::RunTest(const FString&)
	{
		if (FParse::Param(FCommandLine::Get(),TEXT("PixelDispatchTrials")))
		{
			FString Results=TEXT("strategy,seed,won,zone,seconds,port1,port2,port3,port4,hp,hurt,score,red_killed_first,clears,paid,first_card,second_card,third_card");
			Results+=DirectTrialHeaders;
			Results+=PerkEffectHeaders;
			const TCHAR* Names[]={TEXT("plain"),TEXT("express"),TEXT("red_first"),TEXT("red_weakpoint")};
			for (int32 I=0;I<48;++I)
			{
				const int32 Seed=I<12?16237+101*I:510109+293*(I-12);
				float Entry=0;
				for (int32 Path=0;Path<4;++Path)
				{
					FTrial Profile={Names[Path],ETool::Falcon,false,263,39};
					Profile.Dispatch=Path;
					Profile.OpeningSlot=I%3;
					const auto Sim=Trial(Seed,Profile);
					const auto& M=Sim.Stats;
					const bool bWin=Sim.State==EState::Victory;
					if (!Path) { Entry=M.Seconds[0]+M.Seconds[1]; }
					TestEqual(TEXT("identical start before dispatch"),M.Seconds[0]+M.Seconds[1],Entry);
					TestTrue(TEXT("finished in play"),Sim.WonOrLost());
					TestTrue(TEXT("dispatch damage ledger"),DamageLedgerMatches(Sim));
					TestTrue(TEXT("at most one red-bee priority bonus"),M.RushFirsts>=0 && M.RushFirsts<=int32(Path!=0));
					TestEqual(TEXT("single express fee only with clear"),M.Rushes,int32(Path!=0 && Sim.Room>2));
					TestEqual(TEXT("only a cleared contract pays its priority fee"),M.RushPoints,M.Rushes*(300+200*M.RushFirsts));
					TestEqual(TEXT("no hidden points"),M.Score,100*M.Kills+M.RushPoints+1900*M.BossKills);
					Results+=FString::Printf(TEXT("%s,%d,%d,%d,%.3f,%.2f,%.2f,%.2f,%.2f,%.6f,%d,%d,%d,%d,%d,%d,%d,%d"),
						Profile.Name,Seed,bWin,Sim.Room+1,M.Time,M.Seconds[0],M.Seconds[1],M.Seconds[2],M.Seconds[3],
						Sim.HP,M.Hurt,M.Score,M.RushFirsts,M.Rushes,M.RushPoints,
						TrialCard(Sim,1),TrialCard(Sim,2),TrialCard(Sim,3));
					Results+=DirectTrialFields(Sim);
				}
			}
			const FString Directory=FPaths::ProjectSavedDir()/TEXT("PixelShift");
			IFileManager::Get().MakeDirectory(*Directory,true);
			TestTrue(TEXT("dispatch saved"),FFileHelper::SaveStringToFile(Results,*(Directory/TEXT("Dispatch.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
			return true;
		}
		const bool bLineup=FParse::Param(FCommandLine::Get(),TEXT("PixelLineup"));
		if (bLineup || FParse::Param(FCommandLine::Get(),TEXT("PixelSpecialTrials")))
		{
			// Both routes start with an identical projectile pick. Special trades the first
			// room-clear pick, and Lineup exercises all three openings and trades the second.
			FString Results=TEXT("strategy,seed,won,lost,zone,seconds,hp,taken,kills,score,damage,port1,port2,port3,port4,falcon,gemini,tide,coin_hits,criticals,requested_special,first_card,second_card,third_card");
			Results+=DirectTrialHeaders;
			Results+=PerkEffectHeaders;
			int32 Pairs=0;
			for (int32 Group=0;Group<(bLineup?4:5);++Group)
			{
				const TCHAR* Names[]={bLineup?TEXT("falcon_weakpoints"):TEXT("falcon"),TEXT("retarget"),TEXT("gemini"),TEXT("tide"),TEXT("falcon_weakpoints")};
				const ETool Initial=Group==2?ETool::Gemini:(Group==3?ETool::Tide:ETool::Falcon);
				FTrial Profile={Names[Group],Initial,false,263,39};
				Profile.bRetarget=Group==1;
				Profile.bWeakpoints=Group==4 || (bLineup && Group==0);
				Profile.SpecialAt=bLineup?1:0;
				int32 BaseWins=0,SpecialWins=0,Triggered=0;
				for (int32 I=0;I<(bLineup?288:48);++I)
				{
					const int32 Seed=bLineup?710001+37*(I%96):(I<12?16237+101*I:510109+293*(I-12));
					Profile.OpeningSlot=bLineup?I/96:I%3;
					if (bLineup) { Profile.FirstChoice=ETrialChoice((I%96)%3); }
					const int32 Id=SpecialFirst+int32(Profile.Initial);
					Profile.bSpecial=false;
					const auto Base=Trial(Seed,Profile);
					Profile.bSpecial=true;
					const auto Special=Trial(Seed,Profile);
					++Pairs;
					BaseWins+=Base.State==EState::Victory;
					SpecialWins+=Special.State==EState::Victory;
					Triggered+=Special.Stats.PierceHits+Special.Stats.BounceHits+Special.Stats.Storms;
					TestEqual(TEXT("paired opening is identical"),Base.Stats.Seconds[0],Special.Stats.Seconds[0]);
					TestEqual(TEXT("both runs take the same first-wave upgrade"),TrialCard(Base,0),TrialCard(Special,0));
					if (TrialCard(Base,0)!=INDEX_NONE)
					{
						TestEqual(TEXT("opening match uses the selected projectile"),TrialCard(Base,0),
							int32(EPerk::SplitShot)+Profile.OpeningSlot);
					}
					TestTrue(TEXT("baseline has no weapon specialization"),Base.Specialization()==INDEX_NONE &&
						Base.Stats.PierceHits==0 && Base.Stats.BounceHits==0 && Base.Stats.Storms==0);
					if (bLineup)
					{
						TestEqual(TEXT("same second station before spending the second pick"),Base.Stats.Seconds[1],Special.Stats.Seconds[1]);
						TestEqual(TEXT("same first room-clear choice before specializing"),TrialCard(Base,1),TrialCard(Special,1));
					}
					const int32 StationSlot=1+Profile.SpecialAt;
					const bool bReachedStation=TrialCard(Base,StationSlot)!=INDEX_NONE;
					TestEqual(TEXT("same chance to specialize"),bReachedStation,TrialCard(Special,StationSlot)!=INDEX_NONE);
					if (bReachedStation)
					{
						TestTrue(TEXT("live regular draft or weapon specialization"),
							IsOrdinaryCard(TrialCard(Base,StationSlot)) && TrialCard(Special,StationSlot)==Id &&
							Special.Specialization()==Id);
					}
					auto Record=[&](const FTrialRun& Sim,int32 Requested)
					{
						const auto& M=Sim.Stats;
						const bool bWin=Sim.State==EState::Victory, bLost=Sim.State==EState::Defeat;
						TestTrue(TEXT("special trial concluded"),bWin || bLost);
						TestTrue(TEXT("special trial damage ledger"),DamageLedgerMatches(Sim));
						TestTrue(TEXT("at most one special action per primary shot, on its own weapon"),
							M.PierceHits<=(Sim.Has(EPerk::FalconPierce)?M.Fired[0]:0) &&
							M.BounceHits<=(Sim.Has(EPerk::GeminiBounce)?M.Fired[1]:0) &&
							M.Storms<=(Sim.Has(EPerk::TideStorm)?M.VortexShots:0));
						TestTrue(TEXT("direct effects only record damage when they connect"),
							(M.PierceHits>0 || M.PierceDamage==0) && (M.BounceHits>0 || M.BounceDamage==0) &&
							(M.SecondaryHits>0 || M.SecondaryDamage==0) && (M.Storms>0 || M.StormDamage==0) &&
							M.StormDamage<=M.VortexDamage && M.PierceDamage<=M.Damage &&
							M.BounceDamage<=M.Damage && M.SecondaryDamage<=M.Damage);
						TestTrue(TEXT("live secondary hits are attributed to split shots"),
							Sim.Has(EPerk::SplitShot) || (M.SecondaryHits==0 && M.SecondaryDamage==0));
						Results+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.3f,%.6f,%d,%d,%d,%.1f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d"),
							Profile.Name,Sim.Seed,bWin,bLost,Sim.Room+1,M.Time,Sim.HP,M.Hurt,M.Kills,M.Score,M.Damage,
							M.Seconds[0],M.Seconds[1],M.Seconds[2],M.Seconds[3],M.Fired[0],M.Fired[1],M.Fired[2],M.Hits[1],M.Criticals,
							Requested,TrialCard(Sim,1),TrialCard(Sim,2),TrialCard(Sim,3));
						Results+=DirectTrialFields(Sim);
					};
					Record(Base,INDEX_NONE);
					Record(Special,Id);
				}
				if (Initial!=ETool::Falcon) { TestTrue(TEXT("weapon specialization triggered in its applicable strategy"),Triggered>0); }
				AddInfo(FString::Printf(TEXT("Special %s: %d base wins, %d special wins, %d effects"),Profile.Name,BaseWins,SpecialWins,Triggered));
			}
			TestEqual(TEXT("paired seeds and strategies"),Pairs,bLineup?1152:240);
			const FString Output=FPaths::ProjectSavedDir()/TEXT("PixelShift");
			IFileManager::Get().MakeDirectory(*Output,true);
			const FString File=Output/(bLineup?TEXT("Lineup.csv"):TEXT("SpecialTrials.csv"));
			TestTrue(TEXT("special trials saved"),FFileHelper::SaveStringToFile(Results,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
			return true;
		}
		FTrial Trials[]={
			{TEXT("tap_fire"),ETool::Falcon,true,263,39},
			{TEXT("falcon"),ETool::Falcon,false,263,39},
			{TEXT("falcon_retarget"),ETool::Falcon,false,263,39},
			{TEXT("gemini"),ETool::Gemini,false,263,39},
			TideTrialProfile(),
			{TEXT("express"),ETool::Falcon,false,263,39},
			{TEXT("steady"),ETool::Falcon,false,390,16},
			{TEXT("learning"),ETool::Falcon,false,145,56},
			{TEXT("gemini_boss_first"),ETool::Gemini,false,263,39},
			{TEXT("tide_boss_first"),ETool::Tide,false,263,39},
			{TEXT("tide_fast"),ETool::Tide,false,390,39},
			{TEXT("gemini_fast"),ETool::Gemini,false,390,39},
			{TEXT("tide_clusters"),ETool::Tide,false,263,39},
			{TEXT("gemini_distance"),ETool::Gemini,false,263,39},
			{TEXT("gemini_single_coin"),ETool::Gemini,false,263,39}
		};
		Trials[2].bRetarget=true;
		Trials[5].bExpress=true;
		Trials[8].bBossFirst=true;
		Trials[9].bBossFirst=true;
		Trials[12].bClusters=true;
		Trials[13].bKeepDistance=true;
		Trials[14].bSingleCoin=true;
		const bool bExtra=FParse::Param(FCommandLine::Get(),TEXT("PixelValidation"));
		const int32 SampleCount=bExtra?36:12;
		FString Table=TEXT("strategy,seed,won,lost,zone,seconds,hp,taken,kills,score,damage,port1,port2,port3,port4,falcon,gemini,tide,coin_hits,criticals,first_card,second_card,third_card");
		Table+=DirectTrialHeaders;
		Table+=PerkEffectHeaders;
		int32 OpeningEffects[3]={};
		for (FTrial Profile:Trials)
		{
			int32 Cleared=0;
			int32 Lost=0;
			float Seconds=0;
			for (int32 I=0;I<SampleCount;++I)
			{
				Profile.OpeningSlot=I%3;
				const auto Sim=Trial(TrialSeed(I,bExtra),Profile);
				const bool bWin=Sim.State==EState::Victory, bLost=Sim.State==EState::Defeat;
				const auto& M=Sim.Stats;
				Cleared+=bWin; Lost+=bLost; Seconds+=M.Time;
				Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.3f,%.6f,%d,%d,%d,%.1f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d"),
					Profile.Name,Sim.Seed,bWin,bLost,Sim.Room+1,M.Time,Sim.HP,M.Hurt,M.Kills,M.Score,M.Damage,
					M.Seconds[0],M.Seconds[1],M.Seconds[2],M.Seconds[3],M.Fired[0],M.Fired[1],M.Fired[2],M.Hits[1],M.Criticals,
					TrialCard(Sim,1),TrialCard(Sim,2),TrialCard(Sim,3));
				Table+=DirectTrialFields(Sim);
				const int32 Effects[]={M.SplitFlights,M.HeavyFlights,M.SeekingTurns};
				if (TrialCard(Sim,0)==int32(EPerk::SplitShot)+Profile.OpeningSlot)
				{
					OpeningEffects[Profile.OpeningSlot]+=Effects[Profile.OpeningSlot];
				}
				const int32 Fired=M.Fired[0]+M.Fired[1]+M.Fired[2];
				TestTrue(TEXT("projectile counters respect actual firing"),
					M.SplitFlights%2==0 && M.SplitFlights<=2*Fired && M.HeavyFlights<=Fired+M.SplitFlights &&
					(Sim.Has(EPerk::SplitShot) || M.SplitFlights==0) && (Sim.Has(EPerk::HeavyShot) || M.HeavyFlights==0) &&
					(Sim.Has(EPerk::SeekingShot) || M.SeekingTurns==0) && (M.SeekingTurns>0 || M.SeekingHits==0));
				TestTrue(TEXT("trial concluded"),bWin || bLost);
				TestTrue(TEXT("trial damage ledger"),DamageLedgerMatches(Sim));
				TestTrue(TEXT("campaign ledger bounds"),M.BossKills>=0 && M.BossKills<=3 &&
					M.Score==100*M.Kills+1900*M.BossKills+M.RushPoints && Sim.HP>=0 && Sim.HP<=Sim.MaxHP && Sim.Shield<=60);
				TestTrue(TEXT("trial never changes its run weapon"),Sim.Current==Profile.Initial &&
					Fired==M.Fired[int32(Profile.Initial)]);
				TestTrue(TEXT("a campaign victory requires all three bosses"),
					!bWin || (Sim.Room==CampaignRooms-1 && M.BossKills==3));
			}
			AddInfo(FString::Printf(TEXT("Trial %s: %d clears, %d defeats, %.2f s mean"),Profile.Name,Cleared,Lost,Seconds/SampleCount));
		}
		const auto Directory=FPaths::ProjectSavedDir()/TEXT("PixelShift");
		IFileManager::Get().MakeDirectory(*Directory,true);
		const FString Filename=bExtra?TEXT("Validation.csv"):TEXT("Trials.csv");
		TestTrue(TEXT("trials saved"),FFileHelper::SaveStringToFile(Table,*(Directory/Filename),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		TestTrue(TEXT("all three opening upgrades trigger in their live strategies"),
			OpeningEffects[0]>0 && OpeningEffects[1]>0 && OpeningEffects[2]>0);
		return true;
	}
}
#endif
