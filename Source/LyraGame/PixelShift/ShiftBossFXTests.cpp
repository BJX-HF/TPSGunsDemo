#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "PixelShiftDepot.h"
#include "ShiftBalance.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"

namespace Shift::BossFXTests
{
	constexpr auto Flags=EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter;

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBindings,"PixelShift.Feedback.BossFXBindings",Flags)
	bool FBindings::RunTest(const FString&)
	{
		auto* Depot=LoadObject<UPixelShiftDepot>(nullptr,TEXT("/Game/PixelShift/DA_07.DA_07"));
		if (!TestNotNull(TEXT("Loaded live depot"),Depot)) { return false; }
		const auto* Material=Depot->Surfaces.FindRef(TEXT("Prop")).Get();
		if (!TestNotNull(TEXT("Existing vertex colour material"),Material)) { return false; }
		const TCHAR* Names[]={
			TEXT("BXWing"),TEXT("BXRivet"),TEXT("BXFuse"),TEXT("BXStar"),TEXT("BXWingRay"),
			TEXT("BXRivetRay"),TEXT("BXFuseRay"),TEXT("BXStarRay"),TEXT("BXCock"),TEXT("BXFin"),
			TEXT("BXMaul"),TEXT("BXMeteor"),TEXT("BXFinAim"),TEXT("BXMaulAim"),TEXT("BXMeteorAim"),
			TEXT("BXLimit"),TEXT("BXBlade"),TEXT("BXBladeGuide"),TEXT("BXBreaker"),TEXT("BXBreakerGuide"),
			TEXT("BXGate"),TEXT("BXWingBreak"),TEXT("BXRivetBreak"),TEXT("BXFuseBreak"),TEXT("BXStarBreak"),
			TEXT("BXFinBreak"),TEXT("BXMaulBreak"),TEXT("BXMeteorBreak"),TEXT("BXBladeBreak"),TEXT("BXBreakerBreak"),
		};
		TSet<const UStaticMesh*> Seen;
		for (const TCHAR* Name:Names)
		{
			const auto* Mesh=Depot->Meshes.FindRef(FName(Name)).Get();
			if (!TestNotNull(Name,Mesh)) { return false; }
			Seen.Add(Mesh);
			TestTrue(Name,Mesh->GetBounds().SphereRadius>0 && Mesh->GetMaterial(0)==Material &&
				Mesh->GetPathName()==FString::Printf(TEXT("/Game/PixelShift/BossFX/SM_%s.SM_%s"),Name,Name));
		}
		TestEqual(TEXT("Independent boss meshes"),Seen.Num(),30);
		return true;
	}

	static FSimulation Windup(EBossForm Form,int32 Sequence,bool Rage=false)
	{
		FSimulation S;
		S.State=EState::Fight;
		S.Room=4+5*int32(Form);
		S.Input.Hero=FVector(0,0,92);
		S.BossFlags=Rage?2:0;
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=EKind::Boss;
		P.HP=P.MaxHP=Balance::BossLife[int32(Form)];
		P.Pos=FVector(-960,0,0);
		P.BossForm=Form;
		P.Shots=Sequence;
		P.Action(EAct::Chase,1);
		S.Tick(MaxStepSeconds,S.Input);
		return S;
	}

	static void Cast(FSimulation& S)
	{
		S.Mobs[0].Timer=.001f;
		S.Tick(MaxStepSeconds,S.Input);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolley,"PixelShift.Pressure.BossVolleyFX",Flags)
	bool FVolley::RunTest(const FString&)
	{
		for (bool Rage:{false,true})
		for (EBossForm Form:{EBossForm::Sorter,EBossForm::Press,EBossForm::Overlord})
		{
			const bool Press=Form==EBossForm::Press;
			const bool Ring=Form==EBossForm::Overlord;
			const EBossMove Move=Press?EBossMove::PressFan:Ring?EBossMove::OverlordFan:EBossMove::SorterFan;
			const int32 Count=Press?(Rage?11:9):Ring?(Rage?18:14):(Rage?7:5);
			FSimulation S=Windup(Form,0,Rage);
			const auto& P=S.Mobs[0];
			if (!TestTrue(TEXT("Volley tell carries the attack identity"),P.BossMove()==Move &&
				S.Events.Num()==1 && S.Events[0].BossMove==Move && P.Act==EAct::Tell)) { return false; }
			const FVector Muzzle=P.Core();
			TArray<FVector> Rays;
			S.BossRayEnds(P,Rays);
			if (!TestEqual(TEXT("Full warned volley"),Rays.Num(),Count)) { return false; }
			S.Input.Hero.Y=400;
			Cast(S);
			if (!TestEqual(TEXT("Release matches the warning count"),S.Flights.Num(),Count)) { return false; }
			for (int32 I=0;I<Count;++I)
			{
				const auto& F=S.Flights[I];
				const bool Held=Press && I>=Count-3;
				TestTrue(TEXT("Identity and direction survive caster advancing to next attack"),
					F.BossMove==Move && F.SenderId==P.Id && F.bFollowup==Held && (F.Delay>0)==Held &&
					FMath::IsNearlyEqual(F.Velocity.Size(),double(Balance::BossBoltSpeed),.001) &&
					F.Velocity.GetSafeNormal().Equals((Rays[I]-Muzzle).GetSafeNormal(),.001));
			}
			if (Ring)
			{
				TestTrue(TEXT("The missing two rays remain a gap on the correct side"),
					S.Flights[1].Velocity.Y>0 && S.Flights[1].Velocity.Rotation().Yaw>50.);
			}
		}

		FSimulation Covered=Windup(EBossForm::Press,0);
		Covered.Boxes.Add({FVector(-485,0,150),FVector(30,600,150),-1.f,true});
		TArray<FVector> Rays;
		Covered.BossRayEnds(Covered.Mobs[0],Rays);
		if (!TestEqual(TEXT("Clipping keeps the three held indices"),Rays.Num(),9)) { return false; }
		TestTrue(TEXT("Tell stops before the padded cargo face"),FMath::IsNearlyEqual(Rays[6].X,-524.,.03));
		Cast(Covered);
		if (!TestEqual(TEXT("All bolts still clear the muzzle"),Covered.Flights.Num(),9)) { return false; }
		const int32 Delayed=Covered.Flights[6].Id;
		const FVector Held=Covered.Flights[6].Pos;
		for (int32 I=0;I<26;++I) { Covered.Tick(MaxStepSeconds,Covered.Input); }
		const auto* Waiting=Covered.Flights.FindByPredicate([Delayed](const FFlight& F){return F.Id==Delayed;});
		TestTrue(TEXT("Delayed centre is visible but not yet flying"),Waiting && Waiting->Pos==Held && Waiting->Delay>0);
		for (int32 I=0;I<38;++I) { Covered.Tick(MaxStepSeconds,Covered.Input); }
		const auto* Contact=Covered.Events.FindByPredicate([Delayed](const FFeedback& E)
		{
			return E.What==EPulse::BossContact && E.Who==Delayed;
		});
		TestTrue(TEXT("Follow-up spark stays on real cargo, not on the player"),
			Contact && Contact->BossMove==EBossMove::PressFan && Contact->bFollowup &&
			FMath::IsNearlyEqual(Contact->Pos.X,-523.,.02) && Contact->End.X>.9 && Covered.Stats.Hurt==0);
		TestTrue(TEXT("Second sound starts on release"),Covered.Events.ContainsByPredicate([](const FFeedback& E)
		{
			return E.What==EPulse::Bee && E.bFollowup && E.EffectTime>=PressFollowupDelay;
		}));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGround,"PixelShift.Pressure.BossGroundFX",Flags)
	bool FGround::RunTest(const FString&)
	{
		for (const EBossForm Form:{EBossForm::Sorter,EBossForm::Press,EBossForm::Overlord})
		for (int32 Sequence:{1,4})
		{
			const bool Cross=Form==EBossForm::Overlord;
			if (!Cross && Sequence==4) { continue; }
			const auto Move=Cross?EBossMove::OverlordCross:Form==EBossForm::Press?EBossMove::PressLine:EBossMove::SorterRow;
			FSimulation S=Windup(Form,Sequence);
			const auto& P=S.Mobs[0];
			const auto Points=P.DropTargets();
			const auto Axis=P.DropAxis();
			if (!TestTrue(TEXT("Array axes are locked before launch"),P.BossMove()==Move && Points.Num()==(Cross?5:3) &&
				(Points[2]-Points[0]).GetSafeNormal().Equals(Axis,.001))) { return false; }
			if (Cross) { TestEqual(TEXT("Diagonal cross remains rotated"),Axis.Y>.6,Sequence==4); }
			S.Input.Hero.Y=830;
			Cast(S);
			TestEqual(TEXT("All warned drops launched"),S.Flights.Num(),Points.Num());
			for (auto& F:S.Flights)
			{
				TestTrue(TEXT("Per-drop original axis and landing retained"),
					F.BossMove==Move && Points.Contains(F.Landing) && F.LaunchAxis.Equals(Axis,.001));
				F.Life=.001f;
			}
			S.Tick(MaxStepSeconds,S.Input);
			for (const FVector& Point:Points)
			{
				TestTrue(TEXT("Contact at each actual landing with locked array orientation"),
					S.Events.ContainsByPredicate([&](const FFeedback& E)
					{
						return E.What==EPulse::Land && E.BossMove==Move && E.Pos==Point && E.End.Equals(Axis,.001) && E.Amount==DangerRadius;
					}));
			}
		}
		for (bool Ring:{false,true})
		{
			FSimulation S=Windup(Ring?EBossForm::Overlord:EBossForm::Press,Ring?3:2);
			const EBossMove Move=Ring?EBossMove::OverlordRing:EBossMove::PressSweep;
			Cast(S);
			if (!TestTrue(TEXT("Caster owns the live front"),S.Flights.IsEmpty() && S.Mobs[0].Act==EAct::Cast &&
				S.Events.Last().What==EPulse::Dash && S.Events.Last().BossMove==Move)) { return false; }
			for (int32 I=0;I<155;++I) { S.Tick(MaxStepSeconds,S.Input); }
			const auto* Contact=S.Events.FindByPredicate([](const FFeedback& E){ return E.What==EPulse::BossContact; });
			TestTrue(TEXT("A real low contact carries its type, height and local axis"),
				S.Stats.Hurt==1 && Contact && Contact->BossMove==Move && Contact->Pos.Z==LowHeight &&
				Contact->End.X>.99 && FVector::Dist2D(Contact->Pos,S.Input.Hero)<=LowHalfWidth+.01);
		}
		return true;
	}
}
#endif
