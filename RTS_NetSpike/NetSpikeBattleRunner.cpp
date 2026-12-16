// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "NetSpikeBattleRunner.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "UObject/UnrealType.h"

#include "NetSpikeShared.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/UObjectIterator.h"

// Shot counter (host only): reads every weapon's magazine each frame; a drop is that many shots.
namespace NetSpikeShotCounter
{
	struct FWeaponTrack
	{
		TWeakObjectPtr<UWeaponState> Weapon;
		int32 LastMag = 0;
		double LastShotSeconds = -1000.0;
		bool bIsTrace = false;
	};

	constexpr double BurstGapSeconds = 0.3;
	constexpr double EngagementGapSeconds = 3.0;
	constexpr double RegatherSeconds = 2.0;

	TArray<FWeaponTrack> Tracks;
	TSet<const UWeaponState*> Known;
	TMap<FString, int32> ShotsPerClass;
	double LastGatherSeconds = 0.0;
	// Per second: [0] trace, [1] other (shells, rockets, ...).
	int32 Shots[2] = {0, 0};
	int32 Bursts[2] = {0, 0};
	int32 Engagements[2] = {0, 0};
	int32 FiringWeapons[2] = {0, 0};

	void Gather(const UWorld* World, const double NowSeconds)
	{
		LastGatherSeconds = NowSeconds;
		for (TObjectIterator<UWeaponState> It; It; ++It)
		{
			UWeaponState* const Weapon = *It;
			if (not IsValid(Weapon) || Weapon->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
				|| Known.Contains(Weapon) || Weapon->GetWorld() != World)
			{
				continue;
			}
			Known.Add(Weapon);
			FWeaponTrack Track;
			Track.Weapon = Weapon;
			Track.LastMag = Weapon->GetCurrentMagCapacity();
			Track.bIsTrace = Weapon->IsA(UWeaponStateTrace::StaticClass())
				|| Weapon->IsA(UWeaponStateDirectHit::StaticClass());
			Tracks.Add(Track);
		}
	}

	void Tick(const UWorld* World, const double NowSeconds)
	{
		if (NowSeconds - LastGatherSeconds > RegatherSeconds)
		{
			Gather(World, NowSeconds);
		}
		for (FWeaponTrack& Track : Tracks)
		{
			const UWeaponState* const Weapon = Track.Weapon.Get();
			if (Weapon == nullptr)
			{
				continue;
			}
			const int32 Mag = Weapon->GetCurrentMagCapacity();
			const int32 Fired = Track.LastMag - Mag;
			Track.LastMag = Mag;
			if (Fired <= 0)
			{
				continue;
			}
			const int32 Slot = Track.bIsTrace ? 0 : 1;
			const double Gap = NowSeconds - Track.LastShotSeconds;
			Shots[Slot] += Fired;
			Bursts[Slot] += Gap > BurstGapSeconds ? 1 : 0;
			Engagements[Slot] += Gap > EngagementGapSeconds ? 1 : 0;
			Track.LastShotSeconds = NowSeconds;
			ShotsPerClass.FindOrAdd(Weapon->GetClass()->GetName()) += Fired;
		}
	}

	FString TakeSecondAsCsv(const double NowSeconds)
	{
		int32 Firing[2] = {0, 0};
		for (const FWeaponTrack& Track : Tracks)
		{
			Firing[Track.bIsTrace ? 0 : 1] += NowSeconds - Track.LastShotSeconds < 1.0 ? 1 : 0;
		}
		const FString Line = FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%d,%d,%d"), Tracks.Num(), Shots[0], Bursts[0],
		                                     Engagements[0], Firing[0], Shots[1], Bursts[1], Engagements[1],
		                                     Firing[1]);
		Shots[0] = Shots[1] = Bursts[0] = Bursts[1] = Engagements[0] = Engagements[1] = 0;
		return Line;
	}
}
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace NetSpikeBattlePrivate
{
	const TCHAR* const DefaultMapPath = TEXT("/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall");
	const TCHAR* const DefaultClientAddress = TEXT("127.0.0.1:7777");
	const FName StartAsSpectatorsPropertyName(TEXT("bStartPlayersAsSpectators"));
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	const FName StartAsBuildingPropertyName(TEXT("bStartAsConvertedToBuilding"));

	constexpr double HudBuildSeconds = 5.0;
	constexpr double DeadlineSeconds = 25.0 * 60.0;
	constexpr double SampleIntervalSeconds = 0.1;
	constexpr double StatsIntervalSeconds = 1.0;
	constexpr double ClientRefreshIntervalSeconds = 1.0;
	constexpr double MarchLegSeconds = 12.0;
	constexpr double SoldierStableSeconds = 5.0;
	constexpr double SoldierTimeoutSeconds = 120.0;
	constexpr double JoinTimeoutSeconds = 120.0;
	constexpr double ClientWaitTimeoutSeconds = 600.0;
	constexpr float JoinDoneShare = 0.98f;
	constexpr int32 SpawnsPerTick = 3;
	constexpr int32 TicksBeforeTravel = 3;
	constexpr float BuildingHz = 2.f;
	constexpr float MovingSpeedCmPerSecond = 20.f;

	constexpr float VehicleSpacingCm = 800.f;
	constexpr float SquadSpacingCm = 500.f;
	constexpr float BuildingSpacingCm = 2000.f;
	constexpr int32 UnitsPerRow = 10;
	constexpr int32 BuildingsPerRow = 10;
	constexpr float BlockGapCm = 800.f;
	constexpr float VehicleLiftCm = 150.f;
	constexpr float SquadLiftCm = 50.f;
	constexpr float GroundTraceUpCm = 20000.f;
	constexpr float GroundTraceDownCm = 40000.f;
	constexpr float ProbeHalfExtentCm = 80000.f;
	constexpr float ProbeStepCm = 2500.f;
	constexpr double JoinSettleSeconds = 8.0;
	const FVector DefaultArena(16796.f, -15808.f, 0.f);

	const ETankSubtype GermanVehicles[] = {
		ETankSubtype::Tank_PzIV_H, ETankSubtype::Tank_PzIII_M, ETankSubtype::Tank_PantherG, ETankSubtype::Tank_Stug,
		ETankSubtype::Tank_Puma
	};
	const ETankSubtype SovietVehicles[] = {
		ETankSubtype::Tank_T34_85, ETankSubtype::Tank_T34_76, ETankSubtype::Tank_KV_1, ETankSubtype::Tank_SU_85,
		ETankSubtype::Tank_BT7
	};
	const ESquadSubtype GermanSquads[] = {
		ESquadSubtype::Squad_Ger_JagerTruppKar98k, ESquadSubtype::Squad_Ger_SteelFistAssaultSquad,
		ESquadSubtype::Squad_Ger_LMGSquad, ESquadSubtype::Squad_Ger_Scavengers
	};
	const ESquadSubtype SovietSquads[] = {
		ESquadSubtype::Squad_Rus_Mosin, ESquadSubtype::Squad_Rus_Okhotnik, ESquadSubtype::Squad_Rus_HazmatEngineers,
		ESquadSubtype::Squad_Rus_RedHammer
	};
	// Both players get German building types: the Soviet side has one nomadic building type only.
	const ENomadicSubtype Buildings[] = {
		ENomadicSubtype::Nomadic_GerRefinery, ENomadicSubtype::Nomadic_GerMetalVault,
		ENomadicSubtype::Nomadic_GerGammaFacility, ENomadicSubtype::Nomadic_GerLightSteelForge,
		ENomadicSubtype::Nomadic_GerBarracks, ENomadicSubtype::Nomadic_GerMechanizedDepot,
		ENomadicSubtype::Nomadic_GerArmory, ENomadicSubtype::Nomadic_GerTrainingCentre,
		ENomadicSubtype::Nomadic_GerMedTankFactory, ENomadicSubtype::Nomadic_GerCommunicationCenter
	};

	const TCHAR* GetKindName(const ENetSpikeUnitKind Kind)
	{
		switch (Kind)
		{
		case ENetSpikeUnitKind::Vehicle: return TEXT("vehicle");
		case ENetSpikeUnitKind::Soldier: return TEXT("soldier");
		default: return TEXT("building");
		}
	}

	ENetSpikeUnitKind GetKindOfActor(const AActor& Actor)
	{
		if (Actor.IsA(ASquadUnit::StaticClass()))
		{
			return ENetSpikeUnitKind::Soldier;
		}
		if (Actor.IsA(ANomadicVehicle::StaticClass()))
		{
			return ENetSpikeUnitKind::Building;
		}
		return ENetSpikeUnitKind::Vehicle;
	}

	float GetHealthOfActor(const AActor& Actor)
	{
		const UHealthComponent* const Health = Actor.FindComponentByClass<UHealthComponent>();
		return Health != nullptr ? Health->GetCurrentHealth() : -1.f;
	}

	void WriteLine(FArchive* File, const FString& Line)
	{
		if (File == nullptr)
		{
			return;
		}
		const FTCHARToUTF8 Utf8(*Line);
		File->Serialize(const_cast<char*>(Utf8.Get()), Utf8.Length());
	}
}

void UNetSpikeBattleRunner::Start(const bool bIsHost)
{
	using namespace NetSpikeBattlePrivate;
	bM_IsHost = bIsHost;
	M_StartRealSeconds = FPlatformTime::Seconds();
	const TCHAR* const CommandLine = FCommandLine::Get();
	FParse::Value(CommandLine, TEXT("NetSpikeAddress="), M_ClientAddress);
	FParse::Value(CommandLine, TEXT("NetSpikeMap="), M_MapPath);
	FParse::Value(CommandLine, TEXT("NetSpikeOut="), M_OutputDirectory);
	FParse::Value(CommandLine, TEXT("NetSpikeVehicles="), M_VehiclesPerPlayer);
	FParse::Value(CommandLine, TEXT("NetSpikeSquads="), M_SquadsPerPlayer);
	FParse::Value(CommandLine, TEXT("NetSpikeBuildings="), M_BuildingsPerPlayer);
	FParse::Value(CommandLine, TEXT("NetSpikeSeparationCm="), M_SeparationCm);
	FParse::Value(CommandLine, TEXT("NetSpikeMarchCm="), M_MarchCm);
	FParse::Value(CommandLine, TEXT("NetSpikePhaseScale="), M_PhaseScale);
	FParse::Value(CommandLine, TEXT("NetSpikeRateCap="), M_RateCapBytes);
	M_ArenaCentre = DefaultArena;
	FParse::Value(CommandLine, TEXT("NetSpikeArenaX="), M_ArenaCentre.X);
	FParse::Value(CommandLine, TEXT("NetSpikeArenaY="), M_ArenaCentre.Y);
	if (M_ClientAddress.IsEmpty())
	{
		M_ClientAddress = DefaultClientAddress;
	}
	if (M_MapPath.IsEmpty())
	{
		M_MapPath = DefaultMapPath;
	}
	if (M_OutputDirectory.IsEmpty())
	{
		M_OutputDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("NetSpike"), TEXT("battle"));
	}
	BuildPhases();
	OpenCsvFiles();
	RTSFunctionLibrary::PushModalDialogSuppression();
	GEngine->OnNetworkFailure().AddUObject(this, &UNetSpikeBattleRunner::OnNetworkFailure);
	M_TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UNetSpikeBattleRunner::Tick));
	UE_LOG(LogRTSNetSpike, Display,
	       TEXT("RTS_NETBATTLE %s runner_started vehicles=%d squads=%d buildings=%d separation_cm=%.0f rate_cap=%d"),
	       GetSideName(), M_VehiclesPerPlayer, M_SquadsPerPlayer, M_BuildingsPerPlayer, M_SeparationCm,
	       M_RateCapBytes);
}

void UNetSpikeBattleRunner::BuildPhases()
{
	const auto AddPhase = [this](const TCHAR* Name, const double Seconds, const bool bNeedsClient, const bool bMarch,
	                             const bool bFight, const float UnitHz, const int32 LagMs, const int32 LossPercent)
	{
		FNetSpikeBattlePhase Phase;
		Phase.Name = Name;
		Phase.Seconds = Seconds * M_PhaseScale;
		Phase.bNeedsClient = bNeedsClient;
		Phase.bMarch = bMarch;
		Phase.bFight = bFight;
		Phase.UnitHz = UnitHz;
		Phase.LagMs = LagMs;
		Phase.LossPercent = LossPercent;
		M_Phases.Add(Phase);
	};
	AddPhase(TEXT("idle_noclient"), 10.0, false, false, false, 20.f, 0, 0);
	AddPhase(TEXT("march_noclient"), 24.0, false, true, false, 20.f, 0, 0);
	AddPhase(TEXT("idle_client"), 15.0, true, false, false, 20.f, 0, 0);
	AddPhase(TEXT("march_20hz"), 24.0, true, true, false, 20.f, 0, 0);
	AddPhase(TEXT("march_10hz"), 24.0, true, true, false, 10.f, 0, 0);
	AddPhase(TEXT("march_20hz_lag50"), 24.0, true, true, false, 20.f, 50, 0);
	AddPhase(TEXT("march_20hz_lag150_loss2"), 24.0, true, true, false, 20.f, 150, 2);
	AddPhase(TEXT("fight_20hz"), 60.0, true, false, true, 20.f, 0, 0);
}

bool UNetSpikeBattleRunner::Tick(const float DeltaSeconds)
{
	if (bM_IsFinished)
	{
		return false;
	}
	++M_TickCount;
	const double NowSeconds = FPlatformTime::Seconds();
	if (NowSeconds - M_StartRealSeconds > NetSpikeBattlePrivate::DeadlineSeconds)
	{
		Finish(false, FString::Printf(TEXT("timeout_at_step_%d"), static_cast<int32>(M_Step)));
		return false;
	}
	++M_FramesThisSecond;
	M_FrameSecondsSum += DeltaSeconds;
	M_FrameSecondsMax = FMath::Max(M_FrameSecondsMax, static_cast<double>(DeltaSeconds));
	if (bM_IsHost)
	{
		TickHost(NowSeconds, DeltaSeconds);
		if (M_Step >= ENetSpikeBattleStep::Phases)
		{
			NetSpikeShotCounter::Tick(NetSpike::GetGameWorld(), NowSeconds);
		}
	}
	else
	{
		TickClient(NowSeconds);
	}
	if (NowSeconds - M_LastSampleRealSeconds >= NetSpikeBattlePrivate::SampleIntervalSeconds)
	{
		M_LastSampleRealSeconds = NowSeconds;
		WriteSamples(NowSeconds);
	}
	if (NowSeconds - M_LastStatsRealSeconds >= NetSpikeBattlePrivate::StatsIntervalSeconds)
	{
		M_LastStatsRealSeconds = NowSeconds;
		WriteStatsRow(NowSeconds);
		if (bM_IsHost && M_Step >= ENetSpikeBattleStep::Phases)
		{
			const FString ShotsFile = M_OutputDirectory / TEXT("host_shots.csv");
			FString Text;
			if (not FPaths::FileExists(ShotsFile))
			{
				Text = TEXT("t,phase,weapons,trace_shots,trace_bursts,trace_engagements,trace_firing,")
					TEXT("other_shots,other_bursts,other_engagements,other_firing\n");
			}
			Text += FString::Printf(TEXT("%.3f,%s,%s\n"), NowSeconds, *M_CurrentPhaseName,
			                        *NetSpikeShotCounter::TakeSecondAsCsv(NowSeconds));
			FFileHelper::SaveStringToFile(Text, *ShotsFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			                              &IFileManager::Get(), FILEWRITE_Append);
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Host
// ---------------------------------------------------------------------------------------------------------------------

void UNetSpikeBattleRunner::TickHost(const double NowSeconds, const float DeltaSeconds)
{
	if (M_Step > ENetSpikeBattleStep::StartMatch)
	{
		KeepGameRunning();
		M_ReplicateSecondsSum += GServerReplicateActorTimeSeconds;
		UNetConnection* const Connection = GetClientConnection();
		if (Connection != nullptr && Connection->IsNetReady(false) == 0)
		{
			++M_SaturatedFrames;
		}
	}
	switch (M_Step)
	{
	case ENetSpikeBattleStep::Travel:
		TickHost_Travel();
		break;
	case ENetSpikeBattleStep::WaitForMap:
		TickHost_WaitForMap(NowSeconds);
		break;
	case ENetSpikeBattleStep::StartMatch:
		TickHost_StartMatch(NowSeconds);
		break;
	case ENetSpikeBattleStep::ProbeArena:
		TickHost_ProbeArena();
		break;
	case ENetSpikeBattleStep::Spawn:
		TickHost_Spawn(NowSeconds);
		break;
	case ENetSpikeBattleStep::WaitForSoldiers:
		TickHost_WaitForSoldiers(NowSeconds);
		break;
	case ENetSpikeBattleStep::Phases:
		TickHost_Phases(NowSeconds);
		break;
	case ENetSpikeBattleStep::WaitForClient:
		TickHost_WaitForClient(NowSeconds);
		break;
	case ENetSpikeBattleStep::WaitForJoinDone:
		TickHost_WaitForJoinDone(NowSeconds);
		break;
	case ENetSpikeBattleStep::Done:
		break;
	}
}

void UNetSpikeBattleRunner::TickHost_Travel()
{
	UWorld* const World = NetSpike::GetGameWorld();
	if (World == nullptr || M_TickCount < NetSpikeBattlePrivate::TicksBeforeTravel)
	{
		return;
	}
	const FString TravelUrl = FString::Printf(TEXT("%s?listen"), *M_MapPath);
	GEngine->SetClientTravel(World, *TravelUrl, TRAVEL_Absolute);
	M_Step = ENetSpikeBattleStep::WaitForMap;
}

void UNetSpikeBattleRunner::TickHost_WaitForMap(const double NowSeconds)
{
	UWorld* const World = NetSpike::GetGameWorld();
	const FString MapShortName = FPaths::GetBaseFilename(M_MapPath);
	if (World == nullptr || not World->GetMapName().Contains(MapShortName) || not World->HasBegunPlay())
	{
		return;
	}
	AGameModeBase* const GameMode = World->GetAuthGameMode();
	if (not IsValid(GameMode))
	{
		return;
	}
	SetJoiningPlayersToSpectators(*GameMode);
	UNetDriver* const NetDriver = World->GetNetDriver();
	if (IsValid(NetDriver) && M_RateCapBytes > 0)
	{
		NetDriver->MaxClientRate = M_RateCapBytes;
		NetDriver->MaxInternetClientRate = M_RateCapBytes;
	}
	M_StepStartRealSeconds = NowSeconds;
	M_Step = ENetSpikeBattleStep::StartMatch;
	UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE host map_loaded map=%s net_mode=%d server_tick_rate=%d"),
	       *World->GetMapName(), static_cast<int32>(World->GetNetMode()),
	       IsValid(NetDriver) ? NetDriver->GetNetServerMaxTickRate() : -1);
}

void UNetSpikeBattleRunner::SetJoiningPlayersToSpectators(AGameModeBase& GameMode) const
{
	GameMode.PlayerControllerClass = APlayerController::StaticClass();
	GameMode.HUDClass = AHUD::StaticClass();
	const FBoolProperty* const SpectatorsProperty = FindFProperty<FBoolProperty>(
		AGameModeBase::StaticClass(), NetSpikeBattlePrivate::StartAsSpectatorsPropertyName);
	if (SpectatorsProperty != nullptr)
	{
		SpectatorsProperty->SetPropertyValue_InContainer(&GameMode, true);
		return;
	}
	GameMode.DefaultPawnClass = nullptr;
}

void UNetSpikeBattleRunner::TickHost_StartMatch(const double NowSeconds)
{
	if (NowSeconds - M_StepStartRealSeconds < NetSpikeBattlePrivate::HudBuildSeconds)
	{
		return;
	}
	const UWorld* const World = NetSpike::GetGameWorld();
	ACPPController* const HostController = World != nullptr
		                                       ? Cast<ACPPController>(World->GetFirstPlayerController())
		                                       : nullptr;
	if (not IsValid(HostController))
	{
		return;
	}
	M_HostController = HostController;
	UPlayerStartGameControl* const StartGameControl = HostController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	M_Step = ENetSpikeBattleStep::ProbeArena;
	UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE host match_started"));
}

void UNetSpikeBattleRunner::KeepGameRunning() const
{
	UWorld* const World = NetSpike::GetGameWorld();
	if (World == nullptr)
	{
		return;
	}
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(NetSpikeBattlePrivate::DifficultyButtonName));
		if (IsValid(NormalButton))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	ACPPController* const HostController = M_HostController.Get();
	if (IsValid(HostController) && HostController->GetIsGameOnPause())
	{
		HostController->PauseAndLockGame(false);
		HostController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

bool UNetSpikeBattleRunner::TryGetGroundZ(const UWorld& World, const FVector& Location, float& OutGroundZ) const
{
	using namespace NetSpikeBattlePrivate;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(NetSpikeBattleGround), false);
	FHitResult GroundHit;
	const FVector TraceStart(Location.X, Location.Y, Location.Z + GroundTraceUpCm);
	const FVector TraceEnd(Location.X, Location.Y, Location.Z - GroundTraceDownCm);
	if (not World.LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE, QueryParams))
	{
		return false;
	}
	OutGroundZ = GroundHit.ImpactPoint.Z;
	return true;
}

void UNetSpikeBattleRunner::TickHost_ProbeArena()
{
	using namespace NetSpikeBattlePrivate;
	UWorld* const World = NetSpike::GetGameWorld();
	if (World == nullptr)
	{
		return;
	}
	// Tells how much room the map has around the arena centre: ground under the point, and navmesh near it.
	UNavigationSystemV1* const NavSystem = UNavigationSystemV1::GetCurrent(World);
	FBox GroundBox(ForceInit);
	FBox NavBox(ForceInit);
	int32 GroundHits = 0;
	int32 NavHits = 0;
	for (float OffsetX = -ProbeHalfExtentCm; OffsetX <= ProbeHalfExtentCm; OffsetX += ProbeStepCm)
	{
		for (float OffsetY = -ProbeHalfExtentCm; OffsetY <= ProbeHalfExtentCm; OffsetY += ProbeStepCm)
		{
			FVector Point = M_ArenaCentre + FVector(OffsetX, OffsetY, 0.f);
			float GroundZ = 0.f;
			if (not TryGetGroundZ(*World, Point, GroundZ))
			{
				continue;
			}
			Point.Z = GroundZ;
			++GroundHits;
			GroundBox += Point;
			FNavLocation NavLocation;
			if (NavSystem != nullptr && NavSystem->ProjectPointToNavigation(
				Point, NavLocation, FVector(500.f, 500.f, 1000.f)))
			{
				++NavHits;
				NavBox += Point;
			}
		}
	}
	UE_LOG(LogRTSNetSpike, Display,
	       TEXT("RTS_NETBATTLE host arena_probe centre=%s ground_hits=%d ground_box=%s..%s nav_hits=%d nav_box=%s..%s"),
	       *M_ArenaCentre.ToCompactString(), GroundHits, *GroundBox.Min.ToCompactString(),
	       *GroundBox.Max.ToCompactString(), NavHits, *NavBox.Min.ToCompactString(), *NavBox.Max.ToCompactString());
	if (GroundHits > 0 && not FParse::Param(FCommandLine::Get(), TEXT("NetSpikeKeepArena")))
	{
		// The armies need the whole map: stand them around the middle of the ground that was found.
		M_ArenaCentre = FVector(GroundBox.GetCenter().X, GroundBox.GetCenter().Y, 0.f);
		UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE host arena_centred_at=%s"),
		       *M_ArenaCentre.ToCompactString());
	}
	BuildSpawnPlan();
	M_Step = ENetSpikeBattleStep::Spawn;
}

void UNetSpikeBattleRunner::BuildSpawnPlan()
{
	using namespace NetSpikeBattlePrivate;
	const auto AddBlock = [this](const int32 Owner, const float Side, const float FrontCm, const int32 Count,
	                             const int32 PerRow, const float SpacingCm, const ENetSpikeUnitKind Kind,
	                             const TFunctionRef<void(int32, FPlannedUnit&)> SetType) -> float
	{
		const int32 Rows = Count > 0 ? FMath::DivideAndRoundUp(Count, PerRow) : 0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Row = Index / PerRow;
			const int32 Column = Index % PerRow;
			FPlannedUnit Planned;
			Planned.Kind = Kind;
			Planned.Owner = Owner;
			Planned.Location = M_ArenaCentre + FVector(
				Side * (FrontCm + Row * SpacingCm), (Column - (PerRow - 1) * 0.5f) * SpacingCm, 0.f);
			// Player 1 stands at -X and faces +X.
			Planned.YawDegrees = Side < 0.f ? 0.f : 180.f;
			SetType(Index, Planned);
			M_SpawnPlan.Add(Planned);
		}
		return FrontCm + Rows * SpacingCm;
	};
	for (int32 Owner = 1; Owner <= 2; ++Owner)
	{
		const float Side = Owner == 1 ? -1.f : 1.f;
		const bool bIsGerman = Owner == 1;
		float FrontCm = M_SeparationCm * 0.5f;
		FrontCm = AddBlock(Owner, Side, FrontCm, M_VehiclesPerPlayer, UnitsPerRow, VehicleSpacingCm,
		                   ENetSpikeUnitKind::Vehicle, [bIsGerman](const int32 Index, FPlannedUnit& Planned)
		                   {
			                   Planned.UnitType = static_cast<uint8>(EAllUnitType::UNType_Tank);
			                   Planned.Subtype = static_cast<uint8>(
				                   bIsGerman
					                   ? GermanVehicles[Index % UE_ARRAY_COUNT(GermanVehicles)]
					                   : SovietVehicles[Index % UE_ARRAY_COUNT(SovietVehicles)]);
		                   }) + BlockGapCm;
		FrontCm = AddBlock(Owner, Side, FrontCm, M_SquadsPerPlayer, UnitsPerRow, SquadSpacingCm,
		                   ENetSpikeUnitKind::Soldier, [bIsGerman](const int32 Index, FPlannedUnit& Planned)
		                   {
			                   Planned.UnitType = static_cast<uint8>(EAllUnitType::UNType_Squad);
			                   Planned.Subtype = static_cast<uint8>(
				                   bIsGerman
					                   ? GermanSquads[Index % UE_ARRAY_COUNT(GermanSquads)]
					                   : SovietSquads[Index % UE_ARRAY_COUNT(SovietSquads)]);
		                   }) + BlockGapCm * 2.f;
		AddBlock(Owner, Side, FrontCm, M_BuildingsPerPlayer, BuildingsPerRow, BuildingSpacingCm,
		         ENetSpikeUnitKind::Building, [](const int32 Index, FPlannedUnit& Planned)
		         {
			         Planned.UnitType = static_cast<uint8>(EAllUnitType::UNType_Nomadic);
			         Planned.Subtype = static_cast<uint8>(Buildings[Index % UE_ARRAY_COUNT(Buildings)]);
		         });
	}
}

void UNetSpikeBattleRunner::TickHost_Spawn(const double NowSeconds)
{
	UWorld* const World = NetSpike::GetGameWorld();
	if (World == nullptr)
	{
		return;
	}
	for (int32 Count = 0; Count < NetSpikeBattlePrivate::SpawnsPerTick && M_NextPlanIndex < M_SpawnPlan.Num(); ++Count)
	{
		if (not TrySpawnPlannedUnit(*World, M_NextPlanIndex))
		{
			++M_SpawnFailures;
		}
		++M_NextPlanIndex;
	}
	if (M_NextPlanIndex < M_SpawnPlan.Num())
	{
		return;
	}
	M_StepStartRealSeconds = NowSeconds;
	M_SoldierCountStableSinceSeconds = NowSeconds;
	M_Step = ENetSpikeBattleStep::WaitForSoldiers;
	UE_LOG(LogRTSNetSpike, Display,
	       TEXT("RTS_NETBATTLE host spawned planned=%d failed=%d units=%d squad_controllers=%d"), M_SpawnPlan.Num(),
	       M_SpawnFailures, M_Units.Num(), M_SquadControllers.Num());
}

bool UNetSpikeBattleRunner::TrySpawnPlannedUnit(UWorld& World, const int32 PlanIndex)
{
	using namespace NetSpikeBattlePrivate;
	const FPlannedUnit& Planned = M_SpawnPlan[PlanIndex];
	const ARTSAsyncSpawner* const AsyncSpawner = FRTS_Statics::GetAsyncSpawner(&World);
	if (not IsValid(AsyncSpawner))
	{
		return false;
	}
	const FTrainingOption Option(static_cast<EAllUnitType>(Planned.UnitType), Planned.Subtype);
	UClass* const UnitClass = AsyncSpawner->GetTrainingOptionClass(Option).LoadSynchronous();
	if (not IsValid(UnitClass))
	{
		UE_LOG(LogRTSNetSpike, Warning, TEXT("RTS_NETBATTLE host no_class type=%d subtype=%d"), Planned.UnitType,
		       Planned.Subtype);
		return false;
	}
	FVector Location = Planned.Location;
	float GroundZ = 0.f;
	if (not TryGetGroundZ(World, Location, GroundZ))
	{
		return false;
	}
	const bool bIsBuilding = Planned.Kind == ENetSpikeUnitKind::Building;
	const bool bIsSquad = Planned.Kind == ENetSpikeUnitKind::Soldier;
	Location.Z = GroundZ + (bIsSquad ? SquadLiftCm : VehicleLiftCm);
	const FTransform Transform(FRotator(0.f, Planned.YawDegrees, 0.f), Location);
	AActor* const Spawned = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		World, UnitClass, Transform, static_cast<uint8>(Planned.Owner),
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [bIsBuilding](AActor& Actor)
		{
			if (not bIsBuilding)
			{
				return;
			}
			// Protected Blueprint setting; set through reflection like a level-placed, unpacked building.
			if (const FBoolProperty* const StartAsBuilding = FindFProperty<FBoolProperty>(
				ANomadicVehicle::StaticClass(), StartAsBuildingPropertyName))
			{
				StartAsBuilding->SetPropertyValue_InContainer(&Actor, true);
			}
		});
	if (not IsValid(Spawned))
	{
		return false;
	}
	if (bIsSquad)
	{
		M_SquadControllers.Add(Spawned);
		M_SquadOwners.Add(Planned.Owner);
		M_SquadHomes.Add(Location);
		return true;
	}
	if (ANomadicVehicle* const Building = Cast<ANomadicVehicle>(Spawned); bIsBuilding && IsValid(Building))
	{
		// Unattended runs never finish the deploy montage on their own.
		Building->ShippingTest_ForceFinishConversionToBuilding();
	}
	FNetSpikeBattleUnit Unit;
	Unit.Actor = Spawned;
	Unit.Kind = Planned.Kind;
	Unit.Owner = Planned.Owner;
	Unit.Home = Location;
	M_Units.Add(Unit);
	return true;
}

int32 UNetSpikeBattleRunner::CollectSoldiers()
{
	TSet<const AActor*> Known;
	int32 SoldierCount = 0;
	for (const FNetSpikeBattleUnit& Unit : M_Units)
	{
		if (Unit.Kind == ENetSpikeUnitKind::Soldier)
		{
			Known.Add(Unit.Actor.Get());
			++SoldierCount;
		}
	}
	for (int32 SquadIndex = 0; SquadIndex < M_SquadControllers.Num(); ++SquadIndex)
	{
		ASquadController* const Squad = Cast<ASquadController>(M_SquadControllers[SquadIndex].Get());
		if (not IsValid(Squad) || Squad->GetSquadUnitsCount() == 0)
		{
			continue;
		}
		for (ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
		{
			if (not IsValid(Soldier) || Known.Contains(Soldier))
			{
				continue;
			}
			FNetSpikeBattleUnit Unit;
			Unit.Actor = Soldier;
			Unit.Kind = ENetSpikeUnitKind::Soldier;
			Unit.Owner = M_SquadOwners[SquadIndex];
			Unit.Home = Soldier->GetActorLocation();
			M_Units.Add(Unit);
			Known.Add(Soldier);
			++SoldierCount;
		}
	}
	return SoldierCount;
}

void UNetSpikeBattleRunner::TickHost_WaitForSoldiers(const double NowSeconds)
{
	using namespace NetSpikeBattlePrivate;
	const int32 SoldierCount = CollectSoldiers();
	if (SoldierCount != M_LastSoldierCount)
	{
		M_LastSoldierCount = SoldierCount;
		M_SoldierCountStableSinceSeconds = NowSeconds;
	}
	const bool bIsStable = SoldierCount > 0 && NowSeconds - M_SoldierCountStableSinceSeconds > SoldierStableSeconds;
	const bool bNeedsNoSoldiers = M_SquadControllers.IsEmpty() && NowSeconds - M_StepStartRealSeconds >
		SoldierStableSeconds;
	const bool bTimedOut = NowSeconds - M_StepStartRealSeconds > SoldierTimeoutSeconds;
	if (not bIsStable && not bNeedsNoSoldiers && not bTimedOut)
	{
		return;
	}
	SwitchReplicationOn();
	int32 Counts[3] = {0, 0, 0};
	for (const FNetSpikeBattleUnit& Unit : M_Units)
	{
		++Counts[static_cast<int32>(Unit.Kind)];
	}
	UE_LOG(LogRTSNetSpike, Display,
	       TEXT("RTS_NETBATTLE host replication_on vehicles=%d soldiers=%d buildings=%d squads=%d timed_out=%d"),
	       Counts[0], Counts[1], Counts[2], M_SquadControllers.Num(), bTimedOut ? 1 : 0);
	M_Step = ENetSpikeBattleStep::Phases;
	BeginPhase(0, NowSeconds);
}

void UNetSpikeBattleRunner::SwitchReplicationOn()
{
	// The whole networking change to the game's units: flags on each spawned actor, nothing on a class.
	// Always relevant, because the joining spectator has no camera for the distance check.
	const bool bNoOptimizer = FParse::Param(FCommandLine::Get(), TEXT("NetSpikeNoOptimizer"));
	int32 OptimizersOff = 0;
	for (const FNetSpikeBattleUnit& Unit : M_Units)
	{
		AActor* const Actor = Unit.Actor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		Actor->bAlwaysRelevant = true;
		Actor->SetReplicates(true);
		Actor->SetReplicateMovement(true);
		// -NetSpikeNoOptimizer: the host ticks every unit at full rate, whatever its own camera looks at.
		URTSOptimizer* const Optimizer = bNoOptimizer ? Actor->FindComponentByClass<URTSOptimizer>() : nullptr;
		if (IsValid(Optimizer))
		{
			Optimizer->SetOptimizationEnabled(false);
			++OptimizersOff;
		}
	}
	UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE host optimizers_switched_off=%d"), OptimizersOff);
	ApplyUnitHz(M_CurrentUnitHz);
}

void UNetSpikeBattleRunner::ApplyUnitHz(const float UnitHz)
{
	M_CurrentUnitHz = UnitHz;
	for (const FNetSpikeBattleUnit& Unit : M_Units)
	{
		AActor* const Actor = Unit.Actor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		const float Hz = Unit.Kind == ENetSpikeUnitKind::Building ? NetSpikeBattlePrivate::BuildingHz : UnitHz;
		Actor->SetNetUpdateFrequency(Hz);
		Actor->SetMinNetUpdateFrequency(FMath::Min(Hz, 2.f));
	}
}

void UNetSpikeBattleRunner::ApplyNetEmulation(const int32 LagMs, const int32 LossPercent) const
{
#if DO_ENABLE_NET_TEST
	const UWorld* const World = NetSpike::GetGameWorld();
	UNetDriver* const NetDriver = World != nullptr ? World->GetNetDriver() : nullptr;
	if (not IsValid(NetDriver))
	{
		return;
	}
	// Applies to what the host sends, which is the direction unit state travels.
	FPacketSimulationSettings Settings;
	Settings.PktLag = LagMs;
	Settings.PktLoss = LossPercent;
	NetDriver->SetPacketSimulationSettings(Settings);
#endif
}

void UNetSpikeBattleRunner::BeginPhase(const int32 PhaseIndex, const double NowSeconds)
{
	M_PhaseIndex = PhaseIndex;
	M_PhaseStartRealSeconds = NowSeconds;
	const FNetSpikeBattlePhase& Phase = M_Phases[PhaseIndex];
	M_CurrentPhaseName = Phase.Name;
	ApplyUnitHz(Phase.UnitHz);
	ApplyNetEmulation(Phase.LagMs, Phase.LossPercent);
	if (Phase.bMarch)
	{
		// Alternates over phases too, so every phase starts with a leg that moves the units.
		bM_MarchAwayFromHome = not bM_MarchAwayFromHome;
		M_LastMarchOrderRealSeconds = NowSeconds;
		OrderMarchLeg(bM_MarchAwayFromHome);
	}
	if (Phase.bFight)
	{
		OrderFight();
	}
	UE_LOG(LogRTSNetSpike, Display,
	       TEXT("RTS_NETBATTLE host phase name=%s t=%.3f seconds=%.0f unit_hz=%.0f lag_ms=%d loss_pct=%d"),
	       *Phase.Name, NowSeconds, Phase.Seconds, Phase.UnitHz, Phase.LagMs, Phase.LossPercent);
}

void UNetSpikeBattleRunner::OrderMarchLeg(const bool bAwayFromHome)
{
	const FVector Offset(0.f, bAwayFromHome ? M_MarchCm : 0.f, 0.f);
	for (const FNetSpikeBattleUnit& Unit : M_Units)
	{
		if (Unit.Kind != ENetSpikeUnitKind::Vehicle)
		{
			continue;
		}
		if (ICommands* const Commands = Cast<ICommands>(Unit.Actor.Get()))
		{
			Commands->MoveToLocation(Unit.Home + Offset, true, FRotator::ZeroRotator);
		}
	}
	for (int32 SquadIndex = 0; SquadIndex < M_SquadControllers.Num(); ++SquadIndex)
	{
		if (ICommands* const Commands = Cast<ICommands>(M_SquadControllers[SquadIndex].Get()))
		{
			Commands->MoveToLocation(M_SquadHomes[SquadIndex] + Offset, true, FRotator::ZeroRotator);
		}
	}
}

void UNetSpikeBattleRunner::OrderFight()
{
	for (const FNetSpikeBattleUnit& Unit : M_Units)
	{
		if (Unit.Kind != ENetSpikeUnitKind::Vehicle)
		{
			continue;
		}
		if (ICommands* const Commands = Cast<ICommands>(Unit.Actor.Get()))
		{
			Commands->AttackMoveToLocation(M_ArenaCentre, true, FRotator::ZeroRotator);
		}
	}
	for (const TWeakObjectPtr<AActor>& Squad : M_SquadControllers)
	{
		if (ICommands* const Commands = Cast<ICommands>(Squad.Get()))
		{
			Commands->AttackMoveToLocation(M_ArenaCentre, true, FRotator::ZeroRotator);
		}
	}
}

UNetConnection* UNetSpikeBattleRunner::GetClientConnection() const
{
	const UWorld* const World = NetSpike::GetGameWorld();
	const UNetDriver* const NetDriver = World != nullptr ? World->GetNetDriver() : nullptr;
	if (not IsValid(NetDriver))
	{
		return nullptr;
	}
	if (bM_IsHost)
	{
		return NetDriver->ClientConnections.IsEmpty() ? nullptr : NetDriver->ClientConnections[0].Get();
	}
	return NetDriver->ServerConnection;
}

void UNetSpikeBattleRunner::TickHost_Phases(const double NowSeconds)
{
	using namespace NetSpikeBattlePrivate;
	const FNetSpikeBattlePhase& Phase = M_Phases[M_PhaseIndex];
	if (Phase.bMarch && NowSeconds - M_LastMarchOrderRealSeconds > MarchLegSeconds)
	{
		M_LastMarchOrderRealSeconds = NowSeconds;
		bM_MarchAwayFromHome = not bM_MarchAwayFromHome;
		OrderMarchLeg(bM_MarchAwayFromHome);
	}
	if (NowSeconds - M_PhaseStartRealSeconds < Phase.Seconds)
	{
		return;
	}
	const int32 NextIndex = M_PhaseIndex + 1;
	if (NextIndex >= M_Phases.Num())
	{
		ApplyNetEmulation(0, 0);
		Finish(true, FString());
		return;
	}
	if (M_Phases[NextIndex].bNeedsClient && GetClientConnection() == nullptr)
	{
		// Units walk home and stand still while the client loads.
		bM_MarchAwayFromHome = false;
		OrderMarchLeg(false);
		M_CurrentPhaseName = TEXT("wait_client");
		M_StepStartRealSeconds = NowSeconds;
		M_Step = ENetSpikeBattleStep::WaitForClient;
		const UWorld* const World = NetSpike::GetGameWorld();
		UNetDriver* const NetDriver = World != nullptr ? World->GetNetDriver() : nullptr;
		const TSharedPtr<const FInternetAddr> LocalAddress = IsValid(NetDriver) ? NetDriver->GetLocalAddr() : nullptr;
		// The launch script starts the client when it reads this line.
		UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE host listening port=%d t=%.3f"),
		       LocalAddress.IsValid() ? LocalAddress->GetPort() : (World != nullptr ? World->URL.Port : 0),
		       NowSeconds);
		return;
	}
	BeginPhase(NextIndex, NowSeconds);
}

void UNetSpikeBattleRunner::TickHost_WaitForClient(const double NowSeconds)
{
	UNetConnection* const Connection = GetClientConnection();
	if (Connection == nullptr || not IsValid(Connection->PlayerController))
	{
		if (NowSeconds - M_StepStartRealSeconds > NetSpikeBattlePrivate::ClientWaitTimeoutSeconds)
		{
			Finish(false, TEXT("client_never_joined"));
		}
		return;
	}
	if (M_RateCapBytes > 0)
	{
		Connection->CurrentNetSpeed = M_RateCapBytes;
	}
	M_CurrentPhaseName = TEXT("join");
	M_StepStartRealSeconds = NowSeconds;
	M_Step = ENetSpikeBattleStep::WaitForJoinDone;
	UE_LOG(LogRTSNetSpike, Display,
	       TEXT("RTS_NETBATTLE host client_connected t=%.3f net_speed=%d out_total_bytes=%d"), NowSeconds,
	       Connection->CurrentNetSpeed, Connection->OutTotalBytes);
}

void UNetSpikeBattleRunner::TickHost_WaitForJoinDone(const double NowSeconds)
{
	using namespace NetSpikeBattlePrivate;
	const UNetConnection* const Connection = GetClientConnection();
	if (Connection == nullptr)
	{
		Finish(false, TEXT("client_left_while_joining"));
		return;
	}
	int32 LiveUnits = 0;
	for (const FNetSpikeBattleUnit& Unit : M_Units)
	{
		LiveUnits += Unit.Actor.IsValid() ? 1 : 0;
	}
	const int32 OpenChannels = Connection->OpenChannels.Num();
	const bool bIsJoined = OpenChannels >= FMath::FloorToInt32(LiveUnits * JoinDoneShare)
		&& NowSeconds - M_StepStartRealSeconds > JoinSettleSeconds;
	const bool bTimedOut = NowSeconds - M_StepStartRealSeconds > JoinTimeoutSeconds;
	if (not bIsJoined && not bTimedOut)
	{
		return;
	}
	UE_LOG(LogRTSNetSpike, Display,
	       TEXT("RTS_NETBATTLE host join_done t=%.3f seconds=%.1f open_channels=%d live_units=%d "
		       "out_total_bytes=%d timed_out=%d"), NowSeconds, NowSeconds - M_StepStartRealSeconds, OpenChannels,
	       LiveUnits, Connection->OutTotalBytes, bTimedOut ? 1 : 0);
	M_Step = ENetSpikeBattleStep::Phases;
	BeginPhase(M_PhaseIndex + 1, NowSeconds);
}

// ---------------------------------------------------------------------------------------------------------------------
// Client
// ---------------------------------------------------------------------------------------------------------------------

void UNetSpikeBattleRunner::TickClient(const double NowSeconds)
{
	using namespace NetSpikeBattlePrivate;
	UWorld* const World = NetSpike::GetGameWorld();
	if (World == nullptr)
	{
		return;
	}
	if (not bM_HasClientConnectStarted)
	{
		if (M_TickCount < TicksBeforeTravel)
		{
			return;
		}
		bM_HasClientConnectStarted = true;
		UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE client connecting address=%s"), *M_ClientAddress);
		GEngine->SetClientTravel(World, *M_ClientAddress, TRAVEL_Absolute);
		return;
	}
	if (World->GetNetMode() != NM_Client || NowSeconds - M_LastRefreshRealSeconds < ClientRefreshIntervalSeconds)
	{
		return;
	}
	M_LastRefreshRealSeconds = NowSeconds;
	RefreshClientTrackedActors(*World);
}

void UNetSpikeBattleRunner::RefreshClientTrackedActors(UWorld& World)
{
	M_ClientActors.Reset();
	int32 LocalPawns = 0;
	for (TActorIterator<APawn> Iterator(&World); Iterator; ++Iterator)
	{
		APawn* const Pawn = *Iterator;
		if (not IsValid(Pawn))
		{
			continue;
		}
		if (Pawn->GetLocalRole() != ROLE_SimulatedProxy)
		{
			// Made by the client itself: map-placed units and anything a replicated unit spawned locally.
			++LocalPawns;
			continue;
		}
		M_ClientActors.Add(Pawn);
	}
	if (not bM_HasClientSeenUnits && not M_ClientActors.IsEmpty())
	{
		bM_HasClientSeenUnits = true;
		NetSpike::MarkClientWorkDone();
		if (FParse::Param(FCommandLine::Get(), TEXT("NetSpikeQuietErrors")))
		{
			// Error reports become one log line: no stack walk, no symbol lookup, no dialog.
			RTSFunctionLibrary::PushModalDialogSuppression();
		}
		UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE client first_units t=%.3f replicated=%d local_pawns=%d"),
		       FPlatformTime::Seconds(), M_ClientActors.Num(), LocalPawns);
	}
	M_CurrentPhaseName = FString::Printf(TEXT("local_pawns=%d"), LocalPawns);
#if CSV_PROFILER
	// -NetSpikeCsvProfile: one capture of 2500 frames once the armies have arrived.
	static bool bHasStartedCapture = false;
	if (not bHasStartedCapture && M_ClientActors.Num() > 300
		&& FParse::Param(FCommandLine::Get(), TEXT("NetSpikeCsvProfile")))
	{
		bHasStartedCapture = true;
		FCsvProfiler::Get()->BeginCapture(2500, M_OutputDirectory, TEXT("client_profile.csv"));
	}
#endif
}

// ---------------------------------------------------------------------------------------------------------------------
// Both sides
// ---------------------------------------------------------------------------------------------------------------------

void UNetSpikeBattleRunner::OpenCsvFiles()
{
	IFileManager& FileManager = IFileManager::Get();
	FileManager.MakeDirectory(*M_OutputDirectory, true);
	const FString Side = GetSideName();
	M_SamplesFile = FileManager.CreateFileWriter(*FPaths::Combine(M_OutputDirectory, Side + TEXT("_samples.csv")));
	M_StatsFile = FileManager.CreateFileWriter(*FPaths::Combine(M_OutputDirectory, Side + TEXT("_stats.csv")));
	NetSpikeBattlePrivate::WriteLine(M_SamplesFile, TEXT("t,id,kind,owner,x,y,z,yaw,speed,hp,hidden\n"));
	NetSpikeBattlePrivate::WriteLine(
		M_StatsFile,
		TEXT("t,phase,frames,frame_ms_avg,frame_ms_max,replicate_ms_avg,out_total_bytes,in_total_bytes,"
			"out_total_packets,in_total_packets,out_lost,in_lost,open_channels,saturated_frames,net_speed,"
			"vehicles,soldiers,buildings,moving_vehicles,moving_soldiers,unit_hz\n"));
}

void UNetSpikeBattleRunner::CloseCsvFiles()
{
	for (FArchive** const File : {&M_SamplesFile, &M_StatsFile})
	{
		if (*File != nullptr)
		{
			(*File)->Close();
			delete *File;
			*File = nullptr;
		}
	}
}

void UNetSpikeBattleRunner::WriteSampleRow(const double NowSeconds, const AActor& Actor, const ENetSpikeUnitKind Kind,
                                           const int32 Owner, const uint64 NetId)
{
	const FVector Location = Actor.GetActorLocation();
	NetSpikeBattlePrivate::WriteLine(M_SamplesFile, FString::Printf(
		                                 TEXT("%.4f,%llu,%s,%d,%.1f,%.1f,%.1f,%.2f,%.1f,%.0f,%d\n"), NowSeconds, NetId,
		                                 NetSpikeBattlePrivate::GetKindName(Kind), Owner, Location.X, Location.Y,
		                                 Location.Z, Actor.GetActorRotation().Yaw, Actor.GetVelocity().Size(),
		                                 NetSpikeBattlePrivate::GetHealthOfActor(Actor), Actor.IsHidden() ? 1 : 0));
}

void UNetSpikeBattleRunner::WriteSamples(const double NowSeconds)
{
	const UWorld* const World = NetSpike::GetGameWorld();
	const UNetDriver* const NetDriver = World != nullptr ? World->GetNetDriver() : nullptr;
	if (not IsValid(NetDriver) || not NetDriver->GuidCache.IsValid())
	{
		return;
	}
	FNetGUIDCache& GuidCache = *NetDriver->GuidCache;
	if (bM_IsHost)
	{
		if (M_Step < ENetSpikeBattleStep::Phases)
		{
			return;
		}
		for (const FNetSpikeBattleUnit& Unit : M_Units)
		{
			AActor* const Actor = Unit.Actor.Get();
			if (not IsValid(Actor))
			{
				continue;
			}
			const FNetworkGUID NetGuid = GuidCache.GetOrAssignNetGUID(Actor);
			WriteSampleRow(NowSeconds, *Actor, Unit.Kind, Unit.Owner, NetGuid.ObjectId);
		}
		return;
	}
	for (const TWeakObjectPtr<AActor>& WeakActor : M_ClientActors)
	{
		const AActor* const Actor = WeakActor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		const FNetworkGUID NetGuid = GuidCache.GetNetGUID(Actor);
		if (not NetGuid.IsValid())
		{
			continue;
		}
		WriteSampleRow(NowSeconds, *Actor, NetSpikeBattlePrivate::GetKindOfActor(*Actor),
		               FRTSPlayers::GetOwningPlayerOfActor(Actor), NetGuid.ObjectId);
	}
}

void UNetSpikeBattleRunner::WriteStatsRow(const double NowSeconds)
{
	using namespace NetSpikeBattlePrivate;
	int32 Counts[3] = {0, 0, 0};
	int32 Moving[3] = {0, 0, 0};
	const auto CountActor = [&Counts, &Moving](const AActor* const Actor, const ENetSpikeUnitKind Kind)
	{
		if (not IsValid(Actor) || GetHealthOfActor(*Actor) == 0.f)
		{
			return;
		}
		++Counts[static_cast<int32>(Kind)];
		Moving[static_cast<int32>(Kind)] += Actor->GetVelocity().Size() > MovingSpeedCmPerSecond ? 1 : 0;
	};
	if (bM_IsHost)
	{
		for (const FNetSpikeBattleUnit& Unit : M_Units)
		{
			CountActor(Unit.Actor.Get(), Unit.Kind);
		}
	}
	else
	{
		for (const TWeakObjectPtr<AActor>& WeakActor : M_ClientActors)
		{
			if (const AActor* const Actor = WeakActor.Get())
			{
				CountActor(Actor, GetKindOfActor(*Actor));
			}
		}
	}
	const UNetConnection* const Connection = GetClientConnection();
	const double Frames = FMath::Max(1, M_FramesThisSecond);
	WriteLine(M_StatsFile, FString::Printf(
		          TEXT("%.3f,%s,%d,%.3f,%.3f,%.4f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.0f\n"), NowSeconds,
		          *M_CurrentPhaseName, M_FramesThisSecond, M_FrameSecondsSum / Frames * 1000.0,
		          M_FrameSecondsMax * 1000.0, M_ReplicateSecondsSum / Frames * 1000.0,
		          Connection != nullptr ? Connection->OutTotalBytes : 0,
		          Connection != nullptr ? Connection->InTotalBytes : 0,
		          Connection != nullptr ? Connection->OutTotalPackets : 0,
		          Connection != nullptr ? Connection->InTotalPackets : 0,
		          Connection != nullptr ? Connection->OutTotalPacketsLost : 0,
		          Connection != nullptr ? Connection->InTotalPacketsLost : 0,
		          Connection != nullptr ? Connection->OpenChannels.Num() : 0, M_SaturatedFrames,
		          Connection != nullptr ? Connection->CurrentNetSpeed : 0, Counts[0], Counts[1], Counts[2], Moving[0],
		          Moving[1], M_CurrentUnitHz));
	if (M_StatsFile != nullptr)
	{
		M_StatsFile->Flush();
	}
	M_FramesThisSecond = 0;
	M_FrameSecondsSum = 0.0;
	M_FrameSecondsMax = 0.0;
	M_ReplicateSecondsSum = 0.0;
	M_SaturatedFrames = 0;
}

void UNetSpikeBattleRunner::OnNetworkFailure(UWorld* World, UNetDriver* NetDriver,
                                             const ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (bM_IsHost)
	{
		UE_LOG(LogRTSNetSpike, Warning, TEXT("RTS_NETBATTLE host network_failure type=%s error=%s"),
		       ENetworkFailure::ToString(FailureType), *ErrorString);
		return;
	}
	// The host ends the session when its phases are over.
	Finish(bM_HasClientSeenUnits, bM_HasClientSeenUnits ? FString() : FString(TEXT("network_failure_before_units")));
}

void UNetSpikeBattleRunner::Finish(const bool bPassed, const FString& Reasons)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	M_Step = ENetSpikeBattleStep::Done;
	CloseCsvFiles();
	for (const TPair<FString, int32>& ClassShots : NetSpikeShotCounter::ShotsPerClass)
	{
		UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE host shots_by_class class=%s shots=%d"),
		       *ClassShots.Key, ClassShots.Value);
	}
	UE_LOG(LogRTSNetSpike, Display, TEXT("RTS_NETBATTLE %s RESULT %s reasons=%s"), GetSideName(),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), Reasons.IsEmpty() ? TEXT("none") : *Reasons);
	NetSpike::RequestProcessExit(bPassed ? NetSpike::ExitCodePass : NetSpike::ExitCodeFail, NetSpike::ExitDelaySeconds);
}

const TCHAR* UNetSpikeBattleRunner::GetSideName() const
{
	return bM_IsHost ? NetSpike::HostSide : NetSpike::ClientSide;
}
