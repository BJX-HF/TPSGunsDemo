#pragma once

#include "ShiftRules.h"

namespace Shift
{
	// Keep the physical box intact. A small gap between enter and leave
	// distances prevents a box corner from flickering while the player strafes.
	inline bool ObscuresShoulder(const FBlock& Box,const FInput& View)
	{
		if (!Box.Active()) { return false; }
		const FVector Pivot=View.Hero+FVector(0,0,34);
		const FVector Offset=Pivot-View.View;
		if (Offset.SizeSquared()<FMath::Square(16.)) { return false; }
		const float Pad=Box.bCameraCut ? 29.f : 17.f;
		float Distance=0.f;
		if (FSimulation::TraceBlock(View.View,Pivot,Box,Pad,Distance)) { return true; }
		// Protect the reticle just up to the player's plane, never beyond it.
		const double Length=FVector::DotProduct(Offset,View.Ray);
		return Length>0. && FSimulation::TraceBlock(View.View,View.View+View.Ray*Length,Box,Pad,Distance);
	}
}
