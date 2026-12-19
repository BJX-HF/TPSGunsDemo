#include "ShiftRules.h"
#include "ShiftBalance.h"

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
			{TEXT("跑单仔"),TEXT("Runner"),Balance::Life[0],55,152,FVector(44,0,60),22,Balance::Pace[0],FColor(255,132,46)},
			{TEXT("扫码蜂"),TEXT("Bee"),Balance::Life[1],62,122,FVector(47,0,48),25,Balance::Pace[1],FColor(255,193,44)},
			{TEXT("投递鲸"),TEXT("Whale"),Balance::Life[2],88,194,FVector(77,0,96),34,Balance::Pace[2],FColor(163,108,255)},
			{TEXT("推车蟹"),TEXT("Crab"),Balance::Life[3],100,182,FVector(76,0,95),30,Balance::Pace[3],FColor(30,240,186)},
			{TEXT("退货总机"),TEXT("Boss"),Balance::Life[4],205,486,FVector(141,0,208),64,Balance::Pace[4],FColor(255,61,83)},
			{TEXT("红蜂"),TEXT("Rush"),Balance::Life[5],62,122,FVector(47,0,48),25,Balance::Pace[5],FColor(255,68,86)},
			{TEXT("滑轮仔"),TEXT("Skater"),Balance::Life[6],46,110,FVector(36,0,55),20,Balance::Pace[6],FColor(255,146,73)},
			{TEXT("双管鸥"),TEXT("Fork"),Balance::Life[7],58,154,FVector(46,0,83),24,Balance::Pace[7],FColor(83,190,255)},
			{TEXT("破门牛"),TEXT("Ram"),Balance::Life[8],94,214,FVector(76,0,119),32,Balance::Pace[8],FColor(255,70,116)}
		};
		static_assert(UE_ARRAY_COUNT(Types)==KindCount && UE_ARRAY_COUNT(Balance::Life)==KindCount &&
			UE_ARRAY_COUNT(Balance::Pace)==KindCount);
		return Types[int32(Id)];
	}

	const TCHAR* FParcel::MeshName() const
	{
		if (Type!=EKind::Boss || BossForm==EBossForm::Sorter) { return Kind(Type).Mesh; }
		return BossForm==EBossForm::Press?TEXT("Press"):TEXT("Overlord");
	}

	const TCHAR* FParcel::DisplayName() const
	{
		if (Type!=EKind::Boss || BossForm==EBossForm::Sorter) { return Kind(Type).Name; }
		return BossForm==EBossForm::Press?TEXT("重压机"):TEXT("终班监工");
	}

	const FCard& Card(int32 Id)
	{
		static const FCard Deck[] = {
			{TEXT("近距增伤"),TEXT("直击9米内的敌人"),TEXT("伤害提高35%")},
			{TEXT("快速连射"),TEXT("射击间隔缩短22%"),TEXT("换弹时间缩短15%")},
			{TEXT("过关护盾"),TEXT("立即获得30点护盾"),TEXT("每过一关再得15点")},
			{TEXT("生命提升"),TEXT("每级生命上限增加35点"),TEXT("每级同时恢复35点生命")},
			{TEXT("伤害减免"),TEXT("受到的伤害减少18%"),TEXT("对护盾和生命都有效")},
			{TEXT("分叉弹"),TEXT("每级多1束侧弹，最多10束"),TEXT("向外画弧，4米后平行飞行")},
			{TEXT("大号弹"),TEXT("每级尺寸+50%，不增加伤害"),TEXT("双曜的溅射范围也会扩大")},
			{TEXT("追踪弹"),TEXT("全弹追踪，瞄准弱点才追弱点"),TEXT("本局子弹伤害永久降低70%")},
			{TEXT("贯穿弹"),TEXT("每级多穿1只，最多5只"),TEXT("每次保留上次55%伤害")},
			{TEXT("弹跳弹"),TEXT("每级多弹1只，最多5只"),TEXT("每次保留上次50%伤害")},
			{TEXT("连锁闪电"),TEXT("击中后电向6米内另一敌"),TEXT("每级多跳1次，最多5次")},
			{TEXT("击杀爆炸"),TEXT("击败敌人，周围3米爆炸"),TEXT("每级60伤害，爆炸不连锁")},
			{TEXT("屏障"),TEXT("每关挡住第一次受伤"),TEXT("进入下一关时恢复")},
			{TEXT("火力提升"),TEXT("每级直击伤害+15%"),TEXT("按基础伤害计算")},
			{TEXT("弱点增伤"),TEXT("命中弱点时额外增伤"),TEXT("每级增加35%基础伤害")},
			{TEXT("过关修补"),TEXT("过关时额外恢复生命"),TEXT("每级恢复6点")},
			{TEXT("旋转护刃"),TEXT("每级多1片护刃，最多6片"),TEXT("绕身旋转，接触造成38伤害")},
			{TEXT("火焰脚印"),TEXT("移动留下3秒火路，最多5级"),TEXT("升级提高伤害、范围和时长")},
			{TEXT("弱点落雷"),TEXT("主弹命中弱点立刻落雷"),TEXT("升级增加伤害和范围")},
			{TEXT("支援机"),TEXT("跟随射击12米内的敌人"),TEXT("每级多1架，最多5架")},
			{TEXT("自动炮台"),TEXT("按E在前方架设固定炮台"),TEXT("每级多1座，最多10座")},
			{TEXT("吸血"),TEXT("每级吸取实际伤害的0.5%"),TEXT("每级每秒最多回2点生命")},
			{TEXT("狂暴"),TEXT("每发攻速+6%/8%/10%"),TEXT("最多4发，停火2.2秒重置")},
			{TEXT("弹匣扩容"),TEXT("每级弹容+基础值的50%"),TEXT("立刻补入新增弹药，最多4级")},
			{TEXT("攻速提升"),TEXT("每级攻速+15%，最多5级"),TEXT("只加快自己的射击")},
			{TEXT("尖刺护盾"),TEXT("受伤时反击攻击者"),TEXT("反伤为实扣的3/6/9倍")},
			{TEXT("护盾球"),TEXT("击杀掉球率8%/12%/16%"),TEXT("靠近拾取，恢复5点护盾")},
			{TEXT("霜冻弹"),TEXT("直击有3%/5%/7%概率"),TEXT("冻结普通敌人1.2秒")},
			{TEXT("召唤火力"),TEXT("每级召唤伤害提高25%"),TEXT("支援机和炮台生效")},
			{TEXT("召唤攻速"),TEXT("每级召唤攻速提高20%"),TEXT("支援机和炮台生效")},
			{TEXT("召唤跳弹"),TEXT("每级多弹向1个敌人"),TEXT("6米内，每跳保留50%伤害")}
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
		switch(ArenaIndex(Room))
		{
		case 0:
			Wall(-260,-590,140,255);
			Wall(400,520,145,275);
			break;
		case 1:
			Wall(-400,440,265,135);
			Wall(385,-405,270,135);
			Wall(700,750,130,170);
			break;
		case 2:
			Wall(-420,0,145,285);
			Wall(470,-900,190,125);
			Wall(470,900,190,125);
			break;
		case 3:
			Wall(-450,-865,190,115);
			Wall(-450,865,190,115);
			break;
		}
		return Result;
	}

	float HealthScale(int32 Room,EKind Type)
	{
		if (IsBossRoom(Room) && Type==EKind::Boss)
		{
			return Balance::BossLife[Room/5]/Kind(Type).Life;
		}
		if (Room<CampaignRooms)
		{
			const float Growth=1.f+Balance::HealthPerRoom*FMath::Max(Room,0);
			return Room>=0 && Room<5?Growth*Balance::EarlyHealthScale:Growth;
		}
		const float N=float(Room-CampaignRooms+1);
		// Anchor the endless curve to the final non-boss opponent, then accelerate.
		return 1.f+Balance::HealthPerRoom*(CampaignRooms-1)+
			Balance::EndlessHealthLinear*N+Balance::EndlessHealthQuadratic*N*N;
	}

	float DamageScale(int32 Room)
	{
		if (Room<CampaignRooms) { return 1.f+.018f*FMath::Max(Room-2,0); }
		return 1.22f+.035f*float(Room-CampaignRooms+1);
	}

	TArray<EKind> WaveList(int32 Room,int32 Wave)
	{
		if (IsBossRoom(Room) && Wave==0) { return {EKind::Boss,EKind::Runner,EKind::Runner}; }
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
		const int32 Original=Group.Runners+Group.Bees+Group.Whales+Group.Crabs;
		Types.Reserve(Original*3);
		for (int32 I=0;I<Group.Runners;++I) { Types.Add(EKind::Runner); }
		for (int32 I=0;I<Group.Bees;++I) { Types.Add(EKind::Bee); }
		for (int32 I=0;I<Group.Whales;++I) { Types.Add(EKind::Whale); }
		for (int32 I=0;I<Group.Crabs;++I) { Types.Add(EKind::Crab); }
		// Preserve the original variety. The extra two thirds are primarily light melee
		// contacts. In particular, three times the bodies must not mean triple bombardment.
		for (int32 I=0;I<Original*2;)
		{
			if (I%8==0 && I+3<=Original*2)
			{
				Types.Append({EKind::Skater,EKind::Skater,EKind::Skater});
				I+=3;
				continue;
			}
			const bool bElite=Room>=3 && I==6 && (!IsBossRoom(Room) || Room>=9);
			const bool bFork=Room>=1 && I%8==4;
			Types.Add(bElite?EKind::Ram:bFork?EKind::Fork:EKind::Runner);
			++I;
		}
		check(Types.Num()==Original*3);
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
		StartingTool=Current=Initial;
		bShowroom=bPreview;
		Event(EPulse::Start);
		Enter(0);
	}

	bool FSimulation::StartEndless()
	{
		if (!CanStartEndless()) { return false; }
		bRequest=false;
		Enter(CampaignRooms);
		return true;
	}

	void FSimulation::Enter(int32 ZoneIndex)
	{
		Room=FMath::Max(0,ZoneIndex);
		Wave=0;
		BossFlags=0;
		BossPick=0;
		bBossDown=false;
		bExpress=bRequest && !IsEndless();
		bBarrierReady=Has(EPerk::Barrier);
		bRushFirst=false;
		RoomStartKills=Stats.Kills;
		bRequest=false;
		// Only room clocks restart. Rebase support fire onto the next room's time line.
		for (float& Ready:DroneReady) { Ready=FMath::Max(0.f,Ready-Age); }
		for (FTurret& T:Turrets)
		{
			T.Ready=FMath::Max(0.f,T.Ready-Age);
			T.Born-=Age;
		}
		TurretReady=FMath::Max(0.f,TurretReady-Age);
		Delay=NextWhaleAt=0;
		Age=0;
		TrailTravel=0;
		bTrailStarted=false;
		FirePatches.Reset();
		Flights.Reset();
		Mobs.Reset();
		Pending.Reset();
		WeaponCard.Reset();
		PrepareArena();
		State=EState::Fight;
		SpawnWave();
	}

	static constexpr EPerk StarterBuilds[]={EPerk::Drone,EPerk::Arc,EPerk::Turret};

	int32 FSimulation::BuildRank() const
	{
		for (const EPerk Perk:StarterBuilds)
		{
			if (Stats.BuildCard==int32(Perk)) { return Rank(Perk); }
		}
		return 0;
	}

	int32 OpeningId(int32 Seed,int32 Slot)
	{
		FSimulation Preview;
		if (Slot<0 || Slot>=int32(UE_ARRAY_COUNT(Preview.Offer))) { return INDEX_NONE; }
		Preview.Seed=Seed;
		Preview.State=EState::Choice;
		Preview.BeginDraft();
		return Preview.Offer[Slot];
	}

	int32 FSimulation::DraftWeight(EPerk Perk) const
	{
		if (Rank(Perk)>=RankLimit(int32(Perk))) { return 0; }
		const int32 Weight=Has(Perk)?16:Perk==EPerk::SeekingShot?1:4;
		const bool bSupport=Perk==EPerk::Drone || Perk==EPerk::Turret;
		const bool bUpgrade=Perk==EPerk::SummonPower || Perk==EPerk::SummonHaste || Perk==EPerk::SummonBounce;
		if (!bSupport && !bUpgrade) { return Weight; }
		if (Has(EPerk::Drone) || Has(EPerk::Turret)) { return 2*Weight; }
		return bUpgrade?0:Weight;
	}

	void FSimulation::RollRanks()
	{
		// Separate the opening, starter and clear pages in room zero, and both boss rewards.
		// Slot-local streams keep one-off cards from shifting another card's quality.
		const uint32 Page=FirstWaveDraft()?1u:BuildDraft()?2u:BossPick==2?3u:0u;
		const uint32 Deal=HashCombine(uint32(Seed)^0x52414e4bu,uint32(Room),Page,uint32(Rerolls));
		for (int32 Slot=0;Slot<int32(UE_ARRAY_COUNT(Offer));++Slot)
		{
			OfferRanks[Slot]=1;
			if (!Stackable(Offer[Slot])) { continue; }
			FRandomStream Quality{int32(HashCombine(Deal,uint32(Slot)))};
			const int32 Roll=Quality.RandRange(1,10);
			OfferRanks[Slot]=Roll<=6?1:Roll<=9?2:3;
		}
	}

	int32 FSimulation::OfferGain(int32 Slot) const
	{
		if (Slot<0 || Slot>=int32(UE_ARRAY_COUNT(Offer))) { return 0; }
		const int32 Id=Offer[Slot];
		if (Id<0 || Id>=CardCount) { return 0; }
		const int32 RemainingRanks=RankLimit(Id)-Rank(EPerk(Id));
		return FMath::Clamp(OfferRanks[Slot],0,FMath::Clamp(RemainingRanks,0,3));
	}

	void FSimulation::BeginDraft()
	{
		Tickets=1;
		Rerolls=0;
		OfferCards();
	}

	void FSimulation::OfferCards()
	{
		const bool bAgain=Rerolls>0;
		constexpr int32 OfferCount=UE_ARRAY_COUNT(Offer);
		static constexpr EPerk Projectile[]={EPerk::SplitShot,EPerk::HeavyShot,EPerk::SeekingShot,EPerk::Pierce,EPerk::Bounce};
		static_assert(UE_ARRAY_COUNT(StarterBuilds)==OfferCount);
		if (StarterPage())
		{
			// Unlike a normal page, the unchosen starter builds remain fresh in the pool.
			for (int32 I=0;I<OfferCount;++I) { Offer[I]=int32(StarterBuilds[I]); }
			RollRanks();
			return;
		}

		static constexpr EPerk OpeningEffects[]={EPerk::SplitShot,EPerk::HeavyShot,EPerk::SeekingShot,EPerk::Pierce,EPerk::Bounce,EPerk::Arc,EPerk::DeathBurst};
		static constexpr EPerk Effects[]={EPerk::SplitShot,EPerk::HeavyShot,EPerk::SeekingShot,EPerk::Pierce,EPerk::Bounce,EPerk::Arc,EPerk::DeathBurst,
			EPerk::Orbit,EPerk::Trail,EPerk::Thunder,EPerk::Drone,EPerk::Turret,EPerk::Frost};
		static constexpr EPerk Offense[]={EPerk::Fast,EPerk::Close,EPerk::Power,EPerk::Precision,
			EPerk::Frenzy,EPerk::Magazine,EPerk::Haste,EPerk::SummonPower,EPerk::SummonHaste,EPerk::SummonBounce};
		static constexpr EPerk Defense[]={EPerk::Foam,EPerk::Night,EPerk::Cover,EPerk::Barrier,EPerk::Repair,
			EPerk::Leech,EPerk::Thorns,EPerk::ShieldOrb};
		static_assert(UE_ARRAY_COUNT(Effects)+UE_ARRAY_COUNT(Offense)+UE_ARRAY_COUNT(Defense)==CardCount);
		// Only the draft consumes this stream, so effects and firing cannot change the deal.
		// Three separate decisions share room zero. Paid rolls need distinct seeds
		// even though their free allowance is always zero.
		const uint32 StageSalt=FirstWaveDraft()?0x4f1bbcdcu:BuildDraft()?0x85ebca6bu:BossPick==2?0xc2b2ae35u:0u;
		const uint32 DraftSalt=123u+StageSalt+uint32(Rerolls)*0x9e3779b9u;
		uint32 DraftSeed=uint32(Seed)+uint32(Room)*1337u+DraftSalt;
		if (StageSalt!=0u || bAgain)
		{
			// A fixed offset alone leaves the stream's first draw correlated with
			// later rooms. Mix the new decisions, preserving normal clear seeds.
			DraftSeed=(DraftSeed^(DraftSeed>>16))*0x85ebca6bu;
			DraftSeed=(DraftSeed^(DraftSeed>>13))*0xc2b2ae35u;
			DraftSeed^=DraftSeed>>16;
		}
		FRandomStream Stream{int32(DraftSeed)};
		TArray<int32,TInlineAllocator<OfferCount>> Next;
		// Draw by integer tickets without replacement. Never consume the encounter stream.
		const auto Pick=[&](const auto& Pool,bool bNewOnly=false,int32 Except=INDEX_NONE)
		{
			if (Next.Num()==OfferCount) { return false; }
			int32 Total=0;
			struct FCandidate { int32 Id,End; };
			TArray<FCandidate,TInlineAllocator<CardCount>> Available;
			for (const EPerk Perk:Pool)
			{
				const int32 Id=int32(Perk);
				if (Perk==EPerk::Frost && Room==0) { continue; }
				if (Perk==EPerk::Turret && Room<2 && !Has(Perk)) { continue; }
				const bool bOld=bAgain && (Id==Offer[0] || Id==Offer[1] || Id==Offer[2]);
				const int32 Weight=DraftWeight(Perk);
				if (!Weight || bOld || Id==Except || (bNewOnly && Has(Perk)) || Next.Contains(Id)) { continue; }
				Total+=Weight;
				Available.Add({Id,Total});
			}
			if (!Total) { return false; }
			const int32 Roll=Stream.RandRange(0,Total-1);
			for (const FCandidate& CardSlot:Available)
			{
				if (Roll<CardSlot.End) { Next.Add(CardSlot.Id); return true; }
			}
			checkNoEntry();
			return false;
		};

		const bool bRegularClear=!bAgain && BossPick!=2 && !InWaveDraft();
		if (Room==4 && bRegularClear)
		{
			int32 Held=0;
			for (const EPerk Perk:Projectile) { Held+=Has(Perk); }
			if (Held==1) { Pick(Projectile,true); }
		}
		const int32 UpgradeId=Room==0 && bRegularClear && BuildRank()>0?Stats.BuildCard:INDEX_NONE;
		if (Room==0) { Pick(OpeningEffects,false,UpgradeId); }
		if (Next.IsEmpty()) { Pick(Effects); }
		if (UpgradeId!=INDEX_NONE)
		{
			// The opening pair can grow immediately, alongside a different effect and
			// a survival choice. Keep one draft stream draw per slot for seed stability.
			const EPerk Upgrade[]={EPerk(UpgradeId)};
			Pick(Upgrade);
		}
		// Every other clear keeps an effect and a survival choice while offering
		// one more copy of the player's most recent build. Rerolls return to the pool.
		if (bRegularClear && Room>=3 && Room%2==1)
		{
			for (int32 I=Owned.Num()-1;I>=0;--I)
			{
				const int32 Id=Owned[I];
				const EPerk P=EPerk(Id);
				if ((P==EPerk::Arc || P==EPerk::Thunder || P==EPerk::Drone || P==EPerk::Turret) &&
					Rank(P)<RankLimit(Id) && !Next.Contains(Id))
				{
					Next.Add(Id);
					break;
				}
			}
		}
		if (Next.Num()<2) { Pick(Offense); }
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
		RollRanks();
	}

	bool FSimulation::FirstWaveDraft() const
	{
		return Room==0 && Wave==0 && Stats.OpeningCard==INDEX_NONE &&
			(State==EState::Cleared || State==EState::Choice);
	}

	bool FSimulation::BuildDraft() const
	{
		return Room==0 && Wave==0 && Stats.OpeningCard!=INDEX_NONE && Stats.BuildCard==INDEX_NONE &&
			(State==EState::Cleared || State==EState::Choice);
	}

	float FSimulation::RerollCost() const
	{
		return Tickets>0?0.f:FMath::Clamp(HP-1.f,0.f,10.f);
	}

	bool FSimulation::CanReroll() const
	{
		return State==EState::Choice && (Tickets>0 || HP>1.f);
	}

	bool FSimulation::Reroll()
	{
		if (!CanReroll()) { return false; }
		if (Tickets>0) { Tickets=0; }
		else { HP=FMath::Max(1.f,HP-RerollCost()); }
		++Rerolls;
		OfferCards();
		Event(EPulse::Sort);
		return true;
	}

	bool FSimulation::Choose(int32 Which)
	{
		if (State!=EState::Choice || Which<0 || Which>=int32(UE_ARRAY_COUNT(Offer))) { return false; }
		const int32 Id=Offer[Which];
		const int32 Gain=OfferGain(Which);
		if (Gain<=0 || !DraftWeight(EPerk(Id)) || (StarterPage() && Id!=int32(StarterBuilds[Which]))) { return false; }
		ApplyCard(Id,Gain);
		return true;
	}

	const TCHAR* FSimulation::ComboHint(int32 Candidate) const
	{
		// Show one concrete action on the card. The paired rules work in either pick order.
		struct FPair
		{
			EPerk Left, Right;
			const TCHAR* Tip;
		};
		static constexpr FPair Tips[]={
			{EPerk::SplitShot,EPerk::Drone,TEXT("每架支援机同时多打一只")},
			{EPerk::SplitShot,EPerk::Arc,TEXT("闪电从击中处多分一路")},
			{EPerk::SplitShot,EPerk::Turret,TEXT("每座炮台同时多打一只")},
			{EPerk::HeavyShot,EPerk::Drone,TEXT("支援弹会溅射周围敌人")},
			{EPerk::HeavyShot,EPerk::Arc,TEXT("闪电在末端向四周放电")},
			{EPerk::HeavyShot,EPerk::Turret,TEXT("炮台弹会溅射周围敌人")},
			{EPerk::SeekingShot,EPerk::Drone,TEXT("支援机开火时能拦截来弹")},
			{EPerk::SeekingShot,EPerk::Arc,TEXT("闪电能击碎附近一发来弹")},
			{EPerk::SeekingShot,EPerk::Turret,TEXT("炮台开火时能拦截来弹")},
			{EPerk::SplitShot,EPerk::HeavyShot,TEXT("每束侧弹也会变大")},
			{EPerk::SplitShot,EPerk::SeekingShot,TEXT("主弹和侧弹各自追踪")},
			{EPerk::HeavyShot,EPerk::SeekingShot,TEXT("大号弹也能转弯追踪")},
			{EPerk::Pierce,EPerk::HeavyShot,TEXT("大号主弹也能贯穿")},
			{EPerk::Bounce,EPerk::HeavyShot,TEXT("大号主弹能弹向下一只")},
			{EPerk::Pierce,EPerk::Bounce,TEXT("先贯穿，再弹向其他敌人")},
			{EPerk::Orbit,EPerk::HeavyShot,TEXT("绕身护刃也会变大")},
			{EPerk::Trail,EPerk::HeavyShot,TEXT("火路也会变宽")},
			{EPerk::Thunder,EPerk::HeavyShot,TEXT("大号主弹命中弱点也能落雷")},
			{EPerk::Drone,EPerk::Fast,TEXT("每架支援机都打得更快")},
			{EPerk::Turret,EPerk::Fast,TEXT("每座炮台都打得更快")},
			{EPerk::Arc,EPerk::Thunder,TEXT("弱点同时触发落雷和连锁")}
		};
		if (Has(EPerk(Candidate)))
		{
			switch (EPerk(Candidate))
			{
			case EPerk::SplitShot: return TEXT("每级多一束侧弹");
			case EPerk::HeavyShot: return Current==ETool::Gemini?TEXT("每级尺寸和溅射半径+基础值的50%"):TEXT("每级尺寸+基础值的50%");
			case EPerk::Pierce: return TEXT("每级多穿一个敌人");
			case EPerk::Bounce: return TEXT("每级多弹一个敌人");
			case EPerk::Trail: return TEXT("每级每跳加8点，火路更宽更久");
			case EPerk::Orbit: return TEXT("每级多一片护刃");
			case EPerk::Leech: return TEXT("每级每秒回血上限加2点");
			case EPerk::Frenzy: return TEXT("每升一级，每发攻速增幅加2%");
			case EPerk::Magazine: return TEXT("每级加基础弹容的50%");
			case EPerk::Haste: return TEXT("每级攻速提高15%");
			case EPerk::Thorns: return TEXT("每级多反弹3倍实扣伤害");
			case EPerk::ShieldOrb: return TEXT("每升一级，护盾球掉率加4%");
			case EPerk::Frost: return TEXT("每升一级，冻结概率加2%");
			case EPerk::SummonPower: return TEXT("每级召唤基础伤害加25%");
			case EPerk::SummonHaste: return TEXT("每级召唤攻速提高20%");
			case EPerk::SummonBounce: return TEXT("每级召唤弹多跳一次");
			default: break;
			}
		}
		if (Candidate==int32(EPerk::Drone) && Has(EPerk::Drone)) { return TEXT("每级多带一架支援机"); }
		if (Candidate==int32(EPerk::Arc) && Has(EPerk::Arc)) { return TEXT("每级闪电多跳一个敌人"); }
		if (Candidate==int32(EPerk::Turret) && Has(EPerk::Turret)) { return TEXT("每级多摆一座炮台"); }
		if (Candidate==int32(EPerk::Thunder) && Has(EPerk::Thunder)) { return TEXT("每级落雷增加20%主弹伤害"); }
		for (const FPair& Hint:Tips)
		{
			if ((Candidate==int32(Hint.Left) && Has(Hint.Right)) ||
				(Candidate==int32(Hint.Right) && Has(Hint.Left))) { return Hint.Tip; }
		}
		return TEXT("");
	}

	void FSimulation::GrantRanks(int32 Id,int32 Gain)
	{
		if (Id<0 || Id>=CardCount || Gain<=0) { return; }
		const int32 Before=Rank(EPerk(Id));
		Gain=FMath::Min(Gain,RankLimit(Id)-Before);
		if (Gain<=0) { return; }
		const int32 OldCapacity=Capacity();
		ExtraRanks[Id]=Before+Gain-1;
		Owned.RemoveSingle(Id);
		Owned.Add(Id);
		Stats.DroneCount=DroneCount();
		Stats.ArcCount=ArcCount();
		Stats.TurretCount=TurretCount();
		Stats.BuildRank=BuildRank();
		if (Id==int32(EPerk::Foam)) { Restore(30); }
		if (Id==int32(EPerk::Barrier)) { bBarrierReady=true; }
		if (Id==int32(EPerk::Night)) { MaxHP+=35.f*Gain; HP+=35.f*Gain; }
		// Keep the number already spent, even in the middle of a reload.
		if (Id==int32(EPerk::Magazine)) { Count()+=Capacity()-OldCapacity; }
	}

	void FSimulation::ApplyCard(int32 Id,int32 Gain)
	{
		GrantRanks(Id,Gain);
		Event(EPulse::Pick);
		if (InWaveDraft())
		{
			if (FirstWaveDraft())
			{
				Stats.OpeningCard=Id;
				Stats.IntroTime=Stats.Time;
			}
			else
			{
				Stats.BuildCard=Id;
				Stats.BuildRank=BuildRank();
				Stats.BuildTime=Stats.Time;
			}
			bRequest=false;
			State=EState::Between;
			Delay=.65f;
			return;
		}
		if (BossPick==2)
		{
			Stats.BossCards[Room/5]=Id;
			BossPick=0;
			if (Room==CampaignRooms-1)
			{
				State=EState::Victory;
				Event(EPulse::Win);
				return;
			}
		}
		else if (Room>=0 && Room<CampaignRooms)
		{
			Stats.Cards[Room]=Id;
			if (BossPick==1)
			{
				// Stay in Choice. The first card is now owned and participates in
				// normal upgrade weighting on a fresh, independently rerollable page.
				BossPick=2;
				BeginDraft();
				return;
			}
		}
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

	int32 FSimulation::Capacity(ETool Device) const
	{
		const int32 Base=Tool(Device).Capacity;
		return Base+Base*Rank(EPerk::Magazine)/2;
	}

	int32 FSimulation::Capacity() const
	{
		return Capacity(Current);
	}

	int32 FSimulation::FrenzyCount() const
	{
		return LastFire<2.2f && Has(EPerk::Frenzy)?FMath::Min(FrenzyShots,4):0;
	}

	float FSimulation::FrenzyStep() const
	{
		const int32 Level=Rank(EPerk::Frenzy);
		return Level>0?.04f+.02f*Level:0.f;
	}

	float FSimulation::Interval() const
	{
		const float Rate=1.f+.15f*Rank(EPerk::Haste)+FrenzyCount()*FrenzyStep();
		return Tool(Current).Interval*(Has(EPerk::Fast)?.78f:1.f)/Rate;
	}

	FName FSimulation::Port() const
	{
		// Resolve the artist-authored pivot before the current charge is spent.
		// The first coin leaves L, the second R. Refill always restores L.
		if (Current==ETool::Gemini) { return RightCoin() ? TEXT("Gemini_SunR") : TEXT("Gemini_SunL"); }
		return Current==ETool::Tide ? TEXT("Tide_Port") : TEXT("Falcon_Port");
	}

	void FSimulation::ResolvePort()
	{
		if (Current!=ETool::Gemini) { return; }
		const auto& Side=RightCoin()?Input.TwinRight:Input.TwinLeft;
		if (Side.IsSet()) { Input.Origin=Side.GetValue(); }
	}

	void FSimulation::EndActions()
	{
		for (FParcel& P:Mobs)
		{
			if (P.Type==EKind::Boss && (P.Act==EAct::Cast || P.Act==EAct::Tell)) { P.Action(EAct::Rest,.32f); }
		}
		FirePatches.Reset();
		bTrailStarted=false;
		TrailTravel=0;
		Refill=SwitchDelay=Wait=0;
		LastFire=LastFilled=100;
		Flights.Reset();
		WeaponCard.Reset();
		ShieldOrbs.Reset();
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
		int32 CountLive=Pending.Num();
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
