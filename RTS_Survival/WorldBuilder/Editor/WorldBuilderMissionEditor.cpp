// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMissionEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderHistory.h"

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
	const FLinearColor TargetColor(1.f, 0.75f, 0.05f);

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
}

const FLinearColor& FWorldBuilderMissionEditor::GetColor(const EWorldBuilderGroupType Type)
{
	static const FLinearColor Guard(0.75f, 0.1f, 0.6f);
	static const FLinearColor Patrol(0.05f, 0.35f, 1.f);
	static const FLinearColor AttackWave(0.9f, 0.08f, 0.03f);
	static const FLinearColor AirDrop(0.02f, 0.75f, 0.6f);
	switch (Type)
	{
	case EWorldBuilderGroupType::Guard: return Guard;
	case EWorldBuilderGroupType::Patrol: return Patrol;
	case EWorldBuilderGroupType::AttackWave: return AttackWave;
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

FVector2D FWorldBuilderMissionEditor::ClampToMap(const FVector2D& Position) const
{
	const double Half = M_Document->Header.GetHalfExtentCm() - WorldBuilderMissionLimits::EdgeMarginCm;
	return FVector2D(FMath::Clamp(Position.X, -Half, Half), FMath::Clamp(Position.Y, -Half, Half));
}

int32 FWorldBuilderMissionEditor::FindGroupNear(const FVector2D& Ground) const
{
	int32 Nearest = INDEX_NONE;
	double NearestDistance = WorldBuilderMissionEditorPrivate::GroupPickRadiusCm;
	for (const FWorldBuilderGroup& Group : M_Document->Mission.Groups)
	{
		const double Distance = FVector2D::Distance(Group.Position, Ground);
		if (Distance < NearestDistance)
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

FWorldBuilderStop FWorldBuilderMissionEditor::SnapToPoint(const FVector2D& Ground) const
{
	const FWorldBuilderPoint* const Point =
		M_Document->Mission.FindPoint(FindPointNear(Ground, WorldBuilderMissionEditorPrivate::PointSnapCm));
	return Point ? FWorldBuilderStop{Point->Position, Point->Key} : FWorldBuilderStop{ClampToMap(Ground)};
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
	const bool bIsFull = M_Document->Mission.Points.Num() >= WorldBuilderMissionLimits::MaxPoints;
	SelectPoint(FindPointNear(Ground, WorldBuilderMissionEditorPrivate::PointPickRadiusCm));
	if (M_SelectedPointKey == INDEX_NONE && not bIsFull)
	{
		const FText FirstName = LOCTEXT("PointName", "Point 1");
		const FWorldBuilderPoint Point{M_Document->TakeKey(), M_Document->Mission.MakePointName(FirstName.ToString()),
			ClampToMap(Ground)};
		Edit(LOCTEXT("PlacePoint", "Place point"), [&Point](FWorldBuilderMission& Mission) { Mission.Points.Add(Point); });
		SelectPoint(Point.Key);
	}
	const FWorldBuilderPoint* const Held = GetSelectedPoint();
	bM_IsDragging = Held != nullptr;
	M_DragOffset = Held ? Held->Position - Ground : FVector2D::ZeroVector;
}

void FWorldBuilderMissionEditor::HoldPoint(const FVector2D& Ground)
{
	bM_HasMoved |= FVector2D::Distance(Ground, M_PressGround) > WorldBuilderMissionEditorPrivate::DragStartCm;
	if (not bM_IsDragging || not bM_HasMoved)
	{
		return;
	}
	const int32 Key = M_SelectedPointKey;
	const FVector2D Position = ClampToMap(Ground + M_DragOffset);
	constexpr bool bIsFinal = false;
	Edit(LOCTEXT("MovePoint", "Move point"), [Key, &Position](FWorldBuilderMission& Mission)
	{
		if (FWorldBuilderPoint* const Point = Mission.FindPoint(Key))
		{
			Point->Position = Position;
		}
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::ReleasePoint()
{
	bM_IsDragging = false;
	FinishEdit();
}

void FWorldBuilderMissionEditor::PressObjective(const FVector2D& Ground, const FWorldBuilderObject* ObjectUnderCursor)
{
	if (not M_Document->Mission.Objectives.IsValidIndex(M_SelectedObjective))
	{
		return;
	}
	const FWorldBuilderCatalogEntry* const Entry = ObjectUnderCursor && M_Catalog.IsValid()
		                                               ? M_Catalog->FindEntry(ObjectUnderCursor->CatalogId)
		                                               : nullptr;
	int32 Key = Entry && Entry->GetIsEnemyBuilding() ? ObjectUnderCursor->Key : INDEX_NONE;
	if (Key == INDEX_NONE)
	{
		const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(FindGroupNear(Ground));
		Key = Group && Group->GetCanBeTarget() ? Group->Key : INDEX_NONE;
	}
	if (Key == INDEX_NONE)
	{
		return;
	}
	Edit(LOCTEXT("Target", "Objective target"), [this, Key](FWorldBuilderMission& Mission)
	{
		TArray<int32>& Targets = Mission.Objectives[M_SelectedObjective].Targets;
		const bool bWasTarget = Targets.Remove(Key) > 0;
		if (not bWasTarget && Targets.Num() < WorldBuilderMissionLimits::MaxTargets)
		{
			Targets.Add(Key);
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

void FWorldBuilderMissionEditor::PlaceGroup(const FWorldBuilderStop& Place, const EWorldBuilderGroupType Type,
                                            const bool bWithRoute)
{
	using namespace WorldBuilderMissionEditorPrivate;
	if (M_Document->Mission.Groups.Num() >= WorldBuilderMissionLimits::MaxGroups || not M_Catalog.IsValid()
		|| M_Catalog->Units.IsEmpty())
	{
		return;
	}
	FWorldBuilderGroup Group;
	Group.Type = Type;
	Group.Position = Place.Position;
	Group.PointKey = Place.PointKey;
	// New forces look at the player's base, and their route starts that way.
	const TArray<FWorldBuilderStart>& Starts = M_Document->Header.Starts;
	const FVector2D Goal = Starts.IsEmpty() ? FVector2D::ZeroVector : Starts[0].Position;
	const FVector2D Direction = (Goal - Group.Position).GetSafeNormal();
	Group.Yaw = WrapYaw(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X))));
	Group.Units.Add({M_Catalog->Units[0].Id, 1});
	if (Group.Type == EWorldBuilderGroupType::Patrol)
	{
		Group.Route = {Place};
	}
	if (Group.Type == EWorldBuilderGroupType::Patrol && bWithRoute)
	{
		Group.Route.Add({ClampToMap(Group.Position + Direction * FirstPointDistanceCm)});
	}
	Group.Key = M_Document->TakeKey();
	Edit(LOCTEXT("Place", "Place enemy"), [&Group](FWorldBuilderMission& Mission) { Mission.Groups.Add(Group); });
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
	if (Placed && Placed->GetHasRoute() && M_Document->Mission.Groups.Num() > CountBefore)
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
	EditSelectedGroup(LOCTEXT("DeletePoint", "Delete stop"), [Stop](FWorldBuilderGroup& Group)
	{
		if (Group.Route.IsValidIndex(Stop))
		{
			Group.Route.RemoveAt(Stop);
		}
	});
	M_SelectedStop = INDEX_NONE;
}

void FWorldBuilderMissionEditor::MoveStopUp(const int32 Stop)
{
	EditSelectedGroup(LOCTEXT("MoveStop", "Change route order"), [Stop](FWorldBuilderGroup& Group)
	{
		if (Stop > 0 && Group.Route.IsValidIndex(Stop))
		{
			Group.Route.Swap(Stop, Stop - 1);
		}
	});
	M_SelectedStop = INDEX_NONE;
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
	const int32 Key = M_SelectedPointKey;
	Edit(LOCTEXT("RenamePoint", "Rename point"), [Key, &Name](FWorldBuilderMission& Mission)
	{
		if (FWorldBuilderPoint* const Point = Mission.FindPoint(Key))
		{
			Point->Name = Name;
		}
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
		FWorldBuilderObjective& Objective = Mission.Objectives.AddDefaulted_GetRef();
		Objective.Title = FText::Format(LOCTEXT("ObjectiveTitle", "Destroy target {0}"), Count + 1).ToString();
	});
	M_SelectedObjective = Count;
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
	});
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
	}
	M_PendingLabel = Label;
	Change(M_Document->Mission);
	M_Document->Mission.FollowPoints();
	if (bIsFinal)
	{
		FinishEdit();
	}
}

void FWorldBuilderMissionEditor::EditSelectedGroup(const FText& Label, const TFunctionRef<void(FWorldBuilderGroup&)> Change,
                                                   const bool bIsFinal)
{
	const int32 Key = M_SelectedKey;
	Edit(Label, [Key, &Change](FWorldBuilderMission& Mission)
	{
		if (FWorldBuilderGroup* const Group = Mission.FindGroup(Key))
		{
			Change(*Group);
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
}

void FWorldBuilderMissionEditor::CheckSelection()
{
	const FWorldBuilderGroup* const Group = GetSelectedGroup();
	if (not GetSelectedPoint())
	{
		SelectPoint(INDEX_NONE);
	}
	if (not Group)
	{
		SelectGroup(INDEX_NONE);
	}
	// Undo can put another stop at the same number.
	M_SelectedStop = INDEX_NONE;
	M_SelectedObjective = FMath::Min(M_SelectedObjective, M_Document->Mission.Objectives.Num() - 1);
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

void FWorldBuilderMissionEditor::DrawObjectiveTargets(AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderMissionEditorPrivate;
	if (not M_Document->Mission.Objectives.IsValidIndex(M_SelectedObjective))
	{
		return;
	}
	constexpr float TargetWidthCm = 45.f;
	constexpr float TargetRingFactor = 1.3f;
	for (const int32 Key : M_Document->Mission.Objectives[M_SelectedObjective].Targets)
	{
		if (const FWorldBuilderGroup* Group = M_Document->Mission.FindGroup(Key))
		{
			Stage.AddGroundRing(Group->Position, GroupRadiusCm * TargetRingFactor, TargetColor, TargetWidthCm);
			continue;
		}
		if (M_Document->FindObject(Key))
		{
			Stage.AddObjectFrame(Key, TargetColor, TargetWidthCm);
		}
	}
}

#undef LOCTEXT_NAMESPACE
