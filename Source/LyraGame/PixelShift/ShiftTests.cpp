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

	static FParcel Dummy(EKind KindId,FVector Position,int32 Stamps=0)
	{
		FParcel P;
		P.Type=KindId;
		P.HP=Kind(KindId).Life;
		P.Pos=Position;
		P.Stamps=Stamps;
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
		return IsProjectileCard(Id) || Id==int32(EPerk::Arc) || Id==int32(EPerk::DeathBurst);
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftStamps, "PixelShift.Rules.Recall", Flags)
	bool FShiftStamps::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(114,ETool::Falcon,true);
		TestFalse(TEXT("no free reload"),S.Reload());
		S.Mobs={Dummy(EKind::Runner,FVector(500,0,0),3),Dummy(EKind::Crab,FVector(600,0,0),1)};
		S.Mobs[0].HP=39;
		S.Mobs[1].Act=EAct::Tell;
		TestTrue(TEXT("full magazine can recall pending marks"),S.Reload());
		TestEqual(TEXT("42 kills through cover"),S.Mobs[0].HP,0.f);
		TestEqual(TEXT("14 ignores shell"),S.Mobs[1].HP,271.f);
		TestFalse(TEXT("same transaction cannot repeat"),S.Reload());
		TestEqual(TEXT("one score"),S.Stats.Score,100);
		TestEqual(TEXT("batch of two"),S.Stats.MaxBatch,2);
		S.Count()=3;
		S.Equip(ETool::Tide);
		TestEqual(TEXT("no refund on swap"),S.Ammo[0],3);
		TestEqual(TEXT("recovery cancelled"),S.Refill,0.f);
		TestEqual(TEXT("no duplicated marks"),S.TotalMarked(),0);
		S.Mobs[1].Stamps=1;
		S.Equip(ETool::Gemini);
		TestFalse(TEXT("equipment transition lock"),S.Reload());
		TestEqual(TEXT("switch preserves pending marks"),S.TotalMarked(),1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftEffects, "PixelShift.Rules.TwelveEffects", Flags)
	bool FShiftEffects::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(1947,ETool::Falcon);
		auto P=Dummy(EKind::Crab,FVector(-700,0,0),0);
		P.Act=EAct::Tell;
		TestEqual(TEXT("armor"),S.Direct(100,P,false),55.f,.01f);
		TestEqual(TEXT("core bypass"),S.Direct(100,P,true),165.f,.01f);
		S.Owned={0,1,2,3,4,5,6,7,8,9,10,11};
		S.bExpress=true;
		TestEqual(TEXT("steel, full, batch, express"),S.Refund(3,2),243.375f,.01f);
		TestEqual(TEXT("first and close"),S.Direct(100,P,false),88.55f,.01f);
		P.Stamps=3;
		TestEqual(TEXT("series"),S.Direct(100,P,false),129.9375f,.01f);
		TestEqual(TEXT("speed interval"),S.Interval(),.09984f,.0001f);
		TestEqual(TEXT("speed reload"),S.RefillTime(),.884f,.001f);
		S.Mobs={Dummy(EKind::Runner,FVector(0),3),Dummy(EKind::Runner,FVector(100,0,0),3),
			Dummy(EKind::Runner,FVector(0,100,0),3),Dummy(EKind::Whale,FVector(130,130,0))};
		S.Reload();
		TestEqual(TEXT("three simultaneous deaths, capped spread"),S.Mobs.Last().HP,157.f,.01f);
		TestEqual(TEXT("one receipt"),S.Shield,6.f);
		S.Refill=0; S.Mobs.Last().Stamps=1;
		S.Reload();
		TestEqual(TEXT("insurance cooldown"),S.Shield,6.f);
		S.Owned.Remove(int32(EPerk::Night));
		S.State=EState::Choice; S.Wave=1; S.Offer[0]=int32(EPerk::Night);
		TestTrue(TEXT("life card can be picked"),S.Choose(0));
		TestEqual(TEXT("night shift"),S.MaxHP,155.f);
		S.Owned.Remove(int32(EPerk::Foam));
		S.State=EState::Choice; S.Offer[0]=int32(EPerk::Foam);
		TestTrue(TEXT("shield card can be picked"),S.Choose(0));
		TestEqual(TEXT("foam immediate"),S.Shield,36.f);
		S.Mobs={Dummy(EKind::Bee,FVector(300,300,0))};
		for (int32 I=0;I<2;++I)
		{
			FFlight& F=S.Flights.AddDefaulted_GetRef();
			F.Pos=S.Input.Hero; F.Damage=20;
		}
		Advance(S,.05f);
		TestEqual(TEXT("damage lock and shield reduction"),S.Shield,19.6f,.02f);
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
		TestEqual(TEXT("all live ordinary effects offered"),Seen.Num(),14);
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
				ProjectileMask | (1u<<int32(EPerk::Arc)) | (1u<<int32(EPerk::DeathBurst)),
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
		S.Boxes={{FVector(0,0,95),FVector(95),54}};
		S.Input.Hero=FVector(-800,0,93);
		S.Input.Origin=FVector(-745,0,100);
		S.Input.View=FVector(-1050,0,100);
		S.Input.bFire=true;
		TestFalse(TEXT("blocks view"),S.Visible(S.Input.View,S.Mobs[0].Center()));
		const FVector Corner=S.Route(S.Input.Hero,S.Mobs[0].Pos,40);
		TestTrue(TEXT("routes around"),FMath::Abs(Corner.Y)>95);
		Advance(S,.45f);
		TestFalse(TEXT("removed on fourth shot"),S.Boxes[0].Active());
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
		TestEqual(TEXT("projectile retains old identity"),S.Mobs[0].Stamps,3);
		TestEqual(TEXT("splash no stamp"),S.Mobs[1].Stamps,0);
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
		TestTrue(TEXT("normal reload starts with the vortex in flight"),S.Reload() && S.Refill>0 && !S.bPending);
		Advance(S,1.f);
		TestTrue(TEXT("one vortex damages targets without marks or returns"),S.Stats.VortexHits>=2 &&
			S.Stats.VortexDamage>0.f && S.TotalMarked()==0 && S.Stats.Recalls==0);
		Advance(S,.45f);
		TestTrue(TEXT("normal reload replenishes six charges"),S.Count()==6 && S.Stats.Filled==1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCloseView, "PixelShift.Rules.QuickAndCamera", Flags)
	bool FShiftCloseView::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(740711,ETool::Falcon);
		S.Boxes.Reset();
		S.Mobs={Dummy(EKind::Runner,FVector(-730,0,0),1)};
		S.Count()=16;
		TestFalse(TEXT("one loose stamp is not quick"),S.CanQuickRecall());
		S.Mobs[0].HP=14;
		TestTrue(TEXT("finishing threshold qualifies"),S.CanQuickRecall());
		S.Mobs[0].HP=90;
		S.Mobs[0].Stamps=3;
		TestTrue(TEXT("full stack qualifies"),S.CanQuickRecall());
		S.Reload();
		TestEqual(TEXT("earned recovery time"),S.Refill,.364f,.001f);
		TestEqual(TEXT("direct and post values unchanged"),S.Mobs[0].HP,48.f);
		Advance(S,.39f);
		TestTrue(TEXT("recovered"),S.Count()==18 && !S.bQuickRefill);
		S.Mobs[0].Stamps=1;
		S.Count()=17;
		S.Mobs.Add(Dummy(EKind::Whale,FVector(-70,-50,0),1));
		TestTrue(TEXT("two recipients qualify"),S.CanQuickRecall());
		S.Count()=0;
		TestFalse(TEXT("empty is ordinary"),S.CanQuickRecall());
		S.Reload(true);
		TestEqual(TEXT("normal automatic time"),S.Refill,1.04f,.001f);
		TestEqual(TEXT("one fast return"),S.Stats.Quick,1);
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
		S.Mobs[0].Stamps=1;
		S.Reload();
		Advance(S,.1f);
		TestTrue(TEXT("boss ends its room immediately despite adds"),S.State==EState::Cleared);
		TestEqual(TEXT("no residual attacks"),S.Remaining()+S.Flights.Num(),0);
		TestEqual(TEXT("boss only"),S.Stats.Score,2000);
		TestEqual(TEXT("first boss award"),S.Stats.BossKills,1);
		TestFalse(TEXT("cant shoot after closure"),S.Reload());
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
				S.Mobs[BossIndex].Stamps=1;
				TestTrue(TEXT("a valid lethal return completes the boss encounter"),S.Reload());
				S.Tick(.02f,S.Input);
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
		TestFalse(TEXT("endless never offers a recall contract"),S.CanRequest());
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
				TestEqual(TEXT("recall contract is limited to a weapon that applies marks"),
					S.CanRequest(),Slot!=int32(ETool::Tide));
				TestFalse(TEXT("negative slot"),S.ChooseSpecial(-1));
				TestFalse(TEXT("outside special page"),S.ChooseSpecial(SpecialCount));
				TestFalse(TEXT("other weapons are unavailable in a locked run"),S.ChooseSpecial((Slot+1)%SpecialCount));
				S.bRequest=Room==At;
				if (Room==At)
				{
					TestTrue(TEXT("special after a regular reroll"),S.Reroll() && S.ChooseSpecial(Slot));
					TestTrue(TEXT("chosen card persists; only launchers can keep express"),
						S.bExpress==(Slot!=int32(ETool::Tide)) && S.Tickets==0 &&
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
		S.Offer[0]=int32(EPerk::Steel);
		TestFalse(TEXT("retired convoluted card cannot be bought"),S.Choose(0));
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
					TestTrue(TEXT("live hint pairs projectile effects that can work together"),IsProjectileCard(Other) &&
						(IsProjectileCard(Id) || Id==int32(EPerk::FalconPierce) || Id==int32(EPerk::TideStorm)));
				}
			}
		}
		TestEqual(TEXT("five direct combinations have a hint"),Displayed,5);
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

	static void ExtraParcel(FSimulation& S,int32 Y,int32 X=400,int32 Stamps=0)
	{
		FParcel P=Dummy(EKind::Whale,FVector(X,Y,0),Stamps);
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftForwardTag,"PixelShift.Special.ForwardTag",Flags)
	bool FShiftForwardTag::RunTest(const FString&)
	{
		FSimulation S;
		const auto Reset=[&S]()
		{
			Lane(S,ETool::Falcon,true);
			S.Owned={int32(EPerk::ForwardTag),int32(EPerk::Batch)};
			ExtraParcel(S,270); ExtraParcel(S,-270);
		};
		const auto Tag=[&S](int32 Index)
		{
			S.Input.Ray=(S.Mobs[Index].Core()-S.Input.View).GetSafeNormal();
			Once(S); Advance(S,.18f);
		};
		Reset();
		Tag(0); Tag(1); Tag(2);
		TestTrue(TEXT("A B C fills A and B once each"),S.Stats.SpecialPosts==2 && S.Stats.SpecialStamps==4 &&
			S.Mobs[0].Stamps==3 && S.Mobs[1].Stamps==3 && S.Mobs[2].Stamps==1);
		TestEqual(TEXT("core hits stay eligible"),S.Stats.Criticals,3);
		TestTrue(TEXT("batch uses all seven stamps"),S.Reload() && S.Stats.Returned==7 && S.Stats.Quick==1);
		TestEqual(TEXT("multi-card refund"),S.Stats.StampDamage,7.f*14*1.65f,.01f);
		Reset();
		Tag(0); Tag(0); Tag(0); Tag(1);
		TestTrue(TEXT("no bonus on repeats or over cap"),S.Mobs[0].Stamps==3 && !S.Stats.SpecialPosts && !S.Stats.SpecialStamps);
		Reset();
		Tag(0); S.Mobs[1].Stamps=1; Tag(1);
		TestEqual(TEXT("new target must be unmarked"),S.Stats.SpecialStamps,0);
		Reset();
		Tag(0); S.Reload(); Advance(S,1.08f); Tag(1);
		TestTrue(TEXT("recall clears previous address"),S.Mobs[1].Stamps==1 && S.Stats.SpecialStamps==0);
		Reset();
		Tag(0); Advance(S,1.42f); Tag(1);
		TestEqual(TEXT("previous address timed out"),S.Stats.SpecialStamps,0);
		Reset();
		Tag(0); S.Boxes.Add({FVector(400,135,120),FVector(40,20,120),-1}); Tag(1);
		TestTrue(TEXT("both visible from player, inter-target link blocked"),S.Mobs[1].Stamps==1 && S.Stats.SpecialStamps==0);
		Reset();
		Tag(0); S.Input.Ray=FVector::UpVector; Once(S); Advance(S,.48f);
		S.Mobs[1].HP=1;
		S.Input.Ray=(S.Mobs[1].Core()-S.Input.View).GetSafeNormal();
		Once(S); S.Equip(ETool::Tide); Advance(S,.26f);
		TestTrue(TEXT("miss does not replace prior hit and finishing hit still posts back"),S.Stats.Kills==1 &&
			S.Stats.SpecialPosts==1 && S.Stats.SpecialStamps==2 && S.Events.ContainsByPredicate([&S](const FFeedback& E)
			{
				return E.What==EPulse::Special && E.Device==ETool::Falcon && E.Amount==2 && E.Who==S.Mobs[0].Id;
			}));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftForwardFull,"PixelShift.Special.ForwardFull",Flags)
	bool FShiftForwardFull::RunTest(const FString&)
	{
		for (int32 Prior=1;Prior<=2;++Prior)
		{
			FSimulation S;
			Lane(S,ETool::Falcon);
			S.Owned={int32(EPerk::ForwardTag),int32(EPerk::Full),int32(EPerk::Steel)};
			ExtraParcel(S,270);
			for (int32 I=0;I<Prior;++I) { Once(S); Advance(S,.18f); }
			const float Before=S.Mobs[0].HP;
			S.Input.Ray=(S.Mobs[1].Core()-S.Input.View).GetSafeNormal();
			Once(S); Advance(S,.18f);
			TestTrue(TEXT("one transfer fills the balance without dealing damage"),S.Stats.SpecialPosts==1 &&
				S.Stats.SpecialStamps==3-Prior && S.Mobs[0].Stamps==3 && S.Mobs[0].HP==Before && S.Mobs[1].Stamps==1);
			int32 Notices=0;
			for (const auto& E:S.Events)
			{
				if (E.What!=EPulse::Special) { continue; }
				++Notices;
				TestTrue(TEXT("one notice reports the real number of stamps and both endpoints"),
					E.Device==ETool::Falcon && E.Amount==3-Prior && E.StampEnd==3 && E.Who==S.Mobs[0].Id &&
					E.Pos.Equals(S.Mobs[0].Center()) && E.End.Equals(S.Mobs[1].Center()));
			}
			TestEqual(TEXT("one event for one transfer"),Notices,1);
			TestTrue(TEXT("quick return granted for both targets"),S.Reload() && S.Stats.Returned==4 && S.Stats.Quick==1);
			TestEqual(TEXT("three steel stamps earn the full bonus only on the prior recipient"),Before-S.Mobs[0].HP,118.f,.01f);
			TestEqual(TEXT("the second recipient supplies one additional steel stamp"),S.Stats.StampDamage,140.f,.01f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTwinPost,"PixelShift.Special.TwinPost",Flags)
	bool FShiftTwinPost::RunTest(const FString&)
	{
		FSimulation S;
		const auto Reset=[&S]()
		{
			Lane(S,ETool::Gemini,true);
			S.Input.TwinLeft=S.Input.Origin;
			S.Owned={int32(EPerk::TwinPost),int32(EPerk::Batch)};
		};
		Reset();
		ExtraParcel(S,205,310); ExtraParcel(S,-147,310); ExtraParcel(S,147,310);
		const int32 First=S.Mobs[2].Id;
		Swap(S.Mobs[2],S.Mobs[3]);
		Once(S); S.Equip(ETool::Falcon); Advance(S,.48f);
		TestTrue(TEXT("nearest living unmarked neighbour, lower ID wins tie despite reversed array"),S.Stats.SpecialPosts==1 && S.Stats.SpecialStamps==1 &&
			S.Mobs[3].Stamps==1 && S.Mobs[2].Stamps==0 && S.Mobs[1].Stamps==0 && S.Mobs[0].Stamps==3);
		TestTrue(TEXT("real cast keeps its source and recipient after switching"),S.Events.ContainsByPredicate([First](const FFeedback& E)
		{
			return E.What==EPulse::Special && E.Device==ETool::Gemini && E.Amount==1 && E.Who==First;
		}));
		TestTrue(TEXT("cross-slot return collects two targets"),S.Reload() && S.Stats.Multi==1 && S.Stats.Returned==4);
		TestEqual(TEXT("bonus stamp scales with batch"),S.Stats.StampDamage,4.f*14*1.65f,.01f);
		Reset();
		S.Mobs[0].HP=1;
		ExtraParcel(S,-133,310,1); ExtraParcel(S,118,310); S.Mobs.Last().HP=1; ExtraParcel(S,192,310);
		Once(S); Advance(S,.5f);
		if (!TestEqual(TEXT("direct and one neighbour defeated"),S.Mobs.Num(),2)) { return false; }
		TestTrue(TEXT("skip marked and defeated recipients"),S.Stats.SpecialStamps==1 && S.Mobs[0].Stamps==1 &&
			S.Mobs[1].Stamps==1 && S.Mobs[1].HP==Kind(EKind::Whale).Life-38.f);
		Reset();
		ExtraParcel(S,175,310);
		S.Boxes.Add({FVector(310,85,125),FVector(60,10,125),-1});
		Once(S); Advance(S,.47f);
		TestTrue(TEXT("neighbour behind cover receives nothing"),S.Stats.SpecialStamps==0 &&
			S.Mobs[1].HP==Kind(EKind::Whale).Life && S.Stats.Hits[1]==1);
		for (float Life:{-1.f,54.f})
		{
			Reset(); ExtraParcel(S,180,165);
			S.Boxes.Add({FVector(205,0,100),FVector(40,75,100),Life});
			Once(S); Advance(S,.47f);
			TestTrue(TEXT("box and wall contacts are not direct recipients"),S.Stats.Hits[1]==0 && S.Stats.SpecialStamps==0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTwinRange,"PixelShift.Special.TwinRange",Flags)
	bool FShiftTwinRange::RunTest(const FString&)
	{
		FSimulation S;
		const auto Reset=[&S]()
		{
			Lane(S,ETool::Gemini,true);
			S.Input.TwinLeft=S.Input.Origin;
			S.Owned={int32(EPerk::TwinPost),int32(EPerk::Steel),int32(EPerk::Batch)};
		};
		Reset();
		Once(S); Advance(S,.47f);
		TestTrue(TEXT("no self-link in a duel"),S.Mobs[0].Stamps==3 && !S.Stats.SpecialPosts && !S.Stats.SpecialStamps);
		Reset();
		ExtraParcel(S,435,310);
		const auto Before=S.Mobs[1].Pos;
		Once(S); Advance(S,.47f);
		TestTrue(TEXT("outer ring adds a stamp without moving or damaging its recipient"),
			S.Mobs[1].HP==Kind(EKind::Whale).Life && S.Mobs[1].Stamps==1 && S.Mobs[1].Pos.Equals(Before) &&
			S.Mobs[1].CoinPush.IsNearlyZero() && S.Stats.SpecialPosts==1 && S.Stats.SpecialStamps==1);
		const FFeedback* Land=S.Events.FindByPredicate([](const FFeedback& E){return E.What==EPulse::Land;});
		const FFeedback* Post=S.Events.FindByPredicate([](const FFeedback& E){return E.What==EPulse::Special;});
		TestTrue(TEXT("no splash outside the original landing radius"),Land && Land->Amount==260 &&
			!S.Events.ContainsByPredicate([](const FFeedback& E){return E.What==EPulse::Burst;}));
		TestTrue(TEXT("stamp starts at the impact, not the displaced target"),
			Post && Land && Post->End.Equals(Land->Pos) && Post->Device==ETool::Gemini &&
			Post->Who==S.Mobs[1].Id && Post->Amount==1 && Post->Pos.Equals(S.Mobs[1].Center()) &&
			FVector::Dist(Post->Pos,Post->End)>260 && FVector::Dist(Post->Pos,Post->End)<=500);
		TestTrue(TEXT("wide post triggers quick batch"),S.Reload() && S.Stats.Quick==1 && S.Stats.Returned==4);
		TestEqual(TEXT("steel and batch include the remote stamp"),S.Stats.StampDamage,4.f*22*1.65f,.01f);
		Reset();
		ExtraParcel(S,295,310); ExtraParcel(S,-440,310);
		S.Boxes.Add({FVector(310,150,125),FVector(60,10,125),-1});
		Once(S); S.Equip(ETool::Tide); Advance(S,.47f);
		TestTrue(TEXT("skip blocked outer target, preserve issuer across switch"),S.Mobs[1].Stamps==0 &&
			S.Mobs[2].Stamps==1 && S.Stats.SpecialPosts==1 && S.Events.ContainsByPredicate([&S](const FFeedback& E)
			{
				return E.What==EPulse::Special && E.Device==ETool::Gemini && E.Who==S.Mobs[2].Id;
			}));
		Reset();
		ExtraParcel(S,520,310);
		Once(S); Advance(S,.47f);
		TestTrue(TEXT("no delivery beyond five metres"),!S.Stats.SpecialPosts && !S.Mobs[1].Stamps);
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
		TestTrue(TEXT("specialized storm permits a normal reload while it persists"),Storm.Reload() && !Storm.bPending);
		Advance(Normal,1.7f);
		Advance(Storm,1.7f);
		TestTrue(TEXT("damage only accrues for the storm after the normal period"),
			Storm.Stats.StormDamage>0 && Normal.Stats.StormDamage==0 &&
			Storm.Stats.VortexDamage>Normal.Stats.VortexDamage && Storm.Stats.StormDamage<=Storm.Stats.VortexDamage);
		TestTrue(TEXT("the refill completes without creating any mark or echo"),Storm.Count()==6 && Storm.TotalMarked()==0 &&
			Storm.Stats.Recalls==0 && Storm.Stats.EchoFlights==0 && Storm.Stats.SpecialStamps==0);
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCoinReturn,"PixelShift.Gear.CoinThresholds",Flags)
	bool FShiftCoinReturn::RunTest(const FString&)
	{
		const FMachine& Twin=Tool(ETool::Gemini);
		TestTrue(TEXT("two ordinary hits remain short before recall"),2*Twin.Base<Kind(EKind::Whale).Life);
		TestTrue(TEXT("runner can teach the three stamp return"),Twin.Base<Kind(EKind::Runner).Life);
		FSimulation S;
		Lane(S,ETool::Gemini);
		S.Mobs[0].HP=Kind(EKind::Whale).Life;
		S.Mobs.Add(Dummy(EKind::Whale,FVector(700,811,0)));
		S.Mobs[1].Id=++S.NextId;
		Once(S);
		Advance(S,.41f);
		TestEqual(TEXT("the first ordinary coin leaves three stamps"),S.Mobs[0].Stamps,3);
		Once(S);
		Advance(S,.68f);
		TestTrue(TEXT("two normal hits and a single return retire the whale"),
			S.Stats.Kills==1 && S.Stats.Hits[1]==2 && S.Stats.Criticals==0 && S.Stats.Returned==3);
		TestTrue(TEXT("empty uses regular duration"),S.Refill>0 && !S.bQuickRefill && S.RefillSpan==Twin.Reload);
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
			S.Mobs[1].Pos.Y>195 && S.Mobs[1].Pos.Y<209 && S.Mobs[1].Stamps==0 && S.Mobs[1].HP==167.f);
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
		TestTrue(TEXT("committed warning stays put"),Crab.Act==EAct::Tell && Crab.Origin.Equals(Crab.Pos) && Crab.Stamps==3);
		Crab.Action(EAct::Lunge,1.4f);
		Once(S);
		Advance(S,.46f);
		TestTrue(TEXT("no jump during dash"),Crab.PushLeft==0 && Crab.Pos.Equals(FMath::Lerp(Crab.Origin,Crab.Target,Crab.Progress()),.01));
		Lane(S,ETool::Falcon);
		Once(S);
		Advance(S,.5f);
		TestTrue(TEXT("tags do not push"),FMath::IsNearlyEqual(S.Mobs[0].Pos.X,400.));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPorts,"PixelShift.Gear.Emission",Flags)
	bool FShiftPorts::RunTest(const FString&)
	{
		FSimulation S;
		const EShot Kinds[]={EShot::Tag,EShot::Coin,EShot::Wave};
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
				TestTrue(TEXT("water vortex damages without placing marks"),
					S.Stats.VortexHits>0 && S.Stats.VortexDamage>0 && S.TotalMarked()==0);
				continue;
			}
			Advance(S,.4f);
			TestFalse(TEXT("no stray graphic"),S.InTransit());
			TestEqual(TEXT("only one direct contact"),S.Stats.Hits[Index],1);
			TestEqual(TEXT("proper stamp value"),S.Mobs[0].Stamps,Tool(ETool(Index)).Stamps);
			if (Index==1)
			{
				TestTrue(TEXT("remaining position is right"),S.Port()==TEXT("Gemini_SunR"));
				Once(S);
				TestTrue(TEXT("second coin leaves right"),S.Flights.Num()==1 && S.Flights[0].Landing.Equals(S.Input.TwinRight.GetValue()));
				TestEqual(TEXT("both dark"),S.Count(),0);
				Advance(S,.5f);
				TestTrue(TEXT("empty automatic return"),S.Refill>0 && !S.bQuickRefill && !S.Count());
				TestEqual(TEXT("no unearned quick reload"),S.Stats.Quick,0);
				TestEqual(TEXT("three stamp cap"),S.Stats.Returned,3);
				Advance(S,1.5f);
				TestTrue(TEXT("reload confirms both"),S.Count()==2 && S.Port()==TEXT("Gemini_SunL"));
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPending,"PixelShift.Gear.QueueAndCommit",Flags)
	bool FShiftPending::RunTest(const FString&)
	{
		for (int i=0;i<2;++i)
		{
			FSimulation S; Lane(S,ETool(i));
			const auto& Info=Tool(S.Current);
			Once(S);
			TestTrue(TEXT("R accepted while travelling"),S.Reload());
			TestTrue(TEXT("queued, not refilled"),S.bPending && S.Refill==0 && !S.Stats.Returned);
			TestFalse(TEXT("no duplicate request"),S.Reload());
			S.Input.bFire=true;
			Advance(S,.4f);
			S.Input.bFire=false;
			TestEqual(TEXT("queued R holds continuous input"),S.Stats.Fired[i],1);
			TestTrue(TEXT("R included the in-flight mark"),!S.bPending && S.Stats.Recalls==1 && S.Stats.Returned==Info.Stamps);
			TestEqual(TEXT("correct post damage"),S.Mobs[0].HP,600-Info.Base-14*Info.Stamps,.001f);
			TestEqual(TEXT("confirmed count unchanged until finish"),S.Count(),Info.Capacity-1);
			TestEqual(TEXT("triple qualifies after arrival"),S.bQuickRefill,i==1);
			TestFalse(TEXT("R cannot restart an active reload"),S.Reload());
			Advance(S,S.Refill-.040f);
			TestEqual(TEXT("no advance credit"),S.Stats.Filled,0);
			Advance(S,.10f);
			TestTrue(TEXT("one confirmed reload"),S.Count()==Info.Capacity && S.Stats.Filled==1);
			TestFalse(TEXT("nothing to recall or replace"),S.Reload());
		}
		// Finishing a partial twin refill while left mouse is held must not spawn
		// a second right coin using the pivot captured at the start of the frame.
		FSimulation S; Lane(S,ETool::Gemini);
		S.Count()=1;
		S.Reload();
		Advance(S,S.RefillTime()-.04f);
		TestTrue(TEXT("reload not yet committed"),S.Count()==1 && S.Refill>0);
		S.Input.bFire=true;
		S.Tick(.070f,S.Input);
		TestTrue(TEXT("same-frame refill uses left"),S.Flights.Num()==1 && S.Flights[0].Landing.Equals(S.Input.TwinLeft.GetValue()));
		TestEqual(TEXT("right is still confirmed"),S.Count(),1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCancel,"PixelShift.Gear.CancelAndSwitch",Flags)
	bool FShiftCancel::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Gemini,true);
		Once(S);
		S.Reload();
		S.Equip(ETool::Gemini);
		TestTrue(TEXT("same key preserves queued R"),S.bPending);
		S.Equip(ETool::Falcon);
		TestTrue(TEXT("switch cancels only request"),!S.bPending && S.InTransit() && S.Stats.Cancelled==1);
		Advance(S,.41f);
		const float AfterCoin=600.f-Tool(ETool::Gemini).Base;
		TestTrue(TEXT("outgoing mark reaches recipient"),S.TotalMarked()==1 && S.Stats.Recalls==0 && S.Mobs[0].HP==AfterCoin);
		TestTrue(TEXT("full alternate recalls marks"),S.Full() && S.Reload());
		TestTrue(TEXT("no fake fill or unearned rapid return"),S.Refill==0 && S.Stats.Quick==0 && S.Stats.Filled==0);
		TestFalse(TEXT("full alternate cannot double-post"),S.Reload());
		S.Equip(ETool::Gemini);
		Advance(S,.28f);
		TestTrue(TEXT("left remains empty"),S.Count()==1 && S.Port()==TEXT("Gemini_SunR"));
		S.Mobs[0].Stamps=3;
		TestTrue(TEXT("quick accepted"),S.Reload() && S.bQuickRefill);
		Advance(S,S.Refill-.055f);
		S.Equip(ETool::Falcon);
		TestTrue(TEXT("partial top-up interrupted"),S.Ammo[1]==1 && !S.bQuickRefill && S.Stats.Cancelled==2 && S.Stats.Filled==0);
		Advance(S,1.5f);
		S.Equip(ETool::Gemini);
		Advance(S,.4f);
		TestTrue(TEXT("no background fill, no undo or duplication"),S.Count()==1 && S.Mobs[0].HP==AfterCoin-84.f && S.Stats.Recalls==2);
		TestTrue(TEXT("regular refill starts over"),S.Reload() && !S.bQuickRefill && S.Refill==Tool(ETool::Gemini).Reload);
		S.Enter(2);
		TestTrue(TEXT("zone clears transit and replenishes all"),!S.bPending && !S.Refill && S.Flights.IsEmpty() &&
			S.Ammo[0]==Tool(ETool::Falcon).Capacity && S.Ammo[1]==Tool(ETool::Gemini).Capacity && S.Ammo[2]==6);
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
			TestTrue(TEXT("wall does not charge enemy"),!S.TotalMarked() && !S.InTransit());
			S.Boxes={{FVector(-627,0,95),FVector(14,95,95),-1}};
			Once(S);
			Advance(S,.48f);
			TestEqual(TEXT("cannot peek through wall touching character"),S.Mobs[0].HP,600.f);
			S.Boxes.Reset();
			// No out-of-bounds release can strand a queued R.
			S.Input.Ray=FVector::UpVector;
			Once(S);
			S.Reload();
			Advance(S,3.6f);
			TestTrue(TEXT("empty sky releases pending request"),!S.bPending && !S.InTransit() && S.Full());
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
		for (ETool Id:{ETool::Falcon,ETool::Gemini})
		{
			for (int32 Pos:{-366,400,1190})
			{
				int32 NormalRecall=-1, NormalCommit=-1;
				for (int Mode=0; Mode<3; ++Mode)
				{
					FSimulation S; Lane(S,Id);
					S.Mobs[0].Pos.X=Pos;
					S.Mobs[0].Stamps=1;
					S.Count()=1;
					Once(S);
					int32 Recall=-1,Commit=-1;
					for (int32 Step=0;Step<380 && Commit<0;++Step)
					{
						if (Mode==1 || (Mode==2 && Step==0)) { S.Reload(); }
						S.Tick(1.f/120.f,S.Input);
						if (Recall<0 && S.Stats.Recalls>0) { Recall=Step; }
						if (S.Stats.Filled>0) { Commit=Step; }
					}
					if (Mode==0) { NormalRecall=Recall; NormalCommit=Commit; }
					TestTrue(TEXT("one confirmed fill"),Commit>=0 && Recall>=0 && S.Full() && S.Stats.Filled==1);
					TestEqual(TEXT("last charge cannot buy an early post"),Recall,NormalRecall);
					TestEqual(TEXT("last charge cannot accelerate fill"),Commit,NormalCommit);
					TestEqual(TEXT("never qualifies for quick"),S.Stats.Quick,0);
				}
			}
		}
		FSimulation Tide; Lane(Tide,ETool::Tide);
		Tide.Count()=1;
		Once(Tide);
		Advance(Tide,.76f);
		TestTrue(TEXT("empty Tide starts a normal reload while its last vortex remains"),
			Tide.Refill>0 && !Tide.bPending && Tide.Count()==0 && !Tide.Flights.IsEmpty());
		Advance(Tide,1.4f);
		TestTrue(TEXT("empty Tide returns to six charges and never posts marks"),
			Tide.Full() && Tide.Count()==6 && Tide.Stats.Filled==1 && Tide.Stats.Recalls==0);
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

	static constexpr TCHAR DirectTrialHeaders[]=TEXT(",opening,split_flights,heavy_flights,seeking_turns,pierce_hits,shockwaves,echo_flights,secondary_hits,seeking_hits,pierce_damage,shockwave_damage,secondary_damage,split_hits,split_damage,echo_hits,echo_damage,boss_kills,vortex_shots,vortex_hits,vortex_damage,storms,storm_damage,slow_hits,arc_hits,arc_damage,burst_hits,burst_damage,blocked_hits,shock_direct_damage,port5,port6,port7,port8,port9,port10,port11,port12,port13,port14,port15,vortex_first_hits,vortex_first_damage,vortex_ticks,vortex_tick_damage,guided_cores,boss_damage,boss_core_hits,boss_core_damage\n");

	static FString DirectTrialFields(const FSimulation& S)
	{
		const auto& M=S.Stats;
		FString Fields=FString::Printf(TEXT(",%d,%d,%d,%d,%d,%d,0,%d,%d,%.1f,%.1f,%.1f,%d,%.1f,0,0.0"),TrialCard(S,0),
			M.SplitFlights,M.HeavyFlights,M.SeekingTurns,M.PierceHits,M.Shockwaves,M.SecondaryHits,M.SeekingHits,
			M.PierceDamage,M.ShockwaveDamage,M.SecondaryDamage,M.SecondaryHits,M.SecondaryDamage);
		Fields+=FString::Printf(TEXT(",%d,%d,%d,%.1f,%d,%.1f,%d,%d,%.1f,%d,%.1f,%d,%.1f"),
			M.BossKills,M.VortexShots,M.VortexHits,M.VortexDamage,M.Storms,M.StormDamage,M.SlowHits,M.ArcHits,M.ArcDamage,
			M.BurstHits,M.BurstDamage,M.BlockedHits,M.ShockDirectDamage);
		for (int32 Room=4;Room<CampaignRooms;++Room) { Fields+=FString::Printf(TEXT(",%.2f"),M.Seconds[Room]); }
		Fields+=FString::Printf(TEXT(",%d,%.1f,%d,%.1f,%d,%.1f,%d,%.1f"),
			M.VortexHits-M.VortexTicks,M.VortexDamage-M.VortexTickDamage,M.VortexTicks,M.VortexTickDamage,
			M.GuidedCores,M.BossDamage,M.BossCoreHits,M.BossCoreDamage);
		return Fields+TEXT("\n");
	}

	static bool DamageLedgerMatches(const FSimulation& S)
	{
		const auto& M=S.Stats;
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

	// Comparative trials exercise real combat and the live draw logic, but use a simplified
	// point controller. Never interpret these values as human win rates or enjoyment data.
	struct FTrial
	{
		const TCHAR* Name;
		ETool Initial;
		bool bManual;
		float Speed;
		float Error;
		bool bExpress=false;
		bool bBossFirst=false;
		bool bClusters=false;
		bool bSingleCoin=false;
		bool bSpecial=false;
		bool bRetarget=false;
		bool bOpportunity=false;
		ETrialChoice FirstChoice=ETrialChoice::Firepower;
		int32 OpeningSlot=0;
		int32 SpecialAt=0;
		bool bOneStamp=false;
		int32 Dispatch=0;
	};

	static FSimulation Trial(int32 Seed,const FTrial& Profile)
	{
		FSimulation S;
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
					else { S.Choose(TrialOfferSlot(S,Preference)); }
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
			// Optional express task. Test both ending the threat immediately and
			// carrying its first mark to another parcel, without altering the wave.
			const bool bSeekRed=Profile.Dispatch>=2 && S.RushPairAvailable();
			const bool bTryPair=bSeekRed && Profile.Dispatch==3;
			if (bSeekRed)
			{
				const auto* Rush=S.Mobs.FindByPredicate([](const FParcel& P){return P.Type==EKind::Rush && P.Alive();});
				if (!bTryPair || !Rush->Stamps) { Focus=Rush; }
				else
				{
					double Shortest=DBL_MAX;
					for (const FParcel& P:S.Mobs)
					{
						if (!P.Alive() || P.Type==EKind::Rush || P.Stamps) { continue; }
						const double D=FVector::DistSquared2D(C.Hero,P.Pos)+(S.Visible(C.Hero,P.Center())?0.:1.e8);
						if (D<Shortest) { Focus=&P; Shortest=D; }
					}
				}
			}
			// Run the same retargeting policy on both sides of the comparison.
			// Only split after a confirmed tag and only for an affordable pair.
			if (Profile.bRetarget && S.Room>Profile.SpecialAt &&
				((!Profile.bOpportunity && !Profile.bOneStamp) || S.Room<5) &&
				!S.InTransit() && S.Refill<=0 && S.TotalMarked()==1)
			{
				const FParcel* Prior=S.Mobs.FindByPredicate([](const FParcel& P){ return P.Alive() && P.Stamps>0; });
				if (Prior && Prior->Stamps<3 && Prior->HP>S.Refund(Prior->Stamps,1))
				{
					double Shortest=DBL_MAX;
					for (const auto& P:S.Mobs)
					{
						const double D=FVector::DistSquared2D(P.Pos,C.Hero);
						if (Profile.bOpportunity && Prior->Stamps<2 && FVector::DistSquared2D(P.Pos,Prior->Pos)>500.*500.) { continue; }
						if (Profile.bOneStamp && (Prior->Stamps!=1 || FVector::DistSquared2D(P.Pos,Prior->Pos)>500.*500. ||
							FVector::DotProduct((P.Pos-C.Hero).GetSafeNormal2D(),(Prior->Pos-C.Hero).GetSafeNormal2D())<.75)) { continue; }
						if (P.Alive() && !P.Stamps && D<Shortest && S.Visible(C.View,P.Center()) &&
							S.Visible(C.Hero,P.Center()) && S.Visible(Prior->Center(),P.Center()))
						{
							Focus=&P;
							Shortest=D;
						}
					}
				}
			}
			C.bFire=false;
			if (Focus)
			{
				if (Last!=Focus->Id) { TargetDelay=.23f; Last=Focus->Id; }
				const FVector Direction=(Focus->Pos-C.Hero).GetSafeNormal2D();
				const FVector Across(-Direction.Y,Direction.X,0);
				const float D=FVector::Dist2D(Focus->Pos,C.Hero);
				const bool bNear=S.Current==ETool::Tide;
				float Want=D>(bNear?690:1220)?.88f:(D<430?-.57f:0);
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
				const FVector TargetPoint=Profile.bBossFirst && Focus->Type==EKind::Boss ? Focus->Core() : Focus->Center();
				const FVector Goal=TargetPoint+ErrorVector*(Profile.Error*(.55f+D*.00035f));
				C.Ray=(Goal-C.View).GetSafeNormal();
				TargetDelay-=Dt;
				C.bFire=TargetDelay<=0 && (!bNear || D<1100);
				if (Profile.bSingleCoin && S.Current==ETool::Gemini && S.Count()==1)
				{
					// Commit before seeing the impact. Missing or ending the target
					// outright still costs a normal refill, just as it does in play.
					S.Reload();
				}
				else if (Profile.bManual)
				{
					int32 Stamps=0;
					const int32 Targets=S.TotalMarked(&Stamps);
					const bool Finish=Focus->Stamps>0 && Focus->HP<=S.Refund(Focus->Stamps,Targets);
					if (Targets>=2 || (!bTryPair && (Finish || (Stamps>=3 && S.Has(EPerk::Full))))) { S.Reload(); }
				}
			}
			S.Tick(Dt,C);
			S.Events.Reset();
		}
		return S;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTrials, "PixelShift.Balance.Strategies", Flags)
	bool FShiftTrials::RunTest(const FString&)
	{
		if (FParse::Param(FCommandLine::Get(),TEXT("PixelDispatchTrials")))
		{
			FString Results=TEXT("strategy,seed,won,zone,seconds,port1,port2,port3,port4,hp,hurt,score,paired,clears,paid,multi,returns,quick,first_card,second_card,third_card");
			Results+=DirectTrialHeaders;
			const TCHAR* Names[]={TEXT("plain"),TEXT("express"),TEXT("red_first"),TEXT("pair_first")};
			for (int32 I=0;I<48;++I)
			{
				const int32 Seed=I<12?16237+101*I:510109+293*(I-12);
				float Entry=0;
				for (int32 Path=0;Path<4;++Path)
				{
					FTrial Profile={Names[Path],ETool::Falcon,true,263,39};
					Profile.Dispatch=Path;
					Profile.OpeningSlot=I%3;
					const FSimulation Sim=Trial(Seed,Profile);
					const auto& M=Sim.Stats;
					const bool bWin=Sim.State==EState::Victory;
					if (!Path) { Entry=M.Seconds[0]+M.Seconds[1]; }
					TestEqual(TEXT("identical start before dispatch"),M.Seconds[0]+M.Seconds[1],Entry);
					TestTrue(TEXT("finished in play"),Sim.WonOrLost());
					TestTrue(TEXT("dispatch damage ledger"),DamageLedgerMatches(Sim));
					TestTrue(TEXT("one possible paired order"),M.RushPairs>=0 && M.RushPairs<=int32(Path!=0));
					TestEqual(TEXT("single express fee only with clear"),M.Rushes,int32(Path!=0 && Sim.Room>2));
					TestEqual(TEXT("earned fee matches live order"),M.RushPoints,M.Rushes*(300+200*M.RushPairs));
					TestEqual(TEXT("no hidden points"),M.Score,100*M.Kills+M.RushPoints+1900*M.BossKills);
					Results+=FString::Printf(TEXT("%s,%d,%d,%d,%.3f,%.2f,%.2f,%.2f,%.2f,%.1f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d"),
						Profile.Name,Seed,bWin,Sim.Room+1,M.Time,M.Seconds[0],M.Seconds[1],M.Seconds[2],M.Seconds[3],
						Sim.HP,M.Hurt,M.Score,M.RushPairs,M.Rushes,M.RushPoints,M.Multi,M.Recalls,M.Quick,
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
			FString Results=TEXT("strategy,seed,won,lost,zone,seconds,hp,taken,kills,score,early,batch,coverage,stamps,damage,port1,port2,port3,port4,quick,falcon,gemini,tide,coin_hits,criticals,requested_special,first_card,second_card,third_card,special_stamps,special_bursts,special_damage,returns,returned,special_posts");
			Results+=DirectTrialHeaders;
			int32 Pairs=0;
			for (int32 Group=0;Group<(bLineup?4:5);++Group)
			{
				const TCHAR* Names[]={bLineup?TEXT("one_stamp"):TEXT("recall"),TEXT("retarget"),TEXT("gemini"),TEXT("tide"),TEXT("opportunity")};
				const ETool Initial=Group==2?ETool::Gemini:(Group==3?ETool::Tide:ETool::Falcon);
				FTrial Profile={Names[Group],Initial,true,263,39};
				Profile.bOneStamp=bLineup && Group==0;
				Profile.bRetarget=Group==1 || Group==4 || Profile.bOneStamp;
				Profile.bOpportunity=Group==4;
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
					Triggered+=Special.Stats.PierceHits+Special.Stats.Shockwaves+Special.Stats.Storms;
					TestEqual(TEXT("paired opening is identical"),Base.Stats.Seconds[0],Special.Stats.Seconds[0]);
					TestEqual(TEXT("both runs take the same first-wave upgrade"),TrialCard(Base,0),TrialCard(Special,0));
					if (TrialCard(Base,0)!=INDEX_NONE)
					{
						TestEqual(TEXT("opening match uses the selected projectile"),TrialCard(Base,0),
							int32(EPerk::SplitShot)+Profile.OpeningSlot);
					}
					TestTrue(TEXT("baseline has no weapon specialization"),Base.Specialization()==INDEX_NONE &&
						Base.Stats.PierceHits==0 && Base.Stats.Shockwaves==0 && Base.Stats.Storms==0);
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
					auto Record=[&](const FSimulation& Sim,int32 Requested)
					{
						const auto& M=Sim.Stats;
						const bool bWin=Sim.State==EState::Victory, bLost=Sim.State==EState::Defeat;
						TestTrue(TEXT("special trial concluded"),bWin || bLost);
						TestTrue(TEXT("special trial damage ledger"),DamageLedgerMatches(Sim));
						TestTrue(TEXT("at most one special action per primary shot, on its own weapon"),
							M.PierceHits<=(Sim.Has(EPerk::FalconPierce)?M.Fired[0]:0) &&
							M.Shockwaves<=(Sim.Has(EPerk::GeminiShockwave)?M.Fired[1]:0) &&
							M.Storms<=(Sim.Has(EPerk::TideStorm)?M.VortexShots:0));
						TestTrue(TEXT("live cards do not emit historical specialization counters"),
							M.SpecialPosts==0 && M.SpecialStamps==0 && M.SpecialBursts==0 && M.SpecialDamage==0);
						TestTrue(TEXT("direct effects only record damage when they connect"),
							(M.PierceHits>0 || M.PierceDamage==0) && (M.Shockwaves>0 || M.ShockwaveDamage==0) &&
							(M.SecondaryHits>0 || M.SecondaryDamage==0) && (M.Storms>0 || M.StormDamage==0) &&
							M.StormDamage<=M.VortexDamage && M.PierceDamage<=M.Damage &&
							M.ShockwaveDamage<=M.Damage && M.SecondaryDamage<=M.Damage);
						TestTrue(TEXT("live secondary hits are attributed to split shots"),
							Sim.Has(EPerk::SplitShot) || (M.SecondaryHits==0 && M.SecondaryDamage==0));
						Results+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.3f,%.1f,%d,%d,%d,%d,%d,%d,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.1f,%d,%d,%d"),
							Profile.Name,Sim.Seed,bWin,bLost,Sim.Room+1,M.Time,Sim.HP,M.Hurt,M.Kills,M.Score,M.Early,M.Multi,M.MaxBatch,M.StampDamage,
							M.Damage,M.Seconds[0],M.Seconds[1],M.Seconds[2],M.Seconds[3],M.Quick,M.Fired[0],M.Fired[1],M.Fired[2],M.Hits[1],M.Criticals,
							Requested,TrialCard(Sim,1),TrialCard(Sim,2),TrialCard(Sim,3),M.SpecialStamps,M.SpecialBursts,M.SpecialDamage,
							M.Recalls,M.Returned,M.SpecialPosts);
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
		const FTrial Trials[]={
			{TEXT("wait"),ETool::Falcon,false,263,39},
			{TEXT("recall"),ETool::Falcon,true,263,39},
			{TEXT("falcon_pairs"),ETool::Falcon,true,263,39,false,false,false,false,false,true},
			{TEXT("gemini"),ETool::Gemini,true,263,39},
			{TEXT("tide"),ETool::Tide,false,263,39},
			{TEXT("express"),ETool::Falcon,true,263,39,true},
			{TEXT("steady"),ETool::Falcon,true,390,16},
			{TEXT("learning"),ETool::Falcon,true,145,56},
			{TEXT("gemini_boss_first"),ETool::Gemini,true,263,39,false,true},
			{TEXT("tide_boss_first"),ETool::Tide,false,263,39,false,true},
			{TEXT("tide_fast"),ETool::Tide,false,390,39},
			{TEXT("gemini_fast"),ETool::Gemini,true,390,39},
			{TEXT("tide_clusters"),ETool::Tide,false,263,39,false,false,true},
			{TEXT("gemini_wait"),ETool::Gemini,false,263,39},
			{TEXT("gemini_queue"),ETool::Gemini,false,263,39,false,false,false,true}
		};
		const bool bExtra=FParse::Param(FCommandLine::Get(),TEXT("PixelValidation"));
		const int32 SampleCount=bExtra?36:12;
		FString Table=TEXT("strategy,seed,won,lost,zone,seconds,hp,taken,kills,score,early,batch,coverage,stamps,damage,port1,port2,port3,port4,quick,falcon,gemini,tide,coin_hits,criticals,first_card,second_card,third_card");
		Table+=DirectTrialHeaders;
		int32 OpeningEffects[3]={};
		for (FTrial Profile:Trials)
		{
			int32 Cleared=0;
			int32 Lost=0;
			float Seconds=0;
			for (int32 I=0;I<SampleCount;++I)
			{
				Profile.OpeningSlot=I%3;
				const auto Sim=Trial(bExtra?510109+293*I:16237+101*I,Profile);
				const bool bWin=Sim.State==EState::Victory, bLost=Sim.State==EState::Defeat;
				const auto& M=Sim.Stats;
				Cleared+=bWin; Lost+=bLost; Seconds+=M.Time;
				Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.3f,%.1f,%d,%d,%d,%d,%d,%d,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d"),
					Profile.Name,Sim.Seed,bWin,bLost,Sim.Room+1,M.Time,Sim.HP,M.Hurt,M.Kills,M.Score,M.Early,M.Multi,M.MaxBatch,M.StampDamage,
					M.Damage,M.Seconds[0],M.Seconds[1],M.Seconds[2],M.Seconds[3],M.Quick,M.Fired[0],M.Fired[1],M.Fired[2],M.Hits[1],M.Criticals,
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
