#include "ShiftRules.h"

namespace Shift
{
	const FMachine& Tool(ETool Id)
	{
		static const FMachine Data[] = {
			{TEXT("赤隼"),TEXT("Falcon"),TEXT("快速连射，弱点伤害高"),18,.128f,1.04f,26},
			{TEXT("双曜"),TEXT("Gemini"),TEXT("旋转金币，击退敌人"),2,.35f,1.08f,125},
			{TEXT("潮汐"),TEXT("Tide"),TEXT("水龙卷，减速并持续伤害"),6,.70f,1.35f,56}
		};
		return Data[int32(Id)];
	}

	const FType& Kind(EKind Id)
	{
		static const FType Types[] = {
			{TEXT("跑单仔"),TEXT("Runner"),90,55,152,FVector(44,0,60),22,378,FColor(255,132,46)},
			{TEXT("扫码蜂"),TEXT("Bee"),115,62,122,FVector(47,0,48),25,290,FColor(255,193,44)},
			{TEXT("投递鲸"),TEXT("Whale"),205,88,194,FVector(77,0,96),34,215,FColor(163,108,255)},
			{TEXT("推车蟹"),TEXT("Crab"),285,100,182,FVector(76,0,95),30,265,FColor(30,240,186)},
			{TEXT("退货总机"),TEXT("Boss"),3200,205,486,FVector(141,0,208),64,0,FColor(255,61,83)},
			{TEXT("红蜂"),TEXT("Rush"),200,62,122,FVector(47,0,48),25,330,FColor(255,68,86)}
		};
		return Types[int32(Id)];
	}

	const FCard& Card(int32 Id)
	{
		static const FCard Deck[] = {
			{TEXT("近距增伤"),TEXT("直击9米内的敌人"),TEXT("伤害提高35%")},
			{TEXT("快速连射"),TEXT("射击间隔缩短22%"),TEXT("换弹时间缩短15%")},
			{TEXT("过关护盾"),TEXT("立即获得30点护盾"),TEXT("每过一关再得15点")},
			{TEXT("生命提升"),TEXT("生命上限增加35点"),TEXT("同时恢复35点生命")},
			{TEXT("伤害减免"),TEXT("受到的伤害减少18%"),TEXT("对护盾和生命都有效")},
			{TEXT("分叉弹"),TEXT("开火时，左右各多一发"),TEXT("侧弹各有35%基础伤害")},
			{TEXT("大号弹"),TEXT("弹体和水龙卷变大60%"),TEXT("主弹伤害提高25%")},
			{TEXT("追踪弹"),TEXT("弹体转向准星附近的敌人"),TEXT("不能穿墙")},
			{TEXT("贯穿弹"),TEXT("主弹能多穿过1个敌人"),TEXT("第二次命中造成65%伤害")},
			{TEXT("弹跳金币"),TEXT("主币命中，弹向6米内另一敌"),TEXT("弹跳一次，造成75%伤害")},
			{TEXT("持久风暴"),TEXT("主水龙卷停留更久"),TEXT("停留时间增加0.6秒")},
			{TEXT("连锁闪电"),TEXT("主弹命中，电击6米内另一敌"),TEXT("每级50%基础伤害")},
			{TEXT("击杀爆炸"),TEXT("击败敌人，周围3米爆炸"),TEXT("每级60伤害，爆炸不连锁")},
			{TEXT("屏障"),TEXT("每关挡住第一次受伤"),TEXT("进入下一关时恢复")},
			{TEXT("火力提升"),TEXT("每级直击伤害+15%"),TEXT("按基础伤害计算")},
			{TEXT("弱点增伤"),TEXT("命中弱点时额外增伤"),TEXT("每级增加35%基础伤害")},
			{TEXT("过关修补"),TEXT("过关时额外恢复生命"),TEXT("每级恢复6点")},
			{TEXT("旋转护刃"),TEXT("两片护刃绕身旋转"),TEXT("碰到敌人造成38伤害")},
			{TEXT("火焰脚印"),TEXT("移动留下1.5秒火路"),TEXT("敌人踩上每0.35秒受22伤害")},
			{TEXT("弱点落雷"),TEXT("主弹命中弱点立刻落雷"),TEXT("周围敌人受50%主弹伤害")},
			{TEXT("支援机"),TEXT("自动攻击12米内的敌人"),TEXT("每0.8秒攻击一次，伤害24")}
		};
		static_assert(UE_ARRAY_COUNT(Deck)==CardCount);
		static_assert(CardCount<=32);
		return Deck[Id];
	}

	int32 ArenaIndex(int32 Room)
	{
		static constexpr int32 Arenas[]={0,1,2,0,3, 1,2,0,1,3, 2,0,1,2,3};
		static_assert(UE_ARRAY_COUNT(Arenas)==CampaignRooms);
		return Room>=CampaignRooms?(Room-CampaignRooms)%3:Arenas[FMath::Max(Room,0)];
	}

	const TCHAR* Zone(int32 Index)
	{
		static const TCHAR* Names[]={
			TEXT("仓库前院"),TEXT("冷藏仓库"),TEXT("货运月台"),TEXT("分拣前场"),TEXT("退货闸口"),
			TEXT("低温库区"),TEXT("装卸平台"),TEXT("转运前院"),TEXT("霜冻库房"),TEXT("复检闸口"),
			TEXT("重货月台"),TEXT("发运广场"),TEXT("深冷仓库"),TEXT("末班月台"),TEXT("退货总闸")};
		static_assert(UE_ARRAY_COUNT(Names)==CampaignRooms);
		return Index>=CampaignRooms?Names[ArenaIndex(Index)]:Names[FMath::Max(Index,0)];
	}

	TArray<FBlock> Layout(int32 Room)
	{
		TArray<FBlock> Result;
		auto Wall = [&Result](int32 X,int32 Y,int32 W,int32 H)
		{
			Result.Add({FVector(X,Y,127.5),FVector(W,H,127.5),-1});
		};
		auto Crate = [&Result](int32 X,int32 Y)
		{
			Result.Add({FVector(X,Y,95),FVector(95,95,95),54});
		};
		switch(ArenaIndex(Room))
		{
		case 0:
			Wall(-260,-590,140,255);
			Wall(400,520,145,275);
			Crate(-130,160);
			Crate(365,-240);
			break;
		case 1:
			Wall(-400,440,265,135);
			Wall(385,-405,270,135);
			Wall(700,750,130,170);
			Crate(-230,-520);
			Crate(205,380);
			Crate(-725,-895);
			break;
		case 2:
			Wall(-420,0,145,285);
			Wall(470,-900,190,125);
			Wall(470,900,190,125);
			Crate(85,-445);
			Crate(85,445);
			Crate(860,0);
			break;
		case 3:
			Wall(-450,-865,190,115);
			Wall(-450,865,190,115);
			Crate(70,-690);
			Crate(70,690);
			break;
		}
		return Result;
	}

	float HealthScale(int32 Room,EKind Type)
	{
		if (IsBossRoom(Room) && Type==EKind::Boss)
		{
			constexpr float BossHealth[]={2600,3900,5600};
			return BossHealth[Room/5]/Kind(Type).Life;
		}
		if (Room<CampaignRooms) { return 1.f+.025f*FMath::Max(Room-2,0); }
		const float N=float(Room-CampaignRooms+1);
		return 1.30f+.055f*N+.0015f*N*N;
	}

	float DamageScale(int32 Room)
	{
		if (Room<CampaignRooms) { return 1.f+.018f*FMath::Max(Room-2,0); }
		return 1.22f+.035f*float(Room-CampaignRooms+1);
	}

	TArray<EKind> WaveList(int32 Room,int32 Wave)
	{
		if (IsBossRoom(Room) && Wave==0) { return {EKind::Boss}; }
		// Boss rows are the two reinforcement groups at 70% and 35% health.
		struct FGroup { int32 Runners,Bees,Whales,Crabs; };
		static constexpr FGroup Groups[][2]={
			{{4,0,0,0},{3,2,0,0}},
			{{3,2,1,0},{3,2,1,0}},
			{{2,2,1,1},{3,2,1,2}},
			{{5,1,0,1},{3,3,1,1}},
			{{2,1,0,0},{1,1,1,0}},
			{{3,3,1,1},{4,2,2,1}},
			{{4,2,0,2},{3,3,1,2}},
			{{6,2,1,0},{4,2,2,2}},
			{{3,4,2,0},{4,3,2,1}},
			{{2,2,0,0},{2,1,1,1}},
			{{4,3,1,2},{3,3,2,3}},
			{{6,2,1,2},{5,4,1,2}},
			{{4,4,2,1},{4,3,3,2}},
			{{5,3,1,3},{4,4,2,3}},
			{{3,2,1,0},{2,2,1,2}}
		};
		static_assert(UE_ARRAY_COUNT(Groups)==CampaignRooms);
		FGroup Group;
		if (Room>=CampaignRooms)
		{
			const int32 N=Room-CampaignRooms;
			const int32 Count=10+FMath::Min(N,EndlessMobCap-10);
			const int32 Bees=Count/4+(N%3==0);
			const int32 Whales=Count/6+(N%3==1);
			const int32 Crabs=Count/6+(N%3==2);
			Group={Count-Bees-Whales-Crabs,Bees,Whales,Crabs};
		}
		else
		{
			const int32 Side=FMath::Clamp(Wave-int32(IsBossRoom(Room)),0,1);
			Group=Groups[FMath::Max(Room,0)][Side];
		}
		TArray<EKind> Types;
		Types.Reserve(Group.Runners+Group.Bees+Group.Whales+Group.Crabs);
		for (int32 I=0;I<Group.Runners;++I) { Types.Add(EKind::Runner); }
		for (int32 I=0;I<Group.Bees;++I) { Types.Add(EKind::Bee); }
		for (int32 I=0;I<Group.Whales;++I) { Types.Add(EKind::Whale); }
		for (int32 I=0;I<Group.Crabs;++I) { Types.Add(EKind::Crab); }
		return Types;
	}

	FVector FParcel::Base() const
	{
		const bool bAir=Type==EKind::Bee || Type==EKind::Rush;
		const float Hover = bAir ? 177+23*FMath::Sin(Age*3+Id) : (Type==EKind::Boss ? 34+10*FMath::Sin(Age*1.9f) : 0);
		return Pos + FVector(0,0,Hover+Hop);
	}
	FVector FParcel::Center() const
	{
		return Base()+FVector(0,0,Kind(Type).Eye.Z);
	}
	FVector FParcel::Core() const
	{
		return Base()+FRotator(0,Yaw,0).RotateVector(Kind(Type).Eye);
	}

	void FSimulation::Start(int32 InSeed,ETool Initial,bool bPreview)
	{
		*this = FSimulation();
		Seed = InSeed;
		Current = Initial;
		bShowroom=bPreview;
		Event(EPulse::Start);
		Enter(0);
	}

	bool FSimulation::StartEndless()
	{
		if (!CanStartEndless()) { return false; }
		HP=MaxHP;
		bRequest=false;
		Enter(CampaignRooms);
		return true;
	}

	void FSimulation::Enter(int32 ZoneIndex)
	{
		Room=FMath::Max(0,ZoneIndex);
		Wave=0;
		BossFlags=0;
		bBossDown=false;
		bExpress=bRequest && !IsEndless();
		bBarrierReady=Has(EPerk::Barrier);
		bRushFirst=false;
		RoomStartKills=Stats.Kills;
		bRequest=false;
		SwitchDelay=Wait=Refill=Delay=0;
		Protection=0;
		Age=0;
		DroneReady=TrailTravel=0;
		bTrailStarted=false;
		FirePatches.Reset();
		LastFilled=LastFire=100;
		Boxes=Layout(Room);
		Flights.Reset();
		Mobs.Reset();
		for (int32 i=0; i<3; ++i) { Ammo[i] = Tool(ETool(i)).Capacity; }
		Input=FInput{};
		LastHero=Input.Hero;
		HeroVelocity=FVector::ZeroVector;
		State=EState::Fight;
		SpawnWave();
	}

	void FSimulation::OfferCards(bool bAgain)
	{
		constexpr int32 OfferCount=UE_ARRAY_COUNT(Offer);
		static constexpr EPerk Projectile[]={EPerk::SplitShot,EPerk::HeavyShot,EPerk::SeekingShot};
		static_assert(UE_ARRAY_COUNT(Projectile)==OfferCount);
		if (FirstWaveDraft())
		{
			for (int32 i=0;i<OfferCount;++i)
			{
				Offer[i]=int32(Projectile[i]);
				SeenMask|=1u<<Offer[i];
			}
			return;
		}

		static constexpr EPerk OpeningEffects[]={EPerk::SplitShot,EPerk::HeavyShot,EPerk::SeekingShot,EPerk::Arc,EPerk::DeathBurst};
		static constexpr EPerk Effects[]={EPerk::SplitShot,EPerk::HeavyShot,EPerk::SeekingShot,EPerk::Arc,EPerk::DeathBurst,
			EPerk::Orbit,EPerk::Trail,EPerk::Thunder,EPerk::Drone};
		static constexpr EPerk Offense[]={EPerk::Fast,EPerk::Close,EPerk::Power,EPerk::Precision};
		static constexpr EPerk Defense[]={EPerk::Foam,EPerk::Night,EPerk::Cover,EPerk::Barrier,EPerk::Repair};
		// Only the draft consumes this stream, so effects and firing cannot change the deal.
		const uint32 DraftSalt=bAgain?1723u+uint32(Tickets)*719u:123u;
		FRandomStream Stream(int32(uint32(Seed)+uint32(Room)*1337u+DraftSalt));
		TArray<int32,TInlineAllocator<OfferCount>> Next;
		const auto Pick=[&](const auto& Pool)
		{
			if (Next.Num()==OfferCount) { return false; }
			TArray<int32,TInlineAllocator<9>> Available;
			int32 BestPriority=-1;
			for (const EPerk Perk:Pool)
			{
				const int32 Id=int32(Perk);
				const bool bOld=bAgain && (Id==Offer[0] || Id==Offer[1] || Id==Offer[2]);
				const bool bOwned=Has(Perk);
				if (bOld || (bOwned && !Stackable(Id)) || Next.Contains(Id)) { continue; }
				const bool bSeen=(SeenMask & (1u<<Id))!=0;
				const int32 Priority=bOwned?0:(bSeen?1:2);
				if (Priority>BestPriority)
				{
					Available.Reset();
					BestPriority=Priority;
				}
				if (Priority==BestPriority) { Available.Add(Id); }
			}
			if (Available.IsEmpty()) { return false; }
			Next.Add(Available[Stream.RandRange(0,Available.Num()-1)]);
			return true;
		};

		// The first wave shows all three projectiles. Offer a second one after the first boss
		// without making players wait for every new effect to appear first.
		if (Room==4 && !bAgain)
		{
			int32 Held=0;
			for (const EPerk Perk:Projectile) { Held+=Has(Perk); }
			if (Held==1) { Pick(Projectile); }
		}
		if (Room==0) { Pick(OpeningEffects); }
		if (Next.IsEmpty()) { Pick(Effects); }
		Pick(Offense);
		Pick(Defense);
		while (Next.Num()<OfferCount)
		{
			// Six repeatable cards keep at least three eligible even after excluding the last page.
			if (!Pick(Effects) && !Pick(Offense) && !Pick(Defense)) { checkNoEntry(); return; }
		}
		for (int32 i=Next.Num()-1;i>=0;--i)
		{
			Swap(Next[i],Next[Stream.RandRange(0,i)]);
			Offer[i]=Next[i];
			SeenMask|=1u<<Offer[i];
		}
	}

	bool FSimulation::FirstWaveDraft() const
	{
		return Room==0 && Wave==0 && (State==EState::Cleared || State==EState::Choice);
	}

	bool FSimulation::CanReroll() const
	{
		return State==EState::Choice && !FirstWaveDraft() && Tickets>0;
	}

	bool FSimulation::Reroll()
	{
		if (!CanReroll()) { return false; }
		--Tickets;
		OfferCards(true);
		Event(EPulse::Sort);
		return true;
	}

	bool FSimulation::Choose(int32 Which)
	{
		if (State!=EState::Choice || Which<0 || Which>=int32(UE_ARRAY_COUNT(Offer))) { return false; }
		const int32 Id=Offer[Which];
		const bool bProjectile=Id>=int32(EPerk::SplitShot) && Id<=int32(EPerk::SeekingShot);
		const bool bOrdinary=Id>=0 && Id<CardCount && (Id<SpecialFirst || Id>=SpecialFirst+SpecialCount);
		if (!bOrdinary || (FirstWaveDraft() && !bProjectile) || (Owned.Contains(Id) && !Stackable(Id))) { return false; }
		ApplyCard(Id);
		return true;
	}

	int32 FSimulation::Specialization() const
	{
		for (const int32 Id:Owned)
		{
			if (Id>=SpecialFirst && Id<SpecialFirst+SpecialCount) { return Id; }
		}
		return INDEX_NONE;
	}

	bool FSimulation::CanSpecialize() const
	{
		return State==EState::Choice && !FirstWaveDraft() && Specialization()==INDEX_NONE;
	}

	const TCHAR* FSimulation::ComboHint(int32 Candidate) const
	{
		// The stronger interaction gets the space when two owned cards fit.
		// Text is symmetric in pick order. No bonus exists just for owning a pair.
		struct FPair
		{
			EPerk Left, Right;
			const TCHAR* Tip;
		};
		static constexpr FPair Tips[]={
			{EPerk::SplitShot,EPerk::HeavyShot,TEXT("两侧的小弹也会变大")},
			{EPerk::SplitShot,EPerk::SeekingShot,TEXT("两侧的小弹也能追踪")},
			{EPerk::HeavyShot,EPerk::SeekingShot,TEXT("大号弹也能转弯追踪")},
			{EPerk::FalconPierce,EPerk::HeavyShot,TEXT("大号主弹也能贯穿")},
			{EPerk::GeminiBounce,EPerk::HeavyShot,TEXT("更大的金币也能弹向下一只")},
			{EPerk::TideStorm,EPerk::HeavyShot,TEXT("水龙卷更大，也停得更久")},
			{EPerk::Orbit,EPerk::HeavyShot,TEXT("两片护刃也会变大")},
			{EPerk::Trail,EPerk::HeavyShot,TEXT("火路也会变宽")},
			{EPerk::Thunder,EPerk::HeavyShot,TEXT("大号主弹的落雷更强")},
			{EPerk::Drone,EPerk::Fast,TEXT("支援机也会打得更快")}
		};
		for (const FPair& Hint:Tips)
		{
			if ((Candidate==int32(Hint.Left) && Has(Hint.Right)) ||
				(Candidate==int32(Hint.Right) && Has(Hint.Left))) { return Hint.Tip; }
		}
		return TEXT("");
	}

	bool FSimulation::ChooseSpecial(int32 Slot)
	{
		if (Slot<0 || Slot>=SpecialCount || Slot!=int32(Current) || !CanSpecialize()) { return false; }
		ApplyCard(SpecialFirst+Slot);
		return true;
	}

	void FSimulation::ApplyCard(int32 Id)
	{
		const int32 Existing=Owned.IndexOfByKey(Id);
		if (Existing!=INDEX_NONE)
		{
			++ExtraRanks[Id];
			Owned.RemoveAt(Existing);
		}
		Owned.Add(Id);
		if (Id==int32(EPerk::Foam)) { Restore(30); }
		if (Id==int32(EPerk::Night)) { MaxHP+=35; HP+=35; }
		Event(EPulse::Pick);
		if (FirstWaveDraft())
		{
			Stats.OpeningCard=Id;
			bRequest=false;
			State=EState::Between;
			Delay=.65f;
			return;
		}
		if (Room>=0 && Room<CampaignRooms) { Stats.Cards[Room]=Id; }
		Enter(Room+1);
	}

	void FSimulation::Equip(ETool NewTool)
	{
		if (!bShowroom || !Playing() || NewTool==Current || int32(NewTool)>=UE_ARRAY_COUNT(Ammo)) { return; }
		const int32 Interrupted=Refill>0?2:0;
		Stats.Cancelled+=Interrupted!=0;
		Current=NewTool;
		LastFilled=100;
		Refill=0;
		SwitchDelay=.22f;
		Wait=FMath::Max(Wait,SwitchDelay);
		LastFire=100;
		Event(EPulse::Switch,Input.Origin,0,Interrupted);
	}

	FName FSimulation::Port() const
	{
		// Resolve the artist-authored pivot before the current charge is spent.
		// The first coin leaves L, the second R. Refill always restores L.
		if (Current==ETool::Gemini) { return Count()==1 ? TEXT("Gemini_SunR") : TEXT("Gemini_SunL"); }
		return Current==ETool::Tide ? TEXT("Tide_Port") : TEXT("Falcon_Port");
	}

	void FSimulation::ResolvePort()
	{
		if (Current!=ETool::Gemini) { return; }
		const auto& Side=(Count()==1 ? Input.TwinRight : Input.TwinLeft);
		if (Side.IsSet()) { Input.Origin=Side.GetValue(); }
	}

	void FSimulation::EndActions()
	{
		FirePatches.Reset();
		bTrailStarted=false;
		TrailTravel=0;
		Refill=SwitchDelay=Wait=0;
		LastFire=LastFilled=100;
		Flights.Reset();
	}

	float FSimulation::Direct(float Base,const FParcel& To,bool bCore) const
	{
		float D=Base*(1.f+.15f*Rank(EPerk::Power)+(bCore?.65f+.35f*Rank(EPerk::Precision):0.f));
		if (Has(EPerk::Close) && FVector::DistSquared2D(Input.Hero,To.Pos)<=900.*900.) { D*=1.35f; }
		if (!bCore && To.Type==EKind::Crab && To.Act!=EAct::Rest) { D*=.55f; }
		return D;
	}

	bool FSimulation::RushFirstAvailable() const
	{
		return bExpress && Room==2 && State==EState::Fight && Wave==0 && Stats.Kills==RoomStartKills &&
			Mobs.ContainsByPredicate([](const FParcel& P){ return P.Alive() && P.Type==EKind::Rush; });
	}

	int32 FSimulation::RushScore() const
	{
		if (!bExpress) { return 0; }
		return Room==2 && bRushFirst?500:300;
	}

	int32 FSimulation::Remaining() const
	{
		int32 CountLive=0;
		for (const auto& P:Mobs) { CountLive+=P.Alive(); }
		return CountLive;
	}

	const FParcel* FSimulation::Boss() const
	{
		for (const auto& P:Mobs) { if (P.Alive() && P.Type==EKind::Boss) { return &P; } }
		return nullptr;
	}

	FFeedback& FSimulation::Event(EPulse What,const FVector& At,float Amount,int32 Who,EKind From,const FVector& End)
	{
		Events.Add({What,At,End,Who,Amount,From,Current});
		Events.Last().EffectTime=Age;
		return Events.Last();
	}
}
