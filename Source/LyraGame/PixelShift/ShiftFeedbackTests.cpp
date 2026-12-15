#include "PixelRun.h"
#include "ShiftThreatMap.h"
#include "ShiftLens.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCargoSight,"PixelShift.Automation.CargoSight",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftCargoSight::RunTest(const FString&)
{
	using namespace Shift;
	FSimulation Scene;
	FInput V;
	V.Hero=FVector(0,0,92);
	V.View=FVector(-265,52,168);
	V.Ray=FVector::ForwardVector;
	V.Origin=FVector(81,27,122);
	FBlock& Box=Scene.Boxes.Add_GetRef({FVector(-195,0,130),FVector(125,250,130),-1.f});
	const FVector Target(800,52,168);
	TestFalse(TEXT("camera starts in solid cargo"),Scene.ViewVisible(V.View,Target));
	Box.bCameraCut=ObscuresShoulder(Box,V);
	TestTrue(TEXT("back to wall clears camera"),Box.bCameraCut && Scene.ViewVisible(V.View,Target));
	TestFalse(TEXT("visual cut does not open a path for projectiles"),Scene.Visible(V.View,Target));
	TestFalse(TEXT("visual cut does not open a path for movement"),FSimulation::Passable(Box.Center,36.f,Scene.Boxes));
	Box.Center.X=235;
	Box.bCameraCut=ObscuresShoulder(Box,V);
	TestFalse(TEXT("turning restores the wall"),Box.bCameraCut || Scene.ViewVisible(V.View,Target));
	Box.Center=FVector(-120,16,66);
	Box.Half=FVector(60,60,66);
	Box.Health=20;
	TestTrue(TEXT("reward box covers low shoulder"),ObscuresShoulder(Box,V));
	Box.Health=0;
	TestFalse(TEXT("opening removes the reward box"),ObscuresShoulder(Box,V));
	Box.Health=20;
	Box.Center.Y=160;
	TestFalse(TEXT("side box stays visible"),ObscuresShoulder(Box,V));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftLabels,"PixelShift.Feedback.HitLabelLifetime",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftLabels::RunTest(const FString&)
{
	using namespace Shift;
	TArray<FShiftLabel> Notes;
	FFeedback E{EPulse::Hit,FVector::ZeroVector,FVector::ZeroVector,7,10,EKind::Runner,ETool::Tide};
	const auto Append=[&](){ FShiftLabel::Push(Notes,E,TEXT("10"),FColor::White,20); };
	for (int32 I=1;I<=5;++I)
	{
		E.Pos.Y=I*15;
		Append();
		TestEqual(TEXT("one continuous number"),Notes.Num(),1);
		TestEqual(TEXT("increasing total"),Notes.Last().Hits,I);
		TestEqual(TEXT("anchored to last contact"),Notes.Last().Point.Y,E.Pos.Y);
		Notes.Last().T+=.11f;
	}
	Notes.Last().T=.43f;
	Append();
	TestEqual(TEXT("new run after gap"),Notes.Num(),2);
	TestEqual(TEXT("previous total cannot count down"),Notes[0].Hits,5);
	E.What=EPulse::Core;
	Append();
	TestTrue(TEXT("weak point is independent of normal damage"),Notes.Num()==3 && Notes.Last().Cause==EPulse::Core);
	E.What=EPulse::Hit;
	E.Device=ETool::Gemini;
	Append();
	TestEqual(TEXT("another device"),Notes.Num(),4);
	E.Who=8;
	Append();
	TestEqual(TEXT("another parcel"),Notes.Num(),5);
	E.bBounced=true;
	Append();
	TestTrue(TEXT("bounce with matching amount stays separate"),Notes.Num()==6 && Notes.Last().bBounced && Notes.Last().Hits==1);
	Append();
	TestTrue(TEXT("consecutive bounces group together"),Notes.Num()==6 && Notes.Last().Hits==2);
	E.bBounced=false;
	E.bArc=true;
	Append();
	TestTrue(TEXT("arc damage is independent"),Notes.Num()==7 && Notes.Last().bArc);
	E.bArc=false;
	E.bDeathBurst=true;
	Append();
	TestTrue(TEXT("blast damage is independent"),Notes.Num()==8 && Notes.Last().bDeathBurst);
	E.bDeathBurst=false;
	E.Device=ETool::Tide;
	E.Who=7;
	E.bVortexTick=true;
	Append();
	TestTrue(TEXT("periodic hits last less time"),Notes.Num()==9 && Notes.Last().bVortexTick && Notes.Last().Duration<Notes[0].Duration);
	E.bVortexTick=false;
	Append();
	TestTrue(TEXT("another direct hit continues its own total after a tick"),
		Notes.Num()==9 && !Notes.Last().bVortexTick && Notes.Last().Hits==2);
	E.Device=ETool::Falcon;
	Append();
	E.bPierced=true;
	Append();
	TestTrue(TEXT("piercing a target groups separately from a direct hit with the same amount"),
		Notes.Num()==11 && Notes.Last().bPierced && Notes.Last().Hits==1);
	E.bPierced=false;
	for (int32 I=20;I<55;++I) { E.Who=I; Append(); }
	TestEqual(TEXT("bounded label budget"),Notes.Num(),24);
	TestEqual(TEXT("most recent still visible"),Notes.Last().ParcelId,54);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftFloorReadout,"PixelShift.Feedback.FloorReadout",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftFloorReadout::RunTest(const FString&)
{
	using namespace Shift;
	using ShiftHUD::FThreatMap;
	FInput View;
	View.Hero=FVector(300,100,180);
	View.Ray=FVector(0,1,5);
	TArray<FFlight> Shots;
	auto Add=[&](double DX,double DY,float Time,EShot Type=EShot::Drop)
	{
		auto& F=Shots.AddDefaulted_GetRef();
		F.Type=Type;
		F.Landing=FVector(View.Hero.X+DX,View.Hero.Y+DY,0);
		F.Life=Time;
		F.Span=2;
	};
	Add(0,0,.1f,EShot::Bolt);
	Add(0,0,0);
	Add(DangerRadius,0,.15f);
	TestEqual(TEXT("boundary, expired and straight shots do not alert"),FThreatMap(View,Shots).First,INDEX_NONE);
	Add(-230,0,1.5f);
	Add(235,0,1);
	Add(0,520,.2f);
	const FThreatMap Map(View,Shots);
	TestEqual(TEXT("include neighbouring live circles"),Map.Areas.Num(),4);
	TestEqual(TEXT("first actual threat, ignoring adjacent earlier drops"),Map.First,2);
	TestEqual(TEXT("time is for the earliest overlap"),Map.Remaining,.5f);
	if (Map.Areas.Num()==4)
	{
		TestTrue(TEXT("screen right follows yaw, not pitch"),Map.Areas[1].Center.X>0 && Map.Areas[2].Center.X<0);
		TestTrue(TEXT("two radii forward are at the top"),Map.Areas[3].Center.Equals(FVector2f(0,-2)));
	}
	View.Hero.Y-=300;
	TestEqual(TEXT("leave all zones, clear the prompt"),FThreatMap(View,Shots).First,INDEX_NONE);
	return true;
}
#endif
