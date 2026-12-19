#pragma once

#include "RTS_Survival/Game/Coop/Missions/Host/CoopMissionHost.h"
#include "RTS_Survival/Game/Coop/Missions/View/CoopMissionView.h"

enum class ECoopMissionCase : uint8
{
	Stages, HostFirst, GuestFirst, Relay, Tie, Optional, Restore
};

struct FCoopDriveActions
{
	uint32 OrderSeat = 0;
	bool bFreeze = false;
};

/** @brief Feed synthetic seat, film and rail inputs only in tagged development matches. */
class FCoopMissionDrive
{
public:
	bool Begin(ECoopMissionCase Scenario, uint64 Generation);
	/**
	 * @brief Use real released stamps so pause and transport timing remain observable.
	 * @param Tick Host step.
	 * @param Now Simulation milliseconds since release.
	 * @param Actions Requests to the S4 and S7 fixtures.
	 * @param Out Bodies for both W readers.
	 * @return False on a rejected host step.
	 */
	bool Step(uint32 Tick, uint32 Now, FCoopDriveActions& Actions, CoopMissionWire::FParts& Out);
	const FCoopMissionHost& Host() const;
	uint32 Grants() const;

private:
	ECoopMissionCase M_Scenario = ECoopMissionCase::Stages;
	FCoopMissionHost M_Host;
	uint64 M_Generation = 0;
	uint32 M_Grants = 0;
	bool bM_Ordered = false;
	bool bM_Froze = false;
	bool bM_Reichstag = false;
	bool bM_Opening = false;
	void Stages(FBerlinMissionFrame& Frame);
	void Ending(FBerlinMissionFrame& Frame, FCoopDriveActions& Actions);
	void Restore(FBerlinMissionFrame& Frame, FCoopDriveActions& Actions);
};

/** @brief Record applied edges at transaction commit and settled samples on the viewer clock. */
class FCoopMissionProbe
{
public:
	void Begin(const FString& Run, const FString& Case, bool bHost);
	void Log(const FString& Check, uint32 Id, uint32 Value);
	void Clock(uint32 Tick, uint32 Now, uint32 Generation, uint32 Round);
	void Observe(const FCoopMissionPicture& Picture);
	bool InjectGap(uint32 Now);

private:
	FString M_Prefix;
	uint32 M_Generation = 1;
	uint32 M_Round = 1;
	uint32 M_Tick = 0;
	uint32 M_Now = 0;
	uint32 M_Sequence = 0;
	uint32 M_Digests = 0;
	uint32 M_Timers = 0;
	uint32 M_History[FBerlinRules::StageCount + 1] = {};
	bool bM_Stages = false;
	TSet<uint32> M_Grants;
	bool bM_Result = false;
	bool bM_Injected = false;
};
