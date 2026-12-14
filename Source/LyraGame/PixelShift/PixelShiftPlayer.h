#pragma once

#include "Player/LyraPlayerController.h"
#include "UI/LyraHUD.h"
#include "PixelShiftPlayer.generated.h"

class APixelShiftStage;

UCLASS()
class APixelShiftController : public ALyraPlayerController
{
	GENERATED_BODY()

public:
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	APixelShiftStage* GetStage();
private:
	TWeakObjectPtr<APixelShiftStage> Stage;
};

UCLASS()
class APixelShiftHUD : public ALyraHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
