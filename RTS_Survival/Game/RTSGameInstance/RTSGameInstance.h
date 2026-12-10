#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameInstCampaignGenerationSettings/GameInstCampaignGenerationSettings.h"
#include "GameInstPreGameLaunchRequest/RTSPreGameLaunchRequest.h"
#include "WorldMissionContext/WorldMissionContext.h"
#include "RTS_Survival/Audio/Settings/RTSAudioType.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "RTSGameInstance.generated.h"


enum class ERTSCommander : uint8;
enum class ERTSFaction : uint8;
class URTSMusicManager;
class USoundClass;
class USoundMix;

// The running campaign operation is reporting its result; mission systems add their part (see ReportWorldMissionResult).
DECLARE_MULTICAST_DELEGATE_OneParam(FOnWorldMissionResultReporting, FWorldMissionResult& /*Result*/);

/**
 * @brief Game instance that wires startup systems and exposes global managers to Blueprint.
 *
 * @note On Faction and Campaign generation.
 * the AFactionPlayerController::HandleWorldGenerationSettingsGenerated handles providing the :
 * @note - FCampaignGenerationSettings after interaction with last widget
 * @note - ERTSFaction selected by the player
 * @note - FRTSGameDifficulty selected by the player
 * @note at the begin play of the world player controller these settings are retrieved from the game instance and
 * provided to the world generator.
 *
 * Handles early audio setup and keeps persistent managers alive between map transitions.
 * @note SetupMusicManager: implement in Blueprint to finish music manager setup.
 */
UCLASS()
class RTS_SURVIVAL_API URTSGameInstance : public UGameInstance
{
    GENERATED_BODY()

public:
    virtual void Init() override;

    /** Blueprint can grab this and call InitMusicManager(...) on it. */
    UFUNCTION(BlueprintCallable, Category="Music")
    URTSMusicManager* GetMusicManager() const { return MusicManager; }

	UFUNCTION(BlueprintCallable)
	void SetPreGameLaunchRequest(
		const ERTSPreGameSetupFlow SetupFlow,
		const TSoftObjectPtr<UWorld> DestinationMap);
	void ResetPreGameLaunchRequest();
	FRTSPreGameLaunchRequest GetPreGameLaunchRequest() const;

	void SetCampaignGenerationSettings(const FCampaignGenerationSettings& Settings);
	FCampaignGenerationSettings GetCampaignGenerationSettings() const;
	void SetSelectedGameDifficulty(const FRTSGameDifficulty& Difficulty) { M_SelectedGameDifficulty = Difficulty; }
	void SetSelectedGameDifficultyForRestart(const FRTSGameDifficulty& Difficulty);
	bool ConsumeRestartWithNewDifficultyRequest();
	FRTSGameDifficulty GetSelectedGameDifficulty() const { return M_SelectedGameDifficulty; }
	// Picked beside the difficulty; kept across restarts and map loads. ACPPGameState applies it to vehicle health.
	void SetVehicleBalance(const ERTSVehicleBalance VehicleBalance) { M_VehicleBalance = VehicleBalance; }
	ERTSVehicleBalance GetVehicleBalance() const { return M_VehicleBalance; }
	void SetPlayerFaction(const ERTSFaction Faction);
	// Faction picked in the faction selection menu; mission manager faction backups never override it.
	void SetPlayerChosenFaction(const ERTSFaction Faction);
	void SetPlayerCommander(const ERTSCommander Commander) { M_PlayerCommander = Commander; }
	ERTSFaction GetPlayerFaction() const ;
	// False until faction selection (or the PIE startup settings) chose one; GetPlayerFaction reports an error then.
	bool GetHasPlayerFaction() const;
	bool GetIsPlayerFactionChosenByPlayer() const { return bM_IsPlayerFactionChosenByPlayer; }
	ERTSCommander GetPlayerCommander() const ;
	// False until the commander screen (or PIE settings, a test, or a loaded campaign) set one; no error is reported.
	bool GetHasPlayerCommander() const;
	// Picked in the faction selection menu; FRTS_TeamColor writes it to the player's vehicles.
	void SetPlayerTeamColor(const FLinearColor& TeamColor) { M_PlayerTeamColor = TeamColor; }
	FLinearColor GetPlayerTeamColor() const { return M_PlayerTeamColor; }

	UFUNCTION(BlueprintCallable, Category = "World Campaign|Mission Context")
	void SetWorldMissionContext(const FWorldMissionContext& WorldMissionContext);

	UFUNCTION(BlueprintPure, Category = "World Campaign|Mission Context")
	FWorldMissionContext GetWorldMissionContext() const { return M_WorldMissionContext; }

	UFUNCTION(BlueprintPure, Category = "World Campaign|Mission Context")
	bool GetHasValidWorldMissionContext() const { return M_WorldMissionContext.GetIsValid(); }

	UFUNCTION(BlueprintCallable, Category = "World Campaign|Mission Context")
	void ResetWorldMissionContext();

	/**
	 * @brief Whether the running mission is a turn of the world campaign (the world map launched it).
	 * @return false for survival, hangar playtests, PIE and maps opened directly.
	 */
	UFUNCTION(BlueprintPure, Category = "World Campaign|Mission Context")
	bool GetIsCampaignOperation() const { return M_WorldMissionContext.GetIsCampaignOperation(); }

	/**
	 * @brief Records how the running campaign operation ended, for the world map to read when it loads again.
	 * @param Outcome Victory or Defeat.
	 * @return false when no campaign operation is running; nothing is recorded then.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Campaign|Mission Result")
	bool ReportWorldMissionResult(EWorldMissionOutcome Outcome);

	/**
	 * Fires inside ReportWorldMissionResult, after the outcome and keys are set, so a mission system can write its part
	 * of the result while the mission world still exists (the division entry director writes
	 * FWorldMissionResult::EnteringDivisionOutcomes). Bind weakly; the mission world ends with the level.
	 */
	FOnWorldMissionResultReporting OnWorldMissionResultReporting;

	UFUNCTION(BlueprintPure, Category = "World Campaign|Mission Result")
	FWorldMissionResult GetWorldMissionResult() const { return M_WorldMissionResult; }

	/** Called by the world map right before it opens an operation level. */
	void SetWorldMissionOperationLevel(const TSoftObjectPtr<UWorld>& OperationLevel);

	/** Hands the stored result to the world map once and clears it, together with the mission context. */
	FWorldMissionResult ConsumeWorldMissionResult();

	/**
	 * @brief Makes the next world map load restore the saved campaign instead of generating a new one.
	 * Called before an operation level opens, and by a "continue campaign" menu entry.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Campaign")
	void RequestLoadSavedCampaign();

	/** Level that holds the campaign world map, from the map content settings. */
	UFUNCTION(BlueprintPure, Category = "World Campaign")
	static TSoftObjectPtr<UWorld> GetWorldCampaignMap();

	// Set before opening the faction selection map; when on, the player picks unit variants after the faction.
	UFUNCTION(BlueprintCallable, Category = "Pre-Game Setup")
	void SetAllowUnitVariantSelection(const bool bAllow) { bM_AllowUnitVariantSelection = bAllow; }

	UFUNCTION(BlueprintPure, Category = "Pre-Game Setup")
	bool GetAllowUnitVariantSelection() const { return bM_AllowUnitVariantSelection; }

	/**
	 * @brief Stores the skirmish lobby's setup and marks it active: the skirmish map applies it when it loads.
	 * It stays active through faction selection and same-map restarts, and is dropped when any other level loads.
	 */
	void SetSkirmishMatchSetup(const FSkirmishMatchSetup& Setup);

	/** @return The last lobby setup (also after the match ended: the lobby opens with it again). */
	const FSkirmishMatchSetup& GetSkirmishMatchSetup() const { return M_SkirmishMatchSetup; }

	/** @return True while a launched skirmish setup waits for (or runs on) its map. */
	bool GetHasActiveSkirmishMatch() const { return bM_IsSkirmishMatchActive; }

	/** @brief Keeps the setup as lobby defaults but stops applying it. */
	void DeactivateSkirmishMatch() { bM_IsSkirmishMatchActive = false; }

protected:
    // Called on init when the music manager is setup and needs to be initialized.
    UFUNCTION(BlueprintImplementableEvent, Category="Music")
    void SetupMusicManager();

    virtual void Shutdown() override;

private:
	void ApplyPIEStartupOverrides();
	bool GetShouldApplyPIEStartupOverrides() const;

	/** Our persistent music player. */
	UPROPERTY()
	URTSMusicManager* MusicManager;

	/** @brief Loads developer audio settings and pushes the configured sound mix for runtime volume control. */
	void InitializeAudioSettings();

	/**
	 * @brief Ensures every audio type maps to an adjuster so per-channel volumes can be applied safely.
	 * @param SettingsSoundMix Sound mix that should include adjusters for every configured sound class.
	 * @param SoundClassesByType Map of audio type entries supplied by RTSAudioSettings.
	 */
	void EnsureSoundMixHasAudioClasses(
		USoundMix* SettingsSoundMix,
		const TMap<ERTSAudioType, TSoftObjectPtr<USoundClass>>& SoundClassesByType);

    void BeginLoadingScreen(const FString& MapName);

	/**
	 * @brief Ends a campaign operation that was left without returning to the world map (escape menu, main menu):
	 * its context and result are dropped as soon as a level loads that is neither its own nor the world map.
	 * @param MapName Level about to load, as PreLoadMap reports it.
	 */
	void DropCampaignOperationWhenLeavingItsLevel(const FString& MapName);

	/** @brief A launched skirmish stays active only for its own level and the faction selection on the way there. */
	void DropSkirmishMatchWhenLeavingItsLevel(const FString& MapName);
    void EndLoadingScreen(UWorld* LoadedWorld);

    void StopLoadingScreen();

    FTimerHandle LoadingScreenTimerHandle;

    // This is the map we start at, do not wait the extra seconds.
    bool bIsLoadingProfileMap;

	FCampaignGenerationSettings M_CampaignGenerationSettings;
	FRTSGameDifficulty M_SelectedGameDifficulty;
	bool bM_RestartWithNewDifficultyRequested = false;
	ERTSVehicleBalance M_VehicleBalance = ERTSVehicleBalance::Arcade;
	ERTSFaction M_PlayerFaction;
	// True when M_PlayerFaction came from the player's selection rather than dev settings, menus or tests.
	bool bM_IsPlayerFactionChosenByPlayer = false;
	ERTSCommander M_PlayerCommander;
	// Alpha 0 (the default) keeps every vehicle's camo exactly as authored.
	FLinearColor M_PlayerTeamColor = FLinearColor::Transparent;

	UPROPERTY()
	FWorldMissionContext M_WorldMissionContext;

	UPROPERTY()
	FWorldMissionResult M_WorldMissionResult;

	// Keeps the selected setup flow and destination alive across pre-game map transitions.
	UPROPERTY()
	FRTSPreGameLaunchRequest M_PreGameLaunchRequest;

	bool bM_AllowUnitVariantSelection = false;

	UPROPERTY()
	FSkirmishMatchSetup M_SkirmishMatchSetup;

	bool bM_IsSkirmishMatchActive = false;

};
