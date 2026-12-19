#include "ShiftRules.h"
#include "ShiftCoin.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftCargoTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Life=5000.f;
	constexpr ETool Devices[]={ETool::Falcon,ETool::Gemini,ETool::Tide};

	static void Lane(FSimulation& S,ETool Device,int32 Level)
	{
		S.Start(91375,Device);
		S.bDisableSupplies=true;
		S.Mobs.Reset();
		S.Pending.Reset();
		S.Boxes.Reset();
		S.Input.Hero=FVector(-60,0,92);
		S.Input.Origin=FVector(0,0,96);
		S.Input.View=FVector(-120,0,96);
		S.Input.Ray=FVector::ForwardVector;
		if (Level>0)
		{
			S.Owned.Add(int32(EPerk::HeavyShot));
			S.ExtraRanks[int32(EPerk::HeavyShot)]=Level-1;
		}
	}

	static void Target(FSimulation& S,double X,double Y)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=EKind::Whale;
		P.Pos=FVector(X,Y,0);
		P.Yaw=0;
		P.HP=P.MaxHP=Life;
		P.Action(EAct::Rest,100);
	}

	static void Shoot(FSimulation& S,int32 Frames)
	{
		FInput Input=S.Input;
		for (int32 I=0;I<Frames;++I)
		{
			Input.bFire=I==0;
			S.Tick(MaxStepSeconds,Input);
		}
	}

	static double WallRadius(ETool Device)
	{
		return Device==ETool::Gemini?54.4:Device==ETool::Falcon?1.:0.;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCargoPassage,"PixelShift.Direct.CargoPassage",Flags)
	bool FCargoPassage::RunTest(const FString&)
	{
		TestEqual(TEXT("coin blooms from its natural launch radius"),CoinMotion::BaseRadius*CoinMotion::Scale(0),13.6f,.001f);
		TestEqual(TEXT("coin keeps its fully open cargo radius"),CoinMotion::BaseRadius*CoinMotion::Scale(200),54.4f,.001f);
		for (const ETool Device:Devices)
		for (const bool Cut:{false,true})
		for (const bool Split:{false,true})
		{
			FSimulation Plain,Large;
			const int32 Frames=Device==ETool::Falcon?7:Device==ETool::Gemini?34:65;
			// The outer 14-degree curve levels off at y=48.63. Start the cabinet
			// beyond the turn and leave just two centimetres past the natural rim.
			const double Rim=WallRadius(Device);
			const double Gap=(Split?48.63+.62*Rim:Rim)+2.;
			for (FSimulation* S:{&Plain,&Large})
			{
				Lane(*S,Device,S==&Plain?0:MaxHeavy);
				if (Split)
				{
					S->Owned.Add(int32(EPerk::SplitShot));
					S->ExtraRanks[int32(EPerk::SplitShot)]=1;
				}
				Target(*S,-1400,-1470);
				S->Boxes.Add({FVector(620,Gap+80,96),FVector(130,80,96),-1.f,Cut});
				Shoot(*S,Frames);
			}
			const FString Label=FString::Printf(TEXT("%s cut %d split %d"),Tool(Device).Name,int32(Cut),int32(Split));
			const int32 Expected=Split?3:1;
			if (!TestTrue(*(Label+TEXT(" all shots clear the side")),Plain.Flights.Num()==Expected && Large.Flights.Num()==Expected))
			{ return false; }
			for (int32 I=0;I<Expected;++I)
			{
				const FFlight& A=Plain.Flights[I];
				const FFlight& B=Large.Flights[I];
				TestTrue(*(Label+TEXT(" size does not change the path past cargo")),A.Pos.X>750. &&
					A.Pos.Equals(B.Pos,.01) && A.Velocity.Equals(B.Velocity,.01) && A.SizeScale==1.f && B.SizeScale==11.f);
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCargoFront,"PixelShift.Direct.CargoFront",Flags)
	bool FCargoFront::RunTest(const FString&)
	{
		for (const ETool Device:Devices)
		for (const bool Cut:{false,true})
		for (const int32 Level:{0,1,MaxHeavy})
		{
			FSimulation S;
			Lane(S,Device,Level);
			Target(S,870,0);
			S.Boxes.Add({FVector(580,0,96),FVector(50,260,96),-1.f,Cut});
			S.Boxes.Add({FVector(720,70,43),FVector(48,48,43),1.f,false,ESupply::Blast});
			const FString Label=FString::Printf(TEXT("%s rank %d cut %d"),Tool(Device).Name,Level,int32(Cut));
			if (Device==ETool::Tide) { TestFalse(*(Label+TEXT(" no sweep through cargo")),S.CanSweep(S.Mobs[0])); }
			Shoot(S,100);
			TestTrue(*(Label+TEXT(" no direct, area, or tick damage behind cover")),S.Mobs[0].HP==Life && S.Stats.Damage==0.f);
			TestTrue(*(Label+TEXT(" the oversized rim cannot open a hidden supply")),S.Boxes[1].Sealed() && !S.Stats.SupplyTaken);
			const double Contact=530.-WallRadius(Device);
			const float Speed=Device==ETool::Falcon?ShotSpeed:Device==ETool::Gemini?CoinSpeed:VortexSpeed;
			const float Due=FMath::CeilToInt(Contact/(Speed*MaxStepSeconds))*MaxStepSeconds;
			if (Device==ETool::Tide)
			{
				if (!TestTrue(*(Label+TEXT(" the eye rests just before the near face")),S.Flights.Num()==1 &&
					S.Flights[0].bStationary && S.Flights[0].Pos.Equals(FVector(529,0,96),.02))) { return false; }
				TestEqual(*(Label+TEXT(" same braking frame")),S.Age-S.Flights[0].StationaryTime,Due,.0001f);
				continue;
			}
			TestTrue(*(Label+TEXT(" solid cargo ends the flight")),S.Flights.IsEmpty());
			const FFeedback* Hit=S.Events.FindByPredicate([](const FFeedback& E){ return E.What==EPulse::Miss; });
			if (!TestNotNull(*(Label+TEXT(" records the contact")),Hit)) { return false; }
			TestTrue(*(Label+TEXT(" same natural contact point")),Hit->Pos.Equals(FVector(Contact,0,96),.02));
			TestEqual(*(Label+TEXT(" same contact frame")),Hit->EffectTime,Due,.0001f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCargoRim,"PixelShift.Direct.CargoRim",Flags)
	bool FCargoRim::RunTest(const FString&)
	{
		for (const ETool Device:Devices)
		for (const bool Cut:{false,true})
		for (const int32 Level:{0,MaxHeavy})
		{
			FSimulation S;
			Lane(S,Device,Level);
			// Neither body overlaps the line or the thin partition. Both are at
			// the same distance from the shot, but only the negative side is open.
			const double Offset=Device==ETool::Falcon?97.:Device==ETool::Gemini?165.:225.;
			const double Gap=WallRadius(Device)+2.;
			S.Boxes.Add({FVector(800,Gap+2,96),FVector(850,2,96),-1.f,Cut});
			Target(S,900,Offset);
			Target(S,900,-Offset);
			const FString Label=FString::Printf(TEXT("%s rank %d cut %d"),Tool(Device).Name,Level,int32(Cut));
			if (Device==ETool::Tide)
			{
				TestFalse(*(Label+TEXT(" no reach on the hidden side")),S.CanSweep(S.Mobs[0]));
				TestEqual(*(Label+TEXT(" predicted reach on the open side")),S.CanSweep(S.Mobs[1]),Level>0);
			}
			Shoot(S,100);
			TestTrue(*(Label+TEXT(" neither the rim nor a splash crosses the wall")),S.Mobs[0].HP==Life &&
				S.Mobs[0].Pos.Equals(FVector(900,Offset,0),.01));
			TestEqual(*(Label+TEXT(" the exposed target is inside only the enlarged rim")),S.Mobs[1].HP<Life,Level>0);
			if (Level)
			{
				const int32 Id=S.Mobs[1].Id;
				TestTrue(*(Label+TEXT(" the visible rim makes direct contact")),S.Events.ContainsByPredicate([Id,Device](const FFeedback& E)
				{
					return E.What==EPulse::Hit && E.Who==Id && E.Device==Device && E.Amount==Tool(Device).Base;
				}));
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCargoLinks,"PixelShift.Direct.CargoLinks",Flags)
	bool FCargoLinks::RunTest(const FString&)
	{
		for (const ETool Device:Devices)
		for (const EPerk Link:{EPerk::Pierce,EPerk::Bounce})
		for (const bool Blocked:{false,true})
		{
			FSimulation S;
			Lane(S,Device,2);
			S.Owned.Add(int32(Link));
			Target(S,600,0);
			Target(S,1060,0);
			// A narrow strip of cargo beside the link has no overlap with either
			// target. A second, transverse wall closes the route in the control.
			S.Boxes.Add({FVector(830,WallRadius(Device)+52,96),FVector(75,50,96),-1.f,true});
			if (Blocked) { S.Boxes.Add({FVector(830,0,96),FVector(30,240,96),-1.f,true}); }
			Shoot(S,120);
			const FString Label=FString::Printf(TEXT("%s link %d blocked %d"),Tool(Device).Name,int32(Link),int32(Blocked));
			TestTrue(*(Label+TEXT(" initial hit reaches the exposed target")),S.Mobs[0].HP<Life);
			TestEqual(*(Label+TEXT(" only a transverse wall blocks the linked contact")),
				Link==EPerk::Pierce?S.Stats.PierceHits:S.Stats.BounceHits,Blocked?0:1);
			TestEqual(*(Label+TEXT(" second target respects cover for direct and area damage")),S.Mobs[1].HP<Life,!Blocked);
		}
		return true;
	}
}
#endif
