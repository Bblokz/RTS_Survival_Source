// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSubsystem.h"
#include "../Resume/RTSResumeSmoke.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeGateProbes.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeLogCounter.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeStateProbes.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeRuntimeDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeRuntimeActorsDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScaleDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokePools.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSquadDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeVehicleDrive.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeWorldReader.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmoke, Log, All);
namespace RTSNetSmokePrivate
{
	const TCHAR* const HostSwitch = TEXT("NetSmokeHost");
	const TCHAR* const ClientSwitch = TEXT("NetSmokeClient");
	// Host: joining players keep the game's own controller class instead of a plain spectator controller.
	const TCHAR* const JoinerGameControllerSwitch = TEXT("NetSmokeJoinerGameController");
	const FName StartAsSpectatorsPropertyName(TEXT("bStartPlayersAsSpectators"));
	constexpr double DigestIntervalSeconds = 1.0;
	constexpr double WeaponGatherIntervalSeconds = 2.0;
	constexpr double HostExtraSeconds = 35.0;
	// The host ends this long after the client has left.
	constexpr double HostSecondsAfterClientLeft = 3.0;
	constexpr float ExitDelaySeconds = 2.f;
	constexpr int32 MaxUnitLinesPerDigest = 200;
	constexpr int32 MaxLogCategoryLines = 40;
	// A map unit that is further than this from where it stood in the first digest has moved.
	constexpr float MovedDistanceCm = 100.f;
	// Search radius of the target request the client makes to see that it is answered without a search.
	constexpr float ProbeSearchRadiusCm = 1000000.f;
	constexpr int32 ProbeTargetCount = 8;
	// The digest after which the host starts a training item and the client begins its damage and
	// timer watch: units that load late (soldiers, trainers set up by Blueprint) exist by then.
	constexpr int32 GateActivityStartDigest = 3;
	constexpr int32 ExitCodePass = 0;
	constexpr int32 ExitCodeFail = 1;
	const TCHAR* GetNetModeName(const ENetMode NetMode)
	{
		switch (NetMode)
		{
		case NM_Standalone: return TEXT("standalone");
		case NM_DedicatedServer: return TEXT("dedicated_server");
		case NM_ListenServer: return TEXT("listen_server");
		case NM_Client: return TEXT("client");
		default: return TEXT("unknown");
		}
	}
	/** @brief Ends the process after a delay, so the last log lines are written; needs no world. */
	void RequestProcessExit(const int32 Status)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Status](float)
		{
			FPlatformMisc::RequestExitWithStatus(false, static_cast<uint8>(Status));
			return false;
		}), ExitDelaySeconds);
	}
}
bool URTSNetSmokeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	if (OuterWorld->GetOutermost()->GetFName() == FName(TEXT("/Engine/Maps/Entry")) && RTSLobby::Fixture())
	{
		return false;
	}
	return RTSNetSmoke::StandaloneFight() || FParse::Param(FCommandLine::Get(), RTSNetSmokePrivate::HostSwitch)
		|| FParse::Param(FCommandLine::Get(), RTSNetSmokePrivate::ClientSwitch);
}
void URTSNetSmokeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const TCHAR* const CommandLine = FCommandLine::Get();
	bM_IsHost = FParse::Param(CommandLine, RTSNetSmokePrivate::HostSwitch);
	FParse::Value(CommandLine, TEXT("NetSmokeSeconds="), M_RunSeconds);
	FParse::Value(CommandLine, TEXT("NetSmokeSampleDivisor="), M_SampleDivisor);
	FParse::Value(CommandLine, TEXT("NetSmokeStartTimeout="), M_StartTimeoutSeconds);
	FParse::Value(CommandLine, TEXT("NetSmokeRunId="), M_RunId);
	M_RunSeconds = FMath::Max(1, M_RunSeconds);
	M_SampleDivisor = FMath::Max(1, M_SampleDivisor);
	// Error reports become one log line each: no dialog and no stack walk, or a client with thousands of them
	// would not get through its run.
	RTSFunctionLibrary::PushModalDialogSuppression();
	// Counts from before the first actor of this world begins play.
	M_LogCounter = new FRTSNetSmokeLogCounter();
	if (GLog != nullptr)
	{
		GLog->AddOutputDevice(M_LogCounter);
	}
	if (GEngine != nullptr)
	{
		M_NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(
			this, &URTSNetSmokeSubsystem::OnNetworkFailure);
	}
}
void URTSNetSmokeSubsystem::Deinitialize()
{
	if (M_ReturnDrive && M_Stage == ERTSNetSmokeStage::Running)
	{
		M_ReturnDrive->SaveCounters(*this);
	}
	if (GEngine != nullptr && M_NetworkFailureHandle.IsValid())
	{
		GEngine->OnNetworkFailure().Remove(M_NetworkFailureHandle);
	}
	M_NetworkFailureHandle.Reset();
	if (M_LogCounter != nullptr)
	{
		if (GLog != nullptr)
		{
			GLog->RemoveOutputDevice(M_LogCounter);
		}
		delete M_LogCounter;
		M_LogCounter = nullptr;
		RTSFunctionLibrary::PopModalDialogSuppression();
	}
	if (M_ClientGateWatch != nullptr)
	{
		RTSNetSmoke::ReleaseClientGateWatch(*M_ClientGateWatch);
		delete M_ClientGateWatch;
		M_ClientGateWatch = nullptr;
	}
	Super::Deinitialize();
}
TStatId URTSNetSmokeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSNetSmokeSubsystem, STATGROUP_Tickables);
}
void URTSNetSmokeSubsystem::Tick(const float DeltaTime)
{
	if (M_Stage == ERTSNetSmokeStage::Finished || RTSNetSmoke::TickStandaloneFight(GetWorld())
		|| FRTSResumeSmoke::SkipTick(GetWorld(), M_StageStartRealSeconds))
	{
		return;
	}
	if (M_FirstTickRealSeconds <= 0.0)
	{
		M_FirstTickRealSeconds = FPlatformTime::Seconds();
		M_StageStartRealSeconds = M_FirstTickRealSeconds;
	}
	if (bM_IsHost && M_Stage == ERTSNetSmokeStage::Running)
	{
		KeepGameRunning();
	}
	switch (M_Stage)
	{
	case ERTSNetSmokeStage::WaitingForMap:
		if (bM_IsHost)
		{
			TickHostWaitingForMap();
			return;
		}
		TickClientWaitingForMap();
		return;
	case ERTSNetSmokeStage::WaitingForClient:
		TickHostWaitingForClient();
		return;
	case ERTSNetSmokeStage::Running:
		TickRunning();
		return;
	default:
		return;
	}
}
// Bookkeeping
void URTSNetSmokeSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedChecks;
		UE_LOG(LogRTSNetSmoke, Display, TEXT("RTS_NET_SMOKE CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedChecks;
	UE_LOG(LogRTSNetSmoke, Error, TEXT("RTS_NET_SMOKE CHECK FAIL %s %s"), *Description, *Details);
}
void URTSNetSmokeSubsystem::LogNote(const FString& Text) const
{
	UE_LOG(LogRTSNetSmoke, Display, TEXT("RTS_NET_SMOKE NOTE %s"), *Text);
}
void URTSNetSmokeSubsystem::EnterStage(const ERTSNetSmokeStage NewStage)
{
	M_Stage = NewStage;
	M_StageStartRealSeconds = FPlatformTime::Seconds();
}
const TCHAR* URTSNetSmokeSubsystem::GetSideName() const
{
	return bM_IsHost ? TEXT("host") : TEXT("client");
}
void URTSNetSmokeSubsystem::OnNetworkFailure(UWorld* World, UNetDriver* NetDriver,
                                             const ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (M_Stage == ERTSNetSmokeStage::Finished || World != GetWorld()
		|| FRTSResumeSmoke::Expected(World, FailureType, ErrorString))
	{
		return;
	}
	if (FailureType == ENetworkFailure::OutdatedClient || FailureType == ENetworkFailure::OutdatedServer)
	{
		LogNote(TEXT("match_refused field=Protocol incompatible_build"));
	}
	LogNote(FString::Printf(TEXT("network_failure side=%s type=%s error=%s"), GetSideName(),
	                        ENetworkFailure::ToString(FailureType), *ErrorString));
	if (bM_IsHost)
	{
		return;
	}
	// The engine leaves the host's map after this: report what was seen so far while this world still exists.
	Finish(FString::Printf(TEXT("network_failure_%s"), ENetworkFailure::ToString(FailureType)));
}
void URTSNetSmokeSubsystem::Finish(const FString& Reasons)
{
	if (M_Stage == ERTSNetSmokeStage::Finished)
	{
		return;
	}
	const double RunSeconds = M_Stage == ERTSNetSmokeStage::Running
		                          ? FPlatformTime::Seconds() - M_StageStartRealSeconds
		                          : 0.0;
	const bool bHasRun = M_Stage == ERTSNetSmokeStage::Running;
	M_Stage = ERTSNetSmokeStage::Finished;
	// Read before this function logs its own lines.
	TArray<TPair<FName, FRTSNetSmokeCategoryCounts>> LogCounts;
	int32 Errors = 0;
	int32 Warnings = 0;
	int32 Ensures = 0;
	if (M_LogCounter != nullptr)
	{
		M_LogCounter->GetCounts(LogCounts, Errors, Warnings, Ensures);
		if (M_ReturnDrive)
		{
			M_ReturnDrive->AddPreviousLogs(Errors, Warnings, Ensures);
		}
	}
	if (bHasRun)
	{
		LogActorsByClass();
		if (not bM_IsHost)
		{
			RunClientGateChecks();
			// Not after a lost connection: the world is on its way out and the gates read as open there.
			if (Reasons.IsEmpty())
			{
				RunClientDamageAndTimerChecks();
			}
		}
	}
	const int32 LogLines = FMath::Min(LogCounts.Num(), RTSNetSmokePrivate::MaxLogCategoryLines);
	for (int32 Index = 0; Index < LogLines; ++Index)
	{
		UE_LOG(LogRTSNetSmoke, Display, TEXT("RTS_NET_SMOKE LOG category=%s errors=%d warnings=%d"),
		       *LogCounts[Index].Key.ToString(), LogCounts[Index].Value.Errors, LogCounts[Index].Value.Warnings);
	}
	const bool bPassed = Reasons.IsEmpty() && M_FailedChecks == 0;
	UE_LOG(LogRTSNetSmoke, Display,
	       TEXT("RTS_NET_SMOKE RESULT %s run=%s side=%s reasons=%s seconds=%.0f digests=%d checks_passed=%d "
		       "checks_failed=%d errors=%d warnings=%d ensures=%d log_categories=%d units=%d units_map=%d units_replicated=%d "
		       "units_local=%d map_units_moved=%d max_ai_controllers=%d max_units_with_controller=%d shots=%d "
		       "checks_vacuous=%d vacuous=%s"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), *M_RunId, GetSideName(),
	       Reasons.IsEmpty() ? TEXT("none") : *Reasons,
	       RunSeconds, M_DigestCount, M_PassedChecks, M_FailedChecks, Errors, Warnings, Ensures, LogCounts.Num(),
	       M_LastUnits, M_LastUnitsMap, M_LastUnitsReplicated, M_LastUnitsLocal, M_MapUnitsMoved, M_MaxAIControllers,
	       M_MaxUnitsWithController, M_Shots, M_VacuousChecks,
	       M_VacuousCheckNames.IsEmpty() ? TEXT("none") : *M_VacuousCheckNames);
	RTSNetSmokePrivate::RequestProcessExit(bPassed ? RTSNetSmokePrivate::ExitCodePass : RTSNetSmokePrivate::ExitCodeFail);
}
// Host
bool URTSNetSmokeSubsystem::KeepGameRunning() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}
void URTSNetSmokeSubsystem::SetJoiningPlayersToSpectators(AGameModeBase& GameMode) const
{
	GameMode.PlayerControllerClass = APlayerController::StaticClass();
	GameMode.HUDClass = AHUD::StaticClass();
	const FBoolProperty* const SpectatorsProperty = FindFProperty<FBoolProperty>(
		AGameModeBase::StaticClass(), RTSNetSmokePrivate::StartAsSpectatorsPropertyName);
	if (SpectatorsProperty != nullptr)
	{
		SpectatorsProperty->SetPropertyValue_InContainer(&GameMode, true);
		return;
	}
	// Without the spectator switch the joining player would get the game's camera pawn, which expects the game's
	// own controller.
	GameMode.DefaultPawnClass = nullptr;
	LogNote(TEXT("spectator_switch_not_found cleared_the_pawn_class"));
}
void URTSNetSmokeSubsystem::TickHostWaitingForMap()
{
	using namespace RTSNetSmokePrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const bool bIsListening = World->GetNetMode() == NM_ListenServer;
	const bool bAdmissionOpen = FRTSMatchStart::Find(World) && not World->HasBegunPlay();
	AGameModeBase* GameMode = World->GetAuthGameMode();
	if (not bIsListening || not bAdmissionOpen || not IsValid(GameMode))
	{
		if (FPlatformTime::Seconds() - M_StageStartRealSeconds > M_StartTimeoutSeconds)
		{
			Finish(FString::Printf(TEXT("host_not_ready_in_time,net_mode=%s,admission_open=%d"),
			                       GetNetModeName(World->GetNetMode()), bAdmissionOpen ? 1 : 0));
		}
		return;
	}
	const bool bKeepsGameController = FParse::Param(FCommandLine::Get(), JoinerGameControllerSwitch);
	if (not bKeepsGameController)
	{
		SetJoiningPlayersToSpectators(*GameMode);
	}
	EnterStage(ERTSNetSmokeStage::WaitingForClient);
	// The launch script starts the client when it reads this line.
	UE_LOG(LogRTSNetSmoke, Display,
	       TEXT("RTS_NET_SMOKE HOST_LISTENING run=%s map=%s game_mode=%s joiner_controller=%s seconds=%d"),
	       *M_RunId, *World->GetMapName(), *GameMode->GetClass()->GetName(),
	       *GetNameSafe(GameMode->PlayerControllerClass.Get()), M_RunSeconds);
}
UNetConnection* URTSNetSmokeSubsystem::GetJoinedClientConnection() const
{
	const UWorld* World = GetWorld();
	const UNetDriver* NetDriver = IsValid(World) ? World->GetNetDriver() : nullptr;
	if (not IsValid(NetDriver))
	{
		return nullptr;
	}
	for (UNetConnection* Connection : NetDriver->ClientConnections)
	{
		if (IsValid(Connection) && IsValid(Connection->PlayerController))
		{
			return Connection;
		}
	}
	return nullptr;
}
void URTSNetSmokeSubsystem::TickHostWaitingForClient()
{
	const UNetConnection* Connection = GetJoinedClientConnection();
	if (Connection == nullptr)
	{
		if (FPlatformTime::Seconds() - M_StageStartRealSeconds > M_StartTimeoutSeconds)
		{
			Finish(TEXT("client_never_joined"));
		}
		return;
	}
	const auto* const Start = FRTSMatchStart::Find(GetWorld());
	if (not Start || not Start->bReleased)
	{
		return;
	}
	UE_LOG(LogRTSNetSmoke, Display, TEXT("RTS_NET_SMOKE CLIENT_JOINED t=%.3f controller=%s waited_seconds=%.1f"),
	       FPlatformTime::Seconds(), *Connection->PlayerController->GetClass()->GetName(),
	       FPlatformTime::Seconds() - M_StageStartRealSeconds);
	EnterStage(ERTSNetSmokeStage::Running);
	M_StageStartRealSeconds = Start->Origin;
	TickRunning();
}
// Client
void URTSNetSmokeSubsystem::TickClientWaitingForMap()
{
	using namespace RTSNetSmokePrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const double NowSeconds = FPlatformTime::Seconds();
	// Until the host's map is loaded the process sits in a world of its own. That world has no net driver, yet
	// reports NM_Client while the join is pending: only a world with a net driver is the host's map.
	if (not FRTSNetRole::GetIsConnectedClient(World))
	{
		if (NowSeconds - M_StageStartRealSeconds > M_StartTimeoutSeconds)
		{
			Finish(FString::Printf(TEXT("never_became_client,net_mode=%s"), GetNetModeName(World->GetNetMode())));
		}
		return;
	}
	const auto* const Start = FRTSMatchStart::Find(World);
	if (not Start || not Start->bReleased || not World->HasBegunPlay())
	{
		return;
	}
	if (Start->Resume && Start->Resume->Smoke)
	{
		M_ReturnDrive = Start->Resume->Smoke;
		M_ReturnDrive->RestoreCounters(*this);
	}
	UE_LOG(LogRTSNetSmoke, Display,
	       TEXT("RTS_NET_SMOKE CLIENT_IN_MAP run=%s t=%.3f map=%s begun_play=%d controller=%s seconds=%d"), *M_RunId,
	       NowSeconds, *World->GetMapName(), World->HasBegunPlay() ? 1 : 0,
	       *GetNameSafe(IsValid(World->GetFirstPlayerController())
		                    ? World->GetFirstPlayerController()->GetClass()
		                    : nullptr), M_RunSeconds);
	EnterStage(ERTSNetSmokeStage::Running);
	M_StageStartRealSeconds = Start->Origin;
	TickRunning();
}
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSubsystem_RunClientGateChecks.inl"
void URTSNetSmokeSubsystem::RunClientDamageAndTimerChecks()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// A run that ended before the watch began reports all its checks as vacuous.
	RTSNetSmoke::FClientGateWatch NeverBegunWatch;
	RTSNetSmoke::FClientGateWatch& Watch = M_ClientGateWatch != nullptr ? *M_ClientGateWatch : NeverBegunWatch;
	TArray<RTSNetSmoke::FGateCheckResult> Results;
	TArray<FString> Notes;
	RTSNetSmoke::EndClientGateWatch(*World, Watch, Results, Notes);
	for (const FString& Note : Notes)
	{
		LogNote(Note);
	}
	for (const RTSNetSmoke::FGateCheckResult& Result : Results)
	{
		if (Result.Outcome != RTSNetSmoke::EGateCheckOutcome::Vacuous)
		{
			Check(Result.Outcome == RTSNetSmoke::EGateCheckOutcome::Passed, Result.Name, Result.Details);
			continue;
		}
		// Neither passed nor failed: the client had nothing to try the gate on.
		++M_VacuousChecks;
		M_VacuousCheckNames += (M_VacuousCheckNames.IsEmpty() ? TEXT("") : TEXT(",")) + Result.Name;
		UE_LOG(LogRTSNetSmoke, Warning, TEXT("RTS_NET_SMOKE CHECK VACUOUS %s %s"), *Result.Name, *Result.Details);
	}
}
// Both
void URTSNetSmokeSubsystem::TickRunning()
{
	using namespace RTSNetSmokePrivate;
	const double NowSeconds = FPlatformTime::Seconds();
	TickShots(NowSeconds);
	RTSNetSmoke::TickPools(GetWorld(), bM_IsHost, NowSeconds);
	RTSNetSmoke::TickVehicleDrive(GetWorld(), bM_IsHost, NowSeconds);
	RTSNetSmoke::TickSquadDrive(GetWorld(), bM_IsHost, NowSeconds);
	RTSNetSmoke::TickRuntimeDrive(GetWorld(), bM_IsHost, NowSeconds);
	RTSNetSmoke::TickRuntimeActorsDrive(GetWorld(), bM_IsHost, NowSeconds);
	RTSNetSmoke::TickScaleDrive(GetWorld(), bM_IsHost, NowSeconds);
	if (NowSeconds - M_LastDigestRealSeconds >= DigestIntervalSeconds)
	{
		M_LastDigestRealSeconds = NowSeconds;
		LogDigest(NowSeconds);
	}
	constexpr double PreDropSeconds = 20.;
	const double RunSeconds = NowSeconds - M_StageStartRealSeconds;
	if (not bM_IsHost && not bM_PreDrop && RunSeconds >= PreDropSeconds
		&& FParse::Param(FCommandLine::Get(), TEXT("NetSmokeFirstGuest")))
	{
		bM_PreDrop = true;
		RunClientGateChecks();
		RunClientDamageAndTimerChecks();
		UE_LOG(LogRTSNetSmoke, Display, TEXT("RTS_NET_SMOKE LIVE initial pid=%u checks=%d failures=%d digests=%d run=%s"),
			FPlatformProcess::GetCurrentProcessId(), M_PassedChecks, M_FailedChecks, M_DigestCount, *M_RunId);
	}
	if (not bM_IsHost)
	{
		if (RunSeconds >= M_RunSeconds)
		{
			Finish(FString());
		}
		return;
	}
	if (GetJoinedClientConnection() == nullptr)
	{
		const auto* Match = FRTSMatchStart::Find(GetWorld());
		if (Match && Match->Resume && Match->Smoke.Live && RunSeconds + 1.0 < M_RunSeconds)
		{
			return;
		}
		if (M_ClientGoneRealSeconds <= 0.0)
		{
			M_ClientGoneRealSeconds = NowSeconds;
			LogNote(FString::Printf(TEXT("client_left after_seconds=%.1f"), RunSeconds));
		}
		if (NowSeconds - M_ClientGoneRealSeconds >= HostSecondsAfterClientLeft)
		{
			// A client that left before its run was over did not finish by itself.
			Finish(RunSeconds + 1.0 >= M_RunSeconds ? FString() : FString(TEXT("client_left_early")));
		}
		return;
	}
	M_ClientGoneRealSeconds = 0.0;
	if (RunSeconds >= M_RunSeconds + HostExtraSeconds)
	{
		Finish(FString());
	}
}
int64 URTSNetSmokeSubsystem::GetNetBytes(int32& OutOpenChannels) const
{
	OutOpenChannels = 0;
	const UWorld* World = GetWorld();
	const UNetDriver* NetDriver = IsValid(World) ? World->GetNetDriver() : nullptr;
	if (not IsValid(NetDriver))
	{
		return -1;
	}
	if (bM_IsHost)
	{
		const UNetConnection* Connection = GetJoinedClientConnection();
		if (Connection == nullptr)
		{
			return -1;
		}
		OutOpenChannels = Connection->OpenChannels.Num();
		return static_cast<int64>(Connection->OutTotalBytes);
	}
	const UNetConnection* Connection = NetDriver->ServerConnection;
	if (not IsValid(Connection))
	{
		return -1;
	}
	OutOpenChannels = Connection->OpenChannels.Num();
	return static_cast<int64>(Connection->InTotalBytes);
}
void URTSNetSmokeSubsystem::LogDigest(const double NowSeconds)
{
	using namespace RTSNetSmoke;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	FWorldDigest Digest;
	ReadWorld(*World, M_SampleDivisor, Digest);
	int32 UnitsWithController = 0;
	int32 SampledUnits = 0;
	int32 MovedMapUnits = 0;
	const bool bIsFirstDigest = M_DigestCount == 0;
	for (const FUnitRow& Row : Digest.Units)
	{
		UnitsWithController += Row.bHasController ? 1 : 0;
		SampledUnits += Row.bIsSampled ? 1 : 0;
		if (Row.Origin != EActorOrigin::MapPlaced)
		{
			continue;
		}
		if (bIsFirstDigest)
		{
			M_FirstLocationOfMapUnit.Add(Row.Key, Row.Location);
			continue;
		}
		const FVector* FirstLocation = M_FirstLocationOfMapUnit.Find(Row.Key);
		if (FirstLocation != nullptr
			&& FVector::Dist(*FirstLocation, Row.Location) > RTSNetSmokePrivate::MovedDistanceCm)
		{
			++MovedMapUnits;
		}
	}
	M_MapUnitsMoved = FMath::Max(M_MapUnitsMoved, MovedMapUnits);
	M_MaxAIControllers = FMath::Max(M_MaxAIControllers, Digest.AIControllers);
	M_MaxUnitsWithController = FMath::Max(M_MaxUnitsWithController, UnitsWithController);
	bM_HasSeenNavigationSystem = bM_HasSeenNavigationSystem || Digest.bHasNavigationSystem;
	M_LastUnits = Digest.Units.Num();
	M_LastUnitsMap = Digest.UnitsPerOrigin[static_cast<int32>(EActorOrigin::MapPlaced)];
	M_LastUnitsReplicated = Digest.UnitsPerOrigin[static_cast<int32>(EActorOrigin::Replicated)];
	M_LastUnitsLocal = Digest.UnitsPerOrigin[static_cast<int32>(EActorOrigin::Local)];
	int32 OpenChannels = 0;
	const int64 NetBytes = GetNetBytes(OpenChannels);
	const int32 Index = M_DigestCount++;
	UE_LOG(LogRTSNetSmoke, Display,
	       TEXT("RTS_NET_SMOKE DIGEST i=%d t=%.3f wt=%.2f net_mode=%s actors=%d pawns=%d possessed_pawns=%d "
		       "ai_controllers=%d nav=%d units=%d units_map=%d units_replicated=%d units_local=%d "
		       "units_with_controller=%d sampled=%d truncated=%d map_units_moved=%d weapons=%d shots=%d "
		       "net_bytes=%lld channels=%d"),
	       Index, NowSeconds, World->GetTimeSeconds(), RTSNetSmokePrivate::GetNetModeName(World->GetNetMode()),
	       Digest.Actors, Digest.Pawns, Digest.PossessedPawns, Digest.AIControllers,
	       Digest.bHasNavigationSystem ? 1 : 0, M_LastUnits, M_LastUnitsMap, M_LastUnitsReplicated, M_LastUnitsLocal,
	       UnitsWithController, SampledUnits, SampledUnits > RTSNetSmokePrivate::MaxUnitLinesPerDigest ? 1 : 0,
	       MovedMapUnits, M_Weapons.Num(), M_Shots, NetBytes, OpenChannels);
	for (const TPair<int32, FOwnerCounts>& OwnerCounts : Digest.CountsPerOwner)
	{
		const int32* PerKind = OwnerCounts.Value.PerKind;
		UE_LOG(LogRTSNetSmoke, Display,
		       TEXT("RTS_NET_SMOKE COUNT i=%d owner=%d vehicle=%d building=%d aircraft=%d soldier=%d squad=%d bxp=%d "
			       "other=%d"),
		       Index, OwnerCounts.Key, PerKind[static_cast<int32>(EUnitKind::Vehicle)],
		       PerKind[static_cast<int32>(EUnitKind::Building)], PerKind[static_cast<int32>(EUnitKind::Aircraft)],
		       PerKind[static_cast<int32>(EUnitKind::Soldier)], PerKind[static_cast<int32>(EUnitKind::Squad)],
		       PerKind[static_cast<int32>(EUnitKind::Bxp)], PerKind[static_cast<int32>(EUnitKind::Other)]);
	}
	int32 UnitLines = 0;
	for (const FUnitRow& Row : Digest.Units)
	{
		if (not Row.bIsSampled)
		{
			continue;
		}
		if (++UnitLines > RTSNetSmokePrivate::MaxUnitLinesPerDigest)
		{
			break;
		}
		UE_LOG(LogRTSNetSmoke, Display,
		       TEXT("RTS_NET_SMOKE UNIT i=%d t=%.3f key=%s class=%s kind=%s origin=%s owner=%d x=%.1f y=%.1f z=%.1f "
			       "yaw=%.1f spd=%.1f hp=%.1f alive=%d hidden=%d ctrl=%d repl=%d soldiers=%d"),
		       Index, NowSeconds, *Row.Key, *Row.ClassName, GetKindName(Row.Kind), GetOriginName(Row.Origin),
		       Row.Owner, Row.Location.X, Row.Location.Y, Row.Location.Z, Row.Yaw, Row.Speed, Row.Health,
		       Row.bIsAlive ? 1 : 0, Row.bIsHidden ? 1 : 0, Row.bHasController ? 1 : 0, Row.bReplicates ? 1 : 0,
		       Row.Soldiers);
	}
	RTSNetSmoke::LogStateLine(*World, bM_IsHost, Index, NowSeconds);
	if (M_DigestCount != RTSNetSmokePrivate::GateActivityStartDigest)
	{
		return;
	}
	if (bM_IsHost)
	{
		LogNote(RTSNetSmoke::StartHostTimerActivity(*World));
		return;
	}
	M_ClientGateWatch = new RTSNetSmoke::FClientGateWatch();
	RTSNetSmoke::BeginClientGateWatch(*World, *M_ClientGateWatch);
}

void URTSNetSmokeSubsystem::TickShots(const double NowSeconds)
{
	if (NowSeconds - M_LastWeaponGatherRealSeconds > RTSNetSmokePrivate::WeaponGatherIntervalSeconds)
	{
		M_LastWeaponGatherRealSeconds = NowSeconds;
		const UWorld* World = GetWorld();
		for (TObjectIterator<UWeaponState> Iterator; Iterator; ++Iterator)
		{
			UWeaponState* Weapon = *Iterator;
			if (not IsValid(Weapon) || Weapon->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
				|| Weapon->GetWorld() != World || M_KnownWeapons.Contains(FObjectKey(Weapon)))
			{
				continue;
			}
			M_KnownWeapons.Add(FObjectKey(Weapon));
			M_Weapons.Add(Weapon);
			M_LastMagOfWeapon.Add(Weapon->GetCurrentMagCapacity());
		}
	}
	for (int32 Index = 0; Index < M_Weapons.Num(); ++Index)
	{
		const UWeaponState* Weapon = M_Weapons[Index].Get();
		if (Weapon == nullptr)
		{
			continue;
		}
		// A magazine that went down fired that many rounds; one that went up was reloaded.
		const int32 Mag = Weapon->GetCurrentMagCapacity();
		M_Shots += FMath::Max(0, M_LastMagOfWeapon[Index] - Mag);
		M_LastMagOfWeapon[Index] = Mag;
	}
}

void URTSNetSmokeSubsystem::LogActorsByClass()
{
	using namespace RTSNetSmoke;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	TMap<FString, FClassCounts> CountsPerClass;
	CountActorsByClass(*World, CountsPerClass);
	for (const TPair<FString, FClassCounts>& ClassCounts : CountsPerClass)
	{
		const int32 Map = ClassCounts.Value.PerOrigin[static_cast<int32>(EActorOrigin::MapPlaced)];
		const int32 Replicated = ClassCounts.Value.PerOrigin[static_cast<int32>(EActorOrigin::Replicated)];
		const int32 Local = ClassCounts.Value.PerOrigin[static_cast<int32>(EActorOrigin::Local)];
		UE_LOG(LogRTSNetSmoke, Display,
		       TEXT("RTS_NET_SMOKE CLASS class=%s total=%d map=%d replicated=%d local=%d replicating=%d"),
		       *ClassCounts.Key, Map + Replicated + Local, Map, Replicated, Local, ClassCounts.Value.Replicating);
	}
}

#else

bool URTSNetSmokeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void URTSNetSmokeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void URTSNetSmokeSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void URTSNetSmokeSubsystem::Tick(const float DeltaTime)
{
}

TStatId URTSNetSmokeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSNetSmokeSubsystem, STATGROUP_Tickables);
}

void URTSNetSmokeSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
}

void URTSNetSmokeSubsystem::LogNote(const FString& Text) const
{
}

void URTSNetSmokeSubsystem::EnterStage(const ERTSNetSmokeStage NewStage)
{
}

void URTSNetSmokeSubsystem::Finish(const FString& Reasons)
{
}

void URTSNetSmokeSubsystem::OnNetworkFailure(UWorld* World, UNetDriver* NetDriver,
                                             const ENetworkFailure::Type FailureType, const FString& ErrorString)
{
}

const TCHAR* URTSNetSmokeSubsystem::GetSideName() const
{
	return TEXT("");
}

void URTSNetSmokeSubsystem::TickHostWaitingForMap()
{
}

void URTSNetSmokeSubsystem::TickHostWaitingForClient()
{
}

bool URTSNetSmokeSubsystem::KeepGameRunning() const
{
	return false;
}

void URTSNetSmokeSubsystem::SetJoiningPlayersToSpectators(AGameModeBase& GameMode) const
{
}

UNetConnection* URTSNetSmokeSubsystem::GetJoinedClientConnection() const
{
	return nullptr;
}

void URTSNetSmokeSubsystem::TickClientWaitingForMap()
{
}

void URTSNetSmokeSubsystem::RunClientGateChecks()
{
}

void URTSNetSmokeSubsystem::RunClientDamageAndTimerChecks()
{
}

void URTSNetSmokeSubsystem::TickRunning()
{
}

void URTSNetSmokeSubsystem::LogDigest(const double NowSeconds)
{
}

void URTSNetSmokeSubsystem::TickShots(const double NowSeconds)
{
}

void URTSNetSmokeSubsystem::LogActorsByClass()
{
}

int64 URTSNetSmokeSubsystem::GetNetBytes(int32& OutOpenChannels) const
{
	OutOpenChannels = 0;
	return -1;
}

#endif // RTS_WITH_MAP_TESTS
