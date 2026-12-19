#pragma once
#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "ShiftLiveTrace.h"

struct FPixelRun;
class SWindow;

// Per-process rendezvous with the recorder launched by Showcase.ps1.
// Only the game's own native viewport is ever published.
struct FShiftLive
{
	explicit FShiftLive(FString Root) : Folder(MoveTemp(Root)) {}
	bool Arm(const FPixelRun& Run);
	void Update(const FPixelRun& Run);
	void Stop(const TCHAR* Reason);
	bool Finished() const { return bClosed; }
	FShiftLiveTrace Trace;

private:
	FString Folder;
	TWeakPtr<SWindow> Window;
	FName Music=NAME_None;
	double LastPoll=-1, RequestedAt=0, SongStart=0;
	float Level=-1;
	bool bClosed=false, bSent=false, bArmed=false;
	void Caption(const TCHAR* Status) const;
};
#endif
