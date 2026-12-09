#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimRootMotionProvider.h"
#include "AnimNodes/AnimNode_RetargetPoseFromMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ChildActorComponent.h"
#include "Cosmetics/LyraPawnComponent_CharacterParts.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameplayTagAssetInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Misc/MemStack.h"
#include "UObject/UnrealType.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"

// Nonvisual integration test: real Lyra cosmetic spawning and runtime retarget node.
int32 ValidateSirisRuntime(const FString& Params)
{
	FString Report;
	int32 Failures = 0;
	FString AnimationListPath;
	const bool bCustomAnimations = FParse::Value(*Params, TEXT("SirisAnimationList="), AnimationListPath);
	const bool bValidateRouting = FParse::Param(*Params, TEXT("ValidateSnowbreakRouting"));
	TArray<FString> RequestedAnimations;
	if (bCustomAnimations)
	{
		if (!FFileHelper::LoadFileToStringArray(RequestedAnimations, *AnimationListPath))
		{
			UE_LOG(LogTemp, Error, TEXT("Cannot read Siris animation list: %s"), *AnimationListPath);
			return 1;
		}
		for (FString& Path : RequestedAnimations) { Path.TrimStartAndEndInline(); }
		RequestedAnimations.RemoveAll([](const FString& Path) { return Path.IsEmpty() || Path.StartsWith(TEXT("#")); });
		if (RequestedAnimations.IsEmpty())
		{
			UE_LOG(LogTemp, Error, TEXT("Siris animation list contains no assets."));
			return 1;
		}
		Report += TEXT("Custom animation list: ") + AnimationListPath + TEXT("\n");
	}
	auto Verify = [&](bool bPass, const FString& Detail)
	{
		Report += FString::Printf(TEXT("%s %s\n"), bPass ? TEXT("PASS") : TEXT("FAIL"), *Detail);
		if (!bPass) { ++Failures; }
		UE_LOG(LogTemp, Display, TEXT("Siris validation: %s %s"), bPass ? TEXT("PASS") : TEXT("FAIL"), *Detail);
	};
	UWorld::InitializationValues Values;
	Values.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::GamePreview, false, TEXT("SirisValidation"), nullptr, true, ERHIFeatureLevel::Num, &Values);
	UClass* PawnClass = LoadClass<ACharacter>(nullptr, TEXT("/ShooterCore/Game/B_Hero_ShooterMannequin.B_Hero_ShooterMannequin_C"));
	UClass* PartClass = LoadClass<AActor>(nullptr, TEXT("/Game/Characters/Siris_Youyou/Blueprints/B_Siris_CharacterPart.B_Siris_CharacterPart_C"));
	UClass* DriverClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base.ABP_Mannequin_Base_C"));
	ACharacter* Pawn = World->SpawnActor<ACharacter>(PawnClass);
	ULyraPawnComponent_CharacterParts* Cosmetics = Pawn ? Pawn->FindComponentByClass<ULyraPawnComponent_CharacterParts>() : nullptr;
	Verify(Cosmetics && PartClass, TEXT("Shared Lyra pawn has cosmetic assembler and Siris part class loads"));
	if (Cosmetics && PartClass)
	{
		FLyraCharacterPart Part;
		Part.PartClass = PartClass;
		// The cosmetic component is MinimalAPI; invoke its public Blueprint function.
		struct FAddPartParams { FLyraCharacterPart NewPart; FLyraCharacterPartHandle ReturnValue; } AddParams;
		AddParams.NewPart = Part;
		Cosmetics->ProcessEvent(Cosmetics->FindFunctionChecked(TEXT("AddCharacterPart")), &AddParams);
		TArray<AActor*> Actors;
		TArray<UChildActorComponent*> ChildComponents;
		Pawn->GetComponents(ChildComponents);
		for (UChildActorComponent* Child : ChildComponents)
		{
			if (Child->GetChildActor()) { Actors.Add(Child->GetChildActor()); }
		}
		Verify(Actors.Num() == 1, FString::Printf(TEXT("Spawned visible parts=%d"), Actors.Num()));
		USkeletalMeshComponent* Source = Pawn->GetMesh();
		USkeletalMeshComponent* Target = Actors.Num() ? Actors[0]->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		Verify(Source->GetAnimClass() == DriverClass, TEXT("Cosmetic application preserves original ABP_Mannequin_Base"));
		if (bValidateRouting)
		{
			struct FTagsParams { FGameplayTag RequiredPrefix; FGameplayTagContainer ReturnValue; } TagsParams;
			Cosmetics->ProcessEvent(Cosmetics->FindFunctionChecked(TEXT("GetCombinedTags")), &TagsParams);
			const FGameplayTag SirisTag = FGameplayTag::RequestGameplayTag(TEXT("Cosmetic.AnimationStyle.SirisYouyou"), false);
			Verify(SirisTag.IsValid() && TagsParams.ReturnValue.HasTagExact(SirisTag), TEXT("Spawned cosmetic assembler publishes Siris animation style tag"));
			for (const FString WeaponName : {TEXT("B_WeaponInstance_ak47"), TEXT("B_WeaponInstance_Rifle")})
			{
				UClass* WeaponClass = LoadClass<UObject>(nullptr, *(TEXT("/ShooterCore/Weapons/Rifle/") + WeaponName + TEXT(".") + WeaponName + TEXT("_C")));
				UObject* Weapon = WeaponClass ? WeaponClass->GetDefaultObject() : nullptr;
				Verify(Weapon != nullptr, TEXT("Weapon routing class loads: ") + WeaponName);
				if (!Weapon) { continue; }
				for (bool bEquipped : {true, false})
				{
					struct FPickParams { bool bEquipped = false; FGameplayTagContainer CosmeticTags; TSubclassOf<UAnimInstance> ReturnValue; } PickParams;
					PickParams.bEquipped = bEquipped;
					PickParams.CosmeticTags = TagsParams.ReturnValue;
					Weapon->ProcessEvent(Weapon->FindFunctionChecked(TEXT("PickBestAnimLayer")), &PickParams);
					const FString LayerName = bEquipped ? TEXT("ABP_Siris_Rifle") : TEXT("ABP_Siris_Unarmed");
					UClass* Expected = LoadClass<UAnimInstance>(nullptr, *(TEXT("/Game/Characters/Siris_Youyou/Animations/SnowbreakLayers/") + LayerName + TEXT(".") + LayerName + TEXT("_C")));
					Verify(Expected && PickParams.ReturnValue == Expected, WeaponName + TEXT(" actual PickBestAnimLayer selects ") + LayerName);
					if (Expected)
					{
						Source->LinkAnimClassLayers(Expected);
						Verify(Source->GetAnimInstance() && Source->GetAnimInstance()->GetLinkedAnimLayerInstanceByClass(Expected), TEXT("Base AnimBP instantiates linked layer ") + LayerName);
					}
					for (const FString BotName : {TEXT("B_Manny"), TEXT("B_Quinn")})
					{
						UClass* BotClass = LoadClass<AActor>(nullptr, *(TEXT("/Game/Characters/Cosmetics/") + BotName + TEXT(".") + BotName + TEXT("_C")));
						AActor* Bot = BotClass ? World->SpawnActor<AActor>(BotClass) : nullptr;
						IGameplayTagAssetInterface* TagInterface = Cast<IGameplayTagAssetInterface>(Bot);
						PickParams.CosmeticTags.Reset();
						if (TagInterface) { TagInterface->GetOwnedGameplayTags(PickParams.CosmeticTags); }
						Verify(TagInterface && !PickParams.CosmeticTags.HasTagExact(SirisTag), BotName + TEXT(" has no Siris animation tag"));
						Weapon->ProcessEvent(Weapon->FindFunctionChecked(TEXT("PickBestAnimLayer")), &PickParams);
						Verify(PickParams.ReturnValue && PickParams.ReturnValue != Expected, WeaponName + TEXT(" preserves stock selection for ") + BotName + (bEquipped ? TEXT(" equipped") : TEXT(" unequipped")));
						if (Bot) { Bot->Destroy(); }
					}
				}
			}
		}
		Verify(Source->VisibilityBasedAnimTickOption == EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones, TEXT("Invisible driver refreshes bone transforms"));
		Verify(Target && Target->GetSkeletalMeshAsset() && Target->GetSkeletalMeshAsset()->GetName() == TEXT("SK_Siris_Youyou"), TEXT("Visible component retains Siris mesh after cosmetics broadcast"));
		if (Target)
		{
			for (USkeletalMeshComponent* Component : {Source, Target})
			{
				const FReferenceSkeleton& Ref = Component->GetSkeletalMeshAsset()->GetRefSkeleton();
				Report += Component->GetSkeletalMeshAsset()->GetName() + TEXT(" bounds=") + Component->GetSkeletalMeshAsset()->GetBounds().BoxExtent.ToString() + TEXT("\n");
				for (int32 Index = 0; Index < FMath::Min(20, Ref.GetNum()); ++Index)
				{
					Report += FString::Printf(TEXT("REF %s parent=%d %s\n"), *Ref.GetBoneName(Index).ToString(), Ref.GetParentIndex(Index), *Ref.GetRefBonePose()[Index].ToString());
				}
			}
			Target->InitAnim(true);
			Verify(Target->GetAnimInstance() != nullptr, TEXT("Siris animation instance initializes"));
			TArray<FString> Animations = {
				TEXT("Unarmed/MM_Unarmed_Jog_Fwd"), TEXT("Unarmed/MM_Unarmed_Jog_Left"),
				TEXT("Unarmed/MM_Unarmed_Jump_Start"), TEXT("Rifle/MM_Rifle_Jog_Fwd")
			};
			if (bCustomAnimations) { Animations = RequestedAnimations; }
			// Deterministic sequence stimuli exercise the actual cosmetic retarget chain.
			// Linked-layer routing is audited separately; this does not run the gameplay state machine.
			Source->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			int32 ExpectedJogStrideChecks = 0;
			int32 JogStrideThresholdChecks = 0;
			for (const FString& Name : Animations)
			{
				const FString AssetPath = bCustomAnimations ? Name : TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/") + Name;
				UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, *AssetPath);
				Verify(Sequence != nullptr, TEXT("Source animation ") + Name);
				if (!Sequence) { continue; }
				const bool bMatchingSkeleton = Sequence->GetSkeleton() == Source->GetSkeletalMeshAsset()->GetSkeleton();
				Verify(bMatchingSkeleton, TEXT("Animation matches Manny driver skeleton: ") + Name);
				if (!bMatchingSkeleton) { continue; }
				const bool bJogStride = Sequence->GetName().Contains(TEXT("_Jog_"), ESearchCase::CaseSensitive);
				if (bCustomAnimations && bJogStride) { ++ExpectedJogStrideChecks; }
				Source->SetAnimation(Sequence);
				TArray<FTransform> FirstPose;
				bool bAllSampledBonesFinite = true;
				for (int32 Frame = 0; Frame < 20; ++Frame)
				{
					Source->SetPosition(Sequence->GetPlayLength() * Frame / 20.f, false);
					Source->TickAnimation(1.f / 60.f, false);
					Source->RefreshBoneTransforms();
					Target->TickAnimation(1.f / 60.f, false);
					Target->RefreshBoneTransforms();
					for (const FTransform& Transform : Target->GetComponentSpaceTransforms())
					{
						bAllSampledBonesFinite &= !Transform.ContainsNaN() && Transform.GetTranslation().GetAbsMax() < 1000
							&& Transform.GetScale3D().GetAbsMin() > 0.5 && Transform.GetScale3D().GetAbsMax() < 2.0;
					}
					if (Frame == 0) { FirstPose = Target->GetComponentSpaceTransforms(); }
				}
				if (bCustomAnimations && Sequence->bForceRootLock && Sequence->bEnableRootMotion)
				{
					// Match normal sequence evaluation under MontagesOnly: lock the output
					// root while retaining the independent root-motion attribute for warping.
					// This checks the sequence path, not the gameplay state machine.
					const UE::Anim::IAnimRootMotionProvider* Provider = UE::Anim::IAnimRootMotionProvider::IsAvailable() ? UE::Anim::IAnimRootMotionProvider::Get() : nullptr;
					Verify(Provider != nullptr, TEXT("Animation-warping root-motion provider available: ") + Name);
					if (Provider)
					{
						bool bAttributesPresent = true;
						bool bLockedRoot = true;
						bool bDeltasMatch = true;
						double MinSpeed = TNumericLimits<double>::Max();
						double MaxDeltaError = 0.0;
						FTransform FirstRoot = FTransform::Identity;
						const double Length = Sequence->GetPlayLength();
						const float Step = FMath::Min(1.f / 60.f, static_cast<float>(Length / 8.0));
						for (int32 Sample = 0; Sample < 17; ++Sample)
						{
							FMemMark Mark(FMemStack::Get());
							// The last range crosses the loop seam, where a naive time
							// subtraction would produce a false backwards root delta.
							const float Previous = static_cast<float>(Sample < 16 ? Length * Sample / 16.0 : Length - Step * 0.5);
							FDeltaTimeRecord Range;
							Range.Set(Previous, Step);
							FAnimExtractContext Extraction(FMath::Fmod(static_cast<double>(Previous) + Step, Length), false, Range, true);
							FPoseContext Pose(Source->GetAnimInstance()->GetRequiredBones());
							Pose.ResetToRefPose();
							FAnimationPoseData PoseData(Pose);
							Sequence->GetAnimationPose(PoseData, Extraction);
							const FTransform Root = Pose.Pose[FCompactPoseBoneIndex(0)];
							if (Sample == 0) { FirstRoot = Root; }
							bLockedRoot &= !Root.ContainsNaN() && Root.Equals(FirstRoot, 0.0001);
							FTransform AttributeDelta = FTransform::Identity;
							const bool bFound = Provider->ExtractRootMotion(Pose.CustomAttributes, AttributeDelta);
							bAttributesPresent &= bFound && !AttributeDelta.ContainsNaN();
							if (bFound)
							{
								const FTransform Expected = Sequence->ExtractRootMotion(Extraction);
								MaxDeltaError = FMath::Max(MaxDeltaError, FVector::Distance(AttributeDelta.GetTranslation(), Expected.GetTranslation()));
								bDeltasMatch &= AttributeDelta.Equals(Expected, 0.001);
								MinSpeed = FMath::Min(MinSpeed, AttributeDelta.GetTranslation().Size() / Step);
							}
						}
						Verify(bLockedRoot, TEXT("MontagesOnly sequence output root stays locked: ") + Name);
						Verify(bAttributesPresent && bDeltasMatch, FString::Printf(TEXT("Root-motion attributes match source track including loop seam (max error=%.6f cm): %s"), MaxDeltaError, *Name));
						// The stride-warping speed floor belongs to actual Jog assets.
						// Stock air-loop fallbacks may legitimately expose an identity
						// root-motion attribute. They still pass the same provider,
						// locked-root and source-delta checks above, including the seam.
						if (bJogStride)
						{
							++JogStrideThresholdChecks;
							Verify(bAttributesPresent && MinSpeed > 10.0, FString::Printf(TEXT("Jog root-motion attribute exceeds default stride threshold (min=%.3f cm/s): %s"), MinSpeed, *Name));
						}
						else
						{
							Report += FString::Printf(TEXT("INFO Non-Jog root-motion speed (stride minimum not applicable; provider, locked-root and source-attribute checks still enforced, min=%.3f cm/s): %s\n"), MinSpeed, *Name);
						}
					}
				}
				const TArray<FTransform>& LastPose = Target->GetComponentSpaceTransforms();
				bool bFinite = LastPose.Num() > 0 && bAllSampledBonesFinite;
				int32 BadBones = 0;
				for (int32 Index = 0; Index < LastPose.Num(); ++Index)
				{
					const FTransform& Transform = LastPose[Index];
					if ((Transform.ContainsNaN() || Transform.GetTranslation().GetAbsMax() >= 1000 || Transform.GetScale3D().GetAbsMin() <= 0.5 || Transform.GetScale3D().GetAbsMax() >= 2.0) && BadBones++ < 3)
					{
						Report += FString::Printf(TEXT("BAD %s %s\n"), *Target->GetBoneName(Index).ToString(), *Transform.ToString());
					}
					bFinite &= !Transform.ContainsNaN() && Transform.GetTranslation().GetAbsMax() < 1000 && Transform.GetScale3D().GetAbsMin() > 0.5 && Transform.GetScale3D().GetAbsMax() < 2.0;
				}
				Report += TEXT("SOURCE PELVIS ") + Source->GetComponentSpaceTransforms()[Source->GetBoneIndex(TEXT("pelvis"))].ToString() + TEXT("\n");
				Report += TEXT("TARGET PELVIS ") + LastPose[Target->GetBoneIndex(TEXT("腰"))].ToString() + TEXT("\n");
				Verify(bFinite, TEXT("Finite, noncollapsed target bones: ") + Name);
				const FSkeletalMeshLODRenderData& LOD = Target->GetSkeletalMeshAsset()->GetResourceForRendering()->LODRenderData[0];
				TArray<FMatrix44f> RefToLocal;
				Target->GetCurrentRefToLocalMatrices(RefToLocal, 0);
				TArray<FVector3f> Positions;
				USkeletalMeshComponent::ComputeSkinnedPositions(Target, Positions, RefToLocal, LOD, *Target->GetSkinWeightBuffer(0));
				FBox3f Bounds(ForceInit);
				bool bValidVertices = Positions.Num() > 1000;
				for (const FVector3f& Position : Positions)
				{
					bValidVertices &= !Position.ContainsNaN() && Position.GetAbsMax() < 1000;
					Bounds += Position;
				}
				Verify(bValidVertices && Bounds.GetSize().Z > 40 && Bounds.GetSize().Z < 300, FString::Printf(TEXT("Skinned mesh %s vertices=%d size=%s"), *Name, Positions.Num(), *Bounds.GetSize().ToString()));
				for (const FName Bone : {FName(TEXT("手首_L")), FName(TEXT("足首D_L"))})
				{
					int32 Index = Target->GetBoneIndex(Bone);
					double Delta = FirstPose.IsValidIndex(Index) && LastPose.IsValidIndex(Index) ? FVector::Distance(FirstPose[Index].GetTranslation(), LastPose[Index].GetTranslation()) : 0.;
					const FString Detail = FString::Printf(TEXT("%s %s displacement=%.3f cm"), *Name, *Bone.ToString(), Delta);
					if (bCustomAnimations)
					{
						// Idle and aim samples may intentionally keep a foot or hand stationary.
						Report += TEXT("INFO ") + Detail + TEXT("\n");
					}
					else { Verify(Delta > 0.01, Detail); }
				}
			}
			if (bCustomAnimations)
			{
				Verify(JogStrideThresholdChecks == ExpectedJogStrideChecks,
					FString::Printf(TEXT("Jog stride threshold coverage (checked=%d expected=%d, required >10 cm/s)"), JogStrideThresholdChecks, ExpectedJogStrideChecks));
			}
			if (UAnimInstance* Instance = Target->GetAnimInstance())
			{
				int32 NumRetargetNodes = 0;
				for (TFieldIterator<FStructProperty> It(Instance->GetClass()); It; ++It)
				{
					if (It->Struct == FAnimNode_RetargetPoseFromMesh::StaticStruct())
					{
						++NumRetargetNodes;
						auto* Node = It->ContainerPtrToValuePtr<FAnimNode_RetargetPoseFromMesh>(Instance);
						Verify(Node->SourceMeshComponent.Get() == Source, TEXT("Retarget node resolves source across cosmetic child actor attachment"));
						Verify(Node->GetRetargetProcessor() && Node->GetRetargetProcessor()->IsInitialized(), TEXT("Runtime IK retarget processor initialized"));
					}
				}
				Verify(NumRetargetNodes == 1, TEXT("Exactly one runtime retarget node"));
			}
		}
	}
	// Preserve both stock NPC part choices, independently of the Siris player part.
	for (const FString Name : {TEXT("B_Manny"), TEXT("B_Quinn")})
	{
		UClass* BotPartClass = LoadClass<AActor>(nullptr, *(TEXT("/Game/Characters/Cosmetics/") + Name + TEXT(".") + Name + TEXT("_C")));
		AActor* BotPart = BotPartClass ? World->SpawnActor<AActor>(BotPartClass) : nullptr;
		USkeletalMeshComponent* Mesh = BotPart ? BotPart->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		Verify(Mesh && Mesh->GetSkeletalMeshAsset() && Mesh->GetSkeletalMeshAsset()->GetName().StartsWith(TEXT("SKM_")), TEXT("Original NPC mesh ") + Name);
	}
	World->DestroyWorld(false);
	Report += FString::Printf(TEXT("Failures=%d\n"), Failures);
	const FString ReportName = bCustomAnimations ? TEXT("SirisSnowbreakRuntimeValidation.txt") : TEXT("SirisRuntimeValidation.txt");
	if (!FFileHelper::SaveStringToFile(Report, *(FPaths::ProjectSavedDir() / ReportName), FFileHelper::EEncodingOptions::ForceUTF8)) { return 1; }
	return Failures == 0 ? 0 : 1;
}
