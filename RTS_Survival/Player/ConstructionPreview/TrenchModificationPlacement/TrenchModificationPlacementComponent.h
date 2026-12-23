// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/TrenchModificationTypes.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementRangeRing/PlacementRangeRing.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "TrenchModificationPlacementComponent.generated.h"

class ACPPController;
class ARTSFieldTrench;
class UTrainerComponent;
class UW_PlacementPanel;
struct FPlacementPanelContent;

/** The trench piece the cursor picks while a trench position is being set, and whether it takes the position. */
struct FTrenchModificationPlacementTarget
{
	TWeakObjectPtr<ARTSFieldTrench> Trench;
	int32 PieceIndex = INDEX_NONE;
	FTrenchModificationSlot Slot;
	ETrenchModificationRefusal Refusal = ETrenchModificationRefusal::NoTrenchPiece;

	bool GetIsOnTrench() const { return Trench.IsValid() && PieceIndex != INDEX_NONE; }
	bool GetCanBeSet() const { return GetIsOnTrench() && Refusal == ETrenchModificationRefusal::None; }
};

/**
 * @brief Lets the player set a trench position (MG 42, Panzerschreck, mortar, observation post) picked in the HQ's
 * Barriers tab onto a piece of his own trench: a ghost of the position follows the mouse and snaps onto the nearest
 * spot of a trench piece, green where it can be set and red where it cannot (no trench, piece not dug, piece already
 * has one, another player's trench). The click sets it there and pays for it at once; nothing is queued or dug.
 * Lives on the player controller, which routes the clicks of its trench position preview mode here.
 */
UCLASS(ClassGroup = (Custom))
class UTrenchModificationPlacementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTrenchModificationPlacementComponent();

	/**
	 * @brief Starts setting a trench position; the next primary click on a trench piece that takes it sets it.
	 * @param Trainer The HQ the position was picked from; placing stops when it can no longer train.
	 * @param Type A trench position type, see TrenchModifications::FindDefinition.
	 * @param Cost What the player pays when the position is set.
	 */
	void StartPlacement(
		UTrainerComponent* Trainer,
		const EBuildingExpansionType Type,
		const TMap<ERTSResourceType, int32>& Cost);

	/**
	 * @brief Sets the position onto the trench piece under the click, when that piece takes it and it can be paid.
	 * @param ClickedLocation The ground under the cursor.
	 * @return True when the position was set and placing is over.
	 */
	bool OnPrimaryClick(const FVector& ClickedLocation);

	/** @brief Stops placing and removes the ghost. A position that was set is kept. */
	void CancelPlacement();

	bool GetIsPlacing() const { return bM_IsPlacing; }
	EBuildingExpansionType GetPlacedType() const { return M_Type; }

#if RTS_WITH_MAP_TESTS
	/** @brief Makes the ghost follow this point instead of the mouse; unset to follow the mouse again. */
	void MapTest_SetCursorOverride(const TOptional<FVector>& CursorLocation) { M_MapTestCursorOverride = CursorLocation; }
	/** @brief Moves the ghost to where the cursor is now, as a tick would. */
	void MapTest_UpdatePreview() { UpdatePreview(); }
	ARTSTrenchModification* MapTest_GetPreview() const { return M_Preview; }
	ARTSTrenchModification* MapTest_GetLastPlaced() const { return M_LastPlaced.Get(); }
	const FTrenchModificationPlacementTarget& MapTest_GetTarget() const { return M_Target; }
	const FLongestWeaponRange& MapTest_GetShownWeaponRange() const { return M_WeaponRangeRing.GetWeaponRange(); }
	bool MapTest_GetIsWeaponRangeRingShown() const { return M_WeaponRangeRing.GetIsShown(*this); }
#endif

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	// The ghost jumps onto a trench spot this close to the cursor.
	UPROPERTY(EditDefaultsOnly, Category = "Trench Position", meta = (ClampMin = "0.0", Units = "cm"))
	float SnapRadius = 300.0f;

private:
	TWeakObjectPtr<UTrainerComponent> M_Trainer;

	UPROPERTY()
	TMap<ERTSResourceType, int32> M_Cost;

	// The ghost of the position; follows the cursor and sits on the picked trench spot.
	UPROPERTY()
	TObjectPtr<ARTSTrenchModification> M_Preview;

	// How far the gun of the ghost reaches.
	FPlacementRangeRing M_WeaponRangeRing;

	TWeakObjectPtr<ARTSTrenchModification> M_LastPlaced;

	// What the ghost shows: the piece a click now would set the position onto.
	FTrenchModificationPlacementTarget M_Target;
	EBuildingExpansionType M_Type = EBuildingExpansionType::BXT_Invalid;
	bool bM_IsPlacing = false;

#if RTS_WITH_MAP_TESTS
	TOptional<FVector> M_MapTestCursorOverride;
#endif

	ACPPController* GetPlayerController() const;
	bool TryGetCursorGround(FVector& OutGround) const;

	/** @return The trench spot nearest to the location within the snap radius, of any trench, with why it refuses. */
	FTrenchModificationPlacementTarget FindTarget(const FVector& Location) const;

	/**
	 * @brief Spawns the ghost, if there is none yet.
	 * @return Whether there is one.
	 */
	bool EnsurePreview(const FTrenchModificationSlot& Slot);

	/** @brief Picks the trench spot under the cursor and moves the ghost onto it, or to the cursor without one. */
	void UpdatePreview();
	/** @brief Rings the ghost with the range of its gun, once per ghost; an observation post has no gun. */
	void EnsureWeaponRangeRing();
	void ResetPlacement();

	/**
	 * @brief Sets the position onto the picked piece and takes its price.
	 * @return The position; null when the piece refused it after all.
	 */
	ARTSTrenchModification* SetAndPayForPosition(ARTSFieldTrench& Trench);

	// The construction preview's screen-space panel, shared with the trench and the wire.
	UW_PlacementPanel* GetPlacementPanel() const;
	void UpdatePlacementPanel(const float DeltaTime) const;
	FPlacementPanelContent MakePlacementPanelContent() const;
	FText MakeCostText() const;
	void HidePlacementPanel() const;
};
