#pragma once

#include "ShiftRules.h"

namespace ShiftHUD
{
	// Locations use the same horizontal player-to-landing vector as the damage
	// check. Aiming up must not rotate the diagram towards the camera position.
	struct FThreatMap
	{
		struct FArea
		{
			FVector2f Center;
			float Time;
		};
		TArray<FArea,TInlineAllocator<6>> Areas;
		int32 First=INDEX_NONE;
		float Remaining=0;

		FThreatMap(const Shift::FInput& Input,TConstArrayView<Shift::FFlight> Flights)
		{
			using namespace Shift;
			const FVector Front=Input.Ray.GetSafeNormal2D(UE_SMALL_NUMBER,FVector::ForwardVector);
			const FVector Right(-Front.Y,Front.X,0);
			for (const auto& F:Flights)
			{
				if (F.Type!=EShot::Drop || F.Life<=0 || F.Delay>0) { continue; }
				const FVector Delta=F.Landing-Input.Hero;
				const double Dist2=Delta.SizeSquared2D();
				if (Dist2>FMath::Square(DangerRadius*4.5f)) { continue; }
				const FVector2f Center(float(Delta.Dot(Right)/DangerRadius),float(-Delta.Dot(Front)/DangerRadius));
				const int32 Id=Areas.Add({Center,F.Life});
				if (Dist2<FMath::Square(DangerRadius) && (First==INDEX_NONE || F.Life<Areas[First].Time))
				{
					First=Id;
					Remaining=1-F.Progress();
				}
			}
		}
	};
}
