#include "ShiftRules.h"
#include "ShiftBalance.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftLinkTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FSimulation Setup(EPerk Route)
	{
		FSimulation S;
		S.Start(710014,ETool::Falcon);
		S.Pending.Reset();
		S.bDisableSupplies=true;
		S.Mobs.Reset();
		S.Boxes.Reset();
		S.Events.Reset();
		S.Input.Hero=FVector(0,0,92);
		S.Input.View=FVector(-120,0,92);
		S.Input.Origin=FVector(45,0,92);
		S.Input.Ray=FVector::ForwardVector;
		S.Owned={int32(Route)};
		if (Route==EPerk::Turret) { S.Turrets.Add({71000,FVector(0,-100,0),0,0,0}); }
		if (Route==EPerk::Arc)
		{
			// A real direct strike, with no trigger from a second hand or a test-only action.
			FFlight& F=S.Flights.AddDefaulted_GetRef();
			F.Id=++S.NextId;
			F.Pos=F.Landing=FVector(395,0,60);
			F.Velocity=FVector(ShotSpeed,0,0);
			F.Type=EShot::Shot;
			F.Damage=Tool(S.Current).Base;
		}
		return S;
	}

	static int32 Place(FSimulation& S,double X,double Y,float HP=900.f)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=EKind::Runner;
		P.Pos=FVector(X,Y,0);
		P.Yaw=180.f;
		P.HP=P.MaxHP=HP;
		P.Action(EAct::Rest,20.f);
		return P.Id;
	}

	static int32 Incoming(FSimulation& S,double X=250.,double Y=0.)
	{
		FFlight& F=S.Flights.AddDefaulted_GetRef();
		F.Id=++S.NextId;
		F.Pos=FVector(X,Y,92);
		F.Landing=FVector(920,Y,92);
		F.Velocity=FVector(-Balance::BoltSpeed,0,0);
		F.Type=EShot::Bolt;
		F.Damage=Balance::AttackDamage[int32(EKind::Bee)];
		return F.Id;
	}

	static void Tick(FSimulation& S) { S.Tick(MaxStepSeconds,S.Input); }

	static const FFeedback* Linked(const FSimulation& S,ELink Which)
	{
		return S.Events.FindByPredicate([Which](const FFeedback& E)
		{
			return E.Link==Which && (E.What==EPulse::Burst || E.What==EPulse::Intercept);
		});
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStarterLinks,"PixelShift.Perks.StarterLinks",Flags)
	bool FStarterLinks::RunTest(const FString&)
	{
		for (const EPerk Route:{EPerk::Drone,EPerk::Arc,EPerk::Turret})
		{
			FSimulation S=Setup(Route);
			const bool bArc=Route==EPerk::Arc;
			const bool bDrone=Route==EPerk::Drone;
			const EPerkSource Source=bDrone?EPerkSource::Drone:bArc?EPerkSource::None:EPerkSource::Turret;
			const float Base=bDrone?Balance::DroneDamage:bArc?Tool(S.Current).Base*Balance::ArcScale:Balance::TurretDamage;
			const int32 First=Place(S,520,0);
			const int32 Second=Place(S,680,0);
			const int32 Close=Place(S,730,175);
			Place(S,810,-340);
			const int32 Bolt=Incoming(S);
			FSimulation BaseCase=S;
			Tick(BaseCase);
			const auto& Normal=BaseCase.Stats;
			TestTrue(TEXT("no projectile upgrade means no secondary cast"),
				!Normal.ForkHits && !Normal.SplashHits && !Normal.Intercepts &&
				Normal.DroneHits+Normal.TurretHits+Normal.ArcHits==1);
			for (const EPerk Mod:{EPerk::SplitShot,EPerk::HeavyShot,EPerk::SeekingShot})
			{
				FSimulation Run=S;
				Run.Owned.Add(int32(Mod));
				Tick(Run);
				const ELink KindId=Mod==EPerk::SplitShot?ELink::Fork:Mod==EPerk::HeavyShot?ELink::Splash:ELink::Intercept;
				const FFeedback* E=Linked(Run,KindId);
				if (!TestTrue(TEXT("all nine pairings produce their own real event"),E!=nullptr)) { return false; }
				const FVector Origin=bDrone?Run.DronePoint():bArc?Run.Mobs[0].Center():Run.Turrets[0].Muzzle();
				const FVector At=bArc?Run.Mobs[1].Center():Run.Mobs[0].Center();
				TestTrue(TEXT("the source identity, time and position survive"),
					E->PerkSource==Source && E->bArc==bArc && E->EffectTime>0.f &&
					E->End.Equals(KindId==ELink::Splash?At:Origin,.01) &&
					(bArc || E->EffectId==(bDrone?0:Run.Turrets[0].Id)));
				const auto& M=Run.Stats;
				if (KindId==ELink::Intercept)
				{
					TestTrue(TEXT("an intercepted bolt is not credited as a hit, kill or damage"),
						M.Intercepts==1 && E->FlightId==Bolt && E->Who==INDEX_NONE && E->Amount==0.f &&
						M.Damage==Normal.Damage && M.Hurt==0 && M.Kills==0 &&
						!Run.Flights.ContainsByPredicate([Bolt](const FFlight& F){ return F.Id==Bolt; }));
				}
				else
				{
					TestTrue(TEXT("an extra contact cannot repeat the initial victim"),
						E->Who!=First && (!bArc || E->Who!=Second) &&
						(KindId!=ELink::Splash || E->Who==(bArc?Close:Second)));
					TestTrue(TEXT("bonus damage is counted inside exactly one parent source"),
						M.DroneHits+M.TurretHits+M.ArcHits==2 && M.SplashHits+M.ForkHits==1 &&
						FMath::IsNearlyEqual(M.Damage-Normal.Damage,Base*SplitDamageScale,.001f) &&
						FMath::IsNearlyEqual(M.ForkDamage+M.SplashDamage,M.Damage-Normal.Damage,.001f) &&
						M.Explosions==0 && M.Intercepts==0);
				}
				FSimulation Reverse=S;
				Reverse.Owned.Insert(int32(Mod),0);
				Tick(Reverse);
				TestTrue(TEXT("ownership order never changes a cast"),M.Damage==Reverse.Stats.Damage &&
					M.Intercepts==Reverse.Stats.Intercepts && M.ForkHits==Reverse.Stats.ForkHits && M.SplashHits==Reverse.Stats.SplashHits);
			}
			S.Owned.Append({int32(EPerk::SplitShot),int32(EPerk::HeavyShot),int32(EPerk::SeekingShot)});
			Tick(S);
			const FFeedback* Fork=Linked(S,ELink::Fork);
			const FFeedback* Splash=Linked(S,ELink::Splash);
			TestTrue(TEXT("a full build can cover two different enemies and intercept in one action"),
				Fork && Splash && Fork->Who!=Splash->Who && S.Stats.ForkHits==1 && S.Stats.SplashHits==1 &&
				S.Stats.Intercepts==1 && S.Stats.Kills==0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLinkWalls,"PixelShift.Perks.LinkOcclusion",Flags)
	bool FLinkWalls::RunTest(const FString&)
	{
		for (const EPerk Route:{EPerk::Drone,EPerk::Arc,EPerk::Turret})
		{
			FSimulation S=Setup(Route);
			S.Owned.Append({int32(EPerk::SplitShot),int32(EPerk::HeavyShot),int32(EPerk::SeekingShot)});
			Place(S,520,0);
			if (Route==EPerk::Arc) { Place(S,680,0); }
			Place(S,Route==EPerk::Arc?690:530,170);
			Incoming(S,240,123);
			S.Boxes.Add({FVector(335,85,152),FVector(535,12,152),-1.f,true});
			Tick(S);
			TestTrue(TEXT("cutaway walls still stop forks, splash and interception"),
				!S.Stats.ForkHits && !S.Stats.SplashHits && !S.Stats.Intercepts &&
				S.Mobs.Last().HP==S.Mobs.Last().MaxHP && S.Stats.Damage>0.f);
		}
		FSimulation Finish=Setup(EPerk::Arc);
		Finish.Owned.Append({int32(EPerk::SplitShot),int32(EPerk::HeavyShot),int32(EPerk::DeathBurst)});
		Place(Finish,520,0);
		Place(Finish,680,0);
		Place(Finish,690,150,1.f);
		Tick(Finish);
		TestTrue(TEXT("a terminal link kill gets one point event and the true remaining HP"),
			Finish.Stats.ForkDamage+Finish.Stats.SplashDamage==1.f && Finish.Stats.Kills==1 &&
			Finish.Stats.Score==100 && Finish.Stats.Explosions==0 && Finish.Stats.BurstHits==0);
		FSimulation Multi=Setup(EPerk::Arc);
		Multi.Owned.Add(int32(EPerk::SplitShot));
		Multi.ExtraRanks[int32(EPerk::Arc)]=1;
		Place(Multi,520,0);
		Place(Multi,680,0);
		Place(Multi,830,0);
		Tick(Multi);
		TestTrue(TEXT("a fork never spends one of the normal full-strength jumps"),Multi.Stats.ArcHits==2 &&
			Multi.Stats.ForkHits==0 && Multi.Stats.ArcDamage==2*Tool(Multi.Current).Base*Balance::ArcScale);
		FSimulation Player=Setup(EPerk::Arc);
		Player.Owned.Add(int32(EPerk::SplitShot));
		for (int32 I=0;I<5;++I) { Place(Player,520.+160.*I,0.); }
		FSimulation Enhanced=Player;
		Enhanced.Owned.Append({int32(EPerk::SummonPower),int32(EPerk::SummonHaste),int32(EPerk::SummonBounce)});
		Tick(Player);
		Tick(Enhanced);
		TestTrue(TEXT("summon cards alone cannot change player shots or arc chains"),
			Player.Stats.ForkHits==1 && Player.Stats.ArcHits==2 && Player.Stats.ArcDamage==Enhanced.Stats.ArcDamage &&
			Player.Stats.Damage==Enhanced.Stats.Damage && Player.Interval()==Enhanced.Interval() &&
			!Linked(Enhanced,ELink::SummonBounce));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLinkDefense,"PixelShift.Perks.InterceptSafety",Flags)
	bool FLinkDefense::RunTest(const FString&)
	{
		FSimulation S=Setup(EPerk::Arc);
		S.Owned.Add(int32(EPerk::SeekingShot));
		Place(S,520,0);
		const int32 Later=Incoming(S,360);
		const int32 First=Incoming(S,67);
		Incoming(S,120);
		S.Flights.Last().Velocity*=-1.;
		Incoming(S,100);
		S.Flights.Last().Delay=.32f;
		Incoming(S,120,350);
		FFlight& Drop=S.Flights.AddDefaulted_GetRef();
		Drop.Id=++S.NextId;
		Drop.Type=EShot::Drop;
		Drop.Sender=EKind::Whale;
		Drop.Landing=S.Input.Hero;
		Drop.Damage=Balance::AttackDamage[int32(EKind::Whale)];
		Drop.Span=Drop.Life=.014f;
		Tick(S);
		const FFeedback* E=Linked(S,ELink::Intercept);
		TestTrue(TEXT("the closest actual inbound bolt is retired even later in the same step"),
			E && E->FlightId==First && S.Stats.Hurt==0 && S.Stats.Intercepts==1 && S.Flights.Num()==5 &&
			S.Flights.ContainsByPredicate([Later](const FFlight& F){ return F.Id==Later && F.Life>0; }));
		Tick(S);
		TestTrue(TEXT("an incoming ground circle still lands normally"),S.Stats.Hurt==1 &&
			S.LastHurt==EKind::Whale && S.Stats.Intercepts==1 && S.HP<S.MaxHP);
		return true;
	}
}
#endif
