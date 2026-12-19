#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "Algo/MinElement.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "LandscapeProxy.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallGate/WallGate.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Player/SellMode/RTSSellTeardownFx.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
DEFINE_LOG_CATEGORY_STATIC(LogSkirmishWalls, Log, All);
const FName SkirmishWalls::WallPieceTag(TEXT("SkirmishWallPiece"));
namespace SkirmishWallComponentFilePrivate
{
	constexpr float WallThinkInterval = 2.f;
	constexpr float WallReplanInterval = 8.f;
	// Buildings farther from the controller than this belong to an outpost, not to the base the ring encloses.
	constexpr double WallHomeRadius = 11000.0;
	// Buildings up to this far from the controller that are not outposts get annex rings of their own (the AI's wide
	// base radius); farther ones stay open.
	constexpr double WallAnnexRadius = 30000.0;
	// A blocked piece, or one lost in a fight, is looked at again after this long.
	constexpr float WallRetryDelay = 30.f;
	// A ring adds at most this many cells in the match to move walls off blocked ground, in at most this many passes
	// per plan.
	constexpr int32 WallMaxBlockedCells = 24;
	// A blocked wall moves out at most this many cells deep, and the move sells nothing already started. Deeper moves
	// were tried on SK_Domruine (2026-12-12): they grew the keep, and with it the base ring, into more ruins, and sold
	// standing walls for one piece freed.
	constexpr int32 WallBlockedMoveDepth = 1;
	constexpr int32 WallMaxSoldForBlockedMove = 0;
	// A move adds at most this many cells: a narrow bulge round what blocks the wall. A move that shifts a whole side
	// (the rows and columns filled behind it) pushes this ring, and the base ring holding the keep, into more ruins.
	constexpr int32 WallMaxCellsPerBlockedMove = 4;
	// How often a ring with blocked pieces is looked at again (ReviewBlockedRings).
	constexpr float WallBlockedReviewInterval = 60.f;
	constexpr int32 WallMaxBlockedPasses = 3;
	// The pieces stand this much lower than the ring where the ground there drops away; the walkway then steps.
	constexpr float WallFloatTolerance = 15.f;
	// Ground higher than this above the ring's height under a piece would bury it.
	constexpr float WallMaxBury = 260.f;
	// A piece steps down at most this far below the ring to its own ground; deeper (a canal, a crater) it is blocked.
	constexpr float WallMaxStepDown = 150.f;
	// An annex whose planned ring stands this much on blocked ground (weighted, per piece) is not built: half a ring
	// keeps nothing out.
	constexpr double WallAnnexMaxBlockedShare = 0.25;
	// The keep's wall stands up to this far beyond its margin (wall depth and the corner stub): buildings within it
	// are taken inside. Chains of such buildings are followed this many steps.
	constexpr double WallKeepLineReach = 1500.0;
	constexpr int32 WallKeepAbsorbPasses = 3;
	// A skipped annex's buildings count as spread (and are tried again) once they reach this far past its old box.
	constexpr double WallGroupBoxTolerance = 100.0;
	// Props smaller than this across (crates, rubble, a bush) give way to the wall.
	constexpr double WallSmallPropExtent = 120.0;
	// The footprint test leaves out this much at every edge: neighbouring pieces overlap there by design.
	constexpr double WallFootprintInset = 25.0;
	constexpr double WallProbeHalfHeight = 300.0;
	constexpr double WallProbeLift = 50.0;
	// A map mesh without collision blocks a piece when it stands this tall above its base (ruin heaps, facades); low
	// ones (grass, rubble beds, road and plot slabs) give way. It must also be WallSmallPropExtent across.
	constexpr double WallVisualBlockHeight = 150.0;
	// Visual blockers are gathered this far around home: the base ring and every annex stay well inside it.
	constexpr double WallVisualSearchRadius = WallAnnexRadius + WallHomeRadius;
	// Walls keep this far off craters, radixite pools and deposits (cm), so no piece touches a rim or a crystal.
	constexpr double WallKeepOutClearance = 100.0;
	// Map designers can mark any other actor as ground the walls keep off with this tag.
	const FName WallKeepOutTag(TEXT("RTSWallKeepOut"));
	// A piece sold standing returns this share of its points, like a sale by the player.
	constexpr float WallSellRefundShare = RTSSellRules::RefundFraction;
	// Gate choice: units pass gate C through an opening this wide (half, at scale 1) and need this much clear ground in
	// front of it and behind it. A gate on blocked ground costs far more than any lane, a blocked lane far more than
	// standing a long way from where the gate is wanted (cm).
	constexpr double WallGateOpeningHalfWidth = 375.0;
	constexpr double WallGateLaneDepth = 1200.0;
	constexpr double WallGateBlockedCost = 1000000.0;
	constexpr double WallGateLaneBlockedCost = 20000.0;
	// Blocked ground under a gate counts as this many straights when the ring looks for open ground; the giant gate more.
	constexpr int32 WallBlockedGateWeight = 3;
	constexpr int32 WallBlockedGiantWeight = 10;
	// Harvest gates: radixite and metal fields up to this far outside a ring want a gate where the harvesters' way to
	// them leaves it; fields closer together than the join distance count as one. A gate wanted toward a direction
	// moves to such a crossing within the snap distance; farther crossings get a gate of their own, up to the cap.
	constexpr double WallHarvestFieldReach = 15000.0;
	constexpr double WallHarvestFieldJoin = 3000.0;
	constexpr double WallHarvestGateSnap = 4000.0;
	// Gates a harvest crossing may add beyond the direction gates: none on the keep (its four gates), one on an annex, two
	// on the base ring. Every gate is a weak spot.
	constexpr int32 WallKeepExtraHarvestGates = 0;
	constexpr int32 WallAnnexExtraHarvestGates = 1;
	constexpr int32 WallBaseExtraHarvestGates = 2;
	// Two gates keep at least one wall slot between them (cm beyond their half spans, a little under one slot).
	constexpr double WallGateGap = 0.9 * SkirmishWallLayout::StraightPitch;
	// A gate direction is followed this far from the ring's middle to where it leaves the ring (far past any ring).
	constexpr double WallGateRayLength = 100000.0;
	// Grouping and annexes are given up after this many merges (a guard; a base has far fewer groups).
	constexpr int32 WallMaxGroupMerges = 64;
	// Wall prices are counted in quarter building points (wall units), so one point buys two straights. The component
	// keeps the change as wall credit (USkirmishWallComponent::M_WallCredit).
	constexpr int32 WallUnitsPerPoint = 4;
	struct FWallPieceCost
	{
		// Quarter building points.
		int32 Units = 2;
		float Seconds = 4.f;
	};
	// Owner ask 2026-12-13: more walls per point and faster. Half the earlier points and build times.
	FWallPieceCost Wall_GetCost(const ESkirmishWallPiece Kind)
	{
		switch (Kind)
		{
		case ESkirmishWallPiece::Corner:
		case ESkirmishWallPiece::InnerCorner:
			return {4, 5.f};
		case ESkirmishWallPiece::Gate:
			return {6, 6.f};
		case ESkirmishWallPiece::GiantGate:
			return {16, 12.f};
		case ESkirmishWallPiece::HalfStraight:
			return {1, 2.5f};
		case ESkirmishWallPiece::QuarterStraight:
			return {1, 1.5f};
		default:
			return {2, 4.f};
		}
	}
	/** Lower builds first: the giant gate, the gates, the corners, then the straights. */
	int32 Wall_GetBuildOrder(const ESkirmishWallPiece Kind)
	{
		switch (Kind)
		{
		case ESkirmishWallPiece::GiantGate:
			return 0;
		case ESkirmishWallPiece::Gate:
			return 1;
		case ESkirmishWallPiece::Corner:
		case ESkirmishWallPiece::InnerCorner:
			return 2;
		default:
			return 3;
		}
	}
	const TCHAR* Wall_GetKindName(const ESkirmishWallPiece Kind)
	{
		switch (Kind)
		{
		case ESkirmishWallPiece::FlagStraight:
			return TEXT("flag_straight");
		case ESkirmishWallPiece::Corner:
			return TEXT("corner");
		case ESkirmishWallPiece::InnerCorner:
			return TEXT("inner_corner");
		case ESkirmishWallPiece::Gate:
			return TEXT("gate");
		case ESkirmishWallPiece::GiantGate:
			return TEXT("giant_gate");
		case ESkirmishWallPiece::HalfStraight:
			return TEXT("half_straight");
		case ESkirmishWallPiece::QuarterStraight:
			return TEXT("quarter_straight");
		default:
			return TEXT("straight");
		}
	}
	bool Wall_IsGate(const ESkirmishWallPiece Kind)
	{
		return SkirmishWallLayout::GetIsGate(Kind);
	}

	bool Wall_IsStarted(const FSkirmishWallPieceState& Piece)
	{
		return Piece.Status == ESkirmishWallPieceStatus::Building || Piece.Status == ESkirmishWallPieceStatus::Standing;
	}

	/** @return Whether the piece's actor still stands: a living building, or a gate that is not wrecked. */
	bool Wall_IsActorAlive(AActor* Actor)
	{
		if (ABuildingExpansion* Building = Cast<ABuildingExpansion>(Actor))
		{
			return Building->IsUnitAlive();
		}
		AWallGate* Gate = Cast<AWallGate>(Actor);
		return IsValid(Gate) && Gate->IsUnitAlive() && Gate->GetGateState() != EWallGateState::Wrecked;
	}

	int32 Wall_GetBlockedWeight(const ESkirmishWallPiece Kind)
	{
		switch (Kind)
		{
		case ESkirmishWallPiece::GiantGate:
			return WallBlockedGiantWeight;
		case ESkirmishWallPiece::Gate:
			return WallBlockedGateWeight;
		default:
			return 1;
		}
	}

	/** @return The piece's place to the centimetre, its kind and its yaw: the key of the site cache. */
	FIntVector Wall_GetSiteKey(const FSkirmishWallPiecePlan& Piece)
	{
		constexpr int32 KindStride = 1000;
		constexpr float YawOffset = 180.f;
		return FIntVector(FMath::RoundToInt32(Piece.Pivot.X), FMath::RoundToInt32(Piece.Pivot.Y),
		                  static_cast<int32>(Piece.Kind) * KindStride + FMath::RoundToInt32(Piece.Yaw + YawOffset));
	}

	/** @return The ground units cross through the gate: one box in front of its opening, one behind. */
	TArray<FSkirmishWallBox> Wall_GetGateLanes(const FSkirmishWallPiecePlan& Gate)
	{
		TArray<FSkirmishWallBox> Lanes;
		const TArray<FSkirmishWallBox> Bodies = SkirmishWallLayout::GetPieceBoxes(Gate);
		if (Bodies.IsEmpty())
		{
			return Lanes;
		}
		// Gate C's body box runs along the walk (its local X): the lanes go across it, along the way out.
		const FSkirmishWallBox& Body = Bodies[0];
		for (const double Sign : {1.0, -1.0})
		{
			FSkirmishWallBox& Lane = Lanes.AddDefaulted_GetRef();
			Lane.AxisX = Gate.Outward;
			Lane.HalfExtent = FVector2D(WallGateLaneDepth * 0.5, WallGateOpeningHalfWidth * Gate.Scale);
			Lane.Centre = Body.Centre + Gate.Outward * (Sign * (Body.HalfExtent.Y + WallGateLaneDepth * 0.5));
		}
		return Lanes;
	}

	FVector2D Wall_GetGateMiddle(const FSkirmishWallPiecePlan& Gate)
	{
		return (Gate.InnerStart + Gate.InnerEnd) * 0.5;
	}

	/** @return Whether the two gates leave at least one wall slot between them. */
	bool Wall_AreGatesApart(const FSkirmishWallPiecePlan& First, const FSkirmishWallPiecePlan& Second)
	{
		const double HalfSpans = (FVector2D::Distance(First.InnerStart, First.InnerEnd) + FVector2D::Distance(Second.InnerStart, Second.InnerEnd)) * 0.5;
		return FVector2D::Distance(Wall_GetGateMiddle(First), Wall_GetGateMiddle(Second)) >= HalfSpans + WallGateGap;
	}

	/** Records the lattice edge of a started straight: no gate may replace it. */
	void Wall_AddStartedWallEdge(const FSkirmishWallPiecePlan& Plan, TSet<FIntVector>& InOutEdges)
	{
		if (Plan.Kind == ESkirmishWallPiece::Straight || Plan.Kind == ESkirmishWallPiece::FlagStraight)
		{
			InOutEdges.Add(FIntVector(Plan.EdgeStart.X, Plan.EdgeStart.Y, Plan.EdgeDir));
		}
	}

	/** @return Whether no started straight stands on the gate's slot (both slots for the giant gate). */
	bool Wall_IsGateSlotFree(const FSkirmishWallPiecePlan& Gate, const TSet<FIntVector>& StartedWallEdges)
	{
		const FVector2D Walk = SkirmishWallLayout::GetDirection(Gate.EdgeDir);
		const FIntPoint Step(FMath::RoundToInt32(Walk.X), FMath::RoundToInt32(Walk.Y));
		const int32 Slots = Gate.Kind == ESkirmishWallPiece::GiantGate ? 2 : 1;
		for (int32 Slot = 0; Slot < Slots; ++Slot)
		{
			const FIntPoint Edge = Gate.EdgeStart + Step * Slot;
			if (StartedWallEdges.Contains(FIntVector(Edge.X, Edge.Y, Gate.EdgeDir)))
			{
				return false;
			}
		}
		return true;
	}

	/** @return The outward grid direction (0 +X, 1 +Y, 2 -X, 3 -Y) closest to the direction. */
	int32 Wall_GetAxisSide(const FVector2D& Direction)
	{
		if (FMath::Abs(Direction.X) >= FMath::Abs(Direction.Y))
		{
			return Direction.X >= 0.0 ? 0 : 2;
		}
		return Direction.Y >= 0.0 ? 1 : 3;
	}

	/**
	 * @return Where the gate directions start: the middle of what the ring first enclosed, or the cell nearest it when an
	 * L-shaped ring leaves that outside.
	 */
	FVector2D Wall_GetRingMiddle(const FSkirmishWallRing& Ring)
	{
		if (SkirmishWallLayout::GetIsInside(Ring, Ring.Centre))
		{
			return Ring.Centre;
		}
		FVector2D Best = Ring.Centre;
		double BestDistance = TNumericLimits<double>::Max();
		for (const FIntPoint& Cell : Ring.Cells)
		{
			const FVector2D CellMiddle = Ring.Origin + (FVector2D(Cell.X, Cell.Y) + FVector2D(0.5, 0.5)) * SkirmishWallLayout::StraightPitch;
			if (FVector2D::DistSquared(CellMiddle, Ring.Centre) < BestDistance)
			{
				BestDistance = FVector2D::DistSquared(CellMiddle, Ring.Centre);
				Best = CellMiddle;
			}
		}
		return Best;
	}

	/** Removes the target of that kind nearest the point: a started gate already serves it. */
	void Wall_TakeNearestTarget(TArray<TPair<FVector2D, bool>>& InOutTargets, const FVector2D& Point, const bool bGiant)
	{
		int32 Nearest = INDEX_NONE;
		for (int32 Index = 0; Index < InOutTargets.Num(); ++Index)
		{
			const bool bCloser = Nearest == INDEX_NONE
				|| FVector2D::DistSquared(InOutTargets[Index].Key, Point) < FVector2D::DistSquared(InOutTargets[Nearest].Key, Point);
			Nearest = InOutTargets[Index].Value == bGiant && bCloser ? Index : Nearest;
		}
		if (Nearest != INDEX_NONE)
		{
			InOutTargets.RemoveAt(Nearest);
		}
	}

	/**
	 * Moves the nearest direction gate within WallHarvestGateSnap of each harvest crossing onto it; a crossing farther
	 * from all of them gets a gate of its own, at most MaxExtraGates of them.
	 */
	void Wall_AddHarvestTargets(const TArray<FSkirmishWallHarvestCrossing>& Crossings, const int32 MaxExtraGates,
	                            TArray<TPair<FVector2D, bool>>& InOutTargets)
	{
		int32 ExtraGates = 0;
		TArray<bool> Snapped;
		Snapped.Init(false, InOutTargets.Num());
		for (const FSkirmishWallHarvestCrossing& Crossing : Crossings)
		{
			int32 Nearest = INDEX_NONE;
			for (int32 Index = 0; Index < InOutTargets.Num(); ++Index)
			{
				const bool bFree = not InOutTargets[Index].Value && not Snapped[Index];
				const double Distance = FVector2D::Distance(InOutTargets[Index].Key, Crossing.Point);
				const bool bCloser = Nearest == INDEX_NONE || Distance < FVector2D::Distance(InOutTargets[Nearest].Key, Crossing.Point);
				Nearest = bFree && Distance <= WallHarvestGateSnap && bCloser ? Index : Nearest;
			}
			if (Nearest != INDEX_NONE)
			{
				InOutTargets[Nearest].Key = Crossing.Point;
				Snapped[Nearest] = true;
				continue;
			}
			if (ExtraGates < MaxExtraGates)
			{
				InOutTargets.Add({Crossing.Point, false});
				Snapped.Add(true);
				++ExtraGates;
			}
		}
	}

	/** @return The clear distance between two boxes (0 when they touch or overlap). */
	double Wall_GetBoxGap(const FBox2D& First, const FBox2D& Second)
	{
		const double GapX = FMath::Max3(0.0, First.Min.X - Second.Max.X, Second.Min.X - First.Max.X);
		const double GapY = FMath::Max3(0.0, First.Min.Y - Second.Max.Y, Second.Min.Y - First.Max.Y);
		return FMath::Sqrt(GapX * GapX + GapY * GapY);
	}

	bool Wall_IsHarvestedResource(const ERTSResourceType Type)
	{
		return Type == ERTSResourceType::Resource_Radixite || Type == ERTSResourceType::Resource_Metal;
	}

	/** Adds the point to the field group within WallHarvestFieldJoin of it (moving its middle), or starts a group. */
	void Wall_AddToFieldGroup(const FVector2D& Point, TArray<FVector2D>& InOutMiddles, TArray<int32>& InOutCounts)
	{
		for (int32 Index = 0; Index < InOutMiddles.Num(); ++Index)
		{
			if (FVector2D::Distance(InOutMiddles[Index], Point) <= WallHarvestFieldJoin)
			{
				InOutMiddles[Index] = (InOutMiddles[Index] * InOutCounts[Index] + Point) / (InOutCounts[Index] + 1);
				++InOutCounts[Index];
				return;
			}
		}
		InOutMiddles.Add(Point);
		InOutCounts.Add(1);
	}

	/**
	 * @return Whether nothing of the annex is started yet and too much of it stands on blocked ground (a trench line
	 * reserved later, a building): then it is given up rather than left as a broken ring.
	 */
	bool Wall_IsAnnexToGiveUp(const FSkirmishWallRingState& Annex)
	{
		int32 Blocked = 0;
		for (const FSkirmishWallPieceState& Piece : Annex.Pieces)
		{
			if (Wall_IsStarted(Piece))
			{
				return false;
			}
			Blocked += Piece.Status == ESkirmishWallPieceStatus::Blocked ? Wall_GetBlockedWeight(Piece.Plan.Kind) : 0;
		}
		return Blocked > WallAnnexMaxBlockedShare * Annex.Pieces.Num();
	}

	/** Buildings that stand close together: their boxes and the box round them all. */
	struct FWallGroup
	{
		FSkirmishWallContain Contain;
		int32 Buildings = 0;
		bool bHasCoreSeed = false;
	};

	int32 Wall_FindGroupNear(const TArray<FWallGroup>& Groups, const int32 Index, const double JoinGap)
	{
		for (int32 Other = Index + 1; Other < Groups.Num(); ++Other)
		{
			if (Wall_GetBoxGap(Groups[Index].Contain.Bounds, Groups[Other].Contain.Bounds) <= JoinGap)
			{
				return Other;
			}
		}
		return INDEX_NONE;
	}

	/** @return Whether two groups closer than JoinGap were merged into one. */
	bool Wall_MergeOneGroupPair(TArray<FWallGroup>& Groups, const double JoinGap)
	{
		for (int32 Index = 0; Index < Groups.Num(); ++Index)
		{
			const int32 Near = Wall_FindGroupNear(Groups, Index, JoinGap);
			if (Near == INDEX_NONE)
			{
				continue;
			}
			Groups[Index].Contain.Add(Groups[Near].Contain);
			Groups[Index].Buildings += Groups[Near].Buildings;
			Groups[Index].bHasCoreSeed |= Groups[Near].bHasCoreSeed;
			Groups.RemoveAtSwap(Near);
			return true;
		}
		return false;
	}

	/** @return The group at home; when no building stands there, the group with the most buildings. */
	int32 Wall_FindCoreGroup(const TArray<FWallGroup>& Groups)
	{
		const int32 Seeded = Groups.IndexOfByPredicate([](const FWallGroup& Group) { return Group.bHasCoreSeed && Group.Buildings > 0; });
		if (Seeded != INDEX_NONE)
		{
			return Seeded;
		}
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Groups.Num(); ++Index)
		{
			if (Best == INDEX_NONE || Groups[Index].Buildings > Groups[Best].Buildings)
			{
				Best = Index;
			}
		}
		return Best;
	}

	/** @return Whether two oriented boxes on the ground overlap (separating axis test). */
	bool Wall_DoBoxesOverlap(const FSkirmishWallBox& First, const FSkirmishWallBox& Second)
	{
		const FVector2D Axes[] = {
			First.AxisX, FVector2D(-First.AxisX.Y, First.AxisX.X), Second.AxisX, FVector2D(-Second.AxisX.Y, Second.AxisX.X)
		};
		const FVector2D Between = Second.Centre - First.Centre;
		for (const FVector2D& Axis : Axes)
		{
			const auto Reach = [&Axis](const FSkirmishWallBox& Box)
			{
				const FVector2D AxisY(-Box.AxisX.Y, Box.AxisX.X);
				return Box.HalfExtent.X * FMath::Abs(FVector2D::DotProduct(Box.AxisX, Axis))
					+ Box.HalfExtent.Y * FMath::Abs(FVector2D::DotProduct(AxisY, Axis));
			};
			if (FMath::Abs(FVector2D::DotProduct(Between, Axis)) > Reach(First) + Reach(Second))
			{
				return false;
			}
		}
		return true;
	}

	void Wall_AddBoxCorners(const FTransform& Transform, const FVector2D& LocalCentre, const FVector2D& HalfExtent,
	                        const float GridYaw, FBox2D& InOutGridBox)
	{
		for (const double X : {-1.0, 1.0})
		{
			for (const double Y : {-1.0, 1.0})
			{
				const FVector Local(LocalCentre.X + X * HalfExtent.X, LocalCentre.Y + Y * HalfExtent.Y, 0.0);
				const FVector World = Transform.TransformPosition(Local);
				InOutGridBox += SkirmishWallLayout::WorldToGrid(FVector2D(World), GridYaw);
			}
		}
	}

	/** @return Whether the actor is a ring piece or part of one (a gate's nav blockers are child actors of the gate). */
	bool Wall_IsOwnPiece(const AActor& Actor)
	{
		for (const AActor* Part = &Actor; Part != nullptr; Part = Part->GetParentActor() ? Part->GetParentActor() : Part->GetAttachParentActor())
		{
			if (Part->ActorHasTag(SkirmishWalls::WallPieceTag))
			{
				return true;
			}
		}
		return false;
	}

	/** @return The building's footprint corners in the grid frame, from the planner's recipe or its colliding parts. */
	void Wall_AddBuildingFootprint(const ABuildingExpansion& Building, const float GridYaw, FBox2D& InOutGridBox)
	{
		FVector2D HalfExtent;
		FVector2D Offset;
		bool bFacesThreat = false;
		if (USkirmishConstructionComponent::GetRecipeFootprint(Building.GetBuildingExpansionType(), HalfExtent, Offset, bFacesThreat))
		{
			Wall_AddBoxCorners(Building.GetActorTransform(), Offset, HalfExtent, GridYaw, InOutGridBox);
			return;
		}
		const FBox Bounds = Building.GetComponentsBoundingBox(false);
		if (not Bounds.IsValid)
		{
			return;
		}
		Wall_AddBoxCorners(FTransform::Identity, FVector2D(Bounds.GetCenter()), FVector2D(Bounds.GetExtent()), GridYaw,
		                   InOutGridBox);
	}

	/**
	 * @return Whether what the probe touched is too big to give way to the wall. A ruin is built from many small parts:
	 * its size is the whole actor's, not the part's. Instanced meshes (foliage, rubble) count by the touched instance.
	 */
	bool Wall_GetIsLargeBlocker(const AActor& Actor, const UPrimitiveComponent& Component, const int32 InstanceIndex)
	{
		if (const UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(&Component))
		{
			FTransform InstanceTransform;
			if (not IsValid(Instances->GetStaticMesh()) || not Instances->GetInstanceTransform(InstanceIndex, InstanceTransform, true))
			{
				return false;
			}
			const FVector Extent = Instances->GetStaticMesh()->GetBounds().BoxExtent * InstanceTransform.GetScale3D().GetAbs();
			return FVector2D(Extent).GetMax() >= WallSmallPropExtent;
		}
		if (FVector2D(Component.Bounds.BoxExtent).GetMax() >= WallSmallPropExtent)
		{
			return true;
		}
		const FBox ActorBounds = Actor.GetComponentsBoundingBox(false);
		return ActorBounds.IsValid && FVector2D(ActorBounds.GetExtent()).GetMax() >= WallSmallPropExtent;
	}

	/** @return Whether a box this size is a ruin heap or facade a wall must not cut through, not grass or a slab. */
	bool Wall_GetIsTallVisual(const FBox& Box)
	{
		return Box.GetSize().Z >= WallVisualBlockHeight && FVector2D(Box.GetExtent()).GetMax() >= WallSmallPropExtent;
	}

	/** Adds the world boxes of a mesh without collision (each instance of an instanced one) that are tall visuals. */
	template <typename TBlocker>
	void Wall_AddVisualBlockerBoxes(const AActor& Actor, const UStaticMeshComponent& Mesh, const FVector& Home,
	                                TArray<TBlocker>& OutBlockers)
	{
		if (Mesh.GetCollisionEnabled() != ECollisionEnabled::NoCollision || not Mesh.IsVisible() || not IsValid(Mesh.GetStaticMesh())
			|| Mesh.IsA<USplineMeshComponent>())
		{
			return;
		}
		const FBox MeshBox = Mesh.GetStaticMesh()->GetBoundingBox();
		const UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(&Mesh);
		if (not Instances)
		{
			const FBox World = MeshBox.TransformBy(Mesh.GetComponentTransform());
			if (Wall_GetIsTallVisual(World))
			{
				OutBlockers.Add({World, Actor.GetName() + TEXT(".") + Mesh.GetStaticMesh()->GetName()});
			}
			return;
		}
		for (int32 Index = 0; Index < Instances->GetInstanceCount(); ++Index)
		{
			FTransform Transform;
			if (not Instances->GetInstanceTransform(Index, Transform, true)
				|| FVector::Dist2D(Transform.GetLocation(), Home) > WallVisualSearchRadius)
			{
				continue;
			}
			const FBox World = MeshBox.TransformBy(Transform);
			if (Wall_GetIsTallVisual(World))
			{
				OutBlockers.Add({World, Actor.GetName() + TEXT(".") + Mesh.GetStaticMesh()->GetName()});
			}
		}
	}

	/**
	 * @return Whether the actor is ground no wall may cover: a resource deposit or crystal, a radixite pool, a crater
	 * (craters by class name, as they stand when the walls first look), or anything tagged WallKeepOutTag.
	 */
	bool Wall_GetIsKeepOutActor(const AActor& Actor)
	{
		if (Actor.IsA<ACPPResourceMaster>() || Actor.ActorHasTag(WallKeepOutTag)
			|| IsValid(Actor.FindComponentByClass<URadixitePoolCrystalsComponent>()))
		{
			return true;
		}
		return Actor.GetClass()->GetName().Contains(TEXT("Crater"));
	}

	/**
	 * @return The world boxes of the actor's visible static meshes, collision or not (a crater's bowl is drawn only), one
	 * per mesh: a crater's rim pieces each keep their own box, so the wall may come up to the rim but not onto it.
	 */
	TArray<FBox> Wall_GetVisibleMeshBoxes(const AActor& Actor)
	{
		TArray<FBox> Boxes;
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->IsVisible() && IsValid(Mesh->GetStaticMesh()))
			{
				Boxes.Add(Mesh->Bounds.GetBox());
			}
		}
		return Boxes;
	}

	/** @return Whether the building is a pit, bunker or gun position: those may stand out in front of the wall. */
	bool Wall_IsForwardDefense(const ABuildingExpansion& Building)
	{
		FVector2D HalfExtent;
		FVector2D Offset;
		bool bFacesThreat = false;
		return USkirmishConstructionComponent::GetRecipeFootprint(Building.GetBuildingExpansionType(), HalfExtent, Offset,
		                                                          bFacesThreat) && bFacesThreat;
	}

	/** @return Whether the walls enclose the building: one of the player's base buildings near home, not a wall piece,
	 * a forward defence or an outpost. */
	bool Wall_IsEnclosedBuilding(ABuildingExpansion& Building, const int32 Player, const FVector& Home)
	{
		const bool bOwn = Building.IsUnitAlive() && FRTSPlayers::GetOwningPlayerOfActor(&Building) == Player;
		// Outposts are left open: the defense lines dig a trench ring around each one, on the ground an annex would need.
		return bOwn && not Wall_IsOwnPiece(Building) && not Wall_IsForwardDefense(Building)
			&& not Building.ActorHasTag(SkirmishConstruction::OutpostTag)
			&& FVector::Dist2D(Building.GetActorLocation(), Home) <= WallAnnexRadius;
	}

	/** @return The building's footprint and the lane its units leave by, in the grid frame. */
	FBox2D Wall_GetBuildingBox(const ABuildingExpansion& Building, const float GridYaw)
	{
		FBox2D Box(ForceInit);
		Wall_AddBuildingFootprint(Building, GridYaw, Box);
		if (const TOptional<SkirmishSiteChecks::FTrainingExitPose> Exit = SkirmishSiteChecks::FindBuiltTrainingExit(Building))
		{
			// Units come out on this lane; it stays inside, so they never face the wall at the door.
			const SkirmishSiteChecks::FExitLane Lane = SkirmishSiteChecks::MakeExitLane(Exit->Transform, Exit->bVehicle);
			Wall_AddBoxCorners(Lane.ToTransform(0.0), FVector2D::ZeroVector, FVector2D(Lane.HalfLength, Lane.HalfWidth),
			                   GridYaw, Box);
		}
		return Box;
	}
}

USkirmishWallComponent::USkirmishWallComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	M_Base.Name = TEXT("base");
	M_Keep.Name = TEXT("keep");
}

TArray<FSkirmishWallRingState*> USkirmishWallComponent::GetAllRings()
{
	TArray<FSkirmishWallRingState*> Rings{&M_Keep, &M_Base};
	for (FSkirmishWallRingState& Annex : M_Annexes)
	{
		Rings.Add(&Annex);
	}
	return Rings;
}

TArray<const FSkirmishWallRingState*> USkirmishWallComponent::GetAllRings() const
{
	TArray<const FSkirmishWallRingState*> Rings{&M_Keep, &M_Base};
	for (const FSkirmishWallRingState& Annex : M_Annexes)
	{
		Rings.Add(&Annex);
	}
	return Rings;
}

void USkirmishWallComponent::BeginPlay()
{
	Super::BeginPlay();
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Controller) || Controller->GetIsStrikeDivision() || not IsValid(GetWorld()))
	{
		return;
	}
	// Tests: a smaller gap splits the base into more groups, so annexes can be pictured on any map.
	FParse::Value(FCommandLine::Get(), TEXT("SkirmishWallGroupGap="), M_GroupJoinGap);
	// Tests: the outer ring and its annexes come back for pictures of them.
	bM_BuildBaseRing |= FParse::Param(FCommandLine::Get(), TEXT("SkirmishWallBaseRing"));
	GetWorld()->GetTimerManager().SetTimer(M_ThinkTimer, this, &USkirmishWallComponent::Think, SkirmishWallComponentFilePrivate::WallThinkInterval, true,
	                                       SkirmishWallComponentFilePrivate::WallThinkInterval);
}

void USkirmishWallComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishWallComponent::Think()
{
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UEnemyStrategicAIComponent* Economy = IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
	if (not IsValid(Economy) || not IsValid(GetWorld()))
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	CacheVisualBlockers();
	UpdateSales();
	for (FSkirmishWallRingState* const Ring : GetAllRings())
	{
		UpdateConstruction(*Ring, Now);
		NoteGateOpenings(*Ring);
	}
	if (Now >= M_NextReplanTime)
	{
		M_NextReplanTime = Now + SkirmishWallComponentFilePrivate::WallReplanInterval;
		// The keep first: the base ring contains it. The base ring plans the annexes.
		ThinkKeepRing(*Controller);
		ThinkBaseRing(*Controller);
		// Something built or found since (a pit, a deposit) can block a piece late: such walls move out too.
		ReviewBlockedRings(Now);
	}
	StartPlannedPieces(*Controller, *Economy, Now);
	UpdateTurrets(*Controller, *Economy, Now);
}

void USkirmishWallComponent::ThinkBaseRing(const ASkirmishEnemyController& Controller)
{
	// Without the base ring there are no annexes either: they are planned around it.
	if (not bM_BuildBaseRing)
	{
		return;
	}
	if (not M_Base.bHasRing && GetConstructedBuildingCount(Controller) < M_MinBuildingsBeforeRing)
	{
		return;
	}
	FSkirmishWallFootprints Footprints;
	if (not CollectFootprints(Controller, Footprints))
	{
		return;
	}
	FSkirmishWallContain Core;
	TArray<FSkirmishWallContain> AnnexGroups;
	SplitCoreAndAnnexes(Controller, Footprints, Core, AnnexGroups);
	if (M_Base.bHasRing)
	{
		GrowRingIfNeeded(M_Base, Core, M_InnerMargin);
	}
	else
	{
		PlanFirstRing(M_Base, GetEnemyDirection(Controller), Core, ESkirmishWallRingStyle::Base, M_InnerMargin);
	}
	// The base ring may have moved walls off blocked ground: a group it now crowds joins it before the annexes.
	SplitCoreAndAnnexes(Controller, Footprints, Core, AnnexGroups);
	GrowRingIfNeeded(M_Base, Core, M_InnerMargin);
	ThinkAnnexRings(AnnexGroups);
}

void USkirmishWallComponent::ThinkKeepRing(const ASkirmishEnemyController& Controller)
{
	const AActor* HQ = FindDeployedHQ(Controller);
	if (not IsValid(HQ))
	{
		if (M_Keep.bHasRing)
		{
			ClearRing(M_Keep, TEXT("hq_gone"));
		}
		return;
	}
	constexpr float GridYaw = 0.f;
	FBox2D HQBox(ForceInit);
	const FBox Bounds = HQ->GetComponentsBoundingBox(false);
	SkirmishWallComponentFilePrivate::Wall_AddBoxCorners(FTransform::Identity, FVector2D(Bounds.GetCenter()), FVector2D(Bounds.GetExtent()), GridYaw, HQBox);
	FSkirmishWallContain Contain;
	Contain.Add(HQBox);
	if (const TOptional<SkirmishSiteChecks::FTrainingExitPose> Exit = SkirmishSiteChecks::FindBuiltTrainingExit(*HQ))
	{
		const SkirmishSiteChecks::FExitLane Lane = SkirmishSiteChecks::MakeExitLane(Exit->Transform, Exit->bVehicle);
		FBox2D LaneBox(ForceInit);
		SkirmishWallComponentFilePrivate::Wall_AddBoxCorners(Lane.ToTransform(0.0), FVector2D::ZeroVector, FVector2D(Lane.HalfLength, Lane.HalfWidth), GridYaw,
		                   LaneBox);
		Contain.Add(LaneBox);
	}
	AddBuildingsOnKeepLine(Controller, Contain);
	if (M_Keep.bHasRing)
	{
		const bool bHQStillInside = SkirmishWallLayout::GetIsInside(M_Keep.Ring, HQBox.Min)
			&& SkirmishWallLayout::GetIsInside(M_Keep.Ring, HQBox.Max);
		if (bHQStillInside)
		{
			GrowRingIfNeeded(M_Keep, Contain, M_KeepMargin);
			return;
		}
		// The HQ packed up and set down elsewhere: its old keep goes, a new one is planned around it.
		ClearRing(M_Keep, TEXT("hq_moved"));
	}
	PlanFirstRing(M_Keep, GetEnemyDirection(Controller), Contain, ESkirmishWallRingStyle::Keep, M_KeepMargin);
}

void USkirmishWallComponent::AddBuildingsOnKeepLine(const ASkirmishEnemyController& Controller,
                                                    FSkirmishWallContain& InOutContain) const
{
	FSkirmishWallFootprints Footprints;
	CollectFootprints(Controller, Footprints);
	for (int32 Pass = 0; Pass < SkirmishWallComponentFilePrivate::WallKeepAbsorbPasses; ++Pass)
	{
		const FBox2D Reach = InOutContain.Bounds.ExpandBy(M_KeepMargin + SkirmishWallComponentFilePrivate::WallKeepLineReach);
		bool bGrew = false;
		for (const FBox2D& Box : Footprints.Buildings)
		{
			if (Reach.Intersect(Box) && not InOutContain.Boxes.Contains(Box))
			{
				InOutContain.Add(Box);
				bGrew = true;
			}
		}
		if (not bGrew)
		{
			return;
		}
	}
}

int32 USkirmishWallComponent::GetConstructedBuildingCount(const ASkirmishEnemyController& Controller) const
{
	const USkirmishConstructionComponent* Construction = Controller.FindComponentByClass<USkirmishConstructionComponent>();
	return IsValid(Construction) ? Construction->GetConstructedBuildingCount() : 0;
}

#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent_FindDeployedHQ.inl"
bool USkirmishWallComponent::CollectFootprints(const ASkirmishEnemyController& Controller,
                                               FSkirmishWallFootprints& OutFootprints) const
{
	const int32 Player = Controller.GetControlledPlayer();
	const FVector Home = Controller.GetActorLocation();
	constexpr float GridYaw = 0.f;
	OutFootprints = FSkirmishWallFootprints();
	OutFootprints.CoreSeed += FVector2D(Home);
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (SkirmishWallComponentFilePrivate::Wall_IsEnclosedBuilding(**Building, Player, Home))
		{
			OutFootprints.Buildings.Add(SkirmishWallComponentFilePrivate::Wall_GetBuildingBox(**Building, GridYaw));
		}
	}
	if (const AActor* HQ = FindDeployedHQ(Controller))
	{
		const FBox Bounds = HQ->GetComponentsBoundingBox(false);
		SkirmishWallComponentFilePrivate::Wall_AddBoxCorners(FTransform::Identity, FVector2D(Bounds.GetCenter()), FVector2D(Bounds.GetExtent()), GridYaw,
		                   OutFootprints.CoreSeed);
	}
	// The keep stands inside the base ring with room to walk round it.
	for (const FSkirmishWallPieceState& Piece : M_Keep.Pieces)
	{
		for (const FSkirmishWallBox& Box : SkirmishWallLayout::GetPieceBoxes(Piece.Plan))
		{
			const FTransform BoxTransform(FQuat(FVector::UpVector, FMath::Atan2(Box.AxisX.Y, Box.AxisX.X)), FVector(Box.Centre, 0.0));
			SkirmishWallComponentFilePrivate::Wall_AddBoxCorners(BoxTransform, FVector2D::ZeroVector, Box.HalfExtent, GridYaw, OutFootprints.CoreSeed);
		}
	}
	return not OutFootprints.Buildings.IsEmpty();
}

void USkirmishWallComponent::SplitCoreAndAnnexes(const ASkirmishEnemyController& Controller,
                                                 const FSkirmishWallFootprints& Footprints, FSkirmishWallContain& OutCore,
                                                 TArray<FSkirmishWallContain>& OutAnnexes) const
{
	TArray<SkirmishWallComponentFilePrivate::FWallGroup> Groups;
	for (const FBox2D& Box : Footprints.Buildings)
	{
		SkirmishWallComponentFilePrivate::FWallGroup& Group = Groups.AddDefaulted_GetRef();
		Group.Contain.Add(Box);
		Group.Buildings = 1;
	}
	SkirmishWallComponentFilePrivate::FWallGroup& Seed = Groups.AddDefaulted_GetRef();
	Seed.Contain.Add(Footprints.CoreSeed);
	Seed.bHasCoreSeed = true;
	for (int32 Merge = 0; Merge < SkirmishWallComponentFilePrivate::WallMaxGroupMerges && SkirmishWallComponentFilePrivate::Wall_MergeOneGroupPair(Groups, M_GroupJoinGap); ++Merge)
	{
	}
	const int32 CoreIndex = SkirmishWallComponentFilePrivate::Wall_FindCoreGroup(Groups);
	OutCore = Groups[CoreIndex].Contain;
	OutAnnexes.Reset();
	for (int32 Index = 0; Index < Groups.Num(); ++Index)
	{
		if (Index != CoreIndex && Groups[Index].Buildings > 0)
		{
			OutAnnexes.Add(Groups[Index].Contain);
		}
	}
	for (int32 Merge = 0; Merge < SkirmishWallComponentFilePrivate::WallMaxGroupMerges; ++Merge)
	{
		if (not AbsorbCrowdingAnnex(Controller, OutCore, OutAnnexes) && not MergeCrowdedAnnexPair(Controller, OutCore, OutAnnexes))
		{
			break;
		}
	}
	OutAnnexes.Sort([](const FSkirmishWallContain& First, const FSkirmishWallContain& Second)
	{
		return First.Bounds.GetArea() > Second.Bounds.GetArea();
	});
	if (OutAnnexes.Num() > M_MaxAnnexes)
	{
		OutAnnexes.SetNum(M_MaxAnnexes);
	}
}

bool USkirmishWallComponent::AbsorbCrowdingAnnex(const ASkirmishEnemyController& Controller, FSkirmishWallContain& InOutCore,
                                                 TArray<FSkirmishWallContain>& InOutAnnexes) const
{
	const FBox2D BaseRect = GetPlannedBaseRect(Controller, InOutCore);
	for (int32 Index = 0; Index < InOutAnnexes.Num(); ++Index)
	{
		if (SkirmishWallComponentFilePrivate::Wall_GetBoxGap(GetPlannedAnnexRect(InOutAnnexes[Index], BaseRect.GetCenter()), BaseRect) < M_RingSpacing)
		{
			InOutCore.Add(InOutAnnexes[Index]);
			InOutAnnexes.RemoveAtSwap(Index);
			return true;
		}
	}
	return false;
}

bool USkirmishWallComponent::MergeCrowdedAnnexPair(const ASkirmishEnemyController& Controller, const FSkirmishWallContain& Core,
                                                   TArray<FSkirmishWallContain>& InOutAnnexes) const
{
	const FVector2D BaseCentre = GetPlannedBaseRect(Controller, Core).GetCenter();
	TArray<FBox2D> Rects;
	for (const FSkirmishWallContain& Group : InOutAnnexes)
	{
		Rects.Add(GetPlannedAnnexRect(Group, BaseCentre));
	}
	for (int32 Index = 0; Index < Rects.Num(); ++Index)
	{
		for (int32 Near = Index + 1; Near < Rects.Num(); ++Near)
		{
			if (SkirmishWallComponentFilePrivate::Wall_GetBoxGap(Rects[Near], Rects[Index]) < M_RingSpacing)
			{
				InOutAnnexes[Index].Add(InOutAnnexes[Near]);
				InOutAnnexes.RemoveAtSwap(Near);
				return true;
			}
		}
	}
	return false;
}

FBox2D USkirmishWallComponent::GetPlannedBaseRect(const ASkirmishEnemyController& Controller,
                                                  const FSkirmishWallContain& Core) const
{
	if (M_Base.bHasRing)
	{
		FSkirmishWallRing Grown = M_Base.Ring;
		SkirmishWallLayout::GrowRing(Grown, Core, M_InnerMargin);
		return SkirmishWallLayout::GetInnerRect(Grown);
	}
	return SkirmishWallLayout::GetInnerRect(SkirmishWallLayout::MakeRing(Core, GetEnemyDirection(Controller), M_InnerMargin));
}

FBox2D USkirmishWallComponent::GetPlannedAnnexRect(const FSkirmishWallContain& Contain, const FVector2D& BaseCentre) const
{
	const int32 Existing = FindAnnexFor(Contain.Bounds);
	if (Existing != INDEX_NONE)
	{
		FSkirmishWallRing Grown = M_Annexes[Existing].Ring;
		SkirmishWallLayout::GrowRing(Grown, Contain, M_AnnexMargin);
		return SkirmishWallLayout::GetInnerRect(Grown);
	}
	return SkirmishWallLayout::GetInnerRect(SkirmishWallLayout::MakeRing(Contain, BaseCentre - Contain.Bounds.GetCenter(),
	                                                                     M_AnnexMargin, ESkirmishWallRingStyle::Annex));
}

int32 USkirmishWallComponent::FindAnnexFor(const FBox2D& Box) const
{
	const FBox2D Reach = Box.ExpandBy(M_AnnexMargin);
	return M_Annexes.IndexOfByPredicate([&Reach](const FSkirmishWallRingState& Annex)
	{
		return Annex.bHasRing && SkirmishWallLayout::GetInnerRect(Annex.Ring).Intersect(Reach);
	});
}

void USkirmishWallComponent::ThinkAnnexRings(const TArray<FSkirmishWallContain>& AnnexGroups)
{
	if (not M_Base.bHasRing)
	{
		return;
	}
	TArray<bool> Kept;
	Kept.Init(false, M_Annexes.Num());
	TArray<FSkirmishWallContain> NewGroups;
	TArray<FBox2D> KeptBoxes;
	KeptBoxes.Init(FBox2D(ForceInit), M_Annexes.Num());
	for (const FSkirmishWallContain& Group : AnnexGroups)
	{
		const int32 Existing = FindAnnexFor(Group.Bounds);
		if (Existing == INDEX_NONE)
		{
			NewGroups.Add(Group);
			continue;
		}
		Kept[Existing] = true;
		KeptBoxes[Existing] = Group.Bounds;
		GrowRingIfNeeded(M_Annexes[Existing], Group, M_AnnexMargin);
	}
	for (int32 Index = M_Annexes.Num() - 1; Index >= 0; --Index)
	{
		if (Kept[Index] && SkirmishWallComponentFilePrivate::Wall_IsAnnexToGiveUp(M_Annexes[Index]))
		{
			ClearRing(M_Annexes[Index], TEXT("annex_skip_blocked"));
			M_Annexes.RemoveAt(Index);
			M_SkippedAnnexBoxes.Add(KeptBoxes[Index]);
			continue;
		}
		if (not Kept[Index])
		{
			// Its buildings joined the base ring, or are gone.
			ClearRing(M_Annexes[Index], TEXT("annex_gone"));
			M_Annexes.RemoveAt(Index);
		}
	}
	for (const FSkirmishWallContain& Group : NewGroups)
	{
		if (GetIsSkippedAnnex(Group.Bounds))
		{
			continue;
		}
		FSkirmishWallRingState& Annex = M_Annexes.AddDefaulted_GetRef();
		Annex.Name = FString::Printf(TEXT("annex%d"), M_NextAnnexId++);
		// The annex's front gate looks toward its harvested field, else toward the base ring; the back gate opposite.
		const int32 Blocked = PlanFirstRing(Annex, GetAnnexFrontDirection(Group.Bounds), Group, ESkirmishWallRingStyle::Annex,
		                                    M_AnnexMargin);
		if (Blocked > SkirmishWallComponentFilePrivate::WallAnnexMaxBlockedShare * Annex.Pieces.Num())
		{
			// Retried only once its buildings spread beyond this box.
			ClearRing(Annex, TEXT("annex_skip_blocked"));
			M_Annexes.Pop();
			M_SkippedAnnexBoxes.Add(Group.Bounds);
		}
	}
}

FVector2D USkirmishWallComponent::GetEnemyDirection(const ASkirmishEnemyController& Controller) const
{
	const FVector Home = Controller.GetActorLocation();
	const int32 Player = Controller.GetControlledPlayer();
	TOptional<FVector> Nearest;
	const auto Consider = [&Nearest, &Home](const FVector& Start)
	{
		if (not Nearest.IsSet() || FVector::DistSquared2D(Start, Home) < FVector::DistSquared2D(Nearest.GetValue(), Home))
		{
			Nearest = Start;
		}
	};
	for (TActorIterator<ASkirmishEnemyController> Other(GetWorld()); Other; ++Other)
	{
		if (*Other != &Controller && FRTSPlayers::AreHostile(Player, Other->GetControlledPlayer()))
		{
			Consider(Other->GetActorLocation());
		}
	}
	FVector HumanHQ;
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		const auto Origins = FCoopEnemyPolicy::Active->DefenceOrigins();
		for (const FVector& Origin : Origins)
		{
			Consider(Origin);
		}
	}
	else if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) && FEnemyAttackRoute::FindPlayerHQLocation(&Controller, HumanHQ))
	{
		Consider(HumanHQ);
	}
	return Nearest.IsSet() ? FVector2D(Nearest.GetValue() - Home).GetSafeNormal() : FVector2D(1.0, 0.0);
}

int32 USkirmishWallComponent::PlanFirstRing(FSkirmishWallRingState& State, const FVector2D& FrontDirection,
                                            const FSkirmishWallContain& Contain, const ESkirmishWallRingStyle Style,
                                            const float Margin)
{
	State.Ring = SkirmishWallLayout::MakeRing(Contain, FrontDirection, Margin, Style);
	State.bHasRing = not State.Ring.Cells.IsEmpty();
	if (not State.bHasRing)
	{
		return 0;
	}
	SetRingGroundZ(State, SkirmishWallLayout::LayoutRing(State.Ring));
	const int32 Blocked = ImproveOutline(State);
	// Walls moved off blocked ground stand on other ground: the ring's height is taken again from where it now stands.
	State.GroundZ.Reset();
	SetRingGroundZ(State, SkirmishWallLayout::LayoutRing(State.Ring));
	LogPlan(State, TEXT("first"));
	return Blocked;
}

void USkirmishWallComponent::GrowRingIfNeeded(FSkirmishWallRingState& State, const FSkirmishWallContain& Contain,
                                              const float Margin)
{
	if (not State.bHasRing)
	{
		return;
	}
	if (SkirmishWallLayout::GrowRing(State.Ring, Contain, Margin) == 0)
	{
		return;
	}
	++M_Stats.SidesMoved;
	ImproveOutline(State);
	LogPlan(State, TEXT("grown"));
}

void USkirmishWallComponent::ClearRing(FSkirmishWallRingState& State, const TCHAR* Reason)
{
	ApplyLayout(State, {});
	LogPlan(State, Reason);
	const FString Name = State.Name;
	State = FSkirmishWallRingState();
	State.Name = Name;
}

void USkirmishWallComponent::DebugPushSide(const int32 Side, const int32 Steps)
{
	if (not M_Base.bHasRing || Side < 0 || Side > 3)
	{
		return;
	}
	SkirmishWallLayout::PushSide(M_Base.Ring, Side, Steps);
	++M_Stats.SidesMoved;
	ImproveOutline(M_Base);
	LogPlan(M_Base, TEXT("debug_push"));
}

int32 USkirmishWallComponent::ImproveOutline(FSkirmishWallRingState& State)
{
	FSkirmishWallSiteCache Cache;
	ChooseGates(State, Cache);
	int32 Blocked = CountBlockedPieces(State, Cache);
	for (int32 Pass = 0; Pass < SkirmishWallComponentFilePrivate::WallMaxBlockedPasses && Blocked > 0; ++Pass)
	{
		bool bMovedThisPass = false;
		const TArray<FSkirmishWallPiecePlan> Layout = SkirmishWallLayout::LayoutRing(State.Ring);
		for (const FSkirmishWallPiecePlan& Plan : Layout)
		{
			const bool* bBuildable = Cache.Buildable.Find(SkirmishWallComponentFilePrivate::Wall_GetSiteKey(Plan));
			const bool bBlockedWall = not SkirmishWallComponentFilePrivate::Wall_IsGate(Plan.Kind) && bBuildable != nullptr && not *bBuildable;
			if (bBlockedWall && State.BlockedCellsAdded < SkirmishWallComponentFilePrivate::WallMaxBlockedCells)
			{
				bMovedThisPass |= TryAddCellForBlocked(State, Plan, Cache, Blocked);
			}
		}
		if (not bMovedThisPass)
		{
			break;
		}
	}
	// Whatever still stands on blocked ground is cut down to the parts of it that do not.
	ApplyLayout(State, SplitBlockedStraights(State, SkirmishWallLayout::LayoutRing(State.Ring), Cache));
	return Blocked;
}

bool USkirmishWallComponent::GetIsSkippedAnnex(const FBox2D& Box) const
{
	return M_SkippedAnnexBoxes.ContainsByPredicate([&Box](const FBox2D& Skipped)
	{
		return Skipped.ExpandBy(SkirmishWallComponentFilePrivate::WallGroupBoxTolerance).IsInside(Box);
	});
}

int32 USkirmishWallComponent::CountBlockedPieces(FSkirmishWallRingState& State, FSkirmishWallSiteCache& Cache)
{
	int32 Blocked = 0;
	const TArray<FSkirmishWallPiecePlan> Layout = SkirmishWallLayout::LayoutRing(State.Ring);
	for (const FSkirmishWallPiecePlan& Plan : Layout)
	{
		Blocked += GetIsSiteBuildable(State, Plan, Cache) ? 0 : SkirmishWallComponentFilePrivate::Wall_GetBlockedWeight(Plan.Kind);
	}
	return Blocked;
}

bool USkirmishWallComponent::GetIsSiteBuildable(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Plan,
                                               FSkirmishWallSiteCache& Cache)
{
	const FIntVector Key = SkirmishWallComponentFilePrivate::Wall_GetSiteKey(Plan);
	if (const bool* Known = Cache.Buildable.Find(Key))
	{
		return *Known;
	}
	float GroundZ = 0.f;
	FString Blocker;
	const bool bBuildable = ResolveSite(State, Plan, GroundZ, Blocker);
	Cache.Buildable.Add(Key, bBuildable);
	return bBuildable;
}

TArray<FSkirmishWallPiecePlan> USkirmishWallComponent::SplitBlockedStraights(FSkirmishWallRingState& State,
                                                                            const TArray<FSkirmishWallPiecePlan>& Layout,
                                                                            FSkirmishWallSiteCache& Cache)
{
	TArray<FSkirmishWallPiecePlan> Split;
	for (const FSkirmishWallPiecePlan& Plan : Layout)
	{
		const bool bStraight = Plan.Kind == ESkirmishWallPiece::Straight || Plan.Kind == ESkirmishWallPiece::FlagStraight;
		const bool bWhole = not bStraight || GetIsSiteBuildable(State, Plan, Cache);
		if (bWhole || not AddStraightParts(State, Plan, Cache, Split))
		{
			Split.Add(Plan);
		}
	}
	return Split;
}

bool USkirmishWallComponent::AddStraightParts(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Straight,
                                              FSkirmishWallSiteCache& Cache, TArray<FSkirmishWallPiecePlan>& OutLayout)
{
	constexpr int32 HalvesPerStraight = 2;
	constexpr int32 QuartersPerHalf = 2;
	TArray<FSkirmishWallPiecePlan> Parts;
	bool bAnyClear = false;
	for (int32 HalfIndex = 0; HalfIndex < HalvesPerStraight; ++HalfIndex)
	{
		const FSkirmishWallPiecePlan Half = SkirmishWallLayout::MakeStraightPart(Straight, ESkirmishWallPiece::HalfStraight, HalfIndex);
		if (GetIsSiteBuildable(State, Half, Cache))
		{
			Parts.Add(Half);
			bAnyClear = true;
			continue;
		}
		for (int32 QuarterIndex = HalfIndex * QuartersPerHalf; QuarterIndex < (HalfIndex + 1) * QuartersPerHalf; ++QuarterIndex)
		{
			const FSkirmishWallPiecePlan Quarter =
				SkirmishWallLayout::MakeStraightPart(Straight, ESkirmishWallPiece::QuarterStraight, QuarterIndex);
			// A blocked quarter stays in the plan (left open, retried) so the slot's parts keep meeting end to end.
			bAnyClear |= GetIsSiteBuildable(State, Quarter, Cache);
			Parts.Add(Quarter);
		}
	}
	if (not bAnyClear)
	{
		return false;
	}
	OutLayout.Append(Parts);
	return true;
}

bool USkirmishWallComponent::TryAddCellForBlocked(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Edge,
                                                  FSkirmishWallSiteCache& Cache, int32& InOutBlocked)
{
	const FSkirmishWallRing Before = State.Ring;
	const FVector2D Outward = SkirmishWallLayout::GetDirection(Edge.Side);
	const FIntPoint OutStep(FMath::RoundToInt32(Outward.X), FMath::RoundToInt32(Outward.Y));
	TArray<FIntPoint> Cells{SkirmishWallLayout::GetOutsideCell(Edge.EdgeStart, Edge.EdgeDir)};
	// A pool or a ruin can be wider than one cell: the wall moves out one, two or three cells, whichever frees it first.
	for (int32 Depth = 1; Depth <= SkirmishWallComponentFilePrivate::WallBlockedMoveDepth; ++Depth)
	{
		if (Depth > 1)
		{
			Cells.Add(Cells.Last() + OutStep);
		}
		State.Ring = Before;
		const int32 Added = SkirmishWallLayout::AddCells(State.Ring, Cells);
		if (Added == 0 || Added > SkirmishWallComponentFilePrivate::WallMaxCellsPerBlockedMove || State.BlockedCellsAdded + Added > SkirmishWallComponentFilePrivate::WallMaxBlockedCells)
		{
			continue;
		}
		ChooseGates(State, Cache);
		const int32 Blocked = CountBlockedPieces(State, Cache);
		const int32 Sold = CountDroppedStartedPieces(State, SkirmishWallLayout::LayoutRing(State.Ring));
		if (Blocked >= InOutBlocked || Sold > SkirmishWallComponentFilePrivate::WallMaxSoldForBlockedMove)
		{
			continue;
		}
		UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_PUSH_BLOCKED ring=%s kind=%s cell=%d,%d depth=%d cells=%d sold=%d blocked=%d->%d"),
		       *State.Name, SkirmishWallComponentFilePrivate::Wall_GetKindName(Edge.Kind), Cells[0].X, Cells[0].Y, Depth, Added, Sold, InOutBlocked, Blocked);
		InOutBlocked = Blocked;
		State.BlockedCellsAdded += Added;
		return true;
	}
	State.Ring = Before;
	return false;
}

int32 USkirmishWallComponent::CountDroppedStartedPieces(const FSkirmishWallRingState& State,
                                                         const TArray<FSkirmishWallPiecePlan>& Layout)
{
	int32 Dropped = 0;
	for (const FSkirmishWallPieceState& Piece : State.Pieces)
	{
		// A half or quarter is kept while its straight's slot is: the slot is cut again the same way.
		const bool bPart = SkirmishWallLayout::GetIsStraightPart(Piece.Plan.Kind);
		const bool bKept = Layout.ContainsByPredicate([&Piece, bPart](const FSkirmishWallPiecePlan& Plan)
		{
			const bool bSameSlot = Plan.EdgeStart == Piece.Plan.EdgeStart && Plan.EdgeDir == Piece.Plan.EdgeDir;
			return Plan.GetIsSamePlacement(Piece.Plan) || (bPart && bSameSlot);
		});
		Dropped += SkirmishWallComponentFilePrivate::Wall_IsStarted(Piece) && not bKept ? 1 : 0;
	}
	return Dropped;
}

void USkirmishWallComponent::NoteGateOpenings(FSkirmishWallRingState& State)
{
	for (FSkirmishWallPieceState& Piece : State.Pieces)
	{
		const AWallGate* Gate = Cast<AWallGate>(Piece.Actor.Get());
		if (Piece.bGateSeenOpen || Piece.Status != ESkirmishWallPieceStatus::Standing || not IsValid(Gate)
			|| not Gate->GetIsGatePassable())
		{
			continue;
		}
		Piece.bGateSeenOpen = true;
		UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_GATE_OPENED ring=%s kind=%s actor=%s at=%s scale=%.2f"), *State.Name,
		       SkirmishWallComponentFilePrivate::Wall_GetKindName(Piece.Plan.Kind), *Gate->GetName(), *Gate->GetActorLocation().ToCompactString(),
		       Gate->GetActorScale3D().X);
	}
}

void USkirmishWallComponent::ReviewBlockedRings(const float Now)
{
	for (FSkirmishWallRingState* const State : GetAllRings())
	{
		const bool bHasBlocked = State->Pieces.ContainsByPredicate([](const FSkirmishWallPieceState& Piece)
		{
			return Piece.Status == ESkirmishWallPieceStatus::Blocked;
		});
		if (not State->bHasRing || not bHasBlocked || Now < State->NextBlockedReviewTime
			|| State->BlockedCellsAdded >= SkirmishWallComponentFilePrivate::WallMaxBlockedCells)
		{
			continue;
		}
		State->NextBlockedReviewTime = Now + SkirmishWallComponentFilePrivate::WallBlockedReviewInterval;
		const int32 CellsBefore = State->Ring.Cells.Num();
		ImproveOutline(*State);
		if (State->Ring.Cells.Num() != CellsBefore)
		{
			LogPlan(*State, TEXT("blocked_review"));
		}
	}
}

void USkirmishWallComponent::ChooseGates(FSkirmishWallRingState& State, FSkirmishWallSiteCache& Cache)
{
	Cache.HarvestCrossings = FindHarvestCrossings(State);
	TArray<TPair<FVector2D, bool>> Targets = GetGateTargets(State, Cache.HarvestCrossings);
	const TArray<FSkirmishWallPiecePlan> Candidates[2] = {
		SkirmishWallLayout::GetGateCandidates(State.Ring, false), SkirmishWallLayout::GetGateCandidates(State.Ring, true)
	};
	TArray<FSkirmishWallPiecePlan> Chosen;
	TSet<FIntVector> StartedWallEdges;
	for (const FSkirmishWallPieceState& Piece : State.Pieces)
	{
		if (not SkirmishWallComponentFilePrivate::Wall_IsStarted(Piece))
		{
			continue;
		}
		if (not SkirmishWallComponentFilePrivate::Wall_IsGate(Piece.Plan.Kind))
		{
			SkirmishWallComponentFilePrivate::Wall_AddStartedWallEdge(Piece.Plan, StartedWallEdges);
			continue;
		}
		// A started gate stays while the outline still has room for it where it stands.
		const bool bGiant = Piece.Plan.Kind == ESkirmishWallPiece::GiantGate;
		if (Candidates[bGiant ? 1 : 0].ContainsByPredicate([&Piece](const FSkirmishWallPiecePlan& Plan) { return Plan.GetIsSamePlacement(Piece.Plan); }))
		{
			Chosen.Add(Piece.Plan);
			SkirmishWallComponentFilePrivate::Wall_TakeNearestTarget(Targets, SkirmishWallComponentFilePrivate::Wall_GetGateMiddle(Piece.Plan), bGiant);
		}
	}
	for (const TPair<FVector2D, bool>& Target : Targets)
	{
		const FSkirmishWallPiecePlan* Best = nullptr;
		double BestCost = TNumericLimits<double>::Max();
		for (const FSkirmishWallPiecePlan& Candidate : Candidates[Target.Value ? 1 : 0])
		{
			const bool bFree = SkirmishWallComponentFilePrivate::Wall_IsGateSlotFree(Candidate, StartedWallEdges)
				&& not Chosen.ContainsByPredicate([&Candidate](const FSkirmishWallPiecePlan& Gate) { return not SkirmishWallComponentFilePrivate::Wall_AreGatesApart(Gate, Candidate); });
			const double Cost = bFree ? GetGateSiteCost(State, Candidate, Cache) + FVector2D::Distance(SkirmishWallComponentFilePrivate::Wall_GetGateMiddle(Candidate), Target.Key) : BestCost;
			if (Cost < BestCost)
			{
				BestCost = Cost;
				Best = &Candidate;
			}
		}
		if (Best != nullptr)
		{
			Chosen.Add(*Best);
		}
	}
	State.Ring.Gates.Reset();
	for (const FSkirmishWallPiecePlan& Gate : Chosen)
	{
		State.Ring.Gates.Add({Gate.EdgeStart, Gate.EdgeDir, Gate.Kind == ESkirmishWallPiece::GiantGate});
	}
}

TArray<TPair<FVector2D, bool>> USkirmishWallComponent::GetGateTargets(const FSkirmishWallRingState& State,
                                                                      const TArray<FSkirmishWallHarvestCrossing>& Crossings) const
{
	const FSkirmishWallRing& Ring = State.Ring;
	const FVector2D Middle = SkirmishWallComponentFilePrivate::Wall_GetRingMiddle(Ring);
	const auto Ray = [&Ring, &Middle](const FVector2D& Direction)
	{
		return SkirmishWallLayout::FindExitPoint(Ring, Middle, Middle + Direction * SkirmishWallComponentFilePrivate::WallGateRayLength);
	};
	const FVector2D Front = Ring.FrontDirection;
	const FVector2D Left(-Front.Y, Front.X);
	TArray<TPair<FVector2D, bool>> Targets;
	int32 MaxExtraGates = SkirmishWallComponentFilePrivate::WallBaseExtraHarvestGates;
	switch (Ring.Style)
	{
	case ESkirmishWallRingStyle::Keep:
		for (int32 Direction = 0; Direction < 4; ++Direction)
		{
			Targets.Add({Ray(SkirmishWallLayout::GetDirection(Direction)), false});
		}
		MaxExtraGates = SkirmishWallComponentFilePrivate::WallKeepExtraHarvestGates;
		break;
	case ESkirmishWallRingStyle::Annex:
		Targets.Add({Ray(Front), false});
		Targets.Add({Ray(-Front), false});
		MaxExtraGates = SkirmishWallComponentFilePrivate::WallAnnexExtraHarvestGates;
		break;
	default:
		Targets.Add({Ray(Front), true});
		Targets.Add({Ray(Left), false});
		Targets.Add({Ray(-Front), false});
		Targets.Add({Ray(-Left), false});
		break;
	}
	SkirmishWallComponentFilePrivate::Wall_AddHarvestTargets(Crossings, MaxExtraGates, Targets);
	return Targets;
}

TArray<FSkirmishWallHarvestCrossing> USkirmishWallComponent::FindHarvestCrossings(const FSkirmishWallRingState& State) const
{
	TArray<FSkirmishWallHarvestCrossing> Crossings;
	const ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	const UGameResourceManager* Resources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Resources) || not IsValid(Controller) || not State.bHasRing)
	{
		return Crossings;
	}
	const FBox2D Rect = SkirmishWallLayout::GetInnerRect(State.Ring);
	TArray<FVector2D> DropOffs;
	for (const TWeakObjectPtr<UResourceDropOff>& Weak : Resources->GetCopyOfResourceDropOffsOfPlayer(Controller->GetControlledPlayer()))
	{
		const UResourceDropOff* DropOff = Weak.Get();
		if (not IsValid(DropOff) || not IsValid(DropOff->GetOwner()) || not DropOff->GetIsDropOffActive())
		{
			continue;
		}
		const FVector2D Location(DropOff->GetOwner()->GetActorLocation());
		if (SkirmishWallLayout::GetIsInside(State.Ring, Location))
		{
			DropOffs.Add(Location);
		}
	}
	TArray<FVector2D> Fields;
	TArray<int32> FieldCounts;
	for (const FVector2D& FieldPoint : GetHarvestFieldPoints())
	{
		if (not SkirmishWallLayout::GetIsInside(State.Ring, FieldPoint)
			&& SkirmishWallComponentFilePrivate::Wall_GetBoxGap(Rect, FBox2D(FieldPoint, FieldPoint)) <= SkirmishWallComponentFilePrivate::WallHarvestFieldReach)
		{
			SkirmishWallComponentFilePrivate::Wall_AddToFieldGroup(FieldPoint, Fields, FieldCounts);
		}
	}
	const FVector2D Middle = SkirmishWallComponentFilePrivate::Wall_GetRingMiddle(State.Ring);
	for (const FVector2D& Field : Fields)
	{
		const FVector2D From = DropOffs.IsEmpty() ? Middle : *Algo::MinElementBy(DropOffs, [&Field](const FVector2D& DropOff)
		{
			return FVector2D::DistSquared(DropOff, Field);
		});
		FSkirmishWallHarvestCrossing& Crossing = Crossings.AddDefaulted_GetRef();
		Crossing.Point = SkirmishWallLayout::FindExitPoint(State.Ring, From, Field);
		Crossing.Side = SkirmishWallComponentFilePrivate::Wall_GetAxisSide(Field - From);
	}
	return Crossings;
}

TArray<FVector2D> USkirmishWallComponent::GetHarvestFieldPoints() const
{
	TArray<FVector2D> Points;
	const ACPPGameState* GameState = FRTS_Statics::GetGameState(this);
	const UGameResourceManager* Resources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return Points;
	}
	for (const TWeakObjectPtr<UResourceComponent>& Weak : Resources->GetCopyOfMapResources())
	{
		const UResourceComponent* Field = Weak.Get();
		if (IsValid(Field) && IsValid(Field->GetOwner()) && Field->StillContainsResources()
			&& SkirmishWallComponentFilePrivate::Wall_IsHarvestedResource(Field->GetResourceType()))
		{
			Points.Add(FVector2D(Field->GetOwner()->GetActorLocation()));
		}
	}
	return Points;
}

FVector2D USkirmishWallComponent::GetAnnexFrontDirection(const FBox2D& Box) const
{
	const FBox2D Around = Box.ExpandBy(M_AnnexMargin);
	TOptional<FVector2D> Nearest;
	double NearestGap = SkirmishWallComponentFilePrivate::WallHarvestFieldReach;
	for (const FVector2D& FieldPoint : GetHarvestFieldPoints())
	{
		const double Gap = SkirmishWallComponentFilePrivate::Wall_GetBoxGap(Around, FBox2D(FieldPoint, FieldPoint));
		if (not Around.IsInside(FieldPoint) && Gap < NearestGap)
		{
			NearestGap = Gap;
			Nearest = FieldPoint;
		}
	}
	const FVector2D Target = Nearest.Get(SkirmishWallLayout::GetInnerRect(M_Base.Ring).GetCenter());
	return Target - Box.GetCenter();
}

double USkirmishWallComponent::GetGateSiteCost(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Gate,
                                               FSkirmishWallSiteCache& Cache)
{
	const FIntVector Key = SkirmishWallComponentFilePrivate::Wall_GetSiteKey(Gate);
	if (const double* Known = Cache.GateCost.Find(Key))
	{
		return *Known;
	}
	float GroundZ = State.GroundZ.Get(0.f);
	FString Blocker;
	double Cost = ResolveSite(State, Gate, GroundZ, Blocker) ? 0.0 : SkirmishWallComponentFilePrivate::WallGateBlockedCost;
	for (const FSkirmishWallBox& Lane : SkirmishWallComponentFilePrivate::Wall_GetGateLanes(Gate))
	{
		// The lane needs ground near the ring's height (no canal, no cliff) and nothing standing in it.
		FHitResult Hit;
		const bool bHasGround = SkirmishSiteChecks::TraceGround(*GetWorld(), FVector(Lane.Centre, GroundZ), Hit)
			&& FMath::Abs(Hit.ImpactPoint.Z - GroundZ) <= SkirmishWallComponentFilePrivate::WallMaxBury;
		FString LaneBlocker;
		Cost += bHasGround && not FindBlockerInBox(Lane, GroundZ, LaneBlocker) ? 0.0 : SkirmishWallComponentFilePrivate::WallGateLaneBlockedCost;
	}
	Cache.GateCost.Add(Key, Cost);
	return Cost;
}

void USkirmishWallComponent::ApplyLayout(FSkirmishWallRingState& State, const TArray<FSkirmishWallPiecePlan>& Layout)
{
	++M_Stats.Plans;
	TArray<FSkirmishWallPieceState> Next;
	TArray<bool> Kept;
	Kept.Init(false, State.Pieces.Num());
	for (const FSkirmishWallPiecePlan& Plan : Layout)
	{
		const int32 Existing = State.Pieces.IndexOfByPredicate([&Plan](const FSkirmishWallPieceState& Piece)
		{
			return Piece.Plan.GetIsSamePlacement(Plan);
		});
		if (Existing != INDEX_NONE && not Kept[Existing])
		{
			Kept[Existing] = true;
			FSkirmishWallPieceState& Piece = Next.Add_GetRef(State.Pieces[Existing]);
			// The side index can change while the place stays: keep the plan current.
			Piece.Plan = Plan;
			continue;
		}
		Next.AddDefaulted_GetRef().Plan = Plan;
	}
	for (int32 Index = 0; Index < State.Pieces.Num(); ++Index)
	{
		if (not Kept[Index])
		{
			SellPiece(State.Pieces[Index], TEXT("replanned"));
		}
	}
	State.Pieces = MoveTemp(Next);
}

void USkirmishWallComponent::SellPiece(FSkirmishWallPieceState& Piece, const TCHAR* Reason)
{
	AActor* Actor = Piece.Actor.Get();
	// A gate being built has no actor yet: its points come back all the same.
	const bool bGateInBuild = SkirmishWallComponentFilePrivate::Wall_IsGate(Piece.Plan.Kind) && Piece.Status == ESkirmishWallPieceStatus::Building;
	if (not bGateInBuild && not SkirmishWallComponentFilePrivate::Wall_IsActorAlive(Actor))
	{
		return;
	}
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UEnemyStrategicAIComponent* Economy = IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
	const int32 Cost = SkirmishWallComponentFilePrivate::Wall_GetCost(Piece.Plan.Kind).Units;
	// Unfinished pieces give back everything, finished ones what a sale by the player would.
	const int32 Refund = Piece.Status == ESkirmishWallPieceStatus::Standing ? FMath::FloorToInt32(Cost * SkirmishWallComponentFilePrivate::WallSellRefundShare) : Cost;
	RemoveMount(Piece, Economy);
	RefundWallUnits(Economy, Refund);
	UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_SELL kind=%s actor=%s at=%s reason=%s refund_units=%d"),
	       SkirmishWallComponentFilePrivate::Wall_GetKindName(Piece.Plan.Kind), *GetNameSafe(Actor), *Piece.Plan.Pivot.ToString(), Reason, Refund);
	++M_Stats.PiecesSold;
	if (IsValid(Actor))
	{
		M_Selling.Add(Piece);
	}
	Piece.Actor.Reset();
}

void USkirmishWallComponent::UpdateSales()
{
	for (int32 Index = M_Selling.Num() - 1; Index >= 0; --Index)
	{
		AActor* Actor = M_Selling[Index].Actor.Get();
		if (not IsValid(Actor))
		{
			M_Selling.RemoveAtSwap(Index);
			continue;
		}
		UCargo* Cargo = Actor->FindComponentByClass<UCargo>();
		if (IsValid(Cargo) && not Cargo->GetIsEmpty())
		{
			// Squads on the wall climb down first; the piece goes on a later think.
			Cargo->ExitAllSquads();
			continue;
		}
		TArray<AActor*> Sold;
		RTSSellRules::GatherActorsSoldWithTarget(*Actor, Sold);
		RTSSellTeardownFx::Play(*Actor, Sold);
		Actor->Destroy();
		M_Selling.RemoveAtSwap(Index);
	}
}

void USkirmishWallComponent::UpdateConstruction(FSkirmishWallRingState& State, const float Now)
{
	for (FSkirmishWallPieceState& Piece : State.Pieces)
	{
		const bool bGate = SkirmishWallComponentFilePrivate::Wall_IsGate(Piece.Plan.Kind);
		AActor* Actor = Piece.Actor.Get();
		const bool bHasNoActorYet = bGate && Piece.Status == ESkirmishWallPieceStatus::Building;
		const bool bLost = SkirmishWallComponentFilePrivate::Wall_IsStarted(Piece) && not bHasNoActorYet && not SkirmishWallComponentFilePrivate::Wall_IsActorAlive(Actor);
		if (bLost)
		{
			RemoveMount(Piece, nullptr);
			State.LastAttack.Add(Piece.Plan.Side, Now);
			// Destroyed in a fight: built again once things calm down. A wrecked gate stays until then.
			Piece.Status = ESkirmishWallPieceStatus::Planned;
			Piece.RetryTime = Now + SkirmishWallComponentFilePrivate::WallRetryDelay;
			if (not bGate)
			{
				Piece.Actor.Reset();
			}
			continue;
		}
		if (Piece.Status != ESkirmishWallPieceStatus::Building)
		{
			continue;
		}
		const float Elapsed = Now - Piece.StartTime;
		if (bGate)
		{
			if (Elapsed >= Piece.Duration)
			{
				FinishGate(State, Piece, Now);
			}
			continue;
		}
		ABuildingExpansion* Building = Cast<ABuildingExpansion>(Actor);
		Building->SyncFieldDefenseConstructionProgress(Piece.Duration, Elapsed, false);
		if (Elapsed < Piece.Duration)
		{
			continue;
		}
		Building->FinishFieldDefenseConstruction();
		Piece.Status = ESkirmishWallPieceStatus::Standing;
		++M_Stats.PiecesFinished;
		UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_DONE kind=%s actor=%s at=%s"), SkirmishWallComponentFilePrivate::Wall_GetKindName(Piece.Plan.Kind),
		       *GetNameSafe(Actor), *Actor->GetActorLocation().ToCompactString());
	}
}

void USkirmishWallComponent::FinishGate(FSkirmishWallRingState& State, FSkirmishWallPieceState& Piece, const float Now)
{
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UEnemyStrategicAIComponent* Economy = IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
	float GroundZ = State.GroundZ.Get(0.f);
	FString Blocker;
	ResolveSite(State, Piece.Plan, GroundZ, Blocker);
	UClass* GateClass = LoadClass<AWallGate>(nullptr, SkirmishWallLayout::GetPieceClassPath(Piece.Plan.Kind));
	const uint8 Player = IsValid(Controller) ? static_cast<uint8>(Controller->GetControlledPlayer()) : 0;
	const FTransform Site(FRotator(0.f, Piece.Plan.Yaw, 0.f), FVector(Piece.Plan.Pivot, GroundZ + Piece.Plan.ZOffset),
	                      FVector(Piece.Plan.Scale));
	AWallGate* Gate = IsValid(GateClass) && IsValid(Controller)
		? Cast<AWallGate>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), GateClass, Site, Player,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn,
			[](AActor& Spawned) { Spawned.Tags.AddUnique(SkirmishWalls::WallPieceTag); }))
		: nullptr;
	if (not IsValid(Gate))
	{
		// Not put up: the points go back and the gate is tried again later.
		Piece.Status = ESkirmishWallPieceStatus::Planned;
		Piece.RetryTime = Now + SkirmishWallComponentFilePrivate::WallRetryDelay;
		RefundWallUnits(Economy, SkirmishWallComponentFilePrivate::Wall_GetCost(Piece.Plan.Kind).Units);
		return;
	}
	// The class default lets the first AI player through; this AI's units are the ones to let through.
	Gate->SetAllowedPlayer(Player);
	Piece.Actor = Gate;
	Piece.Status = ESkirmishWallPieceStatus::Standing;
	++M_Stats.PiecesFinished;
	UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_DONE kind=%s actor=%s at=%s allowed_player=%d owner=%d"),
	       SkirmishWallComponentFilePrivate::Wall_GetKindName(Piece.Plan.Kind), *GetNameSafe(Gate), *Gate->GetActorLocation().ToCompactString(),
	       Gate->GetAllowedPlayer(), FRTSPlayers::GetOwningPlayerOfActor(Gate));
}

bool USkirmishWallComponent::GetMayBuild(const FSkirmishWallRingState& State, const ASkirmishEnemyController& Controller) const
{
	if (not State.bHasRing)
	{
		return false;
	}
	return &State != &M_Keep || GetConstructedBuildingCount(Controller) >= M_MinBuildingsBeforeKeep;
}

void USkirmishWallComponent::StartPlannedPieces(const ASkirmishEnemyController& Controller,
                                                UEnemyStrategicAIComponent& Economy, const float Now)
{
	struct FWaitingPiece
	{
		FSkirmishWallRingState* State;
		int32 Index;
		int32 Order;
	};
	// The keep's pieces go before the base ring's, the annexes' last; within a ring by kind (Wall_GetBuildOrder).
	constexpr int32 RingOrderStep = 10;
	int32 Busy = 0;
	TArray<FWaitingPiece> Waiting;
	int32 RingIndex = 0;
	for (FSkirmishWallRingState* const Ring : GetAllRings())
	{
		FSkirmishWallRingState& State = *Ring;
		const bool bMayBuild = GetMayBuild(State, Controller);
		for (int32 Index = 0; Index < State.Pieces.Num(); ++Index)
		{
			const FSkirmishWallPieceState& Piece = State.Pieces[Index];
			Busy += Piece.Status == ESkirmishWallPieceStatus::Building ? 1 : 0;
			const bool bCanTry = Piece.Status == ESkirmishWallPieceStatus::Planned || Piece.Status == ESkirmishWallPieceStatus::Blocked;
			if (bMayBuild && bCanTry && Now >= Piece.RetryTime)
			{
				Waiting.Add({&State, Index, RingIndex * RingOrderStep + SkirmishWallComponentFilePrivate::Wall_GetBuildOrder(Piece.Plan.Kind)});
			}
		}
		++RingIndex;
	}
	Waiting.StableSort([](const FWaitingPiece& First, const FWaitingPiece& Second) { return First.Order < Second.Order; });
	for (const FWaitingPiece& Entry : Waiting)
	{
		if (Busy >= M_ParallelPieces)
		{
			return;
		}
		Busy += TryStartPiece(Controller, Economy, *Entry.State, Entry.State->Pieces[Entry.Index], Now) ? 1 : 0;
	}
}

bool USkirmishWallComponent::TryStartPiece(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
                                           FSkirmishWallRingState& State, FSkirmishWallPieceState& Piece, const float Now)
{
	const SkirmishWallComponentFilePrivate::FWallPieceCost Cost = SkirmishWallComponentFilePrivate::Wall_GetCost(Piece.Plan.Kind);
	const USkirmishConstructionComponent* Construction = Controller.FindComponentByClass<USkirmishConstructionComponent>();
	// The base queue's savings come first: the wall only takes what is left over.
	const int32 Reserved = IsValid(Construction) ? Construction->GetReservedBuildingPoints() : 0;
	if (Economy.GetBuildingPoints() < Reserved + GetPointsNeededFor(Cost.Units))
	{
		return false;
	}
	float GroundZ = 0.f;
	if (not ResolveSite(State, Piece.Plan, GroundZ, Piece.Blocker)
		|| (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->War() && not FCoopEnemyPolicy::Active->Local(FVector(Piece.Plan.Pivot,GroundZ))))
	{
		Piece.Status = ESkirmishWallPieceStatus::Blocked;
		Piece.RetryTime = Now + SkirmishWallComponentFilePrivate::WallRetryDelay;
		UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_BLOCKED kind=%s side=%d at=%s blocker=%s"), SkirmishWallComponentFilePrivate::Wall_GetKindName(Piece.Plan.Kind),
		       Piece.Plan.Side, *Piece.Plan.Pivot.ToString(), *Piece.Blocker);
		return false;
	}
	if (SkirmishWallComponentFilePrivate::Wall_IsGate(Piece.Plan.Kind))
	{
		return StartGate(State, Piece, Economy, Cost.Units, Cost.Seconds, Now);
	}
	UClass* PieceClass = LoadClass<ABuildingExpansion>(nullptr, SkirmishWallLayout::GetPieceClassPath(Piece.Plan.Kind));
	if (not IsValid(PieceClass) || not TrySpendWallUnits(Economy, Cost.Units))
	{
		return false;
	}
	const FTransform Site(FRotator(0.f, Piece.Plan.Yaw, 0.f), FVector(Piece.Plan.Pivot, GroundZ + Piece.Plan.ZOffset),
	                      FVector(Piece.Plan.Scale));
	ABuildingExpansion* Actor = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), PieceClass,
		Site, static_cast<uint8>(Controller.GetControlledPlayer()), ESpawnActorCollisionHandlingMethod::AlwaysSpawn,
		[](AActor& Spawned)
		{
			Spawned.Tags.AddUnique(SkirmishWalls::WallPieceTag);
			if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Spawned))
			{
				Expansion->PrepareForStandaloneConstruction();
			}
		}));
	if (IsValid(Actor))
	{
		Actor->StartFieldDefenseConstruction(Site.GetLocation(), Site.Rotator());
	}
	if (not IsValid(Actor) || Actor->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
		RefundWallUnits(&Economy, Cost.Units);
		return false;
	}
	Piece.Actor = Actor;
	Piece.Actor = Actor;
	Piece.Status = ESkirmishWallPieceStatus::Building;
	Piece.StartTime = Now;
	Piece.Duration = Cost.Seconds;
	Piece.Blocker.Reset();
	++M_Stats.PiecesStarted;
	UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_START ring=%s kind=%s side=%d actor=%s pivot=%.1f,%.1f,%.1f yaw=%.1f scale=%.1f"),
	       *State.Name, SkirmishWallComponentFilePrivate::Wall_GetKindName(Piece.Plan.Kind), Piece.Plan.Side,
	       *GetNameSafe(Actor), Piece.Plan.Pivot.X, Piece.Plan.Pivot.Y, Site.GetLocation().Z, Piece.Plan.Yaw, Piece.Plan.Scale);
	return true;
}

int32 USkirmishWallComponent::GetPointsNeededFor(const int32 Units) const
{
	const int32 Missing = Units - M_WallCredit;
	return Missing <= 0 ? 0 : FMath::DivideAndRoundUp(Missing, SkirmishWallComponentFilePrivate::WallUnitsPerPoint);
}

bool USkirmishWallComponent::TrySpendWallUnits(UEnemyStrategicAIComponent& Economy, const int32 Units)
{
	const int32 Points = GetPointsNeededFor(Units);
	if (Points > 0 && not Economy.TrySpendBuildingPoints(Points))
	{
		return false;
	}
	M_WallCredit += Points * SkirmishWallComponentFilePrivate::WallUnitsPerPoint - Units;
	return true;
}

void USkirmishWallComponent::RefundWallUnits(UEnemyStrategicAIComponent* Economy, const int32 Units)
{
	M_WallCredit += Units;
	if (not IsValid(Economy))
	{
		return;
	}
	// Whole points go back to the AI's pool for anything; the rest stays as wall credit.
	const int32 WholePoints = M_WallCredit / SkirmishWallComponentFilePrivate::WallUnitsPerPoint;
	M_WallCredit -= WholePoints * SkirmishWallComponentFilePrivate::WallUnitsPerPoint;
	if (WholePoints > 0)
	{
		Economy->AddBuildingPoints(WholePoints);
	}
}

bool USkirmishWallComponent::StartGate(FSkirmishWallRingState& State, FSkirmishWallPieceState& Piece,
                                       UEnemyStrategicAIComponent& Economy, const int32 Units, const float Seconds,
                                       const float Now)
{
	if (not TrySpendWallUnits(Economy, Units))
	{
		return false;
	}
	// A wreck left by the gate that stood here goes now; the new gate stands up when its build time is over.
	if (AActor* Wreck = Piece.Actor.Get())
	{
		Wreck->Destroy();
	}
	Piece.Actor.Reset();
	Piece.Status = ESkirmishWallPieceStatus::Building;
	Piece.StartTime = Now;
	Piece.Duration = Seconds;
	Piece.Blocker.Reset();
	++M_Stats.PiecesStarted;
	UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_START ring=%s kind=%s side=%d actor=none pivot=%.1f,%.1f yaw=%.1f scale=%.2f"),
	       *State.Name, SkirmishWallComponentFilePrivate::Wall_GetKindName(Piece.Plan.Kind), Piece.Plan.Side, Piece.Plan.Pivot.X, Piece.Plan.Pivot.Y,
	       Piece.Plan.Yaw, Piece.Plan.Scale);
	return true;
}

bool USkirmishWallComponent::SampleGround(const FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Piece,
                                          float& OutLowest, float& OutHighest) const
{
	OutLowest = TNumericLimits<float>::Max();
	OutHighest = -TNumericLimits<float>::Max();
	const float TraceFromZ = State.GroundZ.IsSet() ? State.GroundZ.GetValue() : static_cast<float>(GetOwner()->GetActorLocation().Z);
	for (const FSkirmishWallBox& Box : SkirmishWallLayout::GetPieceBoxes(Piece))
	{
		const FVector2D AxisY(-Box.AxisX.Y, Box.AxisX.X);
		for (const FVector2D& Corner : {FVector2D(-1.0, -1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(0.0, 0.0)})
		{
			const FVector2D Sample = Box.Centre + Box.AxisX * (Corner.X * Box.HalfExtent.X) + AxisY * (Corner.Y * Box.HalfExtent.Y);
			FHitResult Hit;
			if (not SkirmishSiteChecks::TraceGround(*GetWorld(), FVector(Sample, TraceFromZ), Hit))
			{
				return false;
			}
			OutLowest = FMath::Min(OutLowest, static_cast<float>(Hit.ImpactPoint.Z));
			OutHighest = FMath::Max(OutHighest, static_cast<float>(Hit.ImpactPoint.Z));
		}
	}
	return true;
}

void USkirmishWallComponent::SetRingGroundZ(FSkirmishWallRingState& State, const TArray<FSkirmishWallPiecePlan>& Layout)
{
	// The whole ring stands level so the walkways meet: at the lowest ground under any piece, so none floats, unless
	// that would bury another piece too deep. Then the ring stands at the lowest ground close to the typical piece's
	// and the odd piece in a ditch steps down to its own.
	constexpr float TypicalGroundBand = 120.f;
	TArray<float> Lows;
	float Highest = -TNumericLimits<float>::Max();
	for (const FSkirmishWallPiecePlan& Piece : Layout)
	{
		float PieceLowest = 0.f;
		float PieceHighest = 0.f;
		if (SampleGround(State, Piece, PieceLowest, PieceHighest))
		{
			Lows.Add(PieceLowest);
			Highest = FMath::Max(Highest, PieceHighest);
		}
	}
	if (Lows.IsEmpty())
	{
		return;
	}
	Lows.Sort();
	const float Median = Lows[Lows.Num() / 2];
	const int32 First = Lows.IndexOfByPredicate([Median](const float Low) { return Low >= Median - TypicalGroundBand; });
	const bool bLowestBuriesNone = Highest - Lows[0] <= SkirmishWallComponentFilePrivate::WallMaxBury;
	State.GroundZ = bLowestBuriesNone ? Lows[0] : Lows[FMath::Max(First, 0)];
	UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_GROUND ring=%s ring_z=%.1f median=%.1f lowest=%.1f highest=%.1f level=%d"),
	       *State.Name, State.GroundZ.GetValue(), Median, Lows[0], Highest,
	       bLowestBuriesNone ? 1 : 0);
}

bool USkirmishWallComponent::ResolveSite(FSkirmishWallRingState& State, const FSkirmishWallPiecePlan& Piece,
                                         float& OutGroundZ, FString& OutBlocker)
{
	float Lowest = 0.f;
	float Highest = 0.f;
	if (not SampleGround(State, Piece, Lowest, Highest))
	{
		OutBlocker = TEXT("no_ground");
		return false;
	}
	if (not State.GroundZ.IsSet())
	{
		State.GroundZ = Lowest;
	}
	OutGroundZ = Lowest < State.GroundZ.GetValue() - SkirmishWallComponentFilePrivate::WallFloatTolerance ? Lowest : State.GroundZ.GetValue();
	if (State.GroundZ.GetValue() - OutGroundZ > SkirmishWallComponentFilePrivate::WallMaxStepDown)
	{
		OutBlocker = FString::Printf(TEXT("drop_%.0f"), State.GroundZ.GetValue() - OutGroundZ);
		return false;
	}
	if (Highest - OutGroundZ > SkirmishWallComponentFilePrivate::WallMaxBury)
	{
		OutBlocker = FString::Printf(TEXT("steep_ground_%.0f"), Highest - OutGroundZ);
		return false;
	}
	return not FindBlockingActor(Piece, OutGroundZ, OutBlocker);
}

bool USkirmishWallComponent::FindBlockingActor(const FSkirmishWallPiecePlan& Piece, const float GroundZ, FString& OutBlocker) const
{
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	const USkirmishDefenseLineComponent* DefenseLines = IsValid(Controller)
		? Controller->FindComponentByClass<USkirmishDefenseLineComponent>() : nullptr;
	for (const FSkirmishWallBox& Box : SkirmishWallLayout::GetPieceBoxes(Piece))
	{
		const FQuat Rotation(FVector::UpVector, FMath::Atan2(Box.AxisX.Y, Box.AxisX.X));
		const FTransform Site(Rotation, FVector(Box.Centre, GroundZ));
		if (IsValid(DefenseLines) && DefenseLines->GetIsSiteReserved(Site, Box.HalfExtent))
		{
			OutBlocker = TEXT("defense_line_reserved");
			return true;
		}
		if (FindBlockerInBox(Box, GroundZ, OutBlocker))
		{
			return true;
		}
	}
	return false;
}

bool USkirmishWallComponent::FindKeepOutInBox(const FSkirmishWallBox& Box, FString& OutBlocker) const
{
	for (const FWallKeepOutZone& Zone : M_KeepOutZones)
	{
		FSkirmishWallBox ZoneBox;
		ZoneBox.Centre = Zone.Centre;
		ZoneBox.HalfExtent = Zone.HalfExtent + FVector2D(SkirmishWallComponentFilePrivate::WallKeepOutClearance, SkirmishWallComponentFilePrivate::WallKeepOutClearance);
		if (SkirmishWallComponentFilePrivate::Wall_DoBoxesOverlap(Box, ZoneBox))
		{
			OutBlocker = Zone.Name;
			return true;
		}
	}
	return false;
}

bool USkirmishWallComponent::FindOutsidePlayableArea(const FSkirmishWallBox& Box, FString& OutBlocker) const
{
	if (not M_PlayableArea.IsSet())
	{
		return false;
	}
	const FVector2D AxisY(-Box.AxisX.Y, Box.AxisX.X);
	constexpr int32 CornerCount = 4;
	for (int32 Corner = 0; Corner < CornerCount; ++Corner)
	{
		const double SignX = Corner % 2 == 0 ? 1.0 : -1.0;
		const double SignY = Corner < 2 ? 1.0 : -1.0;
		const FVector2D Point = Box.Centre + Box.AxisX * (SignX * Box.HalfExtent.X) + AxisY * (SignY * Box.HalfExtent.Y);
		if (not M_PlayableArea->IsInsideOrOn(Point))
		{
			OutBlocker = TEXT("outside_playable_area");
			return true;
		}
	}
	return false;
}

bool USkirmishWallComponent::FindBlockerInBox(const FSkirmishWallBox& Box, const float GroundZ, FString& OutBlocker) const
{
	if (FindOutsidePlayableArea(Box, OutBlocker) || FindKeepOutInBox(Box, OutBlocker))
	{
		return true;
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_BUILDING_PLACEMENT);
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	// Map ruins (BP_BerlinRuin_*) block as destructibles.
	Objects.AddObjectTypesToQuery(ECC_Destructible);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(SkirmishWallSite), false);
	const FQuat Rotation(FVector::UpVector, FMath::Atan2(Box.AxisX.Y, Box.AxisX.X));
	const FVector2D Inset = Box.HalfExtent - FVector2D(SkirmishWallComponentFilePrivate::WallFootprintInset, SkirmishWallComponentFilePrivate::WallFootprintInset);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, FVector(Box.Centre, GroundZ + SkirmishWallComponentFilePrivate::WallProbeLift + SkirmishWallComponentFilePrivate::WallProbeHalfHeight), Rotation,
	                                     Objects, FCollisionShape::MakeBox(FVector(Inset, SkirmishWallComponentFilePrivate::WallProbeHalfHeight)), Query);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const AActor* Actor = Overlap.GetActor();
		const UPrimitiveComponent* Component = Overlap.GetComponent();
		if (not IsValid(Actor) || not IsValid(Component) || Actor->IsA<ALandscapeProxy>() || Actor->IsA<APawn>()
			|| SkirmishWallComponentFilePrivate::Wall_IsOwnPiece(*Actor) || not SkirmishWallComponentFilePrivate::Wall_GetIsLargeBlocker(*Actor, *Component, Overlap.ItemIndex))
		{
			continue;
		}
		OutBlocker = Actor->GetName();
		return true;
	}
	return FindVisualBlockerInBox(Box, GroundZ, OutBlocker);
}

bool USkirmishWallComponent::FindVisualBlockerInBox(const FSkirmishWallBox& Box, const float GroundZ, FString& OutBlocker) const
{
	const double ProbeBottom = GroundZ + SkirmishWallComponentFilePrivate::WallProbeLift;
	const double ProbeTop = ProbeBottom + 2.0 * SkirmishWallComponentFilePrivate::WallProbeHalfHeight;
	FSkirmishWallBox Inset = Box;
	Inset.HalfExtent -= FVector2D(SkirmishWallComponentFilePrivate::WallFootprintInset, SkirmishWallComponentFilePrivate::WallFootprintInset);
	for (const FWallVisualBlocker& Blocker : M_VisualBlockers)
	{
		if (Blocker.Bounds.Max.Z < ProbeBottom || Blocker.Bounds.Min.Z > ProbeTop)
		{
			continue;
		}
		FSkirmishWallBox BlockerBox;
		BlockerBox.Centre = FVector2D(Blocker.Bounds.GetCenter());
		BlockerBox.HalfExtent = FVector2D(Blocker.Bounds.GetExtent());
		if (SkirmishWallComponentFilePrivate::Wall_DoBoxesOverlap(Inset, BlockerBox))
		{
			OutBlocker = Blocker.Name;
			return true;
		}
	}
	return false;
}

void USkirmishWallComponent::CacheVisualBlockers()
{
	if (bM_HasCachedVisualBlockers || not IsValid(GetOwner()))
	{
		return;
	}
	bM_HasCachedVisualBlockers = true;
	CachePlayableArea();
	const FVector Home = GetOwner()->GetActorLocation();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const AActor* Actor = *It;
		if (Actor->IsA<APawn>() || Actor->IsA<ABuildingExpansion>() || Actor->IsA<ALandscapeProxy>()
			|| FVector::Dist2D(Actor->GetActorLocation(), Home) > SkirmishWallComponentFilePrivate::WallVisualSearchRadius)
		{
			continue;
		}
		if (SkirmishWallComponentFilePrivate::Wall_GetIsKeepOutActor(*Actor))
		{
			AddKeepOutZone(*Actor);
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			SkirmishWallComponentFilePrivate::Wall_AddVisualBlockerBoxes(*Actor, *Mesh, Home, M_VisualBlockers);
		}
	}
	UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_VISUAL_BLOCKERS count=%d keep_out=%d"), M_VisualBlockers.Num(),
	       M_KeepOutZones.Num());
}

void USkirmishWallComponent::CachePlayableArea()
{
	const AFowManager* const FowManager = FRTS_Statics::GetFowManager(this);
	if (not IsValid(FowManager) || FowManager->GetMapExtent() <= 0.f)
	{
		UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_PLAYABLE_AREA none"));
		return;
	}
	const FVector2D Centre(FowManager->GetActorLocation());
	const double Extent = FowManager->GetMapExtent();
	M_PlayableArea = FBox2D(Centre - FVector2D(Extent, Extent), Centre + FVector2D(Extent, Extent));
	UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_PLAYABLE_AREA min=%s max=%s"), *M_PlayableArea->Min.ToString(),
	       *M_PlayableArea->Max.ToString());
}

void USkirmishWallComponent::AddKeepOutZone(const AActor& Actor)
{
	// A mesh's world box holds all of the mesh, so a wall clear of every box is clear of the mesh.
	const TArray<FBox> MeshBoxes = SkirmishWallComponentFilePrivate::Wall_GetVisibleMeshBoxes(Actor);
	for (const FBox& Bounds : MeshBoxes)
	{
		FWallKeepOutZone Zone;
		Zone.Centre = FVector2D(Bounds.GetCenter());
		Zone.HalfExtent = FVector2D(Bounds.GetExtent());
		Zone.Name = Actor.GetName();
		M_KeepOutZones.Add(Zone);
		UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_KEEP_OUT actor=%s centre=%s half=%s"), *Zone.Name,
		       *Zone.Centre.ToString(), *Zone.HalfExtent.ToString());
	}
}

bool USkirmishWallComponent::GetIsNearWallLine(const FTransform& Site, const FVector2D& HalfExtent, const double Margin) const
{
	FSkirmishWallBox SiteBox;
	SiteBox.Centre = FVector2D(Site.GetLocation());
	SiteBox.AxisX = FVector2D(Site.GetRotation().GetForwardVector()).GetSafeNormal();
	SiteBox.HalfExtent = HalfExtent + FVector2D(Margin, Margin);
	for (const FSkirmishWallRingState* State : GetAllRings())
	{
		for (const FSkirmishWallPieceState& Piece : State->Pieces)
		{
			const TArray<FSkirmishWallBox> Boxes = SkirmishWallLayout::GetPieceBoxes(Piece.Plan);
			if (Boxes.ContainsByPredicate([&SiteBox](const FSkirmishWallBox& Box) { return SkirmishWallComponentFilePrivate::Wall_DoBoxesOverlap(SiteBox, Box); }))
			{
				return true;
			}
		}
	}
	return false;
}

void USkirmishWallComponent::LogPlan(const FSkirmishWallRingState& State, const TCHAR* Reason) const
{
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	TMap<ESkirmishWallPiece, int32> Counts;
	for (const FSkirmishWallPieceState& Piece : State.Pieces)
	{
		++Counts.FindOrAdd(Piece.Plan.Kind);
	}
	const FSkirmishWallRing& Ring = State.Ring;
	TArray<FSkirmishWallPiecePlan> Plans;
	for (const FSkirmishWallPieceState& Piece : State.Pieces)
	{
		Plans.Add(Piece.Plan);
	}
	const FBox2D Rect = SkirmishWallLayout::GetInnerRect(Ring);
	UE_LOG(LogSkirmishWalls, Log,
	       TEXT("SKIRMISH_WALL_PLAN player=%d ring=%s reason=%s front=%d worst_joint=%.3f cells=%d corners=%d size=%.1fx%.1f pieces=%d straights=%d flags=%d corners=%d inner_corners=%d gates=%d giant=%d halves=%d quarters=%d"),
	       IsValid(Controller) ? Controller->GetControlledPlayer() : -1, *State.Name, Reason, Ring.FrontSide,
	       Plans.IsEmpty() ? 0.0 : SkirmishWallLayout::GetWorstJointGap(Plans), Ring.Cells.Num(),
	       SkirmishWallLayout::GetInnerCorners(Ring).Num(), Rect.bIsValid ? Rect.GetSize().X : 0.0,
	       Rect.bIsValid ? Rect.GetSize().Y : 0.0, State.Pieces.Num(), Counts.FindRef(ESkirmishWallPiece::Straight),
	       Counts.FindRef(ESkirmishWallPiece::FlagStraight), Counts.FindRef(ESkirmishWallPiece::Corner),
	       Counts.FindRef(ESkirmishWallPiece::InnerCorner), Counts.FindRef(ESkirmishWallPiece::Gate),
	       Counts.FindRef(ESkirmishWallPiece::GiantGate), Counts.FindRef(ESkirmishWallPiece::HalfStraight),
	       Counts.FindRef(ESkirmishWallPiece::QuarterStraight));
	for (const FSkirmishWallHarvestCrossing& Crossing : FindHarvestCrossings(State))
	{
		UE_LOG(LogSkirmishWalls, Log, TEXT("SKIRMISH_WALL_HARVEST_GATE ring=%s side=%d at=%s"), *State.Name, Crossing.Side,
		       *Crossing.Point.ToString());
	}
}
