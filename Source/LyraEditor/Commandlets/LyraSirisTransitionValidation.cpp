// Controlled, headless motion stimuli through the real Lyra animation graph.
// This is not a player-input/gameplay playthrough and never uses SingleNode mode.
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNode_StateMachine.h"
#include "Animation/AnimStateMachineTypes.h"
#include "Character/LyraCharacterMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Cosmetics/LyraPawnComponent_CharacterParts.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraphUtilities.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"

namespace SirisTransitions
{
using FObject = TSharedPtr<FJsonObject>;
using FValues = TArray<TSharedPtr<FJsonValue>>;

FValues Vector(const FVector& V)
{
	return {MakeShared<FJsonValueNumber>(V.X), MakeShared<FJsonValueNumber>(V.Y), MakeShared<FJsonValueNumber>(V.Z)};
}

FObject Transform(const FTransform& T)
{
	FObject Result = MakeShared<FJsonObject>();
	Result->SetArrayField(TEXT("position_cm"), Vector(T.GetTranslation()));
	const FQuat Q = T.GetRotation();
	Result->SetArrayField(TEXT("quaternion_xyzw"), {MakeShared<FJsonValueNumber>(Q.X), MakeShared<FJsonValueNumber>(Q.Y), MakeShared<FJsonValueNumber>(Q.Z), MakeShared<FJsonValueNumber>(Q.W)});
	return Result;
}

FValues States(UAnimInstance* Instance, TSet<FString>& Visited)
{
	FValues Result;
	IAnimClassInterface* Interface = Instance ? IAnimClassInterface::GetFromClass(Instance->GetClass()) : nullptr;
	if (!Interface) { return Result; }
	for (const FBakedAnimationStateMachine& Description : Interface->GetBakedStateMachines())
	{
		const FAnimNode_StateMachine* Machine = Instance->GetStateMachineInstanceFromName(Description.MachineName);
		if (!Machine || Machine->GetCurrentState() == INDEX_NONE) { continue; }
		FObject Record = MakeShared<FJsonObject>();
		Record->SetStringField(TEXT("instance"), Instance->GetClass()->GetPathName());
		Record->SetStringField(TEXT("machine"), Description.MachineName.ToString());
		Record->SetStringField(TEXT("current"), Machine->GetCurrentStateName().ToString());
		Record->SetNumberField(TEXT("elapsed_seconds"), Machine->GetCurrentStateElapsedTime());
		FObject Weights = MakeShared<FJsonObject>();
		for (int32 Index = 0; Index < Description.States.Num(); ++Index)
		{
			const float Weight = Machine->GetStateWeight(Index);
			Weights->SetNumberField(Description.States[Index].StateName.ToString(), Weight);
			if (Weight > 0.01f) { Visited.Add(Description.MachineName.ToString() + TEXT("/") + Description.States[Index].StateName.ToString()); }
		}
		Record->SetObjectField(TEXT("weights"), Weights);
		FValues Transitions;
		for (int32 Index = 0; Index < Description.Transitions.Num(); ++Index)
		{
			if (Machine->IsTransitionActive(Index)) { Transitions.Add(MakeShared<FJsonValueNumber>(Index)); }
		}
		Record->SetArrayField(TEXT("active_transition_indices"), Transitions);
		Result.Add(MakeShared<FJsonValueObject>(Record));
	}
	return Result;
}

FObject Curves(UAnimInstance* Instance)
{
	FObject Result = MakeShared<FJsonObject>();
	if (Instance)
	{
		for (const FName Name : {FName(TEXT("DisableLegIK")), FName(TEXT("Distance")), FName(TEXT("GroundDistance")), FName(TEXT("RemainingTurnYaw")), FName(TEXT("TurnYawWeight"))})
		{
			Result->SetNumberField(Name.ToString(), Instance->GetCurveValue(Name));
		}
	}
	return Result;
}

float StateWeight(UAnimInstance* Instance, FName MachineName, FName StateName)
{
	const IAnimClassInterface* Interface = Instance ? IAnimClassInterface::GetFromClass(Instance->GetClass()) : nullptr;
	const FAnimNode_StateMachine* Machine = Instance ? Instance->GetStateMachineInstanceFromName(MachineName) : nullptr;
	if (!Interface || !Machine) { return 0.f; }
	for (const FBakedAnimationStateMachine& Description : Interface->GetBakedStateMachines())
	{
		if (Description.MachineName != MachineName) { continue; }
		for (int32 Index = 0; Index < Description.States.Num(); ++Index)
		{
			if (Description.States[Index].StateName == StateName) { return Machine->GetStateWeight(Index); }
		}
	}
	return 0.f;
}

FObject Bones(USkeletalMeshComponent* Mesh, bool bTarget, bool& bFinite, int32& Missing)
{
	FObject Result = MakeShared<FJsonObject>();
	const TArray<FName> Names = bTarget
		? TArray<FName>{TEXT("腰"), TEXT("上半身2"), TEXT("手首_L"), TEXT("手首_R"), TEXT("足首D_L"), TEXT("足首D_R")}
		: TArray<FName>{TEXT("pelvis"), TEXT("spine_03"), TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("ik_foot_l"), TEXT("ik_foot_r")};
	for (const FName Name : Names)
	{
		const int32 Index = Mesh->GetBoneIndex(Name);
		if (Index == INDEX_NONE) { ++Missing; continue; }
		const FTransform Component = Mesh->GetComponentSpaceTransforms()[Index];
		const FTransform World = Component * Mesh->GetComponentTransform();
		bFinite &= !Component.ContainsNaN() && !World.ContainsNaN() && Component.GetTranslation().GetAbsMax() < 1000;
		FObject Record = MakeShared<FJsonObject>();
		Record->SetObjectField(TEXT("component"), Transform(Component));
		Record->SetObjectField(TEXT("world"), Transform(World));
		Result->SetObjectField(Name.ToString(), Record);
	}
	return Result;
}

void ExportGraphs(const FString& Directory)
{
	for (const FString Path : {TEXT("/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base"), TEXT("/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase")})
	{
		UAnimBlueprint* Blueprint = LoadObject<UAnimBlueprint>(nullptr, *Path);
		if (!Blueprint) { continue; }
		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		FString Text;
		for (UEdGraph* Graph : Graphs)
		{
			TSet<UObject*> Nodes;
			for (UEdGraphNode* Node : Graph->Nodes) { Nodes.Add(Node); }
			FString Exported;
			FEdGraphUtilities::ExportNodesToText(Nodes, Exported);
			Text += TEXT("\nGRAPH ") + Graph->GetPathName() + TEXT("\n") + Exported;
		}
		FFileHelper::SaveStringToFile(Text, *(Directory / (Blueprint->GetName() + TEXT("-graphs.txt"))), FFileHelper::EEncodingOptions::ForceUTF8);
	}
}

struct FSegment
{
	FString Name;
	float Duration;
	FVector DesiredLocalVelocity;
	bool bInput;
	bool bJump = false;
	float EndYaw = 0;
	bool bExtended = false;
	bool bADS = false;
	float InjectIdleBreakAtSeconds = -1.f;
};
}

int32 ValidateSirisTransitions(const FString& Params)
{
	using namespace SirisTransitions;
	FString LayerRoot = TEXT("/Game/Characters/Siris_Youyou/Animations/SnowbreakLayers");
	FString Output = FPaths::ProjectSavedDir() / TEXT("SirisAnimationReview_20261209/transitions.json");
	FParse::Value(*Params, TEXT("SirisLayerRoot="), LayerRoot);
	FParse::Value(*Params, TEXT("SirisReviewOutput="), Output);
	const bool bStock = FParse::Param(*Params, TEXT("SirisStockLayers"));
	const bool bExtended = FParse::Param(*Params, TEXT("SirisExtendedReview"));
	const bool bOnlyStopPhase = FParse::Param(*Params, TEXT("SirisOnlyStopPhase"));
	float StopPhaseOffset = 0;
	const bool bStopPhaseProbe = FParse::Value(*Params, TEXT("SirisStopPhaseOffset="), StopPhaseOffset) || bOnlyStopPhase;
	if (bOnlyStopPhase && bExtended)
	{
		UE_LOG(LogTemp, Error, TEXT("SirisOnlyStopPhase and SirisExtendedReview select different coverage and cannot be combined."));
		return 1;
	}
	if (bStopPhaseProbe && (!FMath::IsFinite(StopPhaseOffset) || StopPhaseOffset < 0 || StopPhaseOffset > 0.6f))
	{
		UE_LOG(LogTemp, Error, TEXT("SirisStopPhaseOffset must be between 0 and 0.6 seconds."));
		return 1;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output), true);
	FObject Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("scope"), TEXT("Controlled velocity/acceleration/movement-mode stimuli through real ABP_Mannequin_Base and linked layers; not a complete player-input/gameplay playthrough. No rendering or asset changes."));
	Report->SetStringField(TEXT("layer_root"), LayerRoot);
	Report->SetBoolField(TEXT("stock_layers"), bStock);
	Report->SetBoolField(TEXT("extended_review"), bExtended);
	Report->SetBoolField(TEXT("only_stop_phase"), bOnlyStopPhase);
	Report->SetStringField(TEXT("required_state_coverage"), bOnlyStopPhase ? TEXT("Idle/Start/Cycle/Stop only; no jump, directional or extended coverage claimed.") : TEXT("Idle/Start/Cycle/Stop, five stable directions and JumpStart/FallLoop/FallLand."));
	if (bStopPhaseProbe) { Report->SetNumberField(TEXT("stop_phase_offset_seconds"), StopPhaseOffset); }
	if (bExtended)
	{
		Report->SetStringField(TEXT("extended_stimulus_scope"), TEXT("Instance-only TimeUntilNextIdleBreak countdown and Base GameplayTag_IsADS reflection stimuli. Real animation graph evaluation; not GAS, weapon input, or player input. No CDO or asset edits."));
	}
	FValues Errors, Runs;
	auto Check = [&](bool bPass, const FString& Detail)
	{
		UE_LOG(LogTemp, Display, TEXT("Siris transitions %s: %s"), bPass ? TEXT("PASS") : TEXT("FAIL"), *Detail);
		if (!bPass) { Errors.Add(MakeShared<FJsonValueString>(Detail)); }
	};
	if (FParse::Param(*Params, TEXT("SirisExportGraphs"))) { ExportGraphs(FPaths::GetPath(Output)); }
	for (const FString Style : {TEXT("Rifle"), TEXT("Unarmed")})
	{
		UWorld::InitializationValues Init;
		Init.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::GamePreview, false, FName(*(TEXT("SirisTransitions") + Style)), nullptr, true, ERHIFeatureLevel::Num, &Init);
		if (!World) { Check(false, TEXT("Could not create test world")); continue; }
		// Query-only floor gives the real Lyra GroundDistance and foot IK traces a
		// plane; movement itself remains an explicit, deterministic stimulus.
		AActor* Floor = World->SpawnActor<AActor>();
		UBoxComponent* FloorBox = NewObject<UBoxComponent>(Floor);
		Floor->SetRootComponent(FloorBox);
		FloorBox->SetBoxExtent(FVector(100000, 100000, 50));
		FloorBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		FloorBox->SetCollisionObjectType(ECC_WorldStatic);
		FloorBox->SetCollisionResponseToAllChannels(ECR_Block);
		FloorBox->RegisterComponent();
		Floor->SetActorLocation(FVector(0, 0, -50));
		UClass* PawnClass = LoadClass<ACharacter>(nullptr, TEXT("/ShooterCore/Game/B_Hero_ShooterMannequin.B_Hero_ShooterMannequin_C"));
		UClass* PartClass = LoadClass<AActor>(nullptr, TEXT("/Game/Characters/Siris_Youyou/Blueprints/B_Siris_CharacterPart.B_Siris_CharacterPart_C"));
		UClass* DriverClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base.ABP_Mannequin_Base_C"));
		const FString LayerPath = bStock ? TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/") + Style + TEXT("/ABP_") + Style + TEXT("AnimLayers") : LayerRoot / (TEXT("ABP_Siris_") + Style);
		UClass* LayerClass = LoadClass<UAnimInstance>(nullptr, *(LayerPath + TEXT(".") + FPaths::GetCleanFilename(LayerPath) + TEXT("_C")));
		ACharacter* Pawn = PawnClass ? World->SpawnActor<ACharacter>(PawnClass) : nullptr;
		ULyraPawnComponent_CharacterParts* Cosmetics = Pawn ? Pawn->FindComponentByClass<ULyraPawnComponent_CharacterParts>() : nullptr;
		ULyraCharacterMovementComponent* Move = Pawn ? Cast<ULyraCharacterMovementComponent>(Pawn->GetCharacterMovement()) : nullptr;
		Check(Pawn && Cosmetics && Move && PartClass && DriverClass && LayerClass, Style + TEXT(" classes/components load"));
		if (!Pawn || !Cosmetics || !Move || !PartClass || !DriverClass || !LayerClass) { World->DestroyWorld(false); continue; }
		struct FAddPartParams { FLyraCharacterPart NewPart; FLyraCharacterPartHandle ReturnValue; } Add;
		Add.NewPart.PartClass = PartClass;
		Cosmetics->ProcessEvent(Cosmetics->FindFunctionChecked(TEXT("AddCharacterPart")), &Add);
		USkeletalMeshComponent* Source = Pawn->GetMesh();
		USkeletalMeshComponent* Target = nullptr;
		TArray<UChildActorComponent*> Children;
		Pawn->GetComponents(Children);
		for (UChildActorComponent* Child : Children)
		{
			if (AActor* Actor = Child->GetChildActor()) { Target = Actor->FindComponentByClass<USkeletalMeshComponent>(); if (Target) { break; } }
		}
		Check(Target && Source && Source->GetAnimClass() == DriverClass, Style + TEXT(" real cosmetic and original Lyra base preserved"));
		if (!Target || !Source || Source->GetAnimClass() != DriverClass) { World->DestroyWorld(false); continue; }
		const float BaseZ = Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Pawn->SetActorLocation(FVector(0, 0, BaseZ));
		Move->SetComponentTickEnabled(false);
		for (USkeletalMeshComponent* Mesh : {Source, Target})
		{
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Mesh->bEnableUpdateRateOptimizations = false;
			Mesh->InitAnim(true);
		}
		Source->LinkAnimClassLayers(LayerClass);
		UAnimInstance* Base = Source->GetAnimInstance();
		UAnimInstance* Layer = Base ? Base->GetLinkedAnimLayerInstanceByClass(LayerClass) : nullptr;
		Check(Base && Layer && Source->GetAnimationMode() == EAnimationMode::AnimationBlueprint, Style + TEXT(" real linked layer instantiated, AnimationBlueprint mode"));
		if (!Base || !Layer) { World->DestroyWorld(false); continue; }
		Base->bUseMultiThreadedAnimationUpdate = false;
		Layer->bUseMultiThreadedAnimationUpdate = false;
		if (UAnimInstance* TargetInstance = Target->GetAnimInstance()) { TargetInstance->bUseMultiThreadedAnimationUpdate = false; }
		FBoolProperty* ADSProperty = bExtended ? FindFProperty<FBoolProperty>(Base->GetClass(), TEXT("GameplayTag_IsADS")) : nullptr;
		FNumericProperty* IdleBreakTimer = bExtended ? FindFProperty<FNumericProperty>(Layer->GetClass(), TEXT("TimeUntilNextIdleBreak")) : nullptr;
		if (bExtended)
		{
			Check(ADSProperty && IdleBreakTimer && IdleBreakTimer->IsFloatingPoint(), Style + TEXT(" extended instance stimulus properties exist with expected types"));
			if (!ADSProperty || !IdleBreakTimer || !IdleBreakTimer->IsFloatingPoint()) { World->DestroyWorld(false); continue; }
		}
		TArray<FSegment> Segments = {
			{TEXT("idle"), 1.5f, FVector::ZeroVector, false},
			{TEXT("accelerate_forward"), 0.6f, FVector(450,0,0), true},
			{TEXT("forward"), 3.f, FVector(450,0,0), true},
			{TEXT("left"), 3.f, FVector(0,-450,0), true},
			{TEXT("backward"), 3.f, FVector(-450,0,0), true},
			{TEXT("right"), 3.f, FVector(0,450,0), true},
			{TEXT("diagonal"), 3.f, FVector(318.198,-318.198,0), true},
			{TEXT("moving_turn"), 1.0f, FVector(450,0,0), true, false, 90},
			{TEXT("decelerate_stop"), 0.5f, FVector::ZeroVector, false, false, 90},
			{TEXT("idle_after_stop"), 1.2f, FVector::ZeroVector, false, false, 90},
			{TEXT("jump"), 1.1f, FVector(150,0,0), true, true, 90},
			{TEXT("landing_stop"), 0.4f, FVector::ZeroVector, false, false, 90},
			{TEXT("idle_after_land"), 1.2f, FVector::ZeroVector, false, false, 90}};
		if (bOnlyStopPhase)
		{
			Segments = {
				{TEXT("idle"), 1.5f, FVector::ZeroVector, false},
				{TEXT("phase_forward"), 3.f + StopPhaseOffset, FVector(450,0,0), true},
				{TEXT("phase_stop"), 0.5f, FVector::ZeroVector, false},
				{TEXT("phase_idle"), 1.2f, FVector::ZeroVector, false}};
		}
		else if (bStopPhaseProbe)
		{
			Segments.Append({
				{TEXT("phase_forward"), 3.f + StopPhaseOffset, FVector(450,0,0), true, false, 90},
				{TEXT("phase_stop"), 0.5f, FVector::ZeroVector, false, false, 90},
				{TEXT("phase_idle"), 1.2f, FVector::ZeroVector, false, false, 90}});
		}
		if (bExtended)
		{
			// The real ChooseIdleBreakDelayTime uses 6 + a location-derived value
			// modulo 10. Set only the live countdown after idle has settled, then
			// let the graph decrement it and choose its genuine IdleBreak state.
			Segments.Append({
				{TEXT("idle_long"), 10.f, FVector::ZeroVector, false, false, 90, true, false, 1.f},
				{TEXT("idle_break_interrupt_setup"), 2.f, FVector::ZeroVector, false, false, 90, true, false, 0.5f},
				{TEXT("idle_break_interrupt_move"), 1.f, FVector(450,0,0), true, false, 90, true},
				{TEXT("idle_break_recover"), 1.f, FVector::ZeroVector, false, false, 90, true},
				{TEXT("ads_enter"), 0.25f, FVector::ZeroVector, false, false, 90, true, true},
				{TEXT("ads_hold"), 2.f, FVector::ZeroVector, false, false, 90, true, true},
				{TEXT("ads_exit"), 0.4f, FVector::ZeroVector, false, false, 90, true, false},
				{TEXT("idle_after_ads"), 1.f, FVector::ZeroVector, false, false, 90, true, false}});
		}
		constexpr float Dt = 1.f / 60.f;
		TArray<FString> CardinalSegments = {TEXT("forward"), TEXT("left"), TEXT("backward"), TEXT("right"), TEXT("diagonal")};
		if (bOnlyStopPhase) { CardinalSegments.Reset(); }
		if (bStopPhaseProbe) { CardinalSegments.Add(TEXT("phase_forward")); }
		TMap<FString, double> LongestStableCycleSeconds;
		FVector PreviousLocalVelocity = FVector::ZeroVector;
		float PreviousYaw = 0;
		int32 Frame = 0, MissingBones = 0;
		bool bFinite = true;
		bool bIdleBreakSeenInLongIdle = false, bIdleBreakActiveBeforeInterrupt = false, bIdleBreakInterrupted = false;
		bool bADSObservedOn = false, bADSObservedOffAfterOn = false, bADSMatchesStimulus = true;
		int32 IdleBreakCountdownInjections = 0;
		double MaxFootMotion = 0;
		FVector InitialFoot = FVector::ZeroVector;
		TSet<FString> Visited;
		FValues Frames;
		for (const FSegment& Segment : Segments)
		{
			const int32 Count = FMath::RoundToInt(Segment.Duration / Dt);
			double StableCycleStreakSeconds = 0;
			for (int32 I = 0; I < Count; ++I, ++Frame)
			{
				const float T = (I + 1) * Dt;
				bool bCountdownInjected = false;
				bool bADSBeforeTick = false;
				if (Segment.bExtended)
				{
					// These objects are live transient instances, never defaults.
					ADSProperty->SetPropertyValue_InContainer(Base, Segment.bADS);
					bADSBeforeTick = ADSProperty->GetPropertyValue_InContainer(Base);
					if (Segment.InjectIdleBreakAtSeconds >= 0.f && I == FMath::RoundToInt(Segment.InjectIdleBreakAtSeconds / Dt))
					{
						IdleBreakTimer->SetFloatingPointPropertyValue(IdleBreakTimer->ContainerPtrToValuePtr<void>(Layer), 0.25);
						bCountdownInjected = true;
						++IdleBreakCountdownInjections;
					}
					if (Segment.Name == TEXT("idle_break_interrupt_move") && I == 0)
					{
						bIdleBreakActiveBeforeInterrupt = StateWeight(Base, TEXT("LocomotionSM"), TEXT("Idle")) > 0.01f
							&& StateWeight(Layer, TEXT("IdleSM"), TEXT("IdleBreak")) > 0.01f;
					}
				}
				const float Ramp = FMath::Min(T / ((Segment.Name == TEXT("accelerate_forward") || !Segment.bInput) ? Segment.Duration : 0.2f), 1.f);
				const FVector LocalVelocity = FMath::Lerp(PreviousLocalVelocity, Segment.DesiredLocalVelocity, Ramp);
				const float Yaw = FMath::Lerp(PreviousYaw, Segment.EndYaw, T / Segment.Duration);
				const FRotator Rotation(0, Yaw, 0);
				FVector Velocity = Rotation.RotateVector(LocalVelocity);
				if (Segment.bJump) { Velocity.Z = 550.f - 1000.f * T; }
				Move->SetMovementMode(Segment.bJump ? MOVE_Falling : MOVE_Walking);
				Move->Velocity = Velocity;
				Move->SetReplicatedAcceleration(Segment.bInput ? Rotation.RotateVector(Segment.DesiredLocalVelocity.GetSafeNormal2D() * 1500) : FVector::ZeroVector);
				FVector Location = Pawn->GetActorLocation() + FVector(Velocity.X, Velocity.Y, 0) * Dt;
				Location.Z = BaseZ + (Segment.bJump ? 550.f*T - 500.f*T*T : 0);
				Pawn->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::None);
				// Do not tick World/CharacterMovement: that would replace the stimulus.
				// Advance clocks for animation timers and GetGroundInfo's frame cache.
				++GFrameCounter;
				FApp::SetDeltaTime(Dt);
				World->TimeSeconds += Dt; World->UnpausedTimeSeconds += Dt; World->RealTimeSeconds += Dt;
				World->DeltaTimeSeconds = Dt; World->DeltaRealTimeSeconds = Dt;
				Source->TickAnimation(Dt, false);
				Source->RefreshBoneTransforms();
				Target->TickAnimation(Dt, false);
				Target->RefreshBoneTransforms();
				const float CycleWeight = StateWeight(Base, TEXT("LocomotionSM"), TEXT("Cycle"));
				if (CardinalSegments.Contains(Segment.Name))
				{
					StableCycleStreakSeconds = CycleWeight > 0.99f ? StableCycleStreakSeconds + Dt : 0;
					double& Longest = LongestStableCycleSeconds.FindOrAdd(Segment.Name);
					Longest = FMath::Max(Longest, StableCycleStreakSeconds);
				}
				FObject Record = MakeShared<FJsonObject>();
				Record->SetNumberField(TEXT("frame"), Frame);
				Record->SetNumberField(TEXT("time_seconds"), (Frame+1)*Dt);
				Record->SetStringField(TEXT("stimulus"), Segment.Name);
				Record->SetNumberField(TEXT("locomotion_cycle_weight"), CycleWeight);
				Record->SetArrayField(TEXT("velocity_cm_s"), Vector(Velocity));
				Record->SetArrayField(TEXT("acceleration_cm_s2"), Vector(Move->GetCurrentAcceleration()));
				Record->SetNumberField(TEXT("actor_yaw_degrees"), Yaw);
				Record->SetNumberField(TEXT("movement_mode"), static_cast<int32>(Move->MovementMode));
				Record->SetNumberField(TEXT("ground_distance_cm"), Move->GetGroundInfo().GroundDistance);
				FValues StateRecords = States(Base, Visited);
				StateRecords.Append(States(Layer, Visited));
				Record->SetArrayField(TEXT("state_machines"), StateRecords);
				Record->SetObjectField(TEXT("base_curves"), Curves(Base));
				Record->SetObjectField(TEXT("layer_curves"), Curves(Layer));
				Record->SetObjectField(TEXT("source_bones"), Bones(Source, false, bFinite, MissingBones));
				Record->SetObjectField(TEXT("target_bones"), Bones(Target, true, bFinite, MissingBones));
				if (Segment.bExtended)
				{
					const bool bADSAfterTick = ADSProperty->GetPropertyValue_InContainer(Base);
					const float IdleWeight = StateWeight(Base, TEXT("LocomotionSM"), TEXT("Idle"));
					const float BreakWeight = StateWeight(Layer, TEXT("IdleSM"), TEXT("IdleBreak"));
					const bool bBreakActive = IdleWeight > 0.01f && BreakWeight > 0.01f;
					if (Segment.Name == TEXT("idle_long")) { bIdleBreakSeenInLongIdle |= bBreakActive; }
					if (Segment.Name == TEXT("idle_break_interrupt_move") && T > 0.5f)
					{
						bIdleBreakInterrupted |= !bBreakActive && (StateWeight(Base, TEXT("LocomotionSM"), TEXT("Start")) > 0.01f
							|| StateWeight(Base, TEXT("LocomotionSM"), TEXT("Cycle")) > 0.01f);
					}
					bADSMatchesStimulus &= bADSAfterTick == Segment.bADS;
					if (Segment.Name == TEXT("ads_hold")) { bADSObservedOn |= bADSAfterTick; }
					if (Segment.Name == TEXT("ads_exit") && bADSObservedOn) { bADSObservedOffAfterOn |= !bADSAfterTick; }
					Record->SetBoolField(TEXT("extended_stimulus"), true);
					Record->SetBoolField(TEXT("ads_requested"), Segment.bADS);
					Record->SetBoolField(TEXT("ads_before_tick"), bADSBeforeTick);
					Record->SetBoolField(TEXT("ads_after_tick"), bADSAfterTick);
					Record->SetBoolField(TEXT("idle_break_countdown_injected"), bCountdownInjected);
					Record->SetNumberField(TEXT("idle_break_countdown_after_tick_seconds"), IdleBreakTimer->GetFloatingPointPropertyValue(IdleBreakTimer->ContainerPtrToValuePtr<void>(Layer)));
					Record->SetNumberField(TEXT("idle_break_effective_weight"), IdleWeight * BreakWeight);
					Record->SetBoolField(TEXT("idle_break_active"), bBreakActive);
				}
				const int32 FootIndex = Source->GetBoneIndex(TEXT("foot_l"));
				if (FootIndex != INDEX_NONE)
				{
					const FVector Position = Source->GetComponentSpaceTransforms()[FootIndex].GetTranslation();
					if (Frame == 0) { InitialFoot = Position; }
					MaxFootMotion = FMath::Max(MaxFootMotion, FVector::Distance(Position, InitialFoot));
				}
				Frames.Add(MakeShared<FJsonValueObject>(Record));
			}
			PreviousLocalVelocity = Segment.DesiredLocalVelocity;
			PreviousYaw = Segment.EndYaw;
		}
		FValues VisitedJson;
		TArray<FString> SortedVisited = Visited.Array(); SortedVisited.Sort();
		for (const FString& Name : SortedVisited) { VisitedJson.Add(MakeShared<FJsonValueString>(Name)); }
		auto HasState = [&](const FString& State) { for (const FString& Name : Visited) { if (Name.EndsWith(TEXT("/")+State)) { return true; } } return false; };
		Check(bFinite && MissingBones == 0, Style + TEXT(" finite source/target observations; all requested bones exist"));
		Check(MaxFootMotion > 5, Style + TEXT(" animated source foot changes more than 5cm"));
		Check(HasState(TEXT("Idle")) && HasState(TEXT("Cycle")) && HasState(TEXT("Start")) && HasState(TEXT("Stop")), Style + TEXT(" actual Idle/Start/Cycle/Stop states visited"));
		if (!bOnlyStopPhase)
		{
			Check(HasState(TEXT("JumpStart")) && HasState(TEXT("FallLoop")) && HasState(TEXT("FallLand")), Style + TEXT(" actual JumpStart/FallLoop/FallLand states visited"));
		}
		FObject StableCycleCoverage = MakeShared<FJsonObject>();
		for (const FString& Name : CardinalSegments)
		{
			const double Seconds = LongestStableCycleSeconds.FindRef(Name);
			StableCycleCoverage->SetNumberField(Name, Seconds);
			Check(Seconds >= 0.5, Style + TEXT(" ") + Name + TEXT(" has at least 0.5s continuous Cycle weight >0.99"));
		}
		if (bExtended)
		{
			Check(IdleBreakCountdownInjections == 2 && bIdleBreakSeenInLongIdle, Style + TEXT(" extended long idle actually evaluates IdleBreak after countdown stimulus"));
			Check(bIdleBreakActiveBeforeInterrupt && bIdleBreakInterrupted, Style + TEXT(" actual active IdleBreak is interrupted by Start/Cycle movement"));
			Check(bADSMatchesStimulus && bADSObservedOn && bADSObservedOffAfterOn, Style + TEXT(" actual Base ADS property toggles on, holds and toggles off across animation ticks"));
		}
		FObject Run = MakeShared<FJsonObject>();
		Run->SetStringField(TEXT("style"), Style);
		Run->SetStringField(TEXT("layer_class"), LayerClass->GetPathName());
		Run->SetArrayField(TEXT("visited_states"), VisitedJson);
		Run->SetNumberField(TEXT("max_source_foot_motion_cm"), MaxFootMotion);
		Run->SetNumberField(TEXT("missing_bone_samples"), MissingBones);
		Run->SetBoolField(TEXT("finite_observations"), bFinite);
		Run->SetObjectField(TEXT("longest_stable_cycle_seconds"), StableCycleCoverage);
		if (bExtended)
		{
			FObject Extended = MakeShared<FJsonObject>();
			Extended->SetNumberField(TEXT("countdown_injections"), IdleBreakCountdownInjections);
			Extended->SetBoolField(TEXT("idle_break_seen_in_long_idle"), bIdleBreakSeenInLongIdle);
			Extended->SetBoolField(TEXT("idle_break_active_before_movement"), bIdleBreakActiveBeforeInterrupt);
			Extended->SetBoolField(TEXT("idle_break_interrupted_by_movement"), bIdleBreakInterrupted);
			Extended->SetBoolField(TEXT("ads_matches_requested_each_tick"), bADSMatchesStimulus);
			Extended->SetBoolField(TEXT("ads_observed_on"), bADSObservedOn);
			Extended->SetBoolField(TEXT("ads_observed_off_after_on"), bADSObservedOffAfterOn);
			Run->SetObjectField(TEXT("extended_checks"), Extended);
		}
		Run->SetArrayField(TEXT("frames"), Frames);
		Runs.Add(MakeShared<FJsonValueObject>(Run));
		World->DestroyWorld(false);
	}
	Report->SetArrayField(TEXT("runs"), Runs);
	Report->SetArrayField(TEXT("errors"), Errors);
	Report->SetBoolField(TEXT("success"), Errors.IsEmpty() && Runs.Num() == 2);
	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Report.ToSharedRef(), Writer);
	if (!FFileHelper::SaveStringToFile(Json, *Output, FFileHelper::EEncodingOptions::ForceUTF8)) { return 1; }
	return Errors.IsEmpty() && Runs.Num() == 2 ? 0 : 1;
}
