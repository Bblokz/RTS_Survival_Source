#pragma once

#include "../Claims/CoopUnitClaims.h"
#include "../Alarm/CoopBerlinAlarm.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"

class AEnemyWaveSpawner;
class AEnemyAirPatrolBase;
class AEnemyBattalionMuster;
class AEnemyRunwaySortieBase;
class ASovietCargoTrain;
class ASkirmishEnemyController;
class UGlobalAbilitiesManager;
struct FAircraftRunwayTakeOffRoute;

enum class ECoopSource : uint8
{
	Rail, Sortie, Muster, Repeat, Ground, Air, Trained, Post
};

struct FCoopRecipeUnit
{
	FTrainingOption Type;
	int32 CV = 0;
	uint8 Sector = 0;
	FVector Spawn = FVector::ZeroVector;
	TWeakObjectPtr<UStaticMesh> Flatcar;
	TWeakObjectPtr<UClass> OverrideClass;
	// The last train's heavy tank has its own minimap icon.
	bool bBoss = false;
};

/** @brief One attack column ordered against one seat. The presentation layer follows its tickets. */
struct FCoopDeparture
{
	ECoopSource Kind = ECoopSource::Repeat;
	FName Source;
	uint8 Seat = 0;
	TArray<uint64> Tickets;
	uint64 Boss = 0;
};

struct FCoopDispatch
{
	TArray<FCoopRecipeUnit> Units;
	FCoopCapacity Capacity;
};

struct FCoopSourceSpec
{
	FName Id;
	ECoopSource Kind = ECoopSource::Ground;
	int64 Delay = 0;
	int64 Interval = 0;
	float Variance = 0.f;
	int32 Count = 1;
	int32 Gather = 0;
	int64 TankGap = 0;
	bool bEscort = false;
	bool bAddsSupply = false;
	TWeakObjectPtr<AEnemyWaveSpawner> Ground;
	TWeakObjectPtr<AActor> Factory;
	FAttackWaveRequest Movement;
};

struct FCoopRailRoute
{
	TWeakObjectPtr<UClass> TrainClass;
	TArray<FVector> Path;
	FVector Stop = FVector::ZeroVector;
	int64 Unload = 0;
	int64 Depart = 0;
};

struct FCoopRailProgress
{
	uint32 Occurrence = 0;
	int32 Pending = 0;
	int32 Transit = 0;
	int32 Unloaded = 0;
	int32 Alive = 0;
	int32 Defeated = 0;
	int32 Waves = 0;
	bool bDeparted = false;
	bool bExited = true;
	bool operator==(const FCoopRailProgress&) const = default;
};

struct FCoopEnemyBindings
{
	FTransform Home;
	TArray<TWeakObjectPtr<AActor>> Fields;
	FBox Bounds = FBox(ForceInit);
	TArray<FVector> Starts;
	TArray<TWeakObjectPtr<AActor>> Buildings;
	TArray<FCoopSourceSpec> Sources;
	FCoopRailRoute Rail;
	TWeakObjectPtr<AEnemyAirPatrolBase> Pads;
	TWeakObjectPtr<AEnemyRunwaySortieBase> Runway;
	TWeakObjectPtr<AEnemyBattalionMuster> Muster;
	TWeakObjectPtr<UClass> ControllerClass;
	FEnemyFallbackSettings Fallback;
	FCoopBerlinAlarm Alarm;
	// P3 supplies already scaled lists. At muster the prefix is the surviving rolled tanks.
	TFunction<FCoopDispatch(FName,ERTSGameDifficulty,uint32,uint32,int32,const TArray<FTrainingOption>&)> Resolve;
	TFunction<FTrainingOption(FName,uint32,int32,int32)> RollTank;
	TFunction<int32(const FTrainingOption&)> Value;
	TFunction<TOptional<uint64>(uint8,UGlobalAbility*)> AcceptedSequence;
	TFunction<uint8()> AliveMask;
	TFunction<FVector(uint8)> HQ;
	TFunction<TArray<FVector>(FName,FVector,uint8)> Route;
	TFunction<uint8()> LessThreatened;
	TFunction<bool(AActor&)> AtForecourt;

	TFunction<void(ECoopEnemyPhase,FCoopDiscoveryFact)> Phase;
	TFunction<void(FCoopDiscoveryFact)> AlarmRaised;
	TFunction<void(TArray<TWeakObjectPtr<AActor>>)> RunnerSet;
	TFunction<void(FCoopRailProgress)> RailProgress;
	TFunction<void(FName,uint32)> SourceEnded;
	TFunction<int64()> RunwayFree;
	TFunction<void(AActor&,const FAircraftRunwayTakeOffRoute&,int64)> RequestFilm;
	TFunction<void(FName,FString)> Fault;

	TFunction<int32(FName)> StrikeCV;
};

struct FCoopScriptJob
{
	FCoopSourceSpec Spec;
	uint32 Occurrence = 0;
	int32 Wave = 1;
	int32 Rolls = 0;
	TArray<uint64> Batch;
	int64 Due = 0;
	int64 NextTank = 0;
	int64 ArrivalDeadline = -1;
	int64 LastRelease = -1;
	// Battalions only: when the last one attacked, and whether the next may gather.
	int64 PriorRelease = -1;
	bool bRebuilding = false;
	int64 Retry = 0;
	FCoopCapacity Capacity;
	TArray<uint64> Pending;
	TArray<uint64> Reserved;
	TArray<uint64> Flying;
	TArray<uint64> Gathering;

	TSet<uint64> Spawning;
	int32 LastLimit = -1;
	FCoopLoad LastLoad;
	uint8 LastMask = 0;
	bool bStopped = false;
	bool bResolved = false;
	bool bFinished = false;
	bool bInTransit = false;
	bool bAllPadsLaunched = false;

	// AirFinished owns the current reservations until the last aircraft ends, even after unloading.
	bool WaitingForAirCompletion() const
	{
		return Spec.Kind == ECoopSource::Air && bAllPadsLaunched && Batch.IsEmpty();
	}
};

namespace CoopSchedule
{
	bool Before(const TSharedPtr<FCoopScriptJob>& Left, const TSharedPtr<FCoopScriptJob>& Right);
}

struct FCoopTrainRun
{
	TWeakObjectPtr<ASovietCargoTrain> Train;
	FName Source;
	TArray<uint64> Cargo;
	int64 UnloadAt = -1;
	int64 DepartAt = -1;

	FCoopRailProgress Facts;
	FCoopRailProgress Published;
};
