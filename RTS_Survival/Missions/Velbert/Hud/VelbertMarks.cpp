// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertMarks.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/TacticalMapMissionWidgetSubsystem.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Hud/VelbertHudLook.h"

namespace VelbertMarksPrivate
{
	// Less than this cannot be seen on the maps.
	constexpr double SmallestMoveCm = 50.0;
	constexpr float SmallestTurn = 1.f;

	FRotator MakeTurn(const float Yaw)
	{
		return FRotator(0.f, Yaw, 0.f);
	}
}

void FVelbertMarks::Show(AFowManager& Fog, const UVelbertLayout& Layout, const TArray<FVelbertMark>& Marks)
{
	for (auto Shown = M_Shown.CreateIterator(); Shown; ++Shown)
	{
		const FName Id = Shown.Key();
		if (Marks.ContainsByPredicate([Id](const FVelbertMark& Mark) { return Mark.Id == Id; }))
		{
			continue;
		}
		(void)Fog.RemoveCustomMiniMapIcon(Id);
		Shown.RemoveCurrent();
	}
	for (const FVelbertMark& Mark : Marks)
	{
		FVector2D Place;
		if (not TryGetPlace(Layout, Mark, Place))
		{
			continue;
		}
		if (FShown* const Shown = M_Shown.Find(Mark.Id))
		{
			Change(Fog, *Shown, Mark, Place);
			continue;
		}
		Add(Fog, Mark, Place);
	}
}

bool FVelbertMarks::TryGetPlace(const UVelbertLayout& Layout, const FVelbertMark& Mark, FVector2D& OutPlace)
{
	OutPlace = Mark.Place;
	if (Mark.Point.IsNone())
	{
		return true;
	}
	if (const FVector2D* const Point = Layout.Points.Find(Mark.Point))
	{
		OutPlace = *Point;
		return true;
	}
	bool bIsReported = false;
	M_MissingPoints.Add(Mark.Point, &bIsReported);
	if (not bIsReported)
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT mark=%s has no layout point %s"), *Mark.Id.ToString(), *Mark.Point.ToString());
	}
	return false;
}

void FVelbertMarks::Add(AFowManager& Fog, const FVelbertMark& Mark, const FVector2D& Place)
{
	M_Shown.Add(Mark.Id, {Mark.Icon, Place, Mark.Yaw});
	(void)Fog.AddCustomMiniMapIcon(Mark.Id, Mark.Icon, FVector(Place, 0.0), VelbertMarksPrivate::MakeTurn(Mark.Yaw),
	                               FMinimapIconTextPayload());
}

void FVelbertMarks::Change(AFowManager& Fog, FShown& Shown, const FVelbertMark& Mark, const FVector2D& Place)
{
	using namespace VelbertMarksPrivate;
	if (Shown.Icon != Mark.Icon)
	{
		Shown.Icon = Mark.Icon;
		(void)Fog.SwapCustomMiniMapIcon(Mark.Id, Mark.Icon);
	}
	const bool bHasMoved = FVector2D::Distance(Shown.Place, Place) >= SmallestMoveCm;
	const bool bHasTurned = FMath::Abs(FMath::FindDeltaAngleDegrees(Shown.Yaw, Mark.Yaw)) >= SmallestTurn;
	if (bHasMoved || bHasTurned)
	{
		Shown.Place = Place;
		Shown.Yaw = Mark.Yaw;
		(void)Fog.SetCustomMiniMapIconTransform(Mark.Id, FVector(Place, 0.0), MakeTurn(Mark.Yaw));
	}
}

TArray<FTacticalMapPlaceMark> FVelbertMarks::MakeRings(const UVelbertLayout& Layout, const TArray<FVelbertMark>& Marks)
{
	TArray<FTacticalMapPlaceMark> Rings;
	for (const FVelbertMark& Mark : Marks)
	{
		FVector2D Place;
		if (not Mark.Name.IsEmpty() && TryGetPlace(Layout, Mark, Place))
		{
			Rings.Add({FVector(Place, 0.0), Mark.Name, VelbertHudLook::GetToneColour(Mark.Tone)});
		}
	}
	return Rings;
}
