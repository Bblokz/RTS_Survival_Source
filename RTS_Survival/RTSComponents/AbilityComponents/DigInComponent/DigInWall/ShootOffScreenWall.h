// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInWall/ShieldScreenWall.h"
#include "ShootOffScreenWall.generated.h"

class UFoldingWingRowComponent;

/**
 * @brief Carries the cover registration of ONE plate. The cover finder gives an actor's points new ids whenever its
 * list changes; with one actor for the whole row, losing a plate would send every soldier of the row away.
 */
UCLASS(NotPlaceable, Transient)
class RTS_SURVIVAL_API AScreenWingCoverAnchor : public AActor
{
	GENERATED_BODY()

public:
	AScreenWingCoverAnchor();
};

/** @brief One plate of the deployed screen. */
USTRUCT()
struct FScreenWing
{
	GENERATED_BODY()

	// Hidden mesh that stops shots, found by tag WingScreen<index>.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Collision = nullptr;

	UPROPERTY()
	TObjectPtr<AScreenWingCoverAnchor> CoverAnchor = nullptr;

	float Health = 0.f;
	bool bIsStanding = false;
};

/**
 * @brief The open plates of a vehicle with a UFoldingWingRowComponent, each with its own health, collision and cover.
 * A plate that is shot off takes its cover with it at once; the vehicle folds in by itself only when none is left.
 * Its health bar shows the sum of the plates.
 * @note SET IN BP: per wing one static mesh in the open pose, tagged WingScreen0, WingScreen1, ... in row order,
 * and one more static mesh without such a tag: ADigInWall gives that one its own mesh and collision.
 */
UCLASS()
class RTS_SURVIVAL_API AShootOffScreenWall : public AShieldScreenWall
{
	GENERATED_BODY()

public:
	AShootOffScreenWall(const FObjectInitializer& ObjectInitializer);

	virtual void StartBuildingWall(const float NewMaxHealth, const float BuildTime, const uint8 OwningPlayer,
	                               UDigInComponent* OwningDigInComponent, const FVector& ScalingFactor) override;

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	/** @return Whether the plate stands and shelters soldiers now; tests read it. */
	bool GetIsWingStanding(int32 WingIndex) const;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnWallBuilt() override;

	// AShieldScreenWall calls these when the screen is built and when it goes.
	virtual void RegisterTrenchCover() override;
	virtual void RemoveTrenchCover() override;

private:
	UPROPERTY()
	TArray<FScreenWing> M_ScreenWings;

	UPROPERTY()
	TWeakObjectPtr<UFoldingWingRowComponent> M_WingRow;
	bool GetIsValidWingRow() const;

	FDelegateHandle M_WingIntactHandle;
	float M_HealthPerWing = 0.f;
	bool bM_IsBuilt = false;

	/** @brief ADigInWall takes the first static mesh, which may be a plate; it would lose its mesh and collision. */
	void PostInitializeComponents_FindUntaggedWallMesh();
	void FindScreenCollision(uint8 OwningPlayer);
	void OnWingIntactChanged(int32 WingIndex, bool bIsIntact);

	void RaiseWing(int32 WingIndex);
	/** Cover first, then the collision, so nobody is left on a stand without a plate. */
	void DropWing(int32 WingIndex);

	void RegisterWingCover(int32 WingIndex);
	void RevokeWingCover(FScreenWing& Wing);

	void DamageWing(int32 WingIndex, float DamageAmount);
	/** @brief Damage without a place, such as a scripted kill, wears all standing plates alike. */
	void DamageAllWings(float DamageAmount);
	void ShowSummedHealth() const;
	bool GetHasStandingWing() const;
};
