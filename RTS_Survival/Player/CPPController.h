// Copyright (C) 2020-2023 Bas Blokzijl - All rights reserved.
/**
 * WHEN ADDING A NEW UNIT MASTER -- CHILD TO THE GAME
 *	make a new EAllUnitType, and set the new unit's type in the construction script
 *	Add a new array of buttons in the ButtonActor (spawned on map)
 *	Add a new array of abilities for the UnitType in the controller construction script
 *	Add a new Pair to the HashMap TMapUnitTypeToAbilityIndex
 *	Add a new Boolean to the TSelectedUnitTypes, This array also determines the Hierarchy of unit selection,
 *	so change order if needed
 *	Add a new Pair to the HashMap TMapUnitTypeToSelectionIndex
 *	Make sure that the unit has all implementations of Bp specific Abilities, Like the InfMaster AttackUnit
 *
 * WHEN ADDING A NEW RANGED WEAPON MASTER -- CHILD TO THE GAME
 *	Add a new struct to @TRangedWeaponData with all the weapon's stats
 *	IN bp Constructor implement @SetWeaponValues
 *	IN bp set weapon owner and controller references set bool @IsOwnedByUnitMaster
 *	IN bp set event @UpdateWeaponVectors -> change @socketlocation and @forwardvector
 */
#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "AsyncRTSAssetsSpawner/AsyncBxpRequestState/AsyncBxpRequestState.h"
#include "GameUI_Utils/AGameUIController.h"
#include "Formation/FormationMovement.h"
#include "Kismet/KismetMathLibrary.h"
#include "ConstructionPreview/CPPConstructionPreview.h"
#include "ConstructionPreview/BuildingPreviewMode/PlayerBuildingPreviewMode.h"
#include "ConstructionPreview/FieldDefensePlacement/FieldDefensePlacementRequest.h"
#include "Formation/FormationPositionEffects/PlayerFormationPositionEffects.h"
#include "FViewportScreenshotTask/FViewportScreenshotTask.h"
#include "GameInitCallbacks/MainMenuUICallbacks.h"
#include "PlayerFieldConstructionData/PlayerFieldConstructionCandidate.h"
#include "PlayerRotationArrowSettings/PlayerRotationArrowSettings.h"
#include "PlayerEscapeMenuManager/PlayerEscapeMenuHelper.h"
#include "RTS_Survival/GameUI/EscapeMenu/PlayerEscapeMenuSettings.h"
#include "RTS_Survival/Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityTypes/AimAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachWeaponAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeAbilityTypes/GrenadeAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityTypes.h"
#include "RTS_Survival/UnitData/UnitCost.h"
#include "SelectionHelpers/SelectionChangeAction.h"

#include "RTS_Survival/RTSComponents/TowMechanic/TowAbilityTypes/TowAbilityTypes.h"
#include "RTS_Survival/Subsystems/HotkeyProviderSubsystem/RTSHotkeyTypes.h"
#include "CPPController.generated.h"

#ifndef RTS_WITH_SHIPPING_MAP_TESTS
#define RTS_WITH_SHIPPING_MAP_TESTS 0
#endif

enum class ERTSAggroBehaviour : uint8;
class UGlobalAbility;
enum class EGlobalAbility : uint8;
struct FGlobalAbilitySoundSettings;
struct FGlobalAbilityAimSettings;
class UGlobalAbilitiesManager;
struct FInputActionInstance;
class UEnhancedInputComponent;
class UW_BuildingUI_ItemPanel;
class UTowedActorComponent;
class AAircraftMaster;
class UBombComponent;
class UPlayerOutlineComponent;
class UTrailerComponent;
class APlayerAimAbility;
class UAttachedWeaponAbilityComponent;
class ATankMaster;
class UHullWeaponComponent;
class UWeaponState;
enum class EWeaponName : uint32;
enum class EWeaponShellType : uint8;
class UPlayerPortraitManager;
class UW_Portrait;
struct FNomadicPreviewAttachments;
class AScavengeableObject;
enum class ERTSPrimaryClickContext;
struct FPlayerRotationArrowSettings;
class USquadMovePreviewComponent;
class UFieldTrenchPlacementComponent;
class UBarbedWirePlacementComponent;
class UShieldRailBaseControls;
class UShieldRailPlacementComponent;
class UTrenchModificationPlacementComponent;
enum class EBarrierLineKind : uint8;
enum class ERTSResourceType : uint8;
class UHoverCommandIconComponent;
class UActionCursorIndicatorComponent;
class USellModeComponent;
class UFormationMovePreviewComponent;
enum class ERTSPauseGameOptions : uint8;
enum class ERTSVoiceLine : uint8;
class UPlayerAudioController;
class USoundBase;
struct FMainMenuUICallbacks;
struct FMissionStartingResources;
class UW_ChoosePlayerStartLocation;
class ALandscapedeformManager;
class UW_HoveringActor;
class UPlayerControlGroupManager;
class UPlayerQuickSelectComponent;
class AFowManager;
enum class EPlayerError : uint8;
class UPlayerBuildRadiusManager;
enum class EBuildRadiusZoneStyle : uint8;
class URadiusComp;
enum class ETechnology : uint8;
enum class EHealAbilityType : uint8;
class UTechnologyEffect;
class UPlayerTechManager;
class UPlayerUnitVariantManager;
class ASquadUnit;
struct FPDMergePanelState;
union FTargetUnion;
class UPlayerCommandTypeDecoder;
class UPlayerCameraController;
class URTSGameSettingsHandler;
class UPlayerResourceManager;
class UPlayerStartGameControl;
class ARTSAsyncSpawner;
class ARTSNavigator;
class ACameraPawn;
struct FActionUIParameters;
class ABuildingExpansion;
class IBuildingExpansionOwner;
enum class EBuildingExpansionType : uint8;
class UMainGameUI;
class ANomadicVehicle;
enum class ERallyPointAction : uint8;
// forward declaration
class RTS_SURVIVAL_API ASquadController;
class ACPPHUD;
class RTS_SURVIVAL_API ACPPGameState;
class ACPPResourceMaster;
class RTS_SURVIVAL_API ASelectablePawnMaster;
class RTS_SURVIVAL_API ASelectableActorObjectsMaster;
class UPlayerProfileLoader;
class UInputAction;
struct FEnhancedActionKeyMapping;
class UInputMappingContext;
class UMissionCinematicTakeOverSession;
class UW_HoldToSkip;
class UW_CinematicOverlay;

struct FHoverWeaponRangeRadiusData
{
	float M_WeaponRange = 0.0f;
	float M_TurretYawLimit = 0.0f;
};

USTRUCT(BlueprintType)
struct FPauseGameState
{
	GENERATED_BODY()
	// Whether the game is paused or not.
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly)
	bool bM_IsGamePaused = false;

	// Game locking is set by specific widgets; while locked the game cannot be unpaused.
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly)
	bool bM_IsGameLocked = false;
};

/**
 *
 */
USTRUCT(BlueprintType)
struct FRangedWeaponData
{
	GENERATED_BODY()

	// Name of the weapon to access datatables
	FString WeaponName;
	// Base damage of one bullet
	float AverageDamage;
	// percentage used to fluctuate damage
	float DamageFlux;
	// in centimeters
	float Range;
	// used before damage calculation
	float ArmorPen;
	// amount of bullets before reloading
	int MagCapacity;
	// entire mag reload speed in sec
	float ReloadSpeed;
	// cooldown used in between shots
	float AverageCooldown;
	// percentage used to fluctuate cooldown
	int CooldownFlux;
	// if the weapon is on burst mode, this is how many bullets are fired in one burst
	int BulletsInBurst;
	// cooldown used between shots in one burst
	float BurstCooldown;
	// 1 to 100, how accurate the weapon is; 100 means no misses
	int Accuracy;
};

/**
 * @brief enum for all actions possible depending on the clicked actor
 */
UENUM(BlueprintType)
enum class ECommandType : uint8
{
	Movement,
	ClickedTowVehicle,
	ClickedTowableActor,
	DetachTow,
	MoveRallyPoint,
	Attack,
	AttackGround,
	AlliedCharacter,
	EnemyCharacter,
	AlliedActor,
	AlliedAirBase,
	EnemyActor,
	AlliedBuilding,
	HarvestResource,
	PickupItem,
	DestructableEnvActor,
	DestroyDestructableEnvActor,
	ScavengeObject,
	DestroyScavengableObject,
	RotateTowards,
	Repair,
	EnterCargo,
	CaptureActor,
	ManAbandonedTeamWeapon,
	// The attack button was armed and the click landed on the ground: walk there and fight on the way.
	AttackMove,
};

static FString GetStringCommandType(const ECommandType CommandType)
{
	switch (CommandType)
	{
	case ECommandType::Movement:
		return TEXT("Movement");
	case ECommandType::Attack:
		return TEXT("Attack");
	case ECommandType::AttackMove:
		return TEXT("AttackMove");
	case ECommandType::AlliedCharacter:
		return TEXT("AlliedCharacter");
	case ECommandType::EnemyCharacter:
		return TEXT("EnemyCharacter");
	case ECommandType::AlliedActor:
		return TEXT("AlliedActor");
	case ECommandType::AlliedAirBase:
		return TEXT("AlliedAirBase");
	case ECommandType::EnemyActor:
		return TEXT("EnemyActor");
	case ECommandType::AlliedBuilding:
		return TEXT("AlliedBuilding");
	case ECommandType::HarvestResource:
		return TEXT("HarvestResource");
	case ECommandType::PickupItem:
		return TEXT("PickupItem");
	case ECommandType::RotateTowards:
		return TEXT("RotateTowards");
	case ECommandType::Repair:
		return TEXT("Repair");
	case ECommandType::CaptureActor:
		return TEXT("CaptureActor");
	case ECommandType::ManAbandonedTeamWeapon:
		return TEXT("ManAbandonedTeamWeapon");
	case ECommandType::ClickedTowVehicle:
		return TEXT("ClickedTowVehicle");
	case ECommandType::ClickedTowableActor:
		return TEXT("ClickedTowableActor");
	case ECommandType::DetachTow:
		return TEXT("DetachTow");
	default:
		return TEXT("Unknown");
	}
}

USTRUCT()
struct FPlayerProfileLoadingStatus
{
	GENERATED_BODY()
	bool bHasLoadedPlayerProfile = false;
	// Whether to call 	M_PlayerResourceManager->InitializeResourcesSettings(RTSGameSettings) once the profile is loaded.
	// If not, then the profile was loaded before the game settings were loaded and InitializeResourcesSettings was called immediately.
	bool bInitializeResourcesSettingsOnLoad = false;
	// Mission manager configured starting resources should only be applied once after HQ spawn.
	bool bM_HasAppliedMissionStartingResources = false;
};

USTRUCT()
struct FDoubleSelectionDetection
{
	GENERATED_BODY()

	static constexpr double DoubleClickSelectionWindowSeconds = 0.30;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_LastClickedAlliedActor;

	double M_LastClickedTimeSeconds = -1.0;
};

/**
 * @brief Main player controller used to route input, UI, and player gameplay setup.
 * @note InitPlayerController: call in blueprint to initialize runtime references.
 */
UCLASS()
class RTS_SURVIVAL_API ACPPController : public APlayerController
{
	GENERATED_BODY()

	friend class RTS_SURVIVAL_API AGameUIController;
	friend class RTS_SURVIVAL_API UPlayerTechManager;
	friend class RTS_SURVIVAL_API UPlayerControlGroupManager;
	// Selects through the same private selection and UI functions as the marquee and the control groups.
	friend class UPlayerQuickSelectComponent;
	friend class RTS_SURVIVAL_API UPlayerProfileLoader;
	friend class RTS_SURVIVAL_API UPlayerResourceManager;
	friend class UMissionCinematicTakeOverSession;
	// Skippable camera tours show the same hold-to-skip prompt (M_HoldToSkipWidgetClass).
	friend class UMissionCameraTourSession;
	friend class UMissionBase;
	// The global ability test runner (RTS_SurvivalShippingGlobalAbilityTests only) reads the pause lock and cinematic state.
	friend struct FAllGlobalAbilitiesTestAccess;
	// Map test that selects an apartment and presses its Exit Cargo button the way a click would.
	friend class UApartmentDestructionTestSubsystem;
	// -ActionCursorIndicatorValidate arms command card abilities, reads the armed state and cancels with Esc.
	friend class UActionCursorIndicatorTestSubsystem;
	// -SupplyPointValidate checks that a supply truck cannot be click-selected.
	friend class FSupplyPointMapTest;
	// For calling StartGameAtLocation with the picked location by the Start Location UI / Mngr.
	friend class RTS_SURVIVAL_API UPlayerStartLocationManager;
	// Survival mode starts the game at the picked start location and registers the air-dropped HQ.
	friend class RTS_SURVIVAL_API ASurvivalModeDirector;
	// In a match the pause state follows the replicated pause, whoever of the two players started it.
	friend struct FRTSPlayerPause;

public:
	virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
	void RefreshVisibleSelection();
	bool IsInspectingAlly() const
	{
		return M_InspectionOwner != INDEX_NONE;
	}
	// Constructor
	ACPPController();

	void InitPortrait(UW_Portrait* PortraitWidget) const;
	void InitBuildingUI_ItemPanel(UW_BuildingUI_ItemPanel* Panel);
	
	UGlobalAbilitiesManager* GetGlobalAbilitiesManager() const;

	AActor* GetPrimarySelectedUnit() const;
	
	void PropagateAggroToAllUnits(const ERTSAggroBehaviour NewStance);
	void PropagateTargetPreferenceToAllUnits(const ETargetPreference TargetPreference);
	
	// ------------------ Global ability system ----------------------
	void OnGlobaAbilityActivated(const FGlobalAbilityAimSettings& AimSettings,
	                             const FGlobalAbilitySoundSettings& SoundSettings, UGlobalAbility* AbilityActivated);
	bool TryHandleActiveGlobalAbilityPrimaryClick(const FVector& ClickedLocation);
	bool TryCancelActiveGlobalAbility();

	/**
	 * @brief Applies an ammo selection to every selected unit with the same weapon identifier.
	 * @param WeaponName The weapon identifier copied from the clicked weapon item.
	 * @param NewShellType The shell type selected from the ammo picker.
	 */
	void RequestShellTypeChangeForSelection(
		const EWeaponName WeaponName,
		const EWeaponShellType NewShellType);

	/**
	 * @brief Capture a screenshot of the current game viewport at its current size.
	 * @param bIncludeUI Include UMG/Slate/HUD in the screenshot (engine handles this flag).
	 * @param InnerPercent
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void TakeScreenShot(const bool bIncludeUI, const float InnerPercent);

	/**
	 * @brief Captures a full-frame Ultra HD screenshot for sharing or reference.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void TakeUltraHDScreenShot();

	/**
	 * @brief Toggles Steam capture while optionally requiring a later explicit call to end the session.
	 * @param bEnable True starts recording; false manually stops the active recording.
	 * @param bDisableMaxDurationUntilFunctionCall True ignores the configured maximum until called with bEnable false.
	 * @param bOverrideResolution True uses ResolutionX and ResolutionY instead of the configured resolution.
	 * @param ResolutionX Horizontal capture resolution used when bOverrideResolution is true.
	 * @param ResolutionY Vertical capture resolution used when bOverrideResolution is true.
	 * @param bRecordAudio True records everything heard through the player's master mix into a synchronized WAV.
	 * @return True when the requested recorder state was applied or was already active.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Steam Capture")
	bool SetSteamCaptureRecordingEnabled(
		const bool bEnable,
		const bool bDisableMaxDurationUntilFunctionCall = false,
		const bool bOverrideResolution = false,
		const int32 ResolutionX = 1,
		const int32 ResolutionY = 1,
		const bool bRecordAudio = false);


	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void PauseGame(const ERTSPauseGameOptions PauseOption);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetGameUIVisibility(const bool bVisible);

	// Pauses and prevents unpause until this function is called with false.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void PauseAndLockGame(const bool bLock);

	/**
	 * @brief Info takeovers wait on this before PauseAndLockGame: a cinematic blocks the pause, and the tech tree,
	 * archive or another locked takeover already own the screen.
	 * @return True when a new pause-and-lock takeover can start now.
	 */
	bool GetCanStartScreenTakeover() const;

	/** @return True while some screen takeover (escape menu, mission end, difficulty picker...) holds the pause lock. */
	bool GetIsGameLocked() const { return M_PauseGameState.bM_IsGameLocked; }

	/** @return Name of the key that pauses and resumes, empty when none is bound. */
	FText GetPauseKeyText() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "EscapeMenu")
	void OpenEscapeMenu();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "EscapeMenu")
	void CloseEscapeMenu();

	void OpenEscapeMenuSettings();
	void CloseEscapeMenuSettings();
	void OpenEscapeMenuKeyBindings();
	void CloseEscapeMenuKeyBindings();

	UFUNCTION(BlueprintCallable, Category = "Input")
	UInputMappingContext* GetDefaultInputMappingContext() const;

	UFUNCTION(BlueprintCallable, Category = "Input")
	UInputMappingContext* GetChordedActionInputMappingContext() const;

	FRTSModifierHotkey GetChordedHotkeyForAction(const FName& ActionName) const;
	FText GetChordedHotkeyDisplayTextForAction(const FName& ActionName) const;

	/**
	 * @brief Updates a chorded action while preserving its IMC row so unbound actions stay editable.
	 * @param ActionToRebind Chorded action whose modifier/key pair should change.
	 * @param NewHotkey New modifier/key pair to apply to the chorded mapping.
	 * @return True when the mapping and trigger were updated.
	 */
	bool ChangeChordedKeyBinding(UInputAction* ActionToRebind, const FRTSModifierHotkey& NewHotkey);

	void UnbindChordedKeyBinding(UInputAction* ActionToUnbind);

	/**
	 * @brief Updates a single action binding so UI-driven remaps can take effect immediately.
	 * @param ActionToRebind Action whose key mapping should change.
	 * @param OldKey The key currently mapped to the action.
	 * @param NewKey The newly selected key to apply.
	 */
	void ChangeKeyBinding(UInputAction* ActionToRebind, const FKey OldKey, const FKey NewKey);
	/**
	 * @brief Removes a single action binding so the key can be reused elsewhere.
	 * @param ActionToUnbind Action whose key mapping should be removed.
	 * @param BoundKey The key currently mapped to the action.
	 */
	void UnbindKeyBinding(UInputAction* ActionToUnbind, const FKey BoundKey);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Input")
	void OnNomadicExpansionShortCut();
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Input")
	void OnBxpShortCut(int32 BxpIndex);
	/** Fires the global ability in this zero-based sidebar slot as if its button was clicked. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Input")
	void OnGlobalAbilityShortCut(int32 GlobalAbilitySlotIndex);

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	UPlayerPortraitManager* GetPlayerPortraitManager() const;

	/** @return whether the menu was successfully hidden/Shown and the camera movement disabled/enabled successfully.
	 * @note Suppresses all voicelines except the play custom announcer voice lines.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	bool OnCinematicTakeOver(const bool bStartCinematic);
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	inline bool GetIsGameOnPause() const { return M_PauseGameState.bM_IsGamePaused; };
	inline bool GetIsMainMenuController() const { return bM_IsMainMenuController; }
	// Only takes effect before PostInitializeComponents; the main menu game mode calls it on its deferred spawn.
	inline void SetIsMainMenuController(const bool bIsMainMenuController) { bM_IsMainMenuController = bIsMainMenuController; }

	// Tick
	virtual void Tick(float DeltaTime) override;
	// inputs
	virtual void SetupInputComponent() override;
	virtual void PostProcessInput(float DeltaTime, bool bGamePaused) override;
	virtual void BuildInputStack(TArray<UInputComponent*>& InputStack) override;

	void DisplayErrorMessage(const EPlayerError Error);

	/** @brief Shows a text of the caller in the same place as the fixed error messages. */
	void DisplayErrorText(const FText& ErrorMessage) { DisplayErrorMessageCpp(ErrorMessage); }
	bool GetHasPlayerProfileLoaded() const { return M_PlayerProfileLoadingStatus.bHasLoadedPlayerProfile; }

	/**
	 * @brief Play a voice line of a unit potentially different from the main selected unit.
	 * @param Unit The unit to get the voice lines from.
	 * @param VoiceLine The type of voice line to play.
	 * @param bForcePlay Stop the current voice line and force play this one.
	 * @param bQueueIfNotPlayed If not able to play the voice line, queue it.
	 */
	void PlayVoiceLine(const AActor* Unit, const ERTSVoiceLine VoiceLine, const bool bForcePlay = false,
	                    const bool bQueueIfNotPlayed = false) const;

	/** @return How long the announcer vl takes (if valid)*/
	float PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType VoiceLineType, bool bQueueIfNotPlayed = false,
	                             bool bInterruptRegularVoiceLines = false) const;

	/**
	 * @brief Route custom announcer assets through the central player audio controller.
	 * @param CustomVoiceLineSound The sound asset that should play as an announcer line.
	 * @param bQueueIfNotPlayed Queue the line if a higher-priority custom announcer line is already playing.
	 */
	void PlayCustomAnnouncerVoiceLine(USoundBase* CustomVoiceLineSound, bool bQueueIfNotPlayed) const;

	// Suppresses all voice lines except the PlayCustomAnnouncer voicelines.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Audio")
	void SetSuppressRegularVoiceLines(const bool bSuppress);


	/**
	 * @brief Play a 3D (spatial) voice-line at a world location.
	 * @param PrimarySelectedUnit  The unit whose voice-line category to use.
	 * @param VoiceLineType        Which event (Select, Attack, etc.).
	 * @param Location             World location to play the sound at.
	 * @param bIgnorePlayerCooldown
	 * @return The audio component if the voice line could be played.
	 */
	UAudioComponent* PlaySpatialVoiceLine(
		const AActor* PrimarySelectedUnit,
		ERTSVoiceLine VoiceLineType,
		const FVector& Location, bool bIgnorePlayerCooldown) const;


	// Called for custom missions to init the player profile.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void MissionOnHqSpawned(const FUnitCost BonusPerResource);

	/**
	 * @brief Makes this nomadic the player HQ: the HQ truck then converts without a build radius and harvesters
	 * use its drop-off. Grants no resources; MissionOnHqSpawned still does that.
	 * @param PlayerHQ The player's HQ, in truck or building mode.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Mission")
	void RegisterPlayerHQ(ANomadicVehicle* PlayerHQ);

	/**
	 * @brief Spawns a batch of reinforcement units and directs them to a projected formation point.
	 * @param WaveElements Options and spawn locations for each unit in the batch.
	 * @param ProjectionExtentScale Scale used to project the formation location to navigable space.
	 * @param CenterFormationLocation Center location for the formation movement orders.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Reinforcements")
	void SpawnReinforcementAttackWave(
		const TArray<FAttackWaveElement>& WaveElements,
		const float ProjectionExtentScale,
		const FVector& CenterFormationLocation);

	/**
	 * @brief Called by CPPGameState when the UpdateComponent is loaded.
	 * Inits the start resources in the player resource manager.
	 * @param RTSGameSettings The game update component.
	 */
	void OnRTSGameSettingsLoaded(URTSGameSettingsHandler* RTSGameSettings);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Resources")
	inline UPlayerResourceManager* GetPlayerResourceManager() const { return M_PlayerResourceManager; }

	inline UPlayerTechManager* GetPlayerTechManager() const { return M_PlayerTechManager; }
	inline UPlayerUnitVariantManager* GetPlayerUnitVariantManager() const { return M_PlayerUnitVariantManager; }
	inline UPlayerBuildRadiusManager* GetPlayerBuildRadiusManager() const { return M_PlayerBuildRadiusManager; }
	inline ANomadicVehicle* GetPlayerHq() const { return M_PlayerHQ; }
	inline ACameraPawn* GetCameraPawn() const { return CameraRef; }
	inline AFowManager* GetFowManager() const { return M_FowManager; }
	// Used to set the reference to the Start location choosing UI.
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	inline UPlayerStartLocationManager* GetPlayerStartLocationManager() const { return M_PlayerStartLocationManager; }


	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	inline UPlayerAudioController* GetPlayerAudioController() const { return M_PlayerAudioController; }

	inline UPlayerControlGroupManager* GetPlayerControlGroupManager() const { return M_PlayerControlGroupManager; }
	UPlayerQuickSelectComponent* GetPlayerQuickSelectComponent() const { return M_PlayerQuickSelectComponent; }

	inline bool GetIsShiftPressed() const { return bIsHoldingShift; }

	/**
	 * @brief A right click on the minimap: like a right click on open ground at that spot (move, or move the rally
	 * point of a selected trainer; Shift queues). Ends the cursor modes a world right click ends instead.
	 * @param GroundLocation Ground under the clicked minimap spot.
	 */
	void IssueMiniMapMoveOrder(const FVector& GroundLocation);

	/** The minimap's sell button: ends the other cursor modes (abilities, placement) and switches the sell mode. */
	void ToggleSellMode();
	inline USellModeComponent* GetSellModeComponent() const { return M_SellModeComponent; }
	bool GetIsSellModeActive() const;
	inline bool GetIsControlPressed() const { return bIsHoldingControl; }

	ALandscapedeformManager* GetLandscapeDeformManager();

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	UPlayerCameraController* GetValidPlayerCameraController();

	// Propagates to the camera controller; can enable / disable the edge scrolling and other camera movement.
	void SetCameraMovementDisabled(const bool bDisable) const;

	/*--------------------------------- OBJECT REFS ---------------------------------*/

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ReferenceCasts")
	ACameraPawn* CameraRef;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ReferenceCasts")
	USpringArmComponent* SpringarmRef;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ReferenceCasts")
	ACPPConstructionPreview* CPPConstructionPreviewRef;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ReferenceCasts")
	ACPPHUD* HUDRef;

	UPROPERTY(BlueprintReadWrite, Category = "ReferenceCasts")
	ACPPGameState* CPPGameStateRef;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	FTransform EmptyTransfrom;

	// used to determine the speed by which a construction's placement ghost can be turned
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float ConstructionRotationRate;

	inline ARTSNavigator* GetRTSNavigator() const { return M_RTSNavigator; }

	inline ARTSAsyncSpawner* GetRTSAsyncSpawner() const { return M_RTSAsyncSpawner; }

	TMap<ETechnology, TSoftClassPtr<UTechnologyEffect>> GetTechnologyEffectsMap() const
	{
		return M_TechnologyEffectsMap;
	}

	/*--------------------------------- Building ---------------------------------*/

	/**
	 * Calculates the cursor world position snapping on landscape.
	 * @param SightDistance Max distance to trace for landscape. Default set DeveloperSettings::UIUX::SightDistanceMouse
	 * @param bOutIsValidCalculation Whether the calculation was valid.
	 * @return The cursor world position.
	 */
	UFUNCTION(BlueprintCallable)
	FVector GetCursorWorldPosition(const float SightDistance, bool& bOutIsValidCalculation) const;

	/**
	 * @brief Inits the bxp entry on the owner and updates the ui. Instantly places the bxp on its socket
	 * or origin position depending on the type of instant spawn.
	 * @param SpawnedBxp The buidling expansion spawned.
	 * @param BxpOwner The owner of the building expansion, which will be updated with the new bxp. 
	 * @param BxpConstructionRulesAndType The rules for constructing this bxp.
	 * @param ExpansionSlotIndex The index of the item in the owner's expansion array this bxp belongs to.
	 * @return Whether the bxp entry could be constructed and placed instantly.
	 *
	 * @note This function is public as it is also used for batch bxp placement of instantly placed expansions upon
	 * converting trucks back to buildings.
	 * @note See IBuildingExpansionOwner::CreateAttachedPackedBxp for more details.
	 */
	bool OnBxpSpawnedAsync_InstantPlacement(
		ABuildingExpansion* SpawnedBxp,
		const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
		const FBxpOptionData& BxpConstructionRulesAndType,
		const int ExpansionSlotIndex) const;


	/*--------------------------------- Game UI ---------------------------------*/

	inline bool GetIsPlayerInTechTree() const { return bM_IsInTechTree; }
	void SetIsPlayerInTechTree(const bool bIsInTechTree);
	void SetIsPlayerInArchive(const bool bIsInArchive);
	// The full map view does not pause the game; it only blocks the free camera and hover tooltips.
	void SetIsPlayerInFullMapView(const bool bIsInFullMapView);

	UMainGameUI* GetMainMenuUI() const { return M_MainGameUI; }
	void ApplyHoverRangeIndicatorSettingChanged(bool bNewCheckUnitRangeOnHover);

	// Keeps track of callbacks that need to be invoked when the main menu is loaded.
	// In case the menu is already loaded, the callback is invoked immediately.
	// use CallBackOnMenuReady.
	UPROPERTY()
	FMainMenuUICallbacks OnMainMenuCallbacks;

	/**
	 * Cancels the building construction on the requesting actor if it is of the NomadicVehicle Type.
	 * @param RequestingActor The actor that requested the building to be cancelled.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="MainGameUI")
	void CancelBuilding(AActor* RequestingActor);

	/**
	 * Constructs the building on the requesting actor if it is of the NomadicVehicle Type.
	 * @param RequestingActor The actor that requested the building to be constructed.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="MainGameUI")
	void ConstructBuilding(AActor* RequestingActor);

	/**
	 * @brief Stops the active nomadic placement preview when its source vehicle is gone.
	 * @param DestroyedNomadicVehicle The vehicle that can no longer own the active preview.
	 */
	void StopNomadicPreviewPlacementForDestroyedVehicle(const ANomadicVehicle* DestroyedNomadicVehicle);

	/**
	 * @brief Instructs the actor to convert to vehicle if it is a nomadic vehicle.
	 * @param RequestingActor The vehicle that requested the conversion.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="MainGameUI")
	void ConvertBackToVehicle(AActor* RequestingActor);

	/**
	 * @brief Instructs the actor to stop the conversion to vehicle.
	 * @param RequestingActor the vehicle that wants to stop converting.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="MainGameUI")
	void CancelVehicleConversion(AActor* RequestingActor);

	/**
	 * @brief Called when a truck finished converting to either a building or a vehicle.
	 * @param ConvertedTruck the truck that was converted.
	 * @param bConvertedToBuilding Whether the truck was converted to a building or not.
	 * @post the main game UI is updated accordingly.
	 */
	void TruckConverted(
		ANomadicVehicle* ConvertedTruck,
		const bool bConvertedToBuilding) const;


	/**
	 * @brief Used for placing Building Expansions with preview.
	 * @note There are two typesCan either be:
	 * @note 1) Completely new in which case we always start a preview so the use can select a location.
	 * @note 2) Unpacked BXP of free placement form which always needs a user picked location.
	 * @note Is called from MainGameUI after the user clicks on a building expansion option
	 */
	void ExpandBuildingWithBxpAndStartPreview(
		const FBxpOptionData& BuildingExpansionTypeData,
		TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
		const int ExpansionSlotIndex,
		const bool bIsUnpacked_Preview_Expansion);

	/**
	 * Called when clicking a building expansion item that is either searching for a placement location for a new
	 * bxp or searching to place a packed bxp.
	 * @param BuildingExpansionOwner 
	 * @param bIsPackedExpansion
	 * @param BxpType 
	 */
	void OnClickedCancelBxpPlacement(
		const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner,
		const bool bIsPackedExpansion,
		const EBuildingExpansionType BxpType);


	void RebuildPackedExpansion(
		const FBxpOptionData& BuildingExpansionTypeData,
		const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner,
		const int ExpansionSlotIndex);

	/**
	 * @brief Starts the placement preview of a field defense the player picked in a trainer's training menu; the
	 * placement click queues it at that trainer, which builds it at the spot once it is its turn.
	 * @param Trainer The trainer whose queue builds the defense.
	 * @param TrainingItem Costs, training time and widget index of the option.
	 * @param RequirementTemplate The requirement of the option; may be null.
	 * @note Not to be confused with the field construction ability of squads (StartFieldConstructionPreview).
	 */
	void StartFieldDefensePlacement(
		UTrainerComponent* Trainer,
		const FTrainingQueueItem& TrainingItem,
		URTSRequirement* RequirementTemplate);

	/** @brief Ends the field defense preview when it plans for this trainer, e.g. because the trainer died. */
	void StopFieldDefensePlacementForTrainer(const UTrainerComponent* Trainer);

	/**
	 * @brief Starts laying out a field trench picked in the HQ's training menu: a click sets its start, the trench
	 * follows the mouse and a second click ends it. The trench is dug piece by piece afterwards and pays for each
	 * piece when its digging starts, so the trainer's queue is not used.
	 * @param Trainer The HQ the trench was picked from.
	 * @param CostPerPiece What one piece of trench costs.
	 */
	void StartFieldTrenchPlacement(UTrainerComponent* Trainer, const TMap<ERTSResourceType, int32>& CostPerPiece);

	/** @brief Ends laying out a field trench; a trench that was not confirmed yet is removed. */
	void StopFieldTrenchPlacement();

	/**
	 * @brief Starts laying out a barbed wire line picked in the HQ's training menu: a click sets its start (snapped to
	 * an open end of the player's wire), the line follows the mouse and a second click ends it. The line strings its
	 * pieces afterwards and pays for each when stringing starts, so the trainer's queue is not used.
	 * The HQ's hedgehog row is laid out the same way, with LineKind Hedgehogs.
	 * @param Trainer The HQ the wire was picked from.
	 * @param CostPerPiece What one piece of wire (or one hedgehog) costs.
	 * @param LineKind Barbed wire or a row of hedgehogs.
	 */
	void StartBarbedWirePlacement(UTrainerComponent* Trainer, const TMap<ERTSResourceType, int32>& CostPerPiece,
	                              EBarrierLineKind LineKind);
	void StartBarbedWirePlacement(UTrainerComponent* Trainer, const TMap<ERTSResourceType, int32>& CostPerPiece);

	/** @brief Ends laying out a barbed wire line; a line that was not confirmed yet is removed. */
	void StopBarbedWirePlacement();

	/** @brief Places a plate, a building or track of the player's Shield rail base; does nothing without such a base. */
	void StartShieldRailPlacement(
		UTrainerComponent* Trainer, const EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs);
	void StopShieldRailPlacement();
	UShieldRailPlacementComponent* GetShieldRailPlacement() const { return M_ShieldRailPlacement; }
	/** @return Whether clicks and the placement panel belong to something that is being placed. */
	bool GetIsPlacingSomething() const { return GetIsPreviewBuildingActive(); }

	/**
	 * @brief Starts setting a trench position picked in the HQ's training menu: its ghost snaps onto the pieces of
	 * the player's trenches and a click sets it onto the piece under the cursor, paid at once.
	 * @param Trainer The HQ the position was picked from.
	 * @param Type A trench position type, see Global_GetIsTrenchModificationBxpType.
	 * @param Cost What the position costs.
	 */
	void StartTrenchModificationPlacement(
		UTrainerComponent* Trainer,
		EBuildingExpansionType Type,
		const TMap<ERTSResourceType, int32>& Cost);

	/** @brief Ends setting a trench position; the ghost is removed, a position that was set is kept. */
	void StopTrenchModificationPlacement();

#if RTS_WITH_MAP_TESTS
	/** @brief Map tests: whether the BXP of a clicked build option has loaded and waits for its placement click. */
	bool MapTest_GetIsBxpWaitingForPlacement() const;

	/**
	 * @brief Map tests: the player's placement click for the loaded BXP; starts its construction, which pays per second.
	 * @param InClickedLocation Where the player clicks; snapped like a real click.
	 * @return False when nothing waits for placement or the player cannot pay.
	 */
	bool MapTest_PlaceLoadedBxpAtLocation(FVector& InClickedLocation);

	/** @brief Map tests: whether the player is placing a field defense. */
	bool MapTest_GetIsFieldDefensePreviewActive() const;

	/**
	 * @brief Map tests: the placement click of the active field defense with this spot standing in for the cursor.
	 * @param Location Ground location of the click.
	 * @param OutInclineDegrees The incline the preview measured over the footprint.
	 * @param bHoldShift Keep planning the same defense until the queue limit is reached.
	 * @return Whether the spot was accepted; the trainer's queue tells whether the defense was queued.
	 */
	bool MapTest_PlaceFieldDefenseAt(const FVector& Location, float& OutInclineDegrees, bool bHoldShift = false);

	/**
	 * @brief Map tests: a placement click at the spot and, when a rotatable preview took it as its spot, the
	 * confirming click a player sends without moving the mouse.
	 * @param ClickedLocation Ground location of both clicks.
	 * @return Whether the placement was made.
	 */
	bool MapTest_ClickPlacementAndConfirm(FVector& ClickedLocation);

	UFieldTrenchPlacementComponent* MapTest_GetFieldTrenchPlacement() const { return M_FieldTrenchPlacement; }

	/**
	 * @brief Map tests: a primary click while a field trench is laid out, as the player's click would be handled.
	 * @return Whether laying out the trench is over.
	 */
	bool MapTest_ClickFieldTrenchAt(const FVector& Location);

	UBarbedWirePlacementComponent* MapTest_GetBarbedWirePlacement() const { return M_BarbedWirePlacement; }

	/**
	 * @brief Map tests: a primary click while a barbed wire line is laid out, as the player's click would be handled.
	 * @return Whether laying out the line is over.
	 */
	bool MapTest_ClickBarbedWireAt(const FVector& Location);

	UTrenchModificationPlacementComponent* MapTest_GetTrenchModificationPlacement() const
	{
		return M_TrenchModificationPlacement;
	}

	/**
	 * @brief Map tests: a primary click while a trench position is set, as the player's click would be handled.
	 * @return Whether setting the position is over.
	 */
	bool MapTest_ClickTrenchModificationAt(const FVector& Location);

	/** @brief Map tests: whether the HUD is drawing a selection marquee. */
	bool MapTest_GetIsMarqueeSelecting() const;

	/** @brief Map tests: how long the primary button is held before the Blueprint starts a marquee. */
	float MapTest_GetTimeHoldLeftMarquee() const { return TimeHoldLeftMarquee; }

	/**
	 * @brief Map tests: the player converts a nomadic truck: selects it, presses the convert button on its command
	 * card and clicks the preview at this spot, which stands in for the cursor.
	 * @param NomadicTruck A player nomadic in truck mode.
	 * @param Location Ground location of the placement click.
	 * @param bOutNeededBuildRadius Whether the preview demanded a build radius (false for the player HQ).
	 * @return 1 ordered, 2 not a truck, 3 no nomadic preview started, 4 the spot was rejected (slope, overlap or
	 * radius), 5 the click was not taken, 0 invalid input.
	 */
	int32 MapTest_ConvertNomadicAt(ANomadicVehicle* NomadicTruck, const FVector& Location, bool& bOutNeededBuildRadius);
#endif

#if RTS_WITH_SHIPPING_MAP_TESTS
	void ShippingTest_ResumeStartGameFlow();
	bool ShippingTest_GetIsBxpPlacementPreviewActive() const;
	bool ShippingTest_PlaceLoadedBxpAtLocation(FVector& InClickedLocation);
#endif

	/** @brief function called by the Async spawner when the building expansion is spawned.
	 * @param SpawnedBxp: The spawned building expansion.
	 * @param BxpOwner: The owner of the building expansion.
	 * @param BxpConstructionRulesAndType: The type of building expansion.
	 * @param ExpansionSlotIndex: The index in the array of expansions to add the expansion to.
	 * @param BxpLoadingType: Whether the expansion is unpacked or build for the first time.
	 */
	void OnBxpSpawnedAsync(
		ABuildingExpansion* SpawnedBxp,
		TScriptInterface<IBuildingExpansionOwner> BxpOwner,
		const FBxpOptionData& BxpConstructionRulesAndType,
		const int ExpansionSlotIndex,
		const EAsyncBxpLoadingType BxpLoadingType);

	/** @brief Is Game UI extended? e.g. with building menu */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	bool IsExtendingGameUI;

	// Checks if there are enough resources to build (true)
	UFUNCTION(BlueprintPure, Category = "Building Construction")
	bool CheckResourcesForConstruction();

	/**
	 * @brief Uses the units obtained in the selection rectangle to either add new units to the selection or do a full
	 * reset on the selection if @fullSelectionReset = true.
	 *
	 * If a Selected unit's SquadController was not yet
	 * added the controller will be added and all other Ums that are of the same squad and not selected are selected
	 * as well.
	 * @pre: The provided arrays contain units that can be selected.
	 * @param MarqueeSquadUnits: The UMs obtained from the selection rectangle.
	 * @param MarqueeSelectableActors: The SelectableActorObjectMasters that are obtained from the selection rectangle.
	 */
	void SelectUnitsFromMarquee(const TArray<ASquadUnit*>& MarqueeSquadUnits,
	                            const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
	                            const TArray<ASelectablePawnMaster*>& tarqueeSelectablePawns);

	/**
	 * @brief Empties all selection arrays and sets status to deselected for those actors that were selected.
	 * @note: FOR SelectedUnitMasters:
	 * @note sets all units to Deselected
	 * @note: FOR SquadControllers:
	 * @note clears TSquadControllers array
	 * @note: FOR SelectedActorMasters:
	 * @note todo deselect actors
	 */
	void ResetSelectionArrays();

	/** @brief How many seconds passed since last frame */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float DeltaSeconds;

	void ActivateActionButton(const int32 ActionButtonAbilityIndex);

	/** @brief all SquadControllers of which the player currently has direct control. */
	UPROPERTY(BlueprintReadOnly)
	TArray<ASquadController*> TSelectedSquadControllers;

	/** @brief All SelectableActors that the player currently controls. */
	UPROPERTY(BlueprintReadOnly)
	TArray<ASelectableActorObjectsMaster*> TSelectedActorsMasters;

	/** @brief: all PawnMasters that the player currently controls. */
	UPROPERTY(BlueprintReadOnly)
	TArray<ASelectablePawnMaster*> TSelectedPawnMasters;


	void CancelBuildingExpansionPreview(
		TScriptInterface<IBuildingExpansionOwner> BxpOwner,
		const bool bIsPackedBxp);

	/**
	 * @brief Stops the building expansion's construction animation and destroys it.
	 * @param BxpOwner The owner of the building expansion, which will destroy it.
	 * @param BuildingExpansion The building expansion to destroy.
	 * @param bDestroyPackedBxp Whether the building expansion is packed up or not.
	 * @note if the bxp is packed we set the status back to packed and make sure to save the type of expansion.
	 */
	void CancelBuildingExpansionConstruction(TScriptInterface<IBuildingExpansionOwner> BxpOwner,
	                                         ABuildingExpansion* BuildingExpansion,
	                                         const bool bDestroyPackedBxp) const;

	/**
	 * @brief Moves the camera position to the actor to focus.
	 * @param ActorToFocus The actor to move the camera to.
	 */
	void FocusCameraOnActor(const AActor* ActorToFocus) const;
	/**
	 * @brief Moves the camera to the specified location and sets the zoom level to base.
	 * @param LocationToFocus Location to move camera to.
	 */
	void FocusCameraOnLocation(const FVector& LocationToFocus) const;

	/**
	 * @brief Public callable from squads of which all units died.
	 * @param SquadControllerToRemove The squad controller to remove from the selection.
	 * @post If this squad type is not longer represented in the selection, the ActionUIHierarchy is rebuilt.
	 * @post If this squad was primary selected then we refresh the game UI.
	 */
	void RemoveSquadFromSelectionAndUpdateUI(ASquadController* SquadControllerToRemove);
	void ReplaceSelectedSquadControllerAndUpdateUI(ASquadController* OldSquad, ASquadController* NewSquad);

	void RemoveActorFromSelectionAndUpdateUI(ASelectableActorObjectsMaster* ActorToRemove);
	void RemovePawnFromSelectionAndUpdateUI(ASelectablePawnMaster* PawnToRemove);

	// --------------------------- Selection UI interface
	/**
	 * @brief Lets UI buttons such as the training quick navigation select a unit as if the player clicked
	 * it in the world without modifier keys: the selection is replaced by this unit and the game UI rebuilds.
	 * @param UnitToSelect A selectable unit owned by the player; anything else leaves the selection as it is.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Selection")
	void SelectSingleUnitFromUI(AActor* UnitToSelect);

	/**
	 * @brief Lets the control group bar act like the group's hotkey: a click selects the group, shift adds it to the
	 * selection and control assigns the current selection to it (the held modifier keys decide).
	 * @param GroupIndex Control group index (0 = key 1).
	 */
	void UseControlGroupFromUI(const int32 GroupIndex);

	/** Keep only units of UnitID.UnitType across all selection arrays. If the selection already contains only that type, UI remains unchanged. */
	void OnlySelectUnitsOfType(const FTrainingOption& UnitID);

	/** Remove exactly one selected unit at SelectionArrayIndex if its training option matches UnitID. Reports an error on type/index mismatch. */
	void RemoveUnitAtIndex(const FTrainingOption& UnitID, int32 SelectionArrayIndex);

	/** Cycle the Game UI hierarchy so that the primary selected type equals UnitID.UnitType (if present). Returns true on success. */
	bool TryAdvancePrimaryToUnitType(const FTrainingOption& UnitID, const int32 SelectionArrayIndex);

	/**
    * @brief Select all units of the same training option (type + subtype) as the given actor that are currently visible on screen.
    *
    * @param BasisActor Any selectable actor (squad unit, selectable pawn, or selectable actor). Its RTS training option
    *        determines which units to consider.
    *
    * @note Behavior by modifier keys:
    * @note - Shift held: add only the on-screen units of that type that aren't already selected.
    * @note - Shift held (and ALL on-screen matches are already selected): remove those on-screen matches from the selection.
    * @note - Control held: clear current selection first, then select those on-screen matches.
    * @note - No modifier: clear current selection first, then select those on-screen matches.
    *
    * @post Ends by calling UpdateUIForSelectionAction with the proper action (hierarchy rebuild vs. selection-only).
	 */
	void SelectOnScreenUnitsOfSameTypeAs(AActor* BasisActor);

	/**
	 * @brief Resolves a selected unit from UI state and selects same-type units currently visible on screen.
	 * @param UnitID Training option shown on the clicked selection tile.
	 * @param SelectionArrayIndex Index inside the backing selection array for that tile.
	 */
	void SelectOnScreenUnitsOfType(const FTrainingOption& UnitID, int32 SelectionArrayIndex);

	void SetCameraMovementSpeedMultiplier(const float NewMultiplier);
	void SetCameraPanSpeedMultiplier(const float NewMultiplier);

	inline AGameUIController* GetGameUIController() const { return M_GameUIController; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostInitializeComponents() override;
	void PostInitializeComponents_SetupPlayer();
	void SetupSeatInput();
	friend struct FRTSOwnerView;
	virtual void BeginDestroy() override;
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "EscapeMenu")
	void OnHitEscape();
	
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupGlobalAbilityManager(UMainGameUI* MainMenuWidget, float AircraftHeightStart, FVector PlayerStartLocation);

	// Keeps  track of an array of landscape deform components to write radii to a render target.
	UPROPERTY()
	ALandscapedeformManager* M_LdfManager;

	UPROPERTY()
	TObjectPtr<UPlayerStartGameControl> PlayerStartGameControlComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AimAbility")
	TSubclassOf<APlayerAimAbility> M_PlayerAimAbilityClass;


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "ControlGroups")
	void UseControlGroup(const int32 GroupIndex);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "ControlGroups")
	void MoveCameraToControlGroup(const int32 GroupIndex);



	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Activate action UI button")
	void OnActionButtonShortCut(const int32 Index);

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	UPlayerCommandTypeDecoder* GetCommandTypeDecoder()
	{
		if (GetIsValidCommandTypeDecoder()) { return M_CommandTypeDecoder; }
		return nullptr;
	};

	// Set in Blueprint upon keyboard action.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Camera")
	void SetModifierCameraMovementSpeed(const float NewSpeed);


	/** @return The camera pan speed from the developer settings
	 * @note used in blueprint for pan camera logic.*/
	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category = "Camera")
	float GetCameraPanSpeed();

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable, Category = "Camera")
	float GetCameraPitchLimit();

	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "MainUI")
	void DisplayErrorMessageCpp(const FText& ErrorMessage);

	// Determines how long the left mouse button should be held to trigger a marquee selection.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly, Category = "Settings")
	float TimeHoldLeftMarquee;

	UFUNCTION()
	void ClickedStartGameButton();

	/**
	 * @brief Setsup the references.
	 * @param NewMainGameUI Ref to main game UI.
	 * @param NewRTSAsyncSpawner Ref to async spawner.
	 * @param SpawnCenter
	 * @param Technologies
	 * @param HoverWidgetClass
	 * @param bDoNotLoadPlayerProfileUnits Can be set on the player spawn actor; disables loading profile units IF not using
	 * a procedural generated map.
	 * @param StartDirection
	 */
	UFUNCTION(BlueprintCallable, Category = "ReferenceCasts", NotBlueprintable)
	void InitPlayerController(UMainGameUI* NewMainGameUI,
	                          ARTSAsyncSpawner* NewRTSAsyncSpawner, const FVector& SpawnCenter,
	                          TMap<ETechnology, TSoftClassPtr<UTechnologyEffect>>
	                          Technologies, TSubclassOf<UW_HoveringActor> HoverWidgetClass,
	                          const bool bDoNotLoadPlayerProfileUnits, const EMiniMapStartDirection StartDirection);


	/** @brief called on start of secondary button click*/
	UFUNCTION(BlueprintCallable)
	void SecondaryClickStart();

	/** @brief called on end secondary button click*/
	UFUNCTION(BlueprintCallable)
	void SecondaryClick();

	/** @brief called on single Primary click */
	UFUNCTION(BlueprintCallable)
	void PrimaryClick();

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	FPlayerRotationArrowSettings PlayerRotationArrow;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	FPlayerFormationPositionEffects PlayerFormationEffects;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "EscapeMenu")
	FPlayerEscapeMenuSettings PlayerEscapeMenuSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cinematics")
	TSubclassOf<UW_HoldToSkip> M_HoldToSkipWidgetClass = nullptr;

	// Optional restyled subclass of the cinematic overlay (subtitle strip + countdown); null = the C++ default look.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cinematics")
	TSubclassOf<UW_CinematicOverlay> M_CinematicOverlayWidgetClass = nullptr;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> M_DefaultInputMappingContext = nullptr;

	// Runtime-only context holding Escape -> IA_Escape; see SetupInput_AddEscapeKeyMapping.
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> M_EscapeKeyMappingContext = nullptr;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> M_ChordedActionInputMappingContext = nullptr;

	// The main menu controller only drives the menu UI: it skips the gameplay helpers (start-game pause, formations,
	// rotation arrow, aim ability, key bindings) whose data only the in-game controller Blueprint sets.
	// Set by ARTSMainMenuGameMode before the controller initializes.
	bool bM_IsMainMenuController = false;

	// Start Location of secondary click.
	FVector M_SecondaryStartMouseProjectedLocation;

	// The clicked actor when the secondary click started.
	TWeakObjectPtr<AActor> M_SecondaryStartClickedActor;

	bool GetSecondaryClickHitActorAndLocation(
		AActor*& OutClickedActor, FVector& OutHitLocation) const;

	/**
	 * @brief The cursor trace every click and the hover use. With the cursor over a health bar, the hit actor is the
	 * bar's unit (health bars are screen-space widgets, so the trace itself passes through them); the hit location
	 * stays the ground under the cursor. See FHealthBarCursorPick.
	 * @return Whether anything was hit.
	 */
	bool GetHitResultUnderCursorOrHealthBar(FHitResult& OutHit) const;

	void BeginPlay_SetupRotationArrow();
	void BeginPlay_SetupOutlineRules();
	void BeginPlay_InitEscapeMenuHelper();


	/**
	 * @brief When the player tabs through the action UI hierarchy.
	 * calls for Update ActionUI with the new UnitType.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void TabThroughActionUIHierarchy();

	/** @brief is the shift button held? */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	bool bIsHoldingShift;

	/** @brief is the control button held? */
	UPROPERTY(BlueprintReadWrite)
	bool bIsHoldingControl;

	/**
	 * @brief sets initial position of mouse to draw, using the HUD
	 * sets variable StartSelecting to true which initiates the HUD to fill selection-arrays with units
	 * that are inside the selection box.
	 * @note: the selection ends by releasing the left mouse button, on single LMB clicks @CPPMarqueeSelectionEnd
	 * does not execute its body because @CPPMarqueeSelectionStart is only called when the LMB is held long enough
	 */
	UFUNCTION(BlueprintCallable)
	void CPPMarqueeSelectionStart();

	/**
	 * @brief Stops Actor selection in HUD.
	 * Obtains all UMs and actors in the selection rectangle from HUD
	 * Passes on whether shift is held to determine if all currently selected units need to be deselected
	 * before the next selection arrays are build
	 * Then Unit selection is done using @ref SelectUnitsFromMarquee
	 * Rebuilds ActionUIHierarchy using @BuildActionUIHierarchy
	 * @post ActionUIHierarchy is rebuild using the newly selected Units
	 */
	UFUNCTION(BlueprintCallable)
	void CPPMarqueeSelectionEnd();

	// When the rotate left input is triggered.
	UFUNCTION(BlueprintCallable)
	void RotateLeft();

	// When the rotate right input is triggered.
	UFUNCTION(BlueprintCallable)
	void RotateRight();

private:
	// Whether the player is currently in the tech tree.
	UPROPERTY()
	bool bM_IsInTechTree;

	FRotationArrowArcSettings GetRotationArrowArcSettings();

	/**
	 * @brief Resolves the tank's longest-range turret weapon before deciding whether its orientation arc applies.
	 * @param TankMaster Sole selected tank whose mounted weapons are inspected.
	 * @param OutArcSettings Main turret weapon data found on the tank.
	 * @return True when the main turret weapon has a usable limited-yaw arc.
	 */
	bool TryGetTankRotationArrowArcSettings(
		const ATankMaster* TankMaster,
		FRotationArrowArcSettings& OutArcSettings) const;

	/**
	 * @brief Preserves the longest turret-weapon range so secondary limited-yaw weapons cannot supply the arc.
	 * @param Weapons Weapon states from one tank mount.
	 * @param InOutArcSettings Current longest-range turret weapon data.
	 */
	void TryUpdateRotationArrowMainWeaponSettingsFromWeapons(
		const TArray<UWeaponState*>& Weapons,
		FRotationArrowArcSettings& InOutArcSettings) const;

	// An actor with a simple mesh and various materials for EPlayerAimAbilityTypes.
	// use IsPlayerAimActive to determine if the ability is active.
	UPROPERTY()
	TObjectPtr<APlayerAimAbility> M_PlayerAimAbility;
	bool bM_HasInitializedPlayerAimAbility = false;
	[[nodiscard]] bool GetIsValidPlayerAimAbilityClass() const;
	[[nodiscard]] bool GetIsValidPlayerAimAbilityActor() const;
	void UpdateAimAbilityAtCursorProjection(const float DeltaTime, const FHitResult& CursorProjection) const;

	void DetermineShowAimAbilityAtCursorProjection(const EAbilityID AbilityJustActivated, const int32 AbilitySubtype);

	void BeginPlay_SetupPlayerAimAbility();

	/**
	 * @brief Picks the best constructor among current selections, skipping excluded GUIDs.
	 *        Preference is given to the actor with the lowest queued construction ability count.
	 * @param OutFieldConstructionComp Ability component found on the chosen actor (matching ConstructionType).
	 * @param ConstructionType Which constructiontype must be supported by the chosen actor.
	 * @return The chosen actor or nullptr if none qualifies.
	 */
	AActor* GetNewFieldConstructionCandidate(UFieldConstructionAbilityComponent*& OutFieldConstructionComp,
	                                         const EFieldConstructionType ConstructionType);

	/**
	 * @brief Finds field construction ability data and queue load for a candidate, used to balance shift orders.
	 * @param CandidateActor Candidate actor to inspect.
	 * @param ConstructionType Construction type we are queuing.
	 * @param OutFieldConstructionComp Ability component on the candidate that matches ConstructionType.
	 * @param OutQueuedConstructionCount How many queued commands of this construction type the candidate has.
	 * @return True if the candidate is valid and can accept the construction order.
	 */
	bool GetFieldConstructionCandidateData(AActor* CandidateActor, const EFieldConstructionType ConstructionType,
	                                       UFieldConstructionAbilityComponent*& OutFieldConstructionComp,
	                                       int32& OutQueuedConstructionCount) const;

	/**
	 * @brief Updates the current best constructor when the candidate is less busy for this construction type.
	 * @param CandidateActor Candidate actor to inspect.
	 * @param ConstructionType Construction type we are queuing.
	 * @param InOutBestCandidateActor Current best candidate actor to update.
	 * @param InOutBestCandidateAbilityComp Ability component on the best candidate.
	 * @param InOutBestQueuedConstructionCount Queue size of the current best candidate for this construction type.
	 */
	void TryUpdateBestFieldConstructionCandidate(AActor* CandidateActor, const EFieldConstructionType ConstructionType,
	                                             AActor*& InOutBestCandidateActor,
	                                             UFieldConstructionAbilityComponent*& InOutBestCandidateAbilityComp,
	                                             int32& InOutBestQueuedConstructionCount) const;

	UPROPERTY()
	FViewportScreenshotTask M_ViewportScreenshotTask;

	void HandleBxpPlacementVoiceLine(const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
	                                 const EBuildingExpansionType BxpType) const;

	// Whether the player is currently in the archive.
	UPROPERTY()
	bool bM_IsInArchive;

	////////////////////////////////////////////////////////////////////////////////////////////////////
	// ++++++++++++++++++++++++ Primary Click ++++++++++++++++++++++++++++++++
	////////////////////////////////////////////////////////////////////////////////////////////////////

	// Determines how the primary click should be handled.
	ERTSPrimaryClickContext M_PrimaryClickContext;

	void RegularPrimaryClick();

	UPROPERTY()
	TWeakObjectPtr<UGlobalAbility> M_ActiveGlobalAbility;

	// Clicked primary when secondary is held down; consumed so it cannot start a selection during a drag.
	void PrimaryClickWhileSecondaryActive();

	// The formation widget is active and consumes the click.
	void PrimaryClickFormationWidget();

	// If we did not open the formation widget while the secondary click was active we go back to regular primary clicks.
	void OnSecondaryClickFinished_CheckPrimaryClickContext();
	////////////////////////////////////////////////////////////////////////////////////////////////////
	// ++++++++++++++++++++++++ END Primary Click ++++++++++++++++++++++++++++++++
	////////////////////////////////////////////////////////////////////////////////////////////////////

	////////////////////////////////////////////////////////////////////////////////////////////////////
	// ++++++++++++++++++++++++ Selection Logic Add And Remove ++++++++++++++++++++++++++++++++
	////////////////////////////////////////////////////////////////////////////////////////////////////

	/** @brief DO NOT CALL only through UpdateUIForSelectionAction.
	 * Whenever a new type of unit is added or a type of unit is completely removed from the selection this needs
	 * to be called to change the primary selected actor type and update the action UI.
	 */
	void RebuildGameUIHierarchy();
	/**
	 * @brief Resets the selection arrays and ensures only valid marquee units get added afterwards.
	 * @post All the selection Units have their selection decals and logic updated.
	 */
	void Internal_MarqueeFullSelectionReset_UpdateArraysAndDecals(
		const TArray<ASquadUnit*>& MarqueeSquadUnits,
		const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
		const TArray<ASelectablePawnMaster*>& MarqueeSelectablePawns);

	/**
	 * @brief Shift Adds the valid marquee units to the selection.
	 * @post The new, RTSValid, Unique units are added and have their selection logic and selection decals updated.
	 */
	ESelectionChangeAction Internal_MarqueeAddValidUniqueUnitsToSelection_UpdateArraysAndDecals(
		const TArray<ASquadUnit*>& MarqueeSquadUnits,
		const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
		const TArray<ASelectablePawnMaster*>& MarqueeSelectablePawns);

	bool Internal_IsMarqueeOnlyAlreadySelectedUnits(
		const TArray<ASquadUnit*>& MarqueeSquadUnits,
		const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
		const TArray<ASelectablePawnMaster*>& MarqueeSelectablePawn) const;

	bool GetIsActorInSelection(const AActor* Actor) const;

	ESelectionChangeAction Internal_RemoveMarqueeFromSelection(
		const TArray<ASquadUnit*>& MarqueeSquadUnits,
		const TArray<ASelectableActorObjectsMaster*>& MarqueeSelectableActors,
		const TArray<ASelectablePawnMaster*>& MarqueeSelectablePawn);

	bool GetIsHarvesterTankPawn(ASelectablePawnMaster* SelectedPawn) const;
	bool GetIsMarqueePawnsOnlyHarvester(const TArray<ASelectablePawnMaster*>& MarqueeSelectedPawns) const;
	bool GetHasSelectedHarvesterTank() const;
	bool GetHasNonHarvesterSelection() const;
	bool RemoveSelectedHarvesterTanks();
	bool FilterMarqueeSelection_RemoveHarvesterTanksIfMixed(
		const TArray<ASelectablePawnMaster*>& NewMarqueeSelectedPawns);

	void UpdateUIForSelectionAction(const ESelectionChangeAction Action,
	                                AActor* AddSelectedActorToPlayVoiceLine);
	void PlayActorSelectionVoiceLine(const AActor* SelectedActor) const;

	// If the player clicks a turret or a weapon of a unit we want to actually click the unit itself.
	void ChangeClickedActorIfIsChildActor(AActor*& ClickedActor) const;
	bool TryHandleDoubleSelectionOfOnScreenAlliedUnits(AActor* ClickedActor);

	friend class ACPPHUD;
#if RTS_WITH_MAP_TESTS
	friend class URTSSelectionPlayCheckSubsystem;
#endif
	// Keep the panel target out of all three command arrays, including during UI callbacks.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_InspectionTarget;
	int32 M_InspectionOwner = INDEX_NONE;
	/** @brief Share the existing shift and harvester rules after checking command rights.
	 * @param SquadUnits Commandable soldiers.
	 * @param Actors Commandable structures.
	 * @param Pawns Commandable vehicles.
	 */
	void ApplyMarquee(const TArray<ASquadUnit*>& SquadUnits, const TArray<ASelectableActorObjectsMaster*>& Actors,
		const TArray<ASelectablePawnMaster*>& Pawns);
	bool TryInspectAlly(AActor* ClickedActor);
	void ClearInspection();
	void RefreshInspection();
	void ShowInspection(AActor* Target);

	bool GetIsClickedUnitSelectable(AActor* ClickedActor) const;
	bool IsAnyUnitSelected() const;


	/**
	/** @return How the selection is changed and what that means for updating the UI.
	 */
	ESelectionChangeAction ClickUnit_GetSelectionAction(AActor* NotNullActor);
	/**
	 * @return What type of selection was preformed.
	 * @post The squad unit is removed or added to the selection depending on shift or control.
	 * or the entire selection is reset for only adding this squad unit.
	 */
	ESelectionChangeAction Click_OnSquadUnit(ASquadUnit* SquadUnit);

	/**
	 * @return What type of selection was preformed.
	 * @post The selectable pawn is removed or added to the selection depending on shift or control.
	 * or the entire selection is reset for only adding this selectable pawn.
	 */
	ESelectionChangeAction Click_OnSelectablePawn(ASelectablePawnMaster* SelectablePawn);

	/**
	 * @return How the selection is changed and what that means for updating the UI.
	 * @post The selectable actor is removed or added to the selection depending on shift or control.
	 * or the entire selection is reset for only adding this selectable actor.
	 */
	ESelectionChangeAction Click_OnSelectableActor(ASelectableActorObjectsMaster* SelectableActor);

	/** @return How the selection is changed and what that means for updating the UI.
	 * @post If removed the squad units their selection logic and decals are updated.
	 */
	ESelectionChangeAction Internal_RemoveSquadUnitFromSelection_UpdateDecals(const ASquadUnit* SquadUnitToRemove);

	/** @return How the selection is changed and what that means for updating the UI.
	 * @post If removed the pawn's selection logic and decal is updated.
	 */
	ESelectionChangeAction Internal_RemovePawnFromSelection_UpdateDecals(ASelectablePawnMaster* SelectablePawnToRemove);

	/** @return How the selection is changed and what that means for updating the UI.
	 * @post If removed the Actor's selection logic and decal is updated.
	 */
	ESelectionChangeAction Internal_RemoveActorFromSelection_UpdateDecals(
		ASelectableActorObjectsMaster* SelectableActorToRemove);

	/**
	 * @brief Tries to add the given SquadUnit and its SquadController to the selection.
	 * @param SquadUnit: the unit that is added to selection
	 * @return How the selection is changed and what that means for updating the UI.
	 * @note Does not perform UI updates on its own, only updates the selection arrays.
	 */
	ESelectionChangeAction Internal_AddSquadFromUnitToSelection_UpdateDecals(const ASquadUnit* SquadUnit);

	/**
	 * @brief Tries to add the given SelectablePawn to the selection.
	 * @param SelectablePawn: the pawn that is added to selection
	 * @return How the selection is changed and what that means for updating the UI.
	 * @note Does not perform UI updates on its own, only updates the selection arrays.
	 */
	ESelectionChangeAction Internal_AddPawnToSelection_UpdateDecals(ASelectablePawnMaster* SelectablePawn);

	/**
	 * @brief Tries to add the given selectable actor to the selection.
	 * @param SelectableActor: the Actor that is added to selection
	 * @return How the selection is changed and what that means for updating the UI.
	 * @note Does not perform UI updates on its own, only updates the selection arrays.
	 */
	ESelectionChangeAction Internal_AddActorToSelection_UpdateDecals(ASelectableActorObjectsMaster* SelectableActor);

	////////////////////////////////////////////////////////////////////////////////////////////////////
	// ++++++++++++++++++++++++ END Selection Logic Add And Remove ++++++++++++++++++++++++++++++++
	////////////////////////////////////////////////////////////////////////////////////////////////////

	ALandscapedeformManager* GetLandscapeDeformManagerFromWorld() const;

	// Set on init, by blueprint map.
	UPROPERTY()
	TMap<ETechnology, TSoftClassPtr<UTechnologyEffect>> M_TechnologyEffectsMap;

	// Used to see if the mouse was moved significantly enough to trigger a marquee selection.
	FVector M_InitMousePosGameLeftClick;

	// Tracks the most recent allied actor click to detect a second click for same-type on-screen selection.
	FDoubleSelectionDetection M_DoubleSelectionDetection;

	/**
	 * @note: called after ActionButton related commands in main RC function, if there is no active ActionButton
	 * @brief: Determines if any units are selected, if so the ExecuteOrder functions are called
	 * @param ClickedActor: Actor target for commands
	 * @param ClickedLocation: Location target for commands
	 * @return The command given, or unset when no unit accepted it.
	 */
	TOptional<ECommandType> ExecuteCommandsForEachUnitSelected(AActor* ClickedActor, FVector& ClickedLocation);

	/**
	 * @brief With a training building primary selected, a move or a rally-capable target command moves its rally point.
	 * @param OutCommand Becomes MoveRallyPoint when the rally point is moved.
	 * @param OutRallyAction What trained units do at the target; None for a plain move.
	 */
	void CheckChangeCommandToMoveRallyPoint(ECommandType& OutCommand, ERallyPointAction& OutRallyAction) const;

	/** @return Whether squads or non-training pawns are selected; they act on a clicked target themselves. */
	bool GetIsSelectionWithUnitsBesideTrainers() const;

	/**
	 * @brief Propagates the command to the selected units.
	 * @param OutCommand The command type the unit needs to execute.\
	 * @param OutAbilityActivated The ability that the unit added to queue as a result of the issued command.
	 * @param OutAbilityActivated
	 * @param Target The target union containg the correctly casted clicked actor.
	 * @param ClickedLocation Where the player clicked.
	 * @param ClickedActor The raw clicked actor for VFX placements.
	 * @return How many commands were executed.
	 * @note The commandtype may change depending on what type of units are selected. e.g. if no units can pickup the
	 * clicked pickup item then we move them instead and need a move command visualisation.
	 */
	uint32 IssueCommandToSelectedUnits(
		ECommandType& OutCommand,
		EAbilityID& OutAbilityActivated,
		const FTargetUnion& Target,
		FVector& ClickedLocation, const AActor* ClickedActor);
	uint32 IssueOrderEnterCargo(AActor* CargoActor, EAbilityID& OutAbilityActivated);
	uint32 IssueOrderManTeamWeapon(AActor* TeamWeaponActor, EAbilityID& OutAbilityActivated,
	                              const FVector& ClickedLocation);
	uint32 IssueOrderTowActor(AActor* TowTargetActor, EAbilityID& OutAbilityActivated,
	                         const FVector& ClickedLocation, const ETowOrderType TowType);
	uint32 IssueOrderTowActor_ClickedTowVehicle(AActor* TowTargetActor, EAbilityID& OutAbilityActivated,
	                                           const FVector& ClickedLocation);

	AActor* FindSelectedActorWithFreeToTow(UTowedActorComponent*& OutTowedActorComp, UVehicleTowComponent* VehicleCompTowing);
	/**
	 * @brief Resolves tow runtime data from click context so team-weapon tow state stays controller-owned.
	 * @param TowTargetActor Clicked actor to evaluate for towability.
	 * @param TowType High-level tow case derived from decoder/click context.
	 * @param OutTowedActorComponent Towed component resolved from actor or owning team-weapon controller.
	 * @param OutTowSubtype Tow subtype to queue for command disambiguation.
	 * @return True when target can currently be towed.
	 */
	bool GetTowableTargetData(AActor* TowTargetActor, const ETowOrderType TowType,
	                        UTowedActorComponent*& OutTowedActorComponent,
	                        ETowedActorTarget& OutTowSubtype) const;
	uint32 IssueOrderTowActor_ClickedTowableActor(AActor* TowTargetActor, EAbilityID& OutAbilityActivated,
	                                             const FVector& ClickedLocation, const ETowOrderType TowType);

	/**
	 * @brief Checks if the provided allied actor can be repaired and if so attempts to repair with selected units
	 * if that fails the units will move to that actor instead.
	 * @return Will move the units to the allied unit if it cannot be repaired.
	 * @param AlliedActor Actor owned by player.
	 * @param OutIssuedAbility will be the repair ability if the unit can be repaired and movement otherwise.
	 * @param ClickedLocation Backup move to location if allied actor is not valid.
	 * @note Does not change the ECommandType as we clicked a unit and do not want a placement effect.
	 */
	/**
	 * @brief The secondary click's command, except that units which a clicked bay of a rail HQ serves go into that bay.
	 * On any other building it is just the ordinary command.
	 */
	uint32 IssueCommandWithBayOrders(ECommandType& OutCommand, EAbilityID& OutAbilityActivated,
	                                 const FTargetUnion& Target, FVector& ClickedLocation, AActor* ClickedActor);

	/**
	 * @brief The secondary click's command, except that selected harvesters with cargo the clicked drop-off building
	 * takes unload there (and wait for its bays) while the rest of the selection gets the normal command.
	 */
	uint32 IssueCommandWithDropOffReturns(ECommandType& OutCommand, EAbilityID& OutAbilityActivated,
	                                      const FTargetUnion& Target, FVector& ClickedLocation, AActor* ClickedActor);

	/**
	 * @brief Orders each selected harvester that has cargo the clicked drop-off takes to unload at that building.
	 * @param OutOrderedHarvesters The harvesters meant for the drop-off (kept out of the normal command).
	 * @return How many orders were queued.
	 */
	uint32 TryIssueOrderReturnCargoToDropOff(ECommandType CommandType, AActor* ClickedActor,
	                                         TArray<ASelectablePawnMaster*>& OutOrderedHarvesters);

	uint32 IssueOrderRepairAlly(AActor* AlliedActor, EAbilityID& OutIssuedAbility,
	                            FVector& ClickedLocation);

	uint32 IssueOrderAlliedAirfield(AActor* AlliedActor, EAbilityID& OutIssuedAbility,
	                                FVector& ClickedLocation);

	TArray<AAircraftMaster*> GetSelectedAircraft();

	uint32 IssueOrderHarvestResource(ACPPResourceMaster* Resource,
	                                 EAbilityID& OutIssuedAbility,
	                                 ECommandType& OutCommand, const FVector& ClickedLocation);
	uint32 IssueOrderPickUpItem(AItemsMaster* PickupItem,
	                            EAbilityID& OutIssuedAbility, ECommandType& OutCommand, const FVector& ClickedLocation);

	/**
	 * @brief Attempts to scavenge the clicked object, if no units can issue that order we move to the clicked location
	 * instead.
	 * @param ScavObject The scavengeable object to scavenge.
	 * @param OutIssuedAbility The ability issued to units.
	 * @param OutCommand The command type of the situation; determines the placement effect.
	 * @param ClickedLocation Backup movement location.
	 * @return How many commands were executed.
	 */
	uint32 IssueOrderScavengeItem(
		AScavengeableObject* ScavObject,
		EAbilityID& OutIssuedAbility, ECommandType& OutCommand, const FVector& ClickedLocation);

	/** @return 1 when a selected harvester with Harvester Scavenging took the object, else 0. */
	uint32 IssueOrderScavengeItem_Harvester(AScavengeableObject* ScavObject);

	void CreateVfxAndVoiceLineForIssuedCommand(
		const bool bResetAllPlacementEffects,
		const uint32 CommandsExecuted,
		const FVector& ClickedLocation,
		const ECommandType CommandTypeIssued,
		const EAbilityID AbilityActivated,
		const bool bForcePlayVoiceLine);


	/**
	 * @brief Sends the selection to the location in formation.
	 * @param MoveLocation Ground location of the order.
	 * @param bAttackMove True to have the units fight whatever they meet on the way.
	 * @return The amount of units that accepted the order.
	 */
	uint32 MoveUnitsToLocation(const FVector& ClickedLocation, const bool bAttackMove = false);
	uint32 IssueAttackMoveToSelectedUnits(EAbilityID& OutAbilityActivated, FVector& ClickedLocation);
	uint32 OrderUnitsToAttackActor(AActor* TargetActor);
	/** @brief Orders all selected squads (only squads) to capture the given capture actor. */
	uint32 OrderUnitsCaptureActor(AActor* CaptureTargetActor);
	/**
	 * @param RallyPointLocation The clicked location.
	 * @param RallyTarget The clicked actor when RallyAction is not None.
	 * @param RallyAction What trained units do at the target; None for a plain move.
	 */
	uint32 OrderUnitsToMoveRallyPoint(const FVector& RallyPointLocation, AActor* RallyTarget,
	                                  const ERallyPointAction RallyAction);
	uint32 OrderUnitsAttackGround(const FVector& GroundLocation);
	/**
	 * @brief Toggles the converters of the clicked button's conversion type on every selected unit that shows it;
	 * a deployed nomadic vehicle carries one such button per type for all its expansions' converters.
	 * @param ConversionAbility Enable or Disable Resource Conversion.
	 * @param ConversionType The clicked entry's CustomType (EResourceConversionAbilityType).
	 */
	void DirectActionButtonConversion(const EAbilityID ConversionAbility, const int32 ConversionType);

	/**
	 * @brief Rotates the selected units to the provided WorldRotation
	 * @param RotateToDirection The World rotation to align the units with.
	 * @return How many commands were exectued; how many untis added this rotation command to their queue.
	 */
	uint32 RotateUnitsToDirection(const FRotator& RotateToDirection);

	uint32 RotateUnitsToLocation(const FVector& RotateLocation);

	// Is set to true when an ActionButton is pressed that is not immediately executed
	// Then, on the next right click this ActionButton's ability (ActiveAbility) will be used to determine the command
	bool bM_IsActionButtonActive;

	// Set when a secondary press cancelled an armed action button or global ability; that click's release
	// then only ends the click instead of commanding the selection on whatever actor is under the cursor.
	bool bM_IsSecondaryReleaseConsumedByCancel = false;

	/** @return True if an armed action button was active and is now cancelled. */
	bool TryCancelActiveActionButton();

	// A cancel click swallows its release, which used to end these modes; end them on the press instead.
	void EndPlacementAndSellModesOnCancelClick();

	/**
	 * @brief: Ability Activated by ActionButton when the button is not immediately executed,
	 * if the ability were to be immediately executed @see ExecuteActionButton
	 * This ability enum is used to determine the action on the next right click
	 * \property (ActiveAbility) test?
	 */
	EAbilityID M_ActiveAbility;

	EGrenadeAbilityType M_ActiveGrenadeAbilityType;
	EAimAbilityType M_ActiveAimAbilityType = EAimAbilityType::DefaultBrummbarFire;
	EAttachWeaponAbilitySubType M_ActiveAttachedWeaponAbilityType =
		EAttachWeaponAbilitySubType::Pz38AttachedMortarDefault;

	// Called in the main RC function, after all shift-related functions
	// Removes the unit from the selection array
	// Resets the ActionHierarchyUI if removed type is nolonger selected
	void RemoveSquadOfSquadUnitFromSelectionAndUpdateUI(const ASquadUnit* SquadUnitToRemove);


	/**
	 * @brief Fires the specific action button logic depending on the m_ActiveAbility.
	 * @param ClickedActor The actor clicked.
	 * @param ClickedLocation The location clicked.
	 * @return True if we stop action buttons after this click; action button is completed.
	 * @return False if the action button that is active needs another click [previous click was invalid for this action button]
	 * @pre All references to all selected units are valid.
	 */
	bool ExecuteActionButtonSecondClick(AActor* ClickedActor, FVector& ClickedLocation);

	friend struct FPDMergePanelState;
	TSharedPtr<FPDMergePanelState> M_PDMergePanel;
	bool ArmPDMergeAction(EAbilityID Ability, int32 Subtype);
	void HandlePDMergeClick(const FHitResult* Hit);
	void TickPDMergePanel(const FHitResult* Hit);
	void ClearPDMergeTargeting();
	void MarkPDMergeSelectionInput();

	/**
	 * @brief Ability from Action button, sub-function from main RightClick
	 * If shift is held, adds an attack command for each UM otherwise all TCommands are reset
	 * and this attack command becomes the first command
	 * Places a placementEffect depending on the clicked actor, if shift is held a new effect is added
	 * if shift is not held all previous effects are destroyed and only this effect is shown
	 * @param ClickedActor: The actor on the map that was right-clicked
	 * @param ClickedLocation: The location on the map that was right-clicked
	 * @pre All references to all selected units are valid.
	 */
	void ActionButtonAttack(AActor* ClickedActor, FVector& ClickedLocation);
	// Crow bodies block no cursor trace (they would catch move orders and placement too), so the attack click looks
	// for a crow along the cursor ray itself and makes it the clicked actor. False = no crow under the cursor.
	bool ActionButtonAttack_PickCrowUnderCursor(AActor*& OutClickedActor, FVector& OutClickedLocation) const;
	// An armed attack button on plain ground has nothing to shoot at, so it marches there and fights on the way.
	void CheckAttackCommandForAttackMove(ECommandType& OutCommandType) const;

	void ActionButtonAttackGround(const FVector& ClickedLocation);

	void CheckAttackCommandForAttackGround(ECommandType& OutCommandType) const;

	/**
	 * @brief Ability from Action button, sub-function from main RightClick
	 * If shift is held, adds an move command for each UM otherwise all TCommands are reset
	 * and this move command becomes the first command
	 * Places a placementEffect on the clicked location, if shift is held a new effect is added
	 * if shift is not held all previous effects are destroyed and only this effect is shown
	 * @param MoveLocation: The location on the map that was right-clicked
	 * @pre All references to all selected units are valid.
	 */
	void ActionButtonMove(FVector& MoveLocation);

	/**
	 * @brief Rotates the selected units to the clicked location.
	 * @param RotateLocation The world direction to rotate towards.
	 * @return To how many units the rotation command is added.
	 * @pre All references to all selected units are valid.
	 */
	void ActionButtonRotateTowards(const FVector& RotateLocation);

	void ActionButtonRepair(AActor* ClickedActor);

	/**
	 * @brief Reuses the controller harvest order path so button-issued harvest commands get matching feedback.
	 * @param ClickedActor Resource actor selected by the second click.
	 * @param ClickedLocation Backup movement and feedback location.
	 */
	void ActionButtonHarvestResource(AActor* ClickedActor, const FVector& ClickedLocation);

	/**
	 * @brief Second click of the Scavenge button: the same order as a right-click on a scavengeable object.
	 * @param ClickedActor Object selected by the second click; anything else is ignored.
	 * @param ClickedLocation Backup movement and feedback location.
	 */
	void ActionButtonScavenge(AActor* ClickedActor, const FVector& ClickedLocation);

	/** @return Amount of issued orders*/
	int32 IssueOrderRepairToAllSelectedUnits(AActor* ClickedActor);

	/**
	 * 
	 * @param ReverseLocation
	 * @pre All references to all selected units are valid.
	 */
	void ActionButtonReverse(const FVector ReverseLocation);

	/**
	 * @brief Ability from Action button, sub-function from main RightClick
	 * If shift is held, adds an move command for each UM otherwise all TCommands are reset
	 * and this move command becomes the first command
	 * Places a placementEffect on the clicked location, if shift is held a new effect is added
	 * if shift is not held all previous effects are destroyed and only this effect is shown
	 * @param ClickedLocation: The location on the map that was right-clicked
	 * @param PatrolAbility IdPatrol, or IdMarch to patrol while marching.
	 * @pre All references to all selected units are valid.
	 */
	void ActionButtonPatrol(const FVector& ClickedLocation, const EAbilityID PatrolAbility = EAbilityID::IdPatrol);

	void ActionButtonThrowGrenade(const FVector& ClickedLocation, const EGrenadeAbilityType GrenadeAbilityType);
	void ActionButtonAimAbility(const FVector& ClickedLocation, const EAimAbilityType AimAbilityType);
	void ActionButtonAttachedWeaponAbility(const FVector& ClickedLocation,
	                                       const EAttachWeaponAbilitySubType AttachedWeaponAbilityType);
	void ActionButtonTowActorSecondClick(AActor* ClickedActor, const FVector& ClickedLocation);
	/**
	 * @brief Handles second-click tow when the primary selected unit is a towable actor.
	 * @param PrimarySelectedActor Primary selected actor that should be attached to the clicked tow vehicle.
	 * @param ClickedActor Candidate towing vehicle clicked by the player.
	 * @param ClickedLocation World location used for command feedback VFX.
	 */
	void ActionButtonTowActorSecondClick_DefaultTeamWeapon(AActor* PrimarySelectedActor, AActor* ClickedActor,
	                                                       const FVector& ClickedLocation);
	/**
	 * @brief Handles second-click tow when the primary selected unit is a towing vehicle.
	 * @param PrimarySelectedActor Primary selected towing vehicle actor.
	 * @param ClickedActor Candidate towable actor clicked by the player.
	 * @param ClickedLocation World location used for command feedback VFX.
	 */
	void ActionButtonTowActorSecondClick_VehicleHook(AActor* PrimarySelectedActor, AActor* ClickedActor,
	                                                 const FVector& ClickedLocation);

	// Stops Movement, BT Logic, targets and TCommand
	// todo integrate with ICommands.
	void DirectActionButtonStop();

	// Commands units that can dig in to do so.
	void DirectActionButtonDigIn();

	void DirectActionButtonReinforce();

	void DirectActionButtonFieldConstruction(const EFieldConstructionType ConstructionType);
	void DirectActionButtonResearchTechnology(ETechnology Technology);

	// Some units have an UAttachedRockets component that can be used to fire rockets.
	void DirectionActionButtonFireRockets();
	void DirectActionButtonCancelRocketFire();

	void DirectActionButtonReturnToBase();
	void DirectActionButtonRetreat();
	void DirectActionButtonExitCargo();

	// A neutral building the player holds is selected through the actor it names (IRTSSelectionProxyOwner).
	void ChangeClickedActorIfHasSelectionProxy(AActor*& ClickedActor) const;
	void DirectActionButtonDetachTow();
	void DirectActionButtonActivateShield();
	void DirectActionButtonCrewRepair(ECrewRepairAbilityType Subtype);

	// The heal button either waits for a click on an injured allied squad unit or cancels the running heal order.
	void ActivateActionButtonHeal(EHealAbilityType HealAbilityType);
	void DirectActionButtonCancelHeal();
	void ActionButtonHeal(AActor* ClickedActor);

	// Commands units that can break cover to do so.
	void DirectActionButtonBreakCover();

	// Commands bridge layers without a bridge to take theirs back.
	void DirectActionButtonPickUpBridge();

	// Sends the selected squads into nearby cover; they go on hold position once they are in it.
	void DirectActionButtonEnterCoverAndHold();

	void DirectActionButtonAttackGround();
	float GetAttackGroundRange(AActor* Primary) const;
	void DirectActionButtonThrowGrenade(const EGrenadeAbilityType GrenadeAbilityType);
	void DirectActionButtonCancelThrowGrenade(const EGrenadeAbilityType GrenadeAbilityType);
	void DirectActionButtonAimAbility(const EAimAbilityType AimAbilityType);
	void CreateAimAbilityRadius(AActor* Primary, float FireRange);
	void HideAimAbilityRadiusIfNeeded();
	// Keeps track of the aim ability radius ID.
	int32 AimAbilityRadiusIndex = -1;
	void DirectActionButtonAttachedWeaponAbility(const EAttachWeaponAbilitySubType AttachedWeaponAbilityType);
	void CreateAttachedWeaponAbilityRadius(AActor* Primary, const UAttachedWeaponAbilityComponent* AbilityComp);
	void HideAttachedWeaponAbilityRadiusIfNeeded();
	int32 AttachedWeaponAbilityRadiusIndex = -1;
	void DirectActionButtonCancelAimAbility(const EAimAbilityType AimAbilityType);
	void DirectActionButtonSwapTurret(const ETurretSwapAbility TurretSwapAbilityType);
	void DirectActionButtonBehaviourAbility(const EBehaviourAbilityType Type);

	void DirectActionButtonActivateModeAbility(const EModeAbilityType ModeType);
	void DirectActionButtonDisableModeAbility(const EModeAbilityType ModeType);

	void DirectActionButtonReturnCargo();
	void UpdateHarvesterQueuePreview(bool bReturnCargoPressed = false);

	// Remember the selection even after expiry so entering a queue or staying selected cannot restart the preview.
	UPROPERTY()
	TWeakObjectPtr<ASelectablePawnMaster> M_LastSinglePawn;

	double M_QueuePreviewEndsAt = 0.0;


	// Looks for shift, if no shift this command is executed immediately
	// Does not reset any targets, only changes posture
	void DirectActionButtonProne();

	void DirectActionButtonSwitchWeapon();

	void DirectActionButtonSwitchMelee();

	/** @brief switches the weapon mode from burst to single or single to burst on all UMs controlled */
	void DirectActionButtonSwitchMode();

	void DirectActionButtonCreateBuilding();

	// The vehicle selected for building upon first clicking the building action button.
	UPROPERTY()
	ANomadicVehicle* M_NomadicVehicleSelectedForBuilding;

	// Keeps track of the unit that activated the construction preview for field construction.
	UPROPERTY()
	FFieldConstructionCandidate M_FieldConstructionCandidate;

	// The controller responsible for building the actionUI.
	UPROPERTY()
	AGameUIController* M_GameUIController;

	UPROPERTY()
	TObjectPtr<UFormationController> M_FormationController;

	// Previews and issues per-soldier positions while squads are the whole selection.
	UPROPERTY()
	TObjectPtr<USquadMovePreviewComponent> M_SquadMovePreview;

	// Lays out field trenches picked in the HQ's training menu while the field trench preview mode is active.
	UPROPERTY()
	TObjectPtr<UFieldTrenchPlacementComponent> M_FieldTrenchPlacement;

	// Lays out barbed wire lines picked in the HQ's training menu while the barbed wire preview mode is active.
	UPROPERTY()
	TObjectPtr<UBarbedWirePlacementComponent> M_BarbedWirePlacement;

	UPROPERTY()
	TObjectPtr<UShieldRailPlacementComponent> M_ShieldRailPlacement;

	UPROPERTY()
	TObjectPtr<UShieldRailBaseControls> M_ShieldRailControls;

	// Sets trench positions picked in the HQ's training menu while the trench position preview mode is active.
	UPROPERTY()
	TObjectPtr<UTrenchModificationPlacementComponent> M_TrenchModificationPlacement;

	bool GetIsValidSquadMovePreview() const;

	/** @return True when squads are selected and nothing else is, the only case the squad move preview handles. */
	bool GetIsSquadsOnlySelection() const;

	/**
	 * @brief Feeds this frame's cursor, selection and rotation-arrow state to the squad move preview.
	 * @param CursorHit What the cursor currently points at.
	 * @param bCursorHit Whether CursorHit is a valid hit.
	 */
	void Tick_UpdateSquadMovePreview(const FHitResult& CursorHit, bool bCursorHit);

	// Asks the command decoder what a secondary click on this actor would do, without issuing anything.
	bool GetWouldSecondaryClickMove(AActor* ActorUnderCursor);

	// Previews formation moves of selections with non-squad units and follows the held secondary button's arrow.
	UPROPERTY()
	TObjectPtr<UFormationMovePreviewComponent> M_FormationMovePreview;

	bool GetIsValidFormationMovePreview() const;

	/** @return True when a move order would go through the formation controller and the cursor is free for it. */
	bool GetIsFormationMoveContext() const;

	/**
	 * @brief Feeds this frame's cursor and selection to the formation move preview.
	 * @param CursorHit What the cursor currently points at.
	 * @param bCursorHit Whether CursorHit is a valid hit.
	 */
	void Tick_UpdateFormationMovePreview(const FHitResult& CursorHit, bool bCursorHit);

	// Shows next to the cursor which targeted command a secondary click would give the primary selected unit.
	UPROPERTY()
	TObjectPtr<UHoverCommandIconComponent> M_HoverCommandIcon;

	bool GetIsValidHoverCommandIcon() const;

	// Badge next to the normal cursor that shows which command card ability waits for its target click.
	UPROPERTY(VisibleDefaultsOnly, Category = "ActionCursorIndicator", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UActionCursorIndicatorComponent> M_ActionCursorIndicator;

	bool GetIsValidActionCursorIndicator() const;

	/**
	 * @brief Arms the cursor badge with the clicked command card button's own icon, so subtypes such as
	 * grenade kinds show their specific artwork.
	 * @param ActionButtonIndex Command card slot that armed the ability.
	 * @param ArmedAbilityEntry The ability that now waits for its target click.
	 */
	void ShowActionCursorIndicator(const int32 ActionButtonIndex, const FUnitAbilityEntry& ArmedAbilityEntry);

	/** @brief Moves the armed-action badge with the cursor; hidden while an overlay replaces the battlefield view. */
	void Tick_UpdateActionCursorIndicator(const FVector2D& MouseScreenPosition);

	// The sell mode of the minimap's sell button; takes primary and secondary clicks and Esc first while it is on.
	UPROPERTY()
	TObjectPtr<USellModeComponent> M_SellModeComponent;

	bool GetIsValidSellModeComponent() const;

	/**
	 * @brief Feeds this frame's cursor target to the sell mode, or ends the mode once another mode or overlay
	 * (ability aim, placement, tech tree, full map, cinematic) has taken over.
	 * @param MouseScreenPosition Cursor position in viewport pixels.
	 * @param CursorHit What the cursor currently points at.
	 * @param bCursorHit Whether CursorHit is a valid hit.
	 */
	void Tick_UpdateSellMode(const FVector2D& MouseScreenPosition, const FHitResult& CursorHit, const bool bCursorHit);

	/** @return Whether another cursor mode or a full-screen overlay is active, which the sell mode yields to. */
	bool GetIsSellModeBlockedByOtherMode() const;

	/**
	 * @brief Feeds this frame's cursor target to the hover command icon, or hides it when a click would not command.
	 * @param MouseScreenPosition Cursor position in viewport pixels.
	 * @param CursorHit What the cursor currently points at.
	 * @param bCursorHit Whether CursorHit is a valid hit.
	 */
	void Tick_UpdateHoverCommandIcon(const FVector2D& MouseScreenPosition, const FHitResult& CursorHit,
	                                 const bool bCursorHit);

	/** @return False while another mode would consume the secondary click, so no command preview is honest. */
	bool GetIsSecondaryClickCommandContext() const;

	/**
	 * @brief Lets the formation preview follow the held secondary button when it would move a formation, so the
	 * rotation arrow can turn and widen that formation.
	 * @param CursorHit What the cursor pointed at when the secondary button went down.
	 */
	void TryBeginFormationArrowDrag(const FHitResult& CursorHit);

	/** @return True when releasing the secondary button now lines the selection up behind the rotation arrow. */
	bool GetIsFormationArrowDragReady() const;

	// Whether there is currently an active building preview.
	// This is only the case if we activated a building ability but have not yet propagated a valid building
	// command with location to the construction vehicle.
	UPROPERTY()
	EPlayerBuildingPreviewMode M_IsBuildingPreviewModeActive;

	friend struct FRTSOrderSession;
	uint32 SubmitMatchMovement(const FVector& MoveLocation, bool bAttackMove);

	// Set by a primary click that started or finished a trench or wire line while the button was down: holding that
	// press must not become a marquee, whose box would select the units under the line. Cleared on release.
	bool bM_BlockMarqueeUntilPrimaryRelease = false;

	/** @return Whether the player is laying out a field trench or a barbed wire line, which a marquee would disturb. */
	bool GetIsLineBarrierPlacementActive() const;

	/** @return Whether a placed building waits for its confirming click while the mouse aims its front. */
	bool GetIsAimingPlacementRotation() const;

	/**
	 * @brief A right click while aiming only takes back the first placement click, so the player can pick another
	 * spot without reopening the build menu; a second right click then cancels the placement.
	 * @return Whether the click was used to release the locked spot.
	 */
	bool TryStepBackPlacementRotation() const;

	inline bool GetIsPreviewBuildingActive() const
	{
		return M_IsBuildingPreviewModeActive != EPlayerBuildingPreviewMode::BuildingPreviewModeOFF;
	}

	/**
	 * Stop the building expansion placement and stop building mode.
	 * @param BxpOwner If the bxp was already spawned we destroy it on the owner.
	 * else we cancel the request to spawn the bxp on the RTSAsyncSpawner.
	 * @param BxpLoadingType Whether the building expansion is packed up or not.
	 * If it is, we destroy the expansion but make sure to save the type of expansion as well as set the status to packed up.
	 * @post The building mode is stopped and the preview on the ConstructionPreview is destroyed.
	 */
	void StopBxpPreviewPlacementResetAsyncRequest(const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
	                                              const EAsyncBxpLoadingType BxpLoadingType);
	/**
	 * Tries to place the building at the clicked location. A preview the player can turn is placed on a second click:
	 * the first fixes the spot, the mouse then aims the front.
	 * @param ClickedLocation The location to place the building at.
	 * @return True if the building was placed, false otherwise (also after the first click of a rotatable preview).
	 */
	bool TryPlaceBuilding(FVector& ClickedLocation);

	/**
	 * @param ClickedLocation The first click on a rotatable preview.
	 * @return Whether this click only fixed the spot; the placement then waits for the confirming click.
	 */
	bool TryLockPlacementForRotationClick(const FVector& ClickedLocation) const;

	/**
	 * @brief On the confirming click, places at the first click's location instead of where the mouse aimed.
	 * @param InOutClickedLocation The confirming click; replaced by the first click's location.
	 */
	void ConsumeLockedPlacementClickLocation(FVector& InOutClickedLocation) const;

	/**
	 * Attempts to place the bpx if it was loaded async.
	 * If the request is for a new (not packed bxp) then we first check if we can pay for it.
	 * @param InClickedLocation Where the player clicked to place the building.
	 * @return True if succesfully placed the building, false otherwise.
	 * @post If true, the M_AsyncBxpRequestState is reset.
	 * @post If false, the async state is not changed.
	 */
	bool PlaceBxpIfAsyncLoaded(FVector& InClickedLocation);

	void OnPlaceFieldConstructionAtLocation(const FVector& ValidConstructionLocation);

	bool TryPlaceFieldConstructionWithCachedCandidate(
		const FVector& ClickedLocation);

	/**
	 * @brief Finds the first available nomadic truck in selected units to convert to building at the given location.
	 * @param BuildingLocation The location to build the building at.
	 * @return Whether we found a truck for the conversion
	 * @pre Assumes that the placement location is valid.
	 * @post Either there was a valid location and an available truck was found which now has the building ability queued.
	 * Or no truck was available. In Both cases we need to cancel the preview and deactivate building preview mode
	 * as the command is propagated to a truck or cannot be executed.
	 */
	bool NomadicConvertToBuilding(const FVector& BuildingLocation);

	/**
	 * @brief Caches the static preview before queueing so instant create-building execution has placement data.
	 * @param NomadicVehicle The truck that will receive the command.
	 * @param BuildingLocation The location to build the building at.
	 * @param BuildingRotation The rotation to use for the building and preview.
	 * @param bSetUnitToIdle Whether the command should replace the current queue.
	 * @return True if the command was queued and owns the static preview.
	 */
	bool TryAssignNomadicBuildingCommand(
		ANomadicVehicle* NomadicVehicle,
		const FVector& BuildingLocation,
		const FRotator& BuildingRotation,
		const bool bSetUnitToIdle) const;

	void OnBxpSpawnedAsync_CheckInstantPlacement_ResetAsyncRequest(
		ABuildingExpansion* SpawnedBxp,
		const TScriptInterface<IBuildingExpansionOwner>& BxpOwner,
		const FBxpOptionData& BxpConstructionRulesAndType,
		const int ExpansionSlotIndex);

	//-------------------------------------- BUILDING EXPANSION RELATED --------------------------------------//

	/**
	 * @brief Destroys the building expansion and stops preview mode.
	 * Goes through the switch of buidling modes and terminates the active one.
	 * @post M_AsyncBxpRequestState is Reset.
	 * @post Preview on the ConstructionPreview is destroyed.
	 * @post Building Mode is off.
	 */
	void StopBuildingPreviewMode();

	/**
	 * @brief Stop the preview mode of the nomadic building.
	 * @post m_NomadicVehicleSelectedForBuilding is reset.
	 * @post The preview on the ConstructionPreview is destroyed.
	 * @post The building mode is off.
	 */
	void StopNomadicPreviewPlacement();

	void StopFieldConstructionPlacement();

	// The field defense the player is placing from a trainer's training menu.
	UPROPERTY()
	FFieldDefensePlacementRequest M_FieldDefensePlacementRequest;

	/**
	 * @brief Queues the planned field defense at its trainer and leaves a static preview at the spot.
	 * @return Whether the preview ends; it stays on while shift is held and the trainer may plan more defenses.
	 */
	bool TryPlaceFieldDefense();

	void StopFieldDefensePlacement();

	/** @brief Also destroys the preview but without calling a cancel on the bxp placement.
	 * @note used in case we found a valid location to place our preview. */
	void StopPreviewAndBuildingMode(bool bIsPlacedSuccessfully = false);

	// Keeps track of the asynchronous building expansion request.
	UPROPERTY(Transient)
	FAsyncBxpRequestState M_AsyncBxpRequestState;

	UPROPERTY()
	UMainGameUI* M_MainGameUI;

	UPROPERTY(Transient)
	FPlayerEscapeMenuHelper M_PlayerEscapeMenuHelper;

	UPROPERTY()
	ARTSNavigator* M_RTSNavigator;

	UPROPERTY()
	UPlayerOutlineComponent* M_PlayerOutlineComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Trailer Capture", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTrailerComponent> M_TrailerComponent;

	// Reference to the async spawner
	UPROPERTY()
	ARTSAsyncSpawner* M_RTSAsyncSpawner;

	UPROPERTY()
	UPlayerResourceManager* M_PlayerResourceManager;

	UPROPERTY()
	UPlayerAudioController* M_PlayerAudioController;

	UPROPERTY()
	UPlayerPortraitManager* M_PlayerPortraitManager;

	UPROPERTY()
	UPlayerTechManager* M_PlayerTechManager;

	// Answers units that pull their variant at spawn; initialised from the profile before starting units spawn.
	UPROPERTY()
	UPlayerUnitVariantManager* M_PlayerUnitVariantManager;

	UPROPERTY()
	UPlayerProfileLoader* M_PlayerProfileLoader;

	UPROPERTY()
	UPlayerCameraController* M_PlayerCameraController;

	float M_CameraPanSpeedMultiplier;

	UPROPERTY()
	UPlayerCommandTypeDecoder* M_CommandTypeDecoder;

	UPROPERTY()
	UPlayerBuildRadiusManager* M_PlayerBuildRadiusManager;

	UPROPERTY()
	TObjectPtr<UPlayerControlGroupManager> M_PlayerControlGroupManager;

	UPROPERTY()
	TObjectPtr<UPlayerQuickSelectComponent> M_PlayerQuickSelectComponent;

	UPROPERTY()
	TObjectPtr<UGlobalAbilitiesManager> M_PlayerGlobabilitiesManager;
	UPROPERTY()
	TObjectPtr<UPlayerStartLocationManager> M_PlayerStartLocationManager;

	bool GetIsValidCommandTypeDecoder();
	bool GetIsValidPlayerResourceManager() const;
	bool GetIsValidPlayerHQ(const bool bDoNotErrorReport);
	bool GetIsValidPlayerAudioController() const;
	bool GetIsValidPlayerPortraitManager() const;
	bool GetIsValidPlayerCameraController() const;
	bool GetIsValidPlayerOutlineComponent() const;

	bool GetIsValidPlayerBuildRadiusManager() const;
	bool GetIsValidPlayerStartGameControlComponent() const;
	bool GetIsValidPlayerProfileLoader();
	bool GetIsValidGameUIController() const;
	bool GetIsValidAsyncSpawner() const;
	void ApplyEnemyDirectorUnitOverrides() const;
	bool GetIsValidFormationController();
	bool GetIsValidPlayerControlGroupManager();
	bool GetIsValidPlayerQuickSelectComponent() const;
	bool GetIsValidPlayerTechManager();
	bool GetIsValidPlayerUnitVariantManager() const;
	bool GetIsValidPlayerGlobalAbiliesManager();

	FNomadicPreviewAttachments GetNomadicPreviewAttachments(const ANomadicVehicle* NomadicVehicleToExpand) const;

	/**
	 * @brief Use this to start the preview on the cpp construction preview actor.
	 * @param BuildingMesh The mesh to preview.
	 * @param PreviewMode What kind of preview mode to use.
	 * @param bUseBuildRadius Whether we need a build radius.
	 * @param NomadicPreviewAttachments
	 * @note Hostlocation and BxpBuildRadius are not used for nomadic preview mode but are bxp only.
	 */
	void StartNomadicBuildingPreview(UStaticMesh* BuildingMesh,
	                                 const EPlayerBuildingPreviewMode PreviewMode,
	                                 const bool bUseBuildRadius,
	                                 const FNomadicPreviewAttachments& NomadicPreviewAttachments);

	void StartFieldConstructionPreview(
		UStaticMesh* PreviewMesh,
		const FFieldConstructionData& FieldConstructionData,
		AActor* FieldConstructionCandidate,
		UFieldConstructionAbilityComponent
		* FieldConstructionComponent);


	/**
	 * @brief Shows the build zone and returns the radii placement is checked against.
	 * @param ZoneStyle Barrier (trench, barbed wire) shows the radii times BarrierBuildRadiusMlt in the barrier
	 * colour; the placement components scale their own checks by the same multiplier.
	 * @return The enabled player build radii, unscaled.
	 */
	TArray<URadiusComp*> Get_NOMADIC_BuildRadiiAndMakeThemVisible(const EBuildRadiusZoneStyle ZoneStyle) const;

	void PlayVoiceLineForPrimarySelected(ERTSVoiceLine VoiceLineType, const bool bForcePlay = false,
	                                     const bool bQueueIfNotPlayed = false) const;

	void StartBxpBuildingPreview(
		UStaticMesh* PreviewMesh,
		const bool bNeedBxpWithinConstructionRadius,
		const FVector& HostLocation,
		const FBxpConstructionData& BxpConstructionData);


	/** @brief Goes through the selection arrays and cleans up any invalid selections. */
	void EnsureSelectionsAreRTSValid();

	void DebugActorAndCommand(const AActor* ClickedActor, const ECommandType Command);

	/**
	 * @brief Sets the player HQ reference on the CppController and intializes the HQ DropOff reference on the
	 * player resource manager.
	 * @return Whether the HQ reference is valid.
	 */
	bool SetupPlayerHQReference();

	// // Used for a timer to retry setting the reference if we did not load the hq in time.
	// FTimerHandle M_HqReferenceHandle;

	UPROPERTY()
	TObjectPtr<ANomadicVehicle> M_PlayerHQ;
	// Survival flies the HQ in after the game started; its absence at profile load is expected, not an error.
	bool bM_IsHQDeliveredAfterStart = false;

	void ShowPlayerBuildRadius(const bool bShowRadius, const EBuildRadiusZoneStyle ZoneStyle) const;


	// Resets the current active ability and cursor.
	void DeactivateActionButton();

	void EnsureEscapeMenuHelperInitialized();
	bool GetIsValidHoldToSkipWidgetClass() const;
	void SetActiveMissionCinematicTakeOverSession(UMissionCinematicTakeOverSession* CinematicSession);
	void ClearActiveMissionCinematicTakeOverSession(const UMissionCinematicTakeOverSession* CinematicSession);
	void SetCameraShakeDisabledForCinematicTakeOver(const bool bCinematicTakeOverActive) const;
	/**
	 * @brief IA_Escape fires Triggered on every frame the key is held; only the first frame of a press may act.
	 * @return True when this call continues a press that already acted.
	 */
	bool GetIsEscapeHotkeyHeldRepeat();
	bool TryHandleEscapeMenuBuildingModeActive();
	bool TryHandleEscapeMenuActionButtonActive();
	bool TryHandleEscapeMenuRotationArrowActive();
	[[nodiscard]] bool GetIsValidDefaultInputMappingContext() const;
	[[nodiscard]] bool GetIsValidChordedActionInputMappingContext() const;
	void BeginPlay_ApplySavedKeyBindings();
	void BeginPlay_UseArrowCursor();
	void ApplySavedKeyBindingsForContext(UInputMappingContext* MappingContext);
	void ApplySavedChordedKeyBindings();
	UInputAction* FindInputActionByName(UInputMappingContext* MappingContext, const FName& ActionName) const;
	FEnhancedActionKeyMapping* FindMutableActionMapping(UInputMappingContext* MappingContext, UInputAction* Action) const;
	const FEnhancedActionKeyMapping* FindActionMapping(UInputMappingContext* MappingContext, const UInputAction* Action) const;
	bool TryGetChordedHotkeyFromMapping(const FEnhancedActionKeyMapping& Mapping, FRTSModifierHotkey& OutHotkey) const;
	void SaveSingleKeyBindingOverride(UInputMappingContext* MappingContext, UInputAction* Action, const FKey& NewKey) const;
	void SaveChordedKeyBindingOverride(UInputAction* Action, const FRTSModifierHotkey& NewHotkey) const;
	void NotifyHotkeyProviderSingleActionChanged(UInputAction* Action) const;
	void NotifyHotkeyProviderChordedActionChanged(UInputAction* Action) const;
	void RequestEnhancedInputMappingsRebuild() const;
	// Binds the chorded IA_GlobalAbility1..8 and IA_BuildingExpansion1..10 actions in C++ (no Blueprint input events).
	void SetupInput_BindChordedSlotHotkeys();
	/**
	 * @brief Binds one numbered range of chorded slot actions to a single handler that reads the slot from the action.
	 * @param EnhancedInputComponent The controller's input component.
	 * @param SlotCount Number of slots in the range.
	 * @param GetSlotActionName Maps a zero-based slot to its action name (IA_<Prefix><Slot + 1>).
	 * @param OnSlotHotkeyStarted Handler bound on ETriggerEvent::Started.
	 */
	void BindChordedSlotHotkeys(
		UEnhancedInputComponent* EnhancedInputComponent,
		const int32 SlotCount,
		FName (*GetSlotActionName)(int32),
		void (ACPPController::*OnSlotHotkeyStarted)(const FInputActionInstance&));
	void OnGlobalAbilityHotkeyStarted(const FInputActionInstance& ActionInstance);
	void OnBuildingExpansionHotkeyStarted(const FInputActionInstance& ActionInstance);
	// Binds IA_TacticalMap from the default mapping context in C++ so its key stays rebindable in the key bindings menu.
	void SetupInput_BindTacticalMapHotkey();
	// Binds the four quick select actions of the default mapping context (F1 to F4 by default).
	void SetupInput_BindQuickSelectHotkeys();
	void OnQuickSelectHotkeyStarted(const FInputActionInstance& ActionInstance);
	/**
	 * @brief Maps Escape to IA_Escape in a transient mapping context, next to the F10 key of the default context.
	 * The asset is left alone; in PIE the editor's own Escape (stop play) still wins.
	 */
	void SetupInput_AddEscapeKeyMapping();
	void OnTacticalMapHotkeyStarted(const FInputActionInstance& ActionInstance);
	// The tactical map only opens over the regular HUD: not from the main menu, tech tree, archive, a cinematic or
	// while the escape menu / an info takeover holds the locked pause.
	[[nodiscard]] bool GetCanOpenTacticalMapFromHotkey() const;

	void InitFowManager();

	UPROPERTY()
	TObjectPtr<AFowManager> M_FowManager;

	bool GetIsValidFowManager() const;
	bool GetIsValidMainMenu() const;
	bool GetIsValidConstructionPreview() const;


	// ---------------------  HOVER LOGIC --------------------- //

	UPROPERTY()
	TSubclassOf<UW_HoveringActor> M_HoveringActorWidgetClass;

	UPROPERTY()
	UW_HoveringActor* M_HoveringActorWidget;

	UPROPERTY()
	TWeakObjectPtr<UMissionCinematicTakeOverSession> M_ActiveMissionCinematicTakeOverSession;

	// Tracks mouse position for hovering logic
	FVector2D M_LastFrameMousePosition;
	float M_TimeWithoutMouseMovement = 0.0f;

	// Tracks last hovered actor
	TWeakObjectPtr<AActor> LastHoveredActor;
	TWeakObjectPtr<AActor> M_CurrentHoveredActor;

	int32 M_HoverWeaponRangeRadiusActorIndex = -1;

	// Helper methods
	void HandleHoveringBlockedState();
	// True when the cursor is on the building, action, training, minimap or resource panel of the HUD.
	bool GetIsCursorOverWorldHoverBlockingHUD() const;
	void UpdateHoveringActorInfo(float DeltaTime, const FVector2D CurrentMouseScreenPosition,
	                             const FHitResult& MouseHitResult, const bool bHit);
	void HideHoveringWidget();
	void UpdateHoverWeaponRangeRadiusForActor(AActor* NewHoveredActor);
	void CreateHoverWeaponRangeRadius(AActor* HoveredActor, const FHoverWeaponRangeRadiusData& WeaponRangeData);
	void HideHoverWeaponRangeRadius();
	bool TryGetMaxHoverWeaponRange(const AActor* HoveredActor, FHoverWeaponRangeRadiusData& OutWeaponRangeData) const;
	bool TryGetMaxTankWeaponRange(const ATankMaster* TankMaster, FHoverWeaponRangeRadiusData& OutWeaponRangeData) const;
	bool TryGetMaxBuildingExpansionWeaponRange(
		const ABuildingExpansion* BuildingExpansion,
		FHoverWeaponRangeRadiusData& OutWeaponRangeData) const;
	bool TryGetSquadUnitWeaponRange(const ASquadUnit* SquadUnit, FHoverWeaponRangeRadiusData& OutWeaponRangeData) const;
	void TryUpdateMaxRangeFromWeapons(
		const TArray<UWeaponState*>& Weapons,
		FHoverWeaponRangeRadiusData& InOutWeaponRangeData) const;
	void TryUpdateHoverWeaponRangeDataFromWeapon(
		const UWeaponState* WeaponState,
		FHoverWeaponRangeRadiusData& InOutWeaponRangeData) const;
	bool GetShouldShowHoverWeaponRangeRadius() const;
	bool GetIsValidHoverWidget();
	void OnActorHovered(AActor* HoveredActor, const bool bIsHovered) const;
	// The new actor may be null; which causes the previous outlined actor to no longer be outlined.
	void UpdatePlayerOutlineWithHoverActor(AActor* HoveredActor) const;
	// Determines rules for outlining actors depending on the new ability
	void OutlinerUpdateForActionButton(EAbilityID ActivatedAbilityForSecondClick) const;
	// Resets any outline rule changes causes by the previously active ability
	void OutlinerResetAfterActionButton(const EAbilityID DeactivatedActionButton) const;

	// Player Profile.
	void LoadPlayerProfile(const FVector& SpawnCenterOfUnits, const bool bDoNotLoadPlayerProfileUnits);
	/**
	 * @brief Called by UPlayerProfileLoader after all units are spawned.
	 * @note OnPlayerProfileLoaded
	 * @note OnLoadPlayerProfile
	 */
	void OnPlayerProfileLoadComplete();
	void TryApplyMissionStartingResourcesAfterHQFound();
	// Mission amounts are added to the HQ as storage plus amount, like a resource card.
	void ApplyMissionStartingResourceBonuses(const FMissionStartingResources& StartingResources) const;
	void FillHQStorageIfMissionAsks() const;


	FPlayerProfileLoadingStatus M_PlayerProfileLoadingStatus;

	// Set by the CppGameState::BeginPlay when the settings are loaded.
	TWeakObjectPtr<URTSGameSettingsHandler> M_RTSGameSettingsHandler;

	/**
	 * @brief if there is a valid RTS landscape divider; if so, then we expect the starting location to begin with
	 * the player selecting one. Otherwise we use the provided spawn center as the starting location.
	 * @param bDoNotLoadPlayerProfileUnits: Set to true by the player spawn actor if we are on a map that does not
	 * want to make use of the player profile.
	 */
	void InitPlayerStartLocation(const FVector& SpawnCenter, const bool bDoNotLoadPlayerProfileUnits);
	/**
	 * @brief Moves the camera and start loading the player profile at the provided location.
	 * @param StartLocation The spawn center used for the player profile.
	 * @param bDoNotLoadPlayerProfileUnits
	 */
	void StartGameAtLocation(const FVector& StartLocation, const bool bDoNotLoadPlayerProfileUnits);

	bool GetIsGameWithChoosingStartingLocation();

	/**
	 * @brief Sets the camera to player start location with custom zoom level.
	 * @param LocationToFocus The start location to go to.
	 */
	void FocusCameraOnStartLocation(const FVector& LocationToFocus) const;

	/**
	 * @brief Sets the render targets on the mini map.
	 * @param StartDirection: Defines the orientation of the mini map.
	 * @pre Needs a valid FOW manager and Valid MainMenu
	 */
	void InitMiniMapWithFowDataOnMainMenu(const EMiniMapStartDirection StartDirection) const;

	UPROPERTY()
	FPauseGameState M_PauseGameState;

	bool PauseGame_GetIsGameLocked() const;
	bool PauseGame_GetIsPauseBlockedByCinematic() const;
	bool PauseGame_GetIsUnpauseBlockedByMenu(const ERTSPauseGameOptions PauseOption) const;


	TArray<AActor*> GetSelectedActorsForShellTypePropagation() const;
	void ApplyShellTypeChangeToSelectedActorWeapons(
		AActor* SelectedActor,
		const EWeaponName WeaponName,
		const EWeaponShellType NewShellType) const;
	void ApplyShellTypeChangeToMatchingWeapons(
		const TArray<UWeaponState*>& Weapons,
		const EWeaponName WeaponName,
		const EWeaponShellType NewShellType) const;

	void DebugPlayerSelection(const FString& Message, const FColor& Color = FColor::Blue) const;

	UPROPERTY()
	FTimerHandle M_HqReferenceHandle;

	// Blocks pause input while cinematic takeover is active.
	bool bM_IsCinematicTakeOverActive = false;

	// Engine frame of the last OnHitEscape call; a call on the very next frame is the same key still held down.
	uint64 M_LastEscapeHotkeyFrame = 0;

	bool bM_IsInFullMapView = false;
	

	// For hotkeys related to nomadic expansion and BXPs on that nomadic.
	// Set through public setter at the init of the parent widget of the building UI item panel.
	UPROPERTY()
	TWeakObjectPtr<UW_BuildingUI_ItemPanel> M_BuildingUI_ItemPanel;
	
	bool EnsureIsValidBuildingUI_ItemPanel()const;
};
