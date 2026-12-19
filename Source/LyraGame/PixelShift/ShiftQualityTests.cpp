#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftQualityTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQualityRolls,"PixelShift.Perks.QualityRolls",Flags)
	bool FQualityRolls::RunTest(const FString&)
	{
		// Own every one-off card so each slot always has a quality roll. The control
		// can draw one-offs and must retain the same rolls on the other slots.
		FSimulation Base;
		Base.State=EState::Choice;
		Base.Room=4;
		Base.BossPick=2;
		int32 Histogram[3][3]={};
		TSet<int32> Patterns;
		int32 SingleCards=0, PaidChanges=0;
		for (int32 Seed=1;Seed<=10000;++Seed)
		{
			Base.Seed=Seed;
			FSimulation S=Base;
			for (int32 Id=0;Id<CardCount;++Id) { if (!Stackable(Id)) { S.Owned.Add(Id); } }
			FSimulation Control=Base;
			FSimulation Replay=S;
			if (!S.Reroll() || !Control.Reroll() || !Replay.Reroll()) { return false; }
			int32 Pattern=0;
			for (int32 Slot=0;Slot<3;++Slot)
			{
				const int32 Grade=S.OfferRanks[Slot];
				if (Grade<1 || Grade>3 || !Stackable(S.Offer[Slot]) || S.OfferGain(Slot)!=Grade ||
					Replay.Offer[Slot]!=S.Offer[Slot] || Replay.OfferRanks[Slot]!=Grade) { return false; }
				++Histogram[Slot][Grade-1];
				Pattern=10*Pattern+Grade;
				const bool bSingle=!Stackable(Control.Offer[Slot]);
				SingleCards+=bSingle;
				if (Control.OfferRanks[Slot]!=(bSingle?1:Grade)) { return false; }
			}
			Patterns.Add(Pattern);
			if (!S.Reroll()) { return false; }
			for (int32 Slot=0;Slot<3;++Slot) { PaidChanges+=S.OfferRanks[Slot]!=Replay.OfferRanks[Slot]; }
		}
		for (const auto& Counts:Histogram)
		{
			TestTrue(TEXT("each slot follows 60/30/10 over fixed seeds"),
				FMath::Abs(Counts[0]-6000)<200 && FMath::Abs(Counts[1]-3000)<200 && FMath::Abs(Counts[2]-1000)<200);
		}
		TestEqual(TEXT("all independent three-card grade combinations occur"),Patterns.Num(),27);
		TestTrue(TEXT("the control dealt ungraded one-offs and paid redraws rerolled quality"),SingleCards>0 && PaidChanges>0);
		return true;
	}

	static bool FinishBatch(FSimulation& S)
	{
		if (S.State==EState::Between)
		{
			S.Delay=0;
			S.Tick(.02f,S.Input);
		}
		if (S.State!=EState::Fight) { return false; }
		if (S.Stats.OpeningCard!=INDEX_NONE) { S.Pending.Reset(); }
		S.Mobs.Reset();
		S.Tick(.02f,S.Input);
		if (S.State!=EState::Cleared) { return false; }
		S.Delay=0;
		S.Tick(.02f,S.Input);
		return S.State==EState::Choice;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQualityGrants,"PixelShift.Perks.QualityGrants",Flags)
	bool FQualityGrants::RunTest(const FString&)
	{
		// Two real gold Arc offers hit the cap on page two. The starter remains
		// gold while showing +2, then the first clear must omit the capped card.
		FSimulation S;
		S.Start(634,ETool::Falcon);
		if (!TestTrue(TEXT("gold opening"),FinishBatch(S) && S.FirstWaveDraft() && S.Offer[2]==int32(EPerk::Arc) &&
			S.OfferRanks[2]==3 && S.OfferGain(2)==3 && S.Choose(2) && S.ArcCount()==3)) { return false; }
		if (!TestTrue(TEXT("capped gold starter"),FinishBatch(S) && S.StarterPage() && S.OfferRanks[1]==3 &&
			S.OfferGain(1)==2 && S.Choose(1) && S.ArcCount()==5 && S.Stats.BuildRank==5 && S.Owned.Num()==1)) { return false; }
		if (!TestTrue(TEXT("first clear"),FinishBatch(S) && S.Wave==1)) { return false; }
		for (int32 Id:S.Offer) { TestTrue(TEXT("no capped starter priority"),Id!=int32(EPerk::Arc)); }

		for (int32 Id=0;Id<CardCount;++Id)
		for (int32 Grade=1;Grade<=3;++Grade)
		{
			FSimulation Page;
			Page.State=EState::Choice;
			Page.Room=4;
			Page.BossPick=1;
			Page.HP=43.f;
			Page.Count()=5;
			Page.Refill=.5f;
			if (Id>=int32(EPerk::SummonPower)) { Page.Owned.Add(int32(EPerk::Drone)); }
			Page.Offer[0]=Id;
			Page.OfferRanks[0]=Grade;
			const int32 Gain=FMath::Min(Grade,RankLimit(Id));
			if (!TestTrue(TEXT("one purchase applies the preview and advances exactly one page"),
				Page.OfferGain(0)==Gain && Page.Choose(0) && Page.Rank(EPerk(Id))==Gain && Page.BossPick==2 &&
				Page.Stats.Cards[4]==Id && Page.Stats.BossCards[0]==INDEX_NONE &&
				Page.Events.Num()==1+int32(Id==int32(EPerk::Foam)) && Page.Events.Last().What==EPulse::Pick)) { return false; }
			const float Life=Id==int32(EPerk::Night)?35.f*Gain:0.f;
			TestTrue(TEXT("life, reload progress and newly filled slots match the actual gain"),
				Page.MaxHP==120.f+Life && Page.HP==43.f+Life && Page.Refill==.5f &&
				Page.Shield==(Id==int32(EPerk::Foam)?30.f:0.f) &&
				Page.Count()==5+(Id==int32(EPerk::Magazine)?9*Gain:0));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSummonDraft,"PixelShift.Perks.SummonDraft",Flags)
	bool FSummonDraft::RunTest(const FString&)
	{
		for (int32 Mask=0;Mask<4;++Mask)
		{
			FSimulation Page;
			Page.Room=2;
			Page.State=EState::Choice;
			if (Mask&1) { Page.Owned.Add(int32(EPerk::Drone)); }
			if (Mask&2) { Page.Owned.Add(int32(EPerk::Turret)); }
			TestTrue(TEXT("either summon doubles both weights once without touching other cards"),
				Page.DraftWeight(EPerk::Drone)==(Mask&1?32:Mask?8:4) &&
				Page.DraftWeight(EPerk::Turret)==(Mask&2?32:Mask?8:4) &&
				Page.DraftWeight(EPerk::Power)==4 && Page.DraftWeight(EPerk::SeekingShot)==1);
			for (EPerk P:{EPerk::SummonPower,EPerk::SummonHaste,EPerk::SummonBounce})
			{
				FSimulation Bought=Page;
				const int32 Id=int32(P);
				Bought.Offer[0]=Id;
				TestEqual(TEXT("summon modifier requires a summon"),Bought.DraftWeight(P),Mask?8:0);
				if (!TestEqual(TEXT("stale unqualified offer is rejected"),Bought.Choose(0),Mask!=0)) { return false; }
				if (!Mask) { continue; }
				TestEqual(TEXT("owned summon modifier weight"),Bought.DraftWeight(P),32);
				Bought.ExtraRanks[Id]=RankLimit(Id)-1;
				TestEqual(TEXT("capped summon modifier unavailable"),Bought.DraftWeight(P),0);
			}
			uint32 Seen=0;
			for (int32 Seed=1;Seed<=256;++Seed)
			{
				FSimulation Deal=Page;
				Deal.Seed=Seed;
				if (!Deal.Reroll()) { return false; }
				for (int32 Id:Deal.Offer)
				{
					if (Id>=int32(EPerk::SummonPower)) { Seen|=1u<<(Id-int32(EPerk::SummonPower)); }
				}
			}
			TestEqual(TEXT("all three modifiers enter actual rerolls only when eligible"),Seen,Mask?7u:0u);
		}
		return true;
	}
}
#endif
