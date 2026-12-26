// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Game/RTSGameInstance/GameInstCampaignGenerationSettings/GameInstCampaignGenerationSettings.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "FactionPlayerController.generated.h"

class AAbilityPreviewDirector;
class AFactionBanner;
class AFactionUnitPreview;
class ARTSAsyncSpawner;
class ICommands;
class UAudioComponent;
class URTSGameInstance;
class USoundBase;
class UUserWidget;
class UWorld;
class UW_FactionDifficultyPicker;
class UW_FactionPopup;
class UW_FactionSelectionMenu;
class UW_FactionWorldGenerationSettings;
class UW_UnitVariantSelectionMenu;
class UW_AbilityPreviewOverlay;
class UW_CommanderSelectionMenu;
struct FCommanderSelectionAbilitySlot;
class UUnitVariantDataAsset;
enum class ERTSCommander : uint8;
enum class ERTSFaction : uint8;
enum class ERTSMusicType : uint8;
enum class EUnitVariant : uint8;

UENUM()
enum class EPreviewActionType : uint8
{
	None,
	Attack,
	Rotate,
	Move,
	TakeOff,
};

UENUM()
enum class EPreviewActorType : uint8
{
	None,
	Tank,
	Squad,
	Aircraft,
};

USTRUCT(BlueprintType)
struct FUnitPreviewActions
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float MinTimeTillGeneralAction = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float MaxTimeTillGeneralAction = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float MinYawOffsetForRotation = -45.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float MaxYawOffsetForRotation = 45.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float ZTakeOffOffset = 350.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float TimeTillOrderAircraftComeDown = 6.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	TArray<FVector> GroundAttackLocations;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	TArray<FVector> SquadMovementLocations;
};

/**
 * @brief Player controller that drives the faction setup flow and preview spawning on the selection map.
 *
 * @details Widget flow handled by this controller:
 * - Start: show the faction selection menu and preview units while the player browses.
 * - Launch Campaign: store the selected faction, remove the menu, and show the unit variant selection when the game
 *   instance allows it and the faction has units with variants; otherwise show the commander selection.
 * - Unit Variant Selection: previews each choice in the hangar; Confirm saves the choices to the player profile and
 *   shows the commander selection, Back returns to the faction selection menu.
 * - Commander Selection: shown after the faction (and variant) choice; Confirm sets the commander on the game instance
 *   and shows the difficulty picker, Back returns to the variant selection when it was shown, else the faction menu.
 * - Difficulty Selected: store the chosen difficulty, then either load the requested map or show campaign settings.
 * - Campaign Generation Settings: when confirmed, store the settings and load the requested campaign map.
 *   Back returns to the difficulty picker and repeats the campaign flow.
 */
UCLASS()
class AFactionPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFactionPlayerController();

	/** @return Every unit the faction trains, from the training layout (all buildings, sub sections and slots). */
	static TArray<FTrainingOption> GetFactionUnitsFromTrainingLayout(const ERTSFaction Faction);

	virtual void BeginPlay() override;

	void SpawnPreviewForTrainingOption(const FTrainingOption& TrainingOption);
	void PlayAnnouncementSound(USoundBase* AnnouncementSound);
	void StopAnnouncementSound();
	void HandleFactionSelectionChanged(const ERTSFaction SelectedFaction);
	void HandleLaunchCampaignRequested(const ERTSFaction SelectedFaction);
	void HandleFactionDifficultyChosen(const int32 DifficultyPercentage, const ERTSGameDifficulty SelectedDifficulty);
	void HandleWorldGenerationBackRequested();
	void HandleWorldGenerationSettingsGenerated(const FCampaignGenerationSettings& Settings);

	/**
	 * @brief Swaps the spawner's class for the unit to the variant and respawns the hangar preview with it.
	 * @param Unit The unit as the faction menu lists it.
	 * @param Variant The variant to show.
	 */
	void HandleUnitVariantPreviewRequested(const FTrainingOption& Unit, const EUnitVariant Variant);

	/**
	 * @brief Lets the variant screen read what a variant is built from (its ability components) without spawning it.
	 * @param Unit The unit as the faction menu lists it.
	 * @param Variant Base gives the class the spawner held before any variant override.
	 * @return A null soft pointer when the spawner or the data asset has no class for it.
	 */
	TSoftClassPtr<AActor> GetUnitVariantClass(const FTrainingOption& Unit, const EUnitVariant Variant) const;

	/** Saves the choices (Base included) into the player profile and continues to the difficulty picker. */
	void HandleUnitVariantSelectionConfirmed(const TMap<FTrainingOption, EUnitVariant>& Selections);

	void HandleUnitVariantSelectionBack();

	/** Sets the commander on the game instance and continues to the difficulty picker. */
	void HandleCommanderSelectionConfirmed(const ERTSCommander Commander);

	void HandleCommanderSelectionBack();

	/**
	 * @brief A kit row on the commander screen was clicked: cuts to the preview desert, hides the commander screen
	 * behind the preview overlay, plays combat music and lets AAbilityPreviewDirector execute the ability there.
	 * @param AbilitySlot The clicked slot of the shown commander's kit.
	 * @return False when the ability has no template or no director could be found or spawned.
	 */
	bool HandleAbilityPreviewRequested(const FCommanderSelectionAbilitySlot& AbilitySlot);

	/** Back on the preview overlay, or the preview's own auto return: back to the hangar and the commander screen. */
	void HandleAbilityPreviewBack();

	UFUNCTION(BlueprintPure, Category = "Faction Selection")
	bool GetIsAbilityPreviewOpen() const { return bM_IsAbilityPreviewOpen; }

	AAbilityPreviewDirector* GetAbilityPreviewDirector() const { return M_AbilityPreviewDirector.Get(); }

	/** The level's async spawner the hangar uses; FRTS_Statics::GetAsyncSpawner falls back on it in the hangar. */
	ARTSAsyncSpawner* GetRTSAsyncSpawner() const { return M_RTSAsyncSpawner.Get(); }

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	TSubclassOf<UW_FactionPopup> M_FactionPopupClass;

	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	TSubclassOf<UW_FactionSelectionMenu> M_FactionSelectionMenuClass;

	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	TSubclassOf<UW_FactionDifficultyPicker> M_FactionDifficultyPickerClass;

	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	TSubclassOf<UW_FactionWorldGenerationSettings> M_FactionWorldGenerationSettingsClass;

	// The Blueprint child of UW_UnitVariantSelectionMenu that holds the skin brushes.
	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	TSubclassOf<UW_UnitVariantSelectionMenu> M_UnitVariantSelectionMenuClass;

	// The Blueprint child of UW_CommanderSelectionMenu that holds the skin brushes; the bare class works unskinned.
	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	TSubclassOf<UW_CommanderSelectionMenu> M_CommanderSelectionMenuClass;

	// Used as the campaign request fallback when pre-game setup was opened without a launch request.
	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	TSoftObjectPtr<UWorld> M_CampaignWorld;

	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	FRotator M_PreviewSpawnRotation;

	UPROPERTY(EditDefaultsOnly, Category = "Faction Selection")
	FUnitPreviewActions M_UnitPreviewActions;

private:
	UPROPERTY()
	TObjectPtr<UAudioComponent> M_AnnouncementAudioComponent = nullptr;

	UPROPERTY()
	TWeakObjectPtr<UW_FactionPopup> M_FactionPopup;

	UPROPERTY()
	TWeakObjectPtr<UW_FactionSelectionMenu> M_FactionSelectionMenu;

	UPROPERTY()
	TWeakObjectPtr<UW_FactionDifficultyPicker> M_FactionDifficultyPicker;

	UPROPERTY()
	TWeakObjectPtr<UW_FactionWorldGenerationSettings> M_FactionWorldGenerationSettings;

	UPROPERTY()
	TWeakObjectPtr<UW_UnitVariantSelectionMenu> M_UnitVariantSelectionMenu;

	UPROPERTY()
	TWeakObjectPtr<UW_CommanderSelectionMenu> M_CommanderSelectionMenu;

	// Placed on the preview desert of RTS_FactionSelection; spawned at the default spot when the level has none.
	UPROPERTY()
	TWeakObjectPtr<AAbilityPreviewDirector> M_AbilityPreviewDirector;

	UPROPERTY()
	TWeakObjectPtr<UW_AbilityPreviewOverlay> M_AbilityPreviewOverlay;

	// The hangar camera the preview cut away from.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_ViewTargetBeforeAbilityPreview;

	bool bM_IsAbilityPreviewOpen = false;
	// The preview overlay's 3x speed toggle; kept for the next previews while the hangar is open.
	bool bM_IsAbilityPreviewSpedUp = false;
	FTimerHandle M_AbilityPreviewCountdownTimerHandle;

	AAbilityPreviewDirector* GetOrSpawnAbilityPreviewDirector();
	void UpdateAbilityPreviewCountdown();
	void HandleAbilityPreviewSpeedUpToggled(const bool bSpeedUp);
	float GetAbilityPreviewTimeDilation() const;

	// The faction's units the variant selection was opened with; Back on the commander screen reopens it with them.
	TArray<FTrainingOption> M_FactionUnitsForVariantSelection;

	// Preselected when the commander screen opens again; the game instance reports an error while it has none.
	ERTSCommander M_ConfirmedCommander;

	// Loaded when the variant selection opens; also keeps the variant training brushes alive for its cards.
	UPROPERTY()
	TObjectPtr<const UUnitVariantDataAsset> M_VariantDataAsset;

	// The units the variant selection shows; Back puts the spawner back on Base for each of them.
	TArray<FTrainingOption> M_VariantSelectionUnits;

	UPROPERTY()
	TWeakObjectPtr<AFactionUnitPreview> M_FactionUnitPreview;

	UPROPERTY()
	TArray<TWeakObjectPtr<AFactionBanner>> M_FactionBanners;

	UPROPERTY()
	TWeakObjectPtr<ARTSAsyncSpawner> M_RTSAsyncSpawner;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_CurrentPreviewActor;

	// Spawn id of the only preview request still wanted; ClearCurrentPreview bumps it so a request that is
	// still loading is destroyed on arrival instead of standing next to the newer preview.
	int32 M_LatestPreviewSpawnId = 0;

	UPROPERTY()
	TScriptInterface<ICommands> M_CurrentCommandsInterface;

	FTimerHandle M_PreviewGeneralActionTimerHandle;
	FTimerHandle M_PreviewAircraftComeDownTimerHandle;

	EPreviewActorType M_CurrentPreviewActorType = EPreviewActorType::None;
	EPreviewActionType M_NextPreviewAction = EPreviewActionType::None;

	ERTSFaction M_SelectedFaction = ERTSFaction::NotInitialised;
	FRTSGameDifficulty M_SelectedGameDifficulty;

	UFUNCTION()
	void HandleFactionPopupAccepted();

	UFUNCTION()
	void HandleAnnouncementFinished();

	void InitFactionPopup();
	/** @return Whether the side was already picked in the skirmish lobby: Shield (Rails) has no army to pick here. */
	bool TryContinueAsShieldRails();
	void InitFactionSelectionMenu();
	void InitFactionDifficultyPicker();
	void InitFactionWorldGenerationSettings();
	void ShowFactionWorldGenerationSettings();
	void ShowFactionDifficultyPicker();

	/**
	 * @brief Opens the unit variant selection when the game instance allows it.
	 * @param RTSGameInstance Holds the allow flag.
	 * @param FactionUnits Every unit the faction menu lists for the chosen faction.
	 * @return False when the selection is not allowed or no unit of the faction has variants.
	 */
	bool TryShowUnitVariantSelection(const URTSGameInstance* RTSGameInstance, const TArray<FTrainingOption>& FactionUnits);
	TMap<FTrainingOption, EUnitVariant> LoadSavedVariantSelections() const;

	// A skirmish starts from the lobby profile and writes every choice back to it; other modes keep their own save.
	bool GetUsesLobbyProfile() const;

	void RestoreBaseVariantsInSpawner();
	void CloseUnitVariantSelection();
	// Falls through to the difficulty picker when the screen cannot be created, so the setup flow never stalls.
	void ShowCommanderSelection();
	void CloseCommanderSelection();
	void BeginPlay_InitFactionBanners();
	// No other actor in the faction level starts music; the previous level's audio component died with its world.
	void BeginPlay_InitMusic();
	/** @brief Switches the menu music; the faction and variant screens use the main theme, the commander screen the transport loop. */
	void PlayMenuMusic(const ERTSMusicType MusicType) const;
	void InitPreviewReferences();
	void NotifyFactionBannersOfFactionChange();
	void InitInputModeForWidget(UUserWidget* WidgetToFocus);
	URTSGameInstance* GetRTSGameInstance() const;
	bool EnsurePreGameLaunchRequest(URTSGameInstance* RTSGameInstance) const;
	void ContinueAfterFactionDifficultySelected(URTSGameInstance* RTSGameInstance);
	void LoadPreGameLaunchDestination(URTSGameInstance* RTSGameInstance);
	/**
	 * @brief Captures the async spawn completion to update preview state and start idle actions.
	 * @param TrainingOption The option that was requested for preview spawning.
	 * @param SpawnedActor The actor spawned by the async spawner.
	 * @param SpawnRequestId The request identifier provided to the spawner.
	 */
	void HandlePreviewSpawned(const FTrainingOption& TrainingOption, AActor* SpawnedActor, const int32 SpawnRequestId);
	void ResetPreviewGeneralActionTimer();
	void HandlePreviewGeneralActionTimer();
	void HandlePreviewAircraftComeDownTimer();

	void SetupTankPreviewActions();
	void SetupSquadPreviewActions();
	void SetupAircraftPreviewActions();

	void HandleTankPreviewAction();
	void HandleSquadPreviewAction();
	void HandleAircraftPreviewTakeOffAction();

	void HandleTankPreviewAttackAction();
	void HandleTankPreviewRotateAction();
	void HandleSquadPreviewAttackAction();
	void HandleSquadPreviewMoveAction();

	void FlipTankAction();
	void FlipSquadAction();
	FVector GetRandomSquadMovementLocation() const;
	FRotator GetRandomTankPreviewRotation() const;
	EPreviewActionType GetRandomPreviewAction(
		const EPreviewActionType FirstAction,
		const EPreviewActionType SecondAction) const;
	bool GetIsValidCurrentCommandsInterface() const;
	bool GetIsValidCurrentPreviewActor() const;
	bool GetHasGroundAttackLocations() const;
	bool GetHasSquadMovementLocations() const;
	FVector GetRandomGroundAttackLocation() const;
	void ClearCurrentPreview();

	bool GetIsValidAnnouncementAudioComponent() const;
	bool GetIsValidFactionPopupClass() const;
	bool GetIsValidFactionPopup() const;
	bool GetIsValidFactionSelectionMenuClass() const;
	bool GetIsValidFactionSelectionMenu() const;
	bool GetIsValidFactionDifficultyPickerClass() const;
	bool GetIsValidFactionDifficultyPicker() const;
	bool GetIsValidFactionWorldGenerationSettingsClass() const;
	bool GetIsValidFactionWorldGenerationSettings() const;
	bool GetIsValidUnitVariantSelectionMenuClass() const;
	bool GetIsValidUnitVariantSelectionMenu() const;
	bool GetIsValidCommanderSelectionMenuClass() const;
	bool GetIsValidCommanderSelectionMenu() const;
	bool GetIsValidVariantDataAsset() const;
	bool GetIsValidFactionUnitPreview() const;
	bool GetIsValidRTSAsyncSpawner() const;
};
