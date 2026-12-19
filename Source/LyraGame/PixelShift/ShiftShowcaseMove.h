#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
namespace Shift { struct FSimulation; }

// Development-only movement intent. The caller owns the view and pawn input.
struct FShiftShowcaseMove
{
	void Init(int32 Seed,int32 Side,float Stride);
	FVector2D Step(const Shift::FSimulation& S,int32 FocusId,float Dt);

private:
	FRandomStream Random;
	FVector Intent=FVector::ZeroVector;
	FVector Motion=FVector::ZeroVector;
	float Pace=1.f, Bias=1.f;
	float Listen=0.f, Hold=0.f;
	bool bRestNext=false;
};
#endif
