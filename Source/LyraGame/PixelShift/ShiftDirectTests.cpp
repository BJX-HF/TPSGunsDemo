#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftDirectTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 StepsPerSecond=120;
	constexpr float TargetHP=600.f;
	constexpr EShot Shape[]={EShot::Shot,EShot::Coin,EShot::Wave};

	static void Lane(FSimulation& S,ETool ToolId)
	{
		S.Start(1947,ToolId);
		S.Pending.Reset();
		S.bDisableSupplies=true;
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
			const int32 Sides=Device==ETool::Tide?4:2;
			S.ExtraRanks[int32(EPerk::SplitShot)]=Sides-1;
			// Only the outer right lane reaches the target beyond the bend.
			const double Y=Device==ETool::Tide?206.:Device==ETool::Gemini?155.:115.;
			Target(S,650,Y);
			if (Device==ETool::Gemini) { Target(S,650,345); }
			TestEqual(TEXT("center aim misses the side target"),S.Aim().Mob,INDEX_NONE);
			if (Device==ETool::Tide)
			{
				TestTrue(TEXT("the reach hint includes the side vortex"),S.CanSweep(S.Mobs[0]));
				FSimulation Hidden=S;
				Hidden.Boxes.Add({FVector(325,70,96),FVector(25,30,96),-1.f});
				TestFalse(TEXT("the reach hint respects cover on the side ray"),Hidden.CanSweep(Hidden.Mobs[0]));
			}
			Advance(S,1,true);
			if (!TestEqual(TEXT("one main and all side flights"),S.Flights.Num(),Sides+1)) { continue; }
			const FFlight* Primary=S.Flights.FindByPredicate([](const FFlight& F){ return !F.bSecondary; });
			if (!TestNotNull(TEXT("main flight exists"),Primary)) { continue; }
			TestEqual(TEXT("one extra flight per rank"),S.Stats.SplitFlights,Sides);
			TestEqual(TEXT("one charge spent"),S.Count(),Gear.Capacity-1);
			TestEqual(TEXT("one trigger counted"),S.Stats.Fired[Index],1);
			bool bLeft=false;
			int32 RightFlight=INDEX_NONE;
			for (const FFlight& F:S.Flights)
			{
				TestTrue(TEXT("all flights use the original weapon shape"),F.Type==Shape[Index]);
				if (!F.bSecondary) { continue; }
				const double Angle=FMath::FindDeltaAngleDegrees(Primary->LaunchAxis.Rotation().Yaw,F.LaunchAxis.Rotation().Yaw);
				const double Outer=Sides==4?21.:14.;
				bLeft|=FMath::IsNearlyEqual(Angle,-Outer,.05);
				if (FMath::IsNearlyEqual(Angle,Outer,.05)) { RightFlight=F.Id; }
				TestEqual(TEXT("side-flight base damage"),F.Damage,Gear.Base*.35f,.01f);
			}
			TestTrue(TEXT("outer flights start symmetrically"),bLeft && RightFlight!=INDEX_NONE);
			for (int32 I=0;I<72 && !S.Stats.SecondaryHits;++I) { Advance(S); }
			if (Device==ETool::Tide) { Advance(S,12); }
			TestEqual(TEXT("only the side shot hits"),S.Stats.SecondaryHits,1);
			TestEqual(TEXT("secondary statistic records the actual damage"),S.Stats.SecondaryDamage,Gear.Base*.35f,.01f);
			TestEqual(TEXT("side shot damages its own target"),S.Mobs[0].HP,TargetHP-Gear.Base*.35f,.01f);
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
		S.ExtraRanks[int32(EPerk::SplitShot)]=MaxSplits-1;
		Target(S,580,0);
		FSimulation Empty=S;
		Empty.Count()=1;
		Advance(S,1,true);
		for (int32 I=0;I<30 && S.InTransit();++I) { Advance(S); }
		TestTrue(TEXT("side coins are still traveling"),S.Flights.ContainsByPredicate([](const FFlight& F)
		{
			return F.bSecondary && F.Life>0;
		}));
		const float HPBeforeReload=S.Mobs[0].HP;
		TestTrue(TEXT("R starts refill while the side coins travel"),S.Reload() && S.Refill>0);
		TestEqual(TEXT("refill leaves the hit target's health alone"),S.Mobs[0].HP,HPBeforeReload);
		Advance(Empty,1,true);
		Advance(Empty,46);
		TestTrue(TEXT("empty refill starts while the side coins keep traveling"),Empty.Refill>0 &&
			Empty.Flights.ContainsByPredicate([](const FFlight& F){ return F.bSecondary && F.Life>0; }));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftGeminiContacts,"PixelShift.Direct.GeminiContacts",Flags)
	bool FShiftGeminiContacts::RunTest(const FString&)
	{
		FSimulation Near;
		Lane(Near,ETool::Gemini);
		Near.Input.Hero=FVector(0,0,92);
		Near.Input.Origin=FVector(225,0,125);
		Near.Boxes.Add({FVector(195,0,100),FVector(6,400,100),-1.f});
		Near.Owned.Add(int32(EPerk::SplitShot));
		Near.ExtraRanks[int32(EPerk::SplitShot)]=9;
		Target(Near,100,0);
		Target(Near,80,155);
		Target(Near,253,0);
		TestEqual(TEXT("the blocked hand finds the near enemy first"),Near.Aim().Mob,0);
		Advance(Near,1,true);
		TestTrue(TEXT("one contact and no side coins beyond the wall"),Near.Flights.IsEmpty() &&
			Near.Stats.Hits[1]==1 && Near.Stats.SplitFlights==0 && Near.Mobs[0].PushLeft>0.f);
		TestEqual(TEXT("the main victim is excluded from splash"),Near.Mobs[0].HP,TargetHP-125.f,.01f);
		TestEqual(TEXT("the exposed neighbour takes a single splash"),Near.Mobs[1].HP,TargetHP-38.f,.01f);
		TestEqual(TEXT("the wall shields the other neighbour"),Near.Mobs[2].HP,TargetHP);

		FSimulation Fan;
		Lane(Fan,ETool::Gemini);
		Fan.Owned={int32(EPerk::HeavyShot),int32(EPerk::SplitShot)};
		Fan.ExtraRanks[int32(EPerk::HeavyShot)]=MaxHeavy-1;
		Fan.ExtraRanks[int32(EPerk::SplitShot)]=MaxSplits-1;
		Target(Fan,950,0);
		Advance(Fan,1,true);
		if (!TestEqual(TEXT("full fan clears the muzzle"),Fan.Flights.Num(),11)) { return false; }
		const int32 MainId=Fan.Flights[0].Id;
		Fan.WeaponCard=FWeaponCard{ETool::Falcon,FVector::ZeroVector};
		TestTrue(TEXT("switch keeps the same heavy rank on the new weapon"),Fan.PickWeapon() &&
			Fan.ProjectileScale()==11.f && Fan.AreaScale()==1.5f && Fan.Flights.Num()==11);
		for (const FFlight& F:Fan.Flights)
		{
			TestTrue(TEXT("every airborne coin keeps its launch scale"),F.Type==EShot::Coin && F.SizeScale==11.f);
		}
		Advance(Fan,50);
		int32 Landings=0;
		for (const FFeedback& E:Fan.Events)
		{
			if (E.What!=EPulse::Land) { continue; }
			++Landings;
			TestTrue(TEXT("only the primary splashes at the full launch radius"),
				E.FlightId==MainId && E.Device==ETool::Gemini && E.Amount==2860.f);
		}
		TestEqual(TEXT("one splash across all eleven coins"),Landings,1);
		TestTrue(TEXT("the expanded front contact still pushes and sides hit directly"),
			Fan.Stats.Hits[1]==1 && Fan.Stats.SecondaryHits>0 && Fan.Mobs[0].Pos.X>950.);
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
			const double Offsets[]={95.,154.,215.};
			Target(Plain,620,Offsets[int32(Device)]);
			if (Device==ETool::Tide) { Plain.Mobs[0].Type=EKind::Runner; }
			TestEqual(TEXT("center aim misses the graze target"),Plain.Aim().Mob,INDEX_NONE);
			FSimulation Heavy=Plain;
			Heavy.Owned={int32(EPerk::HeavyShot)};
			Advance(Plain,1,true);
			Advance(Heavy,1,true);
			if (!TestEqual(TEXT("heavy shot keeps one payload"),Heavy.Flights.Num(),1)) { continue; }
			TestEqual(TEXT("render and hit volume share the heavy scale"),Heavy.Flights[0].SizeScale,1.5f,.01f);
			TestEqual(TEXT("heavy shot counted"),Heavy.Stats.HeavyFlights,1);
			const float HeavyDamage=Heavy.Flights[0].Damage;
			TestEqual(TEXT("a wider shot retains base damage"),HeavyDamage,Tool(Device).Base,.01f);
			Advance(Plain,43);
			for (int32 I=0;I<75 && Heavy.Stats.Damage==0;++I) { Advance(Heavy); }
			TestEqual(TEXT("normal payload misses"),Plain.Mobs[0].HP,TargetHP,.01f);
			TestEqual(TEXT("larger payload lands a real graze"),Heavy.Mobs[0].HP,TargetHP-HeavyDamage,.01f);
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
			TestEqual(TEXT("seeking cast converts a miss into a hit"),S.Mobs[0].HP,TargetHP-Tool(Device).Base*SeekingScale,.01f);
			TestEqual(TEXT("hit credited after steering"),S.Stats.SeekingHits,1);
			TestEqual(TEXT("cover prevents target acquisition"),Covered.Stats.SeekingTurns,0);
			TestEqual(TEXT("seeking cannot damage the covered target"),Covered.Mobs[0].HP,TargetHP,.01f);
			TestEqual(TEXT("no guided hit counted through cover"),Covered.Stats.SeekingHits,0);
			TestEqual(TEXT("seeking ignores a target outside the initial cone"),Outside.Stats.SeekingTurns,0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftHomingCover,"PixelShift.Direct.HomingCover",Flags)
	bool FShiftHomingCover::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S;
			Lane(S,Device);
			S.Owned={int32(EPerk::SeekingShot),int32(EPerk::SplitShot)};
			S.ExtraRanks[int32(EPerk::SplitShot)]=MaxSplits-1;
			Target(S,900,255);
			FSimulation Crate=S;
			S.Boxes.Add({FVector(440,230,96),FVector(40,210,96),-1.f});
			Advance(S,1,true);
			TestEqual(TEXT("full fan launches before the wall"),S.Flights.Num(),11);
			for (const FFlight& F:S.Flights)
			{
				TestTrue(TEXT("a covered parcel cannot pull even a nearby split ray"),
					F.bSeeking && F.SeekTarget==INDEX_NONE && !F.bTurned);
			}
			Advance(S,95);
			TestTrue(TEXT("no steering behind a wall or contact through it"),
				S.Stats.SeekingTurns==0 && S.Stats.Damage==0);

			Crate.Boxes.Add({FVector(640,0,96),FVector(35,75,96),500.f});
			TestTrue(TEXT("an intentional supply shot has a clear path"),Crate.CanReachBox(Crate.Aim()));
			Advance(Crate,1,true);
			Advance(Crate,65);
			TestTrue(TEXT("a nearby enemy cannot divert the volley from a reachable box"),
				Crate.Stats.SeekingTurns==0 && Crate.Boxes[0].Health<500.f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftHeavyHoming,"PixelShift.Direct.HeavyHoming",Flags)
	bool FShiftHeavyHoming::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (const bool bAimCore:{false,true})
		for (int32 Rank=0;Rank<=MaxHeavy;++Rank)
		{
			FSimulation S;
			Lane(S,Device);
			S.Owned={int32(EPerk::SeekingShot),int32(EPerk::Thunder)};
			if (Rank)
			{
				S.Owned.Add(int32(EPerk::HeavyShot));
				S.ExtraRanks[int32(EPerk::HeavyShot)]=Rank-1;
			}
			Target(S,900,bAimCore?0:60);
			S.Mobs[0].Yaw=180.f;
			const FPick Aim=S.Aim();
			TestTrue(TEXT("the unpadded crosshair selects body or weak point"),Aim.Mob==0 && Aim.bAimedCore==bAimCore);
			FSimulation Blocked=S;
			Advance(S,1,true);
			if (!TestEqual(TEXT("the projectile is in flight"),S.Flights.Num(),1)) { return false; }
			const FFlight& F=S.Flights[0];
			TestTrue(TEXT("only the original crosshair grants a weak point"),
				F.bSeekCore==bAimCore && F.CoreTarget==(bAimCore?S.Mobs[0].Id:INDEX_NONE));
			TestEqual(TEXT("every rank changes the physical size"),F.SizeScale,1.f+Rank*.5f);
			for (int32 I=0;I<84 && !S.Stats.Hits[int32(Device)];++I) { Advance(S); }
			const float Base=Tool(Device).Base*.30f;
			TestEqual(TEXT("one real contact"),S.Stats.Hits[int32(Device)],1);
			TestEqual(TEXT("critical hits require manual aim"),S.Stats.Criticals,int32(bAimCore));
			TestEqual(TEXT("lightning also requires manual aim"),S.Stats.ThunderHits,int32(bAimCore));
			TestEqual(TEXT("size changes neither body, core nor lightning damage"),
				S.Stats.Damage,Base*(bAimCore?1.65f+.5f:1.f),.01f);
			if (Rank!=MaxHeavy) { continue; }
			Blocked.Boxes.Add({FVector(430,0,100),FVector(25,900,100),-1.f,true});
			Advance(Blocked,1,true);
			Advance(Blocked,90);
			TestTrue(TEXT("maximum size respects solid cover even when the camera cuts away the wall"),
				Blocked.Stats.Damage==0 && Blocked.Stats.SeekingTurns==0 && Blocked.Stats.ThunderHits==0);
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
				InRange.Stats.VortexHits>0);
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftOpeningDamage,"PixelShift.Direct.OpeningDamage",Flags)
	bool FShiftOpeningDamage::RunTest(const FString&)
	{
		for (const bool bFront:{false,true})
		{
			FSimulation S;
			Lane(S,ETool::Tide);
			Target(S,720,0);
			FParcel& Runner=S.Mobs[0];
			Runner.Type=EKind::Runner;
			const float Life=FMath::RoundToFloat(Kind(Runner.Type).Life*HealthScale(0,Runner.Type));
			Runner.MaxHP=Runner.HP=Life;
			Runner.Yaw=bFront?180.f:0.f;
			S.Input.Ray=(Runner.Center()-S.Input.View).GetSafeNormal();
			TestEqual(TEXT("a front aim resolves the weak point"),S.Aim().bCore,bFront);
			Advance(S,1,true);
			for (int32 I=0;I<72 && !S.Stats.VortexHits;++I) { Advance(S); }
			TestEqual(TEXT("a fresh runner survives either opening hit"),S.Stats.Kills,0);
			TestEqual(TEXT("one impact before any tick"),S.Stats.VortexHits,1);
			const float First=bFront?92.4f:56.f;
			const int32 Ticks=bFront?1:2;
			TestEqual(TEXT("opening health uses the early room scale once"),Life,95.f);
			TestEqual(TEXT("the first impact uses the actual facing"),S.Stats.VortexDamage,First,.01f);
			Advance(S,30*Ticks-1);
			TestTrue(TEXT("the runner lives until the final required tick"),S.Stats.Kills==0 && S.Stats.VortexTicks==Ticks-1);
			Advance(S);
			TestEqual(TEXT("weak point needs one tick and body needs two"),S.Stats.VortexTicks,Ticks);
			TestEqual(TEXT("only outstanding health counts as periodic damage"),S.Stats.VortexTickDamage,Life-First,.01f);
			TestEqual(TEXT("one cast defeats the runner once"),S.Stats.Kills,1);
		}
		FSimulation S;
		Lane(S,ETool::Gemini);
		S.Owned={int32(EPerk::Bounce)};
		Target(S,660,0);
		Target(S,660,390);
		S.Mobs[1].Type=EKind::Runner;
		S.Mobs[1].HP=FMath::RoundToFloat(Kind(EKind::Runner).Life*HealthScale(0,EKind::Runner));
		Advance(S,1,true);
		Advance(S,60);
		TestEqual(TEXT("ordinary coin body hit"),S.Mobs[0].HP,TargetHP-125.f,.01f);
		TestEqual(TEXT("one rebound cannot finish a fresh runner outside splash range"),S.Stats.Kills,0);
		TestEqual(TEXT("the first rebound retains half of the coin damage"),S.Stats.BounceDamage,62.5f,.01f);
		if (TestEqual(TEXT("both targets survived"),S.Mobs.Num(),2))
		{
			TestEqual(TEXT("a fresh runner retains the full remainder"),S.Mobs[1].HP,32.5f,.01f);
		}
		TestEqual(TEXT("neither coin contact applies slow"),S.Stats.SlowHits,0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexScreen,"PixelShift.Direct.VortexScreen",Flags)
	bool FShiftVortexScreen::RunTest(const FString&)
	{
		FSimulation Screen;
		Lane(Screen,ETool::Tide);
		Target(Screen,660,105);
		Target(Screen,980,0);
		FSimulation Clear=Screen;
		Clear.Mobs[0].Pos.Y=340;
		FSimulation Shielded=Screen;
		Shielded.Boxes.Add({FVector(650,55,96),FVector(350,10,96),-1.f});
		FSimulation Close=Screen;
		Close.Mobs[1].Pos.X=740;
		for (FSimulation* S:{&Screen,&Clear,&Shielded,&Close})
		{
			const bool bFront=S==&Screen || S==&Close;
			const bool bRear=S!=&Screen;
			TestEqual(TEXT("camera ray passes the front target"),S->Aim().Mob,1);
			TestEqual(TEXT("the visible front contact initiates braking"),S->CanSweep(S->Mobs[0]),bFront);
			TestEqual(TEXT("the rear target must be within the stopped wind"),S->CanSweep(S->Mobs[1]),bRear);
			TestEqual(TEXT("assist and the prediction agree on the rear target"),S->AssistTarget(S->Mobs[1].Id)!=nullptr,bRear);
			Advance(*S,1,true);
			Advance(*S,88);
			TestEqual(TEXT("front contact agrees with its hint"),S->Mobs[0].HP<TargetHP,bFront);
			TestEqual(TEXT("rear contact agrees with its hint"),S->Mobs[1].HP<TargetHP,bRear);
		}

		FSimulation Side;
		Lane(Side,ETool::Tide);
		Target(Side,660,105);
		Target(Side,980,-170);
		TestFalse(TEXT("the main wind stops before a wide target"),Side.CanSweep(Side.Mobs[1]));
		Side.Owned={int32(EPerk::SplitShot)};
		Side.ExtraRanks[int32(EPerk::SplitShot)]=1;
		TestTrue(TEXT("a side wind has its own clear path"),Side.CanSweep(Side.Mobs[1]));
		Advance(Side,1,true);
		Advance(Side,88);
		TestTrue(TEXT("the side wind still hits while the main one stops"),Side.Mobs[0].HP<TargetHP &&
			Side.Mobs[1].HP<TargetHP && Side.Stats.SecondaryHits>0);

		FSimulation Heavy;
		Lane(Heavy,ETool::Tide);
		Target(Heavy,1330,0);
		const int32 Id=Heavy.Mobs[0].Id;
		TestTrue(TEXT("ordinary assistance respects the outer rim"),!Heavy.AssistTarget(Id) && !Heavy.CanSweep(Heavy.Mobs[0]));
		Heavy.Owned={int32(EPerk::HeavyShot)};
		TestTrue(TEXT("assist includes a larger rim"),Heavy.AssistTarget(Id) && Heavy.CanSweep(Heavy.Mobs[0]));
		Advance(Heavy,1,true);
		Advance(Heavy,88);
		TestEqual(TEXT("the enlarged rim deals a real first hit"),Heavy.Mobs[0].HP,TargetHP-56.f,.01f);

		for (const bool bBlocked:{true,false})
		{
			FSimulation Crate;
			Lane(Crate,ETool::Tide);
			Target(Crate,660,bBlocked?105.:340.);
			Crate.Boxes.Add({FVector(990,0,96),FVector(40,95,96),200.f});
			const FPick Hit=Crate.Aim();
			TestEqual(TEXT("the crosshair sees the crate"),Hit.Box,0);
			TestEqual(TEXT("a front graze stops a wind aimed at a crate"),Crate.CanReachBox(Hit),!bBlocked);
			Advance(Crate,1,true);
			Advance(Crate,88);
			TestEqual(TEXT("only a real crate contact breaks its seal"),Crate.Boxes[0].Health<200.f,!bBlocked);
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
			TestEqual(TEXT("one split rank adds just one flight"),S.Flights.Num(),2);
			TestEqual(TEXT("all upgrades still cost one charge"),S.Count(),Tool(Device).Capacity-1);
			for (const FFlight& F:S.Flights)
			{
				TestTrue(TEXT("every player-launched projectile can steer"),F.bSeeking);
				TestEqual(TEXT("each split payload grows"),F.SizeScale,1.5f,.01f);
				const float Damage=Tool(Device).Base*SeekingScale*(F.bSecondary?.35f:1.f);
				TestEqual(TEXT("growing the side shots keeps their damage share"),F.Damage,Damage,.01f);
				if (Device==ETool::Tide)
				{
					TestEqual(TEXT("side remains smaller after applying the heavy radius"),F.VortexRadius(),
						145.f*1.5f*(F.bSecondary?.62f:1.f),.01f);
				}
			}
			if (Device==ETool::Tide)
			{
				TestEqual(TEXT("a stack still counts as one vortex shot"),S.Stats.VortexShots,1);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftProjectileRanks,"PixelShift.Direct.ProjectileRanks",Flags)
	bool FShiftProjectileRanks::RunTest(const FString&)
	{
		constexpr float Odd[]={0,14,-14,21,-21,28,-28,35,-35,42,-42};
		constexpr float Even[]={-7,7,21,-21,28,-28,35,-35,42,-42};
		static_assert(UE_ARRAY_COUNT(Odd)==MaxSplits+1 && UE_ARRAY_COUNT(Even)==MaxSplits);
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			for (int32 Rank=1;Rank<=MaxSplits;++Rank)
			{
				FSimulation S;
				Lane(S,Device);
				S.Owned={int32(EPerk::SplitShot),int32(EPerk::HeavyShot),int32(EPerk::SeekingShot),
					int32(EPerk::Pierce),int32(EPerk::Bounce)};
				S.ExtraRanks[int32(EPerk::SplitShot)]=Rank-1;
				S.ExtraRanks[int32(EPerk::HeavyShot)]=Rank-1;
				Target(S,1030,195);
				Advance(S,1,true);
				if (!TestTrue(TEXT("every rank adds one real side flight at the cost of one charge"),
					S.Flights.Num()==1+Rank && S.Stats.SplitFlights==Rank && S.Count()==Tool(Device).Capacity-1))
				{ return false; }
				const FFlight& Main=S.Flights[0];
				TestTrue(TEXT("the primary steers and retains its chain upgrades"),
					Main.bSeeking && Main.bTurned && Main.SeekTarget==S.Mobs[0].Id &&
					Main.Velocity.Rotation().Yaw>Main.LaunchAxis.Rotation().Yaw &&
					Main.PierceLeft==1 && Main.BounceLeft==1);
				const double TargetYaw=(S.Mobs[0].Center()-S.Input.Origin).Rotation().Yaw;
				int32 Turns=0;
				for (int32 I=0;I<S.Flights.Num();++I)
				{
					const FFlight& F=S.Flights[I];
					const float ExpectedYaw=Rank%2?Even[I]:Odd[I];
					TestEqual(TEXT("rank determines the launch angle before steering"),
						float(F.LaunchAxis.Rotation().Yaw),ExpectedYaw,.01f);
					TestEqual(TEXT("each rank adds half the base size"),F.SizeScale,1.f+.5f*Rank,.001f);
					TestEqual(TEXT("size never increases damage and tracking costs 70 percent"),
						F.Damage,Tool(Device).Base*(I?.35f:1.f)*.30f,.001f);
					const double Error=FMath::Abs(ExpectedYaw-TargetYaw);
					const bool bCaptured=Error<=(Device==ETool::Tide?38.:22.);
					Turns+=bCaptured;
					TestTrue(TEXT("each flight seeks only inside its own original cone"),
						F.bSeeking && F.bTurned==bCaptured && F.SeekTarget==(bCaptured?S.Mobs[0].Id:INDEX_NONE));
					if (bCaptured)
					{
						TestTrue(TEXT("a captured ray bends towards the body"),
							FMath::Abs(F.Velocity.Rotation().Yaw-TargetYaw)<Error);
					}
					else
					{
						TestEqual(TEXT("an unlocked flight follows its natural curve"),float(F.Velocity.Rotation().Yaw),
							ExpectedYaw*(1.f-F.SplitPath.Length/400.f),.01f);
					}
					if (!I) { continue; }
					TestTrue(TEXT("side shots gain neither automatic weak points nor penetration or bounce"),
						F.bSecondary &&
						!F.bSeekCore && F.CoreTarget==INDEX_NONE && F.PierceLeft==0 && F.BounceLeft==0 &&
						!F.bPiercing && !F.bBounce && F.SplitSlot==I-1 && F.Type==Shape[int32(Device)]);
				}
				TestEqual(TEXT("steering counts real turns across the fan"),S.Stats.SeekingTurns,Turns);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSymmetricSplit,"PixelShift.Direct.SymmetricSplit",Flags)
	bool FShiftSymmetricSplit::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			for (int32 Rank=0;Rank<=10;++Rank)
			{
				FSimulation S;
				Lane(S,Device);
				if (Rank)
				{
					S.Owned.Add(int32(EPerk::SplitShot));
					S.ExtraRanks[int32(EPerk::SplitShot)]=Rank-1;
				}
				// Offset shoulder and tilted reticle near the +/-180 degree wrap.
				S.Input.Ray=FRotator(8,176,0).Vector();
				S.Input.View=FVector(280,65,168);
				Target(S,1100,1200);
				const FVector Axis=(S.Aim().Point-S.Input.Origin).GetSafeNormal();
				Advance(S,1,true);
				if (!TestEqual(TEXT("one shot plus one side per rank"),S.Flights.Num(),Rank+1)) { return false; }
				int32 Middle=0, Primaries=0;
				for (const FFlight& F:S.Flights)
				{
					const double Angle=FMath::FindDeltaAngleDegrees(Axis.Rotation().Yaw,F.LaunchAxis.Rotation().Yaw);
					Primaries+=!F.bSecondary;
					Middle+=FMath::Abs(Angle)<.001;
					const FVector Mirror=Axis.RotateAngleAxis(-Angle,FVector::UpVector);
					TestTrue(TEXT("every launched direction has its mirror about the resolved reticle"),
						S.Flights.ContainsByPredicate([&Mirror](const FFlight& Other){ return Other.LaunchAxis.Equals(Mirror,.0001); }));
				}
				TestTrue(TEXT("only odd totals have a centre ray, and all totals have one primary"),
					Middle==(Rank+1)%2 && Primaries==1 && S.Stats.Fired[int32(Device)]==1);
			}
			FSimulation Pair;
			Lane(Pair,Device);
			Pair.Owned.Add(int32(EPerk::SplitShot));
			const double Y=Device==ETool::Tide?164.:Device==ETool::Gemini?130.:97.;
			Target(Pair,1050,-Y);
			Target(Pair,1050,Y);
			if (Device==ETool::Tide)
			{
				TestTrue(TEXT("both sides are represented in the range hint"),Pair.CanSweep(Pair.Mobs[0]) && Pair.CanSweep(Pair.Mobs[1]));
			}
			Advance(Pair,1,true);
			for (int32 I=0;I<90 && (Pair.Stats.SecondaryHits==0 || Pair.Stats.Hits[int32(Device)]==0);++I) { Advance(Pair); }
			// The coin's landing splash can also reach the neighbouring lane.
			for (const int32 LaneIndex:{0,1})
			{
				const int32 Id=Pair.Mobs[LaneIndex].Id;
				const float Damage=Tool(Device).Base*(LaneIndex?.35f:1.f);
				TestTrue(TEXT("each lane delivers its own direct hit and damage share"),
					Pair.Events.ContainsByPredicate([=](const FFeedback& E)
					{
						return E.What==EPulse::Hit && E.Who==Id && E.bSecondary==(LaneIndex==1) &&
							!E.bVortexTick && FMath::IsNearlyEqual(E.Amount,Damage,.01f);
					}));
			}
		}
		FSimulation Edge;
		Lane(Edge,ETool::Tide);
		Edge.Owned.Add(int32(EPerk::SplitShot));
		Target(Edge,950,-213);
		FSimulation Blocked=Edge;
		Blocked.Boxes.Add({FVector(500,-65,100),FVector(20,45,100),-1.f,true});
		for (FSimulation* Run:{&Edge,&Blocked})
		{
			TestEqual(TEXT("left-rim hint follows the offset primary and cover"),Run->CanSweep(Run->Mobs[0]),Run==&Edge);
			Advance(*Run,1,true);
			Advance(*Run,84);
			TestEqual(TEXT("actual rim contact agrees with the symmetric hint"),Run->Mobs[0].HP<TargetHP,Run==&Edge);
		}
		for (const int32 HalfWidth:{15,30})
		{
			FSimulation Box;
			Lane(Box,ETool::Tide);
			Box.Owned.Add(int32(EPerk::SplitShot));
			Target(Box,1450,700);
			Box.Boxes.Add({FVector(700,0,96),FVector(30,HalfWidth,96),500.f});
			TestEqual(TEXT("the gap between two winds is not a centre shot"),Box.CanReachBox(Box.Aim()),HalfWidth==30);
			Advance(Box,1,true);
			Advance(Box,80);
			TestEqual(TEXT("only a wind that touches opens a seal"),Box.Boxes[0].Health<500.f,HalfWidth==30);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftChainRanks,"PixelShift.Direct.ChainRanks",Flags)
	bool FShiftChainRanks::RunTest(const FString&)
	{
		for (const ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			for (int32 Rank=1;Rank<=5;++Rank) for (int32 Mode=1;Mode<=3;++Mode)
			{
				const int32 Pierces=Mode&1?Rank:0, Bounces=Mode&2?Rank:0;
				FSimulation S;
				Lane(S,Device);
				if (Pierces) { S.Owned.Add(int32(EPerk::Pierce)); S.ExtraRanks[int32(EPerk::Pierce)]=Rank-1; }
				if (Bounces) { S.Owned.Add(int32(EPerk::Bounce)); S.ExtraRanks[int32(EPerk::Bounce)]=Rank-1; }
				// One row for forward travel, then an elbow for the bounces. Always
				// leave one more legal target so stopping cannot be due to an empty lane.
				const int32 Row=Mode==3?Pierces:6;
				for (int32 I=0;I<=Row;++I) { Target(S,300+200*I,0); }
				if (Mode==3)
				{
					for (int32 I=1;I<=6;++I) { Target(S,300+200*Row,235*I); }
				}
				FSimulation Covered=S;
				Covered.Boxes.Add({FVector(400,0,110),FVector(10,1550,110),-1.f,true});
				Advance(S,1,true);
				Advance(S,120);
				const FString Case=FString::Printf(TEXT("device %d, pierce %d, bounce %d"),int32(Device),Pierces,Bounces);
				TestTrue(*(Case+TEXT(" spends precisely its available links")),
					S.Stats.PierceHits==Pierces && S.Stats.BounceHits==Bounces && S.Stats.Fired[int32(Device)]==1);
				TSet<int32> Victims;
				float Amount=Tool(Device).Base;
				int32 FlightId=INDEX_NONE, Hits=0;
				for (const FFeedback& E:S.Events)
				{
					if ((E.What!=EPulse::Hit && E.What!=EPulse::Core) || E.bVortexTick) { continue; }
					if (!Hits) { FlightId=E.FlightId; }
					else { Amount*=Hits<=Pierces?.55f:.50f; }
					TestTrue(*(Case+TEXT(" maintains one source and never revisits a target")),
						FlightId!=INDEX_NONE && FlightId==E.FlightId && !Victims.Contains(E.Who) &&
						S.Mobs.IsValidIndex(Hits) && S.Mobs[Hits].Id==E.Who &&
						E.bPierced==(Hits>0 && Hits<=Pierces) && E.bBounced==(Hits>Pierces));
					TestEqual(*(Case+TEXT(" compounds each link from the preceding damage")),E.Amount,Amount,.0001f);
					Victims.Add(E.Who);
					++Hits;
				}
				TestTrue(*(Case+TEXT(" stops at the rank cap even with another live target")),
					Hits==1+Pierces+Bounces && Victims.Num()==Hits && Hits<=11 && S.Mobs.Last().HP==TargetHP);
				Advance(Covered,1,true);
				Advance(Covered,120);
				TestTrue(*(Case+TEXT(" cannot reach through cargo even when the camera cuts it away")),
					Covered.Stats.PierceHits==0 && Covered.Stats.BounceHits==0 &&
					Covered.Mobs[0].HP<TargetHP && Covered.Mobs[1].HP==TargetHP);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftChainOverlap,"PixelShift.Direct.ChainOverlap",Flags)
	bool FShiftChainOverlap::RunTest(const FString&)
	{
		for (const EPerk Link:{EPerk::Pierce,EPerk::Bounce})
		{
			FSimulation S;
			Lane(S,ETool::Tide);
			S.Owned={int32(Link)};
			S.ExtraRanks[int32(Link)]=4;
			Target(S,420,0);
			Target(S,455,0);
			Advance(S,1,true);
			for (int32 I=0;I<50 && !S.Stats.VortexHits;++I) { Advance(S); }
			Advance(S,20);
			const float Hit=56.f*(Link==EPerk::Pierce?.55f:.50f);
			TestTrue(TEXT("the ray cannot revisit its first victim or double-hit a target inside the braking eye"),
				S.Stats.PierceHits+S.Stats.BounceHits==1 && S.Stats.VortexHits==2 &&
				FMath::IsNearlyEqual(S.Mobs[1].HP,TargetHP-Hit,.01f));
			Advance(S,11);
			TestTrue(TEXT("linked enemies inside the planted vortex retain the ordinary tick cadence"),
				S.Stats.VortexTicks==2 && FMath::IsNearlyEqual(S.Mobs[1].HP,TargetHP-Hit-36.4f,.01f));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectPierce,"PixelShift.Direct.FalconPierce",Flags)
	bool FShiftDirectPierce::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Falcon);
		S.Owned={int32(EPerk::Pierce)};
		for (const double X:{390.,750.,1120.}) { Target(S,X,0); }
		FSimulation Covered=S;
		Covered.Boxes.Add({FVector(570,0,96),FVector(18,200,96),-1.f});
		const float Base=Tool(ETool::Falcon).Base;
		Advance(S,1,true);
		if (!TestEqual(TEXT("the launcher emitted one piercing flight"),S.Flights.Num(),1)) { return false; }
		const int32 FlightId=S.Flights[0].Id;
		Advance(S,26);
		TestEqual(TEXT("first target takes ordinary damage"),S.Mobs[0].HP,TargetHP-Base,.01f);
		TestEqual(TEXT("second target takes piercing damage"),S.Mobs[1].HP,TargetHP-Base*PierceScale,.01f);
		TestEqual(TEXT("third target is beyond the pierce limit"),S.Mobs[2].HP,TargetHP,.01f);
		TestEqual(TEXT("one pierce contact counted"),S.Stats.PierceHits,1);
		TestEqual(TEXT("pierce statistics track only the second hit's damage"),S.Stats.PierceDamage,Base*PierceScale,.01f);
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
		Solo.Owned={int32(EPerk::Pierce)};
		Target(Solo,390,0);
		FSimulation Pair=Solo;
		Target(Pair,915,145);
		FSimulation Covered=Pair;
		Covered.Boxes.Add({FVector(620,73,96),FVector(20,42,96),-1.f});

		Advance(Solo,1,true);
		Advance(Solo,2);
		TestTrue(TEXT("the lone impact deals its damage immediately"),Solo.Stats.Hits[0]==1 &&
			Solo.Mobs[0].HP==TargetHP-Tool(ETool::Falcon).Base);
		TestFalse(TEXT("a lone target produces no invented second contact"),
			Solo.Events.ContainsByPredicate([](const FFeedback& E){ return E.bPierced; }));

		for (FSimulation* S:{&Pair,&Covered})
		{
			Advance(*S,1,true);
			TestTrue(TEXT("a refill starts before impact without dealing damage"),
				S->InTransit() && S->Reload() && S->Refill>0 && S->Stats.Damage==0.f);
			Advance(*S,15);
			TestTrue(TEXT("the first hit still arrives during refill"),S->Stats.Hits[0]>0 && S->Refill>0);
		}
		TestTrue(TEXT("the rear impact is independent of refill"),Pair.Stats.PierceHits==1);
		TestEqual(TEXT("the rear target takes the single pierce hit"),
			Pair.Mobs[1].HP,TargetHP-Tool(ETool::Falcon).Base*PierceScale,.01f);
		TestTrue(TEXT("a wall interrupts the corrected path to the back row"),
			Covered.Stats.PierceHits==0 && Covered.Mobs[1].HP==TargetHP);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPierceDirection,"PixelShift.Direct.PierceDirection",Flags)
	bool FShiftPierceDirection::RunTest(const FString&)
	{
		FSimulation Straight;
		Lane(Straight,ETool::Falcon);
		Straight.Owned={int32(EPerk::Pierce)};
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
		TestTrue(TEXT("a derived pierce never inherits tracking"),Guided.Stats.PierceHits==0 && Guided.Mobs[1].HP==TargetHP);
		TestEqual(TEXT("seeking cannot turn a pierce sideways"),Side.Stats.PierceHits,0);
		TestTrue(TEXT("a target directly behind takes priority over a closer angled target"),
			Aligned.Stats.PierceHits==1 && Aligned.Mobs[1].HP==TargetHP && Aligned.Mobs[2].HP<TargetHP);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDirectBounce,"PixelShift.Direct.GeminiBounce",Flags)
	bool FShiftDirectBounce::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Gemini);
		S.Owned={int32(EPerk::Bounce),int32(EPerk::HeavyShot)};
		Target(S,500,0);
		Target(S,870,305);
		S.Mobs[1].Yaw=(FVector(400,0,0)-S.Mobs[1].Pos).Rotation().Yaw;
		Target(S,895,465);
		FSimulation Covered=S;
		Covered.Boxes.Add({FVector(635,150,96),FVector(25,200,96),-1.f});
		FSimulation Splash=S;
		Splash.Mobs.SetNum(1);
		Target(Splash,500,178);
		const float Base=Tool(ETool::Gemini).Base;
		Advance(S,1,true);
		if (!TestTrue(TEXT("one coin leaves with a bounce available"),S.Flights.Num()==1 && S.Flights[0].bBounce)) { return false; }
		const int32 FlightId=S.Flights[0].Id;
		for (int32 I=0;I<30 && S.Stats.Hits[1]==0;++I) { Advance(S); }
		TestTrue(TEXT("first impact launches the same coin toward a real second target"),S.Flights.Num()==1 &&
			S.Flights[0].Id==FlightId && S.Flights[0].bBounced && S.Flights[0].Velocity.Y>0.0 &&
			S.Mobs[1].HP==TargetHP && S.Stats.BounceHits==0);
		TestEqual(TEXT("main coin deals its full heavy impact"),S.Mobs[0].HP,TargetHP-Base,.01f);
		TestTrue(TEXT("main coin starts normal push"),S.Mobs[0].PushLeft>0.f);
		FSimulation Intercepted=S;
		Intercepted.Boxes.Add({FVector(635,150,96),FVector(25,200,96),-1.f});
		TestTrue(TEXT("refill starts while the coin is flying to its second contact"),S.InTransit() && S.Reload() &&
			S.Refill>0.f && S.Mobs[1].HP==TargetHP);
		Advance(S,90);
		TestEqual(TEXT("the later contact deals 50 percent of heavy coin damage"),S.Mobs[1].HP,TargetHP-Base*BounceScale,.01f);
		TestEqual(TEXT("the second contact does not splash or launch a third contact"),S.Mobs[2].HP,TargetHP,.01f);
		TestEqual(TEXT("second contact is counted once"),S.Stats.BounceHits,1);
		TestEqual(TEXT("a bounced coin cannot hit a weak point"),S.Stats.Criticals,0);
		TestEqual(TEXT("the bounce ledger credits actual damage"),S.Stats.BounceDamage,Base*BounceScale,.01f);
		TestEqual(TEXT("one charge pays for the initial throw and its bounce"),S.Count(),Tool(ETool::Gemini).Capacity-1);
		const FFeedback* First=S.Events.FindByPredicate([&S](const FFeedback& E)
		{
			return E.What==EPulse::Hit && E.Who==S.Mobs[0].Id && E.Device==ETool::Gemini;
		});
		const FFeedback* Second=S.Events.FindByPredicate([](const FFeedback& E){ return E.bBounced && E.What==EPulse::Hit; });
		TestTrue(TEXT("bounce feedback links the two contacts of the original flight"),First && Second &&
			Second->Who==S.Mobs[1].Id && Second->FlightId==FlightId && Second->End.Equals(First->Pos,.01));

		Advance(Covered,1,true);
		Advance(Covered,90);
		TestTrue(TEXT("the original hit lands, with no bounce through cover"),Covered.Mobs[0].HP<TargetHP &&
			Covered.Mobs[1].HP==TargetHP && Covered.Stats.BounceHits==0);
		Advance(Intercepted,90);
		TestTrue(TEXT("new cover physically intercepts a coin already en route"),Intercepted.Mobs[1].HP==TargetHP &&
			Intercepted.Stats.BounceHits==0 && Intercepted.Flights.IsEmpty());
		Advance(Splash,1,true);
		for (int32 I=0;I<30 && Splash.Stats.Hits[1]==0;++I) { Advance(Splash); }
		TestEqual(TEXT("the initial impact still splashes for 38"),Splash.Mobs[1].HP,TargetHP-38.f,.01f);
		Advance(Splash,60);
		TestEqual(TEXT("a target can take initial splash and the later physical hit"),
			Splash.Mobs[1].HP,TargetHP-38.f-Base*BounceScale,.01f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexHold,"PixelShift.Direct.VortexHold",Flags)
	bool FShiftVortexHold::RunTest(const FString&)
	{
		FSimulation Plain;
		Lane(Plain,ETool::Tide);
		Target(Plain,600,0);
		FSimulation* S=&Plain;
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
			TestTrue(TEXT("the wind remains for the first second of their stay"),S->Flights.Num()==1);
			TestTrue(TEXT("standing in a planted vortex takes one impact and smaller ticks"),S->Stats.VortexHits>=4 &&
				S->Stats.VortexHits<=6 && S->Stats.VortexTicks==S->Stats.VortexHits-1 &&
				FMath::IsNearlyEqual(S->Stats.VortexTickDamage,Tool(ETool::Tide).Base*VortexTickScale*S->Stats.VortexTicks,.01f) &&
				FMath::IsNearlyEqual(S->Stats.VortexDamage,Tool(ETool::Tide).Base+S->Stats.VortexTickDamage,.01f));
			Advance(*S,9);
		}
		TestTrue(TEXT("the ordinary vortex expires after its 1.05-second stay"),Plain.Flights.IsEmpty());
		const float HPAtExpiry=Plain.Mobs[0].HP;
		Advance(Plain,73);
		TestEqual(TEXT("an expired wind cannot deal further damage"),Plain.Mobs[0].HP,HPAtExpiry,.01f);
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
		TestEqual(TEXT("the periodic hit uses the tick multiplier"),S.Mobs[0].HP,TargetHP-Base*(1.65f+VortexTickScale),.01f);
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
		TestEqual(TEXT("a rear shot gets no bonus"),Rear.Stats.VortexDamage,Base*(1.f+VortexTickScale),.01f);
		TestTrue(TEXT("boss impact and tick counters only include health lost"),Precision.Stats.BossCoreHits==1 &&
			Precision.Stats.GuidedCores==0 && Precision.Stats.VortexTicks==1 &&
			FMath::IsNearlyEqual(Precision.Stats.BossCoreDamage,Base*2.f,.01f) &&
			FMath::IsNearlyEqual(Precision.Stats.BossDamage,Base*(2.f+VortexTickScale),.01f) &&
			FMath::IsNearlyEqual(Precision.Stats.VortexTickDamage,Base*VortexTickScale,.01f));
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
			const bool bCore=Sim==&Aimed;
			TestEqual(TEXT("one real core contact at most"),Sim->Stats.BossCoreHits,int32(bCore));
			TestEqual(TEXT("tracking cannot create a core hit from a body lock"),Sim->Stats.GuidedCores,0);
			const float Base=Tool(ETool::Tide).Base*Sim->BulletScale();
			const float First=Base*(bCore?1.65f:1.f);
			TestEqual(TEXT("only a deliberately aimed first hit earns the core bonus"),
				Sim->Stats.BossCoreDamage,bCore?First:0.f,.01f);
			TestEqual(TEXT("the following tick stays ordinary"),Sim->Stats.BossDamage,First+Base*VortexTickScale,.01f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexBossSpread,"PixelShift.Direct.VortexBossSpread",Flags)
	bool FShiftVortexBossSpread::RunTest(const FString&)
	{
		// The parallel lanes remain within the boss's width even at the outer rim.
		for (const int32 Distance:{500,810,980,1070,1220})
		{
			for (const bool bHeavy:{false,true})
			{
				for (const bool bTracking:{false,true})
				{
					FSimulation S;
					Lane(S,ETool::Tide);
					Target(S,Distance,0);
					FParcel& Boss=S.Mobs[0];
					Boss.Type=EKind::Boss;
					Boss.HP=Boss.MaxHP=2600.f;
					Boss.Yaw=180.f;
					S.Input.Origin.Z=S.Input.View.Z=Boss.Center().Z;
					if (bHeavy) { S.Owned.Add(int32(EPerk::HeavyShot)); }
					if (bTracking) { S.Owned.Add(int32(EPerk::SeekingShot)); }
					FSimulation Single=S;
					S.Owned.Add(int32(EPerk::SplitShot));
					S.ExtraRanks[int32(EPerk::SplitShot)]=1;
					for (FSimulation* Sim:{&Single,&S})
					{
						Advance(*Sim,1,true);
						Advance(*Sim,215);
						TestEqual(TEXT("only one main cast"),Sim->Stats.VortexShots,1);
						TestEqual(TEXT("only the main wind may hit the weak point"),Sim->Stats.BossCoreHits,1);
						TestEqual(TEXT("no boss slow"),Sim->Stats.SlowHits,0);
						TestTrue(TEXT("only one charge spent and all winds have ended"),Sim->Count()==5 && Sim->Flights.IsEmpty());
					}
					const float Base=56.f*(bTracking?SeekingScale:1.f);
					const float First=Base*1.65f;
					const float Solo=First+4.f*Base*.65f;
					const float Sides=2.f*19.6f*(bTracking?SeekingScale:1.f)*(1.f+4.f*.65f);
					TestEqual(TEXT("guided and normal core hits share the weak point multiplier"),S.Stats.BossCoreDamage,First,.01f);
					TestEqual(TEXT("ordinary ticks follow one primary impact"),Single.Stats.BossDamage,Solo,.01f);
					TestEqual(TEXT("the main impact is identical with or without split"),Single.Stats.BossCoreDamage,S.Stats.BossCoreDamage,.01f);
					TestEqual(TEXT("each contacting side has an impact and four ordinary ticks"),S.Stats.SecondaryHits,10);
					TestEqual(TEXT("only contacting sides contribute their own base and ticks"),S.Stats.SecondaryDamage,Sides,.01f);
					TestEqual(TEXT("the total does not count a second weak point"),S.Stats.BossDamage,Solo+Sides,.01f);
					AddInfo(FString::Printf(TEXT("VortexBoss %d cm heavy %d tracking %d solo %.2f side %.2f total %.2f"),
						Distance,int32(bHeavy),int32(bTracking),Single.Stats.BossDamage,S.Stats.SecondaryDamage,S.Stats.BossDamage));
				}
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftVortexFeedback,"PixelShift.Direct.VortexFeedback",Flags)
	bool FShiftVortexFeedback::RunTest(const FString&)
	{
		FSimulation S;
		Lane(S,ETool::Tide);
		Target(S,600,0);
		const float Base=Tool(ETool::Tide).Base;
		const float Tick=Base*VortexTickScale;
		const float HP=Base+Tick*1.5f;
		S.Mobs[0].HP=HP;
		Advance(S,1,true);
		for (int32 I=0;I<80 && !S.Stats.VortexHits;++I) { Advance(S); }
		if (!TestTrue(TEXT("first contact has normal flash and animation"),S.Stats.VortexHits==1 &&
			FMath::IsNearlyEqual(S.Mobs[0].HP,HP-Base) && S.Mobs[0].Flash==.082f && S.Mobs[0].SinceHit==0.f)) { return false; }
		Advance(S,29);
		FSimulation Concurrent=S;
		Concurrent.Mobs[0].Flash=.082f;
		Concurrent.Mobs[0].SinceHit=0.f;
		Advance(Concurrent);
		TestTrue(TEXT("tick cannot erase a recent strong contact"),Concurrent.Stats.VortexTicks==1 &&
			Concurrent.Mobs[0].Flash>.07f && Concurrent.Mobs[0].SinceHit>0.f);
		Advance(S);
		TestTrue(TEXT("a tick is quiet and does not replay the full body recoil"),S.Stats.VortexTicks==1 &&
			FMath::IsNearlyEqual(S.Mobs[0].HP,HP-Base-Tick) && S.Mobs[0].Flash==.022f && S.Mobs[0].SinceHit>.24f);
		Advance(S,31);
		TestTrue(TEXT("third contact finishes the target and caps tick credit at remaining life"),
			S.Stats.Kills==1 && S.Stats.VortexTicks==2 && FMath::IsNearlyEqual(S.Stats.VortexTickDamage,HP-Base,.01f) &&
			FMath::IsNearlyEqual(S.Stats.VortexDamage,HP,.01f) && FMath::IsNearlyEqual(S.Stats.Damage,HP,.01f));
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
			TestEqual(TEXT("endless enemy count grows to its tripled cap"),S.Remaining(),3*FMath::Min(10+N,EndlessMobCap));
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
		S.ExtraRanks[int32(EPerk::SplitShot)]=1;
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
