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
		S.Pending.Reset();
		S.bDisableSupplies=true;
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
		S.ExtraRanks[int32(EPerk::Orbit)]=1;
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
				Hit->EffectTime>=Patch.Born && Hit->EffectTime<Patch.Born+Sim->TrailLifetime());
			TestTrue(TEXT("ground fire hits now but not through a wall or in the air"),
				Sim->Mobs[0].HP==878.f && Sim->Mobs[2].HP==900.f && Sim->Mobs[3].HP==900.f);
			TestEqual(TEXT("larger footprints can hit lateral targets"),Sim->Mobs[1].HP,Sim==&Heavy?878.f:900.f);
			Sim->Input.Hero.X=170;
			Run(*Sim,25);
			TestTrue(TEXT("two overlapping footprints respect one interval"),Sim->FirePatches.Num()==2 && Sim->Mobs[0].HP==878.f);
			Run(*Sim,22);
			TestEqual(TEXT("one further tick"),Sim->Mobs[0].HP,856.f);
			Run(*Sim,160);
			TestTrue(TEXT("the patch still burns after the old 1.5 second cutoff"),!Sim->FirePatches.IsEmpty());
			Run(*Sim,180);
			TestTrue(TEXT("fire expires without leaving a slow"),Sim->FirePatches.IsEmpty() && Sim->Stats.SlowHits==0);
		}
		for (int32 Step=0;Step<105;++Step)
		{
			S.Input.Hero.X=Step%2?170:85;
			Run(S);
		}
		TestEqual(TEXT("finite footprint budget"),S.FirePatches.Num(),96);
		S.Enter(CampaignRooms);
		TestTrue(TEXT("a new endless wave keeps the perk but clears previous fire"),
			S.FirePatches.IsEmpty() && S.Has(EPerk::Trail) && S.IsEndless());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrbitRanks,"PixelShift.Perks.OrbitRanks",Flags)
	bool FOrbitRanks::RunTest(const FString&)
	{
		for (int32 Level=1;Level<=6;++Level)
		{
			FSimulation S=Stage(EPerk::Orbit);
			S.ExtraRanks[int32(EPerk::Orbit)]=Level-1;
			for (int32 I=0;I<Level;++I)
			{
				const FVector Point=FRotator(0,360.*I/Level,0).Vector()*148.;
				Place(S,Point.X,Point.Y);
			}
			Run(S);
			TestTrue(TEXT("each additional blade can make an independent contact on the same step"),
				S.OrbitCount()==Level && S.Stats.OrbitHits==Level && S.Stats.OrbitDamage==38.f*Level);
			for (const FParcel& P:S.Mobs)
			{
				TestEqual(TEXT("one opening cut per target"),P.HP,862.f);
				TestEqual(TEXT("retouch spacing follows blade count"),P.NextOrbitHit-S.Age,FMath::Min(.45f,1.08f/Level),.0001f);
			}
			Run(S,12);
			TestEqual(TEXT("overlapping blades do not damage every frame"),S.Stats.OrbitHits,Level);
			Run(S,144/Level);
			TestTrue(TEXT("the next pass can hit even at maximum blade count"),S.Stats.OrbitHits>=Level*2);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrailRanks,"PixelShift.Perks.TrailRanks",Flags)
	bool FTrailRanks::RunTest(const FString&)
	{
		for (int32 Level=1;Level<=5;++Level)
		{
			const float Time=3.f+.5f*(Level-1), Damage=22.f+8.f*(Level-1), Radius=86.f+14.f*(Level-1);
			FSimulation S=Stage(EPerk::Trail);
			S.ExtraRanks[int32(EPerk::Trail)]=Level-1;
			// Ground contact includes half of the whale's 88 cm body radius.
			Place(S,85,Radius+43,2000);
			Place(S,85,Radius+45,2000);
			Run(S);
			S.Input.Hero.X=85;
			Run(S);
			if (!TestTrue(TEXT("each rank lays one patch with its own range and lifetime"),
				S.FirePatches.Num()==1 && S.FirePatches[0].Radius==Radius && S.TrailLifetime()==Time)) { return false; }
			TestTrue(TEXT("the real contact edge advances 14 cm per rank"),
				S.Mobs[0].HP==2000.f-Damage && S.Mobs[1].HP==2000.f);
			Run(S,44);
			TestEqual(TEXT("the second tick gains the same eight damage per rank"),S.Stats.TrailDamage,Damage*2);
			Run(S,FMath::RoundToInt(Time*120.f)-47);
			TestTrue(TEXT("the patch is still dangerous just before expiry"),S.FirePatches.Num()==1 && S.Stats.TrailHits>2);
			S.Mobs[1].Pos.Y=0;
			Run(S);
			TestEqual(TEXT("stepping onto the last live frame deals a real hit"),S.Mobs[1].HP,2000.f-Damage);
			Run(S,3);
			const float FinalDamage=S.Stats.TrailDamage;
			Run(S,46);
			TestTrue(TEXT("between three and five seconds the patch fully expires"),
				S.FirePatches.IsEmpty() && S.Stats.TrailDamage==FinalDamage);
			S.Owned.Add(int32(EPerk::HeavyShot));
			S.ExtraRanks[int32(EPerk::HeavyShot)]=MaxHeavy-1;
			TestEqual(TEXT("heavy size synergy applies only once"),S.TrailRadius(),1.5f*Radius);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTurretDeployment,"PixelShift.Perks.TurretDeployment",Flags)
	bool FTurretDeployment::RunTest(const FString&)
	{
		FSimulation S=Stage(EPerk::Turret);
		S.Room=1;
		Place(S,1400,1200,5000);
		Run(S,12);
		TestTrue(TEXT("ownership and movement alone do not install a turret"),S.Turrets.IsEmpty());
		S.Input.Ray=FVector(0,.8,-.6);
		if (!TestTrue(TEXT("E projects exactly two meters forward on the floor"),
			S.DeployTurret() && S.Turrets.Num()==1 && S.Turrets[0].Pos.Equals(FVector(0,200,0),.01) &&
			FMath::IsNearlyEqual(S.DeployWait(),.85f))) { return false; }
		const FTurret First=S.Turrets[0];
		S.Input.Ray=FVector::ForwardVector;
		TestFalse(TEXT("a valid site cannot bypass cooldown"),S.DeployTurret());
		Run(S,104);
		S.Input.Ray=FVector::RightVector;
		S.Input.Hero.X=149;
		TestFalse(TEXT("turrets need 150 cm clearance even at capacity"),S.DeployTurret());
		S.Input.Hero.X=0;
		S.Input.Ray=FVector::UpVector;
		TestFalse(TEXT("a vertical ray cannot choose a random direction"),S.DeployTurret());
		S.Input.Ray=FVector::ForwardVector;
		S.Input.Hero.Z=190;
		TestFalse(TEXT("reject a placement while airborne"),S.DeployTurret());
		S.Input.Hero=FVector(1650,0,92);
		TestFalse(TEXT("do not clamp out-of-bounds placements into the room"),S.DeployTurret());
		S.Input.Hero=FVector(0,0,92);
		for (const double X:{90.,200.})
		{
			S.Boxes.Add({FVector(X,0,100),FVector(10,70,100),-1.f,true});
			TestFalse(TEXT("neither the path nor the footprint can cross cargo"),S.DeployTurret());
			S.Boxes.Reset();
		}
		Place(S,200,0);
		TestFalse(TEXT("do not deploy inside an enemy"),S.DeployTurret());
		S.Mobs.Pop();
		S.Supplies.AddDefaulted_GetRef().Landing=FVector(200,0,43);
		TestFalse(TEXT("do not deploy inside a supply landing"),S.DeployTurret());
		S.Supplies.Reset();
		S.State=EState::Choice;
		TestFalse(TEXT("cannot install from the choice screen"),S.DeployTurret());
		S.State=EState::Fight;
		if (!TestTrue(TEXT("invalid requests at capacity preserve the original id, charge and location"),
			S.Stats.Deployments==1 && S.DeployWait()==0 && S.Turrets.Num()==1 &&
			S.Turrets[0].Id==First.Id && S.Turrets[0].Pos==First.Pos)) { return false; }
		S.Mobs.Reset();
		Run(S);
		if (!TestTrue(TEXT("clearing wave one leaves the turret in place"),S.State==EState::Between &&
			S.Turrets.Num()==1 && S.Turrets[0].Id==First.Id)) { return false; }
		S.Input.Hero=FVector(-900,-900,92);
		S.Delay=0;
		Run(S);
		TestTrue(TEXT("the second wave inherits a fixed installation"),S.Wave==1 && S.State==EState::Fight &&
			S.Turrets.Num()==1 && S.Turrets[0].Pos==First.Pos);
		S.Mobs.Reset();
		S.Pending.Reset();
		Run(S);
		S.Delay=0;
		Run(S);
		S.Offer[0]=int32(EPerk::Night);
		S.OfferRanks[0]=3;
		const float LifeBefore=S.MaxHP;
		if (!TestTrue(TEXT("a normal card transition preserves the same turret"),S.Choose(0) && S.Room==2 &&
			S.Rank(EPerk::Night)==3 && S.MaxHP==LifeBefore+105.f &&
			S.Turrets.Num()==1 && S.Turrets[0].Id==First.Id && S.Turrets[0].Pos==First.Pos)) { return false; }
		S.Mobs.Reset();
		S.Input.Hero=FVector(0,0,92);
		TestTrue(TEXT("a legal replacement consumes the oldest only after validation"),
			S.DeployTurret() && S.Stats.Deployments==2 && S.Turrets.Num()==1 &&
			S.Turrets[0].Id!=First.Id && S.Turrets[0].Pos==FVector(200,0,0));
		S.Start(411,ETool::Falcon);
		TestTrue(TEXT("a new run clears installations and requires the card again"),S.Turrets.IsEmpty() && !S.DeployTurret());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDroneFormation,"PixelShift.Perks.DroneFormation",Flags)
	bool FDroneFormation::RunTest(const FString&)
	{
		FSimulation S=Stage(EPerk::Drone);
		FVector Local[MaxDrones];
		for (int32 Count=1;Count<=MaxDrones;++Count)
		{
			S.ExtraRanks[int32(EPerk::Drone)]=Count-1;
			TestEqual(TEXT("one slot per rank"),S.DroneCount(),Count);
			S.Input.HeroYaw=0.;
			S.Input.Ray=FVector::ForwardVector;
			const FVector NewSlot=S.DronePoint(Count-1)-S.Input.Hero;
			Local[Count-1]=NewSlot;
			TestTrue(TEXT("every slot is behind the left shoulder"),NewSlot.X<0. && NewSlot.Y<0.);
			for (int32 I=0;I<Count-1;++I)
			{
				TestTrue(TEXT("staggered slots leave room for the wings"),
					FMath::Abs(NewSlot.Z-Local[I].Z)>=24. || FMath::Abs(NewSlot.Y-Local[I].Y)>=60.);
			}
			for (double Yaw:{0.,90.,-135.,180.})
			{
				S.Age+=.37f;
				S.Input.Hero+=FVector(7,-14,3);
				S.Input.HeroYaw=Yaw;
				S.Input.Ray=FVector::UpVector;
				for (int32 I=0;I<Count;++I)
				{
					const FVector Delta=S.DronePoint(I)-S.Input.Hero;
					TestTrue(TEXT("time, camera, movement and upgrades preserve pawn-local slots"),
						FRotator(0,Yaw,0).UnrotateVector(Delta).Equals(Local[I],.001));
				}
			}
		}
		S.Input.Hero=FVector(0,-1530,92);
		S.Input.HeroYaw=0.;
		Place(S,450,-1500);
		Run(S);
		TestEqual(TEXT("the arena edge alone never prevents a clear shot"),S.Stats.DroneHits,MaxDrones);
		for (int32 I=0;I<MaxDrones;++I)
		{
			const FVector At=S.DronePoint(I);
			TestTrue(TEXT("edge slots never move overhead"),At.Equals(S.Input.Hero+Local[I],.001));
		}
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
		const FVector Slot=Shoulder.DronePoint();
		Shoulder.Boxes.Add({(Shoulder.Input.Hero+Slot)*.5,FVector(8,8,80),-1.f,true});
		FSimulation EyeOnly=S;
		EyeOnly.Boxes.Add({FVector(180,-65,135),FVector(25,12,120),-1.f});
		FSimulation Alternate=EyeOnly;
		EyeOnly.Mobs.SetNum(1);
		FSimulation PlayerOnly=S;
		PlayerOnly.Boxes.Add({FVector(180,-30,100),FVector(15,10,100),-1.f});
		PlayerOnly.Mobs.SetNum(1);
		for (FSimulation* Sim:{&S,&Fast,&Covered,&Shoulder,&EyeOnly,&PlayerOnly}) { Run(*Sim); }
		const FFeedback* Hit=Find(S,EPerkSource::Drone);
		TestTrue(TEXT("left shoulder is the actual beam origin"),Hit && Hit->End.Y<0 &&
			Hit->End.Equals(S.DronePoint(),.01) && Hit->Who==S.Mobs[0].Id &&
			S.Mobs[0].HP==876.f && S.Mobs[1].HP==900.f);
		const FFeedback* ClearShot=Find(Shoulder,EPerkSource::Drone);
		TestTrue(TEXT("cover between player and companion neither shifts the slot nor blocks a clear shot"),
			!Shoulder.Visible(Shoulder.Input.Hero,Slot) && Shoulder.DronePoint().Equals(Slot,.01) &&
			ClearShot && ClearShot->End.Equals(Slot,.01) && Shoulder.Stats.DroneHits==1);
		TestTrue(TEXT("both sight lines have to be open even if the camera cuts the wall"),
			Covered.Stats.DroneHits==0 && EyeOnly.Stats.DroneHits==0 && PlayerOnly.Stats.DroneHits==0);
		Run(Alternate);
		const FFeedback* Other=Find(Alternate,EPerkSource::Drone);
		TestTrue(TEXT("a wall blocking one target leaves the other available on the same tick"),
			Other && Other->Who==Alternate.Mobs[1].Id && Other->End.Equals(Slot,.01));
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
			Place(S,550,150);
			Place(S,550,-165);
			S.Boxes.Add({FVector(530,-128,95),FVector(240,12,95),-1.f,true});
			FSimulation Heavy=S;
			Heavy.Owned.Add(int32(EPerk::HeavyShot));
			FSimulation Rear=S;
			Rear.Mobs[0].Yaw=0;
			for (FSimulation* Sim:{&S,&Heavy,&Rear})
			{
				Run(*Sim,1,true);
				Run(*Sim,100);
				const bool bFront=Sim!=&Rear;
				const float Base=Tool(Device).Base;
				TestEqual(TEXT("one front strike hits its target and the visible neighbour"),Sim->Stats.ThunderHits,bFront?2:0);
				TestEqual(TEXT("both bolt contacts use half base damage regardless of projectile size or weak point bonus"),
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
			const auto IsCore=[](const FFeedback& E) { return E.What==EPulse::Core; };
			const FFeedback* NormalCore=S.Events.FindByPredicate(IsCore);
			const FFeedback* HeavyCore=Heavy.Events.FindByPredicate(IsCore);
			TestTrue(TEXT("enlarging a shot changes neither its weak point damage nor its lightning damage"),
				NormalCore && HeavyCore && NormalCore->Amount==HeavyCore->Amount &&
				S.Stats.ThunderDamage==Heavy.Stats.ThunderDamage);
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
