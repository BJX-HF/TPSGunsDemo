#pragma once

#include "CoreMinimal.h"

namespace Shift::CoinMotion
{
	// The original Blender coin is also the one sitting in the left or
	// right cradle. Let it clear the rim before opening up in flight.
	constexpr float LaunchScale=4.f;
	constexpr float MaxScale=4.f*LaunchScale;
	constexpr float BaseRadius=3.4f;
	constexpr float PushTime=.165f;

	inline float Bloom(float Travel,bool bShelf=false)
	{
		return FMath::SmoothStep(bShelf?3.5f:5.f,bShelf?23.f:115.f,Travel);
	}

	inline float Scale(float Travel,bool bShelf=false)
	{
		return FMath::Lerp(LaunchScale,MaxScale,Bloom(Travel,bShelf));
	}

	inline FQuat Rotation(float Travel,float Side,bool bShelf=false)
	{
		// Local roll turns the envelope. Changing the tilt reveals the gold
		// edge without making the coin vanish edge-on at the crosshair.
		const float Angle=Travel*(bShelf?10.8f:.32f)*Side;
		const float Phase=FMath::DegreesToRadians(Angle);
		const float Tilt=Bloom(Travel,bShelf);
		return FRotator(19.f*Tilt*FMath::Sin(Phase*2),49.f*Tilt*FMath::Sin(Phase),Angle).Quaternion();
	}
}
