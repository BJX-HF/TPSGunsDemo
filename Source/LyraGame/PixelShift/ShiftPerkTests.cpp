#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftPerkTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FSimulation Stage(EPerk CardId)
	{
		FSimulation S;
		S.Start(710014,ETool::Falcon);
		S.Mobs.Reset();
		S.Boxes.Reset();
		S.Events.Reset();
		S.Input.Hero=FVector(0,0,92);
		S.Input.View=FVector(-120,0,96);
		S.Input.Origin=FVector(45,0,96);
		S.Input.Ray=FVector::ForwardVector;
		S.Owned={int32(CardId)};
		return S;
	}

	static FParcel& Place(FSimulation& S,double X,double Y,float Life=900.f)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Type=EKind::Whale;
		P.Id=++S.NextId;
		P.Pos=FVector(X,Y,0);
		P.HP=P.MaxHP=Life;
		P.Yaw=180.f;
		P.Ready=30.f;
		P.Action(EAct::Rest,30.f);
		return P;
	}

	static void Run(FSimulation& S,int32 Steps=1,bool bShoot=false)
	{
		FInput Input=S.Input;
		Input.bFire=bShoot;
		for (int32 I=0;I<Steps;++I) { S.Tick(MaxStepSeconds,Input); }
	}

	static const FFeedback* Find(const FSimulation& S,EPerkSource Source,EPulse Pulse=EPulse::Burst)
	{
		return S.Events.FindByPredicate([Source,Pulse](const FFeedback& E)
		{
			return E.What==Pulse && E.PerkSource==Source && E.EffectTime>0.f && E.EffectId!=INDEX_NONE &&
				!E.bArc && !E.bDeathBurst && !E.bVortexTick;
		});
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrbitContact,"PixelShift.Perks.Orbit",Flags)
	bool FOrbitContact::RunTest(const FString&)
	{
		FSimulation S=Stage(EPerk::Orbit);
		Place(S,148,0);
		Place(S,-148,0);
		Place(S,285,0);
		FSimulation Heavy=S;
		Heavy.Owned.Add(int32(EPerk::HeavyShot));
		FSimulation Wall=S;
		Wall.Boxes.Add({FVector(70,0,100),FVector(10,300,100),-1.f,true});
		Run(S);
		Run(Heavy);
		Run(Wall);
		const FFeedback* Hit=Find(S,EPerkSource::Orbit);
		TestTrue(TEXT("the first real blade contact identifies its current origin and victim"),Hit &&
			Hit->Who==S.Mobs[0].Id && Hit->End.Equals(S.OrbitPoint(0),.01) && Hit->Pos.Equals(S.Mobs[0].Center(),.01));
		TestTrue(TEXT("opposite blades can independently cut on the same step"),S.Stats.OrbitHits==2 &&
			S.Stats.OrbitDamage==76.f && S.Mobs[2].HP==900.f);
		TestTrue(TEXT("the enlarged edge reaches farther without multiplying damage"),Heavy.Stats.OrbitHits==3 &&
			Heavy.Mobs[2].HP==862.f);
		TestTrue(TEXT("a cutaway wall still blocks a blade"),!Wall.OrbitOpen(0) && Wall.OrbitOpen(1) &&
			Wall.Stats.OrbitHits==1 && Wall.Mobs[0].HP==900.f);
		Run(S,32);
		TestEqual(TEXT("a lingering overlap is not a hit every frame"),S.Stats.OrbitHits,2);
		Run(S,45);
		TestTrue(TEXT("a later sweep can hit again without spending ammo"),
			S.Stats.OrbitHits==4 && S.Full() && S.Stats.SlowHits==0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrailContact,"PixelShift.Perks.Trail",Flags)
	bool FTrailContact::RunTest(const FString&)
	{
		FSimulation S=Stage(EPerk::Trail);
		Place(S,85,0);
		Place(S,85,150);
		Place(S,85,-75);
		Place(S,85,0).Type=EKind::Bee;
		S.Boxes.Add({FVector(85,-42,80),FVector(180,6,80),-1.f,true});
		Run(S,20);
		TestTrue(TEXT("idle time creates no heat"),S.FirePatches.IsEmpty() && !S.Stats.TrailHits);
		FSimulation Heavy=S;
		Heavy.Owned.Add(int32(EPerk::HeavyShot));
		for (FSimulation* Sim:{&S,&Heavy})
		{
			Sim->Input.Hero.X=85;
			Run(*Sim);
			if (!TestEqual(TEXT("an actual step leaves a footprint"),Sim->FirePatches.Num(),1)) { return false; }
			const auto& Patch=Sim->FirePatches[0];
			const FFeedback* Hit=Find(*Sim,EPerkSource::Trail);
			TestTrue(TEXT("the footprint and impact refer to the same location and lifetime"),Hit &&
				Hit->EffectId==Patch.Id && Hit->End.Equals(Patch.Pos,.01) &&
				Hit->EffectTime>=Patch.Born && Hit->EffectTime<Patch.Born+TrailDuration);
			TestTrue(TEXT("ground fire hits now but not through a wall or in the air"),
				Sim->Mobs[0].HP==878.f && Sim->Mobs[2].HP==900.f && Sim->Mobs[3].HP==900.f);
			TestEqual(TEXT("larger footprints can hit lateral targets"),Sim->Mobs[1].HP,Sim==&Heavy?878.f:900.f);
			Sim->Input.Hero.X=170;
			Run(*Sim,25);
			TestTrue(TEXT("two overlapping footprints respect one interval"),Sim->FirePatches.Num()==2 && Sim->Mobs[0].HP==878.f);
			Run(*Sim,22);
			TestEqual(TEXT("one further tick"),Sim->Mobs[0].HP,856.f);
			Run(*Sim,160);
			TestTrue(TEXT("fire expires without leaving a slow"),Sim->FirePatches.IsEmpty() && Sim->Stats.SlowHits==0);
		}
		for (int32 Step=0;Step<25;++Step)
		{
			S.Input.Hero.X=Step%2?170:85;
			Run(S);
		}
		TestEqual(TEXT("finite footprint budget"),S.FirePatches.Num(),18);
		S.Enter(CampaignRooms);
		TestTrue(TEXT("a new endless wave keeps the perk but clears previous fire"),
			S.FirePatches.IsEmpty() && S.Has(EPerk::Trail) && S.IsEndless());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDroneSight,"PixelShift.Perks.Drone",Flags)
	bool FDroneSight::RunTest(const FString&)
	{
		FSimulation S=Stage(EPerk::Drone);
		Place(S,455,-76);
		Place(S,685,0);
		FSimulation Fast=S;
		Fast.Owned.Add(int32(EPerk::Fast));
		FSimulation Covered=S;
		Covered.Boxes.Add({FVector(200,0,155),FVector(15,250,155),-1.f,true});
		FSimulation Shoulder=S;
		Shoulder.Boxes.Add({FVector(0,-40,155),FVector(12,9,90),-1.f});
		FSimulation EyeOnly=S;
		EyeOnly.Boxes.Add({FVector(180,-76,135),FVector(25,12,120),-1.f});
		EyeOnly.Mobs.SetNum(1);
		FSimulation PlayerOnly=S;
		PlayerOnly.Boxes.Add({FVector(180,-30,100),FVector(15,10,100),-1.f});
		PlayerOnly.Mobs.SetNum(1);
		for (FSimulation* Sim:{&S,&Fast,&Covered,&Shoulder,&EyeOnly,&PlayerOnly}) { Run(*Sim); }
		const FFeedback* Hit=Find(S,EPerkSource::Drone);
		TestTrue(TEXT("left shoulder is the actual beam origin"),Hit && Hit->End.Y<0 &&
			Hit->End.Equals(S.DronePoint(),.01) && Hit->Who==S.Mobs[0].Id &&
			S.Mobs[0].HP==876.f && S.Mobs[1].HP==900.f);
		const FFeedback* Fallback=Find(Shoulder,EPerkSource::Drone);
		TestTrue(TEXT("the companion and attack both move overhead beside a wall"),Fallback &&
			Fallback->End.Equals(Shoulder.DronePoint(),.01) && FMath::Abs(Shoulder.DronePoint().Y)<.01);
		TestTrue(TEXT("both sight lines have to be open even if the camera cuts the wall"),
			Covered.Stats.DroneHits==0 && EyeOnly.Stats.DroneHits==0 && PlayerOnly.Stats.DroneHits==0);
		Run(S,83);
		Run(Fast,83);
		TestTrue(TEXT("rapid fire shortens the companion interval"),S.Stats.DroneHits==1 && Fast.Stats.DroneHits==2 &&
			Fast.Full() && Fast.Stats.Fired[0]==0);
		FSimulation Distant=Stage(EPerk::Drone);
		Place(Distant,1300,0);
		Run(Distant,130);
		TestEqual(TEXT("distant enemies cannot be farmed"),Distant.Stats.DroneHits,0);
		FSimulation Finisher=Stage(EPerk::Drone);
		Finisher.Owned.Append({int32(EPerk::DeathBurst),int32(EPerk::Arc),int32(EPerk::Thunder)});
		Place(Finisher,330,0,5.f);
		Place(Finisher,450,0);
		Run(Finisher);
		const FFeedback* Kill=Find(Finisher,EPerkSource::Drone,EPulse::Kill);
		const FFeedback* Finish=Find(Finisher,EPerkSource::Drone);
		TestTrue(TEXT("only actual HP was credited once for the final hit"),Kill && Finish && Kill->EffectId==Finish->EffectId &&
			Finisher.Stats.DroneDamage==5.f && Finisher.Stats.Damage==5.f && Finisher.Stats.Kills==1 && Finisher.Stats.Score==100);
		TestTrue(TEXT("perk damage never spawns lightning or an explosion"),Finisher.Stats.Explosions==0 &&
			Finisher.Stats.ArcHits==0 && Finisher.Stats.ThunderHits==0 && Finisher.Mobs.Num()==1 && Finisher.Mobs[0].HP==900.f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FThunderStrike,"PixelShift.Perks.Thunder",Flags)
	bool FThunderStrike::RunTest(const FString&)
	{
		for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S=Stage(EPerk::Thunder);
			S.Current=Device;
			Place(S,550,0);
			Place(S,550,165);
			Place(S,550,-165);
			S.Boxes.Add({FVector(530,-88,95),FVector(240,12,95),-1.f,true});
			FSimulation Heavy=S;
			Heavy.Owned.Add(int32(EPerk::HeavyShot));
			FSimulation Rear=S;
			Rear.Mobs[0].Yaw=0;
			for (FSimulation* Sim:{&S,&Heavy,&Rear})
			{
				Run(*Sim,1,true);
				Run(*Sim,100);
				const bool bFront=Sim!=&Rear;
				const float Base=Tool(Device).Base*(Sim==&Heavy?1.25f:1.f);
				TestEqual(TEXT("one front strike hits its target and the visible neighbour"),Sim->Stats.ThunderHits,bFront?2:0);
				TestEqual(TEXT("lightning inherits primary size, never the weak point multiplier"),
					Sim->Stats.ThunderDamage,bFront?Base:0.f,.01f);
				const FFeedback* Bolt=Find(*Sim,EPerkSource::Thunder,EPulse::Thunder);
				const FFeedback* Hit=Find(*Sim,EPerkSource::Thunder);
				TestTrue(TEXT("one visible bolt at the real time of the weak point hit"),
					bFront?(Bolt && Hit && Bolt->EffectId==Hit->EffectId && Bolt->EffectTime==Hit->EffectTime &&
						Bolt->Pos.Equals(Hit->End,.01) && Bolt->Amount==ThunderRadius && Bolt->End.Z>Bolt->Pos.Z &&
						Sim->Events.ContainsByPredicate([Bolt](const FFeedback& E)
						{
							return E.What==EPulse::Core && E.FlightId==Bolt->FlightId && E.EffectTime==Bolt->EffectTime;
						})):!Bolt && !Hit);
				TestTrue(TEXT("a wall protects the third target from the bolt"),!Sim->Events.ContainsByPredicate([Sim](const FFeedback& E)
				{
					return E.PerkSource==EPerkSource::Thunder && E.Who==Sim->Mobs[2].Id;
				}));
			}
		}
		FSimulation Lethal=Stage(EPerk::Thunder);
		Place(Lethal,470,0,1.f);
		Place(Lethal,470,150,9.f);
		Place(Lethal,1300,0);
		Run(Lethal,1,true);
		Run(Lethal,12);
		TestTrue(TEXT("a killing weak point still strikes its neighbour exactly once"),
			Lethal.Stats.ThunderHits==1 && Lethal.Stats.ThunderDamage==9.f && Lethal.Stats.Kills==2 &&
			Lethal.Stats.Score==200 && Lethal.Stats.Damage==10.f);
		return true;
	}
}
#endif
