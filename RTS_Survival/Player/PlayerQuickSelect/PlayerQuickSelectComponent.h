// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Player/PlayerQuickSelect/UnitQuickSelectTypes.h"

#include "PlayerQuickSelectComponent.generated.h"

class AActor;
class ACPPController;
class ASelectablePawnMaster;
class ASquadController;
class ASquadUnit;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnQuickSelectUsed, EUnitQuickSelect);

/**
 * @brief Lives on the player controller and selects every unit of one kind on the whole map. The quick select
 * hotkeys and the HUD buttons call SelectAll; the HUD polls GatherUnits for its counts.
 */
UCLASS()
class UPlayerQuickSelectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPlayerQuickSelectComponent();

	/**
	 * @brief Collects the units a press would select; only reads, so the HUD may poll it for every type.
	 * @param Type The kind of unit.
	 * @param OutUnits Emptied first; holds squad controllers and pawns, never single soldiers.
	 */
	void GatherUnits(EUnitQuickSelect Type, TArray<AActor*>& OutUnits) const;

	/**
	 * @brief Selects all units of the type the way a control group is recalled: decals, panels and voice line.
	 * @param Type The kind of unit.
	 * @param bAddToSelection Adds to the selection (shift held) instead of replacing it. While the panel shows an
	 * ally's unit there is no own selection to add to, so it then replaces, as control groups do.
	 * @return False when there is nothing to select; the current selection is then untouched.
	 */
	bool SelectAll(EUnitQuickSelect Type, bool bAddToSelection);

	/** @return The name of the rebindable input action of this type, NAME_None for no type. */
	static FName GetInputActionName(EUnitQuickSelect Type);

	/** Fires after SelectAll selected at least one unit, for the press feedback of the button. */
	FOnQuickSelectUsed& OnQuickSelectUsed() { return M_OnQuickSelectUsed; }

private:
	FOnQuickSelectUsed M_OnQuickSelectUsed;

	/** @return The controller this component sits on; reports an error when the owner is something else. */
	ACPPController* GetOwningController() const;

	void GatherScavengers(uint8 ControlMask, TArray<AActor*>& OutUnits) const;
	void GatherCombatUnits(uint8 ControlMask, TArray<AActor*>& OutUnits) const;
	/** @brief Drops idle units the player cannot select right now, so the result is what SelectAll selects. */
	static void RemoveUnselectableUnits(uint8 ControlMask, TArray<AActor*>& InOutUnits);

	/** @brief Adds the units to the selection through the marquee's add path, with the control groups' voice line. */
	static void AddToSelection(ACPPController& Controller, const TArray<ASquadUnit*>& SquadSoldiers,
	                           const TArray<ASelectablePawnMaster*>& Pawns, const TArray<AActor*>& Units);

	/** @return A living, selectable soldier the squad can be selected by; null when the squad has none. */
	static ASquadUnit* FindSelectableSoldier(const ASquadController& Squad);
	static bool GetIsSquadSelectable(ASquadController* Squad, uint8 ControlMask);
	static bool GetIsPawnSelectable(ASelectablePawnMaster* Pawn, uint8 ControlMask);

	static bool GetIsScavengerSquad(ASquadController& Squad);
	static bool GetIsCombatSquad(ASquadController& Squad);
	/** @return Whether the squad sits in a garrison or transport: a map-wide order must not empty those. */
	static bool GetIsSquadInCargo(const ASquadController& Squad);
	static bool GetIsCombatPawn(ASelectablePawnMaster& Pawn);
	static bool GetHasMountedWeapon(const ASelectablePawnMaster& Pawn);
};
