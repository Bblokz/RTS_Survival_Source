// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Enemy/Ace/EnemyAceTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "EnemyAceComponent.generated.h"

class ATankMaster;
class UEnemyAceComponent;
class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemyAceStateChanged, EEnemyAceState);
// Passes the number of kill rings she now has.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemyAceKill, int32);

/** The barrel the kill rings sit on. */
USTRUCT()
struct FEnemyAceBarrel
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UMeshComponent> GunMesh = nullptr;

	FName MuzzleSocket = NAME_None;
};

/** Progress of the drive to the exit. */
struct FEnemyAceEscape
{
	FVector ExitLocation = FVector::ZeroVector;
	// Where she was at the last stuck check.
	FVector LastCheckedLocation = FVector::ZeroVector;
	double NextStuckCheckSeconds = 0.0;
};

/**
 * @brief Added at runtime to a spawned enemy tank to make it an ace: it breaks off for an exit when badly hurt and
 * wears one ring on its barrel per player tank it destroyed. Call StartAce once; AEnemyAceEncounter does all of this.
 */
UCLASS()
class RTS_SURVIVAL_API UEnemyAceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyAceComponent();

	/**
	 * @brief Starts watching the tank's health and kills.
	 * @param Settings When she breaks off and how close to the exit she leaves.
	 * @param ExitLocation World location on the navmesh she drives to.
	 */
	void StartAce(const FEnemyAceSettings& Settings, const FVector& ExitLocation);

	/**
	 * @brief Called by the tank for every kill of its weapons; does nothing for tanks without an ace component.
	 * @param Killer The tank whose weapon killed.
	 * @param KilledActor What it killed.
	 */
	static void NotifyTankKilledActor(const ATankMaster& Killer, AActor* KilledActor);

	EEnemyAceState GetAceState() const { return M_State; }
	// Player tanks she destroyed; may be more than the rings that fit on the barrel.
	int32 GetKillCount() const { return M_CountedKills.Num(); }
	const TArray<TObjectPtr<UStaticMeshComponent>>& GetKillRings() const { return M_KillRings; }

#if RTS_WITH_MAP_TESTS
	// Rings for a picture only; they do not count as kills.
	void MapTest_AddRings(const int32 RingCount);
#endif

	FOnEnemyAceStateChanged OnAceStateChanged;
	FOnEnemyAceKill OnAceKill;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_RingMesh = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_RingMaterial = nullptr;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_Tank = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_KillRings;

	// Two of her weapons can report the same victim.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_CountedKills;

	FEnemyAceSettings M_Settings;
	FEnemyAceEscape M_Escape;
	EEnemyAceState M_State = EEnemyAceState::Fighting;
	FTimerHandle M_UpdateTimerHandle;
	FDelegateHandle M_TankDiesHandle;

	bool GetIsValidTank() const;
	bool GetIsMeetingOver() const;
	void SetAceState(const EEnemyAceState NewState);
	void StopWatching();

	// ----- Escape -----
	void UpdateAce();
	bool GetIsHurtEnoughToBreakOff() const;
	void StartEscape();
	void UpdateEscape();
	void OrderDriveToExit();
	// A blocked or interrupted drive is ordered again.
	void KeepDriving();
	void LeaveMap();
	void OnTankDies();

	// ----- Kill rings -----
	void OnTankKilledActor(AActor* KilledActor);
	void AddKillRing();
	bool FindBarrel(FEnemyAceBarrel& OutBarrel) const;
	static FVector GetBarrelDirection(const UMeshComponent& GunMesh, const FTransform& Muzzle);
};
