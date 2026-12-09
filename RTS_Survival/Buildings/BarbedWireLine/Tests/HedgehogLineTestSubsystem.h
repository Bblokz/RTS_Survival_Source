// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "HedgehogLineTestSubsystem.generated.h"

class ACPPController;
class AActor;
class ANavigationData;
class ANomadicVehicle;
class ARTSBarbedWireLine;
class UBarbedWirePlacementComponent;
class UTrainerComponent;
class URTSCoverFinderWorldSubsystem;

UENUM()
enum class EHedgehogLineTestStep : uint8
{
	WaitingForStart,
	ExpandingHQ,
	OpeningBarriersTab,
	PickingHedgehogs,
	Drawing,
	Confirming,
	WaitingForBuild,
	CheckingNav,
	CheckingCover,
	CheckingStacking,
	SpawningVehicles,
	DrivingOntoHedgehogs,
	CheckingCrush,
	Done
};

/**
 * @brief Map test of the HQ's hedgehog row, started with -HedgehogLineValidate on UT_Nomadics (a German HQ truck on a
 * navmesh). It expands the HQ, checks the row sits right after the barbed wire in the Barriers tab, picks it, drags a
 * straight row and checks: one payment per hedgehog, every hedgehog the squads' Ger_Hedgehog_FieldConstruction centred
 * on its span, light and medium tank paths blocked while the heavy tank path goes straight through, cover points on
 * every hedgehog like on a lone one, rows stopping before hedgehogs they would stand in, light and medium tanks crushing nothing and a heavy tank crushing the hedgehog it
 * drives over. Logs RTS_HEDGEHOG_LINE_TEST; the last line holds RESULT PASS or FAIL. Not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UHedgehogLineTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EHedgehogLineTestStep M_Step = EHedgehogLineTestStep::WaitingForStart;
	float M_StepStartSeconds = -1.0f;
	float M_TestStartSeconds = -1.0f;
	int32 M_FailedCheckCount = 0;
	bool bM_IsFinished = false;
	int32 M_ExitFramesLeft = 0;

	TWeakObjectPtr<ANomadicVehicle> M_HQ;
	TWeakObjectPtr<UTrainerComponent> M_Trainer;
	TWeakObjectPtr<ARTSBarbedWireLine> M_Line;
	// A hedgehog a squad would build, spawned beside the row, to compare its cover with the row's.
	TWeakObjectPtr<AActor> M_LoneHedgehog;
	// A map hedgehog as designers place them (BP_Military_Dest_Hedgehog), spawned beside the lone one, to compare too.
	TWeakObjectPtr<AActor> M_DesignerHedgehog;
	TWeakObjectPtr<AActor> M_LightTank;
	TWeakObjectPtr<AActor> M_MediumTank;
	TWeakObjectPtr<AActor> M_HeavyTank;

	// The straight path the row is drawn along, on the ground.
	TArray<FVector> M_Path;
	float M_CursorDistance = 0.0f;
	float M_TestYaw = 0.0f;
	int32 M_RadixiteBefore = 0;
	int32 M_ExpectedRadixite = 0;
	bool bM_HasForcedCoverRescan = false;

	// The stacking drags: which one runs, where it goes and how many hedgehogs each one planned.
	int32 M_StackDragIndex = 0;
	bool bM_IsStackDragStarted = false;
	FVector M_StackDragStart = FVector::ZeroVector;
	FVector M_StackDragEnd = FVector::ZeroVector;
	TArray<int32> M_StackDragPlanCounts;
	bool bM_StackContinuationStartSnapped = false;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStep(const EHedgehogLineTestStep NewStep);
	float GetStepSeconds() const;
	void Finish();

	void TickStep();
	void TickWaitingForStart();
	void TickExpandingHQ();
	void TickOpeningBarriersTab();
	void TickPickingHedgehogs();
	void TickDrawing();
	void TickConfirming();
	void TickWaitingForBuild();
	void CheckBuiltHedgehogs(const ARTSBarbedWireLine& Line);
	void CheckSnapsOnlyToHedgehogs(const ARTSBarbedWireLine& Line);
	void TickCheckingNav();
	void TickCheckingCover();
	void TickCheckingStacking();
	void StartStackDrag(ACPPController& Controller, UBarbedWirePlacementComponent& Placement);
	/** @return Whether the cursor still moves along the stacking drag; false once it rested a tick at the end. */
	bool AdvanceStackDragCursor(UBarbedWirePlacementComponent& Placement);
	/** @brief Where a stacking drag starts and ends: a control in front of the row, across the row, on from its end. */
	void GetStackDrag(const int32 DragIndex, FVector& OutStart, FVector& OutEnd) const;
	FVector GetGroundInFrontOfHQ(const float ForwardDistance, const float RightDistance) const;
	void CheckStackDrags();
	/** @brief A planned hedgehog on a squad's lone hedgehog counts as stacked; one beside it does not. */
	void CheckLoneHedgehogBlocksRows();
	void TickSpawningVehicles();
	void TickDrivingOntoHedgehogs();
	void TickCheckingCrush();
	/** @brief Checks the closing rows of wire and hedgehogs fit the path as each line asks. */
	void CheckClosingFit();

	/**
	 * @brief Measures a path across the row's middle hedgehog on the agent's navmesh, with the agent's query filter.
	 * @param Agent The navmesh and filter to plan with.
	 * @param ProbeHalfWidth The path runs from this far in front of the row to this far behind it.
	 * @return Its length; -1 when there is no full path.
	 */
	float MeasurePathAcrossRow(const ERTSNavAgents Agent, const float ProbeHalfWidth) const;
	/** @brief The cover a row hedgehog publishes from its mesh sockets, by side of the row. */
	struct FHedgehogSocketCover
	{
		int32 FrontCount = 0;
		int32 BackCount = 0;
		// Points infantry can walk to from its own side of the row.
		int32 ReachableCount = 0;
		// Points the cover scan found right around the hedgehog, and how many of them infantry can walk to.
		int32 ScannedCount = 0;
		int32 ScannedReachableCount = 0;
	};

	/** @return The socket cover points the hedgehog provides, on each side of the row. */
	FHedgehogSocketCover GetSocketCoverOf(const AActor& Hedgehog, const URTSCoverFinderWorldSubsystem& CoverFinder) const;
	/**
	 * @brief Measures a path on the agent's navmesh with the agent's query filter.
	 * @param Agent The navmesh and filter to plan with.
	 * @param Start Where the path starts; projected onto the navmesh.
	 * @param End Where the path ends; projected onto the navmesh.
	 * @return Its length; -1 when there is no full path.
	 */
	float MeasureAgentPath(const ERTSNavAgents Agent, const FVector& Start, const FVector& End) const;
	/** @return The navmesh the agent plans on; null when the navigation system has none for it. */
	ANavigationData* FindAgentNavData(const ERTSNavAgents Agent) const;
	/**
	 * @brief Plans a squad move with the move preview's planner, cursor just beside the middle row hedgehog and
	 * facing across the row, as the player does it.
	 * @param Line The row.
	 * @param CoverFinder Where the preview gets its cover.
	 * @param SideSign 1 for the front of the row, -1 for behind it.
	 * @param OutOnSocketCover How many of the soldiers in row cover hold socket points.
	 * @param OutReachable How many of the socket positions in row cover infantry can walk to from the squad.
	 * @return How many soldiers the plan puts in cover a row hedgehog gives.
	 */
	int32 CountPreviewSoldiersInRowCover(const ARTSBarbedWireLine& Line, const URTSCoverFinderWorldSubsystem& CoverFinder,
	                                     float SideSign, int32& OutOnSocketCover, int32& OutReachable) const;
	/** @brief Logs the hedgehog's components and where the infantry navmesh starts on each side of the row. */
	void LogHedgehogNavFootprint(const AActor& Hedgehog) const;
	/** @return The cover points around the hedgehog's middle by type, for the log. */
	static FString DescribeCoverAround(const AActor& Hedgehog, const URTSCoverFinderWorldSubsystem& CoverFinder);
	/** @brief Logs every row hedgehog's cover next to the lone and the designer's hedgehog, and explains three of them. */
	void LogCoverDiagnostics(const ARTSBarbedWireLine& Line, URTSCoverFinderWorldSubsystem& CoverFinder) const;
	/** @return Cover points published within the radius of the location. */
	int32 CountCoverPointsNear(const FVector& Location, const float Radius) const;
	AActor* SpawnVehicle(const TCHAR* ClassPath, const FVector& Location);
	/** @brief Puts the vehicle across the row on the hedgehog, as a tank drives over it. */
	void PlaceVehicleOnHedgehog(AActor* Vehicle, const int32 PieceIndex) const;
	static ERTSNavAgents GetNavAgentOf(const AActor* Actor);

	ACPPController* GetController() const;
	UBarbedWirePlacementComponent* GetPlacement() const;
	bool FindHQ();
	void GivePlayerResources() const;
	void KeepHQAnimating() const;
	TMap<ERTSResourceType, int32> GetCostPerHedgehog() const;
	int32 GetRadixite() const;
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
	FVector GetForward() const;
	FVector GetRight() const;
	/** @brief Picks the way from the HQ the test lays its row: the first whose area holds no building. */
	void ChooseClearTestYaw();
	void MakePath();
	bool ClickHedgehogMenuItem() const;
	static bool GetIsLineDone(const ARTSBarbedWireLine* Line);
};
