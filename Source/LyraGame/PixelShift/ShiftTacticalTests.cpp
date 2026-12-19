#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftTacticalTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FSimulation Lane(ETool Device=ETool::Falcon)
	{
		FSimulation S;
		S.Start(4141,Device);
		S.Pending.Reset();
		S.Mobs.Reset();
		S.Boxes.Reset();
		S.Events.Reset();
		S.Input.Hero=FVector(0,0,92);
		S.Input.View=FVector(-120,0,43);
		S.Input.Origin=FVector(60,0,43);
		S.Input.Ray=FVector::ForwardVector;
		return S;
	}

	static FParcel& Place(FSimulation& S,double X,double Y,EKind Type=EKind::Runner)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=Type;
		P.Pos=FVector(X,Y,0);
		P.HP=P.MaxHP=1000;
		P.Action(EAct::Rest,10);
		return P;
	}

	static void Step(FSimulation& S,int32 Frames=1,bool bShoot=false)
	{
		FInput Controls=S.Input;
		for (int32 I=0;I<Frames;++I)
		{
			Controls.bFire=bShoot && I==0;
			S.Tick(MaxStepSeconds,Controls);
		}
	}

	static int32 AddFlight(FSimulation& S,EShot Type,FVector At,FVector Landing)
	{
		FFlight& F=S.Flights.AddDefaulted_GetRef();
		F.Type=Type;
		F.Id=++S.NextId;
		F.Pos=At;
		F.Landing=Landing;
		F.Life=F.Span=2.f;
		F.Damage=25.f;
		return F.Id;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTacticalContact,"PixelShift.Rules.TacticalContact",Flags)
	bool FTacticalContact::RunTest(const FString&)
	{
		TestFalse(TEXT("Restorative drops retain walk-up collection"),IsTactical(ESupply::Health) ||
			IsTactical(ESupply::Shield) || IsTactical(ESupply::None));
		for (ESupply Kind : {ESupply::Blast,ESupply::Pulse})
		for (ETool Device : {ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (bool bSide : {false,true})
		{
			FSimulation S=Lane(Device);
			Place(S,-1350,930);
			// The outer 42-degree ray levels off 140 cm from the centre line.
			const FVector At(700,bSide?140:0,43);
			if (bSide)
			{
				S.Owned.Add(int32(EPerk::SplitShot));
				S.ExtraRanks[int32(EPerk::SplitShot)]=9;
			}
			FSupply& Drop=S.Supplies.AddDefaulted_GetRef();
			Drop.Id=1;
			Drop.Kind=Kind;
			Drop.Landing=At;
			Drop.Pos=At;
			Drop.Life=.001f;
			Step(S);
			if (!TestTrue(TEXT("Tactical parcel lands as a sealed one-health block"),IsTactical(Kind) &&
				S.Supplies.IsEmpty() && S.Stats.SupplyLanded==1 && S.Boxes.Num()==1 &&
				S.Boxes[0].Health==1.f && S.Boxes[0].Supply==Kind)) { continue; }
			S.HP=50;
			S.Input.Hero=At+FVector(-110,0,49);
			Step(S,3);
			TestTrue(TEXT("Walking past while hurt cannot collect it"),S.Boxes[0].Sealed() &&
				!S.Stats.SupplyTaken && S.HP==50 && S.Shield==0);
			S.Input.Hero=FVector(0,0,92);
			S.HP=S.MaxHP;
			S.Shield=60;
			Step(S,1,true);
			TestTrue(TEXT("No remote opening on trigger pull"),S.Boxes[0].Sealed() && !S.Flights.IsEmpty());
			for (int32 Frame=0;Frame<60 && S.Boxes[0].Sealed();++Frame) { Step(S); }
			TestTrue(TEXT("Real contact activates the seal immediately"),
				!S.Boxes[0].Sealed() && S.Stats.SupplyTaken==1 && S.Stats.Seals==1);
			Step(S,18);
			const FFeedback* Hit=S.Events.FindByPredicate([](const FFeedback& E){ return E.What==EPulse::BoxHit; });
			TestTrue(TEXT("Expected primary or split projectile touches first"),Hit && Hit->Device==Device &&
				Hit->FlightId!=INDEX_NONE && Hit->bSecondary==bSide);
			int32 Opens=0;
			for (const FFeedback& E:S.Events)
			{
				if (E.What!=EPulse::Open) { continue; }
				++Opens;
				const bool bBlast=Kind==ESupply::Blast;
				TestTrue(TEXT("Open reports the actual source, center, radius and no recovery"),
					Hit && E.EffectTime==Hit->EffectTime && E.Who==0 && E.Supply==Kind && E.Device==Device && E.Pos.Equals(At) &&
					E.End.Equals(bBlast?At:S.Input.Hero) && E.Amount==(bBlast?550.f:800.f) &&
					E.Heal==0 && E.ShieldGain==0);
			}
			TestTrue(TEXT("Full resources allow one activation even under overlapping projectiles"),
				Opens==1 && S.Stats.SupplyTaken==1 && S.Stats.Seals==1 && !S.Boxes[0].Active() &&
				S.HP==S.MaxHP && S.Shield==60 && S.Stats.SupplyHeal==0 && S.Stats.SupplyShield==0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTacticalBlast,"PixelShift.Rules.TacticalBlast",Flags)
	bool FTacticalBlast::RunTest(const FString&)
	{
		FSimulation S=Lane();
		S.HP=57;
		S.Shield=13;
		S.Owned={int32(EPerk::DeathBurst),int32(EPerk::Leech),int32(EPerk::Frost)};
		S.Boxes.Add({FVector(460,0,43),FVector(48,48,43),1.f,false,ESupply::Blast});
		S.Boxes.Add({FVector(700,0,120),FVector(28,130,120),-1.f});
		S.Boxes.Add({FVector(260,-230,43),FVector(48,48,43),1.f,false,ESupply::Pulse});
		S.Boxes.Add({FVector(650,-220,43),FVector(48,48,43),1.f,false,ESupply::Blast});
		Place(S,460,549);
		Place(S,460,-551);
		Place(S,910,0);
		Place(S,460,300).HP=100;
		Step(S,12,true);
		if (!TestEqual(TEXT("One enemy defeated"),S.Mobs.Num(),3)) { return false; }
		TestTrue(TEXT("Box-centered damage stops at radius and solid cover"),
			S.Mobs[0].HP==740 && S.Mobs[1].HP==1000 && S.Mobs[2].HP==1000);
		TestTrue(TEXT("Kill counted normally without triggering death bursts"),
			S.Stats.Kills==1 && S.Stats.Score==100 && S.Stats.Damage==360 && S.Stats.Explosions==0);
		TestTrue(TEXT("Player inside the blast and adjacent crates remain untouched"),
			S.HP==57 && S.Shield==13 && S.Stats.Hurt==0 && S.Stats.Seals==1 &&
			S.Boxes[2].Sealed() && S.Boxes[3].Sealed());
		TestTrue(TEXT("blast feedback starts at the box, not a death or linked burst"),
			S.Events.ContainsByPredicate([](const FFeedback& E)
			{
				return E.What==EPulse::Burst && E.Supply==ESupply::Blast && !E.bDeathBurst &&
					!E.bArc && E.Amount==260.f && E.End.Equals(FVector(460,0,43));
			}));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTacticalPulse,"PixelShift.Rules.TacticalPulse",Flags)
	bool FTacticalPulse::RunTest(const FString&)
	{
		FSimulation S=Lane();
		S.Boxes.Add({FVector(720,0,43),FVector(48,48,43),1.f,false,ESupply::Pulse});
		S.Boxes.Add({FVector(0,-170,100),FVector(95,25,100),-1.f});
		Place(S,0,549);
		Place(S,551,240);
		Place(S,0,-350);
		Place(S,-300,230,EKind::Ram);
		FParcel& Boss=Place(S,-430,-220,EKind::Boss);
		Boss.BossForm=EBossForm::Overlord;
		Boss.Origin=Boss.Pos;
		Boss.Shots=3;
		Boss.Action(EAct::Cast,ShockRingRange/ShockRingSpeed);
		const auto Original=S.Mobs;
		const int32 Near=AddFlight(S,EShot::Bolt,FVector(-799,0,800),FVector::ZeroVector);
		const int32 Far=AddFlight(S,EShot::Bolt,FVector(801,0,250),FVector::ZeroVector);
		const int32 Outside=AddFlight(S,EShot::Drop,FVector(0,150,300),FVector(0,801,0));
		const int32 Edge=AddFlight(S,EShot::Drop,FVector(1500,0,300),FVector(0,799,0));
		Step(S,1,true);
		// A later array entry must not detonate when the pulse retires it mid-step.
		const int32 Inside=AddFlight(S,EShot::Drop,FVector(1200,0,900),FVector::ZeroVector);
		const int32 Friendly=AddFlight(S,EShot::Coin,FVector(0,0,160),FVector(0,0,160));
		S.Flights.Last().Velocity=FVector(0,3400,0);
		Step(S,6);
		const auto Live=[&S](int32 Id)
		{
			return S.Flights.ContainsByPredicate([Id](const FFlight& F){return F.Id==Id;});
		};
		TestTrue(TEXT("Pulse uses horizontal bolt position and drop landing relative to the hero"),
			!Live(Near) && Live(Far) && !Live(Inside) && !Live(Edge) && Live(Outside) && Live(Friendly));
		TestTrue(TEXT("Retired drop does not land"),S.Stats.Hurt==0 &&
			!S.Events.ContainsByPredicate([Inside](const FFeedback& E){return E.What==EPulse::Land && E.Who==Inside;}));
		TestTrue(TEXT("a cleared drop reports the actual landing point and player origin"),
			S.Events.ContainsByPredicate([Edge](const FFeedback& E)
			{
				return E.What==EPulse::Intercept && E.Supply==ESupply::Pulse && E.FlightId==Edge &&
					E.Pos.Equals(FVector(0,799,0)) && E.End.Equals(FVector(0,0,92));
			}));
		if (!TestEqual(TEXT("Pulse leaves all enemies alive"),S.Mobs.Num(),Original.Num())) { return false; }
		TestTrue(TEXT("Boss ring continues casting"),S.Mobs.Last().IsShockRing() &&
			S.Mobs.Last().Act==EAct::Cast && S.Mobs.Last().Timer>0);
		TestTrue(TEXT("Unobstructed runner moves away from player"),S.Mobs[0].Pos.Y>549 && S.Mobs[0].PushLeft>0);
		for (int32 I=0;I<S.Mobs.Num();++I)
		{
			const FParcel& P=S.Mobs[I];
			TestTrue(TEXT("No pulse damage, slow or freeze"),P.HP==Original[I].HP && P.SlowLeft==0 && P.FrozenLeft==0);
			if (I>0)
			{
				TestTrue(TEXT("Range, cover, ram and boss resist displacement"),P.Pos.Equals(Original[I].Pos) && P.PushLeft==0);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTacticalSources,"PixelShift.Rules.TacticalSources",Flags)
	bool FTacticalSources::RunTest(const FString&)
	{
		for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S=Lane(Device);
			Place(S,-1200,950);
			S.Boxes.Add({FVector(280,0,125),FVector(60,155,125),-1.f,true});
			S.Boxes.Add({FVector(510,0,43),FVector(48,48,43),1.f,false,ESupply::Blast});
			Step(S,95,true);
			TestTrue(TEXT("camera cutaways still block real projectiles before tactical boxes"),
				S.Boxes[1].Sealed() && !S.Stats.SupplyTaken && !S.Stats.Seals);
		}
		for (ESupply Kind : {ESupply::Blast,ESupply::Pulse})
		for (EPerk Support : {EPerk::Drone,EPerk::Turret})
		{
			FSimulation S=Lane();
			const FVector At(420,0,43);
			S.Boxes.Add({At,FVector(48,48,43),1.f,false,Kind});
			Place(S,420,185).HP=1;
			Place(S,-1400,1100);
			S.Owned={int32(Support),int32(EPerk::DeathBurst)};
			if (Support==EPerk::Turret) { TestTrue(TEXT("Active turret deployed"),S.DeployTurret()); }
			AddFlight(S,EShot::Bolt,FVector(520,0,43),At);
			S.Flights.Last().Velocity=FVector(-1200,0,0);
			AddFlight(S,EShot::Drop,At+FVector(0,0,500),At);
			S.Flights.Last().Life=.001f;
			Step(S,15);
			TestTrue(TEXT("Enemy bolt impacts and drop lands without leaving a live threat"),
				S.Flights.IsEmpty() && S.Events.ContainsByPredicate([](const FFeedback& E){return E.What==EPulse::Land;}));
			TestTrue(TEXT("Support scores a nearby kill without breaking the seal"),
				S.Stats.DroneHits+S.Stats.TurretHits==1 && S.Stats.Kills==1 && S.Boxes[0].Sealed());
			// Kill a second enemy directly, placing the tactical crate inside the blast.
			Place(S,215,0).HP=1;
			Step(S,4,true);
			TestTrue(TEXT("Player kill triggers a nearby death burst"),S.Stats.Explosions==1 && S.Stats.Kills==2);
			TestTrue(TEXT("Enemy, support and area effects do not trigger the tactical seal"),
				S.Boxes[0].Health==1 && !S.Stats.Seals && !S.Stats.SupplyTaken);
		}
		return true;
	}
}
#endif
