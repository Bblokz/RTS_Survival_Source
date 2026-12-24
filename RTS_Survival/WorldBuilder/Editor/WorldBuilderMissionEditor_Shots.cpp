// Copyright (C) Bas Blokzijl - All rights reserved.

// The intro shots of FWorldBuilderMissionEditor.

#include "WorldBuilderMissionEditor.h"

#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionEditorShots"

namespace WorldBuilderShotEditorPrivate
{
	constexpr float SelectedWidthCm = 45.f;
	constexpr float WidthCm = 20.f;
	constexpr float StartRadiusCm = 500.f;
	constexpr float EndRadiusCm = 250.f;
	// How far the line behind a start reaches, to the side where the camera stands.
	constexpr double SideLineCm = 1500.0;
	const FLinearColor SelectedColor(1.f, 0.75f, 0.05f);
	const FLinearColor OtherColor(0.8f, 0.8f, 0.8f);
}

const FWorldBuilderShot* FWorldBuilderMissionEditor::GetShot() const
{
	const bool bHasOne = M_Document && M_Document->Mission.Shots.IsValidIndex(M_SelectedShot);
	return bHasOne ? &M_Document->Mission.Shots[M_SelectedShot] : nullptr;
}

void FWorldBuilderMissionEditor::SelectShot(const int32 Index)
{
	M_SelectedShot = M_Document->Mission.Shots.IsValidIndex(Index) ? Index : INDEX_NONE;
}

void FWorldBuilderMissionEditor::AddShot(const FWorldBuilderView& View)
{
	const int32 Count = M_Document->Mission.Shots.Num();
	if (Count >= WorldBuilderShotLimits::MaxShots)
	{
		return;
	}
	const int32 Place = GetShot() ? M_SelectedShot + 1 : Count;
	Edit(LOCTEXT("AddShot", "Add shot"), [Place, &View](FWorldBuilderMission& Mission)
	{
		FWorldBuilderShot Shot;
		Shot.From = View.GetClamped();
		Shot.To = Shot.From;
		Mission.Shots.Insert(Shot, Place);
	});
	M_SelectedShot = Place;
}

void FWorldBuilderMissionEditor::RemoveShot(const int32 Index)
{
	if (not M_Document->Mission.Shots.IsValidIndex(Index))
	{
		return;
	}
	Edit(LOCTEXT("RemoveShot", "Remove shot"), [Index](FWorldBuilderMission& Mission) { Mission.Shots.RemoveAt(Index); });
	CheckSelection();
}

void FWorldBuilderMissionEditor::MoveShotUp(const int32 Index)
{
	if (Index < 1 || not M_Document->Mission.Shots.IsValidIndex(Index))
	{
		return;
	}
	Edit(LOCTEXT("MoveShot", "Move shot"), [Index](FWorldBuilderMission& Mission) { Mission.Shots.Swap(Index, Index - 1); });
	M_SelectedShot = Index - 1;
}

void FWorldBuilderMissionEditor::EditShot(const FText& Label, const TFunctionRef<void(FWorldBuilderShot&)> Change,
                                          const bool bIsFinal)
{
	const int32 Index = M_SelectedShot;
	Edit(Label, [Index, &Change](FWorldBuilderMission& Mission)
	{
		if (Mission.Shots.IsValidIndex(Index))
		{
			Change(Mission.Shots[Index]);
		}
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::DrawShots(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const
{
	using namespace WorldBuilderShotEditorPrivate;
	const TArray<FWorldBuilderShot>& Shots = M_Document->Mission.Shots;
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		const FWorldBuilderShot& Shot = Shots[Index];
		const bool bIsSelected = Index == M_SelectedShot;
		const FLinearColor& Color = bIsSelected ? SelectedColor : OtherColor;
		const float Width = bIsSelected ? SelectedWidthCm : WidthCm;
		Stage.AddGroundRing(Shot.From.Focus, StartRadiusCm, Color, Width);
		const FVector2D Side = FVector2D(1.0, 0.0).GetRotated(Shot.From.Yaw) * SideLineCm;
		DrawGroundLine(Shot.From.Focus - Side, Shot.From.Focus, Color, Width, Stage, Terrain);
		if (Shot.From.Focus != Shot.To.Focus)
		{
			DrawGroundLine(Shot.From.Focus, Shot.To.Focus, Color, Width, Stage, Terrain);
			Stage.AddGroundRing(Shot.To.Focus, EndRadiusCm, Color, Width);
		}
	}
}

#undef LOCTEXT_NAMESPACE
