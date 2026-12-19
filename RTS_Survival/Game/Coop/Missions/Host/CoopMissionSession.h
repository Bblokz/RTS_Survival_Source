#pragma once

#include "CoopMissionManager.h"
#include "CoopMissionFacts.h"
#include "../View/CoopMissionView.h"
#include "../Journal/CoopMissionCut.h"

/** @brief Implement on the world context to route committed commands to registered providers. */
class ICoopMissionServices
{
public:
	virtual ~ICoopMissionServices() = default;
	virtual void Deploy(uint32 Owner, uint32 Stamp) = 0;
	virtual void RequestFilm(uint32 Cue, EBerlinStage Cause, uint32 Stamp) = 0;
	virtual void ArmWatch(uint32 Stamp) = 0;
	virtual void StartSource(uint32 Source, uint32 Occurrence, uint32 Stamp) = 0;
	virtual void StopSource(uint32 Source, uint32 Occurrence, uint32 Stamp) = 0;
	virtual void StartRail(uint32 Occurrence, uint32 Stamp) = 0;
	virtual void StopMatch(ECoopResult Reason, uint32 Stamp) = 0;
};

/** @brief Retain in the match context. Use the same Apply path for local publication and ordered W delivery. */
struct FCoopMissionSession
{
	FCoopMissionFacts Facts;
	uint64 WorldGeneration = 0;
	uint64 LinkGeneration = 0;

	bool Release(ACoopMissionManager& Manager, FBerlinRules Rules) const;
	/**
	 * @brief Commit before dispatch so reentrant callbacks feed the next host step.
	 * @param Manager Validated placed manager.
	 * @param Frame Fresh observations from the current host step.
	 * @param Services World-scoped provider adapters.
	 * @param Out Queue as one ordered batch before processing another step.
	 * @return False if the caller must abort the match.
	 */
	bool Step(ACoopMissionManager& Manager, FBerlinMissionFrame Frame, ICoopMissionServices& Services,
	          CoopMissionWire::FParts& Out);
	/**
	 * @brief Replace the guest picture at a committed boundary without mutating the host.
	 * @param Journal Persistent match state.
	 * @param Seen Last guest revision.
	 * @param Out Current full transaction for this connection.
	 * @return False on a future revision, duplicate request for the same cut or incomplete transaction.
	 */
	bool Repair(const FCoopMissionJournal& Journal, uint32 Seen, CoopMissionWire::FParts& Out);
	void Bind(UCoopMissionView& View, uint64 Generation);
	ECoopRead Apply(UCoopMissionView& View, const TArray<uint8>& Body);
	ECoopRead Retry(UCoopMissionView& View);

private:
	// Hold later W bodies behind a full viewer queue until presentation consumes the preceding edges.
	CoopMissionWire::FParts M_Backlog;
	uint32 M_LastRepair = 0;
	bool bM_Stepping = false;
	static bool Dispatch(const FBerlinEffect& Effect, ICoopMissionServices& Services);
};
