#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftDirectTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 StepsPerSecond=120;
	constexpr float TargetHP=600.f;
	constexpr EShot Shape[]={EShot::Tag,EShot::Coin,EShot::Wave};

	static void Lane(FSimulation& S,ETool ToolId)
	{
		S.Start(1947,ToolId);
		S.Boxes.Reset();
		S.Mobs.Reset();
		S.Input.Hero=FVector(-60,0,92);
		S.Input.View=FVector(-120,0,96);
		S.Input.Origin=FVector(0,0,96);
		S.Input.Ray=FVector::ForwardVector;
	}

	static void Target(FSimulation& S,double X,double Y)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=EKind::Whale;
		P.Pos=FVector(X,Y,0);
		P.HP=TargetHP;
		P.Yaw=0;
		P.Ready=20;
		P.Action(EAct::Rest,20);
	}

	static void Advance(FSimulation& S,int32 Steps=1,bool bFire=false)
	{
		FInput Controls=S.Input;
		Controls.bFire=bFire;
		for (int32 I=0;I<Steps;++I) { S.Tick(1.f/StepsPerSecond,Controls); }
	}

	static const FFlight* StationaryVortex(FSimulation& S)
	{
		for (int32 I=0;I<StepsPerSecond;++I)
		{
			const FFlight* F=S.Flights.FindByPredicate([](const FFlight& Shot)
			{
				return Shot.Type==EShot::Wave && !Shot.bSecondary;
			});
			if (!F || F->bStationary) { return F; }
			Advance(S);
		}
		return nullptr;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectSplit,"PixelShift.Direct.Split",Flags)
	bool FShiftDirectSplit::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			const int32 Index=int32(Device);
			const FMachine& Gear=Tool(Device);
			FSimulation S;
			Lane(S,Device);
			S.Owned={int32(EPerk::SplitShot)};
			// Outside the main path and inside the right-hand payload.
			const double Y=Device==ETool::Tide ? 238. : 650.*FMath::Tan(FMath::DegreesToRadians(14.));
			Target(S,650,Y);
			if (Device==ETool::Gemini) { Target(S,650,345); }
			TestEqual(TEXT("center aim misses the side target"),S.Aim().Mob,INDEX_NONE);
			if (Device==ETool::Tide)
			{
				TestTrue(TEXT("the reach hint includes the side vortex"),S.CanSweep(S.Mobs[0]));
				FSimulation Hidden=S;
				Hidden.Boxes.Add({FVector(325,145,96),FVector(80,70,96),-1.f});
				TestFalse(TEXT("the reach hint respects cover on the side ray"),Hidden.CanSweep(Hidden.Mobs[0]));
			}
			Advance(S,1,true);
			if (!TestEqual(TEXT("one main and two side flights"),S.Flights.Num(),3)) { continue; }
			const FFlight* Primary=S.Flights.FindByPredicate([](const FFlight& F){ return !F.bSecondary; });
			if (!TestNotNull(TEXT("main flight exists"),Primary)) { continue; }
			TestEqual(TEXT("two extra flights per trigger"),S.Stats.SplitFlights,2);
			TestEqual(TEXT("one charge spent"),S.Count(),Gear.Capacity-1);
			TestEqual(TEXT("one trigger counted"),S.Stats.Fired[Index],1);
			bool bLeft=false;
			int32 RightFlight=INDEX_NONE;
			for (const FFlight& F:S.Flights)
			{
				TestTrue(TEXT("all three flights use the original weapon shape"),F.Type==Shape[Index]);
				if (!F.bSecondary) { continue; }
				const double Angle=FMath::FindDeltaAngleDegrees(Primary->Velocity.Rotation().Yaw,F.Velocity.Rotation().Yaw);
				bLeft|=FMath::IsNearlyEqual(Angle,-14.,.05);
				if (FMath::IsNearlyEqual(Angle,14.,.05)) { RightFlight=F.Id; }
				TestEqual(TEXT("side-flight base damage"),F.Damage,Gear.Base*.35f,.01f);
			}
			TestTrue(TEXT("fans out 14 degrees to each side"),bLeft && RightFlight!=INDEX_NONE);
			for (int32 I=0;I<72 && !S.Stats.SecondaryHits;++I) { Advance(S); }
			if (Device==ETool::Tide) { Advance(S,12); }
			TestEqual(TEXT("only the side shot hits"),S.Stats.SecondaryHits,1);
			TestEqual(TEXT("secondary statistic records the actual damage"),S.Stats.SecondaryDamage,Gear.Base*.35f,.01f);
			TestEqual(TEXT("side shot damages its own target"),S.Mobs[0].HP,TargetHP-Gear.Base*.35f,.01f);
			TestEqual(TEXT("side shot does not add marks"),S.Mobs[0].Stamps,0);
			const FFeedback* SideHit=S.Events.FindByPredicate([&S](const FFeedback& E)
			{
				return E.What==EPulse::Hit && E.Who==S.Mobs[0].Id && E.bSecondary;
			});
			TestTrue(TEXT("side shot feedback refers to the side flight"),SideHit &&
				SideHit->FlightId==RightFlight && SideHit->Device==Device);
			if (Device==ETool::Tide)
			{
				TestEqual(TEXT("crossing the victim does not repeat damage on successive substeps"),S.Stats.VortexHits,1);
			}
			if (Device==ETool::Gemini)
			{
				TestTrue(TEXT("side coin does not push"),S.Mobs[0].Pos.Equals(FVector(650,Y,0),.01));
				TestEqual(TEXT("side coin does not produce splash damage"),S.Mobs[1].HP,TargetHP,.01f);
			}
		}

		FSimulation S;
		Lane(S,ETool::Gemini);
		S.Owned={int32(EPerk::SplitShot)};
		Target(S,480,0);
		FSimulation Empty=S;
		Empty.Count()=1;
		Advance(S,1,true);
		for (int32 I=0;I<30 && S.InTransit();++I) { Advance(S); }
		TestTrue(TEXT("side coins are still traveling"),S.Flights.ContainsByPredicate([](const FFlight& F)
		{
			return F.bSecondary && F.Life>0;
		}));
		TestEqual(TEXT("the main coin applies its usual marks"),S.TotalMarked(),1);
		TestTrue(TEXT("a side coin does not queue a manual refill"),S.Reload() && !S.bPending && S.Refill>0);
		Advance(Empty,1,true);
		Advance(Empty,46);
		TestTrue(TEXT("a side coin does not queue an empty refill"),Empty.Stats.Queued==0 &&
			!Empty.bPending && Empty.Refill>0 && Empty.Stats.Recalls==1 &&
			Empty.Flights.ContainsByPredicate([](const FFlight& F){ return F.bSecondary && F.Life>0; }));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectHeavy,"PixelShift.Direct.Heavy",Flags)
	bool FShiftDirectHeavy::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation Plain;
			Lane(Plain,Device);
			// Each fixture sits just outside the original collision envelope.
			const double Offsets[]={95.,105.,215.};
			Target(Plain,620,Offsets[int32(Device)]);
			if (Device==ETool::Tide) { Plain.Mobs[0].Type=EKind::Runner; }
			TestEqual(TEXT("center aim misses the graze target"),Plain.Aim().Mob,INDEX_NONE);
			FSimulation Heavy=Plain;
			Heavy.Owned={int32(EPerk::HeavyShot)};
			Advance(Plain,1,true);
			Advance(Heavy,1,true);
			if (!TestEqual(TEXT("heavy shot keeps one payload"),Heavy.Flights.Num(),1)) { continue; }
			TestEqual(TEXT("render and hit volume share the heavy scale"),Heavy.Flights[0].SizeScale,1.6f,.01f);
			TestEqual(TEXT("heavy shot counted"),Heavy.Stats.HeavyFlights,1);
			const float HeavyDamage=Heavy.Flights[0].Damage;
			TestEqual(TEXT("heavy shot increases base damage by 25 percent"),HeavyDamage,Tool(Device).Base*1.25f,.01f);
			Advance(Plain,43);
			for (int32 I=0;I<75 && Heavy.Stats.Damage==0;++I) { Advance(Heavy); }
			TestEqual(TEXT("normal payload misses"),Plain.Mobs[0].HP,TargetHP,.01f);
			TestEqual(TEXT("larger payload lands a real graze"),Heavy.Mobs[0].HP,TargetHP-HeavyDamage,.01f);
			TestEqual(TEXT("graze preserves main payload marks"),Heavy.Mobs[0].Stamps,Tool(Device).Stamps);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectSeeking,"PixelShift.Direct.Seeking",Flags)
	bool FShiftDirectSeeking::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation Plain;
			Lane(Plain,Device);
			Target(Plain,720,Device==ETool::Tide ? 290. : 145.);
			FSimulation S=Plain;
			S.Owned={int32(EPerk::SeekingShot)};
			FSimulation Covered=S;
			// This side wall leaves the crosshair ray open but hides the off-axis target
			// until the cast has passed it.
			Covered.Boxes.Add({FVector(450,65,96),FVector(400,15,96),-1.f});
			FSimulation Outside=S;
			Outside.Mobs[0].Pos=FVector(500,580,0);
			TestEqual(TEXT("seeking fixture starts outside straight aim"),S.Aim().Mob,INDEX_NONE);
			TestFalse(TEXT("side wall hides the off-axis target"),Covered.Visible(Covered.Input.Origin,Covered.Mobs[0].Center()));
			for (FSimulation* Sim:{&Plain,&S,&Covered,&Outside})
			{
				Advance(*Sim,1,true);
			}
			if (!TestEqual(TEXT("one seeking payload"),S.Flights.Num(),1)) { continue; }
			TestTrue(TEXT("flight exposes seeking for rendering"),S.Flights[0].bSeeking);
			const double SpeedLimit[]={165.,145.,280.};
			const double FirstTurn=FMath::Abs(S.Flights[0].Velocity.Rotation().Yaw);
			TestTrue(TEXT("first step cannot snap to the target"),FirstTurn<=SpeedLimit[int32(Device)]/StepsPerSecond+.05);
			for (FSimulation* Sim:{&Plain,&Covered,&Outside})
			{
				Advance(*Sim,90);
			}
			for (int32 I=0;I<90 && S.Stats.Damage==0;++I) { Advance(S); }
			TestTrue(TEXT("cast steers when the off-axis target is visible"),S.Stats.SeekingTurns>0);
			TestEqual(TEXT("ordinary shot misses the side target"),Plain.Mobs[0].HP,TargetHP,.01f);
			TestEqual(TEXT("seeking cast converts a miss into a hit"),S.Mobs[0].HP,TargetHP-Tool(Device).Base,.01f);
			TestEqual(TEXT("hit credited after steering"),S.Stats.SeekingHits,1);
			TestEqual(TEXT("cover prevents target acquisition"),Covered.Stats.SeekingTurns,0);
			TestEqual(TEXT("seeking cannot damage the covered target"),Covered.Mobs[0].HP,TargetHP,.01f);
			TestEqual(TEXT("no guided hit counted through cover"),Covered.Stats.SeekingHits,0);
			TestEqual(TEXT("seeking ignores a target outside the initial cone"),Outside.Stats.SeekingTurns,0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftGuidedVortex,"PixelShift.Direct.GuidedVortex",Flags)
	bool FShiftGuidedVortex::RunTest(const FString&)
	{
		for (const double Y:{-250.,250.})
		{
			FSimulation InRange;
			Lane(InRange,ETool::Tide);
			InRange.Owned={int32(EPerk::SeekingShot)};
			Target(InRange,760,Y);
			Advance(InRange,1,true);
			const FFlight* Settled=StationaryVortex(InRange);
			TestTrue(TEXT("guided vortex brakes within the acquired enemy's reach"),Settled &&
				FVector::Dist2D(Settled->Pos,InRange.Mobs[0].Pos)<Settled->VortexRadius());
			TestTrue(TEXT("steering moves the wind to either side of the crosshair"),InRange.Stats.SeekingTurns>0 &&
				InRange.Stats.VortexHits>0 && InRange.TotalMarked()==0);
		}
		FSimulation Far;
		Lane(Far,ETool::Tide);
		Far.Owned={int32(EPerk::SeekingShot)};
		Target(Far,1230,250);
		Advance(Far,1,true);
		const FFlight* FarVortex=StationaryVortex(Far);
		TestEqual(TEXT("a target beyond eleven meters cannot pull the flight aside"),Far.Stats.SeekingTurns,0);
		TestTrue(TEXT("wind travels eleven meters into empty space and stops there"),FarVortex &&
			FVector::Dist2D(FarVortex->Pos,FVector(1100,0,96))<2.);
		Advance(Far,30);
		TestEqual(TEXT("far target receives no periodic damage"),Far.Stats.VortexHits,0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexArrival,"PixelShift.Direct.VortexArrival",Flags)
	bool FShiftVortexArrival::RunTest(const FString&)
	{
		FSimulation Guided;
		Lane(Guided,ETool::Tide);
		Target(Guided,520,0);
		FSimulation Straight=Guided;
		Guided.Owned={int32(EPerk::SeekingShot)};
		for (FSimulation* Sim:{&Straight,&Guided})
		{
			Advance(*Sim,1,true);
			Sim->Mobs[0].Pos.X=820;
			for (int32 I=0;I<80 && !Sim->Flights.IsEmpty() && !Sim->Flights[0].bStationary;++I)
			{
				Sim->Mobs[0].Pos+=FVector(1,1,0);
				Advance(*Sim);
			}
			const FFlight* Wind=StationaryVortex(*Sim);
			if (!TestNotNull(TEXT("the wind settles within its travel budget"),Wind)) { return false; }
			const FVector Planted=Wind->Pos;
			if (Sim==&Guided)
			{
				TestTrue(TEXT("tracking updates distance while the enemy retreats"),Planted.X>620. &&
					FVector::Distance(Planted,Sim->Mobs[0].Center())<160. && Wind->Travelled<=SweepRange+.01f);
			}
			else { TestTrue(TEXT("unguided wind keeps the original aim point"),Planted.Equals(FVector(520,0,96),.05)); }
			Sim->Mobs[0].Pos+=FVector(150,150,0);
			Advance(*Sim,36);
			TestTrue(TEXT("a planted wind never follows the target"),Sim->Flights.Num()==1 &&
				Sim->Flights[0].Pos.Equals(Planted,.01) && Sim->Flights[0].Velocity.IsNearlyZero());
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexBrake,"PixelShift.Direct.VortexBrake",Flags)
	bool FShiftVortexBrake::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini})
		{
			FSimulation S;
			Lane(S,Device);
			Target(S,720,0);
			Advance(S,1,true);
			for (int32 I=0;I<70 && !S.Stats.Damage;++I) { Advance(S); }
			TestTrue(TEXT("direct hits by other tools never slow"),S.Stats.Damage>0 &&
				S.Stats.SlowHits==0 && S.Mobs[0].SlowLeft==0.f);
			if (Device==ETool::Gemini) { TestTrue(TEXT("coin still pushes"),S.Mobs[0].PushLeft>0); }
		}
		for (const int32 Y:{0,140})
		{
			FSimulation S;
			Lane(S,ETool::Tide);
			Target(S,680,Y);
			Advance(S,1,true);
			for (int32 I=0;I<70 && !S.Stats.VortexHits;++I) { Advance(S); }
			if (!TestTrue(TEXT("first contact begins braking"),S.Stats.VortexHits==1 && S.Flights.Num()==1 &&
				S.Flights[0].BrakeLeft>0 && S.Mobs[0].SlowLeft>0)) { return false; }
			const FVector Start=S.Flights[0].Pos;
			double Speed=S.Flights[0].Velocity.Size();
			for (int32 I=0;I<8;++I)
			{
				Advance(S);
				const double Next=S.Flights[0].Velocity.Size();
				TestTrue(TEXT("vortex decelerates on every substep"),Next<Speed);
				Speed=Next;
			}
			const FVector Parked=S.Flights[0].Pos;
			TestTrue(TEXT("even an off-axis hit stops within sixty centimeters"),S.Flights[0].bStationary &&
				S.Flights[0].Velocity.IsNearlyZero() && FVector::Distance(Start,Parked)<=60.01);
			Advance(S,24);
			TestTrue(TEXT("braking preserves contact cooldown and planted position"),
				S.Flights[0].Pos.Equals(Parked,.01) && S.Stats.VortexTicks==1);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexRim,"PixelShift.Direct.VortexRim",Flags)
	bool FShiftVortexRim::RunTest(const FString&)
	{
		FSimulation Rim;
		Lane(Rim,ETool::Tide);
		Target(Rim,1200,0);
		Rim.Owned={int32(EPerk::SeekingShot)};
		FSimulation Beyond=Rim;
		Beyond.Mobs[0].Pos.X=1320;
		FSimulation Covered=Rim;
		Covered.Boxes.Add({FVector(1140,0,96),FVector(12,250,96),-1.f});
		for (FSimulation* Sim:{&Rim,&Beyond,&Covered})
		{
			const bool bReachable=Sim==&Rim;
			TestEqual(TEXT("the reach hint covers only the unblocked rim"),Sim->CanSweep(Sim->Mobs[0]),bReachable);
			Advance(*Sim,1,true);
			const FFlight* Wind=StationaryVortex(*Sim);
			TestTrue(TEXT("the eye brakes at contact or reaches eleven meters if clear"),Wind &&
				(bReachable?Wind->Pos.X<SweepRange:Wind->Pos.Equals(FVector(SweepRange,0,96),.05)) &&
				Wind->Travelled<=SweepRange+.01f && Wind->SeekTarget==INDEX_NONE);
			Advance(*Sim,36);
			TestEqual(TEXT("rim damage agrees with the hint"),Sim->Stats.VortexHits>0,bReachable);
			TestEqual(TEXT("rim slow requires the same line of sight"),Sim->Stats.SlowHits>0,bReachable);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectStack,"PixelShift.Direct.Stack",Flags)
	bool FShiftDirectStack::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			Lane(S,Device);
			S.Owned={int32(EPerk::SplitShot),int32(EPerk::HeavyShot),int32(EPerk::SeekingShot)};
			Target(S,720,145);
			Advance(S,1,true);
			TestEqual(TEXT("three upgrades still produce three flights"),S.Flights.Num(),3);
			TestEqual(TEXT("all upgrades still cost one charge"),S.Count(),Tool(Device).Capacity-1);
			for (const FFlight& F:S.Flights)
			{
				TestTrue(TEXT("each split payload can seek"),F.bSeeking);
				TestEqual(TEXT("each split payload grows"),F.SizeScale,1.6f,.01f);
				const float Damage=Tool(Device).Base*(F.bSecondary?.35f:1.25f);
				TestEqual(TEXT("growing the side shots keeps their damage share"),F.Damage,Damage,.01f);
				if (Device==ETool::Tide)
				{
					TestEqual(TEXT("side remains smaller after applying the heavy radius"),F.VortexRadius(),
						145.f*1.6f*(F.bSecondary?.62f:1.f),.01f);
				}
			}
			if (Device==ETool::Tide)
			{
				TestEqual(TEXT("a stack still counts as one vortex shot"),S.Stats.VortexShots,1);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectPierce,"PixelShift.Direct.FalconPierce",Flags)
	bool FShiftDirectPierce::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Falcon);
		S.Owned={int32(EPerk::FalconPierce)};
		for (const double X:{390.,750.,1120.}) { Target(S,X,0); }
		FSimulation Covered=S;
		Covered.Boxes.Add({FVector(570,0,96),FVector(18,200,96),-1.f});
		const float Base=Tool(ETool::Falcon).Base;
		Advance(S,1,true);
		if (!TestEqual(TEXT("the launcher emitted one piercing flight"),S.Flights.Num(),1)) { return false; }
		const int32 FlightId=S.Flights[0].Id;
		Advance(S,26);
		TestEqual(TEXT("first target takes ordinary damage"),S.Mobs[0].HP,TargetHP-Base,.01f);
		TestEqual(TEXT("second target takes piercing damage"),S.Mobs[1].HP,TargetHP-Base*.65f,.01f);
		TestEqual(TEXT("third target is beyond the pierce limit"),S.Mobs[2].HP,TargetHP,.01f);
		TestEqual(TEXT("one pierce contact counted"),S.Stats.PierceHits,1);
		TestEqual(TEXT("pierce statistics track only the second hit's damage"),S.Stats.PierceDamage,Base*.65f,.01f);
		TestEqual(TEXT("one charge spent"),S.Count(),Tool(ETool::Falcon).Capacity-1);
		const FFeedback* First=S.Events.FindByPredicate([&S](const FFeedback& E)
		{
			return E.What==EPulse::Hit && E.Who==S.Mobs[0].Id;
		});
		const FFeedback* Second=S.Events.FindByPredicate([](const FFeedback& E){ return E.bPierced; });
		TestTrue(TEXT("pierce feedback connects both contacts of the same flight"),First && Second &&
			!First->bPierced && Second->Who==S.Mobs[1].Id && Second->FlightId==FlightId &&
			Second->End.Equals(First->Pos,.01) && Second->Pos.X>Second->End.X);
		Advance(Covered,1,true);
		Advance(Covered,26);
		TestEqual(TEXT("wall does not stop the initial hit before it"),Covered.Mobs[0].HP,TargetHP-Base,.01f);
		TestEqual(TEXT("pierce cannot hit through a wall"),Covered.Mobs[1].HP,TargetHP,.01f);
		TestEqual(TEXT("blocked pierce does no extra damage"),Covered.Stats.PierceHits,0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPierceTiming,"PixelShift.Direct.PierceTiming",Flags)
	bool FShiftPierceTiming::RunTest(const FString&)
	{
		FSimulation Solo;
		Lane(Solo,ETool::Falcon);
		Solo.Owned={int32(EPerk::FalconPierce)};
		Target(Solo,390,0);
		FSimulation Pair=Solo;
		Target(Pair,915,145);
		FSimulation Covered=Pair;
		Covered.Boxes.Add({FVector(620,73,96),FVector(20,42,96),-1.f});

		Advance(Solo,1,true);
		Advance(Solo,2);
		TestTrue(TEXT("a lone impact immediately releases manual reload"),Solo.Stats.Hits[0]==1 &&
			!Solo.InTransit() && Solo.Reload() && !Solo.bPending && Solo.Stats.Queued==0 && Solo.Stats.Recalls==1);
		TestFalse(TEXT("a lone target produces no invented second contact"),
			Solo.Events.ContainsByPredicate([](const FFeedback& E){ return E.bPierced; }));

		for (FSimulation* S:{&Pair,&Covered})
		{
			Advance(*S,1,true);
			TestTrue(TEXT("R before impact still queues"),S->Reload() && S->bPending && S->Stats.Recalls==0);
			Advance(*S,2);
			TestTrue(TEXT("only the travel to the first target holds the queue"),
				S->Stats.Hits[0]>0 && !S->InTransit() && S->bPending);
			Advance(*S);
			TestTrue(TEXT("one request settles once on the next substep"),!S->bPending &&
				S->Stats.Queued==1 && S->Stats.Recalls==1 && S->Refill>0);
		}
		TestTrue(TEXT("the rear hit joins the very same quick refill"),
			Pair.Stats.PierceHits==1 && Pair.Stats.Returned==2 && Pair.Stats.Quick==1 && Pair.TotalMarked()==0);
		TestEqual(TEXT("the rear target takes one hit and one return"),
			Pair.Mobs[1].HP,TargetHP-Tool(ETool::Falcon).Base*.65f-Pair.Refund(1,2),.01f);
		TestTrue(TEXT("a wall interrupts the corrected path to the back row"),
			Covered.Stats.PierceHits==0 && Covered.Stats.Returned==1 && Covered.Mobs[1].HP==TargetHP);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPierceDirection,"PixelShift.Direct.PierceDirection",Flags)
	bool FShiftPierceDirection::RunTest(const FString&)
	{
		FSimulation Straight;
		Lane(Straight,ETool::Falcon);
		Straight.Owned={int32(EPerk::FalconPierce)};
		Target(Straight,390,0);
		Target(Straight,900,330);
		FSimulation Guided=Straight;
		Guided.Owned.Add(int32(EPerk::SeekingShot));
		FSimulation Side=Guided;
		Side.Mobs[1].Pos=FVector(390,350,0);
		FSimulation Aligned=Guided;
		Target(Aligned,1500,0);
		for (FSimulation* S:{&Straight,&Guided,&Side,&Aligned})
		{
			Advance(*S,1,true);
			Advance(*S,8);
		}
		TestEqual(TEXT("the ordinary flash stays in the original lane"),Straight.Stats.PierceHits,0);
		TestTrue(TEXT("seeking extends the rear cone"),Guided.Stats.PierceHits==1 && Guided.Mobs[1].HP<TargetHP);
		TestEqual(TEXT("seeking cannot turn a pierce sideways"),Side.Stats.PierceHits,0);
		TestTrue(TEXT("a target directly behind takes priority over a closer angled target"),
			Aligned.Stats.PierceHits==1 && Aligned.Mobs[1].HP==TargetHP && Aligned.Mobs[2].HP<TargetHP);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectShockwave,"PixelShift.Direct.GeminiShockwave",Flags)
	bool FShiftDirectShockwave::RunTest(const FString&)
	{
		FSimulation Plain;
		Lane(Plain,ETool::Gemini);
		Target(Plain,500,0);
		Target(Plain,500,330);
		FSimulation S=Plain;
		S.Owned={int32(EPerk::GeminiShockwave)};
		FSimulation Covered=S;
		Covered.Boxes.Add({FVector(440,165,96),FVector(90,16,96),-1.f});
		for (FSimulation* Sim:{&Plain,&S,&Covered})
		{
			Advance(*Sim,1,true);
			Advance(*Sim,42);
		}
		TestEqual(TEXT("surviving direct target takes a twelve-point aftershock"),S.Mobs[0].HP,Plain.Mobs[0].HP-12.f,.01f);
		const FFeedback* Aftershock=S.Events.FindByPredicate([&S](const FFeedback& E)
		{
			return E.What==EPulse::Burst && E.Who==S.Mobs[0].Id && E.Device==ETool::Gemini;
		});
		TestTrue(TEXT("the direct aftershock has its own burst feedback"),Aftershock && Aftershock->Amount==12.f);
		TestTrue(TEXT("main coin still pushes on direct impact"),S.Mobs[0].Pos.X>500.);
		TestEqual(TEXT("splash target is outside the ordinary blast"),Plain.Mobs[1].HP,TargetHP,.01f);
		TestEqual(TEXT("shockwave reaches the wider band"),S.Mobs[1].HP,TargetHP-48.f,.01f);
		TestEqual(TEXT("shockwave does not carry an extra mark"),S.Mobs[1].Stamps,0);
		TestEqual(TEXT("shockwave stops at cover"),Covered.Mobs[1].HP,TargetHP,.01f);
		TestEqual(TEXT("one shockwave per main impact"),S.Stats.Shockwaves,1);
		TestEqual(TEXT("direct aftershock damage is tracked separately"),S.Stats.ShockDirectDamage,12.f,.01f);
		TestEqual(TEXT("shockwave records the expanded area's damage"),S.Stats.ShockwaveDamage,48.f,.01f);
		TestEqual(TEXT("cover contributes no shockwave damage"),Covered.Stats.ShockwaveDamage,0.f,.01f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexStorm,"PixelShift.Direct.TideStorm",Flags)
	bool FShiftVortexStorm::RunTest(const FString&)
	{
		FSimulation Plain;
		Lane(Plain,ETool::Tide);
		Target(Plain,600,0);
		FSimulation Storm=Plain;
		Storm.Owned={int32(EPerk::TideStorm)};
		for (FSimulation* S:{&Plain,&Storm})
		{
			Advance(*S,1,true);
			if (!TestTrue(TEXT("one moving vortex leaves at 18 meters per second"),S->Flights.Num()==1 &&
				!S->Flights[0].bStationary && FMath::IsNearlyEqual(S->Flights[0].Pos.X,15.,.5))) { return false; }
			const int32 FlightId=S->Flights[0].Id;
			const FFlight* Landed=StationaryVortex(*S);
			TestTrue(TEXT("aimed vortex plants on the near side after impact"),Landed && Landed->Id==FlightId &&
				Landed->Pos.X<S->Mobs[0].Pos.X && FVector::Dist2D(Landed->Pos,S->Mobs[0].Pos)<Landed->VortexRadius());
			TestEqual(TEXT("vortex uses one charge"),S->Count(),5);
			Advance(*S,121);
			TestTrue(TEXT("both winds remain for the first second of their stay"),S->Flights.Num()==1);
			TestTrue(TEXT("standing in a planted vortex takes one impact and smaller ticks"),S->Stats.VortexHits>=4 &&
				S->Stats.VortexHits<=6 && S->Stats.VortexTicks==S->Stats.VortexHits-1 &&
				FMath::IsNearlyEqual(S->Stats.VortexTickDamage,26.f*S->Stats.VortexTicks,.01f) &&
				FMath::IsNearlyEqual(S->Stats.VortexDamage,40.f+S->Stats.VortexTickDamage,.01f));
			Advance(*S,9);
		}
		TestTrue(TEXT("the ordinary vortex expires after its 1.05-second stay"),Plain.Flights.IsEmpty());
		TestTrue(TEXT("the specialization extends this same wind"),Storm.Flights.Num()==1 && Storm.Stats.Storms==1);
		const float HPAtNormalExpiry=Plain.Mobs[0].HP;
		Advance(Plain,73);
		Advance(Storm,73);
		TestTrue(TEXT("the longer 1.65-second stay ends as well"),Storm.Flights.IsEmpty());
		TestEqual(TEXT("an expired wind cannot deal further damage"),Plain.Mobs[0].HP,HPAtNormalExpiry,.01f);
		TestTrue(TEXT("extra time grants more actual vortex damage"),Storm.Mobs[0].HP<Plain.Mobs[0].HP &&
			Storm.Stats.StormDamage>0 && Storm.Stats.VortexDamage>Plain.Stats.VortexDamage);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexCover,"PixelShift.Direct.VortexCover",Flags)
	bool FShiftVortexCover::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Tide);
		Target(S,640,0);
		S.Boxes.Add({FVector(535,0,96),FVector(20,250,96),-1.f});
		TestEqual(TEXT("the cover stands in the aim path"),S.Aim().Box,0);
		TestFalse(TEXT("the aim hint excludes a protected target"),S.CanSweep(S.Mobs[0]));
		Advance(S,1,true);
		const FFlight* Wind=StationaryVortex(S);
		TestTrue(TEXT("the vortex stops on this side of the wall"),Wind && Wind->Pos.X<=515. && Wind->Pos.X>250. &&
			Wind->Pos.Y==0.);
		Advance(S,132);
		TestTrue(TEXT("the wall prevents every periodic hit on its far side"),S.Mobs[0].HP==TargetHP &&
			S.Stats.VortexHits==0 && S.Stats.SlowHits==0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexCoreAndSlow,"PixelShift.Direct.VortexCoreAndSlow",Flags)
	bool FShiftVortexCoreAndSlow::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Tide);
		Target(S,580,0);
		S.Mobs[0].Type=EKind::Runner;
		S.Mobs[0].Yaw=180.f;
		S.Input.Origin.Z=S.Input.View.Z=Kind(EKind::Runner).Eye.Z;
		TestTrue(TEXT("the aim fixture targets the weak point from the front"),S.Aim().bCore);
		Advance(S,1,true);
		for (int32 I=0;I<80 && S.Stats.VortexHits==0;++I) { Advance(S); }
		const float Base=Tool(ETool::Tide).Base;
		TestEqual(TEXT("first hit on the aimed weak point deals critical damage"),S.Mobs[0].HP,TargetHP-Base*1.65f,.01f);
		TestEqual(TEXT("the aimed weak-point hit counts once"),S.Stats.Criticals,1);
		TestTrue(TEXT("vortex hits immediately slow the target"),S.Mobs[0].SlowLeft>0.f && S.Stats.SlowHits==1);
		Advance(S,10);
		TestTrue(TEXT("no extra damage between periodic ticks"),S.Stats.VortexHits==1 && S.Mobs[0].SlowLeft>0.f);
		Advance(S,22);
		TestEqual(TEXT("subsequent periodic hit deals ordinary damage"),S.Mobs[0].HP,TargetHP-Base*1.65f-26.f,.01f);
		TestEqual(TEXT("periodic damage does not repeat the initial critical"),S.Stats.Criticals,1);
		TestTrue(TEXT("periodic hit refreshes the slow"),S.Mobs[0].SlowLeft>.25f && S.Stats.SlowHits==2);
		S.Mobs[0].Pos.Y=550.;
		S.Mobs[0].Pace=300;
		S.Mobs[0].Ready=20;
		S.Mobs[0].Action(EAct::Chase,20.f);
		FSimulation Unslowed=S;
		Unslowed.Mobs[0].SlowLeft=0;
		const FVector Exit=S.Mobs[0].Pos;
		const float HP=S.Mobs[0].HP;
		Advance(S,18);
		Advance(Unslowed,18);
		TestEqual(TEXT("slow reduces the moving target's speed by 40 percent"),
			FVector::Dist2D(S.Mobs[0].Pos,Exit),FVector::Dist2D(Unslowed.Mobs[0].Pos,Exit)*.6,.4);
		Advance(S,28);
		TestTrue(TEXT("leaving the vortex stops damage and lets slow expire"),S.Mobs[0].HP==HP &&
			S.Mobs[0].SlowLeft==0.f && S.Stats.SlowHits==2);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexPrecision,"PixelShift.Direct.VortexPrecision",Flags)
	bool FShiftVortexPrecision::RunTest(const FString&)
	{
		FSimulation Plain;
		Lane(Plain,ETool::Tide);
		Target(Plain,800,0);
		FParcel& Kiosk=Plain.Mobs[0];
		Kiosk.Type=EKind::Boss;
		Kiosk.Yaw=180.f;
		Plain.Input.Origin.Z=Plain.Input.View.Z=Kiosk.Core().Z;
		if (!TestTrue(TEXT("the crosshair is on the front of the kiosk"),Plain.Aim().bCore)) { return false; }
		FSimulation Precision=Plain;
		Precision.Owned={int32(EPerk::Precision)};
		FSimulation Rear=Precision;
		Rear.Mobs[0].Yaw=0;
		for (FSimulation* Sim:{&Plain,&Precision,&Rear})
		{
			Advance(*Sim,1,true);
			for (int32 I=0;I<120 && Sim->Stats.VortexHits<2;++I) { Advance(*Sim); }
			TestEqual(TEXT("impact followed by one damage tick"),Sim->Stats.VortexHits,2);
			TestTrue(TEXT("a stationary boss receives no movement slow"),Sim->Stats.SlowHits==0 && Sim->Mobs[0].SlowLeft==0.f);
		}
		const float Base=Tool(ETool::Tide).Base;
		TestEqual(TEXT("one precision rank only affects the initial core contact"),
			Precision.Stats.VortexDamage-Plain.Stats.VortexDamage,.35f*Base,.01f);
		TestEqual(TEXT("a rear shot gets no bonus"),Rear.Stats.VortexDamage,Base+26.f,.01f);
		TestTrue(TEXT("boss impact and tick counters only include health lost"),Precision.Stats.BossCoreHits==1 &&
			Precision.Stats.GuidedCores==0 && Precision.Stats.VortexTicks==1 &&
			FMath::IsNearlyEqual(Precision.Stats.BossCoreDamage,80.f,.01f) &&
			FMath::IsNearlyEqual(Precision.Stats.BossDamage,106.f,.01f) &&
			FMath::IsNearlyEqual(Precision.Stats.VortexTickDamage,26.f,.01f));
		TestTrue(TEXT("the first hit and later ticks have distinct feedback"),
			Precision.Stats.Criticals==1 && Precision.Events.ContainsByPredicate([](const FFeedback& E)
			{
				return E.What==EPulse::Core && !E.bVortexTick && E.Source==EKind::Boss && E.Device==ETool::Tide;
			}) && Precision.Events.ContainsByPredicate([](const FFeedback& E)
			{
				return E.What==EPulse::Hit && E.bVortexTick && E.Source==EKind::Boss && E.Device==ETool::Tide;
			}));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexGuidedCore,"PixelShift.Direct.VortexGuidedCore",Flags)
	bool FShiftVortexGuidedCore::RunTest(const FString&)
	{
		FSimulation Plain;
		Lane(Plain,ETool::Tide);
		Target(Plain,800,120);
		Plain.Mobs[0].Type=EKind::Boss;
		Plain.Mobs[0].Yaw=180.f;
		Plain.Input.Origin.Z=Plain.Input.View.Z=Plain.Mobs[0].Center().Z;
		if (!TestTrue(TEXT("crosshair grazes the body and misses the core"),Plain.Aim().Mob==0 && !Plain.Aim().bCore))
		{
			return false;
		}
		FSimulation Guided=Plain;
		Guided.Owned={int32(EPerk::SeekingShot)};
		FSimulation Rear=Guided;
		Rear.Mobs[0].Yaw=0;
		FSimulation Aimed=Guided;
		Aimed.Mobs[0].Pos.Y=0;
		for (FSimulation* Sim:{&Plain,&Guided,&Rear,&Aimed})
		{
			Advance(*Sim,1,true);
			for (int32 I=0;I<120 && Sim->Stats.VortexHits<2;++I) { Advance(*Sim); }
			const bool bCore=Sim==&Guided || Sim==&Aimed;
			TestEqual(TEXT("one real core contact at most"),Sim->Stats.BossCoreHits,int32(bCore));
			TestEqual(TEXT("only the assisted correction is credited to tracking"),Sim->Stats.GuidedCores,int32(Sim==&Guided));
			TestEqual(TEXT("the following tick stays ordinary"),Sim->Stats.BossDamage,bCore?92.f:66.f,.01f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexFeedback,"PixelShift.Direct.VortexFeedback",Flags)
	bool FShiftVortexFeedback::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Tide);
		Target(S,600,0);
		S.Mobs[0].HP=90.f;
		Advance(S,1,true);
		for (int32 I=0;I<80 && !S.Stats.VortexHits;++I) { Advance(S); }
		if (!TestTrue(TEXT("first contact has normal flash and animation"),S.Stats.VortexHits==1 &&
			S.Mobs[0].HP==50.f && S.Mobs[0].Flash==.082f && S.Mobs[0].SinceHit==0.f)) { return false; }
		Advance(S,29);
		FSimulation Concurrent=S;
		Concurrent.Mobs[0].Flash=.082f;
		Concurrent.Mobs[0].SinceHit=0.f;
		Advance(Concurrent);
		TestTrue(TEXT("tick cannot erase a recent strong contact"),Concurrent.Stats.VortexTicks==1 &&
			Concurrent.Mobs[0].Flash>.07f && Concurrent.Mobs[0].SinceHit>0.f);
		Advance(S);
		TestTrue(TEXT("a tick is quiet and does not replay the full body recoil"),S.Stats.VortexTicks==1 &&
			S.Mobs[0].HP==24.f && S.Mobs[0].Flash==.022f && S.Mobs[0].SinceHit>.24f);
		Advance(S,31);
		TestTrue(TEXT("third contact finishes the target and caps tick credit at remaining life"),
			S.Stats.Kills==1 && S.Stats.VortexTicks==2 && S.Stats.VortexTickDamage==50.f &&
			S.Stats.VortexDamage==90.f && S.Stats.Damage==90.f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftEndlessScaling,"PixelShift.Rules.EndlessScaling",Flags)
	bool FShiftEndlessScaling::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(78159,ETool::Tide);
		float Life=0,Damage=0;
		for (int32 N=0;N<32;++N)
		{
			S.Enter(CampaignRooms+N);
			const float Next=HealthScale(S.Room,EKind::Runner);
			TestEqual(TEXT("endless arena advances every wave"),ArenaIndex(S.Room),N%3);
			TestEqual(TEXT("endless enemy count grows to its cap"),S.Remaining(),FMath::Min(10+N,EndlessMobCap));
			TestTrue(TEXT("health and attack keep growing even after the count caps"),
				Next>Life && DamageScale(S.Room)>Damage && S.Mobs[0].MaxHP>Kind(EKind::Runner).Life);
			TestTrue(TEXT("new enemies begin at full health"),S.Mobs[0].Ratio()==1.f);
			TestEqual(TEXT("endless uses one wave and no boss"),WavesInRoom(S.Room),1);
			Life=Next;
			Damage=DamageScale(S.Room);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexIndependentTicks,"PixelShift.Direct.VortexIndependentTicks",Flags)
	bool FShiftVortexIndependentTicks::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Tide);
		S.Owned={int32(EPerk::SplitShot)};
		Target(S,390,0);
		Advance(S,1,true);
		Advance(S,19);
		TSet<int32> HitFlights;
		for (const FFeedback& E:S.Events)
		{
			if (E.What==EPulse::Hit && E.Device==ETool::Tide && E.Who==S.Mobs[0].Id) { HitFlights.Add(E.FlightId); }
		}
		TestTrue(TEXT("the same target can take the first hit from all three separate winds"),HitFlights.Num()==3 &&
			S.Stats.VortexHits==3 && S.Stats.SecondaryHits==2);
		TestEqual(TEXT("distinct winds apply one hit apiece within a quarter-second"),
			S.Mobs[0].HP,TargetHP-Tool(ETool::Tide).Base*1.7f,.01f);

		FSimulation Offset;
		Lane(Offset,ETool::Tide);
		Target(Offset,390,0);
		Target(Offset,435,0);
		Advance(Offset,1,true);
		for (int32 I=0;I<45 && Offset.Stats.VortexHits==0;++I) { Advance(Offset); }
		TestTrue(TEXT("the front target enters before the rear target"),Offset.Stats.VortexHits==1 &&
			Offset.Mobs[0].HP<TargetHP && Offset.Mobs[1].HP==TargetHP);
		Advance(Offset,17);
		TestTrue(TEXT("a new target can enter while the earlier target is on cooldown"),Offset.Stats.VortexHits==2 &&
			Offset.Mobs[0].HP==TargetHP-Tool(ETool::Tide).Base && Offset.Mobs[0].HP==Offset.Mobs[1].HP);
		return true;
	}
}
#endif
