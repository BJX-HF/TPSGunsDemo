#include "ShiftHarbour.h"

#include "PixelShiftStage.h"
#include "ShiftRules.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "PixelShiftDepot.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#endif

namespace Shift::Harbour
{
	int32 ActForRoom(int32 Room)
	{
		return Room<CampaignRooms ? FMath::Max(0,Room)/5 : ((Room-CampaignRooms)/4)%3;
	}

	static void ApplySky(UMaterialInstanceDynamic& Sky,const FPalette& Palette)
	{
		for (const FSkyPin& Pin:SkyPins)
		{
			Sky.SetVectorParameterValue(Pin.Name,Palette.*Pin.Value);
		}
	}

	static void ApplyFog(UExponentialHeightFogComponent& Fog,const FPalette& Palette)
	{
		Fog.SetStartDistance(3300.f);
		Fog.SetFogDensity(Palette.Density);
		Fog.SetFogInscatteringColor(Palette.Fog);
		Fog.SetFogMaxOpacity(.74f);
	}

	static void ApplyFlood(USpotLightComponent& Light,const FPalette& Palette)
	{
		Light.SetSpecularScale(.25f);
		Light.SetLightColor(Light.GetRelativeLocation().X>0 ? Palette.FarFlood : Palette.NearFlood);
	}
}

void APixelShiftStage::SetHarbourAct(int32 Act)
{
	using namespace Shift::Harbour;
	if (Act==HarbourAct || !ensure(Act>=0 && Act<UE_ARRAY_COUNT(Palettes))) { return; }
	const FPalette& Palette=Palettes[Act];
	// Only the map's baked components. Runtime effects and the display shelf
	// also belong to this actor, but never to its instance component list.
	for (UActorComponent* C:GetInstanceComponents())
	{
		if (!C) { continue; }
		if (C->GetFName()==TEXT("Vault"))
		{
			if (auto* Vault=Cast<UStaticMeshComponent>(C))
			{
				// Slot zero owns the MID and returns it again on subsequent acts.
				if (auto* Sky=Vault->CreateDynamicMaterialInstance(0)) { ApplySky(*Sky,Palette); }
			}
		}
		else if (auto* Flood=Cast<USpotLightComponent>(C)) { ApplyFlood(*Flood,Palette); }
		else if (auto* Fog=Cast<UExponentialHeightFogComponent>(C)) { ApplyFog(*Fog,Palette); }
		else if (auto* Moon=Cast<UDirectionalLightComponent>(C)) { Moon->SetIntensity(2.35f); }
	}
	HarbourAct=Act;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftHarbourLighting,"PixelShift.Feedback.HarbourLighting",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftHarbourLighting::RunTest(const FString&)
{
	using namespace Shift::Harbour;
	for (int32 Room=0;Room<Shift::CampaignRooms;++Room)
	{
		TestEqual(TEXT("Campaign lighting follows each five-room act"),ActForRoom(Room),Room/5);
	}
	for (int32 Wave=0;Wave<24;++Wave)
	{
		TestEqual(TEXT("Endless uses four waves per sky"),ActForRoom(Shift::CampaignRooms+Wave),(Wave/4)%3);
	}

	// Read the shipping level's actual baked bindings without entering play,
	// switching levels or touching the components in the loaded package.
	UPackage* Package=LoadPackage(nullptr,TEXT("/Game/Maps/L_PixelShift"),LOAD_None);
	UWorld* Map=Package ? UWorld::FindWorldInPackage(Package) : nullptr;
	if (!TestTrue(TEXT("Port level loads"),Map && Map->PersistentLevel)) { return false; }
	const APixelShiftStage* Stage=nullptr;
	for (const AActor* Actor:Map->PersistentLevel->Actors)
	{
		Stage=Cast<APixelShiftStage>(Actor);
		if (Stage) { break; }
	}
	if (!TestTrue(TEXT("Level and depot are linked"),Stage && Stage->Depot)) { return false; }
	int32 Near=0,Far=0,Moons=0,Mists=0;
	bool bVault=false,bSea=false,bDeck=false;
	for (const UActorComponent* C:Stage->GetInstanceComponents())
	{
		if (const auto* Spot=Cast<USpotLightComponent>(C))
		{
			TestTrue(TEXT("Baked flood is movable and shadow-free"),Spot->Mobility==EComponentMobility::Movable && !Spot->CastShadows);
			if (Spot->GetRelativeLocation().X>0) { ++Far; } else { ++Near; }
		}
		if (const auto* Moon=Cast<UDirectionalLightComponent>(C))
		{
			++Moons;
			TestTrue(TEXT("Moon keeps the original shadow direction"),Moon->Mobility==EComponentMobility::Movable &&
				Moon->GetRelativeRotation().Equals(FRotator(-46,38,0),.01));
		}
		if (C && C->IsA<UExponentialHeightFogComponent>()) { ++Mists; }
		if (const auto* Mesh=Cast<UStaticMeshComponent>(C))
		{
			auto Uses=[&](FName Key){ return Mesh->GetMaterial(0) && Mesh->GetMaterial(0)==Stage->Depot->Surfaces.FindRef(Key).Get(); };
			if (Mesh->GetFName()==TEXT("Vault")) { bVault=Uses(TEXT("Sky")); }
			if (Mesh->GetFName()==TEXT("Strait")) { bSea=Uses(TEXT("Water")); }
			if (Mesh->GetFName()==TEXT("Deck")) { bDeck=Uses(TEXT("Deck")); }
		}
	}
	TestTrue(TEXT("Only four floods, one moon and one fog"),Near==2 && Far==2 && Moons==1 && Mists==1);
	TestTrue(TEXT("Vault, strait and deck use depot surfaces"),bVault && bSea && bDeck);

	auto* Mist=NewObject<UExponentialHeightFogComponent>();
	auto* Flood=NewObject<USpotLightComponent>();
	for (const FPalette& Palette:Palettes)
	{
		ApplyFog(*Mist,Palette);
		TestTrue(TEXT("Haze starts beyond the near arena"),Mist->StartDistance==3300.f && Mist->FogDensity==Palette.Density &&
			Mist->FogMaxOpacity<.8f && Mist->FogInscatteringLuminance.Equals(Palette.Fog));
		for (int32 Side:{-1,1})
		{
			Flood->SetRelativeLocation(FVector(Side*2150.,0.,0.));
			const float Intensity=Flood->Intensity;
			ApplyFlood(*Flood,Palette);
			TestTrue(TEXT("Reduce highlights but preserve diffuse power and split the two banks"),
				Flood->SpecularScale==.25f && Flood->DiffuseScale==1.f && Flood->Intensity==Intensity &&
				Flood->GetLightColor().Equals(Side>0 ? Palette.FarFlood : Palette.NearFlood,.012f));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftHarbourMaterials,"PixelShift.Feedback.HarbourMaterials",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FShiftHarbourMaterials::RunTest(const FString&)
{
	using namespace Shift::Harbour;
	const auto* Depot=LoadObject<UPixelShiftDepot>(nullptr,TEXT("/Game/PixelShift/DA_07.DA_07"));
	if (!TestNotNull(TEXT("Depot loads"),Depot)) { return false; }
	for (const TCHAR* Name:{TEXT("Sky"),TEXT("Water"),TEXT("Deck"),TEXT("Port"),TEXT("Ink"),TEXT("Prop")})
	{
		const auto* Surface=Depot->Surfaces.FindRef(Name).Get();
		TestTrue(Name,Surface && Surface->GetOutermost()->GetName()==FString(TEXT("/Game/PixelShift/Surfaces/M_Shift"))+Name);
	}
	for (const TCHAR* Prefix:{TEXT("Zone"),TEXT("Act2Zone"),TEXT("Act3Zone")})
	{
		for (int32 I=1;I<=4;++I)
		{
			const FString Name=FString::Printf(TEXT("%s%d"),Prefix,I);
			const auto* Mesh=Depot->Meshes.FindRef(FName(*Name)).Get();
			TestTrue(*Name,Mesh && Mesh->GetMaterial(0)==Depot->Surfaces.FindRef(TEXT("Port")).Get());
		}
	}
	auto* Base=Depot->Surfaces.FindRef(TEXT("Sky")).Get();
	if (!Base) { return false; }
	auto* Sky=UMaterialInstanceDynamic::Create(Base,GetTransientPackage());
	if (!TestNotNull(TEXT("Reusable sky instance"),Sky)) { return false; }
	for (int32 Act:{0,1,2,0})
	{
		ApplySky(*Sky,Palettes[Act]);
		for (const FSkyPin& Pin:SkyPins)
		{
			FLinearColor Value;
			TestTrue(Pin.Name,Base->GetVectorParameterValue(Pin.Name,Value) && Value.Equals(Palettes[0].*Pin.Value));
			TestTrue(Pin.Name,Sky->GetVectorParameterValue(Pin.Name,Value) && Value.Equals(Palettes[Act].*Pin.Value));
		}
	}
	return true;
}
#endif
