#pragma once

class APawn;
struct FGameplayAbilitySpec;

namespace Shift::Dodge
{
	bool IsActiveDash(const FGameplayAbilitySpec& Spec);
	bool Active(const APawn* Pawn);
}
