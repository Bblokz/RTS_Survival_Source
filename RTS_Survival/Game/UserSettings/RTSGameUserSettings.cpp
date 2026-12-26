#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"

#include "ComponentRecreateRenderStateContext.h"
#include "GenericPlatform/GenericApplication.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace RTSGameUserSettingsPrivate
{
	constexpr float MinFrameRateLimit = 0.0f;
	constexpr int32 EpicScalabilityLevel = 3;
	// Room for a Windowed window's title bar and borders (Windows 11 at 100 % scaling: ~31 px title, 8 px frame).
	constexpr int32 WindowFrameAllowanceX = 16;
	constexpr int32 WindowFrameAllowanceY = 40;

	bool GetIsValidResolution(const FIntPoint& Resolution)
	{
		return Resolution.X > 0 && Resolution.Y > 0;
	}

	bool GetHasSavedScalabilitySettings()
	{
		if (GConfig == nullptr)
		{
			return false;
		}

		int32 SavedViewDistanceQuality = EpicScalabilityLevel;
		return GConfig->GetInt(
			TEXT("ScalabilityGroups"),
			TEXT("sg.ViewDistanceQuality"),
			SavedViewDistanceQuality,
			GGameUserSettingsIni
		);
	}
}

FIntPoint URTSGameUserSettings::GetPrimaryMonitorMaxSharpResolution()
{
	FDisplayMetrics DisplayMetrics;
	FDisplayMetrics::RebuildDisplayMetrics(DisplayMetrics);

	const FIntPoint DesktopResolution(DisplayMetrics.PrimaryDisplayWidth, DisplayMetrics.PrimaryDisplayHeight);
	FIntPoint NativeResolution = FIntPoint::ZeroValue;
	for (const FMonitorInfo& MonitorInfo : DisplayMetrics.MonitorInfo)
	{
		if (MonitorInfo.bIsPrimary)
		{
			NativeResolution = FIntPoint(MonitorInfo.NativeWidth, MonitorInfo.NativeHeight);
			break;
		}
	}

	const bool bHasNative = RTSGameUserSettingsPrivate::GetIsValidResolution(NativeResolution);
	const bool bHasDesktop = RTSGameUserSettingsPrivate::GetIsValidResolution(DesktopResolution);
	if (bHasNative && bHasDesktop)
	{
		// A desktop above the EDID size means the user runs a supersampled desktop on purpose; allow it.
		return DesktopResolution.X * DesktopResolution.Y > NativeResolution.X * NativeResolution.Y
			       ? DesktopResolution
			       : NativeResolution;
	}

	return bHasNative ? NativeResolution : (bHasDesktop ? DesktopResolution : FIntPoint::ZeroValue);
}

bool URTSGameUserSettings::GetDoesWindowedResolutionFitPrimaryMonitor(const FIntPoint& ClientResolution)
{
	FDisplayMetrics DisplayMetrics;
	FDisplayMetrics::RebuildDisplayMetrics(DisplayMetrics);

	const FPlatformRect& WorkArea = DisplayMetrics.PrimaryDisplayWorkAreaRect;
	const FIntPoint WorkAreaSize(WorkArea.Right - WorkArea.Left, WorkArea.Bottom - WorkArea.Top);
	if (not RTSGameUserSettingsPrivate::GetIsValidResolution(WorkAreaSize))
	{
		return true;
	}

	return ClientResolution.X + RTSGameUserSettingsPrivate::WindowFrameAllowanceX <= WorkAreaSize.X
		&& ClientResolution.Y + RTSGameUserSettingsPrivate::WindowFrameAllowanceY <= WorkAreaSize.Y;
}

bool URTSGameUserSettings::SnapWindowedModeThatDoesNotFit()
{
	if (GIsEditor)
	{
		// PIE renders into editor viewports; the game window settings do not apply there.
		return false;
	}

	if (GetFullscreenMode() != EWindowMode::Windowed)
	{
		return false;
	}

	const FIntPoint WindowResolution = GetScreenResolution();
	if (not RTSGameUserSettingsPrivate::GetIsValidResolution(WindowResolution)
		|| GetDoesWindowedResolutionFitPrimaryMonitor(WindowResolution))
	{
		return false;
	}

	FIntPoint DesktopResolution = GetDesktopResolution();
	if (not RTSGameUserSettingsPrivate::GetIsValidResolution(DesktopResolution))
	{
		DesktopResolution = GetPrimaryMonitorMaxSharpResolution();
	}
	if (not RTSGameUserSettingsPrivate::GetIsValidResolution(DesktopResolution))
	{
		return false;
	}

	UE_LOG(LogTemp, Display,
	       TEXT("RTSGameUserSettings: a %dx%d window does not fit the monitor's work area; using borderless %dx%d."),
	       WindowResolution.X, WindowResolution.Y, DesktopResolution.X, DesktopResolution.Y);

	SetFullscreenMode(EWindowMode::WindowedFullscreen);
	SetScreenResolution(DesktopResolution);
	return true;
}

float URTSGameUserSettings::SnapRenderScalePercent(const float RenderScalePercent)
{
	const float Clamped = FMath::Clamp(
		RenderScalePercent,
		RTSGameUserSettingsRanges::MinRenderScalePercent,
		RTSGameUserSettingsRanges::MaxRenderScalePercent
	);
	return FMath::GridSnap(Clamped, RTSGameUserSettingsRanges::RenderScaleStepPercent);
}

float URTSGameUserSettings::GetRenderScalePercent() const
{
	const float ResolutionQuality = ScalabilityQuality.ResolutionQuality;
	if (ResolutionQuality <= 0.0f)
	{
		// 0 means "project default screen percentage", which is full resolution here.
		return RTSGameUserSettingsRanges::DefaultRenderScalePercent;
	}

	return SnapRenderScalePercent(ResolutionQuality);
}

const URTSGameUserSettings* URTSGameUserSettings::Get()
{
	UGameUserSettings* const BaseSettings = UGameUserSettings::GetGameUserSettings();
	if (BaseSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("UGameUserSettings::GetGameUserSettings returned null."));
		return nullptr;
	}

	const URTSGameUserSettings* const RTSSettings = Cast<URTSGameUserSettings>(BaseSettings);
	if (RTSSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("GameUserSettings is not an instance of URTSGameUserSettings."));
		return nullptr;
	}

	return RTSSettings;
}

URTSGameUserSettings* URTSGameUserSettings::GetMutable()
{
	UGameUserSettings* const BaseSettings = UGameUserSettings::GetGameUserSettings();
	if (BaseSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("UGameUserSettings::GetGameUserSettings returned null."));
		return nullptr;
	}

	URTSGameUserSettings* const RTSSettings = Cast<URTSGameUserSettings>(BaseSettings);
	if (RTSSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("GameUserSettings is not an instance of URTSGameUserSettings."));
		return nullptr;
	}

	return RTSSettings;
}

void URTSGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	const FIntPoint NativeDesktopResolution = GetDesktopResolution();
	if (RTSGameUserSettingsPrivate::GetIsValidResolution(NativeDesktopResolution))
	{
		SetScreenResolution(NativeDesktopResolution);
		ConfirmVideoMode();
	}

	SetOverallScalabilityLevel(RTSGameUserSettingsPrivate::EpicScalabilityLevel);

	M_EnvironmentDetailDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;
	M_FoliageDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;
	M_StoneDensity = RTSGameUserSettingsRanges::DefaultEnvironmentDensity;
	M_AmbientEffectsLevel = ERTSAmbientEffectsLevel::Maximum;
	M_BattlefieldCorpsesLevel = ERTSBattlefieldCorpsesLevel::Some;
	M_ImpactDecalsLevel = ERTSImpactDecalsLevel::Some;

	M_OverwriteAllPlayerHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;
	M_PlayerTankHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;
	M_PlayerSquadHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;
	M_PlayerNomadicHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;
	M_PlayerBxpHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;
	M_PlayerAircraftHpBarStrat = ERTSPlayerHealthBarVisibilityStrategy::AwaysVisible;

	M_OverwriteAllEnemyHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
	M_EnemyTankHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
	M_EnemySquadHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
	M_EnemyNomadicHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
	M_EnemyBxpHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
	M_EnemyAircraftHpBarStrat = ERTSEnemyHealthBarVisibilityStrategy::AwaysVisible;
}

void URTSGameUserSettings::LoadSettings(const bool bForceReload)
{
	const bool bHasSavedScalabilitySettings = RTSGameUserSettingsPrivate::GetHasSavedScalabilitySettings();
	Super::LoadSettings(bForceReload);

	if (not bHasSavedScalabilitySettings)
	{
		SetOverallScalabilityLevel(RTSGameUserSettingsPrivate::EpicScalabilityLevel);
		Scalability::SetQualityLevels(ScalabilityQuality);
	}

	SnapOversizedSavedResolution();
	SnapSavedWindowedModeThatDoesNotFit();
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SnapSavedWindowedModeThatDoesNotFit()
{
	if (not SnapWindowedModeThatDoesNotFit())
	{
		return;
	}

	ConfirmVideoMode();
	// The window was already requested from the raw ini before this object loaded; correct that request too.
	const FIntPoint SnappedResolution = GetScreenResolution();
	RequestResolutionChange(SnappedResolution.X, SnappedResolution.Y, GetFullscreenMode(), false);
	SaveConfig();
}

void URTSGameUserSettings::SnapOversizedSavedResolution()
{
	if (GIsEditor)
	{
		// PIE renders into editor viewports; the saved game window size does not apply there.
		return;
	}

	const FIntPoint SavedResolution(ResolutionSizeX, ResolutionSizeY);
	if (not RTSGameUserSettingsPrivate::GetIsValidResolution(SavedResolution))
	{
		// Zero means "use the desktop"; the engine fills it in.
		return;
	}

	const FIntPoint MaxSharpResolution = GetPrimaryMonitorMaxSharpResolution();
	if (not RTSGameUserSettingsPrivate::GetIsValidResolution(MaxSharpResolution))
	{
		return;
	}

	if (SavedResolution.X <= MaxSharpResolution.X && SavedResolution.Y <= MaxSharpResolution.Y)
	{
		return;
	}

	FIntPoint SnappedResolution = GetDesktopResolution();
	if (not RTSGameUserSettingsPrivate::GetIsValidResolution(SnappedResolution)
		|| SnappedResolution.X > MaxSharpResolution.X || SnappedResolution.Y > MaxSharpResolution.Y)
	{
		SnappedResolution = MaxSharpResolution;
	}

	UE_LOG(LogTemp, Display, TEXT("RTSGameUserSettings: saved resolution %dx%d exceeds the monitor's native %dx%d; using %dx%d."),
	       SavedResolution.X, SavedResolution.Y, MaxSharpResolution.X, MaxSharpResolution.Y,
	       SnappedResolution.X, SnappedResolution.Y);

	SetScreenResolution(SnappedResolution);
	ConfirmVideoMode();
	// The window size was already requested from the raw ini before this object loaded; correct that request too.
	RequestResolutionChange(SnappedResolution.X, SnappedResolution.Y, GetFullscreenMode(), false);
	SaveConfig();
}

void URTSGameUserSettings::ApplySettings(const bool bCheckForCommandLineOverrides)
{
	ApplyCustomSettingClamps();
#if RTS_WITH_MAP_TESTS
	// TEMPORARY, to show the crash and its fix with one build. Remove with the next one.
	if (FParse::Param(FCommandLine::Get(), TEXT("RTSOldFullScreen")))
	{
		Super::ApplySettings(bCheckForCommandLineOverrides);
		return;
	}
#endif
	// The engine's version resizes the window while every component is out of the scene, and a resize draws a frame at
	// once. In a match the fog hides primitives of that empty scene, which stops the game in the Nanite culling. So the
	// window changes first, with the whole scene in place.
	ApplyResolutionSettings(bCheckForCommandLineOverrides);
	{
		// One recreate for all quality settings together, as the engine does.
		const FGlobalComponentRecreateRenderStateContext RecreateOnce;
		ApplyNonResolutionSettings();
	}
	RequestUIUpdate();
	SaveSettings();
}

void URTSGameUserSettings::SaveSettings()
{
	ApplyCustomSettingClamps();
	Super::SaveSettings();
}

const FString& URTSGameUserSettings::GetPlayerName() const
{
	return M_PlayerName;
}

void URTSGameUserSettings::SetPlayerName(const FString& NewPlayerName)
{
	M_PlayerName = NewPlayerName;
}

float URTSGameUserSettings::GetMasterVolume() const
{
	return M_MasterVolume;
}

float URTSGameUserSettings::GetMusicVolume() const
{
	return M_MusicVolume;
}

float URTSGameUserSettings::GetSfxAndWeaponsVolume() const
{
	return M_SfxAndWeaponsVolume;
}

float URTSGameUserSettings::GetVoicelinesVolume() const
{
	return M_VoicelinesVolume;
}

float URTSGameUserSettings::GetAnnouncerVolume() const
{
	return M_AnnouncerVolume;
}

float URTSGameUserSettings::GetTransmissionsAndCinematicsVolume() const
{
	return M_TransmissionsAndCinematicsVolume;
}

float URTSGameUserSettings::GetUiVolume() const
{
	return M_UiVolume;
}

float URTSGameUserSettings::GetAmbienceVolume() const
{
	return M_AmbienceVolume;
}

float URTSGameUserSettings::GetMouseSensitivity() const
{
	return M_MouseSensitivity;
}

bool URTSGameUserSettings::GetInvertYAxis() const
{
	return bM_InvertYAxis;
}

float URTSGameUserSettings::GetCameraMovementSpeedMultiplier() const
{
	return M_CameraMovementSpeedMultiplier;
}

float URTSGameUserSettings::GetCameraPanSpeedMultiplier() const
{
	return M_CameraPanSpeedMultiplier;
}

bool URTSGameUserSettings::GetCameraShakeEnabled() const
{
	return bM_CameraShakeEnabled;
}

float URTSGameUserSettings::GetCameraShakeMultiplier() const
{
	return M_CameraShakeMultiplier;
}

bool URTSGameUserSettings::GetHideActionButtonHotkeys() const
{
	return bM_HideActionButtonHotkeys;
}

bool URTSGameUserSettings::GetCheckUnitRangeOnHover() const
{
	return bM_CheckUnitRangeOnHover;
}

bool URTSGameUserSettings::GetShowInfoTakeovers() const
{
	return bM_ShowInfoTakeovers;
}

void URTSGameUserSettings::SetMasterVolume(const float NewMasterVolume)
{
	M_MasterVolume = NewMasterVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetMusicVolume(const float NewMusicVolume)
{
	M_MusicVolume = NewMusicVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetSfxAndWeaponsVolume(const float NewSfxAndWeaponsVolume)
{
	M_SfxAndWeaponsVolume = NewSfxAndWeaponsVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetVoicelinesVolume(const float NewVoicelinesVolume)
{
	M_VoicelinesVolume = NewVoicelinesVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetAnnouncerVolume(const float NewAnnouncerVolume)
{
	M_AnnouncerVolume = NewAnnouncerVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetTransmissionsAndCinematicsVolume(const float NewTransmissionsAndCinematicsVolume)
{
	M_TransmissionsAndCinematicsVolume = NewTransmissionsAndCinematicsVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetUiVolume(const float NewUiVolume)
{
	M_UiVolume = NewUiVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetAmbienceVolume(const float NewAmbienceVolume)
{
	M_AmbienceVolume = NewAmbienceVolume;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetMouseSensitivity(const float NewMouseSensitivity)
{
	M_MouseSensitivity = NewMouseSensitivity;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetInvertYAxis(const bool bNewInvertYAxis)
{
	bM_InvertYAxis = bNewInvertYAxis;
}

void URTSGameUserSettings::SetCameraMovementSpeedMultiplier(const float NewCameraMovementSpeedMultiplier)
{
	M_CameraMovementSpeedMultiplier = NewCameraMovementSpeedMultiplier;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetCameraPanSpeedMultiplier(const float NewCameraPanSpeedMultiplier)
{
	M_CameraPanSpeedMultiplier = NewCameraPanSpeedMultiplier;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetCameraShakeEnabled(const bool bNewCameraShakeEnabled)
{
	bM_CameraShakeEnabled = bNewCameraShakeEnabled;
}

void URTSGameUserSettings::SetCameraShakeMultiplier(const float NewCameraShakeMultiplier)
{
	M_CameraShakeMultiplier = NewCameraShakeMultiplier;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetHideActionButtonHotkeys(const bool bNewHideActionButtonHotkeys)
{
	bM_HideActionButtonHotkeys = bNewHideActionButtonHotkeys;
}

void URTSGameUserSettings::SetCheckUnitRangeOnHover(const bool bNewCheckUnitRangeOnHover)
{
	bM_CheckUnitRangeOnHover = bNewCheckUnitRangeOnHover;
}

void URTSGameUserSettings::SetShowInfoTakeovers(const bool bNewShowInfoTakeovers)
{
	bM_ShowInfoTakeovers = bNewShowInfoTakeovers;
}

float URTSGameUserSettings::GetEnvironmentDetailDensity() const
{
	return M_EnvironmentDetailDensity;
}

float URTSGameUserSettings::GetFoliageDensity() const
{
	return M_FoliageDensity;
}

float URTSGameUserSettings::GetStoneDensity() const
{
	return M_StoneDensity;
}

void URTSGameUserSettings::SetEnvironmentDetailDensity(const float NewEnvironmentDetailDensity)
{
	M_EnvironmentDetailDensity = NewEnvironmentDetailDensity;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetFoliageDensity(const float NewFoliageDensity)
{
	M_FoliageDensity = NewFoliageDensity;
	ApplyCustomSettingClamps();
}

void URTSGameUserSettings::SetStoneDensity(const float NewStoneDensity)
{
	M_StoneDensity = NewStoneDensity;
	ApplyCustomSettingClamps();
}

ERTSAmbientEffectsLevel URTSGameUserSettings::GetAmbientEffectsLevel() const
{
	return M_AmbientEffectsLevel;
}

void URTSGameUserSettings::SetAmbientEffectsLevel(const ERTSAmbientEffectsLevel NewAmbientEffectsLevel)
{
	M_AmbientEffectsLevel = NewAmbientEffectsLevel;
}

ERTSBattlefieldCorpsesLevel URTSGameUserSettings::GetBattlefieldCorpsesLevel() const
{
	return M_BattlefieldCorpsesLevel;
}

void URTSGameUserSettings::SetBattlefieldCorpsesLevel(const ERTSBattlefieldCorpsesLevel NewBattlefieldCorpsesLevel)
{
	M_BattlefieldCorpsesLevel = NewBattlefieldCorpsesLevel;
}

ERTSImpactDecalsLevel URTSGameUserSettings::GetImpactDecalsLevel() const
{
	return M_ImpactDecalsLevel;
}

void URTSGameUserSettings::SetImpactDecalsLevel(const ERTSImpactDecalsLevel NewImpactDecalsLevel)
{
	M_ImpactDecalsLevel = NewImpactDecalsLevel;
}


const TArray<FRTSSavedKeyBinding>& URTSGameUserSettings::GetSavedKeyBindings() const
{
	return M_SavedKeyBindings;
}

const TArray<FRTSSavedChordedKeyBinding>& URTSGameUserSettings::GetSavedChordedKeyBindings() const
{
	return M_SavedChordedKeyBindings;
}

void URTSGameUserSettings::SaveKeyBindingOverride(const FName& ContextName, const FName& ActionName, const FKey& Key)
{
	RemoveKeyBindingOverride(ContextName, ActionName);

	FRTSSavedKeyBinding NewBinding;
	NewBinding.ContextName = ContextName;
	NewBinding.ActionName = ActionName;
	NewBinding.Key = Key;
	M_SavedKeyBindings.Add(NewBinding);
	SaveSettings();
}

void URTSGameUserSettings::RemoveKeyBindingOverride(const FName& ContextName, const FName& ActionName)
{
	M_SavedKeyBindings.RemoveAll(
		[ContextName, ActionName](const FRTSSavedKeyBinding& SavedBinding)
		{
			return SavedBinding.ContextName == ContextName && SavedBinding.ActionName == ActionName;
		});
}

void URTSGameUserSettings::SaveChordedKeyBindingOverride(
	const FName& ContextName, const FName& ActionName, const FRTSModifierHotkey& Hotkey)
{
	RemoveChordedKeyBindingOverride(ContextName, ActionName);

	FRTSSavedChordedKeyBinding NewBinding;
	NewBinding.ContextName = ContextName;
	NewBinding.ActionName = ActionName;
	NewBinding.Hotkey = Hotkey;
	M_SavedChordedKeyBindings.Add(NewBinding);
	SaveSettings();
}

void URTSGameUserSettings::RemoveChordedKeyBindingOverride(const FName& ContextName, const FName& ActionName)
{
	M_SavedChordedKeyBindings.RemoveAll(
		[ContextName, ActionName](const FRTSSavedChordedKeyBinding& SavedBinding)
		{
			return SavedBinding.ContextName == ContextName && SavedBinding.ActionName == ActionName;
		});
}

ERTSPlayerHealthBarVisibilityStrategy URTSGameUserSettings::GetOverwriteAllPlayerHpBarStrat() const
{
	return M_OverwriteAllPlayerHpBarStrat;
}

ERTSPlayerHealthBarVisibilityStrategy URTSGameUserSettings::GetPlayerTankHpBarStrat() const
{
	return M_PlayerTankHpBarStrat;
}

ERTSPlayerHealthBarVisibilityStrategy URTSGameUserSettings::GetPlayerSquadHpBarStrat() const
{
	return M_PlayerSquadHpBarStrat;
}

ERTSPlayerHealthBarVisibilityStrategy URTSGameUserSettings::GetPlayerNomadicHpBarStrat() const
{
	return M_PlayerNomadicHpBarStrat;
}

ERTSPlayerHealthBarVisibilityStrategy URTSGameUserSettings::GetPlayerBxpHpBarStrat() const
{
	return M_PlayerBxpHpBarStrat;
}

ERTSPlayerHealthBarVisibilityStrategy URTSGameUserSettings::GetPlayerAircraftHpBarStrat() const
{
	return M_PlayerAircraftHpBarStrat;
}

ERTSEnemyHealthBarVisibilityStrategy URTSGameUserSettings::GetOverwriteAllEnemyHpBarStrat() const
{
	return M_OverwriteAllEnemyHpBarStrat;
}

ERTSEnemyHealthBarVisibilityStrategy URTSGameUserSettings::GetEnemyTankHpBarStrat() const
{
	return M_EnemyTankHpBarStrat;
}

ERTSEnemyHealthBarVisibilityStrategy URTSGameUserSettings::GetEnemySquadHpBarStrat() const
{
	return M_EnemySquadHpBarStrat;
}

ERTSEnemyHealthBarVisibilityStrategy URTSGameUserSettings::GetEnemyNomadicHpBarStrat() const
{
	return M_EnemyNomadicHpBarStrat;
}

ERTSEnemyHealthBarVisibilityStrategy URTSGameUserSettings::GetEnemyBxpHpBarStrat() const
{
	return M_EnemyBxpHpBarStrat;
}

ERTSEnemyHealthBarVisibilityStrategy URTSGameUserSettings::GetEnemyAircraftHpBarStrat() const
{
	return M_EnemyAircraftHpBarStrat;
}

void URTSGameUserSettings::SetOverwriteAllPlayerHpBarStrat(const ERTSPlayerHealthBarVisibilityStrategy NewStrategy)
{
	M_OverwriteAllPlayerHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetPlayerTankHpBarStrat(const ERTSPlayerHealthBarVisibilityStrategy NewStrategy)
{
	M_PlayerTankHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetPlayerSquadHpBarStrat(const ERTSPlayerHealthBarVisibilityStrategy NewStrategy)
{
	M_PlayerSquadHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetPlayerNomadicHpBarStrat(const ERTSPlayerHealthBarVisibilityStrategy NewStrategy)
{
	M_PlayerNomadicHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetPlayerBxpHpBarStrat(const ERTSPlayerHealthBarVisibilityStrategy NewStrategy)
{
	M_PlayerBxpHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetPlayerAircraftHpBarStrat(const ERTSPlayerHealthBarVisibilityStrategy NewStrategy)
{
	M_PlayerAircraftHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetOverwriteAllEnemyHpBarStrat(const ERTSEnemyHealthBarVisibilityStrategy NewStrategy)
{
	M_OverwriteAllEnemyHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetEnemyTankHpBarStrat(const ERTSEnemyHealthBarVisibilityStrategy NewStrategy)
{
	M_EnemyTankHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetEnemySquadHpBarStrat(const ERTSEnemyHealthBarVisibilityStrategy NewStrategy)
{
	M_EnemySquadHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetEnemyNomadicHpBarStrat(const ERTSEnemyHealthBarVisibilityStrategy NewStrategy)
{
	M_EnemyNomadicHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetEnemyBxpHpBarStrat(const ERTSEnemyHealthBarVisibilityStrategy NewStrategy)
{
	M_EnemyBxpHpBarStrat = NewStrategy;
}

void URTSGameUserSettings::SetEnemyAircraftHpBarStrat(const ERTSEnemyHealthBarVisibilityStrategy NewStrategy)
{
	M_EnemyAircraftHpBarStrat = NewStrategy;
}

Scalability::FQualityLevels URTSGameUserSettings::GetQualityLevels() const
{
	return Scalability::GetQualityLevels();
}

void URTSGameUserSettings::SetQualityLevels(const Scalability::FQualityLevels& NewQualityLevels)
{
	Scalability::SetQualityLevels(NewQualityLevels);
	// ApplyNonResolutionSettings re-applies ScalabilityQuality; keep it equal to what was just set, or it would
	// restore the overall preset's group levels and render scale.
	ScalabilityQuality = Scalability::GetQualityLevels();
}

void URTSGameUserSettings::ApplyCustomSettingClamps()
{
	const float ClampedMasterVolume = FMath::Clamp(M_MasterVolume, RTSGameUserSettingsRanges::MinVolume, RTSGameUserSettingsRanges::MaxVolume);
	if (not FMath::IsNearlyEqual(ClampedMasterVolume, M_MasterVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("Master volume was out of range and has been clamped."));
		M_MasterVolume = ClampedMasterVolume;
	}

	const float ClampedMusicVolume = FMath::Clamp(M_MusicVolume, RTSGameUserSettingsRanges::MinVolume, RTSGameUserSettingsRanges::MaxVolume);
	if (not FMath::IsNearlyEqual(ClampedMusicVolume, M_MusicVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("Music volume was out of range and has been clamped."));
		M_MusicVolume = ClampedMusicVolume;
	}

	const float ClampedSfxVolume = FMath::Clamp(M_SfxAndWeaponsVolume, RTSGameUserSettingsRanges::MinVolume, RTSGameUserSettingsRanges::MaxVolume);
	if (not FMath::IsNearlyEqual(ClampedSfxVolume, M_SfxAndWeaponsVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("SFX and weapons volume was out of range and has been clamped."));
		M_SfxAndWeaponsVolume = ClampedSfxVolume;
	}

	const float ClampedVoicelinesVolume = FMath::Clamp(M_VoicelinesVolume, RTSGameUserSettingsRanges::MinVolume, RTSGameUserSettingsRanges::MaxVolume);
	if (not FMath::IsNearlyEqual(ClampedVoicelinesVolume, M_VoicelinesVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("Voicelines volume was out of range and has been clamped."));
		M_VoicelinesVolume = ClampedVoicelinesVolume;
	}

	const float ClampedAnnouncerVolume = FMath::Clamp(M_AnnouncerVolume, RTSGameUserSettingsRanges::MinVolume, RTSGameUserSettingsRanges::MaxVolume);
	if (not FMath::IsNearlyEqual(ClampedAnnouncerVolume, M_AnnouncerVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("Announcer volume was out of range and has been clamped."));
		M_AnnouncerVolume = ClampedAnnouncerVolume;
	}

	const float ClampedTransmissionsAndCinematicsVolume = FMath::Clamp(
		M_TransmissionsAndCinematicsVolume,
		RTSGameUserSettingsRanges::MinVolume,
		RTSGameUserSettingsRanges::MaxVolume
	);
	if (not FMath::IsNearlyEqual(ClampedTransmissionsAndCinematicsVolume, M_TransmissionsAndCinematicsVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("Transmissions and cinematics volume was out of range and has been clamped."));
		M_TransmissionsAndCinematicsVolume = ClampedTransmissionsAndCinematicsVolume;
	}

	const float ClampedUiVolume = FMath::Clamp(M_UiVolume, RTSGameUserSettingsRanges::MinVolume, RTSGameUserSettingsRanges::MaxVolume);
	if (not FMath::IsNearlyEqual(ClampedUiVolume, M_UiVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("UI volume was out of range and has been clamped."));
		M_UiVolume = ClampedUiVolume;
	}

	const float ClampedAmbienceVolume = FMath::Clamp(M_AmbienceVolume, RTSGameUserSettingsRanges::MinVolume, RTSGameUserSettingsRanges::MaxVolume);
	if (not FMath::IsNearlyEqual(ClampedAmbienceVolume, M_AmbienceVolume))
	{
		RTSFunctionLibrary::ReportError(TEXT("Ambience volume was out of range and has been clamped."));
		M_AmbienceVolume = ClampedAmbienceVolume;
	}

	const float ClampedMouseSensitivity = FMath::Clamp(M_MouseSensitivity, RTSGameUserSettingsRanges::MinMouseSensitivity, RTSGameUserSettingsRanges::MaxMouseSensitivity);
	if (not FMath::IsNearlyEqual(ClampedMouseSensitivity, M_MouseSensitivity))
	{
		RTSFunctionLibrary::ReportError(TEXT("Mouse sensitivity was out of range and has been clamped."));
		M_MouseSensitivity = ClampedMouseSensitivity;
	}

	const float ClampedCameraMovementSpeedMultiplier = FMath::Clamp(
		M_CameraMovementSpeedMultiplier,
		RTSGameUserSettingsRanges::MinCameraMovementSpeedMultiplier,
		RTSGameUserSettingsRanges::MaxCameraMovementSpeedMultiplier
	);
	if (not FMath::IsNearlyEqual(ClampedCameraMovementSpeedMultiplier, M_CameraMovementSpeedMultiplier))
	{
		RTSFunctionLibrary::ReportError(TEXT("Camera movement speed multiplier was out of range and has been clamped."));
		M_CameraMovementSpeedMultiplier = ClampedCameraMovementSpeedMultiplier;
	}

	const float ClampedCameraPanSpeedMultiplier = FMath::Clamp(
		M_CameraPanSpeedMultiplier,
		RTSGameUserSettingsRanges::MinCameraPanSpeedMultiplier,
		RTSGameUserSettingsRanges::MaxCameraPanSpeedMultiplier
	);
	if (not FMath::IsNearlyEqual(ClampedCameraPanSpeedMultiplier, M_CameraPanSpeedMultiplier))
	{
		RTSFunctionLibrary::ReportError(TEXT("Camera pan speed multiplier was out of range and has been clamped."));
		M_CameraPanSpeedMultiplier = ClampedCameraPanSpeedMultiplier;
	}

	const float ClampedCameraShakeMultiplier = FMath::Clamp(
		M_CameraShakeMultiplier,
		RTSGameUserSettingsRanges::MinCameraShakeMultiplier,
		RTSGameUserSettingsRanges::MaxCameraShakeMultiplier
	);
	if (not FMath::IsNearlyEqual(ClampedCameraShakeMultiplier, M_CameraShakeMultiplier))
	{
		RTSFunctionLibrary::ReportError(TEXT("Camera shake multiplier was out of range and has been clamped."));
		M_CameraShakeMultiplier = ClampedCameraShakeMultiplier;
	}

	const float CurrentFrameRateLimit = GetFrameRateLimit();
	if (CurrentFrameRateLimit < RTSGameUserSettingsPrivate::MinFrameRateLimit)
	{
		RTSFunctionLibrary::ReportError(TEXT("Frame rate limit was negative and has been reset to unlimited."));
		SetFrameRateLimit(RTSGameUserSettingsPrivate::MinFrameRateLimit);
	}

	ApplyEnvironmentDensityClamps();
}

void URTSGameUserSettings::ApplyEnvironmentDensityClamps()
{
	ClampEnvironmentDensity(M_EnvironmentDetailDensity, TEXT("Environment detail density"));
	ClampEnvironmentDensity(M_FoliageDensity, TEXT("Foliage density"));
	ClampEnvironmentDensity(M_StoneDensity, TEXT("Stone density"));
}

void URTSGameUserSettings::ClampEnvironmentDensity(float& DensityToClamp, const TCHAR* DensityName)
{
	const float ClampedDensity = FMath::Clamp(
		DensityToClamp,
		RTSGameUserSettingsRanges::MinEnvironmentDensity,
		RTSGameUserSettingsRanges::MaxEnvironmentDensity
	);
	if (FMath::IsNearlyEqual(ClampedDensity, DensityToClamp))
	{
		return;
	}

	RTSFunctionLibrary::ReportError(FString::Printf(TEXT("%s was out of range and has been clamped."), DensityName));
	DensityToClamp = ClampedDensity;
}
