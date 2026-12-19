#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "ShiftBalance.h"
#include "Misc/AutomationTest.h"

namespace ShiftGMTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FSimulation Range(ETool Device=ETool::Falcon)
	{
		FSimulation S;
		S.StartGM(734123,Device);
		S.Boxes.Reset();
		S.Input.Hero=FVector(0,0,92);
		S.Input.View=FVector(-120,0,96);
		S.Input.Origin=FVector(45,0,96);
		S.Input.Ray=FVector::ForwardVector;
		return S;
	}

	static void Advance(FSimulation& S,int32 Steps,bool bFireOnce=false)
	{
		FInput Input=S.Input;
		for (int32 I=0;I<Steps;++I)
		{
			Input.bFire=bFireOnce && I==0;
			S.Tick(MaxStepSeconds,Input);
		}
	}

	static void Incoming(FSimulation& S,EShot Type,float Life,float Damage)
	{
		FFlight& F=S.Flights.AddDefaulted_GetRef();
		F.Id=++S.NextId;
		F.Type=Type;
		F.Sender=Type==EShot::Bolt?EKind::Bee:EKind::Whale;
		F.Pos=FVector(900,0,92);
		F.Landing=S.Input.Hero;
		F.Velocity=FVector(-900,0,0);
		F.Life=F.Span=Life;
		F.Damage=Damage;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMIsolation,"PixelShift.Rules.GMIsolation",Flags)
	bool FGMIsolation::RunTest(const FString&)
	{
		FSimulation S;
		S.StartGM(302,ETool::Gemini);
		Advance(S,720);
		TestTrue(TEXT("the empty range never starts a wave, a delivery, a reward or a damage window"),
			S.InGM() && S.State==EState::Fight && S.Current==ETool::Gemini && S.Full() &&
			!S.Boxes.IsEmpty() && !S.Remaining() && !S.Stats.WavesStarted && !S.Stats.SupplyDrops &&
			!S.Stats.Spawned && S.Room==0 && S.Wave==0 && S.GM.Seconds==0. && S.GM.DPS()==0.);
		S.GM.bFrozen=S.GM.bInfinite=true;
		S.GMRank(int32(EPerk::SummonPower),1);
		S.Start(302,ETool::Falcon);
		const int32 Live=S.Mobs.Num(), Waiting=S.Pending.Num();
		S.GMClear();
		TestTrue(TEXT("ordinary play resets the sandbox and rejects every GM action"),
			!S.InGM() && !S.GM.bFrozen && !S.GM.bInfinite && S.Owned.IsEmpty() && Live>0 &&
			S.Mobs.Num()==Live && S.Pending.Num()==Waiting && !S.GMSpawn(EKind::Runner) &&
			!S.GMRank(int32(EPerk::Drone),1) && !S.GMEquip(ETool::Tide) && !S.GMRevive() &&
			S.Current==ETool::Falcon && S.Stats.WavesStarted==1);
		S.Start(302,ETool::Tide,true);
		TestTrue(TEXT("the weapon preview also rejects GM commands"),!S.InGM() && !S.GMSpawn(EKind::Ram) &&
			!S.GMRank(int32(EPerk::Night),1) && !S.GMEquip(ETool::Gemini));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMInventory,"PixelShift.Rules.GMInventory",Flags)
	bool FGMInventory::RunTest(const FString&)
	{
		FSimulation S=Range();
		TestTrue(TEXT("invalid edits are ignored"),!S.GMRank(-1,1) && !S.GMRank(CardCount,1) &&
			!S.GMRank(0,0) && !S.GMRank(0,-1) && !S.GMEquip(ETool(255)) && !S.GMEquip(S.Current));
		TestEqual(TEXT("every card has a GM edit path"),CardCount,31);
		// Start with upgrades whose normal draft prerequisites have not been picked.
		for (int32 Id=CardCount-1;Id>=0;--Id)
		{
			const int32 Cap=RankLimit(Id);
			const int32 Want=Cap==MAX_int32?6:Cap;
			TestTrue(TEXT("add, clamp, and reject a rank above the cap"),
				S.GMRank(Id,Cap==MAX_int32?6:Cap+1) && S.Rank(EPerk(Id))==Want &&
				(Cap==MAX_int32 || !S.GMRank(Id,1)));
		}
		TestTrue(TEXT("added levels have real effects, without a draft or an automatic deployment"),
			S.Owned.Num()==31 && S.MaxHP==330.f && S.HP==330.f && S.Shield==30.f && S.bBarrierReady &&
			S.DroneCount()==5 && S.TurretCount()==10 && S.Turrets.IsEmpty() && S.Full() && S.Count()==54 &&
			!S.Events.ContainsByPredicate([](const FFeedback& E){ return E.What==EPulse::Pick; }));
		S.Count()-=3;
		if (!TestTrue(TEXT("start reloading the expanded magazine"),S.Reload())) { return false; }
		S.Wait=.25f;
		for (ETool ToolId:{ETool::Gemini,ETool::Tide,ETool::Falcon})
		{
			TestTrue(TEXT("switching instantly equips a full expanded magazine and preserves cooldowns and buffs"),
				S.GMEquip(ToolId) && S.Current==ToolId && S.Count()==3*Tool(ToolId).Capacity &&
				S.Refill==0.f && S.Wait==.25f && S.Shield==30.f && S.Owned.Num()==31 && S.ProjectileScale()==11.f);
		}
		S.Count()-=5;
		for (int32 Id=0;Id<CardCount;++Id)
		{
			const int32 Before=S.Rank(EPerk(Id));
			TestTrue(TEXT("single-step removal and complete removal drop all ranks and reject underflow"),
				S.GMRank(Id,-1) && S.Rank(EPerk(Id))==Before-1 && (Before==1 || S.GMRank(Id,-Before)) &&
				!S.GMRank(Id,-1) && !S.Has(EPerk(Id)) && S.ExtraRanks[Id]==0);
		}
		TestTrue(TEXT("removing all cards restores baseline stats and keeps the five spent rounds"),
			S.Owned.IsEmpty() && S.MaxHP==120.f && S.HP==120.f && S.Shield==0.f && !S.bBarrierReady &&
			S.Count()==13 && S.Capacity()==18 && !S.Stats.DroneCount && !S.Stats.ArcCount && !S.Stats.TurretCount);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMRemoval,"PixelShift.Rules.GMRemoval",Flags)
	bool FGMRemoval::RunTest(const FString&)
	{
		FSimulation S=Range();
		if (!TestTrue(TEXT("place a real turret with two slots"),S.GMRank(int32(EPerk::Trail),2) &&
			S.GMRank(int32(EPerk::Turret),2) && S.DeployTurret())) { return false; }
		Advance(S,110);
		for (int32 Step=0;Step<40;++Step)
		{
			S.Input.Hero.Y+=5.;
			Advance(S,1);
		}
		TestEqual(TEXT("walking two metres leaves two fire patches"),S.FirePatches.Num(),2);
		if (!TestTrue(TEXT("the second turret fits two metres from the first"),
			S.DeployTurret() && S.Turrets.Num()==2)) { return false; }
		const int32 Newest=S.Turrets.Last().Id;
		TestTrue(TEXT("lowering the cap retires the oldest installation"),S.GMRank(int32(EPerk::Turret),-1) &&
			S.Turrets.Num()==1 && S.Turrets[0].Id==Newest);
		TestTrue(TEXT("removal clears installed turrets, placement cooldown and old fire"),
			S.GMRank(int32(EPerk::Turret),-1) && S.Turrets.IsEmpty() && S.DeployWait()==0.f &&
			S.GMRank(int32(EPerk::Trail),-2) && S.FirePatches.IsEmpty());
		// Below the teleport cutoff, a stale previous foot position would create a patch.
		S.Input.Hero.Y=300;
		S.GMRank(int32(EPerk::Trail),1);
		Advance(S,1);
		TestTrue(TEXT("re-adding trail does not draw a path from an earlier position"),S.FirePatches.IsEmpty());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMPlacement,"PixelShift.Rules.GMPlacement",Flags)
	bool FGMPlacement::RunTest(const FString&)
	{
		FSimulation S=Range();
		S.Input.View.Y=60;
		S.GM.bFrozen=true;
		for (int32 I=0;I<KindCount;++I)
		{
			const EKind Type=EKind(I);
			if (Type==EKind::Boss) { continue; }
			if (!TestTrue(TEXT("place a non-boss including elite and challenge enemies"),
				S.GMSpawn(Type) && S.Mobs.Num()==1)) { return false; }
			const FParcel& P=S.Mobs[0];
			TestTrue(TEXT("level view keeps the camera shoulder offset at eight metres"),
				P.Type==Type && P.Alive() && P.Act==EAct::Chase && P.Pos.Equals(FVector(800,60,0),.01) &&
				S.Passable(P.Pos,Kind(Type).Radius,S.Boxes) && S.Visible(S.Input.Hero,P.Center()));
			S.GMClear();
		}
		S.Input.Ray=FVector(620,0,-96).GetSafeNormal();
		for (EBossForm Form:{EBossForm::Sorter,EBossForm::Press,EBossForm::Overlord})
		{
			if (!TestTrue(TEXT("place the selected boss"),S.GMSpawn(EKind::Boss,Form) && S.Mobs.Num()==1)) { return false; }
			const FParcel& P=S.Mobs[0];
			TestTrue(TEXT("downward aim uses the floor intersection and correct boss health"),P.BossForm==Form &&
				P.Pos.Equals(FVector(500,60,0),.01) && P.MaxHP==Balance::BossLife[int32(Form)] && P.HP==P.MaxHP);
			S.GMClear();
		}
		S.Input.Ray=FVector(1,0,.25).GetSafeNormal();
		if (!TestTrue(TEXT("occupied crosshairs get a distinct legal alternative"),
			S.GMSpawn(EKind::Runner) && S.GMSpawn(EKind::Runner) && S.Mobs.Num()==2 &&
			S.Mobs[0].Pos.Equals(FVector(800,60,0),.01) && S.Mobs[1].Pos.X>0 &&
			FVector::Dist2D(S.Mobs[0].Pos,S.Mobs[1].Pos)>=175.)) { return false; }
		S.GMClear();
		// The player can see the original point, but the camera sits farther left.
		S.Boxes.Add({FVector(100,60,80),FVector(8,6,80),-1.f});
		const FVector Hidden(800,60,50);
		TestTrue(TEXT("a camera-only obstruction also redirects the spawn"),
			S.Visible(S.Input.Hero,Hidden) && !S.ViewVisible(S.Input.View,Hidden) &&
			S.GMSpawn(EKind::Runner) && S.Mobs.Num()==1 &&
			S.ViewVisible(S.Input.View,S.Mobs[0].Pos+FVector(0,0,50)));
		S.GMClear();
		S.Boxes.Reset();
		S.Boxes.Add({FVector(400,0,140),FVector(30,1700,140),-1.f,true});
		TestTrue(TEXT("a cutaway container forces a clear point on the near side"),
			S.GMSpawn(EKind::Runner) && S.Mobs.Num()==1 && S.Mobs[0].Pos.X>0 && S.Mobs[0].Pos.X<310. &&
			S.Passable(S.Mobs[0].Pos,60.f,S.Boxes) && S.Visible(S.Input.Hero,S.Mobs[0].Center()));
		S.GMClear();
		const int32 Total=S.Stats.Spawned;
		TestTrue(TEXT("a blocked arena cannot spawn an embedded boss"),!S.GMSpawn(EKind::Boss));
		S.Boxes.Reset();
		TestTrue(TEXT("invalid types do not spawn"),!S.GMSpawn(EKind(255)) && !S.GMSpawn(EKind::Boss,EBossForm(255)));
		S.Input.Ray=FVector::UpVector;
		TestTrue(TEXT("invalid directions and types do not consume a spawn"),!S.GMSpawn(EKind::Runner) &&
			S.Mobs.IsEmpty() && S.Stats.Spawned==Total);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMBossIsolation,"PixelShift.Rules.GMBossIsolation",Flags)
	bool FGMBossIsolation::RunTest(const FString&)
	{
		FSimulation S=Range();
		S.Input.View.Z=S.Input.Origin.Z=242.;
		const FInput Aim=S.Input;
		if (!TestTrue(TEXT("first boss"),S.GMSpawn(EKind::Boss,EBossForm::Press))) { return false; }
		S.Input.Ray=-FVector::ForwardVector;
		if (!TestTrue(TEXT("opposing second boss"),S.GMSpawn(EKind::Boss,EBossForm::Sorter) &&
			S.Mobs.Num()==2)) { return false; }
		S.Input=Aim;
		const int32 First=S.Mobs[0].Id, Second=S.Mobs[1].Id;
		S.Mobs[0].HP=1.f;
		S.Mobs[1].Shots=1;
		for (FParcel& P:S.Mobs)
		{
			P.Target=S.Input.Hero;
			P.Origin=P.Pos;
			P.Action(EAct::Tell,.001f);
		}
		Advance(S,1);
		TestTrue(TEXT("both bosses launch their own real attacks"),
			S.Flights.ContainsByPredicate([First](const FFlight& F){ return F.SenderId==First && F.Delay>0; }) &&
			S.Flights.ContainsByPredicate([Second](const FFlight& F){ return F.SenderId==Second && F.Type==EShot::Drop; }));
		S.GM.bFrozen=true;
		Advance(S,10,true);
		TestTrue(TEXT("killing the first boss drops only its own active and delayed attacks"),
			S.Stats.BossKills==1 && S.Mobs.Num()==1 && S.Mobs[0].Id==Second && !S.bBossDown &&
			S.Flights.Num()==3 && !S.Flights.ContainsByPredicate([Second](const FFlight& F)
			{
				return F.SenderId!=Second || F.Type!=EShot::Drop || F.Life<=0.f;
			}) && S.BossFlags==0 && S.Stats.WavesStarted==0 && S.State==EState::Fight);
		S.GM.bFrozen=false;
		Advance(S,170);
		TestTrue(TEXT("the surviving boss can still deal damage"),S.Stats.Hurt==1 && S.LastHurt==EKind::Boss);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMFreeze,"PixelShift.Rules.GMFreeze",Flags)
	bool FGMFreeze::RunTest(const FString&)
	{
		FSimulation S=Range(ETool::Gemini);
		if (!TestTrue(TEXT("place the charging enemy"),S.GMSpawn(EKind::Crab))) { return false; }
		S.Mobs[0].Origin=S.Mobs[0].Pos;
		S.Mobs[0].Target=FVector::ZeroVector;
		S.Mobs[0].Action(EAct::Lunge,1.f);
		Incoming(S,EShot::Bolt,2.f,10.f);
		Incoming(S,EShot::Drop,.5f,10.f);
		Incoming(S,EShot::Bolt,2.f,10.f);
		S.Flights.Last().Delay=.24f;
		Advance(S,3);
		S.GM.bFrozen=true;
		const FInput Aim=S.Input;
		S.Input.Ray=FVector::RightVector;
		if (!TestTrue(TEXT("place a new elite while frozen"),S.GMSpawn(EKind::Ram))) { return false; }
		S.Input=Aim;
		const auto Before=S.Mobs;
		const auto IncomingShots=S.Flights;
		Advance(S,180,true);
		if (!TestTrue(TEXT("frozen enemies remain hittable while enemy bolts, circles and delays wait"),
			S.Mobs.Num()==2 && S.Mobs[0].HP<Before[0].HP && S.Stats.Fired[1]==1 && !S.Stats.Hurt &&
			S.Flights.Num()==3 && IncomingShots.Num()==3)) { return false; }
		for (int32 I=0;I<S.Mobs.Num();++I)
		{
			const auto& P=S.Mobs[I];
			TestTrue(TEXT("old and new enemies keep their action and position"),
				P.Age==Before[I].Age && P.Act==Before[I].Act && P.Timer==Before[I].Timer && P.Pos==Before[I].Pos);
		}
		for (int32 I=0;I<S.Flights.Num();++I)
		{
			const auto& F=S.Flights[I];
			TestTrue(TEXT("no enemy flight consumes time"),F.Pos==IncomingShots[I].Pos &&
				F.Life==IncomingShots[I].Life && F.Delay==IncomingShots[I].Delay);
		}
		S.GM.bFrozen=false;
		Advance(S,1);
		TestTrue(TEXT("the very next step resumes both enemies and all three attack clocks"),
			S.Mobs.Num()==2 && S.Mobs[0].Timer<Before[0].Timer && S.Mobs[0].Pos!=Before[0].Pos &&
			S.Mobs[1].Age>Before[1].Age && S.Flights.Num()==3 && S.Flights[0].Pos!=IncomingShots[0].Pos &&
			S.Flights[1].Life<IncomingShots[1].Life && S.Flights[2].Delay<IncomingShots[2].Delay);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMMeter,"PixelShift.Rules.GMMeter",Flags)
	bool FGMMeter::RunTest(const FString&)
	{
		FSimulation S=Range();
		S.GM.bFrozen=S.GM.bInfinite=true;
		if (!TestTrue(TEXT("the weak point is under the crosshair"),S.GMSpawn(EKind::Whale) &&
			S.Aim().bAimedCore)) { return false; }
		S.Mobs[0].HP=1.f;
		Advance(S,120);
		Advance(S,1,true);
		TestTrue(TEXT("neither idle time nor pulling the trigger starts the clock"),
			S.InTransit() && S.GM.Seconds==0. && S.GM.Damage==0. && S.GM.DPS()==0.);
		for (int32 I=0;I<12 && S.GM.Damage==0.;++I) { Advance(S,1); }
		const double Critical=26.*1.65;
		TestTrue(TEXT("the first weak point hit starts the meter and credits full uncapped damage"),
			S.Stats.Criticals==1 && S.Mobs.Num()==1 && S.Mobs[0].HP==1.f && S.GM.Seconds==MaxStepSeconds &&
			FMath::IsNearlyEqual(S.GM.Damage,Critical,.001) && S.Stats.Kills==0);
		Advance(S,119);
		TestTrue(TEXT("one combat second after the impact includes the gaps between shots"),
			FMath::IsNearlyEqual(S.GM.Seconds,1.,.0001) && FMath::IsNearlyEqual(S.GM.DPS(),Critical,.001));
		S.GM.ResetMeter();
		Advance(S,60);
		TestTrue(TEXT("reset does not erase the fight or start a new clock until the next hit"),
			S.GM.Damage==0. && S.GM.Seconds==0. && S.GM.DPS()==0. && S.Stats.Criticals==1 &&
			S.GM.bFrozen && S.GM.bInfinite && S.Mobs.Num()==1);
		S.GM.bInfinite=false;
		Advance(S,120,true);
		TestTrue(TEXT("ordinary health only credits the last remaining point and the range stays open"),
			S.GM.Damage==1. && S.Mobs.IsEmpty() && S.Stats.Kills==1 && S.State==EState::Fight &&
			S.Stats.WavesStarted==0 && S.Stats.SupplyDrops==0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMSharedDamage,"PixelShift.Rules.GMSharedDamage",Flags)
	bool FGMSharedDamage::RunTest(const FString&)
	{
		FSimulation S=Range();
		S.GM.bFrozen=S.GM.bInfinite=true;
		S.GMRank(int32(EPerk::Drone),1);
		S.GMRank(int32(EPerk::Turret),1);
		S.GMRank(int32(EPerk::SummonPower),2);
		S.GMRank(int32(EPerk::SummonBounce),1);
		if (!TestTrue(TEXT("deploy with two targets"),S.DeployTurret() && S.GMSpawn(EKind::Runner))) { return false; }
		S.Input.View.Y=400.;
		if (!TestTrue(TEXT("second jump target"),S.GMSpawn(EKind::Runner) && S.Mobs.Num()==2)) { return false; }
		for (auto& P:S.Mobs) { P.HP=1.f; }
		Advance(S,1);
		TestTrue(TEXT("the drone and turret each get an independent bounce and no duplicate credit"),
			S.Stats.DroneHits==2 && S.Stats.TurretHits==2 && S.Stats.DroneDamage==54.f && S.Stats.TurretDamage==63.f &&
			S.GM.Damage==117. && S.Stats.Damage==117.f && !S.Stats.Kills);
		S.GMClear();
		TestTrue(TEXT("clear removes turrets and targets while preserving the loadout and damage window"),
			S.Turrets.IsEmpty() && S.Mobs.IsEmpty() && S.GM.Damage==117. && S.Owned.Num()==4);

		FSimulation Arc=Range();
		Arc.GM.bFrozen=Arc.GM.bInfinite=true;
		Arc.GMRank(int32(EPerk::Arc),1);
		Arc.GMRank(int32(EPerk::HeavyShot),1);
		for (double Side:{0.,400.,600.})
		{
			Arc.Input.View.Y=Side;
			if (!TestTrue(TEXT("place separate arc and splash targets"),
				Arc.GMSpawn(Side==0.?EKind::Whale:EKind::Runner))) { return false; }
			Arc.Mobs.Last().HP=1.f;
		}
		Arc.Input.View.Y=0;
		Advance(Arc,12,true);
		TestTrue(TEXT("the player hit, arc and terminal splash each contribute exactly once"),
			Arc.Stats.Criticals==1 && Arc.Stats.ArcHits==2 && Arc.Stats.SplashHits==1 &&
			FMath::IsNearlyEqual(Arc.Stats.ArcDamage,13.f*1.35f,.001f) &&
			FMath::IsNearlyEqual(Arc.GM.Damage,26.*1.65+13.*1.35,.001) && !Arc.Stats.Kills);

		FSimulation Tide=Range(ETool::Tide);
		Tide.GM.bFrozen=Tide.GM.bInfinite=true;
		if (!TestTrue(TEXT("vortex target"),Tide.GMSpawn(EKind::Whale))) { return false; }
		Tide.Mobs[0].HP=1.f;
		Advance(Tide,1,true);
		if (!TestTrue(TEXT("swapping weapon leaves an old active vortex in flight"),Tide.GMEquip(ETool::Gemini) &&
			Tide.Flights.Num()==1 && Tide.Flights[0].Type==EShot::Wave)) { return false; }
		Advance(Tide,144);
		const auto& M=Tide.Stats;
		TestTrue(TEXT("all sustained damage is included once and the launch weapon determines the damage"),
			M.VortexTicks>=2 && M.VortexHits==M.VortexTicks+1 && M.Criticals==1 && M.Kills==0 &&
			FMath::IsNearlyEqual(M.VortexTickDamage,56.f*.65f*M.VortexTicks,.001f) &&
			FMath::IsNearlyEqual(Tide.GM.Damage,56.*1.65+M.VortexTickDamage,.001) &&
			FMath::IsNearlyEqual(Tide.GM.Damage,double(M.VortexDamage),.001) && Tide.GM.Seconds>0. &&
			FMath::IsNearlyEqual(Tide.GM.DPS(),M.VortexDamage/Tide.GM.Seconds,.001));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGMRecovery,"PixelShift.Rules.GMRecovery",Flags)
	bool FGMRecovery::RunTest(const FString&)
	{
		FSimulation S=Range(ETool::Tide);
		S.GMRank(int32(EPerk::Foam),1);
		S.GMRank(int32(EPerk::Barrier),1);
		S.GMRank(int32(EPerk::Magazine),2);
		S.GMRank(int32(EPerk::Night),2);
		S.GMRank(int32(EPerk::Turret),1);
		S.GMRank(int32(EPerk::Trail),1);
		const auto Build=S.Owned;
		if (!TestTrue(TEXT("start the test with a deployment and a real enemy"),
			S.DeployTurret() && S.GMSpawn(EKind::Whale))) { return false; }
		Incoming(S,EShot::Drop,.001f,999.f);
		Advance(S,80,true);
		TestTrue(TEXT("barrier prevents the first lethal hit"),S.State==EState::Fight &&
			!S.bBarrierReady && S.Stats.BlockedHits==1 && S.Count()<S.Capacity());
		Incoming(S,EShot::Drop,.001f,999.f);
		Advance(S,1);
		TestTrue(TEXT("death stops combat and disables ordinary editing"),S.State==EState::Defeat && S.HP==0.f &&
			!S.GMSpawn(EKind::Runner) && !S.GMEquip(ETool::Gemini) && !S.GMRank(int32(EPerk::Night),1));
		const double Result=S.GM.Damage;
		const double Duration=S.GM.Seconds;
		Advance(S,60);
		if (!TestTrue(TEXT("revival preserves the run, meter and build and returns to an empty room"),
			S.GMRevive() && S.State==EState::Fight && S.Mobs.IsEmpty() && S.Turrets.IsEmpty() &&
			S.Owned==Build && S.HP==190.f && S.Shield==30.f && S.bBarrierReady && S.Count()==12 &&
			S.Current==ETool::Tide && S.GM.Damage==Result && S.GM.Seconds==Duration && !S.GMRevive())) { return false; }
		if (!TestTrue(TEXT("the next test can begin immediately"),S.DeployTurret() && S.GMSpawn(EKind::Ram))) { return false; }
		Advance(S,1,true);
		S.Input.Hero.Y=100;
		Advance(S,1);
		Incoming(S,EShot::Bolt,1.f,15.f);
		TestTrue(TEXT("both attack directions and a trail are active"),S.Flights.Num()>=2 && !S.FirePatches.IsEmpty());
		S.GMClear();
		TestTrue(TEXT("clear removes all live attacks, installations and their queued effects"),
			S.Mobs.IsEmpty() && S.Flights.IsEmpty() && S.FirePatches.IsEmpty() && S.Turrets.IsEmpty() &&
			S.Events.IsEmpty() && S.Owned==Build && S.State==EState::Fight && S.DeployWait()==0.f);
		return true;
	}
}
#endif
