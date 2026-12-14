#include "PixelShiftPlayer.h"

#include "EngineUtils.h"
#include "PixelRun.h"
#include "InputKeyEventArgs.h"
#include "PixelShiftStage.h"
#include UE_INLINE_GENERATED_CPP_BY_NAME(PixelShiftPlayer)

APixelShiftStage* APixelShiftController::GetStage()
{
	if (!Stage.IsValid())
	{
		for (TActorIterator<APixelShiftStage> It(GetWorld()); It; ++It) { Stage = *It; break; }
	}
	return Stage.Get();
}

bool APixelShiftController::InputKey(const FInputKeyEventArgs& Params)
{
	if (auto* S=GetStage())
	{
		if (S->Run && S->Run->HandleKey(Params.Key,Params.Event)) { return true; }
	}
	// Block shared Lyra aim bindings even before the stage has its pawn.
	if (Params.Key==EKeys::RightMouseButton || Params.Key==EKeys::Gamepad_LeftTrigger ||
		Params.Key==EKeys::Gamepad_LeftTriggerAxis) { return true; }
	return Super::InputKey(Params);
}

void APixelShiftHUD::DrawHUD()
{
	Super::DrawHUD();
	auto* PC=Cast<APixelShiftController>(GetOwningPlayerController());
	if (PC && Canvas)
	{
		auto* S=PC->GetStage();
		if (S && S->Run && S->Run->bReady) { S->Run->Paint(Canvas); }
	}
}
