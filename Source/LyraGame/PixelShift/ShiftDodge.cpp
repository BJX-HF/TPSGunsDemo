#include "ShiftDodge.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"

namespace Shift::Dodge
{
	bool IsActiveDash(const FGameplayAbilitySpec& Spec)
	{
		// GA_Hero_Dash owns its recovery after root motion stops. Its lifetime
		// also handles early cancellation and rejected input without a second timer.
		if (!Spec.IsActive()) { return false; }
		static const FGameplayTag Dash=FGameplayTag::RequestGameplayTag(TEXT("Ability.Type.Action.Dash"));
		return Spec.Ability->GetAssetTags().HasTagExact(Dash);
	}

	bool Active(const APawn* Pawn)
	{
		// Lyra's ASC lives on the player state and can outlive a pawn change.
		const auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn,false);
		return ASC && ASC->GetAvatarActor()==Pawn && ASC->GetActivatableAbilities().ContainsByPredicate(IsActiveDash);
	}
}
