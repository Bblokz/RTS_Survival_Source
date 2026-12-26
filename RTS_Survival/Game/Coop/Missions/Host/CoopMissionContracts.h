#pragma once

#include "../Journal/CoopMissionJournal.h"

enum class EBerlinStage : uint8
{
	None, Arrival, KeepHQ, Patrols, StayUndetected, StopRunners, ReachLeitturm, HoldRelay,
	ResponseForce, Counterattack, RailYard, RaidReichstag, ForgeStation, CellarPeople,
	DemeterPod, Ju52Crash, FieldHospital, Count
};

enum class EBerlinAction : uint8
{
	Activate, Complete, Fail, Deploy, RequestFilm, ArmWatch, StartSource, StopSource, RoofGuns,
	NeutralFlag, RaiseFlag, StartRail, Grant, RevealPatrols, Lore, StopMatch
};

enum class EBerlinCue : uint8
{
	Flee = 1, Stopped, Approach, Transfer, Secured, Siren, Alarm, RelayAlarm, SabotageDelay,
	TrainRelief, Sabotaged, Raided, CrewCalm, CrewEngaged, CrewLost, Sighted, Intel,
	ForgeDrop, Cellar, Demeter, Crash, Hospital, PingCellar, PingCrash, PingHospital, Supply
};

enum class EBerlinGrant : uint8
{
	Cellar = 1, Crash, HospitalFirst, HospitalSecond, Forge, Train
};

struct FBerlinEffect
{
	EBerlinStage Stage;
	EBerlinAction Action;
	uint32 Stamp;
	uint32 Occurrence = 1;
	uint32 Owner = 0;
};

struct FBerlinRailProgress
{
	uint32 Occurrence = 0;
	uint32 Pending = 0;
	uint32 Transit = 0;
	uint32 Unloaded = 0;
	uint32 Alive = 0;
	uint32 Defeated = 0;
	bool bDeparted = false;
	bool bExited = false;
	bool bClosed = false;

	bool Cleared() const;
};

struct FBerlinRunner
{
	uint64 Address = 0;
	uint32 Incarnation = 0;
	bool operator==(const FBerlinRunner& Other) const = default;
};

struct FBerlinRules
{
	static constexpr uint32 StageCount = uint32(EBerlinStage::Count) - 1;
	uint32 PatrolDelay = 3000;
	uint32 RelayDuration = 150000;
	uint32 FinishDelay = 4000;
	uint32 BaseHold = 8000;
	uint32 Sabotage = 90000;
	uint32 Prep = 0;
	uint32 RailGap = 0;
	uint32 Waves = 0;
	// Once the counterattack is over: a wave like the last one this often until the railway is sabotaged. 0 = none.
	uint32 RailRepeat = 720000;
	uint32 ReliefDelay = 1500;
	uint32 IntelDelay = 1000;
	uint32 DropDelay = 8000;
	uint32 SecondSquad = 4000;
	uint32 Factories = 0;
	uint32 Guns = 0;
	uint32 Hidden = 0;
	// Indexed by stable ID, slot zero unused.
	uint32 Completion[StageCount + 1] = {};
	bool bRailVictory = false;

	bool Valid() const;
};

/** @brief Supply copied facts at the end of one released simulation step. No actor lookups on a replica. */
struct FBerlinMissionFrame
{
	uint64 Generation = 0;
	uint32 Tick = 0;
	uint32 Now = 0;
	ECoopHome HostHQ = ECoopHome::Pending;
	ECoopHome GuestHQ = ECoopHome::Pending;
	bool bOpeningReady = false;
	// Membership masks use bit zero for host and bit one for guest. Ignore third parties.
	uint8 Near[FBerlinRules::StageCount + 1] = {};
	uint8 Infantry = 0;
	bool bEnemyInfantry = false;
	bool bEngaged = false;
	bool bFled = false;
	uint8 Alarm = 0;
	uint8 Phase = 0;
	uint32 PatrolsAlive = 0;
	uint8 SourcesEnded = 0;
	uint8 Salvaged = 0;
	uint8 ForgeLost = 0;
	uint32 FactoriesLost = 0;
	TArray<FBerlinRunner> RunnerSet;
	uint32 FleeingCount = 0;
	TArray<FBerlinRailProgress> RailProgress;
	// Stage-owned auxiliary plates, authored public markers, ambience and typed removals.
	TArray<FCoopRow> Presentation;
	TOptional<FCoopRow> FilmChanged;
	uint32 Finished = 0;
	// Unique team capture edges from P4.
	uint32 SupplyCapture = 0;
};

namespace CoopBerlin
{
	constexpr uint32 Opening = 1;
	constexpr uint32 Reichstag = 2;
	constexpr uint32 PatrolCount = 3;
	constexpr uint32 Seats = 2;
	constexpr uint32 MaxRunners = 128;
	constexpr uint32 MaxWaves = 64;
	constexpr uint32 MaxStamp = CoopMissionWire::MaxTime / 2;

	constexpr uint32 Bit(const EBerlinStage Stage)
	{
		return 1u << (uint32(Stage) - 1);
	}
}

/** @brief Stage rows publish one of these as Description, so both HUDs can word the same live situation. */
namespace CoopDetail
{
	enum EPatrols : uint32
	{
		PatrolsUnseen, PatrolsRemain, PatrolsGone
	};
	enum ERelay : uint32
	{
		RelayWaiting, RelayRunning, RelayContested, RelayEmpty
	};
	// The response force after the alarm film; the rail yard sabotage holds its trains back.
	enum EResponse : uint32
	{
		ResponseUnseen, ResponseComing, ResponseDelayed
	};
	// Counterattack publishes the trains sent, and from here on the survivors once the last train has unloaded.
	constexpr uint32 RailSurvivors = CoopBerlin::MaxWaves + 1;
}
