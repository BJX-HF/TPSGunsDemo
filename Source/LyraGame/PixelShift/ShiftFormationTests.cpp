#include "ShiftRules.h"
#include "ShiftBalance.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftFormationTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static bool NextChoice(FSimulation& S,int32 Slot)
	{
		// Clear the live batch; keep the eight waiting behind the opening choice.
		S.Mobs.Reset();
		if (S.Stats.OpeningCard!=INDEX_NONE) { S.Pending.Reset(); }
		S.Tick(MaxStepSeconds,S.Input);
		if (S.State!=EState::Cleared) { return false; }
		S.Delay=0;
		S.Tick(MaxStepSeconds,S.Input);
		if (!S.InWaveDraft() || !S.Choose(Slot)) { return false; }
		S.Delay=0;
		S.Tick(MaxStepSeconds,S.Input);
		return S.State==EState::Fight;
	}

	static bool SecondWave(FSimulation& S,int32 Seed,int32 Projectile,int32 Route)
	{
		S.Start(Seed,ETool::Falcon);
		S.Boxes.Reset();
		S.bDisableSupplies=true;
		S.Input.Hero=FVector(0,0,92);
		S.Input.View=FVector(-120,0,92);
		S.Input.Origin=FVector(45,0,92);
		return NextChoice(S,Projectile) && NextChoice(S,Route) && S.Wave==1;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrder,"PixelShift.Pressure.FormationOrder",Flags)
	bool FOrder::RunTest(const FString&)
	{
		TSet<int32> Triples;
		for (int32 Seed=-8;Seed<=192;++Seed)
		{
			EFormation Last=EFormation::Standard;
			uint32 Seen=0;
			int32 Phrase=0, Count=0;
			for (int32 Room=0;Room<CampaignRooms+31;++Room)
			{
				for (int32 Wave=0;Wave<WavesInRoom(Room);++Wave)
				{
					const EFormation Pattern=FormationFor(Seed,Room,Wave);
					if ((Room==0 && Wave==0) || IsBossRoom(Room))
					{
						if (!TestTrue(TEXT("intro and bosses keep their own entries"),Pattern==EFormation::Standard)) { return false; }
						continue;
					}
					if (!TestTrue(TEXT("consecutive encounters differ through the endless transition"),
						Pattern!=EFormation::Standard && Pattern!=Last && Pattern==FormationFor(Seed,Room,Wave))) { return false; }
					Last=Pattern;
					Seen|=1u<<int32(Pattern);
					Phrase=4*Phrase+int32(Pattern);
					if (++Count%3==0)
					{
						if (!TestEqual(TEXT("three different tests before a repeat"),Seen,14u)) { return false; }
						if (Count==3) { Triples.Add(Phrase); }
						Seen=0;
						Phrase=0;
					}
				}
			}
		}
		TestEqual(TEXT("all six orders occur across fresh runs"),Triples.Num(),6);
		FSimulation Preview;
		Preview.Start(710002,ETool::Falcon,true);
		Preview.Enter(1);
		TestTrue(TEXT("the practice area stays independent"),Preview.Formation==EFormation::Standard && !Preview.bFormationPlaced);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPatterns,"PixelShift.Pressure.FormationPlay",Flags)
	bool FPatterns::RunTest(const FString&)
	{
		struct FExample { int32 Seed; EFormation Pattern; };
		constexpr FExample Cases[]={{710002,EFormation::Column},{710001,EFormation::Pincer},{710006,EFormation::Escort}};
		for (const FExample& Case:Cases)
		{
			FSimulation S;
			if (!TestTrue(TEXT("a normal draft reaches the planned second wave"),
				SecondWave(S,Case.Seed,0,1) && S.Formation==Case.Pattern && S.bFormationPlaced &&
				S.Mobs.Num()>=3 && S.Remaining()==15 && S.Stats.WavesStarted==2)) { return false; }
			for (int32 Choice=0;Choice<3;++Choice)
			{
				FSimulation Other;
				if (!TestTrue(TEXT("the same seed never counterpicks a loadout"),
					SecondWave(Other,Case.Seed,Choice,Choice) && Other.Formation==S.Formation &&
					Other.bFormationPlaced && Other.Mobs.Num()==S.Mobs.Num())) { return false; }
				for (int32 I=0;I<3;++I)
				{
					TestTrue(TEXT("changing builds at the same location leaves attack lanes alone"),
						S.Mobs[I].Pos.Equals(Other.Mobs[I].Pos,.01) && S.Mobs[I].Type==Other.Mobs[I].Type);
				}
			}
			// Isolate the real opening group so reinforcements cannot mask a bad lane.
			S.Pending.Reset();
			S.Mobs.SetNum(3);
			const auto Gap=[&S](int32 A,int32 B){return FVector::Distance(S.Mobs[A].Center(),S.Mobs[B].Center());};
			if (Case.Pattern==EFormation::Column)
			{
				TestTrue(TEXT("all three runners fit a single area contact"),Gap(0,1)<SplashReach && Gap(0,2)<SplashReach &&
					Gap(1,2)<SplashReach && S.Mobs[0].Type==EKind::Runner && S.Mobs[1].Type==EKind::Runner &&
					S.Mobs[2].Type==EKind::Runner);
				for (int32 I=0;I<480 && S.Mobs[0].Act!=EAct::Tell;++I) { S.Tick(MaxStepSeconds,S.Input); }
				if (!TestTrue(TEXT("the point runner reaches a readable attack"),S.Mobs[0].Act==EAct::Tell)) { return false; }
				FSimulation Evade=S;
				const FVector Axis=(S.Mobs[0].Target-S.Mobs[0].Origin).GetSafeNormal2D();
				const FVector Step(-Axis.Y*3.2,Axis.X*3.2,0.);
				for (int32 I=0;I<125 && !S.Stats.Hurt;++I)
				{
					S.Tick(MaxStepSeconds,S.Input);
					Evade.Input.Hero+=Step;
					Evade.Tick(MaxStepSeconds,Evade.Input);
				}
				TestTrue(TEXT("standing loses health, a sideways move after the tell avoids the first impact"),
					S.Stats.Hurt>0 && Evade.Stats.Hurt==0 && Evade.Input.Hero.Z==92.);
			}
			else if (Case.Pattern==EFormation::Pincer)
			{
				const FVector A=(S.Mobs[0].Pos-S.Input.Hero).GetSafeNormal2D();
				const FVector B=(S.Mobs[1].Pos-S.Input.Hero).GetSafeNormal2D();
				TestTrue(TEXT("one throw cannot clear both arms; either arm can be approached"),
					FVector::DotProduct(A,B)<0 && Gap(0,1)>ArcRange && Gap(1,2)>ArcRange &&
					S.Mobs[0].IsCharger() && S.Mobs[1].IsCharger() && S.Mobs[2].Type==EKind::Bee);
				for (int32 I=0;I<400;++I) { S.Tick(MaxStepSeconds,S.Input); }
				TestTrue(TEXT("both attackers reach a real dash"),S.Mobs[0].Shots>0 && S.Mobs[1].Shots>0);
			}
			else
			{
				TestTrue(TEXT("shooters on opposite sides can be reached via the lead target"),
					S.Mobs[0].IsCharger() && S.Mobs[1].Type==EKind::Bee && S.Mobs[2].Type==EKind::Bee &&
					Gap(0,1)<ArcRange && Gap(0,2)<ArcRange && Gap(1,2)>ArcRange);
				for (int32 I=0;I<400;++I) { S.Tick(MaxStepSeconds,S.Input); }
				TestTrue(TEXT("the melee lead and both shooters threaten a stationary player"),
					S.Stats.Attacks[int32(EKind::Runner)]>0 && S.Stats.Attacks[int32(EKind::Bee)]>=2);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlacement,"PixelShift.Pressure.FormationSafety",Flags)
	bool FPlacement::RunTest(const FString&)
	{
		int32 Seen=0;
		for (const int32 Room:{1,2,3,5,7,10,13,15,25})
		for (int32 Seed=710001;Seed<=710024;++Seed)
		for (const FVector& Hero:{FVector(-1260,0,92),FVector(1700,1500,92),FVector(0,0,92)})
		{
			FSimulation S;
			S.Seed=Seed;
			S.Input.Hero=Hero;
			S.bRequest=!S.IsEndless() && Seed%2!=0;
			S.Turrets.Add({31,FVector(440,805,0),0,0,0});
			S.Boxes.Add({FVector(1090,-310,43),FVector(48,48,43),1.f,false,ESupply::Health});
			S.Enter(Room);
			int32 Counts[KindCount]={};
			for (EKind Type:WaveList(Room,0)) { ++Counts[int32(Type)]; }
			if (S.bExpress) { ++Counts[int32(EKind::Rush)]; }
			for (int32 I=0;I<S.Mobs.Num();++I)
			{
				const auto& P=S.Mobs[I];
				--Counts[int32(P.Type)];
				if (!TestTrue(TEXT("all entries honour the carried position, cover and installations"),
					S.Input.Hero==Hero && S.Passable(P.Pos,Kind(P.Type).Radius,S.Boxes) &&
					FVector::DistSquared2D(P.Pos,Hero)>=570.*570. &&
					FVector::Dist2D(P.Pos,S.Turrets[0].Pos)>=Kind(P.Type).Radius+80.f)) { return false; }
				if (S.bFormationPlaced && I<3)
				{
					TestTrue(TEXT("a placed front is visible without cutting cover"),
						S.Visible(Hero,P.Pos+FVector(0,0,Kind(P.Type).Eye.Z)));
				}
			}
			if (S.bFormationPlaced) { Seen|=1<<int32(S.Formation); }
			for (EKind Type:S.Pending) { --Counts[int32(Type)]; }
			for (int32 Left:Counts) { if (!TestEqual(TEXT("front order preserves the entire roster"),Left,0)) { return false; } }
			if (!TestTrue(TEXT("no split charge team or missing express target"),
				(!S.bExpress || (S.Mobs.Num()>1 && S.Mobs[1].Type==EKind::Rush)) && S.Mobs.Num()>=3 &&
				S.Remaining()==S.Stats.WaveBudget && S.Mobs.Num()<=Balance::MaxLive[FMath::Min(Room,3)])) { return false; }
			for (int32 I=0;I<S.Pending.Num();++I)
			{
				if (S.Pending[I]!=EKind::Skater) { continue; }
				if (!TestTrue(TEXT("skater trios remain contiguous in the queue"),S.Pending.IsValidIndex(I+2) &&
					S.Pending[I+1]==EKind::Skater && S.Pending[I+2]==EKind::Skater)) { return false; }
				I+=2;
			}
		}
		TestEqual(TEXT("all formations are viable in the shipped layouts"),Seen,14);
		return true;
	}
}
#endif
