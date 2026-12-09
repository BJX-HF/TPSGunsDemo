#include "Commandlets/LyraSirisPhysicsCommandlet.h"

#include "Animation/AnimBlueprint.h"
#include "AnimationBlueprintLibrary.h"
#include "AnimNodes/AnimNode_RefPose.h"
#include "AnimGraphNode_AnimDynamics.h"
#include "AnimGraphNode_LocalRefPose.h"
#include "AnimGraphNode_RetargetPoseFromMesh.h"
#include "UObject/UnrealType.h"
#include "AnimGraphNode_Root.h"
#include "AnimationGraphSchema.h"
#include "Animation/Skeleton.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphNode.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "UObject/SoftObjectPath.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"

namespace
{
	static const TCHAR* SirisMeshPath = TEXT("/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou");
	static const TCHAR* SirisAnimBlueprintPath = TEXT("/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou");
	static const TCHAR* SirisRetargeterPath = TEXT("/Game/Characters/Siris_Youyou/Animations/RTG_Siris_Youyou");

	static FString PinSummary(const UEdGraphNode* Node)
	{
		FString Result;
		for (const UEdGraphPin* Pin : Node->Pins)
		{
			Result += FString::Printf(TEXT("%s:%d;"), *Pin->PinName.ToString(), static_cast<int32>(Pin->Direction));
		}
		return Result;
	}
}

int32 ValidateSirisRuntime(const FString& Params);
int32 ValidateSirisTransitions(const FString& Params);

int32 ULyraSirisPhysicsCommandlet::Main(const FString& Params)
{
	if (FParse::Param(*Params, TEXT("ValidateTransitions")))
	{
		return ValidateSirisTransitions(Params);
	}
	if (FParse::Param(*Params, TEXT("ValidateRuntime")))
	{
		return ValidateSirisRuntime(Params);
	}
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, SirisMeshPath);
	UAnimBlueprint* AnimBlueprint = LoadObject<UAnimBlueprint>(nullptr, SirisAnimBlueprintPath);
	if (!Mesh || !AnimBlueprint)
	{
		UE_LOG(LogTemp, Error, TEXT("Siris physics: failed to load mesh or animation blueprint."));
		return 1;
	}
	if (FParse::Param(*Params, TEXT("RebuildPhysics")))
	{
		UPhysicsAsset* Physics = Mesh->GetPhysicsAsset();
		FText Error;
		FPhysAssetCreateParams CreateParams;
		CreateParams.MinBoneSize = 10.0f;
		if (!Physics || !FPhysicsAssetUtils::CreateFromSkeletalMesh(Physics, Mesh, CreateParams, Error, true, false))
		{
			UE_LOG(LogTemp, Error, TEXT("Siris physics rebuild failed: %s"), *Error.ToString());
			return 1;
		}
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const FString Filename = FPackageName::LongPackageNameToFilename(Physics->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
		return UPackage::SavePackage(Physics->GetOutermost(), Physics, *Filename, Args) ? 0 : 1;
	}

	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	UE_LOG(LogTemp, Display, TEXT("Siris physics: %d bones"), RefSkeleton.GetNum());
	for (int32 Index = 0; Index < RefSkeleton.GetNum(); ++Index)
	{
		UE_LOG(LogTemp, Display, TEXT("Siris bone %d parent %d %s"), Index, RefSkeleton.GetParentIndex(Index), *RefSkeleton.GetBoneName(Index).ToString());
	}

	TArray<UAnimationGraph*> AnimationGraphs;
	UAnimationBlueprintLibrary::GetAnimationGraphs(AnimBlueprint, AnimationGraphs);
	if (AnimationGraphs.Num() == 0 || !AnimationGraphs[0])
	{
		UE_LOG(LogTemp, Error, TEXT("Siris physics: animation graph not found."));
		return 1;
	}

	UAnimationGraph* Graph = AnimationGraphs[0];
	UAnimGraphNode_Root* Root = nullptr;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (UAnimGraphNode_Root* RootNode = Cast<UAnimGraphNode_Root>(Node))
		{
			Root = RootNode;
		}
	}
	if (!Root)
	{
		UE_LOG(LogTemp, Error, TEXT("Siris physics: animation graph root not found."));
		return 1;
	}

	// Preserve Lyra's final pose from the parent animation driver. AnimDynamics only adds
	// secondary motion to the retargeted pose; it must never replace Lyra locomotion with idle.
	for (int32 Index = Graph->Nodes.Num() - 1; Index >= 0; --Index)
	{
		UEdGraphNode* Node = Graph->Nodes[Index];
		if (Node != Root)
		{
			Graph->RemoveNode(Node);
		}
	}

	UAnimGraphNode_RetargetPoseFromMesh* RetargetNode = nullptr;
	if (UIKRetargeter* Retargeter = LoadObject<UIKRetargeter>(nullptr, SirisRetargeterPath))
	{
		FGraphNodeCreator<UAnimGraphNode_RetargetPoseFromMesh> Creator(*Graph);
		RetargetNode = Creator.CreateNode();
		if (RetargetNode)
		{
			FStructProperty* Property = FindFProperty<FStructProperty>(RetargetNode->GetClass(), TEXT("Node"));
			check(Property && Property->Struct == FAnimNode_RetargetPoseFromMesh::StaticStruct());
			FAnimNode_RetargetPoseFromMesh* Settings = Property->ContainerPtrToValuePtr<FAnimNode_RetargetPoseFromMesh>(RetargetNode);
			Settings->IKRetargeterAsset = Retargeter;
			Settings->RetargetFrom = ERetargetSourceMode::ParentSkeletalMeshComponent;
			Creator.Finalize();
			RetargetNode->NodePosX = -1200;
			RetargetNode->NodePosY = 0;
		}
	}
	if (!RetargetNode)
	{
		UE_LOG(LogTemp, Error, TEXT("Siris physics: failed to load/create runtime retarget node."));
		return 1;
	}

	const TArray<TPair<FName, FName>> Chains = {
		{FName(TEXT("hf_0_0")), FName(TEXT("hf_9_0"))},
		{FName(TEXT("hf_0_1")), FName(TEXT("hf_9_1"))},
		{FName(TEXT("hf_0_2")), FName(TEXT("hf_9_2"))},
		{FName(TEXT("hf_0_3")), FName(TEXT("hf_9_3"))},
		{FName(TEXT("hf_0_4")), FName(TEXT("hf_9_4"))},
		{FName(TEXT("hf_0_5")), FName(TEXT("hf_9_5"))},
		{FName(TEXT("hf_0_6")), FName(TEXT("hf_9_6"))},
		{FName(TEXT("hf_0_7")), FName(TEXT("hf_9_7"))},
		{FName(TEXT("hf_0_8")), FName(TEXT("hf_9_8"))},
		{FName(TEXT("yhb__1")), FName(TEXT("yhb__11"))},
		{FName(TEXT("yzb__1")), FName(TEXT("yzb__4"))},
		{FName(TEXT("yb__1")), FName(TEXT("yb__13"))},
		{FName(TEXT("zhb_0_1")), FName(TEXT("zhb_10_1"))},
		{FName(TEXT("zzb_0_1")), FName(TEXT("zzb_3_1"))},
		{FName(TEXT("zb_0_1")), FName(TEXT("zb_12_1"))},
		{FName(TEXT("yts__1")), FName(TEXT("yts__6"))},
		{FName(TEXT("zts_0_1")), FName(TEXT("zts_4_1"))},
		{FName(TEXT("e_0_1")), FName(TEXT("e_3_1"))},
		{FName(TEXT("bd_0_1")), FName(TEXT("bd_11_1"))},
		{FName(TEXT("wt_0_0")), FName(TEXT("wt_4_0"))},
		{FName(TEXT("wt_0_1")), FName(TEXT("wt_4_1"))},
		{FName(TEXT("wt_0_2")), FName(TEXT("wt_4_2"))},
		{FName(TEXT("wt_0_3")), FName(TEXT("wt_4_3"))},
		{FName(TEXT("wt_0_4")), FName(TEXT("wt_4_4"))},
		{FName(TEXT("wt_0_5")), FName(TEXT("wt_4_5"))},
		{FName(TEXT("wt_0_6")), FName(TEXT("wt_4_6"))},
		{FName(TEXT("wt_0_7")), FName(TEXT("wt_4_7"))},
		{FName(TEXT("wt_0_8")), FName(TEXT("wt_4_8"))},
		{FName(TEXT("wt_0_9")), FName(TEXT("wt_4_9"))},
		{FName(TEXT("yyd__1")), FName(TEXT("yyd__15"))},
		{FName(TEXT("zyd_0_1")), FName(TEXT("zyd_14_1"))},
	};

	UEdGraphPin* CurrentPosePin = nullptr;
	for (UEdGraphPin* Pin : RetargetNode->Pins)
	{
		if (Pin && Pin->Direction == EGPD_Output)
		{
			CurrentPosePin = Pin;
			break;
		}
	}
	if (!CurrentPosePin)
	{
		UE_LOG(LogTemp, Error, TEXT("Siris physics: retarget pose output pin not found: %s"), *PinSummary(RetargetNode));
		return 1;
	}

	int32 NodeIndex = 0;
	for (const TPair<FName, FName>& Chain : Chains)
	{
		if (RefSkeleton.FindBoneIndex(Chain.Key) == INDEX_NONE || RefSkeleton.FindBoneIndex(Chain.Value) == INDEX_NONE)
		{
			UE_LOG(LogTemp, Warning, TEXT("Siris physics: skipped missing chain %s -> %s"), *Chain.Key.ToString(), *Chain.Value.ToString());
			continue;
		}

		FGraphNodeCreator<UAnimGraphNode_AnimDynamics> DynamicsCreator(*Graph);
		UAnimGraphNode_AnimDynamics* Dynamics = DynamicsCreator.CreateNode();
		if (!Dynamics)
		{
			UE_LOG(LogTemp, Error, TEXT("Siris physics: failed to create AnimDynamics node."));
			return 1;
		}
		DynamicsCreator.Finalize();
		Dynamics->Node.BoundBone.BoneName = Chain.Key;
		Dynamics->Node.ChainEnd.BoneName = Chain.Value;
		Dynamics->Node.bChain = true;
		Dynamics->Node.SimulationSpace = AnimPhysSimSpaceType::Component;
		Dynamics->Node.GravityScale = 0.35f;
		Dynamics->Node.bUseGravityOverride = false;
		Dynamics->Node.bEnableWind = false;
		Dynamics->Node.WindScale = 0.0f;
		Dynamics->Node.bLinearSpring = true;
		Dynamics->Node.LinearSpringConstant = 15.0f;
		Dynamics->Node.bAngularSpring = true;
		Dynamics->Node.AngularSpringConstant = 8.0f;
		Dynamics->Node.NumSolverIterationsPreUpdate = 8;
		Dynamics->Node.NumSolverIterationsPostUpdate = 2;
		Dynamics->Node.bDoUpdate = true;
		Dynamics->Node.bDoEval = true;
		Dynamics->Node.SimSpaceSettings.SimSpaceAngularAlpha = 0.65f;
		Dynamics->Node.SimSpaceSettings.MaxAngularVelocity = 8.0f;
		Dynamics->Node.SimSpaceSettings.MaxAngularAcceleration = 120.0f;

		// Keep secondary-motion chains outside the body volumes.  These limits are
		// local to the driving bone, so they follow the retargeted pose and do not
		// touch the locomotion/IK bones used by the gameplay driver.
		auto AddOuterBodyLimit = [&Dynamics](const FName DrivingBone, const float Radius)
		{
			FAnimPhysSphericalLimit Limit;
			Limit.DrivingBone.BoneName = DrivingBone;
			Limit.SphereLocalOffset = FVector::ZeroVector;
			Limit.LimitRadius = Radius;
			Limit.LimitType = ESphericalLimitType::Outer;
			Dynamics->Node.SphericalLimits.Add(Limit);
			Dynamics->Node.bUseSphericalLimits = true;
		};

		const FString ChainRoot = Chain.Key.ToString();
		const bool bHeadAccessory = ChainRoot.StartsWith(TEXT("hf_"))
			|| ChainRoot.StartsWith(TEXT("yhb"))
			|| ChainRoot.StartsWith(TEXT("yzb"))
			|| ChainRoot.StartsWith(TEXT("yb_"))
			|| ChainRoot.StartsWith(TEXT("zhb"))
			|| ChainRoot.StartsWith(TEXT("zzb"))
			|| ChainRoot.StartsWith(TEXT("zb_"))
			|| ChainRoot.StartsWith(TEXT("yts"))
			|| ChainRoot.StartsWith(TEXT("zts"))
			|| ChainRoot.StartsWith(TEXT("e_"));
		if (bHeadAccessory)
		{
			// The smaller head limit prevents strands from entering the skull;
			// the torso limit catches long strands when the character turns.
			AddOuterBodyLimit(FName(TEXT("頭")), 8.0f);
			AddOuterBodyLimit(FName(TEXT("上半身2")), 18.0f);
		}
		else if (ChainRoot.StartsWith(TEXT("bd_")) || ChainRoot.StartsWith(TEXT("wt_")))
		{
			AddOuterBodyLimit(FName(TEXT("上半身2")), 19.0f);
		}
		else if (ChainRoot.StartsWith(TEXT("yyd")) || ChainRoot.StartsWith(TEXT("zyd")))
		{
			AddOuterBodyLimit(FName(TEXT("下半身")), 15.0f);
		}
		Dynamics->Node.bOverrideLinearDamping = true;
		Dynamics->Node.LinearDampingOverride = 0.85f;
		Dynamics->Node.bOverrideAngularDamping = true;
		Dynamics->Node.AngularDampingOverride = 0.85f;
		Dynamics->AllocateDefaultPins();
		Dynamics->NodePosX = -900 + NodeIndex * 220;
		Dynamics->NodePosY = 250;
		++NodeIndex;

		UEdGraphPin* InputPosePin = nullptr;
		UEdGraphPin* OutputPosePin = nullptr;
		for (UEdGraphPin* Pin : Dynamics->Pins)
		{
			if (!Pin)
			{
				continue;
			}
			if (Pin->Direction == EGPD_Input && UAnimationGraphSchema::IsPosePin(Pin->PinType))
			{
				InputPosePin = Pin;
			}
			else if (Pin->Direction == EGPD_Output && UAnimationGraphSchema::IsPosePin(Pin->PinType))
			{
				OutputPosePin = Pin;
			}
		}
		if (!InputPosePin || !OutputPosePin || !Graph->GetSchema()->TryCreateConnection(CurrentPosePin, InputPosePin))
		{
			UE_LOG(LogTemp, Error, TEXT("Siris physics: failed to connect chain %s -> %s; pins=%s"), *Chain.Key.ToString(), *Chain.Value.ToString(), *PinSummary(Dynamics));
			return 1;
		}
		CurrentPosePin = OutputPosePin;
	}

	UEdGraphPin* RootPosePin = nullptr;
	for (UEdGraphPin* Pin : Root->Pins)
	{
		if (Pin && Pin->Direction == EGPD_Input && UAnimationGraphSchema::IsPosePin(Pin->PinType))
		{
			RootPosePin = Pin;
			break;
		}
	}
	if (!RootPosePin || !Graph->GetSchema()->TryCreateConnection(CurrentPosePin, RootPosePin))
	{
		UE_LOG(LogTemp, Error, TEXT("Siris physics: failed to connect final dynamics output to root."));
		return 1;
	}

	AnimBlueprint->Modify();
	AnimBlueprint->MarkPackageDirty();
	FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	const FString PackageFileName = FPackageName::LongPackageNameToFilename(AnimBlueprint->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	if (!UPackage::SavePackage(AnimBlueprint->GetOutermost(), AnimBlueprint, *PackageFileName, SaveArgs))
	{
		UE_LOG(LogTemp, Error, TEXT("Siris physics: failed to save %s"), *PackageFileName);
		return 1;
	}
	UE_LOG(LogTemp, Display, TEXT("Siris physics: saved %d AnimDynamics chains to %s"), NodeIndex, *PackageFileName);

	return 0;
}
