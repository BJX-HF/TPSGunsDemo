#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftFocusTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static void Dock(FSimulation& S)
	{
		S.Start(710001,ETool::Falcon);
		S.Boxes.Reset();
		S.Mobs.Reset();
		S.Input.Hero=FVector(-660,0,118);
		S.Input.Origin=FVector(-600,0,154);
		S.Input.View=FVector(-900,0,154);
		for (const int32 Y : {0,270,-270})
		{
			auto& P=S.Mobs.AddDefaulted_GetRef();
			P.Id=++S.NextId;
			P.Type=EKind::Whale;
			P.Pos=FVector(400,Y,0);
			P.HP=Kind(P.Type).Life;
			P.Action(EAct::Rest,20);
		}
		S.Input.Ray=(S.Mobs[0].Core()-S.Input.View).GetSafeNormal();
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftNextFocus,"PixelShift.Assist.NextFocus",Flags)
	bool FShiftNextFocus::RunTest(const FString&)
	{
		FSimulation S;
		Dock(S);
		const int32 A=S.Mobs[0].Id,B=S.Mobs[1].Id,C=S.Mobs[2].Id;
		TestTrue(TEXT("symmetric candidates resolve to lower Id"),S.NextFocus()==&S.Mobs[1]);
		TestTrue(TEXT("press again during the pan skips the old reticle"),S.NextFocus(B)==&S.Mobs[2]);
		TestTrue(TEXT("viewport can remove the preferred candidate"),
			S.NextFocus(INDEX_NONE,[C](const FParcel& P){return P.Id==C;})==&S.Mobs[2]);
		TestTrue(TEXT("no visible alternative leaves input alone"),
			!S.NextFocus(A,[A](const FParcel& P){return P.Id==A;}));
		S.Mobs.Swap(1,2);
		TestTrue(TEXT("selection follows Id after reordering"),S.AssistTarget(B)==&S.Mobs[2] && S.NextFocus()==&S.Mobs[2]);
		S.Mobs[1].HP=0;
		TestTrue(TEXT("no bounce during the pan with only two survivors"),!S.NextFocus(B));
		S.Mobs[0].Pos.X=150;
		S.Input.Ray=(S.Mobs[2].Core()-S.Input.View).GetSafeNormal();
		TestTrue(TEXT("current reticle outranks automatic preference"),S.Focus()==&S.Mobs[0] &&
			S.Aim().Mob==2 && S.NextFocus()==&S.Mobs[0]);
		S.Input.Ray=FRotator(18,0,0).Vector();
		TestTrue(TEXT("empty reticle uses normal focus as the current parcel"),
			S.Aim().Mob==INDEX_NONE && S.NextFocus()==&S.Mobs[2]);
		S.Mobs[2].HP=0;
		TestTrue(TEXT("lost selections and absent Ids do not restart targeting"),
			!S.AssistTarget(B) && !S.AssistTarget(9999) && !S.NextFocus(B));
		S.State=EState::Choice;
		TestTrue(TEXT("no combat target during a card choice"),!S.AssistTarget(A) && !S.NextFocus());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftAssistSight,"PixelShift.Assist.Sight",Flags)
	bool FShiftAssistSight::RunTest(const FString&)
	{
		FSimulation S;
		Dock(S);
		S.Mobs.SetNum(2);
		const int32 A=S.Mobs[0].Id,B=S.Mobs[1].Id;
		TestTrue(TEXT("open lanes"),S.AssistTarget(A) && S.AssistTarget(B));
		S.Boxes.Add({FVector(-200,135,120),FVector(35,45,120),54});
		TestTrue(TEXT("an intact crate removes its candidate"),!S.AssistTarget(B) && !S.NextFocus(A));
		S.Boxes[0].Health=0;
		TestTrue(TEXT("destroyed cover opens the selection"),S.NextFocus(A)==&S.Mobs[1]);
		S.Boxes.Add({FVector(-630,0,150),FVector(4,5,8),-1});
		TestTrue(TEXT("blocked hand cannot select through cover"),!S.AssistTarget(B));
		S.Boxes.Reset();
		S.Mobs[1].Pos=FVector(-750,0,0);
		TestTrue(TEXT("camera cutaway is never selectable"),!S.AssistTarget(B));
		S.Mobs[1].Pos=FVector(-1450,500,0);
		TestTrue(TEXT("no turn to a target behind the camera"),!S.AssistTarget(B));
		S.Mobs[1].Pos=FVector(900,0,0);
		TestTrue(TEXT("a nearer parcel occludes a farther one"),!S.AssistTarget(B));
		S.Mobs[1].Pos=FVector(900,620,0);
		TestTrue(TEXT("distant visible alternative"),S.AssistTarget(B)!=nullptr);
		S.Current=ETool::Tide;
		TestTrue(TEXT("a wave needs a target within reach"),S.AssistTarget(A) && !S.AssistTarget(B));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftAssistLook,"PixelShift.Assist.AfterManualTurn",Flags)
	bool FShiftAssistLook::RunTest(const FString&)
	{
		FSimulation S;
		Dock(S);
		S.Mobs[0].Pos.X=150;
		const auto Offset=[&S](double Degrees)
		{
			FRotator Direction=(S.Mobs[1].Core()-S.Input.View).Rotation();
			Direction.Pitch+=Degrees;
			S.Input.Ray=Direction.Vector();
		};
		Offset(0);
		TestTrue(TEXT("manual pick wins over a closer target"),
			S.Focus()==&S.Mobs[0] && S.FocusAfterLook()==&S.Mobs[1]);
		Offset(4.8);
		TestTrue(TEXT("small miss keeps the view close to the new parcel"),
			S.Aim().Mob==INDEX_NONE && S.FocusAfterLook()==&S.Mobs[1]);
		Offset(5.3);
		TestNull(TEXT("no pull to a remote parcel on empty ground"),S.FocusAfterLook());
		Offset(4.8);
		S.Boxes.Add({FVector(-200,135,120),FVector(35,45,120),54});
		TestNull(TEXT("no near miss selection through a sealed crate"),S.FocusAfterLook());
		S.Boxes[0].Health=0;
		TestTrue(TEXT("clearing cover restores the visible recipient"),S.FocusAfterLook()==&S.Mobs[1]);
		S.Mobs[1].HP=0;
		TestNull(TEXT("a defeated target cannot reclaim the view"),S.FocusAfterLook());
		S.State=EState::Choice;
		TestNull(TEXT("draft is isolated from combat input"),S.FocusAfterLook());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftAssistCycle,"PixelShift.Assist.Cycle",Flags)
	bool FShiftAssistCycle::RunTest(const FString&)
	{
		FSimulation S;
		Dock(S);
		const int32 Rounds=S.Count();
		const int32 Notices=S.Events.Num();
		for (int32 I=0;I<S.Mobs.Num();++I)
		{
			const FParcel& From=S.Mobs[I];
			S.Input.Ray=(From.Core()-S.Input.View).GetSafeNormal();
			const FParcel* Next=S.NextFocus(From.Id);
			TestTrue(TEXT("cycling after each pan reaches all targets and wraps"),Next==&S.Mobs[(I+1)%S.Mobs.Num()]);
		}
		TestEqual(TEXT("cycling spends no ammunition"),S.Count(),Rounds);
		TestEqual(TEXT("cycling generates no combat feedback"),S.Events.Num(),Notices);
		return true;
	}
}
#endif
