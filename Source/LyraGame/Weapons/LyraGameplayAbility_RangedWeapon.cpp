// Copyright Epic Games, Inc. All Rights Reserved.

#include "LyraGameplayAbility_RangedWeapon.h"
#include "Weapons/LyraRangedWeaponInstance.h"
#include "Weapons/Recoil/LyraRecoilProfile.h"
#include "Weapons/LyraWeaponSpreadMath.h"
#include "Physics/LyraCollisionChannels.h"
#include "LyraLogChannels.h"
#include "AIController.h"
#include "NativeGameplayTags.h"
#include "Weapons/LyraWeaponStateComponent.h"
#include "Teams/LyraTeamSubsystem.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/LyraGameplayAbilityTargetData_SingleTargetHit.h"
#include "DrawDebugHelpers.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(LyraGameplayAbility_RangedWeapon)

namespace LyraConsoleVariables
{
	static float DrawBulletTracesDuration = 0.0f;
	static FAutoConsoleVariableRef CVarDrawBulletTraceDuraton(
		TEXT("lyra.Weapon.DrawBulletTraceDuration"),
		DrawBulletTracesDuration,
		TEXT("Should we do debug drawing for bullet traces (if above zero, sets how long (in seconds))"),
		ECVF_Default);

	static float DrawBulletHitDuration = 0.0f;
	static FAutoConsoleVariableRef CVarDrawBulletHits(
		TEXT("lyra.Weapon.DrawBulletHitDuration"),
		DrawBulletHitDuration,
		TEXT("Should we do debug drawing for bullet impacts (if above zero, sets how long (in seconds))"),
		ECVF_Default);

	static float DrawBulletHitRadius = 3.0f;
	static FAutoConsoleVariableRef CVarDrawBulletHitRadius(
		TEXT("lyra.Weapon.DrawBulletHitRadius"),
		DrawBulletHitRadius,
		TEXT("When bullet hit debug drawing is enabled (see DrawBulletHitDuration), how big should the hit radius be? (in uu)"),
		ECVF_Default);
}

// Weapon fire will be blocked/canceled if the player has this tag
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_WeaponFireBlocked, "Ability.Weapon.NoFiring");

//////////////////////////////////////////////////////////////////////

FVector VRandConeNormalDistribution(const FVector& Dir, const float ConeHalfAngleRad, const float Exponent)
{
	if (ConeHalfAngleRad > 0.f)
	{
		const float ConeHalfAngleDegrees = FMath::RadiansToDegrees(ConeHalfAngleRad);

		// consider the cone a concatenation of two rotations. one "away" from the center line, and another "around" the circle
		// apply the exponent to the away-from-center rotation. a larger exponent will cluster points more tightly around the center
		const float FromCenter = FMath::Pow(FMath::FRand(), Exponent);
		const float AngleFromCenter = FromCenter * ConeHalfAngleDegrees;
		const float AngleAround = FMath::FRand() * 360.0f;

		FRotator Rot = Dir.Rotation();
		FQuat DirQuat(Rot);
		FQuat FromCenterQuat(FRotator(0.0f, AngleFromCenter, 0.0f));
		FQuat AroundQuat(FRotator(0.0f, 0.0, AngleAround));
		FQuat FinalDirectionQuat = DirQuat * AroundQuat * FromCenterQuat;
		FinalDirectionQuat.Normalize();

		return FinalDirectionQuat.RotateVector(FVector::ForwardVector);
	}
	else
	{
		return Dir.GetSafeNormal();
	}
}


ULyraGameplayAbility_RangedWeapon::ULyraGameplayAbility_RangedWeapon(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SourceBlockedTags.AddTag(TAG_WeaponFireBlocked);
}

ULyraRangedWeaponInstance* ULyraGameplayAbility_RangedWeapon::GetWeaponInstance() const
{
	return Cast<ULyraRangedWeaponInstance>(GetAssociatedEquipment());
}

float ULyraGameplayAbility_RangedWeapon::GetWeaponFireInterval(float DefaultInterval) const
{
	const ULyraRangedWeaponInstance* Weapon = GetWeaponInstance();
	const ULyraRecoilProfile* Profile = Weapon ? Weapon->GetRecoilProfile() : nullptr;
	return Profile && Profile->bEnableWeaponConfig ? Profile->GetFireIntervalSeconds() : DefaultInterval;
}

bool ULyraGameplayAbility_RangedWeapon::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	bool bResult = Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);

	if (bResult)
	{
		if (GetWeaponInstance() == nullptr)
		{
			UE_LOG(LogLyraAbilitySystem, Error, TEXT("Weapon ability %s cannot be activated because there is no associated ranged weapon (equipment instance=%s but needs to be derived from %s)"),
				*GetPathName(),
				*GetPathNameSafe(GetAssociatedEquipment()),
				*ULyraRangedWeaponInstance::StaticClass()->GetName());
			bResult = false;
		}
	}

	return bResult;
}

int32 ULyraGameplayAbility_RangedWeapon::FindFirstPawnHitResult(const TArray<FHitResult>& HitResults)
{
	for (int32 Idx = 0; Idx < HitResults.Num(); ++Idx)
	{
		const FHitResult& CurHitResult = HitResults[Idx];
		if (CurHitResult.HitObjectHandle.DoesRepresentClass(APawn::StaticClass()))
		{
			// If we hit a pawn, we're good
			return Idx;
		}
		else
		{
			AActor* HitActor = CurHitResult.HitObjectHandle.FetchActor();
			if ((HitActor != nullptr) && (HitActor->GetAttachParentActor() != nullptr) && (Cast<APawn>(HitActor->GetAttachParentActor()) != nullptr))
			{
				// If we hit something attached to a pawn, we're good
				return Idx;
			}
		}
	}

	return INDEX_NONE;
}

void ULyraGameplayAbility_RangedWeapon::AddAdditionalTraceIgnoreActors(FCollisionQueryParams& TraceParams) const
{
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		// Ignore any actors attached to the avatar doing the shooting
		TArray<AActor*> AttachedActors;
		Avatar->GetAttachedActors(/*out*/ AttachedActors);
		TraceParams.AddIgnoredActors(AttachedActors);
	}
}

ECollisionChannel ULyraGameplayAbility_RangedWeapon::DetermineTraceChannel(FCollisionQueryParams& TraceParams, bool bIsSimulated) const
{
	return Lyra_TraceChannel_Weapon;
}

FHitResult ULyraGameplayAbility_RangedWeapon::WeaponTrace(const FVector& StartTrace, const FVector& EndTrace, float SweepRadius, bool bIsSimulated, OUT TArray<FHitResult>& OutHitResults) const
{
	TArray<FHitResult> HitResults;
	
	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(WeaponTrace), /*bTraceComplex=*/ true, /*IgnoreActor=*/ GetAvatarActorFromActorInfo());
	TraceParams.bReturnPhysicalMaterial = true;
	AddAdditionalTraceIgnoreActors(TraceParams);
	//TraceParams.bDebugQuery = true;

	const ECollisionChannel TraceChannel = DetermineTraceChannel(TraceParams, bIsSimulated);

	if (SweepRadius > 0.0f)
	{
		GetWorld()->SweepMultiByChannel(HitResults, StartTrace, EndTrace, FQuat::Identity, TraceChannel, FCollisionShape::MakeSphere(SweepRadius), TraceParams);
	}
	else
	{
		GetWorld()->LineTraceMultiByChannel(HitResults, StartTrace, EndTrace, TraceChannel, TraceParams);
	}

	FHitResult Hit(ForceInit);
	if (HitResults.Num() > 0)
	{
		// Filter the output list to prevent multiple hits on the same actor;
		// this is to prevent a single bullet dealing damage multiple times to
		// a single actor if using an overlap trace
		for (FHitResult& CurHitResult : HitResults)
		{
			auto Pred = [&CurHitResult](const FHitResult& Other)
			{
				return Other.HitObjectHandle == CurHitResult.HitObjectHandle;
			};

			if (!OutHitResults.ContainsByPredicate(Pred))
			{
				OutHitResults.Add(CurHitResult);
			}
		}

		Hit = OutHitResults.Last();
	}
	else
	{
		Hit.TraceStart = StartTrace;
		Hit.TraceEnd = EndTrace;
	}

	return Hit;
}

FVector ULyraGameplayAbility_RangedWeapon::GetWeaponTargetingSourceLocation() const
{
	APawn* const AvatarPawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	check(AvatarPawn);

	// Equipment actors are attached to the character mesh. Prefer a real Muzzle socket so
	// the first leg of the TPS path starts at the visible barrel, while keeping a safe
	// fallback for weapons that do not expose a socket yet.
	if (const ULyraRangedWeaponInstance* WeaponData = GetWeaponInstance())
	{
		static const FName MuzzleSocketName(TEXT("Muzzle"));
		FVector WeaponFallbackLocation = AvatarPawn->GetActorLocation();
		bool bHasWeaponFallback = false;
		for (AActor* WeaponActor : WeaponData->GetSpawnedActors())
		{
			if (WeaponActor == nullptr)
			{
				continue;
			}

			TArray<USceneComponent*> SceneComponents;
			WeaponActor->GetComponents<USceneComponent>(SceneComponents);
			for (USceneComponent* Component : SceneComponents)
			{
				if (Component && Component->DoesSocketExist(MuzzleSocketName))
				{
					return Component->GetSocketLocation(MuzzleSocketName);
				}
			}

			if (!bHasWeaponFallback)
			{
				if (USceneComponent* RootComponent = WeaponActor->GetRootComponent())
				{
					WeaponFallbackLocation = RootComponent->GetComponentLocation();
				}
				else
				{
					WeaponFallbackLocation = WeaponActor->GetActorLocation();
				}
				bHasWeaponFallback = true;
			}
		}

		if (bHasWeaponFallback)
		{
			return WeaponFallbackLocation;
		}
	}

	// Existing weapons without a spawned actor continue to use the pawn location.
	return AvatarPawn->GetActorLocation();
}

FTransform ULyraGameplayAbility_RangedWeapon::GetTargetingTransform(APawn* SourcePawn, ELyraAbilityTargetingSource Source) const
{
	check(SourcePawn);
	AController* SourcePawnController = SourcePawn->GetController(); 
	ULyraWeaponStateComponent* WeaponStateComponent = (SourcePawnController != nullptr) ? SourcePawnController->FindComponentByClass<ULyraWeaponStateComponent>() : nullptr;

	// The caller should determine the transform without calling this if the mode is custom!
	check(Source != ELyraAbilityTargetingSource::Custom);

	const FVector ActorLoc = SourcePawn->GetActorLocation();
	FQuat AimQuat = SourcePawn->GetActorQuat();
	AController* Controller = SourcePawn->GetController();
	FVector SourceLoc;

	double FocalDistance = 1024.0f;
	FVector FocalLoc;

	FVector CamLoc;
	FRotator CamRot;
	bool bFoundFocus = false;


	if ((Controller != nullptr) && ((Source == ELyraAbilityTargetingSource::CameraTowardsFocus) || (Source == ELyraAbilityTargetingSource::PawnTowardsFocus) || (Source == ELyraAbilityTargetingSource::WeaponTowardsFocus)))
	{
		// Get camera position for later
		bFoundFocus = true;

		APlayerController* PC = Cast<APlayerController>(Controller);
		if (PC != nullptr)
		{
			PC->GetPlayerViewPoint(/*out*/ CamLoc, /*out*/ CamRot);
		}
		else
		{
			SourceLoc = GetWeaponTargetingSourceLocation();
			CamLoc = SourceLoc;
			CamRot = Controller->GetControlRotation();
		}

		// Determine initial focal point to 
		FVector AimDir = CamRot.Vector().GetSafeNormal();
		FocalLoc = CamLoc + (AimDir * FocalDistance);

		// Move the start and focal point up in front of pawn
		if (PC)
		{
			const FVector WeaponLoc = GetWeaponTargetingSourceLocation();
			CamLoc = FocalLoc + (((WeaponLoc - FocalLoc) | AimDir) * AimDir);
			FocalLoc = CamLoc + (AimDir * FocalDistance);
		}
		//Move the start to be the HeadPosition of the AI
		else if (AAIController* AIController = Cast<AAIController>(Controller))
		{
			CamLoc = SourcePawn->GetActorLocation() + FVector(0, 0, SourcePawn->BaseEyeHeight);
		}

		if (Source == ELyraAbilityTargetingSource::CameraTowardsFocus)
		{
			// If we're camera -> focus then we're done
			return FTransform(CamRot, CamLoc);
		}
	}

	if ((Source == ELyraAbilityTargetingSource::WeaponForward) || (Source == ELyraAbilityTargetingSource::WeaponTowardsFocus))
	{
		SourceLoc = GetWeaponTargetingSourceLocation();
	}
	else
	{
		// Either we want the pawn's location, or we failed to find a camera
		SourceLoc = ActorLoc;
	}

	if (bFoundFocus && ((Source == ELyraAbilityTargetingSource::PawnTowardsFocus) || (Source == ELyraAbilityTargetingSource::WeaponTowardsFocus)))
	{
		// Return a rotator pointing at the focal point from the source
		return FTransform((FocalLoc - SourceLoc).Rotation(), SourceLoc);
	}

	// If we got here, either we don't have a camera or we don't want to use it, either way go forward
	return FTransform(AimQuat, SourceLoc);
}

FHitResult ULyraGameplayAbility_RangedWeapon::DoSingleBulletTrace(const FVector& StartTrace, const FVector& EndTrace, float SweepRadius, bool bIsSimulated, OUT TArray<FHitResult>& OutHits) const
{
#if ENABLE_DRAW_DEBUG
	if (LyraConsoleVariables::DrawBulletTracesDuration > 0.0f)
	{
		static float DebugThickness = 1.0f;
		DrawDebugLine(GetWorld(), StartTrace, EndTrace, FColor::Red, false, LyraConsoleVariables::DrawBulletTracesDuration, 0, DebugThickness);
	}
#endif // ENABLE_DRAW_DEBUG

	FHitResult Impact;

	// Trace and process instant hit if something was hit
	// First trace without using sweep radius
	if (FindFirstPawnHitResult(OutHits) == INDEX_NONE)
	{
		Impact = WeaponTrace(StartTrace, EndTrace, /*SweepRadius=*/ 0.0f, bIsSimulated, /*out*/ OutHits);
	}

	if (FindFirstPawnHitResult(OutHits) == INDEX_NONE)
	{
		// If this weapon didn't hit anything with a line trace and supports a sweep radius, try that
		if (SweepRadius > 0.0f)
		{
			TArray<FHitResult> SweepHits;
			Impact = WeaponTrace(StartTrace, EndTrace, SweepRadius, bIsSimulated, /*out*/ SweepHits);

			// If the trace with sweep radius enabled hit a pawn, check if we should use its hit results
			const int32 FirstPawnIdx = FindFirstPawnHitResult(SweepHits);
			if (SweepHits.IsValidIndex(FirstPawnIdx))
			{
				// If we had a blocking hit in our line trace that occurs in SweepHits before our
				// hit pawn, we should just use our initial hit results since the Pawn hit should be blocked
				bool bUseSweepHits = true;
				for (int32 Idx = 0; Idx < FirstPawnIdx; ++Idx)
				{
					const FHitResult& CurHitResult = SweepHits[Idx];

					auto Pred = [&CurHitResult](const FHitResult& Other)
					{
						return Other.HitObjectHandle == CurHitResult.HitObjectHandle;
					};
					if (CurHitResult.bBlockingHit && OutHits.ContainsByPredicate(Pred))
					{
						bUseSweepHits = false;
						break;
					}
				}

				if (bUseSweepHits)
				{
					OutHits = SweepHits;
				}
			}
		}
	}

	return Impact;
}

void ULyraGameplayAbility_RangedWeapon::PerformLocalTargeting(OUT TArray<FHitResult>& OutHits)
{
	APawn* const AvatarPawn = Cast<APawn>(GetAvatarActorFromActorInfo());

	ULyraRangedWeaponInstance* WeaponData = GetWeaponInstance();
	if (AvatarPawn && AvatarPawn->IsLocallyControlled() && WeaponData)
	{
		FRangedWeaponFiringInput InputData;
		InputData.WeaponData = WeaponData;
		InputData.bCanPlayBulletFX = (AvatarPawn->GetNetMode() != NM_DedicatedServer);

		// The reticle ray must originate at the actual camera. The physical bullet path is
		// solved separately from the muzzle in TraceBulletsInCartridge.
		FVector CameraLocation;
		FRotator CameraRotation;
		if (APlayerController* PlayerController = Cast<APlayerController>(AvatarPawn->GetController()))
		{
			PlayerController->GetPlayerViewPoint(/*out*/ CameraLocation, /*out*/ CameraRotation);
		}
		else
		{
			CameraLocation = AvatarPawn->GetPawnViewLocation();
			CameraRotation = AvatarPawn->GetControlRotation();
		}

		InputData.CameraLocation = CameraLocation;
		InputData.MuzzleLocation = GetWeaponTargetingSourceLocation();
		InputData.AimDir = CameraRotation.Vector().GetSafeNormal();
		InputData.EndAim = CameraLocation + InputData.AimDir * WeaponData->GetMaxTraceDistance();

#if ENABLE_DRAW_DEBUG
		if (LyraConsoleVariables::DrawBulletTracesDuration > 0.0f)
		{
			static float DebugThickness = 2.0f;
			DrawDebugLine(GetWorld(), InputData.CameraLocation, InputData.CameraLocation + (InputData.AimDir * 100.0f), FColor::Yellow, false, LyraConsoleVariables::DrawBulletTracesDuration, 0, DebugThickness);
			DrawDebugPoint(GetWorld(), InputData.MuzzleLocation, 5.0f, FColor::Blue, false, LyraConsoleVariables::DrawBulletTracesDuration);
		}
#endif

		TraceBulletsInCartridge(InputData, /*out*/ OutHits);
	}
}

void ULyraGameplayAbility_RangedWeapon::TraceBulletsInCartridge(const FRangedWeaponFiringInput& InputData, OUT TArray<FHitResult>& OutHits)
{
	ULyraRangedWeaponInstance* WeaponData = InputData.WeaponData;
	check(WeaponData);

	const int32 BulletsPerCartridge = WeaponData->GetBulletsPerCartridge();

	// ------------------------------------------------------------------
	// 散布快照（资产散布模型）
	//
	// 在**发弹这一刻**把本发实际使用的锥角记进运行时状态，随后由 ApplyShot 写进
	// FRecoilShotResult::SpreadAngle，最终出现在 CSV 的第 8 列。
	//
	// 为什么必须在这里取：Lyra 的既有顺序是「先按当前散布打出去 → 再加热」
	// （AddSpread 在 OnTargetDataReadyCallback 里，本函数在其之前），
	// 而 AddRecoil/ApplyShot 又发生在加热之后 —— 到那时 CurrentSpreadAngle
	// 已经是"下一发要用的值"了。不在这里留快照，CSV 这一列会整体错位一发。
	//
	// 未启用资产散布时这个值恒为 0，写入后不会被使用。
	// ------------------------------------------------------------------
	const float ActualSpreadAngle = WeaponData->GetEffectiveSpreadAngle();
	WeaponData->NotifyShotSpreadUsed(ActualSpreadAngle);
	const float HalfSpreadAngleInRadians = LyraWeaponSpreadMath::HalfAngleRadians(ActualSpreadAngle);

	for (int32 BulletIndex = 0; BulletIndex < BulletsPerCartridge; ++BulletIndex)
	{
		// InputData.AimDir comes from GetPlayerViewPoint(), so it already contains
		// the recoil currently visible in the camera. Applying the current shot's
		// kick again here double-counts recoil and puts bullets outside the reticle.
		// The camera kick then affects the aim direction sampled by the next shot.
		const FVector BulletDir = VRandConeNormalDistribution(InputData.AimDir, HalfSpreadAngleInRadians, WeaponData->GetSpreadExponent());

		// Step 1: probe from the camera along the (spread-adjusted) reticle direction.
		const float MaxTraceDistance = WeaponData->GetMaxTraceDistance();
		const FVector CameraTraceEnd = InputData.CameraLocation + (BulletDir * MaxTraceDistance);
		TArray<FHitResult> CameraHits;
		WeaponTrace(InputData.CameraLocation, CameraTraceEnd, /*SweepRadius=*/ 0.0f, /*bIsSimulated=*/ false, CameraHits);

		float IntersectionDistance = MaxTraceDistance;
		FVector IntersectionPoint = CameraTraceEnd;
		float ClosestHitDistanceSquared = TNumericLimits<float>::Max();
		for (const FHitResult& CameraHit : CameraHits)
		{
			// A friendly pawn should not become the camera intersection that bends the
			// bullet toward it. World geometry and hostile pawns remain valid blockers.
			if (APawn* HitPawn = Cast<APawn>(CameraHit.GetActor()))
			{
				if (ULyraTeamSubsystem* TeamSubsystem = UWorld::GetSubsystem<ULyraTeamSubsystem>(GetWorld()))
				{
					if (!TeamSubsystem->CanCauseDamage(GetControllerFromActorInfo(), HitPawn))
					{
						continue;
					}
				}
			}

			const float HitDistanceSquared = FVector::DistSquared(InputData.CameraLocation, CameraHit.ImpactPoint);
			if (HitDistanceSquared < ClosestHitDistanceSquared)
			{
				ClosestHitDistanceSquared = HitDistanceSquared;
				IntersectionPoint = CameraHit.ImpactPoint;
				IntersectionDistance = FMath::Sqrt(HitDistanceSquared);
			}
		}

		// Step 2: define the point where the physical path becomes parallel to the reticle.
		const float CorrectedPointDistance = FMath::Max(0.0f, WeaponData->GetCorrectedPointDistance());
		const FVector CorrectedPoint = InputData.CameraLocation + (BulletDir * CorrectedPointDistance);
		const FVector BulletEnd = InputData.CameraLocation + (BulletDir * WeaponData->GetMaxDamageRange());

		TArray<FHitResult> SegmentHits;
		FHitResult Impact(ForceInit);
		bool bBulletWasBlocked = false;

		if (CorrectedPointDistance <= KINDA_SMALL_NUMBER)
		{
			// Explicit zero is the documented degenerate case: fire directly from the
			// reticle ray and do not create a muzzle-to-camera segment.
			Impact = DoSingleBulletTrace(InputData.CameraLocation, BulletEnd, WeaponData->GetBulletTraceSweepRadius(), /*bIsSimulated=*/ false, SegmentHits);
			bBulletWasBlocked = SegmentHits.Num() > 0;
			if (!bBulletWasBlocked)
			{
				Impact.Location = BulletEnd;
				Impact.ImpactPoint = BulletEnd;
				Impact.TraceStart = InputData.CameraLocation;
				Impact.TraceEnd = BulletEnd;
			}
		}
		else if (IntersectionDistance <= CorrectedPointDistance)
		{
			// The camera sees an obstacle before the correction point: the muzzle-to-wall
			// segment is the complete bullet path, so the projectile cannot pass the wall.
			Impact = DoSingleBulletTrace(InputData.MuzzleLocation, IntersectionPoint, WeaponData->GetBulletTraceSweepRadius(), /*bIsSimulated=*/ false, SegmentHits);
			bBulletWasBlocked = SegmentHits.Num() > 0;
		}
		else
		{
			// Normal distance: first validate the visible muzzle-to-correction segment.
			Impact = DoSingleBulletTrace(InputData.MuzzleLocation, CorrectedPoint, WeaponData->GetBulletTraceSweepRadius(), /*bIsSimulated=*/ false, SegmentHits);
			bBulletWasBlocked = SegmentHits.Num() > 0;

			if (!bBulletWasBlocked)
			{
				// Then continue from the correction point along the reticle direction.
				TArray<FHitResult> FinalSegmentHits;
				Impact = DoSingleBulletTrace(CorrectedPoint, BulletEnd, WeaponData->GetBulletTraceSweepRadius(), /*bIsSimulated=*/ false, FinalSegmentHits);
				SegmentHits = MoveTemp(FinalSegmentHits);
				if (SegmentHits.Num() == 0)
				{
					Impact.Location = BulletEnd;
					Impact.ImpactPoint = BulletEnd;
					Impact.TraceStart = CorrectedPoint;
					Impact.TraceEnd = BulletEnd;
				}
			}
		}

		if (SegmentHits.Num() > 0)
		{
			OutHits.Append(SegmentHits);
#if ENABLE_DRAW_DEBUG
			if (LyraConsoleVariables::DrawBulletHitDuration > 0.0f)
			{
				DrawDebugPoint(GetWorld(), Impact.ImpactPoint, LyraConsoleVariables::DrawBulletHitRadius, FColor::Red, false, LyraConsoleVariables::DrawBulletHitDuration);
			}
#endif
		}
		else
		{
			// Keep one synthetic result per bullet so tracer/FX code still has a path.
			OutHits.Add(Impact);
		}
	}
}

void ULyraGameplayAbility_RangedWeapon::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// Bind target data callback
	UAbilitySystemComponent* MyAbilityComponent = CurrentActorInfo->AbilitySystemComponent.Get();
	check(MyAbilityComponent);

	OnTargetDataReadyCallbackDelegateHandle = MyAbilityComponent->AbilityTargetDataSetDelegate(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey()).AddUObject(this, &ThisClass::OnTargetDataReadyCallback);

	// Update the last firing time
	ULyraRangedWeaponInstance* WeaponData = GetWeaponInstance();
	check(WeaponData);
	WeaponData->UpdateFiringTime();

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void ULyraGameplayAbility_RangedWeapon::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsEndAbilityValid(Handle, ActorInfo))
	{
		if (ScopeLockCount > 0)
		{
			WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility, Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
			return;
		}

		UAbilitySystemComponent* MyAbilityComponent = CurrentActorInfo->AbilitySystemComponent.Get();
		check(MyAbilityComponent);

		// When ability ends, consume target data and remove delegate
		MyAbilityComponent->AbilityTargetDataSetDelegate(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey()).Remove(OnTargetDataReadyCallbackDelegateHandle);
		MyAbilityComponent->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());

		// Automatic-weapon audio can be emitted by a persistent component on the weapon,
		// or by transient components spawned by a GameplayCue.  The latter are often
		// owned by the world rather than the weapon actor, so walking attached actors
		// alone misses them.  Build the complete avatar/weapon actor set, then stop
		// every audio component in this world that is owned by (or attached to) one of
		// those actors.  This also catches shell/eject and other continuous layers.
		if (AActor* Avatar = GetAvatarActorFromActorInfo())
		{
			TArray<AActor*> AttachedActors;
			Avatar->GetAttachedActors(AttachedActors, /*bResetArray=*/true, /*bIncludeDescendants=*/true);
			TSet<AActor*> RelevantActors;
			RelevantActors.Add(Avatar);
			for (AActor* AttachedActor : AttachedActors)
			{
				if (AttachedActor)
				{
					RelevantActors.Add(AttachedActor);
				}
			}

			auto StopAudioComponent = [](UAudioComponent* AudioComponent)
			{
				if (AudioComponent)
				{
					// Stop even when IsPlaying() is false: MetaSound and queued wave
					// instances can still have a pending release after playback stops.
					AudioComponent->Stop();
				}
			};

			for (TObjectIterator<UAudioComponent> It; It; ++It)
			{
				UAudioComponent* AudioComponent = *It;
				if (!AudioComponent || AudioComponent->GetWorld() != Avatar->GetWorld())
				{
					continue;
				}

				const bool bOwnedByWeaponActor = RelevantActors.Contains(AudioComponent->GetOwner());
				const bool bAttachedToWeaponActor = AudioComponent->GetAttachParent()
					&& RelevantActors.Contains(AudioComponent->GetAttachParent()->GetOwner());
				if (bOwnedByWeaponActor || bAttachedToWeaponActor)
				{
					StopAudioComponent(AudioComponent);
				}
			}

			// Also stop components returned directly by the actor in case they are
			// not visible to the global iterator during teardown.
			TArray<AActor*> ActorsToScan;
			ActorsToScan.Reserve(RelevantActors.Num());
			for (AActor* RelevantActor : RelevantActors)
			{
				ActorsToScan.Add(RelevantActor);
			}
			for (AActor* AttachedActor : ActorsToScan)
			{
				if (!AttachedActor)
				{
					continue;
				}

				TArray<UAudioComponent*> AudioComponents;
				AttachedActor->GetComponents<UAudioComponent>(AudioComponents);
				for (UAudioComponent* AudioComponent : AudioComponents)
				{
					StopAudioComponent(AudioComponent);
				}
			}
		}

		Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	}
}

void ULyraGameplayAbility_RangedWeapon::OnTargetDataReadyCallback(const FGameplayAbilityTargetDataHandle& InData, FGameplayTag ApplicationTag)
{
	UAbilitySystemComponent* MyAbilityComponent = CurrentActorInfo->AbilitySystemComponent.Get();
	check(MyAbilityComponent);

	if (const FGameplayAbilitySpec* AbilitySpec = MyAbilityComponent->FindAbilitySpecFromHandle(CurrentSpecHandle))
	{
		FScopedPredictionWindow	ScopedPrediction(MyAbilityComponent);

		// Take ownership of the target data to make sure no callbacks into game code invalidate it out from under us
		FGameplayAbilityTargetDataHandle LocalTargetDataHandle(MoveTemp(const_cast<FGameplayAbilityTargetDataHandle&>(InData)));

		const bool bShouldNotifyServer = CurrentActorInfo->IsLocallyControlled() && !CurrentActorInfo->IsNetAuthority();
		if (bShouldNotifyServer)
		{
			MyAbilityComponent->CallServerSetReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey(), LocalTargetDataHandle, ApplicationTag, MyAbilityComponent->ScopedPredictionKey);
		}

		const bool bIsTargetDataValid = true;

		bool bProjectileWeapon = false;

#if WITH_SERVER_CODE
		if (!bProjectileWeapon)
		{
			if (AController* Controller = GetControllerFromActorInfo())
			{
				if (Controller->GetLocalRole() == ROLE_Authority)
				{
					// Confirm hit markers
					if (ULyraWeaponStateComponent* WeaponStateComponent = Controller->FindComponentByClass<ULyraWeaponStateComponent>())
					{
						TArray<uint8> HitReplaces;
						for (uint8 i = 0; (i < LocalTargetDataHandle.Num()) && (i < 255); ++i)
						{
							if (FGameplayAbilityTargetData_SingleTargetHit* SingleTargetHit = static_cast<FGameplayAbilityTargetData_SingleTargetHit*>(LocalTargetDataHandle.Get(i)))
							{
								if (SingleTargetHit->bHitReplaced)
								{
									HitReplaces.Add(i);
								}
							}
						}

						WeaponStateComponent->ClientConfirmTargetData(LocalTargetDataHandle.UniqueId, bIsTargetDataValid, HitReplaces);
					}

				}
			}
		}
#endif //WITH_SERVER_CODE


		// See if we still have ammo
		if (bIsTargetDataValid && CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo))
		{
			// We fired the weapon, add spread
			ULyraRangedWeaponInstance* WeaponData = GetWeaponInstance();
			check(WeaponData);
			WeaponData->AddSpread();

			// 后坐力相机链的每发累加。与 AddSpread() 并列但完全独立：
			// AddSpread 管 Lyra 原有扩散，AddRecoil 管后坐力，两者互不影响
			// （开发计划 §P3「后坐力偏移叠加在扩散之前，两者独立可关」）。
			WeaponData->AddRecoil();

			// Let the blueprint do stuff like apply effects to the targets
			OnRangedWeaponTargetDataReady(LocalTargetDataHandle);
		}
		else
		{
			UE_LOG(LogLyraAbilitySystem, Warning, TEXT("Weapon ability %s failed to commit (bIsTargetDataValid=%d)"), *GetPathName(), bIsTargetDataValid ? 1 : 0);
			K2_EndAbility();
		}
	}

	// We've processed the data
	MyAbilityComponent->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());
}

void ULyraGameplayAbility_RangedWeapon::StartRangedWeaponTargeting()
{
	check(CurrentActorInfo);

	AActor* AvatarActor = CurrentActorInfo->AvatarActor.Get();
	check(AvatarActor);

	UAbilitySystemComponent* MyAbilityComponent = CurrentActorInfo->AbilitySystemComponent.Get();
	check(MyAbilityComponent);

	AController* Controller = GetControllerFromActorInfo();
	check(Controller);
	ULyraWeaponStateComponent* WeaponStateComponent = Controller->FindComponentByClass<ULyraWeaponStateComponent>();

	TArray<FHitResult> FoundHits;
	PerformLocalTargeting(/*out*/ FoundHits);

	// Fill out the target data from the hit results
	FGameplayAbilityTargetDataHandle TargetData;
	TargetData.UniqueId = WeaponStateComponent ? WeaponStateComponent->GetUnconfirmedServerSideHitMarkerCount() : 0;

	if (FoundHits.Num() > 0)
	{
		const int32 CartridgeID = FMath::Rand();

		for (const FHitResult& FoundHit : FoundHits)
		{
			FLyraGameplayAbilityTargetData_SingleTargetHit* NewTargetData = new FLyraGameplayAbilityTargetData_SingleTargetHit();
			NewTargetData->HitResult = FoundHit;
			NewTargetData->CartridgeID = CartridgeID;

			TargetData.Add(NewTargetData);
		}
	}

	// Send hit marker information
	if (WeaponStateComponent != nullptr)
	{
		WeaponStateComponent->AddUnconfirmedServerSideHitMarkers(TargetData, FoundHits);
	}

	// Process the target data immediately
	OnTargetDataReadyCallback(TargetData, FGameplayTag());
}

