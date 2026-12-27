// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFogEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "WorldBuilderCopyPlace.h"
#include "WorldBuilderHistory.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFogEditor"

namespace WorldBuilderFogEditorPrivate
{
	constexpr double DragStartCm = 60.0;
	// How far beside a side of the selected square still takes hold of it.
	constexpr double MinReachCm = 180.0;
	constexpr double MaxReachCm = 400.0;
	constexpr double ReachShare = 0.12;
	constexpr double DuplicateOffsetCm = 1000.0;
	constexpr float FullCircle = 360.f;

	constexpr float LineWidthCm = 24.f;
	constexpr float SelectedWidthCm = 60.f;
	constexpr float HandleRadiusCm = 140.f;
	// Squares that are not selected have dashed frames; that also draws faster on a map with many.
	constexpr double DashCm = 400.0;
	constexpr double GapCm = 600.0;
	const FLinearColor SquareColor(0.7f, 0.85f, 0.95f);
	const FLinearColor SelectedColor(1.f, 0.72f, 0.1f);

	double GetArea(const FWorldBuilderFog& Square)
	{
		return Square.SizeCm.X * Square.SizeCm.Y;
	}

	/** @return How much of a way stays on the map, from nothing (0) to all of it (1). */
	double GetShareOnMap(const FVector2D& From, const FVector2D& Way, const double HalfCm)
	{
		// What is left over after a turn is no way to the edge.
		constexpr double NoLengthCm = 0.01;
		double Share = 1.0;
		for (const TPair<double, double>& Axis : {TPair<double, double>(From.X, Way.X), TPair<double, double>(From.Y, Way.Y)})
		{
			const double Room = (Axis.Value > 0.0 ? HalfCm - Axis.Key : HalfCm + Axis.Key);
			const double Length = FMath::Abs(Axis.Value);
			Share = Length > Room + NoLengthCm ? FMath::Min(Share, FMath::Max(Room, 0.0) / Length) : Share;
		}
		return Share;
	}

	/**
	 * Keeps the middle of a square that is pulled on the map: the pull ends there, so the side across from it stays.
	 * Each side ends by itself: a corner still follows the mouse along the edge. The side that leaves the map less goes first,
	 * because on a turned square it can make room for the other one.
	 */
	void EndAtTheEdge(const FWorldBuilderFog& Start, const double HalfCm, FWorldBuilderFog& Pulled)
	{
		constexpr int32 Sides = 2;
		const FVector2D Way = (Pulled.Position - Start.Position).GetRotated(-Start.Yaw);
		const FVector2D Growth = Pulled.SizeCm - Start.SizeCm;
		const FVector2D SideWays[Sides] = {FVector2D(Way.X, 0.0).GetRotated(Start.Yaw), FVector2D(0.0, Way.Y).GetRotated(Start.Yaw)};
		const bool bIsSecondFirst = GetShareOnMap(Start.Position, SideWays[1], HalfCm) > GetShareOnMap(Start.Position, SideWays[0], HalfCm);
		Pulled.Position = Start.Position;
		for (int32 Turn = 0; Turn < Sides; ++Turn)
		{
			const int32 Side = bIsSecondFirst ? Sides - 1 - Turn : Turn;
			const double Share = GetShareOnMap(Pulled.Position, SideWays[Side], HalfCm);
			Pulled.SizeCm[Side] = Start.SizeCm[Side] + Growth[Side] * Share;
			Pulled.Position += SideWays[Side] * Share;
		}
	}

	TArray<FVector2D> GetFrame(const FWorldBuilderFog& Square)
	{
		TArray<FVector2D> Frame = WorldBuilderFogs::GetCorners(Square);
		Frame.Add(FVector2D(Frame[0]));
		return Frame;
	}

	void DrawDashed(const FWorldBuilderFog& Square, AWorldBuilderObjectStage& Stage)
	{
		const TArray<FVector2D> Frame = GetFrame(Square);
		for (int32 Side = 1; Side < Frame.Num(); ++Side)
		{
			const double Length = FVector2D::Distance(Frame[Side - 1], Frame[Side]);
			for (double Along = 0.0; Along < Length; Along += DashCm + GapCm)
			{
				const double End = FMath::Min(Along + DashCm, Length);
				Stage.AddGroundPath({FMath::Lerp(Frame[Side - 1], Frame[Side], Along / Length),
					FMath::Lerp(Frame[Side - 1], Frame[Side], End / Length)}, SquareColor, LineWidthCm);
			}
		}
	}
}

void FWorldBuilderFogEditor::Begin(FWorldBuilderDocument& Document, TFunction<void(FWorldBuilderEdit&&)> AddEdit,
                                   TFunction<void()> ShowFog)
{
	*this = FWorldBuilderFogEditor();
	M_Document = &Document;
	M_AddEdit = MoveTemp(AddEdit);
	M_ShowFog = MoveTemp(ShowFog);
}

FVector2D FWorldBuilderFogEditor::ClampToMap(const FVector2D& Position) const
{
	const double Half = M_Document->Header.GetHalfExtentCm();
	return FVector2D(FMath::Clamp(Position.X, -Half, Half), FMath::Clamp(Position.Y, -Half, Half));
}

double FWorldBuilderFogEditor::GetReach(const FWorldBuilderFog& Square)
{
	using namespace WorldBuilderFogEditorPrivate;
	return FMath::Clamp(Square.SizeCm.GetMin() * ReachShare, MinReachCm, MaxReachCm);
}

// ------------------------------------------------------------------------------------------------------- Selection

const FWorldBuilderFog* FWorldBuilderFogEditor::GetSelected() const
{
	return M_Document ? WorldBuilderFogs::Find(M_Document->Fog, M_SelectedKey) : nullptr;
}

FWorldBuilderFog* FWorldBuilderFogEditor::FindSelected()
{
	return const_cast<FWorldBuilderFog*>(GetSelected());
}

bool FWorldBuilderFogEditor::GetIsFull() const
{
	return M_Document && M_Document->Fog.Num() >= WorldBuilderFogLimits::MaxSquares;
}

void FWorldBuilderFogEditor::Select(const int32 Key)
{
	FinishEdit();
	M_SelectedKey = Key;
	CheckSelection();
}

void FWorldBuilderFogEditor::CheckSelection()
{
	const FWorldBuilderFog* const Square = GetSelected();
	if (not Square)
	{
		M_SelectedKey = INDEX_NONE;
		return;
	}
	M_Next = *Square;
}

void FWorldBuilderFogEditor::SetIsPlacing(const bool bIsPlacing)
{
	Select(INDEX_NONE);
	bM_IsPlacing = bIsPlacing && not GetIsFull();
	M_Next.bIsHiddenAtStart = false;
}

void FWorldBuilderFogEditor::Cancel()
{
	if (bM_IsPlacing)
	{
		bM_IsPlacing = false;
		return;
	}
	Select(INDEX_NONE);
}

// ----------------------------------------------------------------------------------------------------------- Mouse

void FWorldBuilderFogEditor::Press(const FVector2D& Ground, const bool bPlacesMore)
{
	FinishEdit();
	bM_HasMoved = false;
	M_PressGround = Ground;
	M_Handle = FIntPoint::ZeroValue;
	if (bM_IsPlacing)
	{
		Place(Ground);
		bM_IsPlacing = bPlacesMore && not GetIsFull();
	}
	else
	{
		Pick(Ground);
	}
	const FWorldBuilderFog* const Square = GetSelected();
	bM_IsDragging = Square != nullptr;
	M_DragStart = Square ? *Square : FWorldBuilderFog();
}

void FWorldBuilderFogEditor::Place(const FVector2D& Ground)
{
	if (GetIsFull())
	{
		return;
	}
	FWorldBuilderFog Square = M_Next;
	Square.Key = M_Document->TakeKey();
	Square.Position = ClampToMap(Ground);
	// That the one before is hidden must not reach this one unseen.
	Square.bIsHiddenAtStart &= GetSelected() == nullptr;
	M_SelectedKey = Square.Key;
	M_Next = Square;
	// The release of the mouse ends this step, so a drag right after the click belongs to it.
	constexpr bool bIsFinal = false;
	Edit(LOCTEXT("PlaceFog", "Place fog"), [&] { M_Document->Fog.Add(Square); }, bIsFinal);
}

void FWorldBuilderFogEditor::Pick(const FVector2D& Ground)
{
	using namespace WorldBuilderFogEditorPrivate;
	const FWorldBuilderFog* const Selected = GetSelected();
	M_Handle = Selected ? WorldBuilderFogs::FindHandle(*Selected, Ground, GetReach(*Selected)) : FIntPoint::ZeroValue;
	if (M_Handle != FIntPoint::ZeroValue)
	{
		return;
	}
	const FWorldBuilderFog* const Found = WorldBuilderFogs::FindAt(M_Document->Fog, Ground);
	const TArray<FWorldBuilderFog> OnlySelected = Selected ? TArray<FWorldBuilderFog>{*Selected} : TArray<FWorldBuilderFog>();
	const bool bIsOnSelected = WorldBuilderFogs::FindAt(OnlySelected, Ground) != nullptr;
	// The selected square keeps the click, unless a smaller one lies on it.
	if (bIsOnSelected && Found && GetArea(*Found) >= GetArea(*Selected))
	{
		return;
	}
	Select(Found ? Found->Key : INDEX_NONE);
}

void FWorldBuilderFogEditor::Hold(const FVector2D& Ground)
{
	bM_HasMoved |= FVector2D::Distance(Ground, M_PressGround) > WorldBuilderFogEditorPrivate::DragStartCm;
	FWorldBuilderFog* const Square = FindSelected();
	if (not bM_IsDragging || not bM_HasMoved || not Square)
	{
		return;
	}
	const FVector2D Pull = Ground - M_PressGround;
	const bool bIsMove = M_Handle == FIntPoint::ZeroValue;
	constexpr bool bIsFinal = false;
	Edit(bIsMove ? LOCTEXT("MoveFog", "Move fog") : LOCTEXT("ResizeFog", "Resize fog"), [&]
	{
		*Square = WorldBuilderFogs::Resize(M_DragStart, M_Handle, Pull);
		if (bIsMove)
		{
			Square->Position = M_DragStart.Position + Pull;
		}
		else
		{
			WorldBuilderFogEditorPrivate::EndAtTheEdge(M_DragStart, M_Document->Header.GetHalfExtentCm(), *Square);
		}
		Square->Position = ClampToMap(Square->Position);
	}, bIsFinal);
	M_Next = *Square;
}

void FWorldBuilderFogEditor::Release()
{
	bM_IsDragging = false;
	FinishEdit();
}

// --------------------------------------------------------------------------------------------------------- Actions

void FWorldBuilderFogEditor::Edit(const FText& Label, const TFunctionRef<void()> Change, const bool bIsFinal)
{
	if (not M_PendingBefore.IsSet())
	{
		M_PendingBefore = M_Document->Fog;
		M_PendingLabel = Label;
	}
	Change();
	M_ShowFog();
	if (bIsFinal)
	{
		FinishEdit();
	}
}

void FWorldBuilderFogEditor::FinishEdit()
{
	if (not M_PendingBefore.IsSet())
	{
		return;
	}
	FWorldBuilderEdit Finished;
	Finished.Label = M_PendingLabel;
	if (M_PendingBefore.GetValue() != M_Document->Fog)
	{
		Finished.FogBefore = MoveTemp(M_PendingBefore);
		Finished.FogAfter = M_Document->Fog;
	}
	M_PendingBefore.Reset();
	M_AddEdit(MoveTemp(Finished));
}

void FWorldBuilderFogEditor::DeleteSelected()
{
	FinishEdit();
	const int32 Removed = M_SelectedKey;
	if (not GetSelected())
	{
		return;
	}
	M_SelectedKey = INDEX_NONE;
	// The next one must not get this unseen.
	M_Next.bIsHiddenAtStart = false;
	constexpr bool bIsFinal = true;
	Edit(LOCTEXT("DeleteFog", "Delete fog"), [&]
	{
		M_Document->Fog.RemoveAll([Removed](const FWorldBuilderFog& Square) { return Square.Key == Removed; });
	}, bIsFinal);
}

void FWorldBuilderFogEditor::DuplicateSelected()
{
	FinishEdit();
	const FWorldBuilderFog* const Square = GetSelected();
	if (not Square || GetIsFull())
	{
		return;
	}
	const auto GetIsTaken = [this, Place = Square->Position](const FVector2D& Offset)
	{
		return M_Document->Fog.ContainsByPredicate([There = Place + Offset](const FWorldBuilderFog& Each)
		{
			return FVector2D::Distance(Each.Position, There) <= WorldBuilderCopyPlace::SeenApartCm;
		});
	};
	AddCopy(LOCTEXT("DuplicateFog", "Copy fog"), *Square,
	        Square->Position + WorldBuilderCopyPlace::FindFreeBeside(
		        FBox2D(Square->Position, Square->Position), WorldBuilderFogEditorPrivate::DuplicateOffsetCm,
		        M_Document->Header.GetHalfExtentCm(), GetIsTaken));
}

bool FWorldBuilderFogEditor::Paste(const FWorldBuilderFog& Copied, const FVector2D& Position)
{
	FinishEdit();
	if (not M_Document || GetIsFull())
	{
		return false;
	}
	bM_IsPlacing = false;
	AddCopy(LOCTEXT("PasteFog", "Paste fog"), Copied, Position);
	return true;
}

void FWorldBuilderFogEditor::AddCopy(const FText& Label, const FWorldBuilderFog& Square, const FVector2D& Position)
{
	FWorldBuilderFog Copy = Square;
	Copy.Key = M_Document->TakeKey();
	Copy.Position = ClampToMap(Position);
	M_SelectedKey = Copy.Key;
	M_Next = Copy;
	constexpr bool bIsFinal = true;
	Edit(Label, [&] { M_Document->Fog.Add(Copy); }, bIsFinal);
}

void FWorldBuilderFogEditor::RotateSelected(const float DeltaYaw)
{
	using namespace WorldBuilderFogEditorPrivate;
	const auto Turn = [DeltaYaw](FWorldBuilderFog& Square)
	{
		Square.Yaw = FMath::Fmod(Square.Yaw + DeltaYaw + FullCircle * 2.f, FullCircle);
	};
	if (bM_IsPlacing)
	{
		Turn(M_Next);
		return;
	}
	constexpr bool bIsFinal = true;
	ChangeSelected(Turn, bIsFinal);
}

void FWorldBuilderFogEditor::SetLook(const FWorldBuilderFogLook& Look, const bool bIsFinal)
{
	M_Next.Look = Look;
	ChangeSelected([&Look](FWorldBuilderFog& Square) { Square.Look = Look; }, bIsFinal);
}

void FWorldBuilderFogEditor::ChangeSelected(const TFunctionRef<void(FWorldBuilderFog&)> Change, const bool bIsFinal)
{
	FWorldBuilderFog* const Square = FindSelected();
	if (not Square)
	{
		return;
	}
	Edit(LOCTEXT("ChangeFog", "Change fog"), [&]
	{
		Change(*Square);
		WorldBuilderFogs::KeepInLimits(*Square);
		// Finishing the edit can mirror it, which may move the squares in memory.
		M_Next = *Square;
	}, bIsFinal);
}

// ---------------------------------------------------------------------------------------------------------- Guides

void FWorldBuilderFogEditor::Draw(const TOptional<FVector2D>& Cursor, AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderFogEditorPrivate;
	for (const FWorldBuilderFog& Square : M_Document->Fog)
	{
		Square.Key == M_SelectedKey ? DrawSelected(Square, Stage) : DrawDashed(Square, Stage);
	}
	if (not bM_IsPlacing || bM_IsDragging || not Cursor.IsSet())
	{
		return;
	}
	FWorldBuilderFog Next = M_Next;
	Next.Position = ClampToMap(Cursor.GetValue());
	Stage.AddGroundPath(GetFrame(Next), SelectedColor, LineWidthCm);
}

void FWorldBuilderFogEditor::DrawSelected(const FWorldBuilderFog& Square, AWorldBuilderObjectStage& Stage)
{
	using namespace WorldBuilderFogEditorPrivate;
	Stage.AddGroundPath(GetFrame(Square), SelectedColor, SelectedWidthCm);
	for (const FVector2D& Corner : WorldBuilderFogs::GetCorners(Square))
	{
		Stage.AddGroundRing(Corner, HandleRadiusCm, SelectedColor, LineWidthCm);
	}
	if (Square.Look.DriftCm <= 0.f)
	{
		return;
	}
	// An arrow the way the wind blows.
	constexpr double HeadShare = 0.3;
	constexpr double HeadAngle = 150.0;
	const FVector2D Way = FVector2D(Square.SizeCm.GetMin() * 0.25, 0.0).GetRotated(Square.Look.DriftYaw);
	const FVector2D Tip = Square.Position + Way;
	Stage.AddGroundPath({Square.Position - Way, Tip}, SquareColor, LineWidthCm);
	Stage.AddGroundPath({Tip + Way.GetRotated(HeadAngle) * HeadShare, Tip, Tip + Way.GetRotated(-HeadAngle) * HeadShare},
	                    SquareColor, LineWidthCm);
}

#undef LOCTEXT_NAMESPACE
