// Copyright (C) Bas Blokzijl - All rights reserved.

// The films of FWorldBuilderMissionEditor.

#include "WorldBuilderMissionEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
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
	if (M_Document && M_Document->Mission.Shots.IsValidIndex(Index))
	{
		const int32 Film = M_Document->Mission.Shots[Index].Flight;
		if (Film != M_OpenFilm)
		{
			OpenFilm(Film);
		}
		M_SelectedShot = Index;
		M_Films.Select(FWorldBuilderFilmItem(EWorldBuilderFilmItem::Shot, M_SelectedShot));
		return;
	}
	M_SelectedShot = INDEX_NONE;
	if (M_Films.GetSelected().Kind == EWorldBuilderFilmItem::Shot)
	{
		M_Films.ClearSelection();
	}
}

void FWorldBuilderMissionEditor::SelectShotNear(const int32 Index)
{
	const TArray<FWorldBuilderShot>& Shots = M_Document->Mission.Shots;
	int32 Nearest = INDEX_NONE;
	for (int32 Place = 0; Place < Shots.Num() && Nearest < Index; ++Place)
	{
		Nearest = Shots[Place].Flight == M_OpenFilm ? Place : Nearest;
	}
	SelectShot(Nearest);
}

void FWorldBuilderMissionEditor::OpenFilm(const int32 Number)
{
	M_Films.CancelDrag();
	M_OpenFilm = FMath::Clamp(Number, WorldBuilderFilmList::Intro, WorldBuilderShotLimits::MaxFlight);
	M_SelectedShot = INDEX_NONE;
	M_Films.ClearSelection();
	M_Films.SetPlayhead(0.f);
	if (M_Document)
	{
		M_Films.GetView().ShowAll(WorldBuilderFilmTimeline::GetShownSeconds(M_Document->Mission, M_OpenFilm));
	}
}

int32 FWorldBuilderMissionEditor::StartFilm()
{
	const int32 Number = WorldBuilderFilmList::FindFree(M_Document->Mission);
	if (Number != INDEX_NONE)
	{
		OpenFilm(Number);
	}
	return Number;
}

void FWorldBuilderMissionEditor::AddShot(const FWorldBuilderView& View)
{
	const TArray<FWorldBuilderShot>& Shots = M_Document->Mission.Shots;
	if (Shots.Num() >= WorldBuilderShotLimits::MaxShots)
	{
		return;
	}
	const int32 Film = M_OpenFilm;
	const int32 Last = Shots.FindLastByPredicate([Film](const FWorldBuilderShot& Shot) { return Shot.Flight == Film; });
	const int32 Before = GetShot() ? M_SelectedShot : Last;
	const int32 Place = Before == INDEX_NONE ? Shots.Num() : Before + 1;
	Edit(LOCTEXT("AddShot", "Add shot"), [Place, Film, &View](FWorldBuilderMission& Mission)
	{
		FWorldBuilderShot Shot;
		Shot.From = View.GetClamped();
		Shot.To = Shot.From;
		Shot.Flight = Film;
		Mission.Shots.Insert(Shot, Place);
	});
	SelectShot(Place);
}

void FWorldBuilderMissionEditor::RemoveShot(const int32 Index)
{
	if (not M_Document->Mission.Shots.IsValidIndex(Index))
	{
		return;
	}
	const int32 Film = M_Document->Mission.Shots[Index].Flight;
	if (Film != M_OpenFilm)
	{
		OpenFilm(Film);
	}
	Edit(LOCTEXT("RemoveShot", "Remove shot"), [Index](FWorldBuilderMission& Mission) { Mission.Shots.RemoveAt(Index); });
	SelectShotNear(Index);
}

int32 FWorldBuilderMissionEditor::FindShotBefore(const int32 Index) const
{
	const TArray<FWorldBuilderShot>& Shots = M_Document->Mission.Shots;
	if (not Shots.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	int32 Before = Index - 1;
	while (Before >= 0 && Shots[Before].Flight != Shots[Index].Flight)
	{
		--Before;
	}
	return Before;
}

void FWorldBuilderMissionEditor::MoveShotUp(const int32 Index)
{
	const int32 Before = FindShotBefore(Index);
	if (Before == INDEX_NONE)
	{
		return;
	}
	Edit(LOCTEXT("MoveShot", "Move shot"), [Index, Before](FWorldBuilderMission& Mission) { Mission.Shots.Swap(Index, Before); });
	SelectShot(Before);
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
	SelectShot(M_SelectedShot);
}

void FWorldBuilderMissionEditor::DrawShots(AWorldBuilderObjectStage& Stage, const UWorldBuilderTerrain& Terrain) const
{
	using namespace WorldBuilderShotEditorPrivate;
	const TArray<FWorldBuilderShot>& Shots = M_Document->Mission.Shots;
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		const FWorldBuilderShot& Shot = Shots[Index];
		const bool bIsSelected = Index == M_SelectedShot;
		if (Shot.Flight != M_OpenFilm)
		{
			continue;
		}
		const FLinearColor& Color = bIsSelected ? SelectedColor : OtherColor;
		const float Width = bIsSelected ? SelectedWidthCm : WidthCm;
		const FWorldBuilderView Start = WorldBuilderShots::GetStartView(Shot);
		const FWorldBuilderView End = WorldBuilderShots::GetEndView(Shot);
		Stage.AddGroundRing(Start.Focus, StartRadiusCm, Color, Width);
		const FVector2D Side = FVector2D(1.0, 0.0).GetRotated(Start.Yaw) * SideLineCm;
		DrawGroundLine(Start.Focus - Side, Start.Focus, Color, Width, Stage, Terrain);
		if (Start.Focus != End.Focus)
		{
			DrawGroundLine(Start.Focus, End.Focus, Color, Width, Stage, Terrain);
			Stage.AddGroundRing(End.Focus, EndRadiusCm, Color, Width);
		}
	}
}

#undef LOCTEXT_NAMESPACE
