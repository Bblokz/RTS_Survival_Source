// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/TrainUnit/TrainUnit.h"
#include "ShieldRailRoundhouseYard.h"
#include "ShieldRailTrainPilot.h"
#include "ShieldRailTrainRightOfWay.h"

#include "ShieldRailTrain.generated.h"

class ACPPTurretsMaster;
class AShieldRailBase;
class UChildActorComponent;
class UNiagaraComponent;
class UShieldRailLauncherMount;
class UShieldRailRoundhouseComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** @brief A wagon of the train with its parts. */
USTRUCT()
struct FShieldRailTrainWagon
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Hull;

	// The front one first.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Bogies;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UChildActorComponent>> Mounts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UShieldRailLauncherMount>> LauncherMounts;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Smoke;

	EShieldRailWagonKind Kind = EShieldRailWagonKind::Motor;
	bool bIsBurnt = false;
	// Its guns take part; only while it is coupled.
	bool bIsArmed = false;
};

/**
 * @brief The armoured train of a rail base: one unit with one health bar and up to four wagons with the turrets of tanks that
 * are in the game. It drives along the rail network instead of a road spline. It exists only outside the stalls of its
 * roundhouse; UShieldRailRoundhouseComponent puts it together and away.
 */
UCLASS()
class RTS_SURVIVAL_API AShieldRailTrain : public ATrainUnit
{
	GENERATED_BODY()

public:
	AShieldRailTrain(const FObjectInitializer& ObjectInitializer);

	/** @return The train of a player, also while it is being coupled; null without one. */
	static AShieldRailTrain* FindForPlayer(const UWorld* World, int32 Player);
	/**
	 * @brief Makes a train with its wagons still loose.
	 * @param World The match.
	 * @param Player Its owner.
	 * @param Place Of the unit until the first wagon is placed.
	 * @param Kinds From the motor wagon on.
	 * @param Health Of the whole train, from 0 to 1; wagons at the back can be burnt out already.
	 */
	static AShieldRailTrain* SpawnTrain(
		UWorld& World, int32 Player, const FTransform& Place, const TArray<EShieldRailWagonKind>& Kinds, double Health);

	FShieldRailTrainMotion& GetMotion() { return M_Motion; }
	const FShieldRailTrainMotion& GetMotion() const { return M_Motion; }
	const FShieldRailTrainPilot& GetPilot() const { return M_Pilot; }
	const TArray<FShieldRailTrainWagon>& GetWagons() const { return M_Wagons; }
	int32 GetBurntCount() const;
	double GetHealthShare() const;

	/** The roundhouse it goes home to; null when that is gone. */
	void SetRoundhouse(UShieldRailRoundhouseComponent* Roundhouse);
	/** It stays on patrol, and a new roundhouse takes it over. */
	void OnRoundhouseLost();
	/** While it is put together or away, the roundhouse moves it. */
	void SetIsShunting(bool bIsShunting);
	bool GetIsShunting() const { return bM_IsShunting; }
	/** Places a wagon that is not coupled. */
	void PlaceLooseWagon(int32 Index, const FShieldRailWagonSeat& Seat);
	/** Places the coupled wagons where the motion has them, and switches their guns on. */
	void PlaceCoupledWagons();
	/** The wagons behind these are lost. */
	void KeepWagons(int32 Count);

	/** Sends it round the loop. @return Why it cannot go round; it drives up and down then. */
	EShieldRailTrainFault StartPatrol();
	/** Calls it home. @return Why it cannot come. */
	EShieldRailTrainFault GoHome();
	/** How far it may come, for a car that is still in its way. Set by the traffic. */
	void SetRoomAhead(const double Room) { M_RoomAhead = Room; }
	double GetRoomAhead() const { return M_RoomAhead; }
	/** @return What the cars on the track see of it. */
	FShieldRailTrainPresence MakePresence() const;
	/** @return Whether it drives now or will as soon as nothing is in its way. */
	bool GetWantsToDrive() const;
	/** Goes home, because it keeps a car from its goal for too long. */
	void LeaveTrackForOthers();

	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;
	virtual void TerminateMoveCommand() override;
	virtual void ExecutePatrolCommand(const FVector PatrolToLocation) override;
	virtual void TerminatePatrolCommand() override;
	virtual void ExecuteStopCommand() override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TArray<FShieldRailTrainWagon> M_Wagons;

	TWeakObjectPtr<UShieldRailRoundhouseComponent> M_Roundhouse;
	// The track of a roundhouse that is gone can still be under the train.
	TArray<FShieldRailTrainHome> M_LastHomes;
	FShieldRailTrainMotion M_Motion;
	FShieldRailTrainPilot M_Pilot;
	double M_RoomAhead = TNumericLimits<double>::Max();
	double M_WreckSeconds = 0.0;
	// How long something in its way has kept it standing.
	double M_HeldSeconds = 0.0;
	// It turned back although it was on its way home; then it tries again.
	double M_SecondsUntilHome = 0.0;
	EShieldRailTrainFault M_ShownFault = EShieldRailTrainFault::None;
	// Of the track when the patrol was checked last.
	int32 M_PatrolRevision = INDEX_NONE;
	bool bM_IsShunting = false;
	// A move command waits for its end.
	bool bM_HasMoveOrder = false;
	// As soon as it is coupled.
	bool bM_WantsPatrol = false;
	bool bM_HasFledHome = false;
	// It is a wreck, which blocks the track until it is gone.
	bool bM_IsDying = false;

	void SetUpWagons(const TArray<EShieldRailWagonKind>& Kinds, double Health);
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, bool bIsHull);
	void AddTurrets(FShieldRailTrainWagon& Wagon);
	void RemoveTurrets(FShieldRailTrainWagon& Wagon);
	void SetIsArmed(FShieldRailTrainWagon& Wagon, bool bIsArmed);
	void PlaceWagon(const FShieldRailTrainWagon& Wagon, const FShieldRailWagonSeat& Seat) const;
	void BurnWagon(FShieldRailTrainWagon& Wagon);
	void DestroyWagon(FShieldRailTrainWagon& Wagon);

	void Drive(double Seconds);
	void CheckHealth();
	void OnOrderDone();
	/** Tells the player why the train stands, once for each reason. */
	void ShowNewFault();
	/** @return Why it stands or does not go round. */
	EShieldRailTrainFault FindFault();
	/** What stands in its way may not keep it there for ever. */
	void CheckIsHeld(double Seconds);
	void SinkWreck(double Seconds);
	AShieldRailBase* FindBase() const;
	/** @return Whether there is a base with an HQ; without one the train stands. */
	bool GetCanDrive() const;
	int32 GetPlayer() const;
	const TArray<FShieldRailTrainHome>& GetHomes();
};
