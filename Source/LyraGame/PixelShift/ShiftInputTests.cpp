#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Input/LyraInputConfig.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftDashBinding,"PixelShift.Feedback.DashBinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShiftDashBinding::RunTest(const FString&)
{
	const auto* Controls=LoadObject<UInputMappingContext>(nullptr,TEXT("/Game/Input/Mappings/IMC_Default.IMC_Default"));
	const auto* Hero=LoadObject<ULyraInputConfig>(nullptr,TEXT("/Game/Input/InputData_Hero.InputData_Hero"));
	if (!TestNotNull(TEXT("Default input mapping"),Controls) || !TestNotNull(TEXT("Hero action tags"),Hero)) { return false; }
	const FGameplayTag DashTag=FGameplayTag::RequestGameplayTag(FName(TEXT("InputTag.Ability.Dash")),false);
	const UInputAction* Dash=Hero->FindAbilityInputActionForTag(DashTag,false);
	if (!TestNotNull(TEXT("The hero has a dash action"),Dash)) { return false; }
	TestEqual(TEXT("Dash uses the hero ability action"),Dash->GetName(),FString(TEXT("IA_Ability_Dash")));
	TestTrue(TEXT("The displayed Shift key maps to that same ability"),Controls->GetMappings().ContainsByPredicate(
		[Dash](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Key==EKeys::LeftShift && Mapping.Action.Get()==Dash;
		}));
	return true;
}
#endif
