// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDFogCoverComponent.generated.h"

class UWeaponState;

/**
 * @brief Hides a vehicle or a soldier while a Spore Fog of its own side lies over it. Whoever fires is seen for some
 * seconds, a soldier together with his squad. The fog makes this component on the units it covers; only the host does.
 */
UCLASS()
class RTS_SURVIVAL_API UPDFogCoverComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDFogCoverComponent();

	/**
	 * @brief A fog lies over this unit now. To be repeated within PDUnitNumbers::SporeFog::HideSeconds; any number of
	 * fogs may do so.
	 */
	static void Cover(AActor& Unit);

	/** @brief Hides the owner for PDUnitNumbers::SporeFog::HideSeconds, unless its own shot gave it away. */
	void HideNow() const;
	/** @brief Everybody who looks there sees the owner at once and for SeenAfterShotSeconds, whatever lies over it. */
	void GiveAway();
	/** @return Whether the unit fired so short ago that no fog hides it. */
	bool GetIsGivenAway() const;

private:
	// Time of the world until which its own shots give it away.
	double M_SeenUntil = 0.0;

	/** Also finds weapons the unit got since the last time. */
	void WatchWeapons();
	void Watch(const TArray<UWeaponState*>& Weapons);
	void OnMagChanged(int32 Remaining, TWeakObjectPtr<UWeaponState> Weapon);
};
