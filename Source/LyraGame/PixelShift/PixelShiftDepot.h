// Pixel Shift | self-contained level assets and Lyra integration
#pragma once

#include "Engine/DataAsset.h"
#include "GameModes/LyraGameMode.h"
#include "PixelShiftDepot.generated.h"

class UMaterialInterface;
class USoundWave;
class UStaticMesh;

/** Authored responses for a named cosmetic material slot, baked from Portrait.json. */
USTRUCT()
struct FShiftPortraitFinish
{
	GENERATED_BODY()

	UPROPERTY() FLinearColor StyleA=FLinearColor::Transparent;
	UPROPERTY() FLinearColor StyleB=FLinearColor::Transparent;
	UPROPERTY() FLinearColor StyleC=FLinearColor::Transparent;
	UPROPERTY() FLinearColor StyleD=FLinearColor::Transparent;
	UPROPERTY() float Diffuse=1.f;
	UPROPERTY() float Roughness=.62f;
	UPROPERTY() float Specular=.5f;
	UPROPERTY() float Metallic=0.f;
};

/** One hard reference from the map keeps the Blender parts and the original soundtrack cookable. */
UCLASS()
class LYRAGAME_API UPixelShiftDepot : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere, Category = "Pixel Shift") TMap<FName, TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(VisibleAnywhere, Category = "Pixel Shift") TMap<FName, FVector> Hinges;
	UPROPERTY(VisibleAnywhere, Category = "Pixel Shift") TMap<FName, TObjectPtr<USoundWave>> Sounds;
	UPROPERTY(VisibleAnywhere, Category = "Pixel Shift") TMap<FName, TObjectPtr<UMaterialInterface>> Surfaces;
	UPROPERTY(VisibleAnywhere, Category = "Pixel Shift") TMap<FName, FShiftPortraitFinish> PortraitFinishes;

#if WITH_EDITOR
	static bool ConfigureExperience(UObject* Defaults);
#endif
};

UCLASS()
class LYRAGAME_API APixelShiftMode : public ALyraGameMode
{
	GENERATED_BODY()
public:
	explicit APixelShiftMode(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
};
