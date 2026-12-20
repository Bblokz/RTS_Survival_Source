#pragma once

#include "RTSResumeProviders.h"
#include "RTSResumeFlights.h"
#include "../State/RTSNetSquadRoster.h"

struct FRTSResumeStreamState
{
	ERTSSnapshotSection Section = ERTSSnapshotSection::Identity;
	int32 Step = 0, Cursor = 0;
	uint64 Sequence = 0;
	double Stamp = 0;
	FRTSResumeMission Mission;
	TMap<uint16, FRTSResumeFlight> Flights;
	TArray<FRTSNetEvent> Presentation;
	TMap<uint64, FRTSNetEvent> AppliedUnits;
	TMap<uint16, TWeakObjectPtr<AActor>> FlightCopies;
	// Aims of guns the returning guest does not have yet: reported, never checked against the host.
	TSet<uint64> SkippedAims;
	// A replacement must not advance the M1 roster generation or replay spawns twice.
	TSet<uint64> InstalledRoster, InstalledWorld;
	TArray<uint64> Keys;
	TMap<uint64, TWeakObjectPtr<AActor>> Actors;
	TMap<uint64, TArray<FRTSNetRosterRecord>> Rosters;
	TMap<uint64, TArray<FRTSNetWorldRecord>> Records;
	TMap<uint64, FVector> Velocities;
	FRTSResumeParents Parents;
	TArray<uint64> Order;
	// Last runtime copy that held up the world, so a stalled return names it once.
	uint32 WaitingCopy = 0;
	bool bFinished = false;
};

/** @brief Stack-only adapter re-resolved by the paused pump each frame. Owns no game objects. */
struct FRTSResumeStream final : IRTSReplicaSection
{
	FRTSResumeStreamState& State;
	ARTSNetStateChannel& Stream;
	IRTSResumeProviders& Providers;
	UWorld& World;

	FRTSResumeStream(FRTSResumeStreamState& Storage, ARTSNetStateChannel& Channel, IRTSResumeProviders& Sources);
	ERTSApplyResult Capture(FRTSSnapshotWriter& Writer);
	bool Start(ERTSSnapshotSection Section, bool bReplacement) override;
	bool Apply(const FRTSResumeRow& Row) override;
	ERTSApplyResult Resolve() override;
	bool Observe(uint8 Kind, uint64 Key, TArray<uint8>& Canonical) const override;
	/** @return Whether the first presentation row has to be restored before the second. */
	static bool RestoresBefore(const FRTSNetEvent& First, const FRTSNetEvent& Second);

private:
	ERTSApplyResult CaptureStream(FRTSSnapshotWriter& Writer);
	ERTSApplyResult CaptureWorld(FRTSSnapshotWriter& Writer);
	ERTSApplyResult CaptureActors(FRTSSnapshotWriter& Writer);
	bool ApplyWorld(const FRTSResumeRow& Row);
	bool ApplyPose(const FRTSResumeRow& Row);
	bool ObserveWorld(uint64 Key, TArray<uint8>& Data) const;
	bool ObserveRoster(uint64 Key, TArray<uint8>& Data) const;
	bool ObservePose(uint64 Key, TArray<uint8>& Data) const;
	bool BindPawn(uint64 Key);
	bool BuildSoldiers();
	void CollectSoldiers();
	ERTSApplyResult CaptureUnits(FRTSSnapshotWriter& Writer);
	bool ApplyUnit(const FRTSResumeRow& Row);
	bool ObserveUnit(uint64 Key, TArray<uint8>& Data) const;
	bool ObserveRecord(FRTSNetWorldRecord& Record) const;
	bool ObserveRuntime(TArray<uint8>& Body) const;
	bool Attach(uint64 Key);
	bool ReadyWorld();
};
