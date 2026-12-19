namespace RTSMissionStart
{
	struct FSettings
	{
		ERTSFaction Faction = ERTSFaction::GerBreakthroughDoctrine;
		ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
		int32 Seed = 1729;
		ERTSCommander Commander = ERTSCommander::BalancedCommander;
	};

	static FSettings Resolve(const FRTSCoopMatchSetup* Setup)
	{
		return Setup ? FSettings{Setup->Host.Choices.Faction, Setup->Shared.Difficulty, int32(Setup->Seed),
			Setup->Host.Choices.Commander} : FSettings{};
	}
}

void AMissionManager::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (FRTSStartGate::Matches && FRTSStartGate::Marked(GetWorld()))
	{
		if (GetNetMode() == NM_Client)
		{
			SetActorTickEnabled(false);
			return;
		}
		auto Initialize = [Weak = TWeakObjectPtr<AMissionManager>(this)]()
		{
			auto* const Manager = Weak.Get();
			if (not Manager)
			{
				return;
			}
			const auto Settings = RTSMissionStart::Resolve(URTSLobbyService::Frozen(Manager->GetWorld()));
			Manager->M_PlayerFaction = Settings.Faction;
			Manager->M_CampaignGenerationSettings.GenerationSeed = Settings.Seed;
			Manager->M_CampaignGenerationSettings.bAreSettingsLoaded = true;
			const auto* const Tuning = GetDefault<URTSGameDifficultySettings>();
			Manager->SetMissionDifficulty(Tuning->DifficultyPercentageByLevel.FindRef(Settings.Difficulty), Settings.Difficulty);
		};
		if (not FRTSStartGate::Queue(GetWorld(), Initialize))
		{
			Initialize();
		}
		return;
	}
	PostInit_CheckOverrideFaction();
	PostInit_CheckOverrideCommander();

	SetFactionAndCampaignGenerationSettingsWithGameInstance();
	SetGameDifficultyWithGameInstance();
}

void AMissionManager::BeginPlay()
{
	Super::BeginPlay();
	const bool bMatch = FRTSStartGate::Matches && FRTSStartGate::Marked(GetWorld());
	if (bMatch && GetNetMode() == NM_Client)
	{
		SetActorTickEnabled(false);
		return;
	}
	M_CompletedMissionClassPaths.Empty();
	M_FailedMissionClassPaths.Empty();
	BeginPlay_InitPlayerController();
	BeginPlay_InitMissionScheduler();
	BeginPlay_InitMissionTriggerVolumesManager();
	if (not bMatch)
	{
		BeginPlay_CheckForDifficultyOverrideWithWidget();
	}
	BeginPlay_InitUnexploredFogReveal();
	BeginPlay_InitPlayerSquadSafetyNet();
	BeginPlay_InitAmbience();
	BeginPlay_InitDynamicMusic();
	BeginPlay_InitDivisionEntries();
}

ERTSCommander AMissionManager::GetPlayerCommander() const
{
	if (FRTSStartGate::Matches && FRTSStartGate::Marked(GetWorld()))
	{
		return RTSMissionStart::Resolve(URTSLobbyService::Frozen(GetWorld())).Commander;
	}
	URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (not IsValid(GameInstance))
	{
		RTSFunctionLibrary::ReportError("no valid game instance in GetPlayerCommander");
		return ERTSCommander();
	}
	return GameInstance->GetPlayerCommander();
}

int32 AMissionManager::GetGenerationSeed()
{
	if (FRTSStartGate::Matches && FRTSStartGate::Marked(GetWorld()))
	{
		return RTSMissionStart::Resolve(URTSLobbyService::Frozen(GetWorld())).Seed;
	}
	if (not M_CampaignGenerationSettings.bAreSettingsLoaded)
	{
		RTSFunctionLibrary::ReportError(
			"Mission manager requested campaign generation seed but settings were not loaded."
			"\n WILL LOAD BACKUP PIE SETTINGS INSTEAD");
		SetGameCampaignGenerationSettingsWithBackupSettingsFromPIE();
	}
	return M_CampaignGenerationSettings.GenerationSeed;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSMissionStartTest, "RTS.Net.Start.FrozenMission",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRTSMissionStartTest::RunTest(const FString&)
{
	FRTSCoopMatchSetup Setup;
	Setup.Host.Choices.Faction = ERTSFaction::GerStrikeDivision;
	Setup.Shared.Difficulty = ERTSGameDifficulty::Hard;
	Setup.Seed = 71;
	Setup.Host.Choices.Commander = ERTSCommander::LuftwaffeLiaison;
	const auto Settings = RTSMissionStart::Resolve(&Setup);
	TestTrue(TEXT("frozen host mission"), Settings.Faction == Setup.Host.Choices.Faction
		&& Settings.Difficulty == Setup.Shared.Difficulty && Settings.Seed == 71
		&& Settings.Commander == Setup.Host.Choices.Commander);
	TestTrue(TEXT("tuning installed"), GetDefault<URTSGameDifficultySettings>()->DifficultyPercentageByLevel.Contains(Settings.Difficulty));
	return true;
}
#endif
