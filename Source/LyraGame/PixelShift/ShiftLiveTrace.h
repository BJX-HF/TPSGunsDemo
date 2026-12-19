#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include <cstdio>

// Single game-thread producer. The stream belongs to one recording session.
struct FShiftLiveTrace
{
	FShiftLiveTrace()=default;
	~FShiftLiveTrace();
	FShiftLiveTrace(const FShiftLiveTrace&)=delete;
	FShiftLiveTrace& operator=(const FShiftLiveTrace&)=delete;

	bool Start(const FString& OutputDir);
	bool Active() const { return Stream!=nullptr; }
	void Sound(FName Cue,float Gain,float Pitch);
	void Music(FName Cue,float Gain,float Offset,float FadeIn,float FadeOut);
	void Stop(const TCHAR* Reason);

private:
	void Record(double Now,const FString& Body,bool bFlush=false);
	void Close();

	std::FILE* Stream=nullptr;
	int64 UnixBaseUs=0;
	double ClockBase=0.;
	double NextFlush=0.;
};
#endif
