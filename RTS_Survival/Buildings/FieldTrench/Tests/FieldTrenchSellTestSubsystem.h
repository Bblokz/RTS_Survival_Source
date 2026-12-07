// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FieldTrenchSellTestSubsystem.generated.h"

class ARTSFieldTrench;
class ASquadController;
class ASquadUnit;
class UPrimitiveComponent;
class URTSCoverFinderWorldSubsystem;

enum class EFieldTrenchSellTestStep : uint8
{
	WaitingForCoverScan,
	DiggingMainTrench,
	DiggingJoinedTrench,
	WaitingForSquadInTrench,
	// An empty piece in the middle is sold: the trench is cut in two closed stretches, soldiers elsewhere stay.
	CheckingEmptyPieceSale,
	// A piece a soldier holds is sold: he leaves the cover that went, the others stay, the squad still obeys.
	CheckingOccupiedPieceSale,
	// The squad is ordered back to what is left of the trench: a soldier must move or take cover again.
	WaitingForSquadToObey,
	// The piece next to the trench that continues the far end is sold: that trench closes its own end.
	CheckingJoinedEndSale,
	// An end cap is picked: the piece it closes is sold and the cap goes back one piece further in.
	CheckingEndCapSale,
	// Piece after piece is sold until nothing is left: the trench goes, the joined trench and the squad stay.
	SellingLastStretches,
	Finished
};

/** A soldier the squad left in the trench's cover, and where. */
struct FFieldTrenchSellTestSoldier
{
	TWeakObjectPtr<ASquadUnit> Soldier;
	int64 PointId = 0;
	// The piece whose cargo socket he holds; it may go in a sale.
	TWeakObjectPtr<UPrimitiveComponent> PieceComponent;
};

/**
 * @brief Map test -FieldTrenchSellValidate (on TestCover/TestFieldTrench, with -NullRHI): selling pieces of a field
 * trench the player dug, with a player squad in it. A trench is dug and a second trench continues its far end; the
 * squad takes cover in the first. Pieces are then sold through RTSSellRules as the sell mode sells them: an empty middle
 * piece, a piece a soldier holds, the piece next to the joined trench, an end cap, and the rest until the trench is
 * gone. After every sale each stretch that is left must be closed (every port joined to a piece, a pit or a trench, or
 * capped), every cap built and offered as a trench end, the refund paid, and the soldiers on the pieces that stay must
 * keep their cover. Logs RTS_FIELD_TRENCH_SELL_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldTrenchSellTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldTrenchSellTestStep M_Step = EFieldTrenchSellTestStep::WaitingForCoverScan;
	float M_StepStartSeconds = 0.f;
	// Some checks wait a moment after the sale, for the cover refresh and the soldiers to react.
	bool bM_HasSoldInStep = false;
	int32 M_CheckCount = 0;
	int32 M_FailedCheckCount = 0;
	int32 M_ExitFramesLeft = -1;

	TWeakObjectPtr<ARTSFieldTrench> M_Trench;
	TWeakObjectPtr<ARTSFieldTrench> M_JoinedTrench;
	TWeakObjectPtr<ASquadController> M_Squad;
	TArray<FFieldTrenchSellTestSoldier> M_Soldiers;
	int32 M_AliveSoldiersAtStart = 0;
	// The far end anchor of the main trench, which the joined trench claims.
	int32 M_FarEndAnchorIndex = INDEX_NONE;
	FVector2D M_FarEndPortLocation = FVector2D::ZeroVector;
	int32 M_JoinedPiecesBeforeSale = 0;
	// The soldiers that held the piece sold in the occupied-piece step.
	TArray<TWeakObjectPtr<ASquadUnit>> M_EvictedSoldiers;
	// Where each soldier stood when the squad was ordered back in; one must move off it or take cover.
	TArray<TPair<TWeakObjectPtr<ASquadUnit>, FVector>> M_LocationsAtOrder;
	int32 M_LastStretchSales = 0;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStep(EFieldTrenchSellTestStep NewStep);
	float GetStepSeconds() const;
	void Finish(const FString& Reason = FString());

	void TickWaitingForCoverScan(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void TickDiggingMainTrench();
	void TickDiggingJoinedTrench(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void TickWaitingForSquadInTrench(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void TickCheckingEmptyPieceSale(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void TickCheckingOccupiedPieceSale(URTSCoverFinderWorldSubsystem& CoverSubsystem);
	void TickCheckingJoinedEndSale();
	void TickCheckingEndCapSale();
	void TickSellingLastStretches();

	/** @return False when there is no player squad with navigation mesh beside it to dig next to. */
	bool SpawnMainTrench();

	/**
	 * @brief Sells the piece through RTSSellRules and checks the sale: sellable, a trench piece, no confirm, the
	 * refund for the pieces that go, the piece count the plan said, and the refund in the player's stock.
	 * @return Whether the piece was sold.
	 */
	bool SellPieceAndCheck(ARTSFieldTrench& Trench, int32 PieceIndex, const FString& Label);

	/** @brief Every port of every piece is joined to a piece, the start anchor or a trench continuing an end. */
	void CheckTrenchClosed(const ARTSFieldTrench& Trench, const FString& Label);

	/**
	 * @brief Soldiers on the pieces still standing hold their cover point, published and protected.
	 * @param bRequireSoldier When a soldier must be left on a standing piece, so the check cannot pass on nobody.
	 */
	void CheckSoldiersKeptCover(const URTSCoverFinderWorldSubsystem& CoverSubsystem, const FString& Label,
	                            bool bRequireSoldier);

	/** @brief The trench's published stand-up points sit on sockets of pieces still there, and each straight has some. */
	void CheckCoverMatchesPieces(const URTSCoverFinderWorldSubsystem& CoverSubsystem, const FString& Label);

	/** @brief Issues the move back into the trench and records where the soldiers stood for the obey check. */
	void OrderSquadBackIntoTrench(const ARTSFieldTrench& Trench);
	void TickWaitingForSquadToObey(URTSCoverFinderWorldSubsystem& CoverSubsystem);

	/** @brief Reads where the squad's soldiers are in cover of the main trench. */
	void RecordSoldiersInTrench(const URTSCoverFinderWorldSubsystem& CoverSubsystem);

	/** @return Index of a piece of the trench without a soldier on it, preferring the middle; INDEX_NONE for none. */
	int32 FindEmptyStraight(const ARTSFieldTrench& Trench) const;

	int32 CountAliveSquadSoldiers() const;
	int32 GetPlayerRadixite() const;
};
