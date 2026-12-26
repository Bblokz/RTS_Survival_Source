// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Tanks/FrontParts/FrontPartMotion.h"

#include "MineRollerComponent.generated.h"

class AFieldConstruction;
class AFieldMine;
class ATankMaster;

/** @brief Size and place of one roller in vehicle space: real centimetres, arms at rest, +Y is right. */
USTRUCT(BlueprintType)
struct FMineRollerShape
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FVector AxleLocation = FVector(343.0, 8.0, 45.0);

	// Over the cleats: also sets how fast the drum turns.
	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "1", Units = "Centimeters"))
	float DrumRadius = 44.6f;

	// All rollers together must reach the outside of the tracks, or the tracks find mines the rollers missed.
	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "1", Units = "Centimeters"))
	float HalfWidth = 120.f;

	// How far the search reaches ahead of the drum; must exceed top speed times M_SweepIntervalSeconds.
	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "0", Units = "Centimeters"))
	float SweepLead = 80.f;
};

/** @brief Tags of the moving parts of one roller and the limits of its arms. */
USTRUCT(BlueprintType)
struct FMineRollerParts
{
	GENERATED_BODY()

	// Pivot on the hinge of the arms; the drum is attached to it. None: these arms do not move.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FName ArmsTag = TEXT("RollerArms");

	// Pivot on the axle. None: nothing turns, for a plough that only clears.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FName DrumTag = TEXT("RollerDrum");

	// Optional, None without: one mesh with both cylinders, pivot on their foot at the hull, running along +X.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FName RamBarrelTag = TEXT("RollerRamBarrel");

	// Optional, None without: one mesh with both rods, attached to the arms, pivot on their eye, running along -X.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FName RamRodTag = TEXT("RollerRamRod");

	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "0", Units = "Degrees"))
	float MaxRaise = 12.f;

	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "0", Units = "Degrees"))
	float MaxDroop = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "1"))
	float DegreesPerSecond = 20.f;
};

/** @brief One roller: its own arms, drum and ground height. */
USTRUCT(BlueprintType)
struct FMineRollerSet
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FMineRollerShape Shape;

	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FMineRollerParts Parts;
};

/** @brief A part hung between two moving points, such as the chain between two rollers. */
USTRUCT(BlueprintType)
struct FMineRollerChain
{
	GENERATED_BODY()

	// Mesh attached to one roller's arms, pivot on its eye, running along +X to the other eye. None: no chain.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FName ChainTag = NAME_None;

	// Empty scene component on the other roller's arms, at the other eye.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FName FarEndTag = NAME_None;
};

/** @brief What one roller found and did while the game runs. */
USTRUCT()
struct FMineRollerState
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Arms;

	UPROPERTY()
	TObjectPtr<USceneComponent> Drum;

	// Null on a roller without rams.
	UPROPERTY()
	TObjectPtr<USceneComponent> RamBarrel;

	// Null on a roller without rams.
	UPROPERTY()
	TObjectPtr<USceneComponent> RamRod;

	FQuat ArmsRestRotation = FQuat::Identity;
	FQuat DrumRestRotation = FQuat::Identity;
	// From the hinge to the axle at rest, vehicle space: X forward, Y up.
	FVector2D HingeToAxle = FVector2D(1.0, 0.0);
	FVector PreviousAxleLocation = FVector::ZeroVector;
	float DrumDegrees = 0.f;
	float ArmDegrees = 0.f;
	float WantedArmDegrees = 0.f;
};

/**
 * @brief Mine rollers in front of a tank: add it to the tank Blueprint, give every roller an entry and tag its arms and
 * drum. Each drum turns with its own piece of ground and each pair of arms follows the ground by itself. On the server
 * it sets off hostile mines and flattens wire under the rollers before the hull gets there.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UMineRollerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMineRollerComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/** @return Mines set off so far; tests read it. */
	int32 GetClearedMineCount() const { return M_ClearedMineCount; }

	/** @return False while the arms are raised for reversing or turning on the spot. */
	bool GetIsOnGround() const { return not bM_IsRaised; }

	/**
	 * @brief The boxes in which rollers find mines.
	 * @param Rollers Rollers of one vehicle.
	 * @param bClearsBetween True: one box round all of them, so the gap between two rollers counts too.
	 * @return Boxes in vehicle space, real centimetres.
	 */
	static TArray<FBox> BuildSweepBoxes(const TArray<FMineRollerSet>& Rollers, bool bClearsBetween);

	/**
	 * @brief Lets another part of the vehicle, such as a plough that folds up, stop the clearing.
	 * @param bIsAllowed False: mines and wire are left alone until it is allowed again.
	 */
	void SetIsClearingAllowed(const bool bIsAllowed) { bM_IsClearingAllowed = bIsAllowed; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// One entry per roller. A new component has one, with the values of the Sd.Kfz. 250.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	TArray<FMineRollerSet> M_Rollers;

	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	FMineRollerChain M_Chain;

	// True: one search over the whole width, so mines between two rollers go off as well.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	bool bM_ClearsBetweenRollers = true;

	// False for a roller that is only pushed and has nothing to lift it: it keeps rolling and clearing in reverse.
	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	bool bM_RaisesItself = true;

	// TUNABLE: health lost per mine; 0 as the pick says "without harm".
	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "0"))
	float M_DamagePerMine = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Roller")
	bool bM_BreaksHedgehogs = false;

	UPROPERTY(EditDefaultsOnly, Category = "Roller", meta = (ClampMin = "0.02", Units = "Seconds"))
	float M_SweepIntervalSeconds = 0.1f;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Tank;

	// Same order as M_Rollers.
	UPROPERTY()
	TArray<FMineRollerState> M_States;

	// Null without a chain.
	UPROPERTY()
	TObjectPtr<USceneComponent> M_ChainMesh;

	// Null without a chain.
	UPROPERTY()
	TObjectPtr<USceneComponent> M_ChainFarEnd;

	// Vehicle space, real centimetres.
	TArray<FBox> M_SweepBoxes;
	FTimerHandle M_SweepTimer;
	FFrontPartTravel M_Travel;
	FVector M_ChainRestScale = FVector::OneVector;
	double M_ChainRestLength = 1.0;
	float M_SecondsToNextGroundTrace = 0.f;
	int32 M_ClearedMineCount = 0;
	bool bM_IsRaised = false;
	bool bM_IsClearingAllowed = true;

	bool GetIsValidTank() const;

	void BeginPlay_FindParts();
	void BeginPlay_FindChain(FString& InOutMissing);
	void BeginPlay_StartSweep();

	void TurnDrum(const FMineRollerShape& Shape, FMineRollerState& State, const FTransform& VehicleSpace) const;
	void UpdateArms(const FMineRollerSet& Roller, FMineRollerState& State, bool bTraceGround, float DeltaTime) const;
	void AimChain() const;
	float GetGroundArmDegrees(const FMineRollerSet& Roller, const FMineRollerState& State) const;

	void SweepUnderRollers();
	void FindFieldPieces(TSet<TWeakObjectPtr<AFieldConstruction>>& OutPieces) const;
	void ClearMine(AFieldMine& Mine, uint8 HostileMask);
	void ClearObstacle(AFieldConstruction& Obstacle) const;
};
