// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "RTSNetSmokeSubsystem.generated.h"

class AGameModeBase;
class FRTSNetSmokeLogCounter;
class UNetConnection;
class UNetDriver;
class UWeaponState;

namespace RTSNetSmoke
{
	struct FClientGateWatch;
}

enum class ERTSNetSmokeStage : uint8
{
	// Host: the listen server accepts admission. Client: the host's map is loaded.
	WaitingForMap,
	// Host only: the launch script was told to start the client.
	WaitingForClient,
	// Both: one digest a second.
	Running,
	Finished
};

/**
 * @brief Two-process net smoke test: one process hosts a map as a listen server, a second process joins it, and
 * both log once a second what their world holds, so the two logs show as numbers what the client has, lacks and
 * gets wrong. Started by Source/Tools/Multiplayer/run_net_smoke.ps1 with -NetSmokeHost on the host and
 * -NetSmokeClient on the client; without one of the two switches the subsystem is not created.
 * The host logs HOST_LISTENING, waits for barrier release and then logs DIGEST, COUNT and UNIT lines
 * every second. The client does the same from the moment it is in the host's map, counts the errors, warnings and
 * failed ensures of its log, and checks that it holds no AI controller, has no navigation and gets no target
 * (CHECK lines). A few seconds into the run the host starts a training item, and the client tries
 * the same on its own copies; at its end the client also tries to hurt and kill its own units. None of it may
 * have any effect on a client (CHECK lines of gates 3 and 4; VACUOUS when the client had nothing to try it on).
 * Both end with CLASS, LOG and one RESULT line and quit.
 * Every line starts with RTS_NET_SMOKE.
 * @note The host makes joining players plain spectators (unless -NetSmokeJoinerGameController is given): a
 * co-op fixtures request the gameplay controller on both endpoints.
 */
UCLASS()
class URTSNetSmokeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
#if RTS_WITH_MAP_TESTS
	void MirrorDeployment(AActor& Truck, int32 Before, int32 After);
	void MirrorMagazine(const UWeaponState& Weapon, int32 Amount, uint32 Revision);
#endif
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	friend struct FRTSResumeSmoke;
	TSharedPtr<struct FRTSResumeSmoke> M_ReturnDrive;
	friend struct FRTSStartSmoke;
	// ---- Bookkeeping ----
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void LogNote(const FString& Text) const;
	void EnterStage(const ERTSNetSmokeStage NewStage);
	/**
	 * @brief Logs the CLASS, LOG, CHECK and RESULT lines and ends the process a moment later.
	 * @param Reasons Why the run did not come to its end; empty when it did.
	 */
	void Finish(const FString& Reasons);
	void OnNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType,
	                      const FString& ErrorString);
	const TCHAR* GetSideName() const;

	// ---- Host ----
	void TickHostWaitingForMap();
	void TickHostWaitingForClient();
	/** @return Whether the local controller exists; starts and unpauses the game as the player's start button does. */
	bool KeepGameRunning() const;
	/** @brief Players that join from now on get a plain controller and no pawn of the game. */
	void SetJoiningPlayersToSpectators(AGameModeBase& GameMode) const;
	/** @return The connection of the joined client once its controller exists, or null. */
	UNetConnection* GetJoinedClientConnection() const;

	// ---- Client ----
	void TickClientWaitingForMap();
	void RunClientGateChecks();
	/** @brief Ends the damage and timer watch and logs its checks; a check with nothing to look at is VACUOUS. */
	void RunClientDamageAndTimerChecks();

	// ---- Both ----
	void TickRunning();
	void LogDigest(double NowSeconds);
	/** @brief Counts the rounds that left the magazines of this world's weapons since the last call. */
	void TickShots(double NowSeconds);
#if RTS_WITH_MAP_TESTS
	void SampleMagazine(const UWeaponState& Weapon, int32 Index, int32 NewBaseline);
#endif
	void LogActorsByClass();
	/** @return Bytes this process received from (client) or sent to (host) the other one; -1 without a connection. */
	int64 GetNetBytes(int32& OutOpenChannels) const;

	bool bM_IsHost = true;
	ERTSNetSmokeStage M_Stage = ERTSNetSmokeStage::WaitingForMap;
	double M_FirstTickRealSeconds = 0.0;
	double M_StageStartRealSeconds = 0.0;
	double M_LastDigestRealSeconds = 0.0;
	double M_LastWeaponGatherRealSeconds = 0.0;
	// Host: when the client's connection was first seen gone; 0 while it is there.
	double M_ClientGoneRealSeconds = 0.0;

	// Settings read from the command line.
	bool bM_PreDrop = false;
	int32 M_RunSeconds = 60;
	int32 M_SampleDivisor = 1;
	int32 M_StartTimeoutSeconds = 300;
	// Names the run of the launch script; echoed in the lines the script waits for, so it never takes a line of
	// another run for its own.
	FString M_RunId = TEXT("none");

	int32 M_DigestCount = 0;
	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	// Checks that had nothing to look at in this run, with their names for the RESULT line.
	int32 M_VacuousChecks = 0;
	FString M_VacuousCheckNames;
	// Client: owned; what the damage and timer checks remember between their start and the end of the run.
	RTSNetSmoke::FClientGateWatch* M_ClientGateWatch = nullptr;

	// Last digest, for the RESULT line.
	int32 M_LastUnits = 0;
	int32 M_LastUnitsMap = 0;
	int32 M_LastUnitsReplicated = 0;
	int32 M_LastUnitsLocal = 0;

	// Highest values over the run.
	int32 M_MaxAIControllers = 0;
	int32 M_MaxUnitsWithController = 0;
	bool bM_HasSeenNavigationSystem = false;

	// Where each map unit stood in the first digest, by key.
	TMap<FString, FVector> M_FirstLocationOfMapUnit;
	int32 M_MapUnitsMoved = 0;

	// Weapons of this world with the magazine they held last frame.
	TArray<TWeakObjectPtr<UWeaponState>> M_Weapons;
	TArray<int32> M_LastMagOfWeapon;
	TMap<FObjectKey, int32> M_KnownWeapons;
	int32 M_Shots = 0;

	// Owned; in the log's list of output devices between Initialize and Deinitialize.
	FRTSNetSmokeLogCounter* M_LogCounter = nullptr;
	FDelegateHandle M_NetworkFailureHandle;
};
