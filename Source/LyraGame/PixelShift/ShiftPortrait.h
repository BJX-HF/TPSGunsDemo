#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UPixelShiftDepot;
class USkeletalMeshComponent;

namespace Shift::Portrait
{
	inline constexpr TCHAR MeshPath[]=TEXT("/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou.SK_Siris_Youyou");
	inline constexpr TCHAR TextureParameter[]=TEXT("BaseColorTex");
}

/** Only the visible cosmetic in this run owns these overrides. The driver stays untouched. */
struct FShiftPortraitBinding
{
	bool Apply(USkeletalMeshComponent& Mesh,const UPixelShiftDepot& Depot);
	void Reset();

private:
	TWeakObjectPtr<USkeletalMeshComponent> Bound;
	TArray<TWeakObjectPtr<UMaterialInterface>> Original;
	TArray<TWeakObjectPtr<UMaterialInterface>> Installed;
};
