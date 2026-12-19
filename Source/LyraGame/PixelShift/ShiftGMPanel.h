#pragma once

#include "ShiftRules.h"

#if !UE_BUILD_SHIPPING
#include "Engine/EngineBaseTypes.h"
#include "InputCoreTypes.h"

// Canvas coordinates are the same centred 1600 x 900 units as FPixelRun::Mouse().
// Both hit testing and rendering enumerate these rectangles, including after defeat.
namespace ShiftGMPanel
{
	using namespace Shift;
	enum class EAction : uint8
	{
		None, Resume, Restart, Exit, Revive, ResetMeter, Equip, Spawn, Freeze, Infinite, Clear, Add, Subtract, Remove
	};
	struct FControl
	{
		FBox2D Box{ForceInit};
		EAction Action=EAction::None;
		int32 Index=INDEX_NONE;
	};
	struct FEnemy
	{
		EKind Type;
		EBossForm Form=EBossForm::Sorter;
		const TCHAR* Title() const
		{
			FParcel Parcel;
			Parcel.Type=Type;
			Parcel.BossForm=Form;
			return Parcel.DisplayName();
		}
	};
	inline constexpr FEnemy Enemies[]={
		{EKind::Runner},{EKind::Bee},{EKind::Whale},{EKind::Crab},
		{EKind::Rush},{EKind::Skater},{EKind::Fork},{EKind::Ram},
		{EKind::Boss},{EKind::Boss,EBossForm::Press},{EKind::Boss,EBossForm::Overlord}
	};
	static_assert(UE_ARRAY_COUNT(Enemies)==KindCount+2 && CardCount<=33);

	inline bool Requested(const TCHAR* Args)
	{
		FString Scene;
		return FParse::Param(Args,TEXT("PixelGM")) && !FParse::Param(Args,TEXT("PixelPilot")) &&
			!FParse::Param(Args,TEXT("PixelDesk")) && !FParse::Value(Args,TEXT("PixelShowcase="),Scene);
	}
	inline bool HandleToggle(const FSimulation& Run,const FKey& Key,EInputEvent Event,TFunctionRef<void()> Toggle)
	{
		if (!Run.InGM() || (Key!=EKeys::Tab && Key!=EKeys::Escape && Key!=EKeys::P)) { return false; }
		// Consume repeats and releases on both sides of the pause, before assist can cycle targets.
		if (Event==IE_Pressed && Run.State==EState::Fight) { Toggle(); }
		return true;
	}
	inline FVector2D Origin(const FVector2D& Layout) { return Layout*.5-FVector2D(756,416); }
	inline FVector2D Row(int32 Id) { return FVector2D(422+357*(Id/11),136+57*(Id%11)); }
	template<typename Visitor>
	void Visit(const FVector2D& Layout,bool Defeat,Visitor&& Each)
	{
		const FVector2D Base=Origin(Layout);
		auto Add=[&](EAction Action,int X,int Y,int W,int H,int32 Id=INDEX_NONE)
		{
			const FVector2D Min=Base+FVector2D(X,Y);
			Each(FControl{FBox2D(Min,Min+FVector2D(W,H)),Action,Id});
		};
		if (Defeat)
		{
			Add(EAction::Revive,420,469,250,57);
			Add(EAction::Restart,685,469,213,57);
			Add(EAction::Exit,913,469,177,57);
			return;
		}
		Add(EAction::Resume,964,18,193,49);
		Add(EAction::Restart,1170,18,160,49);
		Add(EAction::Exit,1343,18,146,49);
		Add(EAction::ResetMeter,283,100,111,46);
		for (int I=0;I<3;++I) { Add(EAction::Equip,24+125*I,216,120,50,I); }
		for (int I=0;I<8;++I) { Add(EAction::Spawn,24+188*(I%2),324+49*(I/2),182,43,I); }
		for (int I=0;I<3;++I) { Add(EAction::Spawn,24+125*I,526,120,49,8+I); }
		Add(EAction::Freeze,24,626,182,48);
		Add(EAction::Infinite,212,626,182,48);
		Add(EAction::Clear,24,689,370,49);
		for (int Id=0;Id<CardCount;++Id)
		{
			const FVector2D XY=Row(Id);
			const int X=int(XY.X),Y=int(XY.Y)+5;
			Add(EAction::Subtract,X+191,Y,42,41,Id);
			Add(EAction::Add,X+238,Y,42,41,Id);
			Add(EAction::Remove,X+285,Y,58,41,Id);
		}
	}
	inline FControl Pick(const FVector2D& Layout,bool Defeat,FVector2D Mouse)
	{
		FControl Hit;
		Visit(Layout,Defeat,[&](const FControl& C){ if (C.Box.IsInsideOrOn(Mouse)) { Hit=C; } });
		return Hit;
	}
	inline bool Enabled(const FSimulation& Run,const FControl& Control)
	{
		if (!Run.GM.bActive || Control.Action==EAction::None) { return false; }
		if (Control.Action==EAction::Restart || Control.Action==EAction::Exit) { return true; }
		if (Control.Action==EAction::Revive) { return Run.State==EState::Defeat; }
		if (Run.State!=EState::Fight) { return false; }
		const int32 Id=Control.Index;
		switch (Control.Action)
		{
			case EAction::Equip: return Id>=0 && Id<3 && Id!=int32(Run.Current);
			case EAction::Spawn: return Id>=0 && Id<int32(UE_ARRAY_COUNT(Enemies));
			case EAction::Subtract:
			case EAction::Remove: return Id>=0 && Id<CardCount && Run.Rank(EPerk(Id))>0;
			case EAction::Add: return Id>=0 && Id<CardCount && Run.Rank(EPerk(Id))<RankLimit(Id);
			default: return true;
		}
	}
	// Only control events may change the paused sandbox. World and player lifetime
	// operations (resume, restart, exit) belong to FPixelRun.
	inline bool Apply(FSimulation& Run,const FControl& Control)
	{
		if (!Enabled(Run,Control)) { return false; }
		const int32 Id=Control.Index;
		switch (Control.Action)
		{
			case EAction::Revive: return Run.GMRevive();
			case EAction::Equip: return Run.GMEquip(ETool(Id));
			case EAction::Spawn: return Run.GMSpawn(Enemies[Id].Type,Enemies[Id].Form);
			case EAction::Freeze: Run.GM.bFrozen=!Run.GM.bFrozen; break;
			case EAction::Infinite: Run.GM.bInfinite=!Run.GM.bInfinite; break;
			case EAction::Clear: Run.GMClear(); break;
			case EAction::ResetMeter: Run.GM.ResetMeter(); break;
			case EAction::Add: return Run.GMRank(Id,1);
			case EAction::Subtract: return Run.GMRank(Id,-1);
			case EAction::Remove: return Run.GMRank(Id,-Run.Rank(EPerk(Id)));
			default: return false;
		}
		return true;
	}
}
#endif
