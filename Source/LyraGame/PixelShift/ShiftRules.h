// Pure simulation shared by the UE stage, automated rule tests and balance trials.
#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

namespace Shift
{
	constexpr float SweepRange=1100.f;
	constexpr float DangerRadius=260.f;
	constexpr float TagSpeed=16500.f;
	constexpr float CoinSpeed=3400.f;
	constexpr int32 CampaignRooms=15;
	constexpr int32 EndlessMobCap=16;
	constexpr float VortexSpeed=1800.f;
	constexpr float VortexBrakeTime=1.f/15.f;
	constexpr float WaveSpan=SweepRange/VortexSpeed;
	constexpr float VortexHold=1.05f;
	constexpr float VortexPeriod=.25f;
	constexpr float VortexTickScale=.65f;
	constexpr float VortexBaseRadius=145.f;
	constexpr float VortexExtension=.60f;
	constexpr float Widen=0.f; // No expanding fan on older preview meshes.
	constexpr float SplitAngle=14.f;
	constexpr float SideWaveScale=.62f;
	constexpr float HeavyScale=1.6f;
	enum class ETool : uint8 { Falcon, Gemini, Tide };
	enum class EKind : uint8 { Runner, Bee, Whale, Crab, Boss, Rush };
	enum class EState : uint8 { Lobby, Fight, Between, Cleared, Choice, Defeat, Victory };
	enum class EAct : uint8 { Arrive, Chase, Tell, Lunge, Rest };
	enum class EShot : uint8 { Coin, Bolt, Drop, Tag, Wave };
	enum class EPulse : uint8
	{
		Fire, Miss, Guard, Hurt, Hit, Core, Recall, Link, Burst, Kill, BoxHit, Open, Reload, Switch,
		Wave, Telegraph, Dash, Bee, Land, Alarm, Clear, Lose, Win, Pick, Sort, Start, Special, Explosion
	};
	enum class EPerk : uint8
	{
		Steel, NextDoor, Full, Batch,
		First, Close, Series, Fast,
		Foam, Receipt, Night, Cover,
		ForwardTag, TwinPost, Ebb,
		SplitShot, HeavyShot, SeekingShot,
		FalconPierce, GeminiShockwave, TideStorm,
		Arc, DeathBurst, Barrier, Power, Precision, Repair
	};
	constexpr int32 LegacySpecialFirst=int32(EPerk::ForwardTag);
	constexpr int32 SpecialFirst=int32(EPerk::FalconPierce);
	constexpr int32 SpecialCount=int32(EPerk::TideStorm)-SpecialFirst+1;
	constexpr int32 CardCount=int32(EPerk::Repair)+1;
	constexpr bool Stackable(int32 Id)
	{
		return Id==int32(EPerk::Night) || Id==int32(EPerk::Arc) || Id==int32(EPerk::DeathBurst) ||
			Id==int32(EPerk::Power) || Id==int32(EPerk::Precision) || Id==int32(EPerk::Repair);
	}
	int32 ArenaIndex(int32 Room);
	constexpr bool IsBossRoom(int32 Room) { return Room>=0 && Room<CampaignRooms && Room%5==4; }
	constexpr int32 WavesInRoom(int32 Room) { return Room>=CampaignRooms ? 1 : (IsBossRoom(Room)?3:2); }
	float HealthScale(int32 Room,EKind Type);
	float DamageScale(int32 Room);

	struct FMachine
	{
		const TCHAR* Name;
		const TCHAR* Mesh;
		const TCHAR* Blurb;
		int32 Capacity;
		float Interval;
		float Reload;
		float Base;
		int32 Stamps;
	};

	struct FType
	{
		const TCHAR* Name;
		const TCHAR* Mesh;
		float Life;
		float Radius;
		float Height;
		FVector Eye;
		float Core;
		float Pace;
		FColor Color;
	};

	struct FCard
	{
		const TCHAR* Title;
		const TCHAR* FirstLine;
		const TCHAR* SecondLine;
	};

	struct FBlock
	{
		FVector Center;
		FVector Half;
		float Health; // Negative is permanent. Zero is gone.
		bool Active() const { return Health!=0.f; }
		bool Sealed() const { return Health>0.f; }
	};

	const FMachine& Tool(ETool Id);
	const FType& Kind(EKind Id);
	const FCard& Card(int32 Id);
	const TCHAR* Zone(int32 Index);
	TArray<FBlock> Layout(int32 Room);
	TArray<EKind> WaveList(int32 Room,int32 Wave);

	struct FParcel
	{
		int32 Id=0;
		EKind Type=EKind::Runner;
		FVector Pos=FVector::ZeroVector;
		float Yaw=180;
		float HP=90;
		float MaxHP=0;
		float SlowLeft=0;
		int32 Stamps=0;
		float Age=0;
		float Flash=0;
		float SinceHit=100;
		float Pace=0;
		float Turn=0;
		float Timer=0;
		float Span=1;
		float Ready=0;
		float Repath=0;
		float NoProgress=0;
		float SlipLeft=0;
		FVector ChaseAnchor=FVector::ZeroVector;
		float Hop=0;
		int32 Shots=0;
		EAct Act=EAct::Arrive;
		FVector Target=FVector::ZeroVector;
		FVector Origin=FVector::ZeroVector;
		FVector Waypoint=FVector::ZeroVector;
		FVector CoinPush=FVector::ZeroVector;
		float PushLeft=0;
		bool bHitPlayer=false;

		bool Alive() const { return HP>0; }
		float Progress() const { return 1.f-FMath::Clamp(Timer/Span,0.f,1.f); }
		float Ratio() const { return FMath::Clamp(HP/(MaxHP>0?MaxHP:Kind(Type).Life),0.f,1.f); }
		FVector Heading() const { return FRotator(0,Yaw,0).Vector(); }
		FVector Base() const;
		FVector Center() const;
		FVector Core() const;
		FVector Crown() const { return Base()+FVector(0,0,Kind(Type).Height+18); }
		void Action(EAct Next,float Time) { Act=Next; Timer=Span=FMath::Max(Time,.001f); }
	};

	struct FVortexContact
	{
		int32 Id;
		float NextHit;
	};

	struct FFlight
	{
		int32 Id=0;
		EShot Type=EShot::Bolt;
		EKind Sender=EKind::Bee;
		FVector Pos=FVector::ZeroVector;
		FVector Velocity=FVector::ZeroVector;
		FVector Landing=FVector::ZeroVector;
		float Life=1;
		float Span=1;
		float Damage=0;
		int32 Crate=INDEX_NONE;
		float CrateDistance=0;
		float SpinSide=1;
		float SizeScale=1;
		float Delay=0;
		FVector LaunchAxis=FVector::ZeroVector;
		FVector PiercePoint=FVector::ZeroVector;
		int32 SeekTarget=INDEX_NONE;
		bool bSecondary=false;
		bool bEcho=false;
		bool bSeeking=false;
		bool bSeekCore=false;
		bool bTurned=false;
		bool bPiercing=false;
		bool bShockwave=false;
		bool bStationary=false;
		bool bStorm=false;
		float TravelLeft=0;
		float Travelled=0;
		float BrakeLeft=0;
		float StationaryTime=0;
		int32 CoreTarget=INDEX_NONE;
		TArray<FVortexContact> VortexContacts;
		int32 Touched[4]={};
		int32 Contacts=0;
		bool PlayerCast() const { return Type==EShot::Tag || Type==EShot::Coin || Type==EShot::Wave; }
		bool Crossed(int32 Key) const
		{
			for (int32 i=0;i<Contacts;++i) { if (Touched[i]==Key) { return true; } }
			return false;
		}
		bool Pierced() const { return bPiercing && Contacts>0; }
		float WaveScale() const { return SizeScale*(bSecondary && !bEcho ? SideWaveScale : 1.f); }
		float VortexRadius() const { return VortexBaseRadius*WaveScale(); }
		float Progress() const { return FMath::Clamp(1.f-Life/Span,0.f,1.f); }
	};

	struct FFeedback
	{
		EPulse What;
		FVector Pos;
		FVector End;
		int32 Who;
		float Amount;
		EKind Source;
		ETool Device;
		bool bEbb=false;
		int32 StampEnd=0;
		bool bSecondary=false;
		bool bEcho=false;
		bool bPierced=false;
		int32 FlightId=INDEX_NONE;
		bool bArc=false;
		bool bDeathBurst=false;
		bool bBlocked=false;
		bool bVortexTick=false;
	};

	struct FInput
	{
		// Hero is capsule centre. Ray comes from current camera. Origin is at the visible tool.
		FVector Hero=FVector(-1260,0,92);
		FVector View=FVector(-1530,60,175);
		FVector Ray=FVector::ForwardVector;
		FVector Origin=FVector(-1175,30,134);
		// Snapshot both authored positions so a refill completing in a substep can
		// immediately use the matching, newly lit side under continuous input.
		TOptional<FVector> TwinLeft;
		TOptional<FVector> TwinRight;
		bool bFire=false;
	};

	struct FPick
	{
		FVector Point=FVector::ZeroVector;
		float Distance=10000;
		int32 Mob=INDEX_NONE;
		int32 Box=INDEX_NONE;
		bool bCore=false;
	};

	struct FStats
	{
		int32 Fired[3]={0,0,0};
		int32 Hits[3]={0,0,0};
		int32 Recalls=0;
		int32 Early=0;
		int32 Quick=0;
		int32 Cancelled=0;
		int32 Filled=0;
		int32 Queued=0;
		int32 Multi=0;
		int32 Returned=0;
		int32 MaxBatch=0;
		int32 Kills=0;
		int32 Seals=0;
		int32 Criticals=0;
		int32 Hurt=0;
		int32 Attacks[6]={};
		int32 AttackHits[6]={};
		float AttackDamage[6]={};
		float DamageTaken=0;
		int32 Stalls=0;
		int32 Explosions=0;
		int32 Rushes=0;
		int32 RushPoints=0;
		int32 RushPairs=0;
		int32 SpecialPosts=0;
		int32 SpecialStamps=0;
		int32 SpecialBursts=0;
		float SpecialDamage=0;
		int32 SplitFlights=0;
		int32 HeavyFlights=0;
		int32 SeekingTurns=0;
		int32 SeekingHits=0;
		int32 PierceHits=0;
		int32 Shockwaves=0;
		int32 EchoFlights=0;
		int32 EchoHits=0;
		int32 SecondaryHits=0;
		float PierceDamage=0;
		float ShockwaveDamage=0;
		float EchoDamage=0;
		float SecondaryDamage=0;
		int32 Score=0;
		float StampDamage=0;
		float Damage=0;
		float Time=0;
		float Seconds[CampaignRooms]={};
		float EndlessTime=0;
		int32 OpeningCard=INDEX_NONE;
		int32 Cards[CampaignRooms]={};
		int32 BossKills=0;
		float BossDamage=0;
		int32 BossCoreHits=0;
		float BossCoreDamage=0;
		int32 VortexShots=0;
		int32 VortexHits=0;
		float VortexDamage=0;
		int32 VortexTicks=0;
		float VortexTickDamage=0;
		int32 GuidedCores=0;
		int32 Storms=0;
		float StormDamage=0;
		int32 SlowHits=0;
		int32 ArcHits=0;
		float ArcDamage=0;
		int32 BurstHits=0;
		float BurstDamage=0;
		int32 BlockedHits=0;
		float ShockDirectDamage=0;

		FStats() { for (int32& Pick:Cards) { Pick=INDEX_NONE; } }
	};

	/** No actors, rendering, frame-rate-dependent RNG or UI state in this type. */
	struct FSimulation
	{
		int32 Seed=7;
		int32 Room=0;
		int32 Wave=0;
		int32 NextId=0;
		int32 BossFlags=0;
		int32 Tickets=1;
		int32 Ammo[3]={18,2,6};
		int32 Offer[3]={INDEX_NONE,INDEX_NONE,INDEX_NONE};
		uint32 SeenMask=0;
		TArray<int32> Owned;
		int32 ExtraRanks[CardCount]={};
		EState State=EState::Lobby;
		ETool Current=ETool::Falcon;
		EKind LastHurt=EKind::Runner;
		bool bExpress=false;
		bool bRushPaired=false;
		bool bRequest=false;
		bool bBossDown=false;
		bool bBarrierReady=false;
		bool bQuickRefill=false;
		bool bPostedInRefill=false;
		bool bPending=false;
		bool bPendingAuto=false;
		// Remember a manual request with live recipients. A cast may remove
		// them all before the request settles. This never awards a return.
		bool bPendingMarked=false;
		bool bLostBatch=false;
		float MaxHP=120, HP=120, Shield=0;
		float Protection=0, Insurance=0, Refill=0, RefillSpan=1, SwitchDelay=0, Wait=0, Delay=0;
		float Age=0, LastFire=100, LastRecall=100, LastFilled=100;
		FVector LastSource=FVector::ZeroVector;
		FStats Stats;
		FInput Input;
		TArray<FBlock> Boxes;
		TArray<FParcel> Mobs;
		TArray<FFlight> Flights;
		TArray<FFeedback> Events;

		void Start(int32 InSeed, ETool Initial,bool bPreview=false);
		bool IsEndless() const { return Room>=CampaignRooms; }
		int32 EndlessWave() const { return IsEndless()?Room-CampaignRooms+1:0; }
		bool CanStartEndless() const { return Room==CampaignRooms-1 && State==EState::Victory; }
		bool StartEndless();
		bool CanRequest() const { return State==EState::Choice && !FirstWaveDraft() && !IsEndless() && Current!=ETool::Tide; }
		void Enter(int32 Zone);
		void Tick(float Dt, const FInput& Controls);
		void Equip(ETool NewTool);
		bool Reload(bool Automatic=false);
		bool CanQuickRecall() const;
		bool RushPairAvailable() const;
		int32 RushScore() const;
		bool InTransit() const;
		bool Full() const { return Count()>=Tool(Current).Capacity; }
		float Progress() const { return Refill>0 ? 1-Refill/RefillSpan : 0.f; }
		FName Port() const;
		bool FirstWaveDraft() const;
		bool CanReroll() const;
		bool Reroll();
		bool Choose(int32 Which);
		bool CanSpecialize() const;
		bool ChooseSpecial(int32 Slot);
		int32 Specialization() const;
		const TCHAR* ComboHint(int32 Candidate) const;
		bool Has(EPerk P) const { return Owned.Contains(int32(P)); }
		int32 Rank(EPerk P) const { return Has(P)?1+ExtraRanks[int32(P)]:0; }
		bool Playing() const { return State==EState::Fight || State==EState::Between; }
		bool WonOrLost() const { return State==EState::Victory || State==EState::Defeat; }
		int32 TotalMarked(int32* Stamps=nullptr) const;
		int32 Remaining() const;
		int32& Count() { return Ammo[int32(Current)]; }
		int32 Count() const { return Ammo[int32(Current)]; }
		float RefillTime() const { return Tool(Current).Reload*(Has(EPerk::Fast)?.85f:1); }
		float Interval() const { return Tool(Current).Interval*(Has(EPerk::Fast)?.78f:1); }
		float Direct(float Base, const FParcel& To, bool bCore) const;
		float Refund(int32 Stamps,int32 Batch) const;
		FPick Aim() const;
		bool BetweenHeroAndCamera(const FParcel& P) const;
		bool CanSweep(const FParcel& P) const;
		FVector SweepAxis(const FPick& Hit) const;
		bool InWave(const FParcel& P,const FVector& From,const FVector& Dir,float Reach,float SizeScale=1.f) const;
		bool CanReachBox(const FPick& B) const;
		const FParcel* Focus(bool bNearest=false) const;
		// Explicit player selection. Keep a parcel Id across ticks, never its array index or address.
		const FParcel* AssistTarget(int32 Id) const;
		const FParcel* FocusAfterLook() const;
		const FParcel* NextFocus(int32 FromId=INDEX_NONE,bool bTransferOnly=false,
			const TFunction<bool(const FParcel&)>& OnScreen={}) const;
		bool CanForwardTo(const FParcel& P) const;
		float ForwardTimeLeft() const;
		bool Visible(const FVector& From, const FVector& To) const;
		const FParcel* Boss() const;
		static bool TraceBlock(const FVector& From,const FVector& To,const FBlock& B,float Expand,float& Distance);
		static bool Passable(const FVector& P,float Radius,const TArray<FBlock>& Walls);
		FVector Route(const FVector& From,const FVector& To,float Radius) const;

	private:
		bool bShowroom=false;
		FVector HeroVelocity=FVector::ZeroVector;
		FVector LastHero=FVector::ZeroVector;
		int32 PreviousTag=INDEX_NONE;
		float PreviousTagAge=0;
		const FParcel* ForwardSource() const;
		void Step(float Dt);
		void ResolvePort();
		void EndActions();
		void OfferCards(bool bAgain);
		void ApplyCard(int32 Id);
		void AddSpecialStamp(FParcel& To,ETool Device,const FVector& From);
		void SpawnWave();
		void NextBatch();
		void AddMob(EKind Type,FVector Requested);
		void CheckBoss();
		void SpawnBolt(const FParcel& P,float Angle);
		void SpawnDrop(const FParcel& P,const FVector& Landing);
		void AdvanceFlight(FFlight& F,float Dt);
		void SteerFlight(FFlight& F,float Dt);
		void LaunchVortex(FFlight& F,const FPick& Hit);
		void AdvanceVortex(FFlight& F,float Dt);
		void ApplyVortex(FFlight& F);
		void ArcFrom(const FParcel& From,ETool Device,const FFlight& Flight);
		void BurstFrom(const FParcel& From,ETool Device);
		void LandCoin(const FFlight& F,const FPick& Hit);
		void UpdateMob(FParcel& P,float Dt);
		float Runway(const FVector& From,const FVector& Direction,float Reach,float Radius) const;
		void MoveMob(FParcel& P,const FVector& Desired,float Dt);
		void PushParcel(FParcel& P,const FVector& Direction,float Strength);
		void SlideParcel(FParcel& P,float Dt);
		void Impact(FParcel& To,float Amount,EPulse Type,const FVector& Where,ETool Device,int32 NewStamps=0,bool bEbb=false,
			const FFlight* Flight=nullptr,const FVector* Origin=nullptr,bool bTick=false);
		float HitDirect(FParcel& To,ETool Which,const FVector& P,bool bCore,float Damage,const FFlight* Flight=nullptr,bool bTick=false);
		void Crack(int32 Box,float Amount,const FVector& Where,ETool Device,const FFlight* Flight=nullptr);
		void Fire();
		void Hurt(float Amount,EKind Source,const FVector& Where);
		void Restore(float Value);
		FPick Intersect(const FVector& From,const FVector& Dir,float Distance,float Padding=0,bool bCamera=false,
			const FFlight* Flight=nullptr) const;
		FPick PierceBehind(const FFlight& Flight,float Range,float Padding) const;
		FFeedback& Event(EPulse What,const FVector& At=FVector::ZeroVector,float Amount=0,int32 Who=-1,
			EKind From=EKind::Runner,const FVector& End=FVector::ZeroVector);
	};
}
