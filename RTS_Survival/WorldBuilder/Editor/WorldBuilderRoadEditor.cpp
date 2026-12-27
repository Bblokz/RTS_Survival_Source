// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderRoadEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderHistory.h"

#define LOCTEXT_NAMESPACE "WorldBuilderRoadEditor"

namespace WorldBuilderRoadEditorPrivate
{
	constexpr double PointPickRadiusCm = 350.0;
	constexpr double DragStartCm = 60.0;
	// Closer together the smooth line would make knots.
	constexpr double MinPointDistanceCm = 150.0;
	constexpr float MarkRadiusCm = 170.f;
	constexpr float LineWidthCm = 30.f;
	constexpr float SelectedWidthFactor = 2.f;
	const FLinearColor PointColor(0.15f, 0.8f, 1.f);
	const FLinearColor SelectedColor(1.f, 0.72f, 0.1f);

	/** Leaves out points that lie on the one before. */
	void DropCrowdedPoints(TArray<FVector2D>& Points)
	{
		for (int32 Index = Points.Num() - 1; Index > 0; --Index)
		{
			if (Points.Num() > 2 && FVector2D::Distance(Points[Index], Points[Index - 1]) < MinPointDistanceCm)
			{
				Points.RemoveAt(Index);
			}
		}
	}

	/** @return Which point is left of those that became one. */
	int32 FindNearest(const TArray<FVector2D>& Points, const FVector2D& Place)
	{
		int32 Nearest = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Nearest = FVector2D::DistSquared(Points[Index], Place) < FVector2D::DistSquared(Points[Nearest], Place) ? Index : Nearest;
		}
		return Nearest;
	}

	/** @return Whether a road ends where it begins, without a way in between: nobody could see it or click on it. */
	bool GetHasNoLength(const TArray<FVector2D>& Points)
	{
		return Points.Num() < 2 || (Points.Num() == 2 && FVector2D::Distance(Points[0], Points[1]) < MinPointDistanceCm);
	}
}

void FWorldBuilderRoadEditor::Begin(FWorldBuilderDocument& Document, TFunction<void(FWorldBuilderEdit&&)> AddEdit,
                                    TFunction<void()> ShowRoads)
{
	*this = FWorldBuilderRoadEditor();
	M_Document = &Document;
	M_AddEdit = MoveTemp(AddEdit);
	M_ShowRoads = MoveTemp(ShowRoads);
}

FVector2D FWorldBuilderRoadEditor::ClampToMap(const FVector2D& Position) const
{
	const double Half = M_Document->Header.GetHalfExtentCm();
	return FVector2D(FMath::Clamp(Position.X, -Half, Half), FMath::Clamp(Position.Y, -Half, Half));
}

// ------------------------------------------------------------------------------------------------------- Selection

const FWorldBuilderRoad* FWorldBuilderRoadEditor::GetSelectedRoad() const
{
	return M_Document ? WorldBuilderRoads::Find(M_Document->Roads, M_SelectedKey) : nullptr;
}

FWorldBuilderRoad* FWorldBuilderRoadEditor::FindSelectedRoad()
{
	return const_cast<FWorldBuilderRoad*>(GetSelectedRoad());
}

bool FWorldBuilderRoadEditor::GetIsLaying() const
{
	if (M_FirstPoint.IsSet())
	{
		return true;
	}
	const FWorldBuilderRoad* const Road = GetSelectedRoad();
	return Road && not bM_IsFull && (M_SelectedPoint == 0 || M_SelectedPoint == Road->Points.Num() - 1);
}

void FWorldBuilderRoadEditor::SelectRoad(const int32 Key)
{
	FinishEdit();
	M_FirstPoint.Reset();
	M_SelectedPoint = INDEX_NONE;
	M_SelectedKey = Key;
	if (const FWorldBuilderRoad* const Road = GetSelectedRoad())
	{
		M_Kind = Road->Kind;
		M_WidthCm = Road->WidthCm;
	}
	NoteLastPoint();
}

void FWorldBuilderRoadEditor::Cancel()
{
	bM_IsFull = false;
	SelectRoad(INDEX_NONE);
}

void FWorldBuilderRoadEditor::CheckSelection()
{
	const FWorldBuilderRoad* const Selected = GetSelectedRoad();
	bM_IsFull = bM_IsFull && (Selected ? Selected->Points.Num() >= WorldBuilderRoadLimits::MaxPoints
		: M_Document->Roads.Num() >= WorldBuilderRoadLimits::MaxRoads);
	if (M_SelectedKey == INDEX_NONE)
	{
		// The first click of a new road stays.
		return;
	}
	const FWorldBuilderRoad* const Road = GetSelectedRoad();
	if (not Road)
	{
		SelectRoad(INDEX_NONE);
		return;
	}
	M_Kind = Road->Kind;
	M_WidthCm = Road->WidthCm;
	const int32 Last = Road->Points.Num() - 1;
	if (Last != M_LastPoint)
	{
		// The numbers of the points between the ends may now belong to others.
		const bool bWasLast = M_SelectedPoint == M_LastPoint && M_SelectedPoint != INDEX_NONE;
		M_SelectedPoint = bWasLast ? Last : M_SelectedPoint == 0 ? 0 : INDEX_NONE;
	}
	M_LastPoint = Last;
}

void FWorldBuilderRoadEditor::NoteLastPoint()
{
	const FWorldBuilderRoad* const Road = GetSelectedRoad();
	M_LastPoint = Road ? Road->Points.Num() - 1 : INDEX_NONE;
}

int32 FWorldBuilderRoadEditor::FindRoadNear(const FVector2D& Ground, FVector2D& OutPosition) const
{
	int32 Found = INDEX_NONE;
	double Nearest = TNumericLimits<double>::Max();
	for (const FWorldBuilderRoad& Road : M_Document->Roads)
	{
		if (Road.Key == M_SelectedKey)
		{
			continue;
		}
		FVector2D Position = FVector2D::ZeroVector;
		int32 PointBefore = INDEX_NONE;
		const double Distance = FWorldBuilderRoadCurve(Road.Points).FindNearest(Ground, Position, PointBefore);
		if (Distance <= Road.WidthCm * 0.5 && Distance < Nearest)
		{
			Nearest = Distance;
			Found = Road.Key;
			OutPosition = Position;
		}
	}
	return Found;
}

FVector2D FWorldBuilderRoadEditor::SnapToRoad(const FVector2D& Ground) const
{
	FVector2D Position = Ground;
	FindRoadNear(Ground, Position);
	return ClampToMap(Position);
}

// ----------------------------------------------------------------------------------------------------------- Mouse

void FWorldBuilderRoadEditor::Press(const FVector2D& Ground, const bool bStartsNew)
{
	FinishEdit();
	bM_IsFull = false;
	bM_HasMoved = false;
	bM_IsDragging = false;
	M_PressGround = Ground;
	if (bStartsNew)
	{
		// Without a selected road every road counts for the snap.
		Cancel();
		StartRoad(SnapToRoad(Ground));
		return;
	}
	if (not TrySelectPoint(Ground) && not TryInsertPoint(Ground))
	{
		FVector2D Position = FVector2D::ZeroVector;
		const int32 Other = FindRoadNear(Ground, Position);
		if (GetIsLaying())
		{
			Extend(SnapToRoad(Ground));
		}
		else if (Other != INDEX_NONE)
		{
			SelectRoad(Other);
		}
		else
		{
			StartRoad(ClampToMap(Ground));
		}
	}
	const FWorldBuilderRoad* const Road = GetSelectedRoad();
	bM_IsDragging = not bM_IsFull && Road && Road->Points.IsValidIndex(M_SelectedPoint);
	M_DragOffset = bM_IsDragging ? Road->Points[M_SelectedPoint] - Ground : FVector2D::ZeroVector;
}

bool FWorldBuilderRoadEditor::TrySelectPoint(const FVector2D& Ground)
{
	const FWorldBuilderRoad* const Road = GetSelectedRoad();
	if (not Road)
	{
		return false;
	}
	double Nearest = FMath::Max<double>(WorldBuilderRoadEditorPrivate::PointPickRadiusCm, Road->WidthCm * 0.5);
	int32 Found = INDEX_NONE;
	for (int32 Index = 0; Index < Road->Points.Num(); ++Index)
	{
		const double Distance = FVector2D::Distance(Road->Points[Index], Ground);
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Found = Index;
		}
	}
	if (Found == INDEX_NONE)
	{
		return false;
	}
	M_SelectedPoint = Found;
	return true;
}

bool FWorldBuilderRoadEditor::TryInsertPoint(const FVector2D& Ground)
{
	FWorldBuilderRoad* const Road = FindSelectedRoad();
	if (not Road)
	{
		return false;
	}
	FVector2D Position = FVector2D::ZeroVector;
	int32 PointBefore = INDEX_NONE;
	const double Distance = FWorldBuilderRoadCurve(Road->Points).FindNearest(Ground, Position, PointBefore);
	if (Distance > Road->WidthCm * 0.5)
	{
		return false;
	}
	if (Road->Points.Num() >= WorldBuilderRoadLimits::MaxPoints)
	{
		bM_IsFull = true;
		return true;
	}
	// The release of the mouse ends this step, so a drag right after the click belongs to it.
	constexpr bool bIsFinal = false;
	Edit(LOCTEXT("InsertPoint", "Add road point"), [&]
	{
		// The curve can bow out over the edge of the map.
		Road->Points.Insert(ClampToMap(Position), PointBefore + 1);
	}, bIsFinal);
	M_SelectedPoint = PointBefore + 1;
	return true;
}

void FWorldBuilderRoadEditor::StartRoad(const FVector2D& Ground)
{
	M_SelectedKey = INDEX_NONE;
	M_SelectedPoint = INDEX_NONE;
	if (M_Document->Roads.Num() >= WorldBuilderRoadLimits::MaxRoads)
	{
		bM_IsFull = true;
		return;
	}
	M_FirstPoint = Ground;
}

void FWorldBuilderRoadEditor::Extend(const FVector2D& Ground)
{
	using namespace WorldBuilderRoadEditorPrivate;
	constexpr bool bIsFinal = false;
	if (M_FirstPoint.IsSet())
	{
		if (FVector2D::Distance(M_FirstPoint.GetValue(), Ground) < MinPointDistanceCm)
		{
			return;
		}
		if (M_Document->Roads.Num() >= WorldBuilderRoadLimits::MaxRoads)
		{
			// Undo can have brought one back since the first click.
			bM_IsFull = true;
			return;
		}
		FWorldBuilderRoad Road;
		Road.Key = M_Document->TakeKey();
		Road.Kind = M_Kind;
		Road.WidthCm = M_WidthCm;
		Road.Points = {M_FirstPoint.GetValue(), Ground};
		M_FirstPoint.Reset();
		M_SelectedKey = Road.Key;
		M_SelectedPoint = 1;
		Edit(LOCTEXT("AddRoad", "Add road"), [&] { M_Document->Roads.Add(Road); }, bIsFinal);
		return;
	}
	FWorldBuilderRoad* const Road = FindSelectedRoad();
	if (not Road)
	{
		return;
	}
	if (Road->Points.Num() >= WorldBuilderRoadLimits::MaxPoints)
	{
		bM_IsFull = true;
		return;
	}
	const int32 Place = M_SelectedPoint == 0 ? 0 : Road->Points.Num();
	Edit(LOCTEXT("ExtendRoad", "Extend road"), [&] { Road->Points.Insert(Ground, Place); }, bIsFinal);
	M_SelectedPoint = Place;
}

void FWorldBuilderRoadEditor::Hold(const FVector2D& Ground)
{
	bM_HasMoved |= FVector2D::Distance(Ground, M_PressGround) > WorldBuilderRoadEditorPrivate::DragStartCm;
	FWorldBuilderRoad* const Road = FindSelectedRoad();
	if (not bM_IsDragging || not bM_HasMoved || not Road || not Road->Points.IsValidIndex(M_SelectedPoint))
	{
		return;
	}
	const bool bIsEnd = M_SelectedPoint == 0 || M_SelectedPoint == Road->Points.Num() - 1;
	const FVector2D Wanted = Ground + M_DragOffset;
	const FVector2D Position = bIsEnd ? SnapToRoad(Wanted) : ClampToMap(Wanted);
	constexpr bool bIsFinal = false;
	Edit(LOCTEXT("MovePoint", "Move road point"), [&] { Road->Points[M_SelectedPoint] = Position; }, bIsFinal);
}

void FWorldBuilderRoadEditor::Release()
{
	bM_IsDragging = false;
	FinishEdit();
}

void FWorldBuilderRoadEditor::TidyPending()
{
	using namespace WorldBuilderRoadEditorPrivate;
	FWorldBuilderRoad* const Road = FindSelectedRoad();
	if (not Road)
	{
		return;
	}
	const bool bHasPoint = Road->Points.IsValidIndex(M_SelectedPoint);
	const FVector2D Held = bHasPoint ? Road->Points[M_SelectedPoint] : FVector2D::ZeroVector;
	const int32 CountBefore = Road->Points.Num();
	DropCrowdedPoints(Road->Points);
	if (Road->Points.Num() != CountBefore)
	{
		M_SelectedPoint = bHasPoint ? FindNearest(Road->Points, Held) : INDEX_NONE;
		NoteLastPoint();
		M_ShowRoads();
	}
	if (GetHasNoLength(Road->Points))
	{
		M_Document->Roads = M_PendingBefore.GetValue();
		CheckSelection();
		M_ShowRoads();
	}
}

// --------------------------------------------------------------------------------------------------------- Actions

void FWorldBuilderRoadEditor::Edit(const FText& Label, const TFunctionRef<void()> Change, const bool bIsFinal)
{
	if (not M_PendingBefore.IsSet())
	{
		M_PendingBefore = M_Document->Roads;
		M_PendingLabel = Label;
	}
	Change();
	NoteLastPoint();
	bM_IsFull = false;
	M_ShowRoads();
	if (bIsFinal)
	{
		FinishEdit();
	}
}

void FWorldBuilderRoadEditor::FinishEdit()
{
	if (M_PendingBefore.IsSet())
	{
		TidyPending();
	}
	// A new road that is taken back loses the selection, and that finishes the edit too.
	if (not M_PendingBefore.IsSet())
	{
		return;
	}
	FWorldBuilderEdit Finished;
	Finished.Label = M_PendingLabel;
	if (M_PendingBefore.GetValue() != M_Document->Roads)
	{
		Finished.RoadsBefore = MoveTemp(M_PendingBefore);
		Finished.RoadsAfter = M_Document->Roads;
	}
	M_PendingBefore.Reset();
	M_AddEdit(MoveTemp(Finished));
}

void FWorldBuilderRoadEditor::DeleteSelected()
{
	FinishEdit();
	FWorldBuilderRoad* const Road = FindSelectedRoad();
	constexpr int32 LeastPoints = 2;
	if (not Road || not Road->Points.IsValidIndex(M_SelectedPoint) || Road->Points.Num() <= LeastPoints)
	{
		DeleteRoad();
		return;
	}
	constexpr bool bIsFinal = true;
	const int32 Removed = M_SelectedPoint;
	TArray<FVector2D> Left = Road->Points;
	Left.RemoveAt(Removed);
	if (WorldBuilderRoadEditorPrivate::GetHasNoLength(Left))
	{
		// The two ends of a ring lie on each other.
		DeleteRoad();
		return;
	}
	M_SelectedPoint = FMath::Max(Removed - 1, 0);
	Edit(LOCTEXT("DeletePoint", "Delete road point"), [&] { Road->Points.RemoveAt(Removed); }, bIsFinal);
}

void FWorldBuilderRoadEditor::DeleteRoad()
{
	FinishEdit();
	M_FirstPoint.Reset();
	const int32 Removed = M_SelectedKey;
	if (not GetSelectedRoad())
	{
		return;
	}
	M_SelectedKey = INDEX_NONE;
	M_SelectedPoint = INDEX_NONE;
	constexpr bool bIsFinal = true;
	Edit(LOCTEXT("DeleteRoad", "Delete road"), [&]
	{
		M_Document->Roads.RemoveAll([Removed](const FWorldBuilderRoad& Road) { return Road.Key == Removed; });
	}, bIsFinal);
}

void FWorldBuilderRoadEditor::SetKind(const EWorldBuilderRoadKind Kind)
{
	FinishEdit();
	M_Kind = Kind;
	M_WidthCm = WorldBuilderRoads::GetDefaultWidthCm(Kind);
	FWorldBuilderRoad* const Road = FindSelectedRoad();
	if (not Road)
	{
		return;
	}
	constexpr bool bIsFinal = true;
	Edit(LOCTEXT("RoadKind", "Kind of road"), [&]
	{
		Road->Kind = M_Kind;
		Road->WidthCm = M_WidthCm;
	}, bIsFinal);
}

void FWorldBuilderRoadEditor::SetWidth(const float WidthCm, const bool bIsFinal)
{
	M_WidthCm = FMath::Clamp(WidthCm, WorldBuilderRoadLimits::MinWidthCm, WorldBuilderRoadLimits::MaxWidthCm);
	if (FWorldBuilderRoad* const Road = FindSelectedRoad())
	{
		Edit(LOCTEXT("RoadWidth", "Width of road"), [&] { Road->WidthCm = M_WidthCm; }, bIsFinal);
	}
}

// ---------------------------------------------------------------------------------------------------------- Guides

void FWorldBuilderRoadEditor::Draw(const TOptional<FVector2D>& Cursor, AWorldBuilderObjectStage& Stage,
                                   const UWorldBuilderTerrain& Terrain) const
{
	using namespace WorldBuilderRoadEditorPrivate;
	const FWorldBuilderRoad* const Road = GetSelectedRoad();
	if (M_FirstPoint.IsSet())
	{
		Stage.AddGroundRing(M_FirstPoint.GetValue(), MarkRadiusCm, SelectedColor, LineWidthCm * SelectedWidthFactor);
	}
	for (int32 Index = 0; Road && Index < Road->Points.Num(); ++Index)
	{
		const bool bIsSelected = Index == M_SelectedPoint;
		Stage.AddGroundRing(Road->Points[Index], MarkRadiusCm, bIsSelected ? SelectedColor : PointColor,
		                    bIsSelected ? LineWidthCm * SelectedWidthFactor : LineWidthCm);
	}
	if (not Cursor.IsSet() || bM_IsDragging || not GetIsLaying())
	{
		return;
	}
	const FVector2D From = M_FirstPoint.IsSet() ? M_FirstPoint.GetValue() : Road->Points[M_SelectedPoint];
	Stage.AddGroundPath({From, SnapToRoad(Cursor.GetValue())}, SelectedColor, LineWidthCm);
}

#undef LOCTEXT_NAMESPACE
