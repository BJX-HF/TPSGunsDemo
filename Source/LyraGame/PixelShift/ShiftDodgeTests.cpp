#include "ShiftDodge.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "ShiftRules.h"
#include "Abilities/GameplayAbility.h"
#include "Algo/Count.h"
#include "GameplayAbilitySpec.h"
#include "Misc/AutomationTest.h"

namespace Shift::DodgeTests
{
	constexpr auto Flags=EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter;

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDashActivation,"PixelShift.Feedback.DashActivation",Flags)
	bool FDashActivation::RunTest(const FString&)
	{
		auto* Dash=LoadClass<UGameplayAbility>(nullptr,TEXT("/ShooterCore/Game/Dash/GA_Hero_Dash.GA_Hero_Dash_C"));
		if (!TestNotNull(TEXT("The actual ShooterCore dash ability"),Dash)) { return false; }
		TestFalse(TEXT("No pawn"),Dodge::Active(nullptr));
		// Exercise local spec snapshots against the granted class without
		// injecting player input, starting a game or changing a live ASC.
		FGameplayAbilitySpec Spec(Dash->GetDefaultObject<UGameplayAbility>());
		Spec.InputPressed=true;
		TestFalse(TEXT("A press rejected by the ability gives no protection"),Dodge::IsActiveDash(Spec));
		Spec.ActiveCount=1;
		TestTrue(TEXT("The first active frame is protected"),Dodge::IsActiveDash(Spec));
		Spec.InputPressed=false;
		TestTrue(TEXT("Releasing the key does not end an active dash"),Dodge::IsActiveDash(Spec));
		Spec.InputPressed=true;
		Spec.ActiveCount=0;
		TestFalse(TEXT("Completion or cancellation ends protection even while held"),Dodge::IsActiveDash(Spec));
		FGameplayAbilitySpec Other;
		Other.Ability=UGameplayAbility::StaticClass()->GetDefaultObject<UGameplayAbility>();
		Other.ActiveCount=1;
		TestFalse(TEXT("An unrelated active ability is insufficient"),Dodge::IsActiveDash(Other));
		return true;
	}

	static FSimulation Arena(EKind Type)
	{
		FSimulation S;
		S.State=EState::Fight;
		S.Input.Hero=FVector(0,0,92);
		S.Shield=5.f;
		S.Owned.Add(int32(EPerk::Thorns));
		auto& P=S.Mobs.AddDefaulted_GetRef();
		P.Type=Type;
		P.Id=++S.NextId;
		P.Pos=FVector(-600,0,0);
		P.HP=P.MaxHP=2000.f;
		P.Action(EAct::Rest,10.f);
		return S;
	}

	static void Incoming(FSimulation& S,EShot Type)
	{
		auto& F=S.Flights.AddDefaulted_GetRef();
		F.Type=Type;
		F.Id=++S.NextId;
		F.Sender=S.Mobs[0].Type;
		F.SenderId=S.Mobs[0].Id;
		F.Pos=S.Input.Hero-FVector(62,0,0);
		F.Velocity=FVector(900,0,0);
		F.Landing=Type==EShot::Drop?FVector(0,0,4):S.Mobs[0].Center();
		F.Life=Type==EShot::Drop?.001f:1.f;
		F.Damage=10.f;
	}

	static void Step(FSimulation& S,bool bDodging,float Dt=MaxStepSeconds)
	{
		FInput Input=S.Input;
		Input.bDodging=bDodging;
		S.Tick(Dt,Input);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDodgeContact,"PixelShift.Rules.DodgeContact",Flags)
	bool FDodgeContact::RunTest(const FString&)
	{
		auto Check=[this](FSimulation& S,const FString& What)
		{
			FSimulation Exposed=S;
			Step(Exposed,false);
			TestTrue(What+TEXT(" connects without dash and triggers thorns"),
				Exposed.Stats.Hurt==1 && Exposed.Shield<5 && Exposed.Mobs[0].HP<2000);
			Step(S,true);
			TestTrue(What+TEXT(" contact is spent on the active frame"),
				S.Flights.IsEmpty() && (S.Mobs[0].Act==EAct::Rest || S.Mobs[0].bHitPlayer));
			Step(S,false);
			TestTrue(What+TEXT(" does not leak into the next frame or reflect"),
				S.HP==120 && S.Shield==5 && S.Stats.Hurt==0 && S.Stats.DamageTaken==0 &&
				S.Stats.AttackHits[int32(S.Mobs[0].Type)]==0 && S.Protection==0 &&
				S.Mobs[0].HP==2000 && S.LastSource.IsZero() && !S.Events.ContainsByPredicate(
					[](const FFeedback& E){return E.What==EPulse::Hurt || E.What==EPulse::Guard || E.PerkSource==EPerkSource::Thorns;}));
		};
		for (const EShot Type:{EShot::Bolt,EShot::Drop})
		{
			FSimulation S=Arena(Type==EShot::Bolt?EKind::Bee:EKind::Whale);
			Incoming(S,Type);
			Check(S,Type==EShot::Bolt?TEXT("Bolt"):TEXT("Drop"));
		}
		for (const EKind KindId:{EKind::Runner,EKind::Crab,EKind::Skater,EKind::Ram})
		{
			FSimulation S=Arena(KindId);
			auto& P=S.Mobs[0];
			P.Origin=FVector(-300,0,0);
			P.Target=-P.Origin;
			P.Pos=FVector(-5,0,0);
			P.Action(EAct::Lunge,1.f);
			P.Timer=.5f+MaxStepSeconds;
			Check(S,Kind(KindId).Name);
		}
		for (const EBossForm Form:{EBossForm::Press,EBossForm::Overlord})
		{
			FSimulation S=Arena(EKind::Boss);
			auto& P=S.Mobs[0];
			P.BossForm=Form;
			P.Shots=Form==EBossForm::Press?2:3;
			P.Yaw=0;
			P.Origin=P.Pos=FVector(-ShockRingRange*.5,0,0);
			P.Action(EAct::Cast,1.f);
			P.Timer=.5f+MaxStepSeconds;
			Check(S,P.IsLowSweep()?TEXT("Low sweep"):TEXT("Shock ring"));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDodgeProtection,"PixelShift.Rules.DodgeProtection",Flags)
	bool FDodgeProtection::RunTest(const FString&)
	{
		FSimulation S=Arena(EKind::Bee);
		S.bBarrierReady=true;
		S.Owned.Add(int32(EPerk::Barrier));
		S.Protection=.20f;
		Incoming(S,EShot::Bolt);
		Step(S,true,.10f);
		TestTrue(TEXT("Prior hit protection still counts down"),FMath::IsNearlyEqual(S.Protection,.10f,.0001f));
		for (int32 I=0;I<4;++I)
		{
			Incoming(S,EShot::Bolt);
			Incoming(S,EShot::Drop);
			S.Flights.Last().Life=.099f;
			Step(S,true,.10f);
		}
		TestTrue(TEXT("Dash covers early and late substeps without spending a barrier"),
			S.Flights.IsEmpty() && S.Protection==0 && S.bBarrierReady && S.Stats.BlockedHits==0 &&
			Algo::CountIf(S.Events,[](const FFeedback& E){return E.What==EPulse::Land;})==4 &&
			S.Shield==5 && S.HP==120 && S.Mobs[0].HP==2000);
		FSimulation WithoutBarrier=S;
		WithoutBarrier.bBarrierReady=false;
		Incoming(WithoutBarrier,EShot::Bolt);
		Step(WithoutBarrier,false);
		TestTrue(TEXT("First unprotected frame allows damage and reflects only the new hit"),
			WithoutBarrier.Shield==0 && WithoutBarrier.HP==115 && WithoutBarrier.Stats.Hurt==1 &&
			WithoutBarrier.Mobs[0].HP==1970);
		Incoming(S,EShot::Bolt);
		Step(S,false);
		TestTrue(TEXT("First contact after the dash uses the preserved barrier"),
			!S.bBarrierReady && S.Stats.BlockedHits==1 && S.Protection>0 && S.Mobs[0].HP==2000);
		return true;
	}
}
#endif
