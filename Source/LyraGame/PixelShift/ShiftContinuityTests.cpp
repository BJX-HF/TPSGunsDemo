#include "ShiftRules.h"
#include "ShiftBalance.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftContinuityTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FParcel& Place(FSimulation& S,EKind Type,FVector At)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=Type;
		P.Pos=At;
		P.Yaw=180;
		P.Pace=Kind(Type).Pace;
		P.HP=P.MaxHP=5000;
		P.Action(EAct::Rest,100);
		return P;
	}

	static FSimulation Isolated()
	{
		FSimulation S;
		S.Start(4141,ETool::Falcon);
		S.Pending.Reset();
		S.Boxes.Reset();
		S.Mobs.Reset();
		S.Events.Reset();
		S.bDisableSupplies=true;
		S.Input.Hero=FVector(0,0,92);
		S.Input.View=FVector(-200,0,96);
		S.Input.Origin=FVector(60,0,96);
		return S;
	}

	static void Step(FSimulation& S,int32 Steps)
	{
		for (int32 I=0;I<Steps;++I) { S.Tick(MaxStepSeconds,S.Input); }
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeepRun,"PixelShift.Rules.ContinuousRun",Flags)
	bool FKeepRun::RunTest(const FString&)
	{
		for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			S.Start(732,Device);
			const FVector Location(-400,440,92), View(-533,550,190);
			S.Input.Hero=Location;
			S.Input.View=View;
			S.Input.Ray=FVector::RightVector;
			S.Input.Origin=Location+FVector(0,80,35);
			S.HP=64;
			S.Shield=9;
			S.Count()=1;
			TestTrue(TEXT("partial magazine can be reloaded"),S.Reload());
			S.Protection=.46f;
			S.Wait=.34f;
			S.Wave=1;
			S.Mobs.Reset();
			S.Pending.Reset();
			Step(S,1);
			TestTrue(TEXT("last target cleared"),S.State==EState::Cleared);
			const float Wait=S.Wait, Refill=S.Refill, Protection=S.Protection;
			Step(S,150);
			S.Offer[0]=int32(EPerk::Power);
			TestTrue(TEXT("choose without healing or moving"),S.State==EState::Choice && S.Choose(0) && S.Room==1);
			TestTrue(TEXT("transition keeps position, view and fire direction"),
				S.Input.Hero.Equals(Location) && S.Input.View.Equals(View) && S.Input.Ray.Equals(FVector::RightVector));
			TestTrue(TEXT("new layout adapts without moving the player"),!S.Passable(Location,45,Layout(1)) &&
				S.Passable(Location,45,S.Boxes) && S.Boxes.Num()+1==Layout(1).Num());
			TestTrue(TEXT("combat timers and magazine pause intact across the choice"),
				S.HP==64 && S.Shield==9 && S.Count()==1 && S.Refill==Refill && S.Wait==Wait && S.Protection==Protection);
			S.Room=CampaignRooms-1;
			S.State=EState::Victory;
			TestTrue(TEXT("endless resumes the same character"),S.StartEndless() && S.Input.Hero.Equals(Location) &&
				S.Refill==Refill && S.HP==64 && S.Shield==9 && S.Count()==1);
			S.Start(733,Device);
			TestTrue(TEXT("only a new game resets the player"),S.Input.Hero.Equals(FInput().Hero) && S.Full() &&
				S.Protection==0.f && S.HP==S.MaxHP && S.Shield==0.f && S.Refill==0.f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaveBudgets,"PixelShift.Pressure.TripleWaveBudgets",Flags)
	bool FWaveBudgets::RunTest(const FString&)
	{
		constexpr int32 Original[][3]={
			{4,5},{6,6},{6,8},{7,8},{1,3,3},{8,9},{8,9},{9,10},{9,10},{1,4,5},
			{10,11},{11,12},{11,12},{12,13},{1,6,7}
		};
		int32 Count=0;
		for (int32 Room=0;Room<CampaignRooms;++Room)
		{
			for (int32 Wave=0;Wave<WavesInRoom(Room);++Wave)
			{
				const auto List=WaveList(Room,Wave);
				TestEqual(TEXT("every phase is exactly three times its own budget"),List.Num(),3*Original[Room][Wave]);
				++Count;
			}
		}
		TestEqual(TEXT("all fifteen rooms and 33 phases checked"),Count,33);
		for (const int32 Room:{0,1,2,3,6,13,15,27})
		{
			FSimulation S;
			S.Seed=8161+Room;
			S.Enter(Room);
			const int32 Total=WaveList(Room,0).Num();
			TestTrue(TEXT("the first batch is smaller than the wave"),S.Mobs.Num()<Total && S.Remaining()==Total);
			if (Room==0)
			{
				S.Mobs.Reset();
				Step(S,1);
				S.Delay=0;
				Step(S,1);
				if (!TestTrue(TEXT("opening choice keeps eight unspent entries"),S.FirstWaveDraft() &&
					S.Pending.Num()==8 && S.Choose(0))) { return false; }
				S.Delay=0;
				Step(S,1);
			}
			for (int32 Guard=0;Guard<Total && S.State==EState::Fight;++Guard)
			{
				const bool bQueued=!S.Pending.IsEmpty();
				S.Mobs.Reset();
				Step(S,1);
				TestTrue(TEXT("an empty floor with a queue cannot end the wave"),
					!bQueued || (S.State==EState::Fight && !S.Mobs.IsEmpty()));
				for (const FParcel& P:S.Mobs)
				{
					TestTrue(TEXT("every reinforcement uses a valid floor location"),
						S.Passable(P.Pos,Kind(P.Type).Radius,S.Boxes) && FVector::Dist2D(S.Input.Hero,P.Pos)>=570.);
				}
			}
			TestTrue(TEXT("all batches released within the live cap"),S.Stats.Spawned==Total && S.Pending.IsEmpty() &&
				S.Stats.PeakLive<=Balance::MaxLive[FMath::Min(Room,3)] && S.State!=EState::Fight);
		}
		return true;
	}

	static void SupplyLane(FSimulation& S)
	{
		S.Pending.Reset();
		S.Mobs.Reset();
		S.Input.Hero=FVector(0,0,92);
		Place(S,EKind::Whale,FVector(1440,1100,0));
	}

	static void SecondWave(FSimulation& S,int32 Seed,int32 Room=1)
	{
		S.Start(Seed,ETool::Falcon);
		S.Enter(Room);
		S.Boxes.Reset();
		SupplyLane(S);
	}

	static bool HasCrate(const FSimulation& S,const FVector& At,ESupply Kind)
	{
		return S.Boxes.ContainsByPredicate([&At,Kind](const FBlock& B)
		{
			return B.Sealed() && B.Supply==Kind && B.Center.Equals(At,.01);
		});
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAirdrops,"PixelShift.Rules.AirSupply",Flags)
	bool FAirdrops::RunTest(const FString&)
	{
		int32 Singles=0,Pairs=0,Blasts=0,LowHealthBias=0;
		FVector Previous=FVector::ZeroVector;
		bool bVaried=false;
		for (int32 Seed=400;Seed<448;++Seed)
		{
			FSimulation S;
			SecondWave(S,Seed);
			FRandomStream Roll{int32(HashCombine(uint32(Seed),7919u+311u))};
			(void)Roll.FRand(); // The guarantee still consumes the ordinary chance roll.
			const int32 Expected=Roll.FRand()<.5f?2:1;
			const float Due=Roll.FRandRange(.6f,2.4f);
			const float ExtraDue=Due+Roll.FRandRange(2.f,4.f);
			TestTrue(TEXT("the guaranteed wave starts with no fixed crate"),S.Stats.WavesStarted==2 &&
				S.Boxes.IsEmpty() && S.Supplies.IsEmpty() && S.Stats.SupplyDrops==0);
			FSimulation Same=S;
			FSimulation Hurt=S;
			Hurt.HP=50.f;
			Step(S,1080);
			Step(Same,1080);
			Step(Hurt,1080);
			if (!TestTrue(TEXT("one recovery parcel plus the seeded optional tactical parcel"),
				S.Stats.SupplyDrops==Expected && Same.Stats.SupplyDrops==Expected &&
				S.Stats.SupplyLanded==Expected && Same.Stats.SupplyLanded==Expected)) { return false; }
			Singles+=Expected==1;
			Pairs+=Expected==2;
			int32 Count=0;
			for (const FFeedback& Drop:S.Events)
			{
				if (Drop.What!=EPulse::SupplyDrop) { continue; }
				const FFeedback* Land=S.Events.FindByPredicate([&Drop](const FFeedback& E)
				{
					return E.What==EPulse::SupplyLand && E.EffectId==Drop.EffectId;
				});
				if (!TestTrue(TEXT("delivery and landing have a real matched id"),Land &&
					S.Boxes.IsValidIndex(Land->Who) && Same.Boxes.IsValidIndex(Land->Who))) { return false; }
				const FBlock& Crate=S.Boxes[Land->Who];
				const bool bRecovery=Drop.Supply==ESupply::Health || Drop.Supply==ESupply::Shield;
				Blasts+=Drop.Supply==ESupply::Blast;
				if (Count==0)
				{
					const FFeedback* Low=Hurt.Events.FindByPredicate([](const FFeedback& E){ return E.What==EPulse::SupplyDrop; });
					if (!TestNotNull(TEXT("low health still delivers the first parcel"),Low)) { return false; }
					const uint32 Key=HashCombine(uint32(Seed),7919u+311u);
					FRandomStream Recovery{int32(HashCombine(Key,0x94d049bbu))};
					const float Type=Recovery.FRand();
					TestTrue(TEXT("the same health roll uses the 42 and 82 percent thresholds"),
						(Drop.Supply==ESupply::Health)==(Type<.42f) && (Low->Supply==ESupply::Health)==(Type<.82f));
					LowHealthBias+=Low->Supply!=Drop.Supply;
				}
				TestTrue(TEXT("only the second drop is tactical"),(Count==0?bRecovery:IsTactical(Drop.Supply)) &&
					Crate.Supply==Drop.Supply && Land->Supply==Drop.Supply && Crate.SupplyId==Drop.EffectId);
				TestEqual(TEXT("the seeded delay is measured in game seconds"),Drop.EffectTime,
					Count==0?Due:ExtraDue,2*MaxStepSeconds+.001f);
				TestTrue(TEXT("the box descends and uses a small fixed hull"),Drop.Pos.Z>Drop.End.Z+500 &&
					Land->Pos.Equals(Crate.Center) && Crate.Center.Equals(Same.Boxes[Land->Who].Center) &&
					Land->EffectTime-Drop.EffectTime>=Balance::SupplyFall-.02f && Crate.Half.Equals(FVector(48,48,43)));
				if (!Count)
				{
					bVaried|=Seed>400 && !Crate.Center.Equals(Previous,5.);
					Previous=Crate.Center;
				}
				++Count;
			}
			TestEqual(TEXT("one drop event per deployed parcel"),Count,Expected);
			S.Enter(2);
			for (const FBlock& B:Same.Boxes)
			{
				if (B.Sealed()) { TestTrue(TEXT("unclaimed cargo stays at its landing site"),HasCrate(S,B.Center,B.Supply)); }
			}
		}
		TestTrue(TEXT("both single and double deliveries use distinct landing points"),Singles>0 && Pairs>0 && bVaried);
		TestTrue(TEXT("both tactical effects and the low health preference occur"),Blasts>0 && Blasts<Pairs && LowHealthBias>0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSupplyRoll,"PixelShift.Rules.SupplyRoll",Flags)
	bool FSupplyRoll::RunTest(const FString&)
	{
		TestEqual(TEXT("chance following a delivery"),Balance::SupplyChance,.43f);
		TestEqual(TEXT("optional tactical chance"),Balance::SupplyExtraChance,.5f);
		for (int32 Refresh=0;Refresh<=2;++Refresh)
		{
			FSimulation S;
			S.Start(1,ETool::Falcon);
			for (FParcel& P:S.Mobs) { P.Action(EAct::Rest,100); }
			Step(S,850);
			TestEqual(TEXT("even a long opening never drops a parcel"),S.Stats.SupplyDrops,0);
			S.Mobs.Reset();
			Step(S,75);
			if (!TestTrue(TEXT("four defeated leave the rest of wave one pending"),
				S.State==EState::Choice && S.FirstWaveDraft() && S.Pending.Num()==8)) { return false; }
			const float Paused=S.Stats.Time;
			for (int32 I=0;I<Refresh;++I)
			{
				if (!TestTrue(TEXT("free and paid redraws are available"),S.Reroll())) { return false; }
				Step(S,60);
			}
			if (!TestTrue(TEXT("the opening cannot roll a supply during selection"),
				S.Stats.Time==Paused && S.Stats.SupplyDrops==0 && S.Choose(0))) { return false; }
			Step(S,82);
			TestTrue(TEXT("the choice resumes the same wave"),S.State==EState::Fight && S.Stats.WavesStarted==1);
			SupplyLane(S);
			Step(S,850);
			S.Mobs.Reset();
			Step(S,75);
			if (!TestTrue(TEXT("the rest of wave one still has no delivery"),
				S.BuildDraft() && S.Stats.SupplyDrops==0 && S.Choose(1))) { return false; }
			Step(S,82);
			if (!TestTrue(TEXT("the next real wave is not a reinforcement"),
				S.Stats.WavesStarted==2 && S.Wave==1 && S.Stats.SupplyDrops==0)) { return false; }
			const int32 Queued=S.Pending.Num();
			S.Mobs.Reset();
			Step(S,1);
			TestTrue(TEXT("an ordinary refill is still part of the same scheduled wave"),
				Queued>0 && S.Pending.Num()<Queued && S.Stats.WavesStarted==2 && S.Stats.SupplyDrops==0);
			SupplyLane(S);
			Step(S,1080);
			// Seed 1 wave 1 rolls .527 then .095, so only the guarantee grants the pair.
			TestTrue(TEXT("redraws do not change the guaranteed second wave or its bonus"),
				S.Stats.SupplyDrops==2 && S.Stats.SupplyLanded==2);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSupplyShortWave,"PixelShift.Rules.SupplyShortWave",Flags)
	bool FSupplyShortWave::RunTest(const FString&)
	{
		FSimulation S;
		SecondWave(S,5);
		S.Mobs.Reset();
		Step(S,1);
		if (!TestTrue(TEXT("an instant clear releases both scheduled parachutes before the break"),
			S.State==EState::Between && S.Stats.SupplyDrops==2 && S.Supplies.Num()==2)) { return false; }
		const TArray<FSupply> Falling=S.Supplies;
		FSimulation Transit=S;
		Transit.Enter(2);
		SupplyLane(Transit);
		Step(Transit,400);
		for (const FSupply& Drop:Falling)
		{
			TestTrue(TEXT("crossing a room boundary keeps each existing parachute"),Transit.Boxes.ContainsByPredicate([&Drop](const FBlock& B)
			{
				return B.Sealed() && B.SupplyId==Drop.Id && B.Supply==Drop.Kind;
			}));
		}
		S.Delay=0;
		Step(S,1);
		SupplyLane(S);
		Step(S,1080);
		TestTrue(TEXT("the next wave rolls .540 after a delivery and receives nothing new"),
			S.Wave==1 && S.Stats.WavesStarted==3 && S.Stats.SupplyDrops==2 && S.Stats.SupplyLanded==2);
		for (const FSupply& Drop:Falling)
		{
			TestTrue(TEXT("the next wave finishes each original descent"),S.Events.ContainsByPredicate([&Drop](const FFeedback& E)
			{
				return E.What==EPulse::SupplyLand && E.EffectId==Drop.Id && E.Supply==Drop.Kind;
			}));
		}
		for (int32 Seed:{17,29})
		{
			// With seed 17 the middle phase misses, so the third gets the guarantee.
			// Seed 29 schedules two parcels in each of the three phases.
			FSimulation Boss;
			SecondWave(Boss,Seed,4);
			Boss.Mobs.Reset();
			FParcel& P=Place(Boss,EKind::Boss,FVector(1300,0,0));
			P.HP=.3f*P.MaxHP;
			Step(Boss,1);
			const int32 Early=Seed==17?2:4;
			TestTrue(TEXT("both crossed thresholds settle their own waves before starting the last group"),
				Boss.Wave==2 && Boss.Stats.WavesStarted==4 && Boss.Stats.SupplyDrops==Early);
			SupplyLane(Boss);
			Step(Boss,1080);
			TestTrue(TEXT("no overwritten or duplicated rolls after the double threshold"),
				Boss.Stats.SupplyDrops==Early+2 && Boss.Stats.SupplyLanded==Early+2 && Boss.Stats.SupplyTaken==0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSupplyEndless,"PixelShift.Rules.SupplyEndless",Flags)
	bool FSupplyEndless::RunTest(const FString&)
	{
		bool bConsecutive=false,bForced=false,bMissed=false;
		for (int32 Seed:{1,2,3})
		{
			FSimulation S;
			SecondWave(S,Seed,CampaignRooms-1);
			Step(S,1080);
			if (!TestTrue(TEXT("the previous room left an unclaimed delivery"),S.Stats.SupplyLanded>0)) { return false; }
			S.State=EState::Victory;
			bool bPrevious=true;
			const int32 Before=S.Stats.SupplyLanded;
			for (int32 Wave=0;Wave<12;++Wave)
			{
				const int32 Old=S.Stats.SupplyDrops;
				if (!Wave)
				{
					if (!TestTrue(TEXT("start endless with the campaign supply history"),S.StartEndless())) { return false; }
				}
				else { S.Enter(CampaignRooms+Wave); }
				SupplyLane(S);
				FRandomStream R{int32(HashCombine(uint32(Seed),uint32(S.Room)*7919u+311u))};
				const bool bChance=R.FRand()<.43f;
				const bool bDeliver=!bPrevious || bChance;
				const int32 Expected=bDeliver?(R.FRand()<.5f?2:1):0;
				Step(S,1080);
				TestTrue(TEXT("each endless room gets one roll with the preceding wave's history"),
					S.Stats.WavesStarted==Wave+3 && S.Stats.SupplyDrops-Old==Expected &&
					S.Stats.SupplyLanded==S.Stats.SupplyDrops && S.Stats.SupplyTaken==0);
				bConsecutive|=bPrevious && bDeliver;
				bForced|=!bPrevious && !bChance;
				bMissed|=!bDeliver;
				bPrevious=bDeliver;
			}
			int32 Stored=0;
			for (const FBlock& B:S.Boxes) { Stored+=B.Supply!=ESupply::None && B.Sealed(); }
			TestTrue(TEXT("more than six unopened boxes stay without eviction or pickup credit"),
				Stored==S.Stats.SupplyLanded && Stored>6 && Stored>Before && !S.Stats.Seals);
			for (const FFeedback& E:S.Events)
			{
				if (E.What==EPulse::SupplyLand)
				{
					TestTrue(TEXT("every landing site survives subsequent rooms"),HasCrate(S,E.Pos,E.Supply));
				}
			}
		}
		TestTrue(TEXT("fixtures include consecutive deliveries, skips, and forced recoveries"),bConsecutive && bMissed && bForced);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSupplyPlacement,"PixelShift.Rules.SupplyPlacement",Flags)
	bool FSupplyPlacement::RunTest(const FString&)
	{
		FSimulation Blocked;
		SecondWave(Blocked,5);
		Blocked.Boxes.Add({FVector(0,0,120),FVector(4000,4000,120),-1.f,true});
		Step(Blocked,810);
		TestTrue(TEXT("even cutaway cargo prevents an invalid landing"),
			Blocked.Supplies.IsEmpty() && !Blocked.Stats.SupplyDrops && !Blocked.Stats.SupplyLanded);
		Blocked.Boxes[0].Health=0;
		Step(Blocked,1080);
		TestTrue(TEXT("both queued drops can land once the floor opens"),
			Blocked.Stats.SupplyDrops==2 && Blocked.Stats.SupplyLanded==2 && !Blocked.Stats.SupplyTaken);

		FSimulation Crowded;
		SecondWave(Crowded,1);
		Crowded.Boxes.Add({FVector(0,0,120),FVector(1020,1020,120),-1.f,true});
		Step(Crowded,1080);
		TestTrue(TEXT("a crowded centre sends the delivery to open ground beyond the cutaway"),
			Crowded.Stats.SupplyLanded==1 && Crowded.Boxes.ContainsByPredicate([](const FBlock& B)
			{
				return B.Sealed() && (FMath::Abs(B.Center.X)>1020+B.Half.X || FMath::Abs(B.Center.Y)>1020+B.Half.Y);
			}));

		FSimulation S;
		SecondWave(S,1);
		for (int32 I=0;I<305 && S.Supplies.IsEmpty();++I) { Step(S,1); }
		if (!TestEqual(TEXT("one recovery parcel is descending"),S.Supplies.Num(),1)) { return false; }
		const FSupply Drop=S.Supplies[0];
		S.Mobs[0].Pos=FVector(Drop.Landing.X,Drop.Landing.Y,0);
		Step(S,650);
		const FFeedback* Land=S.Events.FindByPredicate([&Drop](const FFeedback& E)
		{
			return E.What==EPulse::SupplyLand && E.EffectId==Drop.Id;
		});
		TestTrue(TEXT("a newly occupied site redirects the same parcel instead of duplicating or losing it"),
			Land && Land->Supply==Drop.Kind && !Land->Pos.Equals(Drop.Landing,1.) &&
			HasCrate(S,Land->Pos,Drop.Kind) && S.Stats.SupplyDrops==1 && S.Stats.SupplyLanded==1);

		FSimulation Packed;
		SecondWave(Packed,1);
		// Only one 120 cm patch of ground is clear of cargo. An old box
		// already sits on it, so the extra one must not obstruct movement.
		Packed.Boxes.Add({FVector(-1300,0,120),FVector(1740,1800,120),-1.f,true});
		Packed.Boxes.Add({FVector(1860,0,120),FVector(1300,1800,120),-1.f});
		Packed.Boxes.Add({FVector(500,1060,120),FVector(60,1000,120),-1.f});
		Packed.Boxes.Add({FVector(500,-1060,120),FVector(60,1000,120),-1.f});
		Packed.Boxes.Add({FVector(500,0,43),FVector(48,48,43),1.f,false,ESupply::Shield,123});
		Step(Packed,1080);
		TestTrue(TEXT("no eviction or new movement blocker when only shared ground is available"),
			Packed.Stats.SupplyLanded==1 && Packed.Boxes.Num()==6 && Packed.Boxes[4].Sealed() &&
			Packed.Boxes.Last().bSharedGround && Packed.Boxes.Last().Center.Equals(FVector(500,0,43)));

		FSimulation Disabled;
		SecondWave(Disabled,5);
		Disabled.bDisableSupplies=true;
		Step(Disabled,1);
		Disabled.bDisableSupplies=false;
		Step(Disabled,1080);
		TestTrue(TEXT("disabled fixtures never replay their discarded queue"),
			Disabled.Stats.SupplyDrops==0 && Disabled.Supplies.IsEmpty());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCollectCases,"PixelShift.Rules.SupplyPickup",Flags)
	bool FCollectCases::RunTest(const FString&)
	{
		TestEqual(TEXT("health parcel value"),Balance::SupplyHealth,28.f);
		TestEqual(TEXT("shield parcel value"),Balance::SupplyShield,21.f);
		for (ESupply Type:{ESupply::Health,ESupply::Shield}) for (bool bShoot:{false,true})
		{
			FSimulation S=Isolated();
			S.bDisableSupplies=false;
			S.HP=50;
			Place(S,EKind::Whale,FVector(900,750,0));
			const FVector At(bShoot?520:105,0,43);
			S.Input.View.Z=S.Input.Origin.Z=43.;
			S.Boxes.Add({At,FVector(48,48,43),1.f,false,Type});
			S.Input.bFire=bShoot;
			Step(S,1);
			S.Input.bFire=false;
			Step(S,12);
			const FFeedback* Open=S.Events.FindByPredicate([](const FFeedback& E){ return E.What==EPulse::Open; });
			TestTrue(TEXT("walk-up and shot both open exactly once at the original index"),
				Open && Open->Who==0 && Open->Supply==Type && S.Boxes.Num()==1 && !S.Boxes[0].Active() &&
				S.Stats.SupplyTaken==1 && S.Stats.Seals==1 && S.Stats.Damage==0 &&
				Open->Heal==S.HP-50 && Open->ShieldGain==S.Shield);
			TestTrue(TEXT("only the actual reward is credited"),Type==ESupply::Health?
				S.HP==50+Balance::SupplyHealth && S.Shield==0:S.HP==50 && S.Shield==Balance::SupplyShield);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSupplyOverflow,"PixelShift.Rules.SupplyOverflow",Flags)
	bool FSupplyOverflow::RunTest(const FString&)
	{
		struct FCase { ESupply Type; float HP, Shield, Heal, Guard; };
		constexpr FCase Cases[]={
			{ESupply::Health,109.5f,20.f,10.5f,17.5f},
			{ESupply::Health,120.f,5.f,0.f,21.f},
			{ESupply::Health,119.f,58.f,1.f,2.f},
			{ESupply::Shield,80.f,52.5f,13.5f,7.5f},
			{ESupply::Shield,60.f,60.f,21.f,0.f},
			{ESupply::Shield,119.f,58.f,1.f,2.f}
		};
		for (const FCase& C:Cases)
		{
			FSimulation S=Isolated();
			S.bDisableSupplies=false;
			S.HP=C.HP;
			S.Shield=C.Shield;
			Place(S,EKind::Whale,FVector(900,750,0));
			S.Boxes.Add({FVector(105,0,43),FVector(48,48,43),1.f,false,C.Type});
			Step(S,2);
			const FFeedback* Open=S.Events.FindByPredicate([](const FFeedback& E){return E.What==EPulse::Open;});
			TestTrue(TEXT("only the unused part converts and neither resource exceeds its cap"),
				S.HP==C.HP+C.Heal && S.Shield==C.Shield+C.Guard && S.HP<=S.MaxHP && S.Shield<=60.f);
			TestTrue(TEXT("the event and ledger credit both actual gains once"),
				Open && Open->Supply==C.Type && Open->Heal==C.Heal && Open->ShieldGain==C.Guard &&
				S.Stats.SupplyTaken==1 && S.Stats.SupplyHeal==C.Heal && S.Stats.SupplyShield==C.Guard);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoordinated,"PixelShift.Pressure.GroupAndReturnCharge",Flags)
	bool FCoordinated::RunTest(const FString&)
	{
		FSimulation S=Isolated();
		for (const int32 Y:{-195,0,195})
		{
			FParcel& P=Place(S,EKind::Skater,FVector(940,Y,0));
			P.Squad=42;
			P.Action(EAct::Chase,1);
		}
		Step(S,1);
		TestTrue(TEXT("one squad of three commits together"),S.Stats.GroupCharges==1 &&
			!S.Mobs.ContainsByPredicate([](const FParcel& P){return P.Act!=EAct::Tell || P.Timer<.4f;}));
		FSimulation Escape=S;
		const FVector Locked=S.Mobs[1].Target;
		for (int32 I=0;I<146;++I)
		{
			if (I>=10 && I<112) { Escape.Input.Hero.Y+=4.5; }
			Step(S,1);
			Step(Escape,1);
			if (I==40) { TestTrue(TEXT("the locked lanes cannot steer mid-warning"),Escape.Mobs[1].Target.Equals(Locked)); }
		}
		TestTrue(TEXT("three attacks punish standing, one deliberate sidestep avoids them"),S.Stats.Hurt==1 &&
			Escape.Stats.Hurt==0 && S.Stats.Attacks[int32(EKind::Skater)]==3 && Escape.Stats.Attacks[int32(EKind::Skater)]==3);
		FSimulation Ram=Isolated();
		Place(Ram,EKind::Ram,FVector(725,0,0)).Action(EAct::Chase,1);
		Step(Ram,1);
		const FVector Out=Ram.Mobs[0].Target-Ram.Mobs[0].Origin;
		Step(Ram,200);
		const FParcel& Enemy=Ram.Mobs[0];
		TestTrue(TEXT("the elite telegraphs its return leg before charging again"),Enemy.Shots==1 &&
			Enemy.Act==EAct::Tell && FVector::DotProduct(Out,Enemy.Target-Enemy.Origin)<0 && Enemy.Timer>.35f);
		Step(Ram,145);
		TestTrue(TEXT("two real charges in each pair"),Ram.Stats.Attacks[int32(EKind::Ram)]==2);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossForms,"PixelShift.Pressure.ThreeBossPatterns",Flags)
	bool FBossForms::RunTest(const FString&)
	{
		const int32 Fans[]={5,9,14};
		for (int32 I=0;I<3;++I)
		{
			FSimulation S;
			S.Enter(4+5*I);
			if (!TestTrue(TEXT("boss form and health match the stage"),S.Boss() &&
				int32(S.Boss()->BossForm)==I && S.Boss()->MaxHP==Balance::BossLife[I])) { return false; }
			S=Isolated();
			FParcel& P=Place(S,EKind::Boss,FVector(800,0,0));
			P.BossForm=EBossForm(I);
			P.Action(EAct::Chase,1.f);
			Step(S,1);
			TestTrue(TEXT("the opening volley has a locked warning"),P.Act==EAct::Tell && !P.IsDropAttack());
			Step(S,FMath::CeilToInt(P.Span/MaxStepSeconds)+1);
			TestEqual(TEXT("each machine fires a different pattern"),S.Stats.Attacks[int32(EKind::Boss)],Fans[I]);
			S.Flights.Reset();
			P.Ready=0;
			P.Action(EAct::Chase,1);
			Step(S,1);
			const auto Marked=P.DropTargets();
			TestTrue(TEXT("a ground attack shows the entire pattern"),P.Act==EAct::Tell && P.IsDropAttack() &&
				Marked.Num()==(I==2?5:3));
			S.Input.Hero.Y+=660;
			Step(S,FMath::CeilToInt(P.Span/MaxStepSeconds)+1);
			TestEqual(TEXT("no extra hidden drop"),S.Flights.Num(),Marked.Num());
			for (const FFlight& F:S.Flights)
			{
				TestTrue(TEXT("every drop is at a previously warned spot"),F.Type==EShot::Drop && Marked.Contains(F.Landing));
			}
		}
		return true;
	}

	static FSimulation BossLane(EBossForm Form,int32 Shots)
	{
		FSimulation S=Isolated();
		S.Room=4+5*int32(Form);
		FParcel& P=Place(S,EKind::Boss,FVector(-900,0,0));
		P.BossForm=Form;
		P.Shots=Shots;
		P.Action(EAct::Chase,1);
		Step(S,1);
		return S;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossRotation,"PixelShift.Pressure.BossRotation",Flags)
	bool FBossRotation::RunTest(const FString&)
	{
		for (const EBossForm Form:{EBossForm::Sorter,EBossForm::Press,EBossForm::Overlord})
		{
			FSimulation S=BossLane(Form,0);
			S.Protection=60.f;
			for (int32 Shot=0;Shot<8;++Shot)
			{
				if (Shot)
				{
					for (int32 I=0;I<150 && S.Mobs[0].Act!=EAct::Tell;++I) { Step(S,1); }
				}
				const FParcel& P=S.Mobs[0];
				const bool bSweep=Form==EBossForm::Press && (Shot==2 || Shot==5);
				const bool bRing=Form==EBossForm::Overlord && (Shot==3 || Shot==7);
				const bool bDrop=Form==EBossForm::Sorter?Shot%2!=0:
					Form==EBossForm::Press?Shot==1 || Shot==4 || Shot==7:Shot==1 || Shot==4 || Shot==6;
				if (!TestTrue(TEXT("eight successive tells preserve the original fifth-room cycle and insert both new attacks"),
					P.Shots==Shot && P.Act==EAct::Tell && P.IsLowSweep()==bSweep &&
					P.IsShockRing()==bRing && P.IsDropAttack()==bDrop)) { return false; }
				if (bSweep)
				{
					TestEqual(TEXT("the lit side alternates"),P.SweepYaw(0),Shot==2?-55.f:55.f,.01f);
					TestEqual(TEXT("the full sweep covers 110 degrees"),P.SweepYaw(1),-P.SweepYaw(0),.01f);
				}
				if (bRing) { TestEqual(TEXT("the gap alternates"),P.GapYaw(),Shot==3?45.f:-45.f,.01f); }
				if (bDrop && Form==EBossForm::Overlord)
				{
					const TArray<FVector> Points=P.DropTargets();
					if (!TestEqual(TEXT("all five cross circles are warned"),Points.Num(),5)) { return false; }
					TestEqual(TEXT("the second cross still rotates 45 degrees"),FMath::Abs(Points[1].Y)>300.,Shot==4);
				}
				for (int32 I=0;I<150 && P.Act==EAct::Tell;++I) { Step(S,1); }
				if (bSweep || bRing)
				{
					TestTrue(TEXT("one sustained action replaces the projectile volley"),S.Flights.IsEmpty() && P.Act==EAct::Cast);
					Step(S,FMath::CeilToInt(P.Span/MaxStepSeconds)+1);
				}
				else
				{
					const int32 Count=Form==EBossForm::Sorter?(bDrop?3:5):
						Form==EBossForm::Press?(bDrop?3:9):(bDrop?5:14);
					if (!TestEqual(TEXT("original projectile patterns remain intact"),S.Flights.Num(),Count)) { return false; }
					if (!bDrop && Form==EBossForm::Overlord)
					{
						TestEqual(TEXT("original ring volleys still reverse their gap"),S.Flights[1].Velocity.Y>0.,Shot!=2);
					}
					S.Flights.Reset();
				}
				TestTrue(TEXT("each finished cast advances the cycle once"),P.Shots==Shot+1 && P.Act==EAct::Rest);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossLowContact,"PixelShift.Pressure.BossLowContact",Flags)
	bool FBossLowContact::RunTest(const FString&)
	{
		for (const bool bRing:{false,true})
		{
			FSimulation S=BossLane(bRing?EBossForm::Overlord:EBossForm::Press,bRing?3:2);
			const FParcel& P=S.Mobs[0];
			const float Tell=bRing?1.15f:1.10f, Duration=bRing?3.6f:1.45f;
			const FVector Aim=P.Target;
			if (!TestTrue(TEXT("an actual tell precedes the low attack"),P.Act==EAct::Tell &&
				P.Span==Tell && Aim.Equals(S.Input.Hero) && S.Events.Num()==1 &&
				S.Events[0].What==EPulse::Telegraph && S.Events[0].Amount==Tell &&
				S.Events[0].Who==P.Id && S.Events[0].End.Equals(Aim))) { return false; }
			Step(S,FMath::RoundToInt(Tell*120)-1);
			TestTrue(TEXT("the warning is harmless for its full duration"),P.Act==EAct::Tell && S.Stats.Hurt==0);
			FSimulation Escape=S;
			Escape.Input.Hero=P.Origin+FRotator(0,bRing?45.:75.,0).Vector()*900.+FVector(0,0,92);
			Step(Escape,3);
			TestTrue(TEXT("moving to safety cannot steer the warned pattern"),Escape.Mobs[0].Act==EAct::Cast &&
				Escape.Mobs[0].Target.Equals(Aim) && FMath::IsNearlyZero(Escape.Mobs[0].Yaw));
			for (int32 I=0;I<4 && P.Act==EAct::Tell;++I) { Step(S,1); }
			if (!TestTrue(TEXT("release begins at the warned origin and cannot strike at a distance immediately"),
				P.Act==EAct::Cast && S.Stats.Hurt==0 && S.Events.Last().What==EPulse::Dash &&
				S.Events.Last().Pos.Equals(P.Origin) && S.Events.Last().End.Equals(Aim) &&
				FMath::IsNearlyEqual(P.Span,Duration,.001f))) { return false; }
			FSimulation Wall=S, Jump=S, Repeat=S, Edge=S;
			Wall.Boxes.Add({FVector(-450,0,125),FVector(25,200,125),-1.f,true});
			TestEqual(TEXT("the cutaway cargo stops the warning and the live line"),Wall.LowReach(Wall.Mobs[0],0),424.f,.01f);
			TestEqual(TEXT("the free line ends at range or the arena wall"),S.LowReach(P,0),bRing?2699.f:2400.f,.01f);
			Edge.Input.Hero=P.Origin+FRotator(0,bRing?14.:52.,0).Vector()*900.+FVector(0,0,92);
			const int32 Before=bRing?108:80;
			Step(S,Before);
			TestEqual(TEXT("the stationary player is safe until the line arrives"),S.Stats.Hurt,0);
			if (bRing) { TestEqual(TEXT("the ring travels nine meters per second"),P.RingRadius(P.Progress()),810.f,.1f); }
			else { TestEqual(TEXT("the beam has not crossed the axis yet"),P.SweepYaw(P.Progress()),-4.4253f,.05f); }
			Jump=S;
			Jump.Input.Hero.Z=160;
			Step(Jump,24);
			Jump.Input.Hero.Z=92;
			Step(S,12);
			TestTrue(TEXT("a grounded contact applies the specified damage once"),S.Stats.Hurt==1 &&
				FMath::IsNearlyEqual(S.Stats.DamageTaken,(bRing?24.f:21.f)*DamageScale(S.Room),.01f));
			const int32 Frames=FMath::RoundToInt(Duration*120)+2;
			for (FSimulation* Run:{&Escape,&Wall,&Jump,&Edge}) { Step(*Run,Frames); }
			TestTrue(TEXT("stepping out, taking the gap, jumping at contact and standing behind cargo are safe"),
				Escape.Stats.Hurt==0 && Wall.Stats.Hurt==0 && Jump.Stats.Hurt==0);
			TestEqual(TEXT("contact just inside the danger side still hurts"),Edge.Stats.Hurt,1);
			for (int32 I=0;I<Frames && Repeat.Mobs[0].Act==EAct::Cast;++I)
			{
				const FParcel& Live=Repeat.Mobs[0];
				const float Angle=bRing?0.f:Live.SweepYaw(Live.Progress());
				const float Distance=bRing?FMath::Min(2500.f,Live.RingRadius(Live.Progress())):900.f;
				Repeat.Input.Hero=Live.Origin+FRotator(0,Angle,0).Vector()*Distance+FVector(0,0,92);
				Step(Repeat,1);
			}
			TestTrue(TEXT("remaining in contact past the ordinary invulnerability window still costs one hit"),
				Repeat.Stats.Hurt==1 && Repeat.Mobs[0].Act==EAct::Rest && Repeat.Protection==0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossLowCleanup,"PixelShift.Pressure.BossLowCleanup",Flags)
	bool FBossLowCleanup::RunTest(const FString&)
	{
		for (const bool bRing:{false,true})
		{
			FSimulation S=BossLane(bRing?EBossForm::Overlord:EBossForm::Press,bRing?3:2);
			Step(S,150);
			if (!TestTrue(TEXT("the attack is live before cleanup"),S.Mobs[0].Act==EAct::Cast)) { return false; }
			FSimulation Clear=S, Defeat=S;
			S.BossFlags=7;
			S.Mobs[0].HP=1;
			Place(S,EKind::Whale,FVector(1450,950,0));
			S.Owned.Add(int32(EPerk::Drone));
			for (const EShot Type:{EShot::Drop,EShot::Bolt})
			{
				FFlight& F=S.Flights.AddDefaulted_GetRef();
				F.Sender=EKind::Boss;
				F.Type=Type;
				F.Pos=FVector(-500,0,92);
				F.Damage=20;
				F.Life=F.Span=2.f;
			}
			Step(S,1);
			TestTrue(TEXT("a late support kill removes every live boss attack on the lethal step"),
				S.bBossDown && !S.Boss() && S.Flights.IsEmpty() && S.State==EState::Fight);
			Step(S,450);
			TestEqual(TEXT("no delayed contact during cleanup of the remaining enemies"),S.Stats.Hurt,0);
			Clear.Mobs.Reset();
			Step(Clear,1);
			TestTrue(TEXT("an empty floor ends all attacks before the first boss pick"),Clear.Flights.IsEmpty() &&
				!Clear.Boss() && Clear.State==EState::Cleared && Clear.BossPick==1 && !Clear.CanStartEndless());
			Defeat.HP=1;
			Step(Defeat,155);
			TestTrue(TEXT("no lingering low hazard on defeat"),Defeat.State==EState::Defeat &&
				Defeat.Mobs[0].Act!=EAct::Cast && Defeat.Flights.IsEmpty());
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSupportLimits,"PixelShift.Perks.SupportFormation",Flags)
	bool FSupportLimits::RunTest(const FString&)
	{
		FSimulation S=Isolated();
		S.Owned={int32(EPerk::Drone),int32(EPerk::Turret),int32(EPerk::DeathBurst),int32(EPerk::Arc)};
		S.ExtraRanks[int32(EPerk::Drone)]=MaxDrones-1;
		S.ExtraRanks[int32(EPerk::Turret)]=MaxTurrets-1;
		S.ExtraRanks[int32(EPerk::Arc)]=MaxArcs-1;
		for (int32 I=-2;I<=2;++I) { Place(S,EKind::Whale,FVector(725,I*145,0)); }
		TestTrue(TEXT("before the first key press the field is empty"),S.Turrets.IsEmpty());
		if (!TestTrue(TEXT("E places the first turret"),S.DeployTurret())) { return false; }
		FSimulation Covered=S;
		Covered.Boxes.Add({FVector(365,0,200),FVector(25,800,200),-1,true});
		Step(Covered,2);
		TestTrue(TEXT("camera cutaway never allows support shots through cover"),
			Covered.Stats.DroneHits==0 && Covered.Stats.TurretHits==0);
		Step(S,1);
		TSet<int32> Victims, Slots;
		for (const FFeedback& E:S.Events)
		{
			if (E.What!=EPulse::Burst) { continue; }
			if (E.PerkSource==EPerkSource::Drone)
			{
				TestTrue(TEXT("each drone has an independent visible origin"),E.EffectId>=0 && E.EffectId<MaxDrones &&
					E.End.Equals(S.DronePoint(E.EffectId),.01));
				Victims.Add(E.Who);
				Slots.Add(E.EffectId);
			}
			if (E.PerkSource==EPerkSource::Turret)
			{
				TestTrue(TEXT("the support ray begins at the rotating port"),S.Turrets.Num()==1 &&
					E.End.Equals(S.Turrets[0].Muzzle(),.01) && E.EffectId==S.Turrets[0].Id);
			}
		}
		TestTrue(TEXT("the swarm splits targets, and turret fire is independent and nonrecursive"),
			Slots.Num()==MaxDrones && Victims.Num()==MaxDrones && S.Stats.DroneHits==MaxDrones &&
			S.Stats.TurretHits==1 && S.Stats.ArcHits==0 && S.Stats.DroneDamage==Balance::DroneDamage*MaxDrones);
		if (!TestEqual(TEXT("one installation per press"),S.Turrets.Num(),1)) { return false; }
		const int32 First=S.Turrets[0].Id;
		Step(S,130);
		TestEqual(TEXT("standing still cannot stack installations"),S.Turrets.Num(),1);
		for (int32 I=0;I<10;++I)
		{
			S.Input.Hero=FVector(-1200+I%5*500,I<5?-720:720,92);
			const int32 Before=S.Stats.Deployments;
			Step(S,135);
			TestEqual(TEXT("movement alone never deploys"),S.Stats.Deployments,Before);
			TestTrue(TEXT("an explicit new deployment succeeds"),S.DeployTurret());
		}
		if (!TestTrue(TEXT("manual casts replace only the oldest at ten installations"),
			S.Turrets.Num()==10 && S.Stats.Deployments==11 && S.Turrets[0].Id!=First)) { return false; }
		const TArray<FTurret> Installed=S.Turrets;
		Step(S,110);
		TestFalse(TEXT("overlap at ten cannot recall an old turret"),S.DeployTurret());
		S.Room=1;
		S.Mobs.Reset();
		Step(S,1);
		S.Delay=0;
		Step(S,1);
		if (!TestTrue(TEXT("the next wave inherits all ten"),S.Wave==1 && S.Turrets.Num()==10)) { return false; }
		for (int32 I=0;I<Installed.Num();++I)
		{
			TestTrue(TEXT("all installations retain their position and order"),
				S.Turrets[I].Id==Installed[I].Id && S.Turrets[I].Pos==Installed[I].Pos);
		}
		S.State=EState::Choice;
		S.Wave=1;
		for (const EPerk P:{EPerk::Drone,EPerk::Arc,EPerk::Turret})
		{
			S.Offer[0]=int32(P);
			TestFalse(TEXT("a stale offer cannot exceed the visible rank limit"),S.Choose(0));
		}
		S.Start(4141,ETool::Falcon);
		TestTrue(TEXT("restart clears ten installations and capacity"),S.Turrets.IsEmpty() && S.TurretCount()==0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTurretBoss,"PixelShift.Perks.TurretBoss",Flags)
	bool FTurretBoss::RunTest(const FString&)
	{
		FSimulation S=Isolated();
		S.Owned={int32(EPerk::Turret),int32(EPerk::Precision),int32(EPerk::Thunder)};
		S.Input.Hero=FVector(-1650,-1250,92);
		if (!TestTrue(TEXT("place at the far side of the map"),S.DeployTurret())) { return false; }
		Place(S,EKind::Whale,FVector(-1450,-850,0));
		Place(S,EKind::Boss,FVector(1350,1150,0));
		FSimulation Blocked=S;
		Blocked.Boxes.Add({FVector(-50,-50,250),FVector(100,100,250),-1.f,true});
		FSimulation Alone=Blocked;
		Alone.Mobs.RemoveAt(0);
		Step(Alone,24);
		TestTrue(TEXT("a wall blocks the muzzle even when cut away by the camera"),
			Alone.Stats.TurretHits==0 && Alone.Stats.BossDamage==0.f &&
			!Alone.Events.ContainsByPredicate([](const FFeedback& E){ return E.PerkSource==EPerkSource::Turret; }));
		Step(Blocked,1);
		TestTrue(TEXT("cover allows a nearby visible ordinary target"),
			Blocked.Stats.TurretHits==1 && Blocked.Mobs[0].HP==5000.f-Balance::TurretDamage && Blocked.Stats.BossDamage==0.f);
		Blocked.Boxes.Reset();
		Step(Blocked,130);
		TestTrue(TEXT("the next shot returns to the visible boss"),
			Blocked.Stats.TurretHits==2 && Blocked.Stats.BossDamage==Balance::TurretDamage);
		Step(S,1);
		const FFeedback* Hit=S.Events.FindByPredicate([](const FFeedback& E){ return E.PerkSource==EPerkSource::Turret; });
		TestTrue(TEXT("remote boss takes priority over the nearby enemy"),
			S.Stats.TurretHits==1 && S.Stats.BossDamage==Balance::TurretDamage && S.Mobs[0].HP==5000.f);
		TestTrue(TEXT("real port to body, without weak point bonus or thunder"),
			Hit && Hit->What==EPulse::Burst && Hit->Who==S.Mobs[1].Id && Hit->Pos.Equals(S.Mobs[1].Center(),.01) &&
			Hit->End.Equals(S.Turrets[0].Muzzle(),.01) && FVector::Dist(Hit->End,Hit->Pos)>TurretRange &&
			S.Stats.BossCoreHits==0 && S.Stats.Criticals==0 && S.Stats.ThunderHits==0);
		Alone.Boxes.Reset();
		Alone.Mobs[0].Type=EKind::Whale;
		Step(Alone,24);
		TestEqual(TEXT("ordinary enemies still require ordinary range"),Alone.Stats.TurretHits,0);
		return true;
	}
}
#endif
