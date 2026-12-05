// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"

#include "BehSquadSuppressed.generated.h"

class ASquadController;
class ASquadUnit;
class UWeaponState;

/**
 * @brief Suppresses a squad: its soldiers lie down where they are and neither move nor fire, and its orders wait
 * (the running one and any given meanwhile start when it ends), for the behaviour's lifetime. Suppressing a squad
 * again refreshes that lifetime, so it stays down while fire keeps landing around it.
 * Apply it like any behaviour (AddBehaviour on the squad's behaviour component, an ability or aura), or call
 * SuppressSquadOf from a weapon that knows which soldiers it hit; Blueprint children can change duration and texts.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API UBehSquadSuppressed : public UBehaviour
{
	GENERATED_BODY()

public:
	UBehSquadSuppressed();

	/**
	 * @brief Suppresses the squad of a soldier, for weapons and abilities that know whom their fire landed near.
	 * Squads dropping by parachute or sitting in cargo are left alone; a squad suppressed again within a split
	 * second is not refreshed again, so a burst of impacts costs one refresh.
	 * @param SoldierOrSquad A squad unit or a squad controller; anything else is ignored.
	 * @param SuppressionClass The suppression to apply; null applies this class.
	 * @return True when the squad is suppressed now, newly or still.
	 */
	static bool SuppressSquadOf(AActor* SoldierOrSquad, TSubclassOf<UBehSquadSuppressed> SuppressionClass = nullptr);

	/** @return True while a suppression of any class is active on the squad. */
	static bool GetIsSquadSuppressed(const ASquadController& Squad);

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;
	virtual void OnTick(const float DeltaTime) override;
	virtual void OnRefreshed(UBehaviour* RefreshingBehaviour) override;

private:
	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_SquadController;

	// The soldiers this suppression laid down; a soldier who joins the squad later stays up.
	UPROPERTY()
	TArray<TWeakObjectPtr<ASquadUnit>> M_SuppressedSoldiers;

	// Every weapon of the squad, also a crewed team weapon's gun, which is not a soldier's own weapon.
	UPROPERTY()
	TArray<TWeakObjectPtr<UWeaponState>> M_BlockedWeapons;

	// When this suppression was last applied or refreshed; SuppressSquadOf skips refreshes closer together than that.
	float M_LastAppliedWorldSeconds = -1.f;

	bool GetIsValidSquadController() const;
	void HoldSquadOrders() const;
	void ReleaseSquadOrders() const;
	void SuppressSoldiers();
	void ReleaseSoldiers(bool bStandUpInPlace);
	void BlockSquadWeapons();
	void ReleaseSquadWeapons();
	// True when the squad has an order waiting that starts as soon as the suppression ends.
	bool GetWillSquadResumeOrder() const;
	float GetWorldSeconds() const;

	static ASquadController* FindSquadOf(AActor* SoldierOrSquad);
	static bool GetMayBeSuppressed(const ASquadController& Squad);
};
