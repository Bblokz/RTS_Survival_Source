#include "ActionUIManager.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "UObject/Object.h"
#include "RTS_Survival/GameUI/ActionUI/WeaponUI/W_WeaponItem.h"
#include "Components/CanvasPanel.h"
#include "RTS_Survival/Behaviours/UI/BehaviourContainer/W_BehaviourContainer.h"
#include "RTS_Survival/Behaviours/UI/BehaviourDescription/W_BehaviourDescription.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/ActionUI/ItemActionUI/W_ItemActionUI.h"
#include "RTS_Survival/GameUI/ActionUI/WeaponUI/AmmoButton/W_AmmoPicker.h"
#include "RTS_Survival/GameUI/ActionUI/SelectedUnitInfo/W_SelectedUnitInfo.h"
#include "RTS_Survival/GameUI/ActionUI/WeaponUI/AmmoButton/W_AmmoButton.h"
#include "RTS_Survival/GameUI/ActionUI/SelectedUnitInfo/UnitDescriptionItem/W_SelectedUnitDescription.h"
#include "RTS_Survival/GameUI/ActionUI/ItemActionUI/Description/W_ActionUIDescription.h"
#include "RTS_Survival/GameUI/ActionUI/WeaponUI/OnHoverAmmoDescription/W_OnHoverAmmoDescription.h"

#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/ERTSRadiusType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"

void UActionUIManager::InitActionUIManager(
	TArray<UW_WeaponItem*> TWeaponUIItemsInMenu,
	UMainGameUI* MainGameUI,
	const TArray<UW_ItemActionUI*>& ActionUIElementsInMenu,
	ACPPController* PlayerController,
	UW_SelectedUnitInfo* SelectedUnitInfo,
	const TObjectPtr<UW_AmmoPicker>& AmmoPicker,
	UW_WeaponDescription* WeaponDescription,
	FActionUIContainer
	ActionUIContainerWidgets,
	UW_SelectedUnitDescription* SelectedUnitDescriptionWidget,
	UW_ActionUIDescription* ActionUIDescriptionWidget,
	FInit_BehaviourUI BehaviourUIWidgets, UW_OnHoverAmmoDescription* AmmoDescriptionWidget)
{
	if (TWeaponUIItemsInMenu.Num() == 0)
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(
			this,
			"TrainingItemsInMenu.num == 0",
			"UWeaponUIManager::InitWeaponUIManger");
	}
	for (const auto EachWeaponUIElm : TWeaponUIItemsInMenu)
	{
		if (not IsValid(EachWeaponUIElm))
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(
				this,
				"WeaponUIElement",
				"InitWeaponUIManager");
		}
	}
	M_WeaponDescription = WeaponDescription;
	// start with weapon description hidden.
	if (GetIsValidWeaponDescription())
	{
		SetWeaponDescriptionVisibility(false);
	}
	M_TWeaponItems = TWeaponUIItemsInMenu;
	M_ActionUIContainer = ActionUIContainerWidgets;
	for (auto EachWeaponUIElm : M_TWeaponItems)
	{
		if (IsValid(EachWeaponUIElm))
		{
			EachWeaponUIElm->InitWeaponItem(AmmoPicker, WeaponDescription, this);
		}
	}
	if (IsValid(AmmoPicker))
	{
		M_AmmoPicker = AmmoPicker;
		M_AmmoPicker->InitActionUIMngr(this);
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this,
		                                                  "AmmoPicker", "UWeaponUIManager::INitWeaponUIManger");
	}
	if (IsValid(MainGameUI))
	{
		M_MainGameUI = MainGameUI;
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this,
		                                                  "MainGameUI", "UWeaponUIManager::INitWeaponUIManger");
	}
	if (ActionUIElementsInMenu.Num() == 0)
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this,
		                                                  "ActionUIElements", "InitActionUIManager");
	}
	M_TActionUI_Items = ActionUIElementsInMenu;
	for (int32 ActionItemIndex = 0; ActionItemIndex < M_TActionUI_Items.Num(); ++ActionItemIndex)
	{
		if (not IsValid(M_TActionUI_Items[ActionItemIndex]))
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(
				this,
				"M_TActionUI_Items[ActionItemIndex]",
				"InitActionUIManager");
			continue;
		}

		M_TActionUI_Items[ActionItemIndex]->InitActionUIElement(PlayerController, ActionItemIndex, this, ActionUIDescriptionWidget);
	}
	const URTSGameUserSettings* const GameUserSettings = URTSGameUserSettings::Get();
	if (GameUserSettings != nullptr)
	{
		SetActionButtonHotkeysHidden(GameUserSettings->GetHideActionButtonHotkeys());
	}
	if (not IsValid(SelectedUnitInfo))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this,
		                                                  "SelectedUnitInfo", "InitActionUIManager");
	}
	M_SelectedUnitDescription = SelectedUnitDescriptionWidget;
	M_SelectedUnitInfo = SelectedUnitInfo;
	if (GetIsValidSelectedUnitDescription() && GetIsValidSelectedUnitInfo())
	{
		M_SelectedUnitInfo->InitSelectedUnitInfo(SelectedUnitDescriptionWidget, this);
		SetSelectedUnitDescriptionVisibility(false);
	}
	M_ActionUIDescriptionWidget = ActionUIDescriptionWidget;
	if (GetIsValidActionUIDescriptionWidget())
	{
		SetActionUIDescriptionWidgetVisibility(false);
		M_ActionUIDescriptionWidget->InitActionUIDescription(this);
	}
	M_PlayerController = PlayerController;
	M_AmmoDescriptionWidget = AmmoDescriptionWidget;

	InitBehaviourUI(MainGameUI, PlayerController, BehaviourUIWidgets);
}

TWeakInterfacePtr<ICommands> UActionUIManager::GetPrimarySelectedICommands() const
{
	return M_PrimarySelectedICommands;
}

void UActionUIManager::SetActionUIVisibility(const bool bShowActionUI) const
{
	M_ActionUIContainer.SetActionUIVisibility(bShowActionUI);
}

void UActionUIManager::SetActionButtonHotkeysHidden(const bool bHideActionButtonHotkeys) const
{
	for (UW_ItemActionUI* ActionUIItem : M_TActionUI_Items)
	{
		if (not IsValid(ActionUIItem))
		{
			continue;
		}

		ActionUIItem->SetActionButtonHotkeyHidden(bHideActionButtonHotkeys);
	}
}

UObject* UActionUIManager::GetActionButtonIconResource(const int32 ActionButtonIndex) const
{
	if (not M_TActionUI_Items.IsValidIndex(ActionButtonIndex) || not IsValid(M_TActionUI_Items[ActionButtonIndex]))
	{
		return nullptr;
	}
	return M_TActionUI_Items[ActionButtonIndex]->GetActionIconResource();
}

void UActionUIManager::HideAllHoverInfoWidgets() const
{
	SetWeaponDescriptionVisibility(false);
	SetSelectedUnitDescriptionVisibility(false);
	SetActionUIDescriptionWidgetVisibility(false);
	SetBehaviourDescriptionVisibility(false);
	SetAmmoDescriptionWidgetVisibility(false, EWeaponShellType::Shell_None);
}

void UActionUIManager::HideAmmoPicker() const
{
	if (not GetIsValidAmmoPicker())
	{
		return;
	}
	M_AmmoPicker->SetAmmoPickerVisibility(false);
}

void UActionUIManager::OnHoverActionUIItem(
	const bool bIsHover,
	const EAbilityID HoveredAbility,
	const int32 HoveredAbilitySubtype) const
{
	if (not GetIsValidMainGameUI())
	{
		return;
	}

	M_MainGameUI->OnHoverActionUIItem(bIsHover);
	SetActionUIDescriptionWidgetVisibility(bIsHover);
	if (not bIsHover)
	{
		return;
	}

	if (PDMergeUI::IsPanelAbility(HoveredAbility) && GetIsValidActionUIDescriptionWidget())
	{
		M_ActionUIDescriptionWidget->RefreshPDMergeDescription(HoveredAbility, HoveredAbilitySubtype);
	}
	if (HoveredAbility == EAbilityID::IdPDAbility && GetIsValidActionUIDescriptionWidget())
	{
		M_ActionUIDescriptionWidget->RefreshPDAbilityDescription(HoveredAbilitySubtype);
	}
	SetActionUIDescriptionCostsForAbility(HoveredAbility, HoveredAbilitySubtype);
}

void UActionUIManager::OnHoverSelectedUnitInfo(const bool bIsHover)
{
	if (bIsHover == bM_IsSelectedUnitInfoHovered)
	{
		return;
	}
	bM_IsSelectedUnitInfoHovered = bIsHover;
	if (not GetIsValidMainGameUI())
	{
		return;
	}
	M_MainGameUI->OnHoverSelectedUnitInfo(bIsHover);
}

void UActionUIManager::OnHoverWeaponItem(const bool bIsHover, const float WeaponHoveredRange, const float TurretYawLimit)
{
	OnWeaponHoverHandleRangeRadius(bIsHover, WeaponHoveredRange, TurretYawLimit);
	if (not GetIsValidMainGameUI())
	{
		return;
	}
	M_MainGameUI->OnHoverWeaponItem(bIsHover);
}

void UActionUIManager::OnClickedWeaponItemToAmmoPick()
{
	SetAmmoPickerVisiblity(true);
}


void UActionUIManager::SetWeaponDescriptionVisibility(const bool bVisible) const
{
	if (not GetIsValidWeaponDescription())
	{
		return;
	}
	ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
	M_WeaponDescription->SetVisibility(NewVisibility);
}

bool UActionUIManager::GetIsValidSelectedUnitDescription() const
{
	if (not IsValid(M_SelectedUnitDescription))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "M_SelectedUnitDescription", "GetIsValidSelectedUnitDescription");
		return false;
	}
	return true;
}

void UActionUIManager::SetSelectedUnitDescriptionVisibility(const bool bVisible) const
{
	if (not GetIsValidSelectedUnitDescription())
	{
		return;
	}
	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
	M_SelectedUnitDescription->SetVisibility(NewVisibility);
}

bool UActionUIManager::GetIsValidActionUIDescriptionWidget() const
{
	if (not IsValid(M_ActionUIDescriptionWidget))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this, TEXT("M_ActionUIDescriptionWidget"), TEXT("GetIsValidActionUIDescriptionWidget"), this);
		return false;
	}
	return true;
}


void UActionUIManager::SetActionUIDescriptionWidgetVisibility(const bool bVisible) const
{
	if (not GetIsValidActionUIDescriptionWidget())
	{
		return;
	}
	const ESlateVisibility NewVisibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
	M_ActionUIDescriptionWidget->SetVisibility(NewVisibility);
}

void UActionUIManager::SetActionUIDescriptionCostsForAbility(
	const EAbilityID Ability,
	const int32 AbilitySubtype) const
{
	if (not GetIsValidActionUIDescriptionWidget())
	{
		return;
	}

	if (not GetIsCurrentPrimarySelectedValid())
	{
		M_ActionUIDescriptionWidget->SetCostsForAbility({});
		return;
	}

	FUnitCost AbilityCosts;
	if (not TryGetActionUIDescriptionCostsForReinforceAbility(Ability, AbilityCosts))
	{
		AbilityCosts = M_PrimarySelectedICommands->GetAbilityCosts(Ability, AbilitySubtype);
	}

	M_ActionUIDescriptionWidget->SetCostsForAbility(AbilityCosts.ResourceCosts);
}

bool UActionUIManager::TryGetActionUIDescriptionCostsForReinforceAbility(
	const EAbilityID Ability,
	FUnitCost& OutAbilityCosts) const
{
	if (Ability != EAbilityID::IdReinforceSquad)
	{
		return false;
	}

	const AActor* OwnerActor = M_PrimarySelectedICommands->GetOwnerActor();
	const USquadReinforcementComponent* ReinforcementComponent = IsValid(OwnerActor)
		? OwnerActor->FindComponentByClass<USquadReinforcementComponent>()
		: nullptr;
	if (not IsValid(ReinforcementComponent))
	{
		return false;
	}

	OutAbilityCosts = ReinforcementComponent->GetCurrentReinforcementCostForDisplay();
	return true;
}

bool UActionUIManager::GetIsValidAmmoDescriptionWidget() const
{
	if (IsValid(M_AmmoDescriptionWidget))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, "M_AmmoDescriptionWidget", "GetIsValidAmmoDescriptionWidget");
	return false;
}

void UActionUIManager::SetAmmoDescriptionWidgetVisibility(const bool bVisible,
                                                          const EWeaponShellType ShellTypeToDisplayDetailsFor) const
{
	if (not GetIsValidAmmoDescriptionWidget())
	{
		return;
	}
	if (bVisible)
	{
		M_AmmoDescriptionWidget->ShowAmmoDescription(ShellTypeToDisplayDetailsFor);
	}
	else
	{
		M_AmmoDescriptionWidget->HideAmmoDescription();
	}
}

bool UActionUIManager::GetIsValidAmmoPicker() const
{
	if (not IsValid(M_AmmoPicker))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "M_AmmoPicker", "GetIsValidAmmoPicker");
		return false;
	}
	return true;
}

void UActionUIManager::OnShellTypeSelected(
	const EWeaponShellType SelectedShellType,
	const EWeaponName WeaponName) const
{
	if (not GetIsValidLastSelectedActor() || not GetIsValidPlayerController() || M_PlayerController->IsInspectingAlly())
	{
		return;
	}

	M_PlayerController->RequestShellTypeChangeForSelection(WeaponName, SelectedShellType);
	UpdateMatchingDisplayedWeaponItemsShellIcon(WeaponName, SelectedShellType);
	M_PlayerController->PlayVoiceLine(M_LastSelectedActor.Get(), GetVoiceLineForShell(SelectedShellType), false, true);
	if (GetIsValidBehaviourContainer())
	{
		// After picking ammo the ammo picker is no longer visible and we can show the behaviour container again.
		BehaviourContainer->OnAmmoPickerVisiblityChange(false);
	}
}

void UActionUIManager::UpdateMatchingDisplayedWeaponItemsShellIcon(
	const EWeaponName WeaponName,
	const EWeaponShellType SelectedShellType) const
{
	for (UW_WeaponItem* WeaponItem : M_TWeaponItems)
	{
		if (not IsValid(WeaponItem))
		{
			continue;
		}

		EWeaponName DisplayedWeaponName = EWeaponName::DEFAULT_WEAPON;
		if (not WeaponItem->TryGetLoadedWeaponName(DisplayedWeaponName))
		{
			continue;
		}

		if (DisplayedWeaponName != WeaponName)
		{
			continue;
		}

		WeaponItem->UpdateAmmoIconForSelectedShellType(SelectedShellType);
	}
}

void UActionUIManager::OnShellTypeHovered(const EWeaponShellType HoveredShellType, const bool bIsHovering) const
{
	SetAmmoDescriptionWidgetVisibility(bIsHovering, HoveredShellType);
}

void UActionUIManager::RequestUpdateModesForPrimary(AActor* RequestingUnit) const
{
	if (not IsValid(RequestingUnit) || M_LastSelectedActor.Get() != RequestingUnit || not GetIsValidSelectedUnitInfo())
	{
		return;
	}
	M_SelectedUnitInfo->SetupTargetPrefAndAgroStanceForNewUnit(RequestingUnit);
}

void UActionUIManager::RequestUpdateShellTypeForPrimary(
	const AActor* RequestingUnit, const EWeaponName WeaponName, const EWeaponShellType ShellType) const
{
	if (not IsValid(RequestingUnit) || M_LastSelectedActor.Get() != RequestingUnit)
	{
		return;
	}
	UpdateMatchingDisplayedWeaponItemsShellIcon(WeaponName, ShellType);
}

void UActionUIManager::RequestUpdateAbilityUIForPrimary(ICommands* RequestingUnit)
{
	if (not M_PrimarySelectedICommands.IsValid() || not RequestingUnit)
	{
		return;
	}
	if (M_PrimarySelectedICommands.Get() != RequestingUnit)
	{
		RTSFunctionLibrary::ReportError(
			"Requesting unit is not the primary selected unit."
			"\n at function UActionUIManager::RequestUpdateAbilityUIForPrimary");
		return;
	}
	UpdateAbilitiesUI(RequestingUnit->GetUnitAbilityEntries());
}

void UActionUIManager::SetWeaponUIVisibility(const bool bVisible)
{
	const ESlateVisibility Visibility = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Hidden;

	for (auto EachWeaponUIElm : M_TWeaponItems)
	{
		if (IsValid(EachWeaponUIElm))
		{
			EachWeaponUIElm->SetVisibility(Visibility);
		}
	}
}

bool UActionUIManager::SetupWeaponUIForSelectedActor(AActor* SelectedActor)
{
	if (WeaponRangeRadiusActorIndex >= 0)
	{
		HideWeaponRangeRadius();
	}
	if (not IsValid(SelectedActor))
	{
		SetWeaponUIVisibility(false);
		// On UI reload make sure to hide the ammo picker.
		SetAmmoPickerVisiblity(false);
		SetupBehaviourUIForSelectedActor(nullptr);
		SetAmmoDescriptionWidgetVisibility(false, EWeaponShellType::Shell_None);
		return false;
	}
	TArray<UWeaponState*> Weapons;
	M_LastSelectedActor = SelectedActor;
	SetupBehaviourUIForSelectedActor(SelectedActor);
	if (const AAircraftMaster* Aircraft = Cast<AAircraftMaster>(SelectedActor); IsValid(Aircraft))
	{
		UBombComponent* BombComp = nullptr;
		Weapons = FRTSWeaponHelpers::GetWeaponsMountedOnAircraft(Aircraft, BombComp);
		return PropagateWeaponDataToUI(Weapons, BombComp);
	}

	if (const ATankMaster* Tank = Cast<ATankMaster>(SelectedActor); IsValid(Tank))
	{
		Weapons = FRTSWeaponHelpers::GetWeaponsMountedOnTank(Tank);
		return PropagateWeaponDataToUI(Weapons);
	}
	if (AStandaloneTurret* StandaloneTurret = Cast<AStandaloneTurret>(SelectedActor))
	{
		Weapons = StandaloneTurret->GetWeapons();
		return PropagateWeaponDataToUI(Weapons);
	}
	if (ASquadController* SquadController = Cast<ASquadController>(SelectedActor); IsValid(SquadController))
	{
		Weapons = GetWeaponsOfSquad(SquadController);
		return PropagateWeaponDataToUI(Weapons);
	}
	if (ABuildingExpansion* BuildingExpansion = Cast<ABuildingExpansion>(SelectedActor); IsValid(BuildingExpansion))
	{
		Weapons = BuildingExpansion->GetAllWeapons();
		return PropagateWeaponDataToUI(Weapons);
	}
	const URTSComponent* SelectedRTSComponent = SelectedActor->FindComponentByClass<URTSComponent>();
	if (IsValid(SelectedRTSComponent) && SelectedRTSComponent->GetUnitType() == EAllUnitType::UNType_GarrisonBuilding)
	{
		// A building the player holds with soldiers inside has no weapons of its own.
		SetWeaponUIVisibility(false);
		SetAmmoPickerVisiblity(false);
		SetAmmoDescriptionWidgetVisibility(false, EWeaponShellType::Shell_None);
		return false;
	}
	RTSFunctionLibrary::ReportError(
		"Selected actor is not an aircraft, tank, standalone turret, squad controller, or bxp."
		"\n at function UActionUIManager::SetupWeaponUIForSelectedActor");
	return false;
}

bool UActionUIManager::SetUpActionUIForSelectedActor(
	const TArray<FUnitAbilityEntry>& TAbilities,
	const EAllUnitType PrimaryUnitType,
	const ENomadicSubtype NomadicSubtype,
	const ETankSubtype TankSubtype,
	const ESquadSubtype SquadSubtype,
	const EBuildingExpansionType BxpSubtype, AActor* SelectedActor)
{
	const bool bInspecting = FRTSPlayers::HasMatchRoles() && GetIsValidPlayerController() && M_PlayerController->IsInspectingAlly();
	RegisterPrimarySelected(bInspecting ? nullptr : SelectedActor);
	if (not UpdateAbilitiesUI(TAbilities))
	{
		return false;
	}
	if (GetIsValidSelectedUnitInfo())
	{
		float MaxHp, CurrentHp;
		float HealthPercentage = SetupHealthComponent(SelectedActor, MaxHp, CurrentHp);
		M_SelectedUnitInfo->SetupUnitInfoForNewUnit(PrimaryUnitType, HealthPercentage, MaxHp, CurrentHp, NomadicSubtype,
		                                            TankSubtype, SquadSubtype, BxpSubtype);
		M_SelectedUnitInfo->SetupTargetPrefAndAgroStanceForNewUnit( SelectedActor);
		M_SelectedUnitInfo->SetupUnitDescriptionForNewUnit(SelectedActor,
		                                                   PrimaryUnitType,
		                                                   NomadicSubtype,
		                                                   TankSubtype,
		                                                   SquadSubtype, BxpSubtype);
		SetupExperienceComponent(SelectedActor);
	}
	// Whether there was any non ability EAbility ID to fill in into the UI.
	return ContainsAnyValidAbility(TAbilities);
}

void UActionUIManager::UpdateHealthBar(const float NewPercentage, const float MaxHp, const float CurrentHp) const
{
	if (IsValid(M_SelectedUnitInfo))
	{
		M_SelectedUnitInfo->UpdateHealthBar(NewPercentage, MaxHp, CurrentHp);
	}
}

void UActionUIManager::UpdateExperienceBar(
	const float ExperiencePercentage,
	const int32 CumulativeExp,
	const int32 ExpNeededForNextLevel,
	const int32 CurrentLevel, const int32 MaxLevel,
	const EVeterancyIconSet VeterancyIconSet) const
{
	if (IsValid(M_SelectedUnitInfo))
	{
		M_SelectedUnitInfo->UpdateExperienceBar(ExperiencePercentage, CumulativeExp, ExpNeededForNextLevel,
		                                        CurrentLevel, MaxLevel, VeterancyIconSet);
	}
}

ACPPController* UActionUIManager::GetPlayerController() const
{
	if (M_PlayerController.IsValid())
	{
		return M_PlayerController.Get();
	}
	return nullptr;
		
}

bool UActionUIManager::GetIsValidSelectedUnitInfo() const
{
	if (not IsValid(M_SelectedUnitInfo))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "M_SelectedUnitInfo", "GetIsValidSelectedUnitInfo");
		return false;
	}
	return true;
}

bool UActionUIManager::GetIsValidMainGameUI() const
{
	if (not IsValid(M_MainGameUI))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "M_MainGameUI", "GetIsValidMainGameUI");
		return false;
	}
	return true;
}

bool UActionUIManager::GetIsValidWeaponDescription() const
{
	if (not IsValid(M_WeaponDescription))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "M_WeaponDescription", "GetIsValidWeaponDescription");
		return false;
	}
	return true;
}

bool UActionUIManager::GetIsValidLastSelectedActor() const
{
	if (M_LastSelectedActor.IsValid())
	{
		return true;
	}
	return false;
}

bool UActionUIManager::GetIsValidPlayerController() const
{
	if (M_PlayerController.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, "M_PlayerController", "GetIsValidPlayerController");
	return false;
}

bool UActionUIManager::GetIsValidBehaviourContainer() const
{
	if (not IsValid(BehaviourContainer))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "BehaviourContainer", "GetIsValidBehaviourContainer");
		return false;
	}
	return true;
}

bool UActionUIManager::GetIsValidBehaviourDescription() const
{
	if (not IsValid(BehaviourDescription))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "BehaviourDescription", "GetIsValidBehaviourDescription");
		return false;
	}
	return true;
}

void UActionUIManager::SetBehaviourDescriptionVisibility(const bool bVisible) const
{
	if (not GetIsValidBehaviourDescription())
	{
		return;
	}
	if (bVisible)
	{
		BehaviourDescription->SetVisibility(ESlateVisibility::Visible);
	}
	else
	{
		BehaviourDescription->SetVisibility(ESlateVisibility::Hidden);
	}
}

bool UActionUIManager::PropagateWeaponDataToUI(TArray<UWeaponState*> WeaponStates, UBombComponent* BombComponent)
{
	bool bInitializeBombDescription = IsValid(BombComponent);
	int32 ItemsPopulated = 0;
	int32 WeaponStateIndex = 0;
	const int32 TotalWeaponsToDisplay = FMath::Min(WeaponStates.Num() + (bInitializeBombDescription ? 1 : 0),
	                                               M_TWeaponItems.Num());
	for (; ItemsPopulated < TotalWeaponsToDisplay; ++ItemsPopulated)
	{
		if (ItemsPopulated == TotalWeaponsToDisplay)
		{
			break;
		}
		if (IsValid(M_TWeaponItems[ItemsPopulated]))
		{
			if (bInitializeBombDescription)
			{
				M_TWeaponItems[ItemsPopulated]->SetupWidgetForBombComponent(BombComponent);
				M_TWeaponItems[ItemsPopulated]->SetVisibility(ESlateVisibility::Visible);
				// Only one bomb component can be displayed.
				bInitializeBombDescription = false;
				continue;
			}
			UWeaponState* EachWeaponData = WeaponStates[WeaponStateIndex];
			WeaponStateIndex++;
			M_TWeaponItems[ItemsPopulated]->SetupWidgetForWeapon(EachWeaponData);
			M_TWeaponItems[ItemsPopulated]->SetVisibility(ESlateVisibility::Visible);
		}
	}
	for (int32 WeaponItemIndex = ItemsPopulated; WeaponItemIndex < M_TWeaponItems.Num(); ++WeaponItemIndex)
	{
		if (not IsValid(M_TWeaponItems[WeaponItemIndex]))
		{
			continue;
		}

		M_TWeaponItems[WeaponItemIndex]->SetVisibility(ESlateVisibility::Hidden);
	}
	return ItemsPopulated > 0;
}

bool UActionUIManager::ContainsAnyValidAbility(const TArray<FUnitAbilityEntry>& TAbilities) const
{
	for (const FUnitAbilityEntry& AbilityEntry : TAbilities)
	{
		if (AbilityEntry.AbilityId != EAbilityID::IdNoAbility)
		{
			return true;
		}
	}
	return false;
}

float UActionUIManager::SetupHealthComponent(const AActor* PrimarySelectedActor, float& OutMaxHp, float& OutCurrentHp)
{
	if (IsValid(M_SelectedHealthComponent))
	{
		M_SelectedHealthComponent->SetHealthBarSelected(false, nullptr);
	}
	if (IsValid(PrimarySelectedActor))
	{
		UHealthComponent* HealthComponent = PrimarySelectedActor->FindComponentByClass<UHealthComponent>();
		if (IsValid(HealthComponent))
		{
			M_SelectedHealthComponent = HealthComponent;
			M_SelectedHealthComponent->SetHealthBarSelected(true, this);
			OutMaxHp = HealthComponent->GetMaxHealth();
			OutCurrentHp = HealthComponent->GetCurrentHealth();
			return HealthComponent->GetHealthPercentage();
		}
		return float();
	}
	return float();
}

void UActionUIManager::SetupExperienceComponent(const AActor* PrimarySelectedActor)
{
	// Reset previous registration.
	if (IsValid(M_SelectedExperienceComponent))
	{
		M_SelectedExperienceComponent->SetExperienceBarSelected(false, nullptr);
		M_SelectedExperienceComponent = nullptr;
	}

	if (IsValid(PrimarySelectedActor))
	{
		URTSExperienceComp* ExperienceComponent = PrimarySelectedActor->FindComponentByClass<URTSExperienceComp>();
		if (IsValid(ExperienceComponent))
		{
			M_SelectedExperienceComponent = ExperienceComponent;
			M_SelectedExperienceComponent->SetExperienceBarSelected(true, this);
			// Immediately update the experience UI.
			M_SelectedExperienceComponent->UpdateExperienceUI();
		}
	}
}


void UActionUIManager::SetAmmoPickerVisiblity(const bool bVisible) const
{
	if (IsValid(M_AmmoPicker))
	{
		M_AmmoPicker->SetAmmoPickerVisibility(bVisible);
		if (GetIsValidBehaviourContainer())
		{
			BehaviourContainer->OnAmmoPickerVisiblityChange(bVisible);
		}
		return;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, "M_AmmoPicker", "SetAmmoPickerVisiblity");
}


TArray<UWeaponState*> UActionUIManager::GetWeaponsOfSquad(ASquadController* SquadController) const
{
	TArray<UWeaponState*> Weapons;
	if (IsValid(SquadController))
	{
		return SquadController->GetWeaponsOfSquad();
	}
	return Weapons;
}

bool UActionUIManager::UpdateAbilitiesUI(const TArray<FUnitAbilityEntry>& InAbilitiesOfPrimary)
{
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	const bool bInspecting = bMatch && GetIsValidPlayerController() && M_PlayerController->IsInspectingAlly();
	int32 ElmInit = 0;
	for (const FUnitAbilityEntry& AbilityEntry : InAbilitiesOfPrimary)
	{
		if (not GetIndexInAbilityItemRange(ElmInit) || not IsValid(M_TActionUI_Items[ElmInit]))
		{
			RTSFunctionLibrary::ReportError(
				"Index out of bounds: more abilities than action UI items?"
				"\n at function UActionUIManager::SetupActionUIForSelectedActor");
			return false;
		}
		// Update item with ability.
		UW_ItemActionUI* const Item = M_TActionUI_Items[ElmInit];
		Item->UpdateItemActionUI(AbilityEntry.AbilityId, AbilityEntry.CustomType,
			AbilityEntry.CooldownRemaining, AbilityEntry.CooldownDuration);
		if (bMatch)
		{
			Item->SetIsEnabled(not bInspecting);
		}
		++ElmInit;
	}
	return true;
}

void UActionUIManager::RegisterPrimarySelected(AActor* NewPrimarySelected)
{
	ICommands* NewCommands = Cast<ICommands>(NewPrimarySelected);

	ICommands* OldCommands = M_PrimarySelectedICommands.IsValid() ? M_PrimarySelectedICommands.Get() : nullptr;

	if (OldCommands == NewCommands)
	{
		return;
	}

	if (OldCommands)
	{
		OldCommands->SetPrimarySelected(nullptr);
		M_PrimarySelectedICommands.Reset();
	}

	if (NewCommands)
	{
		M_PrimarySelectedICommands = NewCommands;
		NewCommands->SetPrimarySelected(this);
	}
}


bool UActionUIManager::GetIsCurrentPrimarySelectedValid() const
{
	return M_PrimarySelectedICommands.IsValid();
}

void UActionUIManager::InitBehaviourUI(UMainGameUI* MainGameUI, ACPPController* PlayerController,
                                       const FInit_BehaviourUI& BehaviourUIWidgets)
{
	if (not IsValid(MainGameUI))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this,
		                                                  "MainGameUI", "UActionUIManager::InitBehaviourUI");
		return;
	}

	M_MainGameUI = MainGameUI;
	M_PlayerController = PlayerController;

	BehaviourContainer = BehaviourUIWidgets.BehaviourContainer;
	BehaviourDescription = BehaviourUIWidgets.BehaviourDescription;

	if (not GetIsValidBehaviourContainer() || not GetIsValidBehaviourDescription())
	{
		return;
	}

	BehaviourContainer->InitBehaviourContainer(BehaviourDescription, this);
	BehaviourContainer->OnAmmoPickerVisiblityChange(false);
	BehaviourContainer->SetVisibility(ESlateVisibility::Collapsed);
	SetBehaviourDescriptionVisibility(false);
}

void UActionUIManager::OnWeaponHoverHandleRangeRadius(const bool bIsHover, const float WeaponHoveredRange, const float TurretYawLimit)
{
	if (not bIsHover)
	{
		if (WeaponRangeRadiusActorIndex >= 0)
		{
			HideWeaponRangeRadius();
		}
		return;
	}
	if (WeaponHoveredRange <= 100)
	{
		RTSFunctionLibrary::PrintString("Weapon range too short to display hover range!");
		return;
	}

	AActor* const RangeOwner = GetWeaponRangeOwner();
	if (not RangeOwner && not GetIsCurrentPrimarySelectedValid())
	{
		return;
	}
	if (not IsValid(RangeOwner))
	{
		RTSFunctionLibrary::ReportError(
			"ActionUiManager::OnWeaponHoverHandleRangeRadius: Primary selected unit has no valid owning actor!"
			"\n Eventhough the interface pointer is valid! forgot to implement the get actor function on ICommands for this unit?");
		return;
	}

	if (WeaponRangeRadiusActorIndex >= 0)
	{
		HideWeaponRangeRadius();
	}
	CreateWeaponRangeRadius(RangeOwner, WeaponHoveredRange, TurretYawLimit);
}

AActor* UActionUIManager::GetWeaponRangeOwner() const
{
	AActor* Owner = GetIsCurrentPrimarySelectedValid() ? M_PrimarySelectedICommands->GetOwnerActor() : nullptr;
	if (FRTSPlayers::HasMatchRoles() && GetIsValidPlayerController() && M_PlayerController->IsInspectingAlly())
	{
		Owner = M_LastSelectedActor.Get();
	}
	const ASquadController* const Squad = Cast<ASquadController>(Owner);
	if (not IsValid(Squad) || not FRTSNetRole::GetIsConnectedClient(*Squad))
	{
		return Owner;
	}
	// The host does not send where a squad controller is, only where its soldiers are.
	for (ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		if (IsValid(Soldier))
		{
			return Soldier;
		}
	}
	return Owner;
}


void UActionUIManager::CreateWeaponRangeRadius(AActor* OwnerActor, const float WeaponHoveredRange, const float TurretYawLimit)
{
	if (not IsValid(OwnerActor))
	{
		return;
	}
	const bool bUseTeamWeaponArcRadius = TurretYawLimit > 0.0f;
	const ERTSRadiusType RadiusType = bUseTeamWeaponArcRadius
		? ERTSRadiusType::FullCircle_TeamWeaponArc
		: ERTSRadiusType::FUllCircle_Weaponrange;

	WeaponRangeRadiusActorIndex = URTSBlueprintFunctionLibrary::CreateRTSRadius(
		OwnerActor,
		OwnerActor->GetActorLocation(),
		WeaponHoveredRange, RadiusType);
	if (WeaponRangeRadiusActorIndex < 0)
	{
		RTSFunctionLibrary::ReportError(
			"ActionUiManager::CreateWeaponRangeRadius: Failed to create radius actor!");
		return;
	}

	if (bUseTeamWeaponArcRadius)
	{
		URTSBlueprintFunctionLibrary::UpdateRTSRadiusArc(OwnerActor, WeaponRangeRadiusActorIndex, TurretYawLimit);
	}
	const FVector RadiusOffset = FVector(0.f, 0.f, 25.f);
	URTSBlueprintFunctionLibrary::AttachRTSRadiusToActorYawOnly(OwnerActor,
	                                                            WeaponRangeRadiusActorIndex,
	                                                            OwnerActor, RadiusOffset);
}


void UActionUIManager::HideWeaponRangeRadius()
{
	// Not through the primary unit: it can be destroyed while its radius is shown, and the radius must still be hidden then.
	URTSBlueprintFunctionLibrary::HideRTSRadiusById(M_MainGameUI.Get(),
	                                                WeaponRangeRadiusActorIndex);
	WeaponRangeRadiusActorIndex = -1;
}

void UActionUIManager::RefreshBehaviourUIForComponent(UBehaviourComp* BehaviourComponent)
{
	if (BehaviourComponent == nullptr)
	{
		return;
	}

	SetupBehaviourUIForSelectedActor(BehaviourComponent->GetOwner());
}

void UActionUIManager::SetupBehaviourUIForSelectedActor(AActor* SelectedActor)
{
	UBehaviourComp* PreviousBehaviourComponent = M_SelectedBehaviourComponent.Get();
	if (IsValid(PreviousBehaviourComponent))
	{
		PreviousBehaviourComponent->RegisterActionUIManager(nullptr);
		M_SelectedBehaviourComponent.Reset();
	}

	if (not GetIsValidBehaviourContainer())
	{
		return;
	}

	UBehaviourComp* BehaviourComponent = nullptr;
	if (IsValid(SelectedActor))
	{
		BehaviourComponent = SelectedActor->FindComponentByClass<UBehaviourComp>();
	}

	if (BehaviourComponent == nullptr)
	{
		BehaviourContainer->SetupBehaviourContainerForSelectedUnit(nullptr);
		return;
	}

	M_SelectedBehaviourComponent = BehaviourComponent;
	BehaviourComponent->RegisterActionUIManager(this);
	BehaviourContainer->SetupBehaviourContainerForSelectedUnit(BehaviourComponent);
}
