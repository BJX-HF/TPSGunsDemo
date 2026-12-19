#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftArcContactTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Life=3000.f;

	static void Lane(FSimulation& S,ETool Device,int32 Rank,double X,double Y)
	{
		S.Start(31867,Device);
		S.Pending.Reset();
		S.Mobs.Reset();
		S.Boxes.Reset();
		S.bDisableSupplies=true;
		S.Input.Hero=FVector(-60,0,92);
		S.Input.View=FVector(-120,0,96);
		S.Input.Origin=FVector(0,0,96);
		S.Input.Ray=FVector::ForwardVector;
		S.Owned={int32(EPerk::SplitShot)};
		S.ExtraRanks[int32(EPerk::SplitShot)]=Rank-1;
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=EKind::Whale;
		P.Pos=FVector(X,Y,0);
		P.HP=P.MaxHP=Life;
		P.Yaw=0;
		P.Ready=20;
		P.Action(EAct::Rest,20);
	}

	static void Advance(FSimulation& S,int32 Frames)
	{
		FInput Input=S.Input;
		Input.bFire=false;
		for (int32 I=0;I<Frames;++I) { S.Tick(MaxStepSeconds,Input); }
	}

	static int32 Fire(FSimulation& S,int32 Slot)
	{
		FInput Input=S.Input;
		Input.bFire=true;
		S.Tick(MaxStepSeconds,Input);
		const FFlight* Fired=S.Flights.FindByPredicate([Slot](const FFlight& F)
		{
			return F.PlayerCast() && F.SplitSlot==Slot;
		});
		return Fired?Fired->Id:INDEX_NONE;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArcOuterContact,"PixelShift.Direct.ArcOuterContact",Flags)
	bool FArcOuterContact::RunTest(const FString&)
	{
		// Turning from 42 degrees to zero in 400 cm leaves y=140.16 cm.
		// At 35 degrees y=118.42 cm. Put the body just inside only the outer rim.
		for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (int32 Sign:{-1,1})
		{
			const int32 Slot=Sign>0?8:9;
			const double Offset=Device==ETool::Falcon?217.:Device==ETool::Gemini?250.:271.;
			const FString Label=FString::Printf(TEXT("%s slot %d"),Tool(Device).Name,Slot);
			FSimulation S;
			Lane(S,Device,10,770,Sign*Offset);
			if (Device==ETool::Tide) { TestTrue(*(Label+TEXT(" curved rim predicted")),S.CanSweep(S.Mobs[0])); }
			const int32 Id=Fire(S,Slot);
			if (!TestTrue(*(Label+TEXT(" outer launch")),Id!=INDEX_NONE)) { return false; }
			Advance(S,78);
			TestTrue(*(Label+TEXT(" parallel section hits with side damage")),S.Mobs[0].HP<Life &&
				S.Events.ContainsByPredicate([Id,Device](const FFeedback& E)
				{
					return E.What==EPulse::Hit && E.bSecondary && E.FlightId==Id &&
						FMath::IsNearlyEqual(E.Amount,Tool(Device).Base*SplitDamageScale,.01f);
				}));
			FSimulation Old;
			Lane(Old,Device,10,770,Sign*770.*FMath::Tan(FMath::DegreesToRadians(42.)));
			if (Device==ETool::Tide) { TestFalse(*(Label+TEXT(" no straight-ray prediction")),Old.CanSweep(Old.Mobs[0])); }
			Fire(Old,Slot);
			Advance(Old,90);
			TestTrue(*(Label+TEXT(" old straight ray misses")),Old.Mobs[0].HP==Life && Old.Stats.Damage==0.f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArcCoverContact,"PixelShift.Direct.ArcCoverContact",Flags)
	bool FArcCoverContact::RunTest(const FString&)
	{
		// At x=300 cm the curved 42-degree flight crosses y=136.26 cm.
		// Neither the original tangent (270 cm) nor the final parallel line
		// projected back to the muzzle as a straight chord (115 cm) describes this bend.
		for (ETool Device:{ETool::Falcon,ETool::Gemini,ETool::Tide})
		for (int32 Sign:{-1,1})
		for (bool bCrate:{false,true})
		{
			const FString Label=FString::Printf(TEXT("%s sign %d crate %d"),Tool(Device).Name,Sign,int32(bCrate));
			FSimulation S;
			const double Offset=Device==ETool::Falcon?217.:Device==ETool::Gemini?250.:271.;
			Lane(S,Device,10,770,Sign*Offset);
			S.Boxes.Add({FVector(300,Sign*136,96),FVector(8,10,96),bCrate?1000.f:-1.f});
			if (Device==ETool::Tide) { TestFalse(*(Label+TEXT(" bend is blocked")),S.CanSweep(S.Mobs[0])); }
			const int32 Id=Fire(S,Sign>0?8:9);
			if (!TestTrue(*(Label+TEXT(" fired before cover")),Id!=INDEX_NONE)) { return false; }
			Advance(S,90);
			TestTrue(*(Label+TEXT(" no contact beyond cover")),S.Mobs[0].HP==Life && S.Stats.Damage==0.f);
			if (bCrate)
			{
				TestTrue(*(Label+TEXT(" the outer flight itself struck the seal")),S.Boxes[0].Health<1000.f &&
					S.Events.ContainsByPredicate([Id](const FFeedback& E)
					{
						return E.What==EPulse::BoxHit && E.FlightId==Id && E.bSecondary;
					}));
			}
			const FFlight* Remaining=S.Flights.FindByPredicate([Id](const FFlight& F){ return F.Id==Id; });
			TestTrue(*(Label+TEXT(" projectile stopped on the near face")),Device==ETool::Tide?
				(Remaining && Remaining->bStationary && Remaining->Pos.X<292.):!Remaining);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArcSealPrediction,"PixelShift.Direct.ArcSealPrediction",Flags)
	bool FArcSealPrediction::RunTest(const FString&)
	{
		// The inner pair passes y=21 cm near x=250 and stays at 24.4 cm past the bend.
		// A narrow seal lies in the gap. A 26 cm half-width catches both winds.
		for (int32 X:{250,750})
		for (int32 HalfWidth:{15,26})
		{
			FSimulation S;
			Lane(S,ETool::Tide,1,1400,900);
			S.Boxes.Add({FVector(X,0,96),FVector(6,HalfWidth,96),500.f});
			const FPick Pick=S.Aim();
			if (!TestEqual(TEXT("the reticle sees the seal"),Pick.Box,0)) { return false; }
			const bool bInside=HalfWidth==26;
			TestEqual(TEXT("the hint resolves both curved paths around the reticle"),S.CanReachBox(Pick),bInside);
			Fire(S,INDEX_NONE);
			Advance(S,84);
			const float Expected=bInside?Tool(ETool::Tide).Base*(1.f+SplitDamageScale):0.f;
			TestEqual(TEXT("the primary and side either both reach the seal or both pass it"),
				500.f-S.Boxes[0].Health,Expected,.01f);
		}
		return true;
	}
}
#endif
