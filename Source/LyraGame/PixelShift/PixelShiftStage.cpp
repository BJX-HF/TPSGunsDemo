#include "PixelShiftStage.h"

#include "PixelShiftDepot.h"
#include "PixelRun.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PixelShiftStage)

APixelShiftStage::APixelShiftStage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Dock"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

#if WITH_EDITOR
namespace PixelHarbour
{
	template<class T>
	T* Create(APixelShiftStage& Stage, FName Name, const FVector& Loc = FVector::ZeroVector, bool bMoves = false)
	{
		T* C = NewObject<T>(&Stage,Name,RF_Transactional);
		Stage.AddInstanceComponent(C);
		C->SetupAttachment(Stage.GetRootComponent());
		C->SetMobility(bMoves ? EComponentMobility::Movable : EComponentMobility::Static);
		C->SetRelativeLocation(Loc);
		return C;
	}
}

void APixelShiftStage::BakeHarbour()
{
	using namespace PixelHarbour;
	auto Mesh = [this](FName Name, FName Part, FVector Position=FVector::ZeroVector,
		FVector Scale=FVector::OneVector, FName Override = NAME_None, bool bShadow=true)
	{
		if (auto* Model = Depot->Meshes.Find(Part))
		{
			auto* C = PixelHarbour::Create<UStaticMeshComponent>(*this,Name,Position);
			C->SetStaticMesh(*Model);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
			C->SetRelativeScale3D(Scale);
			C->SetCastShadow(bShadow);
			if (!Override.IsNone()) { C->SetMaterial(0,Depot->Surfaces.FindChecked(Override)); }
			C->RegisterComponent();
		}
	};
	Mesh(TEXT("Vault"),TEXT("Chip"),FVector::ZeroVector,FVector(118000),TEXT("Sky"),false);
	Mesh(TEXT("Strait"),TEXT("Chip"),FVector(0,0,-199),FVector(110000,110000,48),TEXT("Water"),false);
	for (const auto& Entry : Depot->Meshes)
	{
		const FString Name = Entry.Key.ToString();
		if (Name.StartsWith(TEXT("Deck")) || Name.StartsWith(TEXT("Horizon")) || Name.StartsWith(TEXT("Wharf")))
		{
			const bool bDistant = Name.StartsWith(TEXT("Horizon"));
			Mesh(Entry.Key,Entry.Key,FVector::ZeroVector,FVector::OneVector,NAME_None,!bDistant);
		}
	}
	auto Barrier = [this](FName Name,FVector Origin,FVector HalfSize,bool bRails)
	{
		auto* B = PixelHarbour::Create<UBoxComponent>(*this,Name,Origin);
		B->SetBoxExtent(HalfSize);
		B->SetCollisionProfileName(TEXT("BlockAll"));
		if (bRails)
		{
			B->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
			B->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
		}
		B->SetHiddenInGame(true);
		B->SetCanEverAffectNavigation(false);
		B->RegisterComponent();
	};
	Barrier(TEXT("Walkable"),FVector(0,0,-30),FVector(1830,1630,30),false);
	Barrier(TEXT("RailNorth"),FVector(1850,0,380),FVector(50,1680,410),true);
	Barrier(TEXT("RailSouth"),FVector(-1850,0,380),FVector(50,1680,410),true);
	Barrier(TEXT("RailEast"),FVector(0,1650,380),FVector(1900,50,410),true);
	Barrier(TEXT("RailWest"),FVector(0,-1650,380),FVector(1900,50,410),true);

	auto* Moon = Create<UDirectionalLightComponent>(*this,TEXT("MoonKey"),FVector(0,0,1100),true);
	Moon->SetRelativeRotation(FRotator(-46,38,0));
	Moon->SetLightColor(FLinearColor(.68f,.82f,1.f));
	Moon->SetIntensity(2.2f);
	Moon->LightSourceAngle = 2.2f;
	Moon->RegisterComponent();
	auto* Dome = Create<USkyLightComponent>(*this,TEXT("QuaySky"),FVector(0,0,640),true);
	Dome->SetIntensity(1.2f);
	Dome->SkyDistanceThreshold = 45000.f;
	Dome->LowerHemisphereColor=FLinearColor(.028f,.047f,.095f);
	Dome->RegisterComponent();

	for (int x : {-1,1}) for (int y : {-1,1})
	{
		const FName ID(*FString::Printf(TEXT("Flood_%d_%d"),x,y));
		auto* Fill = Create<USpotLightComponent>(*this,ID,FVector(x*2150.,y*1950.,648.),true);
		Fill->SetRelativeRotation(FVector(-x*1350.,-y*1330.,-646.).Rotation());
		Fill->SetLightColor(x>0 ? FLinearColor(.50f,.76f,1.f) : FLinearColor(.86f,.94f,1.f));
		Fill->SetCastShadows(false);
		Fill->SetAttenuationRadius(4050.f);
		Fill->SetInnerConeAngle(18.f);
		Fill->SetOuterConeAngle(48.f);
		Fill->SetSourceRadius(46.f);
		Fill->SetSoftSourceRadius(80.f);
		Fill->SetIntensityUnits(ELightUnits::Candelas);
		Fill->SetIntensity(x>0 ? 1250.f : 980.f);
		Fill->RegisterComponent();
	}

	auto* Fog = Create<UExponentialHeightFogComponent>(*this,TEXT("SeaMist"),FVector(0,0,150),true);
	Fog->SetFogDensity(.018f);
	Fog->SetFogHeightFalloff(.038f);
	Fog->SetFogInscatteringColor(FLinearColor(.051f,.129f,.28f));
	Fog->SetFogMaxOpacity(.85f);
	Fog->SetStartDistance(2900.f);
	Fog->SetFogCutoffDistance(49500.f);
	Fog->RegisterComponent();

	auto* Post = Create<UPostProcessComponent>(*this,TEXT("NightGrade"));
	Post->bUnbound = true;
	Post->Priority = 100.f;
	auto& PP = Post->Settings;
	PP.bOverride_AutoExposureMinBrightness = PP.bOverride_AutoExposureMaxBrightness = true;
	PP.AutoExposureMinBrightness = PP.AutoExposureMaxBrightness = 0;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = 0.f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = .32f;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.f;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = .28f;
	PP.bOverride_LensFlareIntensity = true;
	PP.LensFlareIntensity = 0.f;
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(1.,1.,1.,1.09);
	PP.bOverride_ChromaticAberrationStartOffset = true;
	PP.ChromaticAberrationStartOffset = 1.f;
	Post->RegisterComponent();
}
#endif

void APixelShiftStage::BeginPlay()
{
	Super::BeginPlay();
	if (ensure(Depot && Depot->Meshes.Contains(TEXT("Runner"))))
	{
		Run=MakeShared<FPixelRun>(*this);
	}
}
void APixelShiftStage::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Run) { Run->Tick(Dt); }
}
void APixelShiftStage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Run) { Run->Finish(); Run.Reset(); }
	Super::EndPlay(Reason);
}
