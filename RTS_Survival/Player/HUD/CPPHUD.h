// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "EngineUtils.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

#include "CPPHUD.generated.h"

// forward declaration
class RTS_SURVIVAL_API ACPPController;
class RTS_SURVIVAL_API ASelectableActorObjectsMaster;
class RTS_SURVIVAL_API ASelectablePawnMaster;
/**
 * @brief Used by the player controller to draw marquee selection and collect selectable actors under it.
 */
UCLASS()
class ACPPHUD : public AHUD
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<ACPPController> PLayerController;

	/**
	 * @brief Collects all selectable friendly units whose selection bounds intersect the current viewport.
	 * @param OutSquadUnits Output array with all visible squad units.
	 * @param OutSelectableActors Output array with all visible selectable actor masters.
	 * @param OutSelectablePawns Output array with all visible selectable pawn masters.
	 */
	void GetAllSelectableUnitsOnScreen(
		TArray<ASquadUnit*>& OutSquadUnits,
		TArray<ASelectableActorObjectsMaster*>& OutSelectableActors,
		TArray<ASelectablePawnMaster*>& OutSelectablePawns
	);

	/** @brief Starts unit selection using marquee. */
	void StartSelection();

	/** @brief Stops marquee unit selection. */
	void StopSelection();
	
	/** @brief returns the UnitMasters in the selection rectangle, resets after */
	TArray<ASquadUnit*> GetSquadUnitsInRectangle();

	/** @brief returns the SelectableActors in rectangle, resets after */
	TArray<ASelectableActorObjectsMaster*> GetSelectableActors();
	
	/** @brief returns the SelectablePawns in rectangle, resets after */
	TArray<ASelectablePawnMaster*> GetSelectablePawns();

	/** @brief Resets any current selection marquee. No units will be selected. */
	inline void CancelSelection() {bM_StartSelecting = false;};

	/** @return Whether a selection marquee is being drawn. */
	bool GetIsSelecting() const { return bM_StartSelecting; }
	

private:
	UPROPERTY()
	// Point where we start Drawing
	FVector2D M_InitialPoint;
	
	// Mouse
	UFUNCTION()
    FVector2D GetMousePosition2D() const;

	/** @brief Share the same ownership and projection rules between drag and on-screen type selection.
	 * @param Rectangle Marquee or full viewport in pixels.
	 * @param ControlMask Seats the controller may command, or the solo human bit outside a match.
	 * @param OutActors Selectable units whose projected bounds intersect the rectangle.
	 */
	template<class TUnit>
	void CollectInRectangle(const FBox2D& Rectangle, uint8 ControlMask, TArray<TUnit*>& OutActors) const;
	uint8 GetSelectionMask() const;
	FBox2D ProjectSelectionBounds(const FBox& Bounds) const;
	bool IsInViewFrustum(const FVector& ObjectLocation) const;
	bool ProjectWorldLocationToScreenSafely(const FVector& WorldLocation, FVector2D& OutScreenLocation) const;
	APlayerController* GetValidOwningPlayerController() const;
	bool GetIsValidPlayerController() const;

	virtual void DrawHUD() override;

	/** @brief Multiplayer only: lets this HUD and its controller find each other when the HUD came last. */
	void ConnectMatchController();
	void OnSelectionEnded(const FVector2D MarqueeEndPoint);
	void ResetMarqueeForNextDraw();

	FTimerHandle M_MousePositionHandle;
	
	bool bM_StartSelecting = false;
	
	bool bM_EndSelection  = false;

	bool bM_CancelSelection = false;
	
	UPROPERTY()
	TArray<ASquadUnit*> M_TSquadUnitsInRectangle;

	UPROPERTY()
	TArray<ASelectableActorObjectsMaster*> M_TSelectableActorsInRectangle;

	UPROPERTY()
	TArray<ASelectablePawnMaster*> M_TSelectablePawnsInRectangle;
	
};
