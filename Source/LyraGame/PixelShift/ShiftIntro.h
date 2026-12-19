#pragma once

#include "ShiftRules.h"
#include "InputCoreTypes.h"

// A pending lobby selection, before an encounter exists. Save slots are injected
// so the automation suite never uses a player's first-visit record.
struct FShiftIntro
{
	explicit FShiftIntro(FString InSlot) : Slot(MoveTemp(InSlot)) {}

	static constexpr int32 PageCount=8;
	static FBox2D SkipBounds(const FVector2D& Layout);
	static FBox2D NextBounds(const FVector2D& Layout);
	static FBox2D ReplayBounds(const FVector2D& Layout);
	bool Begin(Shift::ETool Choice,int32 RunSeed,bool bAutomated);
	void BeginReplay();
	bool IsReplay() const { return bReplay; }
	FName ConsumeVoice();
	bool Active() const { return Page!=INDEX_NONE; }
	bool Last() const { return Page==PageCount-1; }
	void Tick(float Dt);
	// Returns true only on the transition into the selected run.
	bool Input(FKey Key,EInputEvent Event,bool bSkipButton=false);
	bool BlockAfterClose(FKey Key,EInputEvent Event) const;
	void Cancel();

	int32 Page=INDEX_NONE;
	Shift::ETool Tool=Shift::ETool::Falcon;
	int32 Seed=0;
	float PageAge=0;

private:
	FString Slot;
	bool bSeen=false;
	bool bReplay=false;
	bool bVoiced=false;
	float ExitGuard=0;
};
