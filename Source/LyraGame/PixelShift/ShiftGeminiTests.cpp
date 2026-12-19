#include "ShiftRules.h"
#include "ShiftCoin.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftGeminiTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float Health=1000.f;

	static FSimulation Lane(int32 Level,double Y=0.)
	{
		FSimulation S;
		S.Start(521,ETool::Gemini);
		S.bDisableSupplies=true;
		S.Pending.Reset();
		S.Boxes.Reset();
		S.Mobs.Reset();
		S.Events.Reset();
		S.Input.Hero=FVector(-60,Y,92);
		S.Input.View=FVector(-120,Y,96);
		S.Input.Origin=FVector(0,Y,96);
		S.Input.Ray=FVector::ForwardVector;
		if (Level>0)
		{
			S.Owned.Add(int32(EPerk::HeavyShot));
			S.ExtraRanks[int32(EPerk::HeavyShot)]=Level-1;
		}
		return S;
	}

	static void Target(FSimulation& S,double X,double Y)
	{
		FParcel& P=S.Mobs.AddDefaulted_GetRef();
		P.Id=++S.NextId;
		P.Type=EKind::Whale;
		P.Pos=FVector(X,Y,0);
		P.Yaw=0;
		P.HP=P.MaxHP=Health;
		P.Action(EAct::Rest,10);
	}

	static void Advance(FSimulation& S,int32 Steps,bool bShoot=false)
	{
		FInput Controls=S.Input;
		for (int32 I=0;I<Steps;++I)
		{
			Controls.bFire=bShoot && I==0;
			S.Tick(MaxStepSeconds,Controls);
		}
	}

	static const FFeedback* OnlyLanding(const FSimulation& S)
	{
		const FFeedback* Land=nullptr;
		for (const FFeedback& E:S.Events)
		{
			if (E.What!=EPulse::Land) { continue; }
			if (Land || E.Device!=ETool::Gemini || E.bSecondary) { return nullptr; }
			Land=&E;
		}
		return Land;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeminiRadius,"PixelShift.Direct.GeminiRadius",Flags)
	bool FGeminiRadius::RunTest(const FString&)
	{
		for (int32 Level=0;Level<=20;++Level)
		{
			const FString Label=FString::Printf(TEXT("Gemini level %d "),Level);
			const float Scale=1.f+.5f*Level;
			const float Radius=260.f*Scale;
			constexpr double Y=-1400.;
			FSimulation S=Lane(Level,Y);
			TestEqual(Label+TEXT("launch size"),S.ProjectileScale(),Scale);
			TestEqual(Label+TEXT("radius in centimeters"),GeminiSplashRadius(Scale),Radius);
			Target(S,1400,Y);
			// At this range the coin is fully open. Place two non-overlapping
			// targets one centimeter either side of the actual impact sphere.
			const double X=1400.-Kind(EKind::Whale).Radius-CoinMotion::BaseRadius*CoinMotion::MaxScale*Scale;
			Target(S,X-100,Y+FMath::Sqrt(FMath::Square(Radius-1.)-10000.));
			Target(S,X+100,Y+FMath::Sqrt(FMath::Square(Radius+1.)-10000.));
			Advance(S,1,true);
			if (!TestEqual(Label+TEXT("single airborne coin"),S.Flights.Num(),1)) { continue; }
			const int32 Id=S.Flights[0].Id;
			TestEqual(Label+TEXT("shot stores its original scale"),S.Flights[0].SizeScale,Scale);
			Advance(S,60);
			const FFeedback* Land=OnlyLanding(S);
			TestTrue(Label+TEXT("only one landing at the true contact with matching radius"),Land &&
				Land->FlightId==Id && Land->Pos.Equals(FVector(X,Y,96),.05) && Land->Amount==Radius);
			TestEqual(Label+TEXT("primary excluded from splash"),S.Mobs[0].HP,Health-125.f,.01f);
			TestEqual(Label+TEXT("inside takes fixed splash"),S.Mobs[1].HP,Health-38.f,.01f);
			TestEqual(Label+TEXT("outside untouched"),S.Mobs[2].HP,Health);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeminiSnapshot,"PixelShift.Direct.GeminiSplashSnapshot",Flags)
	bool FGeminiSnapshot::RunTest(const FString&)
	{
		FSimulation S=Lane(4);
		S.Owned.Add(int32(EPerk::SeekingShot));
		Target(S,1000,200);
		Target(S,750,660);
		Target(S,750,-500);
		S.Boxes.Add({FVector(750,-340,125),FVector(220,25,125),-1.f});
		TestEqual(TEXT("Off-axis target requires steering"),S.Aim().Mob,INDEX_NONE);
		Advance(S,1,true);
		if (!TestTrue(TEXT("Guided coin launched at triple size"),S.Flights.Num()==1 &&
			S.Flights[0].bTurned && S.Flights[0].SizeScale==3.f)) { return false; }
		const int32 Id=S.Flights[0].Id;
		S.WeaponCard=FWeaponCard{ETool::Tide,FVector::ZeroVector};
		TestTrue(TEXT("Weapon pickup leaves the original throw in flight"),S.PickWeapon() && S.Current==ETool::Tide);
		// Both weapons share the same multiplier. Vary the live rank after pickup
		// so a radius recomputed from the current loadout would miss the witness.
		S.ExtraRanks[int32(EPerk::HeavyShot)]=0;
		TestEqual(TEXT("Current projectile scale now differs"),S.ProjectileScale(),1.5f);
		Advance(S,55);
		const FFeedback* Land=OnlyLanding(S);
		TestTrue(TEXT("Landing retains its launch radius after the swap"),Land && Land->FlightId==Id &&
			Land->Amount==780.f && FVector::Distance(Land->Pos,S.Mobs[1].Center())>390. &&
			FVector::Distance(Land->Pos,S.Mobs[2].Center())<780. && !S.Visible(Land->Pos,S.Mobs[2].Center()));
		TestEqual(TEXT("Guided body hit pays the original damage penalty once"),S.Mobs[0].HP,Health-125.f*.3f,.01f);
		TestEqual(TEXT("Exposed neighbour takes thirty percent splash"),S.Mobs[1].HP,Health-38.f*.3f,.01f);
		TestEqual(TEXT("Solid cover blocks enlarged splash"),S.Mobs[2].HP,Health);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeminiPierceSplash,"PixelShift.Direct.GeminiPierceSplash",Flags)
	bool FGeminiPierceSplash::RunTest(const FString&)
	{
		FSimulation S=Lane(2);
		S.Owned.Add(int32(EPerk::Pierce));
		Target(S,750,0);
		Target(S,1250,0);
		Target(S,1250,280);
		Advance(S,50,true);
		const FFeedback* Land=OnlyLanding(S);
		TestTrue(TEXT("Piercing causes only one enlarged landing on the first hit"),
			Land && Land->Amount==520.f && Land->Pos.X<750 && S.Stats.PierceHits==1);
		TestEqual(TEXT("Second direct contact keeps pierce damage"),S.Mobs[1].HP,Health-125.f*PierceScale,.01f);
		TestEqual(TEXT("A neighbour of the pierced target receives no extra splash"),S.Mobs[2].HP,Health);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeminiArmSplash,"PixelShift.Direct.GeminiArmSplash",Flags)
	bool FGeminiArmSplash::RunTest(const FString&)
	{
		FSimulation S=Lane(2);
		S.Input.Hero=FVector(0,0,92);
		S.Input.Origin=FVector(225,0,125);
		S.Boxes.Add({FVector(195,0,125),FVector(6,600,125),-1.f});
		Target(S,100,0);
		Target(S,50,475);
		Target(S,320,300);
		TestEqual(TEXT("Arm trace contacts the enemy before cover"),S.Aim().Mob,0);
		Advance(S,1,true);
		const FFeedback* Land=OnlyLanding(S);
		TestTrue(TEXT("Immediate contact also uses the doubled radius"),S.Flights.IsEmpty() && Land && Land->Amount==520.f);
		TestEqual(TEXT("Expanded near-side hit reaches beyond base radius"),S.Mobs[1].HP,Health-38.f,.01f);
		TestEqual(TEXT("Blocked hand cannot splash through cover"),S.Mobs[2].HP,Health);
		return true;
	}
}
#endif
