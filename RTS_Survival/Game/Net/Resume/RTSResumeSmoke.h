#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "RTSResumeWire.h"
#include "Engine/EngineBaseTypes.h"

class URTSNetSmokeSubsystem;
struct FRTSMatchStart;
struct FRTSResumeSession;

/** @brief Retain sequence and planned disconnects on the game instance while a guest reloads. */
struct FRTSResumeSmoke
{
	FString Run, Case;
	int32 Incident = 0, Sequence = 0, Samples = 0;
	uint32 Tick = 0, Round = 1, Generation = 1;
	int64 ExpectedUntil = 0, SnapshotDropAt = 0;
	bool bAnnounced = false, bStaleSent = false;
	void ObserveCut(const FRTSMatchStart& Start, const FRTSResumeSession& Session);
	void ObserveRelease(const FRTSMatchStart& Start);
	static bool SkipTick(UWorld* World, double& Origin);
	static bool Expected(UWorld* World, ENetworkFailure::Type Type, const FString& Reason);
	uint8 Notice(const FRTSMatchStart& Start, const FRTSResumeSession& Session, const UWorld& World);
	int64 CutAt = 0, InitialDeadline = 0, Release = 0;
	FString Frozen;
	bool bHost = false, bDropped = false, bDuring = false, bWindow = false, bExpectedDisconnect = false;
	bool bMissing = false, bDigest = false, bUnresolved = false;
	// Shared M3 fixture bridges read production managers and submit through the ordinary S4 router.
	TFunction<FString(UWorld&)> Timers;
	TFunction<int32(UWorld&)> Accepted;
	TFunction<bool(UWorld&, FRTSResumeSmoke&)> Delegated;
	TFunction<void(UWorld&, FRTSResumeSmoke&)> SampleFixture;
	TFunction<bool(UWorld&, FRTSResumeSmoke&)> SampleLive;

	void SaveCounters(const URTSNetSmokeSubsystem& RunWorld);
	void RestoreCounters(URTSNetSmokeSubsystem& RunWorld) const;
	void AddPreviousLogs(int32& Errors, int32& Warnings, int32& Ensures) const;
	bool Install(bool bAuthority);
	void ObserveJobs(FRTSMatchStart& Start);
	void Pump(FRTSMatchStart& Start, FRTSResumeSession& Session, UWorld& World);
	void Released(FRTSMatchStart& Start, FRTSResumeSession& Session, int64 Now);
	void Row(const FString& Check, const FString& Expected, const FString& Observed, const FString& Extra = FString());
	bool Hold(int64 Now) const;
	bool Fault(FRTSStartWire& Body);
	void Replaced(ERTSSnapshotSection Section);
private:
	// Carry totals only. Watches, timers and weapon references belong to the old world.
	struct FRunCounters
	{
		int32 Passed = 0, Failed = 0, Vacuous = 0, Shots = 0, Digests = 0;
		int32 MaxAI = 0, MaxControlled = 0, Errors = 0, Warnings = 0, Ensures = 0;
		FString Names;
	};
	FRunCounters M_Previous;
	struct FJobObservation
	{
		uint64 Deadline = 0;
		int32 Before = 0;
		int64 DueTick = INDEX_NONE;
		int64 CompletedTick = INDEX_NONE;
		void Sample(uint64 Simulation, uint32 CurrentTick, int32 Completions);
	};
	FJobObservation M_Training, M_Research;
	void ObserveFixture(UWorld& World);
	bool ObserveCompletions(UWorld& World);
	void Sample(FRTSMatchStart& Start, UWorld& World, int64 Now);
	void Begin(FRTSMatchStart& Start, FRTSResumeSession& Session, UWorld& World);
};
#endif
