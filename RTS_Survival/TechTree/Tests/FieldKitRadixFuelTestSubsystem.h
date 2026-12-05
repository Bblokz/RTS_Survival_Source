// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FieldKitRadixFuelTestSubsystem.generated.h"

class ATankMaster;
class UBehRadixFuelInjection;
class UNiagaraSystem;
class UTrackPathFollowingComponent;

UENUM()
enum class EFieldKitRadixFuelTestPhase : uint8
{
	WaitingForStart,
	// Hosts are out; nobody may have the ability yet.
	BeforeResearch,
	// The kit is researched; every eligible host must get the card entry, the controls must not.
	WaitingForAbility,
	// Stationary hosts run the ability (look, speed factor, death, drift) while the drivers drive their lanes.
	Running,
	Finished
};

UENUM()
enum class EFieldKitRadixFuelHostRole : uint8
{
	Stationary,
	// Must never get the ability (not a kit vehicle).
	Control,
	// Drives a lane for the real speed and cooldown checks.
	Driver,
	// Killed during the burst or the overheat: nothing may be left behind.
	DiesInBurst,
	DiesInOverheat
};

/** Average horizontal speed over one time window of the drive: ground covered over time, not the reported velocity. */
USTRUCT()
struct FFieldKitRadixFuelSpeedWindow
{
	GENERATED_BODY()

	float Distance = 0.f;
	float Seconds = 0.f;
	int32 SampleCount = 0;

	void Add(const float StepDistance, const float StepSeconds)
	{
		Distance += StepDistance;
		Seconds += StepSeconds;
		++SampleCount;
	}

	float GetAverage() const { return Seconds > 0.f ? Distance / Seconds : 0.f; }
};

/** One vehicle of the Radix Fuel Injection kit test. */
USTRUCT()
struct FFieldKitRadixFuelHostUnderTest
{
	GENERATED_BODY()

	FString Label;
	FString ClassPath;
	EFieldKitRadixFuelHostRole Role = EFieldKitRadixFuelHostRole::Stationary;
	bool bSpawnedAfterResearch = false;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> Tank;

	UPROPERTY()
	TWeakObjectPtr<UNiagaraSystem> OriginalExhaust;

	// Desired forward speed (cm/s) before any use of the ability.
	float BaseDesiredSpeed = 0.f;
	// Where the driver was at the previous speed sample.
	FVector LastSampleLocation = FVector::ZeroVector;
	float LastSampleSeconds = -1.f;
	FVector LaneStart = FVector::ZeroVector;
	FVector LaneEnd = FVector::ZeroVector;
	FFieldKitRadixFuelSpeedWindow BeforeWindow;
	FFieldKitRadixFuelSpeedWindow BurstWindow;
	FFieldKitRadixFuelSpeedWindow OverheatWindow;
	FFieldKitRadixFuelSpeedWindow AfterWindow;
	bool bReachedLaneEnd = false;
};

/** Which timed checks of one ability run (stationary or driving) are done; seconds count from the activation. */
USTRUCT()
struct FFieldKitRadixFuelRunState
{
	GENERATED_BODY()

	float ActivationSeconds = -1.f;
	bool bCheckedBurst = false;
	bool bCheckedOverheat = false;
	bool bCheckedAfter = false;
	bool bCheckedCooldown = false;
	bool bDone = false;
};

/**
 * @brief Map test for the Radix Fuel Injection field kit, started with -FieldKitRadixFuelValidate on RTS_ToCopySmall:
 * spawns every kit vehicle and variant plus controls, researches the kit through the player tech manager and checks the
 * card entry and its slot, the burst and overheat speeds of a driving Pz II F, Puma and Pz III J, the cooldown, the
 * exhaust swap and its restore, that repeated use leaves no speed drift and that a death mid-burst cleans up.
 * Logs RTS_RADIXFUEL_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitRadixFuelTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitRadixFuelTestPhase M_Phase = EFieldKitRadixFuelTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;

	FFieldKitRadixFuelRunState M_StationaryRun;
	FFieldKitRadixFuelRunState M_DrivingRun;
	float M_DrivingStartSeconds = -1.f;
	// Wall-clock start of the wait for the controller's tech map; -benchmark game time runs ahead of the async loads.
	double M_TechMapWaitStartRealSeconds = -1.0;

	UPROPERTY()
	TArray<FFieldKitRadixFuelHostUnderTest> M_Hosts;

	UPROPERTY()
	TSubclassOf<UBehRadixFuelInjection> M_BehaviourClass;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitRadixFuelTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	bool GetIsKitInControllerTechMap() const;
	void TickBeforeResearch();
	void TickWaitingForAbility();
	void TickRunning();

	void InitHostList();
	void PlanDriverLanes();
	bool SpawnHost(FFieldKitRadixFuelHostUnderTest& Host, int32 SlotIndex);
	void ResearchKit();
	void LoadBehaviourClass();
	void CheckAbilityAfterResearch(const FFieldKitRadixFuelHostUnderTest& Host);

	// Stationary hosts: every eligible class fires the ability once, two of them die in it.
	void TickStationaryRun();
	void ActivateAbility(const FFieldKitRadixFuelHostUnderTest& Host);
	void CheckHostInBurst(const FFieldKitRadixFuelHostUnderTest& Host);
	void CheckHostInOverheat(const FFieldKitRadixFuelHostUnderTest& Host);
	void CheckHostAfter(const FFieldKitRadixFuelHostUnderTest& Host);
	void CheckCooldown(const FFieldKitRadixFuelHostUnderTest& Host, float SecondsSinceActivation);
	void KillHostsWithRole(EFieldKitRadixFuelHostRole Role);
	void CheckKilledHostsCleanedUp();
	void CheckRepeatedUseLeavesNoDrift(const FFieldKitRadixFuelHostUnderTest& Host);

	// Drivers: one per movement family drives a long lane, speed sampled before, in and after the ability.
	void StartDrivers();
	void TickDrivingRun();
	void SampleDriverSpeeds(float SecondsSinceActivation);
	void CheckDriverSpeedRatios(const FFieldKitRadixFuelHostUnderTest& Host);

	bool GetIsEligible(const FFieldKitRadixFuelHostUnderTest& Host) const;
	bool GetIsInStationaryRun(const FFieldKitRadixFuelHostUnderTest& Host) const;
	int32 GetAbilitySlot(ATankMaster* Tank) const;
	int32 GetAbilityCooldownRemaining(ATankMaster* Tank) const;
	UTrackPathFollowingComponent* GetPathFollowing(const ATankMaster* Tank) const;
	float GetDesiredSpeed(const ATankMaster* Tank) const;
	UNiagaraSystem* GetExhaustSystem(const ATankMaster* Tank) const;
	UBehRadixFuelInjection* GetActiveBehaviour(const ATankMaster* Tank) const;
	const UBehRadixFuelInjection* GetBehaviourDefaults() const;
	/** @return The burst or overheat look the host's own exhaust swaps to; null when its exhaust has no radixite look. */
	UNiagaraSystem* GetExpectedLook(const FFieldKitRadixFuelHostUnderTest& Host, bool bBurst) const;

	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
	/**
	 * @brief Lane ends must be reachable: steps from the wanted end towards the other end until the navmesh is found.
	 * @param Wanted The lane end on the landscape.
	 * @param Towards The other lane end; the search moves this way.
	 * @param OutOnNavMesh The projected point.
	 * @return False when no navmesh lies on the lane at all.
	 */
	bool ProjectLaneEndToNavMesh(const FVector& Wanted, const FVector& Towards, FVector& OutOnNavMesh) const;
	/** @return The landscape's XY bounds, or an empty box when the map has no landscape. */
	FBox GetLandscapeBounds() const;
	AActor* SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform, uint8 OwningPlayer) const;
	void KeepHostsAlive() const;
};
