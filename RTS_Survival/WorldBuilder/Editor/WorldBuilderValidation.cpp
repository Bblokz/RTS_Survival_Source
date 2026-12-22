// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderValidation.h"

#include "Algo/Transform.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderTriggerCheck.h"

#define LOCTEXT_NAMESPACE "WorldBuilderValidation"

namespace WorldBuilderValidationPrivate
{
	constexpr double MinStartDistanceCm = 12000.0;
	constexpr double BaseRadiusCm = 2000.0;
	constexpr float MaxBaseSlope = 12.f;
	// Just under the 44 degrees of the project's navmesh.
	constexpr float MaxDriveSlope = 42.f;
	constexpr double ResourceRangeCm = 12000.0;
	// Free space that a heavy tank needs on each side of its centre.
	constexpr double VehicleRadiusCm = 300.0;

	enum class EGround : uint8
	{
		Free,
		Blocked
	};

	bool GetBlocksVehicles(const EWorldBuilderCategory Category)
	{
		switch (Category)
		{
		case EWorldBuilderCategory::Garrisons:
		case EWorldBuilderCategory::Buildings:
		case EWorldBuilderCategory::Ruins:
		case EWorldBuilderCategory::Industrial:
		case EWorldBuilderCategory::Military:
		case EWorldBuilderCategory::EnemyBuildings:
		case EWorldBuilderCategory::Rocks:
		case EWorldBuilderCategory::CapturePoints:
		case EWorldBuilderCategory::Resources:
			return true;
		default:
			// Trees, fences and props can be crushed or driven around.
			return false;
		}
	}

	void AddError(TArray<FWorldBuilderIssue>& Issues, const FText& Text, const TOptional<FVector2D>& Place = {})
	{
		Issues.Add({true, Text, Place});
	}

	void AddAdvice(TArray<FWorldBuilderIssue>& Issues, const FText& Text, const TOptional<FVector2D>& Place = {})
	{
		Issues.Add({false, Text, Place});
	}

	float GetSteepestBaseSlope(const UWorldBuilderTerrain& Terrain, const FVector2D& Center)
	{
		const FVector2D Vertex = Terrain.WorldToVertex(FVector(Center, 0.0));
		const int32 Radius = FMath::CeilToInt32(BaseRadiusCm / Terrain.GetQuadSizeCm());
		float Steepest = 0.f;
		for (int32 Y = -Radius; Y <= Radius; ++Y)
		{
			for (int32 X = -Radius; X <= Radius; ++X)
			{
				Steepest = FMath::Max(Steepest, Terrain.GetData().GetSlopeDegrees(
					FMath::RoundToInt32(Vertex.X) + X, FMath::RoundToInt32(Vertex.Y) + Y, Terrain.GetQuadSizeCm()));
			}
		}
		return Steepest;
	}

	void CheckStarts(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                 TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		const int32 MinStarts = Document.Header.GetMinStarts();
		if (Starts.Num() < MinStarts)
		{
			AddError(Issues, FText::Format(LOCTEXT("FewStarts", "Place {0} {0}|plural(one=start position,other=start positions)."),
			                               MinStarts));
		}
		const double Limit = Document.Header.GetHalfExtentCm() - WorldBuilderLimits::StartEdgeMarginCm;
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			const FVector2D& Position = Starts[Index].Position;
			if (Position.GetAbsMax() > Limit)
			{
				AddError(Issues, FText::Format(LOCTEXT("StartEdge", "Start {0} is too close to the edge of the map."),
				                               Index + 1), Position);
			}
			if (GetSteepestBaseSlope(Terrain, Position) > MaxBaseSlope)
			{
				AddError(Issues, FText::Format(LOCTEXT("StartSteep", "The ground at start {0} is too steep for a base."),
				                               Index + 1), Position);
			}
			for (int32 Other = Index + 1; Other < Starts.Num(); ++Other)
			{
				if (FVector2D::Distance(Position, Starts[Other].Position) < MinStartDistanceCm)
				{
					AddError(Issues, FText::Format(LOCTEXT("StartsClose", "Starts {0} and {1} are too close together."),
					                               Index + 1, Other + 1), Position);
				}
			}
		}
	}

	void CheckObjects(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                  const TFunctionRef<float(FName)> GetRadiusCm, TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			bool bHasResource = false;
			bool bIsBlocked = false;
			for (const FWorldBuilderObject& Object : Document.Objects)
			{
				const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
				if (not Entry)
				{
					continue;
				}
				const double Distance = FVector2D::Distance(Object.Position, Starts[Index].Position);
				const double RadiusCm = GetRadiusCm(Object.CatalogId) * Object.Scale;
				bHasResource |= Entry->Category == EWorldBuilderCategory::Resources && Distance < ResourceRangeCm;
				bIsBlocked |= GetBlocksVehicles(Entry->Category) && Distance - RadiusCm < BaseRadiusCm * 0.5;
			}
			if (bIsBlocked)
			{
				AddError(Issues, FText::Format(LOCTEXT("StartBlocked", "An object stands where the base of start {0} goes."),
				                               Index + 1), Starts[Index].Position);
			}
			if (not bHasResource)
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("StartPoor", "Start {0} has no resources within 120 m."),
				                                Index + 1), Starts[Index].Position);
			}
		}
	}

	void BlockSteepGround(const UWorldBuilderTerrain& Terrain, TArray<EGround>& Ground)
	{
		const FIntPoint Count = Terrain.GetData().GetVertexCount();
		for (int32 Index = 0; Index < Ground.Num(); ++Index)
		{
			const float Slope = Terrain.GetData().GetSlopeDegrees(Index % Count.X, Index / Count.X, Terrain.GetQuadSizeCm());
			Ground[Index] = Slope > MaxDriveSlope ? EGround::Blocked : EGround::Free;
		}
	}

	void BlockCircle(const UWorldBuilderTerrain& Terrain, const FVector2D& Center, const double RadiusCm,
	                 TArray<EGround>& Ground)
	{
		const FIntPoint Count = Terrain.GetData().GetVertexCount();
		const FVector2D Vertex = Terrain.WorldToVertex(FVector(Center, 0.0));
		const double Radius = RadiusCm / Terrain.GetQuadSizeCm();
		const FIntRect Rect(
			FIntPoint(FMath::Max(FMath::FloorToInt32(Vertex.X - Radius), 0), FMath::Max(FMath::FloorToInt32(Vertex.Y - Radius), 0)),
			FIntPoint(FMath::Min(FMath::CeilToInt32(Vertex.X + Radius) + 1, Count.X),
			          FMath::Min(FMath::CeilToInt32(Vertex.Y + Radius) + 1, Count.Y)));
		for (int32 Y = Rect.Min.Y; Y < Rect.Max.Y; ++Y)
		{
			for (int32 X = Rect.Min.X; X < Rect.Max.X; ++X)
			{
				if (FVector2D::Distance(FVector2D(X, Y), Vertex) <= Radius)
				{
					Ground[Y * Count.X + X] = EGround::Blocked;
				}
			}
		}
	}

	/** Marks everything that can be reached from a vertex. */
	void Flood(const TArray<EGround>& Ground, const FIntPoint& Count, const int32 First, TBitArray<>& OutReached)
	{
		OutReached.Init(false, Ground.Num());
		TArray<int32> Open = {First};
		OutReached[First] = true;
		const auto Visit = [&](const int32 Index)
		{
			if (Ground[Index] == EGround::Free && not OutReached[Index])
			{
				OutReached[Index] = true;
				Open.Add(Index);
			}
		};
		while (Open.Num() > 0)
		{
			const int32 Index = Open.Pop(EAllowShrinking::No);
			const int32 X = Index % Count.X;
			const int32 Y = Index / Count.X;
			if (X > 0) { Visit(Index - 1); }
			if (X < Count.X - 1) { Visit(Index + 1); }
			if (Y > 0) { Visit(Index - Count.X); }
			if (Y < Count.Y - 1) { Visit(Index + Count.X); }
		}
	}

	int32 GetNearestVertex(const UWorldBuilderTerrain& Terrain, const FVector2D& Position)
	{
		const FVector2D Vertex = Terrain.WorldToVertex(FVector(Position, 0.0));
		return Terrain.GetData().GetClampedVertexIndex(FMath::RoundToInt32(Vertex.X), FMath::RoundToInt32(Vertex.Y));
	}

	/** @return Indices of the starts that a tank cannot reach from start 0. */
	TArray<int32> FindUnreachable(const TArray<FWorldBuilderStart>& Starts, const UWorldBuilderTerrain& Terrain,
	                              const TArray<EGround>& Ground)
	{
		TArray<int32> Unreachable;
		TBitArray<> Reached;
		Flood(Ground, Terrain.GetData().GetVertexCount(), GetNearestVertex(Terrain, Starts[0].Position), Reached);
		for (int32 Index = 1; Index < Starts.Num(); ++Index)
		{
			if (not Reached[GetNearestVertex(Terrain, Starts[Index].Position)])
			{
				Unreachable.Add(Index);
			}
		}
		return Unreachable;
	}

	void CheckReach(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                const UWorldBuilderCatalog& Catalog, const TFunctionRef<float(FName)> GetRadiusCm,
	                TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		if (Starts.IsEmpty())
		{
			return;
		}
		TArray<EGround> Ground;
		Ground.SetNum(Terrain.GetData().GetHeights().Num());
		BlockSteepGround(Terrain, Ground);
		const TArray<int32> CutOffByGround = FindUnreachable(Starts, Terrain, Ground);
		for (const int32 Index : CutOffByGround)
		{
			AddError(Issues, FText::Format(LOCTEXT("NoWay", "The slopes leave no way for tanks from start 1 to start {0}."),
			                               Index + 1), Starts[Index].Position);
		}
		for (const FWorldBuilderObject& Object : Document.Objects)
		{
			const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
			if (Entry && GetBlocksVehicles(Entry->Category))
			{
				BlockCircle(Terrain, Object.Position, GetRadiusCm(Object.CatalogId) * Object.Scale + VehicleRadiusCm, Ground);
			}
		}
		for (const int32 Index : FindUnreachable(Starts, Terrain, Ground))
		{
			// Objects are measured generously here, so this stays advice.
			if (not CutOffByGround.Contains(Index))
			{
				AddAdvice(Issues, FText::Format(LOCTEXT("TightWay", "Objects may block the way for tanks from start 1 to start {0}."),
				                                Index + 1), Starts[Index].Position);
			}
		}
	}

	void CheckGroups(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                 TArray<FWorldBuilderIssue>& Issues)
	{
		for (const FWorldBuilderGroup& Group : Document.Mission.Groups)
		{
			if (Group.GetUnitCount() == 0)
			{
				AddError(Issues, LOCTEXT("EmptyGroup", "An enemy force has no units."), Group.Position);
			}
			if (Group.Type == EWorldBuilderGroupType::Patrol && Group.Route.Num() < WorldBuilderMissionLimits::MinPatrolPoints)
			{
				AddError(Issues, LOCTEXT("ShortPatrol", "A patrol needs at least two stops in its route."), Group.Position);
			}
			const bool bHasGoal = Group.Route.Num() > 0 || Group.bGoToPlayerBase;
			if (Group.Type == EWorldBuilderGroupType::AttackWave && not bHasGoal)
			{
				AddError(Issues, LOCTEXT("NoAttackGoal", "An attack wave has no route and does not go to the player's base."),
				         Group.Position);
			}
			TArray<FVector2D> Places = {Group.Position};
			Algo::Transform(Group.Route, Places, &FWorldBuilderStop::Position);
			for (const FVector2D& Place : Places)
			{
				const FVector2D Vertex = Terrain.WorldToVertex(FVector(Place, 0.0));
				const float Slope = Terrain.GetData().GetSlopeDegrees(FMath::RoundToInt32(Vertex.X), FMath::RoundToInt32(Vertex.Y),
				                                                      Terrain.GetQuadSizeCm());
				if (Slope > MaxDriveSlope)
				{
					AddError(Issues, LOCTEXT("SteepGroup", "An enemy force or its route is on a slope that vehicles cannot use."), Place);
				}
			}
		}
	}

	/** @return Whether the objective has a target that is there at every difficulty. */
	bool GetHasSureTarget(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                      const FWorldBuilderObjective& Objective)
	{
		return Objective.Targets.ContainsByPredicate([&](const int32 Key)
		{
			const FWorldBuilderGroup* const Group = Document.Mission.FindGroup(Key);
			const FWorldBuilderObject* const Object = Document.FindObject(Key);
			const FWorldBuilderCatalogEntry* const Entry = Object ? Catalog.FindEntry(Object->CatalogId) : nullptr;
			const bool bIsSureForce = Group && Group->GetCanBeTarget() && Group->GetUnitCount() > 0
				&& Group->GetComesAt(ERTSGameDifficulty::NewToRTS);
			const bool bIsBuilding = Entry && Entry->GetIsEnemyBuilding();
			return bIsBuilding || (bIsSureForce && Objective.Kind == EWorldBuilderObjectiveKind::Destroy);
		});
	}

	FText DescribeMissingTarget(const FWorldBuilderObjective& Objective, const int32 Number)
	{
		if (Objective.Kind == EWorldBuilderObjectiveKind::Protect)
		{
			return FText::Format(LOCTEXT("NothingToProtect", "Objective {0} has nothing to protect: click its buildings on the map."),
			                     Number);
		}
		return Objective.Targets.IsEmpty()
			       ? FText::Format(LOCTEXT("NoTargets", "Objective {0} has nothing to destroy: click its targets on the map."), Number)
			       : FText::Format(LOCTEXT("NoSureTarget", "Objective {0} needs a target that is there at every difficulty."), Number);
	}

	void CheckObjective(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const int32 Index,
	                    TArray<FWorldBuilderIssue>& Issues)
	{
		const FWorldBuilderObjective& Objective = Document.Mission.Objectives[Index];
		const int32 Number = Index + 1;
		if (Objective.GetNeedsTargets() && not GetHasSureTarget(Document, Catalog, Objective))
		{
			AddError(Issues, DescribeMissingTarget(Objective, Number));
		}
		if (Objective.GetNeedsRegion() && not Document.Mission.FindRegion(Objective.PointKey))
		{
			AddError(Issues, FText::Format(LOCTEXT("NoRegion", "Objective {0} has no region: place a circle or box with Points "
			                               "and choose it."), Number));
		}
		if (Objective.Title.TrimStartAndEnd().IsEmpty())
		{
			AddError(Issues, FText::Format(LOCTEXT("NoTitle", "Objective {0} has no text."), Number));
		}
	}

	/** A player who starts in the region has reached it before the match begins. */
	void CheckReachedRegions(const FWorldBuilderDocument& Document, TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		const int32 Players = Document.Header.Type == EWorldBuilderMapType::Coop ? WorldBuilderCoopArrival::Players : 1;
		for (int32 Index = 0; Index < Document.Mission.Objectives.Num(); ++Index)
		{
			const FWorldBuilderObjective& Objective = Document.Mission.Objectives[Index];
			const FWorldBuilderPoint* const Region = Document.Mission.FindRegion(Objective.PointKey);
			if (not Region || Objective.Kind != EWorldBuilderObjectiveKind::Reach)
			{
				continue;
			}
			for (int32 Start = 0; Start < FMath::Min(Players, Starts.Num()); ++Start)
			{
				if (Region->GetContains(Starts[Start].Position))
				{
					AddAdvice(Issues, FText::Format(LOCTEXT("ReachedAtStart", "Start {0} is inside the region of objective {1}, so it "
					                                "is done at once."), Start + 1, Index + 1), Region->Position);
				}
			}
		}
	}

	/** Everything that must be right for the enemy forces and objectives of a mission. */
	void CheckMission(const FWorldBuilderDocument& Document, const UWorldBuilderTerrain& Terrain,
	                  const UWorldBuilderCatalog& Catalog, TArray<FWorldBuilderIssue>& Issues)
	{
		CheckGroups(Document, Terrain, Issues);
		constexpr int32 StartsWithEnemyBase = 2;
		if (Document.GetHasEnemyBase() && Document.Header.Starts.Num() < StartsWithEnemyBase)
		{
			AddError(Issues, LOCTEXT("NoBaseStart", "The enemy builds a base: place start 2 where it should stand."));
		}
		const TArray<FWorldBuilderObjective>& Objectives = Document.Mission.Objectives;
		// Without objectives a co-op match is about the enemy base.
		if (Objectives.IsEmpty() && Document.Header.Type == EWorldBuilderMapType::Mission)
		{
			AddError(Issues, LOCTEXT("NoObjectives", "Add at least one objective."));
		}
		else if (not Objectives.IsEmpty() && not Document.Mission.GetCanBeWon())
		{
			AddError(Issues, LOCTEXT("OnlyProtect", "Protecting without a time never ends: give it a time, or add another objective."));
		}
		for (int32 Index = 0; Index < Objectives.Num(); ++Index)
		{
			CheckObjective(Document, Catalog, Index, Issues);
		}
		CheckReachedRegions(Document, Issues);
		WorldBuilderTriggerCheck::Check(Document, Catalog, Issues);
	}

	TArray<FVector2D> ListCrystals(const FWorldBuilderDocument& Document)
	{
		const TCHAR* const CrystalIds = TEXT("radixite_crystal");
		TArray<FVector2D> Crystals;
		for (const FWorldBuilderObject& Object : Document.Objects)
		{
			if (Object.CatalogId.ToString().StartsWith(CrystalIds))
			{
				Crystals.Add(Object.Position);
			}
		}
		return Crystals;
	}

	/**
	 * @param Crystals Places of the Radixite crystals.
	 * @param Pair The starts of both human players.
	 * @return Index in the pair of a start whose harvesters have no crystals of their own nearby; INDEX_NONE when all is well.
	 */
	int32 FindStartWithoutCrystals(const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Pair, const int32 First = 0)
	{
		const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Crystals, Pair);
		for (int32 Player = First; Player < WorldBuilderCoopArrival::Players; ++Player)
		{
			for (int32 Share = 0; Share < WorldBuilderCoopArrival::CrystalsPerPlayer; ++Share)
			{
				const int32 Crystal = Shares[Player * WorldBuilderCoopArrival::CrystalsPerPlayer + Share];
				if (not Crystals.IsValidIndex(Crystal)
					|| FVector2D::Distance(Crystals[Crystal], Pair[Player].Position) >= ResourceRangeCm)
				{
					return Player;
				}
			}
		}
		return INDEX_NONE;
	}

	/** @return How many crystals within reach are closer to this start than to any other. */
	int32 CountOwnCrystals(const TArray<FVector2D>& Crystals, const TArray<FWorldBuilderStart>& Starts, const int32 Start)
	{
		int32 Count = 0;
		for (const FVector2D& Crystal : Crystals)
		{
			const double Distance = FVector2D::Distance(Crystal, Starts[Start].Position);
			const bool bIsCloserToOther = Starts.ContainsByPredicate([&Crystal, Distance](const FWorldBuilderStart& Other)
			{
				return FVector2D::Distance(Crystal, Other.Position) < Distance;
			});
			Count += Distance < ResourceRangeCm && not bIsCloserToOther ? 1 : 0;
		}
		return Count;
	}

	/** @return A start that cannot be used on two PCs, because its harvesters would have to share; INDEX_NONE when all can. */
	int32 FindStartUnfitForLan(const FWorldBuilderDocument& Document)
	{
		const TArray<FVector2D> Crystals = ListCrystals(Document);
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		for (int32 First = 0; First < Starts.Num(); ++First)
		{
			// All starts can be in use at once, so the pairs below are not enough.
			if (CountOwnCrystals(Crystals, Starts, First) < WorldBuilderCoopArrival::CrystalsPerPlayer)
			{
				return First;
			}
			for (int32 Second = First + 1; Second < Starts.Num(); ++Second)
			{
				const int32 Without = FindStartWithoutCrystals(Crystals, {Starts[First], Starts[Second]});
				if (Without != INDEX_NONE)
				{
					return Without == 0 ? First : Second;
				}
			}
		}
		return INDEX_NONE;
	}

	/** A map that became a skirmish map keeps its enemy forces, but they do not appear in a match. */
	void CheckSkirmish(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                   TArray<FWorldBuilderIssue>& Issues)
	{
		const FWorldBuilderObject* const Building = Document.Objects.FindByPredicate([&Catalog](const FWorldBuilderObject& Object)
		{
			const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Object.CatalogId);
			return Entry && Entry->GetIsEnemyBuilding();
		});
		if (Building)
		{
			AddAdvice(Issues, LOCTEXT("SkirmishBuildings", "Enemy buildings do not appear on a skirmish map."), Building->Position);
		}
		if (Document.Mission.Groups.Num() > 0)
		{
			AddAdvice(Issues, LOCTEXT("SkirmishForces", "Enemy forces do not appear on a skirmish map."),
			          Document.Mission.Groups[0].Position);
		}
		const int32 Unfit = FindStartUnfitForLan(Document);
		if (Unfit != INDEX_NONE)
		{
			AddAdvice(Issues, FText::Format(
				          LOCTEXT("LanCrystals", "Start {0} needs two Radixite crystals of its own within 120 m before two people "
				                  "can play this map over the network."), Unfit + 1),
			          Document.Header.Starts[Unfit].Position);
		}
	}

	/** Both players of a co-op map arrive with two harvesters, and each of those is sent to a crystal of its own. */
	void CheckCoop(const FWorldBuilderDocument& Document, TArray<FWorldBuilderIssue>& Issues)
	{
		const TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
		if (Starts.Num() > WorldBuilderLimits::MinCoopStarts)
		{
			AddAdvice(Issues, LOCTEXT("ExtraCoopStarts",
			                          "A co-op map uses starts 1 and 2 for the players and start 3 for the enemy; the others stay empty."));
		}
		if (Starts.Num() < WorldBuilderCoopArrival::Players)
		{
			return;
		}
		const TArray<FVector2D> Crystals = ListCrystals(Document);
		int32 Player = FindStartWithoutCrystals(Crystals, Starts);
		while (Player != INDEX_NONE)
		{
			AddError(Issues, FText::Format(
				         LOCTEXT("CoopCrystals", "Start {0} needs two Radixite crystals of its own within 120 m."), Player + 1),
			         Starts[Player].Position);
			Player = FindStartWithoutCrystals(Crystals, Starts, Player + 1);
		}
	}
}

TArray<FWorldBuilderIssue> WorldBuilderValidation::Check(const FWorldBuilderDocument& Document,
                                                         const UWorldBuilderTerrain& Terrain,
                                                         const UWorldBuilderCatalog& Catalog,
                                                         const TFunctionRef<float(FName)> GetRadiusCm)
{
	using namespace WorldBuilderValidationPrivate;
	TArray<FWorldBuilderIssue> Issues;
	CheckStarts(Document, Terrain, Issues);
	CheckObjects(Document, Catalog, GetRadiusCm, Issues);
	CheckReach(Document, Terrain, Catalog, GetRadiusCm, Issues);
	if (Document.Header.Type == EWorldBuilderMapType::Skirmish)
	{
		CheckSkirmish(Document, Catalog, Issues);
	}
	else
	{
		CheckMission(Document, Terrain, Catalog, Issues);
	}
	if (Document.Header.Type == EWorldBuilderMapType::Coop)
	{
		CheckCoop(Document, Issues);
	}
	Issues.StableSort([](const FWorldBuilderIssue& A, const FWorldBuilderIssue& B) { return A.bIsError && not B.bIsError; });
	return Issues;
}

bool WorldBuilderValidation::GetIsFitForLan(const FWorldBuilderDocument& Document)
{
	return Document.Header.Type == EWorldBuilderMapType::Skirmish
		&& WorldBuilderValidationPrivate::FindStartUnfitForLan(Document) == INDEX_NONE;
}

bool WorldBuilderValidation::GetCanPlay(const TArray<FWorldBuilderIssue>& Issues)
{
	return not Issues.ContainsByPredicate([](const FWorldBuilderIssue& Issue) { return Issue.bIsError; });
}

#undef LOCTEXT_NAMESPACE
