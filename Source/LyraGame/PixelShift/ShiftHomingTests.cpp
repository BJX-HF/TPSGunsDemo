#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftHomingTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FSimulation Lane(ETool Device)
	{
		FSimulation S;
		S.Start(219,Device);
		S.bDisableSupplies=true;
		S.Boxes.Reset();
		S.Pending.Reset();
		S.Mobs.Reset();
		S.Owned={int32(EPerk::SplitShot),int32(EPerk::SeekingShot)};
		S.Input.Hero=FVector(-60,0,92);
		S.Input.View=FVector(-120,0,96);
		S.Input.Origin=FVector(0,0,96);
		S.Input.Ray=FVector::ForwardVector;
		return S;
	}

	static int32 Target(FSimulation& S,double Y)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=EKind::Whale;
		P.Pos=FVector(900,Y,0);
		P.Yaw=180;
		P.HP=P.MaxHP=2000;
		P.Action(EAct::Rest,10);
		return P.Id;
	}

	static void Step(FSimulation& S,bool bFire=false)
	{
		FInput Input=S.Input;
		Input.bFire=bFire;
		S.Tick(MaxStepSeconds,Input);
	}

	static void ResolvePair(FSimulation& S)
	{
		for (int32 I=0;I<90 && (!S.Stats.SecondaryHits || !S.Stats.Hits[int32(S.Current)]);++I) { Step(S); }
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIndependentPair,"PixelShift.Direct.HomingPair",Flags)
	bool FIndependentPair::RunTest(const FString&)
	{
		for (ETool Device : {ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S=Lane(Device);
			const int32 Left=Target(S,-235);
			const int32 Right=Target(S,235);
			TestEqual(TEXT("Empty center ray"),S.Aim().Mob,INDEX_NONE);
			Step(S,true);
			if (!TestEqual(TEXT("One trigger launches a pair"),S.Flights.Num(),2)) { continue; }
			const TArray<FFlight> Pair=S.Flights;
			TestTrue(TEXT("Primary and secondary both launched"),Pair[0].bSecondary!=Pair[1].bSecondary);
			ResolvePair(S);
			for (const FFlight& F : Pair)
			{
				const double Sign=F.bSecondary?1.:-1.;
				const int32 Victim=F.bSecondary?Right:Left;
				const double Speed=Device==ETool::Falcon?7800.:Device==ETool::Gemini?CoinSpeed:VortexSpeed;
				TestEqual(TEXT("Symmetric launch yaw"),F.LaunchAxis.Rotation().Yaw,Sign*7.,.01);
				TestEqual(TEXT("Both beams retain seeking speed"),F.Velocity.Size(),Speed,.01);
				TestTrue(TEXT("Independent body lock"),F.bSeeking && !F.bSeekCore && F.SeekTarget==Victim);
				TestTrue(TEXT("Each beam turns outward"),F.bTurned && Sign*F.Velocity.Rotation().Yaw>7.);
				TestTrue(TEXT("Each flight directly damages its own target"),S.Events.ContainsByPredicate([&](const FFeedback& E)
				{
					return E.FlightId==F.Id && E.Who==Victim && E.Amount>0 && !E.bVortexTick &&
						E.bSecondary==F.bSecondary && (E.What==EPulse::Hit || E.What==EPulse::Core);
				}));
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArcTakeover,"PixelShift.Direct.ArcTakeover",Flags)
	bool FArcTakeover::RunTest(const FString&)
	{
		for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S=Lane(Device);
			const int32 Id=Target(S,2000);
			Step(S,true);
			if (!TestEqual(TEXT("pair in flight"),S.Flights.Num(),2)) { return false; }
			const FFlight Start=S.Flights[1];
			TestTrue(TEXT("no capture leaves the normal arc active without a homing credit"),
				Start.SplitPath.Length>0 && Start.SplitPath.Active() && !Start.bTurned && !S.Stats.SeekingTurns);
			S.Mobs[0].Pos.Y=365.;
			Step(S);
			const FFlight Locked=S.Flights[1];
			TestTrue(TEXT("a visible target takes over at the current point on the curve"),
				Locked.SeekTarget==Id && Locked.bTurned && Locked.SplitPath.bCaptured &&
				Locked.SplitPath.Length==Start.SplitPath.Length &&
				Locked.Velocity.Rotation().Yaw>Start.Velocity.Rotation().Yaw);
			S.Mobs[0].Pos.Y=2000.;
			Step(S);
			const FFlight& Released=S.Flights[1];
			TestTrue(TEXT("loss of lock keeps the current tangent without restarting the curve"),
				Released.SeekTarget==INDEX_NONE && !Released.SplitPath.Active() &&
				Released.Velocity.Equals(Locked.Velocity,.001) &&
				Released.Pos.Equals(Locked.Pos+Locked.Velocity*MaxStepSeconds,.001));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSharedCore,"PixelShift.Direct.HomingCore",Flags)
	bool FSharedCore::RunTest(const FString&)
	{
		for (ETool Device : {ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S=Lane(Device);
			S.Owned.Add(int32(EPerk::Arc));
			const int32 Victim=Target(S,0);
			Target(S,400); // In arc range, clear of both flights and vortex contact.
			TestTrue(TEXT("Direct view of weak point"),S.Aim().bCore);
			Step(S,true);
			TestEqual(TEXT("Two guided shots"),S.Flights.Num(),2);
			for (const FFlight& F : S.Flights)
			{
				TestTrue(TEXT("Both lock the aimed weak point"),F.bSeeking && F.bSeekCore && F.SeekTarget==Victim);
				TestTrue(TEXT("Both bend inwards"),F.bTurned && FMath::Abs(F.Velocity.Rotation().Yaw)<7.);
			}
			ResolvePair(S);
			TestEqual(TEXT("Only primary receives weak point damage"),S.Stats.Criticals,1);
			TestEqual(TEXT("Only primary triggers chain"),S.Stats.ArcHits,1);
			TestTrue(TEXT("Secondary makes ordinary direct contact"),S.Events.ContainsByPredicate([Victim](const FFeedback& E)
			{
				return E.Who==Victim && E.What==EPulse::Hit && E.bSecondary && !E.bVortexTick && E.Amount>0;
			}));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBodyLock,"PixelShift.Direct.HomingRetarget",Flags)
	bool FBodyLock::RunTest(const FString&)
	{
		for (ETool Device : {ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (bool bReplace : {false,true})
		{
			FSimulation S=Lane(Device);
			int32 Victim=Target(S,0);
			if (!bReplace) { S.Input.Ray=(S.Mobs[0].Center()+FVector(0,0,60)-S.Input.View).GetSafeNormal(); }
			TestEqual(TEXT("Launch ray hits original enemy"),S.Aim().Mob,0);
			TestEqual(TEXT("Launch aim distinguishes body and core"),S.Aim().bCore,bReplace);
			Step(S,true);
			for (const FFlight& F : S.Flights)
			{
				TestTrue(TEXT("Initial lock matches trigger"),F.bSeeking && F.SeekTarget==Victim && F.bSeekCore==bReplace);
			}
			if (bReplace)
			{
				S.Mobs.Reset();
				Victim=Target(S,0);
			}
			S.Input.Ray=FVector::ForwardVector;
			TestTrue(TEXT("Current reticle sees a weak point"),S.Aim().bCore);
			Step(S);
			TestEqual(TEXT("Both still in flight"),S.Flights.Num(),2);
			for (const FFlight& F : S.Flights)
			{
				TestTrue(TEXT("Later aim cannot grant a weak point"),F.bSeeking && F.SeekTarget==Victim && !F.bSeekCore);
			}
			ResolvePair(S);
			TestTrue(TEXT("Both make contact"),S.Stats.Hits[int32(Device)]>0 && S.Stats.SecondaryHits>0);
			TestEqual(TEXT("No unearned weak point hit"),S.Stats.Criticals,0);
		}
		return true;
	}
}
#endif
