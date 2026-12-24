#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "RTS_Survival/Audio/Settings/RTSAudioType.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "RTSSettingsMenuSubsystem.generated.h"

class APlayerController;
class USoundClass;
class USoundMix;

UENUM(BlueprintType)
enum class ERTSWindowMode : uint8
{
	Fullscreen UMETA(DisplayName="Fullscreen"),
	WindowedFullscreen UMETA(DisplayName="Windowed Fullscreen"),
	Windowed UMETA(DisplayName="Windowed")
};

UENUM(BlueprintType)
enum class ERTSScalabilityQuality : uint8
{
	Low UMETA(DisplayName="Low"),
	Medium UMETA(DisplayName="Medium"),
	High UMETA(DisplayName="High"),
	Epic UMETA(DisplayName="Epic")
};

UENUM(BlueprintType)
enum class ERTSScalabilityGroup : uint8
{
	ViewDistance UMETA(DisplayName="View Distance"),
	Shadows UMETA(DisplayName="Shadows"),
	Textures UMETA(DisplayName="Textures"),
	Effects UMETA(DisplayName="Effects"),
	PostProcessing UMETA(DisplayName="Post Processing")
};

USTRUCT(BlueprintType)
struct FRTSScalabilityGroupSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSScalabilityQuality M_ViewDistance = ERTSScalabilityQuality::Epic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSScalabilityQuality M_Shadows = ERTSScalabilityQuality::Epic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSScalabilityQuality M_Textures = ERTSScalabilityQuality::Epic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSScalabilityQuality M_Effects = ERTSScalabilityQuality::Epic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSScalabilityQuality M_PostProcessing = ERTSScalabilityQuality::Epic;
};

USTRUCT(BlueprintType)
struct FRTSDisplaySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSWindowMode M_WindowMode = ERTSWindowMode::WindowedFullscreen;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	FIntPoint M_Resolution = FIntPoint(1920, 1080);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	bool bM_VSyncEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSScalabilityQuality M_OverallQuality = ERTSScalabilityQuality::Epic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	float M_FrameRateLimit = 0.0f;

	// Render resolution in percent of the window size; TSR upscales to the window.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	float M_RenderScalePercent = RTSGameUserSettingsRanges::DefaultRenderScalePercent;
};

USTRUCT(BlueprintType)
struct FRTSEnvironmentDetailSettings
{
	GENERATED_BODY()

	// Main slider; changing it overwrites the foliage and stone densities below.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	float M_EnvironmentDetailDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;

	// Drives grass.DensityScale (landscape grass types).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	float M_FoliageDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;

	// Drives foliage.DensityScale, which only the ground stone HISMs opt into.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	float M_StoneDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;

	// Drives rts.AmbientFx: how many dust devils may be alive around the camera. Not touched by the main slider.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSAmbientEffectsLevel M_AmbientEffectsLevel = ERTSAmbientEffectsLevel::Maximum;

	// Drives rts.Corpses: how many crew corpses stay on the battlefield. Not touched by the main slider.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSBattlefieldCorpsesLevel M_BattlefieldCorpsesLevel = ERTSBattlefieldCorpsesLevel::Some;

	// Drives rts.ImpactDecals: how many shell craters stay on the landscape (Off = none). Not touched by the main slider.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	ERTSImpactDecalsLevel M_ImpactDecalsLevel = ERTSImpactDecalsLevel::Some;
};

USTRUCT(BlueprintType)
struct FRTSGraphicsSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	FRTSDisplaySettings M_DisplaySettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	FRTSScalabilityGroupSettings M_ScalabilityGroups;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Graphics")
	FRTSEnvironmentDetailSettings M_EnvironmentDetailSettings;
};

USTRUCT(BlueprintType)
struct FRTSAudioSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_MasterVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_MusicVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_SfxAndWeaponsVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_VoicelinesVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_AnnouncerVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_TransmissionsAndCinematicsVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_UiVolume = RTSGameUserSettingsRanges::DefaultVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Audio")
	float M_AmbienceVolume = RTSGameUserSettingsRanges::DefaultVolume;
};

USTRUCT(BlueprintType)
struct FRTSControlSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Controls")
	float M_MouseSensitivity = RTSGameUserSettingsRanges::DefaultMouseSensitivity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Controls")
	bool bM_InvertYAxis = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Controls")
	float M_CameraMovementSpeedMultiplier = RTSGameUserSettingsRanges::DefaultCameraMovementSpeedMultiplier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Controls")
	float M_CameraPanSpeedMultiplier = RTSGameUserSettingsRanges::DefaultCameraPanSpeedMultiplier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Controls")
	bool bM_CameraShakeEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Controls")
	float M_CameraShakeMultiplier = RTSGameUserSettingsRanges::DefaultCameraShakeMultiplier;
};

USTRUCT(BlueprintType)
struct FRTSGameplaySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	bool bM_HideActionButtonHotkeys = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	bool bM_CheckUnitRangeOnHover = true;

	// Vehicle, building and squad info takeovers that pause the game to introduce a unit.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	bool bM_ShowInfoTakeovers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSPlayerHealthBarVisibilityStrategy M_OverwriteAllPlayerHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerTankHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerSquadHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerNomadicHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerBxpHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSPlayerHealthBarVisibilityStrategy M_PlayerAircraftHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSEnemyHealthBarVisibilityStrategy M_OverwriteAllEnemyHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyTankHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSEnemyHealthBarVisibilityStrategy M_EnemySquadHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyNomadicHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyBxpHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Gameplay")
	ERTSEnemyHealthBarVisibilityStrategy M_EnemyAircraftHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
};

USTRUCT(BlueprintType)
struct FRTSSettingsSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	FRTSGraphicsSettings M_GraphicsSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	FRTSAudioSettings M_AudioSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	FRTSControlSettings M_ControlSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	FRTSGameplaySettings M_GameplaySettings;
};

/**
 * @brief Central settings manager that widgets call to stage, apply, save, and revert runtime settings changes.
 *
 * The subsystem owns the pending settings state, applies it through UGameUserSettings, and keeps UI logic decoupled.
 */
UCLASS()
class URTSSettingsMenuSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category="Settings")
	void LoadSettings();

	UFUNCTION(BlueprintCallable, Category="Settings")
	bool GetCurrentSettingsValues(FRTSSettingsSnapshot& OutSettingsValues) const;

	UFUNCTION(BlueprintCallable, Category="Settings")
	bool GetPendingSettingsValues(FRTSSettingsSnapshot& OutSettingsValues) const;

	UFUNCTION(BlueprintCallable, Category="Settings")
	TArray<FIntPoint> GetSupportedResolutions() const;

	UFUNCTION(BlueprintCallable, Category="Settings")
	TArray<FString> GetSupportedResolutionLabels() const;

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingResolution(const FIntPoint& NewResolution);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingWindowMode(ERTSWindowMode NewWindowMode);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingVSyncEnabled(bool bNewVSyncEnabled);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingGraphicsQuality(ERTSScalabilityQuality NewGraphicsQuality);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingScalabilityGroupQuality(ERTSScalabilityGroup ScalabilityGroup, ERTSScalabilityQuality NewQuality);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingFrameRateLimit(float NewFrameRateLimit);

	/** @brief Render resolution in percent (50-100), snapped to 5 % steps. */
	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingRenderScalePercent(float NewRenderScalePercent);

	/** @brief Main environment detail slider: also overwrites the pending foliage and stone densities. */
	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingEnvironmentDetailDensity(float NewDensity);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingFoliageDensity(float NewDensity);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingStoneDensity(float NewDensity);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingAmbientEffectsLevel(ERTSAmbientEffectsLevel NewLevel);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingBattlefieldCorpsesLevel(ERTSBattlefieldCorpsesLevel NewLevel);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingImpactDecalsLevel(ERTSImpactDecalsLevel NewLevel);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingMasterVolume(float NewVolume);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingAudioVolume(ERTSAudioType AudioType, float NewVolume);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingMouseSensitivity(float NewMouseSensitivity);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingInvertYAxis(bool bNewInvertYAxis);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingCameraMovementSpeedMultiplier(float NewCameraMovementSpeedMultiplier);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingCameraPanSpeedMultiplier(float NewCameraPanSpeedMultiplier);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingCameraShakeEnabled(bool bNewCameraShakeEnabled);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingCameraShakeMultiplier(float NewCameraShakeMultiplier);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingHideActionButtonHotkeys(bool bNewHideActionButtonHotkeys);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingCheckUnitRangeOnHover(bool bNewCheckUnitRangeOnHover);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingShowInfoTakeovers(bool bNewShowInfoTakeovers);

	/**
	 * @brief Saves the info takeover switch at once, outside the menu's pending/apply flow: the takeover's "never
	 * show again" box must stick without an Apply, and a later Apply in the menu must not revert it.
	 * @param bNewShowInfoTakeovers False hides every later unit info takeover; game-mechanic field manuals still show.
	 */
	void SetShowInfoTakeoversImmediately(const bool bNewShowInfoTakeovers);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingOverwriteAllPlayerHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingPlayerTankHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingPlayerSquadHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingPlayerNomadicHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingPlayerBxpHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingPlayerAircraftHpBarStrat(ERTSPlayerHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingOverwriteAllEnemyHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingEnemyTankHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingEnemySquadHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingEnemyNomadicHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingEnemyBxpHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingEnemyAircraftHpBarStrat(ERTSEnemyHealthBarVisibilityStrategy NewStrategy);

	UFUNCTION(BlueprintCallable, Category="Settings")
	void ApplySettings();

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SaveSettings();

	UFUNCTION(BlueprintCallable, Category="Settings")
	void RevertSettings();

	UFUNCTION(BlueprintCallable, Category="Settings")
	void SetPendingSettingsToDefaults();

private:
	bool GetIsValidGameUserSettings() const;
	URTSGameUserSettings* GetGameUserSettingsChecked() const;

	void EnsureGameUserSettingsInstance();
	void CacheSupportedResolutions();
	void CacheSettingsSnapshots();
	void CacheAudioSettingsFromDeveloperSettings();
	void ResetPendingSettingsToCurrent();

	void ApplyPendingSettingsToGameUserSettings();
	void ApplyResolutionSettings();
	void ApplyNonResolutionSettings();
	void ApplyAudioSettings();
	void ApplyControlSettings();

	/**
	 * @brief Pushes the saved foliage / stone densities into grass.DensityScale and foliage.DensityScale, and the
	 * ambient effects level into rts.AmbientFx.
	 * Set at game-setting priority so a later scalability change cannot override the user's choice.
	 */
	void ApplyEnvironmentDetailSettings() const;
	void ApplyGameplaySettingsDiff(const FRTSGameplaySettings& PreviousSettings, const FRTSGameplaySettings& CurrentSettings);

	void ApplyAudioChannelVolume(ERTSAudioType AudioType, float VolumeToApply);
	bool TryGetSoundClassForAudioType(ERTSAudioType AudioType, TSoftObjectPtr<USoundClass>& OutSoundClass) const;
	void ApplyControlSettingsToPlayerController(APlayerController* PlayerControllerToApply) const;

	FRTSSettingsSnapshot BuildSnapshotFromSettings(const URTSGameUserSettings& GameUserSettings) const;

	/**
	 * @brief Applies a snapshot onto UGameUserSettings so staged values can be committed in one place.
	 * @param SnapshotToApply Settings snapshot staged by the menu subsystem.
	 * @param GameUserSettingsToApply Settings object that receives the staged values.
	 */
	void ApplySnapshotToSettings(const FRTSSettingsSnapshot& SnapshotToApply, URTSGameUserSettings& GameUserSettingsToApply);

	void AddSupportedResolutionUnique(const FIntPoint& ResolutionToAdd);

	/** @brief Orders the resolution list (and its labels) by pixel count so native is the first entry. */
	void SortSupportedResolutionsLargestFirst();

	ERTSScalabilityQuality GetScalabilityQualityFromLevel(int32 ScalabilityLevel) const;
	int32 GetLevelFromScalabilityQuality(ERTSScalabilityQuality ScalabilityQuality) const;
	EWindowMode::Type GetNativeWindowMode(ERTSWindowMode WindowMode) const;
	ERTSWindowMode GetMenuWindowMode(EWindowMode::Type WindowMode) const;

	// Stores the baseline input scales so mouse sensitivity can be applied as a multiplier without drifting each apply.
	UPROPERTY(Transient)
	float M_BaseYawScale = 1.0f;

	UPROPERTY(Transient)
	float M_BasePitchScale = 1.0f;

	UPROPERTY(Transient)
	bool bM_BaseInputScaleInitialised = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<URTSGameUserSettings> M_GameUserSettings;

	UPROPERTY(Transient)
	FRTSSettingsSnapshot M_CurrentSettings;

	UPROPERTY(Transient)
	FRTSSettingsSnapshot M_PendingSettings;

	UPROPERTY(Transient)
	TArray<FIntPoint> M_SupportedResolutions;

	UPROPERTY(Transient)
	TArray<FString> M_SupportedResolutionLabels;

	UPROPERTY(Transient)
	TSoftObjectPtr<USoundMix> M_SettingsSoundMix;

	UPROPERTY(Transient)
	TMap<ERTSAudioType, TSoftObjectPtr<USoundClass>> M_SoundClassesByType;
};
