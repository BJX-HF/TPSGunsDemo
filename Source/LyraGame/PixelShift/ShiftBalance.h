#pragma once

namespace Shift::Balance
{
	// Runner, Bee, Whale, Crab, Boss, Rush, Skater, Fork, Ram.
	// Pace and bolt speed are in cm/s; timers are in seconds.
	inline constexpr float Life[9] = {136.f, 210.f, 410.f, 530.f, 11600.f, 400.f, 130.f, 170.f, 820.f};
	inline constexpr float Pace[9] = {454.f, 328.f, 232.f, 302.f, 0.f, 383.f, 440.f, 325.f, 410.f};
	// Per hit. The Boss entry applies to bolts.
	inline constexpr float AttackDamage[9] = {12.f, 13.f, 16.f, 25.f, 16.f, 13.f, 12.f, 8.f, 20.f};
	// From the end of the attack to the beginning of the next tell.
	inline constexpr float Cooldown[9] = {.78f, 1.78f, 3.40f, 1.98f, 1.10f, 1.68f, .95f, 1.58f, 1.40f};
	inline constexpr float Windup[9] = {.60f, .73f, .61f, .86f, .72f, .73f, .60f, .72f, .86f};

	// Rooms 5, 10 and 15. BossLife is the final maximum HP.
	inline constexpr float BossLife[3] = {8120.f, 17600.f, 26400.f};
	inline constexpr float BossCooldown[3] = {1.10f, .95f, .80f};
	inline constexpr float HealthPerRoom = .025f;
	inline constexpr float EarlyHealthScale = .70f;
	inline constexpr float EndlessHealthLinear = .12f;
	inline constexpr float EndlessHealthQuadratic = .012f;
	inline constexpr float BossDropDamage = 23.f;
	inline constexpr float LowSweepWindup = 1.10f;
	inline constexpr float LowSweepDuration = 1.45f;
	inline constexpr float LowSweepDamage = 21.f;
	inline constexpr float ShockRingWindup = 1.15f;
	inline constexpr float ShockRingDamage = 24.f;
	inline constexpr float BoltSpeed = 1350.f;
	inline constexpr float BossBoltSpeed = 1478.f;
	inline constexpr float DropFlight = 1.36f;
	inline constexpr float BossDropFlight = 1.30f;

	// The opening wave is quiet. After a delivery, roll for a consecutive one.
	inline constexpr float SupplyChance = .43f;
	inline constexpr float SupplyExtraChance = .50f;
	inline constexpr float SupplyDelayMin = .60f;
	inline constexpr float SupplyDelayMax = 2.40f;
	inline constexpr float SupplyTacticalDelayMin = 2.f;
	inline constexpr float SupplyTacticalDelayMax = 4.f;
	inline constexpr float SupplyBlastRadius = 550.f;
	inline constexpr float SupplyBlastDamage = 260.f;
	inline constexpr float SupplyPulseRadius = 800.f;
	inline constexpr float SupplyPushRadius = 550.f;
	inline constexpr float SupplyFall = 2.40f;
	inline constexpr float SupplyHealth = 28.f;
	inline constexpr float SupplyShield = 21.f;

	inline constexpr float DroneDamage = 24.f;
	inline constexpr float DronePeriod = .80f;
	inline constexpr float TurretDamage = 28.f;
	inline constexpr float TurretPeriod = 1.05f;
	inline constexpr float ArcScale = .50f;

	// Rooms 1, 2, 3 and 4 onward. The first wave opens with the authored four.
	inline constexpr float SpawnPeriod[4] = {2.30f, 2.05f, 1.60f, 1.25f};
	inline constexpr int MaxLive[4] = {7, 7, 8, 11};
	inline constexpr int Batch[4] = {3, 4, 5, 8};
}
