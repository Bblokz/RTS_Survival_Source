#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/Subsystems/SettingsMenuSubsystem/RTSSettingsMenuSubsystem.h"
#include "Types/SlateEnums.h"

#include "W_EscapeMenuSettings.generated.h"

class ACPPController;
class UBackgroundBlur;
class UButton;
class UCheckBox;
class UComboBoxString;
class UHorizontalBox;
class UMainGameUI;
class UOverlay;
class URichTextBlock;
class USizeBox;
class USlider;
class UVerticalBox;
class UWidgetSwitcher;

/**
 * @brief Holds designer-facing text keys for the graphics settings section.
 *
 * Populate these with localization keys so the menu can replace labels without editing layout code.
 */
USTRUCT(BlueprintType)
struct FEscapeMenuSettingsGraphicsText
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_HeaderText = FText::FromString(TEXT("SETTINGS_GRAPHICS_HEADER"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_WindowModeLabelText = FText::FromString(TEXT("SETTINGS_WINDOW_MODE_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_ResolutionLabelText = FText::FromString(TEXT("SETTINGS_RESOLUTION_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_VSyncLabelText = FText::FromString(TEXT("SETTINGS_VSYNC_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_OverallQualityLabelText = FText::FromString(TEXT("SETTINGS_OVERALL_QUALITY_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_ViewDistanceLabelText = FText::FromString(TEXT("SETTINGS_VIEW_DISTANCE_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_ShadowsLabelText = FText::FromString(TEXT("SETTINGS_SHADOWS_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_TexturesLabelText = FText::FromString(TEXT("SETTINGS_TEXTURES_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EffectsLabelText = FText::FromString(TEXT("SETTINGS_EFFECTS_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_PostProcessingLabelText = FText::FromString(TEXT("SETTINGS_POST_PROCESSING_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_FrameRateLimitLabelText = FText::FromString(TEXT("SETTINGS_FRAME_RATE_LIMIT_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnvironmentDetailLabelText = FText::FromString(TEXT("<Text_Armor>Environment Detail</>"));

	// {0} is the render resolution in percent.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_RenderScaleLabelFormat = FText::FromString(TEXT("<Text_Armor>Render Resolution {0}%</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnvironmentAdvancedShowText = FText::FromString(TEXT("<Text_Armor>Advanced +</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnvironmentAdvancedHideText = FText::FromString(TEXT("<Text_Armor>Advanced -</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_FoliageDensityLabelText = FText::FromString(TEXT("<Text_Armor>Foliage</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_StoneDensityLabelText = FText::FromString(TEXT("<Text_Armor>Stones</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_AmbientEffectsLabelText = FText::FromString(TEXT("<Text_Armor>Ambient Effects</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_BattlefieldCorpsesLabelText = FText::FromString(TEXT("<Text_Armor>Battlefield Corpses</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_ImpactDecalsLabelText = FText::FromString(TEXT("<Text_Armor>Shell Craters</>"));
};

/**
 * @brief Holds designer-facing text keys for the audio settings section.
 *
 * Update these values in Blueprint to localize or rename audio labels without touching C++ logic.
 */
USTRUCT(BlueprintType)
struct FEscapeMenuSettingsAudioText
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_HeaderText = FText::FromString(TEXT("SETTINGS_AUDIO_HEADER"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_MasterVolumeLabelText = FText::FromString(TEXT("SETTINGS_MASTER_VOLUME_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_MusicVolumeLabelText = FText::FromString(TEXT("SETTINGS_MUSIC_VOLUME_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_SfxVolumeLabelText = FText::FromString(TEXT("SETTINGS_SFX_VOLUME_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_VoicelinesVolumeLabelText = FText::FromString(TEXT("SETTINGS_VOICELINES_VOLUME_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_AnnouncerVolumeLabelText = FText::FromString(TEXT("SETTINGS_ANNOUNCER_VOLUME_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_TransmissionsAndCinematicsVolumeLabelText = FText::FromString(TEXT("SETTINGS_TRANSMISSIONS_CINEMATICS_VOLUME_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_UiVolumeLabelText = FText::FromString(TEXT("SETTINGS_UI_VOLUME_LABEL"));

	// Shown as it is: the Widget Blueprint overrides the keys above with rich text in the Text_Armor style, a new entry
	// keeps its C++ default until it is set there.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_AmbienceVolumeLabelText = FText::FromString(TEXT("<Text_Armor>Ambience Volume</>"));
};

/**
 * @brief Holds designer-facing text keys for the controls settings section.
 *
 * Keeping these in a struct makes it easy to swap label wording for different control schemes.
 */
USTRUCT(BlueprintType)
struct FEscapeMenuSettingsControlsText
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_HeaderText = FText::FromString(TEXT("SETTINGS_CONTROLS_HEADER"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_MouseSensitivityLabelText = FText::FromString(TEXT("SETTINGS_MOUSE_SENSITIVITY_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_CameraMovementSpeedMultiplierLabelText = FText::FromString(TEXT("SETTINGS_CAMERA_MOVEMENT_SPEED_MULTIPLIER_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_CameraPanSpeedMultiplierLabelText = FText::FromString(TEXT("SETTINGS_CAMERA_PAN_SPEED_MULTIPLIER_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_CameraShakeEnabledLabelText = FText::FromString(TEXT("SETTINGS_CAMERA_SHAKE_ENABLED_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_CameraShakeMultiplierLabelText = FText::FromString(TEXT("SETTINGS_CAMERA_SHAKE_MULTIPLIER_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_InvertYAxisLabelText = FText::FromString(TEXT("SETTINGS_INVERT_Y_AXIS_LABEL"));
};

/**
 * @brief Holds designer-facing text keys for the gameplay settings section.
 *
 * Gameplay labels can be localized without touching logic by overriding these in Blueprint.
 */
USTRUCT(BlueprintType)
struct FEscapeMenuSettingsGameplayText
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_HeaderText = FText::FromString(TEXT("SETTINGS_GAMEPLAY_HEADER"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_HideActionButtonHotkeysLabelText = FText::FromString(TEXT("SETTINGS_HIDE_ACTION_BUTTON_HOTKEYS_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_HoverRangeIndicatorLabelText = FText::FromString(TEXT("<Text_Armor>Show unit range on Hover</>"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_OverwriteAllPlayerHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_OVERWRITE_PLAYER_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_PlayerTankHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_PLAYER_TANK_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_PlayerSquadHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_PLAYER_SQUAD_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_PlayerNomadicHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_PLAYER_NOMADIC_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_PlayerBxpHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_PLAYER_BXP_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_PlayerAircraftHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_PLAYER_AIRCRAFT_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_OverwriteAllEnemyHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_OVERWRITE_ENEMY_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnemyTankHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_ENEMY_TANK_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnemySquadHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_ENEMY_SQUAD_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnemyNomadicHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_ENEMY_NOMADIC_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnemyBxpHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_ENEMY_BXP_LABEL"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_EnemyAircraftHpBarLabelText = FText::FromString(TEXT("SETTINGS_HP_BAR_ENEMY_AIRCRAFT_LABEL"));
};

/**
 * @brief Holds the apply/back button text so designers can relabel the footer actions.
 */
USTRUCT(BlueprintType)
struct FEscapeMenuSettingsButtonText
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_ApplyButtonText = FText::FromString(TEXT("SETTINGS_APPLY_BUTTON"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_SetDefaultsButtonText = FText::FromString(TEXT("SETTINGS_DEFAULTS_BUTTON"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Text")
	FText M_BackOrCancelButtonText = FText::FromString(TEXT("SETTINGS_BACK_OR_CANCEL_BUTTON"));
};

namespace EscapeMenuSettingsDefaults
{
	constexpr float FrameRateLimitMin = 35.f;
	constexpr float FrameRateLimitMax = 240.0f;
	constexpr float ExtraLeftPadding = 10.0f;
}

/**
 * @brief Defines the slider ranges so designers can tune min/max limits without code edits.
 */
USTRUCT(BlueprintType)
struct FEscapeMenuSettingsSliderRanges
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_FrameRateLimitMin = EscapeMenuSettingsDefaults::FrameRateLimitMin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_FrameRateLimitMax = EscapeMenuSettingsDefaults::FrameRateLimitMax;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_MouseSensitivityMin = RTSGameUserSettingsRanges::MinMouseSensitivity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_MouseSensitivityMax = RTSGameUserSettingsRanges::MaxMouseSensitivity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_CameraMovementSpeedMultiplierMin = RTSGameUserSettingsRanges::MinCameraMovementSpeedMultiplier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_CameraMovementSpeedMultiplierMax = RTSGameUserSettingsRanges::MaxCameraMovementSpeedMultiplier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_CameraPanSpeedMultiplierMin = RTSGameUserSettingsRanges::MinCameraPanSpeedMultiplier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_CameraPanSpeedMultiplierMax = RTSGameUserSettingsRanges::MaxCameraPanSpeedMultiplier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_CameraShakeMultiplierMin = RTSGameUserSettingsRanges::MinCameraShakeMultiplier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings|Sliders")
	float M_CameraShakeMultiplierMax = RTSGameUserSettingsRanges::MaxCameraShakeMultiplier;
};

struct FEscapeMenuSettingsSectionButtonPadding
{
	FMargin M_GameplayPadding;
	FMargin M_GraphicsPadding;
	FMargin M_AudioPadding;
	FMargin M_ControlsPadding;
};

/**
 * @brief Fullscreen escape settings menu that binds Blueprint-authored widgets to settings runtime logic.
 *
 * Designers own the widget tree in Blueprint while C++ populates options, binds callbacks, and stages settings changes.
 */
UCLASS()
class UW_EscapeMenuSettings : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Provides the owning controller so the menu can drive gameplay state changes.
	 * @param NewPlayerController Player controller that owns the settings menu.
	 */
	void SetPlayerController(ACPPController* NewPlayerController);
	void NotifyMenuOpened();

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;

	UFUNCTION(BlueprintImplementableEvent, Category="Settings|Events")
	void BP_OnOpenMenu();

	UFUNCTION(BlueprintImplementableEvent, Category="Settings|Events")
	void BP_OnSettingsMenuChange(int32 Index);

private:
	void CacheSettingsSubsystem();
	void RefreshControlsFromSubsystem();

	void PopulateComboBoxOptions();
	void PopulateWindowModeOptions();
	void PopulateResolutionOptions();
	void PopulateQualityOptions();
	void PopulateQualityOptionsForComboBox(UComboBoxString* ComboBoxToPopulate) const;
	// Disabled, Low, Medium, Maximum in ERTSAmbientEffectsLevel order.
	void PopulateAmbientEffectsOptions();
	void PopulateGameplayOptions();
	void PopulateVisibilityOptionsForComboBox(UComboBoxString* ComboBoxToPopulate, const TArray<FText>& OptionTexts) const;
	void SetPlayerHealthBarStrategySelection(UComboBoxString* ComboBoxToSelect, ERTSPlayerHealthBarVisibilityStrategy Strategy) const;
	void SetEnemyHealthBarStrategySelection(UComboBoxString* ComboBoxToSelect, ERTSEnemyHealthBarVisibilityStrategy Strategy) const;
	void ApplyOverwriteAllPlayerHealthBarStrategy(ERTSPlayerHealthBarVisibilityStrategy Strategy);
	void ApplyOverwriteAllEnemyHealthBarStrategy(ERTSEnemyHealthBarVisibilityStrategy Strategy);

	void EnsureWindowModeOptionTexts();
	void EnsureQualityOptionTexts();
	void UpdateAllRichTextBlocks();

	void InitialiseControlsFromSnapshot(const FRTSSettingsSnapshot& SettingsSnapshot);
	void InitialiseGraphicsControls(const FRTSGraphicsSettings& GraphicsSettings);
	void InitialiseGraphicsDisplayControls(const FRTSDisplaySettings& DisplaySettings);
	void InitialiseGraphicsScalabilityControls(const FRTSScalabilityGroupSettings& ScalabilityGroups);
	void InitialiseGraphicsFrameRateControl(const FRTSDisplaySettings& DisplaySettings);
	void InitialiseGraphicsEnvironmentDetailControls(const FRTSEnvironmentDetailSettings& EnvironmentDetailSettings);
	void UpdateEnvironmentDetailTexts();

	/** @brief Shows or hides the per-category density sliders under the main environment detail slider. */
	void SetEnvironmentAdvancedExpanded(bool bExpanded);
	void InitialiseAudioControls(const FRTSAudioSettings& AudioSettings);
	void InitialiseControlSettingsControls(const FRTSControlSettings& ControlSettings);
	void InitialiseGameplayControls(const FRTSGameplaySettings& GameplaySettings);

	/**
	 * @brief Applies slider min/max bounds so designer ranges stay enforced at runtime.
	 * @param SliderToConfigure Slider widget that receives the bounds.
	 * @param MinValue Minimum value to expose to the player.
	 * @param MaxValue Maximum value to expose to the player.
	 */
	void SetSliderRange(USlider* SliderToConfigure, float MinValue, float MaxValue) const;

	/**
	 * @brief Selects a combo option that matches the provided quality enum.
	 * @param ComboBoxToSelect Combo box that hosts the quality options.
	 * @param QualityToSelect Quality enum to map into the combo selection.
	 */
	void SetQualityComboSelection(UComboBoxString* ComboBoxToSelect, ERTSScalabilityQuality QualityToSelect) const;

	/**
	 * @brief Clamps the requested index so UI queries never access an out-of-range option.
	 * @param DesiredIndex Index the caller wants to use.
	 * @param OptionCount Total available options in the list.
	 * @return A safe index that is guaranteed to be within the option array.
	 */
	int32 GetClampedOptionIndex(int32 DesiredIndex, int32 OptionCount) const;

	/**
	 * @brief Formats a resolution label for combo box display.
	 * @param Resolution Resolution pair used to build the label.
	 * @return Text label for the resolution, e.g. 1920x1080.
	 */
	FString BuildResolutionLabel(const FIntPoint& Resolution) const;

	/**
	 * @brief Finds a resolution in the cached list so the UI can sync the current selection.
	 * @param Resolution Resolution value to search for.
	 * @return Index into the supported resolutions array, or INDEX_NONE when missing.
	 */
	int32 FindResolutionIndex(const FIntPoint& Resolution) const;

	void BindButtonCallbacks();
	void BindApplyButton();
	void BindSetDefaultsButton();
	void BindBackOrCancelButton();
	void BindSettingCallbacks();
	void BindGraphicsSettingCallbacks();
	void BindEnvironmentDetailCallbacks();
	void BindAudioSettingCallbacks();
	void BindControlSettingCallbacks();
	void BindGameplaySettingCallbacks();
	void BindSettingsSectionButtons();

	void CacheSettingsSectionButtonPadding();
	void ApplySettingsSectionSelection(int32 NewIndex);
	void UpdateSettingsSectionButtonPadding(int32 SelectedIndex);
	FMargin BuildSelectedButtonPadding(const FMargin& BasePadding) const;
	FMargin GetButtonSlotPadding(const UButton* Button) const;
	void SetButtonSlotPadding(UButton* Button, const FMargin& NewPadding) const;

	bool GetIsValidPlayerController() const;
	bool GetIsValidMainGameUI() const;
	bool GetIsValidSettingsSubsystem() const;

	bool GetIsValidRootOverlay() const;
	bool GetIsValidBackgroundBlurFullscreen() const;
	bool GetIsValidSizeBoxMenuRoot() const;
	bool GetIsValidVerticalBoxMenuRoot() const;
	bool GetIsValidVerticalBoxSections() const;
	bool GetIsValidHorizontalBoxFooterButtons() const;
	bool GetIsValidSettingsSwitch() const;
	bool GetIsValidButtonGameplaySettings() const;
	bool GetIsValidButtonGraphicsSettings() const;
	bool GetIsValidButtonAudioSettings() const;
	bool GetIsValidButtonControlSettings() const;

	bool GetIsValidVerticalBoxGraphicsSection() const;
	bool GetIsValidVerticalBoxAudioSection() const;
	bool GetIsValidVerticalBoxControlsSection() const;
	bool GetIsValidVerticalBoxGameplaySection() const;

	bool GetIsValidTextGraphicsHeader() const;
	bool GetIsValidTextWindowModeLabel() const;
	bool GetIsValidTextResolutionLabel() const;
	bool GetIsValidTextVSyncLabel() const;
	bool GetIsValidTextOverallQualityLabel() const;
	bool GetIsValidTextViewDistanceLabel() const;
	bool GetIsValidTextShadowsLabel() const;
	bool GetIsValidTextTexturesLabel() const;
	bool GetIsValidTextEffectsLabel() const;
	bool GetIsValidTextPostProcessingLabel() const;
	bool GetIsValidTextFrameRateLimitLabel() const;

	bool GetIsValidComboWindowMode() const;
	bool GetIsValidComboResolution() const;
	bool GetIsValidCheckVSync() const;
	bool GetIsValidComboOverallQuality() const;
	bool GetIsValidComboViewDistanceQuality() const;
	bool GetIsValidComboShadowsQuality() const;
	bool GetIsValidComboTexturesQuality() const;
	bool GetIsValidComboEffectsQuality() const;
	bool GetIsValidComboPostProcessingQuality() const;
	bool GetIsValidSliderFrameRateLimit() const;

	bool GetIsValidTextEnvironmentDetailLabel() const;
	bool GetIsValidSliderEnvironmentDetail() const;
	bool GetIsValidButtonEnvironmentAdvanced() const;
	bool GetIsValidTextEnvironmentAdvancedLabel() const;
	bool GetIsValidVerticalBoxEnvironmentAdvanced() const;
	bool GetIsValidTextFoliageDensityLabel() const;
	bool GetIsValidSliderFoliageDensity() const;
	bool GetIsValidTextStoneDensityLabel() const;
	bool GetIsValidSliderStoneDensity() const;
	bool GetIsValidTextAmbientEffectsLabel() const;
	bool GetIsValidComboAmbientEffects() const;

	bool GetIsValidTextAudioHeader() const;
	bool GetIsValidTextMasterVolumeLabel() const;
	bool GetIsValidTextMusicVolumeLabel() const;
	bool GetIsValidTextSfxVolumeLabel() const;
	bool GetIsValidTextVoicelinesVolumeLabel() const;
	bool GetIsValidTextAnnouncerVolumeLabel() const;
	bool GetIsValidTextTransmissionsAndCinematicsVolumeLabel() const;
	bool GetIsValidTextUiVolumeLabel() const;
	bool GetIsValidSliderMasterVolume() const;
	bool GetIsValidSliderMusicVolume() const;
	bool GetIsValidSliderSfxVolume() const;
	bool GetIsValidSliderVoicelinesVolume() const;
	bool GetIsValidSliderAnnouncerVolume() const;
	bool GetIsValidSliderTransmissionsAndCinematicsVolume() const;
	bool GetIsValidSliderUiVolume() const;
	// The ambience slider is optional in the Widget Blueprint: no error without it, the volume then stays at its saved value.
	bool GetHasAmbienceVolumeSlider() const;
	bool GetHasRenderScaleSlider() const;

	bool GetIsValidTextControlsHeader() const;
	bool GetIsValidTextMouseSensitivityLabel() const;
	bool GetIsValidTextCameraMovementSpeedMultiplierLabel() const;
	bool GetIsValidTextCameraPanSpeedMultiplierLabel() const;
	bool GetIsValidTextCameraShakeEnabledLabel() const;
	bool GetIsValidTextCameraShakeMultiplierLabel() const;
	bool GetIsValidTextInvertYAxisLabel() const;
	bool GetIsValidSliderMouseSensitivity() const;
	bool GetIsValidSliderCameraMovementSpeedMultiplier() const;
	bool GetIsValidSliderCameraPanSpeedMultiplier() const;
	bool GetIsValidCheckCameraShakeEnabled() const;
	bool GetIsValidSliderCameraShakeMultiplier() const;
	bool GetIsValidCheckInvertYAxis() const;

	bool GetIsValidTextGameplayHeader() const;
	bool GetIsValidTextHideActionButtonHotkeysLabel() const;
	bool GetIsValidHoverRangeIndicatorText() const;
	bool GetIsValidTextOverwriteAllPlayerHpBarLabel() const;
	bool GetIsValidTextPlayerTankHpBarLabel() const;
	bool GetIsValidTextPlayerSquadHpBarLabel() const;
	bool GetIsValidTextPlayerNomadicHpBarLabel() const;
	bool GetIsValidTextPlayerBxpHpBarLabel() const;
	bool GetIsValidTextPlayerAircraftHpBarLabel() const;
	bool GetIsValidTextOverwriteAllEnemyHpBarLabel() const;
	bool GetIsValidTextEnemyTankHpBarLabel() const;
	bool GetIsValidTextEnemySquadHpBarLabel() const;
	bool GetIsValidTextEnemyNomadicHpBarLabel() const;
	bool GetIsValidTextEnemyBxpHpBarLabel() const;
	bool GetIsValidTextEnemyAircraftHpBarLabel() const;

	bool GetIsValidComboOverwriteAllPlayerHpBarStrat() const;
	bool GetIsValidComboPlayerTankHpBarStrat() const;
	bool GetIsValidComboPlayerSquadHpBarStrat() const;
	bool GetIsValidComboPlayerNomadicHpBarStrat() const;
	bool GetIsValidComboPlayerBxpHpBarStrat() const;
	bool GetIsValidComboPlayerAircraftHpBarStrat() const;
	bool GetIsValidComboOverwriteAllEnemyHpBarStrat() const;
	bool GetIsValidComboEnemyTankHpBarStrat() const;
	bool GetIsValidComboEnemySquadHpBarStrat() const;
	bool GetIsValidComboEnemyNomadicHpBarStrat() const;
	bool GetIsValidComboEnemyBxpHpBarStrat() const;
	bool GetIsValidComboEnemyAircraftHpBarStrat() const;

	bool GetIsValidCheckHideActionButtonHotkeys() const;
	bool GetIsValidCheckUnitRangeOnHover() const;
	bool GetIsValidCheckShowInfoTakeovers() const;

	bool GetIsValidButtonApply() const;
	bool GetIsValidButtonSetDefaults() const;
	bool GetIsValidButtonBackOrCancel() const;
	bool GetIsValidTextApplyButton() const;
	bool GetIsValidTextSetDefaultsButton() const;
	bool GetIsValidTextBackOrCancelButton() const;

	bool GetAreRootWidgetsValid() const;
	bool GetAreSettingsNavigationWidgetsValid() const;
	bool GetAreGraphicsWidgetsValid() const;
	bool GetAreAudioWidgetsValid() const;
	bool GetAreControlsWidgetsValid() const;
	bool GetAreFooterWidgetsValid() const;
	bool GetAreAllWidgetsValid() const;

	bool GetAreGraphicsTextWidgetsValid() const;
	bool GetAreGraphicsControlWidgetsValid() const;
	bool GetAreAudioTextWidgetsValid() const;
	bool GetAreControlsTextWidgetsValid() const;
	bool GetAreGameplayTextWidgetsValid() const;
	bool GetAreFooterTextWidgetsValid() const;
	bool GetAreGraphicsDisplayWidgetsValid() const;
	bool GetAreGraphicsScalabilityWidgetsValid() const;
	bool GetAreGraphicsFrameRateWidgetsValid() const;
	bool GetAreEnvironmentDetailWidgetsValid() const;
	bool GetAreAudioSliderWidgetsValid() const;
	bool GetAreControlSettingsWidgetsValid() const;
	bool GetAreGameplayWidgetsValid() const;
	bool GetAreGameplayComboWidgetsValid() const;

	UFUNCTION()
	void HandleApplyClicked();

	UFUNCTION()
	void HandleSetDefaultsClicked();

	UFUNCTION()
	void HandleBackOrCancelClicked();

	UFUNCTION()
	void HandleWindowModeSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleResolutionSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleVSyncChanged(bool bIsChecked);

	UFUNCTION()
	void HandleOverallQualitySelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleViewDistanceQualitySelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleShadowsQualitySelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleTexturesQualitySelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleEffectsQualitySelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandlePostProcessingQualitySelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleFrameRateLimitChanged(float NewValue);

	UFUNCTION()
	void HandleRenderScaleChanged(float NewValue);

	/** @brief Shows the render resolution percent in the slider's label. */
	void UpdateRenderScaleLabel(float RenderScalePercent);

	UFUNCTION()
	void HandleEnvironmentDetailDensityChanged(float NewValue);

	UFUNCTION()
	void HandleFoliageDensityChanged(float NewValue);

	UFUNCTION()
	void HandleStoneDensityChanged(float NewValue);

	UFUNCTION()
	void HandleAmbientEffectsSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleBattlefieldCorpsesSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	// Off, 50, 100, 200, 400 in ERTSBattlefieldCorpsesLevel order.
	void PopulateBattlefieldCorpsesOptions();

	/** @return Whether the Blueprint holds the optional Battlefield Corpses row; without it the setting keeps its value. */
	bool GetHasBattlefieldCorpsesWidgets() const;

	UFUNCTION()
	void HandleImpactDecalsSelectionChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	// Off, 50, 100, 200, 400 in ERTSImpactDecalsLevel order.
	void PopulateImpactDecalsOptions();

	/** @return Whether the Blueprint holds the optional Shell Craters row; without it the setting keeps its value. */
	bool GetHasImpactDecalsWidgets() const;

	UFUNCTION()
	void HandleEnvironmentAdvancedClicked();

	UFUNCTION()
	void HandleMasterVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleMusicVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleSfxVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleVoicelinesVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleAnnouncerVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleTransmissionsAndCinematicsVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleUiVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleAmbienceVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleMouseSensitivityChanged(float NewValue);

	UFUNCTION()
	void HandleCameraMovementSpeedMultiplierChanged(float NewValue);

	UFUNCTION()
	void HandleCameraPanSpeedMultiplierChanged(float NewValue);

	UFUNCTION()
	void HandleCameraShakeEnabledChanged(bool bIsChecked);

	UFUNCTION()
	void HandleCameraShakeMultiplierChanged(float NewValue);

	UFUNCTION()
	void HandleInvertYAxisChanged(bool bIsChecked);

	UFUNCTION()
	void HandleHideActionButtonHotkeysChanged(bool bIsChecked);

	UFUNCTION()
	void HandleCheckUnitRangeOnHoverChanged(bool bIsChecked);

	UFUNCTION()
	void HandleShowInfoTakeoversChanged(bool bIsChecked);

	UFUNCTION()
	void HandleOverwriteAllPlayerHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandlePlayerTankHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandlePlayerSquadHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandlePlayerNomadicHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandlePlayerBxpHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandlePlayerAircraftHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleOverwriteAllEnemyHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleEnemyTankHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleEnemySquadHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleEnemyNomadicHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleEnemyBxpHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleEnemyAircraftHpBarStratChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	UFUNCTION()
	void HandleGameplaySettingsClicked();

	UFUNCTION()
	void HandleGraphicsSettingsClicked();

	UFUNCTION()
	void HandleAudioSettingsClicked();

	UFUNCTION()
	void HandleControlSettingsClicked();

	UPROPERTY(Transient)
	TWeakObjectPtr<ACPPController> M_PlayerController;

	UPROPERTY(Transient)
	TWeakObjectPtr<UMainGameUI> M_MainGameUI;

	UPROPERTY(Transient)
	TWeakObjectPtr<URTSSettingsMenuSubsystem> M_SettingsSubsystem;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Text", meta=(AllowPrivateAccess="true"))
	FEscapeMenuSettingsGraphicsText M_GraphicsText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Text", meta=(AllowPrivateAccess="true"))
	FEscapeMenuSettingsAudioText M_AudioText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Text", meta=(AllowPrivateAccess="true"))
	FEscapeMenuSettingsControlsText M_ControlsText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Text", meta=(AllowPrivateAccess="true"))
	FEscapeMenuSettingsGameplayText M_GameplayText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Text", meta=(AllowPrivateAccess="true"))
	FEscapeMenuSettingsButtonText M_ButtonText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Sliders", meta=(AllowPrivateAccess="true"))
	FEscapeMenuSettingsSliderRanges M_SliderRanges;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Layout", meta=(AllowPrivateAccess="true"))
	float M_ExtraLeftPadding = EscapeMenuSettingsDefaults::ExtraLeftPadding;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Text", meta=(AllowPrivateAccess="true"))
	TArray<FText> M_WindowModeOptionTexts =
	{
		FText::FromString(TEXT("SETTINGS_WINDOW_MODE_FULLSCREEN_OPTION")),
		FText::FromString(TEXT("SETTINGS_WINDOW_MODE_WINDOWED_FULLSCREEN_OPTION")),
		FText::FromString(TEXT("SETTINGS_WINDOW_MODE_WINDOWED_OPTION"))
	};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Text", meta=(AllowPrivateAccess="true"))
	TArray<FText> M_QualityOptionTexts =
	{
		FText::FromString(TEXT("SETTINGS_QUALITY_LOW_OPTION")),
		FText::FromString(TEXT("SETTINGS_QUALITY_MEDIUM_OPTION")),
		FText::FromString(TEXT("SETTINGS_QUALITY_HIGH_OPTION")),
		FText::FromString(TEXT("SETTINGS_QUALITY_EPIC_OPTION"))
	};

	/**
	 * @brief BindWidget variable must reference an Overlay named M_RootOverlay in the Widget Blueprint.
	 * @note Designers may change layout, styling, padding, and add wrapper widgets around this overlay.
	 * @note The bound widget must exist, keep this name, and remain an Overlay for C++ validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UOverlay> M_RootOverlay = nullptr;

	/**
	 * @brief BindWidget variable must reference a BackgroundBlur named M_BackgroundBlurFullscreen in the Widget Blueprint.
	 * @note Designers may restyle the blur and adjust layout wrappers to fit the menu presentation.
	 * @note The bound widget must exist, keep this name, and remain a BackgroundBlur for runtime logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UBackgroundBlur> M_BackgroundBlurFullscreen = nullptr;

	/**
	 * @brief BindWidget variable must reference a SizeBox named M_SizeBoxMenuRoot in the Widget Blueprint.
	 * @note Designers may adjust sizing, padding, and wrappers to fit the screen or platform.
	 * @note The bound widget must exist, keep this name, and remain a SizeBox for validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USizeBox> M_SizeBoxMenuRoot = nullptr;

	/**
	 * @brief BindWidget variable must reference a VerticalBox named M_VerticalBoxMenuRoot in the Widget Blueprint.
	 * @note Designers may reorder children and styling within the vertical box as long as it remains present.
	 * @note The bound widget must exist, keep this name, and remain a VerticalBox for validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UVerticalBox> M_VerticalBoxMenuRoot = nullptr;

	/**
	 * @brief BindWidget variable must reference a VerticalBox named M_VerticalBoxSections in the Widget Blueprint.
	 * @note Designers may style section spacing, padding, and wrappers around this container.
	 * @note The bound widget must exist, keep this name, and remain a VerticalBox for validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UVerticalBox> M_VerticalBoxSections = nullptr;

	/**
	 * @brief BindWidget variable must reference a WidgetSwitcher named M_SettingsSwitch in the Widget Blueprint.
	 * @note Designers may change the widgets inside the switcher, but it must remain present for navigation.
	 * @note The bound widget must exist, keep this name, and remain a WidgetSwitcher for runtime switching.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UWidgetSwitcher> M_SettingsSwitch = nullptr;

	/**
	 * @brief BindWidget variable must reference a Button named M_GameplaySettings in the Widget Blueprint.
	 * @note Designers may style the button, but it must remain bound for navigation.
	 * @note The bound widget must exist, keep this name, and remain a Button for runtime switching.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_GameplaySettings = nullptr;

	/**
	 * @brief BindWidget variable must reference a Button named M_GraphicsSettings in the Widget Blueprint.
	 * @note Designers may style the button, but it must remain bound for navigation.
	 * @note The bound widget must exist, keep this name, and remain a Button for runtime switching.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_GraphicsSettings = nullptr;

	/**
	 * @brief BindWidget variable must reference a Button named M_AudioSettings in the Widget Blueprint.
	 * @note Designers may style the button, but it must remain bound for navigation.
	 * @note The bound widget must exist, keep this name, and remain a Button for runtime switching.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_AudioSettings = nullptr;

	/**
	 * @brief BindWidget variable must reference a Button named M_ControlSettings in the Widget Blueprint.
	 * @note Designers may style the button, but it must remain bound for navigation.
	 * @note The bound widget must exist, keep this name, and remain a Button for runtime switching.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_ControlSettings = nullptr;

	/**
	 * @brief BindWidget variable must reference a HorizontalBox named M_HorizontalBoxFooterButtons in the Widget Blueprint.
	 * @note Designers may style spacing or add wrappers, but the horizontal box must remain the bound widget.
	 * @note The bound widget must exist, keep this name, and remain a HorizontalBox for C++ validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UHorizontalBox> M_HorizontalBoxFooterButtons = nullptr;

	/**
	 * @brief BindWidget variable must reference a VerticalBox named M_VerticalBoxGraphicsSection in the Widget Blueprint.
	 * @note Designers may style or wrap the section, but the bound vertical box must remain present.
	 * @note The bound widget must exist, keep this name, and remain a VerticalBox for validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UVerticalBox> M_VerticalBoxGraphicsSection = nullptr;

	/**
	 * @brief BindWidget variable must reference a VerticalBox named M_VerticalBoxAudioSection in the Widget Blueprint.
	 * @note Designers may adjust spacing or layout within the section as long as this vertical box remains bound.
	 * @note The bound widget must exist, keep this name, and remain a VerticalBox for validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UVerticalBox> M_VerticalBoxAudioSection = nullptr;

	/**
	 * @brief BindWidget variable must reference a VerticalBox named M_VerticalBoxControlsSection in the Widget Blueprint.
	 * @note Designers may style the section and add wrappers, but this vertical box must remain bound.
	 * @note The bound widget must exist, keep this name, and remain a VerticalBox for validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UVerticalBox> M_VerticalBoxControlsSection = nullptr;

	/**
	 * @brief BindWidget variable must reference a VerticalBox named M_VerticalBoxGameplaySection in the Widget Blueprint.
	 * @note Designers may style the section and add wrappers, but this vertical box must remain bound.
	 * @note The bound widget must exist, keep this name, and remain a VerticalBox for validation.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UVerticalBox> M_VerticalBoxGameplaySection = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextGraphicsHeader in the Widget Blueprint.
	 * @note Designers may style the text, but C++ owns the runtime text value for localization.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextGraphicsHeader = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextWindowModeLabel in the Widget Blueprint.
	 * @note Designers may style the label or add wrappers, but C++ sets the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextWindowModeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextResolutionLabel in the Widget Blueprint.
	 * @note Designers may style the label or adjust layout, but C++ sets the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextResolutionLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextVSyncLabel in the Widget Blueprint.
	 * @note Designers may style the label, but C++ sets the label text at runtime for localization.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextVSyncLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextOverallQualityLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextOverallQualityLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextViewDistanceLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextViewDistanceLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextShadowsLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextShadowsLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextTexturesLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextTexturesLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextEffectsLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEffectsLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextPostProcessingLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextPostProcessingLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextFrameRateLimitLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextFrameRateLimitLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboWindowMode in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboWindowMode = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboResolution in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboResolution = nullptr;

	/**
	 * @brief BindWidget variable must reference a CheckBox named M_CheckVSync in the Widget Blueprint.
	 * @note Designers may style and wrap the checkbox, but C++ binds callbacks and sets the checked state.
	 * @note The bound widget must exist, keep this name, and remain a CheckBox for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UCheckBox> M_CheckVSync = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboOverallQuality in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboOverallQuality = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboViewDistanceQuality in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboViewDistanceQuality = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboShadowsQuality in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboShadowsQuality = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboTexturesQuality in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboTexturesQuality = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboEffectsQuality in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboEffectsQuality = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboPostProcessingQuality in the Widget Blueprint.
	 * @note Designers may style and wrap the combo box, but C++ populates options and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a ComboBoxString for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboPostProcessingQuality = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderFrameRateLimit in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderFrameRateLimit = nullptr;

	/** @brief BindWidget variable must reference a RichTextBlock named M_TextEnvironmentDetailLabel in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEnvironmentDetailLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderEnvironmentDetail in the Widget Blueprint.
	 * @note Main environment detail slider: moving it overwrites the foliage and stone sliders.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderEnvironmentDetail = nullptr;

	/** @brief BindWidget variable must reference a Button named M_ButtonEnvironmentAdvanced in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_ButtonEnvironmentAdvanced = nullptr;

	/** @brief BindWidget variable must reference a RichTextBlock named M_TextEnvironmentAdvancedLabel in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEnvironmentAdvancedLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a VerticalBox named M_VerticalBoxEnvironmentAdvanced in the Widget Blueprint.
	 * @note Holds the per-category density rows; collapsed until the Advanced button expands it.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UVerticalBox> M_VerticalBoxEnvironmentAdvanced = nullptr;

	/** @brief BindWidget variable must reference a RichTextBlock named M_TextFoliageDensityLabel in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextFoliageDensityLabel = nullptr;

	/** @brief BindWidget variable must reference a Slider named M_SliderFoliageDensity in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderFoliageDensity = nullptr;

	/** @brief BindWidget variable must reference a RichTextBlock named M_TextStoneDensityLabel in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextStoneDensityLabel = nullptr;

	/** @brief BindWidget variable must reference a Slider named M_SliderStoneDensity in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderStoneDensity = nullptr;

	/** @brief BindWidget variable must reference a RichTextBlock named M_TextAmbientEffectsLabel in the Widget Blueprint. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextAmbientEffectsLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a ComboBoxString named M_ComboAmbientEffects in the Widget Blueprint.
	 * @note Sets how many dust devils may be alive around the camera; the main environment slider leaves it alone.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboAmbientEffects = nullptr;

	/** @brief Optional RichTextBlock named M_TextBattlefieldCorpsesLabel, the label of the Battlefield Corpses row. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextBattlefieldCorpsesLabel = nullptr;

	/**
	 * @brief Optional ComboBoxString named M_ComboBattlefieldCorpses.
	 * @note Sets how many crew corpses stay on the battlefield; the main environment slider leaves it alone.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboBattlefieldCorpses = nullptr;

	/** @brief Optional RichTextBlock named M_TextImpactDecalsLabel, the label of the Shell Craters row. */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextImpactDecalsLabel = nullptr;

	/**
	 * @brief Optional ComboBoxString named M_ComboImpactDecals.
	 * @note Sets how many shell craters (impact decals) stay on the landscape, Off for none; the main environment
	 * slider leaves it alone.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboImpactDecals = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextAudioHeader in the Widget Blueprint.
	 * @note Designers may style the text, but C++ owns the runtime text value for localization.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextAudioHeader = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextMasterVolumeLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextMasterVolumeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextMusicVolumeLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextMusicVolumeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextSfxVolumeLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextSfxVolumeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextVoicelinesVolumeLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextVoicelinesVolumeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextAnnouncerVolumeLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextAnnouncerVolumeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextTransmissionsAndCinematicsVolumeLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextTransmissionsAndCinematicsVolumeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextUiVolumeLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextUiVolumeLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderMasterVolume in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderMasterVolume = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderMusicVolume in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderMusicVolume = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderSfxVolume in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderSfxVolume = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderVoicelinesVolume in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderVoicelinesVolume = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderAnnouncerVolume in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderAnnouncerVolume = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderTransmissionsAndCinematicsVolume in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderTransmissionsAndCinematicsVolume = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderUiVolume in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderUiVolume = nullptr;

	/**
	 * @brief Optional RichTextBlock named M_TextAmbienceVolumeLabel in the Widget Blueprint; C++ sets its text.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextAmbienceVolumeLabel = nullptr;

	/**
	 * @brief Optional Slider named M_SliderAmbienceVolume in the Widget Blueprint: volume of the map ambience
	 * (URTSAmbienceSubsystem). C++ applies the range and binds the callback.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderAmbienceVolume = nullptr;

	/**
	 * @brief Optional RichTextBlock named M_TextRenderScaleLabel in the Widget Blueprint; C++ sets its text with
	 * the current percent.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextRenderScaleLabel = nullptr;

	/**
	 * @brief Optional Slider named M_SliderRenderScale in the Widget Blueprint: render resolution in percent of the
	 * window (50-100, TSR upscales). C++ applies the range and binds the callback.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderRenderScale = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextControlsHeader in the Widget Blueprint.
	 * @note Designers may style the text, but C++ owns the runtime text value for localization.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextControlsHeader = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextMouseSensitivityLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextMouseSensitivityLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextCameraMovementSpeedMultiplierLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextCameraMovementSpeedMultiplierLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextCameraPanSpeedMultiplierLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextCameraPanSpeedMultiplierLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextCameraShakeEnabledLabel in the Widget Blueprint.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextCameraShakeEnabledLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextCameraShakeMultiplierLabel in the Widget Blueprint.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextCameraShakeMultiplierLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextInvertYAxisLabel in the Widget Blueprint.
	 * @note Designers may style or wrap the label, but C++ updates the label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextInvertYAxisLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextGameplayHeader in the Widget Blueprint.
	 * @note Designers may style the text, but C++ owns the runtime text value for localization.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextGameplayHeader = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextHideActionButtonHotkeysLabel in the Widget Blueprint.
	 * @note Designers may style the label, but C++ sets the runtime text for localization.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextHideActionButtonHotkeysLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_HoverRangeIndicatorText in the Widget Blueprint.
	 * @note Designers may style the label, but C++ owns the runtime text value for localization.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_HoverRangeIndicatorText = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextOverwriteAllPlayerHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextPlayerTankHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextPlayerSquadHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextPlayerNomadicHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextPlayerBxpHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextPlayerAircraftHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextOverwriteAllEnemyHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEnemyTankHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEnemySquadHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEnemyNomadicHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEnemyBxpHpBarLabel = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextEnemyAircraftHpBarLabel = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderMouseSensitivity in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderMouseSensitivity = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderCameraMovementSpeedMultiplier in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderCameraMovementSpeedMultiplier = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderCameraPanSpeedMultiplier in the Widget Blueprint.
	 * @note Designers may style and wrap the slider, but C++ applies ranges and binds callbacks.
	 * @note The bound widget must exist, keep this name, and remain a Slider for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderCameraPanSpeedMultiplier = nullptr;

	/**
	 * @brief BindWidget variable must reference a CheckBox named M_CheckCameraShakeEnabled in the Widget Blueprint.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UCheckBox> M_CheckCameraShakeEnabled = nullptr;

	/**
	 * @brief BindWidget variable must reference a Slider named M_SliderCameraShakeMultiplier in the Widget Blueprint.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<USlider> M_SliderCameraShakeMultiplier = nullptr;

	/**
	 * @brief BindWidget variable must reference a CheckBox named M_CheckInvertYAxis in the Widget Blueprint.
	 * @note Designers may style and wrap the checkbox, but C++ binds callbacks and sets the checked state.
	 * @note The bound widget must exist, keep this name, and remain a CheckBox for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UCheckBox> M_CheckInvertYAxis = nullptr;

	/**
	 * @brief BindWidget variable must reference a CheckBox named M_CheckHideActionButtonHotkeys in the Widget Blueprint.
	 * @note Designers may style and wrap the checkbox, but C++ binds callbacks and sets the checked state.
	 * @note The bound widget must exist, keep this name, and remain a CheckBox for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UCheckBox> M_CheckHideActionButtonHotkeys = nullptr;

	/**
	 * @brief BindWidget variable must reference a CheckBox named M_CheckUnitRangeOnHover in the Widget Blueprint.
	 * @note Designers may style and wrap the checkbox, but C++ binds callbacks and sets the checked state.
	 * @note The bound widget must exist, keep this name, and remain a CheckBox for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UCheckBox> M_CheckUnitRangeOnHover = nullptr;

	/**
	 * @brief BindWidget variable must reference a CheckBox named M_CheckShowInfoTakeovers in the Widget Blueprint.
	 * @note Turns the vehicle, building and squad info takeovers back on after "never show again" was ticked.
	 * @note The bound widget must exist, keep this name, and remain a CheckBox for logic.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UCheckBox> M_CheckShowInfoTakeovers = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboOverwriteAllPlayerHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboPlayerTankHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboPlayerSquadHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboPlayerNomadicHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboPlayerBxpHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboPlayerAircraftHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboOverwriteAllEnemyHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboEnemyTankHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboEnemySquadHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboEnemyNomadicHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboEnemyBxpHpBarStrat = nullptr;

	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UComboBoxString> M_ComboEnemyAircraftHpBarStrat = nullptr;

	/**
	 * @brief BindWidget variable must reference a Button named M_ButtonApply in the Widget Blueprint.
	 * @note Designers may style and wrap the button, but it must contain a child RichTextBlock named M_TextApplyButton.
	 * @note The bound button and its label must exist, keep names, and remain the same widget types.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_ButtonApply = nullptr;

	/**
	 * @brief BindWidget variable must reference a Button named M_ButtonSetDefaults in the Widget Blueprint.
	 * @note Designers may style and wrap the button, but it must contain a child RichTextBlock named M_TextSetDefaultsButton.
	 * @note The bound button and its label must exist, keep names, and remain the same widget types.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_ButtonSetDefaults = nullptr;

	/**
	 * @brief BindWidget variable must reference a Button named M_ButtonBackOrCancel in the Widget Blueprint.
	 * @note Designers may style and wrap the button, but it must contain a child RichTextBlock named M_TextBackOrCancelButton.
	 * @note The bound button and its label must exist, keep names, and remain the same widget types.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<UButton> M_ButtonBackOrCancel = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextApplyButton in the Widget Blueprint.
	 * @note Designers may style the label, but C++ sets the button label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextApplyButton = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextSetDefaultsButton in the Widget Blueprint.
	 * @note Designers may style the label, but C++ sets the button label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextSetDefaultsButton = nullptr;

	/**
	 * @brief BindWidget variable must reference a RichTextBlock named M_TextBackOrCancelButton in the Widget Blueprint.
	 * @note Designers may style the label, but C++ sets the button label text at runtime.
	 * @note The bound widget must exist, keep this name, and remain a RichTextBlock for updates.
	 */
	UPROPERTY(VisibleAnywhere, Transient, meta=(BindWidget, AllowPrivateAccess="true"), Category="Settings|Widgets")
	TObjectPtr<URichTextBlock> M_TextBackOrCancelButton = nullptr;

	UPROPERTY(Transient)
	TArray<FIntPoint> M_SupportedResolutions;

	UPROPERTY(Transient)
	TArray<FString> M_SupportedResolutionLabels;

	UPROPERTY(Transient)
	bool bM_IsInitialisingControls = false;

	// Not persisted: the advanced environment detail rows start collapsed every time the menu is built.
	UPROPERTY(Transient)
	bool bM_IsEnvironmentAdvancedExpanded = false;

	UPROPERTY(Transient)
	bool bM_HasCachedSettingsSectionPadding = false;

	// Cached padding for each settings section button so selection can add extra left offset.
	FEscapeMenuSettingsSectionButtonPadding M_SettingsSectionButtonPadding;
};
