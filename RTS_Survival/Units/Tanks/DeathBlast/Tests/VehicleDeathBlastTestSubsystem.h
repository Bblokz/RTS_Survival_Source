// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Units/Tanks/DeathBlast/VehicleDeathBlast.h"
#include "VehicleDeathBlastTestSubsystem.generated.h"

class ASquadController;
class ASquadUnit;
class ATankMaster;

enum class EVehicleDeathBlastTestStep : uint8
{
	StartGame,
	WaitUnits,
	Detonate,
	CheckHits,
	CheckRecovered,
	WaitMover,
	Done
};

/**
 * @brief -VehicleDeathBlastTest (optionally -VehicleDeathBlastTestAt=X,Y): a Kubelwagen and a Maus of player 1 are
 * destroyed next to allied Mosin squads standing at three distances from each hull: close (in both reaches), between
 * the two reaches (only the Maus reaches it) and beyond both. Checks that the Maus reaches further and hits harder,
 * that exactly the squads in reach are damaged and knocked down, that a soldier on his last health dies, that everyone
 * is up again afterwards, and that a squad knocked down mid-move finishes its move. Logs RTS_DEATH_BLAST_TEST lines
 * and quits with RTS_DEATH_BLAST_TEST RESULT PASS|FAIL. Map tests only: compiles to nothing without RTS_WITH_MAP_TESTS.
 */
UCLASS()
class RTS_SURVIVAL_API UVehicleDeathBlastTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

#if RTS_WITH_MAP_TESTS

private:
	struct FBlastVehicle
	{
		FString Label;
		TWeakObjectPtr<ATankMaster> Vehicle;
		FVector Location = FVector::ZeroVector;
		FVehicleDeathBlastParams Params;
		FBox Footprint = FBox(ForceInit);
		FTransform YawFrame;
	};

	struct FBandSquad
	{
		FString Label;
		int32 VehicleIndex = 0;
		uint8 Player = 1;
		// Distance from the hull's edge; negative sides go the other way.
		float DistanceCm = 0.f;
		float Side = 1.f;
		bool bIsMover = false;
		TWeakObjectPtr<ASquadController> Squad;
		TArray<TWeakObjectPtr<ASquadUnit>> Soldiers;
		TArray<float> HealthBefore;
		bool bExpectHit = false;
		bool bWasKnockedDown = false;
		FVector MoveGoal = FVector::ZeroVector;
	};

	EVehicleDeathBlastTestStep M_Step = EVehicleDeathBlastTestStep::StartGame;
	FVector M_Arena = FVector::ZeroVector;
	TArray<FBlastVehicle> M_Vehicles;
	TArray<FBandSquad> M_Squads;
	TWeakObjectPtr<ASquadUnit> M_LastHealthSoldier;
	double M_StartRealSeconds = -1.0;
	float M_StepStartSeconds = 0.f;
	int32 M_Passed = 0;
	int32 M_Failed = 0;

	bool TryStartGame() const;
	void KeepGameRunning() const;
	void SpawnUnits();
	void PlaceSquads();
	void HoldVehicleFire() const;
	void Detonate();
	void CheckHits();
	void CheckRecovered();
	void TickMover();
	void Finish(const FString& Reason);
	void Check(bool bCondition, const FString& Name, const FString& Detail);
	bool TryGetGroundZ(const FVector& Location, float& OutGroundZ) const;
	float GetGameSeconds() const;
	FVector GetSquadCentre(const FBandSquad& Band) const;
	static bool GetIsSquadKnockedDown(const ASquadController& Squad);

#endif
};
