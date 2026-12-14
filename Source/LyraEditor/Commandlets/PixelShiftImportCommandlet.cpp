#include "PixelShiftImportCommandlet.h"

#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Factories/SoundFactory.h"
#include "GameModes/LyraWorldSettings.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "MeshDescriptionBuilder.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PixelShift/PixelShiftDepot.h"
#include "PixelShift/PixelShiftStage.h"
#include "PixelShiftMaterials.h"
#include "Player/LyraPlayerStart.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundWave.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PixelShiftImportCommandlet)

DEFINE_LOG_CATEGORY_STATIC(LogPixelImport,Log,All);

namespace PixelImport
{
	constexpr EObjectFlags Flags = RF_Public | RF_Standalone | RF_Transactional;
	const FString DepotRoot(TEXT("/Game/PixelShift/"));
	const FString AssetRoot(TEXT("/Game/PixelShift/DA_07"));
	const FString ExperiencePath(TEXT("/Game/System/Experiences/B_PixelShift"));
	const FString MapPath(TEXT("/Game/Maps/L_PixelShift"));

	// All writes are exclusively to the new Pixel Shift package names.
	static bool Save(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		const bool bMap = Asset->IsA<UWorld>();
		const FString Name = Package->GetName();
		if (!(Name.StartsWith(DepotRoot) || Name == MapPath || Name == ExperiencePath)) { return false; }
		const FString File = FPackageName::LongPackageNameToFilename(Name, bMap ?
			FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);
		FAssetRegistryModule::AssetCreated(Asset);
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		// These packages are generated in their entirety, even when regenerating an existing name.
		Package->MarkAsFullyLoaded();
		Args.SaveFlags = SAVE_None;
		if (!UPackage::SavePackage(Package, Asset, *File, Args))
		{
			UE_LOG(LogPixelImport,Error,TEXT("Could not save %s"),*File);
			return false;
		}
		return true;
	}

	static FVector XYZ(const TArray<TSharedPtr<FJsonValue>>& V, int32 Offset=0)
	{
		return FVector(V[Offset]->AsNumber(), V[Offset+1]->AsNumber(), V[Offset+2]->AsNumber());
	}

	static bool ImportGroup(UPixelShiftDepot* Depot, const FString& Group, const FString& SourceDir)
	{
		FString Json;
		if (!FFileHelper::LoadFileToString(Json,*(SourceDir / (Group+TEXT(".json"))))) { return false; }
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root) ||
			!Root || Root->GetIntegerField(TEXT("version")) != 1) { return false; }

		int32 Count=0;
		for (const auto& Entry : Root->GetArrayField(TEXT("meshes")))
		{
			const auto& Obj = Entry->AsObject();
			const FString Part = Obj->GetStringField(TEXT("name"));
			const FName Key(*Part);
			const FString Name = TEXT("SM_") + Part;
			const FString PackagePath = DepotRoot + Group / Name;
			if (!FPackageName::IsValidLongPackageName(PackagePath) || !PackagePath.StartsWith(DepotRoot)) { return false; }
			UPackage* Package = CreatePackage(*PackagePath);
			UStaticMesh* Mesh = NewObject<UStaticMesh>(Package,*Name,Flags);
			Mesh->SetNumSourceModels(1);
			Mesh->SetLightingGuid();
			auto& Build = Mesh->GetSourceModel(0).BuildSettings;
			Build.bGenerateLightmapUVs = false;
			Build.bRecomputeNormals = false;
			Build.bRecomputeTangents = false;
			Build.bUseMikkTSpace = false;
			Build.bRemoveDegenerates = false;
			Build.DistanceFieldResolutionScale = 0;
			const bool bPort = Group==TEXT("Port");
			const FName Kind = bPort ? (Part.StartsWith(TEXT("Deck")) ? TEXT("Deck") : TEXT("Port")) : TEXT("Prop");
			Mesh->GetStaticMaterials().Emplace(Depot->Surfaces.FindChecked(Kind).Get(),Kind,Kind);
			FMeshDescription Desc;
			FStaticMeshAttributes Attrs(Desc);
			Attrs.Register();
			FMeshDescriptionBuilder Builder;
			Builder.SetMeshDescription(&Desc);
			Builder.SetNumUVLayers(1);
			const FPolygonGroupID PG = Builder.AppendPolygonGroup(Kind);
			// Source coordinates already use UE axes. Normals use (v2-v0) cross (v1-v0).
			static constexpr int32 Corners[6][4] = {{0,1,2,3},{4,7,6,5},{0,4,5,1},{1,5,6,2},{2,6,7,3},{3,7,4,0}};
			const FVector2D UV[4] = {{0,0},{1,0},{1,1},{0,1}};
			for (const auto& Block : Obj->GetArrayField(TEXT("blocks")))
			{
				const auto& Values = Block->AsArray();
				if (Values.Num()!=26) { return false; }
				const FColor Bytes = FColor::FromHex(Values[0]->AsString());
				FLinearColor Tint = FLinearColor::FromSRGBColor(Bytes);
				Tint.A = Values[1]->AsNumber() / 255.;
				FVertexID IDs[8];
				FVector V[8];
				for (int32 i=0; i<8; ++i)
				{
					V[i] = XYZ(Values, 2+i*3);
					IDs[i] = Builder.AppendVertex(V[i]);
				}
				for (const auto& Face : Corners)
				{
					const FVector T = (V[Face[1]]-V[Face[0]]).GetSafeNormal();
					const FVector N = FVector::CrossProduct(V[Face[3]]-V[Face[0]],T).GetSafeNormal();
					FVertexInstanceID W[4];
					for (int32 k=0; k<4; ++k)
					{
						W[k] = Builder.AppendInstance(IDs[Face[k]]);
						Builder.SetInstanceUV(W[k],UV[k],0);
						Builder.SetInstanceTangentSpace(W[k],N,T,-1);
						Builder.SetInstanceColor(W[k],FVector4f(Tint.R,Tint.G,Tint.B,Tint.A));
					}
					Builder.AppendTriangle(W[0],W[1],W[2],PG);
					Builder.AppendTriangle(W[0],W[2],W[3],PG);
				}
				++Count;
			}
			Mesh->CreateMeshDescription(0,MoveTemp(Desc));
			Mesh->CommitMeshDescription(0);
			Mesh->Build(true);
			FAssetCompilingManager::Get().FinishAllCompilation();
			if (!Save(Mesh)) { return false; }
			Depot->Meshes.Add(Key,Mesh);
			Depot->Hinges.Add(Key,XYZ(Obj->GetArrayField(TEXT("pivot"))));
		}
		UE_LOG(LogPixelImport,Display,TEXT("Imported %s: %d parts, %d cuboids"), *Group,Root->GetArrayField(TEXT("meshes")).Num(),Count);
		return Count>0;
	}

	static bool Soundtrack(UPixelShiftDepot* Depot, const FString& SourceDir)
	{
		TArray<FString> WAVs;
		IFileManager::Get().FindFiles(WAVs,*(SourceDir / TEXT("Sound/*.wav")),true,false);
		WAVs.Sort();
		for (const FString& File : WAVs)
		{
			const FString Cue = FPaths::GetBaseFilename(File);
			const FString Name = TEXT("A_") + Cue;
			UPackage* Package = CreatePackage(*(DepotRoot + TEXT("Sound/") + Name));
			USoundFactory* Factory = NewObject<USoundFactory>();
			Factory->SuppressImportDialogs();
			bool bCancelled = false;
			const FString AbsolutePath = FPaths::ConvertRelativePathToFull(SourceDir/TEXT("Sound")/File);
			USoundWave* Wave = Cast<USoundWave>(Factory->FactoryCreateFile(USoundWave::StaticClass(),Package,
				*Name,Flags,AbsolutePath,nullptr,GWarn,bCancelled));
			if (!Wave || bCancelled) { return false; }
			Wave->bLooping = Cue==TEXT("Lobby") || Cue==TEXT("Shift") || Cue==TEXT("Overtime");
			Wave->PostEditChange();
			FAssetCompilingManager::Get().FinishAllCompilation();
			if (!Save(Wave)) { return false; }
			Depot->Sounds.Add(*Cue,Wave);
		}
		UE_LOG(LogPixelImport,Display,TEXT("Imported %d sound waves"),WAVs.Num());
		return WAVs.Num()>=28;
	}

	static bool Experience()
	{
		const TCHAR* Name = TEXT("B_PixelShift");
		UPackage* Package = CreatePackage(*ExperiencePath);
		UClass* Type = LoadClass<UObject>(nullptr,TEXT("/Script/LyraGame.LyraExperienceDefinition"));
		if (!Type) { return false; }
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(Type,Package,Name,BPTYPE_Normal,
			UBlueprint::StaticClass(),UBlueprintGeneratedClass::StaticClass());
		if (!BP) { return false; }
		FKismetEditorUtilities::CompileBlueprint(BP);
		if (!BP->GeneratedClass || !UPixelShiftDepot::ConfigureExperience(BP->GeneratedClass->GetDefaultObject())) { return false; }
		return Save(BP);
	}

	static bool Map(UPixelShiftDepot* Depot)
	{
		UPackage* Package = CreatePackage(*MapPath);
		UWorld::InitializationValues Init;
		Init.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor,false,TEXT("L_PixelShift"),Package,true,ERHIFeatureLevel::Num,&Init);
		if (!World) { return false; }
		World->SetFlags(RF_Public|RF_Standalone);
		AWorldSettings* WS = World->GetWorldSettings();
		WS->DefaultGameMode = APixelShiftMode::StaticClass();
		if (ALyraWorldSettings* Lyra = Cast<ALyraWorldSettings>(WS))
		{
			Lyra->ForceStandaloneNetMode = true;
			if (FProperty* Property=WS->GetClass()->FindPropertyByName(TEXT("DefaultGameplayExperience")))
			{
				const FString SoftClass = ExperiencePath + TEXT(".B_PixelShift_C");
				Property->ImportText_InContainer(*SoftClass,WS,WS,PPF_None);
			}
		}
		APixelShiftStage* Stage = World->SpawnActor<APixelShiftStage>();
		if (!Stage) { return false; }
		Stage->SetActorLabel(TEXT("07 | Night Shift"));
		Stage->Depot = Depot;
		Stage->BakeHarbour();
		ALyraPlayerStart* Start = World->SpawnActor<ALyraPlayerStart>(FVector(-1260,0,106),FRotator::ZeroRotator);
		if (!Start) { return false; }
		Start->SetActorLabel(TEXT("07 | Entry"));
		FAssetCompilingManager::Get().FinishAllCompilation();
		const bool Result = Save(World);
		World->DestroyWorld(false);
		return Result;
	}
}

UPixelShiftImportCommandlet::UPixelShiftImportCommandlet()
{
	IsClient=false;
	IsServer=false;
	IsEditor=true;
	LogToConsole=true;
}

int32 UPixelShiftImportCommandlet::Main(const FString& Params)
{
	using namespace PixelImport;
	const FString SourceDir=FPaths::ProjectDir()/TEXT("SourceArt/PixelShift");
	FString Only;
	FParse::Value(*Params,TEXT("Only="),Only);
	auto Wants = [&Only](const TCHAR* Section) { return Only.IsEmpty() || Only.Equals(Section,ESearchCase::IgnoreCase); };
	bool bPartial = FParse::Param(*Params,TEXT("AllowPartial"));
	UPixelShiftDepot* Depot = Only.IsEmpty() ? NewObject<UPixelShiftDepot>(CreatePackage(*AssetRoot),TEXT("DA_07"),Flags)
		: LoadObject<UPixelShiftDepot>(nullptr,*(AssetRoot+TEXT(".DA_07")));
	if (!Depot) { return 10; }
	Depot->AddToRoot();
	if (Wants(TEXT("Materials")))
	{
		for (const FString Kind : {FString(TEXT("Prop")),FString(TEXT("Port")),FString(TEXT("Deck")),FString(TEXT("Sky")),FString(TEXT("Water")),FString(TEXT("Ink"))})
		{
			const FString Name = TEXT("M_Shift")+Kind;
			UMaterial* Mat = Surface(CreatePackage(*(DepotRoot + TEXT("Surfaces/") + Name)),*Name,*Kind);
			if (!Save(Mat)) { return 11; }
			Depot->Surfaces.Add(*Kind,Mat);
		}
	}
	for (const TCHAR* Group : {TEXT("Signals"),TEXT("Cast"),TEXT("Port")})
	{
		if (!Wants(Group)) { continue; }
		if (bPartial && !FPaths::FileExists(SourceDir/(FString(Group)+TEXT(".json")))) { continue; }
		if (!ImportGroup(Depot,Group,SourceDir)) { UE_LOG(LogPixelImport,Error,TEXT("Failed to import %s"),Group); return 12; }
	}
	if (Wants(TEXT("Sound")) && !bPartial && !Soundtrack(Depot,SourceDir)) { return 13; }
	if (Only!=TEXT("Map") && Only!=TEXT("Experience") && !Save(Depot)) { return 14; }
	if (Wants(TEXT("Experience")) && !Experience()) { return 15; }
	if (Wants(TEXT("Map")) && !Map(Depot)) { return 16; }
	UE_LOG(LogPixelImport,Display,TEXT("Ready: %d models, %d sounds, %d surfaces."),Depot->Meshes.Num(),Depot->Sounds.Num(),Depot->Surfaces.Num());
	Depot->RemoveFromRoot();
	return 0;
}
