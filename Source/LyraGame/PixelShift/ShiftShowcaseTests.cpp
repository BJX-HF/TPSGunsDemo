#include "ShiftShowcase.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "ShiftShowcaseDeck.h"
#include "ShiftIntro.h"
#include "Misc/AutomationTest.h"

namespace ShiftShowcaseTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOptions,"PixelShift.Feedback.ShowcaseOptions",Flags)
	bool FOptions::RunTest(const FString&)
	{
		const FString Base=TEXT("-game -UserDir=\"D:\\Demo 01\\UserDir\" -ShowcaseDir=\"D:\\Demo 01\\Frames\" ");
		const FString Record=TEXT(" -ShowcaseRecord -ShowcaseFPS=60 -ShowcaseFrames=360 -ShowcaseSide=-1 -ShowcaseBurst=1.24 -unattended -deterministic -RenderOffscreen");
		FShiftShowcaseOptions O;
		TestFalse(TEXT("A normal game has no take"),O.Parse(*Base));
		TestFalse(TEXT("Require isolated directories"),O.Parse(TEXT("-game -PixelShowcase=2")));
		TestFalse(TEXT("No mixing with the field pilot"),O.Parse(*(Base+TEXT("-PixelShowcase=2 -PixelPilot"))));
		TestFalse(TEXT("A named scene cannot enable capture by itself"),O.Parse(*(Base+TEXT("-PixelShowcase=2 -ShowcaseRecord"))));
		TestFalse(TEXT("Invalid preset"),O.Parse(*(Base+TEXT("-PixelShowcase=8"))));
		TestFalse(TEXT("Reject recording to another profile"),O.Parse(TEXT("-PixelShowcase=1 -UserDir=D:/UserDir -ShowcaseDir=D:/Other/Frames")));
		for (int32 Scene=0;Scene<=7;++Scene)
		{
			const FString Args=Base+FString::Printf(TEXT("-PixelShowcase=%d -PixelSeed=113"),Scene);
			FShiftShowcaseOptions Manual,Film;
			TestTrue(TEXT("Manual mode takes no input or screenshots"),Manual.Parse(*Args) && !Manual.bRecord && Manual.Scene==Scene);
			TestTrue(TEXT("Full fixed rate take with quoted paths"),Film.Parse(*(Args+Record)) && Film.bRecord && Film.Scene==Scene &&
				Film.Seed==113 && Film.FPS==60 && Film.Frames==360 && Film.Side==-1 && Film.Burst==1.24f &&
				Film.Directory==TEXT("D:/Demo 01/Frames"));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLiveOptions,"PixelShift.Feedback.LiveOptions",Flags)
	bool FLiveOptions::RunTest(const FString&)
	{
		const FString Live=TEXT("-game -UserDir=D:/Take/UserDir -ShowcaseDir=D:/Take/Frames -ShowcaseLive -PixelShowcase=");
		for (int32 Id=2;Id<=7;++Id)
		{
			const FString Start=Live+FString::FromInt(Id);
			FShiftShowcaseOptions Manual;
			TestTrue(TEXT("Explicit interactive capture without an automated take"),Manual.Parse(*Start) && Manual.bLive && !Manual.bRecord);
			for (const TCHAR* Flag:{TEXT(" -unattended"),TEXT(" -deterministic"),TEXT(" -RenderOffscreen"),TEXT(" -ShowcaseRecord"),
				TEXT(" -PixelPilot"),TEXT(" -PixelDesk"),TEXT(" -NoSound"),TEXT(" -ShowcaseFPS=30")})
			{
				TestFalse(TEXT("Reject conflicting flags"),FShiftShowcaseOptions().Parse(*(Start+Flag)));
			}
		}
		TestFalse(TEXT("No automatic recording on a lobby or draft"),FShiftShowcaseOptions().Parse(*(Live+TEXT("0"))) ||
			FShiftShowcaseOptions().Parse(*(Live+TEXT("1"))));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStory,"PixelShift.Feedback.ShowcaseStory",Flags)
	bool FStory::RunTest(const FString&)
	{
		for (int32 Rate:{30,60})
		{
			FShiftIntro Intro{FString()};
			TestTrue(TEXT("Fresh local intro"),Intro.Begin(ETool::Falcon,740711,false));
			int32 Frame=3*Rate;
			for (int32 Page=0;Page<8;++Page)
			{
				int32 Voices=0;
				const float Seconds=FShiftShowcase::LineSeconds(Page);
				while (Intro.Active() && Intro.PageAge<Seconds)
				{
					Intro.Tick(1.f/Rate);
					if (!Intro.ConsumeVoice().IsNone()) { ++Voices; }
					++Frame;
				}
				TestTrue(TEXT("Full reading time and one voice cue per page"),Intro.Page==Page && Voices==1 &&
					Seconds>=2.8f && Seconds<=3.5f);
				TestEqual(TEXT("Only the last click launches"),Intro.Input(EKeys::LeftMouseButton,IE_Pressed),Page==7);
			}
			TestTrue(TEXT("Front includes gameplay and guards the last click"),Frame<30*Rate &&
				Intro.BlockAfterClose(EKeys::LeftMouseButton,IE_Pressed) && !Intro.Begin(ETool::Gemini,2,false));
			FShiftIntro NewTake{FString()};
			TestTrue(TEXT("Nothing persisted between takes"),NewTake.Begin(ETool::Gemini,2,false));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHands,"PixelShift.Feedback.ShowcaseHands",Flags)
	bool FHands::RunTest(const FString&)
	{
		FSimulation S;
		S.State=EState::Fight;
		auto& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=9;
		P.Pos=FVector(0,480,0);
		P.Act=EAct::Chase;
		FShiftShowcaseHands Hands;
		Hands.Init(740711,0,1,1);
		constexpr float Dt=1.f/60.f;
		auto Step=[&](){return Hands.Step(S,Dt,80.,16./9.);};
		bool bQuiet=true, bBounded=true, bFired=false, bLifted=false, bRefired=false;
		for (int32 I=0;I<144;++I)
		{
			const auto A=Step();
			if (I<7) { bQuiet&=A.FocusId==INDEX_NONE && A.Turn.IsNearlyZero() && !A.bFire; }
			bBounded&=FMath::Abs(A.Turn.Yaw)<=175.*Dt+.00001 && FMath::Abs(A.Turn.Pitch)<=96.*Dt+.00001;
			S.Input.Ray=(S.Input.Ray.Rotation()+A.Turn).Vector();
			bRefired|=bLifted && A.bFire;
			bLifted|=bFired && !A.bFire;
			bFired|=A.bFire;
		}
		TestTrue(TEXT("Wait to react, turn in bounded steps and release between bursts"),bQuiet && bBounded && bFired && bRefired);
		S.Boxes.Add({FVector(-600,200,125),FVector(70,450,125),-1.f,true});
		const auto Masked=Step();
		TestTrue(TEXT("Even cutaway cargo blocks a previous target"),Masked.FocusId==INDEX_NONE && !Masked.bFire);
		S.Boxes.Reset();
		P.Pos=FVector(-2400,0,0);
		S.Count()=2;
		const auto Hidden=Step();
		TestTrue(TEXT("A reload opportunity behind cover does not reveal a rear foe"),Hidden.FocusId==INDEX_NONE && !Hidden.bFire && Hidden.bReload);
		Hands.Init(51,-1,1,1);
		P.Pos=FVector(0,1850,0);
		S.Input.Ray=FVector::ForwardVector;
		S.Count()=S.Capacity();
		for (int32 I=0;I<24;++I)
		{
			const auto A=Step();
			TestTrue(TEXT("No acquisition outside the camera"),A.FocusId==INDEX_NONE && !A.bFire && A.Turn.IsNearlyZero());
		}
		S.State=EState::Choice;
		const auto Paused=Step();
		TestTrue(TEXT("No combat input on menus"),!Paused.bFire && !Paused.bDeploy && !Paused.bReload && Paused.Turn.IsNearlyZero());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncounters,"PixelShift.Feedback.ShowcaseEncounters",Flags)
	bool FEncounters::RunTest(const FString&)
	{
		// A camera fixture for the input-to-simulation boundary. The actual film
		// uses Lyra movement and the player's own camera instead of this fixture.
		for (int32 Preset=0;Preset<=6;++Preset)
		{
			constexpr int32 Seed=740711;
			FSimulation S;
			if (!Preset) { S.Start(Seed,ETool::Falcon); }
			else if (!TestTrue(TEXT("Valid encounter"),FShiftShowcaseDeck::Prepare(S,Preset,Seed))) { return false; }
			FShiftShowcaseMove Move;
			FShiftShowcaseHands Aim;
			Move.Init(Seed,0,1);
			Aim.Init(Seed,0,1,1);
			auto Controls=S.Input;
			FRotator Facing(-3.7,-1.1,0);
			constexpr float Dt=1.f/60.f;
			bool Released=false;
			for (int32 I=0;I<(Preset?600:1800) && !S.WonOrLost() && S.State!=EState::Choice;++I)
			{
				const auto A=Aim.Step(S,Dt,80,16./9.);
				const auto Step=Move.Step(S,A.FocusId,Dt);
				const FVector Axis=Controls.Ray.GetSafeNormal2D();
				const FVector Delta=(Axis*Step.X+FVector(-Axis.Y,Axis.X,0)*Step.Y)*(500.*Dt);
				if (FSimulation::Passable(Controls.Hero+Delta,43.f,S.Boxes)) { Controls.Hero+=Delta; }
				Facing+=A.Turn;
				Controls.HeroYaw=Facing.Yaw;
				Controls.Ray=Facing.Vector();
				Controls.View=Controls.Hero+Facing.RotateVector(FVector(-270,60,67));
				Controls.Origin=Controls.Hero+Facing.RotateVector(FVector(85,30,42));
				Controls.bFire=A.bFire;
				if (A.bReload) { S.Reload(); }
				if (A.bDeploy) { S.DeployTurret(); }
				S.Tick(Dt,Controls);
				Released|=S.Stats.Fired[int32(S.Current)]>0 && !A.bFire;
				S.Events.Reset();
			}
			AddInfo(FString::Printf(TEXT("scene=%d shots=%d hits=%d kills=%d reloads=%d turrets=%d damage=%.1f time=%.2f"),
				Preset+1,S.Stats.Fired[int32(S.Current)],S.Stats.Hits[int32(S.Current)],S.Stats.Kills,S.Stats.Filled,S.Stats.Deployments,S.Stats.Damage,S.Stats.Time));
			TestTrue(TEXT("The player fires, releases and deals actual damage"),S.Stats.Fired[int32(S.Current)]>0 && Released && S.Stats.Damage>0);
			if (S.TurretCount()) { TestTrue(TEXT("E places a real turret"),S.Stats.Deployments>0); }
			if (!Preset)
			{
				TestTrue(TEXT("The opening fight reaches the actual card page"),S.FirstWaveDraft() && S.State==EState::Choice && S.Stats.Kills==4);
				const int32 Slot=FShiftShowcase::Choice(S);
				TestTrue(TEXT("The highlighted card is actually offered and accepted"),S.Offer[Slot]==OpeningId(Seed,Slot) &&
					S.Choose(Slot) && S.Stats.OpeningCard>=0 && S.Playing());
			}
		}
		return true;
	}
}
#endif
