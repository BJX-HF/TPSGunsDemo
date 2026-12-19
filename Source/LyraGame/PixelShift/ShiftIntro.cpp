#include "ShiftIntro.h"

#include "Kismet/GameplayStatics.h"

namespace
{
	// Only completion is persisted. An interrupted conversation leaves no save.
	const TArray<uint8> VisitMarker={'P','S','V','R',1};
}

FBox2D FShiftIntro::SkipBounds(const FVector2D& Layout)
{
	const FVector2D TopRight(Layout.X*.5+664.,Layout.Y*.5-385.);
	return FBox2D(TopRight-FVector2D(166,0),TopRight+FVector2D(0,54));
}

FBox2D FShiftIntro::NextBounds(const FVector2D& Layout)
{
	const FVector2D Top=Layout*.5+FVector2D(357,285);
	return FBox2D(Top,Top+FVector2D(258,66));
}

FBox2D FShiftIntro::ReplayBounds(const FVector2D& Layout)
{
	const FVector2D Top=Layout*.5+FVector2D(-524,284);
	return FBox2D(Top,Top+FVector2D(152,50));
}

bool FShiftIntro::Begin(Shift::ETool Choice,int32 RunSeed,bool bAutomated)
{
	if (Active()) { return true; }
	if (bAutomated || bSeen) { return false; }
	TArray<uint8> Data;
	// An empty slot is a memory-only first visit for development takes.
	if (!Slot.IsEmpty() && UGameplayStatics::LoadDataFromSlot(Data,Slot,0) && Data==VisitMarker)
	{
		bSeen=true;
		return false;
	}
	Tool=Choice;
	Seed=RunSeed;
	bReplay=bVoiced=false;
	Page=0;
	PageAge=ExitGuard=0;
	return true;
}

void FShiftIntro::BeginReplay()
{
	if (Active()) { return; }
	bReplay=true;
	bVoiced=false;
	Page=0;
	PageAge=ExitGuard=0;
}

FName FShiftIntro::ConsumeVoice()
{
	if (!Active() || bVoiced || PageAge<(Page==0?.14f:.04f)) { return NAME_None; }
	bVoiced=true;
	return Page%2?FName(TEXT("StoryAnka")):FName(TEXT("StorySiris"));
}

void FShiftIntro::Tick(float Dt)
{
	if (Active()) { PageAge+=Dt; }
	else { ExitGuard=FMath::Max(0.f,ExitGuard-Dt); }
}

void FShiftIntro::Cancel()
{
	bReplay=bVoiced=false;
	Page=INDEX_NONE;
	PageAge=ExitGuard=0;
}

bool FShiftIntro::Input(FKey Key,EInputEvent Event,bool bSkipButton)
{
	if (!Active() || Event!=IE_Pressed || PageAge<(Page==0?.20f:.12f)) { return false; }
	const bool bClick=Key==EKeys::LeftMouseButton;
	const bool bSkip=Key==EKeys::Escape || (bClick && bSkipButton);
	if (!bSkip && !bClick && Key!=EKeys::Enter && Key!=EKeys::SpaceBar) { return false; }
	if (!bSkip && !Last())
	{
		++Page;
		bVoiced=false;
		PageAge=0;
		return false;
	}
	const bool bLaunch=!bReplay;
	Cancel();
	ExitGuard=.25f;
	if (!bLaunch) { return false; }
	bSeen=true;
	if (!Slot.IsEmpty() && !UGameplayStatics::SaveDataToSlot(VisitMarker,Slot,0))
	{
		UE_LOG(LogTemp,Warning,TEXT("PixelShift could not persist the introduction. Keeping it read for this session."));
	}
	return true;
}

bool FShiftIntro::BlockAfterClose(FKey Key,EInputEvent Event) const
{
	return ExitGuard>0.f && Event!=IE_Released &&
		(Key==EKeys::LeftMouseButton || Key==EKeys::Enter || Key==EKeys::SpaceBar || Key==EKeys::Escape);
}
