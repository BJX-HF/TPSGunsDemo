#include "ShiftLiveTrace.h"

#if !UE_BUILD_SHIPPING
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#if PLATFORM_WINDOWS
#include <share.h>
#endif

FShiftLiveTrace::~FShiftLiveTrace()
{
	Stop(TEXT("shutdown"));
}

bool FShiftLiveTrace::Start(const FString& OutputDir)
{
	if (Active() || OutputDir.IsEmpty()) { return false; }
	IFileManager& Files=IFileManager::Get();
	if (!Files.MakeDirectory(*OutputDir,true)) { return false; }
	const FString Path=Files.ConvertToAbsolutePathForExternalAppForWrite(*(OutputDir/TEXT("Live.events")));
	// Exclusive creation is atomic, including when another recorder races this one.
#if PLATFORM_WINDOWS
	Stream=_wfsopen(*Path,L"wbx",_SH_DENYWR);
#else
	Stream=std::fopen(TCHAR_TO_UTF8(*Path),"wbx");
#endif
	if (!Stream) { return false; }
	std::setvbuf(Stream,nullptr,_IOFBF,16384);
	ClockBase=FPlatformTime::Seconds();
	UnixBaseUs=(FDateTime::UtcNow()-FDateTime::FromUnixTimestamp(0)).GetTicks()/ETimespan::TicksPerMicrosecond;
	Record(ClockBase,TEXT("START"),true);
	return Active();
}

void FShiftLiveTrace::Record(double Now,const FString& Body,bool bFlush)
{
	const int64 Timestamp=UnixBaseUs+FMath::RoundToInt64((Now-ClockBase)*1000000.);
	FString Line=FString::Printf(TEXT("%lld %s"),static_cast<long long>(Timestamp),*Body);
	Line.ReplaceInline(TEXT("\r"),TEXT(" "));
	Line.ReplaceInline(TEXT("\n"),TEXT(" "));
	Line.AppendChar(TEXT('\n'));
	const FTCHARToUTF8 Bytes(*Line);
	const size_t Count=static_cast<size_t>(Bytes.Length());
	if (std::fwrite(Bytes.Get(),1,Count,Stream)!=Count) { Close(); return; }
	if (bFlush || Now>=NextFlush)
	{
		if (std::fflush(Stream)!=0) { Close(); return; }
		NextFlush=Now+1.;
	}
}

void FShiftLiveTrace::Close()
{
	if (Stream)
	{
		std::fclose(Stream);
		Stream=nullptr;
	}
}

void FShiftLiveTrace::Sound(FName Cue,float Gain,float Pitch)
{
	if (!Active()) { return; }
	const double Now=FPlatformTime::Seconds();
	Record(Now,FString::Printf(TEXT("SOUND cue=%s gain=%.4f pitch=%.4f"),*Cue.ToString(),Gain,Pitch));
}

void FShiftLiveTrace::Music(FName Cue,float Gain,float Offset,float FadeIn,float FadeOut)
{
	if (!Active()) { return; }
	const double Now=FPlatformTime::Seconds();
	Record(Now,FString::Printf(TEXT("MUSIC cue=%s gain=%.4f offset=%.5f fadeIn=%.2f fadeOut=%.2f"),
		*Cue.ToString(),Gain,Offset,FadeIn,FadeOut));
}

void FShiftLiveTrace::Stop(const TCHAR* Reason)
{
	if (!Active()) { return; }
	const double Now=FPlatformTime::Seconds();
	Record(Now,FString::Printf(TEXT("STOP reason=%s"),Reason?Reason:TEXT("unknown")),true);
	Close();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftLiveTraceTest,"PixelShift.Feedback.LiveTrace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShiftLiveTraceTest::RunTest(const FString&)
{
	IFileManager& Files=IFileManager::Get();
	const FString Dir=FPaths::Combine(FPlatformProcess::UserTempDir(),FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString Path=Dir/TEXT("Live.events");
	if (!TestFalse(TEXT("fresh temporary location"),Files.DirectoryExists(*Dir))) { return false; }
	FShiftLiveTrace Trace;
	Trace.Sound(TEXT("Skipped"),1.f,1.f);
	Trace.Stop(TEXT("idle"));
	TestFalse(TEXT("idle calls do not open a stream"),Trace.Active());
	const int64 Before=FDateTime::UtcNow().ToUnixTimestamp();
	if (!TestTrue(TEXT("a new trace opens"),Trace.Start(Dir) && Trace.Active())) { return false; }
	ON_SCOPE_EXIT
	{
		Trace.Stop(TEXT("test"));
		Files.Delete(*Path);
		Files.DeleteDirectory(*Dir);
	};
	TestTrue(TEXT("start is visible immediately"),Files.FileSize(*Path)>0);
	TestFalse(TEXT("an active session cannot be restarted"),Trace.Start(Dir));
	FShiftLiveTrace Other;
	TestFalse(TEXT("concurrent creation fails"),Other.Start(Dir));
	Trace.Sound(TEXT("Hit"),.42f,1.f);
	Trace.Music(TEXT("Shift"),.32f,0.f,.65f,0.f);
	Trace.Sound(TEXT("邮港"),.125f,.75f);
	Trace.Stop(TEXT("pause"));
	TestFalse(TEXT("stop closes the recording"),Trace.Active());
	Trace.Stop(TEXT("duplicate"));
	Trace.Sound(TEXT("Skipped"),1.f,1.f);
	Trace.Music(TEXT("Skipped"),1.f,0.f,0.f,0.f);
	TestFalse(TEXT("a finished recording cannot be overwritten"),Trace.Start(Dir));

	TArray<uint8> Data;
	if (!TestTrue(TEXT("closed stream can be read"),FFileHelper::LoadFileToArray(Data,*Path) && !Data.IsEmpty())) { return false; }
	TestTrue(TEXT("UTF-8 without a BOM, one LF per record"),Data[0]>='0' && Data[0]<='9' && Data.Last()=='\n');
	const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Data.GetData()),Data.Num());
	TArray<FString> Lines;
	FString(Text.Length(),Text.Get()).ParseIntoArrayLines(Lines,true);
	const TCHAR* Expected[]={
		TEXT("START"),
		TEXT("SOUND cue=Hit gain=0.4200 pitch=1.0000"),
		TEXT("MUSIC cue=Shift gain=0.3200 offset=0.00000 fadeIn=0.65 fadeOut=0.00"),
		TEXT("SOUND cue=邮港 gain=0.1250 pitch=0.7500"),
		TEXT("STOP reason=pause")
	};
	if (!TestEqual(TEXT("no events before start or after stop"),Lines.Num(),int32(UE_ARRAY_COUNT(Expected)))) { return false; }
	int64 Previous=Before*1000000;
	const int64 Limit=(FDateTime::UtcNow().ToUnixTimestamp()+1)*1000000;
	for (int32 I=0;I<Lines.Num();++I)
	{
		FString Number,Body;
		if (!TestTrue(TEXT("timestamp and body are separated"),Lines[I].Split(TEXT(" "),&Number,&Body))) { return false; }
		const int64 Stamp=FCString::Atoi64(*Number);
		TestTrue(TEXT("timestamps are ordered Unix microseconds"),Stamp>=Previous && Stamp<Limit);
		TestEqual(TEXT("event payload"),Body,FString(Expected[I]));
		Previous=Stamp;
	}
	return true;
}
#endif
#endif
