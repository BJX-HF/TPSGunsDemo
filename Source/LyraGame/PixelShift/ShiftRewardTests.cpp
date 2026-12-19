#include "ShiftRules.h"
#include "ShiftBalance.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftRewardTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FSimulation Arena(int32 Seed=11,int32 Room=0)
	{
		FSimulation S;
		S.State=EState::Fight;
		S.Room=Room;
		S.Seed=Seed;
		S.bDisableSupplies=true;
		S.Input.Hero=FVector(0,0,92);
		S.Input.View=FVector(-160,0,96);
		S.Input.Origin=FVector(60,0,96);
		return S;
	}

	static FParcel& Target(FSimulation& S,double X=600,double Y=0,EKind Type=EKind::Whale)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=Type;
		P.Pos=FVector(X,Y,0);
		P.Yaw=0;
		P.MaxHP=P.HP=5000;
		P.Action(EAct::Rest,200);
		return P;
	}

	static void Step(FSimulation& S,int32 Frames=1)
	{
		for (int32 I=0;I<Frames;++I) { S.Tick(MaxStepSeconds,S.Input); }
	}

	// A real projectile entering the body on the next simulation step.
	static FFlight& Incoming(FSimulation& S,int32 Victim=0,float Damage=26)
	{
		FFlight& F=S.Flights.AddDefaulted_GetRef();
		F.Id=++S.NextId;
		F.Pos=F.Landing=S.Mobs[Victim].Center()-FVector(10,0,0);
		F.Type=EShot::Shot;
		F.LaunchAxis=FVector::ForwardVector;
		F.Velocity=F.LaunchAxis*ShotSpeed;
		F.Damage=Damage;
		return F;
	}

	static int32 PulseCount(const FSimulation& S,EPulse What)
	{
		int32 Count=0;
		for (const FFeedback& E:S.Events) { Count+=E.What==What; }
		return Count;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLeech,"PixelShift.Perks.Leech",Flags)
	bool FLeech::RunTest(const FString&)
	{
		for (int32 Level=1;Level<=3;++Level)
		{
			FSimulation S=Arena();
			S.Owned={int32(EPerk::Leech)};
			S.ExtraRanks[int32(EPerk::Leech)]=Level-1;
			Target(S).HP=13;
			Target(S,1100);
			S.HP=50;
			S.Input.bFire=true;
			Step(S);
			S.Input.bFire=false;
			Step(S,6);
			TestEqual(TEXT("heal uses actual health lost, including fractional lethal damage"),S.HP,50.f+.065f*Level,.0001f);
			Incoming(S,0,100);
			Incoming(S,0,500);
			Step(S);
			TestEqual(TEXT("one shared cap per second, scaled by rank"),S.HP,50.f+2.f*Level,.0001f);
			TestEqual(TEXT("same-step hits share one healing cue"),PulseCount(S,EPulse::Leech),2);
			S.State=EState::Choice;
			Step(S,180);
			S.State=EState::Fight;
			Incoming(S,0,100);
			Step(S);
			TestEqual(TEXT("the choice screen cannot recharge the cap"),S.HP,50.f+2.f*Level,.0001f);
			Step(S,121);
			Incoming(S,0,100);
			Step(S);
			TestEqual(TEXT("playing time permits a fresh recovery"),S.HP,50.f+2.5f*Level,.0001f);
			S.HP=S.MaxHP-.01f;
			Incoming(S,0,200);
			Step(S);
			Incoming(S,0,200);
			Step(S);
			TestEqual(TEXT("health is capped"),S.HP,S.MaxHP);
			S.HP=60;
			Step(S);
			TestEqual(TEXT("overhealing is never stored"),S.HP,60.f);
		}
		FSimulation S=Arena();
		Target(S);
		S.HP=40;
		S.Owned={int32(EPerk::Leech)};
		FSimulation Support=S;
		Support.Owned.Add(int32(EPerk::Drone));
		Step(Support);
		TestEqual(TEXT("drone damage also heals"),Support.HP,40.f+.005f*Balance::DroneDamage,.0001f);
		FSimulation Box=S;
		Box.Boxes.Add({FVector(420,0,100),FVector(18,50,100),1.f});
		Box.Input.bFire=true;
		Step(Box,4);
		TestTrue(TEXT("a broken crate and its area damage cannot heal"),Box.Stats.Damage==90 && Box.HP==40);
		S.Current=ETool::Tide;
		S.Input.bFire=true;
		Step(S);
		S.Input.bFire=false;
		Step(S,65);
		TestTrue(TEXT("real planted damage heals at the same rate"),S.Stats.VortexTicks>0 &&
			FMath::IsNearlyEqual(S.HP,40.f+.005f*S.Stats.VortexDamage,.0001f));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FThorns,"PixelShift.Perks.Thorns",Flags)
	bool FThorns::RunTest(const FString&)
	{
		for (int32 Level=1;Level<=3;++Level)
		{
			FSimulation S=Arena();
			S.HP=50;
			S.Shield=5;
			S.Owned={int32(EPerk::Thorns),int32(EPerk::Leech),int32(EPerk::DeathBurst),int32(EPerk::Arc),int32(EPerk::Frost)};
			S.ExtraRanks[int32(EPerk::Thorns)]=Level-1;
			Target(S,600,150);
			const int32 Enemy=Target(S).Id;
			FFlight& F=S.Flights.AddDefaulted_GetRef();
			F.Type=EShot::Drop;
			F.Landing=S.Input.Hero;
			F.Sender=EKind::Whale;
			F.SenderId=Enemy;
			F.Damage=10;
			F.Life=.001f;
			FSimulation Unknown=S,Missing=S,Guarded=S,Protected=S,Lethal=S,Shielded=S;
			Unknown.Flights[0].SenderId=INDEX_NONE;
			Missing.Mobs.Pop();
			Guarded.bBarrierReady=true;
			Protected.Protection=1;
			Lethal.Mobs[1].HP=1;
			Shielded.Shield=20;
			for (FSimulation* Run:{&S,&Unknown,&Missing,&Guarded,&Protected,&Lethal,&Shielded}) { Step(*Run); }
			TestTrue(TEXT("reflect combined shield and HP loss only to the living sender"),
				S.HP==45 && S.Shield==0 && S.Mobs[0].HP==5000 && S.Mobs[1].HP==5000-30*Level &&
				S.Stats.Damage==30*Level && S.Events.ContainsByPredicate([Enemy](const FFeedback& E)
				{ return E.PerkSource==EPerkSource::Thorns && E.Who==Enemy && E.What==EPulse::Burst; }));
			TestTrue(TEXT("shield loss alone can reflect"),Shielded.HP==50 && Shielded.Stats.Damage==30*Level);
			TestTrue(TEXT("a missing sender cannot redirect the reflection"),Unknown.HP==45 && Missing.HP==45 &&
				Unknown.Stats.Damage==0 && Missing.Stats.Damage==0);
			TestTrue(TEXT("neither guard nor post-hit protection can reflect"),Guarded.Stats.BlockedHits==1 &&
				Guarded.Stats.Damage==0 && Protected.Stats.Damage==0 && Protected.Stats.Hurt==0);
			TestTrue(TEXT("a lethal reflection cannot heal, freeze, arc or burst"),Lethal.HP==45 && Lethal.Stats.Damage==1 &&
				Lethal.Stats.Kills==1 && Lethal.Stats.ArcHits==0 && Lethal.Stats.Explosions==0 && !PulseCount(Lethal,EPulse::Freeze));
		}
		for (EKind Type:{EKind::Runner,EKind::Bee,EKind::Whale})
		{
			FSimulation S=Arena();
			S.Owned={int32(EPerk::Thorns),int32(EPerk::Cover)};
			FParcel& P=Target(S,Type==EKind::Runner?200.:650.,0,Type);
			P.Action(EAct::Chase,1);
			for (int32 I=0;I<270 && !S.Stats.Hurt;++I) { Step(S); }
			TestTrue(TEXT("real lunges, bolts and landings reflect only post-mitigation loss"),
				S.Stats.Hurt==1 && FMath::IsNearlyEqual(S.Stats.Damage,3.f*S.Stats.DamageTaken,.001f));
		}
		return true;
	}

	// Select fixtures through the actual hit and loot code, without a test-only
	// forced roll or relying on the order of unrelated game systems.
	static FSimulation KillOne(int32 Seed,int32 Room,int32 Level)
	{
		FSimulation S=Arena(Seed,Room);
		if (Level>0)
		{
			S.Owned={int32(EPerk::ShieldOrb)};
			S.ExtraRanks[int32(EPerk::ShieldOrb)]=Level-1;
		}
		Target(S).HP=1;
		Target(S,1100);
		Incoming(S);
		Step(S);
		return S;
	}

	static FSimulation Cold(int32 Seed,int32 Level)
	{
		FSimulation S=Arena(Seed);
		S.Owned={int32(EPerk::Frost)};
		S.ExtraRanks[int32(EPerk::Frost)]=Level-1;
		Target(S);
		Incoming(S);
		return S;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRewardRolls,"PixelShift.Perks.RewardRolls",Flags)
	bool FRewardRolls::RunTest(const FString&)
	{
		constexpr int32 Samples=4096;
		int32 Orb[3]={}, Frozen[3]={}, Weapons[3]={}, Errors=0;
		for (int32 I=1;I<=Samples;++I)
		{
			FSimulation Plain=KillOne(I,1,0);
			if (Plain.WeaponCard.IsSet()) { ++Weapons[int32(Plain.WeaponCard->Tool)]; }
			for (int32 Level=1;Level<=3;++Level)
			{
				FSimulation S=KillOne(I,1,Level);
				Orb[Level-1]+=!S.ShieldOrbs.IsEmpty();
				Errors+=Plain.WeaponCard.IsSet()!=S.WeaponCard.IsSet();
				if (S.WeaponCard.IsSet() && Plain.WeaponCard.IsSet())
				{
					Errors+=S.WeaponCard->Tool!=Plain.WeaponCard->Tool;
				}
				FSimulation Hit=Cold(I,Level);
				Step(Hit);
				Frozen[Level-1]+=Hit.Mobs[0].FrozenLeft>0;
			}
		}
		TestEqual(TEXT("orb rolls cannot change card availability or identity"),Errors,0);
		TestTrue(TEXT("the other two tools split the one-in-five card chance"),Weapons[0]==0 &&
			FMath::Abs(float(Weapons[1])/Samples-.1f)<.025f && FMath::Abs(float(Weapons[2])/Samples-.1f)<.025f);
		for (int32 I=0;I<3;++I)
		{
			TestTrue(TEXT("first contact frost chance by rank"),FMath::Abs(float(Frozen[I])/Samples-(.03f+.02f*I))<.015f);
			TestTrue(TEXT("orb chance by rank"),FMath::Abs(float(Orb[I])/Samples-(.08f+.04f*I))<.025f);
		}
		return true;
	}

	static int32 FrostSeed(bool bSecond)
	{
		for (int32 I=1;I<=512;++I)
		{
			FSimulation S=Cold(I,3);
			Step(S);
			if (bSecond)
			{
				if (S.Mobs[0].FrozenLeft>0) { continue; }
				Incoming(S);
				Step(S);
			}
			if (S.Mobs[0].FrozenLeft>0) { return I; }
		}
		return INDEX_NONE;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrostContacts,"PixelShift.Perks.FrostContacts",Flags)
	bool FFrostContacts::RunTest(const FString&)
	{
		const int32 First=FrostSeed(false), Second=FrostSeed(true);
		if (!TestTrue(TEXT("both first- and second-contact cases occur"),First>0 && Second>0)) { return false; }
		for (int32 I=0;I<KindCount;++I)
		{
			FSimulation S=Cold(First,3);
			S.Mobs[0].Type=EKind(I);
			S.Flights[0].Pos=S.Mobs[0].Center();
			S.Flights[0].bSecondary=true;
			Step(S);
			const bool bEligible=EKind(I)!=EKind::Boss && EKind(I)!=EKind::Ram;
			TestTrue(TEXT("side contact freezes normal targets including rush but skips bosses and rams"),
				S.Stats.SecondaryHits==1 && (S.Mobs[0].FrozenLeft>0)==bEligible &&
				PulseCount(S,EPulse::Freeze)==int32(bEligible));
		}
		for (bool bBounce:{false,true})
		{
			FSimulation S=Cold(Second,3);
			Target(S,950);
			FFlight& F=S.Flights[0];
			F.bBounce=bBounce;
			F.bPiercing=!bBounce;
			F.BounceLeft=bBounce?1:0;
			F.PierceLeft=bBounce?0:1;
			Step(S,8);
			TestTrue(TEXT("pierces and bounces get their own real roll"),S.Stats.BounceHits+S.Stats.PierceHits==1 &&
				S.Mobs[0].FrozenLeft==0 && S.Mobs[1].FrozenLeft>0);
		}
		FSimulation Splash=Cold(Second,3);
		Target(Splash,600,180);
		Splash.Flights[0].Type=EShot::Coin;
		Step(Splash);
		TestTrue(TEXT("splash is not a second direct contact"),Splash.Mobs[1].HP<5000 && !PulseCount(Splash,EPulse::Freeze));
		FSimulation Support=Cold(First,3);
		Support.Flights.Reset();
		Support.Owned.Add(int32(EPerk::Drone));
		Step(Support);
		TestTrue(TEXT("a support hit cannot freeze"),Support.Stats.DroneHits==1 && !PulseCount(Support,EPulse::Freeze));
		for (int32 Seed:{First,Second})
		{
			FSimulation S=Cold(Seed,3);
			S.Flights.Reset();
			S.Current=ETool::Tide;
			S.Input.bFire=true;
			Step(S);
			S.Input.bFire=false;
			Step(S,90);
			TestTrue(TEXT("only a vortex's first contact rolls frost, its normal slow and ticks continue"),
				S.Stats.VortexTicks>=2 && S.Stats.SlowHits>0 && PulseCount(S,EPulse::Freeze)==int32(Seed==First));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrostRecovery,"PixelShift.Perks.FrostRecovery",Flags)
	bool FFrostRecovery::RunTest(const FString&)
	{
		const int32 Seed=FrostSeed(false);
		for (EAct Act:{EAct::Tell,EAct::Lunge})
		{
			FSimulation S=Cold(Seed,3);
			FParcel& P=S.Mobs[0];
			P.Type=EKind::Runner;
			P.Origin=P.Pos;
			P.Target=FVector::ZeroVector;
			P.Action(Act,Act==EAct::Tell?.1f:.28f);
			S.Flights[0].Pos=P.Center();
			Step(S);
			if (!TestTrue(TEXT("a hit interrupts the original action"),P.FrozenLeft==1.2f && P.Act==Act)) { return false; }
			const float Timer=P.Timer;
			const FVector Stopped=P.Pos;
			Step(S,60);
			Incoming(S);
			Step(S,83);
			TestTrue(TEXT("frozen time stops motion, action and warning clocks without renewing"),
				P.FrozenLeft>0.f && P.Timer==Timer && P.Pos==Stopped && P.Act==Act && S.Stats.Hurt==0 &&
				PulseCount(S,EPulse::Freeze)==1);
			Step(S);
			TestTrue(TEXT("thaw restores a real warning before any resumed lunge"),P.FrozenLeft==0.f &&
				P.FrostImmunity==3.f && P.Act==EAct::Tell && P.Timer>=.35f && P.Origin==Stopped &&
				PulseCount(S,EPulse::Telegraph)==1);
			Step(S,40);
			TestTrue(TEXT("no unannounced contact"),P.Act==EAct::Tell && !S.Stats.Hurt);
			P.Action(EAct::Rest,100);
			Step(S,300);
			for (int32 I=0;I<16;++I) { Incoming(S); Step(S); }
			TestTrue(TEXT("the same target has three seconds of immunity after thaw"),
				P.FrostImmunity>0 && !P.FrozenLeft && PulseCount(S,EPulse::Freeze)==1);
			Step(S,6);
			TestEqual(TEXT("normal eligibility resumes after immunity"),P.FrostImmunity,0.f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGroundOrb,"PixelShift.Perks.ShieldOrb",Flags)
	bool FGroundOrb::RunTest(const FString&)
	{
		FSimulation S;
		for (int32 I=1;I<=256 && S.ShieldOrbs.IsEmpty();++I) { S=KillOne(I,0,3); }
		if (!TestTrue(TEXT("one real kill drops a timed orb and never a first-room weapon"),
			S.ShieldOrbs.Num()==1 && PulseCount(S,EPulse::OrbDrop)==1 && !S.WeaponCard.IsSet())) { return false; }
		const FShieldOrb Orb=S.ShieldOrbs[0];
		TestTrue(TEXT("land at the defeated enemy's feet"),Orb.Pos.Equals(FVector(600,0,0)) && Orb.Life==12.f);
		FSimulation Expired=S, Full=S, Capped=Arena(S.Seed);
		S.Input.Hero.X=449;
		Step(S);
		TestTrue(TEXT("no pickup at 151 cm"),S.Shield==0 && S.ShieldOrbs.Num()==1);
		S.Input.Hero.X=450;
		S.Boxes.Add({FVector(530,0,90),FVector(12,120,90),-1.f,true});
		Step(S);
		TestTrue(TEXT("no pickup through camera-cut cargo"),S.Shield==0 && S.ShieldOrbs.Num()==1);
		S.Boxes.Reset();
		Step(S);
		TestTrue(TEXT("one automatic pickup at 150 cm"),S.Shield==5 && S.ShieldOrbs.IsEmpty() &&
			S.Events.Last().What==EPulse::OrbPickup && S.Events.Last().EffectId==Orb.Id && S.Events.Last().ShieldGain==5);
		Full.Input.Hero.X=600;
		Full.Shield=60;
		Full.HP=20;
		Step(Full,20);
		TestTrue(TEXT("a full shield leaves the orb intact"),Full.ShieldOrbs.Num()==1 && Full.HP==20);
		Full.Shield=58;
		Step(Full);
		TestTrue(TEXT("shield overflow is discarded"),Full.ShieldOrbs.IsEmpty() && Full.Shield==60 && Full.HP==20 &&
			Full.Events.Last().ShieldGain==2);
		Expired.State=EState::Choice;
		Step(Expired,150);
		Expired.State=EState::Fight;
		Step(Expired,1439);
		TestTrue(TEXT("only playing time ages the orb"),Expired.ShieldOrbs.Num()==1);
		Step(Expired,2);
		TestTrue(TEXT("uncollected orb expires after twelve seconds"),Expired.ShieldOrbs.IsEmpty());
		Capped.Owned=S.Owned;
		Capped.ExtraRanks[int32(EPerk::ShieldOrb)]=2;
		for (int32 I=0;I<12;++I) { Capped.ShieldOrbs.Add({100+I,FVector(-1100,100*I,0),12.f}); }
		Target(Capped).HP=1;
		Target(Capped,1100);
		Incoming(Capped);
		Step(Capped);
		TestTrue(TEXT("the thirteenth orb replaces only the oldest"),Capped.ShieldOrbs.Num()==12 &&
			Capped.ShieldOrbs[0].Id==101 && Capped.ShieldOrbs.Last().Pos.Equals(Orb.Pos));
		Capped.ShieldOrbs[0].Pos=FVector(-400,440,0);
		Capped.Enter(1);
		TestTrue(TEXT("new scenery displaces an orb onto open ground without altering the arena"),
			Capped.ShieldOrbs.Num()==12 && Capped.Boxes.Num()==Layout(1).Num() &&
			Capped.Passable(Capped.ShieldOrbs[0].Pos,43,Capped.Boxes));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponDrops,"PixelShift.Rules.WeaponDrops",Flags)
	bool FWeaponDrops::RunTest(const FString&)
	{
		for (int32 Room:{1,CampaignRooms,CampaignRooms+1})
		{
			FSimulation S;
			for (int32 I=1;I<=256 && !S.WeaponCard.IsSet();++I) { S=KillOne(I,Room,0); }
			if (!TestTrue(TEXT("campaign and endless both grant a distinct tool on the first kill"),
				S.WeaponCard.IsSet() && S.WeaponCard->Tool!=S.Current && S.WeaponCard->Pos.Equals(FVector(600,0,0)) &&
				PulseCount(S,EPulse::WeaponDrop)==1)) { return false; }
			const FWeaponCard Card=S.WeaponCard.GetValue();
			FSimulation Picked=S;
			Picked.Input.Hero.X=419;
			TestFalse(TEXT("181 cm is too far to take a card"),Picked.PickWeapon());
			Picked.Input.Hero.X=420;
			Picked.Boxes.Add({FVector(510,0,90),FVector(12,120,90),-1.f,true});
			TestFalse(TEXT("cannot take a card through solid cover"),Picked.PickWeapon());
			Picked.Boxes.Reset();
			Step(Picked,5);
			TestTrue(TEXT("walking over a card never forces a change"),Picked.Current==ETool::Falcon && Picked.CanPickWeapon());
			TestTrue(TEXT("F takes the card exactly once within 180 cm"),Picked.PickWeapon() &&
				Picked.Current==Card.Tool && !Picked.PickWeapon() && !Picked.WeaponCard.IsSet());
			Picked.Mobs[0].HP=1;
			Target(Picked,1250);
			Incoming(Picked);
			Step(Picked);
			TestTrue(TEXT("later kills do not reroll an already picked card"),Picked.Stats.Kills==2 &&
				!Picked.WeaponCard.IsSet() && PulseCount(Picked,EPulse::WeaponDrop)==1);
			if (Room==1)
			{
				S.Mobs.Reset();
				Step(S);
				TestTrue(TEXT("the same ground card remains between waves"),S.State==EState::Between &&
					S.WeaponCard.IsSet() && S.WeaponCard->Pos==Card.Pos);
				S.Delay=0;
				Step(S);
				TestTrue(TEXT("it survives the second wave spawn"),S.Wave==1 && S.WeaponCard.IsSet() && S.WeaponCard->Tool==Card.Tool);
			}
			S.Mobs.Reset();
			S.Pending.Reset();
			Step(S);
			TestTrue(TEXT("room clear removes the old weapon before the draft"),S.State==EState::Cleared && !S.WeaponCard.IsSet());
			FSimulation Hidden=Arena(S.Seed,Room);
			Hidden.Boxes.Add({FVector(320,0,100),FVector(25,1700,100),-1.f});
			Target(Hidden).HP=1;
			Target(Hidden,1100);
			Incoming(Hidden);
			Step(Hidden);
			TestTrue(TEXT("a disconnected floor cannot strand a weapon"),Hidden.WeaponCard.IsSet() &&
				Hidden.WeaponCard->Pos.X<260 && Hidden.Passable(Hidden.WeaponCard->Pos,43,Hidden.Boxes));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeavyPickup,"PixelShift.Gear.HeavyPickup",Flags)
	bool FHeavyPickup::RunTest(const FString&)
	{
		constexpr float MaxSize=11.f;
		for (ETool First:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (ETool Next:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			if (First==Next) { continue; }
			FSimulation S=Arena(732,1);
			S.StartingTool=S.Current=First;
			S.Owned.Add(int32(EPerk::HeavyShot));
			S.ExtraRanks[int32(EPerk::HeavyShot)]=MaxHeavy-1;
			Target(S,1600,1600);
			S.Input.bFire=true;
			Step(S);
			if (!TestTrue(TEXT("the capped projectile leaves at full size and base damage"),
				S.Flights.Num()==1 && S.Flights[0].SizeScale==MaxSize &&
				S.Flights[0].Damage==Tool(First).Base)) { return false; }
			const int32 Original=S.Flights[0].Id;
			S.WeaponCard=FWeaponCard{Next,FVector(100,0,0)};
			if (!TestTrue(TEXT("pickup keeps all ranks and the original projectile's size"),
				S.PickWeapon() && S.Rank(EPerk::HeavyShot)==MaxHeavy && S.DraftWeight(EPerk::HeavyShot)==0 &&
				S.ProjectileScale()==MaxSize && S.Flights.Num()==1 &&
				S.Flights[0].Id==Original && S.Flights[0].SizeScale==MaxSize)) { return false; }
			for (int32 I=0;I<100 && !S.Stats.Fired[int32(Next)];++I) { Step(S); }
			TestTrue(TEXT("the next shot uses the new weapon's full size and base damage"),
				S.Stats.Fired[int32(Next)]==1 && S.Flights.ContainsByPredicate([&](const FFlight& F)
				{
					return F.PlayerCast() && F.Id!=Original && F.SizeScale==MaxSize && F.Damage==Tool(Next).Base;
				}));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponSwap,"PixelShift.Gear.WeaponPickup",Flags)
	bool FWeaponSwap::RunTest(const FString&)
	{
		for (ETool First:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		{
			FSimulation S=Arena(730,1);
			S.StartingTool=S.Current=First;
			const ETool Next=ETool((int32(First)+1)%3);
			S.Owned={int32(EPerk::Magazine),int32(EPerk::Haste),int32(EPerk::Drone),int32(EPerk::Turret)};
			S.ExtraRanks[int32(EPerk::Magazine)]=3;
			S.Count()=S.Capacity();
			S.HP=80;
			S.Shield=19;
			S.Turrets.Add({17,FVector(400,500,0),0,0,50});
			Target(S,910);
			S.Input.bFire=true;
			Step(S);
			S.Input.bFire=false;
			if (!TestTrue(TEXT("one real shot travels during a reload"),S.Flights.Num()==1 && S.Reload())) { return false; }
			const int32 Shot=S.Flights[0].Id;
			const float Wait=S.Wait;
			const auto Owned=S.Owned;
			S.WeaponCard=FWeaponCard{Next,FVector(100,0,0)};
			S.Equip(Next);
			TestTrue(TEXT("regular equipment shortcuts cannot bypass F"),S.Current==First && S.Refill>0);
			if (!TestTrue(TEXT("weapon pickup grants a full expanded magazine and cancels only the old reload"),
				S.PickWeapon() && S.Current==Next && S.Count()==Tool(Next).Capacity*3 && S.Refill==0 &&
				S.Wait==Wait && S.Stats.Cancelled==1 && S.Stats.Filled==0 && S.StartingTool==First)) { return false; }
			TestTrue(TEXT("no loss of player state or in-flight objects"),S.HP==80 && S.Shield==19 && S.Owned==Owned &&
				S.Turrets.Num()==1 && S.Turrets[0].Id==17 && S.DroneCount()==1 && S.Flights.Num()==1 && S.Flights[0].Id==Shot);
			Step(S,75);
			TestTrue(TEXT("the original projectile retains its device and actual contact damage"),
				S.Stats.Hits[int32(First)]>0 && S.Stats.Hits[int32(Next)]==0 &&
				S.Events.ContainsByPredicate([First,Shot](const FFeedback& E)
				{ return E.FlightId==Shot && E.Device==First && E.What==EPulse::Hit && E.Amount==Tool(First).Base; }));
			S.Start(731,S.StartingTool);
			TestTrue(TEXT("retry starts with the initial tool and no ground rewards"),S.Current==First &&
				S.Owned.IsEmpty() && S.ShieldOrbs.IsEmpty() && !S.WeaponCard.IsSet());
		}
		return true;
	}
}
#endif
