// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "ShieldRailBaseControls.generated.h"

class ACPPController;
class AShieldRailBase;
class UW_PlacementPanel;

/** @brief What the mouse is on in the player's rail base, with nothing being placed. */
struct FShieldRailHover
{
	// The cuts a click repairs; empty when there is nothing to repair here.
	TArray<FShieldRailSectionId> Repairs;
	FVector Location = FVector::ZeroVector;
	// A cut-off platform; none when the mouse is on a cut itself.
	int32 RegionId = INDEX_NONE;
};

/**
 * @brief The mouse on a Shield rail base that stands: shows what a repair costs and buys it with one click, sends selected gun
 * cars along the track, and sells empty plates. Lives on the player controller, which asks it before its usual clicks.
 */
UCLASS(ClassGroup = (Custom))
class UShieldRailBaseControls : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailBaseControls();

	/** @return Whether the click repaired track, or tried to; it then selects nothing. */
	bool TryRepair(const FVector& Ground);
	/** @return Whether a gun car among the units was sent to the track at this place. */
	bool TryOrderGunCars(const TArray<AActor*>& Units, const FVector& Ground) const;
	/** @return Whether an empty plate was sold, or could not be. */
	bool TrySellPlate(const FVector& Ground);

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

#if RTS_WITH_MAP_TESTS
	/** @brief The mouse is at this point; unset to follow the real one again. */
	void MapTest_SetCursorOverride(const TOptional<FVector>& Cursor) { M_MapTestCursor = Cursor; }
#endif

private:
	bool bM_IsPanelShown = false;

#if RTS_WITH_MAP_TESTS
	TOptional<FVector> M_MapTestCursor;
#endif

	ACPPController* GetPlayerController() const;
	AShieldRailBase* FindBase() const;
	UW_PlacementPanel* GetPanel() const;
	FShieldRailHover FindHover(const FVector& Ground) const;
	void ShowHover(const FShieldRailHover& Hover, float DeltaTime);
	void HideHover();
};
