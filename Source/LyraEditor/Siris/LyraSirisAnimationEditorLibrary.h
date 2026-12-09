#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "LyraSirisAnimationEditorLibrary.generated.h"

/** Narrow commandlet support for unattended animation import/retarget scripts. */
UCLASS()
class LYRAEDITOR_API ULyraSirisAnimationEditorLibrary : public UBlueprintFunctionLibrary
{

	GENERATED_BODY()

public:
	/** Wait for all registered asset compilers before save, sampling or shutdown. */
	UFUNCTION(BlueprintCallable, Category = "Siris|Editor")
	static void FinishAssetCompilation();

	/** Restore names omitted by UE5.8's experimental notify-from-source Python API. */
	UFUNCTION(BlueprintCallable, Category = "Siris|Editor")
	static bool RestoreNotifyNamesFromSource(class UAnimSequenceBase* Target, const UAnimSequenceBase* Source);
};
