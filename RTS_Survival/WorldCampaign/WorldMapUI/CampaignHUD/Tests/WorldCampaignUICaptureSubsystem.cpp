// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldCampaignUICaptureSubsystem.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "UnrealEngine.h"
#include "RTS_Survival/Game/RTSGameInstance/GameInstCampaignGenerationSettings/GameInstCampaignGenerationSettings.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/Types/MovePlayerCameraTypes.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldCampaign/CampaignGeneration/GeneratorWorldCampaign/GeneratorWorldCampaign.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignProgressManager.h"
#include "RTS_Survival/WorldCampaign/CommanderMapKit/WorldCommanderMapKitTypes.h"
#include "RTS_Survival/WorldCampaign/EnemyTurn/WorldEnemyTurnDirector.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignRules.h"
#include "RTS_Survival/WorldCampaign/CampaignProgress/WorldCampaignRulesSettings.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainManager.h"
#include "RTS_Survival/WorldCampaign/WorldBuildNodes/WorldBuildNode.h"
#include "RTS_Survival/WorldCampaign/WorldFow/WorldFowManager.h"
#include "RTS_Survival/WorldCampaign/WorldCountryOccupation/WorldCountryOccupationRegulator.h"
#include "RTS_Survival/WorldCampaign/WorldMapObjects/AnchorPoint/AnchorPoint.h"
#include "RTS_Survival/WorldCampaign/WorldBuildNodes/WorldBuildNodeManager.h"
#include "RTS_Survival/WorldCampaign/WorldMapObjects/Objects/WorldMissionObject/WorldMissionObject.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/AsyncWorldGeneration/W_AsyncWorldGeneration.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/BuildSites/W_WorldBuildSitePanel.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/CampaignHUD/W_WorldCampaignHUD.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/FreezeRelay/W_WorldRelayPanel.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/CommanderPanel/W_WorldCommanderPanel.h"
#include "RTS_Survival/WorldCampaign/CampaignTech/WorldCampaignTechSettings.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/TechWheel/W_WorldTechWheel.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/W_WorldMenu.h"
#include "RTS_Survival/WorldCampaign/WorldPlayer/Controller/WorldCameraController/WorldCameraController.h"
#include "RTS_Survival/WorldCampaign/WorldPlayer/Controller/WorldPlayerController.h"
#include "RTS_Survival/WorldCampaign/WorldPlayer/Controller/WorldPlayerProfileAndUIManager/WorldProfileAndUIManager.h"
#include "RTS_Survival/WorldCampaign/WorldStatics/FRTS_WorldStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldCampaignUICapture, Log, All);

namespace WorldCampaignUICaptureConstants
{
	const TCHAR* const CommandLineSwitch = TEXT("WorldCampaignUICapture");
	const TCHAR* const SaveSlotSwitch = TEXT("-RTSWorldCampaignSaveSlot=");
	// Optional: clears every anchor of this country before the first picture, to see the liberated country reveal.
	const TCHAR* const LiberateCountrySwitch = TEXT("-WorldCampaignLiberateCountry=");
	// Optional: camera distance for the pictures; the controller clamps it to its zoom limits.
	const TCHAR* const ZoomSwitch = TEXT("-WorldCampaignCaptureZoom=");
	const TCHAR* const FocusSwitch = TEXT("-WorldCampaignCaptureFocus=");
	// Optional: pays this many freeze points before the first picture, to see the relay chain.
	const TCHAR* const FreezePointsSwitch = TEXT("-WorldCampaignFreezePoints=");
	// Optional, with the freeze points: destroys the relay of this slot (0 = at the engine).
	const TCHAR* const DestroyRelaySwitch = TEXT("-WorldCampaignDestroyRelay=");
	const TCHAR* const RevealAllSwitch = TEXT("WorldCampaignRevealRelays");
	// -WorldCampaignOpenRelay=<slot>: opens the relay plate; with -WorldCampaignHoldRelayRoad the places between the
	// player's HQ and that relay count as cleared, so the relay is in reach.
	const TCHAR* const OpenRelaySwitch = TEXT("-WorldCampaignOpenRelay=");
	const TCHAR* const HoldRelayRoadSwitch = TEXT("WorldCampaignHoldRelayRoad");
	// -WorldCampaignCommitRelay=<slot>: commits the attack on that relay as the pending operation and saves.
	const TCHAR* const CommitRelaySwitch = TEXT("-WorldCampaignCommitRelay=");
	// With -WorldCampaignOpenRelay: presses the plate's Attack button, which opens the mission level.
	const TCHAR* const AttackRelaySwitch = TEXT("WorldCampaignAttackRelay");
	// After the first picture every working relay in sight fires; six timed pictures follow, then the run ends.
	const TCHAR* const RelayVolleySwitch = TEXT("WorldCampaignRelayVolley");
	// Seconds after the volley starts: muzzle, flight, first impacts, last impacts.
	const double RelayVolleyPictureSeconds[] = {0.25, 0.9, 1.6, 2.5, 3.4, 4.6};
	constexpr double RelayVolleyQuitSeconds = 5.6;
	const TCHAR* const OutputFolder = TEXT("WorldCampaignUICapture");
	// The same seed the deck builder capture uses, so both look at the same campaign.
	constexpr int32 WorldCampaignGenerationSeed = 1337;
	constexpr double MenuBuildSeconds = 3.0;
	constexpr double SettleSeconds = 1.5;
	constexpr double CaptureSeconds = 0.7;
	const FIntPoint CaptureResolution(1920, 1080);
	// Enough to buy the buildings and tech nodes the steps buy.
	constexpr int32 CaptureRadixite = 2000;
	constexpr int32 CaptureBlueprints = 12;
	constexpr int32 CaptureFreezeStage = 2;
	constexpr int32 CaptureFreezePoints = 20;
	const FName HeavyRimNodeId(TEXT("Hvy_4"));
	const FName FirstInfantryPathNodeId(TEXT("Inf_0"));
	const FName FirstInfantryTechNodeId(TEXT("Inf_1"));
}

bool UWorldCampaignUICaptureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), WorldCampaignUICaptureConstants::CommandLineSwitch);
#endif
}

void UWorldCampaignUICaptureSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	using namespace WorldCampaignUICaptureConstants;
	Super::OnWorldBeginPlay(InWorld);
	FString SaveSlotName;
	if (not FParse::Value(FCommandLine::Get(), SaveSlotSwitch, SaveSlotName) || SaveSlotName.IsEmpty())
	{
		// A new campaign saves on its first turn; without its own slot that would replace the real campaign.
		UE_LOG(LogRTSWorldCampaignUICapture, Error, TEXT("UICAPTURE refused: pass %s<name>"), SaveSlotSwitch);
		FPlatformMisc::RequestExit(false, TEXT("WorldCampaignUICapture"));
		return;
	}

	RTSFunctionLibrary::PushModalDialogSuppression();
	SeedGameInstanceForWorldCampaign();
	FSystemResolution::RequestResolutionChange(CaptureResolution.X, CaptureResolution.Y, EWindowMode::Windowed);
	EnterPhase(EPhase::WaitingForCampaign);
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE started"));
}

void UWorldCampaignUICaptureSubsystem::SeedGameInstanceForWorldCampaign() const
{
	URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(this);
	if (not IsValid(GameInstance))
	{
		UE_LOG(LogRTSWorldCampaignUICapture, Warning, TEXT("UICAPTURE no RTS game instance to seed"));
		return;
	}

	// The map is started directly, so the main menu never set these.
	FCampaignGenerationSettings GenerationSettings;
	GenerationSettings.bNeedsToGenerateCampaign = true;
	GenerationSettings.GenerationSeed = WorldCampaignUICaptureConstants::WorldCampaignGenerationSeed;
	GenerationSettings.bAreSettingsLoaded = true;
	GameInstance->SetCampaignGenerationSettings(GenerationSettings);
	FRTSGameDifficulty Difficulty;
	Difficulty.bIsInitialized = true;
	GameInstance->SetSelectedGameDifficulty(Difficulty);
	GameInstance->SetPlayerFaction(ERTSFaction::GerBreakthroughDoctrine);
	GameInstance->SetPlayerCommander(ERTSCommander::LuftwaffeLiaison);
}

AWorldPlayerController* UWorldCampaignUICaptureSubsystem::GetWorldController() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? Cast<AWorldPlayerController>(World->GetFirstPlayerController()) : nullptr;
}

UW_WorldMenu* UWorldCampaignUICaptureSubsystem::FindReadyWorldMenu() const
{
	UWorld* const World = GetWorld();
	const AWorldPlayerController* const WorldController = GetWorldController();
	if (not IsValid(World) || not IsValid(WorldController))
	{
		return nullptr;
	}

	// The loading screen is removed once the campaign is generated.
	TArray<UUserWidget*> LoadingScreens;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, LoadingScreens, UW_AsyncWorldGeneration::StaticClass(), false);
	if (LoadingScreens.Num() > 0)
	{
		return nullptr;
	}

	const UWorldProfileAndUIManager* const ProfileManager = WorldController->FindComponentByClass<
		UWorldProfileAndUIManager>();
	return IsValid(ProfileManager) ? ProfileManager->GetWorldMenu() : nullptr;
}

void UWorldCampaignUICaptureSubsystem::HoldCameraAgainstEdgeScroll() const
{
	const AWorldPlayerController* const WorldController = GetWorldController();
	UWorldCameraController* const CameraController = IsValid(WorldController)
		                                                 ? WorldController->FindComponentByClass<UWorldCameraController>()
		                                                 : nullptr;
	if (IsValid(CameraController) && not CameraController->GetIsCameraMovementDisabled())
	{
		CameraController->SetIsCameraMovementDisabled(true);
	}
}

void UWorldCampaignUICaptureSubsystem::Tick(float DeltaTime)
{
	using namespace WorldCampaignUICaptureConstants;
	switch (M_Phase)
	{
	case EPhase::WaitingForCampaign:
		HoldCameraAgainstEdgeScroll();
		if (GetSecondsInPhase() >= MenuBuildSeconds && IsValid(FindReadyWorldMenu()))
		{
			EnterPhase(EPhase::ApplyingStep);
		}
		break;
	case EPhase::ApplyingStep:
		M_CurrentStepName = ApplyStep(M_StepIndex);
		if (M_CurrentStepName.IsEmpty())
		{
			Finish();
			break;
		}
		EnterPhase(EPhase::Settling);
		break;
	case EPhase::Settling:
		if (GetSecondsInPhase() >= SettleSeconds)
		{
			CaptureStep();
			EnterPhase(EPhase::WaitingForCapture);
		}
		break;
	case EPhase::WaitingForCapture:
		if (GetSecondsInPhase() < CaptureSeconds)
		{
			break;
		}
		if (M_StepIndex == 0 && TryStartRelayVolley())
		{
			break;
		}
		++M_StepIndex;
		EnterPhase(EPhase::ApplyingStep);
		break;
	case EPhase::RelayVolley:
		Tick_RelayVolley();
		break;
	default:
		break;
	}
}

FString UWorldCampaignUICaptureSubsystem::ApplyStep(const int32 StepIndex)
{
	using namespace WorldCampaignUICaptureConstants;
	AWorldPlayerController* const Controller = GetWorldController();
	UW_WorldMenu* const WorldMenu = FindReadyWorldMenu();
	UW_WorldCampaignHUD* const CampaignHUD = IsValid(WorldMenu) ? WorldMenu->GetCampaignHUD() : nullptr;
	if (not IsValid(Controller) || not IsValid(CampaignHUD))
	{
		UE_LOG(LogRTSWorldCampaignUICapture, Error, TEXT("UICAPTURE the campaign HUD is missing"));
		return FString();
	}

	UW_WorldCommanderPanel* const CommanderPanel = CampaignHUD->GetCommanderPanel();
	UW_WorldTechWheel* const TechWheel = WorldMenu->GetTechWheel();
	switch (StepIndex)
	{
	case 0:
		if (UWorldCampaignProgressManager* ProgressManager = Controller->GetWorldCampaignProgressManager())
		{
			FWorldMapResources CaptureResources;
			CaptureResources.Radixite = CaptureRadixite;
			CaptureResources.Blueprints = CaptureBlueprints;
			ProgressManager->AddResources(CaptureResources);
		}
		ApplyStep_LiberateCountryFromCommandLine(*Controller);
		ApplyStep_ZoomFromCommandLine(*Controller);
		ApplyStep_FreezeChainFromCommandLine(*Controller);
		CampaignHUD->RefreshAtTurnStart();
		return TEXT("01_map");
	case 1:
		ApplyStep_OpenBuildSite(*Controller, *CampaignHUD);
		return TEXT("02_build_site");
	case 2:
		ApplyStep_BuildOnSite(*CampaignHUD);
		return TEXT("03_build_site_built");
	case 3:
		CampaignHUD->CloseBuildSite();
		if (IsValid(CommanderPanel))
		{
			CommanderPanel->ShowAbilityTooltipForCapture(true);
		}
		return TEXT("04_commander_tooltip");
	case 4:
		if (IsValid(CommanderPanel))
		{
			CommanderPanel->ShowAbilityTooltipForCapture(false);
		}
		WorldMenu->UpdateMenuForNewFocus(EWorldUIFocusState::TechTree);
		return TEXT("05_tech_wheel");
	case 5:
		if (IsValid(TechWheel))
		{
			TechWheel->SelectNodeForCapture(HeavyRimNodeId);
		}
		return TEXT("06_tech_wheel_key_selected");
	case 6:
		ApplyStep_BuyTechNodes(*WorldMenu);
		return TEXT("07_tech_wheel_bought");
	case 7:
		SelectTechnologyNode(TechWheel, ETechnology::Tech_Tungsten88);
		return TEXT("08_tech_wheel_weapon_tech_reading");
	case 8:
		// The weapon changes of a technology are read off hidden vehicles, which takes longer than one step.
		return TEXT("09_tech_wheel_weapon_tech");
	case 9:
		SelectTechnologyNode(TechWheel, ETechnology::Tech_AutoLoader);
		return TEXT("10_tech_wheel_autoloader_reading");
	case 10:
	case 11:
	case 12:
		// Four vehicle classes load first, so this one needs the longest wait.
		return FString::Printf(TEXT("%02d_tech_wheel_autoloader_wait"), StepIndex + 1);
	case 13:
		return TEXT("14_tech_wheel_autoloader");
	case 14:
		SelectTechnologyNode(TechWheel, ETechnology::Tech_Spalliners);
		return TEXT("15_tech_wheel_many_units");
	case 15:
		WorldMenu->UpdateMenuForNewFocus(EWorldUIFocusState::World);
		ApplyStep_PlayEnemyTurn(*Controller);
		return TEXT("16_enemy_reaction");
	case 16:
		ApplyStep_ShowFreezeAndCooldown(*Controller, *CampaignHUD);
		return TEXT("17_freeze_and_cooldown");
	default:
		return FString();
	}
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_LiberateCountryFromCommandLine(AWorldPlayerController& Controller) const
{
#if !UE_BUILD_SHIPPING
	FString CountryName;
	if (not FParse::Value(FCommandLine::Get(), WorldCampaignUICaptureConstants::LiberateCountrySwitch, CountryName)
		|| CountryName.IsEmpty())
	{
		return;
	}

	UWorldCampaignProgressManager* const ProgressManager = Controller.GetWorldCampaignProgressManager();
	TActorIterator<AGeneratorWorldCampaign> GeneratorIterator(GetWorld());
	const AGeneratorWorldCampaign* const Generator = GeneratorIterator ? *GeneratorIterator : nullptr;
	const UWorldCountryOccupationRegulator* const Regulator =
		IsValid(Generator) ? Generator->FindComponentByClass<UWorldCountryOccupationRegulator>() : nullptr;
	if (not IsValid(ProgressManager) || not IsValid(Regulator))
	{
		UE_LOG(LogRTSWorldCampaignUICapture, Error, TEXT("UICAPTURE liberate: no progress manager or regulator"));
		return;
	}

	const FName CountryId(*CountryName);
	int32 ClearedAnchors = 0;
	for (const TObjectPtr<AAnchorPoint>& AnchorPoint : Generator->GetPlacementState().CachedAnchors)
	{
		if (IsValid(AnchorPoint) && Regulator->GetCountryIdForAnchorKey(AnchorPoint->GetAnchorKey()) == CountryId)
		{
			ProgressManager->Debug_MarkAnchorClearedForCapture(AnchorPoint->GetAnchorKey());
			++ClearedAnchors;
		}
	}

	FString KnownCountries;
	for (const FName KnownCountryId : Regulator->GetCountryIds())
	{
		KnownCountries += KnownCountryId.ToString() + TEXT(" ");
	}
	UE_LOG(LogRTSWorldCampaignUICapture, Display,
	       TEXT("UICAPTURE liberate country=%s clearedAnchors=%d targets=%d fullyLiberated=%d known=[%s]"),
	       *CountryName, ClearedAnchors, Regulator->GetTargetCount(CountryId),
	       Regulator->GetIsCountryFullyLiberated(CountryId) ? 1 : 0, *KnownCountries);
#endif
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_FreezeChainFromCommandLine(
	const AWorldPlayerController& Controller) const
{
#if !UE_BUILD_SHIPPING
	int32 FreezePoints = 0;
	UWorldCampaignProgressManager* const ProgressManager = Controller.GetWorldCampaignProgressManager();
	UWorldFreezeChainManager* const FreezeChainManager = Controller.GetWorldFreezeChainManager();
	if (not IsValid(ProgressManager) || not IsValid(FreezeChainManager)
		|| not FParse::Value(FCommandLine::Get(), WorldCampaignUICaptureConstants::FreezePointsSwitch, FreezePoints))
	{
		return;
	}

	// Pays the points as the enemy turn would, so the relay chain can be looked at without playing the turns.
	FWorldEnemyTurnState& EnemyTurnState = ProgressManager->GetMutableProgressState().EnemyTurn;
	const FWorldFreezeAdvance FreezeAdvance = WorldCampaignRules::AdvanceFreeze(
		UWorldCampaignRulesSettings::GetNumbers(), EnemyTurnState.FreezeProgressPoints, EnemyTurnState.FreezeStage,
		FreezePoints);
	EnemyTurnState.FreezeProgressPoints = FreezeAdvance.NewProgressPoints;
	EnemyTurnState.FreezeStage = FreezeAdvance.NewStage;
	FreezeChainManager->RefreshFreezeChain();

	int32 RelaySlotToDestroy = INDEX_NONE;
	const bool bWasDestroyed = FParse::Value(FCommandLine::Get(), WorldCampaignUICaptureConstants::DestroyRelaySwitch,
	                                         RelaySlotToDestroy)
		&& FreezeChainManager->DestroyRelay(RelaySlotToDestroy);
	const FWorldFreezeChainSnapshot Snapshot = FreezeChainManager->GetFreezeChainSnapshot();
	// Optional: opens the fog around every relay, to look at the relay pieces themselves.
	AWorldFowManager* const FowManager = Controller.GetWorldFowManager();
	if (IsValid(FowManager) && FParse::Param(FCommandLine::Get(), WorldCampaignUICaptureConstants::RevealAllSwitch))
	{
		constexpr float RelayRevealRadius = 900.f;
		constexpr float RelayRevealFalloff = 200.f;
		for (int32 RelaySlot = 0; RelaySlot < Snapshot.RelaysBuilt; ++RelaySlot)
		{
			FWorldFowRevealSource RevealSource;
			RevealSource.SourceId = FName(*FString::Printf(TEXT("CaptureRelay%d"), RelaySlot));
			RevealSource.RevealRadius = RelayRevealRadius;
			RevealSource.RevealFalloff = RelayRevealFalloff;
			if (FreezeChainManager->TryGetRelayLocation(RelaySlot, RevealSource.WorldLocation))
			{
				FowManager->SetRevealSource(RevealSource);
			}
		}
		FowManager->RefreshWorldFow();
	}
	ApplyStep_RelayAttackFromCommandLine(Controller);
	FVector ChainHeadLocation = FVector::ZeroVector;
	(void)FreezeChainManager->TryGetChainHeadLocation(ChainHeadLocation);
	UE_LOG(LogRTSWorldCampaignUICapture, Display,
	       TEXT("UICAPTURE freeze chain points=%d stage=%d slots=%d built=%d working=%d destroyed=%d(%s) head=(%.0f,%.0f)"),
	       FreezePoints, EnemyTurnState.FreezeStage, Snapshot.RelaySlotCount, Snapshot.RelaysBuilt,
	       Snapshot.WorkingRelays, Snapshot.DestroyedRelaySlot, bWasDestroyed ? TEXT("now") : TEXT("no"),
	       ChainHeadLocation.X, ChainHeadLocation.Y);
#endif
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_RelayAttackFromCommandLine(const AWorldPlayerController& Controller) const
{
#if !UE_BUILD_SHIPPING
	using namespace WorldCampaignUICaptureConstants;
	int32 RelaySlot = INDEX_NONE;
	UWorldCampaignProgressManager* const ProgressManager = Controller.GetWorldCampaignProgressManager();
	const UWorldFreezeChainManager* const FreezeChainManager = Controller.GetWorldFreezeChainManager();
	if (not IsValid(ProgressManager) || not IsValid(FreezeChainManager))
	{
		return;
	}

	if (FParse::Value(FCommandLine::Get(), OpenRelaySwitch, RelaySlot))
	{
		const FWorldFreezeChainSnapshot Snapshot = FreezeChainManager->GetFreezeChainSnapshot();
		const bool bHoldRoad = FParse::Param(FCommandLine::Get(), HoldRelayRoadSwitch);
		// The route runs engine first: everything after the relay's road lies toward the player's HQ.
		for (int32 RouteIndex = RelaySlot + 1; bHoldRoad && RouteIndex < Snapshot.RouteAnchorKeys.Num(); ++RouteIndex)
		{
			ProgressManager->Debug_MarkAnchorClearedForCapture(Snapshot.RouteAnchorKeys[RouteIndex]);
		}

		const UWorldProfileAndUIManager* const ProfileManager = Controller.FindComponentByClass<UWorldProfileAndUIManager>();
		const UW_WorldMenu* const WorldMenu = IsValid(ProfileManager) ? ProfileManager->GetWorldMenu() : nullptr;
		UW_WorldCampaignHUD* const CampaignHUD = IsValid(WorldMenu) ? WorldMenu->GetCampaignHUD() : nullptr;
		if (IsValid(CampaignHUD))
		{
			CampaignHUD->OpenRelay(RelaySlot);
		}
		if (IsValid(CampaignHUD) && IsValid(CampaignHUD->GetRelayPanel())
			&& FParse::Param(FCommandLine::Get(), AttackRelaySwitch))
		{
			CampaignHUD->GetRelayPanel()->AttackForCapture();
		}
		UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE relay plate slot=%d attackState=%d holdRoad=%d"),
		       RelaySlot, static_cast<int32>(FreezeChainManager->GetRelayAttackState(RelaySlot)), bHoldRoad ? 1 : 0);
	}

	int32 RelaySlotToCommit = INDEX_NONE;
	if (FParse::Value(FCommandLine::Get(), CommitRelaySwitch, RelaySlotToCommit))
	{
		AWorldPlayerController* const MutableController = GetWorldController();
		const bool bDidCommit = IsValid(MutableController)
			&& MutableController->Debug_CommitRelayOperationForCapture(RelaySlotToCommit);
		UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE relay attack committed slot=%d: %s"),
		       RelaySlotToCommit, bDidCommit ? TEXT("yes") : TEXT("no"));
	}
#endif
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_ZoomFromCommandLine(AWorldPlayerController& Controller) const
{
	float ZoomDistance = 0.f;
	UWorldCameraController* const CameraController = Controller.FindComponentByClass<UWorldCameraController>();
	if (IsValid(CameraController)
		&& FParse::Value(FCommandLine::Get(), WorldCampaignUICaptureConstants::ZoomSwitch, ZoomDistance))
	{
		CameraController->SetZoomDistance(ZoomDistance);
	}

	// Optional: "-WorldCampaignCaptureFocus=X,Y" looks at another place than the HQ.
	FString FocusText;
	FString FocusX;
	FString FocusY;
	if (IsValid(CameraController)
		// The last argument stops FParse from cutting the value at its comma.
		&& FParse::Value(FCommandLine::Get(), WorldCampaignUICaptureConstants::FocusSwitch, FocusText, false)
		&& FocusText.Split(TEXT(","), &FocusX, &FocusY))
	{
		// The same call the build-site step uses: a timed move, which is not stopped by pieces in the way.
		FMovePlayerCamera MoveRequest;
		MoveRequest.MoveToLocation = FVector(FCString::Atof(*FocusX), FCString::Atof(*FocusY), 0.f);
		Controller.WorldCamera_MoveTo(MoveRequest);
	}
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_OpenBuildSite(AWorldPlayerController& Controller,
                                                               UW_WorldCampaignHUD& CampaignHUD)
{
	AWorldBuildNode* const BuildNode = FindOpenBuildNodeNearHQ(Controller);
	M_CaptureBuildNode = BuildNode;
	if (not IsValid(BuildNode))
	{
		UE_LOG(LogRTSWorldCampaignUICapture, Warning, TEXT("UICAPTURE no open build site to show"));
		return;
	}

	FMovePlayerCamera MoveRequest;
	MoveRequest.MoveToLocation = BuildNode->GetActorLocation();
	Controller.WorldCamera_MoveTo(MoveRequest);
	CampaignHUD.OpenBuildSite(BuildNode);
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE opened build site %s"),
	       *BuildNode->GetBuildNodeId().ToString());
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_BuildOnSite(UW_WorldCampaignHUD& CampaignHUD) const
{
	UW_WorldBuildSitePanel* const BuildSitePanel = CampaignHUD.GetBuildSitePanel();
	if (not IsValid(BuildSitePanel))
	{
		return;
	}

	BuildSitePanel->SelectBuildingForCapture(EWorldCampaignBuilding::SupplyDepot);
	const bool bDidBuild = BuildSitePanel->BuildSelectedForCapture();
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE build supply depot: %s"),
	       bDidBuild ? TEXT("done") : TEXT("refused"));
	// The panel closes after a build; open it again to show the built state.
	CampaignHUD.OpenBuildSite(M_CaptureBuildNode.Get());
}

void UWorldCampaignUICaptureSubsystem::SelectTechnologyNode(UW_WorldTechWheel* TechWheel,
                                                            const ETechnology Technology)
{
	const FWorldTechWheelNode* const Node = UWorldCampaignTechSettings::GetWheel().FindNodeByTechnology(Technology);
	if (not IsValid(TechWheel) || Node == nullptr)
	{
		UE_LOG(LogRTSWorldCampaignUICapture, Warning, TEXT("UICAPTURE no tech wheel node for the technology"));
		return;
	}

	TechWheel->SelectNodeForCapture(Node->NodeId);
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_BuyTechNodes(UW_WorldMenu& WorldMenu) const
{
	using namespace WorldCampaignUICaptureConstants;
	UW_WorldTechWheel* const TechWheel = WorldMenu.GetTechWheel();
	if (not IsValid(TechWheel))
	{
		return;
	}

	const bool bBoughtPath = TechWheel->BuyNodeForCapture(FirstInfantryPathNodeId);
	const bool bBoughtTech = TechWheel->BuyNodeForCapture(FirstInfantryTechNodeId);
	TechWheel->SelectNodeForCapture(FirstInfantryTechNodeId);
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE bought path node: %s, technology: %s"),
	       bBoughtPath ? TEXT("yes") : TEXT("no"), bBoughtTech ? TEXT("yes") : TEXT("no"));
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_PlayEnemyTurn(AWorldPlayerController& Controller) const
{
	UWorldCampaignProgressManager* const ProgressManager = Controller.GetWorldCampaignProgressManager();
	UWorldEnemyTurnDirector* const EnemyTurnDirector = Controller.GetWorldEnemyTurnDirector();
	if (not IsValid(ProgressManager) || not IsValid(EnemyTurnDirector))
	{
		return;
	}

	// A fully alarmed enemy spends its whole budget on convoys and divisions, which is what the map tags show.
	FWorldEnemyTurnState& EnemyTurnState = ProgressManager->GetMutableProgressState().EnemyTurn;
	EnemyTurnState.Alert = 1.f;
	EnemyTurnState.BankedReactionPoints += 12;
	EnemyTurnState.RecentlyStruckLocations.Add(FRTS_WorldStatics::GetPlayerHQWorldLocation(&Controller));
	FMovePlayerCamera MoveRequest;
	MoveRequest.MoveToLocation = FRTS_WorldStatics::GetPlayerHQWorldLocation(&Controller);
	Controller.WorldCamera_MoveTo(MoveRequest);
	EnemyTurnDirector->PlayEnemyTurn(ERTSGameDifficulty::Normal, FSimpleDelegate());
	const FWorldEnemyTurnSummary Summary = EnemyTurnDirector->GetLastEnemyTurnSummary();
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE enemy turn: convoys=%d divisions=%d freeze=%d"),
	       Summary.ConvoysSpawned, Summary.DivisionsSpawned, Summary.PointsToFreeze);
}

void UWorldCampaignUICaptureSubsystem::ApplyStep_ShowFreezeAndCooldown(AWorldPlayerController& Controller,
                                                                       UW_WorldCampaignHUD& CampaignHUD) const
{
	using namespace WorldCampaignUICaptureConstants;
	UWorldCampaignProgressManager* const ProgressManager = Controller.GetWorldCampaignProgressManager();
	if (not IsValid(ProgressManager))
	{
		return;
	}

	// The freeze never moves in a one-turn capture, so the bar is set by hand to show a part-filled track.
	FWorldEnemyTurnState& EnemyTurnState = ProgressManager->GetMutableProgressState().EnemyTurn;
	EnemyTurnState.FreezeStage = CaptureFreezeStage;
	EnemyTurnState.FreezeProgressPoints = CaptureFreezePoints;

	bool bDidUseAbility = false;
	if (UW_WorldCommanderPanel* const CommanderPanel = CampaignHUD.GetCommanderPanel())
	{
		FWorldCommanderMapAbilityTarget AbilityTarget;
		AbilityTarget.WorldLocation = FRTS_WorldStatics::GetPlayerHQWorldLocation(&Controller);
		AbilityTarget.bHasWorldLocation = true;
		bDidUseAbility = CommanderPanel->UseAbilityForCapture(AbilityTarget);
	}
	CampaignHUD.RefreshAtTurnStart();
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE freeze set, map ability used: %s"),
	       bDidUseAbility ? TEXT("yes") : TEXT("no"));
}

AWorldBuildNode* UWorldCampaignUICaptureSubsystem::FindOpenBuildNodeNearHQ(AWorldPlayerController& Controller) const
{
	const UWorldBuildNodeManager* const BuildNodeManager = Controller.GetWorldBuildNodeManager();
	if (not IsValid(BuildNodeManager))
	{
		return nullptr;
	}

	const FVector PlayerHQLocation = FRTS_WorldStatics::GetPlayerHQWorldLocation(&Controller);
	AWorldBuildNode* NearestBuildNode = nullptr;
	float NearestDistanceSquared = TNumericLimits<float>::Max();
	const TArray<AWorldBuildNode*> BuildNodes = BuildNodeManager->GetBuildNodes();
	for (AWorldBuildNode* BuildNode : BuildNodes)
	{
		if (not IsValid(BuildNode) || BuildNode->GetNodeState() != EWorldBuildNodeState::Unlocked)
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared2D(BuildNode->GetActorLocation(), PlayerHQLocation);
		if (DistanceSquared < NearestDistanceSquared)
		{
			NearestDistanceSquared = DistanceSquared;
			NearestBuildNode = BuildNode;
		}
	}
	return NearestBuildNode;
}

void UWorldCampaignUICaptureSubsystem::LogMissionPieces() const
{
	for (TActorIterator<AWorldMissionObject> MissionIterator(GetWorld()); MissionIterator; ++MissionIterator)
	{
		const AWorldMissionObject* const MissionObject = *MissionIterator;
		UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE mission piece name='%s' hidden=%d outline=%d"),
		       *MissionObject->GetMissionDisplayName().ToString(), MissionObject->IsHidden() ? 1 : 0,
		       MissionObject->GetCanBeOutlined() ? 1 : 0);
	}
}

bool UWorldCampaignUICaptureSubsystem::TryStartRelayVolley()
{
	const AWorldPlayerController* const Controller = GetWorldController();
	UWorldFreezeChainManager* const FreezeChainManager = IsValid(Controller)
		                                                     ? Controller->GetWorldFreezeChainManager()
		                                                     : nullptr;
	if (not IsValid(FreezeChainManager)
		|| not FParse::Param(FCommandLine::Get(), WorldCampaignUICaptureConstants::RelayVolleySwitch))
	{
		return false;
	}

	const int32 ShotsFired = FreezeChainManager->FireRelayVolley();
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE relay volley shots=%d"), ShotsFired);
	M_VolleyPictureIndex = 0;
	EnterPhase(EPhase::RelayVolley);
	return true;
}

void UWorldCampaignUICaptureSubsystem::Tick_RelayVolley()
{
	using namespace WorldCampaignUICaptureConstants;
	// Timed by the wall clock: a slow frame must not shift every later picture.
	const double SecondsSinceVolley = GetSecondsInPhase();
	if (M_VolleyPictureIndex < static_cast<int32>(UE_ARRAY_COUNT(RelayVolleyPictureSeconds)))
	{
		if (SecondsSinceVolley >= RelayVolleyPictureSeconds[M_VolleyPictureIndex])
		{
			++M_VolleyPictureIndex;
			RequestPicture(FString::Printf(TEXT("volley_%d"), M_VolleyPictureIndex));
		}
		return;
	}

	if (SecondsSinceVolley >= RelayVolleyQuitSeconds)
	{
		Finish();
	}
}

void UWorldCampaignUICaptureSubsystem::RequestPicture(const FString& PictureName) const
{
	const FString ScreenshotPath = FPaths::ProjectSavedDir() / WorldCampaignUICaptureConstants::OutputFolder
		/ (TEXT("campaignui_") + PictureName + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(ScreenshotPath, true, false);
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE capture %s"), *ScreenshotPath);
}

void UWorldCampaignUICaptureSubsystem::CaptureStep() const
{
	if (M_StepIndex == 0)
	{
		LogMissionPieces();
	}

	RequestPicture(M_CurrentStepName);
	// Where the player looks from, so a picture without the map can be told apart from a camera in the wrong place.
	AWorldPlayerController* const PlayerController = GetWorldController();
	if (not IsValid(PlayerController) || not IsValid(PlayerController->PlayerCameraManager))
	{
		return;
	}
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE camera at %s looking %s, HQ at %s"),
	       *PlayerController->PlayerCameraManager->GetCameraLocation().ToCompactString(),
	       *PlayerController->PlayerCameraManager->GetCameraRotation().ToCompactString(),
	       *FRTS_WorldStatics::GetPlayerHQWorldLocation(PlayerController).ToCompactString());
}

void UWorldCampaignUICaptureSubsystem::EnterPhase(const EPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = FPlatformTime::Seconds();
}

double UWorldCampaignUICaptureSubsystem::GetSecondsInPhase() const
{
	return FPlatformTime::Seconds() - M_PhaseStartSeconds;
}

void UWorldCampaignUICaptureSubsystem::Finish()
{
	EnterPhase(EPhase::Done);
	UE_LOG(LogRTSWorldCampaignUICapture, Display, TEXT("UICAPTURE done"));
	FPlatformMisc::RequestExit(false, TEXT("WorldCampaignUICapture"));
}

TStatId UWorldCampaignUICaptureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldCampaignUICaptureSubsystem, STATGROUP_Tickables);
}
