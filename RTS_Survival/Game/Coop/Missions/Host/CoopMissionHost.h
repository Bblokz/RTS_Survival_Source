#pragma once

#include "CoopMissionContracts.h"

/** @brief Keep on the host match context through suspension. Dispatch copied effects only after Step returns. */
class FCoopMissionHost
{
public:
	bool Start(uint64 Generation, const FBerlinRules& Rules);
	/**
	 * @brief Resolve simultaneous outcomes before issuing any world callbacks.
	 * @param Frame Immutable host observations for this generation.
	 * @param Effects Ordered commands to P2, P4, stage instances and match services.
	 * @param Out Complete W bodies for local and remote readers.
	 * @return False on a rejected step or content error. Discard its outputs.
	 */
	bool Step(const FBerlinMissionFrame& Frame, TArray<FBerlinEffect>& Effects, CoopMissionWire::FParts& Out);
	const FCoopMissionJournal& Journal() const;
	ECoopResult Result() const;
	ECoopStageState State(EBerlinStage Id) const;

private:
	enum class EJob : uint8
	{
		Patrol, Finish, Intel, Drop, Medic, Relief, Rail, RailRepeat
	};

	struct FJob
	{
		EBerlinStage Stage;
		EJob Kind;
		uint32 Due;
		bool bContinue;
	};

	struct FStage
	{
		ECoopStageState State = ECoopStageState::Dormant;
		uint32 Owner = 0;
		uint32 Progress = 0;
		uint32 Target = 0;
		// Situation the plates put into words, see CoopDetail.
		uint32 Detail = 0;
		bool bHidden = false;
	};

	uint64 M_Generation = 0;
	uint32 M_Now = 0;
	uint32 M_Tick = 0;
	FBerlinRules M_Rules;
	FStage M_Stages[FBerlinRules::StageCount + 1];
	TArray<FJob> M_Jobs;
	TArray<FBerlinEffect> M_Effects;
	FCoopMissionJournal M_Journal;
	ECoopResult M_Result = ECoopResult::Running;
	ECoopResult M_Request = ECoopResult::Running;
	ECoopHome M_Homes[CoopBerlin::Seats] = {};
	uint32 M_Relief[CoopBerlin::Seats] = {};
	uint32 M_Grants = 0;
	uint32 M_Discovered = 0;
	uint32 M_Film = 0;
	uint32 M_FilmKey = 0;
	uint32 M_LastFilm = 0;
	uint32 M_Supply = 0;
	uint32 M_Phase = 0;
	uint32 M_Alarm = 0;
	uint32 M_AlarmMs = 0;
	uint32 M_Factories = 0;
	uint32 M_Forge = 0;
	uint32 M_Salvage = 0;
	TArray<FBerlinRunner> M_Runners;
	uint32 M_Ended = 0;
	uint32 M_Sent = 0;
	uint32 M_NextRail = 0;
	uint32 M_Cleared = 0;
	uint32 M_Active = 0;
	TArray<FBerlinRailProgress> M_Trains;
	bool bM_OpeningDone = false;
	bool bM_ResponseDone = false;
	bool bM_Engaged = false;
	bool bM_Started = false;
	bool bM_Transferring = false;
	bool bM_Secured = false;
	bool bM_Error = false;

	void Emit(EBerlinStage Stage, EBerlinAction Action, uint32 Occurrence = 1, uint32 Owner = 0);
	void Cue(EBerlinCue CueId);
	void Grant(EBerlinStage Stage, EBerlinGrant GrantId);
	void Schedule(EBerlinStage Stage, EJob Kind, uint32 Delay, bool bContinue = false);
	void Drain();
	void StartPatrols();
	void Execute(const FJob& Job);
	void Timer(EBerlinStage Stage, uint32 Duration, uint32 Elapsed = 0, bool bHeld = false);
	void Activate(EBerlinStage Stage, uint32 Owner = 0);
	void Finish(EBerlinStage Stage, bool bFailed = false);
	void Observe(const FBerlinMissionFrame& Frame);
	void Films(const FBerlinMissionFrame& Frame);
	void Story(const FBerlinMissionFrame& Frame);
	void Discovery(const FBerlinMissionFrame& Frame);
	void Bonus(EBerlinStage Stage);
	void Alarm(const FBerlinMissionFrame& Frame);
	void UpdateRunnerMarkers(const TArray<FBerlinRunner>& Runners);
	void Runners(const FBerlinMissionFrame& Frame);
	void Relay(const FBerlinMissionFrame& Frame, uint32 Delta);
	void UpdateTrain(const FBerlinRailProgress& Train);
	void Trains(const FBerlinMissionFrame& Frame);
	uint32 RailDetail() const;
	void SendTrain();
	void RepeatTrain();
	void End(ECoopResult Reason);
	void Presentation(const FBerlinMissionFrame& Frame);
	void Publish();
};
