// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "ShieldRailRoundhouseYard.h"
#include "ShieldRailShunter.h"
#include "ShieldRailTrainPilot.h"

#include "ShieldRailRoundhouseComponent.generated.h"

class AShieldRailBase;
class AShieldRailTrain;
class UStaticMesh;
class UStaticMeshComponent;
enum class ERTSResourceType : uint8;

/**
 * @brief Makes a building of a rail base the roundhouse of its armoured train: builds wagons in four stalls, puts the train
 * together over a turntable, takes it apart again and repairs it. The base adds it when the building is placed; it starts to
 * work when the building stands.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailRoundhouseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailRoundhouseComponent();

	static UShieldRailRoundhouseComponent* FindOrAdd(AActor& Building, AShieldRailBase& Base, int32 RegionId);
	/** @return The roundhouse of a player, also while it is being built; null without one. */
	static UShieldRailRoundhouseComponent* FindForPlayer(const UWorld* World, int32 Player);

	const FShieldRailRoundhouseYard& GetYard() const { return M_Yard; }
	const FShieldRailShunter& GetShunter() const { return M_Shunter; }
	AShieldRailTrain* GetTrain() const { return M_Train.Get(); }
	/** @return Whether the building is finished and not destroyed. */
	bool GetIsStanding() const;
	/** @return The ways in over track that is laid. */
	const TArray<FShieldRailTrainHome>& GetHomes() const;
	bool GetIsOnPlate(const FVector& Location) const;

	/** @return Why a wagon cannot be built now; empty when it can. */
	FText CheckWagon(EShieldRailWagonKind Kind) const;
	/** @return What a wagon costs here; one that burnt out is cheaper. */
	TMap<ERTSResourceType, int32> GetWagonCosts(EShieldRailWagonKind Kind) const;
	/** Starts a wagon that is paid for. */
	bool AddWagon(EShieldRailWagonKind Kind);

	/** Sends the train out on patrol with the wagons that are ready. @return Why it cannot leave. */
	EShieldRailTrainFault SendOut();
	/** Sends the train out, or calls it home when it is out; when it is on its way home, out again. */
	EShieldRailTrainFault ToggleTrain();

	/** The last wagon of the train stands on the turntable. */
	void OnTrainArrived(int32 ExitIndex);
	void OnTrainLost();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TWeakObjectPtr<AShieldRailBase> M_Base;
	TWeakObjectPtr<AShieldRailTrain> M_Train;
	FShieldRailRoundhouseYard M_Yard;
	FShieldRailShunter M_Shunter;
	// Of the wagons of the train that is out, from the motor wagon on.
	TArray<int32> M_TrainStalls;
	mutable TArray<FShieldRailTrainHome> M_Homes;
	mutable int32 M_HomesRevision = INDEX_NONE;
	int32 M_RegionId = INDEX_NONE;
	double M_RepairSeconds = 0.0;
	double M_ShownTableYaw = TNumericLimits<double>::Max();
	double M_ShownDoors[ShieldRailRoundhouseKit::StallCount] = {-1.0, -1.0, -1.0, -1.0};
	bool bM_IsOpen = false;
	bool bM_IsLost = false;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Table;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> M_Rim;

	// Those of the first stall first, each door from the ground up.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> M_DoorPanels;

	void Open();
	/** Takes over a train whose own roundhouse is gone. */
	void AdoptTrain();
	void OnBuildingLost();
	void RemoveParts();
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh);

	void Shunt(double Seconds);
	void OnShuntingDone();
	void PlaceParts();
	void PlaceLooseWagons() const;
	void Repair(double Seconds);
	bool TryPayForRepair(int32 Metal) const;
	void ShowBuildProgress(int32 Stall, EShieldRailWagonKind Kind, float Seconds) const;

	/** @return The yaw of an exit relative to the building. */
	double GetExitYaw(const FShieldRailTrainHome& Home) const;
	/** @return The height of the rails over the building's origin. */
	double GetRailHeight() const;
	void UpdateHomes(const AShieldRailBase& Base) const;
	int32 GetPlayer() const;
};
