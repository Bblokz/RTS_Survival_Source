// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "EnemyAceTestSetupSubsystem.generated.h"

class AEnemyAceEncounter;
class ATankMaster;

/** Places picked on the current map for one try of the encounter, all reachable for vehicles. */
struct FEnemyAceTestLayout
{
	FVector PlayerLocation = FVector::ZeroVector;
	FVector AceLocation = FVector::ZeroVector;
	FVector ExitLocation = FVector::ZeroVector;
};

/**
 * @brief Tries the enemy ace on any map with an enemy controller: the console command RTS.EnemyAce.StartTest [metres]
 * puts player tanks at the camera, the Widow with two T-34/85 ahead of them and her exit that many metres behind her.
 * Using the command again clears the last try first. Only exists in builds with RTS_WITH_MAP_TESTS.
 */
UCLASS()
class UEnemyAceTestSetupSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	/**
	 * @brief Clears the last try and starts a new one at the camera.
	 * @param RunDistance How far her exit is behind her, in cm.
	 * @param bSpawnPlayerTanks Off: only the ace and her escort.
	 * @return The encounter, or null when the map has no room for it near the camera.
	 */
	AEnemyAceEncounter* StartTry(const float RunDistance, const bool bSpawnPlayerTanks);

	void ClearLastTry();

	/** @brief Spawns a tank for the player on the ground; null when its class cannot be loaded. */
	ATankMaster* SpawnPlayerTank(const TCHAR* ClassPath, const FVector& Location, const float Yaw);

	const FEnemyAceTestLayout& GetLayout() const { return M_Layout; }
	AEnemyAceEncounter* GetEncounter() const { return M_Encounter.Get(); }
	const TArray<TWeakObjectPtr<ATankMaster>>& GetPlayerTanks() const { return M_PlayerTanks; }

private:
	UPROPERTY()
	TWeakObjectPtr<AEnemyAceEncounter> M_Encounter = nullptr;

	UPROPERTY()
	TArray<TWeakObjectPtr<ATankMaster>> M_PlayerTanks;

	FEnemyAceTestLayout M_Layout;

	bool FindCameraGround(FVector& OutLocation) const;
	bool FindLayout(const float RunDistance, FEnemyAceTestLayout& OutLayout) const;
	/** @brief Looks for an exit behind the ace, straight back first and then more and more to the side. */
	bool FindExit(const FVector& AceLocation, const float AwayYaw, const float RunDistance, FVector& OutExit) const;
	bool GetIsDirectDrive(const FVector& Start, const FVector& Goal) const;
	void SpawnPlayerForce();
};
