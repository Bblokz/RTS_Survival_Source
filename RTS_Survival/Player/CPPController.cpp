// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityInput.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePlayerInput.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergePair.h"
#endif
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/FOWSystem/FowManager/RTSLocalFog.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Player/Formation/FormationDragLineLayout.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Game/Net/Start/RTSPlayerPause.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/GlobalAbilitySystem/Tests/AllGlobalAbilities/AllGlobalAbilitiesUnlock.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailBaseControls.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerHQComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/RepairBay/ShieldRailHQBayOrders.h"
#include "RTS_Survival/Player/ConstructionPreview/TrenchModificationPlacement/TrenchModificationPlacementComponent.h"
#include "RTS_Survival/Player/SquadMovePreview/SquadMovePreviewComponent.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/Formation/FormationMovePreview/FormationMovePreviewComponent.h"
#include "RTS_Survival/Player/HoverCommandIcon/HoverCommandIconComponent.h"
#include "RTS_Survival/Player/ActionCursorIndicator/ActionCursorIndicatorComponent.h"
#include "RTS_Survival/Player/SellMode/SellModeComponent.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Player/Abilities.h"
#include "InputAction.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedInputSubsystemInterface.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/CommandTypeDecoder/PlayerCommandTypeDecoder.h"
#include "RTS_Survival/Player/ConstructionPreview/NomadicPreviewAttachments/FNomadicPreviewAttachments.h"
#include "RTS_Survival/Player/HUD/CPPHUD.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerAimAbilitiy/PlayerAimAbility.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachedWeaponAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/PlayerBuildRadiusManager.h"
#include "RTS_Survival/Player/PlayerControlGroupManager/PlayerControlGroupManager.h"
#include "RTS_Survival/Player/PlayerQuickSelect/PlayerQuickSelectComponent.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerOutlineComponent/PlayerOutlineComponent.h"
#include "RTS_Survival/Player/PlayerOutlineComponent/RTSOutlineRules/RTSOutlineRules.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/PlayerUnitVariantManager/PlayerUnitVariantManager.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Player/RTSCheatManager/RTSCheatManager.h"
#include "RTS_Survival/Game/Net/Smoke/PlayCheck/RTSSelectionPlayCheckSubsystem.h"
#include "RTS_Survival/Player/RTSPrimaryClickContext/RTSPrimaryClickContext.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Environment/Birds/CrowRoost.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "RTS_Survival/Game/GameState/BxpDataHelpers/BxpConstructionRulesHelpers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/CaptureMechanic/CaptureMechanicHelpers.h"
#include "RTS_Survival/CaptureMechanic/CaptureInterface/CaptureInterface.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/GameUpdateComponent/RTSGameSettingsHandler.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/GameUI/BottomCenterUI/BuildingUI_ItemPanel/W_BuildingUI_ItemPanel.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/GameUI/MouseHovering/UW_HoveringActor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/CommanderSettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityCostState.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/GlobalAbilitySystem/UI/GlobalAbilityPanel/W_GlobalAbilityPanel.h"
#include "RTS_Survival/LandscapeDeformSystem/LandscapeDeformManager/LandscapeDeformManager.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpCharacterObjectsMaster.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionCinematicTakeOverSession.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Interfaces/SelectionProxyOwner.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Procedural/LandscapeDivider/RTSLandscapeDivider.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/SurvivalMode/Director/SurvivalModeDirector.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldOwner/ShieldOwner.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Resources/Harvester/HarvesterScavenge/HarvesterScavengeComponent.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Player/HoverCommandIcon/HoverCommandPrediction.h"
#include "RTS_Survival/RTSComponents/RadiusComp/RadiusComp.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairHelpers/RepairHelpers.h"
#include "RTS_Survival/StartLocation/PlayerStartLocationMngr/PlayerStartLocationManager.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/SteamCapture/RTSSteamCaptureSubsystem.h"
#include "RTS_Survival/TrailerCapture/TrailerComponent.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/ERTSRadiusType.h"
#include "RTS_Survival/Subsystems/HotkeyProviderSubsystem/RTSHotkeyProviderSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTSInputModeDefaults.h"
#include "RTS_Survival/Utils/Navigator/RTSNavigator.h"
#include "RTS_Survival/Utils/RTSDebugBreak/RTSDebugBreak.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/BombComponent/BombComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Player/HealthBarCursorPick/HealthBarCursorPick.h"
#include "RTS_Survival/Player/SelectionHelpers/PlayerSelectionHelpers.h"
#include "RTS_Survival/Player/StartGameProfileManager/PlayerProfileLoader.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/InsufficientResourceText/InsufficientResourceText.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace CPPControllerFilePrivate
{
	void ShowDropOffFullText(const ANomadicVehicle& Building)
	{
		constexpr float TextRise = 75.f;
		constexpr float VisibleSeconds = 1.5f;
		constexpr float FadeSeconds = 1.f;
		constexpr float NoWrap = 0.f;
		const UStaticMeshComponent* Mesh = Building.GetAttachToMeshComponent();
		const FVector Roof = IsValid(Mesh)
			? Mesh->Bounds.Origin + FVector::UpVector * Mesh->Bounds.BoxExtent.Z
			: Building.GetActorLocation();
		FRTSVerticalAnimTextSettings Settings;
		Settings.DeltaZ = TextRise;
		Settings.VisibleDuration = VisibleSeconds;
		Settings.FadeOutDuration = FadeSeconds;
		const FString Message = FRTSRichTextConverter::MakeRTSRich(
			TEXT("Drop-Off Capacity Already Full!"), ERTSRichText::Text_Bad14);
		URTSBlueprintFunctionLibrary::RTSSpawnVerticalAnimatedTextAtLocation(
			&Building, Message, Roof, false, NoWrap, ETextJustify::Center, Settings);
	}

	bool TryGetAttackWaveTrainingOption(const FAttackWaveElement& WaveElement, FTrainingOption& OutTrainingOption)
	{
		if (WaveElement.UnitOptions.IsEmpty())
		{
			RTSFunctionLibrary::ReportError(
				"Attack wave element has no unit options in SpawnReinforcementAttackWave.");
			return false;
		}
		const int32 OptionIndex = FMath::RandRange(0, WaveElement.UnitOptions.Num() - 1);
		if (not WaveElement.UnitOptions.IsValidIndex(OptionIndex))
		{
			RTSFunctionLibrary::ReportError(
				"Invalid attack wave option index in SpawnReinforcementAttackWave.");
			return false;
		}
		OutTrainingOption = WaveElement.UnitOptions[OptionIndex];
		return true;
	}
	FVector GetFormationMoveLocation(
		const FVector& CenterFormationLocation,
		const float FormationRadius,
		const int32 UnitId)
	{
		const int32 EvenDivisor = 2;
		const int32 FourDivisor = 4;
		const int32 ThreeDivisor = 3;
		FVector FormationLocation = CenterFormationLocation;
		if (UnitId == 0)
		{
			return FormationLocation;
		}
		if (UnitId % EvenDivisor == 0)
		{
			const bool bIsFourMod = UnitId % FourDivisor == 0;
			FormationLocation.X += bIsFourMod ? FormationRadius : -FormationRadius;
			return FormationLocation;
		}
		const bool bIsThreeMod = UnitId % ThreeDivisor == 0;
		FormationLocation.Y += bIsThreeMod ? FormationRadius : -FormationRadius;
		return FormationLocation;
	}
	void HandleReinforcementSpawned(
		const TWeakObjectPtr<ACPPController>& WeakThis,
		const FVector& CenterFormationLocation,
		const float ProjectionExtentScale,
		AActor* SpawnedActor,
		const int32 UnitId)
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		if (not IsValid(SpawnedActor))
		{
			return;
		}
		URTSComponent* RTSComponent = SpawnedActor->FindComponentByClass<URTSComponent>();
		if (not IsValid(RTSComponent))
		{
			return;
		}
		const float FormationRadius = RTSComponent->GetFormationUnitInnerRadius();
		const FVector FormationLocation = GetFormationMoveLocation(
			CenterFormationLocation,
			FormationRadius,
			UnitId);
		bool bOutWasSuccessful = false;
		const FVector ProjectedLocation = RTSFunctionLibrary::GetLocationProjected(
			WeakThis.Get(),
			FormationLocation,
			true,
			bOutWasSuccessful,
			ProjectionExtentScale);
		if (ICommands* Commands = Cast<ICommands>(SpawnedActor))
		{
			Commands->MoveToLocation(ProjectedLocation, true, FRotator::ZeroRotator);
		}
	}
}
#include "RTS_Survival/Game/Net/Orders/RTSOrderInput.inl"
class RTS_SURVIVAL_API AStaticPreviewMesh;
/**
 * 
 */
ACPPController::ACPPController()
	: CameraRef(nullptr)
	  , SpringarmRef(nullptr)
	  , CPPConstructionPreviewRef(nullptr)
	  , HUDRef(nullptr)
	  , CPPGameStateRef(nullptr)
	  , EmptyTransfrom(FTransform::Identity)
	  , ConstructionRotationRate(0.f)
	  , IsExtendingGameUI(false)
	  , DeltaSeconds(0.f)
	  , TimeHoldLeftMarquee(0.f)
	  , bIsHoldingShift(false)
	  , bIsHoldingControl(false)
	  , bM_IsInTechTree(false)
	  , bM_IsInArchive(false)
	  , M_PrimaryClickContext()
	  , bM_IsActionButtonActive(false)
	  , M_ActiveAbility(EAbilityID::IdNoAbility)
	  , M_ActiveGrenadeAbilityType(EGrenadeAbilityType::DefaultGerBundleGrenade)
	  , M_NomadicVehicleSelectedForBuilding(nullptr)
	  , M_GameUIController(nullptr)
	  , M_FormationController(nullptr)
	  , M_IsBuildingPreviewModeActive(EPlayerBuildingPreviewMode::BuildingPreviewModeOFF)
	  , M_MainGameUI(nullptr)
	  , M_RTSNavigator(nullptr)
	  , M_RTSAsyncSpawner(nullptr)
	  , M_PlayerResourceManager(nullptr)
	  , M_PlayerAudioController(nullptr)
	  , M_PlayerTechManager(nullptr)
	  , M_PlayerUnitVariantManager(nullptr)
	  , M_PlayerProfileLoader(nullptr)
	  , M_PlayerCameraController(nullptr)
	  , M_CameraPanSpeedMultiplier(RTSGameUserSettingsRanges::DefaultCameraPanSpeedMultiplier)
	  , M_CommandTypeDecoder(nullptr)
	  , M_PlayerBuildRadiusManager(nullptr)
	  , M_PlayerControlGroupManager(nullptr)
	  , M_PlayerStartLocationManager(nullptr)
	  , M_PlayerHQ(nullptr)
	  , M_FowManager(nullptr)
	  , M_HoveringActorWidgetClass(nullptr)
	  , M_HoveringActorWidget(nullptr)
	  , M_LastFrameMousePosition(FVector2D::ZeroVector)
	  , M_TimeWithoutMouseMovement(0.f)
	  , LastHoveredActor(nullptr)
	  , M_CurrentHoveredActor(nullptr)
	  , M_PlayerProfileLoadingStatus()
	  , M_RTSGameSettingsHandler(nullptr)
	  , M_PauseGameState()
{
	M_PrimaryClickContext = ERTSPrimaryClickContext::RegularPrimaryClick;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bShouldPerformFullTickWhenPaused = true;
	// Is actor component.
	M_PlayerResourceManager = CreateDefaultSubobject<UPlayerResourceManager>(TEXT("PlayerResourceManager"));
	M_PlayerCameraController = CreateDefaultSubobject<UPlayerCameraController>(TEXT("PlayerCameraController"));
	M_CommandTypeDecoder = CreateDefaultSubobject<UPlayerCommandTypeDecoder>(TEXT("PlayerCommandTypeDecoder"));
	M_PlayerBuildRadiusManager = CreateDefaultSubobject<UPlayerBuildRadiusManager>(TEXT("PlayerBuildRadiusManager"));
	M_PlayerControlGroupManager = CreateDefaultSubobject<UPlayerControlGroupManager>(TEXT("PlayerControlGroupManager"));
	M_PlayerQuickSelectComponent = CreateDefaultSubobject<UPlayerQuickSelectComponent>(TEXT("PlayerQuickSelectComponent"));
	M_PlayerTechManager = CreateDefaultSubobject<UPlayerTechManager>(TEXT("PlayerTechManager"));
	M_PlayerUnitVariantManager = CreateDefaultSubobject<UPlayerUnitVariantManager>(TEXT("PlayerUnitVariantManager"));
	M_FormationController = CreateDefaultSubobject<UFormationController>(TEXT("FormationController"));
	M_SquadMovePreview = CreateDefaultSubobject<USquadMovePreviewComponent>(TEXT("SquadMovePreview"));
	M_FieldTrenchPlacement = CreateDefaultSubobject<UFieldTrenchPlacementComponent>(TEXT("FieldTrenchPlacement"));
	M_BarbedWirePlacement = CreateDefaultSubobject<UBarbedWirePlacementComponent>(TEXT("BarbedWirePlacement"));
	M_ShieldRailPlacement = CreateDefaultSubobject<UShieldRailPlacementComponent>(TEXT("ShieldRailPlacement"));
	M_ShieldRailControls = CreateDefaultSubobject<UShieldRailBaseControls>(TEXT("ShieldRailControls"));
	M_TrenchModificationPlacement = CreateDefaultSubobject<UTrenchModificationPlacementComponent>(
		TEXT("TrenchModificationPlacement"));
	M_FormationMovePreview = CreateDefaultSubobject<UFormationMovePreviewComponent>(TEXT("FormationMovePreview"));
	M_HoverCommandIcon = CreateDefaultSubobject<UHoverCommandIconComponent>(TEXT("HoverCommandIcon"));
	M_ActionCursorIndicator = CreateDefaultSubobject<UActionCursorIndicatorComponent>(TEXT("ActionCursorIndicator"));
	M_SellModeComponent = CreateDefaultSubobject<USellModeComponent>(TEXT("SellModeComponent"));
	M_PlayerProfileLoader = CreateDefaultSubobject<UPlayerProfileLoader>(TEXT("PlayerProfileLoader"));
	M_PlayerAudioController = CreateDefaultSubobject<UPlayerAudioController>(TEXT("PlayerAudioController"));
	M_PlayerPortraitManager = CreateDefaultSubobject<UPlayerPortraitManager>(TEXT("PlayerPortraitManager"));
	M_PlayerOutlineComponent = CreateDefaultSubobject<UPlayerOutlineComponent>(TEXT("PlayerOutlineComponent"));
	M_TrailerComponent = CreateDefaultSubobject<UTrailerComponent>(TEXT("TrailerComponent"));
	M_PlayerGlobabilitiesManager = CreateDefaultSubobject<
		UGlobalAbilitiesManager>(TEXT("PlayerGlobalAbilitiesManager"));
	CheatClass = URTSCheatManager::StaticClass();
	TSelectedActorsMasters.Empty();
	TSelectedPawnMasters.Empty();
	TSelectedSquadControllers.Empty();
	M_PlayerStartLocationManager = CreateDefaultSubobject<UPlayerStartLocationManager>(
		TEXT("PlayerStartLocationManager"));
	M_PlayerStartLocationManager->SetPlayerController(this);
	OnMainMenuCallbacks.SetPlayerController(this);
} //Constructor
void ACPPController::InitPortrait(UW_Portrait* PortraitWidget) const
{
	if (not GetIsValidPlayerPortraitManager())
	{
		return;
	}
	M_PlayerPortraitManager->InitPortraitManager(PortraitWidget, GetPlayerAudioController());
}

void ACPPController::InitBuildingUI_ItemPanel(UW_BuildingUI_ItemPanel* Panel)
{
	M_BuildingUI_ItemPanel = Panel;
	(void)EnsureIsValidBuildingUI_ItemPanel();
}

UGlobalAbilitiesManager* ACPPController::GetGlobalAbilitiesManager() const
{
	return M_PlayerGlobabilitiesManager;
}

AActor* ACPPController::GetPrimarySelectedUnit() const
{
	if (not GetIsValidGameUIController())
	{
		return nullptr;
	}
	return M_GameUIController->GetPrimarySelectedUnit();
}

void ACPPController::PropagateAggroToAllUnits(const ERTSAggroBehaviour NewStance)
{
	EnsureSelectionsAreRTSValid();
	PlayerUnitOrderHelpers::FPlayerUnitSetting AggroStanceSetting(*this, ERTSPlayerCommandType::SetAggroStance);
	AggroStanceSetting.Command.CustomType = static_cast<int32>(NewStance);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		AggroStanceSetting.SubmitTo(EachSquad);
	}
	for (auto EachSelectedPawn : TSelectedPawnMasters)
	{
		AggroStanceSetting.SubmitTo(EachSelectedPawn);
	}
	for (auto EachSelectedActors : TSelectedActorsMasters)
	{
		AggroStanceSetting.SubmitTo(EachSelectedActors);
	}
}

void ACPPController::PropagateTargetPreferenceToAllUnits(const ETargetPreference TargetPreference)
{
	EnsureSelectionsAreRTSValid();
	PlayerUnitOrderHelpers::FPlayerUnitSetting TargetPreferenceSetting(
		*this, ERTSPlayerCommandType::SetTargetPreference);
	TargetPreferenceSetting.Command.CustomType = static_cast<int32>(TargetPreference);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		TargetPreferenceSetting.SubmitTo(EachSquad);
	}
	for (auto EachSelectedPawn : TSelectedPawnMasters)
	{
		TargetPreferenceSetting.SubmitTo(EachSelectedPawn);
	}
	for (auto EachSelectedActors : TSelectedActorsMasters)
	{
		TargetPreferenceSetting.SubmitTo(EachSelectedActors);
	}
}
void ACPPController::OnGlobaAbilityActivated(const FGlobalAbilityAimSettings& AimSettings,
                                             const FGlobalAbilitySoundSettings& SoundSettings,
                                             UGlobalAbility* AbilityActivated)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not IsValid(AbilityActivated))
	{
		return;
	}
	if (GetIsValidPlayerAudioController())
	{
		if (IsValid(SoundSettings.AnnouncerSoundOnActivate))
		{
			GetPlayerAudioController()->PlayCustomAnnouncerVoiceLine(SoundSettings.AnnouncerSoundOnActivate, false);
		}
		if (IsValid(SoundSettings.Sound2DOnActivate))
		{
			GetPlayerAudioController()->PlayCustomOneShot2DSound(SoundSettings.Sound2DOnActivate);
		}
	}
	M_ActiveGlobalAbility = AbilityActivated;
	if (not GetIsValidPlayerAimAbilityActor())
	{
		return;
	}
	if (AimSettings.AreaAim.Shape == EGlobalAbilityAimShape::Reticle)
	{
		M_PlayerAimAbility->ShowGlobalAbilityRadius(AimSettings.AimRadius, AimSettings.AimType);
		return;
	}
	M_PlayerAimAbility->ShowGlobalAbilityArea(AimSettings, AbilityActivated);
}

namespace GlobalAbilityClickStatics
{
	// Reach of the navmesh search around a click: a strike may be aimed at a cliff or roof next to walkable ground.
	const FVector PlayableGroundNavExtent(500.f, 500.f, 2000.f);

	/**
	 * @brief Near the map edge the cursor can hit backdrop geometry past the playable area. Dropped units would spawn
	 * where there is no ground and fall out of the world, and a strike there hits nothing. Playable ground has the
	 * landscape below it or navmesh close by (some maps build parts of their ground from meshes, not landscape).
	 */
	bool GetIsPlayableGround(const UObject* WorldContextObject, const FVector& Location)
	{
		FVector Ground;
		if (GlobalAbilityHelpers::TryFindGroundLocation(WorldContextObject, Location, Ground))
		{
			return true;
		}
		bool bWasProjected = false;
		URTSBlueprintFunctionLibrary::RTSProjectLocationToNavigation(WorldContextObject, Location,
		                                                            PlayableGroundNavExtent, bWasProjected);
		return bWasProjected;
	}
}

bool ACPPController::TryHandleActiveGlobalAbilityPrimaryClick(const FVector& ClickedLocation)
{
	if (not M_ActiveGlobalAbility.IsValid())
	{
		return false;
	}
	// A click past the playable area is ignored; the ability stays armed for a click on the map.
	if (not GlobalAbilityClickStatics::GetIsPlayableGround(this, ClickedLocation))
	{
		return true;
	}
	const bool bHasAimActor = GetIsValidPlayerAimAbilityActor();
	if (bHasAimActor && M_PlayerAimAbility->TryAnchorStrip(ClickedLocation))
	{
		return true;
	}
	FVector StripStart = FVector::ZeroVector;
	FVector StripEnd = FVector::ZeroVector;
	const bool bIsStrip = bHasAimActor && M_PlayerAimAbility->GetStripLine(ClickedLocation, StripStart, StripEnd);
	// A strip shorter than its minimum is lengthened past the click, which can leave the landscape.
	if (bIsStrip && not GlobalAbilityClickStatics::GetIsPlayableGround(this, StripEnd))
	{
		return true;
	}

	UGlobalAbility* ActiveGlobalAbility = M_ActiveGlobalAbility.Get();
	M_ActiveGlobalAbility.Reset();
	if (bHasAimActor)
	{
		M_PlayerAimAbility->HideRadius();
	}
	FRTSPlayerCommand AbilityCommand;
	AbilityCommand.Type = ERTSPlayerCommandType::ExecuteGlobalAbility;
	AbilityCommand.SubObject.Owner.Actor = this;
	AbilityCommand.SubObject.LocalObjectPointer = ActiveGlobalAbility;
	if (FRTSPlayers::HasMatchRoles() && IsValid(ActiveGlobalAbility))
	{
		ActiveGlobalAbility->CancelAbilityActivation();
	}
	FRTSPlayerCommandResult AbilityResult;
	if (bIsStrip)
	{
		AbilityCommand.SetFlag(RTSPlayerCommandFlags::AbilityLine, true);
		AbilityCommand.Location = StripStart;
		AbilityCommand.SecondLocation = StripEnd;
		FRTSPlayerCommandRouter::Submit(*this, AbilityCommand, AbilityResult);
		return true;
	}
	AbilityCommand.Location = ClickedLocation;
	FRTSPlayerCommandRouter::Submit(*this, AbilityCommand, AbilityResult);
	return true;
}

bool ACPPController::TryCancelActiveGlobalAbility()
{
	if (not M_ActiveGlobalAbility.IsValid())
	{
		return false;
	}
	M_ActiveGlobalAbility.Get()->CancelAbilityActivation();
	M_ActiveGlobalAbility.Reset();
	if (GetIsValidPlayerAimAbilityActor())
	{
		M_PlayerAimAbility->HideRadius();
	}
	return true;
}

void ACPPController::RequestShellTypeChangeForSelection(
	const EWeaponName WeaponName,
	const EWeaponShellType NewShellType)
{
	if (IsInspectingAlly())
	{
		return;
	}
	EnsureSelectionsAreRTSValid();

	const TArray<AActor*> SelectedActors = GetSelectedActorsForShellTypePropagation();
	for (AActor* SelectedActor : SelectedActors)
	{
		ApplyShellTypeChangeToSelectedActorWeapons(SelectedActor, WeaponName, NewShellType);
	}
}

TArray<AActor*> ACPPController::GetSelectedActorsForShellTypePropagation() const
{
	TArray<AActor*> SelectedActors;
	SelectedActors.Reserve(
		TSelectedPawnMasters.Num() + TSelectedSquadControllers.Num() + TSelectedActorsMasters.Num() + 1);

	if (GetIsValidGameUIController())
	{
		SelectedActors.AddUnique(M_GameUIController->GetPrimarySelectedUnit());
	}

	for (ASelectablePawnMaster* SelectedPawn : TSelectedPawnMasters)
	{
		SelectedActors.AddUnique(SelectedPawn);
	}

	for (ASquadController* SelectedSquad : TSelectedSquadControllers)
	{
		SelectedActors.AddUnique(SelectedSquad);
	}

	for (ASelectableActorObjectsMaster* SelectedActor : TSelectedActorsMasters)
	{
		SelectedActors.AddUnique(SelectedActor);
	}

	SelectedActors.RemoveAll([](const AActor* SelectedActor)
	{
		return not IsValid(SelectedActor);
	});
	return SelectedActors;
}

void ACPPController::ApplyShellTypeChangeToSelectedActorWeapons(
	AActor* SelectedActor,
	const EWeaponName WeaponName,
	const EWeaponShellType NewShellType) const
{
	if (not IsValid(SelectedActor))
	{
		return;
	}

	if (const ATankMaster* Tank = Cast<ATankMaster>(SelectedActor); IsValid(Tank))
	{
		ApplyShellTypeChangeToMatchingWeapons(
			FRTSWeaponHelpers::GetWeaponsMountedOnTank(Tank),
			WeaponName,
			NewShellType);
		return;
	}

	if (const AAircraftMaster* Aircraft = Cast<AAircraftMaster>(SelectedActor); IsValid(Aircraft))
	{
		UBombComponent* BombComponent = nullptr;
		ApplyShellTypeChangeToMatchingWeapons(
			FRTSWeaponHelpers::GetWeaponsMountedOnAircraft(Aircraft, BombComponent),
			WeaponName,
			NewShellType);
		return;
	}

	if (ASquadController* SquadController = Cast<ASquadController>(SelectedActor); IsValid(SquadController))
	{
		ApplyShellTypeChangeToMatchingWeapons(
			SquadController->GetWeaponsOfSquad(),
			WeaponName,
			NewShellType);
		return;
	}

	if (const ABuildingExpansion* BuildingExpansion = Cast<ABuildingExpansion>(SelectedActor);
		IsValid(BuildingExpansion))
	{
		ApplyShellTypeChangeToMatchingWeapons(
			FRTSWeaponHelpers::GetWeaponsMountedOnBxp(BuildingExpansion),
			WeaponName,
			NewShellType);
	}
}

void ACPPController::ApplyShellTypeChangeToMatchingWeapons(
	const TArray<UWeaponState*>& Weapons,
	const EWeaponName WeaponName,
	const EWeaponShellType NewShellType) const
{
	// The router takes the issuing controller as non-const; submitting changes nothing on this controller.
	ACPPController& Issuer = const_cast<ACPPController&>(*this);
	// One command is reused for every matching weapon: each weapon is submitted on its own, in the given order.
	FRTSPlayerCommand ShellTypeCommand;
	ShellTypeCommand.Type = ERTSPlayerCommandType::SetWeaponShellType;
	ShellTypeCommand.CustomType = static_cast<int32>(NewShellType);
	ShellTypeCommand.WeaponName = static_cast<uint32>(WeaponName);
	FRTSPlayerCommandResult ShellTypeResult;
	for (UWeaponState* WeaponState : Weapons)
	{
		if (not IsValid(WeaponState))
		{
			continue;
		}

		const FWeaponData& WeaponData = WeaponState->GetRawWeaponData();
		if (WeaponData.WeaponName != WeaponName)
		{
			continue;
		}

		if (not WeaponData.ShellTypes.Contains(NewShellType))
		{
			continue;
		}

		ShellTypeCommand.SubObject.Owner.Actor = WeaponState->GetTypedOuter<AActor>();
		ShellTypeCommand.SubObject.LocalObjectPointer = WeaponState;
		FRTSPlayerCommandRouter::Submit(Issuer, ShellTypeCommand, ShellTypeResult);
	}
}
void ACPPController::PauseGame(const ERTSPauseGameOptions PauseOption)
{
	if (FRTSStartGate::Matches && FRTSPlayerPause::Route(*this, PauseOption))
	{
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		// Outside a match nothing carries the request to the host, and the world only stops there.
		if (PauseOption == ERTSPauseGameOptions::FlipFlop)
		{
			RTSFunctionLibrary::DisplayNotification(
				NSLOCTEXT("CoopPause", "HostOnly", "Only the host can pause the game."));
		}
		return;
	}
	const bool bAttemptPause = PauseOption == ERTSPauseGameOptions::ForcePause || PauseOption ==
		ERTSPauseGameOptions::FlipFlop;
	if (bAttemptPause && PauseGame_GetIsPauseBlockedByCinematic())
	{
		return;
	}
	if (PauseGame_GetIsGameLocked())
	{
		return;
	}
	if (PauseGame_GetIsUnpauseBlockedByMenu(PauseOption))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	const bool PauseByFlipFlop = PauseOption == ERTSPauseGameOptions::FlipFlop && not M_PauseGameState.bM_IsGamePaused;
	if (PauseOption == ERTSPauseGameOptions::FlipFlop && not M_PauseGameState.bM_IsGamePaused)
	{
		RTSFunctionLibrary::PrintString(" FlipFLop but not paused!!");
	}
	if (PauseByFlipFlop || PauseOption == ERTSPauseGameOptions::ForcePause)
	{
		if (M_PauseGameState.bM_IsGamePaused)
		{
			return;
		}
		World->bIsCameraMoveableWhenPaused = true;
		M_PauseGameState.bM_IsGamePaused = true;
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::GamePaused, false, true);
		UGameplayStatics::SetGamePaused(World, true);
		return;
	}
	const bool UnPauseByFliFlop = PauseOption == ERTSPauseGameOptions::FlipFlop && M_PauseGameState.bM_IsGamePaused;
	if (UnPauseByFliFlop || PauseOption == ERTSPauseGameOptions::ForceUnpause)
	{
		if (not M_PauseGameState.bM_IsGamePaused)
		{
			return;
		}
		World->bIsCameraMoveableWhenPaused = false;
		M_PauseGameState.bM_IsGamePaused = false;
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::GameResumed, false, true);
		UGameplayStatics::SetGamePaused(World, false);
		return;
	}
	RTSFunctionLibrary::ReportError("Invalid pause state!");
}

void ACPPController::SetGameUIVisibility(const bool bVisible)
{
	UWorld* const World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}

	int32 ToggledCount = 0;

	for (TObjectIterator<UObject> It; It; ++It)
	{
		UObject* const Obj = *It;
		if (!IsValid(Obj)) { continue; }
		if (Obj->IsTemplate()) { continue; } // skip CDOs/archetypes
		if (Obj->GetWorld() != World) { continue; }
		if (!Obj->GetClass()->ImplementsInterface(URTSUIElement::StaticClass()))
		{
			continue;
		}

		// C++-only interface call
		if (IRTSUIElement* const UIElem = Cast<IRTSUIElement>(Obj))
		{
			UIElem->OnHideAllGameUI(not bVisible);
			++ToggledCount;
		}
	}
}

void ACPPController::PauseAndLockGame(const bool bLock)
{
	if (M_PauseGameState.bM_IsGameLocked && bLock)
	{
		RTSFunctionLibrary::ReportError("attempted to lock already locked game!"
			"\n See PauseAndLockGame in cpp controller");
		return;
	}
	if (not M_PauseGameState.bM_IsGameLocked && !bLock)
	{
		RTSFunctionLibrary::ReportError("attempted to unlock already unlocked game!"
			"\n See PauseAndLockGame in cpp controller");
		return;
	}
	ERTSPauseGameOptions PauseResult = bLock ? ERTSPauseGameOptions::ForcePause : ERTSPauseGameOptions::ForceUnpause;
	if (bLock)
	{
		// Pause first.
		PauseGame(PauseResult);
	}
	M_PauseGameState.bM_IsGameLocked = bLock;
	if (not bLock)
	{
		// Unpause after unlocking.
		PauseGame(PauseResult);
	}
	const bool bLockCamera = bLock;
	if (GetIsValidPlayerCameraController())
	{
		M_PlayerCameraController->SetIsCameraLocked(bLockCamera);
	}
}

void ACPPController::OpenEscapeMenu()
{
	EnsureEscapeMenuHelperInitialized();
	M_PlayerEscapeMenuHelper.OpenEscapeMenu(PlayerEscapeMenuSettings);
}

void ACPPController::CloseEscapeMenu()
{
	EnsureEscapeMenuHelperInitialized();
	M_PlayerEscapeMenuHelper.CloseEscapeMenu(PlayerEscapeMenuSettings);
}

void ACPPController::OpenEscapeMenuSettings()
{
	EnsureEscapeMenuHelperInitialized();
	M_PlayerEscapeMenuHelper.OpenEscapeMenuSettings(PlayerEscapeMenuSettings);
}

void ACPPController::CloseEscapeMenuSettings()
{
	EnsureEscapeMenuHelperInitialized();
	M_PlayerEscapeMenuHelper.CloseEscapeMenuSettings(PlayerEscapeMenuSettings);
}

void ACPPController::OpenEscapeMenuKeyBindings()
{
	EnsureEscapeMenuHelperInitialized();
	M_PlayerEscapeMenuHelper.OpenEscapeMenuKeyBindings(PlayerEscapeMenuSettings);
}

void ACPPController::CloseEscapeMenuKeyBindings()
{
	EnsureEscapeMenuHelperInitialized();
	M_PlayerEscapeMenuHelper.CloseEscapeMenuKeyBindings(PlayerEscapeMenuSettings);
}

UInputMappingContext* ACPPController::GetDefaultInputMappingContext() const
{
	if (not GetIsValidDefaultInputMappingContext())
	{
		return nullptr;
	}

	return M_DefaultInputMappingContext;
}

UInputMappingContext* ACPPController::GetChordedActionInputMappingContext() const
{
	if (not GetIsValidChordedActionInputMappingContext())
	{
		return nullptr;
	}

	return M_ChordedActionInputMappingContext;
}

FRTSModifierHotkey ACPPController::GetChordedHotkeyForAction(const FName& ActionName) const
{
	UInputAction* Action = FindInputActionByName(M_ChordedActionInputMappingContext, ActionName);
	if (not IsValid(Action))
	{
		return {};
	}

	const FEnhancedActionKeyMapping* Mapping = FindActionMapping(M_ChordedActionInputMappingContext, Action);
	if (Mapping == nullptr)
	{
		return {};
	}

	FRTSModifierHotkey Hotkey;
	TryGetChordedHotkeyFromMapping(*Mapping, Hotkey);
	return Hotkey;
}

FText ACPPController::GetChordedHotkeyDisplayTextForAction(const FName& ActionName) const
{
	return RTSHotkeyTypes::GetChordedHotkeyDisplayText(GetChordedHotkeyForAction(ActionName));
}

bool ACPPController::ChangeChordedKeyBinding(UInputAction* ActionToRebind, const FRTSModifierHotkey& NewHotkey)
{
	if (not GetIsValidChordedActionInputMappingContext())
	{
		return false;
	}

	if (not IsValid(ActionToRebind))
	{
		RTSFunctionLibrary::ReportError(TEXT("ChangeChordedKeyBinding received an invalid action reference."));
		return false;
	}

	if (not NewHotkey.GetIsValid())
	{
		return false;
	}

	UInputAction* ModifierAction = FindInputActionByName(
		M_ChordedActionInputMappingContext,
		RTSHotkeyTypes::GetModifierActionName(NewHotkey.Modifier));
	if (not IsValid(ModifierAction))
	{
		RTSFunctionLibrary::ReportError(TEXT("ChangeChordedKeyBinding could not find the modifier input action."));
		return false;
	}

	FEnhancedActionKeyMapping* ExistingMapping = FindMutableActionMapping(
		M_ChordedActionInputMappingContext, ActionToRebind);
	FEnhancedActionKeyMapping* MappingToUpdate = ExistingMapping;
	if (MappingToUpdate == nullptr)
	{
		MappingToUpdate = &M_ChordedActionInputMappingContext->MapKey(ActionToRebind, NewHotkey.Key);
	}

	constexpr float ChordedActionActuationThreshold = 0.1f;
	ActionToRebind->Triggers.RemoveAll(
		[](const TObjectPtr<UInputTrigger>& Trigger)
		{
			return IsValid(Cast<UInputTriggerChordAction>(Trigger));
		});

	UInputTriggerChordAction* ChordTrigger = NewObject<UInputTriggerChordAction>(ActionToRebind);
	ChordTrigger->ChordAction = ModifierAction;
	ChordTrigger->ActuationThreshold = ChordedActionActuationThreshold;
	ActionToRebind->Triggers.Add(ChordTrigger);
	ActionToRebind->bConsumeInput = true;

	MappingToUpdate->Key = NewHotkey.Key;
	MappingToUpdate->Triggers.Reset();

	RequestEnhancedInputMappingsRebuild();
	SaveChordedKeyBindingOverride(ActionToRebind, NewHotkey);
	NotifyHotkeyProviderChordedActionChanged(ActionToRebind);
	return true;
}

void ACPPController::UnbindChordedKeyBinding(UInputAction* ActionToUnbind)
{
	if (not GetIsValidChordedActionInputMappingContext())
	{
		return;
	}

	if (not IsValid(ActionToUnbind))
	{
		RTSFunctionLibrary::ReportError(TEXT("UnbindChordedKeyBinding received an invalid action reference."));
		return;
	}

	FEnhancedActionKeyMapping* CurrentMapping = FindMutableActionMapping(
		M_ChordedActionInputMappingContext, ActionToUnbind);
	if (CurrentMapping != nullptr)
	{
		CurrentMapping->Key = FKey();
	}

	RequestEnhancedInputMappingsRebuild();

	if (URTSGameUserSettings* GameUserSettings = URTSGameUserSettings::GetMutable())
	{
		GameUserSettings->SaveChordedKeyBindingOverride(
			M_ChordedActionInputMappingContext->GetFName(),
			ActionToUnbind->GetFName(),
			{});
	}

	NotifyHotkeyProviderChordedActionChanged(ActionToUnbind);
}

void ACPPController::ChangeKeyBinding(UInputAction* ActionToRebind, const FKey OldKey, const FKey NewKey)
{
	if (not GetIsValidDefaultInputMappingContext())
	{
		return;
	}

	if (not IsValid(ActionToRebind))
	{
		RTSFunctionLibrary::ReportError("ChangeKeyBinding received an invalid action reference.");
		return;
	}

	if (not NewKey.IsValid() || OldKey == NewKey)
	{
		return;
	}

	M_DefaultInputMappingContext->UnmapKey(ActionToRebind, OldKey);
	M_DefaultInputMappingContext->MapKey(ActionToRebind, NewKey);
	SaveSingleKeyBindingOverride(M_DefaultInputMappingContext, ActionToRebind, NewKey);

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (URTSHotkeyProviderSubsystem* HotkeyProviderSubsystem = LocalPlayer->GetSubsystem<
			URTSHotkeyProviderSubsystem>())
		{
			HotkeyProviderSubsystem->HandleKeyBindingChanged(ActionToRebind);
		}
	}
}

void ACPPController::UnbindKeyBinding(UInputAction* ActionToUnbind, const FKey BoundKey)
{
	if (not GetIsValidDefaultInputMappingContext())
	{
		return;
	}

	if (not IsValid(ActionToUnbind))
	{
		RTSFunctionLibrary::ReportError("UnbindKeyBinding received an invalid action reference.");
		return;
	}

	if (not BoundKey.IsValid())
	{
		return;
	}

	M_DefaultInputMappingContext->UnmapKey(ActionToUnbind, BoundKey);
	SaveSingleKeyBindingOverride(M_DefaultInputMappingContext, ActionToUnbind, FKey());

	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (URTSHotkeyProviderSubsystem* HotkeyProviderSubsystem = LocalPlayer->GetSubsystem<
			URTSHotkeyProviderSubsystem>())
		{
			HotkeyProviderSubsystem->HandleKeyBindingChanged(ActionToUnbind);
		}
	}
}

void ACPPController::OnNomadicExpansionShortCut()
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not EnsureIsValidBuildingUI_ItemPanel())
	{
		return;
	}
	M_BuildingUI_ItemPanel->SimulateClickNomadicExpandButton();
}

void ACPPController::OnBxpShortCut(const int32 BxpIndex)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (bM_IsMainMenuController || not IsValid(M_MainGameUI) || not M_MainGameUI->IsVisible())
	{
		// No bxp panel to click: main menu, HUD not created yet, or hidden by a cinematic take-over.
		return;
	}
	if (not EnsureIsValidBuildingUI_ItemPanel())
	{
		return;
	}
	M_BuildingUI_ItemPanel->TryActivateBuildingExpansionFromHotkey(BxpIndex);
}

void ACPPController::OnGlobalAbilityShortCut(const int32 GlobalAbilitySlotIndex)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (bM_IsMainMenuController || not IsValid(M_MainGameUI) || not M_MainGameUI->IsVisible())
	{
		// No sidebar to fire from: main menu, HUD not created yet, or hidden by a cinematic take-over.
		return;
	}

	UW_GlobalAbilityPanel* GlobalAbilityPanel = M_MainGameUI->GetGlobalAbilityPanel();
	if (not IsValid(GlobalAbilityPanel))
	{
		return;
	}

	GlobalAbilityPanel->TryActivateAbilityFromHotkey(GlobalAbilitySlotIndex);
}

void ACPPController::SetupInput_BindChordedSlotHotkeys()
{
	if (bM_IsMainMenuController || not IsValid(M_ChordedActionInputMappingContext))
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent);
	if (not IsValid(EnhancedInputComponent))
	{
		RTSFunctionLibrary::ReportError(TEXT("Chorded slot hotkeys need an EnhancedInputComponent on the controller."));
		return;
	}

	BindChordedSlotHotkeys(
		EnhancedInputComponent,
		RTSHotkeyTypes::GlobalAbilityHotkeySlotCount,
		&RTSHotkeyTypes::GetGlobalAbilityActionName,
		&ACPPController::OnGlobalAbilityHotkeyStarted);
	BindChordedSlotHotkeys(
		EnhancedInputComponent,
		RTSHotkeyTypes::BuildingExpansionHotkeySlotCount,
		&RTSHotkeyTypes::GetBuildingExpansionActionName,
		&ACPPController::OnBuildingExpansionHotkeyStarted);
}

void ACPPController::BindChordedSlotHotkeys(
	UEnhancedInputComponent* EnhancedInputComponent,
	const int32 SlotCount,
	FName (*GetSlotActionName)(int32),
	void (ACPPController::*OnSlotHotkeyStarted)(const FInputActionInstance&))
{
	for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
	{
		const FName ActionName = GetSlotActionName(SlotIndex);
		const UInputAction* SlotAction = FindInputActionByName(M_ChordedActionInputMappingContext, ActionName);
		if (not IsValid(SlotAction))
		{
			RTSFunctionLibrary::ReportError(
				TEXT("Chorded mapping context has no slot hotkey action: ") + ActionName.ToString());
			continue;
		}

		// Started fires once per press; the chord trigger reports Triggered on every frame the keys are held.
		EnhancedInputComponent->BindAction(SlotAction, ETriggerEvent::Started, this, OnSlotHotkeyStarted);
	}
}

void ACPPController::OnGlobalAbilityHotkeyStarted(const FInputActionInstance& ActionInstance)
{
	const UInputAction* SourceAction = ActionInstance.GetSourceAction();
	if (not IsValid(SourceAction))
	{
		return;
	}

	const int32 SlotIndex = RTSHotkeyTypes::GetGlobalAbilitySlotFromActionName(SourceAction->GetFName());
	if (SlotIndex == INDEX_NONE)
	{
		return;
	}

	OnGlobalAbilityShortCut(SlotIndex);
}

void ACPPController::OnBuildingExpansionHotkeyStarted(const FInputActionInstance& ActionInstance)
{
	const UInputAction* SourceAction = ActionInstance.GetSourceAction();
	if (not IsValid(SourceAction))
	{
		return;
	}

	const int32 SlotIndex = RTSHotkeyTypes::GetBuildingExpansionSlotFromActionName(SourceAction->GetFName());
	if (SlotIndex == INDEX_NONE)
	{
		return;
	}

	OnBxpShortCut(SlotIndex);
}

UPlayerPortraitManager* ACPPController::GetPlayerPortraitManager() const
{
	return M_PlayerPortraitManager;
}

void ACPPController::TakeScreenShot(const bool bIncludeUI, const float InnerPercent /*inner fraction [0..1]*/)
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("TakeScreenShot: World is null."));
		return;
	}

	const bool bQueued = M_ViewportScreenshotTask.Request(World, bIncludeUI, InnerPercent, FIntPoint::ZeroValue);
	if (not bQueued)
	{
		UE_LOG(LogTemp, Warning, TEXT("TakeScreenShot: failed to queue screenshot request."));
	}
}

void ACPPController::TakeUltraHDScreenShot()
{
	constexpr int32 UltraHDWidth = 3840;
	constexpr int32 UltraHDHeight = 2160;
	const FIntPoint UltraHDResolution(UltraHDWidth, UltraHDHeight);

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("TakeUltraHDScreenShot: World is null."));
		return;
	}

	const bool bQueued = M_ViewportScreenshotTask.Request(World, false, 1.0f, UltraHDResolution);
	if (not bQueued)
	{
		UE_LOG(LogTemp, Warning, TEXT("TakeUltraHDScreenShot: failed to queue Ultra HD screenshot request."));
	}
}

bool ACPPController::SetSteamCaptureRecordingEnabled(
	const bool bEnable,
	const bool bDisableMaxDurationUntilFunctionCall,
	const bool bOverrideResolution,
	const int32 ResolutionX,
	const int32 ResolutionY,
	const bool bRecordAudio)
{
#if WITH_EDITOR
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(TEXT("Cannot toggle Steam capture because world is invalid."));
		return false;
	}
	if (World->WorldType != EWorldType::PIE)
	{
		RTSFunctionLibrary::ReportError(TEXT("Steam capture can only be toggled while running in PIE."));
		return false;
	}

	URTSSteamCaptureSubsystem* SteamCaptureSubsystem = World->GetSubsystem<URTSSteamCaptureSubsystem>();
	if (not IsValid(SteamCaptureSubsystem))
	{
		RTSFunctionLibrary::ReportError(TEXT("Steam capture subsystem is not available in this world."));
		return false;
	}

	return bEnable
		       ? SteamCaptureSubsystem->StartCapture(
			       this,
			       bDisableMaxDurationUntilFunctionCall,
			       bOverrideResolution,
			       ResolutionX,
			       ResolutionY,
			       bRecordAudio)
		       : SteamCaptureSubsystem->StopCapture();
#else
	RTSFunctionLibrary::ReportError(TEXT("Steam capture is editor-only and unavailable in this build."));
	return false;
#endif
}

bool ACPPController::OnCinematicTakeOver(const bool bStartCinematic)
{
	UGameUnitManager* GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	const bool bIsValidGameUnitManager = IsValid(GameUnitManager);
	if (not GetIsValidMainMenu() || not GetIsValidPlayerCameraController() || not bIsValidGameUnitManager)
	{
		RTSFunctionLibrary::ReportError("Cinematic take over failed!");
		return false;
	}
	const bool bMakeGameUIVisible = !bStartCinematic;
	const bool bLockCamera = bStartCinematic;
	// When we start a cinematic we ensure no optimization is happening, so we can show units outside the player FOV.
	const bool bOptimizeAllUnitsInGame = !bStartCinematic;
	GameUnitManager->SetAllUnitOptimizationEnabled(bOptimizeAllUnitsInGame);
	if (bStartCinematic)
	{
		CloseEscapeMenu();
		M_MainGameUI->CloseFullMapView();
		HandleHoveringBlockedState();
	}
	bM_IsCinematicTakeOverActive = bStartCinematic;
	M_MainGameUI->SetMainMenuVisiblity(bMakeGameUIVisible);

	M_PlayerCameraController->SetCameraMovementDisabled(bLockCamera);
	SetCameraShakeDisabledForCinematicTakeOver(bStartCinematic);
	SetSuppressRegularVoiceLines(bStartCinematic);
	return true;
}

void ACPPController::SetCameraShakeDisabledForCinematicTakeOver(const bool bCinematicTakeOverActive) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	URTSCameraShakeSubsystem* CameraShakeSubsystem = World->GetSubsystem<URTSCameraShakeSubsystem>();
	if (not IsValid(CameraShakeSubsystem))
	{
		return;
	}

	CameraShakeSubsystem->SetCinematicTakeOverActive(bCinematicTakeOverActive);
}

void ACPPController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FRTSStartGate::Matches && (FRTSStartGate::CoopBlocked(GetWorld())
		|| (FRTSPlayers::HasMatchRoles() && not FRTSControllerBinding::Local(this))))
	{
		return;
	}
	if (IsInspectingAlly())
	{
		RefreshInspection();
	}
	DeltaSeconds = DeltaTime;
	if (bM_IsMainMenuController)
	{
		// The menu UI takes all input; no hover info, previews or aim cursors over the battles behind it.
		return;
	}

	// Get current mouse position in screen space.
	FVector2D MouseScreenPosition;
	GetMousePosition(MouseScreenPosition.X, MouseScreenPosition.Y);

	// Get the current projected mouse location on the landscape.
	FHitResult HitResultCursorProjection;
	const bool bHit = GetHitResultUnderCursorOrHealthBar(HitResultCursorProjection);

	// --------------------------------------------------------
	// ----- Tick player component updates
	// --------------------------------------------------------
	PlayerRotationArrow.TickArrowRotation(MouseScreenPosition, HitResultCursorProjection.Location);
	UpdateHarvesterQueuePreview();
	Tick_UpdateSquadMovePreview(HitResultCursorProjection, bHit);
	Tick_UpdateFormationMovePreview(HitResultCursorProjection, bHit);
	UpdateHoveringActorInfo(DeltaTime, MouseScreenPosition, HitResultCursorProjection, bHit);
	Tick_UpdateHoverCommandIcon(MouseScreenPosition, HitResultCursorProjection, bHit);
	Tick_UpdateActionCursorIndicator(MouseScreenPosition);
	Tick_UpdateSellMode(MouseScreenPosition, HitResultCursorProjection, bHit);
	UpdateAimAbilityAtCursorProjection(DeltaTime, HitResultCursorProjection);
	if (M_PDMergePanel)
	{
		TickPDMergePanel(bHit ? &HitResultCursorProjection : nullptr);
	}

	M_LastFrameMousePosition = MouseScreenPosition;
}

bool ACPPController::GetIsValidSquadMovePreview() const
{
	if (IsValid(M_SquadMovePreview))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_SquadMovePreview",
		"GetIsValidSquadMovePreview",
		this);
	return false;
}

bool ACPPController::GetIsSquadsOnlySelection() const
{
	return not TSelectedSquadControllers.IsEmpty() && TSelectedPawnMasters.IsEmpty() &&
		TSelectedActorsMasters.IsEmpty();
}

bool ACPPController::GetWouldSecondaryClickMove(AActor* ActorUnderCursor)
{
	if (not IsValid(ActorUnderCursor) || not GetIsValidCommandTypeDecoder())
	{
		return true;
	}
	FTargetUnion UnusedTarget;
	return M_CommandTypeDecoder->DecodeTargetedActor(ActorUnderCursor, UnusedTarget) == ECommandType::Movement;
}

bool ACPPController::GetIsValidHoverCommandIcon() const
{
	if (IsValid(M_HoverCommandIcon))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_HoverCommandIcon",
		"GetIsValidHoverCommandIcon",
		this);
	return false;
}

bool ACPPController::GetIsSecondaryClickCommandContext() const
{
	if (bM_IsInTechTree || bM_IsInFullMapView || bM_IsCinematicTakeOverActive)
	{
		return false;
	}
	// Each of these makes the secondary click cancel a mode instead of commanding the selection.
	if (GetIsPreviewBuildingActive() || bM_IsActionButtonActive || M_ActiveGlobalAbility.IsValid()
		|| GetIsSellModeActive())
	{
		return false;
	}
	// A held secondary button or an open formation picker means the click is already being handled.
	return M_PrimaryClickContext == ERTSPrimaryClickContext::RegularPrimaryClick && IsAnyUnitSelected();
}

void ACPPController::Tick_UpdateHoverCommandIcon(const FVector2D& MouseScreenPosition, const FHitResult& CursorHit,
                                                 const bool bCursorHit)
{
	if (not GetIsValidHoverCommandIcon())
	{
		return;
	}
	AActor* HoveredActor = bCursorHit ? CursorHit.GetActor() : nullptr;
	// Same redirect as SecondaryClick, so weapons and turrets preview their owner's command.
	ChangeClickedActorIfIsChildActor(HoveredActor);
	const bool bIsAddingOrRemovingFromSelection = bIsHoldingControl || bIsHoldingShift;
	const bool bWouldChangeSelection = bIsAddingOrRemovingFromSelection && GetIsClickedUnitSelectable(HoveredActor);
	AActor* PrimarySelectedUnit = GetPrimarySelectedUnit();
	if (not IsValid(HoveredActor) || not IsValid(PrimarySelectedUnit) || bWouldChangeSelection
		|| not GetIsSecondaryClickCommandContext() || not GetIsValidCommandTypeDecoder())
	{
		M_HoverCommandIcon->HideCommandIcon();
		return;
	}
	M_HoverCommandIcon->UpdateCommandIcon(*M_CommandTypeDecoder, HoveredActor, PrimarySelectedUnit,
	                                      MouseScreenPosition);
}

void ACPPController::Tick_UpdateSquadMovePreview(const FHitResult& CursorHit, const bool bCursorHit)
{
	if (not GetIsValidSquadMovePreview())
	{
		return;
	}
	FSquadMovePreviewInput PreviewInput;
	PreviewInput.SelectedSquads = &TSelectedSquadControllers;
	// Building placement and ability targeting use the cursor for something else than a move order.
	PreviewInput.bSquadsOnlyMoveContext = GetIsSquadsOnlySelection() && not GetIsPreviewBuildingActive() &&
		not bM_IsActionButtonActive;
	PreviewInput.bCursorOnMoveGround = PreviewInput.bSquadsOnlyMoveContext && bCursorHit &&
		GetWouldSecondaryClickMove(CursorHit.GetActor());
	PreviewInput.CursorLocation = CursorHit.Location;
	PreviewInput.bCursorHit = bCursorHit;
	PreviewInput.bFacingChosenByPlayer = PlayerRotationArrow.GetIsPlayerChoosingFacing();
	PreviewInput.ChosenAnchorLocation = PlayerRotationArrow.GetArrowGroundLocation();
	PreviewInput.ChosenRotation = PlayerRotationArrow.GetArrowRotation();
	if (GetIsValidFormationController())
	{
		M_SquadMovePreview->SetFormationShape(M_FormationController->GetCurrentFormation());
	}
	M_SquadMovePreview->UpdatePreview(PreviewInput);
}

bool ACPPController::GetIsValidFormationMovePreview() const
{
	if (IsValid(M_FormationMovePreview))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_FormationMovePreview",
		"GetIsValidFormationMovePreview",
		this);
	return false;
}

bool ACPPController::GetIsFormationMoveContext() const
{
	// Squads on their own are planned per soldier by the squad move preview.
	const bool bHasNonSquadUnitSelected = not TSelectedPawnMasters.IsEmpty() || not TSelectedActorsMasters.IsEmpty();
	// Building placement and ability targeting use the cursor for something else than a move order.
	return bHasNonSquadUnitSelected && not GetIsPreviewBuildingActive() && not bM_IsActionButtonActive;
}

void ACPPController::Tick_UpdateFormationMovePreview(const FHitResult& CursorHit, const bool bCursorHit)
{
	if (not GetIsValidFormationMovePreview())
	{
		return;
	}
	FFormationMovePreviewInput PreviewInput;
	PreviewInput.SelectedSquads = &TSelectedSquadControllers;
	PreviewInput.SelectedPawns = &TSelectedPawnMasters;
	PreviewInput.SelectedActorMasters = &TSelectedActorsMasters;
	PreviewInput.bFormationMoveContext = GetIsFormationMoveContext();
	PreviewInput.bCursorHit = bCursorHit;
	// While the rotation arrow is held the order goes to where the arrow stands, not to the cursor.
	PreviewInput.bCursorOnMoveGround = PreviewInput.bFormationMoveContext && bCursorHit &&
		not PlayerRotationArrow.GetIsRotationArrowActive() && GetWouldSecondaryClickMove(CursorHit.GetActor());
	PreviewInput.CursorLocation = CursorHit.Location;
	PreviewInput.bArrowFacingChosen = PlayerRotationArrow.GetIsPlayerChoosingFacing();
	PreviewInput.ArrowRotation = PlayerRotationArrow.GetArrowRotation();
	M_FormationMovePreview->UpdatePreview(PreviewInput);
}

void ACPPController::TryBeginFormationArrowDrag(const FHitResult& CursorHit)
{
	if (not GetIsValidFormationMovePreview())
	{
		return;
	}
	if (not GetIsFormationMoveContext() || not GetWouldSecondaryClickMove(CursorHit.GetActor()))
	{
		return;
	}
	M_FormationMovePreview->BeginDrag(CursorHit.Location);
}

bool ACPPController::GetIsFormationArrowDragReady() const
{
	return GetIsValidFormationMovePreview() && M_FormationMovePreview->GetIsArrowFormationReady();
}

void ACPPController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (FRTSStartGate::Matches && FRTSStartGate::Defer(*this, &ACPPController::SetupSeatInput))
	{
		return;
	}
	SetupSeatInput();
}

void ACPPController::SetupSeatInput()
{
	if (FRTSPlayers::HasMatchRoles())
	{
		auto* Binding = FRTSControllerBinding::Find(this);
		if (not FRTSControllerBinding::Local(this) || (Binding && Binding->InputBindings))
		{
			return;
		}
		if (Binding)
		{
			++Binding->InputBindings;
		}
	}
	SetupInput_BindChordedSlotHotkeys();
	SetupInput_BindTacticalMapHotkey();
	SetupInput_BindQuickSelectHotkeys();
	SetupInput_AddEscapeKeyMapping();
}

void ACPPController::SetupInput_AddEscapeKeyMapping()
{
	// Same silent gate as the other hotkeys: the main menu controller has no default mapping context.
	if (bM_IsMainMenuController || not IsValid(M_DefaultInputMappingContext))
	{
		return;
	}

	const UInputAction* EscapeMenuAction = FindInputActionByName(
		M_DefaultInputMappingContext, RTSHotkeyTypes::EscapeMenuActionName);
	if (not IsValid(EscapeMenuAction))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Default mapping context has no escape menu action: ")
			+ RTSHotkeyTypes::EscapeMenuActionName.ToString());
		return;
	}

	const ULocalPlayer* const LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* const EnhancedInputSubsystem = IsValid(LocalPlayer)
		? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;
	if (not IsValid(EnhancedInputSubsystem))
	{
		return;
	}

	if (not IsValid(M_EscapeKeyMappingContext))
	{
		M_EscapeKeyMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_EscapeMenuEscapeKey"), RF_Transient);
		M_EscapeKeyMappingContext->MapKey(EscapeMenuAction, EKeys::Escape);
	}

	if (not EnhancedInputSubsystem->HasMappingContext(M_EscapeKeyMappingContext))
	{
		EnhancedInputSubsystem->AddMappingContext(M_EscapeKeyMappingContext, 0);
	}
}

void ACPPController::SetupInput_BindTacticalMapHotkey()
{
	// Same silent gate as the chorded hotkeys: the main menu controller has no default mapping context.
	if (bM_IsMainMenuController || not IsValid(M_DefaultInputMappingContext))
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent);
	if (not IsValid(EnhancedInputComponent))
	{
		RTSFunctionLibrary::ReportError(TEXT("The tactical map hotkey needs an EnhancedInputComponent on the controller."));
		return;
	}

	const UInputAction* TacticalMapAction = FindInputActionByName(
		M_DefaultInputMappingContext, RTSHotkeyTypes::TacticalMapActionName);
	if (not IsValid(TacticalMapAction))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Default mapping context has no tactical map action: ")
			+ RTSHotkeyTypes::TacticalMapActionName.ToString());
		return;
	}

	EnhancedInputComponent->BindAction(
		TacticalMapAction, ETriggerEvent::Started, this, &ACPPController::OnTacticalMapHotkeyStarted);
}

void ACPPController::SetupInput_BindQuickSelectHotkeys()
{
	// Same silent gate as the tactical map hotkey: the main menu controller has no default mapping context.
	if (bM_IsMainMenuController || not IsValid(M_DefaultInputMappingContext))
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent);
	if (not IsValid(EnhancedInputComponent))
	{
		RTSFunctionLibrary::ReportError(TEXT("The quick select hotkeys need an EnhancedInputComponent on the controller."));
		return;
	}

	for (uint8 TypeIndex = 0; TypeIndex < static_cast<uint8>(EUnitQuickSelect::Count); ++TypeIndex)
	{
		const FName ActionName = UPlayerQuickSelectComponent::GetInputActionName(static_cast<EUnitQuickSelect>(TypeIndex));
		const UInputAction* QuickSelectAction = FindInputActionByName(M_DefaultInputMappingContext, ActionName);
		if (not IsValid(QuickSelectAction))
		{
			RTSFunctionLibrary::ReportError(
				TEXT("Default mapping context has no quick select action: ") + ActionName.ToString());
			continue;
		}
		EnhancedInputComponent->BindAction(
			QuickSelectAction, ETriggerEvent::Started, this, &ACPPController::OnQuickSelectHotkeyStarted);
	}
}

void ACPPController::OnQuickSelectHotkeyStarted(const FInputActionInstance& ActionInstance)
{
	const UInputAction* SourceAction = ActionInstance.GetSourceAction();
	if (not IsValid(SourceAction) || not GetIsValidPlayerQuickSelectComponent())
	{
		return;
	}

	for (uint8 TypeIndex = 0; TypeIndex < static_cast<uint8>(EUnitQuickSelect::Count); ++TypeIndex)
	{
		const EUnitQuickSelect Type = static_cast<EUnitQuickSelect>(TypeIndex);
		if (UPlayerQuickSelectComponent::GetInputActionName(Type) == SourceAction->GetFName())
		{
			(void)M_PlayerQuickSelectComponent->SelectAll(Type, bIsHoldingShift);
			return;
		}
	}
}

void ACPPController::OnTacticalMapHotkeyStarted(const FInputActionInstance& ActionInstance)
{
	if (not IsValid(M_MainGameUI))
	{
		// Main menu or HUD not created yet: there is no tactical map to toggle.
		return;
	}

	if (bM_IsInFullMapView)
	{
		M_MainGameUI->CloseFullMapView();
		return;
	}

	if (not GetCanOpenTacticalMapFromHotkey())
	{
		return;
	}

	M_MainGameUI->OpenFullMapView();
}

bool ACPPController::GetCanOpenTacticalMapFromHotkey() const
{
	if (bM_IsMainMenuController || bM_IsInTechTree || bM_IsInArchive || bM_IsCinematicTakeOverActive)
	{
		return false;
	}

	// IA_TacticalMap triggers while paused so it works under a regular pause (P); a locked pause means the escape
	// menu or an info takeover owns the screen.
	if (M_PauseGameState.bM_IsGameLocked)
	{
		return false;
	}

	return IsValid(M_MainGameUI) && M_MainGameUI->IsVisible();
}

void ACPPController::DisplayErrorMessage(const EPlayerError Error)
{
	const EAnnouncerVoiceLineType AnnouncerVoiceLine = FRTS_VoiceLineHelpers::GetAnnouncerForPlayerError(Error);
	if (AnnouncerVoiceLine != EAnnouncerVoiceLineType::None)
	{
		PlayAnnouncerVoiceLine(AnnouncerVoiceLine, true, true);
	}

	// The payment check that failed just before this message recorded how much is missing.
	const ERTSResourceType ShortResource = UPlayerResourceManager::GetShortResourceOfPlayerError(Error);
	const int32 MissingAmount = ShortResource != ERTSResourceType::Resource_None && GetIsValidPlayerResourceManager()
		                            ? M_PlayerResourceManager->GetMissingAmountOfFailedPayment(ShortResource)
		                            : 0;
	switch (Error)
	{
	case EPlayerError::Error_None:
		break;
	case EPlayerError::Error_NotEnoughRadixite:
		DisplayErrorMessageCpp(FText::FromString(
			FInsufficientResourceText::AppendMissingAmount("Not Enough Radixite", MissingAmount)));
		break;
	case EPlayerError::Error_NotEnoughMetal:
		DisplayErrorMessageCpp(FText::FromString(
			FInsufficientResourceText::AppendMissingAmount("Not Enough Metal", MissingAmount)));
		break;
	case EPlayerError::Error_NotEnoughEnergy:
		DisplayErrorMessageCpp(FText::FromString("Not Enough Energy"));
		break;
	case EPlayerError::Error_NotEnoughVehicleParts:
		DisplayErrorMessageCpp(FText::FromString(
			FInsufficientResourceText::AppendMissingAmount("Not Enough Vehicle Parts", MissingAmount)));
		break;
	case EPlayerError::Error_NotEnoughtFuel:
		DisplayErrorMessageCpp(FText::FromString(
			FInsufficientResourceText::AppendMissingAmount("Not Enough Fuel", MissingAmount)));
		break;
	case EPlayerError::Error_NotENoughAmmo:
		DisplayErrorMessageCpp(FText::FromString(
			FInsufficientResourceText::AppendMissingAmount("Not Enough Ammo", MissingAmount)));
		break;
	case EPlayerError::Error_NotEnoughIntel:
		DisplayErrorMessageCpp(FText::FromString(
			FInsufficientResourceText::AppendMissingAmount("Not Enough Intel", MissingAmount)));
		break;
	case EPlayerError::Error_LocationNotReachable:
		DisplayErrorMessageCpp(FText::FromString("Location Not Reachable"));
		break;
	case EPlayerError::Error_NotEnoughWeaponBlueprints:
		break;
	case EPlayerError::Error_NotEnoughBuildingBlueprints:
		break;
	case EPlayerError::Error_NotEnoughEnergyBlueprints:
		break;
	case EPlayerError::Error_NotEnoughVehicleBlueprints:
		break;
	case EPlayerError::Error_NotEnoughConstructionBlueprints:
		break;
	case EPlayerError::Error_CannotStackBuildingAbilities:
		DisplayErrorMessageCpp(FText::FromString("Cannot stack building abilities!"));
		break;
	case EPlayerError::Error_NoFreeTruckAvailable:
		DisplayErrorMessageCpp(FText::FromString("No free truck available for construction!"));
		break;
	case EPlayerError::Error_CannotBuildHere:
		DisplayErrorMessageCpp(FText::FromString("Cannot Build here!"));
		break;
	case EPlayerError::Error_TooManyFieldDefensesPlanned:
		DisplayErrorMessageCpp(FText::FromString(FString::Printf(
			TEXT("Cannot plan more than %d field defenses ahead!"),
			DeveloperSettings::GamePlay::Training::MaxPlannedFieldDefenses)));
		break;
	}
}

void ACPPController::PlayVoiceLine(const AActor* Unit, const ERTSVoiceLine VoiceLine, const bool bForcePlay,
                                   const bool bQueueIfNotPlayed) const
{
	if (not GetIsValidPlayerAudioController())
	{
		return;
	}
	M_PlayerAudioController->PlayVoiceLine(Unit, VoiceLine, bForcePlay, bQueueIfNotPlayed);
}

float ACPPController::PlayAnnouncerVoiceLine(const EAnnouncerVoiceLineType VoiceLineType, const bool bQueueIfNotPlayed,
                                             const bool bInterruptRegularVoiceLines) const
{
	if (not GetIsValidPlayerAudioController())
	{
		return 0;
	}
	return M_PlayerAudioController->PlayAnnouncerVoiceLine(VoiceLineType, bQueueIfNotPlayed,
	                                                       bInterruptRegularVoiceLines);
}

void ACPPController::PlayCustomAnnouncerVoiceLine(USoundBase* CustomVoiceLineSound,
                                                  const bool bQueueIfNotPlayed) const
{
	if (not GetIsValidPlayerAudioController())
	{
		return;
	}

	M_PlayerAudioController->PlayCustomAnnouncerVoiceLine(CustomVoiceLineSound, bQueueIfNotPlayed);
}

void ACPPController::SetSuppressRegularVoiceLines(const bool bSuppress)
{
	if (not GetIsValidPlayerAudioController())
	{
		return;
	}
	M_PlayerAudioController->SetSuppressRegularVoiceLines(bSuppress);
}

UAudioComponent* ACPPController::PlaySpatialVoiceLine(const AActor* PrimarySelectedUnit,
                                                      const ERTSVoiceLine VoiceLineType,
                                                      const FVector& Location, const bool bIgnorePlayerCooldown) const
{
	if (not GetIsValidPlayerAudioController())
	{
		return nullptr;
	}
	return M_PlayerAudioController->PlaySpatialVoiceLine(PrimarySelectedUnit, VoiceLineType, Location,
	                                                     bIgnorePlayerCooldown);
}

void ACPPController::MissionOnHqSpawned(const FUnitCost BonusPerResource)
{
	if (not GetIsValidPlayerResourceManager())
	{
		return;
	}
	TArray<TPair<ERTSResourceType, int32>> ExtraResourceBonuses;
	for (auto Each : BonusPerResource.ResourceCosts)
	{
		ExtraResourceBonuses.Add(TPair<ERTSResourceType, int32>(Each.Key, Each.Value));
	}
	M_PlayerResourceManager->AddCustomResourceBonuses(ExtraResourceBonuses);
	OnPlayerProfileLoadComplete();
}

void ACPPController::RegisterPlayerHQ(ANomadicVehicle* PlayerHQ)
{
	if (not IsValid(PlayerHQ))
	{
		RTSFunctionLibrary::ReportError(TEXT("RegisterPlayerHQ was given no valid nomadic."));
		return;
	}
	if (FRTSPlayers::HasMatchRoles() && not FRTSPlayerStates::IsLocalPlayer(this, FRTSPlayers::GetOwningPlayerOfActor(PlayerHQ)))
	{
		return;
	}
	M_PlayerHQ = PlayerHQ;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_HqReferenceHandle);
	}
	if (GetIsValidPlayerResourceManager())
	{
		M_PlayerResourceManager->SetupPlayerHQDropOffReference(M_PlayerHQ);
		// A mission-delivered HQ (glider, arrival force) gets the mission's starting resources as soon as it is ours.
		TryApplyMissionStartingResourcesAfterHQFound();
	}
}

void ACPPController::SpawnReinforcementAttackWave(
	const TArray<FAttackWaveElement>& WaveElements,
	const float ProjectionExtentScale,
	const FVector& CenterFormationLocation)
{
	if (not GetIsValidAsyncSpawner())
	{
		return;
	}
	if (WaveElements.IsEmpty())
	{
		return;
	}
	PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::ReinforcementsHaveArrived, true, true);
	RTSNoticeRouting::TellOtherPlayers(GetWorld(), EAnnouncerVoiceLineType::ReinforcementsHaveArrived);
	if (URTSCombatPingSubsystem* const CombatPingSubsystem = GetWorld()->GetSubsystem<URTSCombatPingSubsystem>())
	{
		CombatPingSubsystem->AddReinforcementsPing(CenterFormationLocation,
		                                           RTSReinforcementsPingConstants::DefaultDurationSeconds);
	}

	int32 SpawnId = 0;
	TWeakObjectPtr<ACPPController> WeakThis(this);

	for (const FAttackWaveElement& WaveElement : WaveElements)
	{
		FTrainingOption TrainingOption;
		if (not CPPControllerFilePrivate::TryGetAttackWaveTrainingOption(WaveElement, TrainingOption))
		{
			continue;
		}

		const int32 SpawnIdForUnit = SpawnId;
		SpawnId++;

		auto OnSpawned = [WeakThis, CenterFormationLocation, ProjectionExtentScale](
			const FTrainingOption& Option,
			AActor* SpawnedActor,
			const int32 ID)
		{
			CPPControllerFilePrivate::HandleReinforcementSpawned(
				WeakThis,
				CenterFormationLocation,
				ProjectionExtentScale,
				SpawnedActor,
				ID);
		};

		if (not M_RTSAsyncSpawner->AsyncSpawnOptionAtLocation(
			TrainingOption,
			WaveElement.SpawnLocation,
			this,
			SpawnIdForUnit,
			OnSpawned, FRotator::ZeroRotator))
		{
			RTSFunctionLibrary::ReportError(
				"Failed to request async reinforcement spawn in SpawnReinforcementAttackWave.");
		}
	}
}

void ACPPController::OnRTSGameSettingsLoaded(URTSGameSettingsHandler* RTSGameSettings)
{
	if (not IsValid(RTSGameSettings))
	{
		RTSFunctionLibrary::ReportError("called OnRtsGameSettingsLoaded with invalid RTSGameSettings!");
	}
	M_RTSGameSettingsHandler = RTSGameSettings;
	if (M_PlayerProfileLoadingStatus.bHasLoadedPlayerProfile)
	{
		M_PlayerResourceManager->InitializeResourcesSettings(RTSGameSettings);
	}
	else
	{
		// The player profile has not been loaded yet, make sure to Initialize the resources settings once it does.
		M_PlayerProfileLoadingStatus.bInitializeResourcesSettingsOnLoad = true;
	}
}

ALandscapedeformManager* ACPPController::GetLandscapeDeformManager()
{
	if (IsValid(M_LdfManager))
	{
		return M_LdfManager;
	}
	if (const auto Manager = GetLandscapeDeformManagerFromWorld())
	{
		M_LdfManager = Manager;
		return M_LdfManager;
	}
	if constexpr (DeveloperSettings::Debugging::GLandscapeDeformManager_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::ReportError(
			"Could not find LandscapeDeformManager in GetLandscapeDeformManager in CPPController.cpp");
	}
	return nullptr;
}

void ACPPController::SetCameraMovementDisabled(const bool bDisable) const
{
	if (not GetIsValidPlayerCameraController())
	{
		return;
	}
	M_PlayerCameraController->SetCameraMovementDisabled(bDisable);
}

void ACPPController::TabThroughActionUIHierarchy()
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (GetIsValidGameUIController())
	{
		// Calls UpdateActionUI in the PlayerController blueprint if needed.
		M_GameUIController->TabThroughGameUIHierarchy(&TSelectedPawnMasters, &TSelectedSquadControllers,
		                                              &TSelectedActorsMasters);
	}
}

/*--------------------------------- MARQUEE ---------------------------------*/

void ACPPController::CPPMarqueeSelectionStart()
{
	if (bM_IsActionButtonActive && PDMergeUI::IsPanelAbility(M_ActiveAbility))
	{
		return;
	}
	if (M_PrimaryClickContext == ERTSPrimaryClickContext::SecondaryActive ||
		M_PrimaryClickContext == ERTSPrimaryClickContext::FormationTypePrimaryClick)
	{
		// User is holding secondary click.
		return;
	}
	if (GetIsLineBarrierPlacementActive() || bM_BlockMarqueeUntilPrimaryRelease)
	{
		// Holding the button while laying out a trench or wire line is part of laying it out, not a selection.
		return;
	}
	if (GetIsSellModeActive())
	{
		// The sell mode's clicks sell; a held button must not drag a selection box over the base.
		return;
	}
	if (GetIsAimingPlacementRotation())
	{
		// The mouse aims the placed building's front; holding the button while aiming is not a selection.
		return;
	}
	if (HUDRef != nullptr)
	{
		MarkPDMergeSelectionInput();
		HUDRef->StartSelection();
	}
} //MarqueeSelectionStart

bool ACPPController::GetIsAimingPlacementRotation() const
{
	// Off outside placement, so maps without a construction preview never report it missing.
	if (M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::BuildingPreviewModeOFF
		|| GetIsLineBarrierPlacementActive())
	{
		return false;
	}
	return GetIsValidConstructionPreview() && CPPConstructionPreviewRef->GetIsChoosingPlacementRotation();
}

void ACPPController::PostProcessInput(const float DeltaTime, const bool bGamePaused)
{
	Super::PostProcessInput(DeltaTime, bGamePaused);
	// A full controller tick can still deliver normal clicks during world pause. Only supply the
	// placement press when the input stack itself suppressed the primary and secondary actions.
	if (not bGamePaused || not GetIsGameOnPause() || not GetIsPreviewBuildingActive()
		|| not GetCanStartScreenTakeover() || bM_IsInFullMapView || bM_IsMainMenuController || IsInspectingAlly()
		|| not IsAnyUnitSelected() || not GetIsValidMainMenu() || not M_MainGameUI->IsVisible()
		|| GetIsCursorOverWorldHoverBlockingHUD())
	{
		return;
	}
	if (WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		if (not TryStepBackPlacementRotation())
		{
			StopBuildingPreviewMode();
		}
		return;
	}
	FHitResult CursorHit;
	if (not WasInputKeyJustPressed(EKeys::LeftMouseButton) || M_MainGameUI->CLoseOptionUIOnLeftClick()
		|| not GetHitResultUnderCursorOrHealthBar(CursorHit))
	{
		return;
	}
	const bool bShiftDown = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
	TGuardValue<bool> ShiftGuard(bIsHoldingShift, bShiftDown);
	// The matching marquee release action is suppressed too.
	TGuardValue<bool> MarqueeGuard(bM_BlockMarqueeUntilPrimaryRelease, false);
	FVector ClickedLocation = CursorHit.Location;
	if (TryPlaceBuilding(ClickedLocation))
	{
		StopPreviewAndBuildingMode(true);
	}
}

bool ACPPController::TryStepBackPlacementRotation() const
{
	if (not GetIsAimingPlacementRotation())
	{
		return false;
	}
	// The preview follows the cursor again and keeps the facing it was aimed at.
	CPPConstructionPreviewRef->UnlockPlacementLocation();
	return true;
}

bool ACPPController::GetIsLineBarrierPlacementActive() const
{
	// A trench position is no line, but is set the same way: by a click on a ghost that is no preview mesh.
	return M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::FieldTrenchPreviewMode ||
		M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::BarbedWirePreviewMode ||
		M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::TrenchModificationPreviewMode ||
		M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::ShieldRailPreviewMode;
}

void ACPPController::CPPMarqueeSelectionEnd()
{
	bM_BlockMarqueeUntilPrimaryRelease = false;
	if (HUDRef != nullptr)
	{
		HUDRef->StopSelection();
	}
}

void ACPPController::SelectUnitsFromMarquee(
	const TArray<ASquadUnit*>& SquadUnits,
	const TArray<ASelectableActorObjectsMaster*>& Actors,
	const TArray<ASelectablePawnMaster*>& Pawns)
{
	if (not FRTSPlayers::HasMatchRoles())
	{
		ApplyMarquee(SquadUnits, Actors, Pawns);
		return;
	}

	const uint8 Mask = FRTSPlayerStates::SelectionMask(this);
	const auto CanSelect = [Mask](AActor* Unit)
	{
		return RTSFunctionLibrary::RTSIsValid(Unit) && FRTSLocalFog::Allows(Unit)
			&& FRTSPlayers::IsPlayerInMask(FRTSPlayers::GetOwningPlayerOfActor(Unit), Mask);
	};
	ApplyMarquee(SquadUnits.FilterByPredicate(CanSelect), Actors.FilterByPredicate(CanSelect),
		Pawns.FilterByPredicate(CanSelect));
}

void ACPPController::ApplyMarquee(
	const TArray<ASquadUnit*>& MarqueeSquadUnits,
	const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
	const TArray<ASelectablePawnMaster*>& MarqueeSelectablePawns)
{
	if (not GetIsValidGameUIController() || not GetIsValidCommandTypeDecoder())
	{
		return;
	}
	const bool bFullSelectionReset = not bIsHoldingShift || IsInspectingAlly();
	ESelectionChangeAction SelectionAction;

	if (bFullSelectionReset)
	{
		Internal_MarqueeFullSelectionReset_UpdateArraysAndDecals(
			MarqueeSquadUnits, MarqueeSelectableActors, MarqueeSelectablePawns);
		// Complete rebuild.
		SelectionAction = ESelectionChangeAction::UnitAdded_RebuildUIHierarchy;
	}
	else
	{
		if (Internal_IsMarqueeOnlyAlreadySelectedUnits(MarqueeSquadUnits, MarqueeSelectableActors,
		                                               MarqueeSelectablePawns))
		{
			SelectionAction = Internal_RemoveMarqueeFromSelection(MarqueeSquadUnits, MarqueeSelectableActors,
			                                                      MarqueeSelectablePawns);
		}
		else
		{
			SelectionAction = Internal_MarqueeAddValidUniqueUnitsToSelection_UpdateArraysAndDecals(
				MarqueeSquadUnits, MarqueeSelectableActors, MarqueeSelectablePawns);
		}
	}
	const bool bIsFullResetSelection = SelectionAction == ESelectionChangeAction::FullResetSelection;
	const bool bIsRebuildUIHierarchy = SelectionAction == ESelectionChangeAction::UnitAdded_RebuildUIHierarchy;
	const bool bRemovedHarvesters = FilterMarqueeSelection_RemoveHarvesterTanksIfMixed(MarqueeSelectablePawns);
	if (bRemovedHarvesters && not bIsFullResetSelection && not bIsRebuildUIHierarchy)
	{
		SelectionAction = ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}
	UpdateUIForSelectionAction(SelectionAction, nullptr);
}

void ACPPController::ResetSelectionArrays()
{
	MarkPDMergeSelectionInput();
	if (IsInspectingAlly())
	{
		ClearInspection();
	}
	EnsureSelectionsAreRTSValid();
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		if (not IsValid(EachSquad))
		{
			continue;
		}
		EachSquad->SetSquadSelected(false);
	}
	TSelectedSquadControllers.Empty();
	for (const auto EachSelectableActor : TSelectedActorsMasters)
	{
		if (not IsValid(EachSelectableActor))
		{
			continue;
		}
		EachSelectableActor->SetUnitSelected(false);
	}
	TSelectedActorsMasters.Empty();
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (not IsValid(EachPawn))
		{
			continue;
		}
		EachPawn->SetUnitSelected(false);
	}
	TSelectedPawnMasters.Empty();
}

/*--------------------------------- LEFT CLICK COMMANDS ---------------------------------*/

FVector ACPPController::GetCursorWorldPosition(
	const float SightDistance,
	bool& bOutIsValidCalculation) const
{
	FVector WorldLocation, WorldDirection;
	FHitResult HitResult;
	DeprojectMousePositionToWorld(WorldLocation, WorldDirection);
	// End point of ray calculation.
	WorldDirection *= SightDistance;
	WorldDirection += WorldLocation;
	if (const UWorld* World = GetWorld())
	{
		World->LineTraceSingleByChannel(HitResult, WorldLocation, WorldDirection, ECC_GameTraceChannel2);
		if (HitResult.GetActor() != nullptr)
		{
			bOutIsValidCalculation = true;
			return HitResult.Location;
		}
	}
	bOutIsValidCalculation = false;
	return FVector::Zero();
}

void ACPPController::SetIsPlayerInTechTree(const bool bIsInTechTree)
{
	if (GetIsValidPlayerCameraController())
	{
		M_PlayerCameraController->SetIsPlayerInTechTreeOrArchive(bIsInTechTree);
	}
	// Important; needs to be set before changing pause so the pause function can check techtree-status.
	this->bM_IsInTechTree = bIsInTechTree;
	if (not FRTSPlayers::MenuCanPause(FRTSPlayers::CaptureRoles()))
	{
		return;
	}
	if (bIsInTechTree)
	{
		if (not M_PauseGameState.bM_IsGamePaused)
		{
			PauseGame(ERTSPauseGameOptions::ForcePause);
		}
	}
	// game can never be unpaused from tech tree so we don't need to check for that.
	else
	{
		PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void ACPPController::SetIsPlayerInFullMapView(const bool bIsInFullMapView)
{
	if (GetIsValidPlayerCameraController())
	{
		M_PlayerCameraController->SetIsPlayerInTechTreeOrArchive(bIsInFullMapView);
	}
	bM_IsInFullMapView = bIsInFullMapView;
}

void ACPPController::SetIsPlayerInArchive(const bool bIsInArchive)
{
	if (GetIsValidPlayerCameraController())
	{
		M_PlayerCameraController->SetIsPlayerInTechTreeOrArchive(bIsInArchive);
	}

	// Important; needs to be set before changing pause so the pause function can check archive-status.
	this->bM_IsInArchive = bIsInArchive;
	if (bIsInArchive)
	{
		if (not M_PauseGameState.bM_IsGamePaused)
		{
			PauseGame(ERTSPauseGameOptions::ForcePause);
		}
	}
	// game can never be unpaused from tech tree so we don't need to check for that.
	else
	{
		PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}
void ACPPController::CancelBuilding(AActor* RequestingActor)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (RequestingActor && RequestingActor->IsA(ANomadicVehicle::StaticClass()))
	{
		if (ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(RequestingActor))
		{
			// In a match a site that is still being chosen is known to this machine only, so there is no order to cancel.
			const bool bIsStillChoosing = GetIsPreviewBuildingActive()
				&& M_NomadicVehicleSelectedForBuilding == NomadicVehicle && not FRTSOrderSession::HasPendingPlacement(*this);
			if (not FRTSPlayers::HasMatchRoles() || not bIsStillChoosing)
			{
				PlayerUnitOrderHelpers::FPlayerUnitSetting(*this, ERTSPlayerCommandType::SetUnitToIdle).SubmitTo(
					NomadicVehicle);
			}
			if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString("CancelBuilding: " + NomadicVehicle->GetName());
			}
			if (GetIsPreviewBuildingActive())
			{
				StopBuildingPreviewMode();
			}
		}
		else
		{
			RTSFunctionLibrary::PrintString("CancelBuilding: actor is not of nomadic base class!.");
		}
	}
	else
	{
		RTSFunctionLibrary::PrintString("CancelBuilding: No valid actor provided for canceling building.");
	}
}

// Called from W_BottomCenterUI upon clicking the convert to building button.
void ACPPController::ConstructBuilding(AActor* RequestingActor)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not RequestingActor || not RequestingActor->IsA(ANomadicVehicle::StaticClass()))
	{
		return;
	}
	if (ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(RequestingActor))
	{
		// The host refuses to idle a truck that does not build; in a match the placement order replaces the queue itself.
		if (not FRTSPlayers::HasMatchRoles())
		{
			PlayerUnitOrderHelpers::FPlayerUnitSetting(*this, ERTSPlayerCommandType::SetUnitToIdle).SubmitTo(
				NomadicVehicle);
		}
		if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("ConstructBuilding: " + NomadicVehicle->GetName());
		}
		M_NomadicVehicleSelectedForBuilding = NomadicVehicle;
		// If it is NOT the HQ converting to building THEN we need a build radius.
		const bool bUseBuildRadius = NomadicVehicle != M_PlayerHQ;
		StartNomadicBuildingPreview(NomadicVehicle->GetPreviewMesh(),
		                            EPlayerBuildingPreviewMode::NomadicPreviewMode,
		                            bUseBuildRadius,
		                            GetNomadicPreviewAttachments(NomadicVehicle));
		M_ActiveAbility = EAbilityID::IdCreateBuilding;
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::SelectTargetForNomadicBuilding, false, false);
		// Note that we do not call the MainGameUI to show the cancel button as this is already
		// completed by MainGameUI itself since this function is called from the MainGameUI.
	}
}

void ACPPController::StopNomadicPreviewPlacementForDestroyedVehicle(const ANomadicVehicle* DestroyedNomadicVehicle)
{
	if (DestroyedNomadicVehicle == nullptr)
	{
		return;
	}

	if (M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::NomadicPreviewMode
		|| M_NomadicVehicleSelectedForBuilding != DestroyedNomadicVehicle)
	{
		return;
	}

	M_NomadicVehicleSelectedForBuilding = nullptr;
	StopPreviewAndBuildingMode(false);
}

void ACPPController::ConvertBackToVehicle(AActor* RequestingActor)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (RequestingActor)
	{
		if (UShieldRailPlayerHQComponent::GetIsRooted(RequestingActor))
		{
			DisplayErrorText(NSLOCTEXT("ShieldRail", "HQStays", "The rails start here: this HQ stays"));
			return;
		}
		if (ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(RequestingActor))
		{
			constexpr bool bSetUnitToIdle = true;
			PlayerUnitOrderHelpers::FPlayerUnitOrder ConvertToVehicleOrder(
				*this, ERTSUnitOrderKind::ConvertToVehicle, bSetUnitToIdle);
			ConvertToVehicleOrder.SubmitTo(NomadicVehicle);
		}
	}
}

void ACPPController::CancelVehicleConversion(AActor* RequestingActor)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (RequestingActor)
	{
		if (ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(RequestingActor))
		{
			PlayerUnitOrderHelpers::FPlayerUnitSetting(*this, ERTSPlayerCommandType::SetUnitToIdle).SubmitTo(
				NomadicVehicle);
		}
	}
}

void ACPPController::TruckConverted(
	ANomadicVehicle* ConvertedTruck,
	const bool bConvertedToBuilding) const
{
	if (IsValid(M_MainGameUI))
	{
		M_MainGameUI->OnTruckConverted(ConvertedTruck, bConvertedToBuilding);
	}
}
void ACPPController::ExpandBuildingWithBxpAndStartPreview(
	const FBxpOptionData& BuildingExpansionTypeData,
	TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
	const int ExpansionSlotIndex,
	const bool bIsUnpacked_Preview_Expansion)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (!GetIsValidAsyncSpawner() || not BuildingExpansionOwner)
	{
		return;
	}
	// New building expansions always use the preview for placement first.
	// Note that there is also a specific enum value for unpacking Bxps that have instant placement.
	// Like origin and socket placements for those see RebuildPackedExpansion.
	// An origin or socket placement loaded for the first time will always use the preview.
	const EAsyncBxpLoadingType BxpLoadingType = bIsUnpacked_Preview_Expansion
		                                            ? EAsyncBxpLoadingType::AsyncLoadingPreviewPackedBxp
		                                            : EAsyncBxpLoadingType::AsyncLoadingNewBxp;
	// Do we need to reset any previous async request?
	if (M_AsyncBxpRequestState.M_Status != EAsyncBxpStatus::Async_NoRequest)
	{
		// Will stop the previous load request if the previously requested bxp was not loaded yet.
		// Also resets the previous request and building mode.
		StopBxpPreviewPlacementResetAsyncRequest(M_AsyncBxpRequestState.GetOwnerIfAlive(),
		                                         M_AsyncBxpRequestState.M_BxpLoadingType);
		RTSFunctionLibrary::ReportError(
			"Attempted to expand building while another expansion is in progress. Cancelling previous request.");
	}
	if (UStaticMesh* PreviewMesh = M_RTSAsyncSpawner->SyncGetBuildingExpansionPreviewMesh(
		BuildingExpansionTypeData.ExpansionType))
	{
		// Save the request.
		M_AsyncBxpRequestState.InitSuccessfulRequest(EAsyncBxpStatus::Async_SpawnedPreview_WaitForBuildingMesh,
		                                             ExpansionSlotIndex,
		                                             BuildingExpansionOwner,
		                                             BxpLoadingType);

		if (FRTSPlayers::HasMatchRoles())
		{
			M_AsyncBxpRequestState.OrderOption = uint8(BuildingExpansionTypeData.ExpansionType);
		}
		else
		{
			// Calls back to OnBxpSpawnedAsync when the loading is complete.
			M_RTSAsyncSpawner->AsyncSpawnBuildingExpansion(BuildingExpansionTypeData, BuildingExpansionOwner,
			                                               ExpansionSlotIndex,
			                                               BxpLoadingType);
		}

		UStaticMeshComponent* AttachToMesh = BuildingExpansionOwner->GetAttachToMeshComponent();
		FBxpConstructionData BxpConstructionData;
		// Performs a validity check on the provided construction rules for this bxp.
		BxpConstructionData.Init(
			BuildingExpansionTypeData.BxpConstructionRules,
			AttachToMesh,
			BuildingExpansionOwner->GetBxpExpansionRange(),
			BuildingExpansionOwner,
			ExpansionSlotIndex);;

		const FVector HostLocation = BuildingExpansionOwner->GetBxpOwnerLocation();

		// Only use build radius if we want to perform a free bxp placement.
		const bool bUseBuildRadius =
			BuildingExpansionTypeData.BxpConstructionRules.ConstructionType == EBxpConstructionType::Free;
		StartBxpBuildingPreview(
			PreviewMesh,
			bUseBuildRadius,
			HostLocation,
			BxpConstructionData);
		if (GetIsValidConstructionPreview())
		{
			CPPConstructionPreviewRef->ShowWeaponRangeOfExpansion(BuildingExpansionTypeData.ExpansionType);
		}
	}
	else
	{
		const FString BxpName = Global_GetBxpTypeEnumAsString(BuildingExpansionTypeData.ExpansionType);
		RTSFunctionLibrary::ReportError(
			"Could not load preview mesh for building expansion type: " + BxpName
			+ "\n See function ExpandBuildingWithType in CPPController.cpp"
			"\n Forgot to add mapping in AsyncRTSAssetsSpawner?");
	}
}

void ACPPController::OnClickedCancelBxpPlacement(
	const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner,
	const bool bIsPackedExpansion,
	const EBuildingExpansionType BxpType)
{
	if (bIsPackedExpansion && M_AsyncBxpRequestState.M_BxpLoadingType == EAsyncBxpLoadingType::AsyncLoadingNewBxp)
	{
		const FString Expected = Global_GetAsyncBxpLoadingTypeEnumAsString(
				EAsyncBxpLoadingType::AsyncLoadingPreviewPackedBxp) +
			"Or" + Global_GetAsyncBxpLoadingTypeEnumAsString(
				EAsyncBxpLoadingType::AsyncLoadingPackedBxpInstantPlacement);
		RTSFunctionLibrary::ReportError("Clicked to cancel a packed bxp but the async loading state is set to Loading"
			"new Bxp!!"
			"\n Expected : " + Expected);
	}
	StopBxpPreviewPlacementResetAsyncRequest(BuildingExpansionOwner, M_AsyncBxpRequestState.M_BxpLoadingType);
}

void ACPPController::RebuildPackedExpansion(const FBxpOptionData& BuildingExpansionTypeData,
                                            const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner,
                                            const int ExpansionSlotIndex)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (!GetIsValidAsyncSpawner() || not BuildingExpansionOwner)
	{
		return;
	}
	const bool bIsInstantPlacePackedExpansion =
		BuildingExpansionTypeData.BxpConstructionRules.ConstructionType == EBxpConstructionType::Socket
		|| BuildingExpansionTypeData.BxpConstructionRules.ConstructionType == EBxpConstructionType::AtBuildingOrigin;
	if (not bIsInstantPlacePackedExpansion)
	{
		// Start a packed expansion placement preview.
		ExpandBuildingWithBxpAndStartPreview(BuildingExpansionTypeData, BuildingExpansionOwner,
		                                     ExpansionSlotIndex, true);
		return;
	}

	// Do we need to reset any previous async request?
	if (M_AsyncBxpRequestState.M_Status != EAsyncBxpStatus::Async_NoRequest)
	{
		// Will stop the previous load request if the previously requested bxp was not loaded yet.
		// Also resets the previous request and building mode.
		StopBxpPreviewPlacementResetAsyncRequest(M_AsyncBxpRequestState.GetOwnerIfAlive(),
		                                         M_AsyncBxpRequestState.M_BxpLoadingType);
		RTSFunctionLibrary::ReportError(
			"Attempted to rebuild packed expansion while previous async request was active which is now cancelled.");
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* const Mesh = BuildingExpansionOwner->GetAttachToMeshComponent();
		if (not IsValid(Mesh))
		{
			return;
		}
		FRTSPlayerCommand Intent;
		Intent.Type = ERTSPlayerCommandType::StartBxpConstruction;
		Intent.Target.Actor = Cast<AActor>(BuildingExpansionOwner.GetObject());
		Intent.PieceIndex = ExpansionSlotIndex;
		Intent.CustomType = uint8(BuildingExpansionTypeData.ExpansionType);
		Intent.Location = Mesh->GetSocketLocation(BuildingExpansionTypeData.BxpConstructionRules.SocketName);
		FRTSOrderSession::SubmitIntent(*this, Intent);
		return;
	}
	constexpr EAsyncBxpLoadingType BxpLoadingType = EAsyncBxpLoadingType::AsyncLoadingPackedBxpInstantPlacement;
	// Save the request.
	M_AsyncBxpRequestState.InitSuccessfulRequest(EAsyncBxpStatus::Async_SpawnedPreview_WaitForBuildingMesh,
	                                             ExpansionSlotIndex,
	                                             BuildingExpansionOwner,
	                                             BxpLoadingType);

	// Calls back to OnBxpSpawnedAsync when the loading is complete.
	M_RTSAsyncSpawner->AsyncSpawnBuildingExpansion(BuildingExpansionTypeData, BuildingExpansionOwner,
	                                               ExpansionSlotIndex,
	                                               BxpLoadingType);
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::DisplayNotification(
			FText::FromString("start async loading of PackedBxp instant placement!"));
	}
}

#if RTS_WITH_MAP_TESTS
bool ACPPController::MapTest_GetIsBxpWaitingForPlacement() const
{
	return M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::BxpPreviewMode &&
		RTSFunctionLibrary::RTSIsValid(M_AsyncBxpRequestState.M_Expansion);
}

bool ACPPController::MapTest_PlaceLoadedBxpAtLocation(FVector& InClickedLocation)
{
	if (not MapTest_GetIsBxpWaitingForPlacement())
	{
		return false;
	}
	return PlaceBxpIfAsyncLoaded(InClickedLocation);
}

bool ACPPController::MapTest_GetIsFieldDefensePreviewActive() const
{
	return M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::FieldDefensePreviewMode;
}

bool ACPPController::MapTest_ClickFieldTrenchAt(const FVector& Location)
{
	if (M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::FieldTrenchPreviewMode)
	{
		return true;
	}
	FVector ClickedLocation = Location;
	if (TryPlaceBuilding(ClickedLocation))
	{
		StopPreviewAndBuildingMode(true);
		return true;
	}
	return false;
}

bool ACPPController::MapTest_GetIsMarqueeSelecting() const
{
	return HUDRef != nullptr && HUDRef->GetIsSelecting();
}

bool ACPPController::MapTest_ClickTrenchModificationAt(const FVector& Location)
{
	if (M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::TrenchModificationPreviewMode)
	{
		return true;
	}
	FVector ClickedLocation = Location;
	if (TryPlaceBuilding(ClickedLocation))
	{
		StopPreviewAndBuildingMode(true);
		return true;
	}
	return false;
}

bool ACPPController::MapTest_ClickBarbedWireAt(const FVector& Location)
{
	if (M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::BarbedWirePreviewMode)
	{
		return true;
	}
	FVector ClickedLocation = Location;
	if (TryPlaceBuilding(ClickedLocation))
	{
		StopPreviewAndBuildingMode(true);
		return true;
	}
	return false;
}

int32 ACPPController::MapTest_ConvertNomadicAt(ANomadicVehicle* NomadicTruck, const FVector& Location,
                                               bool& bOutNeededBuildRadius)
{
	constexpr int32 InvalidInput = 0;
	constexpr int32 Ordered = 1;
	constexpr int32 NotATruck = 2;
	constexpr int32 NoPreview = 3;
	constexpr int32 SpotRejected = 4;
	constexpr int32 ClickNotTaken = 5;
	bOutNeededBuildRadius = false;
	if (not IsValid(NomadicTruck) || not GetIsValidConstructionPreview())
	{
		return InvalidInput;
	}
	if (not NomadicTruck->GetIsInTruckMode())
	{
		return NotATruck;
	}
	SelectSingleUnitFromUI(NomadicTruck);
	ConstructBuilding(NomadicTruck);
	if (M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::NomadicPreviewMode)
	{
		return NoPreview;
	}
	bOutNeededBuildRadius = CPPConstructionPreviewRef->MapTest_GetNeedsBuildRadius();
	if (not CPPConstructionPreviewRef->MapTest_EvaluateNomadicPlacement(Location))
	{
		StopPreviewAndBuildingMode(false);
		return SpotRejected;
	}
	FVector ClickedLocation = Location;
	if (MapTest_ClickPlacementAndConfirm(ClickedLocation))
	{
		StopPreviewAndBuildingMode(true);
	}
	const bool bTookOrder = NomadicTruck->GetHasCommandInQueue(EAbilityID::IdCreateBuilding)
		|| not NomadicTruck->GetIsInTruckMode();
	return bTookOrder ? Ordered : ClickNotTaken;
}

bool ACPPController::MapTest_PlaceFieldDefenseAt(const FVector& Location, float& OutInclineDegrees, const bool bHoldShift)
{
	TGuardValue<bool> ShiftGuard(bIsHoldingShift, bHoldShift);
	OutInclineDegrees = 0.f;
	if (not MapTest_GetIsFieldDefensePreviewActive() || not GetIsValidConstructionPreview())
	{
		return false;
	}
	if (not CPPConstructionPreviewRef->MapTest_EvaluateFieldDefensePlacement(Location, OutInclineDegrees))
	{
		return false;
	}
	FVector ClickedLocation = Location;
	if (MapTest_ClickPlacementAndConfirm(ClickedLocation))
	{
		StopPreviewAndBuildingMode(true);
	}
	return true;
}

bool ACPPController::MapTest_ClickPlacementAndConfirm(FVector& ClickedLocation)
{
	if (TryPlaceBuilding(ClickedLocation))
	{
		return true;
	}
	if (not GetIsValidConstructionPreview() || not CPPConstructionPreviewRef->GetIsChoosingPlacementRotation())
	{
		return false;
	}
	// A rotatable preview took the first click as its spot; the cursor did not move, so the confirming click keeps
	// the facing.
	return TryPlaceBuilding(ClickedLocation);
}
#endif

#if RTS_WITH_SHIPPING_MAP_TESTS
void ACPPController::ShippingTest_ResumeStartGameFlow()
{
	ClickedStartGameButton();
}

bool ACPPController::ShippingTest_GetIsBxpPlacementPreviewActive() const
{
	if (M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::BxpPreviewMode)
	{
		return false;
	}

	if (not IsValid(CPPConstructionPreviewRef))
	{
		return false;
	}

	return CPPConstructionPreviewRef->ShippingTest_GetHasActivePreview();
}

bool ACPPController::ShippingTest_PlaceLoadedBxpAtLocation(FVector& InClickedLocation)
{
	if (GetIsValidConstructionPreview() &&
		not CPPConstructionPreviewRef->ShippingTest_PrimeBxpPlacementAtLocation(InClickedLocation))
	{
		return false;
	}

	return PlaceBxpIfAsyncLoaded(InClickedLocation);
}
#endif

void ACPPController::OnBxpSpawnedAsync(
	ABuildingExpansion* SpawnedBxp,
	TScriptInterface<IBuildingExpansionOwner> BxpOwner,
	const FBxpOptionData& BxpConstructionRulesAndType,
	const int ExpansionSlotIndex,
	const EAsyncBxpLoadingType BxpLoadingType)
{
	// The spawner's copy of the owner is not GC tracked; an owner destroyed during the load must not be called.
	if (not M_AsyncBxpRequestState.GetOwnerIfAlive())
	{
		BxpOwner = nullptr;
	}
	if (not SpawnedBxp)
	{
		RTSFunctionLibrary::ReportError("Something went wrong when async spawning the bxp"
			"\n Building mode and preview mode will be cancelled.");

		StopBxpPreviewPlacementResetAsyncRequest(BxpOwner, BxpLoadingType);
		return;
	}
	if (BxpOwner)
	{
		if (M_AsyncBxpRequestState.GetIsInstantPlacementRequest())
		{
			OnBxpSpawnedAsync_CheckInstantPlacement_ResetAsyncRequest(SpawnedBxp, BxpOwner,
			                                                          BxpConstructionRulesAndType,
			                                                          ExpansionSlotIndex);
			return;
		}
		const bool bIsPackedExpansion = M_AsyncBxpRequestState.GetIsPackedExpansionRequest();
		BxpOwner->OnBuildingExpansionCreated(SpawnedBxp, ExpansionSlotIndex, BxpConstructionRulesAndType,
		                                     bIsPackedExpansion, BxpOwner);
		// Loading is complete but request still there as we need to wait till the building is placed.
		M_AsyncBxpRequestState.M_Status = EAsyncBxpStatus::Async_BxpIsSpawned;
		M_AsyncBxpRequestState.M_Expansion = SpawnedBxp;
		if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
		{
			const FString BxpLoadingTypeString = Global_GetAsyncBxpLoadingTypeEnumAsString(BxpLoadingType);
		}
		return;
	}
	RTSFunctionLibrary::ReportError("Bxp owner is null!"
		"\n At function ACPPController::ONBxpSpawnedAsync in CPPController.cpp"
		"\n SpawnedBxp : " + SpawnedBxp->GetName() + " will be destroyed.");
	SpawnedBxp->Destroy();
	StopBxpPreviewPlacementResetAsyncRequest(BxpOwner, BxpLoadingType);
}

void ACPPController::OnBxpSpawnedAsync_CheckInstantPlacement_ResetAsyncRequest(
	ABuildingExpansion* SpawnedBxp, const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
	const FBxpOptionData& BxpConstructionRulesAndType, const int ExpansionSlotIndex)
{
	const bool bSuccess = OnBxpSpawnedAsync_InstantPlacement(
		SpawnedBxp, BxpOwner, BxpConstructionRulesAndType, ExpansionSlotIndex);
	if (not bSuccess)
	{
		RTSFunctionLibrary::ReportError("Failed instant place bxp after loading: will destroy the bxp!"
			"Not resetting any state on the Bxp Owner as the entry was never initialized.");
		if (SpawnedBxp)
		{
			SpawnedBxp->Destroy();
		}
	}
	// Reset the async request state.
	M_AsyncBxpRequestState.Reset();
}

bool ACPPController::OnBxpSpawnedAsync_InstantPlacement(
	ABuildingExpansion* SpawnedBxp,
	const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
	const FBxpOptionData& BxpConstructionRulesAndType,
	const int ExpansionSlotIndex) const
{
	if (not BxpOwner || not IsValid(BxpOwner->GetAttachToMeshComponent()) || not IsValid(SpawnedBxp))
	{
		RTSFunctionLibrary::ReportError("Attempted to instant place a packed bxp after loading (socket or origin) but"
			"the bxp, owner or attach to mesh was invalid!"
			"\n See OnBxpSpawnedAsync_InstantPlacement in CPPController.cpp");
		return false;
	}
	const EBxpConstructionType ConstructionType = BxpConstructionRulesAndType.BxpConstructionRules.ConstructionType;
	if (ConstructionType == EBxpConstructionType::Free || ConstructionType == EBxpConstructionType::None)
	{
		const FString BxpConstString = Global_GetBxpConstructionTypeEnumAsString(ConstructionType);
		RTSFunctionLibrary::ReportError(
			"Attempted to instant place packed bxp after async loading but the bxp construction type"
			"is not correct!"
			"\n Expected Socket or AtBuildingOrigin but got : " + BxpConstString +
			"\n See OnBxpSpawnedAsync_InstantPlacement in CPPController.cpp");
		return false;
	}
	FRotator BxpRotation = FRotator::ZeroRotator;
	FVector BxpLocation = FVector::ZeroVector;
	const FName SocketName = BxpConstructionRulesAndType.BxpConstructionRules.SocketName;
	if (BxpConstructionRulesAndType.BxpConstructionRules.ConstructionType == EBxpConstructionType::Socket)
	{
		if (SocketName == NAME_None)
		{
			RTSFunctionLibrary::ReportError("After loading an instant place bxp of type Socket attempted to be placed"
				"but the socket was not valid! Did this date not get propagated correctly from the BXP item?"
				"\n See OnBxpSpawnedAsync_InstantPlacement in CPPController.cpp");
			return false;
		}
		BxpLocation = BxpOwner->GetAttachToMeshComponent()->GetSocketLocation(SocketName);
		BxpRotation = BxpOwner->GetAttachToMeshComponent()->GetSocketRotation(SocketName);
		if (BxpLocation.IsNearlyZero())
		{
			RTSFunctionLibrary::ReportError(
				"The obtained socket location on the bxp owner's attach to mesh was nearly zero"
				"\n While the instant placement bxp was loaded with a correct socket name! Incorrect socket saved?"
				"\n See OnBxpSpawnedAsync_InstantPlacement in CPPController.cpp");
			return false;
		}
	}
	else
	{
		// Same as the first placement: origin expansions turn with their building mesh (yaw only).
		BxpRotation = FRotator(0.f, BxpOwner->GetAttachToMeshComponent()->GetComponentRotation().Yaw, 0.f);
		BxpLocation = BxpOwner->GetAttachToMeshComponent()->GetComponentLocation();
		if (BxpLocation.IsNearlyZero())
		{
			RTSFunctionLibrary::ReportError(
				"The obtained origin location on the bxp owner's attach to mesh was nearly zero"
				"\n See OnBxpSpawnedAsync_InstantPlacement");
			return false;
		}
	}
	// First init the entry.
	BxpOwner->OnBuildingExpansionCreated(SpawnedBxp, ExpansionSlotIndex, BxpConstructionRulesAndType,
	                                     true, BxpOwner);
	// Start the construction instantly. The router does not change the controller.
	FRTSPlayerCommand StartConstructionCommand;
	StartConstructionCommand.Type = ERTSPlayerCommandType::StartBxpConstruction;
	StartConstructionCommand.Target.Actor = SpawnedBxp;
	StartConstructionCommand.Location = BxpLocation;
	StartConstructionCommand.Rotation = BxpRotation;
	StartConstructionCommand.SocketName = SocketName;
	FRTSPlayerCommandResult StartConstructionResult;
	FRTSPlayerCommandRouter::Submit(
		const_cast<ACPPController&>(*this), StartConstructionCommand, StartConstructionResult);
	return true;
}
#include "RTS_Survival/Game/Net/Players/RTSLocalController.inl"
void ACPPController::ApplyEnemyDirectorUnitOverrides() const
{
	if (not GetIsValidAsyncSpawner())
	{
		return;
	}
	const AMissionManager* const MissionManager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(MissionManager))
	{
		return;
	}
	M_RTSAsyncSpawner->ApplyEnemyDirectorUnitOverrides(MissionManager->GetEnemyDirector());
}
void ACPPController::BeginPlay()
{
	Super::BeginPlay();
	if (bM_IsMainMenuController || (FRTSPlayers::HasMatchRoles() && not FRTSControllerBinding::Local(this)))
	{
		return;
	}
	BeginPlay_SetupRotationArrow();
	BeginPlay_SetupOutlineRules();
	BeginPlay_SetupPlayerAimAbility();
	BeginPlay_InitEscapeMenuHelper();
	BeginPlay_ApplySavedKeyBindings();
	BeginPlay_UseArrowCursor();
}
void ACPPController::BeginPlay_UseArrowCursor()
{
	// The game cursor is the plain arrow; armed abilities show the action cursor badge next to it instead of a
	// cursor type. Overrides the Blueprint's Hand default, which the removed ability cursors used to reset to the
	// arrow on the first right-click. DefaultMouseCursor too, as input re-initialisation copies it.
	DefaultMouseCursor = EMouseCursor::Default;
	CurrentMouseCursor = EMouseCursor::Default;
}
void ACPPController::BeginPlay_InitEscapeMenuHelper()
{
	M_PlayerEscapeMenuHelper.InitEscapeMenuHelper(this);
}
void ACPPController::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (FRTSStartGate::Matches && FRTSStartGate::Defer(*this, &ACPPController::PostInitializeComponents_SetupPlayer))
	{
		return;
	}
	PostInitializeComponents_SetupPlayer();
}



void ACPPController::BeginDestroy()
{
	Super::BeginDestroy();
}

void ACPPController::ClickedStartGameButton()
{
	if (not GetIsValidPlayerStartGameControlComponent())
	{
		return;
	}

	PlayerStartGameControlComponent->PlayerStartedGame();
}

void ACPPController::UseControlGroup(const int32 GroupIndex)
{
	MarkPDMergeSelectionInput();
	if (not GetIsValidPlayerControlGroupManager())
	{
		return;
	}
	AActor* NewActorTypeAddedByGroup = nullptr;
	const ESelectionChangeAction Action = M_PlayerControlGroupManager->UseControlGroup(
		GroupIndex, bIsHoldingShift, bIsHoldingControl, NewActorTypeAddedByGroup);
	UpdateUIForSelectionAction(Action, NewActorTypeAddedByGroup);
}

void ACPPController::UseControlGroupFromUI(const int32 GroupIndex)
{
	UseControlGroup(GroupIndex);
}

void ACPPController::MoveCameraToControlGroup(const int32 GroupIndex)
{
	if (not GetIsValidPlayerControlGroupManager())
	{
		return;
	}
	bool bIsValidLocation;
	const FVector GroupLocation = M_PlayerControlGroupManager->GetControlGroupLocation(GroupIndex, bIsValidLocation);
	if (bIsValidLocation)
	{
		FocusCameraOnLocation(GroupLocation);
	}
}

void ACPPController::OnActionButtonShortCut(const int32 Index)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not GetIsValidGameUIController())
	{
		return;
	}
	ActivateActionButton(Index);
}

void ACPPController::SetModifierCameraMovementSpeed(const float NewSpeed)
{
	if (not GetIsValidPlayerCameraController())
	{
		return;
	}
	M_PlayerCameraController->SetModifierCameraMovementSpeed(NewSpeed);
}

void ACPPController::SetCameraMovementSpeedMultiplier(const float NewMultiplier)
{
	if (not GetIsValidPlayerCameraController())
	{
		return;
	}

	M_PlayerCameraController->SetCameraMovementSpeedMultiplier(NewMultiplier);
}

void ACPPController::SetCameraPanSpeedMultiplier(const float NewMultiplier)
{
	M_CameraPanSpeedMultiplier = FMath::Clamp(
		NewMultiplier,
		RTSGameUserSettingsRanges::MinCameraPanSpeedMultiplier,
		RTSGameUserSettingsRanges::MaxCameraPanSpeedMultiplier
	);
}

float ACPPController::GetCameraPanSpeed()
{
	const UPlayerCameraController* const PlayerCameraController = GetValidPlayerCameraController();
	if (PlayerCameraController == nullptr)
	{
		return FRTSCameraTuningSettings().M_CameraPanSpeed * M_CameraPanSpeedMultiplier;
	}
	return PlayerCameraController->GetCameraPanSpeed() * M_CameraPanSpeedMultiplier;
}

float ACPPController::GetCameraPitchLimit()
{
	const UPlayerCameraController* const PlayerCameraController = GetValidPlayerCameraController();
	if (PlayerCameraController == nullptr)
	{
		return FRTSCameraTuningSettings().M_CameraPitchLimit;
	}
	return PlayerCameraController->GetCameraPitchLimit();
}

void ACPPController::SecondaryClickStart()
{
	if (IsInspectingAlly())
	{
		return;
	}
	// Reset first so a release that never arrived (focus loss) cannot swallow a later click.
	bM_IsSecondaryReleaseConsumedByCancel = false;
	const bool bCancelledGlobalAbility = TryCancelActiveGlobalAbility();
	const bool bCancelledActionButton = TryCancelActiveActionButton();
	if (bCancelledGlobalAbility || bCancelledActionButton)
	{
		// The release is swallowed, so it cannot end these modes; this click ends them now.
		EndPlacementAndSellModesOnCancelClick();
		bM_IsSecondaryReleaseConsumedByCancel = true;
		return;
	}
	if (GetIsValidSellModeComponent() && M_SellModeComponent->TryHandleSecondaryClickStart())
	{
		return;
	}
	// This captures the primary click for formation widget creation.
	M_PrimaryClickContext = ERTSPrimaryClickContext::SecondaryActive;
	// Get current mouse position in screen space.
	FVector2D MouseScreenPosition;
	GetMousePosition(MouseScreenPosition.X, MouseScreenPosition.Y);

	// Get the current projected mouse location on the landscape.
	FHitResult HitResult;
	if (GetHitResultUnderCursorOrHealthBar(HitResult))
	{
		M_SecondaryStartMouseProjectedLocation = HitResult.Location;
		M_SecondaryStartClickedActor = HitResult.GetActor();
		PlayerRotationArrow.InitRotationArrowAction(MouseScreenPosition, HitResult.Location,
		                                            GetRotationArrowArcSettings());
		// Once the arrow appears it also shapes the formation the preview shows: its facing and its front width.
		TryBeginFormationArrowDrag(HitResult);
	}
	else
	{
		M_SecondaryStartMouseProjectedLocation = FVector::Zero();
		M_SecondaryStartClickedActor = nullptr;
	}
}

void ACPPController::SecondaryClick()
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (bM_IsSecondaryReleaseConsumedByCancel)
	{
		// The press cancelled an armed action; this click must not also become an order for the clicked actor.
		bM_IsSecondaryReleaseConsumedByCancel = false;
		return;
	}
	if (GetIsValidSellModeComponent() && M_SellModeComponent->TryConsumeSecondaryClickRelease())
	{
		// The press ended the sell mode; its release must not also command or deselect.
		return;
	}
	// Sets primary click back to regular if no formation widget was started.
	OnSecondaryClickFinished_CheckPrimaryClickContext();
	EnsureSelectionsAreRTSValid();
	PlayerRotationArrow.StopRotationArrow();
	// The arrow drag only lives for this click; whichever way the click is handled below, it is gone afterwards.
	ON_SCOPE_EXIT
	{
		if (GetIsValidFormationMovePreview())
		{
			M_FormationMovePreview->EndDrag();
		}
	};
	if (GetIsPreviewBuildingActive())
	{
		const bool bTookBackTrackPoint = IsValid(M_ShieldRailPlacement) && M_ShieldRailPlacement->TryTakeBackPoint();
		if (bTookBackTrackPoint || TryStepBackPlacementRotation())
		{
			return;
		}
		// as building mode was active there still wasn't a valid building location provided for the vehicle.
		// there is also no preview set on the vehicle so we only need to terminate the construction preview model.
		StopBuildingPreviewMode();
		return;
	}
	// Armed between press and release (hotkey while holding): still only cancel.
	if (TryCancelActiveActionButton())
	{
		return;
	}
	bool bHitGameObj = false;
	M_InitMousePosGameLeftClick = GetCursorWorldPosition(DeveloperSettings::UIUX::SightDistanceMouse, bHitGameObj);
	FVector MouseProjectedLocation;
	AActor* ClickedActor;
	const bool bHit = GetSecondaryClickHitActorAndLocation(ClickedActor, MouseProjectedLocation);
	ESelectionChangeAction SelectionAction = ESelectionChangeAction::SelectionInvariant;
	if (not bHit || not ClickedActor)
	{
		// Only reset if nothing was hit with a regular or control-click.
		SelectionAction = bIsHoldingShift
			                  ? ESelectionChangeAction::SelectionInvariant
			                  : ESelectionChangeAction::FullResetSelection;
		UpdateUIForSelectionAction(SelectionAction, ClickedActor);
		return;
	}
	ChangeClickedActorIfIsChildActor(ClickedActor);
	// If we do not hold any of these buttons and the clicked actor is selectable then we want to move to the selectable
	// actor instead.
	const bool bIsAddingOrRemovingFromSelection = bIsHoldingControl || bIsHoldingShift;
	if (bIsAddingOrRemovingFromSelection && GetIsClickedUnitSelectable(ClickedActor))
	{
		// We play the voice line of the new actor; not the primary.
		UpdateUIForSelectionAction(ClickUnit_GetSelectionAction(ClickedActor), ClickedActor);
		return;
	}
	if (IsAnyUnitSelected())
	{
		const bool bIsGround = not GetIsClickedUnitSelectable(ClickedActor);
		if (bIsGround && not IsInspectingAlly() && IsValid(M_ShieldRailControls))
		{
			M_ShieldRailControls->TryOrderGunCars(TArray<AActor*>(TSelectedActorsMasters), MouseProjectedLocation);
		}
		ExecuteCommandsForEachUnitSelected(ClickedActor, MouseProjectedLocation);
	}
}

void ACPPController::IssueMiniMapMoveOrder(const FVector& GroundLocation)
{
	if (IsInspectingAlly())
	{
		return;
	}
	// World clicks do not trigger while paused (the secondary click action is not TriggerWhenPaused); the minimap,
	// whose tactical view opens under a pause, follows that.
	if (GetIsGameOnPause())
	{
		return;
	}
	// The same modes a world right click ends first; the click then gives no order.
	if (TryCancelActiveGlobalAbility())
	{
		return;
	}
	if (GetIsSellModeActive())
	{
		if (GetIsValidSellModeComponent())
		{
			M_SellModeComponent->TryHandleSecondaryClickStart();
			M_SellModeComponent->TryConsumeSecondaryClickRelease();
		}
		return;
	}
	if (GetIsPreviewBuildingActive())
	{
		if (not TryStepBackPlacementRotation())
		{
			StopBuildingPreviewMode();
		}
		return;
	}
	// An armed action button is cancelled by the click, like a world right click; no move order follows.
	if (TryCancelActiveActionButton())
	{
		return;
	}
	EnsureSelectionsAreRTSValid();
	if (not IsAnyUnitSelected())
	{
		return;
	}
	// No clicked actor decodes to a movement order (or a rally point move for a selected trainer).
	FVector OrderLocation = GroundLocation;
	const TOptional<ECommandType> GivenCommand = ExecuteCommandsForEachUnitSelected(nullptr, OrderLocation);
	URTSCombatPingSubsystem* const CombatPingSubsystem = GetWorld()->GetSubsystem<URTSCombatPingSubsystem>();
	if (not GivenCommand.IsSet() || not IsValid(CombatPingSubsystem))
	{
		return;
	}
	// The clicked spot, not OrderLocation: giving the order may move that onto the navmesh, away from the cursor.
	CombatPingSubsystem->ShowMapOrder(GivenCommand.GetValue() == ECommandType::MoveRallyPoint
		                                  ? ERTSMapOrderKind::RallyPoint
		                                  : ERTSMapOrderKind::Move, GroundLocation);
}


void ACPPController::PrimaryClick()
{
#if RTS_WITH_MAP_TESTS
	if (URTSSelectionPlayCheckSubsystem::TryCountClick())
	{
		return;
	}
#endif
	if (GetIsValidMainMenu())
	{
		if (M_MainGameUI->CLoseOptionUIOnLeftClick())
		{
			// click consumed by closing.
			return;
		}
	}
	switch (M_PrimaryClickContext)
	{
	case ERTSPrimaryClickContext::None:
		RTSFunctionLibrary::ReportError("NONE Primary click state on cpp controller");
		break;
	case ERTSPrimaryClickContext::RegularPrimaryClick:
		RegularPrimaryClick();
		break;
	case ERTSPrimaryClickContext::SecondaryActive:
		PrimaryClickWhileSecondaryActive();
		break;
	case ERTSPrimaryClickContext::FormationTypePrimaryClick:
		PrimaryClickFormationWidget();
		break;
	}
}


void ACPPController::RotateLeft()
{
	if (IsValid(M_ShieldRailPlacement) && M_ShieldRailPlacement->GetIsPlacing())
	{
		M_ShieldRailPlacement->Rotate(false);
		return;
	}
	if (CPPConstructionPreviewRef)
	{
		CPPConstructionPreviewRef->RotatePreviewCounterclockwise();
	}
}

void ACPPController::RotateRight()
{
	if (IsValid(M_ShieldRailPlacement) && M_ShieldRailPlacement->GetIsPlacing())
	{
		M_ShieldRailPlacement->Rotate(true);
		return;
	}
	if (CPPConstructionPreviewRef)
	{
		CPPConstructionPreviewRef->RotatePreviewClockwise();
	}
}

FRotationArrowArcSettings ACPPController::GetRotationArrowArcSettings()
{
	EnsureSelectionsAreRTSValid();
	FRotationArrowArcSettings ArcSettings;
	const int32 SelectedUnitCount = TSelectedSquadControllers.Num()
		+ TSelectedPawnMasters.Num()
		+ TSelectedActorsMasters.Num();
	if (SelectedUnitCount != 1)
	{
		return ArcSettings;
	}

	if (TSelectedSquadControllers.Num() == 1)
	{
		const ATeamWeaponController* TeamWeaponController = Cast<ATeamWeaponController>(
			TSelectedSquadControllers[0]);
		if (not IsValid(TeamWeaponController))
		{
			return ArcSettings;
		}

		ArcSettings.ArcAngle = TeamWeaponController->GetTeamWeaponArc();
		ArcSettings.WeaponRange = TeamWeaponController->GetTeamWeaponRange();
		return ArcSettings;
	}

	if (TSelectedPawnMasters.Num() != 1)
	{
		return ArcSettings;
	}

	const ATankMaster* TankMaster = Cast<ATankMaster>(TSelectedPawnMasters[0]);
	TryGetTankRotationArrowArcSettings(TankMaster, ArcSettings);
	return ArcSettings;
}

bool ACPPController::TryGetTankRotationArrowArcSettings(
	const ATankMaster* TankMaster,
	FRotationArrowArcSettings& OutArcSettings) const
{
	OutArcSettings = FRotationArrowArcSettings();
	if (not IsValid(TankMaster))
	{
		return false;
	}

	for (ACPPTurretsMaster* Turret : TankMaster->GetTurrets())
	{
		if (not IsValid(Turret))
		{
			continue;
		}

		const TArray<UWeaponState*> TurretWeapons = Turret->GetWeapons();
		TryUpdateRotationArrowMainWeaponSettingsFromWeapons(TurretWeapons, OutArcSettings);
	}

	return OutArcSettings.ArcAngle > 0.0f && OutArcSettings.WeaponRange > 0.0f;
}

void ACPPController::TryUpdateRotationArrowMainWeaponSettingsFromWeapons(
	const TArray<UWeaponState*>& Weapons,
	FRotationArrowArcSettings& InOutArcSettings) const
{
	for (const UWeaponState* WeaponState : Weapons)
	{
		if (not IsValid(WeaponState))
		{
			continue;
		}

		const float WeaponRange = WeaponState->GetRange();
		if (WeaponRange <= InOutArcSettings.WeaponRange)
		{
			continue;
		}

		InOutArcSettings.ArcAngle = WeaponState->GetTurretYawLimit();
		InOutArcSettings.WeaponRange = WeaponRange;
	}
}

bool ACPPController::GetIsValidPlayerAimAbilityActor() const
{
	if (not IsValid(M_PlayerAimAbility))
	{
		RTSFunctionLibrary::ReportError("PlayerAimAbility is not valid on CPPController!");
		return false;
	}
	return true;
}

bool ACPPController::GetIsValidPlayerAimAbilityClass() const
{
	if (IsValid(M_PlayerAimAbilityClass))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_PlayerAimAbilityClass",
		"GetIsValidPlayerAimAbilityClass",
		this
	);

	return false;
}

void ACPPController::UpdateAimAbilityAtCursorProjection(const float DeltaTime, const FHitResult& CursorProjection) const
{
	const float AimAbilityRotationClampDegrees = 20.0f;

	if (not bM_HasInitializedPlayerAimAbility)
	{
		// Note: no error report as first few ticks it might still need spawning.
		return;
	}
	if (not GetIsValidPlayerAimAbilityActor())
	{
		return;
	}
	if (not M_PlayerAimAbility->IsPlayerAimActive())
	{
		// No ability with aim cursor.
		return;
	}
	if (M_PlayerAimAbility->IsAreaAimActive())
	{
		// Global abilities need no selection, and a strip is placed by its own two ends.
		M_PlayerAimAbility->UpdateGlobalAbilityArea(CursorProjection.Location);
		return;
	}
	M_PlayerAimAbility->SetActorLocation(CursorProjection.Location);
	// No-op unless a grenade is aimed; every selected squad gets the order, so every one is previewed.
	M_PlayerAimAbility->UpdateGrenadeThrowPreview(CursorProjection.Location, TSelectedSquadControllers);
	const AActor* PrimarySelectedUnit = nullptr;
	if (GetIsValidGameUIController())
	{
		PrimarySelectedUnit = M_GameUIController->GetPrimarySelectedUnit();
	}
	if (not IsValid(PrimarySelectedUnit))
	{
		return;
	}
	const FVector SurfaceNormal = CursorProjection.ImpactNormal.GetSafeNormal();
	if (SurfaceNormal.IsNearlyZero())
	{
		const FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(
			PrimarySelectedUnit->GetActorLocation(), CursorProjection.Location);
		FRotator AimRotation = LookAtRotation;
		AimRotation.Pitch = 0.f;
		AimRotation.Roll = 0.f;
		M_PlayerAimAbility->SetActorRotation(AimRotation);
		return;
	}
	const FVector UnitToCursor = CursorProjection.Location - PrimarySelectedUnit->GetActorLocation();
	FVector ForwardOnSurface = FVector::VectorPlaneProject(UnitToCursor, SurfaceNormal);
	if (ForwardOnSurface.IsNearlyZero())
	{
		FVector FallbackForward = FVector::CrossProduct(SurfaceNormal, FVector::RightVector);
		if (FallbackForward.IsNearlyZero())
		{
			FallbackForward = FVector::CrossProduct(SurfaceNormal, FVector::ForwardVector);
		}
		ForwardOnSurface = FallbackForward;
	}
	ForwardOnSurface = ForwardOnSurface.GetSafeNormal();
	FRotator AimRotation = UKismetMathLibrary::MakeRotFromXZ(ForwardOnSurface, SurfaceNormal);
	AimRotation.Pitch = FMath::Clamp(AimRotation.Pitch, -AimAbilityRotationClampDegrees,
	                                 AimAbilityRotationClampDegrees);
	AimRotation.Roll = FMath::Clamp(AimRotation.Roll, -AimAbilityRotationClampDegrees,
	                                AimAbilityRotationClampDegrees);
	M_PlayerAimAbility->SetActorRotation(AimRotation);
}

void ACPPController::DetermineShowAimAbilityAtCursorProjection(const EAbilityID AbilityJustActivated,
                                                               const int32 AbilitySubtype)
{
	if (not GetIsValidPlayerAimAbilityActor() || not GetIsValidGameUIController())
	{
		return;
	}
	AActor* PrimarySelectedUnit = M_GameUIController->GetPrimarySelectedUnit();
	if (AbilityJustActivated == EAbilityID::IdAimAbility)
	{
		const UAimAbilityComponent* AimAbilityComponent = FAbilityHelpers::GetHasAimAbilityComponent(
			static_cast<EAimAbilityType>(AbilitySubtype), PrimarySelectedUnit);
		if (not IsValid(AimAbilityComponent))
		{
			M_PlayerAimAbility->HideRadius();
			return;
		}
	}

	if (AbilityJustActivated == EAbilityID::IdAttachedWeapon)
	{
		const UAttachedWeaponAbilityComponent* AbilityComponent = FAbilityHelpers::GetAttachedWeaponAbilityComponent(
			static_cast<EAttachWeaponAbilitySubType>(AbilitySubtype), PrimarySelectedUnit);
		if (not IsValid(AbilityComponent))
		{
			M_PlayerAimAbility->HideRadius();
			return;
		}
	}
	M_PlayerAimAbility->DetermineShowAimRadiusForAbility(AbilityJustActivated, AbilitySubtype,
	                                                     PrimarySelectedUnit);
}

void ACPPController::BeginPlay_SetupPlayerAimAbility()
{
	if (not GetIsValidPlayerAimAbilityClass())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World is invalid in BeginPlay_SetupPlayerAimAbility.");
		return;
	}
	FTransform DefaultTransform = FTransform::Identity;
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Owner = this;
	M_PlayerAimAbility = World->SpawnActor<APlayerAimAbility>(
		M_PlayerAimAbilityClass, DefaultTransform, SpawnParams);
	bM_HasInitializedPlayerAimAbility = true;
	// Error check.
	if (GetIsValidPlayerAimAbilityActor())
	{
		M_PlayerAimAbility->InitPlayerAimAbility(this);
	}
}

bool ACPPController::GetFieldConstructionCandidateData(
	AActor* CandidateActor,
	const EFieldConstructionType ConstructionType,
	UFieldConstructionAbilityComponent*& OutFieldConstructionComp,
	int32& OutQueuedConstructionCount) const
{
	OutFieldConstructionComp = nullptr;
	OutQueuedConstructionCount = 0;

	if (not IsValid(CandidateActor))
	{
		return false;
	}

	if (M_FieldConstructionCandidate.GetIsExcludedCandidateActor(CandidateActor))
	{
		return false;
	}

	UFieldConstructionAbilityComponent* const FoundAbilityComp =
		FAbilityHelpers::GetHasFieldConstructionAbility(CandidateActor, ConstructionType);
	if (not IsValid(FoundAbilityComp))
	{
		return false;
	}

	ICommands* const CommandInterface = Cast<ICommands>(CandidateActor);
	if (CommandInterface == nullptr)
	{
		return false;
	}


	OutQueuedConstructionCount = CommandInterface->GetQueuedFieldConstructionCommandCount(ConstructionType);
	OutFieldConstructionComp = FoundAbilityComp;
	return true;
}

void ACPPController::TryUpdateBestFieldConstructionCandidate(
	AActor* CandidateActor,
	const EFieldConstructionType ConstructionType,
	AActor*& InOutBestCandidateActor,
	UFieldConstructionAbilityComponent*& InOutBestCandidateAbilityComp,
	int32& InOutBestQueuedConstructionCount) const
{
	UFieldConstructionAbilityComponent* CandidateAbilityComp = nullptr;
	int32 CandidateQueuedConstructionCount = 0;
	if (not GetFieldConstructionCandidateData(
		CandidateActor, ConstructionType, CandidateAbilityComp, CandidateQueuedConstructionCount))
	{
		return;
	}

	if (CandidateQueuedConstructionCount >= InOutBestQueuedConstructionCount)
	{
		return;
	}

	InOutBestQueuedConstructionCount = CandidateQueuedConstructionCount;
	InOutBestCandidateActor = CandidateActor;
	InOutBestCandidateAbilityComp = CandidateAbilityComp;
}

AActor* ACPPController::GetNewFieldConstructionCandidate(
	UFieldConstructionAbilityComponent*& OutFieldConstructionComp,
	const EFieldConstructionType ConstructionType)
{
	OutFieldConstructionComp = nullptr;

	EnsureSelectionsAreRTSValid();

	AActor* BestCandidateActor = nullptr;
	UFieldConstructionAbilityComponent* BestCandidateAbilityComp = nullptr;
	int32 BestQueuedConstructionCount = TNumericLimits<int32>::Max();

	for (AActor* const EachSquad : TSelectedSquadControllers)
	{
		TryUpdateBestFieldConstructionCandidate(
			EachSquad, ConstructionType, BestCandidateActor, BestCandidateAbilityComp, BestQueuedConstructionCount);
	}

	for (AActor* const EachPawn : TSelectedPawnMasters)
	{
		TryUpdateBestFieldConstructionCandidate(
			EachPawn, ConstructionType, BestCandidateActor, BestCandidateAbilityComp, BestQueuedConstructionCount);
	}

	for (AActor* const EachActor : TSelectedActorsMasters)
	{
		TryUpdateBestFieldConstructionCandidate(
			EachActor, ConstructionType, BestCandidateActor, BestCandidateAbilityComp, BestQueuedConstructionCount);
	}

	OutFieldConstructionComp = BestCandidateAbilityComp;
	return BestCandidateActor;
}


void ACPPController::HandleBxpPlacementVoiceLine(const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
                                                 const EBuildingExpansionType BxpType) const
{
	if (not IsValid(BxpOwner.GetObject()))
	{
		return;
	}
	const EBxpOptionSection BxpOptionSection = BxpOwner->GetBxpOptionTypeFromBxpType(BxpType);
	EAnnouncerVoiceLineType VoiceLineType = FRTS_VoiceLineHelpers::GetAnnouncerForBxp(BxpOptionSection);
	PlayAnnouncerVoiceLine(VoiceLineType, true, false);
}

void ACPPController::RegularPrimaryClick()
{
	FHitResult HitUnderCursor;
	const bool bHit = GetHitResultUnderCursorOrHealthBar(HitUnderCursor);
	const bool bMergeTargeting = bM_IsActionButtonActive && PDMergeUI::IsPanelAbility(M_ActiveAbility);
	if (not bHit)
	{
		if (bMergeTargeting)
		{
			HandlePDMergeClick(nullptr);
			DeactivateActionButton();
		}
		return;
	}
	if (not bMergeTargeting)
	{
		MarkPDMergeSelectionInput();
	}

	EnsureSelectionsAreRTSValid();
	AActor* ClickedActor = HitUnderCursor.GetActor();
	ChangeClickedActorIfIsChildActor(ClickedActor);
	const bool bAsksRailBase = IsValid(M_ShieldRailControls) && not IsInspectingAlly();
	if (bAsksRailBase && GetIsSellModeActive() && M_ShieldRailControls->TrySellPlate(HitUnderCursor.Location))
	{
		return;
	}
	// Before the selection proxy: the sell mode sells the structure it outlined under the cursor (see its tick).
	if (GetIsValidSellModeComponent()
		&& M_SellModeComponent->TryHandlePrimaryClick(ClickedActor, HitUnderCursor.GetComponent()))
	{
		return;
	}
	ChangeClickedActorIfHasSelectionProxy(ClickedActor);
	FVector ClickedLocation = HitUnderCursor.Location;

	if (TryHandleActiveGlobalAbilityPrimaryClick(ClickedLocation))
	{
		return;
	}
	if (bMergeTargeting && not GetIsPreviewBuildingActive())
	{
		HandlePDMergeClick(&HitUnderCursor);
		DeactivateActionButton();
		return;
	}
	// Neither a unit nor another click that was asked for: a cut in the track is repaired.
	const bool bIsPlainGround = not GetIsPreviewBuildingActive() && not GetIsClickedUnitSelectable(ClickedActor);
	if (bAsksRailBase && bIsPlainGround && M_ShieldRailControls->TryRepair(ClickedLocation))
	{
		return;
	}

	if (not IsAnyUnitSelected())
	{
		if (TryHandleDoubleSelectionOfOnScreenAlliedUnits(ClickedActor))
		{
			return;
		}
		// Possibly add allied unit to selection.
		UpdateUIForSelectionAction(ClickUnit_GetSelectionAction(ClickedActor), ClickedActor);
		return;
	}

	if (GetIsPreviewBuildingActive())
	{
		if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("In building mode trying to place building!", FColor::Blue);
		}

		if (TryPlaceBuilding(ClickedLocation))
		{
			StopPreviewAndBuildingMode(true);
			if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString("Finished Buildingmode!", FColor::Red);
			}
		}
		return;
	}
	if (bM_IsActionButtonActive)
	{
		// Execute specific ActionButton logic depending on active ability.
		bM_IsActionButtonActive = !ExecuteActionButtonSecondClick(ClickedActor, ClickedLocation);
		if (!bM_IsActionButtonActive)
		{
			DeactivateActionButton();
		}
	}
	else
	{
		if (TryHandleDoubleSelectionOfOnScreenAlliedUnits(ClickedActor))
		{
			return;
		}
		// Possibly add allied unit to selection.
		UpdateUIForSelectionAction(ClickUnit_GetSelectionAction(ClickedActor), ClickedActor);
	}
	if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
	{
		if (IsValid(ClickedActor))
		{
			RTSFunctionLibrary::PrintString("clicked actor: " + ClickedActor->GetName(), FColor::Blue);
		}
		else
		{
			RTSFunctionLibrary::PrintString("clicked actor is not valid at PrimaryClick()", FColor::Red);
		}
	}
}

bool ACPPController::TryHandleDoubleSelectionOfOnScreenAlliedUnits(AActor* ClickedActor)
{
	if (not GetIsClickedUnitSelectable(ClickedActor))
	{
		return false;
	}

	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}

	const double CurrentTimeSeconds = World->GetTimeSeconds();
	const bool bClickedSameAlliedActor = M_DoubleSelectionDetection.M_LastClickedAlliedActor.Get() == ClickedActor;
	const bool bWithinDoubleClickWindow =
		(CurrentTimeSeconds - M_DoubleSelectionDetection.M_LastClickedTimeSeconds) <=
		FDoubleSelectionDetection::DoubleClickSelectionWindowSeconds;

	M_DoubleSelectionDetection.M_LastClickedAlliedActor = ClickedActor;
	M_DoubleSelectionDetection.M_LastClickedTimeSeconds = CurrentTimeSeconds;

	if (not bClickedSameAlliedActor || not bWithinDoubleClickWindow)
	{
		return false;
	}

	SelectOnScreenUnitsOfSameTypeAs(ClickedActor);
	return true;
}

void ACPPController::PrimaryClickWhileSecondaryActive()
{
	// The formation picker is no longer opened from here: holding secondary and dragging shapes the formation.
	// The click is still consumed, so it cannot select or deselect anything in the middle of a drag.
}

void ACPPController::PrimaryClickFormationWidget()
{
	if (not GetIsValidFormationController())
	{
		// Reset to prevent consuming clicks forever.
		M_PrimaryClickContext = ERTSPrimaryClickContext::RegularPrimaryClick;
		M_PrimaryClickContext = ERTSPrimaryClickContext::RegularPrimaryClick;
		RTSFunctionLibrary::DisplayNotification(FText::FromString("The primary click for the formation picker failed"
			"and the context was reset to regular primary click. "));
		return;
	}
	FVector2D MouseScreenPosition;
	if (not GetMousePosition(MouseScreenPosition.X, MouseScreenPosition.Y))
	{
		RTSFunctionLibrary::ReportError("Failed to get mouse position to pick formation.");
		return;
	}
	M_FormationController->PrimaryClickPickFormation(MouseScreenPosition);
	// Reset.
	M_PrimaryClickContext = ERTSPrimaryClickContext::RegularPrimaryClick;
}

void ACPPController::OnSecondaryClickFinished_CheckPrimaryClickContext()
{
	if (M_PrimaryClickContext == ERTSPrimaryClickContext::SecondaryActive)
	{
		// Secondary was active but not used to start formation widget; resume regular primary click context.
		M_PrimaryClickContext = ERTSPrimaryClickContext::RegularPrimaryClick;
	}
}

void ACPPController::RebuildGameUIHierarchy()
{
	if (not GetIsValidGameUIController() || not GetIsValidCommandTypeDecoder())
	{
		return;
	}
	M_GameUIController->RebuildGameUIHierarchy(&TSelectedPawnMasters, &TSelectedSquadControllers,
	                                           &TSelectedActorsMasters);

	M_CommandTypeDecoder->ResetAllPlacementEffects();
	M_CommandTypeDecoder->SpawnPlacementEffectsForPrimarySelected(
		M_GameUIController->GetPrimarySelectedUnitType(),
		M_GameUIController->GetPrimarySelectedUnit());
}

void ACPPController::Internal_MarqueeFullSelectionReset_UpdateArraysAndDecals(
	const TArray<ASquadUnit*>& MarqueeSquadUnits,
	const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
	const TArray<ASelectablePawnMaster*>& MarqueeSelectablePawns)
{
	// empty & deselect
	ResetSelectionArrays();
	TSelectedActorsMasters = MarqueeSelectableActors;
	TSelectedPawnMasters = MarqueeSelectablePawns;
	for (const auto EachSquadUnit : MarqueeSquadUnits)
	{
		if (IsValid(EachSquadUnit))
		{
			TSelectedSquadControllers.AddUnique(EachSquadUnit->GetSquadControllerChecked());
		}
	}
	// Ensure all the saved pointers are valid.
	EnsureSelectionsAreRTSValid();
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		EachSquad->SetSquadSelected(true);
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		EachPawn->SetUnitSelected(true);
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		EachActor->SetUnitSelected(true);
	}
}

ESelectionChangeAction ACPPController::Internal_MarqueeAddValidUniqueUnitsToSelection_UpdateArraysAndDecals(
	const TArray<ASquadUnit*>& MarqueeSquadUnits,
	const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
	const TArray<ASelectablePawnMaster*>& MarqueeSelectablePawns)
{
	const TSet<FTrainingOption> TypesBefore = FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters,
		TSelectedSquadControllers, TSelectedActorsMasters);
	for (const auto EachSquadUnit : MarqueeSquadUnits)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquadUnit))
		{
			continue;
		}
		if (EachSquadUnit->GetSquadControllerChecked() && not TSelectedSquadControllers.Contains(
			EachSquadUnit->GetSquadControllerChecked()))
		{
			TSelectedSquadControllers.Add(EachSquadUnit->GetSquadControllerChecked());
			EachSquadUnit->GetSquadControllerChecked()->SetSquadSelected(true);
		}
	}
	for (auto EachSelectableActor : MarqueeSelectableActors)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectableActor))
		{
			continue;
		}
		if (not TSelectedActorsMasters.Contains(EachSelectableActor))
		{
			TSelectedActorsMasters.Add(EachSelectableActor);
			EachSelectableActor->SetUnitSelected(true);
		}
	}
	for (auto EachSelectablePawn : MarqueeSelectablePawns)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectablePawn))
		{
			continue;
		}
		if (not TSelectedPawnMasters.Contains(EachSelectablePawn))
		{
			TSelectedPawnMasters.Add(EachSelectablePawn);
			EachSelectablePawn->SetUnitSelected(true);
		}
	}
	TSet<FTrainingOption> TypesAfter = FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters,
		TSelectedSquadControllers, TSelectedActorsMasters);
	if (FPlayerSelectionHelpers::AreThereTypeDifferencesBetweenSets(TypesBefore, TypesAfter))
	{
		// Type differences; we need to rebuild the action UI hierarchy.
		return ESelectionChangeAction::UnitAdded_RebuildUIHierarchy;
	}
	return ESelectionChangeAction::UnitAdded_HierarchyInvariant;
}

bool ACPPController::Internal_IsMarqueeOnlyAlreadySelectedUnits(const TArray<ASquadUnit*>& MarqueeSquadUnits,
                                                                const TArray<ASelectableActorObjectsMaster*>&
                                                                MarqueeSelectableActors,
                                                                const TArray<ASelectablePawnMaster*>&
                                                                MarqueeSelectablePawn) const
{
	for (auto EachSquadUnit : MarqueeSquadUnits)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquadUnit))
		{
			continue;
		}
		if (not FPlayerSelectionHelpers::IsSquadUnitSelected(EachSquadUnit))
		{
			return false;
		}
	}
	for (auto EachSelectableActor : MarqueeSelectableActors)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectableActor))
		{
			continue;
		}
		if (not FPlayerSelectionHelpers::IsActorSelected(EachSelectableActor))
		{
			return false;
		}
	}
	for (auto EachSelectablePawn : MarqueeSelectablePawn)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectablePawn))
		{
			continue;
		}
		if (not FPlayerSelectionHelpers::IsPawnSelected(EachSelectablePawn))
		{
			return false;
		}
	}
	return true;
}

bool ACPPController::GetIsActorInSelection(const AActor* Actor) const
{
	return TSelectedSquadControllers.ContainsByPredicate([Actor](const AActor* Selected) { return Selected == Actor; })
		|| TSelectedPawnMasters.ContainsByPredicate([Actor](const AActor* Selected) { return Selected == Actor; })
		|| TSelectedActorsMasters.ContainsByPredicate([Actor](const AActor* Selected) { return Selected == Actor; });
}

ESelectionChangeAction ACPPController::Internal_RemoveMarqueeFromSelection(const TArray<ASquadUnit*>& MarqueeSquadUnits,
                                                                           const TArray<ASelectableActorObjectsMaster*>&
                                                                           MarqueeSelectableActors,
                                                                           const TArray<ASelectablePawnMaster*>&
                                                                           MarqueeSelectablePawn)
{
	TSet<FTrainingOption> TypesBefore = FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters,
		TSelectedSquadControllers, TSelectedActorsMasters);
	for (auto EachSquadUnit : MarqueeSquadUnits)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquadUnit))
		{
			continue;
		}
		if (EachSquadUnit->GetSquadControllerChecked() && TSelectedSquadControllers.Contains(
			EachSquadUnit->GetSquadControllerChecked()))
		{
			TSelectedSquadControllers.Remove(EachSquadUnit->GetSquadControllerChecked());
			EachSquadUnit->GetSquadControllerChecked()->SetSquadSelected(false);
		}
	}
	for (auto EachSelectableActor : MarqueeSelectableActors)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectableActor))
		{
			continue;
		}
		if (TSelectedActorsMasters.Contains(EachSelectableActor))
		{
			TSelectedActorsMasters.Remove(EachSelectableActor);
			EachSelectableActor->SetUnitSelected(false);
		}
	}
	for (auto EachSelectablePawn : MarqueeSelectablePawn)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectablePawn))
		{
			continue;
		}
		if (TSelectedPawnMasters.Contains(EachSelectablePawn))
		{
			TSelectedPawnMasters.Remove(EachSelectablePawn);
			EachSelectablePawn->SetUnitSelected(false);
		}
	}
	TSet<FTrainingOption> TypesAfter = FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters,
		TSelectedSquadControllers, TSelectedActorsMasters);
	const bool bDidTypeHierarchyChange = FPlayerSelectionHelpers::AreThereTypeDifferencesBetweenSets(
		TypesBefore, TypesAfter);
	// Its type can still be selected while the primary unit itself was removed; the action UI must then move to another unit.
	const AActor* PrimarySelectedUnit = GetPrimarySelectedUnit();
	const bool bRemovedPrimarySelected = IsValid(PrimarySelectedUnit) && not GetIsActorInSelection(PrimarySelectedUnit);
	if (bDidTypeHierarchyChange || bRemovedPrimarySelected)
	{
		return ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}
	return ESelectionChangeAction::UnitRemoved_HierarchyInvariant;
}

bool ACPPController::GetIsHarvesterTankPawn(ASelectablePawnMaster* SelectedPawn) const
{
	if (not RTSFunctionLibrary::RTSIsValid(SelectedPawn))
	{
		return false;
	}
	return SelectedPawn->GetIsHarvester() != nullptr;
}

bool ACPPController::GetIsMarqueePawnsOnlyHarvester(const TArray<ASelectablePawnMaster*>& MarqueeSelectedPawns) const
{
	bool bIsOnlyHarvesters = true;
	for (const auto EachPawn : MarqueeSelectedPawns)
	{
		if (not GetIsHarvesterTankPawn(EachPawn))
		{
			bIsOnlyHarvesters = false;
			break;
		}
	}
	return bIsOnlyHarvesters;
}

bool ACPPController::GetHasSelectedHarvesterTank() const
{
	for (ASelectablePawnMaster* SelectedPawn : TSelectedPawnMasters)
	{
		if (GetIsHarvesterTankPawn(SelectedPawn))
		{
			return true;
		}
	}
	return false;
}

bool ACPPController::GetHasNonHarvesterSelection() const
{
	for (ASelectablePawnMaster* SelectedPawn : TSelectedPawnMasters)
	{
		if (not RTSFunctionLibrary::RTSIsValid(SelectedPawn))
		{
			continue;
		}
		if (not GetIsHarvesterTankPawn(SelectedPawn))
		{
			return true;
		}
	}
	for (ASquadController* EachSquad : TSelectedSquadControllers)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquad))
		{
			continue;
		}
		return true;
	}
	for (ASelectableActorObjectsMaster* EachActor : TSelectedActorsMasters)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachActor))
		{
			continue;
		}
		return true;
	}
	return false;
}

bool ACPPController::RemoveSelectedHarvesterTanks()
{
	bool bRemovedHarvester = false;
	for (int32 PawnIndex = TSelectedPawnMasters.Num() - 1; PawnIndex >= 0; --PawnIndex)
	{
		ASelectablePawnMaster* SelectedPawn = TSelectedPawnMasters[PawnIndex];
		if (not GetIsHarvesterTankPawn(SelectedPawn))
		{
			continue;
		}
		SelectedPawn->SetUnitSelected(false);
		TSelectedPawnMasters.RemoveAt(PawnIndex);
		bRemovedHarvester = true;
	}
	return bRemovedHarvester;
}

bool ACPPController::FilterMarqueeSelection_RemoveHarvesterTanksIfMixed(
	const TArray<ASelectablePawnMaster*>& NewMarqueeSelectedPawns)
{
	const bool bOnlyHarvestersInMarquee = GetIsMarqueePawnsOnlyHarvester(NewMarqueeSelectedPawns);
	if (bIsHoldingShift && bOnlyHarvestersInMarquee)
	{
		// No harvesters to remove from selection as the player attempted to add ONLY harvesters.
		// So we allow adding harvesters in this specific case.
		return false;
	}
	if (not GetHasSelectedHarvesterTank())
	{
		return false;
	}
	if (not GetHasNonHarvesterSelection())
	{
		return false;
	}
	return RemoveSelectedHarvesterTanks();
}

void ACPPController::UpdateUIForSelectionAction(const ESelectionChangeAction Action,
                                                AActor* AddSelectedActorToPlayVoiceLine)
{
	if (not GetIsValidGameUIController())
	{
		return;
	}
	bool bRebuildActionUIHierarchy = false;
	bool bRebuildSelectionUIOnly = false;
	bool bPlayPrimaryVoiceLine_UnitAddedNotDetermined = false;
	switch (Action)
	{
	case ESelectionChangeAction::None:
		break;
	case ESelectionChangeAction::FullResetSelection:
		{
			ResetSelectionArrays();
			bRebuildActionUIHierarchy = true;
		}
		break;
	case ESelectionChangeAction::SelectionInvariant:
		break;
	case ESelectionChangeAction::UnitAdded_RebuildUIHierarchy:
		bRebuildActionUIHierarchy = true;
		if (not AddSelectedActorToPlayVoiceLine)
		{
			// There were units added and the hierarchy needs to be rebuilt but the process that added the units
			// could not determine which unit needs to use the voice line, and so we play the primary selected voice line
			// after rebuilding the hierarchy instead.
			bPlayPrimaryVoiceLine_UnitAddedNotDetermined = true;
			break;
		}
		PlayActorSelectionVoiceLine(AddSelectedActorToPlayVoiceLine);
		break;
	case ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy:
		bRebuildActionUIHierarchy = true;
		break;
	case ESelectionChangeAction::UnitRemoved_HierarchyInvariant:
		bRebuildSelectionUIOnly = true;
		break;
	case ESelectionChangeAction::UnitAdded_HierarchyInvariant:
		bRebuildSelectionUIOnly = true;
		break;
	}
	UpdateHarvesterQueuePreview();
	if (bRebuildActionUIHierarchy)
	{
		RebuildGameUIHierarchy();
		if (bPlayPrimaryVoiceLine_UnitAddedNotDetermined)
		{
			PlayVoiceLineForPrimarySelected(ERTSVoiceLine::Select, true);
		}
		return;
	}
	if (bRebuildSelectionUIOnly)
	{
		M_GameUIController->OnlyRebuildSelectionUI(&TSelectedPawnMasters, &TSelectedSquadControllers,
		                                           &TSelectedActorsMasters);
	}
}

void ACPPController::PlayActorSelectionVoiceLine(const AActor* SelectedActor) const
{
	if (not IsValid(SelectedActor) || not GetIsValidPlayerAudioController())
	{
		return;
	}
	M_PlayerAudioController->PlayVoiceLine(SelectedActor, ERTSVoiceLine::Select, false);
}

void ACPPController::ChangeClickedActorIfIsChildActor(AActor*& ClickedActor) const
{
	if (not RTSFunctionLibrary::RTSIsValid(ClickedActor))
	{
		return;
	}
	const bool bIsParentActorValid = IsValid(ClickedActor->GetParentActor());
	if (not bIsParentActorValid)
	{
		return;
	}
	if (ClickedActor->IsA(AInfantryWeaponMaster::StaticClass()) || ClickedActor->IsA(ACPPTurretsMaster::StaticClass()))
	{
		ClickedActor = ClickedActor->GetParentActor();
	}
}

void ACPPController::ChangeClickedActorIfHasSelectionProxy(AActor*& ClickedActor) const
{
	const IRTSSelectionProxyOwner* ProxyOwner = Cast<IRTSSelectionProxyOwner>(ClickedActor);
	if (ProxyOwner == nullptr)
	{
		return;
	}
	AActor* SelectionProxy = ProxyOwner->GetSelectionProxyActor();
	// Without a proxy the click stays on the actor itself, which is simply not selectable.
	if (not IsValid(SelectionProxy))
	{
		return;
	}
	ClickedActor = SelectionProxy;
}

bool ACPPController::GetIsClickedUnitSelectable(AActor* ClickedActor) const
{
	if (not RTSFunctionLibrary::RTSIsValid(ClickedActor) || not FRTSLocalFog::Allows(ClickedActor))
	{
		return false;
	}
	if (ClickedActor->IsA(ASquadUnit::StaticClass()))
	{
		ASquadUnit* SquadUnit = Cast<ASquadUnit>(ClickedActor);
		if (not SquadUnit || not SquadUnit->GetRTSComponent())
		{
			return false;
		}
		return FRTSPlayerStates::CanControl(this, SquadUnit->GetRTSComponent()->GetOwningPlayer());
	}
	if (ClickedActor->IsA(ASelectablePawnMaster::StaticClass()))
	{
		ASelectablePawnMaster* SelectablePawn = Cast<ASelectablePawnMaster>(ClickedActor);
		if (not SelectablePawn || not SelectablePawn->GetRTSComponent())
		{
			return false;
		}
		// Units that are not the player's to command (supply trucks, scripted aircraft) ignore clicks like they
		// ignore the marquee.
		const USelectionComponent* PawnSelectionComponent = SelectablePawn->GetSelectionComponent();
		if (IsValid(PawnSelectionComponent) && not PawnSelectionComponent->GetCanBeSelected())
		{
			return false;
		}
		return FRTSPlayerStates::CanControl(this, SelectablePawn->GetRTSComponent()->GetOwningPlayer());
	}
	if (ClickedActor->IsA(ASelectableActorObjectsMaster::StaticClass()))
	{
		ASelectableActorObjectsMaster* SelectableActor = Cast<ASelectableActorObjectsMaster>(ClickedActor);
		if (not SelectableActor || not SelectableActor->GetRTSComponent())
		{
			return false;
		}
		return FRTSPlayerStates::CanControl(this, SelectableActor->GetRTSComponent()->GetOwningPlayer());
	}
	return false;
}

bool ACPPController::IsAnyUnitSelected() const
{
	if (TSelectedSquadControllers.IsEmpty() && TSelectedActorsMasters.IsEmpty() && TSelectedPawnMasters.IsEmpty())
	{
		return false;
	}
	return true;
}

void ACPPController::SelectSingleUnitFromUI(AActor* UnitToSelect)
{
	if (not RTSFunctionLibrary::RTSIsValid(UnitToSelect))
	{
		return;
	}
	const URTSComponent* UnitRTSComponent = UnitToSelect->FindComponentByClass<URTSComponent>();
	if (not IsValid(UnitRTSComponent) || not FRTSPlayerStates::CanControl(this, UnitRTSComponent->GetOwningPlayer())
		|| (FRTSPlayers::HasMatchRoles() && not FRTSLocalFog::Allows(UnitToSelect)))
	{
		return;
	}

	ESelectionChangeAction SelectionAction = ESelectionChangeAction::SelectionInvariant;
	if (ASelectablePawnMaster* SelectablePawn = Cast<ASelectablePawnMaster>(UnitToSelect))
	{
		ResetSelectionArrays();
		SelectionAction = Internal_AddPawnToSelection_UpdateDecals(SelectablePawn);
	}
	else if (ASelectableActorObjectsMaster* SelectableActor = Cast<ASelectableActorObjectsMaster>(UnitToSelect))
	{
		ResetSelectionArrays();
		SelectionAction = Internal_AddActorToSelection_UpdateDecals(SelectableActor);
	}
	else if (ASquadUnit* SquadUnit = Cast<ASquadUnit>(UnitToSelect))
	{
		ResetSelectionArrays();
		SelectionAction = Internal_AddSquadFromUnitToSelection_UpdateDecals(SquadUnit);
	}
	if (SelectionAction == ESelectionChangeAction::SelectionInvariant)
	{
		return;
	}
	// The whole selection was replaced, so the UI hierarchy always needs a rebuild.
	UpdateUIForSelectionAction(ESelectionChangeAction::UnitAdded_RebuildUIHierarchy, UnitToSelect);
}

ESelectionChangeAction ACPPController::ClickUnit_GetSelectionAction(AActor* NotNullActor)
{
	if (FRTSPlayers::HasMatchRoles() && not IsValid(NotNullActor))
	{
		return bIsHoldingShift ? ESelectionChangeAction::SelectionInvariant : ESelectionChangeAction::FullResetSelection;
	}
	if (FRTSPlayers::HasMatchRoles() && TryInspectAlly(NotNullActor))
	{
		return ESelectionChangeAction::SelectionInvariant;
	}
	if (NotNullActor->IsA(ASquadUnit::StaticClass()))
	{
		return Click_OnSquadUnit(Cast<ASquadUnit>(NotNullActor));
	}
	if (NotNullActor->IsA(ASelectablePawnMaster::StaticClass()))
	{
		return Click_OnSelectablePawn(Cast<ASelectablePawnMaster>(NotNullActor));
	}
	if (NotNullActor->IsA(ASelectableActorObjectsMaster::StaticClass()))
	{
		return Click_OnSelectableActor(Cast<ASelectableActorObjectsMaster>(NotNullActor));
	}
	// todo add a setting for this? a player can choose to opt out of deselecting when not clicking on a selectable unit.
	// Do not change selection.
	return ESelectionChangeAction::SelectionInvariant;
}

ESelectionChangeAction ACPPController::Click_OnSquadUnit(ASquadUnit* SquadUnit)
{
	if (not RTSFunctionLibrary::RTSIsValid(SquadUnit) || not SquadUnit->GetRTSComponent()
		|| not FRTSPlayerStates::CanControl(this, SquadUnit->GetRTSComponent()->GetOwningPlayer()))
	{
		// Only reset the selection if a regular or control click was on this invalid unit.
		return bIsHoldingShift
			       ? ESelectionChangeAction::SelectionInvariant
			       : ESelectionChangeAction::FullResetSelection;
	}
	if (bIsHoldingShift)
	{
		if (FPlayerSelectionHelpers::IsSquadUnitSelected(SquadUnit))
		{
			DebugPlayerSelection("Removed Squad unit with click");
			return Internal_RemoveSquadUnitFromSelection_UpdateDecals(SquadUnit);
		}
		DebugPlayerSelection("Added Squad unit with click");
		return Internal_AddSquadFromUnitToSelection_UpdateDecals(SquadUnit);
	}
	if (bIsHoldingControl)
	{
		DebugPlayerSelection("Removed Squad unit with click");
		return Internal_RemoveSquadUnitFromSelection_UpdateDecals(SquadUnit);
	}
	// select single unit
	ResetSelectionArrays();
	DebugPlayerSelection("SINGLE Selected Squad unit with click");
	return Internal_AddSquadFromUnitToSelection_UpdateDecals(SquadUnit);
}

ESelectionChangeAction ACPPController::Click_OnSelectablePawn(ASelectablePawnMaster* SelectablePawn)
{
	if (not RTSFunctionLibrary::RTSIsValid(SelectablePawn) || not SelectablePawn->GetRTSComponent()
		|| not FRTSPlayerStates::CanControl(this, SelectablePawn->GetRTSComponent()->GetOwningPlayer()))
	{
		// Only reset the selection if a regular or control click was on this invalid unit.
		return bIsHoldingShift
			       ? ESelectionChangeAction::SelectionInvariant
			       : ESelectionChangeAction::FullResetSelection;
	}
	if (bIsHoldingShift)
	{
		if (FPlayerSelectionHelpers::IsPawnSelected(SelectablePawn))
		{
			DebugPlayerSelection("Removed Pawn with click");
			return Internal_RemovePawnFromSelection_UpdateDecals(SelectablePawn);
		}
		DebugPlayerSelection("Added Pawn with click");
		return Internal_AddPawnToSelection_UpdateDecals(SelectablePawn);
	}
	if (bIsHoldingControl)
	{
		DebugPlayerSelection("Removed Pawn with click");
		return Internal_RemovePawnFromSelection_UpdateDecals(SelectablePawn);
	}
	// select single unit
	ResetSelectionArrays();
	DebugPlayerSelection("SINGLE Selected Actor with click");
	return Internal_AddPawnToSelection_UpdateDecals(SelectablePawn);
}

ESelectionChangeAction ACPPController::Click_OnSelectableActor(ASelectableActorObjectsMaster* SelectableActor)
{
	if (not RTSFunctionLibrary::RTSIsValid(SelectableActor) || not SelectableActor->GetRTSComponent()
		|| not FRTSPlayerStates::CanControl(this, SelectableActor->GetRTSComponent()->GetOwningPlayer()))
	{
		// Only reset the selection if a regular or control click was on this invalid unit.
		return bIsHoldingShift
			       ? ESelectionChangeAction::SelectionInvariant
			       : ESelectionChangeAction::FullResetSelection;
	}
	if (bIsHoldingShift)
	{
		if (FPlayerSelectionHelpers::IsActorSelected(SelectableActor))
		{
			DebugPlayerSelection("Removed actor with click");
			return Internal_RemoveActorFromSelection_UpdateDecals(SelectableActor);
		}
		DebugPlayerSelection("Added actor with click");
		return Internal_AddActorToSelection_UpdateDecals(SelectableActor);
	}
	if (bIsHoldingControl)
	{
		DebugPlayerSelection("Removed actor with click");
		return Internal_RemoveActorFromSelection_UpdateDecals(SelectableActor);
	}
	// select single unit
	ResetSelectionArrays();
	DebugPlayerSelection("SINGLE Selected Actor with click");
	return Internal_AddActorToSelection_UpdateDecals(SelectableActor);
}


ESelectionChangeAction ACPPController::Internal_AddSquadFromUnitToSelection_UpdateDecals(const ASquadUnit* SquadUnit)
{
	if (not IsValid(SquadUnit) || not FRTSLocalFog::Allows(SquadUnit))
	{
		return ESelectionChangeAction::SelectionInvariant;
	}
	if (ASquadController* NewSquad = SquadUnit->GetSquadControllerChecked())
	{
		if (TSelectedSquadControllers.Contains(NewSquad))
		{
			DebugPlayerSelection("Squad already selected", FColor::Green);
			return ESelectionChangeAction::SelectionInvariant;
		}
		// Check if we add a new type of unit to the selection if so we need to rebuild the UI hierarchy.
		// Otherwise only update the selection UI.
		const ESelectionChangeAction SelectionChange = FPlayerSelectionHelpers::OnAddingSquad_GetSelectionChange(
			&TSelectedSquadControllers, NewSquad);
		NewSquad->SetSquadSelected(true);
		TSelectedSquadControllers.Add(NewSquad);
		return SelectionChange;
	}
	return ESelectionChangeAction::SelectionInvariant;
}

ESelectionChangeAction ACPPController::Internal_RemoveSquadUnitFromSelection_UpdateDecals(
	const ASquadUnit* SquadUnitToRemove)
{
	const bool bHasValidSquadController = IsValid(SquadUnitToRemove)
		                                      ? IsValid(SquadUnitToRemove->GetSquadControllerChecked())
		                                      : false;

	ASquadController* SquadControllerToRemove = bHasValidSquadController
		                                            ? SquadUnitToRemove->GetSquadControllerChecked()
		                                            : nullptr;
	if (not bHasValidSquadController || not TSelectedSquadControllers.Contains(SquadControllerToRemove))
	{
		// No squad controller to remove.
		return ESelectionChangeAction::SelectionInvariant;
	}
	// If the rts component is broken we remove and rebuild to be safe.
	if (not IsValid(SquadUnitToRemove->GetRTSComponent()))
	{
		TSelectedSquadControllers.Remove(SquadControllerToRemove);
		SquadControllerToRemove->SetSquadSelected(false);
		return ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}
	// Check if this squad is primary selected.
	const bool bIsPrimarySelected = M_GameUIController->GetPrimarySelectedUnit() == SquadControllerToRemove;
	const FTrainingOption RemovedType = SquadControllerToRemove->GetRTSComponent()->GetUnitTrainingOption();
	// Check if the type of the squad is still selected.
	bool bIsTypeStillSelected = false;
	TSelectedSquadControllers.Remove(SquadControllerToRemove);
	SquadControllerToRemove->SetSquadSelected(false);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquad))
		{
			continue;
		}
		if (EachSquad->GetRTSComponent()->GetUnitTrainingOption() == RemovedType)
		{
			bIsTypeStillSelected = true;
			break;
		}
	}
	if (!bIsTypeStillSelected || bIsPrimarySelected)
	{
		DebugPlayerSelection("Removed last type of squad or primary squad: REBUILD UI", FColor::Red);
		// This type is no longer in the UI; need to rebuild hierarchy.
		// Or the type is available still but the primary selected actor was removed!
		return ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}
	DebugPlayerSelection("Removed Squad with no effects on UI hierarchy; only affect selection UI.", FColor::Red);
	// Not primary and there are still types of this unit type available; no need to rebuild the UI hierarchy
	return ESelectionChangeAction::UnitRemoved_HierarchyInvariant;
}

ESelectionChangeAction ACPPController::Internal_RemovePawnFromSelection_UpdateDecals(
	ASelectablePawnMaster* SelectablePawnToRemove)
{
	if (not IsValid(SelectablePawnToRemove) || not TSelectedPawnMasters.Contains(SelectablePawnToRemove))
	{
		// no pawn to remove.
		return ESelectionChangeAction::SelectionInvariant;
	}

	// If the rts component is broken we remove and rebuild to be safe.
	if (not IsValid(SelectablePawnToRemove->GetRTSComponent()))
	{
		TSelectedPawnMasters.Remove(SelectablePawnToRemove);
		SelectablePawnToRemove->SetUnitSelected(false);
		return ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}

	// Check if this pawn is primary selected.
	const bool bIsPrimarySelected = M_GameUIController->GetPrimarySelectedUnit() == SelectablePawnToRemove;
	const FTrainingOption RemovedType = SelectablePawnToRemove->GetRTSComponent()->GetUnitTrainingOption();
	TSelectedPawnMasters.Remove(SelectablePawnToRemove);
	SelectablePawnToRemove->SetUnitSelected(false);
	// Check if the type is still selected.
	bool bIsTypeStillSelected = false;
	for (const auto EachSelectedPawn : TSelectedPawnMasters)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectedPawn))
		{
			continue;
		}
		if (EachSelectedPawn->GetRTSComponent()->GetUnitTrainingOption() == RemovedType)
		{
			bIsTypeStillSelected = true;
			break;
		}
	}
	if (not bIsTypeStillSelected || bIsPrimarySelected)
	{
		DebugPlayerSelection("Removed last type of pawn or primary Pawn: REBUILD UI", FColor::Red);
		// This type is no longer in the UI; need to rebuild hierarchy.
		// Or the type is available still but the primary selected actor was removed!
		return ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}
	DebugPlayerSelection("Removed Pawn with no effects on UI hierarchy; only rebuild selection UI.", FColor::Red);
	// Not primary and there are still types of this unit type available; no need to rebuild the UI
	return ESelectionChangeAction::UnitRemoved_HierarchyInvariant;
}

ESelectionChangeAction ACPPController::Internal_RemoveActorFromSelection_UpdateDecals(
	ASelectableActorObjectsMaster* SelectableActorToRemove)
{
	if (not IsValid(SelectableActorToRemove) || not TSelectedActorsMasters.Contains(SelectableActorToRemove))
	{
		// no actor to remove.
		return ESelectionChangeAction::SelectionInvariant;
	}

	// If the rts component is broken we remove and rebuild to be safe.
	if (not IsValid(SelectableActorToRemove->GetRTSComponent()))
	{
		TSelectedActorsMasters.Remove(SelectableActorToRemove);
		SelectableActorToRemove->SetUnitSelected(false);
		return ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}

	// Check if this pawn is primary selected.
	const bool bIsPrimarySelected = M_GameUIController->GetPrimarySelectedUnit() == SelectableActorToRemove;
	const FTrainingOption RemovedType = SelectableActorToRemove->GetRTSComponent()->GetUnitTrainingOption();
	TSelectedActorsMasters.Remove(SelectableActorToRemove);
	SelectableActorToRemove->SetUnitSelected(false);
	// Check if the type is still selected.
	bool bIsTypeStillSelected = false;
	for (const auto EachSelectableActor : TSelectedActorsMasters)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSelectableActor))
		{
			continue;
		}
		if (EachSelectableActor->GetRTSComponent()->GetUnitTrainingOption() == RemovedType)
		{
			bIsTypeStillSelected = true;
			break;
		}
	}
	if (not bIsTypeStillSelected || bIsPrimarySelected)
	{
		DebugPlayerSelection("Removed last type of Actor or primary Actor: REBUILD UI", FColor::Red);
		// This type is no longer in the UI; need to rebuild hierarchy.
		// Or the type is available still but the primary selected actor was removed!
		return ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}
	DebugPlayerSelection("Removed actor with no effects on UI hierarchy.", FColor::Red);
	// Not primary and there are still types of this unit type available; no need to rebuild the UI
	// rebuild selection UI only
	return ESelectionChangeAction::UnitRemoved_HierarchyInvariant;
}


ESelectionChangeAction ACPPController::Internal_AddPawnToSelection_UpdateDecals(ASelectablePawnMaster* SelectablePawn)
{
	if (not IsValid(SelectablePawn) || not FRTSLocalFog::Allows(SelectablePawn))
	{
		return ESelectionChangeAction::SelectionInvariant;
	}
	if (TSelectedPawnMasters.Contains(SelectablePawn))
	{
		DebugPlayerSelection("Pawn already selected", FColor::Green);
		return ESelectionChangeAction::SelectionInvariant;
	}
	// Determine if we added a new type in which case we rebuild the action UI hierarchy if not we only update the SelectionUI.
	const ESelectionChangeAction SelectionChange = FPlayerSelectionHelpers::OnAddingPawn_GetSelectionChange(
		&TSelectedPawnMasters, SelectablePawn);
	SelectablePawn->SetUnitSelected(true);
	TSelectedPawnMasters.Add(SelectablePawn);
	return SelectionChange;
}

ESelectionChangeAction ACPPController::Internal_AddActorToSelection_UpdateDecals(
	ASelectableActorObjectsMaster* SelectableActor)
{
	if (not IsValid(SelectableActor) || not FRTSLocalFog::Allows(SelectableActor))
	{
		return ESelectionChangeAction::SelectionInvariant;
	}
	if (TSelectedActorsMasters.Contains(SelectableActor))
	{
		DebugPlayerSelection("Actor already selected", FColor::Green);
		return ESelectionChangeAction::SelectionInvariant;
	}
	if (SelectableActor->GetSelectionComponent())
	{
		// Determine if we added a new type in which case we rebuild the action UI hierarchy if not we only update the SelectionUI.
		const ESelectionChangeAction SelectionChange = FPlayerSelectionHelpers::OnAddingActor_GetSelectionChange(
			&TSelectedActorsMasters, SelectableActor);
		SelectableActor->GetSelectionComponent()->SetUnitSelected();
		TSelectedActorsMasters.Add(SelectableActor);
		return SelectionChange;
	}
	return ESelectionChangeAction::SelectionInvariant;
}


UPlayerCameraController* ACPPController::GetValidPlayerCameraController()
{
	if (M_PlayerCameraController != nullptr)
	{
		return M_PlayerCameraController;
	}
	M_PlayerCameraController = FindComponentByClass<UPlayerCameraController>();
	if (not GetIsValidPlayerCameraController())
	{
		RTSFunctionLibrary::ReportError("could not find player camera controller!!");
	}
	return M_PlayerCameraController;
}

ALandscapedeformManager* ACPPController::GetLandscapeDeformManagerFromWorld() const
{
	if (const UWorld* World = GetWorld())
	{
		if (ALandscapedeformManager* LandscapedeformManager = Cast<ALandscapedeformManager>(
			UGameplayStatics::GetActorOfClass(World, ALandscapedeformManager::StaticClass())))
		{
			return LandscapedeformManager;
		}
	}
	return nullptr;
}

bool ACPPController::GetSecondaryClickHitActorAndLocation(AActor*& OutClickedActor, FVector& OutHitLocation) const
{
	if (not M_SecondaryStartClickedActor.IsValid() || M_SecondaryStartMouseProjectedLocation.IsNearlyZero())
	{
		FHitResult HitResult;
		const bool bHit = GetHitResultUnderCursorOrHealthBar(HitResult);
		OutClickedActor = HitResult.GetActor();
		OutHitLocation = HitResult.Location;
		return bHit;
	}
	OutClickedActor = M_SecondaryStartClickedActor.Get();
	OutHitLocation = M_SecondaryStartMouseProjectedLocation;
	return true;
}

bool ACPPController::GetHitResultUnderCursorOrHealthBar(FHitResult& OutHit) const
{
#if RTS_WITH_MAP_TESTS
	if (PDMergePlayerInputTest::IsRequested() && PDMergePlayerInputTest::TryReadWorldCursor(*this, OutHit))
	{
		return true;
	}
	if (UPDMergePair::TryReadCursor(*this, OutHit))
	{
		return true;
	}
#endif
	if (FRTSVisionBindings::Matches)
	{
		return FRTSLocalFog::Cursor(*this, OutHit);
	}
	const bool bTraceHit = GetHitResultUnderCursor(ECC_Visibility, false, OutHit);
	// A bar drawn over a unit (or over the ground) means the player clicked that bar's unit.
	return FHealthBarCursorPick::ApplyHealthBarUnderCursor(OutHit) || bTraceHit;
}

void ACPPController::BeginPlay_SetupRotationArrow()
{
	if (not PlayerRotationArrow.RotationArrowClass)
	{
		RTSFunctionLibrary::ReportError("No valid rotation arrow class found on rotation arrow struct"
			" in player controller at bp");
		return;
	}
	if (not GetIsValidFormationController())
	{
		return;
	}
	PlayerRotationArrow.PlayerFormationController = M_FormationController;
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		PlayerRotationArrow.RotationArrowActor = World->SpawnActor<AActor>(
			PlayerRotationArrow.RotationArrowClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		if (IsValid(PlayerRotationArrow.RotationArrowActor))
		{
			PlayerRotationArrow.RotationArrowActor->SetActorHiddenInGame(true);
			PlayerRotationArrow.RotationArrowActor->SetActorEnableCollision(false);
		}
		else
		{
			RTSFunctionLibrary::ReportError("Could not spawn rotation arrow actor in player controller at bp");
		}
	}
}

void ACPPController::BeginPlay_SetupOutlineRules()
{
	if (not GetIsValidPlayerOutlineComponent())
	{
		return;
	}
	M_PlayerOutlineComponent->InitPlayerOutlineComponent(ERTSOutlineRules::None);
}


/*--------------------------------- SHIFT WITH NO ACTIONBUTTON ---------------------------------*/

void ACPPController::RemoveSquadOfSquadUnitFromSelectionAndUpdateUI(const ASquadUnit* SquadUnitToRemove)
{
	if (!IsValid(SquadUnitToRemove)) { return; }
	if (ASquadController* Squad = SquadUnitToRemove->GetSquadControllerChecked())
	{
		RemoveSquadFromSelectionAndUpdateUI(Squad);
	}
}


void ACPPController::RemoveSquadFromSelectionAndUpdateUI(ASquadController* SquadControllerToRemove)
{
	if (!IsValid(SquadControllerToRemove) || !GetIsValidGameUIController())
	{
		return;
	}
	EnsureSelectionsAreRTSValid();
	SquadControllerToRemove->SetSquadSelected(false);
	// Check if this squad is primary selected.
	const bool bRemovedPrimarySelected = M_GameUIController->GetPrimarySelectedUnit() == SquadControllerToRemove;
	const FTrainingOption RemovedType = SquadControllerToRemove->GetRTSComponent()->GetUnitTrainingOption();
	// Check if the type of the squad is still selected.
	bool bIsTypeStillSelected = false;
	TSelectedSquadControllers.Remove(SquadControllerToRemove);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		if (EachSquad->GetRTSComponent()->GetUnitTrainingOption() == RemovedType)
		{
			bIsTypeStillSelected = true;
			break;
		}
	}
	ESelectionChangeAction SelectionAction;
	if (!bIsTypeStillSelected || bRemovedPrimarySelected)
	{
		SelectionAction = ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy;
	}
	else
	{
		SelectionAction = ESelectionChangeAction::UnitRemoved_HierarchyInvariant;
	}
	UpdateUIForSelectionAction(SelectionAction, nullptr);
}

void ACPPController::ReplaceSelectedSquadControllerAndUpdateUI(ASquadController* OldSquad, ASquadController* NewSquad)
{
	if (not IsValid(OldSquad) || not IsValid(NewSquad) || not GetIsValidGameUIController()
		|| (FRTSPlayers::HasMatchRoles() && not FRTSPlayerStates::CanControl(this, FRTSPlayers::GetOwningPlayerOfActor(NewSquad))))
	{
		return;
	}

	EnsureSelectionsAreRTSValid();
	if (not TSelectedSquadControllers.Contains(OldSquad))
	{
		return;
	}

	const int32 OldSquadIndex = TSelectedSquadControllers.IndexOfByKey(OldSquad);
	if (OldSquadIndex == INDEX_NONE)
	{
		return;
	}

	OldSquad->SetSquadSelected(false);
	if (not TSelectedSquadControllers.Contains(NewSquad))
	{
		TSelectedSquadControllers[OldSquadIndex] = NewSquad;
	}
	else
	{
		TSelectedSquadControllers.RemoveAt(OldSquadIndex);
	}

	NewSquad->SetSquadSelected(true);
	UpdateUIForSelectionAction(ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy, nullptr);
}

void ACPPController::RemoveActorFromSelectionAndUpdateUI(ASelectableActorObjectsMaster* ActorToRemove)
{
	if (!IsValid(ActorToRemove) || !GetIsValidGameUIController())
	{
		return;
	}
	const ESelectionChangeAction Action = Internal_RemoveActorFromSelection_UpdateDecals(ActorToRemove);
	UpdateUIForSelectionAction(Action, nullptr);
}

void ACPPController::RemovePawnFromSelectionAndUpdateUI(ASelectablePawnMaster* PawnToRemove)
{
	if (not IsValid(PawnToRemove) || !GetIsValidGameUIController())
	{
		return;
	}
	const ESelectionChangeAction Action = Internal_RemovePawnFromSelection_UpdateDecals(PawnToRemove);
	UpdateUIForSelectionAction(Action, nullptr);
}

// Keep only units of UnitID.UnitType across all selection arrays.
// If selection already contains only that type, UI remains unchanged.
// If the type is not present in any selection array, report an error.
void ACPPController::OnlySelectUnitsOfType(const FTrainingOption& UnitID)
{
	MarkPDMergeSelectionInput();
	if (IsInspectingAlly())
	{
		return;
	}
	EnsureSelectionsAreRTSValid();
	const TSet<FTrainingOption> TypesBefore =
		FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters, TSelectedSquadControllers,
		                                                TSelectedActorsMasters);

	if (!TypesBefore.Contains(UnitID))
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("OnlySelectUnitsOfType: no units of type %s in current selection."),
			                *UnitID.GetDisplayName()));
		return;
	}

	// Already only this type? leave UI invariant.
	if (TypesBefore.Num() == 1 && TypesBefore.Contains(UnitID))
	{
		return;
	}

	// Filter each selection array to the requested type (preserve per-array order).
	FPlayerSelectionHelpers::DeselectPawnsNotMatchingID(TSelectedPawnMasters, UnitID);
	FPlayerSelectionHelpers::DeselectSquadsNotMatchingID(TSelectedSquadControllers, UnitID);
	FPlayerSelectionHelpers::DeselectActorsNotMatchingID(TSelectedActorsMasters, UnitID);

	// Rebuild the hierarchy & selection panel to reflect the new single-type selection.
	UpdateUIForSelectionAction(ESelectionChangeAction::UnitAdded_RebuildUIHierarchy, nullptr);
}


void ACPPController::RemoveUnitAtIndex(const FTrainingOption& UnitID, int32 SelectionArrayIndex)
{
	MarkPDMergeSelectionInput();
	if (IsInspectingAlly())
	{
		return;
	}
	if (!GetIsValidGameUIController())
	{
		return;
	}
	EnsureSelectionsAreRTSValid();

	// Snapshot *training options* (type + subtype) before removal
	const TSet<FTrainingOption> OptionsBefore =
		FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters, TSelectedSquadControllers,
		                                                TSelectedActorsMasters);

	bool bRemoved = false;

	// Try in the pawns array
	if (!bRemoved)
	{
		bRemoved = FPlayerSelectionHelpers::RemovePawnAtIndexIfMatches(
			TSelectedPawnMasters, SelectionArrayIndex, UnitID);
	}

	// Try in the squads array
	if (!bRemoved)
	{
		bRemoved = FPlayerSelectionHelpers::RemoveSquadAtIndexIfMatches(
			TSelectedSquadControllers, SelectionArrayIndex, UnitID);
	}

	// Try in the actors array
	if (!bRemoved)
	{
		bRemoved = FPlayerSelectionHelpers::RemoveActorAtIndexIfMatches(
			TSelectedActorsMasters, SelectionArrayIndex, UnitID);
	}

	if (!bRemoved)
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("RemoveUnitAtIndex failed: no matching unit at index %d for %s (subtype %d)."),
			                SelectionArrayIndex,
			                *Global_GetUnitTypeString(UnitID.UnitType),
			                UnitID.SubtypeValue));
		return;
	}

	// Decide whether the *set of training options* changed
	const TSet<FTrainingOption> OptionsAfter =
		FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters, TSelectedSquadControllers,
		                                                TSelectedActorsMasters);

	const bool bOptionsChanged =
		FPlayerSelectionHelpers::AreThereTypeDifferencesBetweenSets(OptionsBefore, OptionsAfter);

	// If options changed, rebuild the hierarchy; otherwise keep hierarchy and just refresh selection UI
	ESelectionChangeAction SelectionAction = bOptionsChanged
		                                         ? ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy
		                                         : ESelectionChangeAction::UnitRemoved_HierarchyInvariant;

	UpdateUIForSelectionAction(SelectionAction, nullptr);
}

// Cycle the UI hierarchy until the primary selected type equals UnitID.UnitType (if present).
// Returns true on success; reports an error if the type is not found.
bool ACPPController::TryAdvancePrimaryToUnitType(const FTrainingOption& UnitID, const int32 SelectionArrayIndex)
{
	MarkPDMergeSelectionInput();
	if (IsInspectingAlly())
	{
		return false;
	}
	if (!IsValid(M_GameUIController))
	{
		RTSFunctionLibrary::ReportError(TEXT("TrySetActiveSelectionType: GameUIController is not valid."));
		return false;
	}

	EnsureSelectionsAreRTSValid();
	const TSet<FTrainingOption> TypesInSelection =
		FPlayerSelectionHelpers::BuildTrainingOptionSet(TSelectedPawnMasters, TSelectedSquadControllers,
		                                                TSelectedActorsMasters);

	if (!TypesInSelection.Contains(UnitID))
	{
		RTSFunctionLibrary::ReportError(
			FString::Printf(TEXT("TrySetActiveSelectionType: type %s is not present in current selection."),
			                *UnitID.GetDisplayName()));
		return false;
	}

	AActor* NewPrimarySelectedActor = nullptr;
	switch (UnitID.UnitType)
	{
	case EAllUnitType::UNType_None:
		return false;
	case EAllUnitType::UNType_Squad:
		NewPrimarySelectedActor = FPlayerSelectionHelpers::GetSquadAtIndexIfMatches(TSelectedSquadControllers,
			SelectionArrayIndex, UnitID);
		break;
	// Falls through.
	case EAllUnitType::UNType_Harvester:
	// Falls through.
	case EAllUnitType::UNType_Tank:
	// Falls through.
	case EAllUnitType::UNType_Nomadic:
		NewPrimarySelectedActor = FPlayerSelectionHelpers::GetPawnAtIndexIfMatches(TSelectedPawnMasters,
			SelectionArrayIndex, UnitID);
		break;
	case EAllUnitType::UNType_BuildingExpansion:
	// Falls through.
	case EAllUnitType::UNType_StandaloneTurret:
	// Falls through.
	case EAllUnitType::UNType_GarrisonBuilding:
		NewPrimarySelectedActor = FPlayerSelectionHelpers::GetActorAtIndexIfMatches(TSelectedActorsMasters,
			SelectionArrayIndex, UnitID);
		break;
	case EAllUnitType::UNType_Aircraft:
		NewPrimarySelectedActor = FPlayerSelectionHelpers::GetPawnAtIndexIfMatches(TSelectedPawnMasters,
			SelectionArrayIndex, UnitID);
		break;
	}
	if (not IsValid(NewPrimarySelectedActor))
	{
		return false;
	}
	return M_GameUIController->TryAdvancePrimaryToUnitType(
		UnitID.UnitType, &TSelectedPawnMasters, &TSelectedSquadControllers,

		&TSelectedActorsMasters, NewPrimarySelectedActor);
}

void ACPPController::SelectOnScreenUnitsOfType(const FTrainingOption& UnitID, int32 SelectionArrayIndex)
{
	if (IsInspectingAlly())
	{
		return;
	}
	EnsureSelectionsAreRTSValid();

	AActor* BasisActor = nullptr;
	switch (UnitID.UnitType)
	{
	case EAllUnitType::UNType_None:
		return;
	case EAllUnitType::UNType_Squad:
		BasisActor = FPlayerSelectionHelpers::GetSquadAtIndexIfMatches(TSelectedSquadControllers, SelectionArrayIndex,
		                                                               UnitID);
		break;
	case EAllUnitType::UNType_Harvester:
	// Falls through.
	case EAllUnitType::UNType_Tank:
	// Falls through.
	case EAllUnitType::UNType_Nomadic:
	// Falls through.
	case EAllUnitType::UNType_Aircraft:
		BasisActor =
			FPlayerSelectionHelpers::GetPawnAtIndexIfMatches(TSelectedPawnMasters, SelectionArrayIndex, UnitID);
		break;
	case EAllUnitType::UNType_BuildingExpansion:
	// Falls through.
	case EAllUnitType::UNType_StandaloneTurret:
	// Falls through.
	case EAllUnitType::UNType_GarrisonBuilding:
		BasisActor = FPlayerSelectionHelpers::GetActorAtIndexIfMatches(TSelectedActorsMasters, SelectionArrayIndex,
		                                                               UnitID);
		break;
	}

	if (not IsValid(BasisActor))
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("SelectOnScreenUnitsOfType: failed to resolve basis actor for %s at index %d."),
			*UnitID.GetDisplayName(),
			SelectionArrayIndex));
		return;
	}

	SelectOnScreenUnitsOfSameTypeAs(BasisActor);
}

void ACPPController::SelectOnScreenUnitsOfSameTypeAs(AActor* BasisActor)
{
	if (FRTSPlayers::HasMatchRoles() && not FRTSPlayerStates::CanControl(this, FRTSPlayers::GetOwningPlayerOfActor(BasisActor)))
	{
		return;
	}
	if (not RTSFunctionLibrary::RTSIsValid(BasisActor))
	{
		return;
	}
	if (not IsValid(GetHUD()))
	{
		RTSFunctionLibrary::ReportError(TEXT("SelectOnScreenUnitsOfSameTypeAs: HUD is invalid."));
		return;
	}
	ACPPHUD* PlayerHUD = Cast<ACPPHUD>(GetHUD());
	if (not IsValid(PlayerHUD))
	{
		RTSFunctionLibrary::ReportError(TEXT("SelectOnScreenUnitsOfSameTypeAs: HUD is not ACPPHUD."));
		return;
	}

	// Resolve the target training option (type + subtype) from the basis actor.
	FTrainingOption TargetID{};
	const URTSComponent* BasisRTS = BasisActor->FindComponentByClass<URTSComponent>();

	// If this is a squad unit, prefer its controller's RTS (consistent with selection arrays),
	// but fall back to the unit's own RTS if needed.
	if (ASquadUnit* AsSquadUnit = Cast<ASquadUnit>(BasisActor))
	{
		if (ASquadController* C = AsSquadUnit->GetSquadControllerChecked())
		{
			if (const URTSComponent* CtrlRTS = C->FindComponentByClass<URTSComponent>())
			{
				TargetID = CtrlRTS->GetUnitTrainingOption();
			}
		}
		if (TargetID.IsNone() && BasisRTS)
		{
			TargetID = BasisRTS->GetUnitTrainingOption();
		}
	}
	else if (BasisRTS)
	{
		TargetID = BasisRTS->GetUnitTrainingOption();
	}

	if (TargetID.IsNone())
	{
		RTSFunctionLibrary::ReportError(
			TEXT("SelectOnScreenUnitsOfSameTypeAs: BasisActor has no valid RTS training option."));
		return;
	}

	TArray<ASquadUnit*> OnScreenSquadUnits;
	TArray<ASelectableActorObjectsMaster*> OnScreenSelectableActors;
	TArray<ASelectablePawnMaster*> OnScreenSelectablePawns;
	PlayerHUD->GetAllSelectableUnitsOnScreen(OnScreenSquadUnits, OnScreenSelectableActors, OnScreenSelectablePawns);

	TArray<ASquadUnit*> MatchingSquadUnits;
	TArray<ASelectableActorObjectsMaster*> MatchingSelectableActors;
	TArray<ASelectablePawnMaster*> MatchingSelectablePawns;

	for (ASquadUnit* EachUnit : OnScreenSquadUnits)
	{
		if (not IsValid(EachUnit))
		{
			continue;
		}

		const ASquadController* SquadController = EachUnit->GetSquadControllerChecked();
		if (not IsValid(SquadController))
		{
			continue;
		}

		const URTSComponent* SquadControllerRts = SquadController->FindComponentByClass<URTSComponent>();
		if (not IsValid(SquadControllerRts))
		{
			continue;
		}

		if (SquadControllerRts->GetUnitTrainingOption() == TargetID)
		{
			MatchingSquadUnits.Add(EachUnit);
		}
	}

	for (ASelectableActorObjectsMaster* EachActor : OnScreenSelectableActors)
	{
		if (not IsValid(EachActor) || not IsValid(EachActor->GetRTSComponent()))
		{
			continue;
		}
		if (EachActor->GetRTSComponent()->GetUnitTrainingOption() == TargetID)
		{
			MatchingSelectableActors.Add(EachActor);
		}
	}

	for (ASelectablePawnMaster* EachPawn : OnScreenSelectablePawns)
	{
		if (not IsValid(EachPawn) || not IsValid(EachPawn->GetRTSComponent()))
		{
			continue;
		}
		if (EachPawn->GetRTSComponent()->GetUnitTrainingOption() == TargetID)
		{
			MatchingSelectablePawns.Add(EachPawn);
		}
	}

	if (MatchingSquadUnits.Num() == 0 && MatchingSelectableActors.Num() == 0 && MatchingSelectablePawns.Num() == 0)
	{
		return;
	}

	ESelectionChangeAction ActionToApply = ESelectionChangeAction::SelectionInvariant;
	if (bIsHoldingShift && not IsInspectingAlly())
	{
		const bool bOnlyAlreadySelected = Internal_IsMarqueeOnlyAlreadySelectedUnits(
			MatchingSquadUnits, MatchingSelectableActors, MatchingSelectablePawns);

		if (bOnlyAlreadySelected)
		{
			ActionToApply = Internal_RemoveMarqueeFromSelection(
				MatchingSquadUnits, MatchingSelectableActors, MatchingSelectablePawns);
		}
		else
		{
			ActionToApply = Internal_MarqueeAddValidUniqueUnitsToSelection_UpdateArraysAndDecals(
				MatchingSquadUnits, MatchingSelectableActors, MatchingSelectablePawns);
		}
	}
	else
	{
		const TSet<FTrainingOption> Before = FPlayerSelectionHelpers::BuildTrainingOptionSet(
			TSelectedPawnMasters, TSelectedSquadControllers, TSelectedActorsMasters);

		Internal_MarqueeFullSelectionReset_UpdateArraysAndDecals(
			MatchingSquadUnits, MatchingSelectableActors, MatchingSelectablePawns);

		const TSet<FTrainingOption> After = FPlayerSelectionHelpers::BuildTrainingOptionSet(
			TSelectedPawnMasters, TSelectedSquadControllers, TSelectedActorsMasters);

		const bool bChanged = FPlayerSelectionHelpers::AreThereTypeDifferencesBetweenSets(Before, After);
		ActionToApply = bChanged
			                ? ESelectionChangeAction::UnitAdded_RebuildUIHierarchy
			                : ESelectionChangeAction::UnitAdded_HierarchyInvariant;
	}

	UpdateUIForSelectionAction(ActionToApply, nullptr);
}


TOptional<ECommandType> ACPPController::ExecuteCommandsForEachUnitSelected(
	AActor* ClickedActor,
	FVector& ClickedLocation)
{
	ECommandType CommandType = ECommandType::Movement;
	FTargetUnion TargetUnion;

	// Deduce order (Enum) depending on clicked actor.
	if (GetIsValidCommandTypeDecoder())
	{
		CommandType = M_CommandTypeDecoder->DecodeTargetedActor(ClickedActor, TargetUnion);
	}
	// If the primary selected unit is a trainer that can train then change movement commands to move rally point.
	ERallyPointAction RallyAction = ERallyPointAction::None;
	CheckChangeCommandToMoveRallyPoint(CommandType, RallyAction);
	if (CommandType == ECommandType::MoveRallyPoint)
	{
		// Moving a rally point issues no unit command, so there is no placement effect or voice line to play.
		const uint32 MovedRallyPoints = OrderUnitsToMoveRallyPoint(ClickedLocation, ClickedActor, RallyAction);
		return MovedRallyPoints > 0 ? TOptional<ECommandType>(CommandType) : TOptional<ECommandType>();
	}
	EAbilityID AbilityActivated;
	const uint32 CommandsExe = IssueCommandWithBayOrders(CommandType, AbilityActivated, TargetUnion,
	                                                     ClickedLocation, ClickedActor);
	const bool bResetAllPlacementEffects = !bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ClickedLocation, CommandType, AbilityActivated, bForcePlayVoiceLine);
	if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
	{
		DebugActorAndCommand(ClickedActor, CommandType);
	}
	return CommandsExe > 0 ? TOptional<ECommandType>(CommandType) : TOptional<ECommandType>();
}

uint32 ACPPController::IssueCommandWithBayOrders(ECommandType& OutCommand, EAbilityID& OutAbilityActivated,
                                                 const FTargetUnion& Target, FVector& ClickedLocation,
                                                 AActor* ClickedActor)
{
	// A queued order goes to the building like to any other; the bay takes damaged vehicles that stop before it by itself.
	if (bIsHoldingShift || FShieldRailHQBayOrders::FindBay(ClickedActor) == nullptr)
	{
		return IssueCommandWithDropOffReturns(OutCommand, OutAbilityActivated, Target, ClickedLocation, ClickedActor);
	}
	EnsureSelectionsAreRTSValid();
	TArray<AActor*> Units(TSelectedPawnMasters);
	Units.Append(TSelectedSquadControllers);
	FText Refusal;
	const TArray<AActor*> SentUnits = FShieldRailHQBayOrders::SendUnits(ClickedActor, Units, Refusal);
	if (not Refusal.IsEmpty())
	{
		DisplayErrorText(Refusal);
	}
	if (SentUnits.IsEmpty())
	{
		return IssueCommandWithDropOffReturns(OutCommand, OutAbilityActivated, Target, ClickedLocation, ClickedActor);
	}
	// The rest of the selection gets the ordinary command, without the units that go into the bay.
	const TArray<ASelectablePawnMaster*> AllPawns = TSelectedPawnMasters;
	const TArray<ASquadController*> AllSquads = TSelectedSquadControllers;
	TSelectedPawnMasters.RemoveAll([&SentUnits](ASelectablePawnMaster* Unit) { return SentUnits.Contains(Unit); });
	TSelectedSquadControllers.RemoveAll([&SentUnits](ASquadController* Squad) { return SentUnits.Contains(Squad); });
	if (not TSelectedPawnMasters.IsEmpty() || not TSelectedSquadControllers.IsEmpty())
	{
		IssueCommandWithDropOffReturns(OutCommand, OutAbilityActivated, Target, ClickedLocation, ClickedActor);
	}
	TSelectedPawnMasters = AllPawns;
	TSelectedSquadControllers = AllSquads;
	EnsureSelectionsAreRTSValid();
	OutAbilityActivated = EAbilityID::IdMove;
	return SentUnits.Num();
}

uint32 ACPPController::IssueCommandWithDropOffReturns(ECommandType& OutCommand, EAbilityID& OutAbilityActivated,
                                                      const FTargetUnion& Target, FVector& ClickedLocation,
                                                      AActor* ClickedActor)
{
	TArray<ASelectablePawnMaster*> ReturningHarvesters;
	const uint32 ReturnOrders = TryIssueOrderReturnCargoToDropOff(OutCommand, ClickedActor, ReturningHarvesters);
	// A full destination consumes the click even when no return order was submitted.
	if (ReturningHarvesters.IsEmpty())
	{
		return IssueCommandToSelectedUnits(OutCommand, OutAbilityActivated, Target, ClickedLocation, ClickedActor);
	}
	// The rest of the selection gets the click's normal command (repair, move, ...), without the harvesters: their
	// fallback moves would replace the drop-off order.
	const TArray<ASelectablePawnMaster*> FullPawnSelection = TSelectedPawnMasters;
	TSelectedPawnMasters.RemoveAll([&ReturningHarvesters](const ASelectablePawnMaster* EachPawn)
	{
		return ReturningHarvesters.Contains(EachPawn);
	});
	const bool bHasOtherUnits = not TSelectedPawnMasters.IsEmpty() || not TSelectedSquadControllers.IsEmpty()
		|| not TSelectedActorsMasters.IsEmpty();
	uint32 CommandsIssued = ReturnOrders;
	OutAbilityActivated = EAbilityID::IdReturnCargo;
	if (bHasOtherUnits && ReturnOrders == 0)
	{
		CommandsIssued = IssueCommandToSelectedUnits(OutCommand, OutAbilityActivated, Target, ClickedLocation, ClickedActor);
	}
	else if (bHasOtherUnits)
	{
		ECommandType OtherCommand = OutCommand;
		EAbilityID OtherAbility = EAbilityID::IdNoAbility;
		FVector OtherLocation = ClickedLocation;
		IssueCommandToSelectedUnits(OtherCommand, OtherAbility, Target, OtherLocation, ClickedActor);
	}
	TSelectedPawnMasters.Reset();
	for (ASelectablePawnMaster* EachPawn : FullPawnSelection)
	{
		if (RTSFunctionLibrary::RTSIsValid(EachPawn))
		{
			TSelectedPawnMasters.Add(EachPawn);
		}
	}
	return CommandsIssued;
}

uint32 ACPPController::TryIssueOrderReturnCargoToDropOff(const ECommandType CommandType, AActor* ClickedActor,
                                                         TArray<ASelectablePawnMaster*>& OutOrderedHarvesters)
{
	if (not FHoverCommandPrediction::GetIsReturnCargoCommandType(CommandType))
	{
		return 0;
	}
	const UResourceDropOff* DropOff = UHarvester::GetDropOffOfActor(ClickedActor);
	if (DropOff == nullptr)
	{
		return 0;
	}
	EnsureSelectionsAreRTSValid();
	uint32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ReturnCargoOrder(
		*this, ERTSUnitOrderKind::ReturnCargoToDropOff, not bIsHoldingShift);
	ReturnCargoOrder.Command.Target.Actor = ClickedActor;
	const ANomadicVehicle* Building = Cast<ANomadicVehicle>(DropOff->GetOwner());
	bool bShowFullText = false;
	for (ASelectablePawnMaster* EachPawn : TSelectedPawnMasters)
	{
		const UHarvester* Harvester = IsValid(EachPawn) ? EachPawn->GetIsHarvester() : nullptr;
		if (not IsValid(Harvester))
		{
			continue;
		}
		bool bBlockedByCapacity = false;
		const ERTSResourceType Cargo = Harvester->GetCargoTypeDeliverableTo(*DropOff, &bBlockedByCapacity);
		if (bBlockedByCapacity && IsValid(Building))
		{
			OutOrderedHarvesters.Add(EachPawn);
			bShowFullText = true;
			continue;
		}
		if (Cargo == ERTSResourceType::Resource_None)
		{
			continue;
		}
		// Even an error (no harvest ability) keeps the harvester out of the fallback: it was meant to unload here.
		OutOrderedHarvesters.Add(EachPawn);
		CommandsExe += ReturnCargoOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	if (bShowFullText && IsValid(Building))
	{
		CPPControllerFilePrivate::ShowDropOffFullText(*Building);
	}
	return CommandsExe;
}

void ACPPController::CheckChangeCommandToMoveRallyPoint(ECommandType& OutCommand,
                                                       ERallyPointAction& OutRallyAction) const
{
	OutRallyAction = FRallyPointActionHelpers::GetActionForCommand(OutCommand);
	// Units selected along with the building still harvest, capture, ... the target themselves.
	if (OutRallyAction != ERallyPointAction::None && GetIsSelectionWithUnitsBesideTrainers())
	{
		OutRallyAction = ERallyPointAction::None;
	}
	const bool bIsRallyCommand = OutCommand == ECommandType::Movement || OutRallyAction != ERallyPointAction::None;
	if (not bIsRallyCommand || not GetIsValidGameUIController()
		|| not M_GameUIController->GetIsPrimarySelectedEnabledTrainer())
	{
		OutRallyAction = ERallyPointAction::None;
		return;
	}
	OutCommand = ECommandType::MoveRallyPoint;
}

bool ACPPController::GetIsSelectionWithUnitsBesideTrainers() const
{
	if (not TSelectedSquadControllers.IsEmpty())
	{
		return true;
	}
	for (ASelectablePawnMaster* EachPawn : TSelectedPawnMasters)
	{
		if (IsValid(EachPawn) && not FRallyPointActionHelpers::GetIsEnabledTrainer(EachPawn))
		{
			return true;
		}
	}
	return false;
}

uint32 ACPPController::IssueCommandToSelectedUnits(
	ECommandType& OutCommand,
	EAbilityID& OutAbilityActivated,
	const FTargetUnion& Target,
	FVector& ClickedLocation, const AActor* ClickedActor)
{
	bool bProjectionSuccess = false;
	uint32 AmountCommandsExe = 0;
	switch (OutCommand)
	{
	case ECommandType::EnterCargo:
		AmountCommandsExe += IssueOrderEnterCargo(Target.TargetActor, OutAbilityActivated);
		break;
	case ECommandType::ManAbandonedTeamWeapon:
		AmountCommandsExe += IssueOrderManTeamWeapon(Target.TargetActor, OutAbilityActivated, ClickedLocation);
		break;
	case ECommandType::ClickedTowVehicle:
		AmountCommandsExe += IssueOrderTowActor(Target.TargetActor, OutAbilityActivated, ClickedLocation,
		                                        ETowOrderType::ClickedTowVehicle);
		break;
	case ECommandType::ClickedTowableActor:
		{
			const ETowOrderType TowType = IsValid(Target.TargetActor) && Target.TargetActor->
			                              IsA(ATeamWeapon::StaticClass())
				                              ? ETowOrderType::ClickedTeamWeaponToTow
				                              : ETowOrderType::ClickedVehicleToTow;
			AmountCommandsExe += IssueOrderTowActor(Target.TargetActor, OutAbilityActivated, ClickedLocation, TowType);
		}
		break;
	case ECommandType::EnemyCharacter:
		OutAbilityActivated = EAbilityID::IdAttack;
		AmountCommandsExe += OrderUnitsToAttackActor(Target.TargetCharacter);
		break;
	case ECommandType::AttackGround:
		OutAbilityActivated = EAbilityID::IdAttack;
		OrderUnitsAttackGround(ClickedLocation);
		break;
	// Falls Through.
	case ECommandType::Attack:
	case ECommandType::EnemyActor:
	case ECommandType::DestroyDestructableEnvActor:
		OutAbilityActivated = EAbilityID::IdAttack;
		AmountCommandsExe += OrderUnitsToAttackActor(Target.TargetActor);
		break;
	case ECommandType::AlliedActor:
		AmountCommandsExe += IssueOrderRepairAlly(Target.TargetActor, OutAbilityActivated,
		                                          ClickedLocation);
		break;
	case ECommandType::AlliedAirBase:
		AmountCommandsExe += IssueOrderAlliedAirfield(Target.TargetActor, OutAbilityActivated, ClickedLocation);
		break;
	case ECommandType::AlliedBuilding:
		AmountCommandsExe += IssueOrderRepairAlly(Target.TargetBxp, OutAbilityActivated,
		                                          ClickedLocation);
		break;
	case ECommandType::AlliedCharacter:
		AmountCommandsExe += IssueOrderRepairAlly(Target.TargetCharacter, OutAbilityActivated, ClickedLocation);
		break;
	case ECommandType::Movement:
		ClickedLocation = RTSFunctionLibrary::GetLocationProjected(this, ClickedLocation, true,
		                                                           bProjectionSuccess, 5);
		OutAbilityActivated = EAbilityID::IdMove;
		AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
		break;
	case ECommandType::AttackMove:
		AmountCommandsExe = IssueAttackMoveToSelectedUnits(OutAbilityActivated, ClickedLocation);
		break;
	case ECommandType::HarvestResource:
		OutAbilityActivated = EAbilityID::IdHarvestResource;
		AmountCommandsExe += IssueOrderHarvestResource(
			Target.TargetResource, OutAbilityActivated, OutCommand, ClickedLocation);
		break;
	case ECommandType::PickupItem:
		OutAbilityActivated = EAbilityID::IdPickupItem;
		AmountCommandsExe += IssueOrderPickUpItem(Target.PickupItem, OutAbilityActivated,
		                                          OutCommand, ClickedLocation);
		break;
	case ECommandType::ScavengeObject:
		OutAbilityActivated = EAbilityID::IdScavenge;
		AmountCommandsExe += IssueOrderScavengeItem(Target.ScavengeObject, OutAbilityActivated, OutCommand,
		                                            ClickedLocation);
		break;
	case ECommandType::DestroyScavengableObject:
		OutAbilityActivated = EAbilityID::IdAttack;
		AmountCommandsExe += OrderUnitsToAttackActor(Target.ScavengeObject);
		break;
	case ECommandType::MoveRallyPoint:
		OutCommand = ECommandType::MoveRallyPoint;
		OutAbilityActivated = EAbilityID::IdGeneral_Confirm;
		OrderUnitsToMoveRallyPoint(ClickedLocation, nullptr, ERallyPointAction::None);
		break;

	case ECommandType::CaptureActor:
		{
			// TargetUnion comes from the decoder; it should contain the capture target actor.
			AActor* const CaptureTargetActor = Target.TargetActor;

			// Only squads will actually execute the capture logic.
			AmountCommandsExe += OrderUnitsCaptureActor(CaptureTargetActor);

			if (AmountCommandsExe > 0)
			{
				// We successfully ordered at least one squad to capture.
				OutAbilityActivated = EAbilityID::IdCapture;
			}
			break;
		}
	default:
		OutCommand = ECommandType::Movement;
		OutAbilityActivated = EAbilityID::IdMove;
		ClickedLocation = RTSFunctionLibrary::GetLocationProjected(this, ClickedLocation, true,
		                                                           bProjectionSuccess, 5);
		AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
	} // switch
	return AmountCommandsExe;
}

uint32 ACPPController::IssueOrderEnterCargo(AActor* CargoActor, EAbilityID& OutAbilityActivated)
{
	if (not RTSFunctionLibrary::RTSIsValid(CargoActor))
	{
		RTSFunctionLibrary::ReportError("not rts valid cargo actor provided for Issue order enter cargo");
		return 0;
	}
	OutAbilityActivated = EAbilityID::IdEnterCargo;
	uint32 Issued = 0;

	PlayerUnitOrderHelpers::FPlayerUnitOrder EnterCargoOrder(*this, ERTSUnitOrderKind::EnterCargo, !bIsHoldingShift);
	EnterCargoOrder.Command.Target.Actor = CargoActor;
	// Iterate selected squads; call their controller ExecuteEnterCargoCommand.
	for (ASquadController* Squad : TSelectedSquadControllers)
	{
		const bool bResetCommandQueueFirst = !bIsHoldingShift;
		EnterCargoOrder.Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, bResetCommandQueueFirst);
		Issued += EnterCargoOrder.SubmitTo(Squad) == ECommandQueueError::NoError;
	}
	// If no squads make use of the clicked cargo actor then move there instead.
	if (Issued == 0)
	{
		OutAbilityActivated = EAbilityID::IdMove;
		Issued = MoveUnitsToLocation(CargoActor->GetActorLocation());
	}
	return Issued;
}

uint32 ACPPController::IssueOrderManTeamWeapon(
	AActor* TeamWeaponActor,
	EAbilityID& OutAbilityActivated,
	const FVector& ClickedLocation)
{
	ATeamWeapon* TeamWeapon = Cast<ATeamWeapon>(TeamWeaponActor);
	if (not IsValid(TeamWeapon))
	{
		OutAbilityActivated = EAbilityID::IdMove;
		return MoveUnitsToLocation(ClickedLocation);
	}

	OutAbilityActivated = EAbilityID::IdManAbandonedTeamWeapon;

	if (TSelectedSquadControllers.IsEmpty())
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::NoSquadsSelectedForTeamWeapon, true, true);
		OutAbilityActivated = EAbilityID::IdMove;
		return MoveUnitsToLocation(ClickedLocation);
	}

	PlayerUnitOrderHelpers::FPlayerUnitOrder ManTeamWeaponOrder(
		*this, ERTSUnitOrderKind::ManAbandonedTeamWeapon, not bIsHoldingShift);
	ManTeamWeaponOrder.Command.Target.Actor = TeamWeapon;
	for (ASquadController* EachSquad : TSelectedSquadControllers)
	{
		if (not IsValid(EachSquad))
		{
			continue;
		}

		if (not FAbilityHelpers::GetCanSquadRemanAbandonedTeamWeapon(EachSquad, TeamWeapon))
		{
			continue;
		}

		const ECommandQueueError QueueError = ManTeamWeaponOrder.SubmitTo(EachSquad);
		if (QueueError == ECommandQueueError::NoError)
		{
			return 1;
		}
	}

	PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::NoSelectedSquadWithSufficientUnitsForTeamWeapon, true, true);
	OutAbilityActivated = EAbilityID::IdMove;
	return MoveUnitsToLocation(ClickedLocation);
}

uint32 ACPPController::IssueOrderRepairAlly(AActor* AlliedActor, EAbilityID& OutIssuedAbility,
                                            FVector& ClickedLocation)
{
	uint32 AmountCommandsExe = 0;
	bool bSuccessful = false;
	if (FRTSRepairHelpers::GetIsUnitValidForRepairs(AlliedActor))
	{
		OutIssuedAbility = EAbilityID::IdRepair;
		AmountCommandsExe += IssueOrderRepairToAllSelectedUnits(AlliedActor);
		if (AmountCommandsExe <= 0)
		{
			OutIssuedAbility = EAbilityID::IdMove;
			ClickedLocation = RTSFunctionLibrary::GetLocationProjected(this,
			                                                           ClickedLocation, true,
			                                                           bSuccessful,
			                                                           5);
			AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
		}
		return AmountCommandsExe;
	}
	OutIssuedAbility = EAbilityID::IdMove;
	ClickedLocation = RTSFunctionLibrary::GetLocationProjected(this,
	                                                           ClickedLocation, true,
	                                                           bSuccessful,
	                                                           5);
	AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
	return AmountCommandsExe;
}

uint32 ACPPController::IssueOrderAlliedAirfield(AActor* AlliedActor, EAbilityID& OutIssuedAbility,
                                                FVector& ClickedLocation)
{
	uint32 AmountCommandsExe = 0;
	bool bSuccessful = false;
	ClickedLocation = RTSFunctionLibrary::GetLocationProjected(this,
	                                                           ClickedLocation, true,
	                                                           bSuccessful,
	                                                           5);
	// Ensures selection validity.
	TArray<AAircraftMaster*> SelectedAircraft = GetSelectedAircraft();
	ANomadicVehicle* AlliedNomadic = Cast<ANomadicVehicle>(AlliedActor);
	if (SelectedAircraft.IsEmpty() || not RTSFunctionLibrary::RTSIsValid(AlliedNomadic))
	{
		// Move to projected location; no aircraft selected.
		AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
		OutIssuedAbility = EAbilityID::IdMove;
		return AmountCommandsExe;
	}
	UAircraftOwnerComp* AircraftOwnerComp = AlliedNomadic->GetAircraftOwnerComp();
	if (not AircraftOwnerComp)
	{
		// No valid aircraft owner; move units to the structure instead.
		AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
		OutIssuedAbility = EAbilityID::IdMove;
		return AmountCommandsExe;
	}
	OutIssuedAbility = EAbilityID::IdReturnToBase;
	// An aircraft that already lives at this base returns there; the router tells the two apart, because only the
	// host knows the home of an aircraft.
	PlayerUnitOrderHelpers::FPlayerUnitOrder HomeOrder(
		*this, ERTSUnitOrderKind::ChangeHomeAirfield, not bIsHoldingShift);
	HomeOrder.Command.Target.Actor = AlliedNomadic;
	for (auto EachAircraft : SelectedAircraft)
	{
		AmountCommandsExe += HomeOrder.SubmitTo(EachAircraft) == ECommandQueueError::NoError;
	}
	return AmountCommandsExe;
}

TArray<AAircraftMaster*> ACPPController::GetSelectedAircraft()
{
	EnsureSelectionsAreRTSValid();
	TArray<AAircraftMaster*> AircraftMasters;
	for (auto EachPawn : TSelectedPawnMasters)
	{
		if (not EachPawn->IsA(AAircraftMaster::StaticClass()))
		{
			continue;
		}
		AAircraftMaster* Aircraft = Cast<AAircraftMaster>(EachPawn);
		if (not RTSFunctionLibrary::RTSIsValid(Aircraft))
		{
			continue;
		}
		AircraftMasters.Add(Aircraft);
	}
	return AircraftMasters;
}

uint32 ACPPController::IssueOrderHarvestResource(ACPPResourceMaster* Resource,
                                                 EAbilityID& OutIssuedAbility,
                                                 ECommandType& OutCommand,
                                                 const FVector& ClickedLocation)
{
	OutIssuedAbility = EAbilityID::IdHarvestResource;
	OutCommand = ECommandType::HarvestResource;

	if (not RTSFunctionLibrary::RTSIsValid(Resource))
	{
		OutCommand = ECommandType::Movement;
		OutIssuedAbility = EAbilityID::IdMove;
		return MoveUnitsToLocation(ClickedLocation);
	}

	uint32 AmountCommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder HarvestOrder(*this, ERTSUnitOrderKind::HarvestResource, not bIsHoldingShift);
	HarvestOrder.Command.Target.Actor = Resource;
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (not EachPawn->GetIsHarvester())
		{
			continue;
		}

		AmountCommandsExe += HarvestOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}

	if (AmountCommandsExe > 0)
	{
		return AmountCommandsExe;
	}

	// No harvesters selected, move to resource instead.
	OutCommand = ECommandType::Movement;
	OutIssuedAbility = EAbilityID::IdMove;
	return MoveUnitsToLocation(ClickedLocation);
}

uint32 ACPPController::IssueOrderPickUpItem(AItemsMaster* PickupItem, EAbilityID& OutIssuedAbility,
                                            ECommandType& OutCommand, const FVector& ClickedLocation)
{
	int32 AmountCommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder PickupOrder(*this, ERTSUnitOrderKind::PickupItem, !bIsHoldingShift);
	PickupOrder.Command.Target.Actor = PickupItem;
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		if (EachSquad->CanSquadPickupWeapon())
		{
			// only one squad will get the item.
			AmountCommandsExe += PickupOrder.SubmitTo(EachSquad) ==
				ECommandQueueError::NoError;
			break;
		}
	}
	if (AmountCommandsExe == 0)
	{
		// No Squads that can pickup selected, move to item instead.
		OutCommand = ECommandType::Movement;
		OutIssuedAbility = EAbilityID::IdMove;
		AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
	}
	return AmountCommandsExe;
}

uint32 ACPPController::IssueOrderScavengeItem(AScavengeableObject* ScavObject,
                                              EAbilityID& OutIssuedAbility, ECommandType& OutCommand,
                                              const FVector& ClickedLocation)
{
	uint32 AmountCommandsExe = 0;
	OutIssuedAbility = EAbilityID::IdScavenge;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ScavengeOrder(*this, ERTSUnitOrderKind::ScavengeObject, !bIsHoldingShift);
	ScavengeOrder.Command.Target.Actor = ScavObject;
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		if (EachSquad->GetIsScavenger())
		{
			AmountCommandsExe += ScavengeOrder.SubmitTo(EachSquad) ==
				ECommandQueueError::NoError;
			break;
		}
	}
	if (AmountCommandsExe == 0)
	{
		AmountCommandsExe += IssueOrderScavengeItem_Harvester(ScavObject);
	}
	if (AmountCommandsExe == 0)
	{
		// No scavengers selected, move to object instead.
		OutCommand = ECommandType::Movement;
		OutIssuedAbility = EAbilityID::IdMove;
		AmountCommandsExe = MoveUnitsToLocation(ClickedLocation);
	}
	return AmountCommandsExe;
}

uint32 ACPPController::IssueOrderScavengeItem_Harvester(AScavengeableObject* ScavObject)
{
	PlayerUnitOrderHelpers::FPlayerUnitOrder ScavengeOrder(*this, ERTSUnitOrderKind::ScavengeObject, not bIsHoldingShift);
	ScavengeOrder.Command.Target.Actor = ScavObject;
	// Technology Harvester Scavenging: like squads, one selected harvester takes the object.
	for (ASelectablePawnMaster* EachPawn : TSelectedPawnMasters)
	{
		ATankMaster* const Tank = Cast<ATankMaster>(EachPawn);
		if (not IsValid(Tank))
		{
			continue;
		}
		const UHarvesterScavengeComponent* const ScavengeComponent =
			Tank->FindComponentByClass<UHarvesterScavengeComponent>();
		if (not IsValid(ScavengeComponent) || not ScavengeComponent->GetCanScavengeObject(ScavObject))
		{
			continue;
		}
		if (ScavengeOrder.SubmitTo(Tank) == ECommandQueueError::NoError)
		{
			return 1;
		}
	}
	return 0;
}

void ACPPController::ActionButtonScavenge(AActor* ClickedActor, const FVector& ClickedLocation)
{
	AScavengeableObject* const ScavObject = Cast<AScavengeableObject>(ClickedActor);
	if (not IsValid(ScavObject))
	{
		return;
	}
	EAbilityID AbilityActivated = EAbilityID::IdScavenge;
	ECommandType CommandType = ECommandType::ScavengeObject;
	const uint32 CommandsExe = IssueOrderScavengeItem(ScavObject, AbilityActivated, CommandType, ClickedLocation);
	const bool bResetAllPlacementEffects = not bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ClickedLocation, CommandType, AbilityActivated, bForcePlayVoiceLine);
}

void ACPPController::CreateVfxAndVoiceLineForIssuedCommand(const bool bResetAllPlacementEffects,
                                                           const uint32 CommandsExecuted,
                                                           const FVector& ClickedLocation,
                                                           const ECommandType CommandTypeIssued,
                                                           const EAbilityID AbilityActivated,
                                                           const bool bForcePlayVoiceLine)
{
	if (CommandsExecuted <= 0 || not GetIsValidCommandTypeDecoder() || not GetIsValidPlayerAudioController())
	{
		return;
	}
	M_CommandTypeDecoder->CreatePlacementEffectIfCommandExecuted(bResetAllPlacementEffects,
	                                                             CommandsExecuted,
	                                                             ClickedLocation,
	                                                             M_CommandTypeDecoder->DecodeCommandTypeIntoEffect(
		                                                             CommandTypeIssued),
	                                                             true);
	EAnnouncerVoiceLineType AnnouncerVoiceLine = EAnnouncerVoiceLineType::None;
	// Check if this is a special ability case where we play a voice line with the announcer instead of the primary unit
	// that has activated the ability.
	if (FRTS_VoiceLineHelpers::NeedToPlayAnnouncerLineForAbility(AbilityActivated, CommandTypeIssued,
	                                                             AnnouncerVoiceLine))
	{
		if (not FRTSPlayers::HasMatchRoles())
		{
			PlayAnnouncerVoiceLine(AnnouncerVoiceLine, true, true);
		}
	}
	else
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(AbilityActivated),
		                                bForcePlayVoiceLine);
	}
}
uint32 ACPPController::IssueAttackMoveToSelectedUnits(EAbilityID& OutAbilityActivated, FVector& ClickedLocation)
{
	constexpr int32 ProjectionRetries = 5;
	bool bProjectionSuccess = false;
	ClickedLocation = RTSFunctionLibrary::GetLocationProjected(this, ClickedLocation, true,
	                                                           bProjectionSuccess, ProjectionRetries);
	// Attack moves have no voice lines of their own.
	OutAbilityActivated = EAbilityID::IdAttack;
	constexpr bool bAttackMove = true;
	return MoveUnitsToLocation(ClickedLocation, bAttackMove);
}

uint32 ACPPController::MoveUnitsToLocation(const FVector& ClickedLocation, const bool bAttackMove)
{
	if (not GetIsValidFormationController())
	{
		return 0;
	}
	const UClimbableRuinSubsystem* const Ruins = GetWorld()->GetSubsystem<UClimbableRuinSubsystem>();
	// Only squads take the stairs of a ruin; with a vehicle among them everyone goes to the street below.
	const FVector MoveLocation = IsValid(Ruins) && not GetIsSquadsOnlySelection()
		? Ruins->GetStreetLevel(ClickedLocation)
		: ClickedLocation;

	if (FRTSPlayers::HasMatchRoles())
	{
		return SubmitMatchMovement(MoveLocation, bAttackMove);
	}
	FRotator AfterMovementRotation = FRotator::ZeroRotator;
	uint32 AmountCommandsExe = 0;

	// With only squads selected every soldier goes to the position the preview showed for it; the formation
	// controller only places whole squads and would discard that.
	if (GetIsSquadsOnlySelection() && GetIsValidSquadMovePreview() && M_SquadMovePreview->TryIssuePlannedMove(
		TSelectedSquadControllers,
		MoveLocation,
		M_FormationController->IsPlayerRotationOverrideActive(),
		M_FormationController->GetPlayerRotationOverride(),
		bIsHoldingShift,
		AmountCommandsExe,
		bAttackMove))
	{
		M_FormationController->OnMovementFinished();
		return AmountCommandsExe;
	}

	// Once the rotation arrow appeared it shapes the formation: it turns the rectangle and pulling it widens the front.
	// A quick click without an arrow keeps the regular rectangle.
	const bool bMoveWithArrowFormation = GetIsFormationArrowDragReady();
	if (bMoveWithArrowFormation)
	{
		M_FormationController->InitiateMovementWithArrowFormation(
			M_FormationMovePreview->GetArrowDrag(),
			TSelectedSquadControllers,
			TSelectedPawnMasters,
			TSelectedActorsMasters);
	}
	else
	{
		M_FormationController->InitiateMovement(
			MoveLocation, &TSelectedSquadControllers, &TSelectedPawnMasters, &TSelectedActorsMasters);
	}

	const bool bArrowUsed = M_FormationController->IsPlayerRotationOverrideActive() || bMoveWithArrowFormation;
	// If the arrow was used then force final rotation even if the vehicle got there by reversing.
	const bool bForceFinalRotationRegardlessOfReverse = bArrowUsed;

	// One command is reused for every unit: each unit is submitted on its own, right after it took its formation
	// slot, so slots are handed out and orders are given in the same interleaved order.
	FRTSPlayerCommand MoveCommand;
	MoveCommand.Type = ERTSPlayerCommandType::MoveUnits;
	MoveCommand.Location = MoveLocation;
	MoveCommand.SetFlag(RTSPlayerCommandFlags::ResetQueue, not bIsHoldingShift);
	MoveCommand.SetFlag(RTSPlayerCommandFlags::AttackMove, bAttackMove);
	MoveCommand.SetFlag(RTSPlayerCommandFlags::ForceFinalRotation, bForceFinalRotationRegardlessOfReverse);
	FRTSPlayerCommandResult MoveResult;

	const auto IssueMoveToSlot = [&](AActor& Unit, const FVector& SlotLoc)
	{
		MoveCommand.Units.Reset();
		FRTSPlayerCommandUnit& CommandUnit = MoveCommand.Units.AddDefaulted_GetRef();
		CommandUnit.Unit.Actor = &Unit;
		CommandUnit.Location = SlotLoc;
		CommandUnit.Rotation = AfterMovementRotation;
		FRTSPlayerCommandRouter::Submit(*this, MoveCommand, MoveResult);
		return MoveResult.NumAccepted;
	};

	for (const auto EachSquad : TSelectedSquadControllers)
	{
		if (not IsValid(EachSquad->GetRTSComponent()))
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(
				EachSquad, "RTSComponent", "MoveUnitsToLocation", EachSquad);
			continue;
		}

		const FVector SlotLoc =
			M_FormationController->UseFormationPosition(
				EachSquad->GetRTSComponent(), AfterMovementRotation, EachSquad);

		AmountCommandsExe += IssueMoveToSlot(*EachSquad, SlotLoc);
	}

	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (not IsValid(EachPawn->GetRTSComponent()))
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(
				EachPawn, "RTSComponent", "MoveUnitsToLocation", EachPawn);
			continue;
		}

		const FVector SlotLoc =
			M_FormationController->UseFormationPosition(
				EachPawn->GetRTSComponent(), AfterMovementRotation, EachPawn);

		AmountCommandsExe += IssueMoveToSlot(*EachPawn, SlotLoc);
	}
	M_FormationController->OnMovementFinished();

	return AmountCommandsExe;
}

uint32 ACPPController::OrderUnitsToAttackActor(AActor* TargetActor)
{
	uint32 AmountCommandsExe = 0;
	const bool bResetCommandQueueFirst = !bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder AttackOrder(*this, ERTSUnitOrderKind::AttackActor, bResetCommandQueueFirst);
	AttackOrder.Command.Target.Actor = TargetActor;
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		AmountCommandsExe += AttackOrder.SubmitTo(EachSquad) ==
			ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (EachPawn->GetVehicleType() == OrderTypeVehicle::OTV_Armed)
		{
			AmountCommandsExe += AttackOrder.SubmitTo(EachPawn) ==
				ECommandQueueError::NoError;
		}
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		AmountCommandsExe += AttackOrder.SubmitTo(EachActor) ==
			ECommandQueueError::NoError;
	}
	return AmountCommandsExe;
}

uint32 ACPPController::OrderUnitsCaptureActor(AActor* CaptureTargetActor)
{
	uint32 AmountCommandsExe = 0;

	if (!IsValid(CaptureTargetActor))
	{
		RTSFunctionLibrary::ReportError(
			"OrderUnitsCaptureActor called with invalid CaptureTargetActor in ACPPController.");
		return AmountCommandsExe;
	}
	ICaptureInterface* CaptureInterface =
		FCaptureMechanicHelpers::GetValidCaptureInterface(CaptureTargetActor);
	// Verify that the actor actually supports the capture interface.
	if (not CaptureInterface)
	{
		RTSFunctionLibrary::ReportError(
			"OrderUnitsCaptureActor called on actor that does not implement CaptureInterface.");
		return AmountCommandsExe;
	}

	// Only squads are allowed to perform the capture command.
	EnsureSelectionsAreRTSValid();

	if (TSelectedSquadControllers.IsEmpty())
	{
		// No squads selected: nothing to capture. Caller can decide on fallback (e.g. plain move).
		return AmountCommandsExe;
	}
	bool bHasSquadWithNotEnoughMembers = false;
	int32 MembersNeeded = CaptureInterface->GetCaptureUnitAmountNeeded();
	PlayerUnitOrderHelpers::FPlayerUnitOrder CaptureOrder(*this, ERTSUnitOrderKind::CaptureActor, !bIsHoldingShift);
	CaptureOrder.Command.Target.Actor = CaptureTargetActor;

	for (ASquadController* EachSquad : TSelectedSquadControllers)
	{
		if (!IsValid(EachSquad))
		{
			continue;
		}
		if (EachSquad->GetSquadUnitAmount() < MembersNeeded)
		{
			bHasSquadWithNotEnoughMembers = true;
			continue;
		}

		// Capture command does not need to exist in any ability array; we explicitly
		// target squads here and let the squad controller handle the capture logic.
		AmountCommandsExe += CaptureOrder.SubmitTo(EachSquad) ==
			ECommandQueueError::NoError;
	}
	if (AmountCommandsExe == 0 && bHasSquadWithNotEnoughMembers)
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::NotEnoughSquadUnitsToCapture);
	}

	return AmountCommandsExe;
}
uint32 ACPPController::OrderUnitsToMoveRallyPoint(const FVector& RallyPointLocation, AActor* RallyTarget,
                                                  const ERallyPointAction RallyAction)
{
	if (not GetIsValidGameUIController())
	{
		return 0;
	}
	uint32 AmountCommandsExe = 0;
	// One command is reused for every trainer: each trainer is submitted on its own, in the given order.
	FRTSPlayerCommand RallyPointCommand;
	RallyPointCommand.Type = ERTSPlayerCommandType::SetRallyPoint;
	RallyPointCommand.Location = RallyPointLocation;
	RallyPointCommand.Target.Actor = RallyTarget;
	RallyPointCommand.CustomType = static_cast<int32>(RallyAction);
	FRTSPlayerCommandResult RallyPointResult;
	TArray<AActor*> PrimarySameTypeUnits;
	M_GameUIController->GetPrimarySameTypeActors(PrimarySameTypeUnits);
	for (auto EachPrimary : PrimarySameTypeUnits)
	{
		if (not IsValid(EachPrimary))
		{
			continue;
		}
		UTrainerComponent* TrainerComp = EachPrimary->FindComponentByClass<UTrainerComponent>();
		if (not IsValid(TrainerComp))
		{
			continue;
		}
		RallyPointCommand.SubObject.Owner.Actor = EachPrimary;
		RallyPointCommand.SubObject.LocalObjectPointer = TrainerComp;
		FRTSPlayerCommandRouter::Submit(*this, RallyPointCommand, RallyPointResult);
		AmountCommandsExe++;
	}
	return AmountCommandsExe;
}

uint32 ACPPController::OrderUnitsAttackGround(const FVector& GroundLocation)
{
	uint32 AmountCommandsExe = 0;
	const bool bResetCommandQueueFirst = !bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder AttackGroundOrder(
		*this, ERTSUnitOrderKind::AttackGround, bResetCommandQueueFirst);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		AmountCommandsExe += AttackGroundOrder.SubmitTo(EachSquad, GroundLocation) ==
			ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		AmountCommandsExe += AttackGroundOrder.SubmitTo(EachPawn, GroundLocation) ==
			ECommandQueueError::NoError;
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		AmountCommandsExe += AttackGroundOrder.SubmitTo(EachActor, GroundLocation) ==
			ECommandQueueError::NoError;
	}
	return AmountCommandsExe;
}

namespace ConversionButtonHelpers
{
	// A nomadic vehicle can show one conversion button per conversion type, so the id alone is not enough.
	bool GetHasConversionEntry(ICommands& Commands, const EAbilityID ConversionAbility, const int32 ConversionType)
	{
		const TArray<FUnitAbilityEntry> CardEntries = Commands.GetUnitAbilityEntries();
		return CardEntries.ContainsByPredicate([ConversionAbility, ConversionType](const FUnitAbilityEntry& Entry)
		{
			return Entry.AbilityId == ConversionAbility && Entry.CustomType == ConversionType;
		});
	}
}

void ACPPController::DirectActionButtonConversion(const EAbilityID ConversionAbility, const int32 ConversionType)
{
	EnsureSelectionsAreRTSValid();
	uint32 CommandsExecuted = 0;
	const bool bEnable = ConversionAbility == EAbilityID::IdEnableResourceConversion;
	PlayerUnitOrderHelpers::FPlayerUnitSetting ConversionSetting(
		*this, ERTSPlayerCommandType::SetResourceConversionEnabled);
	ConversionSetting.Command.CustomType = ConversionType;
	ConversionSetting.Command.SetFlag(RTSPlayerCommandFlags::Enable, bEnable);
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (not ConversionButtonHelpers::GetHasConversionEntry(*EachPawn, ConversionAbility, ConversionType))
		{
			continue;
		}
		ConversionSetting.SubmitTo(EachPawn);
		++CommandsExecuted;
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		if (not ConversionButtonHelpers::GetHasConversionEntry(*EachActor, ConversionAbility, ConversionType))
		{
			continue;
		}
		ConversionSetting.SubmitTo(EachActor);
		++CommandsExecuted;
	}
	if (CommandsExecuted > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdGeneral_Confirm),
		                                false, false);
	}
}


uint32 ACPPController::RotateUnitsToDirection(
	const FRotator& RotateToDirection)
{
	EnsureSelectionsAreRTSValid();
	uint32 commandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder RotateOrder(*this, ERTSUnitOrderKind::RotateTowards, !bIsHoldingShift);
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		commandsExe += RotateOrder.SubmitTo(EachPawn, FVector::ZeroVector, RotateToDirection)
			== ECommandQueueError::NoError;
	}
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		commandsExe += RotateOrder.SubmitTo(EachSquad, FVector::ZeroVector, RotateToDirection)
			== ECommandQueueError::NoError;
	}
	return commandsExe;
}

uint32 ACPPController::RotateUnitsToLocation(const FVector& RotateLocation)
{
	EnsureSelectionsAreRTSValid();
	uint32 commandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder RotateOrder(*this, ERTSUnitOrderKind::RotateTowards, !bIsHoldingShift);
	if (FRTSPlayers::HasMatchRoles())
	{
		RotateOrder.Command.Location = RotateLocation;
		RotateOrder.Command.CustomType = 1;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		const FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(
			EachPawn->GetActorLocation(), RotateLocation);
		commandsExe += RotateOrder.SubmitTo(EachPawn, FVector::ZeroVector, LookAtRotation) ==
			ECommandQueueError::NoError;
	}
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		const FRotator LookAtRotation = UKismetMathLibrary::FindLookAtRotation(
			EachSquad->GetActorLocation(), RotateLocation);
		commandsExe += RotateOrder.SubmitTo(EachSquad, FVector::ZeroVector, LookAtRotation) ==
			ECommandQueueError::NoError;
	}
	return commandsExe;
}

/*--------------------------------- ACTION BUTTON ---------------------------------*/

void ACPPController::ActivateActionButton(const int32 ActionButtonAbilityIndex)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (bM_IsActionButtonActive)
	{
		DeactivateActionButton();
	}
	const FUnitAbilityEntry ActiveAbilityEntry = M_GameUIController->GetActiveAbilityEntry(ActionButtonAbilityIndex);

	if (ActiveAbilityEntry.AbilityId == EAbilityID::IdNoAbility)
	{
		return;
	}
	EnsureSelectionsAreRTSValid();
	M_ActiveAbility = ActiveAbilityEntry.AbilityId;
	if (PDMergeUI::IsPanelAbility(M_ActiveAbility))
	{
		bM_IsActionButtonActive = ArmPDMergeAction(M_ActiveAbility, ActiveAbilityEntry.CustomType);
		if (bM_IsActionButtonActive)
		{
			ShowActionCursorIndicator(ActionButtonAbilityIndex, ActiveAbilityEntry);
		}
		else
		{
			M_ActiveAbility = EAbilityID::IdNoAbility;
		}
		return;
	}
	if (M_ActiveAbility == EAbilityID::IdPDAbility)
	{
		TArray<AActor*> PDUnits;
		PDUnits.Append(TSelectedPawnMasters);
		PDUnits.Append(TSelectedSquadControllers);
		bM_IsActionButtonActive = PDAbilityInput::Press(*this, PDUnits, ActiveAbilityEntry.CustomType);
		if (bM_IsActionButtonActive)
		{
			ShowActionCursorIndicator(ActionButtonAbilityIndex, ActiveAbilityEntry);
		}
		else
		{
			M_ActiveAbility = EAbilityID::IdNoAbility;
		}
		return;
	}
	// switch to determine if ability needs to be executed immediately
	switch (M_ActiveAbility)
	{
	case EAbilityID::IdStop:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Stop imm");
		}
		this->DirectActionButtonStop();
		break;
	case EAbilityID::IdProne:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Prone imm");
		}
		this->DirectActionButtonProne();
		break;
	case EAbilityID::IdSwitchWeapon:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Switch weapon imm");
		}
		this->DirectActionButtonSwitchWeapon();
		break;
	case EAbilityID::IdSwitchMelee:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Switch Melee weapon imm");
		}
		this->DirectActionButtonSwitchMelee();
		break;
	case EAbilityID::IdCreateBuilding:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Create building imm");
		}
		this->DirectActionButtonCreateBuilding();
		break;
	case EAbilityID::IdDigIn:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Dig in imm");
		}
		this->DirectActionButtonDigIn();
		break;
	case EAbilityID::IdBreakCover:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Break cover imm");
		}
		this->DirectActionButtonBreakCover();
		break;
	case EAbilityID::IdPickUpBridge:
		this->DirectActionButtonPickUpBridge();
		break;
	case EAbilityID::IdReturnCargo:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Return cargo imm");
		}
		this->DirectActionButtonReturnCargo();
		break;
	case EAbilityID::IdFireRockets:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Fire Rockets");
		}
		this->DirectionActionButtonFireRockets();
		break;
	case EAbilityID::IdCancelRocketFire:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("cancel fire Rockets");
		}
		this->DirectActionButtonCancelRocketFire();
		break;
	case EAbilityID::IdReturnToBase:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("return to base");
		}
		this->DirectActionButtonReturnToBase();
		break;
	case EAbilityID::IdRetreat:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("retreat");
		}
		this->DirectActionButtonRetreat();
		break;
	case EAbilityID::IdAttackGround:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("attack ground");
		}
		this->DirectActionButtonAttackGround();
		DetermineShowAimAbilityAtCursorProjection(M_ActiveAbility, ActiveAbilityEntry.CustomType);
		break;
	case EAbilityID::IdGrapple:
		bM_IsActionButtonActive = true;
		DetermineShowAimAbilityAtCursorProjection(M_ActiveAbility, ActiveAbilityEntry.CustomType);
		break;
	case EAbilityID::IdThrowGrenade:
		this->DirectActionButtonThrowGrenade(static_cast<EGrenadeAbilityType>(ActiveAbilityEntry.CustomType));
		DetermineShowAimAbilityAtCursorProjection(M_ActiveAbility, ActiveAbilityEntry.CustomType);
		break;
	case EAbilityID::IdCancelThrowGrenade:
		this->DirectActionButtonCancelThrowGrenade(static_cast<EGrenadeAbilityType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdAimAbility:
		this->DirectActionButtonAimAbility(static_cast<EAimAbilityType>(ActiveAbilityEntry.CustomType));
		DetermineShowAimAbilityAtCursorProjection(M_ActiveAbility, ActiveAbilityEntry.CustomType);
		break;
	case EAbilityID::IdAttachedWeapon:
		this->DirectActionButtonAttachedWeaponAbility(
			static_cast<EAttachWeaponAbilitySubType>(ActiveAbilityEntry.CustomType));
		DetermineShowAimAbilityAtCursorProjection(M_ActiveAbility, ActiveAbilityEntry.CustomType);
		break;
	case EAbilityID::IdCancelAimAbility:
		this->DirectActionButtonCancelAimAbility(static_cast<EAimAbilityType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdSwapTurret:
		this->DirectActionButtonSwapTurret(static_cast<ETurretSwapAbility>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdApplyBehaviour:
		this->DirectActionButtonBehaviourAbility(static_cast<EBehaviourAbilityType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdActivateMode:
		this->DirectActionButtonActivateModeAbility(static_cast<EModeAbilityType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdDisableMode:
		this->DirectActionButtonDisableModeAbility(static_cast<EModeAbilityType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdFieldConstruction:
		this->DirectActionButtonFieldConstruction(static_cast<EFieldConstructionType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdResearchTechnology:
		this->DirectActionButtonResearchTechnology(static_cast<ETechnology>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdExitCargo:
		if constexpr (DeveloperSettings::Debugging::GAction_UI_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Exit cargo imm");
		}
		this->DirectActionButtonExitCargo();
		break;
	// Falls through.
	case EAbilityID::IdDisableResourceConversion:
	case EAbilityID::IdEnableResourceConversion:
		this->DirectActionButtonConversion(ActiveAbilityEntry.AbilityId, ActiveAbilityEntry.CustomType);
		break;
	case EAbilityID::IdReinforceSquad:
		this->DirectActionButtonReinforce();
		break;
	case EAbilityID::IdDetachTow:
		this->DirectActionButtonDetachTow();
		break;
	case EAbilityID::IdCrewRepair:
		DirectActionButtonCrewRepair(static_cast<ECrewRepairAbilityType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdHeal:
		ActivateActionButtonHeal(static_cast<EHealAbilityType>(ActiveAbilityEntry.CustomType));
		break;
	case EAbilityID::IdEnterCoverAndHold:
		DirectActionButtonEnterCoverAndHold();
		break;
	case EAbilityID::IdActivateShield:
		this->DirectActionButtonActivateShield();
		break;
	default:
		// execute a button on the next click
		bM_IsActionButtonActive = true;
		DetermineShowAimAbilityAtCursorProjection(M_ActiveAbility, ActiveAbilityEntry.CustomType);
	}
	if (bM_IsActionButtonActive)
	{
		OutlinerUpdateForActionButton(M_ActiveAbility);
		ShowActionCursorIndicator(ActionButtonAbilityIndex, ActiveAbilityEntry);
	}
}

void ACPPController::ShowActionCursorIndicator(const int32 ActionButtonIndex,
                                               const FUnitAbilityEntry& ArmedAbilityEntry)
{
	if (not GetIsValidActionCursorIndicator())
	{
		return;
	}
	// Tests may arm abilities without a game UI; the badge then simply stays hidden.
	UObject* ButtonIcon = IsValid(M_MainGameUI)
		                      ? M_MainGameUI->GetActionButtonIconResource(ActionButtonIndex)
		                      : nullptr;
	M_ActionCursorIndicator->SetArmedAction(ButtonIcon, ArmedAbilityEntry.AbilityId, ArmedAbilityEntry.CustomType);
}

void ACPPController::Tick_UpdateActionCursorIndicator(const FVector2D& MouseScreenPosition)
{
	if (not GetIsValidActionCursorIndicator())
	{
		return;
	}
	const bool bIsOverlayOpen = bM_IsInTechTree || bM_IsInFullMapView || bM_IsCinematicTakeOverActive;
	M_ActionCursorIndicator->UpdateIndicator(bM_IsActionButtonActive && not bIsOverlayOpen, MouseScreenPosition);
}

bool ACPPController::GetIsValidActionCursorIndicator() const
{
	if (IsValid(M_ActionCursorIndicator))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_ActionCursorIndicator",
		"GetIsValidActionCursorIndicator",
		this);
	return false;
}

/*--------------------------------- ACTION BUTTON ABILITIES ---------------------------------*/

bool ACPPController::ExecuteActionButtonSecondClick(
	AActor* ClickedActor,
	FVector& ClickedLocation)
{
	// ActiveAbility is set according to the primary selected unit, using ExecuteActionButton
	/* AbilityAttackCPP Calls the AttackUnit Event for InfantryMaster units
	* Shift is handled inside the AbilityCPPs
	*/
	switch (M_ActiveAbility)
	{
	case EAbilityID::IdNoAbility:
		// Nothing to do, button not bound to any ability.
		break;
	case EAbilityID::IdMove:
		this->ActionButtonMove(ClickedLocation);
		break;
	case EAbilityID::IdReverseMove:
		this->ActionButtonReverse(ClickedLocation);
		break;
	case EAbilityID::IdAttack:
		this->ActionButtonAttack(ClickedActor, ClickedLocation);
		break;
	case EAbilityID::IdAttackGround:
		this->ActionButtonAttackGround(ClickedLocation);
		break;
	case EAbilityID::IdPDAbility:
		{
			EnsureSelectionsAreRTSValid();
			TArray<AActor*> PDUnits;
			PDUnits.Append(TSelectedPawnMasters);
			PDUnits.Append(TSelectedSquadControllers);
			PDAbilityInput::Click(*this, PDUnits, ClickedActor, ClickedLocation);
			break;
		}
	case EAbilityID::IdPatrol:
	case EAbilityID::IdMarch:
		this->ActionButtonPatrol(ClickedLocation, M_ActiveAbility);
		break;
	case EAbilityID::IdGrapple:
		{
			EnsureSelectionsAreRTSValid();
			PlayerUnitOrderHelpers::FPlayerUnitOrder GrappleOrder(
				*this, ERTSUnitOrderKind::GrappleToLocation, not bIsHoldingShift);
			for (ASquadController* Squad : TSelectedSquadControllers)
			{
				GrappleOrder.SubmitTo(Squad, ClickedLocation);
			}
			break;
		}
	case EAbilityID::IdThrowGrenade:
		this->ActionButtonThrowGrenade(ClickedLocation, M_ActiveGrenadeAbilityType);
		break;
	case EAbilityID::IdAimAbility:
		this->ActionButtonAimAbility(ClickedLocation, M_ActiveAimAbilityType);
		break;
	case EAbilityID::IdAttachedWeapon:
		this->ActionButtonAttachedWeaponAbility(ClickedLocation, M_ActiveAttachedWeaponAbilityType);
		break;
	case EAbilityID::IdRotateTowards:
		this->ActionButtonRotateTowards(ClickedLocation);
		break;
	case EAbilityID::IdHarvestResource:
		ActionButtonHarvestResource(ClickedActor, ClickedLocation);
		break;
	case EAbilityID::IdScavenge:
		ActionButtonScavenge(ClickedActor, ClickedLocation);
		break;
	case EAbilityID::IdRepair:
		ActionButtonRepair(ClickedActor);
		break;
	case EAbilityID::IdHeal:
		ActionButtonHeal(ClickedActor);
		break;
	case EAbilityID::IdTowActor:
		ActionButtonTowActorSecondClick(ClickedActor, ClickedLocation);
		break;
	default:
		break;
	}
	return true;
}

void ACPPController::ActionButtonTowActorSecondClick(AActor* ClickedActor, const FVector& ClickedLocation)
{
	if (not GetIsValidGameUIController())
	{
		return;
	}

	AActor* PrimarySelectedActor = M_GameUIController->GetPrimarySelectedUnit();
	if (not IsValid(PrimarySelectedActor) || not IsValid(ClickedActor))
	{
		return;
	}

	const ETowAbilityType TowAbilityType = M_GameUIController->GetTowActorTypeOfPrimarySelectedActor();
	if (TowAbilityType == ETowAbilityType::DefaultTeamWeapon)
	{
		ActionButtonTowActorSecondClick_DefaultTeamWeapon(PrimarySelectedActor, ClickedActor, ClickedLocation);
		return;
	}

	ActionButtonTowActorSecondClick_VehicleHook(PrimarySelectedActor, ClickedActor, ClickedLocation);
}

void ACPPController::ActionButtonTowActorSecondClick_DefaultTeamWeapon(AActor* PrimarySelectedActor,
                                                                       AActor* ClickedActor,
                                                                       const FVector& ClickedLocation)
{
	ATankMaster* ClickedTowVehicle = Cast<ATankMaster>(ClickedActor);
	if (not IsValid(ClickedTowVehicle))
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::clickedActorCannotTowOurUnit, false, true);
		return;
	}

	UVehicleTowComponent* ClickedTowVehicleComp = ClickedTowVehicle->FindComponentByClass<UVehicleTowComponent>();
	if (not IsValid(ClickedTowVehicleComp) || not ClickedTowVehicleComp->IsTowFree())
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::clickedActorCannotTowOurUnit, false, true);
		return;
	}

	AActor* TowTargetActor = PrimarySelectedActor;
	UTowedActorComponent* PrimarySelectedTowedComponent = nullptr;
	ETowedActorTarget TowSubtype = ETowedActorTarget::TowVehicle;

	if (ATeamWeaponController* TeamWeaponController = Cast<ATeamWeaponController>(PrimarySelectedActor))
	{
		PrimarySelectedTowedComponent = TeamWeaponController->GetControlledTeamWeaponTowedActorComponentNoReport();
		if (not IsValid(PrimarySelectedTowedComponent))
		{
			RTSFunctionLibrary::ReportError(
				"the ability activated was for towing but the primary selected actor (team weapon)"
				"has no towed actor component!! \n "
				+ PrimarySelectedActor->GetName());
			return;
		}

		TowTargetActor = PrimarySelectedTowedComponent->GetOwner();
		TowSubtype = ETowedActorTarget::TowTeamWeapon;
		if (not FAbilityHelpers::GetCanTowTeamWeaponWithCurrentCargoCapacity(
			ClickedTowVehicle,
			TeamWeaponController,
			PrimarySelectedTowedComponent))
		{
			PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::clickedActorCannotTowUnitDuetoHavingEnoughCargoCapacity,

			                       false, true);
			return;
		}
	}
	else
	{
		// For other actors that have the tow component set to team weapon
		PrimarySelectedTowedComponent = PrimarySelectedActor->FindComponentByClass<UTowedActorComponent>();
		if (not IsValid(PrimarySelectedTowedComponent) || not PrimarySelectedTowedComponent->IsTowFree())
		{
			PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::clickedActorCannotTowOurUnit, false, true);
			return;
		}
	}

	if (not IsValid(TowTargetActor))
	{
		return;
	}

	// The clicked vehicle gets the order; the selected unit is its target.
	PlayerUnitOrderHelpers::FPlayerUnitOrder TowOrder(*this, ERTSUnitOrderKind::TowActor, not bIsHoldingShift);
	TowOrder.Command.Target.Actor = TowTargetActor;
	TowOrder.Command.CustomType = static_cast<int32>(TowSubtype);
	if (TowOrder.SubmitTo(ClickedTowVehicle) == ECommandQueueError::NoError)
	{
		const bool bResetAllPlacementEffects = not bIsHoldingShift;
		constexpr bool bForcePlayVoiceLine = false;
		CreateVfxAndVoiceLineForIssuedCommand(
			bResetAllPlacementEffects,
			1,
			ClickedLocation,
			ECommandType::ClickedTowVehicle,
			EAbilityID::IdTowActor,
			bForcePlayVoiceLine);
		return;
	}

	PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::clickedActorCannotTowOurUnit, false, true);
}

void ACPPController::ActionButtonTowActorSecondClick_VehicleHook(AActor* PrimarySelectedActor, AActor* ClickedActor,
                                                                 const FVector& ClickedLocation)
{
	ICommands* PrimarySelectedCommandsInterface = Cast<ICommands>(PrimarySelectedActor);
	if (not PrimarySelectedCommandsInterface)
	{
		return;
	}
	UVehicleTowComponent* PrimaryTowComp = PrimarySelectedActor->FindComponentByClass<UVehicleTowComponent>();
	if (not IsValid(PrimaryTowComp) || not PrimaryTowComp->IsTowFree())
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::PrimaryActorCannotTow, false, true);
		RTSFunctionLibrary::ReportError("the primary actor started an ability of VehicleHook for towing but either has"
			"no vehicle tow comp or is already towing somehting!"
			"\n Name: " + PrimarySelectedActor->GetName());
		return;
	}
	UTowedActorComponent* TowedActorComp = Cast<UTowedActorComponent>(
		ClickedActor->GetComponentByClass(UTowedActorComponent::StaticClass()));
	if (not IsValid(TowedActorComp) || not TowedActorComp->IsTowFree())
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::clickedActorCannotBeTowed, false, true);
		return;
	}

	// Make sure that the vehicle that will execute the tow command knows whether it is a team weapon or vehicle target.
	bool bIsTowingATeamWeapon = ClickedActor->IsA(ATeamWeapon::StaticClass());
	ETowedActorTarget TowTargetType = bIsTowingATeamWeapon
		                                  ? ETowedActorTarget::TowTeamWeapon
		                                  : ETowedActorTarget::TowVehicle;

	PlayerUnitOrderHelpers::FPlayerUnitOrder TowOrder(*this, ERTSUnitOrderKind::TowActor, not bIsHoldingShift);
	TowOrder.Command.Target.Actor = ClickedActor;
	TowOrder.Command.CustomType = static_cast<int32>(TowTargetType);
	if (TowOrder.SubmitTo(PrimarySelectedActor) !=
		ECommandQueueError::NoError)
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::PrimaryActorCannotTow, false, true);
		return;
	}

	const bool bResetAllPlacementEffects = not bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects,
		1,
		ClickedLocation,
		ECommandType::ClickedTowableActor,
		EAbilityID::IdTowActor,
		bForcePlayVoiceLine);
}

void ACPPController::ActionButtonAttack(AActor* ClickedActor, FVector& ClickedLocation)
{
	if (not GetIsValidCommandTypeDecoder())
	{
		return;
	}
	FTargetUnion TargetUnion;

	// Set the correct targeted actor in the union.
	ECommandType Command = M_CommandTypeDecoder->DecodeTargetedActor(ClickedActor, TargetUnion);

	// A crow in front of an enemy never takes the click meant for that enemy.
	const bool bClickedEnemy = Command == ECommandType::EnemyActor || Command == ECommandType::EnemyCharacter;
	if (not bClickedEnemy && ActionButtonAttack_PickCrowUnderCursor(ClickedActor, ClickedLocation))
	{
		Command = M_CommandTypeDecoder->DecodeTargetedActor(ClickedActor, TargetUnion);
	}

	if (Command == ECommandType::ScavengeObject)
	{
		// We switch the command to an attack command as the player wants to destroy an env object.
		Command = ECommandType::DestroyScavengableObject;
	}

	if (Command == ECommandType::DestructableEnvActor || Command == ECommandType::HarvestResource)
	{
		// We switch the command to an attack command as the player wants to destroy an env object.
		Command = ECommandType::DestroyDestructableEnvActor;
	}
	CheckAttackCommandForAttackGround(Command);
	CheckAttackCommandForAttackMove(Command);
	EAbilityID AbilityActivated;
	const uint32 CommandsExe = IssueCommandToSelectedUnits(Command, AbilityActivated, TargetUnion, ClickedLocation,
	                                                       ClickedActor);

	// Note that we display the attack placement effect but that the targeted actor may very well be an allied
	// unit, in this case IssueCommandToSelectedUnits issues a movement command but the attack effect is displayed
	// as part of the attack button. The voice line will then still be movement as that is the activated ability!
	// A click on the ground is an attack move, which plays the attack voice line.
	const bool bResetAllPlacementEffects = !bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ClickedLocation, ECommandType::Attack, AbilityActivated,
		bForcePlayVoiceLine);

	if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
	{
		DebugActorAndCommand(ClickedActor, Command);
	}
}

bool ACPPController::ActionButtonAttack_PickCrowUnderCursor(AActor*& OutClickedActor, FVector& OutClickedLocation) const
{
	FVector RayStart = FVector::ZeroVector;
	FVector RayDirection = FVector::ZeroVector;
	if (not DeprojectMousePositionToWorld(RayStart, RayDirection))
	{
		return false;
	}
	// Only up to what the cursor hit: a crow behind a wall or under a clicked unit is not picked.
	const float MaxRayDistance = FVector::Dist(RayStart, OutClickedLocation);
	ACrowHitProxy* const CrowUnderCursor = ACrowHitProxy::FindCrowOnRay(
		GetWorld(), RayStart, RayDirection, MaxRayDistance);
	if (not IsValid(CrowUnderCursor))
	{
		return false;
	}
	OutClickedActor = CrowUnderCursor;
	OutClickedLocation = CrowUnderCursor->GetActorLocation();
	return true;
}

void ACPPController::ActionButtonAttackGround(const FVector& ClickedLocation)
{
	EnsureSelectionsAreRTSValid();
	const uint32 CommandsExe = OrderUnitsAttackGround(ClickedLocation);
	const bool bResetAllPlacementEffects = not bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ClickedLocation, ECommandType::AttackGround,
		EAbilityID::IdAttackGround, bForcePlayVoiceLine);
}

void ACPPController::CheckAttackCommandForAttackGround(ECommandType& OutCommandType) const
{
	switch (OutCommandType)
	{
	// IF we have a regular attack command, do not change anything.
	case ECommandType::Attack:
	case ECommandType::EnemyActor:
	case ECommandType::EnemyCharacter:
	case ECommandType::DestroyScavengableObject:
	case ECommandType::DestroyDestructableEnvActor:
		break;
	default:
		if (bIsHoldingControl)
		{
			// If CTRL is held, we convert the command to an attack ground command.
			OutCommandType = ECommandType::AttackGround;
		}
	}
}


void ACPPController::CheckAttackCommandForAttackMove(ECommandType& OutCommandType) const
{
	if (OutCommandType == ECommandType::Movement)
	{
		OutCommandType = ECommandType::AttackMove;
	}
}

void ACPPController::ActionButtonMove(FVector& MoveLocation)
{
	if (not GetIsValidFormationController())
	{
		return;
	}
	M_FormationController->InitiateMovement(MoveLocation, &TSelectedSquadControllers, &TSelectedPawnMasters,
	                                        &TSelectedActorsMasters);
	uint32 CommandsExe = 0;
	// Fore move to clicked location regardless of clicked actor.
	ECommandType CommandType = ECommandType::Movement;
	EAbilityID AbilityActivated;
	CommandsExe = IssueCommandToSelectedUnits(CommandType, AbilityActivated, FTargetUnion(), MoveLocation, nullptr);

	const bool bResetAllPlacementEffects = !bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, MoveLocation, CommandType, AbilityActivated, bForcePlayVoiceLine);


	if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("actionbutton Move!", FColor::Blue);
	}
}

void ACPPController::ActionButtonRotateTowards(const FVector& RotateLocation)
{
	uint32 CommandsExe = 0;

	CommandsExe = RotateUnitsToLocation(RotateLocation);
	const bool bResetAllPlacementEffects = !bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, RotateLocation, ECommandType::RotateTowards,
		EAbilityID::IdRotateTowards, bForcePlayVoiceLine);

	if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("actionbutton RotateTowards towards!", FColor::Blue);
	}
}

void ACPPController::ActionButtonRepair(AActor* ClickedActor)
{
	if (!RTSFunctionLibrary::RTSIsValid(ClickedActor))
	{
		return;
	}
	uint32 CommandsExe = IssueOrderRepairToAllSelectedUnits(ClickedActor);
	const bool bResetAllPlacementEffects = !bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ClickedActor->GetActorLocation(), ECommandType::Repair,
		EAbilityID::IdRepair, bForcePlayVoiceLine);
}

int32 ACPPController::IssueOrderRepairToAllSelectedUnits(AActor* ClickedActor)
{
	if (not FRTSRepairHelpers::GetIsUnitValidForRepairs(ClickedActor))
	{
		FRTSRepairHelpers::Debug_Repair("Clicked actor in cpp controler is not valid for repairs");
		return 0;
	}
	EnsureSelectionsAreRTSValid();
	uint32 CommandsExe = 0;
	const bool bResetCommandQueueFirst = !bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder RepairOrder(*this, ERTSUnitOrderKind::RepairActor, bResetCommandQueueFirst);
	RepairOrder.Command.Target.Actor = ClickedActor;
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += RepairOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += RepairOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += RepairOrder.SubmitTo(EachActor) == ECommandQueueError::NoError;
	}
	return CommandsExe;
}

void ACPPController::ActionButtonReverse(const FVector ReverseLocation)
{
	FRotator AfterMovementRotation = FRotator::ZeroRotator;
	if (not GetIsValidFormationController())
	{
		return;
	}
	uint32 CommandsExe = 0;
	M_FormationController->InitiateMovement(ReverseLocation, &TSelectedSquadControllers, &TSelectedPawnMasters,
	                                        &TSelectedActorsMasters);
	if (bIsHoldingShift)
	{
		constexpr bool bResetQueue = false;
		PlayerUnitOrderHelpers::FPlayerUnitOrder ReverseOrder(
			*this, ERTSUnitOrderKind::ReverseUnitToLocation, bResetQueue);
		for (const auto EachPawn : TSelectedPawnMasters)
		{
			if (not IsValid(EachPawn->GetRTSComponent()))
			{
				RTSFunctionLibrary::ReportErrorVariableNotInitialised(EachPawn, "RTSComponent", "ActionButtonReverse",
				                                                      EachPawn);
				continue;
			}
			CommandsExe += ReverseOrder.SubmitTo(
				EachPawn,
				M_FormationController->UseFormationPosition(
					EachPawn->GetRTSComponent(), AfterMovementRotation, EachPawn)
			) == ECommandQueueError::NoError;
		}
	}
	else
	{
		constexpr bool bResetQueue = true;
		PlayerUnitOrderHelpers::FPlayerUnitOrder ReverseOrder(
			*this, ERTSUnitOrderKind::ReverseUnitToLocation, bResetQueue);
		for (const auto EachPawn : TSelectedPawnMasters)
		{
			if (not IsValid(EachPawn->GetRTSComponent()))
			{
				RTSFunctionLibrary::ReportErrorVariableNotInitialised(EachPawn, "RTSComponent", "ActionButtonReverse",
				                                                      EachPawn);
				continue;
			}
			CommandsExe += ReverseOrder.SubmitTo(
				EachPawn,
				M_FormationController->UseFormationPosition(
					EachPawn->GetRTSComponent(), AfterMovementRotation, EachPawn)
			) == ECommandQueueError::NoError;
		}
	}
	const bool bResetAllPlacementEffects = !bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	// Command type movement to create movement effect at reverse location.
	// Activated ability is set to reverse for proper Voice Line.
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ReverseLocation, ECommandType::Movement,
		EAbilityID::IdReverseMove, bForcePlayVoiceLine);
	if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("actionbutton Reverse move!", FColor::Blue);
	}
}


void ACPPController::ActionButtonHarvestResource(AActor* ClickedActor, const FVector& ClickedLocation)
{
	ACPPResourceMaster* Resource = Cast<ACPPResourceMaster>(ClickedActor);
	EAbilityID AbilityActivated = EAbilityID::IdHarvestResource;
	ECommandType CommandType = ECommandType::HarvestResource;
	const uint32 CommandsExe = IssueOrderHarvestResource(Resource, AbilityActivated, CommandType, ClickedLocation);
	const bool bResetAllPlacementEffects = not bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ClickedLocation, CommandType, AbilityActivated, bForcePlayVoiceLine);
}

void ACPPController::ActionButtonPatrol(const FVector& ClickedLocation, const EAbilityID PatrolAbility)
{
	FRotator AfterMovementRotation = FRotator::ZeroRotator;
	if (not GetIsValidFormationController())
	{
		return;
	}
	uint32 CommandsExe = 0;
	M_FormationController->InitiateMovement(ClickedLocation, &TSelectedSquadControllers, &TSelectedPawnMasters,
	                                        &TSelectedActorsMasters);
	const ERTSUnitOrderKind PatrolOrderKind = PatrolAbility == EAbilityID::IdMarch
		? ERTSUnitOrderKind::MarchToLocation
		: ERTSUnitOrderKind::PatrolToLocation;
	PlayerUnitOrderHelpers::FPlayerUnitOrder PatrolOrder(*this, PatrolOrderKind, !bIsHoldingShift);
	if (FRTSPlayers::HasMatchRoles())
	{
		PatrolOrder.Command.Location = ClickedLocation;
		PatrolOrder.Command.CustomType = int32(M_FormationController->GetCurrentFormation());
	}
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		if (not IsValid(EachSquad->GetRTSComponent()))
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(EachSquad, "RTSComponent", "ActionButtonPatrol",
			                                                      EachSquad);
			continue;
		}
		const FVector FormationLocation = M_FormationController->UseFormationPosition(
			EachSquad->GetRTSComponent(), AfterMovementRotation, EachSquad);
		const ECommandQueueError Error = PatrolOrder.SubmitTo(EachSquad, FormationLocation);
		CommandsExe += Error == ECommandQueueError::NoError;
	}
	const bool bResetAllPlacementEffects = !bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	// Command type movement to create movement effect at Patrol location.
	// Activated ability is set to Movement for proper Voice Line.
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExe, ClickedLocation, ECommandType::Movement,
		EAbilityID::IdMove, bForcePlayVoiceLine);

	if (CommandsExe > 0)
		if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("actionbutton Patrol!", FColor::Blue);
		}
}

void ACPPController::ActionButtonThrowGrenade(const FVector& ClickedLocation,
                                              const EGrenadeAbilityType GrenadeAbilityType)
{
	EnsureSelectionsAreRTSValid();

	int32 CommandsExe = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder GrenadeOrder(*this, ERTSUnitOrderKind::ThrowGrenade, bResetCommandQueueFirst);
	GrenadeOrder.Command.CustomType = static_cast<int32>(GrenadeAbilityType);

	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += GrenadeOrder.SubmitTo(EachSquad, ClickedLocation)
			== ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += GrenadeOrder.SubmitTo(EachPawn, ClickedLocation)
			== ECommandQueueError::NoError;
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += GrenadeOrder.SubmitTo(EachActor, ClickedLocation)
			== ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdThrowGrenade),
		                                false);
	}
}

void ACPPController::ActionButtonAimAbility(const FVector& ClickedLocation, const EAimAbilityType AimAbilityType)
{
	EnsureSelectionsAreRTSValid();

	int32 CommandsExe = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder AimOrder(*this, ERTSUnitOrderKind::AimAbility, bResetCommandQueueFirst);
	AimOrder.Command.CustomType = static_cast<int32>(AimAbilityType);

	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += AimOrder.SubmitTo(EachSquad, ClickedLocation)
			== ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += AimOrder.SubmitTo(EachPawn, ClickedLocation)
			== ECommandQueueError::NoError;
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += AimOrder.SubmitTo(EachActor, ClickedLocation)
			== ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdAimAbility),
		                                false);
	}
}

void ACPPController::ActionButtonAttachedWeaponAbility(
	const FVector& ClickedLocation, const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
	EnsureSelectionsAreRTSValid();

	int32 CommandsExe = 0;
	int32 AbilityNotInRangeCount = 0;
	int32 AttemptedCount = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder AttachedWeaponOrder(
		*this, ERTSUnitOrderKind::FireAttachedWeaponAbility, bResetCommandQueueFirst);
	AttachedWeaponOrder.Command.CustomType = static_cast<int32>(AttachedWeaponAbilityType);

	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (not IsValid(FAbilityHelpers::GetAttachedWeaponAbilityComponent(AttachedWeaponAbilityType, EachPawn)))
		{
			continue;
		}

		const ECommandQueueError Result = AttachedWeaponOrder.SubmitTo(EachPawn, ClickedLocation);
		AttemptedCount++;
		CommandsExe += Result == ECommandQueueError::NoError;
		AbilityNotInRangeCount += Result == ECommandQueueError::AbilityNotInCastRange;
	}

	for (const auto EachActor : TSelectedActorsMasters)
	{
		if (not IsValid(FAbilityHelpers::GetAttachedWeaponAbilityComponent(AttachedWeaponAbilityType, EachActor)))
		{
			continue;
		}

		const ECommandQueueError Result = AttachedWeaponOrder.SubmitTo(EachActor, ClickedLocation);
		AttemptedCount++;
		CommandsExe += Result == ECommandQueueError::NoError;
		AbilityNotInRangeCount += Result == ECommandQueueError::AbilityNotInCastRange;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdAttachedWeapon),
			false);
		return;
	}

	if (AttemptedCount > 0 && AbilityNotInRangeCount == AttemptedCount)
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::AbilityNotInRange, true, true);
	}
}

/*--------------------------------- Action Button DIRECT ABILITIES---------------------------------*/

void ACPPController::DirectActionButtonStop()
{
	EnsureSelectionsAreRTSValid();
	// StopCommand takes no queue flag.
	constexpr bool bResetQueue = false;
	PlayerUnitOrderHelpers::FPlayerUnitOrder StopOrder(*this, ERTSUnitOrderKind::StopCommand, bResetQueue);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		StopOrder.SubmitTo(EachSquad);
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		StopOrder.SubmitTo(EachPawn);
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		StopOrder.SubmitTo(EachActor);
	}
	PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdStop),
	                                false, true);
}

void ACPPController::DirectActionButtonDigIn()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder DigInOrder(*this, ERTSUnitOrderKind::DigIn, !bIsHoldingShift);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += DigInOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += DigInOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdDigIn),
		                                false);
	}
}

void ACPPController::DirectActionButtonReinforce()
{
	EnsureSelectionsAreRTSValid();
	PlayerUnitOrderHelpers::FPlayerUnitOrder ReinforceOrder(*this, ERTSUnitOrderKind::Reinforce, !bIsHoldingShift);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		ReinforceOrder.SubmitTo(EachSquad);
	}
	PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdReinforceSquad),
	                                false);
}

void ACPPController::DirectActionButtonResearchTechnology(const ETechnology Technology)
{
	EnsureSelectionsAreRTSValid();

	AActor* PrimarySelectedUnit = GetPrimarySelectedUnit();
	if (not IsValid(PrimarySelectedUnit))
	{
		return;
	}

	ICommands* PrimarySelectedCommands = Cast<ICommands>(PrimarySelectedUnit);
	if (PrimarySelectedCommands == nullptr)
	{
		return;
	}

	const UResearchTechnologyAbilityComp* ResearchTechnologyComp =
		FAbilityHelpers::GetResearchTechnologyAbilityCompOfType(Technology, PrimarySelectedUnit);
	if (not IsValid(ResearchTechnologyComp))
	{
		return;
	}

	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ResearchOrder(
		*this, ERTSUnitOrderKind::ResearchTechnology, bResetCommandQueueFirst);
	ResearchOrder.Command.CustomType = static_cast<int32>(Technology);
	ResearchOrder.Command.RequiredTechnologies = ResearchTechnologyComp->GetRequiredTechnologiesForCurrentTechnology();
	const ECommandQueueError CommandQueueError = ResearchOrder.SubmitTo(PrimarySelectedUnit);

	if (CommandQueueError == ECommandQueueError::NoError)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdGeneral_Confirm),
			false);
		return;
	}
	const bool bIsMissingRequirement = CommandQueueError == ECommandQueueError::MissingTechRequirement
		|| CommandQueueError == ECommandQueueError::MissingBuildingRequirement;
	if (bIsMissingRequirement && GetIsValidPlayerAudioController())
	{
		M_PlayerAudioController->PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::TechnologyRequired);
	}
}

void ACPPController::DirectActionButtonFieldConstruction(const EFieldConstructionType ConstructionType)
{
	UFieldConstructionAbilityComponent* FieldConstructionComp = nullptr;
	AActor* NewConstructorCandidate = GetNewFieldConstructionCandidate(FieldConstructionComp, ConstructionType);
	if (not NewConstructorCandidate || not FieldConstructionComp)
	{
		return;
	}
	M_FieldConstructionCandidate.FieldConstructionActor = NewConstructorCandidate;
	M_FieldConstructionCandidate.FieldConstructionAbilityComponent = FieldConstructionComp;
	UStaticMesh* PreviewMesh = FieldConstructionComp->GetPreviewMesh();
	FFieldConstructionData ConstructionData = FieldConstructionComp->GetFieldConstructionData();
	StartFieldConstructionPreview(
		PreviewMesh,
		ConstructionData,
		NewConstructorCandidate,
		FieldConstructionComp
	);
}

void ACPPController::DirectionActionButtonFireRockets()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder FireRocketsOrder(*this, ERTSUnitOrderKind::FireRockets, !bIsHoldingShift);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += FireRocketsOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += FireRocketsOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdFireRockets),
		                                false, true);
	}
}

void ACPPController::DirectActionButtonCancelRocketFire()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder CancelRocketsOrder(*this, ERTSUnitOrderKind::CancelFireRockets, !bIsHoldingShift);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += CancelRocketsOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += CancelRocketsOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdCancelRocketFire),
		                                false);
	}
}

void ACPPController::DirectActionButtonReturnToBase()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ReturnToBaseOrder(*this, ERTSUnitOrderKind::ReturnToBase, !bIsHoldingShift);
	for (auto EachPawn : TSelectedPawnMasters)
	{
		AAircraftMaster* Aircraft = Cast<AAircraftMaster>(EachPawn);
		if (not Aircraft)
		{
			continue;
		}
		CommandsExe += ReturnToBaseOrder.SubmitTo(Aircraft) == ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdReturnToBase),
		                                false);
	}
}

void ACPPController::DirectActionButtonRetreat()
{
	EnsureSelectionsAreRTSValid();
	if (not GetIsValidPlayerHQ(false))
	{
		PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::NoMobileHQToFallBackto, true, true);
		return;
	}
	if (not GetIsValidGameUIController())
	{
		return;
	}

	constexpr float RetreatProjectionScale = 2.0f;
	bool bWasProjected = false;
	const FVector RetreatLocation = RTSFunctionLibrary::GetLocationProjected(
		this,
		M_PlayerHQ->GetActorLocation(),
		true,
		bWasProjected,
		RetreatProjectionScale);
	static_cast<void>(bWasProjected);

	// Make a copy as units get removed because retreating leads to deselection.
	TArray<ASquadController*> TempArray = TSelectedSquadControllers;

	const AActor* PrimarySelected = M_GameUIController->GetPrimarySelectedUnit();

	int32 CommandsExe = 0;
	const bool bResetQueue = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder RetreatOrder(*this, ERTSUnitOrderKind::RetreatToLocation, bResetQueue);
	for (ASquadController* EachSquad : TempArray)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquad))
		{
			continue;
		}
		CommandsExe += RetreatOrder.SubmitTo(EachSquad, RetreatLocation) ==
			ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		// Because if successful the primary selected unit is no longer in selection we play the voiceline here.
		if (GetIsValidPlayerAudioController() && IsValid(PrimarySelected))
		{
			M_PlayerAudioController->PlayVoiceLine(PrimarySelected, ERTSVoiceLine::FallBackToHQ, true, false);
		}
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdRetreat),
		                                false);
	}
}


void ACPPController::DirectActionButtonExitCargo()
{
	EnsureSelectionsAreRTSValid();

	int32 CommandsExe = 0;
	const bool bResetQueue = !bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ExitCargoOrder(*this, ERTSUnitOrderKind::ExitCargo, bResetQueue);

	// Exit cargo is a squad-driven action (infantry squads leaving a carrier),
	// so we issue it to selected squads.
	for (ASquadController* EachSquad : TSelectedSquadControllers)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquad))
		{
			continue;
		}
		CommandsExe += (ExitCargoOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError);
	}

	for (ASelectablePawnMaster* EachPawn : TSelectedPawnMasters)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachPawn))
		{
			continue;
		}

		CommandsExe += ExitCargoOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}

	// Buildings the player holds with soldiers inside empty themselves the same way.
	for (ASelectableActorObjectsMaster* EachActor : TSelectedActorsMasters)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachActor))
		{
			continue;
		}

		CommandsExe += ExitCargoOrder.SubmitTo(EachActor) == ECommandQueueError::NoError;
	}

	// Optional VO feedback if something actually executed.
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdExitCargo),
			false /*bForcePlay*/);
	}
}

void ACPPController::DirectActionButtonDetachTow()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExecuted = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder DetachTowOrder(*this, ERTSUnitOrderKind::DetachTow, bResetCommandQueueFirst);

	for (ASquadController* EachSquad : TSelectedSquadControllers)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquad))
		{
			continue;
		}

		CommandsExecuted += DetachTowOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}

	for (AActor* EachPawn : TSelectedPawnMasters)
	{
		ATankMaster* SelectedTank = Cast<ATankMaster>(EachPawn);
		if (not IsValid(SelectedTank))
		{
			continue;
		}

		CommandsExecuted += DetachTowOrder.SubmitTo(SelectedTank) == ECommandQueueError::NoError;
	}

	if (CommandsExecuted > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdDetachTow),
			false);
	}
}

void ACPPController::DirectActionButtonActivateShield()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExecuted = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ShieldOrder(*this, ERTSUnitOrderKind::ActivateShield, bResetCommandQueueFirst);

	for (ASelectablePawnMaster* SelectedPawn : TSelectedPawnMasters)
	{
		if (not RTSFunctionLibrary::RTSIsValid(SelectedPawn) || Cast<IShieldOwner>(SelectedPawn) == nullptr)
		{
			continue;
		}

		CommandsExecuted += ShieldOrder.SubmitTo(SelectedPawn) == ECommandQueueError::NoError;
	}

	if (CommandsExecuted <= 0)
	{
		return;
	}

	PlayVoiceLineForPrimarySelected(
		FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdActivateShield),
		false);
}

void ACPPController::DirectActionButtonPickUpBridge()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder PickUpOrder(*this, ERTSUnitOrderKind::PickUpBridge, !bIsHoldingShift);
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += PickUpOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdPickUpBridge),
		                                false);
	}
}

void ACPPController::DirectActionButtonBreakCover()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder BreakCoverOrder(*this, ERTSUnitOrderKind::BreakCover, !bIsHoldingShift);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += BreakCoverOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += BreakCoverOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdBreakCover),
		                                false);
	}
}

void ACPPController::DirectActionButtonEnterCoverAndHold()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExecuted = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder CoverOrder(*this, ERTSUnitOrderKind::EnterCoverAndHold, not bIsHoldingShift);
	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExecuted += CoverOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	if (CommandsExecuted > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdEnterCoverAndHold),
			false);
	}
}

void ACPPController::DirectActionButtonAttackGround()
{
	bM_IsActionButtonActive = true;
	AActor* const Primary = GetPrimarySelectedUnit();
	CreateAimAbilityRadius(Primary, GetAttackGroundRange(Primary));
}

float ACPPController::GetAttackGroundRange(AActor* const Primary) const
{
	if (not IsValid(Primary))
	{
		return 0.f;
	}
	if (const ATeamWeaponController* const TeamWeapon = Cast<ATeamWeaponController>(Primary))
	{
		return TeamWeapon->GetTeamWeaponRange();
	}
	if (ASquadController* const Squad = Cast<ASquadController>(Primary))
	{
		return Squad->GetSquadRange();
	}
	if (const AStandaloneTurret* const Turret = Cast<AStandaloneTurret>(Primary))
	{
		return Turret->GetMaxWeaponRange();
	}
	if (const AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(Primary))
	{
		return Aircraft->GetHighestAircraftWeaponRange();
	}

	// Includes hull weapons as well as turrets on vehicles and armed building expansions.
	FHoverWeaponRangeRadiusData WeaponRangeData;
	return TryGetMaxHoverWeaponRange(Primary, WeaponRangeData) ? WeaponRangeData.M_WeaponRange : 0.f;
}

void ACPPController::DirectActionButtonThrowGrenade(const EGrenadeAbilityType GrenadeAbilityType)
{
	M_ActiveGrenadeAbilityType = GrenadeAbilityType;
	bM_IsActionButtonActive = true;
}

void ACPPController::DirectActionButtonCancelThrowGrenade(const EGrenadeAbilityType GrenadeAbilityType)
{
	EnsureSelectionsAreRTSValid();

	int32 CommandsExe = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder CancelGrenadeOrder(
		*this, ERTSUnitOrderKind::CancelThrowingGrenade, bResetCommandQueueFirst);
	CancelGrenadeOrder.Command.CustomType = static_cast<int32>(GrenadeAbilityType);

	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += CancelGrenadeOrder.SubmitTo(EachSquad)
			== ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += CancelGrenadeOrder.SubmitTo(EachPawn)
			== ECommandQueueError::NoError;
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += CancelGrenadeOrder.SubmitTo(EachActor)
			== ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdCancelThrowGrenade),
			false);
	}
}

void ACPPController::DirectActionButtonAimAbility(const EAimAbilityType AimAbilityType)
{
	if (not GetIsValidGameUIController())
	{
		return;
	}
	M_ActiveAimAbilityType = AimAbilityType;
	bM_IsActionButtonActive = true;
	AActor* PrimarySelected = M_GameUIController->GetPrimarySelectedUnit();
	UAimAbilityComponent* AimAbilityComp = FAbilityHelpers::GetHasAimAbilityComponent(AimAbilityType, PrimarySelected);
	CreateAimAbilityRadius(PrimarySelected, IsValid(AimAbilityComp) ? AimAbilityComp->GetAimAbilityRange() : 0.f);
}

void ACPPController::CreateAimAbilityRadius(AActor* const Primary, const float FireRange)
{
	HideAimAbilityRadiusIfNeeded();
	if (not IsValid(Primary) || FireRange <= 0.f)
	{
		return;
	}
	AimAbilityRadiusIndex = URTSBlueprintFunctionLibrary::CreateRTSRadius(
		this,
		Primary->GetActorLocation(),
		// Note that we use range not radius as the radius is for the impact aim assist and this is to display the
		// full fire range of the ability.
		FireRange, ERTSRadiusType::FUllCircle_Weaponrange);
	if (AimAbilityRadiusIndex < 0)
	{
		RTSFunctionLibrary::ReportError(
			"ACPPController::CreateAimAbilityRadius: Failed to create radius actor!");
		return;
	}
	const FVector RadiusOffset = FVector(0.f, 0.f, 50.f);
	URTSBlueprintFunctionLibrary::AttachRTSRadiusToActor(this,
	                                                     AimAbilityRadiusIndex,
	                                                     Primary, RadiusOffset);
}

void ACPPController::HideAimAbilityRadiusIfNeeded()
{
	if (AimAbilityRadiusIndex >= 0)
	{
		// Hide previous.
		URTSBlueprintFunctionLibrary::HideRTSRadiusById(this, AimAbilityRadiusIndex);
		AimAbilityRadiusIndex = -1;
	}
}

void ACPPController::DirectActionButtonAttachedWeaponAbility(
	const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
	if (not GetIsValidGameUIController())
	{
		return;
	}
	M_ActiveAttachedWeaponAbilityType = AttachedWeaponAbilityType;
	bM_IsActionButtonActive = true;
	AActor* PrimarySelected = M_GameUIController->GetPrimarySelectedUnit();
	UAttachedWeaponAbilityComponent* AbilityComp = FAbilityHelpers::GetAttachedWeaponAbilityComponent(
		AttachedWeaponAbilityType, PrimarySelected);
	CreateAttachedWeaponAbilityRadius(PrimarySelected, AbilityComp);
}

void ACPPController::CreateAttachedWeaponAbilityRadius(
	AActor* Primary, const UAttachedWeaponAbilityComponent* AbilityComp)
{
	HideAttachedWeaponAbilityRadiusIfNeeded();
	if (not IsValid(Primary) || not IsValid(AbilityComp))
	{
		return;
	}

	AttachedWeaponAbilityRadiusIndex = URTSBlueprintFunctionLibrary::CreateRTSRadius(
		this,
		Primary->GetActorLocation(),
		AbilityComp->GetAttachedWeaponAbilityRange(),
		ERTSRadiusType::FUllCircle_Weaponrange);
	if (AttachedWeaponAbilityRadiusIndex < 0)
	{
		RTSFunctionLibrary::ReportError(
			"ACPPController::CreateAttachedWeaponAbilityRadius: Failed to create radius actor!");
		return;
	}
	const FVector RadiusOffset = FVector(0.f, 0.f, 50.f);
	URTSBlueprintFunctionLibrary::AttachRTSRadiusToActor(this,
	                                                     AttachedWeaponAbilityRadiusIndex,
	                                                     Primary, RadiusOffset);
}

void ACPPController::HideAttachedWeaponAbilityRadiusIfNeeded()
{
	if (AttachedWeaponAbilityRadiusIndex >= 0)
	{
		URTSBlueprintFunctionLibrary::HideRTSRadiusById(this, AttachedWeaponAbilityRadiusIndex);
		AttachedWeaponAbilityRadiusIndex = -1;
	}
}

void ACPPController::DirectActionButtonCancelAimAbility(const EAimAbilityType AimAbilityType)
{
	EnsureSelectionsAreRTSValid();

	int32 CommandsExe = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder CancelAimOrder(
		*this, ERTSUnitOrderKind::CancelAimAbility, bResetCommandQueueFirst);
	CancelAimOrder.Command.CustomType = static_cast<int32>(AimAbilityType);

	for (const auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += CancelAimOrder.SubmitTo(EachSquad)
			== ECommandQueueError::NoError;
	}
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += CancelAimOrder.SubmitTo(EachPawn)
			== ECommandQueueError::NoError;
	}
	for (const auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += CancelAimOrder.SubmitTo(EachActor)
			== ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdCancelAimAbility),
			false);
	}
}

void ACPPController::DirectActionButtonSwapTurret(const ETurretSwapAbility TurretSwapAbilityType)
{
	EnsureSelectionsAreRTSValid();

	int32 CommandsExecuted = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder SwapTurretOrder(*this, ERTSUnitOrderKind::SwapTurret, bResetCommandQueueFirst);
	SwapTurretOrder.Command.CustomType = static_cast<int32>(TurretSwapAbilityType);

	for (const auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExecuted += SwapTurretOrder.SubmitTo(EachPawn)
			== ECommandQueueError::NoError;
	}

	for (const auto EachActor : TSelectedActorsMasters)
	{
		CommandsExecuted += SwapTurretOrder.SubmitTo(EachActor)
			== ECommandQueueError::NoError;
	}

	if (CommandsExecuted > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdSwapTurret),
		                                false);
	}
}

void ACPPController::DirectActionButtonBehaviourAbility(const EBehaviourAbilityType Type)
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder BehaviourOrder(*this, ERTSUnitOrderKind::ActivateBehaviourAbility, !bIsHoldingShift);
	BehaviourOrder.Command.CustomType = static_cast<int32>(Type);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += BehaviourOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += BehaviourOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	for (auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += BehaviourOrder.SubmitTo(EachActor) == ECommandQueueError::NoError;
	}
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdGeneral_Confirm),
		                                false);
	}
}

void ACPPController::DirectActionButtonActivateModeAbility(const EModeAbilityType ModeType)
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ModeOrder(*this, ERTSUnitOrderKind::ActivateModeAbility, !bIsHoldingShift);
	ModeOrder.Command.CustomType = static_cast<int32>(ModeType);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += ModeOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += ModeOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	for (auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += ModeOrder.SubmitTo(EachActor) == ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdGeneral_Confirm),
			false);
	}
}

void ACPPController::DirectActionButtonDisableModeAbility(const EModeAbilityType ModeType)
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder DisableModeOrder(*this, ERTSUnitOrderKind::DisableModeAbility, !bIsHoldingShift);
	DisableModeOrder.Command.CustomType = static_cast<int32>(ModeType);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		CommandsExe += DisableModeOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	for (auto EachPawn : TSelectedPawnMasters)
	{
		CommandsExe += DisableModeOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
	}
	for (auto EachActor : TSelectedActorsMasters)
	{
		CommandsExe += DisableModeOrder.SubmitTo(EachActor) == ECommandQueueError::NoError;
	}

	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdGeneral_Confirm),
			false);
	}
}

void ACPPController::UpdateHarvesterQueuePreview(const bool bReturnCargoPressed)
{
	const bool bSinglePawn = TSelectedPawnMasters.Num() == 1 && TSelectedSquadControllers.IsEmpty()
		&& TSelectedActorsMasters.IsEmpty() && not IsInspectingAlly();
	ASelectablePawnMaster* Selected = bSinglePawn && IsValid(TSelectedPawnMasters[0]) ? TSelectedPawnMasters[0] : nullptr;
	const bool bSelectionChanged = M_LastSinglePawn.Get() != Selected;
	if (not bSelectionChanged && not bReturnCargoPressed && M_QueuePreviewEndsAt == 0.0)
	{
		return;
	}
	M_LastSinglePawn = Selected;
	const UHarvester* Harvester = Selected ? Selected->GetIsHarvester() : nullptr;
	int32 ReservedBay = INDEX_NONE;
	const AResourceUnloadStation* Station = IsValid(Harvester) ? Harvester->GetUnloadPreviewStation(ReservedBay) : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bShowing = M_QueuePreviewEndsAt > Now && not bSelectionChanged;
	// Return Cargo can start an asynchronous drop-off search. Allow the claim to arrive within the same window.
	if (IsValid(Harvester) && (bShowing || bReturnCargoPressed || (bSelectionChanged && Station))
		&& GetIsValidConstructionPreview())
	{
		if (not bShowing)
		{
			constexpr double DurationSeconds = 3.0;
			M_QueuePreviewEndsAt = Now + DurationSeconds;
		}
		if (Station == nullptr)
		{
			CPPConstructionPreviewRef->HideHarvesterQueue();
			return;
		}
		CPPConstructionPreviewRef->ShowHarvesterQueue(*Station, ReservedBay, Selected->GetActorLocation());
		return;
	}
	if (M_QueuePreviewEndsAt > 0.0 && GetIsValidConstructionPreview())
	{
		CPPConstructionPreviewRef->HideHarvesterQueue();
	}
	M_QueuePreviewEndsAt = 0.0;
}

void ACPPController::DirectActionButtonReturnCargo()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExe = 0;
	PlayerUnitOrderHelpers::FPlayerUnitOrder ReturnCargoOrder(*this, ERTSUnitOrderKind::ReturnCargo, not bIsHoldingShift);
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (EachPawn->GetIsHarvester())
		{
			CommandsExe += ReturnCargoOrder.SubmitTo(EachPawn) == ECommandQueueError::NoError;
		}
	}
	UpdateHarvesterQueuePreview(/*bReturnCargoPressed=*/true);
	if (CommandsExe > 0)
	{
		PlayVoiceLineForPrimarySelected(FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdReturnCargo),
		                                false);
	}
}

void ACPPController::DirectActionButtonProne()
{
	// todo.
}

void ACPPController::DirectActionButtonSwitchWeapon()
{
	PlayerUnitOrderHelpers::FPlayerUnitOrder SwitchWeaponsOrder(*this, ERTSUnitOrderKind::SwitchWeapons, !bIsHoldingShift);
	for (auto EachSquad : TSelectedSquadControllers)
	{
		if (EachSquad->HasSquadSecondaryWeapons())
		{
			SwitchWeaponsOrder.SubmitTo(EachSquad);
		}
	}
}

void ACPPController::DirectActionButtonSwitchMelee()
{
	// if (bIsHoldingShift)
	// {
	// 	for (ACPP_UnitMaster* EachUm : TSelectedUnitMasters)
	// 	{
	// 		if (EachUm->GetRTSComponent()->GetUnitType() == EAllUnitType::UNType_Infantry)
	// 		{
	// 			EachUm->PrepareSwitchMelee(true);
	// 		}
	// 	}
	// }
	// else
	// {
	// 	for (ACPP_UnitMaster* EachUm : TSelectedUnitMasters)
	// 	{
	// 		if (EachUm->GetRTSComponent()->GetUnitType() == EAllUnitType::UNType_Infantry)
	// 		{
	// 			// make this the first ability to execute
	// 			EachUm->ResetUnitForNewCommand(true, true, true, true, true);
	// 			EachUm->PrepareSwitchMelee(true);
	// 		}
	// 	}
	// }
}

void ACPPController::DirectActionButtonSwitchMode()
{
	//todo
	// for (const auto EachUm : TSelectedUnitMasters)
	// {
	// EachUm->SwitchMode();
	// }
}

void ACPPController::DirectActionButtonCreateBuilding()
{
	const EAllUnitType ActiveUnitType = M_GameUIController->GetPrimarySelectedUnitType();
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		// Get PreviewMesh of pawn with EAllUnitType equal to active UnitType.
		if (EachPawn->GetRTSComponent()->GetUnitType() == ActiveUnitType)
		{
			ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(EachPawn);
			// Note that we dont check if the truck has a building command queued, as if it does have one
			// then we can overwrite it if shift is not held on the second click.
			if (NomadicVehicle && NomadicVehicle->GetIsInTruckMode())
			{
				// If it is NOT the HQ converting to building THEN we need a build radius.
				const bool bUseBuildRadius = NomadicVehicle != M_PlayerHQ;
				StartNomadicBuildingPreview(NomadicVehicle->GetPreviewMesh(),
				                            EPlayerBuildingPreviewMode::NomadicPreviewMode,
				                            bUseBuildRadius,
				                            GetNomadicPreviewAttachments(NomadicVehicle));
				M_MainGameUI->RequestShowCancelBuilding(NomadicVehicle);
				M_NomadicVehicleSelectedForBuilding = NomadicVehicle;
				if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
				{
					RTSFunctionLibrary::PrintString("Found truck; building mode active", FColor::Magenta);
				}
				break;
			}
		}
	}
}

bool ACPPController::TryPlaceBuilding(FVector& ClickedLocation)
{
	if (GetIsLineBarrierPlacementActive())
	{
		// A click that comes on the press: holding that press must not turn into a marquee once the line is finished
		// and the mode is over. A click on the release has no press left to hold.
		bM_BlockMarqueeUntilPrimaryRelease = IsInputKeyDown(EKeys::LeftMouseButton);
	}
	// A trench is laid out by two clicks and has no preview mesh that could be blocked.
	if (M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::FieldTrenchPreviewMode)
	{
		return not IsValid(M_FieldTrenchPlacement) || M_FieldTrenchPlacement->OnPrimaryClick(ClickedLocation);
	}
	// A barbed wire line is laid out the same way, by two clicks without a preview mesh.
	if (M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::BarbedWirePreviewMode)
	{
		return not IsValid(M_BarbedWirePlacement) || M_BarbedWirePlacement->OnPrimaryClick(ClickedLocation);
	}
	// A trench position is set by one click onto the trench piece its ghost snapped to.
	if (M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::TrenchModificationPreviewMode)
	{
		return not IsValid(M_TrenchModificationPlacement) ||
			M_TrenchModificationPlacement->OnPrimaryClick(ClickedLocation);
	}
	if (M_IsBuildingPreviewModeActive == EPlayerBuildingPreviewMode::ShieldRailPreviewMode)
	{
		return not IsValid(M_ShieldRailPlacement) || M_ShieldRailPlacement->OnPrimaryClick(ClickedLocation);
	}
	if (CPPConstructionPreviewRef->GetIsBuildingPreviewBlocked())
	{
		// Need a click somewhere else, or, while aiming, a facing that fits.
		DisplayErrorMessage(EPlayerError::Error_CannotBuildHere);
		return false;
	}
	if (TryLockPlacementForRotationClick(ClickedLocation))
	{
		// Placed on the confirming click, after the mouse aimed the front.
		return false;
	}
	ConsumeLockedPlacementClickLocation(ClickedLocation);
	switch (M_IsBuildingPreviewModeActive)
	{
	case EPlayerBuildingPreviewMode::NomadicPreviewMode:
		(void)NomadicConvertToBuilding(ClickedLocation);
		if (FRTSPlayers::HasMatchRoles())
		{
			return false;
		}
		break;
	case EPlayerBuildingPreviewMode::BxpPreviewMode:
		return PlaceBxpIfAsyncLoaded(ClickedLocation);
	case EPlayerBuildingPreviewMode::FieldConstructionPreviewMode:
		OnPlaceFieldConstructionAtLocation(ClickedLocation);
		if (FRTSPlayers::HasMatchRoles())
		{
			return false;
		}
		// Make sure to reset exclusion candidates for a new construction order.
		M_FieldConstructionCandidate.Reset();
		return true;
	case EPlayerBuildingPreviewMode::FieldDefensePreviewMode:
		return TryPlaceFieldDefense();
	default:
		break;
	}
	return true;
}

bool ACPPController::TryLockPlacementForRotationClick(const FVector& ClickedLocation) const
{
	// Rotatable previews take two clicks: the first fixes the spot, the mouse then aims the front and the second
	// confirms. Snapped expansions cannot turn and are placed by their single click.
	if (not CPPConstructionPreviewRef->GetIsRotationAllowed()
		|| CPPConstructionPreviewRef->GetIsChoosingPlacementRotation())
	{
		return false;
	}
	CPPConstructionPreviewRef->LockPlacementLocationForRotation(ClickedLocation);
	return true;
}

void ACPPController::ConsumeLockedPlacementClickLocation(FVector& InOutClickedLocation) const
{
	if (not CPPConstructionPreviewRef->GetIsChoosingPlacementRotation())
	{
		return;
	}
	// The confirming click only aimed the front; the building goes where the first click put it.
	InOutClickedLocation = CPPConstructionPreviewRef->GetLockedPlacementClickLocation();
	// A preview that stays up after this click (shift planning, a refused order) follows the cursor again.
	CPPConstructionPreviewRef->UnlockPlacementLocation();
}

bool ACPPController::TryPlaceFieldDefense()
{
	UTrainerComponent* Trainer = M_FieldDefensePlacementRequest.Trainer.Get();
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain() || not GetIsValidConstructionPreview())
	{
		// The trainer died or packed up while the player was placing.
		return true;
	}
	if (not Trainer->GetCanPlanFieldDefense())
	{
		DisplayErrorMessage(EPlayerError::Error_TooManyFieldDefensesPlanned);
		return true;
	}
	URTSRequirement* RequirementTemplate = M_FieldDefensePlacementRequest.RequirementTemplate.Get();
	constexpr bool bIsCheckingForQueuedItem = false;
	if (IsValid(RequirementTemplate) && not RequirementTemplate->CheckIsRequirementMet(Trainer, bIsCheckingForQueuedItem))
	{
		// The requirement was lost while placing; the training menu shows what is missing.
		return true;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSPlayerCommand Intent;
		Intent.Type = ERTSPlayerCommandType::TrainerQueueFieldDefense;
		Intent.SubObject.Owner.Actor = Trainer->GetOwner();
		Intent.SubObject.LocalObjectPointer = Trainer;
		Intent.TrainingItem.ItemID = M_FieldDefensePlacementRequest.TrainingItem.ItemID;
		Intent.CustomType = int32(M_FieldDefensePlacementRequest.BxpType);
		Intent.Location = CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
		Intent.Rotation = CPPConstructionPreviewRef->GetPreviewRotation();
		FRTSOrderSession::SubmitIntent(*this, Intent);
		return false;
	}
	AStaticPreviewMesh* StaticPreview = CPPConstructionPreviewRef->CreateFieldDefenseStaticPreview();
	if (not IsValid(StaticPreview))
	{
		return true;
	}
	FFieldDefensePlacement Placement;
	Placement.BxpType = M_FieldDefensePlacementRequest.BxpType;
	Placement.Location = CPPConstructionPreviewRef->GetFieldDefensePlacementLocation();
	Placement.Rotation = CPPConstructionPreviewRef->GetPreviewRotation();
	Placement.StaticPreview = StaticPreview;
	FRTSPlayerCommand FieldDefenseCommand;
	FieldDefenseCommand.Type = ERTSPlayerCommandType::TrainerQueueFieldDefense;
	FieldDefenseCommand.SubObject.Owner.Actor = Trainer->GetOwner();
	FieldDefenseCommand.SubObject.LocalObjectPointer = Trainer;
	FieldDefenseCommand.SecondSubObject.LocalObjectPointer = RequirementTemplate;
	FieldDefenseCommand.TrainingItem = M_FieldDefensePlacementRequest.TrainingItem;
	FieldDefenseCommand.CustomType = static_cast<int32>(Placement.BxpType);
	FieldDefenseCommand.Location = Placement.Location;
	FieldDefenseCommand.Rotation = Placement.Rotation;
	FieldDefenseCommand.Target.Actor = StaticPreview;
	FRTSPlayerCommandResult FieldDefenseResult;
	FRTSPlayerCommandRouter::Submit(*this, FieldDefenseCommand, FieldDefenseResult);
	if (not FieldDefenseResult.bActionResult)
	{
		StaticPreview->Destroy();
		return true;
	}
	constexpr bool bQueueIfNotPlayed = true;
	constexpr bool bInterruptRegularVoiceLines = false;
	PlayAnnouncerVoiceLine(FRTS_VoiceLineHelpers::GetAnnouncerForBxp(EBxpOptionSection::BOS_Defense),
	                       bQueueIfNotPlayed, bInterruptRegularVoiceLines);
	// Holding shift keeps planning more defenses of the same type.
	const bool bKeepPlanning = bIsHoldingShift && Trainer->GetCanPlanFieldDefense();
	return not bKeepPlanning;
}

bool ACPPController::PlaceBxpIfAsyncLoaded(FVector& InClickedLocation)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto Parent = M_AsyncBxpRequestState.GetOwnerIfAlive();
		if (not Parent || not GetIsValidConstructionPreview())
		{
			return false;
		}
		FRTSPlayerCommand Intent;
		Intent.Type = ERTSPlayerCommandType::StartBxpConstruction;
		Intent.Target.Actor = Cast<AActor>(Parent.GetObject());
		Intent.PieceIndex = M_AsyncBxpRequestState.M_ExpansionSlotIndex;
		Intent.CustomType = M_AsyncBxpRequestState.OrderOption;
		Intent.Location = CPPConstructionPreviewRef->GetBxpPreviewLocation(InClickedLocation);
		Intent.Rotation = CPPConstructionPreviewRef->GetPreviewRotation();
		FRTSOrderSession::SubmitIntent(*this, Intent);
		return false;
	}
	if (not RTSFunctionLibrary::RTSIsValid(M_AsyncBxpRequestState.M_Expansion))
	{
		RTSFunctionLibrary::ReportError("Failed to place building as bxp is not valid!"
			"At function TryPlaceBxp in CPPController"
			"async status: " + Global_AsyncBxpStatusToString(M_AsyncBxpRequestState.M_Status));
		return false;
	}
	if (not GetIsValidConstructionPreview() || not GetIsValidPlayerResourceManager())
	{
		return false;
	}

	const bool bIsNotPackedExpansion = not M_AsyncBxpRequestState.GetIsPackedExpansionRequest();
	// Adjust location if the bxp needs to snap to socket or origin.
	InClickedLocation = CPPConstructionPreviewRef->GetBxpPreviewLocation(InClickedLocation);
	const FRotator BxpRotation = CPPConstructionPreviewRef->GetPreviewRotation();
	const FName BxpAttachToSocketName = CPPConstructionPreviewRef->GetBxpSocketName();

	// These functions have a special status update that does not only update the owner (and possibly ui) with the bxp
	// status but also with the rotation it was placed with as well as the socket name.
	FRTSPlayerCommand StartConstructionCommand;
	StartConstructionCommand.Type = ERTSPlayerCommandType::StartBxpConstruction;
	StartConstructionCommand.Target.Actor = M_AsyncBxpRequestState.M_Expansion.Get();
	StartConstructionCommand.Location = InClickedLocation;
	StartConstructionCommand.Rotation = BxpRotation;
	StartConstructionCommand.SocketName = BxpAttachToSocketName;
	if (bIsNotPackedExpansion)
	{
		// Like a field defense queue item, a new bxp pays per construction second instead of up front: the player may
		// place it while short, and its construction stalls until the resources come in.
		StartConstructionCommand.SetFlag(RTSPlayerCommandFlags::PaidConstruction, true);
		StartConstructionCommand.SubObject.Owner.Actor = this;
		StartConstructionCommand.SubObject.LocalObjectPointer = M_PlayerResourceManager;
	}
	FRTSPlayerCommandResult StartConstructionResult;
	FRTSPlayerCommandRouter::Submit(*this, StartConstructionCommand, StartConstructionResult);
	HandleBxpPlacementVoiceLine(M_AsyncBxpRequestState.GetOwnerIfAlive(),
	                            M_AsyncBxpRequestState.M_Expansion->GetBuildingExpansionType());
	// Set Bxp to null and reset the state to no async request.
	M_AsyncBxpRequestState.Reset();
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		const FString PackedExpansionString = bIsNotPackedExpansion ? "WasNewBxp" : "WasUnpackedBxp";
		const FString PayState = bIsNotPackedExpansion
			                         ? "Pays per construction second (NEW)"
			                         : "No payment resources check preformed (PACKED)";
		RTSFunctionLibrary::DisplayNotification(FText::FromString("As bxp: " + PackedExpansionString +
			"\n The pay state when trying to place the bpx is:" + PayState));
	}
	return true;
}

void ACPPController::OnPlaceFieldConstructionAtLocation(const FVector& ValidConstructionLocation)
{
	if (not GetIsValidConstructionPreview())
	{
		return;
	}
	if (TryPlaceFieldConstructionWithCachedCandidate(ValidConstructionLocation))
	{
		PlayVoiceLine(M_FieldConstructionCandidate.FieldConstructionActor.IsValid()
			              ? M_FieldConstructionCandidate.FieldConstructionActor.Get()
			              : nullptr,
		              FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdFieldConstruction));
		return;
	}

	const EFieldConstructionType ConstructionType = CPPConstructionPreviewRef->GetActiveFieldConstructionType();
	constexpr int32 MaxSelectionAttempts = 16;
	for (int32 AttemptIndex = 0; AttemptIndex < MaxSelectionAttempts; ++AttemptIndex)
	{
		AActor* const CurrentCandidateActor = M_FieldConstructionCandidate.FieldConstructionActor.Get();
		if (IsValid(CurrentCandidateActor))
		{
			// Make sure to not select this one again.
			// The actor may be valid but the construction ability could be on cooldown.
			M_FieldConstructionCandidate.AddExcludedCandidateActor(CurrentCandidateActor);
		}

		UFieldConstructionAbilityComponent* NewFieldConstructionComp = nullptr;
		AActor* const NewConstructorCandidate =
			GetNewFieldConstructionCandidate(NewFieldConstructionComp, ConstructionType);

		if (not IsValid(NewConstructorCandidate) || not IsValid(NewFieldConstructionComp))
		{
			// No more left.
			return;
		}

		M_FieldConstructionCandidate.FieldConstructionActor = NewConstructorCandidate;
		M_FieldConstructionCandidate.FieldConstructionAbilityComponent = NewFieldConstructionComp;

		if (TryPlaceFieldConstructionWithCachedCandidate(ValidConstructionLocation))
		{
			PlayVoiceLine(M_FieldConstructionCandidate.FieldConstructionActor.IsValid()
				              ? M_FieldConstructionCandidate.FieldConstructionActor.Get()
				              : nullptr,
			              FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdFieldConstruction));
			return;
		}
	}
}
bool ACPPController::TryPlaceFieldConstructionWithCachedCandidate(const FVector& ClickedLocation)
{
	if (not M_FieldConstructionCandidate.IsAlive() || not GetIsValidConstructionPreview())
	{
		return false;
	}
	ICommands* CommandsFromActor = M_FieldConstructionCandidate.GetCommandInterface();
	if (not CommandsFromActor)
	{
		return false;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		return PlayerUnitOrderHelpers::Place(*this, M_FieldConstructionCandidate.FieldConstructionActor.Get(),
			ERTSUnitOrderKind::FieldConstruction, not bIsHoldingShift, ClickedLocation,
			CPPConstructionPreviewRef->GetPreviewRotation(),
			int32(M_FieldConstructionCandidate.FieldConstructionAbilityComponent->GetConstructionType()));
	}
	// The field construction was placed; make sure the component knows about the preview.
	AStaticPreviewMesh* StaticMeshActor = CPPConstructionPreviewRef->CreateStaticMeshActor(
		CPPConstructionPreviewRef->GetPreviewRotation());

	PlayerUnitOrderHelpers::FPlayerUnitOrder FieldConstructionOrder(
		*this, ERTSUnitOrderKind::FieldConstruction, !bIsHoldingShift);
	FieldConstructionOrder.Command.CustomType = static_cast<int32>(
		M_FieldConstructionCandidate.FieldConstructionAbilityComponent->GetConstructionType());
	FieldConstructionOrder.Command.Target.Actor = StaticMeshActor;
	ECommandQueueError Error = FieldConstructionOrder.SubmitTo(
		M_FieldConstructionCandidate.FieldConstructionActor.Get(),
		ClickedLocation,
		CPPConstructionPreviewRef->GetPreviewRotation());
	if (Error != ECommandQueueError::NoError && StaticMeshActor)
	{
		// Something went wrong; destroy the preview.
		StaticMeshActor->Destroy();
	}
	return Error == ECommandQueueError::NoError;
}

// Second click
bool ACPPController::NomadicConvertToBuilding(
	const FVector& BuildingLocation)
{
	bool bFoundTruckForConstruction = false;
	const EAllUnitType ActiveUnitType = M_GameUIController->GetPrimarySelectedUnitType();
	ANomadicVehicle* NomadicVehicle;
	const FRotator BuildingRotation = CPPConstructionPreviewRef->GetPreviewRotation();
	for (const auto EachPawn : TSelectedPawnMasters)
	{
		if (EachPawn->GetRTSComponent()->GetUnitType() == ActiveUnitType)
		{
			if (bIsHoldingShift)
			{
				// The ability is added to the queue so we need to find a truck that doesn't have a building in queue.
				// As building abilities cannot be stacked.
				if (not EachPawn->GetHasCommandInQueue(EAbilityID::IdCreateBuilding))
				{
					NomadicVehicle = Cast<ANomadicVehicle>(EachPawn);
					if (NomadicVehicle && NomadicVehicle->GetIsInTruckMode()
						// Check if the mesh of this vehicle is the same as the one we are building.
						&& NomadicVehicle->GetPreviewMesh() == CPPConstructionPreviewRef->GetPreviewMesh())
					{
						// Order the vehicle to move and build.
						bFoundTruckForConstruction = TryAssignNomadicBuildingCommand(
							NomadicVehicle,
							BuildingLocation,
							BuildingRotation,
							false);
						break;
					}
				}
			}
			else
			{
				// We don't add the ability to the queue but we must make sure that the selected truck is not already building something.
				NomadicVehicle = Cast<ANomadicVehicle>(EachPawn);
				if (NomadicVehicle && NomadicVehicle->GetIsInTruckMode()
					// Check if the mesh of this vehicle is the same as the one we are building.
					&& NomadicVehicle->GetPreviewMesh() == CPPConstructionPreviewRef->GetPreviewMesh())
				{
					bFoundTruckForConstruction = TryAssignNomadicBuildingCommand(
						NomadicVehicle,
						BuildingLocation,
						BuildingRotation,
						true);
					break;
				}
			}
		}
	}
	if (not bIsHoldingShift)
	{
		if (GetIsValidCommandTypeDecoder())
		{
			M_CommandTypeDecoder->ResetAllPlacementEffects();
		}
		if (not bFoundTruckForConstruction)
		{
			DisplayErrorMessage(EPlayerError::Error_NoFreeTruckAvailable);
		}
	}
	else if (not bFoundTruckForConstruction)
	{
		DisplayErrorMessage(EPlayerError::Error_CannotStackBuildingAbilities);
	}
	// Either there was a valid location and an available truck was found which now has the building ability queued.
	// Or no truck was available. In Both cases we cancel the preview and deactivate building preview mode
	// as the command is propagated to a truck or cannot be executed.
	return bFoundTruckForConstruction;
}
bool ACPPController::TryAssignNomadicBuildingCommand(
	ANomadicVehicle* NomadicVehicle,
	const FVector& BuildingLocation,
	const FRotator& BuildingRotation,
	const bool bSetUnitToIdle) const
{
	if (not IsValid(NomadicVehicle) || not GetIsValidConstructionPreview())
	{
		return false;
	}

	if (FRTSPlayers::HasMatchRoles())
	{
		return PlayerUnitOrderHelpers::Place(const_cast<ACPPController&>(*this), NomadicVehicle,
			ERTSUnitOrderKind::CreateBuildingAtLocation, bSetUnitToIdle, BuildingLocation, BuildingRotation, 0);
	}
	AStaticPreviewMesh* StaticPreviewMesh = CPPConstructionPreviewRef->CreateStaticMeshActor(
		BuildingRotation,
		NomadicVehicle);
	if (not IsValid(StaticPreviewMesh))
	{
		return false;
	}

	// The create-building command can execute immediately when the truck is already within MoveTo acceptance radius.
	// The order caches the static preview on the truck before queueing so StartBuildingConstruction can consume its
	// transform synchronously, and takes it off the truck again when the command is refused. The router does not
	// change the controller.
	PlayerUnitOrderHelpers::FPlayerUnitOrder CreateBuildingOrder(
		const_cast<ACPPController&>(*this), ERTSUnitOrderKind::CreateBuildingAtLocation, bSetUnitToIdle);
	CreateBuildingOrder.Command.Target.Actor = StaticPreviewMesh;
	const ECommandQueueError Error = CreateBuildingOrder.SubmitTo(
		NomadicVehicle,
		BuildingLocation,
		BuildingRotation);
	if (Error == ECommandQueueError::NoError)
	{
		return true;
	}

	return false;
}
void ACPPController::StopBuildingPreviewMode()
{
	switch (M_IsBuildingPreviewModeActive)
	{
	case EPlayerBuildingPreviewMode::BxpPreviewMode:
		// If we are previewing a bxp, make sure to cancel it and cache the packed state if we were
		// unpacking a bxp instead of clean building it so we can place the packed bxp somewhere else later.
		// Also resets the previous request and building mode.
		StopBxpPreviewPlacementResetAsyncRequest(M_AsyncBxpRequestState.GetOwnerIfAlive(),
		                                         M_AsyncBxpRequestState.M_BxpLoadingType);
		break;
	case EPlayerBuildingPreviewMode::NomadicPreviewMode:
		StopNomadicPreviewPlacement();
		break;
	case EPlayerBuildingPreviewMode::FieldConstructionPreviewMode:
		StopFieldConstructionPlacement();
		break;
	case EPlayerBuildingPreviewMode::FieldDefensePreviewMode:
		StopFieldDefensePlacement();
		break;
	case EPlayerBuildingPreviewMode::FieldTrenchPreviewMode:
		StopFieldTrenchPlacement();
		break;
	case EPlayerBuildingPreviewMode::BarbedWirePreviewMode:
		StopBarbedWirePlacement();
		break;
	case EPlayerBuildingPreviewMode::TrenchModificationPreviewMode:
		StopTrenchModificationPlacement();
		break;
	case EPlayerBuildingPreviewMode::ShieldRailPreviewMode:
		StopShieldRailPlacement();
		break;
	case EPlayerBuildingPreviewMode::BuildingPreviewModeOFF:
		break;
	default:
		break;
	}
}

void ACPPController::StopNomadicPreviewPlacement()
{
	if (M_NomadicVehicleSelectedForBuilding)
	{
		M_MainGameUI->RequestShowConstructBuilding(M_NomadicVehicleSelectedForBuilding);
	}
	M_NomadicVehicleSelectedForBuilding = nullptr;
	StopPreviewAndBuildingMode(false);
}

void ACPPController::StopFieldConstructionPlacement()
{
	M_FieldConstructionCandidate.Reset();
	StopPreviewAndBuildingMode(false);
}

void ACPPController::StopFieldDefensePlacement()
{
	// The request itself is reset by StopPreviewAndBuildingMode.
	StopPreviewAndBuildingMode(false);
}

void ACPPController::StartFieldDefensePlacement(
	UTrainerComponent* Trainer,
	const FTrainingQueueItem& TrainingItem,
	URTSRequirement* RequirementTemplate)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not IsValid(Trainer) || not GetIsValidConstructionPreview() || not GetIsValidAsyncSpawner())
	{
		return;
	}
	if (not Trainer->GetCanPlanFieldDefense())
	{
		DisplayErrorMessage(EPlayerError::Error_TooManyFieldDefensesPlanned);
		return;
	}
	const EBuildingExpansionType BxpType = static_cast<EBuildingExpansionType>(TrainingItem.ItemID.SubtypeValue);
	const FBxpConstructionRules* ConstructionRules = BxpConstructionRules::TGameBxpConstructionRules.Find(BxpType);
	UStaticMesh* FieldDefensePreviewMesh = M_RTSAsyncSpawner->SyncGetBuildingExpansionPreviewMesh(BxpType);
	if (not ConstructionRules || not ConstructionRules->Footprint.IsSet() || not IsValid(FieldDefensePreviewMesh))
	{
		RTSFunctionLibrary::ReportError("Cannot plan the field defense: " + Global_GetBxpTypeEnumAsString(BxpType) +
			"\n It needs construction rules with a footprint and a preview mesh in the async spawner."
			"\n See ACPPController::StartFieldDefensePlacement");
		return;
	}
	// Ends whatever placement was active, including the preview of another field defense.
	StopBuildingPreviewMode();

	M_FieldDefensePlacementRequest.Trainer = Trainer;
	M_FieldDefensePlacementRequest.TrainingItem = TrainingItem;
	M_FieldDefensePlacementRequest.RequirementTemplate = RequirementTemplate;
	M_FieldDefensePlacementRequest.BxpType = BxpType;
	M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::FieldDefensePreviewMode;
	// Field defenses are planned inside the player's building radii, like the buildings themselves.
	const TArray<URadiusComp*> Radii = GetIsValidPlayerBuildRadiusManager()
		                                   ? Get_NOMADIC_BuildRadiiAndMakeThemVisible(EBuildRadiusZoneStyle::Regular)
		                                   : TArray<URadiusComp*>();
	CPPConstructionPreviewRef->StartFieldDefensePreview(FieldDefensePreviewMesh, ConstructionRules->Footprint, Radii);
	CPPConstructionPreviewRef->ShowWeaponRangeOfExpansion(BxpType);
}

void ACPPController::StartFieldTrenchPlacement(
	UTrainerComponent* Trainer,
	const TMap<ERTSResourceType, int32>& CostPerPiece)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not IsValid(Trainer) || not IsValid(M_FieldTrenchPlacement))
	{
		return;
	}
	// Ends whatever placement was active, including another trench that was not confirmed.
	StopBuildingPreviewMode();
	M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::FieldTrenchPreviewMode;
	// Trenches are laid inside the player's building radii, which barriers may exceed by BarrierBuildRadiusMlt so a
	// trench fits in front of the buildings at the zone's edge.
	const TArray<URadiusComp*> Radii = GetIsValidPlayerBuildRadiusManager()
		                                   ? Get_NOMADIC_BuildRadiiAndMakeThemVisible(EBuildRadiusZoneStyle::Barrier)
		                                   : TArray<URadiusComp*>();
	M_FieldTrenchPlacement->StartPlacement(Trainer, CostPerPiece, Radii);
}

void ACPPController::StopFieldTrenchPlacement()
{
	// The trench itself is removed by StopPreviewAndBuildingMode.
	StopPreviewAndBuildingMode(false);
}

void ACPPController::StartBarbedWirePlacement(
	UTrainerComponent* Trainer,
	const TMap<ERTSResourceType, int32>& CostPerPiece)
{
	if (IsInspectingAlly())
	{
		return;
	}
	StartBarbedWirePlacement(Trainer, CostPerPiece, EBarrierLineKind::BarbedWire);
}

void ACPPController::StartBarbedWirePlacement(
	UTrainerComponent* Trainer,
	const TMap<ERTSResourceType, int32>& CostPerPiece,
	const EBarrierLineKind LineKind)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not IsValid(Trainer) || not IsValid(M_BarbedWirePlacement))
	{
		return;
	}
	// Ends whatever placement was active, including another line that was not confirmed.
	StopBuildingPreviewMode();
	M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::BarbedWirePreviewMode;
	// Wire is strung inside the player's building radii, which barriers may exceed by BarrierBuildRadiusMlt, like
	// the trenches, so a line fits in front of the buildings at the zone's edge.
	const TArray<URadiusComp*> Radii = GetIsValidPlayerBuildRadiusManager()
		                                   ? Get_NOMADIC_BuildRadiiAndMakeThemVisible(EBuildRadiusZoneStyle::Barrier)
		                                   : TArray<URadiusComp*>();
	M_BarbedWirePlacement->StartPlacement(Trainer, CostPerPiece, Radii, LineKind);
}

void ACPPController::StopBarbedWirePlacement()
{
	// The line itself is removed by StopPreviewAndBuildingMode.
	StopPreviewAndBuildingMode(false);
}

void ACPPController::StartShieldRailPlacement(
	UTrainerComponent* Trainer, const EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs)
{
	if (IsInspectingAlly() || not IsValid(Trainer) || not IsValid(M_ShieldRailPlacement))
	{
		return;
	}
	// Ends whatever placement was active.
	StopBuildingPreviewMode();
	if (M_ShieldRailPlacement->StartPlacement(Trainer, Type, Costs))
	{
		M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::ShieldRailPreviewMode;
	}
}

void ACPPController::StopShieldRailPlacement()
{
	// The preview itself is removed by StopPreviewAndBuildingMode.
	StopPreviewAndBuildingMode(false);
}

void ACPPController::StartTrenchModificationPlacement(
	UTrainerComponent* Trainer,
	const EBuildingExpansionType Type,
	const TMap<ERTSResourceType, int32>& Cost)
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not IsValid(Trainer) || not IsValid(M_TrenchModificationPlacement))
	{
		return;
	}
	// Ends whatever placement was active, including another trench position that was not set.
	StopBuildingPreviewMode();
	M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::TrenchModificationPreviewMode;
	// No build radii: the position goes onto a trench, which was dug where the player may build.
	M_TrenchModificationPlacement->StartPlacement(Trainer, Type, Cost);
	if (not M_TrenchModificationPlacement->GetIsPlacing())
	{
		M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::BuildingPreviewModeOFF;
	}
}

void ACPPController::StopTrenchModificationPlacement()
{
	// The ghost is removed by StopPreviewAndBuildingMode.
	StopPreviewAndBuildingMode(false);
}

void ACPPController::StopFieldDefensePlacementForTrainer(const UTrainerComponent* Trainer)
{
	if (M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::FieldDefensePreviewMode)
	{
		return;
	}
	const UTrainerComponent* PlanningTrainer = M_FieldDefensePlacementRequest.Trainer.Get();
	if (PlanningTrainer != nullptr && PlanningTrainer != Trainer)
	{
		return;
	}
	StopFieldDefensePlacement();
}

void ACPPController::StopBxpPreviewPlacementResetAsyncRequest(const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
                                                              const EAsyncBxpLoadingType BxpLoadingType)
{
	switch (M_AsyncBxpRequestState.M_Status)
	{
	case EAsyncBxpStatus::Async_NoRequest:
		{
			RTSFunctionLibrary::PrintString("ERROR: cannot StopBxpPreviewPlacement as there is no request!");
			break;
		}
	case EAsyncBxpStatus::Async_SpawnedPreview_WaitForBuildingMesh:
		{
			if (not FRTSPlayers::HasMatchRoles())
			{
				M_RTSAsyncSpawner->CancelActiveLoadRequest(EAsyncRequestType::AReq_Bxp);
			}
			// This is not needed as the bxp entry is only ever initialized after the bxp is spawned.
			// if (BxpOwner)
			// {
			// 	BxpOwner->CancelBxpThatWasNotLoaded(M_AsyncBxpRequestState.ExpansionSlotIndex,
			// 	                                    bIsCancelledPackedExpansion);
			// }
			// else
			// {
			// 	RTSFunctionLibrary::ReportError(
			// 		"At StopBuildingExpansionPreviewPlacement but no valid owner! so we only cancel the load request");
			// }
		}
		break;
	case EAsyncBxpStatus::Async_BxpIsSpawned:
		if (M_AsyncBxpRequestState.M_Expansion && BxpOwner)
		{
			// Was this bxp packed? If so we save the type and set the status to IsPackedUp on the data component of the owner.
			// This makes sure we can unpack it later at a different location.
			const bool bIsPackedExpansion = M_AsyncBxpRequestState.GetIsPackedExpansionRequest();
			FRTSPlayerCommand CancelPlacementCommand;
			CancelPlacementCommand.Type = ERTSPlayerCommandType::CancelBxpPlacement;
			CancelPlacementCommand.Target.Actor = M_AsyncBxpRequestState.M_Expansion.Get();
			CancelPlacementCommand.SubObject.Owner.Actor = Cast<AActor>(BxpOwner.GetObject());
			CancelPlacementCommand.SubObject.LocalObjectPointer = BxpOwner.GetObject();
			CancelPlacementCommand.SetFlag(RTSPlayerCommandFlags::PackedExpansion, bIsPackedExpansion);
			FRTSPlayerCommandResult CancelPlacementResult;
			FRTSPlayerCommandRouter::Submit(*this, CancelPlacementCommand, CancelPlacementResult);
		}
		else if (IsValid(M_AsyncBxpRequestState.M_Expansion))
		{
			// The owner was destroyed while its expansion was being placed: no owner data is left to update,
			// only the unplaced expansion is removed.
			M_AsyncBxpRequestState.M_Expansion->Destroy();
		}
		else
		{
			RTSFunctionLibrary::ReportError("At StopBuildingExpansionPreviewPlacement but no valid bxp or owner! "
				"async status: " + Global_AsyncBxpStatusToString(M_AsyncBxpRequestState.M_Status));
		}
		break;
	}
	M_AsyncBxpRequestState.Reset();
	// Only instant placement does not need to stop preview mode.
	// The rest did start it before requesting the async load and therefore needs to stop the preview mode now.
	const bool UsedPreviewMode = BxpLoadingType != EAsyncBxpLoadingType::AsyncLoadingPackedBxpInstantPlacement;
	if (UsedPreviewMode)
	{
		StopPreviewAndBuildingMode(false);
	}
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		if (not UsedPreviewMode && M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::BuildingPreviewModeOFF)
		{
			const FString CurrentPreviewMode = Global_GetPlayerBuildingPreviewModeEnumAsString(
				M_IsBuildingPreviewModeActive);
			RTSFunctionLibrary::ReportError("We called StopBxpPreviewPlacementResetAsyncRequest but while the"
				"async BxpLoadingType was NOT using preview mode the preview mode on the player controller"
				"was on anyways (Not PreviewModeOFF) which should not be the case. \n"
				"\n Preview mode actually active: " + CurrentPreviewMode);
		}
		if (not UsedPreviewMode)
		{
			RTSFunctionLibrary::DisplayNotification(FText::FromString(
				"Called stop preview placement on a instant placement"
				"of a packed bxp, so no preview mode is stopped on the controller and Construction preview!"));
		}
	}
}

void ACPPController::CancelBuildingExpansionPreview(TScriptInterface<IBuildingExpansionOwner> BxpOwner,
                                                    const bool bIsPackedBxp)
{
	const bool bAsyncStatusIsPackedBxp = M_AsyncBxpRequestState.M_BxpLoadingType !=
		EAsyncBxpLoadingType::AsyncLoadingNewBxp;
	if (bAsyncStatusIsPackedBxp != bIsPackedBxp)
	{
		const FString MainMenuPackedString = bIsPackedBxp ? "packed" : "unpacked";
		const FString AsyncStatusLoadingString = Global_GetAsyncBxpLoadingTypeEnumAsString(
			M_AsyncBxpRequestState.M_BxpLoadingType);
		const FString AsyncBxpStatusString = Global_AsyncBxpStatusToString(M_AsyncBxpRequestState.M_Status);
		RTSFunctionLibrary::ReportError(
			"The main game UI requested to cancel the building expansion preview however the "
			"PackedBxp state of the main game UI does not match the async request state in the player controller!"
			"\n MainGameUI packed state: " + MainMenuPackedString +
			"\n Async Bxp Loading Type: " + AsyncStatusLoadingString +
			"\n Async Bxp Status: " + AsyncBxpStatusString);
	}
	StopBxpPreviewPlacementResetAsyncRequest(BxpOwner,
	                                         M_AsyncBxpRequestState.M_BxpLoadingType);
}

void ACPPController::CancelBuildingExpansionConstruction(TScriptInterface<IBuildingExpansionOwner> BxpOwner,
                                                         ABuildingExpansion* BuildingExpansion,
                                                         const bool bDestroyPackedBxp) const
{
	if (IsInspectingAlly())
	{
		return;
	}
	// The refund is what the expansion paid so far when it pays per construction second, else its full price; the
	// command works that out.
	const bool bRefund = GetIsValidPlayerResourceManager() && IsValid(BuildingExpansion) && not bDestroyPackedBxp;
	const bool bDestroyExpansion = IsValid(BuildingExpansion) && BxpOwner;
	if (not bRefund && not bDestroyExpansion)
	{
		return;
	}
	FRTSPlayerCommand CancelConstructionCommand;
	CancelConstructionCommand.Type = ERTSPlayerCommandType::CancelBxpConstruction;
	CancelConstructionCommand.Target.Actor = BuildingExpansion;
	CancelConstructionCommand.SetFlag(RTSPlayerCommandFlags::Refund, bRefund);
	CancelConstructionCommand.SetFlag(RTSPlayerCommandFlags::DestroyExpansion, bDestroyExpansion);
	CancelConstructionCommand.SetFlag(RTSPlayerCommandFlags::PackedExpansion, bDestroyPackedBxp);
	CancelConstructionCommand.SubObject.Owner.Actor = Cast<AActor>(BxpOwner.GetObject());
	CancelConstructionCommand.SubObject.LocalObjectPointer = BxpOwner.GetObject();
	if (bRefund)
	{
		CancelConstructionCommand.SecondSubObject.Owner.Actor = const_cast<ACPPController*>(this);
		CancelConstructionCommand.SecondSubObject.LocalObjectPointer = M_PlayerResourceManager;
	}
	// The router does not change the controller.
	FRTSPlayerCommandResult CancelConstructionResult;
	FRTSPlayerCommandRouter::Submit(
		const_cast<ACPPController&>(*this), CancelConstructionCommand, CancelConstructionResult);
}

void ACPPController::FocusCameraOnActor(const AActor* ActorToFocus) const
{
	if (not IsValid(CameraRef))
	{
		return;
	}
	if (IsValid(ActorToFocus))
	{
		CameraRef->SetActorLocation(ActorToFocus->GetActorLocation());
	}
}

void ACPPController::FocusCameraOnLocation(const FVector& LocationToFocus) const
{
	if (not IsValid(CameraRef) || not GetIsValidPlayerCameraController())
	{
		return;
	}
	CameraRef->SetActorLocation(LocationToFocus);
	M_PlayerCameraController->ResetCameraToBaseZoomLevel();
}

void ACPPController::FocusCameraOnStartLocation(const FVector& LocationToFocus) const
{
	if (not GetIsValidPlayerCameraController() || not IsValid(CameraRef))
	{
		return;
	}
	CameraRef->SetActorLocation(LocationToFocus);
	M_PlayerCameraController->SetCustomCameraZoomLevel(DeveloperSettings::UIUX::ZoomForPlayerStartOverview);
}

void ACPPController::InitMiniMapWithFowDataOnMainMenu(const EMiniMapStartDirection StartDirection) const
{
	if (not GetIsValidMainMenu() || not GetIsValidFowManager())
	{
		return;
	}
	M_MainGameUI->InitMiniMap(M_FowManager, StartDirection);
}

bool ACPPController::GetCanStartScreenTakeover() const
{
	return not M_PauseGameState.bM_IsGameLocked
		&& not bM_IsCinematicTakeOverActive
		&& not bM_IsInTechTree
		&& not bM_IsInArchive;
}

bool ACPPController::PauseGame_GetIsGameLocked() const
{
	if (M_PauseGameState.bM_IsGameLocked)
	{
		RTSFunctionLibrary::DisplayNotification(FText::FromString("The game is locked no pause or unpause possible"));
		return true;
	}
	return false;
}

bool ACPPController::PauseGame_GetIsUnpauseBlockedByMenu(const ERTSPauseGameOptions PauseOption) const
{
	const bool AttemptUnPause = PauseOption == ERTSPauseGameOptions::ForceUnpause || PauseOption ==
		ERTSPauseGameOptions::FlipFlop;
	if (bM_IsInTechTree && AttemptUnPause)
	{
		RTSFunctionLibrary::DisplayNotification(FText::FromString("in tech tree: cannot unpause!"));
		return true;
	}
	if (bM_IsInArchive && AttemptUnPause)
	{
		RTSFunctionLibrary::DisplayNotification(FText::FromString("in archive: cannot unpause!"));
		return true;
	}
	return false;
}

FText ACPPController::GetPauseKeyText() const
{
	const FName PauseActionName(TEXT("IA_PauseGame"));
	const UInputAction* const PauseAction = FindInputActionByName(M_DefaultInputMappingContext, PauseActionName);
	const FEnhancedActionKeyMapping* const Mapping = FindActionMapping(M_DefaultInputMappingContext, PauseAction);
	return Mapping && Mapping->Key.IsValid() ? Mapping->Key.GetDisplayName() : FText::GetEmpty();
}

bool ACPPController::PauseGame_GetIsPauseBlockedByCinematic() const
{
	if (FRTSStartGate::Matches && FRTSStartGate::CoopBlocked(GetWorld()))
	{
		return true;
	}
	if (not bM_IsCinematicTakeOverActive)
	{
		return false;
	}

	RTSFunctionLibrary::DisplayNotification(FText::FromString("Pause is disabled during cinematic takeover"));
	return true;
}

void ACPPController::DebugPlayerSelection(const FString& Message, const FColor& Color) const
{
	if constexpr (DeveloperSettings::Debugging::GPlayerSelection_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message, Color);
	}
}

bool ACPPController::EnsureIsValidBuildingUI_ItemPanel() const
{
	if (not M_BuildingUI_ItemPanel.IsValid())
	{
		RTSFunctionLibrary::ReportError("no valid buidling UI item on cpp controller for"
			"hotkeys!");
		return false;
	}
	return true;
}

void ACPPController::StopPreviewAndBuildingMode(const bool bIsPlacedSuccessfully)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOrderSession::DetachPreview(*this);
	}
	CPPConstructionPreviewRef->StopBuildingPreview(bIsPlacedSuccessfully);
	M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::BuildingPreviewModeOFF;
	M_FieldDefensePlacementRequest.Reset();
	// Keeps a trench that was just confirmed; removes one that was still being laid out.
	if (IsValid(M_FieldTrenchPlacement))
	{
		M_FieldTrenchPlacement->CancelPlacement();
	}
	// Likewise keeps a barbed wire line that was just confirmed and removes one still being laid out.
	if (IsValid(M_BarbedWirePlacement))
	{
		M_BarbedWirePlacement->CancelPlacement();
	}
	// Likewise keeps a trench position that was just set and removes the ghost.
	if (IsValid(M_TrenchModificationPlacement))
	{
		M_TrenchModificationPlacement->CancelPlacement();
	}
	if (IsValid(M_ShieldRailPlacement))
	{
		M_ShieldRailPlacement->CancelPlacement();
	}
	ShowPlayerBuildRadius(false, EBuildRadiusZoneStyle::Regular);
	if constexpr (DeveloperSettings::Debugging::GBuilding_Mode_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Stopped Building Preview Mode", FColor::Magenta);
	}
}

bool ACPPController::GetIsValidCommandTypeDecoder()
{
	if (IsValid(M_CommandTypeDecoder))
	{
		return true;
	}
	RTSFunctionLibrary::PrintString("Invalid command type decoder.");
	M_CommandTypeDecoder = NewObject<UPlayerCommandTypeDecoder>(this, UPlayerCommandTypeDecoder::StaticClass());
	if (IsValid(M_CommandTypeDecoder))
	{
		RTSFunctionLibrary::PrintString("Repair CommandTypeDecoder in player controller was succesfull!");
		return true;
	}
	return false;
}

bool ACPPController::GetIsValidPlayerResourceManager() const
{
	if (IsValid(M_PlayerResourceManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerResourceManager",
	                                                      "GetIsValidPlayerResourceManager", this);
	return false;
}

bool ACPPController::GetIsValidPlayerHQ(const bool bDoNotErrorReport)
{
	if (IsValid(M_PlayerHQ))
	{
		return true;
	}
	if (not bDoNotErrorReport)
	{
		return false;
	}
	FString PlayerProfileLoaded = "No Loaded profile units";
	if (GetIsValidPlayerProfileLoader())
	{
		const auto ProfileLoaded = M_PlayerProfileLoader->GetProfileUnitsSpawned();
		if (not ProfileLoaded.IsEmpty())
		{
			PlayerProfileLoaded = "Loaded profile units:";
		}
		for (auto Entry : ProfileLoaded)
		{
			PlayerProfileLoaded += "\n " + Entry.Key.GetDisplayName();
		}
	}
	RTSFunctionLibrary::ReportError(
		"The M_PlayerHQ is not set on the player controller eventhough it expected to have loaded"
		"already or be on the map at game start."
		"\n Make sure any logic that relies on the player HQ at startup waits for the profile to be fully loaded."
		"\n " + PlayerProfileLoaded);
	return false;
}

bool ACPPController::GetIsValidPlayerAudioController() const
{
	if (IsValid(M_PlayerAudioController))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerAudioController",
	                                                      "GetIsValidPlayerAudioController", this);
	return false;
}

bool ACPPController::GetIsValidPlayerPortraitManager() const
{
	if (not IsValid(M_PlayerPortraitManager))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerPortraitManager",
		                                                      "GetIsValidPlayerPortraitManager", this);
		return false;
	}
	return true;
}

void ACPPController::PlayVoiceLineForPrimarySelected(const ERTSVoiceLine VoiceLineType, const bool bForcePlay,
                                                     const bool bQueueIfNotPlayed) const
{
	if (not GetIsValidGameUIController() || not GetIsValidPlayerAudioController())
	{
		RTSFunctionLibrary::ReportError("Cannot play voice lines: " + UEnum::GetValueAsString(VoiceLineType) +
			" as either ActionUIController or PlayerAudioController is not valid"
			"\n see ACPPController::PlayVoiceLine");
		return;
	}

	if (AActor* Primary = M_GameUIController->GetPrimarySelectedUnit(); RTSFunctionLibrary::RTSIsValid(Primary))
	{
		M_PlayerAudioController->PlayVoiceLine(Primary, VoiceLineType, bForcePlay, bQueueIfNotPlayed);
	}
}


bool ACPPController::GetIsValidPlayerCameraController() const
{
	if (IsValid(M_PlayerCameraController))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerCameraController",
	                                                      "GetIsvalidPlayerCameraController", this);
	return false;
}

bool ACPPController::GetIsValidPlayerOutlineComponent() const
{
	if (not IsValid(M_PlayerOutlineComponent))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerOutlineComponent",
		                                                      "GetIsValidPlayerOutlineComponent", this);
		return false;
	}
	return true;
}

bool ACPPController::GetIsValidPlayerBuildRadiusManager() const
{
	if (IsValid(M_PlayerBuildRadiusManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerBuildRadiusManager",
	                                                      "GetIsValidPlayerBuildRadiusManager", this);
	return false;
}

bool ACPPController::GetIsValidPlayerStartGameControlComponent() const
{
	if (IsValid(PlayerStartGameControlComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "PlayerStartGameControlComponent",
	                                                      "GetIsValidPlayerStartGameControlComponent", this);
	return false;
}

bool ACPPController::GetIsValidPlayerProfileLoader()
{
	if (IsValid(M_PlayerProfileLoader))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerProfileLoader",
	                                                      "GetIsValidPlayerProfileLoader", this);
	M_PlayerProfileLoader = NewObject<UPlayerProfileLoader>(this, UPlayerProfileLoader::StaticClass());
	return IsValid(M_PlayerProfileLoader);
}

bool ACPPController::GetIsValidGameUIController() const
{
	if (IsValid(M_GameUIController))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_ActionUIController",
	                                                      "GetIsValidActionUIController", this);
	return false;
}

bool ACPPController::GetIsValidAsyncSpawner() const
{
	if (IsValid(M_RTSAsyncSpawner))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_RTSAsyncSpawner",
	                                                      "GetIsValidAsyncSpawner", this);
	return false;
}

bool ACPPController::GetIsValidFormationController()
{
	if (IsValid(M_FormationController))
	{
		return true;
	}
	M_FormationController = NewObject<UFormationController>(this, UFormationController::StaticClass());
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_FormationController",
	                                                      "GetIsValidFormationController", this);
	return IsValid(M_FormationController);
}

bool ACPPController::GetIsValidPlayerControlGroupManager()
{
	if (IsValid(M_PlayerControlGroupManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerControlGroupManager",
	                                                      "GetIsValidPlayerControlGroupManager", this);
	M_PlayerControlGroupManager = NewObject<
		UPlayerControlGroupManager>(this, UPlayerControlGroupManager::StaticClass());
	return IsValid(M_PlayerControlGroupManager);
}

bool ACPPController::GetIsValidPlayerQuickSelectComponent() const
{
	if (IsValid(M_PlayerQuickSelectComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerQuickSelectComponent",
	                                                      "GetIsValidPlayerQuickSelectComponent", this);
	return false;
}

bool ACPPController::GetIsValidPlayerTechManager()
{
	if (IsValid(M_PlayerTechManager))
	{
		return true;
	}
	M_PlayerTechManager = NewObject<UPlayerTechManager>(this, UPlayerTechManager::StaticClass());
	if (IsValid(M_PlayerTechManager))
	{
		M_PlayerTechManager->InitTechsInManager(this);
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerTechManager",
	                                                      "GetIsValidPlayerTechManager", this);
	return false;
}

bool ACPPController::GetIsValidPlayerUnitVariantManager() const
{
	if (IsValid(M_PlayerUnitVariantManager))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerUnitVariantManager",
	                                                      "GetIsValidPlayerUnitVariantManager", this);
	return false;
}

bool ACPPController::GetIsValidPlayerGlobalAbiliesManager()
{
	if (not IsValid(M_PlayerGlobabilitiesManager))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlayerGlobabilitiesManager",
		                                                      "GetIsValidPlayerGlobalAbiliesManager", this);
		return false;
	}
	return true;
}

FNomadicPreviewAttachments ACPPController::GetNomadicPreviewAttachments(
	const ANomadicVehicle* NomadicVehicleToExpand) const
{
	FNomadicPreviewAttachments NomadicPreviewAttachments = FNomadicPreviewAttachments();
	if (not IsValid(NomadicVehicleToExpand))
	{
		return NomadicPreviewAttachments;
	}
	NomadicPreviewAttachments.BuildingRadius = NomadicVehicleToExpand->GetBuildingRadius();
	NomadicPreviewAttachments.AttachmentOffset = FVector(0, 0, 25);
	FNomadicPreviewAttachments::AddBuildingMarkers(*NomadicVehicleToExpand, NomadicPreviewAttachments);
	return NomadicPreviewAttachments;
}


void ACPPController::StartNomadicBuildingPreview(
	UStaticMesh* BuildingMesh,
	const EPlayerBuildingPreviewMode PreviewMode,
	const bool bUseBuildRadius,
	const FNomadicPreviewAttachments& NomadicPreviewAttachments)
{
	if (not GetIsValidConstructionPreview())
	{
		return;
	}
	if (PreviewMode != EPlayerBuildingPreviewMode::NomadicPreviewMode)
	{
		const FString PreviewModeString = Global_GetPlayerBuildingPreviewModeEnumAsString(PreviewMode);
		RTSFunctionLibrary::ReportError("Called start nomadic building preview with the wrong preview mode!"
			"\n Mode provided: " + PreviewModeString);
		return;
	}
	M_IsBuildingPreviewModeActive = PreviewMode;
	if (bUseBuildRadius)
	{
		ShowPlayerBuildRadius(true, EBuildRadiusZoneStyle::Regular);
		// For nomadic buildings we use the player build radii manager.
		const TArray<URadiusComp*> Radii = GetIsValidPlayerBuildRadiusManager()
			                                   ? Get_NOMADIC_BuildRadiiAndMakeThemVisible(EBuildRadiusZoneStyle::Regular)
			                                   : TArray<URadiusComp*>();

		CPPConstructionPreviewRef->StartNomadicPreview(BuildingMesh, Radii, true, NomadicPreviewAttachments);
	}
	else
	{
		// No build radius to show, but still where harvesters unload and trained units leave.
		FNomadicPreviewAttachments MarkersOnly = NomadicPreviewAttachments;
		MarkersOnly.BuildingRadius = 0.f;
		CPPConstructionPreviewRef->StartNomadicPreview(BuildingMesh, {}, false, MarkersOnly);
	}
}

void ACPPController::StartFieldConstructionPreview(UStaticMesh* PreviewMesh,
                                                   const FFieldConstructionData& FieldConstructionData,
                                                   AActor* FieldConstructionCandidate,
                                                   UFieldConstructionAbilityComponent
                                                   * FieldConstructionComponent)
{
	if (not GetIsValidConstructionPreview())
	{
		return;
	}
	TArray<URadiusComp*> Radii = {};
	M_FieldConstructionCandidate.FieldConstructionActor = FieldConstructionCandidate;
	M_FieldConstructionCandidate.FieldConstructionAbilityComponent = FieldConstructionComponent;
	M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::FieldConstructionPreviewMode;
	if (FieldConstructionData.bNeedsToBeWithinBuildRadii)
	{
		// Use the player build radii for this field construction.
		ShowPlayerBuildRadius(true, EBuildRadiusZoneStyle::Regular);
		Radii = GetIsValidPlayerBuildRadiusManager()
			        ? Get_NOMADIC_BuildRadiiAndMakeThemVisible(EBuildRadiusZoneStyle::Regular)
			        : TArray<URadiusComp*>();
	}
	CPPConstructionPreviewRef->StartFieldConstructionPreview(PreviewMesh, FieldConstructionData, Radii,
	                                                         FieldConstructionComponent);
}


TArray<URadiusComp*> ACPPController::Get_NOMADIC_BuildRadiiAndMakeThemVisible(
	const EBuildRadiusZoneStyle ZoneStyle) const
{
	ShowPlayerBuildRadius(true, ZoneStyle);
	TArray<URadiusComp*> Radii;
	if (GetIsValidPlayerBuildRadiusManager())
	{
		TArray<UBuildRadiusComp*> BuildRadii = M_PlayerBuildRadiusManager->GetBuildRadiiForConstruction();
		for (const auto EachRadius : BuildRadii)
		{
			Radii.Add(EachRadius);
		}
	}
	return Radii;
}

void ACPPController::StartBxpBuildingPreview(
	UStaticMesh* PreviewMesh,
	const bool bNeedBxpWithinConstructionRadius,
	const FVector& HostLocation,
	const FBxpConstructionData& BxpConstructionData)
{
	if (not GetIsValidConstructionPreview())
	{
		return;
	}
	M_IsBuildingPreviewModeActive = EPlayerBuildingPreviewMode::BxpPreviewMode;
	CPPConstructionPreviewRef->StartBxpPreview(
		PreviewMesh,
		bNeedBxpWithinConstructionRadius,
		HostLocation,
		BxpConstructionData);
}


namespace RTSSelectionValidation
{
	template<class TUnit, class TDeselect>
	int32 Prune(TArray<TUnit*>& Selection, const uint8 ControlMask, TDeselect Deselect)
	{
		TArray<TUnit*> Kept;
		Kept.Reserve(Selection.Num());
		for (TUnit* const Unit : Selection)
		{
			if (not RTSFunctionLibrary::RTSIsValid(Unit))
			{
				continue;
			}
			const URTSComponent* const Component = Unit->GetRTSComponent();
			if (IsValid(Component) && (ControlMask == RTSPlayers::AllPlayersMask
				|| FRTSPlayers::IsPlayerInMask(Component->GetOwningPlayer(), ControlMask)))
			{
				Kept.Add(Unit);
				continue;
			}
			Deselect(Unit);
		}
		const int32 Removed = Selection.Num() - Kept.Num();
		Selection = MoveTemp(Kept);
		return Removed;
	}
}

void ACPPController::EnsureSelectionsAreRTSValid()
{
	const uint8 Mask = FRTSPlayers::HasMatchRoles() ? FRTSPlayerStates::SelectionMask(this) : RTSPlayers::AllPlayersMask;
	const auto DeselectUnit = [](const auto* Unit)
	{
		Unit->SetUnitSelected(false);
	};
	int32 AmountRemovedUnits = RTSSelectionValidation::Prune(TSelectedPawnMasters, Mask, DeselectUnit);
	AmountRemovedUnits += RTSSelectionValidation::Prune(TSelectedSquadControllers, Mask, [](ASquadController* Squad)
	{
		Squad->SetSquadSelected(false);
	});
	AmountRemovedUnits += RTSSelectionValidation::Prune(TSelectedActorsMasters, Mask, DeselectUnit);

	if (AmountRemovedUnits > 0 && GetIsValidGameUIController())
	{
		RTSFunctionLibrary::PrintString(
			"Some selected units were removed due to being invalid!"
			"\n amount removed: " + FString::FromInt(AmountRemovedUnits));

		UpdateUIForSelectionAction(ESelectionChangeAction::UnitRemoved_RebuildUIHierarchy, nullptr);
	}
}

bool ACPPController::CheckResourcesForConstruction()
{
	// TODO
	return true;
}


void ACPPController::DebugActorAndCommand(const AActor* ClickedActor, const ECommandType Command)
{
	if constexpr (DeveloperSettings::Debugging::GPlayerClickAndAction_Compile_DebugSymbols)
	{
		FString TargetActorName = "nullptr";
		if (IsValid(ClickedActor))
		{
			TargetActorName = ClickedActor->GetName();
		}
		RTSFunctionLibrary::PrintString(
			"ActionButtonAttack command from clicked actor: " + GetStringCommandType(Command)
			+ " TargetActor: " + TargetActorName, FColor::Blue);
	}
}

#include "RTS_Survival/Player/CPPController_SetupPlayerHQReference.inl"
void ACPPController::ShowPlayerBuildRadius(const bool bShowRadius, const EBuildRadiusZoneStyle ZoneStyle) const
{
	if (GetIsValidPlayerBuildRadiusManager())
	{
		M_PlayerBuildRadiusManager->ShowBuildRadius(bShowRadius, ZoneStyle);
	}
}

void ACPPController::EnsureEscapeMenuHelperInitialized()
{
	M_PlayerEscapeMenuHelper.InitEscapeMenuHelper(this);
}

bool ACPPController::GetIsValidHoldToSkipWidgetClass() const
{
	if (M_HoldToSkipWidgetClass != nullptr)
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		TEXT("M_HoldToSkipWidgetClass"),
		TEXT("ACPPController::GetIsValidHoldToSkipWidgetClass"),
		this
	);
	return false;
}

void ACPPController::SetActiveMissionCinematicTakeOverSession(UMissionCinematicTakeOverSession* CinematicSession)
{
	M_ActiveMissionCinematicTakeOverSession = CinematicSession;
}

void ACPPController::ClearActiveMissionCinematicTakeOverSession(
	const UMissionCinematicTakeOverSession* CinematicSession)
{
	if (M_ActiveMissionCinematicTakeOverSession.Get() == nullptr)
	{
		return;
	}

	if (M_ActiveMissionCinematicTakeOverSession.Get() != CinematicSession)
	{
		return;
	}

	M_ActiveMissionCinematicTakeOverSession = nullptr;
}

void ACPPController::BeginPlay_ApplySavedKeyBindings()
{
	ApplySavedKeyBindingsForContext(M_DefaultInputMappingContext);
	ApplySavedChordedKeyBindings();
}

void ACPPController::ApplySavedKeyBindingsForContext(UInputMappingContext* MappingContext)
{
	if (not IsValid(MappingContext))
	{
		return;
	}

	const URTSGameUserSettings* GameUserSettings = URTSGameUserSettings::Get();
	if (GameUserSettings == nullptr)
	{
		return;
	}

	const TArray<FRTSSavedKeyBinding> SavedKeyBindings = GameUserSettings->GetSavedKeyBindings();
	for (const FRTSSavedKeyBinding& SavedBinding : SavedKeyBindings)
	{
		if (SavedBinding.ContextName != MappingContext->GetFName())
		{
			continue;
		}

		UInputAction* Action = FindInputActionByName(MappingContext, SavedBinding.ActionName);
		if (not IsValid(Action))
		{
			continue;
		}

		const FEnhancedActionKeyMapping* Mapping = FindActionMapping(MappingContext, Action);
		if (Mapping != nullptr && Mapping->Key.IsValid())
		{
			MappingContext->UnmapKey(Action, Mapping->Key);
		}

		if (SavedBinding.Key.IsValid())
		{
			MappingContext->MapKey(Action, SavedBinding.Key);
		}
	}
}

void ACPPController::ApplySavedChordedKeyBindings()
{
	if (not GetIsValidChordedActionInputMappingContext())
	{
		return;
	}

	const URTSGameUserSettings* GameUserSettings = URTSGameUserSettings::Get();
	if (GameUserSettings == nullptr)
	{
		return;
	}

	const TArray<FRTSSavedChordedKeyBinding> SavedChordedBindings = GameUserSettings->GetSavedChordedKeyBindings();
	for (const FRTSSavedChordedKeyBinding& SavedBinding : SavedChordedBindings)
	{
		if (SavedBinding.ContextName != M_ChordedActionInputMappingContext->GetFName())
		{
			continue;
		}

		UInputAction* Action = FindInputActionByName(M_ChordedActionInputMappingContext, SavedBinding.ActionName);
		if (not IsValid(Action))
		{
			continue;
		}

		if (SavedBinding.Hotkey.GetIsValid())
		{
			ChangeChordedKeyBinding(Action, SavedBinding.Hotkey);
			continue;
		}

		UnbindChordedKeyBinding(Action);
	}
}

UInputAction* ACPPController::FindInputActionByName(UInputMappingContext* MappingContext, const FName& ActionName) const
{
	if (not IsValid(MappingContext))
	{
		return nullptr;
	}

	for (const FEnhancedActionKeyMapping& Mapping : MappingContext->GetMappings())
	{
		if (not IsValid(Mapping.Action))
		{
			continue;
		}

		if (Mapping.Action->GetFName() == ActionName)
		{
			return const_cast<UInputAction*>(Mapping.Action.Get());
		}
	}

	return nullptr;
}

FEnhancedActionKeyMapping* ACPPController::FindMutableActionMapping(
	UInputMappingContext* MappingContext, UInputAction* Action) const
{
	return const_cast<FEnhancedActionKeyMapping*>(FindActionMapping(MappingContext, Action));
}

const FEnhancedActionKeyMapping* ACPPController::FindActionMapping(
	UInputMappingContext* MappingContext, const UInputAction* Action) const
{
	if (not IsValid(MappingContext) || not IsValid(Action))
	{
		return nullptr;
	}

	for (const FEnhancedActionKeyMapping& Mapping : MappingContext->GetMappings())
	{
		if (Mapping.Action.Get() == Action)
		{
			return &Mapping;
		}
	}

	return nullptr;
}

bool ACPPController::TryGetChordedHotkeyFromMapping(
	const FEnhancedActionKeyMapping& Mapping, FRTSModifierHotkey& OutHotkey) const
{
	if (not Mapping.Key.IsValid())
	{
		return false;
	}

	const auto TryApplyTrigger = [&OutHotkey, &Mapping](const UInputTrigger* Trigger)
	{
		const UInputTriggerChordAction* ChordTrigger = Cast<UInputTriggerChordAction>(Trigger);
		if (not IsValid(ChordTrigger) || not IsValid(ChordTrigger->ChordAction))
		{
			return false;
		}

		const ERTSHotkeyModifier Modifier = RTSHotkeyTypes::GetModifierFromActionName(
			ChordTrigger->ChordAction->GetFName());
		if (Modifier == ERTSHotkeyModifier::Invalid)
		{
			return false;
		}

		OutHotkey.Modifier = Modifier;
		OutHotkey.Key = Mapping.Key;
		return true;
	};

	for (const TObjectPtr<UInputTrigger>& Trigger : Mapping.Triggers)
	{
		if (TryApplyTrigger(Trigger))
		{
			return true;
		}
	}

	if (IsValid(Mapping.Action))
	{
		for (const TObjectPtr<UInputTrigger>& Trigger : Mapping.Action->Triggers)
		{
			if (TryApplyTrigger(Trigger))
			{
				return true;
			}
		}
	}

	return false;
}

void ACPPController::SaveSingleKeyBindingOverride(
	UInputMappingContext* MappingContext, UInputAction* Action, const FKey& NewKey) const
{
	if (not IsValid(MappingContext) || not IsValid(Action))
	{
		return;
	}

	if (URTSGameUserSettings* GameUserSettings = URTSGameUserSettings::GetMutable())
	{
		GameUserSettings->SaveKeyBindingOverride(MappingContext->GetFName(), Action->GetFName(), NewKey);
	}
}

void ACPPController::SaveChordedKeyBindingOverride(UInputAction* Action, const FRTSModifierHotkey& NewHotkey) const
{
	if (not IsValid(M_ChordedActionInputMappingContext) || not IsValid(Action))
	{
		return;
	}

	if (URTSGameUserSettings* GameUserSettings = URTSGameUserSettings::GetMutable())
	{
		GameUserSettings->SaveChordedKeyBindingOverride(
			M_ChordedActionInputMappingContext->GetFName(),
			Action->GetFName(),
			NewHotkey);
	}
}

void ACPPController::NotifyHotkeyProviderSingleActionChanged(UInputAction* Action) const
{
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (URTSHotkeyProviderSubsystem* HotkeyProviderSubsystem = LocalPlayer->GetSubsystem<
			URTSHotkeyProviderSubsystem>())
		{
			HotkeyProviderSubsystem->HandleKeyBindingChanged(Action);
		}
	}
}

void ACPPController::NotifyHotkeyProviderChordedActionChanged(UInputAction* Action) const
{
	if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (URTSHotkeyProviderSubsystem* HotkeyProviderSubsystem = LocalPlayer->GetSubsystem<
			URTSHotkeyProviderSubsystem>())
		{
			HotkeyProviderSubsystem->HandleChordedKeyBindingChanged(Action);
		}
	}
}

void ACPPController::RequestEnhancedInputMappingsRebuild() const
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (not IsValid(LocalPlayer))
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* EnhancedInputSubsystem =
		LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (not IsValid(EnhancedInputSubsystem))
	{
		return;
	}

	FModifyContextOptions RebuildOptions;
	EnhancedInputSubsystem->RequestRebuildControlMappings(
		RebuildOptions,
		EInputMappingRebuildType::RebuildWithFlush);
}

bool ACPPController::GetIsValidDefaultInputMappingContext() const
{
	if (IsValid(M_DefaultInputMappingContext))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		TEXT("M_DefaultInputMappingContext"),
		TEXT("ACPPController::GetIsValidDefaultInputMappingContext"),
		this
	);
	return false;
}

bool ACPPController::GetIsValidChordedActionInputMappingContext() const
{
	if (IsValid(M_ChordedActionInputMappingContext))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		TEXT("M_ChordedActionInputMappingContext"),
		TEXT("ACPPController::GetIsValidChordedActionInputMappingContext"),
		this
	);
	return false;
}

bool ACPPController::TryHandleEscapeMenuBuildingModeActive()
{
	if (not GetIsPreviewBuildingActive())
	{
		return false;
	}

	// The cancel a right click gives: each placement mode also resets what it started (the spawned or loading
	// building expansion, the truck picked for building, the field construction candidate).
	StopBuildingPreviewMode();
	return true;
}

bool ACPPController::TryHandleEscapeMenuActionButtonActive()
{
	if (not bM_IsActionButtonActive)
	{
		return false;
	}

	DeactivateActionButton();
	return true;
}

bool ACPPController::TryHandleEscapeMenuRotationArrowActive()
{
	// The preview follows the arrow, so cancelling the arrow drops the formation it shaped as well.
	if (GetIsValidFormationMovePreview())
	{
		M_FormationMovePreview->EndDrag();
	}
	if (not PlayerRotationArrow.GetIsRotationArrowActive())
	{
		return false;
	}

	PlayerRotationArrow.CancelRotationArrow();
	return true;
}

bool ACPPController::GetIsEscapeHotkeyHeldRepeat()
{
	const uint64 CurrentFrame = GFrameCounter;
	const bool bIsHeldRepeat = M_LastEscapeHotkeyFrame != 0 && CurrentFrame <= M_LastEscapeHotkeyFrame + 1;
	M_LastEscapeHotkeyFrame = CurrentFrame;
	return bIsHeldRepeat;
}

void ACPPController::OnHitEscape()
{
	if (GetIsEscapeHotkeyHeldRepeat())
	{
		return;
	}

	EnsureEscapeMenuHelperInitialized();
	if (M_PlayerEscapeMenuHelper.TryHandleEscapeHotkeyBack(PlayerEscapeMenuSettings))
	{
		return;
	}

	if (M_ActiveMissionCinematicTakeOverSession.Get() != nullptr)
	{
		M_ActiveMissionCinematicTakeOverSession->HandleControllerEscapePressed();
		return;
	}

	if (PauseGame_GetIsPauseBlockedByCinematic())
	{
		return;
	}

	if (GetIsValidSellModeComponent() && M_SellModeComponent->TryHandleEscape())
	{
		return;
	}
	// An aimed global ability is cancelled like a right click cancels it, instead of opening the menu over it.
	if (TryCancelActiveGlobalAbility())
	{
		return;
	}
	if (TryHandleEscapeMenuBuildingModeActive())
	{
		return;
	}
	if (TryHandleEscapeMenuActionButtonActive())
	{
		return;
	}
	if (TryHandleEscapeMenuRotationArrowActive())
	{
		return;
	}

	OpenEscapeMenu();
}



void ACPPController::EndPlacementAndSellModesOnCancelClick()
{
	if (GetIsPreviewBuildingActive())
	{
		StopBuildingPreviewMode();
	}
	if (GetIsSellModeActive() && GetIsValidSellModeComponent())
	{
		M_SellModeComponent->TryHandleSecondaryClickStart();
		// Our own flag swallows this release; clear the sell mode's so it cannot eat the next one.
		M_SellModeComponent->TryConsumeSecondaryClickRelease();
	}
}

bool ACPPController::TryCancelActiveActionButton()
{
	if (not bM_IsActionButtonActive)
	{
		return false;
	}
	DeactivateActionButton();
	return true;
}

void ACPPController::DeactivateActionButton()
{
	if (PDMergeUI::IsPanelAbility(M_ActiveAbility))
	{
		ClearPDMergeTargeting();
	}
	bM_IsActionButtonActive = false;
	OutlinerResetAfterActionButton(M_ActiveAbility);
	M_ActiveAbility = EAbilityID::IdNoAbility;
	if (GetIsValidActionCursorIndicator())
	{
		M_ActionCursorIndicator->ClearArmedAction();
	}
	HideAimAbilityRadiusIfNeeded();
	HideAttachedWeaponAbilityRadiusIfNeeded();
	if (GetIsValidPlayerAimAbilityActor())
	{
		M_PlayerAimAbility->HideRadius();
	}
}

void ACPPController::InitFowManager()
{
	// get actor of class:
	AActor* NewManager = UGameplayStatics::GetActorOfClass(this, AFowManager::StaticClass());
	if (IsValid(NewManager))
	{
		M_FowManager = Cast<AFowManager>(NewManager);
		if (IsValid(M_FowManager))
		{
			return;
		}
	}
	RTSFunctionLibrary::ReportError("The player controller could not find a valid FOW manager!");
}

bool ACPPController::GetIsValidFowManager() const
{
	if (not IsValid(M_FowManager))
	{
		RTSFunctionLibrary::ReportError("Invalid fow manager on ACppController!");
		return false;
	}
	return true;
}

bool ACPPController::GetIsValidMainMenu() const
{
	if (not IsValid(GetMainMenuUI()))
	{
		RTSFunctionLibrary::ReportError("Invalid main menu UI on ACppController!");
		return false;
	}
	return true;
}

bool ACPPController::GetIsValidConstructionPreview() const
{
	if (not IsValid(CPPConstructionPreviewRef))
	{
		RTSFunctionLibrary::ReportError(
			"Invalid construction preview on ACppController! ");
		return false;
	}
	return true;
}


void ACPPController::ApplyHoverRangeIndicatorSettingChanged(const bool bNewCheckUnitRangeOnHover)
{
	if (bNewCheckUnitRangeOnHover)
	{
		return;
	}

	HideHoverWeaponRangeRadius();
}

void ACPPController::UpdateHoveringActorInfo(float DeltaTime, const FVector2D CurrentMouseScreenPosition,
                                             const FHitResult& MouseHitResult, const bool bHit)
{
	if (bM_IsInTechTree || bM_IsInFullMapView || bM_IsCinematicTakeOverActive || GetIsCursorOverWorldHoverBlockingHUD()
		|| GetIsSellModeActive())
	{
		// Do not use hovering widgets under top-level UI overlays, the main HUD panels or during cinematic takeover.
		// The sell mode's own plate follows the cursor instead of the unit info.
		HandleHoveringBlockedState();
		return;
	}
	using DeveloperSettings::UIUX::HoverTime;
	using DeveloperSettings::UIUX::HoverMouseMoveThreshold;

	// Compare current position with last frame
	const float MouseMoveDistance = FVector2D::Distance(CurrentMouseScreenPosition, M_LastFrameMousePosition);

	// Determine if mouse moved significantly
	const bool bMouseMoved = (MouseMoveDistance > HoverMouseMoveThreshold);

	// Raycast under cursor to find hovered actor
	AActor* UnderCursorActor = bHit ? MouseHitResult.GetActor() : nullptr;

	if constexpr (DeveloperSettings::Debugging::GMouseHover_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(
			FString::Printf(TEXT("UnderCursorActor: %s | MouseMoved: %s"),
			                (UnderCursorActor ? *UnderCursorActor->GetName() : TEXT("None")),
			                bMouseMoved ? TEXT("true") : TEXT("false")),
			FColor::Yellow);
	}

	const bool bHoveredActorChanged = UnderCursorActor != M_CurrentHoveredActor.Get();
	if (bMouseMoved || bHoveredActorChanged)
	{
		// Mark possible previous actor as unhovered.
		if (M_CurrentHoveredActor.IsValid())
		{
			OnActorHovered(M_CurrentHoveredActor.Get(), false);
		}
		HideHoverWeaponRangeRadius();

		// If mouse moved or actor changed, reset timer and hide widget
		M_TimeWithoutMouseMovement = 0.0f;
		M_CurrentHoveredActor = UnderCursorActor;
		// Mark new actor as hovered.
		OnActorHovered(M_CurrentHoveredActor.Get(), true);
		HideHoveringWidget();
		return;
	}
	// Mouse not moved and actor is the same as before
	M_TimeWithoutMouseMovement += DeltaTime;

	if (M_TimeWithoutMouseMovement > HoverTime && M_CurrentHoveredActor.IsValid())
	{
		const bool bShouldShowHoverWeaponRangeRadius = GetShouldShowHoverWeaponRangeRadius();
		if (not bShouldShowHoverWeaponRangeRadius)
		{
			HideHoverWeaponRangeRadius();
		}

		if (GetIsValidHoverWidget() && M_HoveringActorWidget->GetVisibility() == ESlateVisibility::Hidden)
		{
			M_HoveringActorWidget->SetHoveredActor(M_CurrentHoveredActor.Get());
			// Mark new actor as hovered.
			OnActorHovered(M_CurrentHoveredActor.Get(), true);
			// Set alignment to top-left
			M_HoveringActorWidget->SetAlignmentInViewport(FVector2D(-0.33, -0.33));
			// Position the widget at the mouse location
			M_HoveringActorWidget->SetPositionInViewport(CurrentMouseScreenPosition, false);
		}

		if (not GetIsValidHoverWidget() || M_HoveringActorWidget->GetVisibility() == ESlateVisibility::Hidden)
		{
			return;
		}

		if (bShouldShowHoverWeaponRangeRadius && M_HoverWeaponRangeRadiusActorIndex < 0)
		{
			UpdateHoverWeaponRangeRadiusForActor(M_CurrentHoveredActor.Get());
		}
	}
}

void ACPPController::HandleHoveringBlockedState()
{
	if (AActor* CurrentHoveredActor = M_CurrentHoveredActor.Get())
	{
		OnActorHovered(CurrentHoveredActor, false);
		M_CurrentHoveredActor = nullptr;
	}

	M_TimeWithoutMouseMovement = 0.0f;
	HideHoverWeaponRangeRadius();
	HideHoveringWidget();
}

bool ACPPController::GetIsCursorOverWorldHoverBlockingHUD() const
{
	// Checked every tick, also before the HUD exists, so a missing HUD is not an error here.
	if (not IsValid(M_MainGameUI) || not FSlateApplication::IsInitialized())
	{
		return false;
	}
	const TSharedPtr<const FSlateUser> CursorUser = FSlateApplication::Get().GetCursorUser();
	if (not CursorUser.IsValid())
	{
		return false;
	}
	// Slate caches this path on every pointer event (and synthesized move), so no extra hit test is needed.
	return M_MainGameUI->GetIsPathOverWorldHoverBlockingPanel(CursorUser->GetLastWidgetsUnderCursor());
}

void ACPPController::HideHoveringWidget()
{
	if (GetIsValidHoverWidget())
	{
		M_HoveringActorWidget->HideWidget();
	}
}

void ACPPController::UpdateHoverWeaponRangeRadiusForActor(AActor* NewHoveredActor)
{
	HideHoverWeaponRangeRadius();

	FHoverWeaponRangeRadiusData WeaponRangeData;
	if (not TryGetMaxHoverWeaponRange(NewHoveredActor, WeaponRangeData))
	{
		return;
	}

	CreateHoverWeaponRangeRadius(NewHoveredActor, WeaponRangeData);
}

void ACPPController::CreateHoverWeaponRangeRadius(
	AActor* HoveredActor,
	const FHoverWeaponRangeRadiusData& WeaponRangeData)
{
	if (not IsValid(HoveredActor) || WeaponRangeData.M_WeaponRange <= 0.0f)
	{
		return;
	}

	const bool bUseArcRadius = WeaponRangeData.M_TurretYawLimit > 0.0f;
	const ERTSRadiusType RadiusType = bUseArcRadius
		                                  ? ERTSRadiusType::FullCircle_TeamWeaponArc
		                                  : ERTSRadiusType::FUllCircle_Weaponrange;
	M_HoverWeaponRangeRadiusActorIndex = URTSBlueprintFunctionLibrary::CreateRTSRadius(
		this,
		HoveredActor->GetActorLocation(),
		WeaponRangeData.M_WeaponRange,
		RadiusType);
	if (M_HoverWeaponRangeRadiusActorIndex < 0)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("ACPPController::CreateHoverWeaponRangeRadius - Failed to create hover weapon radius."));
		return;
	}

	if (bUseArcRadius)
	{
		URTSBlueprintFunctionLibrary::UpdateRTSRadiusArc(
			this,
			M_HoverWeaponRangeRadiusActorIndex,
			WeaponRangeData.M_TurretYawLimit);
	}

	constexpr float HoverWeaponRadiusVerticalOffset = 25.0f;
	const FVector RadiusOffset = FVector(0.0f, 0.0f, HoverWeaponRadiusVerticalOffset);
	URTSBlueprintFunctionLibrary::AttachRTSRadiusToActorYawOnly(
		this,
		M_HoverWeaponRangeRadiusActorIndex,
		HoveredActor,
		RadiusOffset);
}

void ACPPController::HideHoverWeaponRangeRadius()
{
	if (M_HoverWeaponRangeRadiusActorIndex < 0)
	{
		return;
	}

	URTSBlueprintFunctionLibrary::HideRTSRadiusById(this, M_HoverWeaponRangeRadiusActorIndex);
	M_HoverWeaponRangeRadiusActorIndex = -1;
}

bool ACPPController::TryGetMaxHoverWeaponRange(
	const AActor* HoveredActor,
	FHoverWeaponRangeRadiusData& OutWeaponRangeData) const
{
	OutWeaponRangeData = FHoverWeaponRangeRadiusData();
	if (not IsValid(HoveredActor))
	{
		return false;
	}

	if (const ATankMaster* TankMaster = Cast<ATankMaster>(HoveredActor))
	{
		return TryGetMaxTankWeaponRange(TankMaster, OutWeaponRangeData);
	}

	if (const ABuildingExpansion* BuildingExpansion = Cast<ABuildingExpansion>(HoveredActor))
	{
		return TryGetMaxBuildingExpansionWeaponRange(BuildingExpansion, OutWeaponRangeData);
	}

	if (const ASquadUnit* SquadUnit = Cast<ASquadUnit>(HoveredActor))
	{
		return TryGetSquadUnitWeaponRange(SquadUnit, OutWeaponRangeData);
	}

	return false;
}

bool ACPPController::TryGetMaxTankWeaponRange(
	const ATankMaster* TankMaster,
	FHoverWeaponRangeRadiusData& OutWeaponRangeData) const
{
	OutWeaponRangeData = FHoverWeaponRangeRadiusData();
	if (not IsValid(TankMaster))
	{
		return false;
	}

	for (ACPPTurretsMaster* Turret : TankMaster->GetTurrets())
	{
		if (not IsValid(Turret))
		{
			continue;
		}

		TryUpdateMaxRangeFromWeapons(Turret->GetWeapons(), OutWeaponRangeData);
	}

	for (UHullWeaponComponent* HullWeapon : TankMaster->GetHullWeapons())
	{
		if (not IsValid(HullWeapon))
		{
			continue;
		}

		TryUpdateMaxRangeFromWeapons(HullWeapon->GetWeapons(), OutWeaponRangeData);
	}

	return OutWeaponRangeData.M_WeaponRange > 0.0f;
}

bool ACPPController::TryGetMaxBuildingExpansionWeaponRange(
	const ABuildingExpansion* BuildingExpansion,
	FHoverWeaponRangeRadiusData& OutWeaponRangeData) const
{
	OutWeaponRangeData = FHoverWeaponRangeRadiusData();
	if (not IsValid(BuildingExpansion))
	{
		return false;
	}

	for (ACPPTurretsMaster* Turret : BuildingExpansion->GetTurrets())
	{
		if (not IsValid(Turret))
		{
			continue;
		}

		TryUpdateMaxRangeFromWeapons(Turret->GetWeapons(), OutWeaponRangeData);
	}

	return OutWeaponRangeData.M_WeaponRange > 0.0f;
}

bool ACPPController::TryGetSquadUnitWeaponRange(
	const ASquadUnit* SquadUnit,
	FHoverWeaponRangeRadiusData& OutWeaponRangeData) const
{
	OutWeaponRangeData = FHoverWeaponRangeRadiusData();
	if (not IsValid(SquadUnit))
	{
		return false;
	}

	const UWeaponState* WeaponState = SquadUnit->GetWeaponState();
	TryUpdateHoverWeaponRangeDataFromWeapon(WeaponState, OutWeaponRangeData);
	return OutWeaponRangeData.M_WeaponRange > 0.0f;
}

void ACPPController::TryUpdateMaxRangeFromWeapons(
	const TArray<UWeaponState*>& Weapons,
	FHoverWeaponRangeRadiusData& InOutWeaponRangeData) const
{
	for (const UWeaponState* WeaponState : Weapons)
	{
		TryUpdateHoverWeaponRangeDataFromWeapon(WeaponState, InOutWeaponRangeData);
	}
}

void ACPPController::TryUpdateHoverWeaponRangeDataFromWeapon(
	const UWeaponState* WeaponState,
	FHoverWeaponRangeRadiusData& InOutWeaponRangeData) const
{
	if (not IsValid(WeaponState))
	{
		return;
	}

	const float WeaponRange = WeaponState->GetRange();
	if (WeaponRange <= 0.0f)
	{
		return;
	}

	const float TurretYawLimit = WeaponState->GetTurretYawLimit();
	const bool bRangeIsLonger = WeaponRange > InOutWeaponRangeData.M_WeaponRange;
	const bool bRangeMatchesCurrent = FMath::IsNearlyEqual(WeaponRange, InOutWeaponRangeData.M_WeaponRange);
	const bool bPreferArcTieBreaker = bRangeMatchesCurrent && TurretYawLimit > InOutWeaponRangeData.M_TurretYawLimit;
	if (not bRangeIsLonger && not bPreferArcTieBreaker)
	{
		return;
	}

	InOutWeaponRangeData.M_WeaponRange = WeaponRange;
	InOutWeaponRangeData.M_TurretYawLimit = TurretYawLimit;
}

bool ACPPController::GetShouldShowHoverWeaponRangeRadius() const
{
	const URTSGameUserSettings* GameUserSettings = URTSGameUserSettings::Get();
	if (GameUserSettings == nullptr)
	{
		return true;
	}

	return GameUserSettings->GetCheckUnitRangeOnHover();
}

bool ACPPController::GetIsValidHoverWidget()
{
	if (IsValid(M_HoveringActorWidget))
	{
		return true;
	}
	if (not IsValid(M_HoveringActorWidgetClass))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_HoveringActorWidgetClass",
		                                                      "GetIsValidHoverWidget", this);
		return false;
	}
	M_HoveringActorWidget = CreateWidget<UW_HoveringActor>(this, M_HoveringActorWidgetClass);
	if (IsValid(M_HoveringActorWidget))
	{
		M_HoveringActorWidget->AddToViewport();
		M_HoveringActorWidget->HideWidget();
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_HoveringActorWidget",
	                                                      "GetIsValidHoverWidget", this);
	return false;
}

void ACPPController::OnActorHovered(AActor* HoveredActor, const bool bIsHovered) const
{
	// Allows null actors to be passed -> resets previous outline.
	UpdatePlayerOutlineWithHoverActor(HoveredActor);
	if (not IsValid(HoveredActor))
	{
		return;
	}
	if (USelectionComponent* Comp = HoveredActor->FindComponentByClass<USelectionComponent>())
	{
		Comp->OnUnitHoverChange(bIsHovered);
		return;
	}
	UHealthComponent* HpComp = HoveredActor->FindComponentByClass<UHealthComponent>();
	if (not HpComp)
	{
		return;
	}
	if (bIsHovered)
	{
		HpComp->OnUnitHovered();
	}
	else
	{
		HpComp->OnUnitUnhovered();
	}
}

void ACPPController::UpdatePlayerOutlineWithHoverActor(AActor* HoveredActor) const
{
	if (not GetIsValidPlayerOutlineComponent())
	{
		return;
	}
	// The sell mode outlines only what it would sell; resources and capture targets stay dark meanwhile.
	M_PlayerOutlineComponent->OnNewHoverActor(GetIsSellModeActive() ? nullptr : HoveredActor);
}

void ACPPController::ToggleSellMode()
{
	if (IsInspectingAlly())
	{
		return;
	}
	if (not GetIsValidSellModeComponent())
	{
		return;
	}
	if (not M_SellModeComponent->GetIsSellModeActive())
	{
		// One cursor mode at a time: the sell click must not also aim an ability or place a building.
		TryCancelActiveGlobalAbility();
		if (GetIsPreviewBuildingActive())
		{
			StopBuildingPreviewMode();
		}
		if (bM_IsActionButtonActive)
		{
			DeactivateActionButton();
		}
	}
	M_SellModeComponent->ToggleSellMode();
}

bool ACPPController::GetIsSellModeActive() const
{
	return IsValid(M_SellModeComponent) && M_SellModeComponent->GetIsSellModeActive();
}

bool ACPPController::GetIsValidSellModeComponent() const
{
	if (IsValid(M_SellModeComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_SellModeComponent",
	                                                      "GetIsValidSellModeComponent", this);
	return false;
}

bool ACPPController::GetIsSellModeBlockedByOtherMode() const
{
	return bM_IsInTechTree || bM_IsInFullMapView || bM_IsCinematicTakeOverActive || GetIsPreviewBuildingActive()
		|| bM_IsActionButtonActive || M_ActiveGlobalAbility.IsValid();
}

void ACPPController::Tick_UpdateSellMode(const FVector2D& MouseScreenPosition, const FHitResult& CursorHit,
                                         const bool bCursorHit)
{
	if (not GetIsSellModeActive())
	{
		return;
	}
	if (GetIsSellModeBlockedByOtherMode())
	{
		M_SellModeComponent->ExitSellMode();
		return;
	}
	AActor* HitActor = bCursorHit ? CursorHit.GetActor() : nullptr;
	ChangeClickedActorIfIsChildActor(HitActor);
	M_SellModeComponent->TickSellMode(MouseScreenPosition, HitActor, bCursorHit ? CursorHit.GetComponent() : nullptr,
	                                  GetIsCursorOverWorldHoverBlockingHUD());
}

void ACPPController::OutlinerUpdateForActionButton(const EAbilityID ActivatedAbilityForSecondClick) const
{
	if (not GetIsValidPlayerOutlineComponent())
	{
		return;
	}
	M_PlayerOutlineComponent->OnActionButtonActivated(ActivatedAbilityForSecondClick);
}

void ACPPController::OutlinerResetAfterActionButton(const EAbilityID DeactivatedActionButton) const
{
	if (not GetIsValidPlayerOutlineComponent())
	{
		return;
	}
	M_PlayerOutlineComponent->OnActionButtonDeactivated(DeactivatedActionButton);
}

void ACPPController::LoadPlayerProfile(const FVector& SpawnCenterOfUnits, const bool bDoNotLoadPlayerProfileUnits)
{
	if (not GetIsValidPlayerProfileLoader())
	{
		return;
	}
	M_PlayerProfileLoader->LoadProfile(M_RTSAsyncSpawner, SpawnCenterOfUnits, this, bDoNotLoadPlayerProfileUnits);
	// Without profile units the HQ comes later from the mission (spawned, flown in) unless it is placed on the map:
	// its absence now is expected, not an error.
	if (bDoNotLoadPlayerProfileUnits)
	{
		bM_IsHQDeliveredAfterStart = true;
	}
	// Find Nomadic HQ on the map.
	const bool bHasLoadedHQ = not bDoNotLoadPlayerProfileUnits;
	if (not SetupPlayerHQReference() && bHasLoadedHQ)
	{
		TWeakObjectPtr<ACPPController> WeakController(this);
		auto RetryFindHq = [WeakController]()
		{
			if (not WeakController.IsValid())
			{
				return;
			}
			if (WeakController->SetupPlayerHQReference())
			{
				WeakController->GetWorld()->GetTimerManager().ClearTimer(WeakController->M_HqReferenceHandle);
			}
		};
		if (GetWorld())
		{
			// retry every second.
			GetWorld()->GetTimerManager().SetTimer(M_HqReferenceHandle, RetryFindHq, 1.0f, true);
		}
	}
}


void ACPPController::TryApplyMissionStartingResourcesAfterHQFound()
{
	if (FRTSPlayers::HasMatchRoles() || M_PlayerProfileLoadingStatus.bM_HasAppliedMissionStartingResources)
	{
		return;
	}
	if (not GetIsValidPlayerResourceManager())
	{
		return;
	}
	if (not GetIsValidPlayerHQ(false))
	{
		return;
	}
	// The HQ can be registered before its drop-off has storage slots; the next call (profile load complete) applies.
	if (not M_PlayerResourceManager->GetIsHQDropOffReadyForResources())
	{
		return;
	}
	AMissionManager* MissionManager = FRTS_Statics::GetGameMissionManager(this);
	if (not IsValid(MissionManager))
	{
		RTSFunctionLibrary::ReportError(
			"Could not apply mission starting resources because MissionManager is not valid.");
		return;
	}
	const FMissionStartingResources StartingResources = MissionManager->GetMissionStartingResources();
	ApplyMissionStartingResourceBonuses(StartingResources);
	if (StartingResources.bM_FillHQStorage)
	{
		M_PlayerResourceManager->FillHQDropOffToCapacity();
	}
	M_PlayerProfileLoadingStatus.bM_HasAppliedMissionStartingResources = true;
}

void ACPPController::ApplyMissionStartingResourceBonuses(const FMissionStartingResources& StartingResources) const
{
	if (not StartingResources.GetHasAnyStartingResources())
	{
		return;
	}
	TArray<TPair<ERTSResourceType, int32>> ResourceBonuses;
	ResourceBonuses.Reserve(3);
	if (StartingResources.M_Radixite > 0)
	{
		ResourceBonuses.Add(
			TPair<ERTSResourceType, int32>(ERTSResourceType::Resource_Radixite, StartingResources.M_Radixite));
	}
	if (StartingResources.M_Metal > 0)
	{
		ResourceBonuses.
			Add(TPair<ERTSResourceType, int32>(ERTSResourceType::Resource_Metal, StartingResources.M_Metal));
	}
	if (StartingResources.M_VehicleParts > 0)
	{
		ResourceBonuses.Add(
			TPair<ERTSResourceType, int32>(ERTSResourceType::Resource_VehicleParts, StartingResources.M_VehicleParts));
	}

	M_PlayerResourceManager->AddCustomResourceBonuses(ResourceBonuses);
	M_PlayerResourceManager->OnPlayerProfileLoaded_SetupHQResourceBonuses();
}

void ACPPController::FillHQStorageIfMissionAsks() const
{
	// Not FRTS_Statics::GetGameMissionManager: maps without a mission manager are expected here.
	const AMissionManager* MissionManager = Cast<AMissionManager>(
		UGameplayStatics::GetActorOfClass(this, AMissionManager::StaticClass()));
	if (not IsValid(MissionManager) || not MissionManager->GetMissionStartingResources().bM_FillHQStorage)
	{
		return;
	}
	if (not GetIsValidPlayerResourceManager() || not M_PlayerResourceManager->GetIsHQDropOffReadyForResources())
	{
		return;
	}
	M_PlayerResourceManager->FillHQDropOffToCapacity();
}

void ACPPController::OnPlayerProfileLoadComplete()
{
	// Has to be first; also sets reference to the HQ DropOff for the player resource manager to add the player cards'
	// resource changes.
	SetupPlayerHQReference();
	TryApplyMissionStartingResourcesAfterHQFound();
	M_PlayerProfileLoadingStatus.bHasLoadedPlayerProfile = true;
	if (M_PlayerProfileLoadingStatus.bInitializeResourcesSettingsOnLoad)
	{
		// The RTS game settings were loaded before the player profile was, so we can now initialize the player resources.
		if (GetIsValidPlayerResourceManager() && M_RTSGameSettingsHandler.IsValid())
		{
			M_PlayerResourceManager->InitializeResourcesSettings(M_RTSGameSettingsHandler.Get());
		}
		else
		{
			RTSFunctionLibrary::ReportError("PlayerResourceManager or RTSGameSettingsHandler is not valid!"
				"\n at function OnPlayerProifleLoadComplete");
		}
	}
	// Profile resource cards and mission bonuses (MissionOnHqSpawned) waiting for the HQ; nothing when none wait.
	if (not GetIsValidPlayerResourceManager())
	{
		return;
	}
	M_PlayerResourceManager->OnPlayerProfileLoaded_SetupHQResourceBonuses();
	// After the bonuses above, which raise the HQ storage, so the mission starts with every slot full.
	FillHQStorageIfMissionAsks();
}

void ACPPController::InitPlayerStartLocation(const FVector& SpawnCenter, const bool bDoNotLoadPlayerProfileUnits)
{
	// Check if we do not choose the location; otherwise wait with loading profile.
	if (not GetIsGameWithChoosingStartingLocation())
	{
		StartGameAtLocation(SpawnCenter, bDoNotLoadPlayerProfileUnits);
	}
	if (GetIsValidPlayerGlobalAbiliesManager())
	{
	}
}

void ACPPController::StartGameAtLocation(const FVector& StartLocation, const bool bDoNotLoadPlayerProfileUnits = false)
{
	FocusCameraOnLocation(StartLocation);
	// Needs the async spawner reference to be set.
	LoadPlayerProfile(StartLocation, bDoNotLoadPlayerProfileUnits);
}

bool ACPPController::GetIsGameWithChoosingStartingLocation()
{
	const ARTSLandscapeDivider* LandscapeDivider = FRTS_Statics::GetRTSLandscapeDivider(this);
	bool bStartByPickingLocation = false;
	// Survival maps pick the start location (and fly the army in) through their director.
	if (IsValid(LandscapeDivider) || IsValid(ASurvivalModeDirector::Get(this)))
	{
		bStartByPickingLocation = true;
	}
	if constexpr (DeveloperSettings::Debugging::GPlayerStartLocations_Compile_DebugSymbols)
	{
		const FString StartByChoosing = bStartByPickingLocation ? "Picking start location" : "Start With NO picking";
		RTSFunctionLibrary::PrintString("Game mode detected: " + StartByChoosing);
	}
	return bStartByPickingLocation;
}


uint32 ACPPController::IssueOrderTowActor(AActor* TowTargetActor, EAbilityID& OutAbilityActivated,
                                          const FVector& ClickedLocation, const ETowOrderType TowType)
{
	if (not IsValid(TowTargetActor))
	{
		OutAbilityActivated = EAbilityID::IdMove;
		return MoveUnitsToLocation(ClickedLocation);
	}

	if (TowType == ETowOrderType::ClickedTowVehicle)
	{
		return IssueOrderTowActor_ClickedTowVehicle(TowTargetActor, OutAbilityActivated, ClickedLocation);
	}

	return IssueOrderTowActor_ClickedTowableActor(TowTargetActor, OutAbilityActivated, ClickedLocation, TowType);
}

uint32 ACPPController::IssueOrderTowActor_ClickedTowVehicle(AActor* TowTargetActor, EAbilityID& OutAbilityActivated,
                                                            const FVector& ClickedLocation)
{
	ATankMaster* TowVehicle = Cast<ATankMaster>(TowTargetActor);
	if (not IsValid(TowVehicle))
	{
		OutAbilityActivated = EAbilityID::IdMove;
		return MoveUnitsToLocation(ClickedLocation);
	}

	UVehicleTowComponent* TowVehicleComp = TowVehicle->FindComponentByClass<UVehicleTowComponent>();
	if (not IsValid(TowVehicleComp) || not TowVehicleComp->IsTowFree())
	{
		OutAbilityActivated = EAbilityID::IdMove;
		return MoveUnitsToLocation(ClickedLocation);
	}

	OutAbilityActivated = EAbilityID::IdTowActor;
	UTowedActorComponent* SelectedTowedComp = nullptr;
	if (AActor* SelectedActor = FindSelectedActorWithFreeToTow(SelectedTowedComp, TowVehicleComp))
	{
		const ETowedActorTarget TowSubtype = SelectedActor->IsA(ATeamWeapon::StaticClass())
			                                     ? ETowedActorTarget::TowTeamWeapon
			                                     : ETowedActorTarget::TowVehicle;
		// The clicked vehicle gets the order; the selected unit is its target.
		PlayerUnitOrderHelpers::FPlayerUnitOrder TowOrder(*this, ERTSUnitOrderKind::TowActor, not bIsHoldingShift);
		TowOrder.Command.Target.Actor = SelectedActor;
		TowOrder.Command.CustomType = static_cast<int32>(TowSubtype);
		if (TowOrder.SubmitTo(TowVehicle) == ECommandQueueError::NoError)
		{
			return 1;
		}
	}


	OutAbilityActivated = EAbilityID::IdMove;
	return IssueOrderEnterCargo(TowVehicle, OutAbilityActivated);
}

AActor* ACPPController::FindSelectedActorWithFreeToTow(UTowedActorComponent*& OutTowedActorComp,
                                                       UVehicleTowComponent* VehicleCompTowing)
{
	OutTowedActorComp = nullptr;

	if (not IsValid(VehicleCompTowing))
	{
		return nullptr;
	}

	EnsureSelectionsAreRTSValid();
	ATankMaster* TowVehicle = Cast<ATankMaster>(VehicleCompTowing->GetOwner());
	if (not IsValid(TowVehicle))
	{
		return nullptr;
	}
	for (auto EachSquadController : TSelectedSquadControllers)
	{
		ATeamWeaponController* TeamWeaponController = Cast<ATeamWeaponController>(EachSquadController);
		if (not IsValid(TeamWeaponController))
		{
			continue;
		}

		UTowedActorComponent* ControlledTeamWeaponTowedComponent = TeamWeaponController->
			GetControlledTeamWeaponTowedActorComponentNoReport();
		if (not IsValid(ControlledTeamWeaponTowedComponent))
		{
			continue;
		}

		AActor* ControlledTeamWeaponActor = ControlledTeamWeaponTowedComponent->GetOwner();
		if (not IsValid(ControlledTeamWeaponActor))
		{
			continue;
		}

		if (FAbilityHelpers::GetCanTowTeamWeaponWithCurrentCargoCapacity(
			TowVehicle, TeamWeaponController, OutTowedActorComp))
		{
			return ControlledTeamWeaponActor;
		}
	}

	for (auto EachPawn : TSelectedPawnMasters)
	{
		UTowedActorComponent* TowedComp = EachPawn->FindComponentByClass<UTowedActorComponent>();
		if (IsValid(TowedComp) && TowedComp->IsTowFree())
		{
			OutTowedActorComp = TowedComp;
			return EachPawn;
		}
	}
	for (auto EachActor : TSelectedActorsMasters)
	{
		UTowedActorComponent* TowedComp = EachActor->FindComponentByClass<UTowedActorComponent>();
		if (IsValid(TowedComp) && TowedComp->IsTowFree())
		{
			OutTowedActorComp = TowedComp;
			return EachActor;
		}
	}
	return nullptr;
}

uint32 ACPPController::IssueOrderTowActor_ClickedTowableActor(AActor* TowTargetActor, EAbilityID& OutAbilityActivated,
                                                              const FVector& ClickedLocation,
                                                              const ETowOrderType TowType)
{
	UTowedActorComponent* TargetTowedComp = nullptr;
	ETowedActorTarget TowSubtype = ETowedActorTarget::TowVehicle;
	if (not GetTowableTargetData(TowTargetActor, TowType, TargetTowedComp, TowSubtype))
	{
		OutAbilityActivated = EAbilityID::IdMove;
		return MoveUnitsToLocation(ClickedLocation);
	}

	OutAbilityActivated = EAbilityID::IdTowActor;
	PlayerUnitOrderHelpers::FPlayerUnitOrder TowOrder(*this, ERTSUnitOrderKind::TowActor, not bIsHoldingShift);
	TowOrder.Command.Target.Actor = TowTargetActor;
	TowOrder.Command.CustomType = static_cast<int32>(TowSubtype);

	for (AActor* SelectedActor : TSelectedPawnMasters)
	{
		ATankMaster* SelectedTank = Cast<ATankMaster>(SelectedActor);
		if (not IsValid(SelectedTank))
		{
			continue;
		}

		UVehicleTowComponent* VehicleTowComp = SelectedTank->FindComponentByClass<UVehicleTowComponent>();
		if (not IsValid(VehicleTowComp) || not VehicleTowComp->IsTowFree())
		{
			continue;
		}

		if (TowOrder.SubmitTo(SelectedTank) == ECommandQueueError::NoError)
		{
			return 1;
		}
	}

	OutAbilityActivated = EAbilityID::IdMove;
	return MoveUnitsToLocation(ClickedLocation);
}

bool ACPPController::GetTowableTargetData(AActor* TowTargetActor, const ETowOrderType TowType,
                                          UTowedActorComponent*& OutTowedActorComponent,
                                          ETowedActorTarget& OutTowSubtype) const
{
	OutTowedActorComponent = nullptr;
	OutTowSubtype = ETowedActorTarget::TowVehicle;

	if (not IsValid(TowTargetActor))
	{
		return false;
	}

	const bool bIsTeamWeaponTowType = TowType == ETowOrderType::ClickedTeamWeaponToTow || TowTargetActor->IsA(
		ATeamWeapon::StaticClass());
	if (not bIsTeamWeaponTowType)
	{
		OutTowedActorComponent = TowTargetActor->FindComponentByClass<UTowedActorComponent>();
		if (not IsValid(OutTowedActorComponent) || not OutTowedActorComponent->IsTowFree())
		{
			return false;
		}

		OutTowSubtype = ETowedActorTarget::TowVehicle;
		return true;
	}

	ATeamWeapon* TeamWeapon = Cast<ATeamWeapon>(TowTargetActor);
	if (not IsValid(TeamWeapon))
	{
		return false;
	}

	OutTowedActorComponent = TeamWeapon->FindComponentByClass<UTowedActorComponent>();
	if (not IsValid(OutTowedActorComponent) || not OutTowedActorComponent->IsTowFree())
	{
		return false;
	}

	OutTowSubtype = ETowedActorTarget::TowTeamWeapon;
	return true;
}

void ACPPController::ActivateActionButtonHeal(const EHealAbilityType HealAbilityType)
{
	if (HealAbilityType == EHealAbilityType::HealingDisabled)
	{
		DirectActionButtonCancelHeal();
		return;
	}
	// The heal order is issued by the next click, on the squad unit to heal.
	bM_IsActionButtonActive = true;
}

void ACPPController::DirectActionButtonCancelHeal()
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExecuted = 0;
	// CancelHeal takes no queue flag.
	constexpr bool bResetQueue = false;
	PlayerUnitOrderHelpers::FPlayerUnitOrder CancelHealOrder(*this, ERTSUnitOrderKind::CancelHeal, bResetQueue);
	for (ASquadController* EachSquad : TSelectedSquadControllers)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquad))
		{
			continue;
		}
		CommandsExecuted += CancelHealOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}

	if (CommandsExecuted > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdHeal),
			false);
	}
}

void ACPPController::ActionButtonHeal(AActor* ClickedActor)
{
	if (not RTSFunctionLibrary::RTSIsValid(ClickedActor))
	{
		return;
	}
	EnsureSelectionsAreRTSValid();
	uint32 CommandsExecuted = 0;
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder HealOrder(*this, ERTSUnitOrderKind::HealTarget, bResetCommandQueueFirst);
	HealOrder.Command.Target.Actor = ClickedActor;
	for (ASquadController* EachSquad : TSelectedSquadControllers)
	{
		if (not RTSFunctionLibrary::RTSIsValid(EachSquad))
		{
			continue;
		}
		// Squads without the heal ability, and so without medics, refuse the order.
		CommandsExecuted += HealOrder.SubmitTo(EachSquad) == ECommandQueueError::NoError;
	}
	const bool bResetAllPlacementEffects = not bIsHoldingShift;
	constexpr bool bForcePlayVoiceLine = false;
	CreateVfxAndVoiceLineForIssuedCommand(
		bResetAllPlacementEffects, CommandsExecuted, ClickedActor->GetActorLocation(), ECommandType::Repair,
		EAbilityID::IdHeal, bForcePlayVoiceLine);
}

void ACPPController::DirectActionButtonCrewRepair(const ECrewRepairAbilityType Subtype)
{
	EnsureSelectionsAreRTSValid();
	int32 CommandsExecuted = 0;
	// EnableRepair follows normal queue semantics; DisableRepair is immediate regardless of Shift.
	const bool bResetCommandQueueFirst = not bIsHoldingShift;
	PlayerUnitOrderHelpers::FPlayerUnitOrder CrewRepairOrder(*this, ERTSUnitOrderKind::CrewRepair, bResetCommandQueueFirst);
	CrewRepairOrder.Command.CustomType = static_cast<int32>(Subtype);

	for (AActor* EachPawn : TSelectedPawnMasters)
	{
		ATankMaster* SelectedTank = Cast<ATankMaster>(EachPawn);
		if (not RTSFunctionLibrary::RTSIsValid(SelectedTank))
		{
			continue;
		}

		CommandsExecuted += CrewRepairOrder.SubmitTo(SelectedTank) == ECommandQueueError::NoError;
	}

	if (CommandsExecuted > 0)
	{
		PlayVoiceLineForPrimarySelected(
			FRTS_VoiceLineHelpers::GetVoiceLineFromAbility(EAbilityID::IdCrewRepair),
			false);
	}
}
