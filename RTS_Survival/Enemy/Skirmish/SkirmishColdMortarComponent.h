// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/StaticMeshActor.h"

#include "SkirmishColdMortarComponent.generated.h"

class ABuildingExpansion;

/** @brief Keeps the guest's remnant inert before the runtime ledger restores its mesh. */
UCLASS()
class AColdMortarRemnant : public AStaticMeshActor
{
	GENERATED_BODY()

public:
	AColdMortarRemnant();
	virtual void BeginPlay() override;
};

/**
 * @brief Fires the Cold Mortar a Soviet skirmish AI built in its base (BTX_RusColdMortar): while one stands, every
 * so often a frost shell leaves its barrel and a freeze strike lands on the enemy's structures, defenses first; on
 * units when no structure is left. The mortar building itself carries no logic: destroy it and the strikes stop, a
 * rebuilt one starts its wait again.
 * Sits on ASkirmishEnemyController; the strike is UFreezeStrikeSubsystem's, the numbers are UFreezeStrikeSettings'.
 */
UCLASS(ClassGroup=(Custom))
class USkirmishColdMortarComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USkirmishColdMortarComponent();

	int32 GetStrikesFired() const { return M_StrikesFired; }

	bool GetWasLastStrikeAtStructure() const { return bM_WasLastStrikeAtStructure; }

	// Only meaningful once a strike was fired.
	FVector GetLastTargetLocation() const { return M_LastTargetLocation; }

	bool GetHasStandingMortar() const { return M_Mortar.IsValid(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Think();

	/**
	 * @param Player Owner of the mortar.
	 * @param bMustStand false also finds a mortar that is still being built.
	 * @return The owner's living Cold Mortar; null while there is none.
	 */
	ABuildingExpansion* FindMortar(int32 Player, bool bMustStand) const;

	/** The mortar the component fired is gone or a new one stands: wreck, memory and the first-strike wait follow. */
	void OnMortarChanged(ABuildingExpansion* NewMortar, int32 Player);

	void SpawnWreck();
	void NoteVisibleWreck();
	bool bM_WreckNoted = false;
	void RemoveWreckWhenRebuilding(int32 Player);

	/**
	 * @brief Picks a target and fires one strike at it.
	 * @param Mortar The mortar that fires.
	 * @param Player Owner of the mortar.
	 * @return false when there was nothing to aim at or no strike could start.
	 */
	bool TryFireStrike(const ABuildingExpansion& Mortar, int32 Player);
	bool TryFireStrike_PickTarget(int32 Player, FVector& OutTargetLocation, bool& bOutIsStructure) const;
	void TryFireStrike_RememberTarget(const FVector& TargetLocation);

	void ShowLaunch(const ABuildingExpansion& Mortar) const;

	/** Mouth of the barrel: the Muzzle socket of the building mesh, else the top of the building, pointing up. */
	void GetMuzzle(const ABuildingExpansion& Mortar, FVector& OutLocation, FVector& OutDirection) const;

	TWeakObjectPtr<ABuildingExpansion> M_Mortar;

	// Kept apart from M_Mortar: a destroyed mortar reads as null there, the same as never having had one.
	bool bM_HadMortar = false;

	// Where the standing mortar is, for its wreck.
	FTransform M_MortarTransform = FTransform::Identity;

	TWeakObjectPtr<AStaticMeshActor> M_Wreck;

	FTimerHandle M_ThinkTimerHandle;

	// World seconds at which the standing mortar may fire next.
	float M_NextStrikeSeconds = 0.f;

	// Where the last strikes landed, newest last; the next target is picked away from them.
	TArray<FVector> M_RecentTargets;

	FVector M_LastTargetLocation = FVector::ZeroVector;

	int32 M_StrikesFired = 0;

	bool bM_WasLastStrikeAtStructure = false;
};
