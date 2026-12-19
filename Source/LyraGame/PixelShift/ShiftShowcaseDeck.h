#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
namespace Shift { struct FSimulation; }

struct FShiftShowcaseDeck
{
	static bool Prepare(Shift::FSimulation& Sim,int32 Preset,int32 Seed);
};
#endif
