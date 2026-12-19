#include "ShiftIntro.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "PixelShiftDepot.h"
#include "Sound/SoundWave.h"

namespace ShiftIntroTests
{
	using Shift::ETool;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FTemporarySlot
	{
		FAutomationTestBase& Test;
		const FString Name=FString(TEXT("PixelShiftIntroTest_"))+FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const bool bFresh=!Exists();

		explicit FTemporarySlot(FAutomationTestBase& InTest) : Test(InTest)
		{
			Test.TestTrue(TEXT("GUID slot starts unused"),bFresh);
		}
		bool Exists() const { return UGameplayStatics::DoesSaveGameExist(Name,0); }
		~FTemporarySlot()
		{
			if (bFresh && Exists())
			{
				Test.TestTrue(TEXT("Delete temporary intro record"),UGameplayStatics::DeleteGameInSlot(Name,0));
				Test.TestFalse(TEXT("Temporary record removed"),Exists());
			}
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFirstVisit,"PixelShift.Rules.FirstVisit",Flags)
	bool FFirstVisit::RunTest(const FString&)
	{
		FTemporarySlot Slot(*this);
		if (!Slot.bFresh) return false;
		FShiftIntro Intro(Slot.Name);
		TestFalse(TEXT("Automated entry bypasses story"),Intro.Begin(ETool::Falcon,11,true));
		TestFalse(TEXT("No pending selection on bypass"),Intro.Active());
		TestFalse(TEXT("Bypass leaves first visit available"),Slot.Exists());
		TestTrue(TEXT("Manual entry still shows story"),Intro.Begin(ETool::Gemini,29,false));
		Intro.Tick(.30f);
		TestFalse(TEXT("One page does not complete entry"),Intro.Input(EKeys::Enter,IE_Pressed));
		TestEqual(TEXT("Story advanced before interruption"),Intro.Page,1);
		Intro.Cancel();
		TestFalse(TEXT("Interrupted story closes"),Intro.Active());
		TestFalse(TEXT("Interruption does not save"),Slot.Exists());

		TestTrue(TEXT("New entry restarts story"),Intro.Begin(ETool::Tide,718,false));
		TestTrue(TEXT("Duplicate entry stays pending"),Intro.Begin(ETool::Falcon,13,false));
		TestEqual(TEXT("Eight story pages"),FShiftIntro::PageCount,8);
		const FKey Advance[]={EKeys::LeftMouseButton,EKeys::SpaceBar,EKeys::Enter};
		for (int32 Page=0;Page<8;++Page)
		{
			TestTrue(TEXT("Selection pending during story"),Intro.Active());
			TestEqual(TEXT("Exactly one page per press"),Intro.Page,Page);
			TestEqual(TEXT("Only eighth page is final"),Intro.Last(),Page==7);
			Intro.Tick(.30f);
			TestFalse(TEXT("Viewing pages does not save"),Slot.Exists());
			TestEqual(TEXT("Only final press starts run"),Intro.Input(Advance[Page%3],IE_Pressed),Page==7);
		}
		TestFalse(TEXT("Completed story closes"),Intro.Active());
		TestTrue(TEXT("Chosen tool retained"),Intro.Tool==ETool::Tide);
		TestEqual(TEXT("Chosen seed retained"),Intro.Seed,718);
		TestTrue(TEXT("Completed story persisted"),Slot.Exists());
		Intro.Tick(.30f);
		TestFalse(TEXT("Same session skips completed story"),Intro.Begin(ETool::Gemini,12,false));
		FShiftIntro Reloaded(Slot.Name);
		TestFalse(TEXT("New object reads completed story"),Reloaded.Begin(ETool::Falcon,44,false));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryReplay,"PixelShift.Rules.StoryReplay",Flags)
	bool FStoryReplay::RunTest(const FString&)
	{
		FTemporarySlot Slot(*this);
		if (!Slot.bFresh) return false;
		FShiftIntro Intro(Slot.Name);
		Intro.Tool=ETool::Gemini;
		Intro.Seed=927;
		auto Replay=[this,&Intro](int32 ExitPage,FKey ExitKey,bool bButton)
		{
			const ETool Tool=Intro.Tool;
			const int32 Seed=Intro.Seed;
			Intro.BeginReplay();
			for (int32 Page=0;Page<=ExitPage;++Page)
			{
				TestTrue(TEXT("Story replay active"),Intro.Active() && Intro.IsReplay());
				TestEqual(TEXT("Replay starts at first page and advances once"),Intro.Page,Page);
				Intro.Tick(.30f);
				const bool bExit=Page==ExitPage;
				TestFalse(TEXT("Replay never starts a run"),Intro.Input(bExit ? ExitKey : EKeys::Enter,IE_Pressed,bExit && bButton));
			}
			TestFalse(TEXT("Replay returns to lobby"),Intro.Active());
			TestFalse(TEXT("Replay mode cleared"),Intro.IsReplay());
			TestTrue(TEXT("Replay keeps tool"),Intro.Tool==Tool);
			TestEqual(TEXT("Replay keeps seed"),Intro.Seed,Seed);
			Intro.Tick(.30f);
		};

		Replay(7,EKeys::Enter,false);
		TestFalse(TEXT("Reading replay before first run creates no save"),Slot.Exists());
		Replay(2,EKeys::Escape,false);
		TestFalse(TEXT("Escape creates no save"),Slot.Exists());
		Replay(1,EKeys::LeftMouseButton,true);
		TestFalse(TEXT("Exit button creates no save"),Slot.Exists());
		TestTrue(TEXT("Weapon selection after preview still shows first visit"),Intro.Begin(ETool::Tide,512,false));
		TestFalse(TEXT("First visit is not replay"),Intro.IsReplay());
		TestEqual(TEXT("First visit starts from beginning"),Intro.Page,0);
		Intro.Tick(.30f);
		TestTrue(TEXT("First visit can launch selected run"),Intro.Input(EKeys::Escape,IE_Pressed));
		TestTrue(TEXT("New selection overrides lobby preview"),Intro.Tool==ETool::Tide && Intro.Seed==512);
		Intro.Tick(.30f);

		TArray<uint8> Before,After;
		TestTrue(TEXT("First visit created a marker"),UGameplayStatics::LoadDataFromSlot(Before,Slot.Name,0) && !Before.IsEmpty());
		Replay(7,EKeys::LeftMouseButton,true);
		TestTrue(TEXT("Marker still readable"),UGameplayStatics::LoadDataFromSlot(After,Slot.Name,0));
		TestTrue(TEXT("Replay preserves every marker byte"),Before==After);
		TestFalse(TEXT("Replay keeps session seen"),Intro.Begin(ETool::Falcon,13,false));
		FShiftIntro Reloaded(Slot.Name);
		TestFalse(TEXT("Replay keeps persistent seen state"),Reloaded.Begin(ETool::Falcon,13,false));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStorySounds,"PixelShift.Feedback.StorySounds",Flags)
	bool FStorySounds::RunTest(const FString&)
	{
		UPixelShiftDepot* Depot=LoadObject<UPixelShiftDepot>(nullptr,TEXT("/Game/PixelShift/DA_07.DA_07"));
		if (!TestNotNull(TEXT("the level depot is loadable"),Depot)) { return false; }
		for (const TCHAR* Key:{TEXT("StoryConnect"),TEXT("StorySiris"),TEXT("StoryAnka"),TEXT("StoryNext"),TEXT("StoryEnd")})
		{
			const auto* Wave=Depot->Sounds.Find(FName(Key));
			TestTrue(FString::Printf(TEXT("%s is a short, non-looping sample"),Key),
				Wave && Wave->Get() && !(*Wave)->bLooping && (*Wave)->GetDuration()>0.f && (*Wave)->GetDuration()<1.f);
		}
		FTemporarySlot Slot(*this);
		if (!Slot.bFresh) { return false; }
		FShiftIntro Intro(Slot.Name);
		for (bool Replay:{true,false})
		{
			if (Replay) { Intro.BeginReplay(); }
			else { Intro.Begin(ETool::Falcon,98,false); }
			for (int32 Page=0;Page<FShiftIntro::PageCount;++Page)
			{
				Intro.Tick(.02f);
				TestTrue(TEXT("connection or page turn before speech"),Intro.ConsumeVoice().IsNone());
				Intro.Tick(.22f);
				const FName Voice=Intro.ConsumeVoice();
				TestTrue(TEXT("one voice per line in speaker order"),Voice==FName(Page%2?TEXT("StoryAnka"):TEXT("StorySiris")));
				Intro.Tick(.5f);
				TestTrue(TEXT("waiting on a line never loops"),Intro.ConsumeVoice().IsNone());
				Intro.Input(EKeys::Enter,IE_Pressed);
			}
			TestTrue(TEXT("no pending voice after leaving"),!Intro.Active() && Intro.ConsumeVoice().IsNone());
			Intro.Tick(.3f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIntroControls,"PixelShift.Feedback.IntroControls",Flags)
	bool FIntroControls::RunTest(const FString&)
	{
		const FBox2D Button=FShiftIntro::SkipBounds(FVector2D(1600,900));
		const FVector2D Center=Button.GetCenter();
		TestTrue(TEXT("Skip button in upper right"),Button.Min.X>800 && Button.Max.X<=1600 &&
			Button.Min.Y>=0 && Button.Max.Y<450 && Button.IsInside(Center));
		const bool bCenterClick=Button.IsInside(FVector2D(800,450));
		TestFalse(TEXT("Central click outside skip button"),bCenterClick);
		const FKey Keys[]={EKeys::LeftMouseButton,EKeys::SpaceBar,EKeys::Enter,EKeys::Escape};
		for (bool bButton : {false,true})
		{
			FTemporarySlot Slot(*this);
			if (!Slot.bFresh) return false;
			FShiftIntro Intro(Slot.Name);
			TestTrue(TEXT("Story opened"),Intro.Begin(ETool::Gemini,37,false));
			Intro.Tick(.15f);
			for (const FKey& Key : Keys)
				TestFalse(TEXT("Lobby confirmation cannot dismiss story"),Intro.Input(Key,IE_Pressed));
			TestEqual(TEXT("Opening guard protects first line"),Intro.Page,0);
			Intro.Tick(.30f);
			for (const FKey& Key : Keys)
			{
				TestFalse(TEXT("Held key ignored"),Intro.Input(Key,IE_Repeat));
				TestFalse(TEXT("Release ignored"),Intro.Input(Key,IE_Released));
				TestFalse(TEXT("Double click ignored"),Intro.Input(Key,IE_DoubleClick));
			}
			TestEqual(TEXT("Only fresh presses advance"),Intro.Page,0);
			TestFalse(TEXT("Central click advances normally"),Intro.Input(EKeys::LeftMouseButton,IE_Pressed,bCenterClick));
			Intro.Tick(.08f);
			TestFalse(TEXT("Fast second press ignored"),Intro.Input(EKeys::LeftMouseButton,IE_Pressed));
			TestEqual(TEXT("Fast taps advance only once"),Intro.Page,1);
			TestFalse(TEXT("Still unseen before skip"),Slot.Exists());
			Intro.Tick(.30f);
			TestTrue(TEXT("Escape or button starts run"),bButton ?
				Intro.Input(EKeys::LeftMouseButton,IE_Pressed,Button.IsInside(Center)) :
				Intro.Input(EKeys::Escape,IE_Pressed));
			TestFalse(TEXT("Skip closes story"),Intro.Active());
			TestTrue(TEXT("Skip retains selection"),Intro.Tool==ETool::Gemini && Intro.Seed==37);
			TestTrue(TEXT("Skip persisted"),Slot.Exists());
			Intro.Tick(.20f);
			for (const FKey& Key : Keys)
			{
				TestTrue(TEXT("Close guard blocks presses"),Intro.BlockAfterClose(Key,IE_Pressed));
				TestTrue(TEXT("Close guard blocks repeats"),Intro.BlockAfterClose(Key,IE_Repeat));
				TestTrue(TEXT("Close guard blocks double clicks"),Intro.BlockAfterClose(Key,IE_DoubleClick));
				TestFalse(TEXT("Releases always reach gameplay"),Intro.BlockAfterClose(Key,IE_Released));
			}
			TestFalse(TEXT("Movement unaffected"),Intro.BlockAfterClose(EKeys::W,IE_Pressed));
			Intro.Tick(.10f);
			for (const FKey& Key : Keys)
				TestFalse(TEXT("Gameplay controls restored"),Intro.BlockAfterClose(Key,IE_Pressed));
			FShiftIntro Reloaded(Slot.Name);
			TestFalse(TEXT("Skip survives reload"),Reloaded.Begin(ETool::Tide,48,false));
		}
		return true;
	}
}
#endif
