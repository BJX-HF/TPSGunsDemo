#pragma once

#include "CoreMinimal.h"

namespace Shift::Harbour
{
	// Linear RGB. The imported material starts on the same night sky as the lobby.
	struct FPalette
	{
		FLinearColor Horizon, Mid, Zenith, Glow, Bands;
		FLinearColor Fog, FarFlood, NearFlood;
		float Density;
	};

	inline constexpr FPalette Palettes[]={
		{ // Moonlit harbour
			{.105f,.195f,.411f}, {.036f,.048f,.164f}, {.006f,.008f,.042f},
			{.19f,.36f,.66f}, {.051f,.059f,.135f},
			{.063f,.125f,.254f}, {.53f,.70f,1.f}, {1.f,.88f,.77f}, .031f
		},
		{ // Sunset
			{.525f,.232f,.198f}, {.161f,.055f,.166f}, {.027f,.011f,.064f},
			{.69f,.33f,.24f}, {.281f,.103f,.111f},
			{.235f,.112f,.17f}, {1.f,.71f,.53f}, {.69f,.81f,1.f}, .036f
		},
		{ // Aurora
			{.065f,.287f,.294f}, {.016f,.085f,.159f}, {.003f,.014f,.056f},
			{.13f,.57f,.59f}, {.052f,.334f,.265f},
			{.047f,.178f,.197f}, {.44f,.97f,.89f}, {.85f,.79f,1.f}, .034f
		}
	};

	// Keep the editor graph and the runtime MID on the same set of pins.
	struct FSkyPin
	{
		const TCHAR* Name;
		FLinearColor FPalette::*Value;
	};
	inline constexpr FSkyPin SkyPins[]={
		{TEXT("SkyHorizon"),&FPalette::Horizon}, {TEXT("SkyMid"),&FPalette::Mid},
		{TEXT("SkyZenith"),&FPalette::Zenith}, {TEXT("SkyGlow"),&FPalette::Glow},
		{TEXT("SkyBands"),&FPalette::Bands}
	};

	int32 ActForRoom(int32 Room);
	inline constexpr float AccentSpecular=.42f;
}
