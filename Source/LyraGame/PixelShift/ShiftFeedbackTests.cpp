#include "PixelRun.h"
#include "ShiftThreatMap.h"
#include "ShiftGMPanel.h"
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
	const auto Append=[&](){ FShiftLabel::Push(Notes,E,20); };
	for (int32 I=1;I<=5;++I)
	{
		E.Pos.Y=I*15;
		Append();
		TestEqual(TEXT("one continuous number"),Notes.Num(),1);
		TestEqual(TEXT("increasing total"),Notes.Last().Hits,I);
		TestEqual(TEXT("plain numeric total"),Notes.Last().Copy,FString::FromInt(10*I));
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
	E.bSecondary=true;
	Append();
	TestTrue(TEXT("an equal split hit does not replace a main shot"),
		Notes.Num()==12 && Notes.Last().bSecondary && Notes.Last().Hits==1);
	E.bSecondary=false;
	Append();
	TestTrue(TEXT("the main shot retains its own run"),
		Notes.Num()==12 && !Notes.Last().bSecondary && Notes.Last().Hits==2);
	for (int32 I=20;I<55;++I) { E.Who=I; Append(); }
	TestEqual(TEXT("bounded label budget"),Notes.Num(),24);
	TestEqual(TEXT("most recent still visible"),Notes.Last().ParcelId,54);
	Notes.Reset();
	E.Amount=36.4f;
	Append();
	Append();
	TestEqual(TEXT("two fractional impacts round once"),Notes[0].Copy,FString(TEXT("73")));
	E.Amount=0;
	Append();
	TestEqual(TEXT("no zero hit or label"),Notes.Num(),1);
	TestEqual(TEXT("only digits are emitted"),Notes[0].Copy,FString(TEXT("73")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDigitColors,"PixelShift.Feedback.DigitColors",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftDigitColors::RunTest(const FString&)
{
	using namespace Shift;
	TArray<FShiftLabel> Notes;
	TSet<uint32> Seen;
	FFeedback E{EPulse::Hit,FVector::ZeroVector,FVector::ZeroVector,1,8,EKind::Runner,ETool::Tide};
	const auto Check=[&]()
	{
		FShiftLabel::Push(Notes,E,18);
		const auto& N=Notes.Last();
		TestEqual(TEXT("every channel emits just its amount"),N.Copy,FString(TEXT("8")));
		TestTrue(TEXT("channel hue survives projection input"),N.Ink==FShiftLabel::Tone(E));
		Seen.Add(N.Ink.DWColor());
	};
	Check();
	E.What=EPulse::Core; Check();
	E.What=EPulse::Burst; Check();
	E.Supply=ESupply::Blast; Check(); E.Supply=ESupply::None;
	E.bArc=true; Check(); E.bArc=false;
	E.bDeathBurst=true; Check(); E.bDeathBurst=false;
	E.bVortexTick=true; Check();
	E.bSecondary=true; Check(); E.bVortexTick=false; Check(); E.bSecondary=false;
	E.bBounced=true; Check(); E.bBounced=false;
	E.bPierced=true; Check(); E.bPierced=false;
	for (const EPerkSource KindId:{EPerkSource::Orbit,EPerkSource::Trail,EPerkSource::Thunder,EPerkSource::Drone,EPerkSource::Turret,EPerkSource::Thorns})
	{
		E.PerkSource=KindId;
		Check();
	}
	TestEqual(TEXT("all sources have a separate readout"),Notes.Num(),17);
	TestEqual(TEXT("damage events have distinct channel colors"),Seen.Num(),17);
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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftExpandedMagazine,"PixelShift.Feedback.ExpandedMagazine",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftExpandedMagazine::RunTest(const FString&)
{
	using namespace Shift;
	for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
	{
		FSimulation S;
		S.Start(710008,Device);
		const int32 Id=int32(EPerk::Magazine);
		for (int32 Level=0;Level<=MaxMagazine;++Level)
		{
			if (Level==1) { S.Owned.Add(Id); }
			S.ExtraRanks[Id]=FMath::Max(0,Level-1);
			const int32 Max=Tool(Device).Capacity*(2+Level)/2;
			TestEqual(TEXT("weapon capacity includes the earned rounds"),S.Capacity(),Max);
			for (int32 Fired=0;Fired<=Max;++Fired)
			{
				S.Count()=Max-Fired;
				const int32 Lit=FShiftRig::LitGroups(S);
				TestTrue(TEXT("all lights agree with fractional ammo"),Lit>=0 && Lit<=6 &&
					Lit*Max>=6*S.Count() && (Lit-1)*Max<6*S.Count());
				if (Device!=ETool::Gemini) { continue; }
				for (int32 Lane=0;Lane<2;++Lane)
				{
					const bool Visible=S.Count()>=2 || (S.Count()==1 && Lane==Fired%2);
					TestEqual(TEXT("last coin remains on the actual side"),FShiftRig::CoinReady(S,Lane),Visible);
				}
				if (S.Count()>0)
				{
					const FName Port=Fired%2?TEXT("Gemini_SunR"):TEXT("Gemini_SunL");
					TestEqual(TEXT("shooting pivot follows the lit face"),S.Port(),Port);
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDropPresentation,"PixelShift.Feedback.DropPresentation",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftDropPresentation::RunTest(const FString&)
{
	using namespace Shift;
	FSimulation S;
	S.Start(710008,ETool::Falcon);
	S.State=EState::Fight;
	S.Boxes.Reset();
	S.Input.Hero=FVector(0,0,92);
	S.Owned.Add(int32(EPerk::Magazine));
	const FWeaponCard Card{ETool::Gemini,FVector(120,0,0)};
	S.WeaponCard=Card;
	for (float Yaw:{0.f,90.f,180.f,270.f})
	{
		S.Input.View=Card.Pos+FRotator(0,Yaw,0).Vector()*380.+FVector(0,0,174);
		const auto Frame=FPixelRun::PickupFrame(S,Card);
		const FVector Center=Frame.GetLocation();
		TestTrue(TEXT("display is anchored over the pickup"),FVector::Dist2D(Center,Card.Pos)<.01 &&
			Center.Z>=63 && Center.Z<=71);
		TestTrue(TEXT("the side view remains readable from every direction"),
			FMath::Abs(FVector::DotProduct(Frame.GetRotation().GetAxisX(),(Card.Pos-S.Input.View).GetSafeNormal2D()))<.001);
	}
	TestTrue(TEXT("one pickup changes model, keeps upgrade and fills new magazine"),S.PickWeapon() &&
		S.Current==ETool::Gemini && S.StartingTool==ETool::Falcon && !S.WeaponCard.IsSet() &&
		S.Count()==3 && S.Full() && !S.PickWeapon());
	S.Start(S.Seed,S.StartingTool);
	TestTrue(TEXT("restarting restores the original loadout"),S.Current==ETool::Falcon &&
		S.Full() && !S.Has(EPerk::Magazine) && S.ShieldOrbs.IsEmpty());
	return true;
}

#if !UE_BUILD_SHIPPING
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSandboxLayout,"PixelShift.Feedback.GMPanelLayout",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FShiftSandboxLayout::RunTest(const FString&)
{
	using namespace ShiftGMPanel;
	TestTrue(TEXT("only an explicit standalone development option requests the sandbox"),
		Requested(TEXT("-game -PixelGM -windowed")) && !Requested(TEXT("-game")) && !Requested(TEXT("-PixelGMTest")) &&
		!Requested(TEXT("-PixelGM -PixelPilot")) && !Requested(TEXT("-PixelDesk -PixelGM")) &&
		!Requested(TEXT("-PixelGM -PixelShowcase=2")));
	for (const auto Frame:{FVector2D(1280,720),FVector2D(1600,900),FVector2D(2560,1080),FVector2D(1280,1024),FVector2D(3840,2160)})
	{
		const double Unit=FMath::Min(Frame.X/1600.,Frame.Y/900.);
		const auto Layout=Frame/Unit;
		for (bool Defeat:{false,true})
		{
			TArray<FBox2D> Rectangles;
			Visit(Layout,Defeat,[&](const FControl& Button)
			{
				const auto& B=Button.Box;
				TestTrue(TEXT("control fits screen and remains at least 32px high at 720p"),
					B.Min.X>0 && B.Min.Y>0 && B.Max.X<Layout.X && B.Max.Y<Layout.Y && B.GetSize().Y*Unit>=32.);
				TestFalse(TEXT("no ambiguous menu hits"),Rectangles.ContainsByPredicate(
					[&B](const FBox2D& Existing){return B.Intersect(Existing);}));
				const auto Hit=Pick(Layout,Defeat,(B.GetCenter()*Unit)/Unit);
				TestTrue(TEXT("paint and hit test share coordinates"),Hit.Action==Button.Action && Hit.Index==Button.Index);
				Rectangles.Add(B);
			});
			TestEqual(TEXT("all actions, all ranks and only the intended defeat actions"),Rectangles.Num(),Defeat?3:21+3*CardCount);
			TestTrue(TEXT("an empty corner never issues an action"),Pick(Layout,Defeat,Origin(Layout)).Action==EAction::None);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSandboxToggle,"PixelShift.Feedback.GMPanelToggle",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FShiftSandboxToggle::RunTest(const FString&)
{
	using namespace ShiftGMPanel;
	FSimulation Run;
	bool Open=false;
	const auto Input=[&](const FKey& Key,EInputEvent Event=IE_Pressed)
	{
		return HandleToggle(Run,Key,Event,[&](){ Open=!Open; });
	};
	Run.Start(740711,ETool::Falcon);
	TestFalse(TEXT("campaign assist keeps Tab"),Input(EKeys::Tab));
	Run.State=EState::Choice;
	TestFalse(TEXT("campaign redraw keeps Tab"),Input(EKeys::Tab));
	Run.StartGM(740711,ETool::Falcon);
	TestTrue(TEXT("Tab opens the panel"),Input(EKeys::Tab) && Open);
	for (EInputEvent Event:{IE_Repeat,IE_DoubleClick,IE_Released})
	{
		TestTrue(TEXT("holding or releasing Tab keeps the panel open"),Input(EKeys::Tab,Event) && Open);
	}
	TestTrue(TEXT("next press resumes the range"),Input(EKeys::Tab) && !Open);
	TestTrue(TEXT("no second toggle or assist input on release"),
		Input(EKeys::Tab,IE_Repeat) && Input(EKeys::Tab,IE_Released) && !Open);
	TestTrue(TEXT("F2 no longer toggles GM"),!Input(EKeys::F2) && !Open);
	TestTrue(TEXT("alternate pause keys still work"),Input(EKeys::P) && Open && Input(EKeys::Escape) && !Open);
	Run.State=EState::Defeat;
	Open=true;
	TestTrue(TEXT("Tab cannot dismiss the defeat panel"),Input(EKeys::Tab) && Open);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSandboxActions,"PixelShift.Feedback.GMPanelActions",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FShiftSandboxActions::RunTest(const FString&)
{
	using namespace ShiftGMPanel;
	const FVector2D Layout(1600,900);
	FSimulation Run;
	const auto Click=[&](EAction Action,int32 Index=INDEX_NONE)
	{
		FControl Selected;
		Visit(Layout,Run.State==EState::Defeat,[&](const FControl& Item)
		{
			if (Item.Action==Action && Item.Index==Index) { Selected=Pick(Layout,Run.State==EState::Defeat,Item.Box.GetCenter()); }
		});
		return Apply(Run,Selected);
	};
	Run.Start(740711,ETool::Falcon);
	const int32 Size=Run.Remaining();
	TestTrue(TEXT("GM controls have no effect in a campaign"),!Click(EAction::Add,5) && !Click(EAction::Clear) &&
		!Click(EAction::Spawn,0) && !Click(EAction::Infinite) && Run.Remaining()==Size && Run.Owned.IsEmpty());
	Run.StartGM(740711,ETool::Falcon);
	TestTrue(TEXT("empty range without a first wave"),Run.Remaining()==0 && Run.Playing());
	for (int32 Id=0;Id<CardCount;++Id)
	{
		TestTrue(TEXT("rank button grants one copy"),Click(EAction::Add,Id) && Run.Rank(EPerk(Id))==1);
		TestEqual(TEXT("one-offs cannot stack"),Click(EAction::Add,Id),Stackable(Id));
		TestTrue(TEXT("rank decrement does not cross zero"),Click(EAction::Subtract,Id) &&
			Run.Rank(EPerk(Id))==int32(Stackable(Id)));
		TestTrue(TEXT("remove clears all remaining ranks"),Click(EAction::Add,Id) && Click(EAction::Remove,Id) &&
			!Run.Has(EPerk(Id)) && !Click(EAction::Subtract,Id) && !Click(EAction::Remove,Id));
	}
	for (int32 ToolIndex:{1,2,0})
	{
		TestTrue(TEXT("select another gun, fill that gun, current button inactive"),
			Click(EAction::Equip,ToolIndex) && int32(Run.Current)==ToolIndex && Run.Full() && !Click(EAction::Equip,ToolIndex));
	}
	TestTrue(TEXT("switches and build"),Click(EAction::Freeze) && Click(EAction::Infinite) &&
		Click(EAction::Add,int32(EPerk::Drone)) && Click(EAction::Add,int32(EPerk::SummonPower)));
	Run.GM.Damage=230.; Run.GM.Seconds=2.;
	for (int32 Index=0;Index<int32(UE_ARRAY_COUNT(Enemies));++Index)
	{
		const auto& Enemy=Enemies[Index];
		if (!TestTrue(TEXT("each enemy can be placed from the panel"),Click(EAction::Spawn,Index))) { return false; }
		const auto& P=Run.Mobs.Last();
		TestTrue(TEXT("correct form at gameplay crosshair"),P.Type==Enemy.Type && P.BossForm==Enemy.Form &&
			FString(P.DisplayName())==Enemy.Title() && P.Pos.X>Run.Input.Hero.X);
		TestTrue(TEXT("clear preserves damage and knobs"),Click(EAction::Clear) && Run.Mobs.IsEmpty() &&
			Run.GM.DPS()==115. && Run.GM.bFrozen && Run.GM.bInfinite);
	}
	Run.HP=0; Run.State=EState::Defeat;
	TestTrue(TEXT("revive keeps build and stats"),Click(EAction::Revive) && Run.State==EState::Fight && Run.HP==Run.MaxHP &&
		Run.DroneCount()==1 && Run.SummonScale()==1.25f && Run.GM.Damage==230.);
	TestTrue(TEXT("meter reset leaves switches alone"),Click(EAction::ResetMeter) && Run.GM.Seconds==0. &&
		Run.GM.Damage==0. && Run.GM.DPS()==0. && Run.GM.bInfinite && Run.GM.bFrozen);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftSandboxFootprints,"PixelShift.Feedback.GMFootprints",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FShiftSandboxFootprints::RunTest(const FString&)
{
	using namespace Shift;
	FSimulation Run;
	Run.StartGM(740711,ETool::Tide);
	Run.Boxes.Reset();
	TMap<int32,int32> Live;
	int32 Created=0,Removed=0;
	const auto Refresh=[&]()
	{
		FPixelRun::ReconcileFootprints(Run,Live,[&](const FParcel& P){ ++Created; return P.Id; },[&](int32){ ++Removed; });
	};
	for (auto Form:{EBossForm::Sorter,EBossForm::Press,EBossForm::Overlord})
	{
		if (!TestTrue(TEXT("place each of three bosses"),Run.GMSpawn(EKind::Boss,Form))) { return false; }
		Refresh();
	}
	Refresh();
	TestTrue(TEXT("one collider per boss"),Live.Num()==3 && Created==3 && Removed==0);
	const int32 Middle=Run.Mobs[1].Id;
	Run.Mobs[1].HP=0;
	Run.Mobs.Swap(0,2);
	Refresh();
	TestTrue(TEXT("only the defeated boss loses its collider"),Created==3 && Removed==1 && Live.Num()==2 && !Live.Contains(Middle));
	Run.GMClear();
	Refresh();
	TestTrue(TEXT("clear leaves no invisible blockers"),Live.IsEmpty() && Removed==3);
	return true;
}
#endif
#endif
