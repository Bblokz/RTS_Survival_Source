// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertInfantryRingRule.h"

#include "VelbertInfantryRingPart.generated.h"

class ASquadUnit;
class UMaterialInterface;
class USelectionComponent;

/** The ring of one soldier, through the public functions of his selection component. Apart from the part for the tests. */
namespace VelbertInfantryRing
{
	/** @return True while exactly this ring lies under a soldier who is not selected. */
	RTS_SURVIVAL_API bool GetIsShown(const USelectionComponent& Selection, const UMaterialInterface& Ring);

	/** @brief From now on this ring lies under the soldier whenever he is not selected. A selected one keeps his look. */
	RTS_SURVIVAL_API void Show(USelectionComponent& Selection, UMaterialInterface& Ring);

	/**
	 * @brief Makes the soldier look again as on every other map.
	 * @param OwnMaterial What he had before Show for the time he is not selected.
	 * @param bIsAlive A body gets no ring at all, whatever the player's option says.
	 * @param bIsPlayersOptionOn The player's option for rings under units that are not selected.
	 */
	RTS_SURVIVAL_API void GiveBack(USelectionComponent& Selection, UMaterialInterface* OwnMaterial, bool bIsAlive, bool bIsPlayersOptionOn);
}

/**
 * @brief Lays a quiet ring under the player's own soldiers, who are hard to find on the dark heath. It looks at all of
 * them at every step, so it does not matter whether they were trained, delivered or came with a checkpoint.
 * @note Changes single soldiers of this map only: no class, no shared material, no setting.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertInfantryRingPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Match(const FVelbertState& State, bool bInstant) override;
	virtual void Step(float Seconds) override;

protected:
	virtual void OnBegin() override;

private:
	void Refresh();
	FVelbertInfantryRingSwitches ReadSwitches() const;
	/** @brief Takes the ring from everybody who must not have it any more: dead, seated, no longer ours. */
	void TakeRings(const FVelbertInfantryRingSwitches& Switches);
	void GiveRings(const FVelbertInfantryRingSwitches& Switches);
	void GiveRing(ASquadUnit& Soldier);
	/** @brief One log line when the switch or the player's option changes. */
	void LogChange(const FVelbertInfantryRingSwitches& Switches);

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_Ring = nullptr;

	// Everybody with our ring, and the material he had before. Weak is enough: his class holds that material too.
	TMap<TWeakObjectPtr<ASquadUnit>, TWeakObjectPtr<UMaterialInterface>> M_OwnMaterials;

	TOptional<FVelbertInfantryRingSwitches> M_Logged;
};
