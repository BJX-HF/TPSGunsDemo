#include "PixelRun.h"
#include "ShiftThreatMap.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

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
	E.What=EPulse::Link;
	Append();
	TestTrue(TEXT("return stays independent"),Notes.Num()==3 && Notes.Last().bReturn);
	E.What=EPulse::Hit;
	E.Device=ETool::Gemini;
	Append();
	TestEqual(TEXT("another device"),Notes.Num(),4);
	E.Who=8;
	Append();
	TestEqual(TEXT("another parcel"),Notes.Num(),5);
	E.bEbb=true;
	Append();
	TestTrue(TEXT("ebb keeps its identity if the printed amount matches"),Notes.Num()==6 && Notes.Last().bEbb && Notes.Last().Hits==1);
	Append();
	TestTrue(TEXT("consecutive ebbs still group together"),Notes.Num()==6 && Notes.Last().Hits==2);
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
