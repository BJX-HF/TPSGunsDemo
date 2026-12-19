#include "ShiftRules.h"
#include "ShiftBalance.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftSummonTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FSimulation Stage(EPerk Summon)
	{
		FSimulation S;
		S.Start(710014,ETool::Falcon);
		S.Pending.Reset();
		S.Mobs.Reset();
		S.Boxes.Reset();
		S.Events.Reset();
		S.bDisableSupplies=true;
		S.Input.Hero=FVector(0,0,92);
		S.Owned.Add(int32(Summon));
		if (Summon==EPerk::Turret) { S.Turrets.Add({71000,FVector::ZeroVector,0,0,0}); }
		return S;
	}

	static void Grant(FSimulation& S,EPerk Perk,int32 Level)
	{
		if (Level<=0) { return; }
		S.Owned.Add(int32(Perk));
		S.ExtraRanks[int32(Perk)]=Level-1;
	}

	static int32 Place(FSimulation& S,double X,double Y,float HP=1000.f)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Pos=FVector(X,Y,0);
		P.HP=P.MaxHP=HP;
		P.Action(EAct::Rest,10.f);
		return P.Id;
	}

	static const FFeedback* Contact(const FSimulation& S,int32 Id)
	{
		return S.Events.FindByPredicate([Id](const FFeedback& E) { return E.What==EPulse::Burst && E.Who==Id; });
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSummonFire,"PixelShift.Perks.SummonFire",Flags)
	bool FSummonFire::RunTest(const FString&)
	{
		for (const EPerk Summon:{EPerk::Drone,EPerk::Turret})
		{
			const bool bDrone=Summon==EPerk::Drone;
			for (const bool bFast:{false,true})
			{
				for (int32 Level=0;Level<=5;++Level)
				{
					FSimulation S=Stage(Summon);
					Grant(S,EPerk::SummonPower,5-Level);
					Grant(S,EPerk::SummonHaste,Level);
					Grant(S,EPerk::Haste,5);
					Grant(S,EPerk::Fast,bFast?1:0);
					S.Owned.Append({int32(EPerk::Thunder),int32(EPerk::Power),int32(EPerk::Precision)});
					const int32 Id=Place(S,650,0);
					S.Mobs[0].Type=EKind::Boss;
					const float Damage=(bDrone?24.f:28.f)*(1.f+.25f*(5-Level));
					const float Period=(bDrone?.8f:1.05f)*(bFast?.78f:1.f)/(1.f+.2f*Level);
					S.Tick(MaxStepSeconds,S.Input);
					const FFeedback* First=Contact(S,Id);
					TestTrue(TEXT("summons retain their own base damage and hit the boss torso"),
						First && First->Pos.Equals(S.Mobs[0].Center(),.001) && First->Amount==Damage &&
						S.Mobs[0].HP==1000.f-Damage && S.Stats.BossDamage==Damage && S.Stats.BossCoreHits==0 &&
						S.Stats.ThunderHits==0 && S.Stats.Criticals==0);
					const float Start=S.Age;
					S.Events.Reset();
					for (int32 Step=0;Step<150 && !Contact(S,Id);++Step) { S.Tick(MaxStepSeconds,S.Input); }
					const float Elapsed=S.Age-Start;
					const int32 Hits=bDrone?S.Stats.DroneHits:S.Stats.TurretHits;
					TestTrue(TEXT("the second real shot respects summon haste and fast fire, ignoring player haste"),
						Hits==2 && S.Stats.Damage==2.f*Damage && S.Stats.Fired[0]==0 &&
						Elapsed>=Period-.0001f && Elapsed<=Period+MaxStepSeconds+.0001f);
				}
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSummonBounces,"PixelShift.Perks.SummonBounces",Flags)
	bool FSummonBounces::RunTest(const FString&)
	{
		for (const EPerk Summon:{EPerk::Drone,EPerk::Turret})
		{
			const bool bDrone=Summon==EPerk::Drone;
			FSimulation Nearest=Stage(Summon);
			Grant(Nearest,EPerk::SummonBounce,1);
			Place(Nearest,400,0);
			Place(Nearest,850,0);
			const int32 Chosen=Place(Nearest,400,250);
			Place(Nearest,400,-250);
			Nearest.Mobs.Swap(2,3);
			Nearest.Tick(MaxStepSeconds,Nearest.Input);
			const FFeedback* Hit=Contact(Nearest,Chosen);
			TestTrue(TEXT("equal nearest distances use a stable ID regardless of array order"),
				Hit && Hit->Link==ELink::SummonBounce && Nearest.Mobs[1].HP==1000.f && Nearest.Mobs[2].HP==1000.f);

			for (int32 Level=1;Level<=3;++Level)
			{
				FSimulation S=Stage(Summon);
				Grant(S,EPerk::SummonPower,4);
				Grant(S,EPerk::SummonBounce,Level);
				Place(S,400,0);
				Place(S,400,-300); // Closer, but blocked even with a cutaway.
				S.Boxes.Add({FVector(400,-140,150),FVector(80,15,150),-1.f,true});
				Place(S,1000,0); // Exactly six metres.
				Place(S,1500,0);
				Place(S,1500,500);
				Place(S,1500,1000);
				FSimulation TooFar=S;
				TooFar.Mobs[2].Pos.X+=1.;
				TooFar.Tick(MaxStepSeconds,TooFar.Input);
				TestEqual(TEXT("no jump through a wall or beyond six metres"),
					TooFar.Stats.DroneHits+TooFar.Stats.TurretHits,1);
				S.Tick(MaxStepSeconds,S.Input);
				const auto& M=S.Stats;
				TestTrue(TEXT("each rank adds one distinct hit within the same source ledger"),
					M.DroneHits+M.TurretHits==1+Level && M.Damage==(bDrone?M.DroneDamage:M.TurretDamage) &&
					M.BounceHits==0 && M.ArcHits==0 && S.Mobs[1].HP==1000.f && S.Mobs[Level+2].HP==1000.f);
				FVector From=S.Mobs[0].Center();
				float Damage=bDrone?48.f:56.f;
				for (int32 I=0;I<Level;++I)
				{
					const FParcel& P=S.Mobs[I+2];
					const FFeedback* E=Contact(S,P.Id);
					Damage*=.5f;
					TestTrue(TEXT("the beam carries the previous contact, current victim, and halved shot damage"),
						E && E->Link==ELink::SummonBounce && E->End.Equals(From,.001) && E->Pos.Equals(P.Center(),.001) &&
						E->PerkSource==(bDrone?EPerkSource::Drone:EPerkSource::Turret) &&
						E->EffectId==(bDrone?0:S.Turrets[0].Id) && E->Amount==Damage && P.HP==1000.f-Damage);
					From=P.Center();
				}
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSummonLinks,"PixelShift.Perks.SummonLinks",Flags)
	bool FSummonLinks::RunTest(const FString&)
	{
		for (const EPerk Summon:{EPerk::Drone,EPerk::Turret})
		{
			FSimulation S=Stage(Summon);
			Grant(S,EPerk::SummonPower,4);
			Grant(S,EPerk::SummonBounce,3);
			S.Owned.Append({int32(EPerk::SplitShot),int32(EPerk::HeavyShot),int32(EPerk::SeekingShot),
				int32(EPerk::DeathBurst),int32(EPerk::Arc),int32(EPerk::Thunder),int32(EPerk::Frost)});
			const int32 Main=Place(S,400,0);
			const int32 Splash=Place(S,600,0);
			const int32 Fork=Place(S,400,330);
			const int32 Hop1=Place(S,900,0);
			const int32 Hop2=Place(S,1100,0,1.f);
			const int32 Hop3=Place(S,1250,0);
			for (double X:{290.,450.})
			{
				FFlight& F=S.Flights.AddDefaulted_GetRef();
				F.Id=++S.NextId;
				F.Pos=FVector(X,0,92);
				F.Velocity=FVector(-Balance::BoltSpeed,0,0);
				F.Damage=13.f;
			}
			S.Tick(MaxStepSeconds,S.Input);
			const auto Linked=[&S](int32 Id,ELink Link)
			{
				const FFeedback* E=Contact(S,Id);
				return E && E->Link==Link;
			};
			const auto& M=S.Stats;
			TestTrue(TEXT("one cast assigns separate victims to its main shot, fork, splash and three jumps"),
				M.DroneHits+M.TurretHits==6 && M.ForkHits==1 && M.SplashHits==1 &&
				Linked(Main,ELink::None) && Linked(Splash,ELink::Splash) && Linked(Fork,ELink::Fork) &&
				Linked(Hop1,ELink::SummonBounce) && Linked(Hop2,ELink::SummonBounce) && Linked(Hop3,ELink::SummonBounce));
			const float Base=Summon==EPerk::Drone?48.f:56.f;
			const FFeedback* Last=Contact(S,Hop3);
			TestTrue(TEXT("overkill credits one HP and the next hop still starts at the lethal contact"),
				M.Kills==1 && M.Score==100 && Last && Last->End.Equals(FVector(1100,0,60),.001) &&
				Last->Amount==Base*.125f && FMath::IsNearlyEqual(M.Damage,Base*(1.f+.7f+.5f+.125f)+1.f,.001f));
			TestTrue(TEXT("secondary contacts do not re-trigger interception, explosions, lightning or frost"),
				M.Intercepts==1 && S.Flights.Num()==1 && M.ArcHits==0 && M.ThunderHits==0 && M.Explosions==0 &&
				!S.Mobs.ContainsByPredicate([](const FParcel& P){ return P.FrozenLeft>0; }));
		}
		return true;
	}
}
#endif
