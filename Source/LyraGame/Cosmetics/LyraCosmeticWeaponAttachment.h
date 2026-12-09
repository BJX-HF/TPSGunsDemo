#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

// A pose follower scales only equipment sockets. The original Lyra animation
// driver, character capsule and visible retargeted body remain full size.
namespace LyraCosmeticWeaponAttachment
{
inline const FName DriverName(TEXT("CosmeticWeaponDriver"));
inline const FName SirisFitTag(TEXT("SirisWeaponFit"));
inline constexpr float SirisScale = 0.82f;
inline const FVector SirisOffset(0.0, 0.0, 12.0);

inline USkeletalMeshComponent* FindDriver(AActor* Pawn)
{
	if (!Pawn) { return nullptr; }
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(Pawn);
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		if (Mesh->GetFName() == DriverName) { return Mesh; }
	}
	return nullptr;
}

inline void UpdateDriver(ACharacter* Character, bool bFitSiris)
{
	if (!Character) { return; }
	USkeletalMeshComponent* Source = Character->GetMesh();
	USkeletalMeshComponent* Driver = FindDriver(Character);
	if (!Driver && bFitSiris)
	{
		Driver = NewObject<USkeletalMeshComponent>(Character, DriverName);
		Driver->SetupAttachment(Source);
		Driver->SetNetAddressable();
		Driver->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Driver->SetHiddenInGame(true, false);
		Driver->SetCastShadow(false);
		Character->AddInstanceComponent(Driver);
		Driver->RegisterComponent();
	}
	if (!Driver) { return; }
	Driver->SetSkeletalMesh(Source->GetSkeletalMeshAsset());
	Driver->SetLeaderPoseComponent(Source);
	Driver->SetRelativeTransform(FTransform(FQuat::Identity, bFitSiris ? SirisOffset : FVector::ZeroVector,
		FVector(bFitSiris ? SirisScale : 1.0f)));
	// Cosmetic selection may finish after equipment spawning. Move only actors
	// already socket-attached to the original animation driver, never body parts.
	TArray<AActor*> AttachedActors;
	Character->GetAttachedActors(AttachedActors);
	for (AActor* Actor : AttachedActors)
	{
		USceneComponent* Root = Actor->GetRootComponent();
		if (Actor->GetOwner() == Character && Root && Root->GetAttachParent() == Source && !Root->GetAttachSocketName().IsNone())
		{
			Actor->AttachToComponent(Driver, FAttachmentTransformRules::KeepRelativeTransform, Root->GetAttachSocketName());
		}
	}
}
}
