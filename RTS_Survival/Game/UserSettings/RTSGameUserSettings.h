#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "Scalability.h"
#include "RTS_Survival/Game/UserSettings/GameplaySettings/HealthbarVisibilityStrategy/HealthBarVisibilityStrategy.h"
#include "RTS_Survival/Game/UserSettings/GraphicsSettings/AmbientEffectsLevel.h"
#include "RTS_Survival/Game/UserSettings/GraphicsSettings/BattlefieldCorpsesLevel.h"
#include "RTS_Survival/Game/UserSettings/GraphicsSettings/ImpactDecalsLevel.h"
#include "RTS_Survival/Subsystems/HotkeyProviderSubsystem/RTSHotkeyTypes.h"

#include "RTSGameUserSettings.generated.h"

namespace RTSGameUserSettingsRanges
{
	constexpr float MinVolume = 0.0f;
	constexpr float MaxVolume = 1.0f;
	constexpr float DefaultVolume = 1.0f;

	constexpr float MinMouseSensitivity = 0.1f;
	constexpr float MaxMouseSensitivity = 5.0f;
	constexpr float DefaultMouseSensitivity = 1.0f;

	constexpr float MinCameraMovementSpeedMultiplier = 0.5f;
	constexpr float MaxCameraMovementSpeedMultiplier = 2.0f;
	constexpr float DefaultCameraMovementSpeedMultiplier = 1.0f;

	constexpr float MinCameraPanSpeedMultiplier = 0.5f;
	constexpr float MaxCameraPanSpeedMultiplier = 2.0f;
	constexpr float DefaultCameraPanSpeedMultiplier = 1.0f;

	constexpr float MinCameraShakeMultiplier = 0.1f;
	constexpr float MaxCameraShakeMultiplier = 5.0f;
	constexpr float DefaultCameraShakeMultiplier = 1.0f;

	// Fraction of environment detail instances (landscape grass, ground stones) that are kept.
	constexpr float MinEnvironmentDensity = 0.0f;
	constexpr float MaxEnvironmentDensity = 1.0f;
	constexpr float DefaultEnvironmentDensity = 1.0f;

	// Render resolution in percent of the window size (sg.ResolutionQuality); TSR upscales the rest.
	constexpr float MinRenderScalePercent = 50.0f;
	constexpr float MaxRenderScalePercent = 100.0f;
	constexpr float DefaultRenderScalePercent = 100.0f;
	constexpr float RenderScaleStepPercent = 5.0f;
}

/**
 * @brief Stores and persists runtime settings so the escape menu can restore user choices every session.
 *
 * Designers read and tweak the values through the settings UI while this class keeps them synced to GameUserSettings.ini.
 */
UCLASS(config=GameUserSettings)
class URTSGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	/**
	 * @brief Returns the live RTS user settings singleton currently used by the engine.
	 * This does not force a disk reload; it returns the in-memory instance.
	 */
	static const URTSGameUserSettings* Get();
	static URTSGameUserSettings* GetMutable();

	/**
	 * @brief Returns the largest resolution the primary monitor shows without rescaling.
	 * Drivers also report GPU-scaled modes above the panel's native size; those look soft, so menus cap at this.
	 * @return The larger of the monitor's EDID native size and the desktop size, or zero when neither is known.
	 */
	static FIntPoint GetPrimaryMonitorMaxSharpResolution();

	/**
	 * @brief Whether a Windowed window of this client size fits inside the primary monitor's work area
	 * (desktop minus taskbar) with its title bar and borders.
	 * A window that does not fit gets squeezed by Windows and the game picture is scaled down (soft and squashed).
	 * @param ClientResolution Game resolution of the window.
	 * @return True when it fits, or when the work area is unknown.
	 */
	static bool GetDoesWindowedResolutionFitPrimaryMonitor(const FIntPoint& ClientResolution);

	/**
	 * @brief Switches a Windowed mode that does not fit the primary monitor to borderless fullscreen at the desktop
	 * resolution. Does not apply or save; the caller does.
	 * @return True when the window mode and resolution were changed.
	 */
	bool SnapWindowedModeThatDoesNotFit();

	/** @brief Render resolution in percent (50-100); 100 renders at the full window size. */
	float GetRenderScalePercent() const;

	/** @brief Clamps and snaps a render scale to the range and step the settings menu offers. */
	static float SnapRenderScalePercent(float RenderScalePercent);

	/** @brief Restores the native display resolution, Epic graphics, and project gameplay defaults. */
	virtual void SetToDefaults() override;

	/**
	 * @brief Pulls settings from config and normalizes them before the UI reads them.
	 * @param bForceReload Forces a fresh read from config instead of cached values.
	 */
	virtual void LoadSettings(bool bForceReload = false) override;

	/**
	 * @brief Applies runtime values so subsystems can safely consume them during play.
	 * @param bCheckForCommandLineOverrides Honors command line overrides when applying values.
	 */
	virtual void ApplySettings(bool bCheckForCommandLineOverrides) override;

	/**
	 * @brief Saves the current values so menu changes persist between sessions.
	 */
	virtual void SaveSettings() override;

	/** @brief Returns the volume used for the master audio channel in the settings menu. */
	float GetMasterVolume() const;

	/** @brief Returns the volume used for the music audio channel in the settings menu. */
	float GetMusicVolume() const;

	/** @brief Returns the volume used for the SFX audio channel in the settings menu. */
	float GetSfxAndWeaponsVolume() const;

	/** @brief Returns the volume used for the voicelines audio channel in the settings menu. */
	float GetVoicelinesVolume() const;

	/** @brief Returns the volume used for the announcer audio channel in the settings menu. */
	float GetAnnouncerVolume() const;

	/** @brief Returns the volume used for the transmissions and cinematics audio channel in the settings menu. */
	float GetTransmissionsAndCinematicsVolume() const;

	/** @brief Returns the volume used for the UI audio channel in the settings menu. */
	float GetUiVolume() const;

	/** @brief Returns the volume used for the map ambience audio channel in the settings menu. */
	float GetAmbienceVolume() const;

	/** @brief Returns the mouse sensitivity multiplier applied by the settings menu. */
	float GetMouseSensitivity() const;

	/** @brief Returns whether the settings menu should invert the vertical look direction. */
	bool GetInvertYAxis() const;

	/** @brief Returns the camera movement speed multiplier stored in the settings menu. */
	float GetCameraMovementSpeedMultiplier() const;

	/** @brief Returns the camera pan speed multiplier stored in the settings menu. */
	float GetCameraPanSpeedMultiplier() const;

	/** @brief Returns whether runtime camera shake should be played. */
	bool GetCameraShakeEnabled() const;

	/** @brief Returns the user camera shake intensity multiplier stored in the settings menu. */
	float GetCameraShakeMultiplier() const;

	/** @brief Returns whether action button hotkeys should be hidden in the action UI. */
	bool GetHideActionButtonHotkeys() const;

	/** @brief Returns whether hovering long enough over an actor should show its weapon range. */
	bool GetCheckUnitRangeOnHover() const;

	/** @brief Returns whether vehicle, building and squad info takeovers may pause the game to introduce a unit. */
	bool GetShowInfoTakeovers() const;

	/** @brief Returns the name other players see, empty until the player has chosen one. */
	const FString& GetPlayerName() const;

	/** @brief Writes the player name; RTSPlayerName::Save is the checked way in. */
	void SetPlayerName(const FString& NewPlayerName);

	/** @brief Writes the master volume value before clamping and saving. */
	void SetMasterVolume(const float NewMasterVolume);

	/** @brief Writes the music volume value before clamping and saving. */
	void SetMusicVolume(const float NewMusicVolume);

	/** @brief Writes the SFX volume value before clamping and saving. */
	void SetSfxAndWeaponsVolume(const float NewSfxAndWeaponsVolume);

	/** @brief Writes the voicelines volume value before clamping and saving. */
	void SetVoicelinesVolume(const float NewVoicelinesVolume);

	/** @brief Writes the announcer volume value before clamping and saving. */
	void SetAnnouncerVolume(const float NewAnnouncerVolume);

	/** @brief Writes the transmissions and cinematics volume value before clamping and saving. */
	void SetTransmissionsAndCinematicsVolume(const float NewTransmissionsAndCinematicsVolume);

	/** @brief Writes the UI volume value before clamping and saving. */
	void SetUiVolume(const float NewUiVolume);

	/** @brief Writes the ambience volume value before clamping and saving. */
	void SetAmbienceVolume(const float NewAmbienceVolume);

	/** @brief Writes the mouse sensitivity multiplier before clamping and saving. */
	void SetMouseSensitivity(const float NewMouseSensitivity);

	/** @brief Writes the invert setting so input code can flip vertical control direction. */
	void SetInvertYAxis(const bool bNewInvertYAxis);

	/** @brief Writes the camera movement speed multiplier before clamping and saving. */
	void SetCameraMovementSpeedMultiplier(const float NewCameraMovementSpeedMultiplier);

	/** @brief Writes the camera pan speed multiplier before clamping and saving. */
	void SetCameraPanSpeedMultiplier(const float NewCameraPanSpeedMultiplier);

	/** @brief Writes whether runtime camera shake should be played. */
	void SetCameraShakeEnabled(bool bNewCameraShakeEnabled);

	/** @brief Writes the camera shake intensity multiplier before clamping and saving. */
	void SetCameraShakeMultiplier(float NewCameraShakeMultiplier);

	/** @brief Writes the setting that hides action button hotkeys in the action UI. */
	void SetHideActionButtonHotkeys(const bool bNewHideActionButtonHotkeys);

	/** @brief Writes the unit hover range indicator setting. */
	void SetCheckUnitRangeOnHover(const bool bNewCheckUnitRangeOnHover);

	/** @brief Writes whether unit info takeovers are shown; their "never show again" box and the settings menu share it. */
	void SetShowInfoTakeovers(const bool bNewShowInfoTakeovers);

	/** @brief Returns the overall environment detail density the menu shows as the main slider. */
	float GetEnvironmentDetailDensity() const;

	/** @brief Returns the fraction of landscape grass foliage that is kept. */
	float GetFoliageDensity() const;

	/** @brief Returns the fraction of scattered ground stones that is kept. */
	float GetStoneDensity() const;

	/** @brief Writes the overall environment detail density before clamping and saving. */
	void SetEnvironmentDetailDensity(const float NewEnvironmentDetailDensity);

	/** @brief Writes the landscape grass foliage density before clamping and saving. */
	void SetFoliageDensity(const float NewFoliageDensity);

	/** @brief Writes the ground stone density before clamping and saving. */
	void SetStoneDensity(const float NewStoneDensity);

	/** @brief Returns how many ambient landscape effects (dust devils) may be alive around the camera. */
	ERTSAmbientEffectsLevel GetAmbientEffectsLevel() const;

	/** @brief Writes the ambient landscape effects level before saving. */
	void SetAmbientEffectsLevel(const ERTSAmbientEffectsLevel NewAmbientEffectsLevel);

	/** @brief Returns how many crew corpses may stay on the battlefield at once. */
	ERTSBattlefieldCorpsesLevel GetBattlefieldCorpsesLevel() const;

	/** @brief Writes the battlefield corpses level before saving. */
	void SetBattlefieldCorpsesLevel(const ERTSBattlefieldCorpsesLevel NewBattlefieldCorpsesLevel);

	/** @brief Returns how many shell craters may stay on the landscape at once (Off for none). */
	ERTSImpactDecalsLevel GetImpactDecalsLevel() const;

	/** @brief Writes the shell crater level before saving. */
	void SetImpactDecalsLevel(const ERTSImpactDecalsLevel NewImpactDecalsLevel);


	/** @brief Returns saved single-key overrides so controllers can restore remaps during startup. */
	const TArray<FRTSSavedKeyBinding>& GetSavedKeyBindings() const;

	/** @brief Returns saved chorded overrides so controllers can restore modifier hotkeys during startup. */
	const TArray<FRTSSavedChordedKeyBinding>& GetSavedChordedKeyBindings() const;

	/**
	 * @brief Stores the last chosen single key for an action in a specific editable context.
	 * @param ContextName Mapping context asset name used to avoid applying overrides to the wrong IMC.
	 * @param ActionName Input action asset name being persisted.
	 * @param Key New key to restore; invalid means the action stays unbound.
	 */
	void SaveKeyBindingOverride(const FName& ContextName, const FName& ActionName, const FKey& Key);

	void RemoveKeyBindingOverride(const FName& ContextName, const FName& ActionName);

	/**
	 * @brief Stores the last chosen modifier chord for an action in a specific editable context.
	 * @param ContextName Mapping context asset name used to avoid applying overrides to the wrong IMC.
	 * @param ActionName Input action asset name being persisted.
	 * @param Hotkey Modifier/key pair to restore; invalid means the action stays unbound.
	 */
	void SaveChordedKeyBindingOverride(
		const FName& ContextName, const FName& ActionName, const FRTSModifierHotkey& Hotkey);

	void RemoveChordedKeyBindingOverride(const FName& ContextName, const FName& ActionName);

	/** @brief Returns the saved player health bar visibility override. */
	ERTSPlayerHealthBarVisibilityStrategy GetOverwriteAllPlayerHpBarStrat() const;

	/** @brief Returns the saved player tank health bar visibility strategy. */
	ERTSPlayerHealthBarVisibilityStrategy GetPlayerTankHpBarStrat() const;

	/** @brief Returns the saved player squad health bar visibility strategy. */
	ERTSPlayerHealthBarVisibilityStrategy GetPlayerSquadHpBarStrat() const;

	/** @brief Returns the saved player nomadic health bar visibility strategy. */
	ERTSPlayerHealthBarVisibilityStrategy GetPlayerNomadicHpBarStrat() const;

	/** @brief Returns the saved player building expansion health bar visibility strategy. */
	ERTSPlayerHealthBarVisibilityStrategy GetPlayerBxpHpBarStrat() const;

	/** @brief Returns the saved player aircraft health bar visibility strategy. */
	ERTSPlayerHealthBarVisibilityStrategy GetPlayerAircraftHpBarStrat() const;

	/** @brief Returns the saved enemy health bar visibility override. */
	ERTSEnemyHealthBarVisibilityStrategy GetOverwriteAllEnemyHpBarStrat() const;

	/** @brief Returns the saved enemy tank health bar visibility strategy. */
	ERTSEnemyHealthBarVisibilityStrategy GetEnemyTankHpBarStrat() const;

	/** @brief Returns the saved enemy squad health bar visibility strategy. */
	ERTSEnemyHealthBarVisibilityStrategy GetEnemySquadHpBarStrat() const;

	/** @brief Returns the saved enemy nomadic health bar visibility strategy. */
	ERTSEnemyHealthBarVisibilityStrategy GetEnemyNomadicHpBarStrat() const;

	/** @brief Returns the saved enemy building expansion health bar visibility strategy. */
	ERTSEnemyHealthBarVisibilityStrategy GetEnemyBxpHpBarStrat() const;

	/** @brief Returns the saved enemy aircraft health bar visibility strategy. */
	ERTSEnemyHealthBarVisibilityStrategy GetEnemyAircraftHpBarStrat() const;

	/** @brief Stores the player health bar visibility override. */
	void SetOverwriteAllPlayerHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the player tank health bar visibility strategy. */
	void SetPlayerTankHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the player squad health bar visibility strategy. */
	void SetPlayerSquadHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the player nomadic health bar visibility strategy. */
	void SetPlayerNomadicHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the player building expansion health bar visibility strategy. */
	void SetPlayerBxpHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the player aircraft health bar visibility strategy. */
	void SetPlayerAircraftHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the enemy health bar visibility override. */
	void SetOverwriteAllEnemyHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the enemy tank health bar visibility strategy. */
	void SetEnemyTankHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the enemy squad health bar visibility strategy. */
	void SetEnemySquadHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the enemy nomadic health bar visibility strategy. */
	void SetEnemyNomadicHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the enemy building expansion health bar visibility strategy. */
	void SetEnemyBxpHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	/** @brief Stores the enemy aircraft health bar visibility strategy. */
	void SetEnemyAircraftHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	/**
	 * @brief Returns the current scalability group values so the settings menu can mirror the live engine state.
	 */
	Scalability::FQualityLevels GetQualityLevels() const;

	/**
	 * @brief Pushes new scalability values so the engine applies group-level quality changes.
	 * @param NewQualityLevels Group quality levels built from the menu selection.
	 */
	void SetQualityLevels(const Scalability::FQualityLevels& NewQualityLevels);

private:
	/**
	 * @brief Snaps a saved resolution above the monitor's native size back to the desktop size.
	 * Runs before the game window is created, so the window opens at the corrected size.
	 */
	void SnapOversizedSavedResolution();

	/**
	 * @brief Startup pass of SnapWindowedModeThatDoesNotFit: also corrects the window size already requested from
	 * the raw ini, and saves.
	 */
	void SnapSavedWindowedModeThatDoesNotFit();

	void ApplyCustomSettingClamps();
	void ApplyEnvironmentDensityClamps();
	static void ClampEnvironmentDensity(float& DensityToClamp, const TCHAR* DensityName);

	UPROPERTY(config)
	float M_MasterVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_MusicVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_SfxAndWeaponsVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_VoicelinesVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_AnnouncerVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_TransmissionsAndCinematicsVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_UiVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_AmbienceVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(config)
	float M_MouseSensitivity = RTSGameUserSettingsRanges::DefaultMouseSensitivity;

	UPROPERTY(config)
	bool bM_InvertYAxis = false;

	UPROPERTY(config)
	float M_CameraMovementSpeedMultiplier = RTSGameUserSettingsRanges::DefaultCameraMovementSpeedMultiplier;

	UPROPERTY(config)
	float M_CameraPanSpeedMultiplier = RTSGameUserSettingsRanges::DefaultCameraPanSpeedMultiplier;

	UPROPERTY(config)
	bool bM_CameraShakeEnabled = true;

	UPROPERTY(config)
	float M_CameraShakeMultiplier = RTSGameUserSettingsRanges::DefaultCameraShakeMultiplier;

	UPROPERTY(config)
	bool bM_HideActionButtonHotkeys = false;

	UPROPERTY(config)
	bool bM_CheckUnitRangeOnHover = true;

	// One switch for the unit info takeovers (vehicles, squads, later buildings); game-mechanic field manuals ignore it.
	UPROPERTY(config)
	bool bM_ShowInfoTakeovers = true;

	// Not a preference: restoring the default settings keeps it.
	UPROPERTY(config)
	FString M_PlayerName;

	UPROPERTY(config)
	float M_EnvironmentDetailDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;

	UPROPERTY(config)
	float M_FoliageDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;

	UPROPERTY(config)
	float M_StoneDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;

	UPROPERTY(config)
	ERTSAmbientEffectsLevel M_AmbientEffectsLevel = ERTSAmbientEffectsLevel::Maximum;

	UPROPERTY(config)
	ERTSBattlefieldCorpsesLevel M_BattlefieldCorpsesLevel = ERTSBattlefieldCorpsesLevel::Some;

	UPROPERTY(config)
	ERTSImpactDecalsLevel M_ImpactDecalsLevel = ERTSImpactDecalsLevel::Some;

	UPROPERTY(config)
	TArray<FRTSSavedKeyBinding> M_SavedKeyBindings;

	UPROPERTY(config)
	TArray<FRTSSavedChordedKeyBinding> M_SavedChordedKeyBindings;

	UPROPERTY(config)
	ERTSPlayerHealthBarVisibilityStrategy M_OverwriteAllPlayerHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerTankHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerSquadHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerNomadicHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerBxpHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerAircraftHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSEnemyHealthBarVisibilityStrategy M_OverwriteAllEnemyHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyTankHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSEnemyHealthBarVisibilityStrategy M_EnemySquadHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyNomadicHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyBxpHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(config)
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyAircraftHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
};
