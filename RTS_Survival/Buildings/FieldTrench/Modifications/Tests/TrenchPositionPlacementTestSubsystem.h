// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"

#include "TrenchPositionPlacementTestSubsystem.generated.h"

class ACPPController;
class ANomadicVehicle;
class ARTSFieldTrench;
class ARTSTrenchModification;
class UTrainerComponent;
class UTrenchModificationPlacementComponent;

UENUM()
enum class ETrenchPositionPlacementTestStep : uint8
{
	WaitingForStart,
	ExpandingHQ,
	DiggingTrenches,
	// Only when a screenshot was asked for.
	ShowingMenu,
	Placing,
	Done
};

/**
 * @brief Map test of setting trench positions from the HQ, started with -TrenchPositionPlacementValidate on
 * UT_Nomadics (a German HQ truck on a navmesh). It expands the HQ and checks the four positions follow the hedgehogs
 * in the Barriers tab (with -TrenchPositionCapture=<directory> and -RenderOffscreen it writes a screenshot of that tab
 * and of the MG 42's ghost on the trench); lays a trench of the player, one of another player and one still being dug;
 * then picks each position in the menu and checks: the ghost snaps from the cursor onto the trench piece, a click off the trench, on
 * the other player's trench, on the undug trench and on a piece that already has a position sets nothing and costs
 * nothing, a post against another post is refused, each position costs its radixite once (MG 42 100, Panzerschreck
 * 200), stands on its piece with its post and gun, and selling its piece pays its share back.
 * Logs RTS_TRENCH_POSITION_PLACEMENT_TEST; the last line holds RESULT PASS or FAIL. Not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UTrenchPositionPlacementTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ETrenchPositionPlacementTestStep M_Step = ETrenchPositionPlacementTestStep::WaitingForStart;
	float M_StepStartSeconds = -1.0f;
	float M_TestStartSeconds = -1.0f;
	int32 M_FailedCheckCount = 0;
	bool bM_IsFinished = false;
	int32 M_ExitFramesLeft = 0;

	TWeakObjectPtr<ANomadicVehicle> M_HQ;
	TWeakObjectPtr<UTrainerComponent> M_Trainer;
	// The player's trench the positions are set onto.
	TWeakObjectPtr<ARTSFieldTrench> M_Trench;
	TWeakObjectPtr<ARTSFieldTrench> M_ForeignTrench;
	// The player's own, but dug so slowly that it is still undug when the positions are set.
	TWeakObjectPtr<ARTSFieldTrench> M_UndugTrench;
	FVector M_TrenchStart = FVector::ZeroVector;
	FVector M_ForeignTrenchStart = FVector::ZeroVector;
	FVector M_UndugTrenchStart = FVector::ZeroVector;
	float M_TrenchYaw = 0.0f;
	// Empty unless -TrenchPositionCapture=<directory> asks for a picture of the menu and the ghost.
	FString M_CaptureDirectory;
	bool bM_PickedPositionForCapture = false;
	bool bM_RequestedMenuCapture = false;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStep(const ETrenchPositionPlacementTestStep NewStep);
	float GetStepSeconds() const;
	void Finish();

	void TickWaitingForStart();
	void TickExpandingHQ();
	void TickDiggingTrenches();
	/** @brief Holds the MG 42's ghost on the trench with the Barriers tab open until the screenshot is written. */
	void TickShowingMenu();
	void TickPlacing();

	/** @brief The four positions follow the hedgehogs in the HQ's Barriers tab, in menu order. */
	void CheckBarriersTab();
	/** @return False when no flat ground for the three trenches was found around the HQ. */
	bool SpawnTrenches();
	/** @brief Picks the MG 42 and clicks where no position may be set: nothing is set, nothing is paid. */
	void CheckRefusedClicks();
	/** @brief The ghost of the picked position jumps from the cursor onto the piece and shows it can be set. */
	void CheckGhostSnapsOntoPiece(const int32 StraightNumber);
	/** @brief Cursor on either side of the straight: the ghost's gun looks toward the cursor both times. */
	void CheckGhostFacesCursorSide(const int32 StraightNumber);
	/**
	 * @brief Picks the position in the menu, clicks beside the straight and checks what was set and paid.
	 * @return The position; null when none was set.
	 */
	ARTSTrenchModification* PlaceAndCheck(const EBuildingExpansionType Type, const int32 StraightNumber,
	                                      const int32 ExpectedRadixite);
	/** @brief A piece that has a position takes no second one, and a post is not set against another post. */
	void CheckOnePerPieceAndSpacing(const ARTSTrenchModification& Position, const int32 StraightNumber);
	/** @brief Selling the piece under a position pays the position's share back and takes the position with it. */
	void CheckSaleRefundsPosition(ARTSTrenchModification& Position, const int32 PaidRadixite);

	/** @brief Starts placing as the menu click does; falls back on the controller when the widget is not there. */
	void PickPosition(const EBuildingExpansionType Type);
	bool ClickMenuItem(const EBuildingExpansionType Type) const;
	/** @return Whether the click set a position. */
	bool ClickAt(const FVector& Location) const;
	/** @return A spot on the ground two metres beside the middle of a straight of the player's trench. */
	FVector GetCursorBesideStraight(const FVector& TrenchStart, const int32 StraightNumber) const;

	ACPPController* GetController() const;
	UTrenchModificationPlacementComponent* GetPlacement() const;
	bool FindHQ();
	void GivePlayerResources() const;
	void KeepHQAnimating() const;
};
