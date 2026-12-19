#include "ShiftRules.h"
#include "ShiftCoin.h"
#include "ShiftBalance.h"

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
		return Id>=int32(EPerk::SplitShot) && Id<=int32(EPerk::Bounce);
	}

	static bool IsFirepowerCard(int32 Id)
	{
		return Id==int32(EPerk::Close) || Id==int32(EPerk::Fast) || Id==int32(EPerk::Power) ||
			Id==int32(EPerk::Precision) || Id==int32(EPerk::Frenzy) || Id==int32(EPerk::Magazine) || Id==int32(EPerk::Haste) ||
			Id==int32(EPerk::SummonPower) || Id==int32(EPerk::SummonHaste) || Id==int32(EPerk::SummonBounce);
	}

	static bool IsDefenseCard(int32 Id)
	{
		return Id==int32(EPerk::Foam) || Id==int32(EPerk::Night) || Id==int32(EPerk::Cover) ||
			Id==int32(EPerk::Barrier) || Id==int32(EPerk::Repair) || Id==int32(EPerk::Leech) ||
			Id==int32(EPerk::Thorns) || Id==int32(EPerk::ShieldOrb);
	}

	static bool IsEffectCard(int32 Id)
	{
		return IsProjectileCard(Id) || Id==int32(EPerk::Arc) || Id==int32(EPerk::DeathBurst) ||
			(Id>=int32(EPerk::Orbit) && Id<=int32(EPerk::Turret)) || Id==int32(EPerk::Frost);
	}

	static bool IsOrdinaryCard(int32 Id)
	{
		return IsEffectCard(Id) || IsFirepowerCard(Id) || IsDefenseCard(Id);
	}

	static void FinishWaveForDraft(FSimulation& S)
	{
		if (S.Room!=0 || S.Wave!=0 || S.Stats.OpeningCard!=INDEX_NONE) { S.Pending.Reset(); }
		S.Mobs.Reset();
		S.Tick(.02f,S.Input);
		if (S.State==EState::Cleared)
		{
			S.Delay=0;
			S.Tick(.02f,S.Input);
		}
	}

	static int32 OpeningSlotFor(int32 Seed,EPerk Card)
	{
		for (int32 Slot=0;Slot<3;++Slot) { if (OpeningId(Seed,Slot)==int32(Card)) { return Slot; } }
		return INDEX_NONE;
	}

	static int32 OfferSlotFor(const FSimulation& S,EPerk Card)
	{
		for (int32 Slot=0;Slot<3;++Slot) { if (S.Offer[Slot]==int32(Card)) { return Slot; } }
		return INDEX_NONE;
	}

	static int32 PurchasedRanks(const FSimulation& S)
	{
		int32 Total=0;
		for (int32 Id:S.Owned) { Total+=S.Rank(EPerk(Id)); }
		return Total;
	}

	static int32 CampaignPicks(const FStats& Stats)
	{
		int32 Picks=int32(Stats.OpeningCard!=INDEX_NONE)+int32(Stats.BuildCard!=INDEX_NONE);
		for (int32 Id:Stats.Cards) { Picks+=Id!=INDEX_NONE; }
		for (int32 Id:Stats.BossCards) { Picks+=Id!=INDEX_NONE; }
		return Picks;
	}

	static bool ChooseOpeningCard(FSimulation& S,int32 Slot,int32 BuildSlot=2)
	{
		FinishWaveForDraft(S);
		if (!S.FirstWaveDraft() || !S.Choose(Slot) || S.State!=EState::Between) { return false; }
		S.Delay=0;
		S.Tick(.02f,S.Input);
		if (S.State!=EState::Fight || S.Wave!=0 || S.Mobs.IsEmpty()) { return false; }
		FinishWaveForDraft(S);
		if (!S.StarterPage() || !S.Choose(BuildSlot) || S.State!=EState::Between) { return false; }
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
			const int32 Selected=S.Offer[Slot];
			TestTrue(TEXT("real seeded opening matches the selected slot"),
				IsOrdinaryCard(Selected) && Selected==OpeningId(S.Seed,Slot));
			TestTrue(TEXT("first draft has a free redraw but no contract"),
				S.CanReroll() && S.RerollCost()==0 && S.Tickets==1 && S.Rerolls==0 && !S.CanRequest());
			const int32 Capacity=S.Capacity();
			const float ExpectedHP=86.f+(Selected==int32(EPerk::Night)?35.f*S.OfferGain(Slot):0.f);
			TestTrue(TEXT("one card becomes immediately owned"),S.Choose(Slot) &&
				S.Owned.Num()==1 && S.Owned[0]==Selected && S.Stats.OpeningCard==Selected);
			const int32 ExpectedCount=1+S.Capacity()-Capacity;
			TestTrue(TEXT("only the selected card can change health or capacity"),
				S.State==EState::Between && S.Room==0 && S.Wave==0 &&
				S.Current==ETool::Gemini && S.Count()==ExpectedCount && S.HP==ExpectedHP);
			TestFalse(TEXT("the opening pick cannot be spent twice"),S.FirstWaveDraft() || S.Choose((Slot+1)%3));
			S.Delay=0;
			S.Tick(.02f,S.Input);
			TestTrue(TEXT("the remaining eight in wave one resume without rolling another wave"),
				S.State==EState::Fight && S.Room==0 && S.Wave==0 && S.Remaining()==8 &&
				S.Stats.WavesStarted==1 && S.Stats.WaveBudget==12 &&
				S.Has(EPerk(Selected)));
			FinishWaveForDraft(S);
			TestTrue(TEXT("the second choice has three builds, one fresh redraw and no contract"),
				S.InWaveDraft() && S.BuildDraft() && S.StarterPage() && !S.FirstWaveDraft() && S.CanReroll() &&
				!S.CanRequest() && S.Tickets==1 && S.Rerolls==0 &&
				S.Offer[0]==int32(EPerk::Drone) && S.Offer[1]==int32(EPerk::Arc) && S.Offer[2]==int32(EPerk::Turret));
			const int32 Build=S.Offer[Slot];
			const int32 ExpectedRank=S.Rank(EPerk(Build))+S.OfferGain(Slot);
			const int32 Unique=1+int32(Build!=Selected);
			TestTrue(TEXT("only the selected build is granted"),S.Choose(Slot) && S.Stats.BuildCard==Build &&
				S.BuildRank()==ExpectedRank && S.Owned.Num()==Unique && S.Stats.BuildTime>S.Stats.IntroTime &&
				S.State==EState::Between && S.HP==ExpectedHP && S.Count()==ExpectedCount);
			S.Delay=0;
			S.Tick(.02f,S.Input);
			TestTrue(TEXT("second wave has its own fifteen enemies and one supply roll"),S.State==EState::Fight &&
				S.Wave==1 && S.Stats.WavesStarted==2 && S.Stats.WaveBudget==27 && S.Remaining()==15);
			FinishWaveForDraft(S);
			int32 Upgrade=INDEX_NONE;
			for (int32 I=0;I<3;++I) { if (S.Offer[I]==Build) { Upgrade=I; } }
			FSimulation Reroll=S;
			TestTrue(TEXT("first clear has its own free redraw"),Reroll.Reroll() && Reroll.HP==S.HP &&
				Reroll.Rerolls==1 && Reroll.Tickets==0 && Reroll.RerollCost()==10.f);
			for (const int32 CardId:Reroll.Offer)
			{
				TestTrue(TEXT("reroll excludes all three previous options"),
					IsOrdinaryCard(CardId) && CardId!=S.Offer[0] && CardId!=S.Offer[1] && CardId!=S.Offer[2] &&
					Reroll.CanRequest() && Reroll.CanReroll());
			}
			const int32 UpgradeGain=S.OfferGain(Upgrade);
			TestTrue(TEXT("one optional upgrade at the first regular station"),UpgradeGain>0 &&
				S.CanReroll() && S.CanRequest() && S.Choose(Upgrade) && S.BuildRank()==ExpectedRank+UpgradeGain && S.Owned.Num()==Unique);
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
					const float Before=S.HP;
					if (!S.CanReroll() || !S.Reroll() || !S.CanReroll() || S.Tickets || S.Rerolls!=1 || S.HP!=Before) { ++Fails; }
				}
				int32 Effects=0, Firepower=0, Defense=0;
				uint32 Page=0;
				for (int32 New:S.Offer)
				{
					if (!IsOrdinaryCard(New)) { ++Fails; continue; }
					const uint32 Bit=uint32(1u)<<New;
					Fails+=S.Rank(EPerk(New))>=RankLimit(New) || ((Page|Rejected)&Bit)!=0;
					Fails+=Room==0 && New==int32(EPerk::Frost);
					Page|=Bit;
					Effects+=IsEffectCard(New);
					Firepower+=IsFirepowerCard(New);
					Defense+=IsDefenseCard(New);
					Seen.Add(New);
				}
				++Deals;
				const bool bBuildPage=Room==0 && Retry!=Room;
				Fails+=Effects!=(bBuildPage?2:1) || Defense!=1 || Firepower!=(bBuildPage?0:1);
				if (Room==0 && Retry!=Room)
				{
					Fails+=!(Page & (1u<<S.Stats.BuildCard));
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
		TestEqual(TEXT("all cards can appear through the common draft"),Seen.Num(),CardCount);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftWeightedOffers,"PixelShift.Perks.WeightedOffers",Flags)
	bool FShiftWeightedOffers::RunTest(const FString&)
	{
		int32 Failures=0, Pages=0, AfterTicket=0;
		int32 Openings[3][CardCount]={};
		for (int32 Seed=1;Seed<=10000;++Seed) for (int32 Retry=0;Retry<3;++Retry) for (int32 Path=0;Path<4;++Path)
		{
			FSimulation S;
			S.Start(Seed,ETool(Seed%3));
			if (!ChooseOpeningCard(S,Path%3,Seed%3)) { ++Failures; continue; }
			const int32 Opening=S.Stats.OpeningCard;
			if (!IsOrdinaryCard(Opening)) { ++Failures; continue; }
			Failures+=Opening!=OpeningId(Seed,Path%3);
			if (Retry==0 && Path<3) { ++Openings[Path][Opening]; }
			uint32 Seen=0;
			int32 Effects=0, Firepower=0, Defense=0;
			for (int32 Slot=0;Slot<3;++Slot)
			{
				const int32 Id=OpeningId(Seed,Slot);
				if (!IsOrdinaryCard(Id)) { ++Failures; continue; }
				Seen|=1u<<Id;
				Effects+=IsEffectCard(Id) && Id<=int32(EPerk::DeathBurst);
				Firepower+=IsFirepowerCard(Id);
				Defense+=IsDefenseCard(Id);
			}
			Failures+=Effects!=1 || Firepower!=1 || Defense!=1;
			Failures+=S.SeenMask!=Seen;
			auto CheckPage=[&](uint32 Rejected)
			{
				++Pages;
				uint32 Page=0;
				for (const int32 Id:S.Offer)
				{
					if (!IsOrdinaryCard(Id)) { ++Failures; continue; }
					const uint32 Bit=1u<<Id;
					Failures+=S.Rank(EPerk(Id))>=RankLimit(Id) || ((Rejected|Page)&Bit)!=0;
					Page|=Bit;
				}
				Seen|=Page;
				Failures+=S.SeenMask!=Seen;
				Failures+=S.Tickets!=int32(!Rejected) || S.Rerolls!=int32(Rejected!=0);
				AfterTicket+=S.Tickets==0;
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
						if (IsOrdinaryCard(Id)) { Rejected|=1u<<Id; }
					}
					Failures+=!S.Reroll() || !S.CanReroll() || S.RerollCost()!=10.f;
					CheckPage(Rejected);
				}
				const int32 Slot=Path==3?(Room+Seed)%3:Path;
				const int32 Id=S.Offer[Slot];
				if (!IsOrdinaryCard(Id)) { ++Failures; break; }
				const int32 Before=S.Rank(EPerk(Id));
				const int32 Gain=S.OfferGain(Slot);
				Failures+=!S.Choose(Slot) || S.Rank(EPerk(Id))!=Before+Gain || S.Stats.Cards[Room]!=Id;
			}
		}
		TestEqual(TEXT("ten thousand seeds, three reroll stations and four pick policies"),Failures,0);
		TestEqual(TEXT("regular pages including rejected and replacement pages"),Pages,480000);
		TestEqual(TEXT("only the replacement pages have spent their free redraw"),AfterTicket,120000);
		for (const auto& Counts:Openings)
		{
			for (int32 Id=0;Id<CardCount;++Id)
			{
				const bool bUnlocked=Id<int32(EPerk::SummonPower) && (!IsEffectCard(Id) || Id<=int32(EPerk::DeathBurst));
				TestEqual(TEXT("each slot can hold every unlocked card and no later cards"),Counts[Id]>0,bUnlocked);
			}
			const int32 Rare=Counts[int32(EPerk::SeekingShot)];
			TestTrue(TEXT("seeking is less common than the other projectile cards in every slot"),
				Rare*2<Counts[int32(EPerk::SplitShot)] && Rare*2<Counts[int32(EPerk::HeavyShot)] &&
				Rare*2<Counts[int32(EPerk::Pierce)] && Rare*2<Counts[int32(EPerk::Bounce)]);
		}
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
		TestEqual(TEXT("pulse hits nearby unit once"),S.Mobs[0].HP,Kind(EKind::Whale).Life-90.f);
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
		S.Mobs[0].Yaw=0; // The expanded rim can reach a front-facing core from this height.
		S.Boxes.Reset();
		S.Input.Origin=FVector(-600,0,154);
		S.Input.View=FVector(-610,0,154);
		S.Input.bFire=true;
		Advance(S,.10f);
		TestEqual(TEXT("gemini actually travels"),S.Mobs[0].HP,Kind(EKind::Whale).Life);
		TestEqual(TEXT("one slice in flight"),S.Flights.Num(),1);
		S.Input.bFire=false;
		S.Equip(ETool::Falcon);
		Advance(S,.4f);
		TestEqual(TEXT("projectile retains its firing weapon"),S.Stats.Hits[int32(ETool::Gemini)],1);
		TestEqual(TEXT("splash value"),S.Mobs[1].HP,Kind(EKind::Whale).Life-38.f,.01f);
		TestEqual(TEXT("ordinary direct hit"),S.Mobs[0].HP,Kind(EKind::Whale).Life-Tool(ETool::Gemini).Base,.01f);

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
		S.Wait=S.Refill=0;
		S.Count()=S.Capacity();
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
		if (!TestTrue(TEXT("one boss and two guards"),S.Boss() && S.Mobs.Num()==3)) { return false; }
		const float FullBossHP=S.Mobs[0].HP;
		S.Mobs[0].HP=FullBossHP*.69f;
		Advance(S,.03f);
		const int32 BackupA=WaveList(FirstBoss,1).Num();
		TestEqual(TEXT("backup A"),S.Remaining(),3+BackupA);
		S.Mobs[0].HP=FullBossHP*.49f;
		Advance(S,.03f);
		TestEqual(TEXT("phase 2"),S.BossFlags,3);
		S.Mobs[0].HP=FullBossHP*.34f;
		Advance(S,.1f);
		TestEqual(TEXT("backup B"),S.Remaining(),3+BackupA+WaveList(FirstBoss,2).Num());
		S.Mobs[0].HP=1;
		FireAtBoss(S);
		TestTrue(TEXT("surviving guards still count after the boss falls"),S.State==EState::Fight &&
			S.bBossDown && S.Boss()==nullptr && S.Remaining()>0);
		FinishWaveForDraft(S);
		TestTrue(TEXT("guards cleared before draft"),S.State==EState::Choice);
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
		TestEqual(TEXT("room 1 total"),S.Remaining(),12);
		TestEqual(TEXT("room 1 first group"),S.Mobs.Num(),4);
		const FVector Check=S.Mobs[1].Pos;
		S.Start(313,ETool::Falcon);
		TestTrue(TEXT("seed repeatable"),Check.Equals(S.Mobs[1].Pos));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftLifeCurve,"PixelShift.Rules.HealthProgression",Flags)
	bool FShiftLifeCurve::RunTest(const FString&)
	{
		constexpr float PreviousLife[]={68,105,205,265,5800,200,65,85,410};
		static_assert(UE_ARRAY_COUNT(PreviousLife)==KindCount);
		for (int32 I=0;I<KindCount;++I)
		{
			TestEqual(TEXT("base health before room scaling is unchanged"),Kind(EKind(I)).Life,PreviousLife[I]*2.f);
		}
		constexpr float BossHP[]={8120,17600,26400};
		FSimulation S;
		S.Start(84365,ETool::Falcon);
		float PriorScale=0, PriorStep=0;
		for (int32 Room=0;Room<CampaignRooms+40;++Room)
		{
			S.Enter(Room);
			const int32 N=FMath::Max(0,Room-CampaignRooms+1);
			const float Baseline=1.f+.025f*FMath::Min(Room,CampaignRooms-1)+.12f*N+.012f*N*N;
			const float Expected=Room<5?Baseline*.7f:Baseline;
			const float Scale=HealthScale(Room,EKind::Runner);
			for (int32 I=0;I<KindCount;++I)
			{
				if (EKind(I)==EKind::Boss) { continue; }
				TestEqual(TEXT("only rooms one through five reduce normal, elite and contract health"),
					HealthScale(Room,EKind(I)),Expected,.0001f);
			}
			if (N>0)
			{
				TestTrue(TEXT("each endless increment exceeds the preceding one"),Scale-PriorScale>PriorStep);
			}
			PriorStep=Scale-PriorScale;
			PriorScale=Scale;
			for (const auto& P:S.Mobs)
			{
				const float HP=P.Type==EKind::Boss?BossHP[Room/5]:Kind(P.Type).Life*Expected;
				TestEqual(TEXT("actual spawns round after all multipliers"),P.MaxHP,FMath::RoundToFloat(HP));
				TestEqual(TEXT("every spawn starts at its adjusted maximum"),P.HP,P.MaxHP);
			}
		}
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
			if (Room==CampaignRooms-1) { TestEqual(TEXT("eighteen picks before the final room"),CampaignPicks(S.Stats),18); }
			S.HP=25.f;
			if (IsBossRoom(Room))
			{
				const int32 BossIndex=S.Mobs.IndexOfByPredicate([](const FParcel& Parcel) { return Parcel.Type==EKind::Boss; });
				if (!TestTrue(TEXT("a boss room spawns its boss"),BossIndex!=INDEX_NONE)) { return false; }
				S.Mobs[BossIndex].HP=1;
				FireAtBoss(S);
				if (!TestTrue(TEXT("boss defeated before cleanup"),S.bBossDown)) { return false; }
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
			}
			// Support fire on wave entry and the boss killing shot can both leech before the clear.
			const float BeforeClear=S.HP;
			FinishWaveForDraft(S);
			const bool bFinal=Room==CampaignRooms-1;
			if (!TestTrue(TEXT("all clears offer an upgrade before changing rooms or winning"),
				S.State==EState::Choice && S.BossPick==int32(IsBossRoom(Room)))) { return false; }
			const float Recovery=bFinal?0.f:6.f*S.Rank(EPerk::Repair);
			TestEqual(TEXT("only a purchased repair restores HP at room clear"),S.HP,
				FMath::Min(S.MaxHP,BeforeClear+Recovery));
			TestTrue(TEXT("normal and boss drafts each reset to one free redraw"),
				S.Tickets==1 && S.Rerolls==0 && S.CanReroll() && S.RerollCost()==0);
			const int32 First=S.Offer[0];
			const int32 Before=PurchasedRanks(S);
			const int32 FirstGain=S.OfferGain(0);
			if (!TestTrue(TEXT("first choice is applied and recorded"),
				S.Choose(0) && S.Stats.Cards[Room]==First && PurchasedRanks(S)==Before+FirstGain)) { return false; }
			if (IsBossRoom(Room))
			{
				if (!TestTrue(TEXT("first reward leaves another free selection before any transition"),
					S.State==EState::Choice && S.Room==Room && S.BossPick==2 && !S.CanStartEndless() &&
					S.Tickets==1 && S.Rerolls==0 && S.CanRequest()==!bFinal)) { return false; }
				const int32 Second=S.Offer[1];
				const int32 SecondGain=S.OfferGain(1);
				if (!TestTrue(TEXT("boss reward records both choices without overwriting the first"),
					S.Choose(1) && S.Stats.Cards[Room]==First && S.Stats.BossCards[Room/5]==Second &&
					PurchasedRanks(S)==Before+FirstGain+SecondGain && !S.BossPick)) { return false; }
				AddInfo(FString::Printf(TEXT("Room %d picks %d and %d, total ranks %d"),Room+1,First,Second,PurchasedRanks(S)));
			}
		}
		TestEqual(TEXT("twenty picks after both final rewards"),CampaignPicks(S.Stats),20);
		TestTrue(TEXT("only the final boss completes the campaign"),S.State==EState::Victory && S.Room==CampaignRooms-1);
		TestEqual(TEXT("three confirmed boss kills"),S.Stats.BossKills,3);
		const auto Build=S.Owned;
		const int32 TotalRanks=PurchasedRanks(S);
		const int32 Score=S.Stats.Score;
		const float LastRoomTime=S.Stats.Seconds[CampaignRooms-1];
		const int32 RemainingAmmo=S.Count();
		const float RemainingHP=S.HP;
		TestTrue(TEXT("victory can continue into endless"),S.StartEndless());
		TestTrue(TEXT("endless starts at wave one with the same weapon and cards"),S.IsEndless() && S.Room==CampaignRooms &&
			S.EndlessWave()==1 && S.Current==ETool::Falcon && S.Owned==Build && PurchasedRanks(S)==TotalRanks);
		TestTrue(TEXT("endless preserves score and current resources"),S.Stats.Score==Score && S.Count()==RemainingAmmo && S.HP==RemainingHP);
		FinishWaveForDraft(S);
		TestTrue(TEXT("endless has one wave before its next upgrade"),S.State==EState::Choice);
		TestFalse(TEXT("endless has no red-bee contract"),S.CanRequest());
		TestTrue(TEXT("endless time accumulates separately from campaign room time"),
			S.Stats.EndlessTime>0 && S.Stats.Seconds[CampaignRooms-1]==LastRoomTime);
		TestTrue(TEXT("endless advances without changing weapons"),S.Choose(0) && S.EndlessWave()==2 && S.Current==ETool::Falcon);
		S.Start(722022,ETool::Gemini);
		TestTrue(TEXT("starting a fresh run clears endless and its accumulated records"),
			!S.IsEndless() && S.Room==0 && S.Stats.EndlessTime==0 && S.Stats.BossKills==0 && !S.BossPick &&
			S.Stats.BossCards[0]==INDEX_NONE && S.Stats.BossCards[1]==INDEX_NONE && S.Stats.BossCards[2]==INDEX_NONE &&
			S.Owned.IsEmpty() && S.Stats.OpeningCard==INDEX_NONE && S.Current==ETool::Gemini);
		return true;
	}
	static void Lane(FSimulation& S,ETool ToolId,bool bShowcase=false)
	{
		S.Start(53022,ToolId,bShowcase);
		S.Pending.Reset();
		S.bDisableSupplies=true;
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftExtendedRanks,"PixelShift.Perks.ExtendedRanks",Flags)
	bool FShiftExtendedRanks::RunTest(const FString&)
	{
		constexpr int32 Caps[]={3,3,4,5,3,3,3,5,5,3};
		static_assert(int32(EPerk::Leech)==21 && CardCount==21+UE_ARRAY_COUNT(Caps));
		int32 Upgradable=0;
		for (int32 Id=0;Id<CardCount;++Id) { Upgradable+=Stackable(Id); }
		TestEqual(TEXT("twenty-five of the thirty-one cards support upgrades"),Upgradable,25);
		for (int32 Id=int32(EPerk::Leech);Id<CardCount;++Id)
		{
			FSimulation S;
			S.Start(91500+Id,ETool::Tide);
			const bool bSummonUpgrade=Id>=int32(EPerk::SummonPower);
			if (bSummonUpgrade) { S.Owned.Add(int32(EPerk::Turret)); }
			const int32 Limit=Caps[Id-int32(EPerk::Leech)];
			TestEqual(TEXT("new card has its assigned limit"),RankLimit(Id),Limit);
			for (int32 Level=0;Level<=Limit;++Level)
			{
				S.State=EState::Choice;
				S.Wave=1;
				S.Offer[0]=Id;
				const int32 Tickets=(Level==Limit?0:Level?16:4)*(bSummonUpgrade?2:1);
				TestEqual(TEXT("unowned, held and capped draw tickets"),S.DraftWeight(EPerk(Id)),Tickets);
				TestEqual(TEXT("a stale page cannot exceed the limit"),S.Choose(0),Level<Limit);
				TestTrue(TEXT("the upgrade stays on one inventory entry"),S.Owned.Num()==1+int32(bSummonUpgrade) &&
					S.Rank(EPerk(Id))==FMath::Min(Level+1,Limit));
			}
		}
		FSimulation Towers;
		Towers.Start(91520,ETool::Falcon);
		for (int32 Level=1;Level<=10;++Level)
		{
			Towers.State=EState::Choice;
			Towers.Wave=1;
			Towers.Offer[0]=int32(EPerk::Turret);
			TestTrue(TEXT("each turret upgrade unlocks one slot without deploying it"),
				Towers.Choose(0) && Towers.TurretCount()==Level && Towers.Stats.TurretCount==Level &&
				Towers.Turrets.IsEmpty() && Towers.DraftWeight(EPerk::Turret)==(Level<10?32:0));
		}
		TestEqual(TEXT("turret purchases cap at ten"),RankLimit(int32(EPerk::Turret)),10);
		FSimulation Life;
		Life.Start(91528,ETool::Falcon);
		Life.HP=43;
		for (int32 Level=1;Level<=3;++Level)
		{
			Life.State=EState::Choice;
			Life.Wave=1;
			Life.Offer[0]=int32(EPerk::Night);
			TestTrue(TEXT("the existing life card raises both values by 35 every time"),Life.Choose(0) &&
				Life.HP==43.f+35.f*Level && Life.MaxHP==120.f+35.f*Level && Life.Owned.Num()==1);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftMagazine,"PixelShift.Gear.ExpandedMagazine",Flags)
	bool FShiftMagazine::RunTest(const FString&)
	{
		constexpr int32 Base[]={18,2,6};
		for (const ETool Id:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			Lane(S,Id);
			TestTrue(TEXT("the starting weapon and its base capacity are recorded"),S.StartingTool==Id &&
				S.Capacity()==Base[int32(Id)] && S.Count()==S.Capacity() && S.Full());
			for (int32 Level=1;Level<=4;++Level)
			{
				--S.Count();
				if (!TestTrue(TEXT("the partially spent weapon can start a reload"),S.Reload())) { return false; }
				Advance(S,.25f);
				const float Time=S.Refill, Span=S.RefillSpan;
				S.State=EState::Choice;
				S.Wave=1;
				S.Offer[0]=int32(EPerk::Magazine);
				if (!TestTrue(TEXT("choose magazine while reloading"),S.Choose(0))) { return false; }
				const int32 Expected=Base[int32(Id)]*(2+Level)/2;
				TestTrue(TEXT("the new slots arrive loaded without replacing the spent round"),
					S.Count()==Expected-1 && S.Capacity()==Expected && !S.Full() && S.Refill==Time && S.RefillSpan==Span);
				for (const ETool Other:{ETool::Falcon,ETool::Gemini,ETool::Tide})
				{
					TestEqual(TEXT("future pickups use the target weapon's own capacity"),S.Capacity(Other),
						Base[int32(Other)]*(2+Level)/2);
				}
				// Hold the floor open without introducing encounters or support fire.
				S.Pending.Reset();
				S.Mobs={Dummy(EKind::Whale,FVector(500,1250,0))};
				S.Boxes.Reset();
				Advance(S,Time+.04f);
				TestTrue(TEXT("the original reload finishes once at the new capacity"),
					S.Full() && S.Count()==Expected && S.Stats.Filled==Level && !S.Reload());
				if (Id!=ETool::Gemini) { continue; }
				FSimulation Coins=S;
				for (int32 I=0;I<Expected;++I)
				{
					const bool Right=I%2!=0;
					const FVector Pivot=Right?Coins.Input.TwinRight.GetValue():Coins.Input.TwinLeft.GetValue();
					TestTrue(TEXT("the next port alternates even at odd capacities"),
						Coins.Port()==(Right?TEXT("Gemini_SunR"):TEXT("Gemini_SunL")));
					Once(Coins);
					if (!TestTrue(TEXT("each coin uses its matching port and spin"),
						!Coins.Flights.IsEmpty() && Coins.Flights.Last().Landing.Equals(Pivot,.001) &&
						Coins.Flights.Last().SpinSide==(Right?-1.f:1.f) && Coins.Count()==Expected-I-1)) { return false; }
					Advance(Coins,.38f);
				}
				TestTrue(TEXT("the empty magazine shows the left pivot during recovery"),
					Coins.Refill>0 && Coins.Count()==0 && Coins.Port()==TEXT("Gemini_SunL"));
				Advance(Coins,Coins.Refill+.05f);
				TestTrue(TEXT("automatic refill restores all coins and resets the pivot"),
					Coins.Count()==Expected && Coins.Port()==TEXT("Gemini_SunL"));
			}
			S.Start(53023,Id);
			TestTrue(TEXT("the next run reverts to base equipment"),S.Capacity()==Base[int32(Id)] && S.Full());
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftFireTempo,"PixelShift.Gear.FireTempo",Flags)
	bool FShiftFireTempo::RunTest(const FString&)
	{
		constexpr float Steps[]={0.f,.06f,.08f,.10f};
		for (const ETool Id:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (const bool Fast:{false,true})
		for (int32 Haste=0;Haste<=5;++Haste)
		for (int32 Frenzy=0;Frenzy<=3;++Frenzy)
		{
			FSimulation S;
			Lane(S,Id);
			S.Mobs[0].Pos.Y=1400;
			S.Owned={int32(EPerk::Magazine),int32(EPerk::SplitShot)};
			S.ExtraRanks[int32(EPerk::Magazine)]=3;
			S.ExtraRanks[int32(EPerk::SplitShot)]=1;
			S.Count()=S.Capacity();
			if (Fast) { S.Owned.Add(int32(EPerk::Fast)); }
			if (Haste) { S.Owned.Add(int32(EPerk::Haste)); S.ExtraRanks[int32(EPerk::Haste)]=Haste-1; }
			if (Frenzy) { S.Owned.Add(int32(EPerk::Frenzy)); S.ExtraRanks[int32(EPerk::Frenzy)]=Frenzy-1; }
			const float Base=Tool(Id).Interval*(Fast?.78f:1.f);
			const float Rate=1.f+.15f*Haste;
			TestEqual(TEXT("the first trigger has no accumulated speed"),S.Interval(),Base/Rate,.00001f);
			TestEqual(TEXT("attack speed does not shorten the reload"),S.RefillTime(),Tool(Id).Reload*(Fast?.85f:1.f),.00001f);
			S.Input.bFire=true;
			for (int32 Shot=1;Shot<=5;++Shot)
			{
				const float Time=S.Age, Interval=S.Interval();
				for (int32 I=0;I<90 && S.Stats.Fired[int32(Id)]<Shot;++I) { S.Tick(MaxStepSeconds,S.Input); }
				if (!TestTrue(TEXT("one spent round, even when both side shots miss"),S.Stats.Fired[int32(Id)]==Shot &&
					S.Stats.SplitFlights==Shot*2 && S.Count()==S.Capacity()-Shot && S.Stats.Damage==0.f)) { return false; }
				if (Shot>1)
				{
					TestEqual(TEXT("held fire uses the preceding shot's interval"),S.Age-Time,Interval,MaxStepSeconds+.0001f);
				}
				const int32 Count=Frenzy?FMath::Min(4,Shot):0;
				TestEqual(TEXT("each trigger counts once up to four"),S.FrenzyCount(),Count);
				TestEqual(TEXT("the very next interval includes the new shot"),
					S.Interval(),Base/(Rate+Count*Steps[Frenzy]),.00001f);
			}
			S.Input.bFire=false;
			if (!TestTrue(TEXT("a manual reload begins before decay"),S.Reload())) { return false; }
			const float Hold=S.Refill;
			S.State=EState::Choice;
			Advance(S,3.f);
			TestTrue(TEXT("draft time pauses both clocks"),S.Refill==Hold && S.FrenzyCount()==(Frenzy?4:0));
			S.State=EState::Fight;
			Advance(S,2.18f);
			TestTrue(TEXT("the reload itself does not consume frenzy"),S.Full() && S.FrenzyCount()==(Frenzy?4:0));
			Advance(S,.05f);
			TestTrue(TEXT("inactivity clears frenzy but not permanent speed"),S.FrenzyCount()==0 &&
				FMath::IsNearlyEqual(S.Interval(),Base/Rate,.00001f));
			Once(S);
			TestEqual(TEXT("a fresh sequence starts with one shot"),S.FrenzyCount(),Frenzy?1:0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSupportTempo,"PixelShift.Perks.SupportTempo",Flags)
	bool FShiftSupportTempo::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Falcon);
		S.Owned={int32(EPerk::Drone),int32(EPerk::Turret),int32(EPerk::Haste),int32(EPerk::Frenzy)};
		S.ExtraRanks[int32(EPerk::Haste)]=4;
		S.ExtraRanks[int32(EPerk::Frenzy)]=2;
		if (!TestTrue(TEXT("place one fixed support"),S.DeployTurret())) { return false; }
		S.Mobs[0].Pos.Y=250;
		FSimulation Fast=S;
		Fast.Owned.Add(int32(EPerk::Fast));
		Once(S);
		Once(Fast);
		Advance(S,.77f);
		TestTrue(TEXT("personal fire rate cannot accelerate either support or gain shots from them"),
			S.FrenzyCount()==1 && S.Stats.DroneHits==1 && S.Stats.TurretHits==1);
		Advance(S,.22f);
		TestTrue(TEXT("only the drone has reached its second shot"),S.Stats.DroneHits==2 && S.Stats.TurretHits==1);
		Advance(S,.11f);
		TestTrue(TEXT("the turret retains its own cycle"),S.Stats.TurretHits==2 && S.FrenzyCount()==1);
		Advance(Fast,.70f);
		TestTrue(TEXT("the existing quick-fire card still accelerates drones"),
			Fast.Stats.DroneHits==2 && Fast.Stats.TurretHits==1);
		Advance(Fast,.20f);
		TestTrue(TEXT("the existing quick-fire card still accelerates turrets"),
			Fast.Stats.TurretHits==2 && Fast.FrenzyCount()==1);
		return true;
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
			TestTrue(TEXT("boss stage keeps the same weapon and ammunition"),S.Current==ToolId && S.Count()==Ammo);
			Lane(S,ToolId,true);
			S.Equip(Other);
			TestTrue(TEXT("showcase still demonstrates all three weapons"),S.Current==Other);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCommonRounds,"PixelShift.Perks.CommonRounds",Flags)
	bool FShiftCommonRounds::RunTest(const FString&)
	{
		// Both common follow-up cards must be real opening options for all three weapons.
		for (const EPerk Perk:{EPerk::Pierce,EPerk::Bounce}) for (int32 At=0;At<3;++At)
		for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			constexpr int32 Seeds[][3]={{710008,710006,710047},{710048,710010,710002}};
			const int32 Seed=Seeds[Perk==EPerk::Pierce?0:1][At];
			S.Start(Seed,ToolId);
			TestFalse(TEXT("a fight cannot grant any card"),S.Choose(At));
			if (!TestTrue(TEXT("a common projectile can appear in any slot"),ChooseOpeningCard(S,At) &&
				S.Stats.OpeningCard==int32(Perk) && S.Rank(Perk)>=1 && S.Rank(Perk)<=3)) { return false; }
			for (int32 Room=0;Room<3;++Room)
			{
				S.Wave=1;
				FinishWaveForDraft(S);
				TestTrue(TEXT("all three weapons can accept a red-bee contract"),S.CanRequest());
				TestFalse(TEXT("negative slot"),S.Choose(-1));
				TestFalse(TEXT("outside the page"),S.Choose(3));
				S.bRequest=Room==At;
				if (Room==At) { TestTrue(TEXT("contract survives a redraw"),S.Reroll() && S.bRequest && !S.Tickets); }
				for (const int32 Id:S.Offer)
				{
					TestTrue(TEXT("each card belongs to the common pool"),IsOrdinaryCard(Id));
				}
				const int32 Choice=S.Offer[0];
				const int32 Before=S.Rank(Perk);
				const int32 Gain=Choice==int32(Perk)?S.OfferGain(0):0;
				if (!TestTrue(TEXT("a common choice preserves the selected weapon and contract"),
					S.Choose(0) && S.Current==ToolId && S.bExpress==(At==Room))) { return false; }
				TestEqual(TEXT("only the selected card upgrades"),S.Rank(Perk),Before+Gain);
				TestFalse(TEXT("no second regular pick"),S.Choose(1));
				TestTrue(TEXT("one choice, one room"),S.Room==Room+1 && S.Stats.Cards[Room]==Choice);
			}
			S.Start(Seed,ToolId);
			TestEqual(TEXT("retry clears all common ranks"),S.Rank(Perk),0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDrawAffinity,"PixelShift.Perks.DrawAffinity",Flags)
	bool FShiftDrawAffinity::RunTest(const FString&)
	{
		// The same seed, room and effect pool, with exactly one purchase changed.
		// Looking at the card on a previous page alone must not alter its weight.
		constexpr int32 Samples=2048;
		int32 Held=0, Fresh=0, Rare=0, Common=0, FreshAfterReroll=0, HeldAfterReroll=0;
		int32 Bad=0;
		const auto Offered=[](const FSimulation& S,EPerk Perk)
		{
			return S.Offer[0]==int32(Perk) || S.Offer[1]==int32(Perk) || S.Offer[2]==int32(Perk);
		};
		for (int32 Seed=1;Seed<=Samples;++Seed)
		{
			FSimulation Empty;
			Empty.Start(Seed,ETool::Tide);
			Empty.Enter(2);
			Empty.Wave=1;
			FSimulation Known=Empty, Bought=Empty;
			Known.SeenMask=1u<<int32(EPerk::SplitShot);
			Bought.Owned.Add(int32(EPerk::SplitShot));
			Bad+=Empty.DraftWeight(EPerk::SeekingShot)!=1 || Empty.DraftWeight(EPerk::SplitShot)!=4 ||
				Known.DraftWeight(EPerk::SplitShot)!=4 || Bought.DraftWeight(EPerk::SplitShot)!=16;
			FinishWaveForDraft(Empty);
			FinishWaveForDraft(Known);
			FinishWaveForDraft(Bought);
			for (int32 Slot=0;Slot<3;++Slot) { Bad+=Known.Offer[Slot]!=Empty.Offer[Slot]; }
			Held+=Offered(Bought,EPerk::SplitShot);
			Fresh+=Offered(Empty,EPerk::SplitShot);
			Rare+=Offered(Empty,EPerk::SeekingShot);
			Common+=Offered(Empty,EPerk::HeavyShot);
			Bad+=!Empty.Reroll() || !Bought.Reroll();
			FreshAfterReroll+=Offered(Empty,EPerk::SplitShot);
			HeldAfterReroll+=Offered(Bought,EPerk::SplitShot);
		}
		TestEqual(TEXT("deck weights, seen-only priority and valid redraws"),Bad,0);
		TestTrue(TEXT("purchasing a stackable shot makes it more common on real pages"),
			Fresh>0 && Held>Fresh*2 && Held<Samples);
		TestTrue(TEXT("rerolls exclude the old page but still favour owned cards"),
			FreshAfterReroll>0 && HeldAfterReroll>FreshAfterReroll);
		TestTrue(TEXT("homing remains obtainable but rarer than a fresh heavy shot"),Rare>0 && Rare*2<Common);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCardRanks,"PixelShift.Rules.RepeatedCardRanks",Flags)
	bool FShiftCardRanks::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(710203,ETool::Falcon);
		if (!TestTrue(TEXT("a naturally offered seeking card preceded the regular deck"),
			ChooseOpeningCard(S,0) && S.Has(EPerk::SeekingShot))) { return false; }
		FinishWaveForDraft(S);
		S.Offer[0]=int32(EPerk::Arc);
		S.OfferRanks[0]=1;
		TestTrue(TEXT("first arc pick grants rank one"),S.Choose(0) && S.Rank(EPerk::Arc)==1 && S.Stats.Cards[0]==int32(EPerk::Arc));
		S.Wave=1;
		FinishWaveForDraft(S);
		S.Offer[0]=int32(EPerk::Power);
		S.OfferRanks[0]=1;
		TestTrue(TEXT("another card moves to the top of the build"),S.Choose(0) && S.Owned.Last()==int32(EPerk::Power));
		S.Wave=1;
		FinishWaveForDraft(S);
		S.Offer[0]=CardCount;
		TestFalse(TEXT("out-of-range perks cannot be bought"),S.Choose(0));
		S.Offer[0]=int32(EPerk::SeekingShot);
		TestFalse(TEXT("a homing card cannot apply the permanent damage cost twice"),S.Choose(0));
		S.Offer[0]=int32(EPerk::Arc);
		S.OfferRanks[0]=1;
		TestTrue(TEXT("a repeat raises its rank and updates recency"),Stackable(int32(EPerk::Arc)) && S.Choose(0) &&
			S.Rank(EPerk::Arc)==2 && S.Owned.Num()==4 && S.Owned.Last()==int32(EPerk::Arc));
		TestEqual(TEXT("room ledger preserves the second copy even when ownership is deduplicated"),
			S.Stats.Cards[2],int32(EPerk::Arc));
		const FParcel Target=Dummy(EKind::Whale,FVector(0,0,0));
		TestEqual(TEXT("one rank of direct damage scales an already priced hit"),S.Direct(100,Target,false),115.f,.01f);
		TestEqual(TEXT("the original homing price persists through later drafts"),S.BulletScale(),.30f,.0001f);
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
		uint32 Alternatives[5]={};
		int32 OrdinaryPages=0, OrdinarySecondPages=0;
		int32 Samples[5]={};
		int32 Tested=0;
		for (int32 Seed=1;Seed<=20000 && Tested<1500;++Seed) for (int32 Opening=0;Opening<3;++Opening)
		{
			const int32 First=OpeningId(Seed,Opening);
			if (!IsProjectileCard(First)) { continue; }
			const int32 Index=First-int32(EPerk::SplitShot);
			if (Samples[Index]>=300) { continue; }
			++Samples[Index];
			++Tested;
			const int32 ToolSlot=Seed%3;
			FSimulation S;
			S.Start(Seed,ETool(ToolSlot));
			if (!TestTrue(TEXT("select a real projectile from the random opener"),
				ChooseOpeningCard(S,Opening) && S.Stats.OpeningCard==First)) { return false; }
			for (int32 Room=0;Room<4;++Room)
			{
				if (!ClearRoom(S)) { return false; }
				int32 Defense=INDEX_NONE;
				for (int32 I=0;I<3;++I) { if (IsDefenseCard(S.Offer[I])) { Defense=I; } }
				if (!TestTrue(TEXT("keep exactly one projectile until room five"),Defense!=INDEX_NONE && S.Choose(Defense))) { return false; }
			}
			FSimulation Two=S;
			Two.Owned.Add(int32(EPerk::SplitShot)+(Index+1)%5);
			if (!ClearRoom(Two)) { return false; }
			OrdinaryPages+=ProjectileSlot(Two)==INDEX_NONE;
			const int32 Before=S.Owned.Num();
			if (!TestTrue(TEXT("clearing room five offers a projectile without granting it"),
				S.Room==4 && ClearRoom(S) && S.BossPick==1 && S.Tickets==1 && S.Rerolls==0 &&
				S.Owned.Num()==Before && ProjectileSlot(S)!=INDEX_NONE))
			{
				return false;
			}
			const int32 Slot=ProjectileSlot(S);
			const int32 Id=S.Offer[Slot];
			const int32 A=S.Offer[(Slot+1)%3], B=S.Offer[(Slot+2)%3];
			Alternatives[Index]|=1u<<Id;
			TestTrue(TEXT("offer is unowned and leaves a firepower and a defense choice"),!S.Owned.Contains(Id) &&
				((IsFirepowerCard(A) && IsDefenseCard(B)) || (IsDefenseCard(A) && IsFirepowerCard(B))));
			FSimulation Skip=S;
			if (!TestTrue(TEXT("skipping grants only the selected card and opens a normal second page"),
				Skip.Choose((Slot+1)%3) && Skip.Room==4 && Skip.BossPick==2 && Skip.Owned.Last()==A &&
				!Skip.Owned.Contains(Id))) { return false; }
			OrdinarySecondPages+=ProjectileSlot(Skip)==INDEX_NONE;
			FSimulation Retry=S;
			for (int32 Draw=1;Draw<=2;++Draw)
			{
				const uint32 Rejected=(1u<<Retry.Offer[0]) | (1u<<Retry.Offer[1]) | (1u<<Retry.Offer[2]);
				if (!TestTrue(TEXT("boss redraw is free once, then costs ten health"),
					Retry.Reroll() && !Retry.Tickets && Retry.Rerolls==Draw && Retry.HP==S.HP-(Draw-1)*10.f)) { return false; }
				for (const int32 Card:Retry.Offer)
				{
					TestTrue(TEXT("reroll excludes the previous page"),IsOrdinaryCard(Card) && !(Rejected & (1u<<Card)));
				}
			}
			TestTrue(TEXT("paid redraws on the first page leave the second page free"),
				Retry.CanReroll() && Retry.Choose(0) && Retry.BossPick==2 && Retry.Tickets==1 &&
				Retry.Rerolls==0 && Retry.RerollCost()==0.f && Retry.Reroll() && Retry.Choose(1) && !Retry.Choose(2));
			TestTrue(TEXT("accepting adds one new projectile and keeps the opening one"),
				S.Choose(Slot) && S.Room==4 && S.BossPick==2 && S.Owned.Num()==Before+1 && S.Owned.Last()==Id &&
				S.Has(EPerk(First)) && S.Tickets==1);
			const int32 Second=S.Offer[0];
			TestTrue(TEXT("the second reward alone advances to room six"),
				S.Choose(0) && S.Room==5 && S.Stats.Cards[4]==Id && S.Stats.BossCards[0]==Second);
		}
		TestEqual(TEXT("three hundred natural routes per starting projectile"),Tested,1500);
		TestTrue(TEXT("two distinct projectiles remove the guarantee"),OrdinaryPages>0);
		TestTrue(TEXT("the guarantee is not repeated when the first reward is declined"),OrdinarySecondPages>0);
		for (int32 Opening=0;Opening<5;++Opening)
		{
			TestEqual(TEXT("each opening can see all four alternatives across seeds"),
				Alternatives[Opening],(31u^(1u<<Opening))<<int32(EPerk::SplitShot));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPerkDeal,"PixelShift.Perks.NaturalOffers",Flags)
	bool FShiftPerkDeal::RunTest(const FString&)
	{
		struct FRoute { int32 Seed; EPerk Target; int32 Slot; };
		// Each seed naturally offers bronze at all four selected slots.
		constexpr FRoute Routes[]={{710456,EPerk::Orbit,2},{712251,EPerk::Trail,2},
			{712164,EPerk::Thunder,0},{711093,EPerk::Drone,1},{710752,EPerk::Frost,1},
			{710205,EPerk::SummonPower,0},{710411,EPerk::SummonHaste,1},{710214,EPerk::SummonBounce,0}};
		for (const FRoute& Route:Routes)
		for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			const EPerk Perk=Route.Target;
			const int32 Slot=Route.Slot;
			S.Start(Route.Seed,ToolId);
			if (!TestTrue(TEXT("take the large opening projectile and the turret starter"),
				ChooseOpeningCard(S,OpeningSlotFor(Route.Seed,EPerk::HeavyShot),2) &&
				S.Rank(EPerk::HeavyShot)==1 && S.TurretCount()==1)) { return false; }
			FinishWaveForDraft(S);
			if (!TestTrue(TEXT("upgrade the turret on the first clear"),
				S.Choose(OfferSlotFor(S,EPerk::Turret)) && S.Room==1 && S.TurretCount()==2)) { return false; }
			FinishWaveForDraft(S);
			S.Delay=0;
			S.Tick(.02f,S.Input);
			FinishWaveForDraft(S);
			if (!TestTrue(TEXT("a natural second-room offer with no rerolls"),
				S.Offer[Slot]==int32(Perk) && S.Room==1 && S.State==EState::Choice && S.Rerolls==0)) { return false; }
			TestFalse(TEXT("offered does not mean owned"),S.Has(Perk));
			FSimulation Rerolled=S;
			TestTrue(TEXT("a reroll rejects the natural target instead of granting it"),Rerolled.Reroll() &&
				!Rerolled.Has(Perk) && OfferSlotFor(Rerolled,Perk)==INDEX_NONE);
			TestTrue(TEXT("the selected route is active in room three"),S.Choose(Slot) && S.Room==2 &&
				S.Has(Perk) && S.Rank(Perk)==1 && Stackable(int32(Perk)));
		}

		uint32 Natural=0;
		for (int32 Seed=1;Seed<=96;++Seed)
		{
			FSimulation S;
			S.Start(Seed,ETool(Seed%3));
			if (!ChooseOpeningCard(S,Seed%3)) { return false; }
			for (int32 Room=0;Room<CampaignRooms;++Room)
			{
				if (!TestEqual(TEXT("campaign selection follows the previous room"),S.Room,Room)) { return false; }
				S.Wave=WavesInRoom(Room)-1;
				S.bBossDown=IsBossRoom(Room);
				FinishWaveForDraft(S);
				int32 Slot=0;
				for (int32 I=0;I<3;++I)
				{
					const int32 Id=S.Offer[I];
					if (Id>=int32(EPerk::Orbit) && !S.Owned.Contains(Id))
					{
						TestTrue(TEXT("only eligible ranks may appear"),S.DraftWeight(EPerk(Id))>0);
						Slot=I;
					}
				}
				if (!TestTrue(TEXT("ordinary draft remains usable"),S.Choose(Slot))) { return false; }
				Natural|=1u<<S.Owned.Last();
				if (IsBossRoom(Room))
				{
					if (!TestTrue(TEXT("second boss page can be taken before progression"),
						S.State==EState::Choice && S.BossPick==2 && S.Choose(Seed%3))) { return false; }
					Natural|=1u<<S.Owned.Last();
				}
			}
			if (!TestTrue(TEXT("all campaign rewards precede endless"),S.State==EState::Victory && CampaignPicks(S.Stats)==20)) { return false; }
			const auto Owned=S.Owned;
			if (!TestTrue(TEXT("all natural choices survive entry to endless"),S.StartEndless() && S.Owned==Owned)) { return false; }
			for (int32 I=0;I<12;++I)
			{
				FinishWaveForDraft(S);
				for (const int32 Id:S.Offer)
				{
					TestTrue(TEXT("endless respects rank limits and weapon choice"),S.Current==ETool(Seed%3) &&
						S.Rank(EPerk(Id))<RankLimit(Id));
				}
				if (!TestTrue(TEXT("a repeatable choice remains after saturation"),S.Choose(I%3))) { return false; }
			}
		}
		constexpr uint32 LateMask=(1u<<CardCount)-(1u<<int32(EPerk::Orbit));
		TestEqual(TEXT("all late effects and support upgrades can be picked naturally"),Natural&LateMask,LateMask);

		FSimulation Full;
		Full.Start(17,ETool::Falcon);
		Full.Enter(CampaignRooms);
		TestTrue(TEXT("projectile and area perks have distinct purchase limits"),
			RankLimit(int32(EPerk::SplitShot))==10 && RankLimit(int32(EPerk::HeavyShot))==20 &&
			RankLimit(int32(EPerk::SeekingShot))==1 && RankLimit(int32(EPerk::Pierce))==5 &&
			RankLimit(int32(EPerk::Bounce))==5 && RankLimit(int32(EPerk::Orbit))==6 &&
			RankLimit(int32(EPerk::Trail))==5);
		for (int32 Id=0;Id<CardCount;++Id)
		{
			const int32 Limit=RankLimit(Id);
			if (Limit==MAX_int32) { continue; }
			Full.Owned.Add(Id);
			Full.ExtraRanks[Id]=Limit-1;
			TestEqual(TEXT("capped cards have no draft tickets"),Full.DraftWeight(EPerk(Id)),0);
		}
		FinishWaveForDraft(Full);
		for (int32 Page=0;Page<2;++Page)
		{
			if (Page && !TestTrue(TEXT("even a saturated build can reroll"),Full.Reroll())) { return false; }
			TSet<int32> Unique;
			for (int32 Id:Full.Offer)
			{
				TestEqual(TEXT("only uncapped cards remain after saturation"),RankLimit(Id),MAX_int32);
				Unique.Add(Id);
			}
			TestEqual(TEXT("three distinct eligible choices remain"),Unique.Num(),3);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSynergy,"PixelShift.Perks.CardPairHints",Flags)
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
					const bool bProjectile=IsProjectileCard(Other) && IsProjectileCard(Id);
					const bool bEnlarged=Other==int32(EPerk::HeavyShot) && Id>=int32(EPerk::Orbit) && Id<=int32(EPerk::Thunder);
					const bool bFaster=Other==int32(EPerk::Fast) && (Id==int32(EPerk::Drone) || Id==int32(EPerk::Turret));
					const bool bLightning=Other==int32(EPerk::Arc) && Id==int32(EPerk::Thunder);
					const bool bLink=IsProjectileCard(Other) &&
						(Id==int32(EPerk::Drone) || Id==int32(EPerk::Arc) || Id==int32(EPerk::Turret));
					TestTrue(TEXT("every hint corresponds to a working combination"),bProjectile || bEnlarged || bFaster || bLightning || bLink);
				}
			}
		}
		TestEqual(TEXT("twelve general pairs plus nine starter combinations"),Displayed,21);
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
		TestTrue(TEXT("entering the next room preserves hit protection"),S.HP==100.f && S.bBarrierReady && S.Stats.BlockedHits==1);
		Advance(S,.7f);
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
		TestTrue(TEXT("two jumps continue past a lethal first contact and credit only actual damage"),
			S.Stats.ArcHits==2 && S.Stats.Kills==1 && S.Stats.ArcDamage==9.f+Tool(S.Current).Base*Balance::ArcScale);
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexLifetime,"PixelShift.Perks.VortexLifetime",Flags)
	bool FShiftVortexLifetime::RunTest(const FString&)
	{
		for (const EPerk CardId:{EPerk::Pierce,EPerk::Bounce,EPerk::HeavyShot,EPerk::SeekingShot})
		{
			FSimulation S;
			Lane(S,ETool::Tide);
			S.Input.Origin.Z=S.Input.View.Z=96;
			S.Mobs[0].Pos.X=-100;
			S.Owned={int32(CardId)};
			Once(S);
			TestTrue(TEXT("one vortex begins its travel with one charge spent"),
				S.Flights.Num()==1 && !S.Flights[0].bStationary && S.Count()==5);
			Advance(S,.65f);
			if (!TestTrue(TEXT("common projectile perks preserve the vortex lifetime and normal slow"),
				S.Flights.Num()==1 && S.Flights[0].bStationary && S.Mobs[0].HP<600.f &&
				FMath::IsNearlyEqual(S.Flights[0].Span,1.05f) && S.Stats.VortexDamage>0 && S.Stats.SlowHits>0))
			{
				return false;
			}
			TestTrue(TEXT("stationary vortex permits a normal reload"),S.Reload());
			Advance(S,S.Flights[0].Life+.05f);
			const float CompleteDamage=S.Stats.VortexDamage;
			TestTrue(TEXT("the normal hold ends before reload and does not leave a secondary hit"),
				S.Flights.IsEmpty() && S.Refill>0 && S.Stats.PierceHits==0 && S.Stats.BounceHits==0);
			Advance(S,1.5f);
			TestTrue(TEXT("reload finishes without extending damage"),S.Count()==6 && S.Stats.Filled==1 &&
				S.Stats.VortexDamage==CompleteDamage);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCoinRebound,"PixelShift.Perks.CoinRebound",Flags)
	bool FShiftCoinRebound::RunTest(const FString&)
	{
		for (const bool bHeavy:{false,true})
		{
			FSimulation S;
			Lane(S,ETool::Gemini);
			S.Input.TwinLeft=S.Input.Origin;
			S.Owned={int32(EPerk::Bounce)};
			if (bHeavy) { S.Owned.Add(int32(EPerk::HeavyShot)); }
			ExtraParcel(S,390);
			ExtraParcel(S,555);
			const int32 First=S.Mobs[0].Id, Second=S.Mobs[1].Id;
			Once(S);
			Advance(S,.75f);
			const float Base=Tool(ETool::Gemini).Base;
			TestEqual(TEXT("one coin can score only one bounce"),S.Stats.BounceHits,1);
			TestEqual(TEXT("coin size never changes bounce damage"),S.Stats.BounceDamage,Base*BounceScale,.02f);
			TestEqual(TEXT("rebound damage reaches the second target"),S.Mobs[1].HP,Kind(EKind::Whale).Life-Base*BounceScale,.02f);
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
		Covered.Owned={int32(EPerk::Bounce)};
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
		TestEqual(TEXT("matching starting size"),CoinMotion::Scale(0),4.f);
		TestEqual(TEXT("full size in combat"),CoinMotion::Scale(140),16.f);
		TestEqual(TEXT("same size in studio"),CoinMotion::Scale(26,true),16.f);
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
		// Test both sides of the 54.4 cm rim through the full 11x upgrade.
		for (int32 Level=0;Level<=MaxHeavy;++Level) for (const double Margin:{-2.,2.})
		{
			Lane(S,ETool::Gemini,true);
			if (Level)
			{
				S.Owned.Add(int32(EPerk::HeavyShot));
				S.ExtraRanks[int32(EPerk::HeavyShot)]=Level-1;
			}
			S.Input.Origin=FVector(-600,0,96);
			S.Input.TwinLeft.Reset();
			S.Input.View=FVector(-900,0,96);
			S.Mobs[0].Pos.Y=Kind(EKind::Whale).Radius+54.4*(1.+.5*Level)+Margin;
			FSimulation Blocked=S;
			Blocked.Boxes.Add({FVector(-150,0,150),FVector(25,650,150),-1,true});
			Once(S);
			Advance(S,.45f);
			TestEqual(TEXT("rim follows the expanded silhouette"),S.Stats.Hits[1],Margin<0?1:0);
			Once(Blocked);
			Advance(Blocked,.45f);
			TestTrue(TEXT("an expanded rim cannot reach through solid cargo"),Blocked.Stats.Damage==0 && !Blocked.InTransit());
		}
		return true;
	}


	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftHeavyHint,"PixelShift.Gear.HeavyHint",Flags)
	bool FShiftHeavyHint::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Falcon,true);
		const int32 Id=int32(EPerk::HeavyShot);
		for (int32 Level=1;Level<=MaxHeavy;++Level)
		{
			S.State=EState::Choice;
			S.Wave=1;
			S.Offer[0]=Id;
			TestTrue(TEXT("all twenty ranks can be chosen without duplicating the card"),
				S.Choose(0) && S.Rank(EPerk::HeavyShot)==Level && S.Owned.Num()==1);
			TestEqual(TEXT("only the final rank removes the card from the pool"),
				S.DraftWeight(EPerk::HeavyShot),Level<MaxHeavy?16:0);
			for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
			{
				S.Equip(Device);
				const bool bCoin=Device==ETool::Gemini;
				TestEqual(TEXT("all weapons keep the same size multiplier after a switch"),S.ProjectileScale(),1.f+Level*.5f);
				if (Level<MaxHeavy)
				{
					const FString Hint(S.ComboHint(Id));
					TestTrue(TEXT("the upgrade hint mentions splash only on Gemini"),
						Hint.EndsWith(TEXT("50%")) && Hint.Contains(TEXT("溅射半径"))==bCoin);
				}
			}
		}
		S.State=EState::Choice;
		S.Wave=1;
		S.Offer[0]=Id;
		TestFalse(TEXT("a stale offer cannot grant a twenty-first rank"),S.Choose(0));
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
		const float Distances[]={115.f,96.f,55.f,32.f,0.f,78.f,96.f,96.f,46.f};
		static_assert(UE_ARRAY_COUNT(Distances)==KindCount);
		for (int I=0;I<KindCount;++I)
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
			S.Mobs[1].Pos.Y>195 && S.Mobs[1].Pos.Y<209 && S.Mobs[1].HP==Kind(EKind::Whale).Life-38.f);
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
		S.Mobs[0].Yaw=0;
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
		TestTrue(TEXT("room transition preserves ammunition and refill"),S.Refill==S.RefillTime() && S.Flights.IsEmpty() &&
			S.Ammo[0]==Tool(ETool::Falcon).Capacity && S.Ammo[1]==1 &&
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
		const bool bUpgrade=S.Room==0 && S.BuildRank()>0 && S.Rerolls==0;
		if (bUpgrade && Choice==ETrialChoice::Firepower)
		{
			for (int32 Slot=0;Slot<UE_ARRAY_COUNT(S.Offer);++Slot)
			{
				if (S.Offer[Slot]==S.Stats.BuildCard) { return Slot; }
			}
		}
		for (int32 Slot=0;Slot<UE_ARRAY_COUNT(S.Offer);++Slot)
		{
			const int32 Id=S.Offer[Slot];
			if (bUpgrade && Id==S.Stats.BuildCard && Choice==ETrialChoice::Effect) { continue; }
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

	// CSV room fields retain their first-pick meaning. A preference may also have
	// been satisfied by the second reward before leaving the same boss room.
	static bool PickedAtClear(const FSimulation& S,int32 RoomNumber,int32 Id)
	{
		const int32 Room=RoomNumber-1;
		return Room>=0 && Room<CampaignRooms && (S.Stats.Cards[Room]==Id ||
			(IsBossRoom(Room) && S.Stats.BossCards[Room/5]==Id));
	}

	static constexpr TCHAR PerkEffectHeaders[]=TEXT(",orbit_hits,orbit_damage,trail_hits,trail_damage,thunder_hits,thunder_damage,drone_hits,drone_damage,skater_attacks,skater_attack_hits,skater_attack_damage,fork_attacks,fork_attack_hits,fork_attack_damage,ram_attacks,ram_attack_hits,ram_attack_damage,turret_hits,turret_damage,drone_count,arc_count,turret_count,deployments,group_charges,waves_started,wave_budget,spawned,peak_live,supply_drops,supply_landed,supply_taken,supply_heal,supply_shield,whale_damage1,whale_damage2,whale_damage3,planned_opening,build,build_rank,intro_hurt,rest_hurt,wave2_hurt,intro_damage,rest_damage,wave2_damage,intro_time,build_time,runner_damage1,bee_damage1,skater_damage1,runner_damage2,bee_damage2,skater_damage2,fork_damage2,preferred_from,preferred_pick,preferred_hits\n");

	static constexpr TCHAR DirectTrialHeaders[]=TEXT(",opening,split_flights,heavy_flights,seeking_turns,pierce_hits,secondary_hits,seeking_hits,pierce_damage,secondary_damage,split_hits,split_damage,boss_kills,vortex_shots,vortex_hits,vortex_damage,pierce_rank,bounce_rank,slow_hits,arc_hits,arc_damage,burst_hits,burst_damage,blocked_hits,port5,port6,port7,port8,port9,port10,port11,port12,port13,port14,port15,vortex_first_hits,vortex_first_damage,vortex_ticks,vortex_tick_damage,guided_cores,boss_damage,boss_core_hits,boss_core_damage,damage_taken,stalls,explosions,runner_attacks,runner_attack_hits,runner_attack_damage,bee_attacks,bee_attack_hits,bee_attack_damage,whale_attacks,whale_attack_hits,whale_attack_damage,crab_attacks,crab_attack_hits,crab_attack_damage,boss_attacks,boss_attack_hits,boss_attack_damage,rush_attacks,rush_attack_hits,rush_attack_damage,bounce_hits,bounce_damage,first_hit_time,first_kill_time,hurt1,hurt2,hurt3,taken_damage1,taken_damage2,taken_damage3,stalls1,stalls2,stalls3");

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
		int32 PlannedOpening=INDEX_NONE;
		int32 DodgeMoves=0, PickupMoves=0, PickupShots=0;
		int32 PreferredFrom=0, PreferredPick=0, PreferredId=INDEX_NONE, HitsBeforePick=0;
		float NextTurretAttempt=0;
		int32 ExpectedRanks=0;

		bool ChooseForTrial(int32 Slot)
		{
			const int32 Gain=OfferGain(Slot);
			if (!Choose(Slot)) { return false; }
			ExpectedRanks+=Gain;
			return true;
		}

		int32 PreferredHits() const
		{
			if (!PreferredPick) { return 0; }
			return (PreferredId==int32(EPerk::Pierce)?Stats.PierceHits:Stats.BounceHits)-HitsBeforePick;
		}

		void AdvanceTrial(float Dt,const FInput& Controls)
		{
			const int32 At=Room;
			const FPressure Before={Stats.Hurt,Stats.DamageTaken,Stats.Stalls};
			Tick(Dt,Controls);
			// Emulate an E press when a new slot opens. Never move an established turret.
			if (State==EState::Fight && Turrets.Num()<TurretCount() && Stats.Time>=NextTurretAttempt)
			{
				DeployTurret();
				NextTurretAttempt=Stats.Time+.3f;
			}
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

	static FString PerkEffectFields(const FTrialRun& Run)
	{
		const FStats& Stats=Run.Stats;
		FString Fields=FString::Printf(TEXT(",%d,%.6f,%d,%.6f,%d,%.6f,%d,%.6f"),
			Stats.OrbitHits,Stats.OrbitDamage,Stats.TrailHits,Stats.TrailDamage,Stats.ThunderHits,Stats.ThunderDamage,
			Stats.DroneHits,Stats.DroneDamage);
		for (int32 K=int32(EKind::Skater);K<KindCount;++K)
		{
			Fields+=FString::Printf(TEXT(",%d,%d,%.1f"),Stats.Attacks[K],Stats.AttackHits[K],Stats.AttackDamage[K]);
		}
		Fields+=FString::Printf(TEXT(",%d,%.6f,%d,%d,%d,%d,%d,%d,%d,%d,%d"),
			Stats.TurretHits,Stats.TurretDamage,Stats.DroneCount,Stats.ArcCount,Stats.TurretCount,Stats.Deployments,
			Stats.GroupCharges,Stats.WavesStarted,Stats.WaveBudget,Stats.Spawned,Stats.PeakLive);
		Fields+=FString::Printf(TEXT(",%d,%d,%d,%.3f,%.3f,%.1f,%.1f,%.1f,%d"),Stats.SupplyDrops,Stats.SupplyLanded,
			Stats.SupplyTaken,Stats.SupplyHeal,Stats.SupplyShield,Stats.WhaleDamage[0],Stats.WhaleDamage[1],
			Stats.WhaleDamage[2],Run.PlannedOpening);
		Fields+=FString::Printf(TEXT(",%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.3f,%.3f"),
			Stats.BuildCard,Stats.BuildRank,Stats.OpeningHurt[0],Stats.OpeningHurt[1],Stats.OpeningHurt[2],
			Stats.OpeningDamage[0],Stats.OpeningDamage[1],Stats.OpeningDamage[2],Stats.IntroTime,Stats.BuildTime);
		for (const auto& Room:Stats.EarlySources)
		{
			Fields+=FString::Printf(TEXT(",%.2f,%.2f,%.2f"),Room[int32(EKind::Runner)],Room[int32(EKind::Bee)],Room[int32(EKind::Skater)]);
		}
		Fields+=FString::Printf(TEXT(",%.2f,%d,%d,%d\n"),Stats.EarlySources[1][int32(EKind::Fork)],
			Run.PreferredFrom,Run.PreferredPick,Run.PreferredHits());
		return Fields;
	}

	static FString DirectTrialFields(const FTrialRun& S)
	{
		const auto& M=S.Stats;
		FString Fields=FString::Printf(TEXT(",%d,%d,%d,%d,%d,%d,%d,%.1f,%.1f,%d,%.1f"),TrialCard(S,0),
			M.SplitFlights,M.HeavyFlights,M.SeekingTurns,M.PierceHits,M.SecondaryHits,M.SeekingHits,
			M.PierceDamage,M.SecondaryDamage,M.SecondaryHits,M.SecondaryDamage);
		Fields+=FString::Printf(TEXT(",%d,%d,%d,%.1f,%d,%d,%d,%d,%.1f,%d,%.1f,%d"),
			M.BossKills,M.VortexShots,M.VortexHits,M.VortexDamage,S.Rank(EPerk::Pierce),S.Rank(EPerk::Bounce),M.SlowHits,M.ArcHits,M.ArcDamage,
			M.BurstHits,M.BurstDamage,M.BlockedHits);
		for (int32 Room=4;Room<CampaignRooms;++Room) { Fields+=FString::Printf(TEXT(",%.2f"),M.Seconds[Room]); }
		Fields+=FString::Printf(TEXT(",%d,%.1f,%d,%.1f,%d,%.1f,%d,%.1f"),
			M.VortexHits-M.VortexTicks,M.VortexDamage-M.VortexTickDamage,M.VortexTicks,M.VortexTickDamage,
			M.GuidedCores,M.BossDamage,M.BossCoreHits,M.BossCoreDamage);
		Fields+=FString::Printf(TEXT(",%.1f,%d,%d"),M.DamageTaken,M.Stalls,M.Explosions);
		// Keep the original six families in place. New kinds follow the legacy perk columns.
		for (int32 K=0;K<int32(EKind::Skater);++K)
		{
			Fields+=FString::Printf(TEXT(",%d,%d,%.1f"),M.Attacks[K],M.AttackHits[K],M.AttackDamage[K]);
		}
		Fields+=FString::Printf(TEXT(",%d,%.1f,%.3f,%.3f"),M.BounceHits,M.BounceDamage,S.FirstHitTime,S.FirstKillTime);
		for (const auto& R:S.EarlyRooms) { Fields+=FString::Printf(TEXT(",%d"),R.Hurt); }
		for (const auto& R:S.EarlyRooms) { Fields+=FString::Printf(TEXT(",%.1f"),R.Taken); }
		for (const auto& R:S.EarlyRooms) { Fields+=FString::Printf(TEXT(",%d"),R.Stalls); }
		return Fields+PerkEffectFields(S);
	}

	static bool DamageLedgerMatches(const FTrialRun& S)
	{
		const auto& M=S.Stats;
		if (S.PlannedOpening!=INDEX_NONE && S.WonOrLost())
		{
			const int32 ClearedRooms=S.State==EState::Victory?CampaignRooms:S.Room;
			const int32 IntroPicks=int32(M.OpeningCard!=INDEX_NONE)+int32(M.BuildCard!=INDEX_NONE);
			if (S.BossPick!=0 || (ClearedRooms>0 && IntroPicks!=2) || PurchasedRanks(S)!=S.ExpectedRanks ||
				CampaignPicks(M)!=IntroPicks+ClearedRooms+ClearedRooms/5) { return false; }
			for (int32 Room=0;Room<CampaignRooms;++Room)
			{
				const bool bCleared=Room<ClearedRooms;
				if ((M.Cards[Room]!=INDEX_NONE)!=bCleared ||
					(IsBossRoom(Room) && (M.BossCards[Room/5]!=INDEX_NONE)!=bCleared)) { return false; }
			}
		}
		const int32 Shots=M.Fired[0]+M.Fired[1]+M.Fired[2];
		if (M.PierceHits>Shots*S.Rank(EPerk::Pierce) || M.BounceHits>Shots*S.Rank(EPerk::Bounce) ||
			M.SplitFlights>Shots*S.SplitCount() || (M.PierceHits>0)!=(M.PierceDamage>0) ||
			(M.BounceHits>0)!=(M.BounceDamage>0) || M.PierceDamage+M.BounceDamage>M.Damage+1.f ||
			M.Deployments!=S.Turrets.Num() || M.Deployments>S.TurretCount()) { return false; }
		if (M.Spawned>M.WaveBudget || (S.PlannedOpening!=INDEX_NONE && M.WaveBudget-M.Spawned!=S.Pending.Num()) ||
			M.SupplyTaken>M.SupplyLanded || M.SupplyLanded>M.SupplyDrops || M.SupplyDrops>2*FMath::Max(0,M.WavesStarted-1) ||
			M.TurretDamage>M.Damage+1.f || (M.TurretHits>0)!=(M.TurretDamage>0) ||
			M.TurretCount!=S.TurretCount() || M.ArcCount!=S.ArcCount() || M.DroneCount!=S.DroneCount() ||
			(S.State==EState::Victory && (M.WaveBudget!=M.Kills || M.WavesStarted!=33))) { return false; }
		if (M.BuildRank!=S.BuildRank() || (M.IntroTime>=0)!=(M.OpeningCard!=INDEX_NONE) ||
			(M.BuildTime>=0)!=(M.BuildCard!=INDEX_NONE) || (M.BuildTime>=0 && M.BuildTime<M.IntroTime) ||
			M.OpeningHurt[0]+M.OpeningHurt[1]+M.OpeningHurt[2]!=S.EarlyRooms[0].Hurt ||
			!FMath::IsNearlyEqual(M.OpeningDamage[0]+M.OpeningDamage[1]+M.OpeningDamage[2],S.EarlyRooms[0].Taken,.05f))
		{ return false; }
		for (int32 Room=0;Room<2;++Room)
		{
			float Applied=0;
			for (float Amount:M.EarlySources[Room]) { Applied+=Amount; }
			if (!FMath::IsNearlyEqual(Applied,S.EarlyRooms[Room].Taken,.05f)) { return false; }
		}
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
			M.GuidedCores!=0 ||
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
		// Keep this damage ledger independent of random shields and mitigation.
		int32 Firepower=INDEX_NONE;
		for (int32 Slot=0;Slot<3;++Slot) { if (IsFirepowerCard(OpeningId(S.Seed,Slot))) { Firepower=Slot; } }
		if (!TestTrue(TEXT("draft without leaving the room"),ChooseOpeningCard(S,Firepower))) { return false; }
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
		const FString RoomAndPerkFields=FString(TEXT(",2,1,0,27.0,7.0,0.0,0,0,0"))+PerkEffectFields(S);
		TestTrue(TEXT("CSV keeps the nine room deltas before the effect fields"),DirectTrialFields(S).EndsWith(RoomAndPerkFields));
		return true;
	}

	// Comparative trials exercise real combat and the live draw logic, but use a simplified
	// point controller. Never interpret these values as human win rates or enjoyment data.
	enum class EVortexTrial : uint8 { None, Baseline, Edge };
	enum class EMovementTrial : uint8 { Baseline, Dodge, Pickup, Both };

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
		int32 PreferredRound=INDEX_NONE;
		bool bRetarget=false;
		bool bWeakpoints=false;
		ETrialChoice FirstChoice=ETrialChoice::Firepower;
		int32 OpeningSlot=0;
		int32 PreferFrom=0;
		bool bKeepDistance=false;
		int32 Dispatch=0;
		EVortexTrial VortexTrial=EVortexTrial::None;
		int32 TargetPerk=INDEX_NONE;
		bool bBuildRoute=false;
		bool bNoSupplies=false;
		int32 BuildSlot=INDEX_NONE;
		EMovementTrial Movement=EMovementTrial::Baseline;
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
		if (Profile.PreferredRound!=INDEX_NONE && Run.Room>=Profile.PreferFrom)
		{
			for (int32 Slot=0;Slot<UE_ARRAY_COUNT(Run.Offer);++Slot)
			{
				if (Run.Offer[Slot]!=Profile.PreferredRound) { continue; }
				if (Run.ChooseForTrial(Slot))
				{
					if (!Run.PreferredPick)
					{
						Run.PreferredPick=Room;
						Run.PreferredId=Profile.PreferredRound;
						Run.HitsBeforePick=Run.PreferredId==int32(EPerk::Pierce)?Run.Stats.PierceHits:Run.Stats.BounceHits;
					}
					return;
				}
			}
		}
		if (Profile.TargetPerk!=INDEX_NONE)
		{
			for (int32 Slot=0;Slot<UE_ARRAY_COUNT(Run.Offer);++Slot)
			{
				if (Run.Offer[Slot]!=Profile.TargetPerk) { continue; }
				if (!Run.PerkOfferedRoom) { Run.PerkOfferedRoom=Room; }
				if ((Profile.bBuildRoute || (Room>=2 && !Run.PerkAcquiredRoom)) && Run.ChooseForTrial(Slot))
				{
					if (!Run.PerkAcquiredRoom) { Run.PerkAcquiredRoom=Room; }
					return;
				}
				break;
			}
		}
		const int32 Slot=TrialOfferSlot(Run,Preference);
		const int32 Chosen=Run.Offer[Slot];
		if (Run.ChooseForTrial(Slot) && Chosen==Profile.TargetPerk && !Run.PerkAcquiredRoom) { Run.PerkAcquiredRoom=Room; }
	}

	static void ChooseTrialBuild(FTrialRun& Run,const FTrial& Profile)
	{
		// Matched strategies see the same starter for each seed. A preferred build
		// explicitly trades that option for the requested one on the same page.
		int32 Slot=Profile.BuildSlot==INDEX_NONE?int32(uint32(Run.Seed)%3):Profile.BuildSlot;
		const bool bTarget=Profile.bBuildRoute && Profile.TargetPerk!=INDEX_NONE;
		if (bTarget)
		{
			for (int32 I=0;I<3;++I)
			{
				if (Run.Offer[I]!=Profile.TargetPerk) { continue; }
				Slot=I;
				Run.PerkOfferedRoom=1;
				break;
			}
		}
		if (Run.ChooseForTrial(Slot) && bTarget && Run.Stats.BuildCard==Profile.TargetPerk) { Run.PerkAcquiredRoom=1; }
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftTrialPolicy,"PixelShift.Perks.TrialPolicy",Flags)
	bool FShiftTrialPolicy::RunTest(const FString&)
	{
		FTrial Profile={TEXT("preference"),ETool::Falcon,false,263,39};
		Profile.PreferredRound=int32(EPerk::Pierce);
		for (const int32 Seed:{710001,710004})
		{
			FTrialRun S;
			S.Start(Seed,Profile.Initial);
			if (!ChooseOpeningCard(S,OpeningSlotFor(Seed,EPerk::HeavyShot),2)) { return false; }
			TestTrue(TEXT("acquisition alone does not place a turret"),S.Turrets.IsEmpty());
			S.Boxes.Reset();
			S.Supplies.Reset();
			S.Mobs={Dummy(EKind::Whale,FVector(800,0,0))};
			S.Input.Hero=FVector(-660,0,95);
			S.Input.Ray=FVector::ForwardVector;
			S.AdvanceTrial(.02f,S.Input);
			if (!TestTrue(TEXT("the trial deploys a real turret"),S.Stats.Deployments==1 && S.Turrets.Num()==1)) { return false; }
			const FVector Anchor=S.Turrets[0].Pos;
			FinishWaveForDraft(S);
			ChooseTrialCard(S,Profile,ETrialChoice::Firepower);
			const bool bAvailable=Seed==710004;
			TestTrue(TEXT("the preferred card never bypasses the page"),
				S.Room==1 && S.Has(EPerk::Pierce)==bAvailable && S.PreferredPick==int32(bAvailable) &&
				S.Stats.Cards[0]==int32(bAvailable?EPerk::Pierce:EPerk::Turret) &&
				S.Turrets.Num()==1 && S.Turrets[0].Pos==Anchor && S.Stats.Deployments==1);
		}
		return true;
	}

	static bool InsideMainVortexEdge(const FSimulation& S,const FInput& Controls,const FParcel& Target)
	{
		const FVector Axis=(Target.Center()-Controls.Origin).GetSafeNormal();
		const float Scale=S.ProjectileScale();
		return S.Visible(Controls.Hero+FVector(0,0,33),Controls.Origin) &&
			S.InWave(Target,Controls.Origin,Axis,SweepRange,Scale);
	}

	// An independent, reactive controller used only by MovementPairs. It reads visible
	// warnings and landed crates, never the pending wave, attack RNG or unshown targets.
	struct FMovementRead
	{
		struct FThreat
		{
			FVector At;
			float Seconds, Radius, Weight;
		};
		int32 Frames=0, Box=INDEX_NONE;
		float LookAtBox=0;
		FVector LastDirection=FVector::ZeroVector;
		bool bEvading=false, bCollecting=false;

		static int32 FindSupply(const FTrialRun& S,const FVector& Hero)
		{
			if (S.HP>=S.MaxHP-4.f && S.Shield>45.f) { return INDEX_NONE; }
			int32 Choice=INDEX_NONE;
			double Best=1300.;
			for (int32 I=0;I<S.Boxes.Num();++I)
			{
				const FBlock& B=S.Boxes[I];
				if (!B.Sealed() || B.Supply==ESupply::None || IsTactical(B.Supply)) { continue; }
				const FVector Delta=B.Center-Hero;
				const double Dist=Delta.Size2D();
				if (Dist>=Best || Dist<148. || !S.Visible(Hero,B.Center-Delta.GetSafeNormal()*78.)) { continue; }
				Choice=I;
				Best=Dist;
			}
			return Choice;
		}

		FVector Plan(FTrialRun& S,const FInput& C,const FVector& Default,const FTrial& Profile,float Dt)
		{
			const bool bDodge=Profile.Movement==EMovementTrial::Dodge || Profile.Movement==EMovementTrial::Both;
			const bool bPickup=Profile.Movement==EMovementTrial::Pickup || Profile.Movement==EMovementTrial::Both;
			if (Frames>0)
			{
				--Frames;
				return bEvading || bCollecting?LastDirection*Profile.Speed*Dt:Default;
			}
			Frames=3; // At most one new movement decision per 133 ms.
			bEvading=bCollecting=false;
			const int32 Found=bPickup?FindSupply(S,C.Hero):INDEX_NONE;
			if (Found!=Box) { Box=Found; LookAtBox=S.Stats.Time+.20f; }
			FVector Intent=Default.GetSafeNormal2D();
			if (S.Boxes.IsValidIndex(Box) && S.Stats.Time>=LookAtBox)
			{
				const FVector To=S.Boxes[Box].Center-C.Hero;
				if (To.SizeSquared2D()<540.*540. || (S.HP<.55f*S.MaxHP && S.Refill>0))
				{
					Intent=To.GetSafeNormal2D();
					bCollecting=true;
				}
			}

			TArray<FThreat,TInlineAllocator<32>> Warnings;
			if (bDodge)
			{
				const FVector Front=C.Ray.GetSafeNormal2D();
				for (const FParcel& P:S.Mobs)
				{
					if (!P.Alive() || !P.IsCharger() || (P.Act!=EAct::Tell && P.Act!=EAct::Lunge)) { continue; }
					if (P.Act==EAct::Tell && P.Span-P.Timer<.16f) { continue; }
					const FVector To=P.Pos-C.Hero;
					if (To.SizeSquared2D()>580.*580. && FVector::DotProduct(To.GetSafeNormal2D(),Front)<.35) { continue; }
					if (!S.Visible(C.Hero,P.Center())) { continue; }
					const float Travel=P.Type==EKind::Runner?.28f:P.Type==EKind::Skater?.42f:P.Type==EKind::Ram?.50f:.49f;
					const float Start=P.Act==EAct::Tell?P.Timer:P.Timer-P.Span;
					for (int32 Segment=P.Type==EKind::Runner?2:0;Segment<=6;++Segment)
					{
						const float Fraction=Segment/6.f;
						const float Time=Start+Travel*Fraction;
						if (Time<=0) { continue; }
						Warnings.Add({FMath::Lerp(P.Origin,P.Target,Fraction),Time,P.ChargeRadius()+24.f,1.4f});
					}
				}
				for (const FFlight& F:S.Flights)
				{
					if (F.Life<=0 || F.Delay>0.f || F.Span-F.Life<.16f || F.PlayerCast()) { continue; }
					if (F.Type==EShot::Drop && FVector::DistSquared2D(F.Landing,C.Hero)<720.*720.)
					{
						Warnings.Add({F.Landing,F.Life,DangerRadius+24.f,4.f});
					}
					else if (F.Type==EShot::Bolt && FVector::DotProduct((F.Pos-C.Hero).GetSafeNormal2D(),Front)>.4 &&
						S.Visible(C.Hero,F.Pos))
					{
						const double SpeedSq=F.Velocity.SizeSquared2D();
						const FVector ToHero(C.Hero.X-F.Pos.X,C.Hero.Y-F.Pos.Y,0);
						const double T=FVector::DotProduct(ToHero,F.Velocity)/FMath::Max(1.,SpeedSq);
						if (T>0 && T<.7) { Warnings.Add({F.Pos+F.Velocity*T,float(T),88.f,2.f}); }
					}
				}
			}
			auto Risk=[&](const FVector& Dir)
			{
				float Value=0;
				for (const FThreat& W:Warnings)
				{
					const FVector Expected=C.Hero+Dir*(Profile.Speed*W.Seconds);
					const float Gap=float(FVector::Dist2D(Expected,W.At));
					if (Gap<W.Radius) { Value+=W.Weight*(1.15f-Gap/W.Radius); }
				}
				return Value;
			};
			LastDirection=Intent;
			if (!Warnings.IsEmpty() && Risk(Intent)>0)
			{
				float Best=Risk(Intent);
				for (int32 I=0;I<12;++I)
				{
					const FVector Dir=FRotator(0,I*30.f,0).Vector();
					if (!S.Passable(C.Hero+Dir*(.18f*Profile.Speed),43,S.Boxes) ||
						!S.Passable(C.Hero+Dir*(.44f*Profile.Speed),43,S.Boxes)) { continue; }
					const float Cost=Risk(Dir)+.16f*float(1.-FVector::DotProduct(Dir,Intent));
					if (Cost>=Best) { continue; }
					Best=Cost;
					LastDirection=Dir;
					bEvading=true;
				}
			}
			if (bEvading) { ++S.DodgeMoves; }
			else if (bCollecting) { ++S.PickupMoves; }
			return bEvading || bCollecting?LastDirection*Profile.Speed*Dt:Default;
		}

		bool TrySupplyShot(const FTrialRun& S,FInput& C,double TargetDistance) const
		{
			if (bEvading || bCollecting || S.Stats.Time<LookAtBox || !S.Boxes.IsValidIndex(Box) ||
				!S.Boxes[Box].Sealed() || S.Boxes[Box].Supply==ESupply::None || IsTactical(S.Boxes[Box].Supply) || S.Refill>0 ||
				S.Count()==0 || S.Wait>0.f || S.InTransit() || (TargetDistance<400 && S.HP>S.MaxHP*.4f)) { return false; }
			const FVector At=S.Boxes[Box].Center;
			const FVector Ray=(At-C.View).GetSafeNormal();
			const FVector From=At-C.Origin;
			if (FVector::DotProduct(Ray,C.Ray)<.42 || (S.Current==ETool::Tide && From.Size()>SweepRange) ||
				!S.ViewVisible(C.View,At-Ray*78.) || !S.Visible(C.Origin,At-From.GetSafeNormal()*78.)) { return false; }
			C.Ray=Ray;
			C.bFire=true;
			return true;
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftMovementRead,"PixelShift.Pressure.MovementDecisions",Flags)
	bool FShiftMovementRead::RunTest(const FString&)
	{
		FTrialRun S;
		S.Start(9901,ETool::Falcon);
		S.Boxes.Reset();
		S.Mobs.Reset();
		FInput C;
		C.Hero=FVector(0,0,92);
		C.View=FVector(-235,0,164);
		C.Origin=FVector(78,0,128);
		FTrial Profile={TEXT("dodge"),ETool::Falcon,false,263,39};
		Profile.Movement=EMovementTrial::Dodge;
		constexpr float Dt=1.f/30.f;
		const FVector Step=FVector::ForwardVector*(Profile.Speed*Dt);
		FFlight& F=S.Flights.AddDefaulted_GetRef();
		F.Type=EShot::Drop;
		F.Span=F.Life=1.3f;
		F.Landing=FVector(195,0,4);
		FMovementRead Read;
		TestTrue(TEXT("a fresh warning is not read instantly"),Read.Plan(S,C,Step,Profile,Dt).Equals(Step) && !S.DodgeMoves);
		F.Life=.9f;
		Read=FMovementRead();
		const FVector Escape=Read.Plan(S,C,Step,Profile,Dt);
		TestTrue(TEXT("a visible landing in the running lane changes course within the speed cap"),
			Escape.X<Step.X && Escape.Size()<=Step.Size()+.0001 && S.DodgeMoves==1);
		S.Flights.Reset();
		Profile.Movement=EMovementTrial::Pickup;
		S.HP=60;
		S.Supplies.AddDefaulted_GetRef().Landing=FVector(0,420,43);
		TestEqual(TEXT("a parachute is not a reachable crate"),FMovementRead::FindSupply(S,C.Hero),INDEX_NONE);
		S.Boxes.Add({FVector(0,-200,43),FVector(48,48,43),1.f,false,ESupply::Pulse});
		TestEqual(TEXT("a shot-only crate is not a walking pickup"),FMovementRead::FindSupply(S,C.Hero),INDEX_NONE);
		S.Boxes.Reset();
		S.Boxes.Add({FVector(0,420,43),FVector(48,48,43),1.f,false,ESupply::Health});
		Read=FMovementRead();
		TestTrue(TEXT("a newly noticed crate cannot redirect a player instantly"),Read.Plan(S,C,Step,Profile,Dt).Equals(Step));
		S.Stats.Time+=.3f;
		Read.Frames=0;
		TestTrue(TEXT("a landed crate attracts the pickup policy"),Read.Plan(S,C,Step,Profile,Dt).Y>0 && S.PickupMoves==1);
		S.Boxes.Add({FVector(0,215,128),FVector(80,35,128),-1.f});
		TestEqual(TEXT("the same crate behind cover is ineligible"),FMovementRead::FindSupply(S,C.Hero),INDEX_NONE);
		return true;
	}

	static FTrialRun Trial(int32 Seed,const FTrial& Profile)
	{
		FTrialRun S;
		S.Start(Seed,Profile.Initial);
		S.PlannedOpening=OpeningId(Seed,Profile.OpeningSlot);
		if (Profile.PreferredRound!=INDEX_NONE) { S.PreferredFrom=Profile.PreferFrom+1; }
		S.bDisableSupplies=Profile.bNoSupplies;
		FInput C=S.Input;
		float T=0;
		float Side=1;
		FRandomStream Error(Seed+67);
		const float Phase=Error.FRandRange(-3,3);
		int32 Last=0;
		float TargetDelay=.32f;
		FMovementRead Advice;
		constexpr float Dt=1.f/30.f;
		while (!S.WonOrLost() && T<1800.f)
		{
			T+=Dt;
			if (S.State==EState::Choice)
			{
				if (S.FirstWaveDraft())
				{
					if (S.ChooseForTrial(Profile.OpeningSlot) && Profile.bBuildRoute && Profile.TargetPerk!=INDEX_NONE &&
						S.Stats.OpeningCard==Profile.TargetPerk)
					{
						S.PerkOfferedRoom=S.PerkAcquiredRoom=1;
					}
				}
				else if (S.StarterPage()) { ChooseTrialBuild(S,Profile); }
				else
				{
					S.bRequest=S.CanRequest() && (Profile.bExpress || (Profile.Dispatch>0 && S.Room==1));
					const ETrialChoice Next=Profile.FirstChoice==ETrialChoice::Effect ?
						ETrialChoice::Firepower : ETrialChoice::Effect;
					const ETrialChoice Preference=S.Room==0?Profile.FirstChoice:(S.Room%3==1?Next:ETrialChoice::Defense);
					ChooseTrialCard(S,Profile,Preference);
				}
				C=S.Input;
				Advice=FMovementRead();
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
			bool bEarlyShot=false, bSupplyShot=false;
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
				FVector Step=(Direction*Want+Across*Side*.79f).GetClampedToMaxSize(1.f)*Profile.Speed*Dt;
				if (Profile.Movement!=EMovementTrial::Baseline) { Step=Advice.Plan(S,C,Step,Profile,Dt); }
				if (S.Passable(C.Hero+Step,43,S.Boxes)) { C.Hero+=Step; }
				else
				{
					if (S.Passable(C.Hero+FVector(Step.X,0,0),43,S.Boxes)) { C.Hero.X+=Step.X; }
					if (S.Passable(C.Hero+FVector(0,Step.Y,0),43,S.Boxes)) { C.Hero.Y+=Step.Y; }
					Side*=-1;
				}
				C.HeroYaw=Direction.Rotation().Yaw;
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
				if (Profile.Movement==EMovementTrial::Pickup || Profile.Movement==EMovementTrial::Both)
				{
					bSupplyShot=Advice.TrySupplyShot(S,C,D);
				}
				if (Profile.bSingleCoin && S.Current==ETool::Gemini && S.Count()==S.Capacity()-1)
				{
					// This route reloads after each coin to exercise a slower cadence.
					S.Reload();
				}
			}
			const int32 Before=S.Stats.VortexShots;
			const int32 FiredBefore=S.Stats.Fired[int32(S.Current)];
			S.AdvanceTrial(Dt,C);
			if (bSupplyShot && S.Stats.Fired[int32(S.Current)]>FiredBefore) { ++S.PickupShots; }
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
				Sim.PlannedOpening,M.OpeningCard,bWon,Sim.Room+1,M.Time,Sim.HP,M.Hurt,M.Damage,
				Sim.FirstHitTime,Sim.FirstKillTime);
			for (int32 Room=0;Room<5;++Room) { Table+=FString::Printf(TEXT(",%.2f"),M.Seconds[Room]); }
			for (const auto& Room:Sim.EarlyRooms) { Table+=FString::Printf(TEXT(",%d"),Room.Hurt); }
			for (const auto& Room:Sim.EarlyRooms) { Table+=FString::Printf(TEXT(",%.1f"),Room.Taken); }
			Table+=FString::Printf(TEXT(",%d,%d,%d,%d,%d,%.6f,%d,%.1f,%d,%.1f,%d,%.3f,%.3f,%.3f,%d"),
				M.Stalls,M.VortexShots,M.VortexHits,M.VortexHits-M.VortexTicks,MainHits,HitsPerMainVortex,M.BossKills,
				M.BossDamage,M.BossCoreHits,M.BossCoreDamage,M.GuidedCores,Sim.FirstFireTime,Sim.FirstFireDistance,
				Sim.FirstFireOriginDistance,Sim.EarlyShots);
			Table+=PerkEffectFields(Sim);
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
				const int32 Opening=OpeningId(Seed,Slot);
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
				Profile.BuildSlot=2; // A shared turret leaves all four target choices unowned.
				Profile.FirstChoice=ETrialChoice::Firepower;
				Profile.OpeningSlot=Index%3;
				const int32 Opening=OpeningId(Seed,Profile.OpeningSlot);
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
							PickedAtClear(Sim,Sim.PerkAcquiredRoom,Route.Target))));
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
					Table+=PerkEffectFields(Sim);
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftBuildRoutes,"PixelShift.Balance.BuildRoutes",Flags)
	bool FShiftBuildRoutes::RunTest(const FString&)
	{
		FString Table=TEXT("strategy,seed,weapon,opening,opening_taken,first_card,target_perk,first_offered_room,acquired_room,acquired,rank,target_hits,target_damage,won,lost,timed_out,zone,failed_room,seconds,hp,kills,boss_kills,damage,slow_hits,arc_hits,arc_damage");
		Table+=PerkEffectHeaders;
		struct FBuild { const TCHAR* Name; int32 Perk; };
		const FBuild Builds[]={{TEXT("baseline"),INDEX_NONE},{TEXT("swarm"),int32(EPerk::Drone)},
			{TEXT("lightning"),int32(EPerk::Arc)},{TEXT("engineer"),int32(EPerk::Turret)}};
		int32 Rows=0;
		for (int32 I=0;I<48;++I) for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			const int32 Seed=SharedTrialSeed(I);
			FTrial Profile={Builds[0].Name,ToolId,false,263,39};
			Profile.OpeningSlot=I%3;
			Profile.bBuildRoute=true;
			const FTrialRun Base=Trial(Seed,Profile);
			for (const FBuild& Build:Builds)
			{
				Profile.Name=Build.Name;
				Profile.TargetPerk=Build.Perk;
				const bool bBase=Build.Perk==INDEX_NONE;
				const FTrialRun S=bBase?Base:Trial(Seed,Profile);
				const auto& M=S.Stats;
				const bool bLightning=Build.Perk==int32(EPerk::Arc), bDrone=Build.Perk==int32(EPerk::Drone);
				const int32 Rank=bBase?0:S.Rank(EPerk(Build.Perk));
				const int32 Hits=bBase?0:bLightning?M.ArcHits:bDrone?M.DroneHits:M.TurretHits;
				const float Damage=bBase?0.f:bLightning?M.ArcDamage:bDrone?M.DroneDamage:M.TurretDamage;
				const bool bLost=S.State==EState::Defeat;
				TestTrue(TEXT("matched before any build choice"),M.OpeningCard==Base.Stats.OpeningCard &&
					M.IntroTime==Base.Stats.IntroTime && M.BuildTime==Base.Stats.BuildTime && S.PlannedOpening==Base.PlannedOpening);
				TestTrue(TEXT("only acquired, naturally offered ranks deal damage"),(Rank>0)==(S.PerkAcquiredRoom>0) &&
					(Rank==0 || (S.PerkOfferedRoom==S.PerkAcquiredRoom && Rank<=RankLimit(Build.Perk) &&
						(M.BuildCard==Build.Perk || (M.BuildCard==INDEX_NONE && M.OpeningCard==Build.Perk)) &&
						S.PerkAcquiredRoom==1)) &&
					(Hits>0)==(Damage>0.f) && (Rank>0 || !Hits) && Damage<=M.Damage+1.f);
				TestTrue(TEXT("the run stays identical until it actually acquires the preferred card"),
					Rank>0 || (S.State==Base.State && S.Room==Base.Room && M.Time==Base.Stats.Time && M.Damage==Base.Stats.Damage));
				TestTrue(TEXT("build routes finish and balance damage"),S.WonOrLost() && DamageLedgerMatches(S));
				Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.6f"),
					Build.Name,Seed,int32(ToolId),S.PlannedOpening,M.OpeningCard,M.Cards[0],Build.Perk,
					S.PerkOfferedRoom,S.PerkAcquiredRoom,Rank>0,Rank,Hits,Damage);
				Table+=FString::Printf(TEXT(",%d,%d,%d,%d,%d,%.3f,%.6f,%d,%d,%.6f,%d,%d,%.6f"),
					S.State==EState::Victory,bLost,!S.WonOrLost(),S.Room+1,bLost?S.Room+1:0,M.Time,S.HP,M.Kills,
					M.BossKills,M.Damage,M.SlowHits,M.ArcHits,M.ArcDamage);
				Table+=PerkEffectFields(S);
				++Rows;
			}
		}
		TestEqual(TEXT("48 seeds by three weapons by four build policies"),Rows,576);
		const FString Directory=FPaths::ProjectSavedDir()/TEXT("PixelShift");
		IFileManager::Get().MakeDirectory(*Directory,true);
		TestTrue(TEXT("build routes saved"),FFileHelper::SaveStringToFile(Table,*(Directory/TEXT("BuildRoutes.csv")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSupplyPairs,"PixelShift.Balance.SupplyPairs",Flags)
	bool FShiftSupplyPairs::RunTest(const FString&)
	{
		FString Table=TEXT("strategy,seed,weapon,opening,opening_taken,won,lost,timed_out,zone,failed_room,seconds,hp,shield,kills,boss_kills,damage,damage_taken,hurt,hurt1,hurt2,hurt3,taken_damage1,taken_damage2,taken_damage3");
		Table+=PerkEffectHeaders;
		int32 Rows=0;
		for (int32 I=0;I<48;++I) for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			const int32 Seed=SharedTrialSeed(I);
			FTrial Profile={TEXT("natural"),ToolId,false,263,39};
			Profile.OpeningSlot=I%3;
			const FTrialRun Natural=Trial(Seed,Profile);
			Profile.bNoSupplies=true;
			const FTrialRun Control=Trial(Seed,Profile);
			TestTrue(TEXT("the no-supply control never receives a case"),Control.Stats.SupplyDrops==0 &&
				Control.Stats.SupplyTaken==0 && Control.Stats.SupplyHeal==0 && Control.Stats.SupplyShield==0);
			TestTrue(TEXT("a run without a natural delivery cannot drift from its control"),
				Natural.Stats.SupplyDrops || (Natural.Room==Control.Room && Natural.Stats.Time==Control.Stats.Time &&
					Natural.HP==Control.HP && Natural.Stats.Damage==Control.Stats.Damage));
			for (const FTrialRun* Run:{&Natural,&Control})
			{
				const auto& S=*Run;
				const auto& M=S.Stats;
				const bool bLost=S.State==EState::Defeat;
				TestTrue(TEXT("paired delivery run finishes and balances damage"),S.WonOrLost() && DamageLedgerMatches(S));
				Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.6f,%.6f,%d,%d,%.6f,%.3f,%d"),
					S.bDisableSupplies?TEXT("no_supply"):TEXT("natural"),Seed,int32(ToolId),S.PlannedOpening,M.OpeningCard,
					S.State==EState::Victory,bLost,!S.WonOrLost(),S.Room+1,bLost?S.Room+1:0,M.Time,S.HP,S.Shield,M.Kills,
					M.BossKills,M.Damage,M.DamageTaken,M.Hurt);
				for (const auto& Room:S.EarlyRooms) { Table+=FString::Printf(TEXT(",%d"),Room.Hurt); }
				for (const auto& Room:S.EarlyRooms) { Table+=FString::Printf(TEXT(",%.1f"),Room.Taken); }
				Table+=PerkEffectFields(S);
				++Rows;
			}
		}
		TestEqual(TEXT("48 seeds by three weapons by two supply policies"),Rows,288);
		const FString Directory=FPaths::ProjectSavedDir()/TEXT("PixelShift");
		IFileManager::Get().MakeDirectory(*Directory,true);
		TestTrue(TEXT("supply pairs saved"),FFileHelper::SaveStringToFile(Table,*(Directory/TEXT("SupplyPairs.csv")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftMovementPairs,"PixelShift.Balance.MovementPairs",Flags)
	bool FShiftMovementPairs::RunTest(const FString&)
	{
		FString Table=TEXT("strategy,seed,weapon,planned_opening,opening,build,won,lost,timed_out,zone,failed_room,seconds,hp,shield,kills,boss_kills,damage,damage_taken,hurt,port1,port2,port3,hurt1,hurt2,hurt3,taken_damage1,taken_damage2,taken_damage3,intro_hurt,rest_hurt,wave2_hurt,intro_damage,rest_damage,wave2_damage,intro_time,build_time,runner_damage1,bee_damage1,skater_damage1,runner_damage2,bee_damage2,skater_damage2,whale_damage2,fork_damage2,supply_drops,supply_landed,supply_taken,supply_heal,supply_shield,dodge_moves,pickup_moves,pickup_shots,group_charges,stalls,peak_live,spawned,wave_budget\n");
		const TCHAR* Names[]={TEXT("baseline"),TEXT("dodge"),TEXT("pickup"),TEXT("both")};
		constexpr int32 Builds[]={int32(EPerk::Drone),int32(EPerk::Arc),int32(EPerk::Turret)};
		static_assert(UE_ARRAY_COUNT(Names)==int32(EMovementTrial::Both)+1);
		int32 Rows=0;
		for (int32 I=0;I<48;++I) for (const ETool ToolId:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			const int32 Seed=SharedTrialSeed(I);
			const int32 Starter=Builds[uint32(Seed)%UE_ARRAY_COUNT(Builds)];
			for (int32 Path=0;Path<UE_ARRAY_COUNT(Names);++Path)
			{
				FTrial Profile={Names[Path],ToolId,false,263,39};
				Profile.OpeningSlot=I%3;
				Profile.Movement=EMovementTrial(Path);
				const FTrialRun S=Trial(Seed,Profile);
				const auto& M=S.Stats;
				const bool bLost=S.State==EState::Defeat;
				const bool bDodge=Profile.Movement==EMovementTrial::Dodge || Profile.Movement==EMovementTrial::Both;
				const bool bPickup=Profile.Movement==EMovementTrial::Pickup || Profile.Movement==EMovementTrial::Both;
				TestTrue(TEXT("matched plans survive an early defeat without inventing acquisitions"),
					S.PlannedOpening==OpeningId(Seed,I%3) &&
					(M.OpeningCard==INDEX_NONE || M.OpeningCard==S.PlannedOpening) &&
					(M.BuildCard==INDEX_NONE || (M.OpeningCard==S.PlannedOpening && M.BuildCard==Starter)));
				TestTrue(TEXT("controllers use only their declared interventions"),
					(bDodge || !S.DodgeMoves) && (bPickup || (!S.PickupMoves && !S.PickupShots)) &&
					(M.SupplyLanded || (!S.PickupMoves && !S.PickupShots)) && S.PickupShots<=M.Fired[int32(ToolId)]);
				TestTrue(TEXT("movement run finishes and reconciles damage"),S.WonOrLost() && DamageLedgerMatches(S));
				Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%.6f,%.6f,%d,%d,%.6f,%.3f,%d"),
					Profile.Name,Seed,int32(ToolId),S.PlannedOpening,M.OpeningCard,M.BuildCard,S.State==EState::Victory,
					bLost,!S.WonOrLost(),S.Room+1,bLost?S.Room+1:0,M.Time,S.HP,S.Shield,M.Kills,M.BossKills,M.Damage,
					M.DamageTaken,M.Hurt);
				for (int32 R=0;R<3;++R) { Table+=FString::Printf(TEXT(",%.3f"),M.Seconds[R]); }
				for (const auto& R:S.EarlyRooms) { Table+=FString::Printf(TEXT(",%d"),R.Hurt); }
				for (const auto& R:S.EarlyRooms) { Table+=FString::Printf(TEXT(",%.2f"),R.Taken); }
				for (int32 Hits:M.OpeningHurt) { Table+=FString::Printf(TEXT(",%d"),Hits); }
				for (float Taken:M.OpeningDamage) { Table+=FString::Printf(TEXT(",%.2f"),Taken); }
				Table+=FString::Printf(TEXT(",%.3f,%.3f"),M.IntroTime,M.BuildTime);
				for (const auto& R:M.EarlySources)
				{
					Table+=FString::Printf(TEXT(",%.2f,%.2f,%.2f"),R[int32(EKind::Runner)],R[int32(EKind::Bee)],R[int32(EKind::Skater)]);
				}
				Table+=FString::Printf(TEXT(",%.2f,%.2f,%d,%d,%d,%.3f,%.3f,%d,%d,%d,%d,%d,%d,%d,%d\n"),
					M.EarlySources[1][int32(EKind::Whale)],M.EarlySources[1][int32(EKind::Fork)],M.SupplyDrops,
					M.SupplyLanded,M.SupplyTaken,M.SupplyHeal,M.SupplyShield,S.DodgeMoves,S.PickupMoves,S.PickupShots,
					M.GroupCharges,M.Stalls,M.PeakLive,M.Spawned,M.WaveBudget);
				++Rows;
			}
		}
		TestEqual(TEXT("48 seeds by three weapons by four movement policies"),Rows,576);
		const FString Directory=FPaths::ProjectSavedDir()/TEXT("PixelShift");
		IFileManager::Get().MakeDirectory(*Directory,true);
		TestTrue(TEXT("movement pairs saved"),FFileHelper::SaveStringToFile(Table,*(Directory/TEXT("MovementPairs.csv")),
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
					Profile.BuildSlot=1; // Automated companions could steal the red-bee challenge.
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
			// Keep the historical table names and pair keys. requested_special is a
			// preference for a real card, never a free grant or a guaranteed offer.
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
				Profile.PreferFrom=bLineup?1:0;
				int32 BaseWins=0,PreferredWins=0,Picks=0,Triggered=0;
				for (int32 I=0;I<(bLineup?288:48);++I)
				{
					const int32 Seed=bLineup?710001+37*(I%96):(I<12?16237+101*I:510109+293*(I-12));
					Profile.OpeningSlot=bLineup?I/96:I%3;
					if (bLineup) { Profile.FirstChoice=ETrialChoice((I%96)%3); }
					const int32 Id=int32(I%2?EPerk::Bounce:EPerk::Pierce);
					Profile.PreferredRound=INDEX_NONE;
					const auto Base=Trial(Seed,Profile);
					Profile.PreferredRound=Id;
					const auto Preferred=Trial(Seed,Profile);
					++Pairs;
					BaseWins+=Base.State==EState::Victory;
					PreferredWins+=Preferred.State==EState::Victory;
					Picks+=Preferred.PreferredPick>0;
					Triggered+=Preferred.PreferredHits();
					TestEqual(TEXT("paired opening is identical"),Base.Stats.Seconds[0],Preferred.Stats.Seconds[0]);
					TestEqual(TEXT("both runs take the same first-wave upgrade"),TrialCard(Base,0),TrialCard(Preferred,0));
					if (TrialCard(Base,0)!=INDEX_NONE)
					{
						TestEqual(TEXT("the live seed and selected slot determine the opening"),TrialCard(Base,0),
							OpeningId(Seed,Profile.OpeningSlot));
					}
					TestTrue(TEXT("only the preferred route requests the card"),
						!Base.PreferredFrom && !Base.PreferredPick && Preferred.PreferredFrom==Profile.PreferFrom+1);
					if (bLineup)
					{
						TestEqual(TEXT("same second station before the preference starts"),Base.Stats.Seconds[1],Preferred.Stats.Seconds[1]);
						TestEqual(TEXT("same first room-clear choice"),TrialCard(Base,1),TrialCard(Preferred,1));
					}
					if (Preferred.PreferredPick)
					{
						const int32 Pick=Preferred.PreferredPick;
						TestTrue(TEXT("the recorded choice is a real common card acquired on a legal page"),
							Pick>=Preferred.PreferredFrom && Pick<=CampaignRooms && PickedAtClear(Preferred,Pick,Id) &&
							Preferred.Has(EPerk(Id)) && Preferred.PreferredHits()>=0);
					}
					else
					{
						TestTrue(TEXT("until the preferred card is bought the pair remains identical"),
							Preferred.State==Base.State && Preferred.Room==Base.Room && Preferred.HP==Base.HP &&
							Preferred.Stats.Time==Base.Stats.Time && Preferred.Stats.Damage==Base.Stats.Damage &&
							Preferred.Owned==Base.Owned && Preferred.PreferredHits()==0);
					}
					auto Record=[&](const FTrialRun& Sim,int32 Requested)
					{
						const auto& M=Sim.Stats;
						const bool bWin=Sim.State==EState::Victory, bLost=Sim.State==EState::Defeat;
						TestTrue(TEXT("preference trial concluded"),bWin || bLost);
						TestTrue(TEXT("preference trial damage and rank ledger"),DamageLedgerMatches(Sim));
						TestTrue(TEXT("direct effects only record damage when they connect"),
							(M.SecondaryHits>0)==(M.SecondaryDamage>0) && M.SecondaryDamage<=M.Damage);
						TestTrue(TEXT("live secondary hits are attributed to split shots"),
							Sim.Has(EPerk::SplitShot) || (M.SecondaryHits==0 && M.SecondaryDamage==0));
						Results+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.3f,%.6f,%d,%d,%d,%.1f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%d"),
							Profile.Name,Sim.Seed,bWin,bLost,Sim.Room+1,M.Time,Sim.HP,M.Hurt,M.Kills,M.Score,M.Damage,
							M.Seconds[0],M.Seconds[1],M.Seconds[2],M.Seconds[3],M.Fired[0],M.Fired[1],M.Fired[2],M.Hits[1],M.Criticals,
							Requested,TrialCard(Sim,1),TrialCard(Sim,2),TrialCard(Sim,3));
						Results+=DirectTrialFields(Sim);
					};
					Record(Base,INDEX_NONE);
					Record(Preferred,Id);
				}
				AddInfo(FString::Printf(TEXT("Preference %s: %d base wins, %d preferred wins, %d purchases, %d subsequent hits"),
					Profile.Name,BaseWins,PreferredWins,Picks,Triggered));
			}
			TestEqual(TEXT("paired seeds and strategies"),Pairs,bLineup?1152:240);
			const FString Output=FPaths::ProjectSavedDir()/TEXT("PixelShift");
			IFileManager::Get().MakeDirectory(*Output,true);
			const FString File=Output/(bLineup?TEXT("Lineup.csv"):TEXT("SpecialTrials.csv"));
			TestTrue(TEXT("preference trials saved"),FFileHelper::SaveStringToFile(Results,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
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
		int32 OpeningEffects[5]={};
		int32 OpeningCounts[CardCount]={};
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
				const int32 Effects[]={M.SplitFlights,M.HeavyFlights,M.SeekingTurns,M.PierceHits,M.BounceHits};
				const int32 Opening=TrialCard(Sim,0);
				if (Opening!=INDEX_NONE)
				{
					if (!TestTrue(TEXT("a trial must take the real planned opening"),
						Opening==Sim.PlannedOpening && IsOrdinaryCard(Opening) && Sim.Has(EPerk(Opening)))) { return false; }
					++OpeningCounts[Opening];
					if (IsProjectileCard(Opening))
					{
						const int32 Index=Opening-int32(EPerk::SplitShot);
						OpeningEffects[Index]+=Effects[Index];
					}
				}
				const int32 Fired=M.Fired[0]+M.Fired[1]+M.Fired[2];
				TestTrue(TEXT("projectile counters respect actual firing"),
					M.SplitFlights<=Sim.SplitCount()*Fired && M.HeavyFlights<=Fired+M.SplitFlights &&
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
		int32 TotalOpenings=0;
		for (int32 Id=0;Id<CardCount;++Id)
		{
			if (!OpeningCounts[Id]) { continue; }
			TotalOpenings+=OpeningCounts[Id];
			AddInfo(FString::Printf(TEXT("Opening %d taken in %d runs"),Id,OpeningCounts[Id]));
			if (IsProjectileCard(Id))
			{
				const int32 Effects=OpeningEffects[Id-int32(EPerk::SplitShot)];
				AddInfo(FString::Printf(TEXT("Opening %d: %d live effects"),Id,Effects));
				if (Id==int32(EPerk::SplitShot) || Id==int32(EPerk::HeavyShot))
				{
					TestTrue(TEXT("selected split and heavy openings produce visible shots"),Effects>0);
				}
			}
		}
		TestTrue(TEXT("trials reached the random opening draft"),TotalOpenings>0);
		if (OpeningCounts[int32(EPerk::SeekingShot)]+OpeningCounts[int32(EPerk::Pierce)]+OpeningCounts[int32(EPerk::Bounce)]>0)
		{
			TestTrue(TEXT("selected tracking or chain openings produce contacts or turns"),
				OpeningEffects[2]+OpeningEffects[3]+OpeningEffects[4]>0);
		}
		return true;
	}
}
#endif
