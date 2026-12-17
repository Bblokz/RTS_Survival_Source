// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlacementEscapeTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAimAbilitiy/PlayerAimAbility.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"

namespace PlacementEscapeAbilityAimPrivate
{
	// The controller's weak pointer to the ability the player is aiming.
	const TCHAR* const ActiveGlobalAbilityProperty = TEXT("M_ActiveGlobalAbility");

	// Aimed with a target area; the global ability area test aims the same one.
	constexpr EGlobalAbility AimedAbilityType = EGlobalAbility::GA_GerReconFlight;

	constexpr int32 HumanPlayer = 1;

	// Real time between the steps of a case: the aim actor and the controller tick in between.
	constexpr double StepSettleRealSeconds = 0.6;

	constexpr int32 ArmStep = 1;
	constexpr int32 CancelStep = 2;
	constexpr int32 SecondEscapeStep = 3;
}

// ---------------------------------------------------------------------------------------------------------------
// ability_aim_right_click, ability_aim_escape: the aimed global ability is no longer armed, its aim is hidden,
// nothing was spent and no escape menu opened; the Escape after that opens the menu as with nothing to cancel
// ---------------------------------------------------------------------------------------------------------------

void UPlacementEscapeTestSubsystem::TickCase_AbilityAim()
{
	using namespace PlacementEscapeAbilityAimPrivate;
	if (GetStepRealSeconds() < StepSettleRealSeconds || not GetCanPressEscape())
	{
		return;
	}

	switch (M_Step)
	{
	case ArmStep:
		AbilityAim_Arm();
		return;
	case CancelStep:
		AbilityAim_CancelAndCheck();
		return;
	case SecondEscapeStep:
		AbilityAim_SecondEscape();
		return;
	default:
		AbilityAim_ThirdEscape();
		return;
	}
}

void UPlacementEscapeTestSubsystem::AbilityAim_Arm()
{
	if (bM_IsAbilityAimSkipped)
	{
		FinishCase();
		return;
	}

	const ACPPController* Controller = GetController();
	if (not GetIsPreviewOff() || Controller->GetIsGameOnPause())
	{
		FailCaseSetup(TEXT("a placement is still active or the game is paused"));
		return;
	}

	const UObject* ActiveAbility = nullptr;
	if (not ReadActiveGlobalAbility(ActiveAbility))
	{
		FailCaseSetup(TEXT("the controller's aimed ability could not be read"));
		return;
	}

	FString SkipReason;
	const bool bIsArmed = AbilityAim_TryArm(SkipReason);
	// The right click case armed the ability on this map: an arm that fails now is a fault, not a map without one.
	if (not bIsArmed && not M_AbilityAimReferenceEndState.IsEmpty())
	{
		FailCaseSetup(SkipReason);
		return;
	}

	if (not bIsArmed)
	{
		bM_IsAbilityAimSkipped = true;
		LogNote(TEXT("ability_aim_skipped ") + SkipReason);
		FinishCase();
		return;
	}

	AdvanceStep();
}

bool UPlacementEscapeTestSubsystem::AbilityAim_TryArm(FString& OutSkipReason)
{
	ACPPController* Controller = GetController();
	const APlayerAimAbility* AimActor = FindAimActor();
	if (not IsValid(Controller) || not IsValid(AimActor))
	{
		OutSkipReason = TEXT("the map has no player aim actor");
		return false;
	}

	if (not IsValid(M_AimAbility))
	{
		M_AimAbility = AbilityAim_MakeAbility();
	}

	if (not IsValid(M_AimAbility))
	{
		OutSkipReason = TEXT("no global abilities manager or no template of the ability in the ability data asset");
		return false;
	}

	// What the ability calls on the controller once the player clicked its button; no sounds, as in the area test.
	Controller->OnGlobaAbilityActivated(M_AimAbility->GetAimSettings(), FGlobalAbilitySoundSettings(), M_AimAbility);

	const UObject* ActiveAbility = nullptr;
	const bool bIsArmed = ReadActiveGlobalAbility(ActiveAbility) && ActiveAbility == M_AimAbility.Get();
	if (bIsArmed && AimActor->IsPlayerAimActive())
	{
		return true;
	}

	AbilityAim_CleanUp();
	OutSkipReason = bIsArmed
		                ? TEXT("the aim of the ability did not show")
		                : TEXT("the controller did not take the ability as its aimed ability");
	return false;
}

UGlobalAbility* UPlacementEscapeTestSubsystem::AbilityAim_MakeAbility() const
{
	using namespace PlacementEscapeAbilityAimPrivate;
	ACPPController* Controller = GetController();
	UGlobalAbilitiesManager* Manager = IsValid(Controller) ? Controller->GetGlobalAbilitiesManager() : nullptr;
	if (not IsValid(Manager))
	{
		return nullptr;
	}

	const URTSGlobalAbilitySettings* AbilitySettings = GetDefault<URTSGlobalAbilitySettings>();
	UGlobalAbilitySetDataAsset* AbilitySet = IsValid(AbilitySettings)
		                                         ? AbilitySettings->GlobalAbilityDataAsset.LoadSynchronous()
		                                         : nullptr;
	if (not IsValid(AbilitySet))
	{
		return nullptr;
	}

	// The copy keeps the costs and the cooldown of the template: a cancel that spent them would show.
	UGlobalAbility* Ability = AbilitySet->GetGLobalAbilityForTypeAsCopyFromTemplate(AimedAbilityType);
	if (not IsValid(Ability))
	{
		return nullptr;
	}

	Ability->InitGlobalAbility(HumanPlayer, Manager, Controller);
	return Ability;
}

void UPlacementEscapeTestSubsystem::AbilityAim_CancelAndCheck()
{
	const ACPPController* Controller = GetController();
	const APlayerAimAbility* AimActor = FindAimActor();
	const UObject* ActiveAbility = nullptr;
	const bool bIsArmed = IsValid(M_AimAbility) && IsValid(AimActor) && ReadActiveGlobalAbility(ActiveAbility)
		&& ActiveAbility == M_AimAbility.Get() && AimActor->IsPlayerAimActive();
	const FString SpendBefore = AbilityAim_GetSpendState();
	if (not bIsArmed || not CancelPlacementOfCase())
	{
		AbilityAim_CleanUp();
		FailCaseSetup(TEXT("the ability was no longer aimed or the controller lacks the input function"));
		return;
	}

	// Read on the tick of the press: the test unpauses a game it did not expect to be paused on its next tick.
	const bool bIsPaused = Controller->GetIsGameOnPause();
	const bool bIsStillAimed = not ReadActiveGlobalAbility(ActiveAbility) || ActiveAbility != nullptr;
	const bool bIsAimShown = AimActor->IsPlayerAimActive() || AimActor->IsAreaAimActive() || not AimActor->IsHidden();
	const FString SpendAfter = AbilityAim_GetSpendState();
	const bool bSpentNothing = SpendAfter == SpendBefore;

	Check(not bIsStillAimed, GetCaseName() + TEXT("_cancels_the_aimed_ability"));
	Check(not bIsAimShown, GetCaseName() + TEXT("_hides_the_aim"));
	CheckEscapeOpenedNoMenu();
	Check(bSpentNothing, GetCaseName() + TEXT("_spends_nothing"),
	      FString::Printf(TEXT("before=[%s] after=[%s]"), *SpendBefore, *SpendAfter));
	const FString EndState = FString::Printf(
		TEXT("aimed=%d aim_shown=%d escape_menu=%d preview_off=%d spent_nothing=%d"), bIsStillAimed ? 1 : 0,
		bIsAimShown ? 1 : 0, bIsPaused ? 1 : 0, GetIsPreviewOff() ? 1 : 0, bSpentNothing ? 1 : 0);
	RecordOrCompareEndState(EndState, M_AbilityAimReferenceEndState);

	if (not GetIsEscapeCase())
	{
		AbilityAim_CleanUp();
		FinishCase();
		return;
	}

	// A menu this Escape opened stays open, with its pause, until the next step closes it with one more Escape.
	bM_DidAbilityEscapeOpenMenu = bIsPaused;
	bM_IsEscapeMenuExpected = bIsPaused;
	AdvanceStep();
}

void UPlacementEscapeTestSubsystem::AbilityAim_SecondEscape()
{
	const ACPPController* Controller = GetController();
	if (bM_DidAbilityEscapeOpenMenu)
	{
		(void)PressEscape();
		bM_IsEscapeMenuExpected = false;
		AbilityAim_CleanUp();
		LogNote(GetCaseName() + TEXT("_second_press_not_checked the first Escape opened the escape menu"));
		FinishCase();
		return;
	}

	// The menu pauses the game; the test leaves that pause alone until the next Escape.
	bM_IsEscapeMenuExpected = true;
	(void)PressEscape();
	const bool bDidMenuOpen = Controller->GetIsGameOnPause();
	Check(bDidMenuOpen, GetCaseName() + TEXT("_second_press_opens_the_escape_menu"));
	if (bDidMenuOpen)
	{
		AdvanceStep();
		return;
	}

	bM_IsEscapeMenuExpected = false;
	FinishCase();
}

void UPlacementEscapeTestSubsystem::AbilityAim_ThirdEscape()
{
	const ACPPController* Controller = GetController();
	(void)PressEscape();
	Check(not Controller->GetIsGameOnPause(), GetCaseName() + TEXT("_third_press_closes_the_menu"));
	bM_IsEscapeMenuExpected = false;
	FinishCase();
}

void UPlacementEscapeTestSubsystem::AbilityAim_CleanUp()
{
	bM_DidAbilityEscapeOpenMenu = false;
	ACPPController* Controller = GetController();
	if (IsValid(Controller))
	{
		(void)Controller->TryCancelActiveGlobalAbility();
	}
}

FString UPlacementEscapeTestSubsystem::AbilityAim_GetSpendState() const
{
	const ACPPController* Controller = GetController();
	if (not IsValid(M_AimAbility) || not IsValid(Controller))
	{
		return FString();
	}

	const FGLobalAbilityCostState& Costs = M_AimAbility->GetAbilityCosts();
	FString SpendState = FString::Printf(TEXT("cooldown=%d charges=%d"), Costs.CoolDownRemaining,
	                                     M_AimAbility->GetRemainingCharges());
	const UPlayerResourceManager* ResourceManager = Controller->GetPlayerResourceManager();
	if (not IsValid(ResourceManager))
	{
		return SpendState + TEXT(" resources=unreadable");
	}

	// Only the resources the ability costs: the player's other resources cannot be spent by it.
	for (const TPair<ERTSResourceType, int32>& Cost : Costs.Costs.ResourceCosts)
	{
		SpendState += FString::Printf(TEXT(" resource_%d=%d"), static_cast<int32>(Cost.Key),
		                              ResourceManager->GetResourceAmount(Cost.Key));
	}

	return SpendState;
}

bool UPlacementEscapeTestSubsystem::ReadActiveGlobalAbility(const UObject*& OutAbility) const
{
	const ACPPController* Controller = GetController();
	const FWeakObjectProperty* AbilityProperty = IsValid(Controller)
		                                             ? FindFProperty<FWeakObjectProperty>(
			                                             Controller->GetClass(),
			                                             FName(PlacementEscapeAbilityAimPrivate::
				                                             ActiveGlobalAbilityProperty))
		                                             : nullptr;
	if (AbilityProperty == nullptr)
	{
		return false;
	}

	OutAbility = AbilityProperty->GetObjectPropertyValue_InContainer(Controller);
	return true;
}

APlayerAimAbility* UPlacementEscapeTestSubsystem::FindAimActor() const
{
	for (TActorIterator<APlayerAimAbility> It(GetWorld()); It; ++It)
	{
		return *It;
	}

	return nullptr;
}

#endif
