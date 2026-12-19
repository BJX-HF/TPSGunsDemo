#include "ShiftPortrait.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "PixelShiftDepot.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"

namespace Shift::PortraitTests
{
	constexpr auto Flags=EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter;

	struct FAssets
	{
		UPixelShiftDepot* Depot=LoadObject<UPixelShiftDepot>(nullptr,TEXT("/Game/PixelShift/DA_07.DA_07"));
		USkeletalMesh* Hero=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou.SK_Siris_Youyou"));
		UMaterial* Original=LoadObject<UMaterial>(nullptr,TEXT("/Game/Characters/Siris_Youyou/Materials/M_Siris_Youyou_Master.M_Siris_Youyou_Master"));
		UMaterialInterface* Portrait=Depot ? Depot->Surfaces.FindRef(TEXT("Portrait")).Get() : nullptr;

		bool Ready(FAutomationTestBase& Test) const
		{
			return Test.TestNotNull(TEXT("DA_07"),Depot) && Test.TestNotNull(TEXT("Siris mesh"),Hero)
				&& Test.TestNotNull(TEXT("Original master"),Original) && Test.TestNotNull(TEXT("Portrait master"),Portrait)
				&& Test.TestEqual(TEXT("Siris material slots"),Hero->GetMaterials().Num(),27);
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortraitSlots,"PixelShift.Feedback.PortraitSlots",Flags)
	bool FPortraitSlots::RunTest(const FString&)
	{
		const FAssets Assets;
		if (!Assets.Ready(*this)) { return false; }
		const auto* Master=Cast<UMaterial>(Assets.Portrait);
		if (!TestNotNull(TEXT("Portrait is a master material"),Master)) { return false; }
		TestTrue(TEXT("Separate skeletal material"),Master!=Assets.Original && Master->GetUsageByFlag(MATUSAGE_SkeletalMesh)
			&& Master->GetUsageByFlag(MATUSAGE_MorphTargets));
		TestTrue(TEXT("Double-sided cutout"),Master->IsTwoSided() && Master->GetBlendMode()==BLEND_Masked
			&& FMath::IsNearlyEqual(Master->GetOpacityMaskClipValue(),.25f)
			&& Master->GetOpacityMaskClipValue()==Assets.Original->GetOpacityMaskClipValue());
		FLinearColor Style;
		float Roughness=0.f;
		UTexture* Texture=nullptr;
		TestTrue(TEXT("Master exposes portrait parameters"),Master->GetVectorParameterValue(FName(TEXT("StyleA")),Style)
			&& Master->GetScalarParameterValue(FName(TEXT("Roughness")),Roughness)
			&& Master->GetTextureParameterValue(FName(TEXT("BaseColorTex")),Texture));
		TestEqual(TEXT("Finish count"),Assets.Depot->PortraitFinishes.Num(),27);
		TSet<FName> Names;
		TSet<FName> Textures;
		TSet<float> Finishes;
		for (const FSkeletalMaterial& Slot:Assets.Hero->GetMaterials())
		{
			const FName Key=Slot.MaterialSlotName;
			const FString Name=Key.ToString();
			Names.Add(Key);
			const auto* Finish=Assets.Depot->PortraitFinishes.Find(Key);
			if (TestNotNull(Name+TEXT(" finish"),Finish)) { Finishes.Add(Finish->Roughness); }
			const auto* Source=Slot.MaterialInterface.Get();
			if (!TestNotNull(Name+TEXT(" source"),Source)) { continue; }
			TestTrue(Name+TEXT(" original master"),Source->GetMaterial()==Assets.Original);
			TestTrue(Name+TEXT(" original roughness"),Source->GetScalarParameterValue(FName(TEXT("Roughness")),Roughness)
				&& FMath::IsNearlyEqual(Roughness,.62f));
			if (TestTrue(Name+TEXT(" original texture"),Source->GetTextureParameterValue(FName(TEXT("BaseColorTex")),Texture) && Texture))
			{
				Textures.Add(Texture->GetFName());
			}
		}
		TestEqual(TEXT("Distinct slot names"),Names.Num(),27);
		TestEqual(TEXT("Distinct texture maps"),Textures.Num(),6);
		TestTrue(TEXT("Different finishes by body part"),Finishes.Num()>1);
		for (const TCHAR* Part:{TEXT("Face"),TEXT("Eyes"),TEXT("Expression"),TEXT("Skin"),TEXT("Hair"),TEXT("Clothes")})
		{
			const FString Name=FString(TEXT("T_Siris_"))+Part;
			TestTrue(Name,Textures.Contains(FName(*Name)));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortraitBinding,"PixelShift.Feedback.PortraitBinding",Flags)
	bool FPortraitBinding::RunTest(const FString&)
	{
		const FAssets Assets;
		if (!Assets.Ready(*this)) { return false; }
		// Keep the component unregistered and skip animation initialization under NullRHI.
		auto* Component=NewObject<USkeletalMeshComponent>();
		Component->SetEnableAnimation(false);
		Component->SetSkeletalMeshAsset(Assets.Hero);
		TestTrue(TEXT("The cosmetic can be discovered through both wrists"),
			Component->GetBoneIndex(TEXT("手首_R"))!=INDEX_NONE && Component->GetBoneIndex(TEXT("手首_L"))!=INDEX_NONE);
		const auto& Slots=Assets.Hero->GetMaterials();
		FShiftPortraitBinding Binding;
		for (int32 Pass=0;Pass<2;++Pass)
		{
			if (!TestTrue(TEXT("Apply portrait"),Binding.Apply(*Component,*Assets.Depot))) { return false; }
			const auto Applied=Component->GetMaterials();
			TestTrue(TEXT("Repeat apply"),Binding.Apply(*Component,*Assets.Depot));
			for (int32 I=0;I<Slots.Num();++I)
			{
				const auto& Slot=Slots[I];
				const FString Name=Slot.MaterialSlotName.ToString();
				const auto* Finish=Assets.Depot->PortraitFinishes.Find(Slot.MaterialSlotName);
				const auto* MID=Cast<UMaterialInstanceDynamic>(Component->GetMaterial(I));
				if (!TestNotNull(Name+TEXT(" MID"),MID) || !TestNotNull(Name+TEXT(" finish"),Finish)) { continue; }
				TestTrue(Name+TEXT(" reused instance"),Applied.IsValidIndex(I) && Applied[I]==MID && MID->Parent==Assets.Portrait);
				UTexture* Original=nullptr;
				UTexture* Current=nullptr;
				const FName BaseColor(TEXT("BaseColorTex"));
				TestTrue(Name+TEXT(" same source texture"),Slot.MaterialInterface
					&& Slot.MaterialInterface->GetTextureParameterValue(BaseColor,Original) && Original
					&& MID->GetTextureParameterValue(BaseColor,Current) && Current==Original);
				FLinearColor Style;
				float Roughness=0.f;
				TestTrue(Name+TEXT(" light and highlight controls"),
					MID->GetVectorParameterValue(TEXT("StyleA"),Style) && Style.Equals(Finish->StyleA) &&
					MID->GetVectorParameterValue(TEXT("StyleB"),Style) && Style.Equals(Finish->StyleB) &&
					MID->GetVectorParameterValue(TEXT("StyleC"),Style) && Style.Equals(Finish->StyleC) &&
					MID->GetVectorParameterValue(TEXT("StyleD"),Style) && Style.Equals(Finish->StyleD));
				TestTrue(Name+TEXT(" surface response"),
					MID->GetScalarParameterValue(TEXT("Roughness"),Roughness) && FMath::IsNearlyEqual(Roughness,Finish->Roughness) &&
					MID->GetScalarParameterValue(TEXT("Diffuse"),Roughness) && FMath::IsNearlyEqual(Roughness,Finish->Diffuse) &&
					MID->GetScalarParameterValue(TEXT("Metallic"),Roughness) && FMath::IsNearlyEqual(Roughness,Finish->Metallic) &&
					MID->GetScalarParameterValue(TEXT("Specular"),Roughness) && FMath::IsNearlyEqual(Roughness,Finish->Specular));
			}
			Binding.Reset();
			TestEqual(TEXT("No leftover portrait overrides"),Component->GetNumOverrideMaterials(),0);
			for (int32 I=0;I<Slots.Num();++I)
			{
				TestTrue(Slots[I].MaterialSlotName.ToString()+TEXT(" restored"),Component->GetMaterial(I)==Slots[I].MaterialInterface.Get());
			}
		}
		// A conflicting final slot must not leave any earlier slots partially converted.
		Component->SetMaterial(Slots.Num()-1,Assets.Original);
		const auto Outfit=Component->GetMaterials();
		TestFalse(TEXT("Reject modified outfit"),Binding.Apply(*Component,*Assets.Depot));
		TestTrue(TEXT("Retain all outfit materials"),Component->GetMaterials()==Outfit);
		auto* Other=LoadObject<USkeletalMesh>(nullptr,TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
		if (!TestNotNull(TEXT("Non-hero mesh"),Other)) { return false; }
		auto* Control=NewObject<USkeletalMeshComponent>();
		Control->SetEnableAnimation(false);
		Control->SetSkeletalMeshAsset(Other);
		const auto Before=Control->GetMaterials();
		TestFalse(TEXT("Reject unrelated mesh"),Binding.Apply(*Control,*Assets.Depot));
		TestTrue(TEXT("Unrelated materials unchanged"),!Before.IsEmpty() && Before==Control->GetMaterials());
		return true;
	}
}
#endif
