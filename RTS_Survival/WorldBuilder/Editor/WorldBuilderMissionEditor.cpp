// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMissionEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderFollow.h"
#include "WorldBuilderHistory.h"
#include "WorldBuilderViewOptions.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionEditor"

namespace WorldBuilderMissionEditorPrivate
{
	constexpr double GroupPickRadiusCm = 900.0;
	constexpr double PointPickRadiusCm = 500.0;
	constexpr float GroupRadiusCm = 700.f;
	constexpr float PointRadiusCm = 300.f;
	constexpr float LineWidthCm = 18.f;
	constexpr float SelectedWidthFactor = 2.5f;
	constexpr double PoleHeightCm = 1400.0;
	constexpr double LineStepCm = 800.0;
	constexpr double LineLiftCm = 40.0;
	constexpr double FirstPointDistanceCm = 3000.0;
	constexpr double PointSnapCm = 600.0;
	constexpr double DragStartCm = 60.0;
	constexpr float MarkRadiusCm = 250.f;
	constexpr double EdgePickCm = 350.0;
	constexpr float NewObjectiveMinutes = 5.f;
	const FLinearColor TargetColor(1.f, 0.75f, 0.05f);
	const FLinearColor ProtectColor(0.05f, 0.8f, 0.15f);

	double LimitRegionSide(const double Side)
	{
		return FMath::Clamp(Side, WorldBuilderMissionLimits::MinRegionCm, WorldBuilderMissionLimits::MaxRegionCm);
	}

	/** @return Whether a place is near the edge of a region; tells which sides are near, both for a circle. */
	bool GetIsNearEdge(const FWorldBuilderPoint& Region, const FVector2D& Ground, bool& bOutNorth, bool& bOutEast)
	{
		const FVector2D Offset = (Ground - Region.Position).GetAbs();
		if (Region.Shape == EWorldBuilderRegionShape::Circle)
		{
			bOutNorth = FMath::Abs(Offset.Size() - Region.HalfSize.X) < EdgePickCm;
			bOutEast = bOutNorth;
			return bOutNorth;
		}
		const bool bIsBeside = Offset.X < Region.HalfSize.X + EdgePickCm && Offset.Y < Region.HalfSize.Y + EdgePickCm;
		bOutNorth = bIsBeside && FMath::Abs(Offset.X - Region.HalfSize.X) < EdgePickCm;
		bOutEast = bIsBeside && FMath::Abs(Offset.Y - Region.HalfSize.Y) < EdgePickCm;
		return bOutNorth || bOutEast;
	}

	/** @return How far a place is from the edge of a region, inside or outside. */
	double GetEdgeDistance(const FWorldBuilderPoint& Region, const FVector2D& Ground)
	{
		const FVector2D Offset = (Ground - Region.Position).GetAbs();
		if (Region.Shape == EWorldBuilderRegionShape::Circle)
		{
			return FMath::Abs(Offset.Size() - Region.HalfSize.X);
		}
		const FVector2D Past = Offset - Region.HalfSize;
		return Past.GetMax() > 0.0 ? FVector2D::Max(Past, FVector2D::ZeroVector).Size() : -Past.GetMax();
	}

	float WrapYaw(const float Yaw)
	{
		constexpr float FullCircle = 360.f;
		return FMath::Fmod(Yaw + FullCircle * 2.f, FullCircle);
	}
}

void FWorldBuilderMissionEditor::Begin(FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                       TFunction<void(FWorldBuilderEdit&&)> AddEdit)
{
	M_Document = &Document;
	M_Catalog = &Catalog;
	M_AddEdit = MoveTemp(AddEdit);
	M_PendingBefore.Reset();
	ClearSelection();
	M_SelectedObjective = Document.Mission.Objectives.IsEmpty() ? INDEX_NONE : 0;
	M_Triggers.Begin(*this, Document, Catalog);
	M_Films.Begin(*this);
	OpenFilm(WorldBuilderFilmList::Intro);
	SelectShotNear(0);
}

const FLinearColor& FWorldBuilderMissionEditor::GetColor(const EWorldBuilderGroupType Type)
{
	static const FLinearColor Guard(0.75f, 0.1f, 0.6f);
	static const FLinearColor Patrol(0.05f, 0.35f, 1.f);
	static const FLinearColor AttackWave(0.9f, 0.08f, 0.03f);
	static const FLinearColor AirDrop(0.02f, 0.75f, 0.6f);
	static const FLinearColor Own(0.1f, 0.85f, 0.12f);
	switch (Type)
	{
	case EWorldBuilderGroupType::Guard: return Guard;
	case EWorldBuilderGroupType::Patrol: return Patrol;
	case EWorldBuilderGroupType::AttackWave: return AttackWave;
	case EWorldBuilderGroupType::Own: return Own;
	default: return AirDrop;
	}
}

const FLinearColor& FWorldBuilderMissionEditor::GetPointColor()
{
	static const FLinearColor Color(1.f, 0.85f, 0.1f);
	return Color;
}

const FWorldBuilderPoint* FWorldBuilderMissionEditor::GetSelectedPoint() const
{
	return M_Document ? M_Document->Mission.FindPoint(M_SelectedPointKey) : nullptr;
}

const FWorldBuilderGroup* FWorldBuilderMissionEditor::GetSelectedGroup() const
{
	return M_Document ? M_Document->Mission.FindGroup(M_SelectedKey) : nullptr;
}

const FWorldBuilderObjective* FWorldBuilderMissionEditor::GetObjective() const
{
	const bool bHasOne = M_Document && M_Document->Mission.Objectives.IsValidIndex(M_SelectedObjective);
	return bHasOne ? &M_Document->Mission.Objectives[M_SelectedObjective] : nullptr;
}

FVector2D FWorldBuilderMissionEditor::ClampToMap(const FVector2D& Position) const
{
	const double Half = M_Document->Header.GetHalfExtentCm() - WorldBuilderMissionLimits::EdgeMarginCm;
	return FVector2D(FMath::Clamp(Position.X, -Half, Half), FMath::Clamp(Position.Y, -Half, Half));
}

FVector2D FWorldBuilderMissionEditor::SnapToGrid(const FVector2D& Position) const
{
	const double Half = M_Document->Header.GetHalfExtentCm() - WorldBuilderMissionLimits::EdgeMarginCm;
	return ClampToMap(WorldBuilderGrid::Snap(Position, M_GridSizeCm, Half));
}

int32 FWorldBuilderMissionEditor::FindGroupNear(const FVector2D& Ground) const
{
	return FindGroupNear(Ground, [](const FWorldBuilderGroup&) { return true; });
}

int32 FWorldBuilderMissionEditor::FindGroupNear(const FVector2D& Ground, const TFunctionRef<bool(const FWorldBuilderGroup&)> GetFits) const
{
	int32 Nearest = INDEX_NONE;
	double NearestDistance = WorldBuilderMissionEditorPrivate::GroupPickRadiusCm;
	for (const FWorldBuilderGroup& Group : M_Document->Mission.Groups)
	{
		const double Distance = FVector2D::Distance(Group.Position, Ground);
		if (Distance < NearestDistance && GetFits(Group))
		{
			Nearest = Group.Key;
			NearestDistance = Distance;
		}
	}
	return Nearest;
}

int32 FWorldBuilderMissionEditor::FindPointNear(const FVector2D& Ground, const double RadiusCm) const
{
	int32 Nearest = INDEX_NONE;
	double NearestDistance = RadiusCm;
	for (const FWorldBuilderPoint& Point : M_Document->Mission.Points)
	{
		const double Distance = FVector2D::Distance(Point.Position, Ground);
		if (Distance < NearestDistance)
		{
			Nearest = Point.Key;
			NearestDistance = Distance;
		}
	}
	return Nearest;
}

int32 FWorldBuilderMissionEditor::FindRegionEdgeNear(const FVector2D& Ground) const
{
	const FWorldBuilderPoint* const Region = M_Document->Mission.Points.FindByPredicate([&Ground](const FWorldBuilderPoint& Point)
	{
		bool bIsNorth = false;
		bool bIsEast = false;
		return Point.GetIsRegion() && WorldBuilderMissionEditorPrivate::GetIsNearEdge(Point, Ground, bIsNorth, bIsEast);
	});
	return Region ? Region->Key : INDEX_NONE;
}

FWorldBuilderStop FWorldBuilderMissionEditor::SnapToPoint(const FVector2D& Ground) const
{
	const FWorldBuilderPoint* const Point =
		M_Document->Mission.FindPoint(FindPointNear(Ground, WorldBuilderMissionEditorPrivate::PointSnapCm));
	return Point ? FWorldBuilderStop{Point->Position, Point->Key} : FWorldBuilderStop{SnapToGrid(Ground)};
}

// ---------------------------------------------------------------------------------------------------------- Mouse

void FWorldBuilderMissionEditor::PressEnemy(const FVector2D& Ground)
{
	using namespace WorldBuilderMissionEditorPrivate;
	FinishEdit();
	M_PressGround = Ground;
	bM_HasMoved = false;
	if (M_Click == EWorldBuilderEnemyClick::PlaceGroup)
	{
		constexpr bool bWithRoute = true;
		PlaceGroup(SnapToPoint(Ground), M_PlacedType, bWithRoute);
		return;
	}
	if (M_Click == EWorldBuilderEnemyClick::AddRoutePoint)
	{
		AddStop(SnapToPoint(Ground));
		return;
	}
	if (const FWorldBuilderGroup* const Selected = GetSelectedGroup())
	{
		M_SelectedStop = Selected->Route.IndexOfByPredicate([&Ground](const FWorldBuilderStop& Stop)
		{
			return FVector2D::Distance(Stop.Position, Ground) < PointPickRadiusCm;
		});
		NoteStop(*Selected);
	}
	if (M_SelectedStop == INDEX_NONE)
	{
		M_SelectedKey = FindGroupNear(Ground);
	}
	const FWorldBuilderGroup* const Held = GetSelectedGroup();
	bM_IsDragging = Held != nullptr;
	if (Held)
	{
		const bool bIsStop = Held->Route.IsValidIndex(M_SelectedStop);
		M_DragOffset = (bIsStop ? Held->Route[M_SelectedStop].Position : Held->Position) - Ground;
	}
}

void FWorldBuilderMissionEditor::HoldEnemy(const FVector2D& Ground)
{
	bM_HasMoved |= FVector2D::Distance(Ground, M_PressGround) > WorldBuilderMissionEditorPrivate::DragStartCm;
	if (not bM_IsDragging || not bM_HasMoved)
	{
		return;
	}
	const FWorldBuilderStop Place = SnapToPoint(Ground + M_DragOffset);
	constexpr bool bIsFinal = false;
	EditSelectedGroup(LOCTEXT("Move", "Move enemy"), [this, &Place](FWorldBuilderGroup& Group)
	{
		if (Group.Route.IsValidIndex(M_SelectedStop))
		{
			Group.Route[M_SelectedStop] = Place;
			return;
		}
		Group.Position = Place.Position;
		Group.PointKey = Place.PointKey;
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::ReleaseEnemy()
{
	bM_IsDragging = false;
	FinishEdit();
}

void FWorldBuilderMissionEditor::PressPoint(const FVector2D& Ground)
{
	FinishEdit();
	M_PressGround = Ground;
	bM_HasMoved = false;
	bM_HoldsNorthEdge = false;
	bM_HoldsEastEdge = false;
	const FWorldBuilderPoint* const Near = M_Document->Mission.FindPoint(FindPointNear(Ground, WorldBuilderMissionEditorPrivate::PointPickRadiusCm));
	// On a small region the edge lies within reach of the middle.
	const bool bIsAtEdge = Near && Near->GetIsRegion()
		&& WorldBuilderMissionEditorPrivate::GetEdgeDistance(*Near, Ground) < FVector2D::Distance(Near->Position, Ground);
	SelectPoint(Near ? Near->Key : INDEX_NONE);
	if (not Near || bIsAtEdge)
	{
		SelectPoint(Near ? Near->Key : FindRegionEdgeNear(Ground));
		if (const FWorldBuilderPoint* const Region = GetSelectedPoint())
		{
			WorldBuilderMissionEditorPrivate::GetIsNearEdge(*Region, Ground, bM_HoldsNorthEdge, bM_HoldsEastEdge);
		}
	}
	if (M_SelectedPointKey == INDEX_NONE)
	{
		PlacePoint(Ground);
	}
	const FWorldBuilderPoint* const Held = GetSelectedPoint();
	bM_IsDragging = Held != nullptr;
	M_DragOffset = Held ? Held->Position - Ground : FVector2D::ZeroVector;
	if (Held && (bM_HoldsNorthEdge || bM_HoldsEastEdge))
	{
		// The edge keeps the distance to the cursor that it had at the click.
		const FVector2D Offset = (Ground - Held->Position).GetAbs();
		const bool bIsCircle = Held->Shape == EWorldBuilderRegionShape::Circle;
		M_DragOffset = Held->HalfSize - (bIsCircle ? FVector2D(Offset.Size()) : Offset);
	}
}

void FWorldBuilderMissionEditor::PlacePoint(const FVector2D& Ground)
{
	if (M_Document->Mission.Points.Num() >= WorldBuilderMissionLimits::MaxPoints)
	{
		return;
	}
	const bool bIsRegion = M_PlacedShape != EWorldBuilderRegionShape::None;
	const FText FirstName = bIsRegion ? LOCTEXT("RegionName", "Region 1") : LOCTEXT("PointName", "Point 1");
	FWorldBuilderPoint Point;
	Point.Key = M_Document->TakeKey();
	Point.Name = M_Document->Mission.MakePointName(FirstName.ToString());
	Point.Position = SnapToGrid(Ground);
	Point.Shape = M_PlacedShape;
	Point.HalfSize = bIsRegion ? FVector2D(WorldBuilderMissionLimits::NewRegionCm) : FVector2D::ZeroVector;
	// The player may still pull it to its place before letting go, all in one step of undo.
	constexpr bool bIsFinal = false;
	Edit(bIsRegion ? LOCTEXT("PlaceRegion", "Place region") : LOCTEXT("PlacePoint", "Place point"),
	     [&Point](FWorldBuilderMission& Mission) { Mission.Points.Add(Point); }, bIsFinal);
	SelectPoint(Point.Key);
}

void FWorldBuilderMissionEditor::HoldPoint(const FVector2D& Ground)
{
	bM_HasMoved |= FVector2D::Distance(Ground, M_PressGround) > WorldBuilderMissionEditorPrivate::DragStartCm;
	if (not bM_IsDragging || not bM_HasMoved)
	{
		return;
	}
	if (bM_HoldsNorthEdge || bM_HoldsEastEdge)
	{
		ResizeRegion(Ground);
		return;
	}
	const FVector2D Position = SnapToGrid(Ground + M_DragOffset);
	constexpr bool bIsFinal = false;
	EditSelectedPoint(LOCTEXT("MovePoint", "Move point"), [&Position](FWorldBuilderPoint& Point) { Point.Position = Position; },
	                  bIsFinal);
}

void FWorldBuilderMissionEditor::ResizeRegion(const FVector2D& Ground)
{
	const FWorldBuilderPoint* const Region = GetSelectedPoint();
	if (not Region)
	{
		return;
	}
	const FVector2D Offset = (Ground - Region->Position).GetAbs();
	const bool bIsCircle = Region->Shape == EWorldBuilderRegionShape::Circle;
	const FVector2D Pulled = (bIsCircle ? FVector2D(Offset.Size()) : Offset) + M_DragOffset;
	constexpr bool bIsFinal = false;
	SetSelectedSize(bIsCircle ? Pulled
		                : FVector2D(bM_HoldsNorthEdge ? Pulled.X : Region->HalfSize.X, bM_HoldsEastEdge ? Pulled.Y : Region->HalfSize.Y),
	                bIsFinal);
}

void FWorldBuilderMissionEditor::ReleasePoint()
{
	bM_IsDragging = false;
	FinishEdit();
}

void FWorldBuilderMissionEditor::PressObjective(const FVector2D& Ground, const FWorldBuilderObject* ObjectUnderCursor)
{
	const FWorldBuilderObjective* const Objective = GetObjective();
	if (not Objective)
	{
		return;
	}
	if (Objective->GetNeedsRegion())
	{
		if (const FWorldBuilderPoint* const Region = M_Document->Mission.FindRegionAt(Ground))
		{
			SetObjectiveRegion(Region->Key);
		}
		return;
	}
	const int32 Key = Objective->GetNeedsTargets() ? FindTarget(Ground, ObjectUnderCursor) : INDEX_NONE;
	if (Key != INDEX_NONE)
	{
		ToggleTarget(Key);
	}
}

int32 FWorldBuilderMissionEditor::FindTarget(const FVector2D& Ground, const FWorldBuilderObject* const ObjectUnderCursor) const
{
	const FWorldBuilderObjective* const Objective = GetObjective();
	// A target that no longer fits, because it has another owner or was replaced, can still be taken out.
	const bool bIsTarget = Objective && ObjectUnderCursor && Objective->Targets.Contains(ObjectUnderCursor->Key);
	if (bIsTarget || (Objective && ObjectUnderCursor && M_Catalog.IsValid()
		&& WorldBuilderOwnedObjects::GetFitsObjective(*M_Document, *M_Catalog, ObjectUnderCursor->Key, Objective->Kind)))
	{
		return ObjectUnderCursor->Key;
	}
	if (not Objective)
	{
		return INDEX_NONE;
	}
	return FindGroupNear(Ground, [this, Objective](const FWorldBuilderGroup& Group)
	{
		// One that a trigger sends later can still be taken out.
		return Objective->Targets.Contains(Group.Key)
			|| (Group.GetFitsObjective(Objective->Kind) && WorldBuilderTriggers::GetStandsAtStart(M_Document->Mission, Group));
	});
}

void FWorldBuilderMissionEditor::ToggleTarget(const int32 Key)
{
	Edit(LOCTEXT("Target", "Objective target"), [this, Key](FWorldBuilderMission& Mission)
	{
		FWorldBuilderObjective& Objective = Mission.Objectives[M_SelectedObjective];
		const bool bWasTarget = Objective.Targets.Remove(Key) > 0;
		if (bWasTarget || Objective.Targets.Num() >= WorldBuilderMissionLimits::MaxTargets)
		{
			return;
		}
		Objective.Targets.Add(Key);
		// Nobody can be asked to protect and to destroy the same building.
		for (FWorldBuilderObjective& Other : Mission.Objectives)
		{
			if (Other.Kind != Objective.Kind)
			{
				Other.Targets.Remove(Key);
			}
		}
	});
}

bool FWorldBuilderMissionEditor::Cancel()
{
	if (M_Click != EWorldBuilderEnemyClick::Select)
	{
		M_Click = EWorldBuilderEnemyClick::Select;
		return true;
	}
	const bool bHadSelection = M_SelectedKey != INDEX_NONE || M_SelectedPointKey != INDEX_NONE;
	ClearSelection();
	return bHadSelection;
}

// -------------------------------------------------------------------------------------------------------- Actions

void FWorldBuilderMissionEditor::StartPlacing(const EWorldBuilderGroupType Type)
{
	const bool bIsSecondClick = M_Click == EWorldBuilderEnemyClick::PlaceGroup && M_PlacedType == Type;
	M_PlacedType = Type;
	M_Click = bIsSecondClick ? EWorldBuilderEnemyClick::Select : EWorldBuilderEnemyClick::PlaceGroup;
}

void FWorldBuilderMissionEditor::StartRoute()
{
	const bool bIsSecondClick = M_Click == EWorldBuilderEnemyClick::AddRoutePoint;
	M_Click = bIsSecondClick ? EWorldBuilderEnemyClick::Select : EWorldBuilderEnemyClick::AddRoutePoint;
}

void FWorldBuilderMissionEditor::SelectGroup(const int32 Key)
{
	M_SelectedKey = Key;
	M_SelectedStop = INDEX_NONE;
	M_Click = EWorldBuilderEnemyClick::Select;
}

void FWorldBuilderMissionEditor::SelectPoint(const int32 Key)
{
	M_SelectedPointKey = Key;
}

void FWorldBuilderMissionEditor::SelectObjective(const int32 Index)
{
	M_SelectedObjective = Index;
}

void FWorldBuilderMissionEditor::ClearSelection()
{
	SelectGroup(INDEX_NONE);
	SelectPoint(INDEX_NONE);
	bM_IsDragging = false;
}

int32 FWorldBuilderMissionEditor::SetEnemyFaction(const EWorldBuilderEnemyFaction Faction)
{
	if (not M_Catalog.IsValid() || M_Document->Mission.EnemyAI.Faction == Faction)
	{
		return 0;
	}
	int32 Changed = 0;
	Edit(LOCTEXT("EnemyFaction", "Faction of the enemy"), [this, Faction, &Changed](FWorldBuilderMission& Mission)
	{
		Mission.EnemyAI.Faction = Faction;
		Changed = WorldBuilderRosters::FitEnemies(Mission, *M_Catalog);
	});
	return Changed;
}

void FWorldBuilderMissionEditor::PlaceGroup(const FWorldBuilderStop& Place, const EWorldBuilderGroupType Type,
                                            const bool bWithRoute)
{
	using namespace WorldBuilderMissionEditorPrivate;
	FWorldBuilderGroup Group;
	Group.Type = Type;
	const FWorldBuilderUnitEntry* const FirstUnit =
		M_Catalog.IsValid() ? WorldBuilderRosters::FindFirst(*M_Catalog, not Group.GetIsOwn(), M_Document->Mission.EnemyAI.Faction) : nullptr;
	if (M_Document->Mission.Groups.Num() >= WorldBuilderMissionLimits::MaxGroups || not FirstUnit)
	{
		return;
	}
	Group.Position = Place.Position;
	Group.PointKey = Place.PointKey;
	// New enemy forces look at the player's base, and their route starts that way; those of a player look away from it.
	const TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	const FVector2D Goal = Starts.IsEmpty() ? FVector2D::ZeroVector : Starts[0].Position;
	// Right on the start there is no such way, so it looks at the middle of the map; in the middle any way is as good.
	const FVector2D ToMiddle = Group.Position.IsNearlyZero() ? FVector2D::UnitX() : -Group.Position;
	const FVector2D Way = Goal.Equals(Group.Position) ? ToMiddle : Goal - Group.Position;
	const FVector2D Direction = Way.GetSafeNormal() * (Group.GetIsOwn() ? -1.0 : 1.0);
	Group.FirstMinutes = Group.GetIsOwn() ? 0.f : Group.FirstMinutes;
	Group.Yaw = WrapYaw(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X))));
	Group.Units.Add({FirstUnit->Id, 1});
	if (Group.Type == EWorldBuilderGroupType::Patrol)
	{
		Group.Route = {Place};
	}
	if (Group.Type == EWorldBuilderGroupType::Patrol && bWithRoute)
	{
		Group.Route.Add({ClampToMap(Group.Position + Direction * FirstPointDistanceCm)});
	}
	Group.Key = M_Document->TakeKey();
	Edit(Group.GetIsOwn() ? LOCTEXT("PlaceOwn", "Place units") : LOCTEXT("Place", "Place enemy"), [&Group](FWorldBuilderMission& Mission) { Mission.Groups.Add(Group); });
	SelectGroup(Group.Key);
}

void FWorldBuilderMissionEditor::PlaceGroupAtPoint(const EWorldBuilderGroupType Type, const int32 PointKey)
{
	FinishEdit();
	const FWorldBuilderPoint* const Point = M_Document->Mission.FindPoint(PointKey);
	if (not Point)
	{
		return;
	}
	// The player picks the stops next, so a patrol gets no second one of its own.
	constexpr bool bWithRoute = false;
	const int32 CountBefore = M_Document->Mission.Groups.Num();
	PlaceGroup({Point->Position, Point->Key}, Type, bWithRoute);
	const FWorldBuilderGroup* const Placed = GetSelectedGroup();
	// Units of a player and those of an air drop usually just stand there.
	const bool bNeedsRoute = Placed && Placed->GetHasRoute() && not Placed->GetIsOwn() && Placed->Type != EWorldBuilderGroupType::AirDrop;
	if (bNeedsRoute && M_Document->Mission.Groups.Num() > CountBefore)
	{
		M_Click = EWorldBuilderEnemyClick::AddRoutePoint;
	}
}

void FWorldBuilderMissionEditor::AddStop(const FWorldBuilderStop& Stop)
{
	EditSelectedGroup(LOCTEXT("AddStop", "Add stop"), [&Stop](FWorldBuilderGroup& Group)
	{
		if (Group.GetHasRoute() && Group.Route.Num() < WorldBuilderMissionLimits::MaxRoutePoints)
		{
			Group.Route.Add(Stop);
		}
	});
	const FWorldBuilderGroup* const Group = GetSelectedGroup();
	if (Group && Group->Route.Num() >= WorldBuilderMissionLimits::MaxRoutePoints)
	{
		M_Click = EWorldBuilderEnemyClick::Select;
	}
}

void FWorldBuilderMissionEditor::AddStopAtPoint(const int32 PointKey)
{
	if (const FWorldBuilderPoint* const Point = M_Document->Mission.FindPoint(PointKey))
	{
		AddStop({Point->Position, Point->Key});
	}
}

void FWorldBuilderMissionEditor::SetPlace(const int32 Stop, const int32 PointKey)
{
	EditSelectedGroup(LOCTEXT("SetPlace", "Choose point"), [Stop, PointKey](FWorldBuilderGroup& Group)
	{
		// The position follows once the edit is done.
		(Group.Route.IsValidIndex(Stop) ? Group.Route[Stop].PointKey : Group.PointKey) = PointKey;
	});
}

void FWorldBuilderMissionEditor::RemoveStop(const int32 Stop)
{
	M_SelectedStop = INDEX_NONE;
	EditSelectedGroup(LOCTEXT("DeletePoint", "Delete stop"), [Stop](FWorldBuilderGroup& Group)
	{
		if (Group.Route.IsValidIndex(Stop))
		{
			Group.Route.RemoveAt(Stop);
		}
	});
}

void FWorldBuilderMissionEditor::MoveStopUp(const int32 Stop)
{
	M_SelectedStop = INDEX_NONE;
	EditSelectedGroup(LOCTEXT("MoveStop", "Change route order"), [Stop](FWorldBuilderGroup& Group)
	{
		if (Stop > 0 && Group.Route.IsValidIndex(Stop))
		{
			Group.Route.Swap(Stop, Stop - 1);
		}
	});
}

void FWorldBuilderMissionEditor::DeleteSelectedPoint()
{
	if (not GetSelectedPoint())
	{
		return;
	}
	const int32 Key = M_SelectedPointKey;
	Edit(LOCTEXT("DeleteMapPoint", "Delete point"), [Key](FWorldBuilderMission& Mission)
	{
		Mission.Points.RemoveAll([Key](const FWorldBuilderPoint& Point) { return Point.Key == Key; });
	});
	SelectPoint(INDEX_NONE);
}

void FWorldBuilderMissionEditor::RenameSelectedPoint(const FString& Name, const bool bIsFinal)
{
	EditSelectedPoint(LOCTEXT("RenamePoint", "Rename point"), [&Name](FWorldBuilderPoint& Point) { Point.Name = Name; }, bIsFinal);
}

void FWorldBuilderMissionEditor::EditSelectedPoint(const FText& Label, const TFunctionRef<void(FWorldBuilderPoint&)> Change,
                                                   const bool bIsFinal)
{
	const int32 Key = M_SelectedPointKey;
	Edit(Label, [Key, &Change](FWorldBuilderMission& Mission)
	{
		if (FWorldBuilderPoint* const Point = Mission.FindPoint(Key))
		{
			Change(*Point);
		}
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::SetSelectedShape(const EWorldBuilderRegionShape Shape)
{
	const FWorldBuilderPoint* const Selected = GetSelectedPoint();
	if (Selected && Selected->Shape == Shape)
	{
		return;
	}
	EditSelectedPoint(LOCTEXT("PointShape", "Change region"), [Shape](FWorldBuilderPoint& Point)
	{
		const double Side = Point.GetIsRegion() ? Point.HalfSize.X : WorldBuilderMissionLimits::NewRegionCm;
		Point.Shape = Shape;
		Point.HalfSize = Point.GetIsRegion() ? FVector2D(Side) : FVector2D::ZeroVector;
	});
}

void FWorldBuilderMissionEditor::SetSelectedSize(const FVector2D& HalfSize, const bool bIsFinal)
{
	EditSelectedPoint(LOCTEXT("RegionSize", "Region size"), [&HalfSize](FWorldBuilderPoint& Point)
	{
		using namespace WorldBuilderMissionEditorPrivate;
		if (not Point.GetIsRegion())
		{
			return;
		}
		const bool bIsCircle = Point.Shape == EWorldBuilderRegionShape::Circle;
		Point.HalfSize = FVector2D(LimitRegionSide(HalfSize.X), LimitRegionSide(bIsCircle ? HalfSize.X : HalfSize.Y));
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::DeleteSelected()
{
	const FWorldBuilderGroup* const Group = GetSelectedGroup();
	if (not Group)
	{
		return;
	}
	if (Group->Route.IsValidIndex(M_SelectedStop))
	{
		RemoveStop(M_SelectedStop);
		return;
	}
	DeleteSelectedGroup();
}

void FWorldBuilderMissionEditor::DeleteSelectedGroup()
{
	if (not GetSelectedGroup())
	{
		return;
	}
	const int32 Key = M_SelectedKey;
	Edit(LOCTEXT("DeleteGroup", "Delete enemy"), [Key](FWorldBuilderMission& Mission)
	{
		Mission.Groups.RemoveAll([Key](const FWorldBuilderGroup& Each) { return Each.Key == Key; });
		Mission.DropTarget(Key);
	});
	ClearSelection();
}

void FWorldBuilderMissionEditor::RotateSelected(const float DeltaYaw)
{
	EditSelectedGroup(LOCTEXT("Rotate", "Rotate enemy"), [DeltaYaw](FWorldBuilderGroup& Group)
	{
		Group.Yaw = WorldBuilderMissionEditorPrivate::WrapYaw(Group.Yaw + DeltaYaw);
	});
}

void FWorldBuilderMissionEditor::AddObjective()
{
	const int32 Count = M_Document->Mission.Objectives.Num();
	if (Count >= WorldBuilderMissionLimits::MaxObjectives)
	{
		return;
	}
	Edit(LOCTEXT("AddObjective", "Add objective"), [Count](FWorldBuilderMission& Mission)
	{
		FWorldBuilderObjective Objective;
		Objective.Title = WorldBuilderObjectiveTexts::MakeFreeTitle(Mission, Objective.Kind, Count + 1);
		Mission.Objectives.Add(Objective);
	});
	M_SelectedObjective = Count;
}

void FWorldBuilderMissionEditor::EditObjective(const FText& Label, const TFunctionRef<void(FWorldBuilderObjective&)> Change,
                                               const bool bIsFinal)
{
	const int32 Index = M_SelectedObjective;
	Edit(Label, [Index, &Change](FWorldBuilderMission& Mission)
	{
		if (Mission.Objectives.IsValidIndex(Index))
		{
			Change(Mission.Objectives[Index]);
		}
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::SetObjectiveKind(const EWorldBuilderObjectiveKind Kind)
{
	FinishEdit();
	const int32 Number = M_SelectedObjective + 1;
	const FWorldBuilderPoint* const Region = M_Document->Mission.Points.FindByPredicate([](const FWorldBuilderPoint& Point)
	{
		return Point.GetIsRegion();
	});
	const int32 FirstRegion = Region ? Region->Key : INDEX_NONE;
	// Its trigger has the words as long as it decides the objective.
	const FString Title = WorldBuilderObjectiveTriggers::GetTitle(M_Document->Mission, M_SelectedObjective);
	const FString Description = WorldBuilderObjectiveTriggers::GetDescription(M_Document->Mission, M_SelectedObjective);
	EditObjective(LOCTEXT("ObjectiveKind", "Kind of objective"), [&](FWorldBuilderObjective& Objective)
	{
		if (Objective.Kind == Kind)
		{
			return;
		}
		// A text that the player wrote stays.
		Objective.Title = WorldBuilderTextCut::Left(Title, WorldBuilderMissionLimits::MaxTitleLength);
		Objective.Description = Description.Equals(WorldBuilderObjectiveTriggers::GetFirstDescription(), ESearchCase::CaseSensitive)
			? FString() : WorldBuilderTextCut::Left(Description, WorldBuilderMissionLimits::MaxDescriptionLength);
		Objective.Title = WorldBuilderObjectiveTexts::GetHasMadeTitle(Objective)
			? WorldBuilderObjectiveTexts::MakeFreeTitle(M_Document->Mission, Kind, Number) : Objective.Title;
		Objective.Kind = Kind;
		Objective.Targets.Reset();
		const bool bNeedsTime = Objective.GetHasTime() && Kind != EWorldBuilderObjectiveKind::Protect;
		Objective.Minutes = bNeedsTime ? WorldBuilderMissionEditorPrivate::NewObjectiveMinutes : 0.f;
		const int32 PointKey = Objective.PointKey == INDEX_NONE ? FirstRegion : Objective.PointKey;
		Objective.PointKey = Objective.GetNeedsRegion() ? PointKey : INDEX_NONE;
	});
}

void FWorldBuilderMissionEditor::SetObjectiveRegion(const int32 PointKey)
{
	EditObjective(LOCTEXT("ObjectiveRegion", "Region of the objective"), [PointKey](FWorldBuilderObjective& Objective)
	{
		Objective.PointKey = PointKey;
	});
}

void FWorldBuilderMissionEditor::SetObjectiveMinutes(const float Minutes, const bool bIsFinal)
{
	EditObjective(LOCTEXT("ObjectiveTime", "Time of the objective"), [Minutes](FWorldBuilderObjective& Objective)
	{
		Objective.Minutes = Minutes;
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::RemoveObjective(const int32 Index)
{
	if (not M_Document->Mission.Objectives.IsValidIndex(Index))
	{
		return;
	}
	Edit(LOCTEXT("RemoveObjective", "Remove objective"), [Index](FWorldBuilderMission& Mission)
	{
		Mission.Objectives.RemoveAt(Index);
		WorldBuilderTriggers::ForgetObjective(Mission, Index);
	});
	M_Triggers.ForgetUseOfObjectives();
	CheckSelection();
}

void FWorldBuilderMissionEditor::Edit(const FText& Label, const TFunctionRef<void(FWorldBuilderMission&)> Change,
                                      const bool bIsFinal)
{
	if (not M_Document)
	{
		return;
	}
	if (not M_PendingBefore.IsSet())
	{
		M_PendingBefore = M_Document->Mission;
		M_PendingLabel = Label;
		bM_IsPendingMixed = false;
	}
	bM_IsPendingMixed |= not M_PendingLabel.EqualTo(Label);
	M_PendingLabel = Label;
	Change(M_Document->Mission);
	M_Document->Mission.FollowPoints();
	if (bIsFinal)
	{
		FinishEdit();
	}
}

const FWorldBuilderMission* FWorldBuilderMissionEditor::FindBegin(const FText& Label) const
{
	const bool bIsSame = M_PendingBefore.IsSet() && not bM_IsPendingMixed && M_PendingLabel.EqualTo(Label);
	return bIsSame ? &M_PendingBefore.GetValue() : nullptr;
}

void FWorldBuilderMissionEditor::EditSelectedGroup(const FText& Label, const TFunctionRef<void(FWorldBuilderGroup&)> Change,
                                                   const bool bIsFinal)
{
	const int32 Key = M_SelectedKey;
	Edit(Label, [this, Key, &Change](FWorldBuilderMission& Mission)
	{
		if (FWorldBuilderGroup* const Group = Mission.FindGroup(Key))
		{
			Change(*Group);
			NoteStop(*Group);
		}
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::FinishEdit()
{
	if (not M_PendingBefore.IsSet())
	{
		return;
	}
	FWorldBuilderEdit Finished;
	Finished.Label = M_PendingLabel;
	if (not (M_PendingBefore.GetValue() == M_Document->Mission))
	{
		Finished.MissionBefore = MoveTemp(M_PendingBefore);
		Finished.MissionAfter = M_Document->Mission;
	}
	M_PendingBefore.Reset();
	M_AddEdit(MoveTemp(Finished));
	M_Triggers.FollowObjectives();
}

void FWorldBuilderMissionEditor::NoteStop(const FWorldBuilderGroup& Group)
{
	M_SelectedRouteLength = Group.Route.Num();
	M_KnownStop = Group.Route.IsValidIndex(M_SelectedStop) ? Group.Route[M_SelectedStop] : FWorldBuilderStop();
}

void FWorldBuilderMissionEditor::FollowStop(const FWorldBuilderGroup& Group)
{
	if (M_SelectedStop == INDEX_NONE)
	{
		return;
	}
	// Undo can put another stop at the same number. The whole force is then let go, or Delete would take that instead of the stop.
	if (Group.Route.Num() != M_SelectedRouteLength)
	{
		SelectGroup(INDEX_NONE);
		return;
	}
	const bool bIsThere = Group.Route.IsValidIndex(M_SelectedStop) && Group.Route[M_SelectedStop] == M_KnownStop;
	const int32 Moved = Group.Route.IndexOfByKey(M_KnownStop);
	// One that is nowhere now has another place on the map, not in the order.
	M_SelectedStop = bIsThere || Moved == INDEX_NONE ? M_SelectedStop : Moved;
	NoteStop(Group);
}

void FWorldBuilderMissionEditor::CheckSelection(const FWorldBuilderMission* const Before)
{
	const FWorldBuilderGroup* const Group = GetSelectedGroup();
	if (not GetSelectedPoint())
	{
		SelectPoint(INDEX_NONE);
	}
	if (not Group)
	{
		const bool bIsPlacing = M_Click == EWorldBuilderEnemyClick::PlaceGroup;
		SelectGroup(INDEX_NONE);
		M_Click = bIsPlacing ? EWorldBuilderEnemyClick::PlaceGroup : EWorldBuilderEnemyClick::Select;
	}
	if (Group)
	{
		FollowStop(*Group);
	}
	M_Triggers.StopPick();
	if (Before)
	{
		FollowSelection(*Before);
	}
	M_SelectedObjective = FMath::Min(M_SelectedObjective, M_Document->Mission.Objectives.Num() - 1);
	const bool bIsShotGone = M_SelectedShot != INDEX_NONE && (not GetShot() || GetShot()->Flight != M_OpenFilm);
	if (bIsShotGone)
	{
		SelectShotNear(M_SelectedShot);
	}
	M_Films.CheckSelection();
	M_Triggers.FollowObjectives();
}

void FWorldBuilderMissionEditor::FollowSelection(const FWorldBuilderMission& Before)
{
	const FWorldBuilderMission& Now = M_Document->Mission;
	const int32 Objective = WorldBuilderFollow::Find(Before.Objectives, Now.Objectives, M_SelectedObjective);
	M_SelectedObjective = Objective == INDEX_NONE ? M_SelectedObjective : Objective;
	M_Triggers.FollowLine(Before);
	M_Films.FollowSelection(Before);
	const int32 Shot = WorldBuilderFollow::Find(Before.Shots, Now.Shots, M_SelectedShot);
	if (Shot == M_SelectedShot)
	{
		return;
	}
	if (Now.Shots.IsValidIndex(Shot) && Now.Shots[Shot].Flight == M_OpenFilm)
	{
		SelectShot(Shot);
		return;
	}
	SelectShotNear(M_SelectedShot);
}

// --------------------------------------------------------------------------------------------------------- Guides

void FWorldBuilderMissionEditor::DrawGroundLine(const FVector2D& From, const FVector2D& To, const FLinearColor& Color,
                                                const float WidthCm, AWorldBuilderObjectStage& Stage,
                                                const UWorldBuilderTerrain& Terrain)
{
	using namespace WorldBuilderMissionEditorPrivate;
	const auto GetPoint = [&Terrain](const FVector2D& Position)
	{
		return FVector(Position, Terrain.GetGroundZ(FVector(Position, 0.0)) + LineLiftCm);
	};
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / LineStepCm));
	FVector Last = GetPoint(From);
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const FVector Next = GetPoint(FMath::Lerp(From, To, static_cast<double>(Step) / Steps));
		Stage.AddLine(Last, Next, Color, WidthCm);
		Last = Next;
	}
}

void FWorldBuilderMissionEditor::DrawGroup(const FWorldBuilderGroup& Group, AWorldBuilderObjectStage& Stage,
                                           const UWorldBuilderTerrain& Terrain) const
{
	using namespace WorldBuilderMissionEditorPrivate;
	const FLinearColor& Color = GetColor(Group.Type);
	const bool bIsSelected = Group.Key == M_SelectedKey;
	const float Width = bIsSelected ? LineWidthCm * SelectedWidthFactor : LineWidthCm;
	Stage.AddGroundRing(Group.Position, GroupRadiusCm, Color, Width);
	const FVector Ground(Group.Position, Terrain.GetGroundZ(FVector(Group.Position, 0.0)));
	Stage.AddLine(Ground, Ground + FVector(0.0, 0.0, PoleHeightCm), Color, Width);
	const FVector2D Forward(FRotator(0.0, Group.Yaw, 0.0).Vector());
	DrawGroundLine(Group.Position, Group.Position + Forward * GroupRadiusCm, Color, Width, Stage, Terrain);
	if (not Group.GetHasRoute())
	{
		return;
	}
	FVector2D Last = Group.Position;
	for (int32 Index = 0; Index < Group.Route.Num(); ++Index)
	{
		const bool bIsPointSelected = bIsSelected && Index == M_SelectedStop;
		const FVector2D& Stop = Group.Route[Index].Position;
		DrawGroundLine(Last, Stop, Color, Width, Stage, Terrain);
		Stage.AddGroundRing(Stop, PointRadiusCm, Color, bIsPointSelected ? Width * SelectedWidthFactor : Width);
		Last = Stop;
	}
	const TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	if (Group.Type == EWorldBuilderGroupType::AttackWave && Group.bGoToPlayerBase && not Starts.IsEmpty())
	{
		constexpr float ThinLine = 0.5f;
		DrawGroundLine(Last, Starts[0].Position, Color, LineWidthCm * ThinLine, Stage, Terrain);
	}
}

void FWorldBuilderMissionEditor::DrawGroups(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const
{
	for (const FWorldBuilderGroup& Group : M_Document->Mission.Groups)
	{
		DrawGroup(Group, Stage, Terrain);
	}
}

void FWorldBuilderMissionEditor::DrawPoints(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const
{
	using namespace WorldBuilderMissionEditorPrivate;
	constexpr float CrossShare = 0.7f;
	for (const FWorldBuilderPoint& Point : M_Document->Mission.Points)
	{
		const float Width = Point.Key == M_SelectedPointKey ? LineWidthCm * SelectedWidthFactor : LineWidthCm;
		const FVector Ground(Point.Position, Terrain.GetGroundZ(FVector(Point.Position, 0.0)));
		Stage.AddGroundRing(Point.Position, MarkRadiusCm, GetPointColor(), Width);
		Stage.AddLine(Ground, Ground + FVector(0.0, 0.0, PointHeightCm), GetPointColor(), Width);
		Stage.AddRegion(Point, GetPointColor(), Width);
		for (const FVector2D& Arm : {FVector2D(CrossShare, CrossShare), FVector2D(CrossShare, -CrossShare)})
		{
			DrawGroundLine(Point.Position - Arm * MarkRadiusCm, Point.Position + Arm * MarkRadiusCm, GetPointColor(), Width,
			               Stage, Terrain);
		}
	}
}

void FWorldBuilderMissionEditor::DrawSnap(const FVector2D& Ground, AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderMissionEditorPrivate;
	const bool bCanSnap = M_Click != EWorldBuilderEnemyClick::Select || bM_IsDragging;
	const FVector2D Place = bM_IsDragging ? Ground + M_DragOffset : Ground;
	const FWorldBuilderPoint* const Point =
		bCanSnap ? M_Document->Mission.FindPoint(FindPointNear(Place, PointSnapCm)) : nullptr;
	if (Point)
	{
		Stage.AddGroundRing(Point->Position, static_cast<float>(PointSnapCm), GetPointColor(), LineWidthCm * SelectedWidthFactor);
	}
}

void FWorldBuilderMissionEditor::DrawObjective(AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderMissionEditorPrivate;
	const FWorldBuilderObjective* const Objective = GetObjective();
	if (not Objective)
	{
		return;
	}
	constexpr float TargetWidthCm = 45.f;
	constexpr float TargetRingFactor = 1.3f;
	if (const FWorldBuilderPoint* const Region = M_Document->Mission.FindRegion(Objective->PointKey))
	{
		Stage.AddRegion(*Region, TargetColor, TargetWidthCm);
	}
	const FLinearColor& Color = Objective->Kind == EWorldBuilderObjectiveKind::Protect ? ProtectColor : TargetColor;
	for (const int32 Key : Objective->Targets)
	{
		if (const FWorldBuilderGroup* Group = M_Document->Mission.FindGroup(Key))
		{
			Stage.AddGroundRing(Group->Position, GroupRadiusCm * TargetRingFactor, Color, TargetWidthCm);
			continue;
		}
		if (M_Document->FindObject(Key))
		{
			Stage.AddObjectFrame(Key, Color, TargetWidthCm);
		}
	}
}

#undef LOCTEXT_NAMESPACE
