#include "ShiftRules.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace ShiftPressureTests
{
	using namespace Shift;
	constexpr auto Flags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static void Duel(FSimulation& S,EKind Type,FVector Pos,FVector Hero)
	{
		S.Start(78311,ETool::Falcon);
		S.Pending.Reset();
		S.bDisableSupplies=true;
		S.Input.Hero=Hero;
		S.Boxes.Reset();
		S.Mobs.Reset();
		FParcel& Enemy=S.Mobs.AddDefaulted_GetRef();
		Enemy.Id=++S.NextId;
		Enemy.Type=Type;
		Enemy.Pos=Pos;
		Enemy.Yaw=(Hero-Pos).Rotation().Yaw;
		Enemy.Pace=Kind(Type).Pace;
		Enemy.HP=Enemy.MaxHP=Kind(Type).Life;
		Enemy.Action(EAct::Chase,1.f);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftPressureWindows,"PixelShift.Pressure.AttackWindows",Flags)
	bool FShiftPressureWindows::RunTest(const FString&)
	{
		for (const EKind Type:{EKind::Runner,EKind::Bee,EKind::Whale,EKind::Crab,EKind::Boss,EKind::Rush})
		{
			const int32 K=int32(Type);
			FSimulation Direct;
			Duel(Direct,Type,FVector(Type==EKind::Runner?185:720,0,0),FVector(0,0,92));
			Direct.Tick(1.f/120.f,Direct.Input);
			if (!TestTrue(TEXT("visible threats telegraph before committing"),Direct.Mobs[0].Act==EAct::Tell &&
				Direct.Mobs[0].Timer>=.45f && Direct.Stats.Attacks[K]==0 && Direct.HP==120.f)) { return false; }
			const FVector Locked=Direct.Mobs[0].Target;
			FSimulation Dodge=Direct;
			for (int32 I=0;I<250;++I)
			{
				FInput Side=Dodge.Input;
				if (I>=12 && I<108) { Side.Hero.Y+=4.5; }
				Dodge.Tick(1.f/120.f,Side);
				Direct.Tick(1.f/120.f,Direct.Input);
				if (I==36 && !TestTrue(TEXT("the warning does not track the dodge"),
					Dodge.Mobs[0].Target.Equals(Locked,.01))) { return false; }
			}
			const int32 Count=Type==EKind::Boss?5:1;
			TestEqual(*FString::Printf(TEXT("released attacks by kind %d"),K),Direct.Stats.Attacks[K],Count);
			TestTrue(*FString::Printf(TEXT("standing still takes one hit of kind %d"),K),
				Direct.Stats.AttackHits[K]==1 && Direct.Stats.Hurt==1 && Direct.HP<120 &&
				Direct.Stats.AttackDamage[K]==120.f-Direct.HP && Direct.Stats.DamageTaken==Direct.Stats.AttackDamage[K]);
			TestTrue(*FString::Printf(TEXT("lateral escape avoids kind %d"),K),
				Dodge.Stats.Attacks[K]==Count && Dodge.Stats.AttackHits[K]==0 && Dodge.HP==120.f);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCrabPursuit,"PixelShift.Pressure.CrabPursuit",Flags)
	bool FShiftCrabPursuit::RunTest(const FString&)
	{
		for (int32 Map=-2;Map<4;++Map)
		{
			FSimulation S;
			const FVector Hero=Map<0?FVector(-460,0,92):FVector(-1260,0,92);
			Duel(S,EKind::Crab,Map<0?FVector(460,0,0):FVector(1280,0,0),Hero);
			if (Map<0)
			{
				// A sightline is open, but the crab would clip the near corner.
				S.Boxes.Add({FVector(0,140,115),FVector(95,95,115),Map==-2?-1.f:54.f});
			}
			else { S.Boxes=Layout(Map==3?4:Map); }
			const float Pad=Kind(EKind::Crab).Radius*.83f;
			bool bBlocked=false;
			for (int32 Step=0;Step<1200 && S.Stats.Hurt==0;++Step)
			{
				S.Tick(1.f/60.f,S.Input);
				const auto& P=S.Mobs[0];
				if (!Step && Map<0 && P.Act==EAct::Tell) { bBlocked=true; break; }
				if (!S.Passable(P.Pos,Pad,S.Boxes)) { bBlocked=true; break; }
			}
			TestTrue(*FString::Printf(TEXT("crab pursues around cover in fixture %d without clipping or stalling"),Map),
				!bBlocked && S.Stats.Stalls==0 && S.Stats.AttackHits[int32(EKind::Crab)]==1);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftBurstCenter,"PixelShift.Pressure.ExplosionOrigin",Flags)
	bool FShiftBurstCenter::RunTest(const FString&)
	{
		for (int32 Nearby=0;Nearby<=2;++Nearby)
		{
			FSimulation S;
			Duel(S,EKind::Runner,FVector(500,0,0),FVector(0,0,92));
			S.Owned={int32(EPerk::DeathBurst)};
			S.Mobs[0].HP=1;
			S.Mobs[0].Action(EAct::Rest,10.f);
			const int32 Id=S.Mobs[0].Id;
			const FVector Center=S.Mobs[0].Center();
			for (int32 I=0;I<Nearby;++I)
			{
				FParcel& P=S.Mobs.AddDefaulted_GetRef();
				P.Id=++S.NextId;
				P.Pos=FVector(500,150*(I?1:-1),0);
				P.Action(EAct::Rest,10.f);
			}
			FInput Controls=S.Input;
			Controls.Origin=FVector(60,0,Center.Z);
			Controls.View=FVector(-90,0,Center.Z);
			Controls.Ray=FVector::ForwardVector;
			Controls.bFire=true;
			S.Tick(.05f,Controls);
			if (!TestTrue(TEXT("one fired shot triggers the kill"),S.Stats.Fired[0]==1 && S.Stats.Kills==1)) { return false; }
			int32 Centers=0,Victims=0;
			for (const FFeedback& E:S.Events)
			{
				if (E.What==EPulse::Explosion && E.Who==Id && E.Pos.Equals(Center) && E.Amount==300.f) { ++Centers; }
				if (E.bDeathBurst && E.What==EPulse::Burst && E.End.Equals(Center)) { ++Victims; }
			}
			TestTrue(TEXT("one origin even with no neighbour, victim events only for real hits"),
				Centers==1 && S.Stats.Explosions==1 && Victims==Nearby && S.Stats.BurstHits==Nearby);
		}
		return true;
	}
}
#endif
