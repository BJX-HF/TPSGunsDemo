#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftSightTests
{
	using namespace Shift;

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCutaway,"PixelShift.Automation.CameraCutaway",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
	bool FShiftCutaway::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(740711,ETool::Tide);
		S.Boxes.Reset();
		// Stationary shoulder camera from the first dock, 1280 x 720.
		const FVector Ground(-1260,0,0);
		S.Input.Hero=Ground+FVector(0,0,92.15);
		S.Input.View=FVector(-1545.856,65.5,180.982);
		S.Input.Origin=Ground+FVector(85,30,134);
		S.Input.Ray=FRotator(-3.7,-1.1,0).Vector();
		FParcel Runner;
		Runner.Type=EKind::Runner;
		Runner.Id=1;
		Runner.Action(EAct::Rest,3);
		Runner.Pos=Ground+FVector(-246,57,0);
		TestTrue(TEXT("ears cover the shoulder even when the eye is low"),S.BetweenHeroAndCamera(Runner));
		Runner.Pos=Ground+FVector(23,0,0);
		TestTrue(TEXT("landing still overlaps the player"),S.BetweenHeroAndCamera(Runner));
		Runner.Hop=67;
		TestTrue(TEXT("overlap at the peak of a hop"),S.BetweenHeroAndCamera(Runner));
		Runner.Pos=Ground+FVector(-110,0,260);
		TestFalse(TEXT("the silhouette clears the camera overhead"),S.BetweenHeroAndCamera(Runner));
		Runner.Pos=Ground+FVector(120,0,0);
		TestFalse(TEXT("a close runner in front is still visible"),S.BetweenHeroAndCamera(Runner));

		FParcel Crab;
		Crab.Type=EKind::Crab;
		Crab.Pos=Ground+FVector(-151,190,0);
		TestTrue(TEXT("near claw covers the shoulder"),S.BetweenHeroAndCamera(Crab));
		Crab.Yaw=90;
		TestFalse(TEXT("the claw clears the shoulder when the crab turns"),S.BetweenHeroAndCamera(Crab));
		Crab.Yaw=180;
		Crab.Pos.Y=340;
		TestFalse(TEXT("lateral contact clear of both sightlines"),S.BetweenHeroAndCamera(Crab));
		Crab.Pos=Ground+FVector(-600,0,0);
		TestFalse(TEXT("a distant contact behind the lens stays out of the cutaway"),S.BetweenHeroAndCamera(Crab));

		FParcel Front;
		Front.Id=2;
		Front.Type=EKind::Whale;
		Front.MaxHP=Front.HP=Kind(Front.Type).Life;
		Front.Pos=Ground+FVector(590,0,0);
		Front.Action(EAct::Rest,3);
		Runner.Pos=Ground+FVector(-152,54,0);
		S.Mobs={Runner,Front};
		S.Input.Ray=(Front.Center()-S.Input.View).GetSafeNormal();
		TestEqual(TEXT("camera pick reaches the visible parcel"),S.Aim().Mob,1);
		TestTrue(TEXT("forward contact remains available"),S.CanSweep(S.Mobs[1]));
		FSimulation Shot=S;
		FInput Controls=Shot.Input;
		Controls.bFire=true;
		Shot.Tick(1.f/120.f,Controls);
		Controls.bFire=false;
		for (int32 I=0;I<84 && Shot.Stats.VortexHits==0;++I) { Shot.Tick(1.f/120.f,Controls); }
		TestTrue(TEXT("the forward vortex hits only the visible target"),Shot.Stats.VortexHits==1 && Shot.Mobs.Num()==2 &&
			Shot.Mobs[0].HP==Runner.HP && Shot.Mobs[1].HP<Front.HP);
		FSimulation Fragile=S;
		Fragile.Mobs[1].HP=1;
		Controls.bFire=true;
		Fragile.Tick(1.f/120.f,Controls);
		Controls.bFire=false;
		for (int32 I=0;I<84 && !Fragile.Stats.Kills;++I) { Fragile.Tick(1.f/120.f,Controls); }
		TestTrue(TEXT("a defeated target leaves the obscuring runner unharmed"),
			Fragile.Stats.Kills==1 && Fragile.Mobs.Num()==1 && Fragile.Mobs[0].Id==Runner.Id &&
			Fragile.Mobs[0].HP==Runner.HP);

		// No immunity or deletion for an attacking parcel which crosses the lens.
		Runner.Origin=Ground+FVector(120,0,0);
		Runner.Target=Ground-FVector(23,0,0);
		Runner.Pos=(Runner.Origin+Runner.Target)*.5;
		Runner.Action(EAct::Lunge,.32f);
		Runner.Timer=.16f;
		S.Mobs={Runner};
		S.Tick(1.f/60,S.Input);
		TestTrue(TEXT("the lunge is hidden but remains active"),S.Mobs.Num()==1 &&
			S.BetweenHeroAndCamera(S.Mobs[0]) && S.Mobs[0].Act==EAct::Lunge);
		TestEqual(TEXT("contact damage remains live"),S.HP,105.f);
		TestEqual(TEXT("one contact only"),S.Stats.Hurt,1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftKioskSight,"PixelShift.Automation.KioskSight",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
	bool FShiftKioskSight::RunTest(const FString&)
	{
		FSimulation S;
		S.Start(740711,ETool::Falcon);
		S.Enter(CampaignRooms-1);
		if (!TestNotNull(TEXT("final station has a kiosk"),S.Boss())) { return false; }
		const FParcel& Station=*S.Boss();
		const FVector Centre=Station.Pos;
		// Fallback for a stale camera pose beneath the red skirt. The
		// kiosk centre is still ahead by more than the runner threshold.
		S.Input.Hero=Centre+FVector(-84,0,92);
		S.Input.Origin=Centre+FVector(0,24,147);
		S.Input.View=Centre+FVector(-138,33,39);
		S.Input.Ray=(Station.Core()-S.Input.View).GetSafeNormal();
		TestTrue(TEXT("underbody removed even when its centre is ahead"),S.BetweenHeroAndCamera(Station));

		// 205 for the central body, 20 for motion, 40 for the Lyra capsule.
		// The shoulders still see the facing kiosk at the contact distance.
		const float Stop=Kind(Station.Type).Radius+20.f+40.f;
		S.Input.Hero=Centre+FVector(-Stop,0,92);
		S.Input.Origin=S.Input.Hero+FVector(66,19,53);
		S.Input.View=S.Input.Hero+FVector(-230,60,-43);
		S.Input.Ray=(Station.Core()-S.Input.View).GetSafeNormal();
		TestFalse(TEXT("holding forward cannot mask the kiosk at the stop"),S.BetweenHeroAndCamera(Station));
		TestEqual(TEXT("the front remains selectable"),S.Aim().Mob,0);
		S.Input.View=S.Input.Hero+FVector(284,-60,88);
		S.Input.Origin=S.Input.Hero+FVector(-74,-20,33);
		S.Input.Ray=-FVector::ForwardVector;
		TestTrue(TEXT("turning away clears the camera inside the skirt"),S.BetweenHeroAndCamera(Station));
		TestEqual(TEXT("hidden kiosk does not intercept the camera pick"),S.Aim().Mob,INDEX_NONE);
		for (int32 Index=0;Index<24;++Index)
		{
			const FVector Outward=FRotator(0,Index*15,0).Vector();
			TestTrue(TEXT("tangent path fits outside the kiosk"),
				S.Passable(Centre+Outward*(Stop+5.f),40,S.Boxes));
		}
		return true;
	}
}
#endif
