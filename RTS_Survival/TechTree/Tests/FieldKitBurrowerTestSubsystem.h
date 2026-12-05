// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FieldKitBurrowerTestSubsystem.generated.h"

class ASquadController;
enum class ESquadSubtype : uint8;

UENUM()
enum class EFieldKitBurrowerTestPhase : uint8
{
	WaitingForStart,
	WaitingForSquads,
	WaitingForTechMap,
	AfterResearch,
	AfterKitSoldierKilled,
	Finished
};

/** One squad of the test with its numbers from before the research. */
USTRUCT()
struct FFieldKitBurrowerSquadUnderTest
{
	GENERATED_BODY()

	FString Label;
	bool bExpectsKitSoldier = false;
	bool bSpawnedAfterResearch = false;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> Squad;

	int32 SoldiersBefore = 0;
	int32 MaxRosterBefore = 0;
};

/**
 * @brief -FieldKitBurrowerValidate on RTS_ToCopySmall: spawns two Scavenger squads and an Elite Scavenger control,
 * researches Tech_FieldKit_BurrowerStG44 through the controller's tech map, then checks that each Scavenger squad got
 * exactly one extra soldier (the Burrower Blueprint, StG 44, the player's), that the reinforcement roster grew by one,
 * that a Scavenger squad trained after the research gets him too, that a second apply adds nobody, that the control
 * is untouched, and that a killed kit soldier counts as missing. Logs RTS_FIELDKIT_BURROWER; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitBurrowerTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitBurrowerTestPhase M_Phase = EFieldKitBurrowerTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;
	int32 M_ScavengerSoldiersBefore = 0;
	bool bM_RequestedLateSquad = false;
	bool bM_ReappliedKit = false;
	double M_TechMapWaitStartRealSeconds = -1.0;

	UPROPERTY()
	TArray<FFieldKitBurrowerSquadUnderTest> M_Squads;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitBurrowerTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	void TickWaitingForSquads();
	void TickWaitingForTechMap();
	void TickAfterResearch();
	void TickAfterKitSoldierKilled();

	void RequestSquad(const FString& Label, ESquadSubtype Subtype, bool bExpectsKitSoldier, bool bSpawnedAfterResearch,
	                  const FVector& Location);
	void ResearchKit();
	void CheckSquadAfterResearch(const FFieldKitBurrowerSquadUnderTest& Entry);
	void KillKitSoldier();
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
};
