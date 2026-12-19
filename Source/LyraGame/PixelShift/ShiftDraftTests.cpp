#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftDraftTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// Skip enemy combat, but always let the encounter deal and open the page.
	static bool OpenPage(FSimulation& S)
	{
		if (S.State==EState::Between)
		{
			S.Delay=0;
			S.Tick(.02f,S.Input);
		}
		if (S.State!=EState::Fight) { return false; }
		if (S.Room!=0 || S.Wave!=0 || S.Stats.OpeningCard!=INDEX_NONE) { S.Pending.Reset(); }
		S.Mobs.Reset();
		S.Tick(.02f,S.Input);
		if (S.State!=EState::Cleared || S.CanReroll() || S.Reroll()) { return false; }
		S.Delay=0;
		S.Tick(.02f,S.Input);
		return S.State==EState::Choice && S.Rerolls==0 && S.Tickets==1 && S.CanReroll() && S.RerollCost()==0;
	}

	static uint32 Mask(const FSimulation& S)
	{
		uint32 Cards=0;
		for (int32 Id:S.Offer)
		{
			if (Id<0 || Id>=CardCount || (Cards&(1u<<Id)) || !S.DraftWeight(EPerk(Id))) { return 0; }
			Cards|=1u<<Id;
		}
		return Cards;
	}

	static bool Redraw(FSimulation& S,float Price)
	{
		const uint32 Before=Mask(S);
		const int32 Count=S.Rerolls;
		const float Health=S.HP;
		if (!Before || !S.CanReroll() || S.RerollCost()!=Price || !S.Reroll()) { return false; }
		const uint32 After=Mask(S);
		return After && !(Before&After) && S.State==EState::Choice && !S.Tickets &&
			S.Rerolls==Count+1 && S.HP==Health-Price;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDraftPayment,"PixelShift.Rules.DraftPayment",Flags)
	bool FDraftPayment::RunTest(const FString&)
	{
		FSimulation Page;
		Page.Start(277,ETool::Falcon);
		if (!TestTrue(TEXT("the first break opens a free page"),OpenPage(Page))) { return false; }
		for (EState State:{EState::Lobby,EState::Fight,EState::Between,EState::Cleared,EState::Victory,EState::Defeat})
		{
			FSimulation S=Page;
			S.State=State;
			TestTrue(TEXT("no free or paid redraw outside selection"),!S.CanReroll() && !S.Reroll() && S.Tickets==1);
			S.Tickets=0;
			TestTrue(TEXT("an inactive menu cannot charge health"),!S.CanReroll() && !S.Reroll() && S.HP==Page.HP);
		}
		for (float Health:{.75f,1.f,1.125f,9.75f,10.f,10.75f,11.f,11.25f,21.f,31.625f})
		{
			FSimulation S=Page;
			S.HP=Health;
			S.Owned={int32(EPerk::Thorns),int32(EPerk::Leech)};
			S.Shield=37.5f;
			S.Protection=.75f;
			S.bBarrierReady=true;
			S.Stats.Hurt=3;
			S.Stats.DamageTaken=13.25f;
			S.Events.Reset();
			if (!TestTrue(TEXT("even sub-one health keeps the free redraw"),Redraw(S,0))) { return false; }
			while (S.HP>1)
			{
				const float Price=FMath::Min(10.f,S.HP-1.f);
				if (!TestTrue(TEXT("preview and debit agree down to the fractional final payment"),Redraw(S,Price))) { return false; }
			}
			const int32 Count=S.Rerolls;
			const uint32 Cards=Mask(S);
			const int32 Events=S.Events.Num();
			TestTrue(TEXT("at the floor retries change neither payment nor draft"),!S.CanReroll() && !S.Reroll() && S.RerollCost()==0 &&
				S.HP==FMath::Min(Health,1.f) && S.Rerolls==Count && !S.Tickets && Cards==Mask(S) && S.Events.Num()==Events);
			TestTrue(TEXT("a payment is not a hit, a heal or a guard"),S.MaxHP==Page.MaxHP && S.Shield==37.5f &&
				S.bBarrierReady && S.Protection==.75f && S.Stats.Hurt==3 && S.Stats.DamageTaken==13.25f &&
				!S.Stats.BlockedHits && S.Stats.Damage==0 && S.Stats.Time==Page.Stats.Time && S.Pending==Page.Pending);
			for (const FFeedback& Event:S.Events)
			{
				TestTrue(TEXT("no hurt, guard or reflected attack cues"),Event.What==EPulse::Sort);
			}
			TestTrue(TEXT("the final affordable page can still be picked once"),S.Choose(0) && !S.Choose(0));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDraftAllowance,"PixelShift.Rules.DraftAllowance",Flags)
	bool FDraftAllowance::RunTest(const FString&)
	{
		for (int32 Spent=0;Spent<=2;++Spent)
		{
			FSimulation S;
			S.Start(135+Spent,ETool::Tide);
			if (!TestTrue(TEXT("first break has a fresh allowance"),OpenPage(S) && S.FirstWaveDraft())) { return false; }
			for (int32 I=0;I<Spent;++I)
			{
				if (!TestTrue(TEXT("opening page allows a paid repeat"),Redraw(S,I?10.f:0.f))) { return false; }
			}
			if (!TestTrue(TEXT("neither unspent nor spent rolls carry to the starter page"),
				S.Choose(0) && OpenPage(S) && S.BuildDraft() && S.StarterPage())) { return false; }
			if (!TestTrue(TEXT("starter restriction ends on redraw and stays off"),
				Redraw(S,0) && S.BuildDraft() && !S.StarterPage() && Redraw(S,10) && !S.StarterPage())) { return false; }
			int32 Slot=0;
			while (Slot<3 && (S.Offer[Slot]==int32(EPerk::Arc) || S.Offer[Slot]==int32(EPerk::Turret) ||
				S.Offer[Slot]==int32(EPerk::Drone))) { ++Slot; }
			if (!TestTrue(TEXT("a non-starter is offered after redraw"),Slot<3)) { return false; }
			const int32 Pick=S.Offer[Slot];
			if (!TestTrue(TEXT("record the actual choice without creating a build rank"),S.Choose(Slot) &&
				S.Stats.BuildCard==Pick && !S.BuildRank() && !S.Stats.BuildRank && S.Has(EPerk(Pick)))) { return false; }
			S.Delay=0;
			S.Tick(.02f,S.Input);
			if (!TestTrue(TEXT("the rerolled choice still starts wave two"),S.State==EState::Fight && S.Wave==1)) { return false; }
			FSimulation Ordinary=S;
			Ordinary.Stats.BuildCard=INDEX_NONE;
			if (!TestTrue(TEXT("the room clear has its own free roll"),OpenPage(S) && S.CanRequest())) { return false; }
			if (!TestTrue(TEXT("a non-starter gets the ordinary deal without a guaranteed duplicate"),
				OpenPage(Ordinary) && Mask(S)==Mask(Ordinary))) { return false; }
			S.bRequest=true;
			const float HP=S.HP;
			if (!TestTrue(TEXT("free and paid redraws preserve the selected challenge"),
				Redraw(S,0) && Redraw(S,10) && S.bRequest && S.HP==HP-10)) { return false; }
			TestTrue(TEXT("challenge is committed on the actual choice"),S.Choose(1) && S.bExpress && !S.bRequest);
		}
		return true;
	}

	static int32 Pulses(const FSimulation& S,EPulse Pulse)
	{
		int32 Count=0;
		for (const FFeedback& Event:S.Events) { Count+=Event.What==Pulse; }
		return Count;
	}

	static int32 RankCount(const FSimulation& S)
	{
		int32 Total=0;
		for (int32 Id:S.Owned) { Total+=S.Rank(EPerk(Id)); }
		return Total;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossDraftPayment,"PixelShift.Rules.BossDraftPayment",Flags)
	bool FBossDraftPayment::RunTest(const FString&)
	{
		for (int32 Room:{4,9,14})
		{
			const bool bFinal=Room==CampaignRooms-1;
			FSimulation S;
			S.Start(170+Room,ETool::Gemini);
			S.Owned={int32(EPerk::Repair),int32(EPerk::Foam)};
			S.bRequest=true; // Finish an existing challenge, then request the next one on page one.
			S.Enter(Room);
			S.HP=41.25f;
			S.Shield=7;
			S.bBossDown=true;
			S.BossFlags=7;
			S.Wave=2;
			S.Mobs.Reset();
			S.Pending={EKind::Runner};
			S.Tick(.02f,S.Input);
			if (!TestTrue(TEXT("a remaining guard keeps both choices closed"),
				S.State==EState::Fight && !S.BossPick && S.Remaining()==1 && !S.CanReroll())) { return false; }
			S.Events.Reset();
			const int32 Waves=S.Stats.WavesStarted;
			if (!TestTrue(TEXT("the final guard opens reward one, never early victory"),
				OpenPage(S) && S.BossPick==1 && S.CanRequest()==!bFinal && !S.CanStartEndless() &&
				S.Stats.Cards[Room]==INDEX_NONE && S.Stats.BossCards[Room/5]==INDEX_NONE)) { return false; }
			const int32 Drops=S.Stats.SupplyDrops; // Fast clears dispatch remaining parachutes before choosing.
			const float Health=bFinal?41.25f:47.25f;
			const float Shield=bFinal?7.f:22.f;
			TestTrue(TEXT("only nonfinal clears restore health and shield"),S.HP==Health && S.Shield==Shield);
			S.bRequest=S.CanRequest();
			for (int32 Page=1;Page<=2;++Page)
			{
				if (!TestTrue(TEXT("fresh free and paid redraws on each boss page"),
					S.BossPick==Page && S.Tickets==1 && !S.Rerolls && Redraw(S,0) && Redraw(S,10) &&
					S.bRequest==!bFinal && S.CanRequest()==!bFinal && !S.CanStartEndless())) { return false; }
				// Avoid immediate recovery cards so only the clear and paid redraws affect resources.
				int32 Slot=0;
				while (Slot<3 && S.Offer[Slot]==int32(EPerk::Night)) { ++Slot; }
				if (!TestTrue(TEXT("a neutral pick is available"),Slot<3)) { return false; }
				const int32 Id=S.Offer[Slot];
				const int32 Previous=S.Rank(EPerk(Id));
				const int32 Gain=S.OfferGain(Slot);
				if (!TestTrue(TEXT("each pick applies exactly once"),S.Choose(Slot) &&
					S.Rank(EPerk(Id))==Previous+Gain && Pulses(S,EPulse::Pick)==Page)) { return false; }
				TestTrue(TEXT("each page has a distinct permanent ledger slot"),
					(Page==1?S.Stats.Cards[Room]:S.Stats.BossCards[Room/5])==Id);
				TestTrue(TEXT("the same clear cannot award recovery, points or completion twice"),
					S.HP==Health-10*Page && S.Shield==Shield && S.Stats.Rushes==1 &&
					S.Stats.Score==300 && S.Stats.RushPoints==300 && Pulses(S,EPulse::Clear)==1);
				if (Page==1)
				{
					if (!TestTrue(TEXT("the second deal is immediate and stays in the cleared room"),
						S.State==EState::Choice && S.BossPick==2 && S.Room==Room && Mask(S)!=0 &&
						S.Stats.BossCards[Room/5]==INDEX_NONE && S.Stats.WavesStarted==Waves &&
						S.Stats.SupplyDrops==Drops && !Pulses(S,EPulse::Wave) && !Pulses(S,EPulse::Win))) { return false; }
				}
			}
			TestTrue(TEXT("no third boss pick"),S.BossPick==0 && !S.Choose(0) && !S.Reroll());
			if (bFinal)
			{
				TestTrue(TEXT("only final reward two emits victory"),S.State==EState::Victory &&
					S.CanStartEndless() && Pulses(S,EPulse::Win)==1 && S.Stats.WavesStarted==Waves);
			}
			else
			{
				TestTrue(TEXT("only reward two enters the requested challenge"),S.State==EState::Fight &&
					S.Room==Room+1 && S.bExpress && !S.bRequest && S.Stats.WavesStarted==Waves+1 &&
					Pulses(S,EPulse::Wave)==1 && !Pulses(S,EPulse::Win));
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossDraftPool,"PixelShift.Rules.BossDraftPool",Flags)
	bool FBossDraftPool::RunTest(const FString&)
	{
		for (int32 Room:{4,9})
		{
			bool bSkippedPriority=false;
			bool bRepeatedUpgrade=false;
			bool bCapped=false;
			for (int32 Seed=0;Seed<32;++Seed)
			{
				FSimulation S;
				S.Start(553+Seed,ETool::Falcon);
				S.Owned={int32(EPerk::SplitShot),int32(EPerk::Drone)};
				S.Enter(Room);
				S.bBossDown=true;
				S.BossFlags=7;
				if (!TestTrue(TEXT("first boss deal"),OpenPage(S))) { return false; }
				const auto Priority=[Room](int32 Id)
				{
					return Room==4?(Id>=int32(EPerk::HeavyShot) && Id<=int32(EPerk::Bounce)):Id==int32(EPerk::Drone);
				};
				bool bSpecial=false;
				for (int32 Id:S.Offer) { bSpecial=bSpecial || Priority(Id); }
				if (!TestTrue(TEXT("the first deal retains its special offer"),bSpecial)) { return false; }
				for (int32 Slot=0;Slot<3;++Slot)
				{
					FSimulation Next=S;
					const int32 Pick=S.Offer[Slot];
					if (!TestTrue(TEXT("second deal respects the just acquired rank"),Next.Choose(Slot) &&
						Next.BossPick==2 && Mask(Next)!=0)) { return false; }
					const bool bRepeated=(Mask(Next)&(1u<<Pick))!=0;
					if (Next.Rank(EPerk(Pick))==RankLimit(Pick))
					{
						bCapped=true;
						TestFalse(TEXT("newly capped picks cannot reappear"),bRepeated);
					}
					else
					{
						const bool bSummon=Pick==int32(EPerk::Drone) || Pick==int32(EPerk::Turret) ||
							(Pick>=int32(EPerk::SummonPower) && Pick<=int32(EPerk::SummonBounce));
						TestEqual(TEXT("an upgrade immediately has owned weight"),Next.DraftWeight(EPerk(Pick)),bSummon?32:16);
						bRepeatedUpgrade|=bRepeated;
					}
					// Keep the original priority condition eligible when testing that it is no longer forced.
					if (Priority(Pick) || Pick==int32(EPerk::Turret) || Pick==int32(EPerk::Arc) ||
						Pick==int32(EPerk::Thunder)) { continue; }
					bool bForced=false;
					for (int32 Id:Next.Offer) { bForced=bForced || Priority(Id); }
					bSkippedPriority=bSkippedPriority || !bForced;
				}
			}
			TestTrue(FString::Printf(TEXT("room %d: a second deal can omit the first priority"),Room+1),bSkippedPriority);
			TestTrue(FString::Printf(TEXT("room %d: a second deal can repeat a legal upgrade"),Room+1),bRepeatedUpgrade);
			TestTrue(FString::Printf(TEXT("room %d: the sample includes a newly capped pick"),Room+1),bCapped);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossDraftCampaign,"PixelShift.Rules.BossDraftCampaign",Flags)
	bool FBossDraftCampaign::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(235,ETool::Tide);
		int32 ExpectedRanks=0;
		for (int32 Pick=0;Pick<2;++Pick)
		{
			if (!TestTrue(TEXT("both opening choices"),OpenPage(S))) { return false; }
			ExpectedRanks+=S.OfferGain(0);
			if (!TestTrue(TEXT("opening gain"),S.Choose(0) && RankCount(S)==ExpectedRanks)) { return false; }
		}
		for (int32 Room=0;Room<CampaignRooms;++Room)
		{
			if (Room==14) { TestEqual(TEXT("eighteen picks before the final boss"),Pulses(S,EPulse::Pick),18); }
			if (IsBossRoom(Room)) { S.bBossDown=true; S.BossFlags=7; }
			else if (Room>0)
			{
				S.Pending.Reset();
				S.Mobs.Reset();
				S.Tick(.02f,S.Input);
				if (!TestTrue(TEXT("ordinary wave break is not a reward"),S.State==EState::Between)) { return false; }
			}
			if (!TestTrue(TEXT("the expected room opens a reward"),S.Room==Room && OpenPage(S))) { return false; }
			const int32 First=S.Offer[0];
			ExpectedRanks+=S.OfferGain(0);
			if (!TestTrue(TEXT("the first pick is recorded"),S.Choose(0) && S.Stats.Cards[Room]==First)) { return false; }
			if (IsBossRoom(Room))
			{
				const int32 Second=S.Offer[1];
				ExpectedRanks+=S.OfferGain(1);
				if (!TestTrue(TEXT("the second pick never overwrites the first"),S.BossPick==2 && S.Choose(1) &&
					S.Stats.Cards[Room]==First && S.Stats.BossCards[Room/5]==Second)) { return false; }
			}
			TestEqual(TEXT("all grades were applied exactly once"),RankCount(S),ExpectedRanks);
		}
		if (!TestTrue(TEXT("twenty picks at victory"),S.CanStartEndless() && Pulses(S,EPulse::Pick)==20)) { return false; }
		const FSimulation Before=S;
		if (!TestTrue(TEXT("endless preserves run resources"),S.StartEndless() && S.IsEndless() &&
			S.HP==Before.HP && S.Shield==Before.Shield && S.Count()==Before.Count() &&
			S.Current==Before.Current && S.Stats.Score==Before.Stats.Score && S.Owned==Before.Owned)) { return false; }
		for (int32 Id:Before.Owned)
		{
			TestEqual(TEXT("all ranks survive endless entry"),S.Rank(EPerk(Id)),Before.Rank(EPerk(Id)));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDraftExhaustion,"PixelShift.Rules.DraftExhaustion",Flags)
	bool FDraftExhaustion::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(7004,ETool::Gemini);
		S.Enter(CampaignRooms);
		for (int32 Id=0;Id<CardCount;++Id)
		{
			const int32 Limit=RankLimit(Id);
			if (Limit==MAX_int32) { continue; }
			S.Owned.Add(Id);
			S.ExtraRanks[Id]=Limit-1;
		}
		if (!TestTrue(TEXT("endless also starts with one free roll"),OpenPage(S))) { return false; }
		S.HP=21.5f;
		FSimulation Control=S;
		const uint32 First=Mask(S);
		if (!TestTrue(TEXT("six uncapped cards alternate even when a category runs out"),
			Redraw(S,0) && Redraw(S,10) && Mask(S)==First && Redraw(S,10) && Redraw(S,.5f) &&
			Mask(S)==First && !S.CanReroll())) { return false; }
		int32 Slot=0;
		while (Slot<3 && S.Offer[Slot]==int32(EPerk::Night)) { ++Slot; }
		// Take the same upgrade at the same HP with and without visiting the intervening pages.
		if (!TestTrue(TEXT("a non-healing upgrade remains"),Slot<3)) { return false; }
		const int32 Pick=S.Offer[Slot];
		int32 Original=0;
		while (Original<3 && Control.Offer[Original]!=Pick) { ++Original; }
		Control.HP=1;
		if (!TestTrue(TEXT("both paths enter the same endless wave"),Original<3 && Control.Choose(Original) &&
			S.Choose(Slot) && S.Room==CampaignRooms+1 && Control.Room==S.Room &&
			Control.Pending==S.Pending && Control.Formation==S.Formation &&
			Control.Mobs.Num()==S.Mobs.Num() && !S.Mobs.IsEmpty())) { return false; }
		for (int32 I=0;I<S.Mobs.Num();++I)
		{
			const FParcel& A=Control.Mobs[I];
			const FParcel& B=S.Mobs[I];
			TestTrue(TEXT("redraws do not perturb combat spawns"),A.Type==B.Type && A.Pos==B.Pos && A.Ready==B.Ready);
		}
		TestTrue(TEXT("one health still gets a fresh free roll on the next endless wave"),
			OpenPage(S) && S.HP==1 &&
			Redraw(S,0) && !S.CanReroll() && !S.Reroll());
		return true;
	}
}
#endif
