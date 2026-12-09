#pragma once

#include "Commandlets/Commandlet.h"
#include "LyraSirisPhysicsCommandlet.generated.h"

/** Builds the Siris Youyou animation graph from Unreal's built-in AnimDynamics nodes. */
UCLASS()
class ULyraSirisPhysicsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
