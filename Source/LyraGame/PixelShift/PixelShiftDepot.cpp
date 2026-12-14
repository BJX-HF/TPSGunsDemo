#include "PixelShiftDepot.h"
#include "PixelShiftPlayer.h"
#if WITH_EDITOR
#include "Character/LyraPawnData.h"
#include "GameModes/LyraExperienceActionSet.h"
#include "GameModes/LyraExperienceDefinition.h"
#include "GameFeatureAction_AddComponents.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(PixelShiftDepot)

APixelShiftMode::APixelShiftMode(const FObjectInitializer& Init) : Super(Init)
{
	PlayerControllerClass = APixelShiftController::StaticClass();
	HUDClass = APixelShiftHUD::StaticClass();
}

void APixelShiftMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options + TEXT("?Experience=B_PixelShift"), ErrorMessage);
}

#if WITH_EDITOR
bool UPixelShiftDepot::ConfigureExperience(UObject* Defaults)
{
	ULyraExperienceDefinition* Experience = CastChecked<ULyraExperienceDefinition>(Defaults);
	auto* Pawn = LoadObject<ULyraPawnData>(nullptr, TEXT("/ShooterCore/Game/HeroData_ShooterGame.HeroData_ShooterGame"));
	auto* Inventory = LoadObject<ULyraExperienceActionSet>(nullptr, TEXT("/ShooterCore/Experiences/LAS_ShooterGame_StandardComponents.LAS_ShooterGame_StandardComponents"));
	auto* Bindings = LoadObject<ULyraExperienceActionSet>(nullptr, TEXT("/ShooterCore/Experiences/LAS_ShooterGame_SharedInput.LAS_ShooterGame_SharedInput"));
	auto* Outfit = LoadClass<UActorComponent>(nullptr, TEXT("/Game/Characters/Siris_Youyou/Blueprints/B_Siris_PlayerAppearance.B_Siris_PlayerAppearance_C"));
	if (!Pawn || !Bindings || !Inventory || !Outfit)
	{
		return false;
	}
	Experience->DefaultPawnData = Pawn;
	Experience->GameFeaturesToEnable = { TEXT("ShooterCore") };
	Experience->ActionSets = { Inventory, Bindings };
	// Keep the existing player outfit component without the old team / bot / score actions.
	UGameFeatureAction_AddComponents* Parts = NewObject<UGameFeatureAction_AddComponents>(Experience, NAME_None, RF_Transactional);
	auto& Entry = Parts->ComponentList.AddDefaulted_GetRef();
	Entry.ActorClass = ALyraPlayerController::StaticClass();
	Entry.ComponentClass = Outfit;
	Entry.bServerComponent = true;
	Entry.bClientComponent = true;
	Experience->Actions = {Parts};
	return true;
}
#endif
