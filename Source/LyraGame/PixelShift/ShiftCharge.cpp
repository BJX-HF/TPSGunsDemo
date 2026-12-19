#include "PixelRun.h"

#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace Shift;

// Draw both the stock held by the character and the interactive preview from
// the same simulation. No decorative light may commit an unfinished refill.
void FShiftRig::DisplayCharge(const FSimulation& S,UMaterialInterface* Cursor)
{
	const float Progress=S.Progress();
	const float Lift=FMath::Square(FMath::Sin(PI*Progress));
	const float Kick=FMath::Square(FMath::Max(0.f,1.f-S.LastFire/.117f));
	const float Done=FMath::Max(0.f,1.f-S.LastFilled/.21f);
	Glow->SetScalarParameterValue(TEXT("Flash"),.038f*FMath::Square(Done));
	auto Show=[this](FName Piece,bool bOn)
	{
		auto* Mesh=Parts.FindChecked(Piece).Mesh;
		if (Mesh->IsVisible()!=bOn) { Mesh->SetVisibility(bOn); }
	};
	if (S.Current==ETool::Gemini)
	{
		// With an odd capacity the last coin is on the left. Keep the remaining side lit during a refill.
		static const FName Coins[2]={TEXT("SunL"),TEXT("SunR")};
		static const FName Lamps[2]={TEXT("LampL"),TEXT("LampR")};
		for (int I=0;I<2;++I)
		{
			const bool bReady=CoinReady(S,I);
			const float Phase=FMath::Clamp((Progress-.21f-.18f*I)/.60f,0.f,1.f);
			const float T=Phase*Phase*(3-2*Phase);
			const bool bEmerging=!bReady && T>.025f;
			Show(Coins[I],bReady || bEmerging);
			Show(Lamps[I],bReady);
			// The coin grows in place on the correct face, never through a solid wall.
			// Its smaller size and unlit shoulder identify a provisional refill.
			auto* Coin=Parts.FindChecked(Coins[I]).Mesh;
			Coin->SetRelativeScale3D(bReady?FVector::OneVector:FVector(.94,FMath::Max(.01,.82*T),FMath::Max(.01,.82*T)));
			Pose(Coins[I],FRotator(0,0,bEmerging?(I?-1:1)*154*(1-T):0));
		}
		Pose(TEXT("Return"),FRotator(0,0,0),FVector(-3.3*Lift-1.1*Kick,0,-2.35*Lift));
		return;
	}

	const bool bRed=S.Current==ETool::Falcon;
	static const FName Bank[6]={TEXT("Bank0"),TEXT("Bank1"),TEXT("Bank2"),TEXT("Bank3"),TEXT("Bank4"),TEXT("Bank5")};
	static const FName Segments[6]={TEXT("Charge0"),TEXT("Charge1"),TEXT("Charge2"),TEXT("Charge3"),TEXT("Charge4"),TEXT("Charge5")};
	FRotator PoseAngle=FRotator::ZeroRotator;
	FVector Offset=FVector::ZeroVector;
	if (bRed)
	{
		Offset=FVector(-4.2*Lift-1.55*Kick,0,1.64*Lift);
		Pose(TEXT("Crest"),PoseAngle,Offset);
	}
	else
	{
		// The last rotation lands on the same material seam as zero.
		const float Rotation=(S.Stats.Fired[2]-Kick)*30.f+Progress*360.f;
		PoseAngle.Roll=FRotator::NormalizeAxis(Rotation);
		Pose(TEXT("Halo"),PoseAngle);
		Pose(TEXT("Fin"),FRotator::ZeroRotator,FVector(-4.9*Lift-1.4*Kick,0,0));
	}
	// A partial sixth is still charged. Expanded magazines can hold an odd multiple of three.
	const int Lit=LitGroups(S);
	const float Groups=float(S.Count()*6)/S.Capacity();
	const float Sweep=FMath::Lerp(Groups,6.f,Progress);
	static const FName Rear[6]={TEXT("Back0"),TEXT("Back1"),TEXT("Back2"),TEXT("Back3"),TEXT("Back4"),TEXT("Back5")};
	for (int I=0;I<6;++I)
	{
		const FName Name=bRed?Bank[I]:Segments[I];
		Pose(Name,PoseAngle,Offset);
		// A single moving preview glint is distinct from a row of confirmed lights.
		const bool bCursor=S.Refill>0 && I==int(Sweep) && FMath::Frac(Sweep)<.60f;
		auto* Mesh=Parts.FindChecked(Name).Mesh;
		UMaterialInterface* Material=bCursor ? Cursor : Glow;
		if (Mesh->GetMaterial(0)!=Material) { Mesh->SetMaterial(0,Material); }
		Show(Name,I<Lit || bCursor);
		if (!bRed) { Show(Rear[I],I<Lit); }
	}
	Show(TEXT("Port"),S.Count()>0);
	if (bRed)
	{
		const double Fraction=double(S.Count())/S.Capacity();
		auto* Bar=Parts.FindChecked(TEXT("Signal")).Mesh;
		Bar->SetRelativeScale3D(FVector(1,FMath::Max(.045,Fraction),1));
		Pose(TEXT("Signal"),FRotator::ZeroRotator,FVector(0,3.055*(Fraction-1.),0));
		Show(TEXT("Signal"),S.Count()>0);
	}
}
