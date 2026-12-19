#pragma once

#include "GameFramework/Actor.h"
#include "PixelShiftStage.generated.h"

class UPixelShiftDepot;
struct FPixelRun;

/** Runtime owner of one offline run. The player, cosmetics and movement stay on the existing Lyra pawn. */
UCLASS()
class LYRAGAME_API APixelShiftStage : public AActor
{
	GENERATED_BODY()

public:
	APixelShiftStage();
	UPROPERTY(EditInstanceOnly, Category="Pixel Shift") TObjectPtr<UPixelShiftDepot> Depot;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	void SetHarbourAct(int32 Act);

#if WITH_EDITOR
	/** Place the permanent level geometry once, in the editor commandlet. */
	void BakeHarbour();
#endif
	TSharedPtr<FPixelRun> Run;

private:
	int32 HarbourAct=INDEX_NONE;
};
