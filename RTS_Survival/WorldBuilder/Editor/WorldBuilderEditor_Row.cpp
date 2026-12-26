// Copyright (C) Bas Blokzijl - All rights reserved.

// Placing objects one after another along the line that the player draws.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderEditorRowPrivate
{
	constexpr float SmallestRandomScale = 0.8f;
	constexpr float LargestRandomScale = 1.25f;
	constexpr float FullCircle = 360.f;
	// A row goes on from the end of a wall when it starts this close to it, as a share of the wall's length.
	constexpr double SnapShare = 0.35;
	constexpr double MostSnapCm = 400.0;
	constexpr double SameEndCm = 30.0;
}

void UWorldBuilderEditor::BeginRow(const FWorldBuilderCatalogEntry& Entry, const FWorldBuilderPointer& Pointer)
{
	if (GetCounts().GetRoomFor(Entry.Id) == 0)
	{
		OnMapFull.Broadcast();
		return;
	}
	const float Scale = Entry.bCanScale ? M_Settings.PlaceScale : 1.f;
	M_StrokeSettings = M_Settings;
	M_RowKind = WorldBuilderRows::Describe(Entry, M_Stage->GetObjectBounds(Entry.Id), Scale, M_Settings.PlaceYaw);
	// Who asks for things that all differ does not want them in one line, unless they are a wall.
	const bool bIsVaried = M_Settings.bRandomYaw || (M_Settings.bRandomScale && Entry.bCanScale);
	M_RowKind.bIsJoined &= Entry.Category == EWorldBuilderCategory::Walls || not bIsVaried;
	M_RowPath = {ClampToMap(FVector2D(Pointer.Ground))};
	M_RowStart = M_RowKind.bIsJoined ? FindRowStart(Entry) : TOptional<FVector2D>();
	M_RowGridCm = GetSnapSize(Pointer);
	M_RowOffset = FVector2D::ZeroVector;
	if (M_RowGridCm > 0.0 && not M_RowStart.IsSet())
	{
		// The row starts on the grid; the mouse keeps its distance to it, or a click alone would already draw a line.
		const FVector2D Click = M_RowPath[0];
		M_RowPath[0] = GetPlacePosition(Pointer);
		M_RowOffset = M_RowPath[0] - Click;
	}
	M_RowKeys.Reset();
	M_RowSeed = FMath::Rand();
	bM_IsRowCut = false;
	bM_IsShapingStart = false;
	M_Stroke = EStroke::Row;
	ShowRow();
}

TOptional<FVector2D> UWorldBuilderEditor::FindRowStart(const FWorldBuilderCatalogEntry& Entry) const
{
	using namespace WorldBuilderEditorRowPrivate;
	const FVector2D& Click = M_RowPath[0];
	TArray<FVector2D> Ends;
	for (const FWorldBuilderObject& Object : M_Document->Objects)
	{
		if (Object.CatalogId == Entry.Id)
		{
			const FWorldBuilderRowKind Kind = WorldBuilderRows::Describe(
				Entry, M_Stage->GetObjectBounds(Entry.Id).TransformBy(FScaleMatrix(Object.Stretch)), Object.Scale, Object.Yaw);
			const float Lean = WorldBuilderRows::GetLean(Kind, Object.Pitch, Object.Roll);
			Ends.Append(WorldBuilderRows::GetEnds(Kind, Object.Position, Object.Yaw, Lean));
		}
	}
	double Nearest = FMath::Min(WorldBuilderRows::GetLengthCm(M_RowKind) * SnapShare, MostSnapCm);
	TOptional<FVector2D> Found;
	for (int32 Index = 0; Index < Ends.Num(); ++Index)
	{
		const double Distance = FVector2D::Distance(Ends[Index], Click);
		if (Distance >= Nearest)
		{
			continue;
		}
		int32 Same = 0;
		for (const FVector2D& Other : Ends)
		{
			Same += FVector2D::Distance(Ends[Index], Other) < SameEndCm ? 1 : 0;
		}
		// Where two of them meet, the row already goes on.
		if (Same == 1)
		{
			Nearest = Distance;
			Found = Ends[Index];
		}
	}
	return Found;
}

void UWorldBuilderEditor::HoldRow(const FWorldBuilderPointer& Pointer)
{
	const FVector2D Point = ClampToMap(ClampToMap(FVector2D(Pointer.Ground)) + M_RowOffset);
	const TArray<FVector2D> Before = M_RowPath;
	if (Pointer.bShift)
	{
		// A straight line from where the row began.
		M_RowPath.SetNum(1);
	}
	WorldBuilderRows::Extend(M_RowPath, Point, M_RowKind);
	if (M_RowPath != Before)
	{
		ShowRow();
	}
}

TArray<FWorldBuilderRowPiece> UWorldBuilderEditor::LayRow(const int32 Room)
{
	const TOptional<FVector2D> Start = M_RowPath.Num() > 1 ? M_RowStart : TOptional<FVector2D>();
	const auto LayAlong = [&](const TArray<FVector2D>& Path)
	{
		// One more than there is room for tells whether the row would go on.
		return WorldBuilderRows::Lay(Path, M_RowKind, Start, Room + 1, [this](const FVector2D& Place)
		{
			return static_cast<double>(M_Terrain->GetGroundZ(FVector(Place, 0.0)));
		});
	};
	TArray<FWorldBuilderRowPiece> Pieces = LayAlong(M_RowPath);
	const FVector2D Step = Pieces.IsEmpty() ? FVector2D::ZeroVector : ClampToMap(Pieces[0].Position) - Pieces[0].Position;
	if (not Step.IsZero() && not Start.IsSet())
	{
		// The first one alone would be pushed into the second one.
		TArray<FVector2D> Path = M_RowPath;
		for (FVector2D& Point : Path)
		{
			Point += Step;
		}
		Pieces = LayAlong(Path);
	}
	bM_IsRowCut = Pieces.Num() > Room;
	Pieces.SetNum(FMath::Min(Pieces.Num(), Room));
	const int32 Outside = Pieces.IndexOfByPredicate([this](const FWorldBuilderRowPiece& Piece)
	{
		constexpr double CloseCm = 1.0;
		return not ClampToMap(Piece.Position).Equals(Piece.Position, CloseCm);
	});
	if (Outside != INDEX_NONE)
	{
		// Pushed back into the map, the others would no longer meet.
		Pieces.SetNum(FMath::Max(Outside, 1));
	}
	return Pieces;
}

void UWorldBuilderEditor::ShowRow()
{
	using namespace WorldBuilderEditorRowPrivate;
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(M_StrokeSettings.PlaceId);
	if (not Entry)
	{
		return;
	}
	// Every object needs room for its copies on the other sides; the maps have the object itself as the first one.
	const int32 Copies = GetIsMirrorOn() && M_MirrorOptions.bObjects ? WorldBuilderMirror::GetMaps(M_MirrorOptions).Num() : 1;
	const int32 Free = GetCounts().GetRoomFor(Entry->Id) + M_RowKeys.Num();
	const int32 Room = FMath::Max(Free / Copies, 1);
	const bool bIsLine = M_RowPath.Num() > 1;
	const TArray<FWorldBuilderRowPiece> Pieces = LayRow(Room);
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		FWorldBuilderObject Object = MakeObject(*Entry, Pieces[Index].Position);
		// The same choice every frame, so nothing flickers while the row gets longer.
		const FRandomStream Random(M_RowSeed + Index);
		const float RandomYaw = Random.FRandRange(0.f, FullCircle);
		const float RandomScale = Random.FRandRange(SmallestRandomScale, LargestRandomScale);
		const bool bIsJoined = M_RowKind.bIsJoined && bIsLine;
		Object.Yaw = M_StrokeSettings.bRandomYaw && not bIsJoined ? RandomYaw : Pieces[Index].Yaw;
		Object.Pitch = Pieces[Index].Pitch;
		Object.Roll = Pieces[Index].Roll;
		Object.LiftCm = Pieces[Index].LiftCm;
		Object.Scale = Entry->bCanScale ? M_StrokeSettings.PlaceScale : 1.f;
		Object.Scale *= Entry->bCanScale && M_StrokeSettings.bRandomScale && not bIsJoined ? RandomScale : 1.f;
		Object.LimitSize();
		if (not bIsLine && M_RowGridCm > 0.0)
		{
			Object.Position = ClampToMap(SnapObject(Object, M_RowGridCm));
		}
		const bool bIsNew = not M_RowKeys.IsValidIndex(Index);
		if (bIsNew)
		{
			M_RowKeys.Add(M_Document->AddObject(Object));
			M_ObjectsBefore.Add(M_RowKeys[Index], TOptional<FWorldBuilderObject>());
		}
		FWorldBuilderObject* const Shown = M_Document->FindObject(M_RowKeys[Index]);
		Object.Key = M_RowKeys[Index];
		if (not bIsNew && *Shown == Object)
		{
			continue;
		}
		*Shown = Object;
		M_Stage->SyncObject(Object.Key, Shown);
	}
	while (M_RowKeys.Num() > Pieces.Num())
	{
		const int32 Key = M_RowKeys.Pop();
		M_Document->RemoveObject(Key);
		M_ObjectsBefore.Remove(Key);
		M_Stage->SyncObject(Key, nullptr);
	}
}

void UWorldBuilderEditor::EndRow()
{
	M_RowKeys.Reset();
	M_RowPath.Reset();
	EndObjectStroke();
	if (bM_IsRowCut)
	{
		OnMapFull.Broadcast();
	}
}
