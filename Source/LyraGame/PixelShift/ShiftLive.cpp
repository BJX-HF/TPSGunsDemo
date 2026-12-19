#include "ShiftLive.h"

#if !UE_BUILD_SHIPPING
#include "PixelRun.h"
#include "PixelShiftPlayer.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericWindow.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/SWindow.h"

void FShiftLive::Caption(const TCHAR* Status) const
{
	if (const auto W=Window.Pin()) { W->SetTitle(FText::FromString(Status)); }
}

bool FShiftLive::Arm(const FPixelRun& Run)
{
	const double Now=FPlatformTime::Seconds();
	if (bClosed || Trace.Active() || Now-LastPoll<.05) { return false; }
	LastPoll=Now;
	if (!bSent)
	{
		const auto* Viewport=Run.Player->GetWorld()->GetGameViewport();
		const auto W=Viewport?Viewport->GetWindow():nullptr;
		const auto Native=W?W->GetNativeWindow():nullptr;
		if (!Native || !Native->GetOSWindowHandle()) { return false; }
		Window=W;
		const FString Details=FString::Printf(TEXT("%u %llu"),FPlatformProcess::GetCurrentProcessId(),
			static_cast<unsigned long long>(reinterpret_cast<UPTRINT>(Native->GetOSWindowHandle())));
		if (!FFileHelper::SaveStringToFile(Details,*(Folder/TEXT("Live.window")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			Stop(TEXT("error"));
			return false;
		}
		bSent=true;
		RequestedAt=Now;
		Caption(TEXT("夜班退货  |  正在准备录制"));
	}
	if (FPaths::FileExists(Folder/TEXT("Live.failed")) || Now-RequestedAt>60.)
	{
		Stop(TEXT("error"));
		return false;
	}
	if (!FApp::HasFocus() || !FPaths::FileExists(Folder/TEXT("Live.ready"))) { return false; }
	if (!Trace.Start(Folder)) { Stop(TEXT("error")); return false; }
	bArmed=true;
	Caption(TEXT("夜班退货  |  录制中  ·  F8 停录"));
	UE_LOG(LogTemp,Display,TEXT("PixelShift LIVE begin manual=1"));
	return true;
}

void FShiftLive::Update(const FPixelRun& Run)
{
	if (!bArmed || bClosed) { return; }
	if (!Trace.Active()) { Stop(TEXT("error")); return; }
	const double Now=FPlatformTime::Seconds();
	if (Now-LastPoll>.5)
	{
		LastPoll=Now;
		if (FPaths::FileExists(Folder/TEXT("Live.failed"))) { Stop(TEXT("error")); return; }
	}
	const FName Song=Run.bMuted?NAME_None:Run.MusicCue;
	const bool Changed=Song!=Music;
	const float Gain=Song.IsNone()?0.f:Run.Sim.State==Shift::EState::Choice?.15f:
		Song==TEXT("Lobby")?.41f:Song==TEXT("Overtime")?.30f:.32f;
	if (Changed || Level!=Gain)
	{
		if (Changed) { SongStart=Now; }
		Trace.Music(Song,Gain,float(Now-SongStart),Changed && !Song.IsNone()?.65f:0.f,
			Changed && !Music.IsNone() && !Run.bMuted?.45f:0.f);
		Music=Song;
		Level=Gain;
	}
}

void FShiftLive::Stop(const TCHAR* Reason)
{
	if (bClosed) { return; }
	bClosed=true;
	Trace.Stop(Reason);
	// The stop marker is published only after the final audio event has been flushed.
	FFileHelper::SaveStringToFile(Reason,*(Folder/TEXT("Live.stop")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	const bool Failed=FCString::Strcmp(Reason,TEXT("error"))==0;
	if (FCString::Strcmp(Reason,TEXT("exit"))!=0)
	{
		Caption(Failed?TEXT("夜班退货  |  录制失败，请查看启动窗口"):TEXT("夜班退货  |  已停录"));
	}
	UE_LOG(LogTemp,Display,TEXT("PixelShift LIVE end reason=%s"),Reason);
}
#endif
