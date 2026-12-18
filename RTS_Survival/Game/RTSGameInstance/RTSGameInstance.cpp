#include "RTSGameInstance.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "DeveloperSettings/RTSGameInstancePIEDeveloperSettings.h"
#include "Blueprint/UserWidget.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Audio/Settings/RTSAudioDeveloperSettings.h"
#include "RTS_Survival/FactionSystem/FactionSelection/FactionPlayerController.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/Music/RTSMusicManager/RTSMusicManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/WorldCampaign/DeveloperSettings/WorldCampaignMapContentSettings.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

void URTSGameInstance::Init()
{
	Super::Init();

	// Bind to level loading delegates
	FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &URTSGameInstance::BeginLoadingScreen);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &URTSGameInstance::EndLoadingScreen);
	bIsLoadingProfileMap = true;

	// Create (but don’t configure) our music manager
	MusicManager = NewObject<URTSMusicManager>(this, URTSMusicManager::StaticClass());
	SetupMusicManager();

	InitializeAudioSettings();

	ApplyPIEStartupOverrides();
#if RTS_WITH_MAP_TESTS
	// Direct fight travel bypasses faction selection. Use the existing fallback before flags are painted.
	if (FRTSNetSmokeFight::Enabled() && not GetHasPlayerFaction())
	{
		SetPlayerFaction(ERTSFaction::GerStrikeDivision);
	}
#endif
}


void URTSGameInstance::ApplyPIEStartupOverrides()
{
#if WITH_EDITOR
	if (not GetShouldApplyPIEStartupOverrides())
	{
		return;
	}

	const URTSGameInstancePIEDeveloperSettings* const PIEStartupSettings = GetDefault<URTSGameInstancePIEDeveloperSettings>();
	if (PIEStartupSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("PIE startup settings were missing while initializing the game instance."));
		return;
	}

	if (not PIEStartupSettings->bApplyPIEStartupOverrides)
	{
		return;
	}

	FCampaignGenerationSettings PIECampaignGenerationSettings;
	PIECampaignGenerationSettings.bAreSettingsLoaded = true;
	PIECampaignGenerationSettings.GenerationSeed = PIEStartupSettings->CampaignGenerationSeed;
	PIECampaignGenerationSettings.EnemyWorldPersonality = PIEStartupSettings->EnemyWorldPersonality;
	SetCampaignGenerationSettings(PIECampaignGenerationSettings);

	FRTSGameDifficulty PIEGameDifficulty;
	PIEGameDifficulty.DifficultyLevel = PIEStartupSettings->DifficultyLevel;
	PIEGameDifficulty.DifficultyPercentage = PIEStartupSettings->DifficultyPercentage;
	PIEGameDifficulty.bIsInitialized = true;
	SetSelectedGameDifficulty(PIEGameDifficulty);
	SetVehicleBalance(PIEStartupSettings->VehicleBalance);

	SetPlayerFaction(PIEStartupSettings->PlayerFaction);
	SetPlayerCommander(PIEStartupSettings->PlayerCommander);
	SetAllowUnitVariantSelection(PIEStartupSettings->bAllowUnitVariantSelection);
	SetWorldMissionContext(PIEStartupSettings->WorldMissionContext);
	
#endif
}

bool URTSGameInstance::GetShouldApplyPIEStartupOverrides() const
{
#if WITH_EDITOR
	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}

	return World->WorldType == EWorldType::PIE;
#else
	return false;
#endif
}

void URTSGameInstance::SetPreGameLaunchRequest(
	const ERTSPreGameSetupFlow SetupFlow,
	const TSoftObjectPtr<UWorld> DestinationMap)
{
	const FRTSPreGameLaunchRequest NewLaunchRequest(SetupFlow, DestinationMap);
	if (not NewLaunchRequest.GetIsValid())
	{
		M_PreGameLaunchRequest.Reset();
		RTSFunctionLibrary::ReportError(
			"URTSGameInstance::SetPreGameLaunchRequest - Setup flow or destination map was not initialized."
		);
		return;
	}

	M_PreGameLaunchRequest = NewLaunchRequest;
}

void URTSGameInstance::ResetPreGameLaunchRequest()
{
	M_PreGameLaunchRequest.Reset();
}

FRTSPreGameLaunchRequest URTSGameInstance::GetPreGameLaunchRequest() const
{
	return M_PreGameLaunchRequest;
}

void URTSGameInstance::SetCampaignGenerationSettings(const FCampaignGenerationSettings& Settings)
{
	M_CampaignGenerationSettings = Settings;
	M_CampaignGenerationSettings.bAreSettingsLoaded = true;
	if (Settings.bNeedsToGenerateCampaign)
	{
		// A new campaign must not inherit the result of an operation from the campaign before it.
		M_WorldMissionResult = FWorldMissionResult();
	}
}

FCampaignGenerationSettings URTSGameInstance::GetCampaignGenerationSettings() const
{
	return M_CampaignGenerationSettings;
}

void URTSGameInstance::SetSelectedGameDifficultyForRestart(const FRTSGameDifficulty& Difficulty)
{
	M_SelectedGameDifficulty = Difficulty;
	bM_RestartWithNewDifficultyRequested = true;
}

bool URTSGameInstance::ConsumeRestartWithNewDifficultyRequest()
{
	const bool bRestartWithNewDifficultyRequested = bM_RestartWithNewDifficultyRequested;
	bM_RestartWithNewDifficultyRequested = false;
	return bRestartWithNewDifficultyRequested;
}

void URTSGameInstance::SetPlayerFaction(const ERTSFaction Faction)
{
	M_PlayerFaction = Faction;
	bM_IsPlayerFactionChosenByPlayer = false;
}

void URTSGameInstance::SetPlayerChosenFaction(const ERTSFaction Faction)
{
	M_PlayerFaction = Faction;
	bM_IsPlayerFactionChosenByPlayer = true;
}

ERTSFaction URTSGameInstance::GetPlayerFaction() const
{
	if(M_PlayerFaction == ERTSFaction::NotInitialised)
	{
		RTSFunctionLibrary::ReportError(TEXT("Player faction was requested before it was set. See GameInstance"));
		return ERTSFaction::GerStrikeDivision;
	}
	return M_PlayerFaction;
}

bool URTSGameInstance::GetHasPlayerFaction() const
{
	return M_PlayerFaction != ERTSFaction::NotInitialised;
}

bool URTSGameInstance::GetHasPlayerCommander() const
{
	return M_PlayerCommander != ERTSCommander::NoCommander;
}

ERTSCommander URTSGameInstance::GetPlayerCommander() const
{
	if (M_PlayerCommander == ERTSCommander::NoCommander )
	{
		RTSFunctionLibrary::ReportError("No commander was set in game instance while it was requested!!"
								  "Failed to Load PIE settings?");
		return ERTSCommander::NoCommander;
	}
	return M_PlayerCommander;
}

void URTSGameInstance::SetWorldMissionContext(const FWorldMissionContext& WorldMissionContext)
{
	M_WorldMissionContext = WorldMissionContext;
}

void URTSGameInstance::ResetWorldMissionContext()
{
	M_WorldMissionContext = FWorldMissionContext();
}

bool URTSGameInstance::ReportWorldMissionResult(const EWorldMissionOutcome Outcome)
{
	if (not M_WorldMissionContext.GetIsCampaignOperation() || Outcome == EWorldMissionOutcome::None)
	{
		return false;
	}

	M_WorldMissionResult.Outcome = Outcome;
	M_WorldMissionResult.SourceAnchorKey = M_WorldMissionContext.SourceAnchorKey;
	M_WorldMissionResult.SourceDivisionKey = M_WorldMissionContext.SourceDivisionKey;
	M_WorldMissionResult.SourceRelaySlot = M_WorldMissionContext.SourceRelaySlot;
	M_WorldMissionResult.EnteringDivisionOutcomes.Reset();
	OnWorldMissionResultReporting.Broadcast(M_WorldMissionResult);
	return true;
}

FWorldMissionResult URTSGameInstance::ConsumeWorldMissionResult()
{
	const FWorldMissionResult ConsumedResult = M_WorldMissionResult;
	M_WorldMissionResult = FWorldMissionResult();
	ResetWorldMissionContext();
	return ConsumedResult;
}

void URTSGameInstance::RequestLoadSavedCampaign()
{
	M_CampaignGenerationSettings.bNeedsToGenerateCampaign = false;
	M_CampaignGenerationSettings.bAreSettingsLoaded = true;
}

TSoftObjectPtr<UWorld> URTSGameInstance::GetWorldCampaignMap()
{
	return TSoftObjectPtr<UWorld>(UWorldCampaignMapContentSettings::Get()->WorldCampaignMap);
}

void URTSGameInstance::Shutdown()
{
	if (MusicManager)
	{
		MusicManager->TeardownForOldWorld();
		// no RemoveFromRoot needed since we never called AddToRoot()
	}
	Super::Shutdown();
}

void URTSGameInstance::InitializeAudioSettings()
{
	const URTSAudioDeveloperSettings* const AudioSettings = GetDefault<URTSAudioDeveloperSettings>();
	if (AudioSettings == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("Audio settings were missing while initializing audio."));
		return;
	}

	if (AudioSettings->UserSettingsSoundMix.IsNull())
	{
		RTSFunctionLibrary::ReportError(TEXT("UserSettingsSoundMix is not configured in RTSAudioSettings."));
		return;
	}

	USoundMix* const SettingsSoundMix = AudioSettings->UserSettingsSoundMix.LoadSynchronous();
	if (SettingsSoundMix == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("Failed to load UserSettingsSoundMix from RTSAudioSettings."));
		return;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("World was null while initializing audio settings."));
		return;
	}

	EnsureSoundMixHasAudioClasses(SettingsSoundMix, AudioSettings->SoundClassesByType);
	UGameplayStatics::PushSoundMixModifier(World, SettingsSoundMix);
}

void URTSGameInstance::EnsureSoundMixHasAudioClasses(
	USoundMix* SettingsSoundMix,
	const TMap<ERTSAudioType, TSoftObjectPtr<USoundClass>>& SoundClassesByType)
{
	if (SettingsSoundMix == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("Sound mix was null while validating audio classes."));
		return;
	}

	const float DefaultAdjusterVolume = 1.0f;
	const float DefaultAdjusterPitch = 1.0f;
	const bool bDefaultApplyToChildren = true;

	for (const TPair<ERTSAudioType, TSoftObjectPtr<USoundClass>>& AudioEntry : SoundClassesByType)
	{
		if (AudioEntry.Value.IsNull())
		{
			RTSFunctionLibrary::ReportError(TEXT("Audio settings sound class map contains a null entry."));
			continue;
		}

		USoundClass* const SoundClass = AudioEntry.Value.LoadSynchronous();
		if (SoundClass == nullptr)
		{
			RTSFunctionLibrary::ReportError(TEXT("Failed to load a sound class from RTSAudioSettings."));
			continue;
		}

		bool bSoundClassFound = false;
		for (const FSoundClassAdjuster& Adjuster : SettingsSoundMix->SoundClassEffects)
		{
			if (Adjuster.SoundClassObject == SoundClass)
			{
				bSoundClassFound = true;
				break;
			}
		}

		if (bSoundClassFound)
		{
			continue;
		}

		RTSFunctionLibrary::ReportError(TEXT("Sound mix is missing a sound class adjuster entry."));

		FSoundClassAdjuster NewAdjuster;
		NewAdjuster.SoundClassObject = SoundClass;
		NewAdjuster.VolumeAdjuster = DefaultAdjusterVolume;
		NewAdjuster.PitchAdjuster = DefaultAdjusterPitch;
		NewAdjuster.bApplyToChildren = bDefaultApplyToChildren;
		SettingsSoundMix->SoundClassEffects.Add(NewAdjuster);
	}
}


void URTSGameInstance::BeginLoadingScreen(const FString& MapName)
{
	DropCampaignOperationWhenLeavingItsLevel(MapName);
	DropSkirmishMatchWhenLeavingItsLevel(MapName);
}

void URTSGameInstance::DropCampaignOperationWhenLeavingItsLevel(const FString& MapName)
{
	if (not M_WorldMissionContext.GetIsCampaignOperation())
	{
		return;
	}

	const FString LoadingLevelShortName = FPackageName::GetShortName(UWorld::RemovePIEPrefix(MapName));
	const FString WorldCampaignMapShortName = FPackageName::GetShortName(
		UWorldCampaignMapContentSettings::Get()->WorldCampaignMap.GetLongPackageName());
	const bool bIsOperationLevel = LoadingLevelShortName.Equals(M_WorldMissionContext.OperationLevelShortName,
	                                                            ESearchCase::IgnoreCase);
	const bool bIsWorldCampaignMap = LoadingLevelShortName.Equals(WorldCampaignMapShortName, ESearchCase::IgnoreCase);
	if (bIsOperationLevel || bIsWorldCampaignMap)
	{
		return;
	}

	M_WorldMissionResult = FWorldMissionResult();
	ResetWorldMissionContext();
}

void URTSGameInstance::SetSkirmishMatchSetup(const FSkirmishMatchSetup& Setup)
{
	M_SkirmishMatchSetup = Setup;
	bM_IsSkirmishMatchActive = not Setup.MapPackageName.IsEmpty();
}

void URTSGameInstance::DropSkirmishMatchWhenLeavingItsLevel(const FString& MapName)
{
	if (not bM_IsSkirmishMatchActive)
	{
		return;
	}
	const FString LoadingLevelShortName = FPackageName::GetShortName(UWorld::RemovePIEPrefix(MapName));
	const bool bIsSkirmishLevel = LoadingLevelShortName.Equals(
		FPackageName::GetShortName(M_SkirmishMatchSetup.MapPackageName), ESearchCase::IgnoreCase);
	const bool bIsFactionSelection = LoadingLevelShortName.Equals(
		USkirmishLauncher::GetFactionSelectionMapShortName(), ESearchCase::IgnoreCase);
	if (bIsSkirmishLevel || bIsFactionSelection)
	{
		return;
	}
	bM_IsSkirmishMatchActive = false;
}

void URTSGameInstance::SetWorldMissionOperationLevel(const TSoftObjectPtr<UWorld>& OperationLevel)
{
	M_WorldMissionContext.OperationLevelShortName = FPackageName::GetShortName(OperationLevel.GetLongPackageName());
}

void URTSGameInstance::EndLoadingScreen(UWorld* LoadedWorld)
{
}

void URTSGameInstance::StopLoadingScreen()
{
}
