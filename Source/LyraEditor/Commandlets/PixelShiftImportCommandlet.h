#pragma once

#include "Commandlets/Commandlet.h"
#include "PixelShiftImportCommandlet.generated.h"

/** Import the Blender models, original audio, materials and standalone Lyra map. */
UCLASS()
class UPixelShiftImportCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	UPixelShiftImportCommandlet();
	virtual int32 Main(const FString& Params) override;
};
