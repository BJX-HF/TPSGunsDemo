#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftSplitTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// Integrate yaw with respect to distance, keeping the vertical velocity constant.
	// The straight tail starts at the end of the arc, not back on the aim axis.
	static FVector Displacement(const FVector& Axis,double Yaw,double Distance)
	{
		if (Yaw==0.) { return Axis*Distance; }
		const double Angle=FMath::DegreesToRadians(Yaw);
		const double Curve=FMath::Min(400.,Distance);
		const double Remaining=Angle*(1.-Curve/400.);
		const double Radius=400./Angle;
		const FVector Horizontal(Axis.X,Axis.Y,0);
		const FVector Right(-Axis.Y,Axis.X,0);
		return Horizontal*(Radius*(FMath::Sin(Angle)-FMath::Sin(Remaining))+Distance-Curve)
			+Right*(Radius*(FMath::Cos(Remaining)-FMath::Cos(Angle)))
			+FVector(0,0,Axis.Z*Distance);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCurvedSplit,"PixelShift.Direct.CurvedSplit",Flags)
	bool FCurvedSplit::RunTest(const FString&)
	{
		// Primary first, then the side slots in launch order.
		constexpr double Even[]={-7,7,21,-21,28,-28,35,-35,42,-42};
		constexpr double Odd[]={0,14,-14,21,-21,28,-28,35,-35,42,-42};
		const FVector Origin(42,-17,125);
		const FVector Axis=FRotator(17,31,0).Vector();
		for (ETool Device : {ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (int32 Level=1;Level<=10;++Level)
		{
			FSimulation S;
			S.Start(743,Device);
			S.bDisableSupplies=true;
			S.Pending.Reset();
			S.Boxes.Reset();
			S.Mobs.Reset();
			// Keep the encounter open outside the entire fan.
			FParcel& Dummy=S.Mobs.AddDefaulted_GetRef();
			Dummy.Id=++S.NextId;
			Dummy.Pos=FVector(-900,-700,0);
			Dummy.Type=EKind::Whale;
			Dummy.HP=Dummy.MaxHP=1000;
			Dummy.Action(EAct::Rest,10);
			S.Owned={int32(EPerk::SplitShot)};
			S.ExtraRanks[int32(EPerk::SplitShot)]=Level-1;
			FInput Controls;
			Controls.Hero=FVector(0,0,92);
			Controls.Origin=Origin;
			Controls.View=Origin-Axis*120.;
			Controls.Ray=Axis;
			Controls.bFire=true;
			const double Speed=Device==ETool::Falcon?16500.:Device==ETool::Gemini?3400.:1800.;
			double Previous=0.;
			for (double Distance : {6.,200.,387.,413.,620.,960.})
			{
				// Cross 400 cm inside a step. Tick clamps long frames to 150 ms.
				while (Previous<Distance)
				{
					const double Next=FMath::Min(Distance,Previous+Speed*.10);
					S.Tick(float((Next-Previous)/Speed),Controls);
					Controls.bFire=false;
					Controls.Ray=FVector::RightVector;
					Controls.View+=FVector(0,20,10);
					Previous=Next;
				}
				if (!TestEqual(TEXT("One complete fan remains in flight"),S.Flights.Num(),Level+1)) { break; }
				for (int32 Slot=INDEX_NONE;Slot<Level;++Slot)
				{
					const FFlight* Shot=S.Flights.FindByPredicate([Slot](const FFlight& F){ return F.SplitSlot==Slot; });
					if (!TestNotNull(TEXT("Each fan slot has a flight"),Shot)) { continue; }
					const FString Context=FString::Printf(TEXT("tool %d level %d slot %d at %.0f cm "),int32(Device),Level,Slot,Distance);
					const double Yaw=(Level%2?Even:Odd)[Slot+1];
					const FVector Launch=Axis.RotateAngleAxis(Yaw,FVector::UpVector);
					const FVector Tangent=Axis.RotateAngleAxis(Yaw*FMath::Max(0.,1.-Distance/400.),FVector::UpVector);
					TestTrue(Context+TEXT("correct primary or side"),Shot->bSecondary==(Slot!=INDEX_NONE));
					TestTrue(Context+TEXT("symmetric initial direction"),Shot->LaunchAxis.Equals(Launch,.00001));
					TestEqual(Context+TEXT("original speed"),Shot->Velocity.Size(),Speed,.05);
					TestTrue(Context+TEXT("tangent retains pitch and levels off"),Shot->Velocity.GetSafeNormal().Equals(Tangent,.0001));
					TestTrue(Context+TEXT("arc position and parallel offset"),Shot->Pos.Equals(Origin+Displacement(Axis,Yaw,Distance),.25));
				}
			}
			TestEqual(TEXT("Moving camera did not fire again"),S.Stats.Fired[int32(Device)],1);
		}
		return true;
	}
}
#endif
