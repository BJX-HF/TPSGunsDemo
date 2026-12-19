// Pure simulation shared by the UE stage, automated rule tests and balance trials.
#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

namespace Shift
{
	constexpr float SweepRange=1100.f;
	constexpr float MaxStepSeconds=1.f/120.f;
	constexpr float DangerRadius=260.f;
	// Shared by the boss tells, the live hazard and the ground projection.
	constexpr float LowHeight=40.f, LowHalfWidth=50.f, LowJumpZ=160.f;
	constexpr float LowSweepRange=2400.f, LowSweepHalfAngle=55.f;
	constexpr float PressFollowupDelay=.24f;
	constexpr float ShockRingRange=3240.f, ShockRingSpeed=900.f, RingGapHalfAngle=30.f;
	constexpr float ShotSpeed=16500.f;
	constexpr float CoinSpeed=3400.f;
	constexpr float PierceScale=.55f;
	constexpr float BounceScale=.50f;
	constexpr float SeekingScale=.30f;
	constexpr int32 MaxChain=5;
	constexpr int32 MaxSplits=10, MaxHeavy=20, MaxOrbit=6, MaxTrail=5;
	constexpr int32 CampaignRooms=15;
	constexpr int32 EndlessMobCap=16;
	constexpr float VortexSpeed=1800.f;
	constexpr float VortexBrakeTime=1.f/15.f;
	constexpr float VortexBrakeDistance=.5f*VortexSpeed*VortexBrakeTime;
	constexpr float WaveSpan=SweepRange/VortexSpeed;
	constexpr float VortexHold=1.05f;
	constexpr float VortexPeriod=.25f;
	constexpr float VortexTickScale=.65f;
	constexpr float VortexBaseRadius=145.f;
	constexpr float Widen=0.f; // No expanding fan on older preview meshes.
	constexpr float SplitAngle=14.f;
	constexpr float SplitLength=400.f;
	constexpr float SplitDamageScale=.35f;
	constexpr float SideWaveScale=.62f;
	constexpr float HeavyMultiplier(int32 Level) { return 1.f+.5f*Level; }
	constexpr float GeminiSplashRadius(float SizeScale) { return 260.f*SizeScale; }
	// Slot INDEX_NONE is the primary. Only an even total needs an inner pair.
	constexpr float SplitYaw(int32 Slot,int32 SideCount)
	{
		if (Slot==INDEX_NONE) { return SideCount%2?-SplitAngle*.5f:0.f; }
		if (SideCount%2 && Slot==0) { return SplitAngle*.5f; }
		const int32 PairSlot=Slot+SideCount%2;
		return (PairSlot%2?-1.f:1.f)*(SplitAngle+7.f*(PairSlot/2));
	}
	constexpr float TrailSeconds(int32 Level) { return Level>0?3.f+.5f*(Level-1):0.f; }
	constexpr float TrailDamage(int32 Level) { return Level>0?22.f+8.f*(Level-1):0.f; }
	constexpr float TrailReach(int32 Level) { return Level>0?86.f+14.f*(Level-1):0.f; }
	constexpr float TurretCooldown=.85f;
	constexpr float TurretForward=200.f;
	constexpr float OrbitRadius=148.f;
	constexpr float OrbitBladeRadius=39.f;
	constexpr float ThunderRadius=245.f;
	constexpr float ThunderReach(int32 Level)
	{
		return Level<=0?0.f:Level>=6?455.f:ThunderRadius+45.f*(Level-1);
	}
	constexpr float ThunderScale(int32 Level) { return Level<=0?0.f:.5f+.2f*(Level-1); }
	constexpr float DroneRange=1200.f;
	constexpr float TurretRange=1460.f;
	constexpr float ArcRange=600.f;
	constexpr float SplashReach=ThunderRadius;
	enum class ETool : uint8 { Falcon, Gemini, Tide };
	constexpr int32 MaxDrones=5, MaxArcs=5, MaxTurrets=10;
	constexpr int32 MaxLeech=3, MaxFrenzy=3, MaxMagazine=4, MaxHaste=5;
	constexpr int32 MaxThorns=3, MaxShieldOrb=3, MaxFrost=3;
	constexpr int32 MaxSummonPower=5, MaxSummonHaste=5, MaxSummonBounce=3;
	enum class EKind : uint8 { Runner, Bee, Whale, Crab, Boss, Rush, Skater, Fork, Ram };
	constexpr int32 KindCount=int32(EKind::Ram)+1;
	enum class EBossForm : uint8 { Sorter, Press, Overlord };
	enum class EBossMove : uint8
	{
		None, SorterFan, SorterRow, PressFan, PressLine, PressSweep, OverlordFan, OverlordCross, OverlordRing
	};
	struct FBossRay
	{
		float Yaw;
		bool bFollowup=false;
	};
	using FBossRays=TArray<FBossRay,TInlineAllocator<20>>;
	enum class EFormation : uint8 { Standard, Column, Pincer, Escort };
	EFormation FormationFor(int32 Seed,int32 Room,int32 Wave);
	enum class ESupply : uint8 { None, Health, Shield, Blast, Pulse };
	constexpr bool IsTactical(ESupply Kind) { return Kind==ESupply::Blast || Kind==ESupply::Pulse; }
	enum class EState : uint8 { Lobby, Fight, Between, Cleared, Choice, Defeat, Victory };
	enum class EAct : uint8 { Arrive, Chase, Tell, Lunge, Rest, Cast };
	enum class EShot : uint8 { Coin, Bolt, Drop, Shot, Wave };
	enum class EPulse : uint8
	{
		Fire, Miss, Guard, Hurt, Hit, Core, Burst, Kill, BoxHit, Open, Reload, Switch,
		Wave, Telegraph, Dash, Bee, Land, Alarm, Clear, Lose, Win, Pick, Sort, Start, Explosion, Thunder,
		SupplyDrop, SupplyLand, Intercept, Freeze, OrbDrop, OrbPickup, WeaponDrop, Leech, BossContact
	};
	enum class ELink : uint8 { None, Fork, Splash, Intercept, SummonBounce };
	enum class EPerkSource : uint8 { None, Orbit, Trail, Thunder, Drone, Turret, Thorns };
	enum class EPerk : uint8
	{
		Close, Fast, Foam, Night, Cover,
		SplitShot, HeavyShot, SeekingShot,
		Pierce, Bounce,
		Arc, DeathBurst, Barrier, Power, Precision, Repair, Orbit, Trail, Thunder, Drone, Turret,
		Leech, Frenzy, Magazine, Haste, Thorns, ShieldOrb, Frost,
		SummonPower, SummonHaste, SummonBounce
	};
	constexpr int32 CardCount=int32(EPerk::SummonBounce)+1;
	static_assert(int32(EPerk::Orbit)==16 && int32(EPerk::Leech)==21 && int32(EPerk::Frost)==27 && CardCount==31);
	int32 OpeningId(int32 Seed,int32 Slot);
	constexpr int32 RankLimit(int32 Id)
	{
		if (Id<0 || Id>=CardCount) { return 0; }
		switch (EPerk(Id))
		{
		case EPerk::SplitShot: return MaxSplits;
		case EPerk::HeavyShot: return MaxHeavy;
		case EPerk::Pierce:
		case EPerk::Bounce: return MaxChain;
		case EPerk::Drone: return MaxDrones;
		case EPerk::Arc: return MaxArcs;
		case EPerk::Turret: return MaxTurrets;
		case EPerk::Orbit: return MaxOrbit;
		case EPerk::Trail: return MaxTrail;
		case EPerk::Leech: return MaxLeech;
		case EPerk::Frenzy: return MaxFrenzy;
		case EPerk::Magazine: return MaxMagazine;
		case EPerk::Haste: return MaxHaste;
		case EPerk::Thorns: return MaxThorns;
		case EPerk::ShieldOrb: return MaxShieldOrb;
		case EPerk::Frost: return MaxFrost;
		case EPerk::SummonPower: return MaxSummonPower;
		case EPerk::SummonHaste: return MaxSummonHaste;
		case EPerk::SummonBounce: return MaxSummonBounce;
		case EPerk::Night:
		case EPerk::DeathBurst:
		case EPerk::Power:
		case EPerk::Precision:
		case EPerk::Repair:
		case EPerk::Thunder: return MAX_int32;
		default: return 1;
		}
	}
	constexpr bool Stackable(int32 Id) { return RankLimit(Id)>1; }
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
		bool bCameraCut=false;
		ESupply Supply=ESupply::None;
		int32 SupplyId=INDEX_NONE;
		bool bSharedGround=false;
		bool Active() const { return Health!=0.f; }
		bool Sealed() const { return Health>0.f; }
	};

	struct FSupply
	{
		int32 Id=0;
		FVector Pos=FVector::ZeroVector;
		FVector Landing=FVector::ZeroVector;
		float Life=0, Span=1;
		ESupply Kind=ESupply::None;
		float RetryAt=0;
		bool bSharedGround=false;
		float Progress() const { return 1.f-FMath::Clamp(Life/Span,0.f,1.f); }
	};

	struct FShieldOrb
	{
		int32 Id=0;
		FVector Pos=FVector::ZeroVector;
		float Life=12.f;
	};

	struct FWeaponCard
	{
		ETool Tool=ETool::Falcon;
		FVector Pos=FVector::ZeroVector;
	};

	struct FTurret
	{
		int32 Id=0;
		FVector Pos=FVector::ZeroVector;
		float Yaw=0, Born=0, Ready=0;
		FVector Muzzle() const { return Pos+FRotator(0,Yaw,0).RotateVector(FVector(38,0,74)); }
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
		float FrozenLeft=0, FrostImmunity=0;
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
		float NextOrbitHit=0, NextTrailHit=0;
		int32 Squad=0;
		EBossForm BossForm=EBossForm::Sorter;

		bool Alive() const { return HP>0; }
		bool IsCharger() const { return Type==EKind::Runner || Type==EKind::Crab || Type==EKind::Skater || Type==EKind::Ram; }
		bool IsDropAttack() const;
		EBossMove BossMove() const;
		FBossRays BossRays(bool bRage) const;
		FVector BoltAxis(float YawOffset) const;
		FVector DropAxis() const;
		bool IsLowSweep() const { return Type==EKind::Boss && BossForm==EBossForm::Press && Shots%3==2; }
		bool IsShockRing() const { return Type==EKind::Boss && BossForm==EBossForm::Overlord && Shots%4==3; }
		int32 PatternIndex() const { return BossForm==EBossForm::Overlord?Shots-Shots/4:Shots; }
		float SweepYaw(float T) const { return Yaw+(Shots/3%2?-1.f:1.f)*LowSweepHalfAngle*(2.f*T-1.f); }
		float GapYaw() const { return Yaw+(Shots/4%2?-45.f:45.f); }
		float RingRadius(float T) const { return ShockRingRange*T; }
		float ChargeRadius() const;
		TArray<FVector> DropTargets() const;
		const TCHAR* MeshName() const;
		const TCHAR* DisplayName() const;
		float Progress() const { return 1.f-FMath::Clamp(Timer/Span,0.f,1.f); }
		float Ratio() const { return FMath::Clamp(HP/(MaxHP>0?MaxHP:Kind(Type).Life),0.f,1.f); }
		FVector Heading() const { return FRotator(0,Yaw,0).Vector(); }
		FVector Base() const;
		FVector Center() const;
		FVector Core() const;
		double VortexReach(float Radius) const { return double(Radius)+Kind(Type).Radius*.6; }
		FVector Crown() const { return Base()+FVector(0,0,Kind(Type).Height+18); }
		void Action(EAct Next,float Time) { Act=Next; Timer=Span=FMath::Max(Time,.001f); }
	};

	struct FVortexContact
	{
		int32 Id;
		float NextHit;
	};

	// Distance along the original fan. Lock-on, braking and rebounds take over
	// permanently. The flight and its short-lived wake share this geometry.
	struct FSplitPath
	{
		FVector Origin=FVector::ZeroVector;
		FVector Axis=FVector::ForwardVector;
		float Yaw=0;
		float Length=0;
		bool bCaptured=false;
		bool Active() const { return Yaw!=0.f && !bCaptured && Length<SplitLength; }
		FVector Direction(double Distance) const;
		FVector Point(double Distance) const;
	};

	struct FSplitTrace
	{
		int32 Id;
		EShot Type;
		bool bSecondary;
		float SizeScale;
		FSplitPath SplitPath;
		FVector End;
		bool bTurned;
	};

	struct FFlight
	{
		int32 Id=0;
		EShot Type=EShot::Bolt;
		EKind Sender=EKind::Bee;
		int32 SenderId=INDEX_NONE;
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
		FSplitPath SplitPath;
		FVector PiercePoint=FVector::ZeroVector;
		int32 SeekTarget=INDEX_NONE;
		// Fixed at fire time. Reacquiring another parcel must never grant a weak point.
		int32 CoreTarget=INDEX_NONE;
		bool bSecondary=false;
		bool bSeeking=false;
		bool bSeekCore=false;
		bool bTurned=false;
		bool bPiercing=false;
		bool bBounce=false;
		bool bBounced=false;
		bool bStationary=false;
		float TravelLeft=0;
		float Travelled=0;
		float BrakeLeft=0;
		float StationaryTime=0;
		TArray<FVortexContact> VortexContacts;
		int32 Touched[1+2*MaxChain]={};
		int32 PierceLeft=0, BounceLeft=0;
		int32 SplitSlot=INDEX_NONE;
		int32 Contacts=0;
		EBossMove BossMove=EBossMove::None;
		bool bFollowup=false;
		bool PlayerCast() const { return Type==EShot::Shot || Type==EShot::Coin || Type==EShot::Wave; }
		bool Crossed(int32 Key) const
		{
			for (int32 i=0;i<Contacts;++i) { if (Touched[i]==Key) { return true; } }
			return false;
		}
		bool Pierced() const { return bPiercing && !bBounced && Contacts>0; }
		float WaveScale() const { return SizeScale*(bSecondary ? SideWaveScale : 1.f); }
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
		bool bSecondary=false;
		bool bBounced=false;
		bool bPierced=false;
		int32 FlightId=INDEX_NONE;
		bool bArc=false;
		bool bDeathBurst=false;
		bool bBlocked=false;
		bool bVortexTick=false;
		EPerkSource PerkSource=EPerkSource::None;
		float EffectTime=0.f;
		int32 EffectId=INDEX_NONE;
		ESupply Supply=ESupply::None;
		float Heal=0, ShieldGain=0;
		ELink Link=ELink::None;
		EBossMove BossMove=EBossMove::None;
		bool bFollowup=false;
	};

	struct FFirePatch
	{
		int32 Id;
		FVector Pos;
		float Born;
		float Radius;
	};

	struct FInput
	{
		// Hero is capsule centre. Ray comes from current camera. Origin is at the visible tool.
		FVector Hero=FVector(-1260,0,92);
		double HeroYaw=0.; // Pawn heading, independent of the camera and aim.
		FVector View=FVector(-1530,60,175);
		FVector Ray=FVector::ForwardVector;
		FVector Origin=FVector(-1175,30,134);
		// Snapshot both authored positions so a refill completing in a substep can
		// immediately use the matching, newly lit side under continuous input.
		TOptional<FVector> TwinLeft;
		TOptional<FVector> TwinRight;
		bool bFire=false;
		bool bDodging=false;
	};

	struct FShotRadii
	{
		float Target=0.f;
		float Cargo=0.f;
	};

	struct FPick
	{
		FVector Point=FVector::ZeroVector;
		float Distance=10000;
		int32 Mob=INDEX_NONE;
		int32 Box=INDEX_NONE;
		bool bCore=false;
		bool bAimedCore=false; // Camera and tool agree on the target, before projectile padding.
	};

	struct FStats
	{
		int32 Fired[3]={0,0,0};
		int32 Hits[3]={0,0,0};
		int32 Cancelled=0;
		int32 Filled=0;
		int32 Kills=0;
		int32 Seals=0;
		int32 Criticals=0;
		int32 Hurt=0;
		int32 Attacks[KindCount]={};
		int32 AttackHits[KindCount]={};
		float AttackDamage[KindCount]={};
		float WhaleDamage[3]={};
		float DamageTaken=0;
		int32 Stalls=0;
		int32 Explosions=0;
		int32 Rushes=0;
		int32 RushPoints=0;
		int32 RushFirsts=0;
		int32 SplitFlights=0;
		int32 HeavyFlights=0;
		int32 SeekingTurns=0;
		int32 SeekingHits=0;
		int32 PierceHits=0;
		int32 BounceHits=0;
		int32 SecondaryHits=0;
		float PierceDamage=0;
		float BounceDamage=0;
		float SecondaryDamage=0;
		int32 Score=0;
		float Damage=0;
		float Time=0;
		float Seconds[CampaignRooms]={};
		float EndlessTime=0;
		int32 OpeningCard=INDEX_NONE;
		int32 BuildCard=INDEX_NONE;
		int32 BuildRank=0;
		float IntroTime=-1, BuildTime=-1;
		int32 OpeningHurt[3]={};
		float OpeningDamage[3]={};
		float EarlySources[2][KindCount]={};
		int32 Cards[CampaignRooms]={};
		int32 BossCards[3]={INDEX_NONE,INDEX_NONE,INDEX_NONE};
		int32 BossKills=0;
		float BossDamage=0;
		int32 BossCoreHits=0;
		float BossCoreDamage=0;
		int32 VortexShots=0;
		int32 VortexHits=0;
		float VortexDamage=0;
		int32 VortexTicks=0;
		float VortexTickDamage=0;
		int32 GuidedCores=0; // Legacy CSV field. Homing no longer awards unaimed core hits.
		int32 SlowHits=0;
		int32 ArcHits=0;
		float ArcDamage=0;
		// These are subsets of arc, drone and turret hits, not extra ledger damage.
		int32 ForkHits=0, SplashHits=0, Intercepts=0;
		float ForkDamage=0, SplashDamage=0;
		int32 BurstHits=0;
		float BurstDamage=0;
		int32 BlockedHits=0;
		int32 OrbitHits=0, TrailHits=0, ThunderHits=0, DroneHits=0;
		float OrbitDamage=0, TrailDamage=0, ThunderDamage=0, DroneDamage=0;
		int32 TurretHits=0, Deployments=0, GroupCharges=0;
		float TurretDamage=0;
		int32 WavesStarted=0, WaveBudget=0, Spawned=0, PeakLive=0;
		int32 SupplyDrops=0, SupplyLanded=0, SupplyTaken=0;
		float SupplyHeal=0, SupplyShield=0;
		int32 DroneCount=0, ArcCount=0, TurretCount=0;

		FStats() { for (int32& Pick:Cards) { Pick=INDEX_NONE; } }
	};

#if !UE_BUILD_SHIPPING
	struct FGMState
	{
		bool bActive=false, bFrozen=false, bInfinite=false;
		float GrantedShield=0;
		double Damage=0., Seconds=0.;
		double DPS() const { return Seconds>0.?Damage/Seconds:0.; }
		void ResetMeter() { Damage=Seconds=0.; }
	};
#endif

	/** No actors, rendering, frame-rate-dependent RNG or UI state in this type. */
	struct FSimulation
	{
		int32 Seed=7;
		int32 Room=0;
		int32 Wave=0;
		int32 NextId=0;
		EFormation Formation=EFormation::Standard;
		bool bFormationPlaced=false;
		int32 BossFlags=0;
		int32 BossPick=0; // 1 and 2 are the two successive choices after a boss clear.
		int32 Tickets=1;
		int32 Rerolls=0;
		int32 Ammo[3]={18,2,6};
		int32 Offer[3]={INDEX_NONE,INDEX_NONE,INDEX_NONE};
		int32 OfferRanks[3]={1,1,1};
		uint32 SeenMask=0;
		TArray<int32> Owned;
		int32 ExtraRanks[CardCount]={};
		EState State=EState::Lobby;
		ETool Current=ETool::Falcon;
		ETool StartingTool=ETool::Falcon;
		int32 FrenzyShots=0;
		EKind LastHurt=EKind::Runner;
		bool bExpress=false;
		bool bRushFirst=false;
		bool bRequest=false;
		bool bBossDown=false;
		bool bBarrierReady=false;
#if WITH_DEV_AUTOMATION_TESTS
		bool bDisableSupplies=false;
#endif
		float MaxHP=120, HP=120, Shield=0;
		float Protection=0, Refill=0, RefillSpan=1, SwitchDelay=0, Wait=0, Delay=0;
		float Age=0, LastFire=100, LastFilled=100;
		FVector LastSource=FVector::ZeroVector;
		FStats Stats;
		FInput Input;
		TArray<FBlock> Boxes;
		TArray<FSupply> Supplies;
		TArray<FShieldOrb> ShieldOrbs;
		TOptional<FWeaponCard> WeaponCard;
		TArray<FTurret> Turrets;
		TArray<EKind> Pending;
		TArray<FParcel> Mobs;
		TArray<FFlight> Flights;
		TArray<FFeedback> Events;
		TArray<FSplitTrace> CompletedSplits;
		TArray<FFirePatch> FirePatches;
		FVector OrbitPoint(int32 Blade) const;
		bool OrbitOpen(int32 Blade) const;
		int32 OrbitCount() const { return FMath::Min(MaxOrbit,Rank(EPerk::Orbit)); }
		int32 SplitCount() const { return FMath::Min(MaxSplits,Rank(EPerk::SplitShot)); }
		float ProjectileScale() const { return HeavyMultiplier(FMath::Min(MaxHeavy,Rank(EPerk::HeavyShot))); }
		float AreaScale() const { return Has(EPerk::HeavyShot)?HeavyMultiplier(1):1.f; }
		float BulletScale() const { return Has(EPerk::SeekingShot)?SeekingScale:1.f; }
		float TrailLifetime() const { return TrailSeconds(Rank(EPerk::Trail)); }
		float TrailHit() const { return TrailDamage(Rank(EPerk::Trail)); }
		float TrailRadius() const { return TrailReach(Rank(EPerk::Trail))*AreaScale(); }
		bool DeployTurret();
		bool CanPickWeapon() const;
		bool PickWeapon();
		float DeployWait() const { return FMath::Max(0.f,TurretReady-Age); }
		int32 DroneCount() const { return FMath::Min(MaxDrones,Rank(EPerk::Drone)); }
		int32 ArcCount() const { return FMath::Min(MaxArcs,Rank(EPerk::Arc)); }
		int32 TurretCount() const { return FMath::Min(MaxTurrets,Rank(EPerk::Turret)); }
		float SummonScale() const { return 1.f+.25f*Rank(EPerk::SummonPower); }
		float SummonSpeed() const { return 1.f+.20f*Rank(EPerk::SummonHaste); }
		FVector DronePoint(int32 Slot=0) const;

#if !UE_BUILD_SHIPPING
		FGMState GM;
		void StartGM(int32 InSeed,ETool Initial);
		bool GMRank(int32 Id,int32 Delta);
		bool GMEquip(ETool Device);
		bool GMSpawn(EKind Type,EBossForm Form=EBossForm::Sorter);
		void GMClear();
		bool GMRevive();
#endif
		float AppliedDamage(const FParcel& Target,float Amount) const
		{
#if !UE_BUILD_SHIPPING
			if (GM.bActive && GM.bInfinite) { return Amount; }
#endif
			return FMath::Min(Target.HP,Amount);
		}
		bool InGM() const
		{
#if !UE_BUILD_SHIPPING
			return GM.bActive;
#else
			return false;
#endif
		}
		void Start(int32 InSeed, ETool Initial,bool bPreview=false);
		bool IsEndless() const { return Room>=CampaignRooms; }
		int32 EndlessWave() const { return IsEndless()?Room-CampaignRooms+1:0; }
		bool CanStartEndless() const { return Room==CampaignRooms-1 && State==EState::Victory; }
		bool StartEndless();
		bool CanRequest() const { return State==EState::Choice && !InWaveDraft() && Room<CampaignRooms-1; }
		void Enter(int32 Zone);
		void Tick(float Dt, const FInput& Controls);
		void Equip(ETool NewTool);
		bool Reload(bool Automatic=false);
		bool RushFirstAvailable() const;
		int32 RushScore() const;
		bool InTransit() const;
		int32 Capacity() const;
		int32 Capacity(ETool Device) const;
		bool Full() const { return Count()>=Capacity(); }
		bool RightCoin() const { return Count()>0 && (Capacity()-Count())%2!=0; }
		float Progress() const { return Refill>0 ? 1-Refill/RefillSpan : 0.f; }
		FName Port() const;
		bool FirstWaveDraft() const;
		bool BuildDraft() const;
		bool StarterPage() const { return BuildDraft() && Rerolls==0; }
		bool InWaveDraft() const { return FirstWaveDraft() || BuildDraft(); }
		int32 BuildRank() const;
		float RerollCost() const;
		bool CanReroll() const;
		bool Reroll();
		bool Choose(int32 Which);
		int32 OfferGain(int32 Slot) const;
		int32 DraftWeight(EPerk Perk) const;
		const TCHAR* ComboHint(int32 Candidate) const;
		bool Has(EPerk P) const { return Owned.Contains(int32(P)); }
		int32 Rank(EPerk P) const { return Has(P)?1+ExtraRanks[int32(P)]:0; }
		bool Playing() const { return State==EState::Fight || State==EState::Between; }
		bool WonOrLost() const { return State==EState::Victory || State==EState::Defeat; }
		int32 Remaining() const;
		int32& Count() { return Ammo[int32(Current)]; }
		int32 Count() const { return Ammo[int32(Current)]; }
		float RefillTime() const { return Tool(Current).Reload*(Has(EPerk::Fast)?.85f:1); }
		float Interval() const;
		int32 FrenzyCount() const;
		float FrenzyStep() const;
		float Direct(float Base, const FParcel& To, bool bCore) const;
		FPick Aim() const;
		bool BetweenHeroAndCamera(const FParcel& P) const;
		bool CanSweep(const FParcel& P) const;
		FVector SweepAxis(const FPick& Hit) const;
		float SweepReach(const FPick& Hit,const FVector& From) const;
		bool InWave(const FParcel& P,const FVector& From,const FVector& Dir,float Reach,float SizeScale=1.f) const;
		bool InWaveFan(const FParcel& P,const FVector& Axis,float Reach,const FPick* Pick=nullptr) const;
		bool CanReachBox(const FPick& B) const;
		const FParcel* Focus(bool bNearest=false) const;
		// Explicit player selection. Keep a parcel Id across ticks, never its array index or address.
		const FParcel* AssistTarget(int32 Id) const;
		const FParcel* FocusAfterLook() const;
		const FParcel* NextFocus(int32 FromId=INDEX_NONE,
			const TFunction<bool(const FParcel&)>& OnScreen={}) const;
		bool ViewVisible(const FVector& From,const FVector& To) const;
		bool Visible(const FVector& From, const FVector& To) const;
		const FParcel* Boss() const;
		float LowReach(const FParcel& P,float WorldYaw) const;
		void BossRayEnds(const FParcel& P,TArray<FVector>& Out) const;
		float BoltReach(const FVector& From,const FVector& UnitAxis) const;
		static bool TraceBlock(const FVector& From,const FVector& To,const FBlock& B,float Expand,float& Distance);
		static bool Passable(const FVector& P,float Radius,const TArray<FBlock>& Walls);
		FVector Route(const FVector& From,const FVector& To,float Radius) const;

	private:
		bool bShowroom=false;
		FVector HeroVelocity=FVector::ZeroVector;
		FVector LastHero=FVector::ZeroVector;
		int32 RoomStartKills=0;
		int32 FrostRoll=0, OrbRoll=0;
		float LeechUsed=0, LeechTime=0;
		void PlaceRewards();
		void OnDamageDealt(FParcel& P,float Applied,bool bCanLeech,bool bCanFreeze);
		void OnDefeatEnemy(const FParcel& P);
		void ReflectDamage(int32 InstigatorId,float Applied);
		void TickRewards(float Dt);
		int32 NextEffectId=0;
		float DroneReady[MaxDrones]={}, TrailTravel=0, TurretReady=0;
		float NextBatchAt=0, NextWhaleAt=0;
		struct FDelivery
		{
			float At;
			uint32 Sample;
			ESupply Kind; // None selects medicine or shield on dispatch.
		};
		TArray<FDelivery> Deliveries;
		int32 LastDeliveryWave=0, Dispatched=0;
		int32 SpawnIndex=0, NextSquad=0;
		FVector LastFoot=FVector::ZeroVector;
		bool bTrailStarted=false;
		void TickPerks();
		void TickSupport();
		void ContinueShot(FFlight& F,const FPick& Hit,FShotRadii Radii,float Remaining);
		void VortexLinks(FFlight& F,FParcel& First);
		bool AimBounce(FFlight& F,const FVector& From,const FVector& Center) const;
		void TouchChain(FFlight& F,FParcel& P,const FVector& Where,ETool Device,bool bCore);
		void PrepareArena();
		void ScheduleSupply();
		void DispatchSupplies(bool bFinishWave);
		bool FindSupplyGround(uint32 Sample,int32 Ignore,FVector& Landing,bool& bShared) const;
		void TickSupplies(float Dt);
		void CollectSupply(int32 Index,ETool Device);
		void TriggerSupply(int32 Index,ETool Device);
		void ReleaseBatch(bool bFirst);
		void FormCharge(FParcel& Leader);
		void BossAttack(FParcel& P);
		void TickLowAttack(FParcel& P);
		void LayTrail();
		void ThunderAt(const FParcel& Target,const FVector& At,const FFlight& Flight);
		void PerkHit(FParcel& Target,float Amount,EPerkSource Source,const FVector& Origin,int32 EffectId,
			ELink Link=ELink::None);
		void SupportShot(FParcel& Target,EPerkSource Source,const FVector& Origin,int32 EffectId,float Amount);
		void FinishLinks(const FVector& Origin,const FVector& Contact,ETool Device,EPerkSource Source,int32 EffectId,
			float Amount,TConstArrayView<int32> Struck,const FFlight* Arc);
		void InterceptBolt(const FVector& Origin,ETool Device,EPerkSource Source,int32 EffectId);
		void Step(float Dt);
		void ResolvePort();
		void EndActions();
		friend int32 OpeningId(int32 Seed,int32 Slot);
		void BeginDraft();
		void OfferCards();
		void RollRanks();
		void GrantRanks(int32 Id,int32 Gain);
		void ApplyCard(int32 Id,int32 Gain);
		void SpawnWave();
		bool HoldingFirstBatch() const { return !bShowroom && Room==0 && Wave==0 && Stats.OpeningCard==INDEX_NONE; }
		void NextBatch();
		void OrderFront(TArray<EKind>& Types) const;
		bool FindFront(const FVector& Ground,const FVector& Inward,double Sign,FVector (&Out)[3]) const;
		bool EntryClear(EKind Type,const FVector& P,float Distance) const;
		bool AddMob(EKind Type,FVector Requested,bool bExact=false);
		void InitMob(EKind Type,FVector Position,FRandomStream& Random);
		void CheckBoss();
		void SpawnBolt(const FParcel& P,float Angle);
		void SpawnDrop(const FParcel& P,const FVector& Landing);
		void AdvanceFlight(FFlight& F,float Dt);
		void FinishSplit(const FFlight& F,const FVector& End);
		TOptional<FVector> SteerFlight(FFlight& F,float Dt,int32* Turns) const;
		bool PredictVortex(const FParcel* Victim,int32 Box,const FVector& From,const FVector& Axis,
			float Reach,const FPick* Pick) const;
		void LaunchVortex(FFlight& F,const FPick& Hit);
		FPick MoveVortex(FFlight& F,float Dt,int32* Turns) const;
		void AdvanceVortex(FFlight& F,float Dt);
		void ApplyVortex(FFlight& F);
		void ArcFrom(const FParcel& From,ETool Device,const FFlight& Flight);
		void BurstFrom(const FParcel& From,ETool Device);
		void LandCoin(FFlight& F,const FPick& Hit);
		void UpdateMob(FParcel& P,float Dt);
		float Runway(const FVector& From,const FVector& Direction,float Reach,float Radius) const;
		void MoveMob(FParcel& P,const FVector& Desired,float Dt);
		void PushParcel(FParcel& P,const FVector& Direction,float Strength);
		void SlideParcel(FParcel& P,float Dt);
		void Impact(FParcel& To,float Amount,EPulse Type,const FVector& Where,ETool Device,
			const FFlight* Flight=nullptr,const FVector* Origin=nullptr,bool bTick=false,
			EPerkSource PerkSource=EPerkSource::None,int32 EffectId=INDEX_NONE,ELink Link=ELink::None,
			ESupply Supply=ESupply::None);
		float HitDirect(FParcel& To,ETool Which,const FVector& P,bool bCore,float Damage,const FFlight* Flight=nullptr,bool bTick=false);
		void Crack(int32 Box,float Amount,const FVector& Where,ETool Device,const FFlight* Flight=nullptr);
		void Fire();
		void Hurt(float Amount,EKind Source,const FVector& Where,int32 InstigatorId);
		void Restore(float Value);
		FPick Intersect(const FVector& From,const FVector& Dir,float Distance,FShotRadii Radii={},bool bCamera=false,
			const FFlight* Flight=nullptr) const;
		FPick PierceBehind(const FFlight& Flight,float Range,FShotRadii Radii) const;
		FFeedback& Event(EPulse What,const FVector& At=FVector::ZeroVector,float Amount=0,int32 Who=-1,
			EKind From=EKind::Runner,const FVector& End=FVector::ZeroVector);
	};
}
