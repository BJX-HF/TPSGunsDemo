#include "ShiftPortrait.h"

#include "PixelShiftDepot.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"

bool FShiftPortraitBinding::Apply(USkeletalMeshComponent& Mesh,const UPixelShiftDepot& Depot)
{
	if (Bound.Get()==&Mesh) { return true; }
	Reset();
	const USkeletalMesh* Asset=Mesh.GetSkeletalMeshAsset();
	auto* Master=Depot.Surfaces.FindRef(TEXT("Portrait")).Get();
	if (!Asset || !Master || Asset->GetPathName()!=Shift::Portrait::MeshPath) { return false; }
	const auto& Slots=Asset->GetMaterials();
	if (Slots.IsEmpty() || Slots.Num()!=Depot.PortraitFinishes.Num() || Mesh.GetNumMaterials()!=Slots.Num()) { return false; }

	// Resolve all names and the actual loaded textures before changing any slot.
	// A replacement outfit or incomplete import must keep its original materials.
	TArray<UMaterialInstanceDynamic*,TInlineAllocator<32>> Pending;
	for (int32 I=0;I<Slots.Num();++I)
	{
		const FSkeletalMaterial& Slot=Slots[I];
		const auto* Style=Depot.PortraitFinishes.Find(Slot.MaterialSlotName);
		const auto* Material=Mesh.GetMaterial(I);
		UTexture* Texture=nullptr;
		if (!Style || !Material || Material!=Slot.MaterialInterface.Get() ||
			!Material->GetTextureParameterValue(Shift::Portrait::TextureParameter,Texture) || !Texture) { return false; }
		UMaterialInstanceDynamic* MID=UMaterialInstanceDynamic::Create(Master,&Mesh);
		if (!MID) { return false; }
		MID->SetTextureParameterValue(Shift::Portrait::TextureParameter,Texture);
		MID->SetVectorParameterValue(TEXT("StyleA"),Style->StyleA);
		MID->SetVectorParameterValue(TEXT("StyleB"),Style->StyleB);
		MID->SetVectorParameterValue(TEXT("StyleC"),Style->StyleC);
		MID->SetVectorParameterValue(TEXT("StyleD"),Style->StyleD);
		MID->SetScalarParameterValue(TEXT("Diffuse"),Style->Diffuse);
		MID->SetScalarParameterValue(TEXT("Roughness"),Style->Roughness);
		MID->SetScalarParameterValue(TEXT("Specular"),Style->Specular);
		MID->SetScalarParameterValue(TEXT("Metallic"),Style->Metallic);
		Pending.Add(MID);
	}
	Bound=&Mesh;
	for (const auto& Previous:Mesh.OverrideMaterials) { Original.Add(Previous.Get()); }
	for (int32 I=0;I<Pending.Num();++I)
	{
		Mesh.SetMaterial(I,Pending[I]);
		Installed.Add(Pending[I]);
	}
	return true;
}

void FShiftPortraitBinding::Reset()
{
	if (USkeletalMeshComponent* Mesh=Bound.Get())
	{
		// EmptyOverrideMaterials also clears section overlays. Only use it on
		// an otherwise untouched component with no existing overrides.
		bool bOwnAll=Original.IsEmpty() && Mesh->MaterialSlotsOverlayMaterial.IsEmpty() &&
			Mesh->GetNumOverrideMaterials()==Installed.Num();
		for (int32 I=0;bOwnAll && I<Installed.Num();++I) { bOwnAll=Mesh->GetMaterial(I)==Installed[I].Get(); }
		if (bOwnAll) { Mesh->EmptyOverrideMaterials(); }
		else
		{
			for (int32 I=0;I<Installed.Num();++I)
			{
				if (Installed[I].IsValid() && Mesh->GetMaterial(I)==Installed[I].Get())
				{
					Mesh->SetMaterial(I,Original.IsValidIndex(I) ? Original[I].Get() : nullptr);
				}
			}
		}
	}
	Bound.Reset();
	Original.Reset();
	Installed.Reset();
}
