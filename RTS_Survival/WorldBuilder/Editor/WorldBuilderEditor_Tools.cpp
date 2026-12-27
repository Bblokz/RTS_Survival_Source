// Copyright (C) Bas Blokzijl - All rights reserved.

// Ramps between two points, the bucket, the marquee, and what belongs to units and start positions.

#include "WorldBuilderEditor.h"

#include "Algo/ForEach.h"
#include "WorldBuilderStartOwners.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditorTools"

namespace WorldBuilderEditorToolsPrivate
{
	constexpr float CmPerMetre = 100.f;
	constexpr double LeastRampCm = 300.0;
	constexpr float GuideWidthCm = 14.f;
	constexpr double RampPoleCm = 900.0;
	// A click that shakes a little is not a marquee.
	constexpr double LeastMarqueePixels = 5.0;
	const FLinearColor RampColor(1.f, 0.72f, 0.1f);

	int32 CountSquareMetres(const FWorldBuilderFillArea& Area, const float QuadSizeCm)
	{
		return FMath::RoundToInt32(Area.Vertices.Num() * FMath::Square(QuadSizeCm / CmPerMetre));
	}
}

// ----------------------------------------------------------------------------------------------------------- Ramp

bool UWorldBuilderEditor::GetIsRampTool() const
{
	return M_Settings.Tool == EWorldBuilderTool::Sculpt && M_Settings.SculptMode == EWorldBuilderSculptMode::Ramp;
}

void UWorldBuilderEditor::PressRamp(const FWorldBuilderPointer& Pointer)
{
	using namespace WorldBuilderEditorToolsPrivate;
	if (not Pointer.bIsOnGround)
	{
		return;
	}
	const bool bIsTooClose = M_RampPoints.Num() == 1
		&& FVector2D::Distance(FVector2D(M_RampPoints[0]), FVector2D(Pointer.Ground)) < LeastRampCm;
	if (bIsTooClose)
	{
		OnNotice.Broadcast(LOCTEXT("RampTooShort", "Set the second point further away from the first one"), true);
		return;
	}
	if (M_RampPoints.Num() < RampPointCount)
	{
		M_RampPoints.Add(Pointer.Ground);
		OnChanged.Broadcast();
		return;
	}
	LayRamp();
}

void UWorldBuilderEditor::LayRamp()
{
	M_TerrainBefore = M_Terrain->GetData();
	M_StrokeStart = M_RampPoints[0];
	FWorldBuilderPointer End;
	End.bIsOnGround = true;
	End.Ground = M_RampPoints[1];
	M_RampPoints.Reset();
	constexpr float NoTime = 0.f;
	const FIntRect Rect = WorldBuilderBrush::LayRamp(M_Terrain->GetMutableData(), MakeStamp(End, NoTime));
	ShowTerrainChange(Rect, true, false);
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Ramp", "Ramp");
	FWorldBuilderHistory::RecordTerrain(M_TerrainBefore, M_Terrain->GetData(), Rect, Edit);
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::DrawRamp(const FWorldBuilderPointer& Pointer) const
{
	using namespace WorldBuilderEditorToolsPrivate;
	if (not GetIsRampTool())
	{
		return;
	}
	const float RadiusCm = M_Settings.RadiusM * CmPerMetre;
	TArray<FVector> Ends = M_RampPoints;
	// Undo can have changed the ground since the click.
	Algo::ForEach(Ends, [this](FVector& Point) { Point.Z = M_Terrain->GetGroundZ(Point); });
	for (const FVector& Point : Ends)
	{
		DrawBrushOutline(FVector2D(Point), RadiusCm, RampColor, GuideWidthCm * 1.5f);
		M_Stage->AddLine(Point, Point + FVector(0.0, 0.0, RampPoleCm), RampColor, GuideWidthCm * 2.f);
	}
	const bool bHasBoth = Ends.Num() == RampPointCount;
	if (Ends.IsEmpty() || (not bHasBoth && not Pointer.bIsOnGround))
	{
		return;
	}
	// The slope as it will be: its middle and both sides.
	const FVector From = Ends[0];
	const FVector To = bHasBoth ? Ends[1] : Pointer.Ground;
	const FVector Across = FVector::CrossProduct((To - From).GetSafeNormal2D(), FVector::UpVector) * RadiusCm;
	M_Stage->AddLine(From, To, RampColor, GuideWidthCm * 2.f);
	M_Stage->AddLine(From + Across, To + Across, RampColor, GuideWidthCm);
	M_Stage->AddLine(From - Across, To - Across, RampColor, GuideWidthCm);
}

// --------------------------------------------------------------------------------------------------------- Bucket

bool UWorldBuilderEditor::GetIsBucket() const
{
	return M_Settings.Tool == EWorldBuilderTool::Paint && M_Settings.bFillsArea;
}

void UWorldBuilderEditor::ToggleBucket()
{
	if (M_Stroke != EStroke::None)
	{
		return;
	}
	const bool bWasBucket = GetIsBucket();
	M_Settings.Tool = EWorldBuilderTool::Paint;
	M_Settings.bFillsArea = not bWasBucket;
	ApplySettings();
}

void UWorldBuilderEditor::PressBucket(const FWorldBuilderPointer& Pointer)
{
	using namespace WorldBuilderEditorToolsPrivate;
	if (not Pointer.bIsOnGround)
	{
		return;
	}
	const FWorldBuilderTerrainData Before = M_Terrain->GetData();
	const float QuadCm = M_Terrain->GetQuadSizeCm();
	const FWorldBuilderFillArea Area = WorldBuilderFill::FindArea(Before, M_Terrain->WorldToVertex(Pointer.Ground), QuadCm,
	                                                              M_Settings.FillEdgeDegrees);
	WorldBuilderFill::Paint(M_Terrain->GetMutableData(), Area, M_Settings.PaintLayer);
	ShowTerrainChange(Area.Rect, false, true);
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("FillArea", "Fill area");
	FWorldBuilderHistory::RecordTerrain(Before, M_Terrain->GetData(), Area.Rect, Edit);
	const FText Text = Area.bIsEnclosed
		                   ? LOCTEXT("FilledArea", "Filled the enclosed area: {0} m²")
		                   : LOCTEXT("FilledOpen", "This area is open, so the paint ran on to the edge of the map: {0} m²");
	OnNotice.Broadcast(FText::Format(Text, CountSquareMetres(Area, QuadCm)), false);
	AddEdit(MoveTemp(Edit));
}

// -------------------------------------------------------------------------------------------------------- Marquee

bool UWorldBuilderEditor::GetIsOfTool(const FWorldBuilderObject& Object) const
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Object.CatalogId);
	const TOptional<EWorldBuilderPalette> Palette = WorldBuilderTools::GetPalette(M_Settings.Tool);
	return Entry && Palette.IsSet() && Entry->GetPalette() == Palette.GetValue() && GetIsObjectShown(Object);
}

void UWorldBuilderEditor::ShowToolOf(const FWorldBuilderObject& Object)
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Object.CatalogId);
	if (Entry)
	{
		M_Settings.Tool = WorldBuilderTools::GetTool(Entry->GetPalette());
	}
}

TOptional<FVector> UWorldBuilderEditor::FindObjectCenter(const FWorldBuilderObject& Object) const
{
	const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Object.CatalogId);
	if (not Entry)
	{
		return TOptional<FVector>();
	}
	const FBox Bounds = M_Stage->GetObjectBounds(Object.CatalogId);
	const FTransform Transform = WorldBuilderPlacement::GetObjectTransform(*M_Terrain, *Entry, Object);
	return Transform.TransformPosition(Bounds.IsValid ? Bounds.GetCenter() : FVector::ZeroVector);
}

void UWorldBuilderEditor::BeginMarquee(const FWorldBuilderPointer& Pointer)
{
	if (not Pointer.Project)
	{
		return;
	}
	M_Marquee = FWorldBuilderMarquee{Pointer.Screen, Pointer.Screen};
	M_Stroke = EStroke::Marquee;
}

TOptional<FBox2D> UWorldBuilderEditor::GetMarquee() const
{
	if (M_Stroke != EStroke::Marquee || not M_Marquee.GetIsLargerThan(WorldBuilderEditorToolsPrivate::LeastMarqueePixels))
	{
		return TOptional<FBox2D>();
	}
	return M_Marquee.GetBox();
}

void UWorldBuilderEditor::EndMarquee(const FWorldBuilderPointer& Pointer)
{
	if (not Pointer.Project || not M_Marquee.GetIsLargerThan(WorldBuilderEditorToolsPrivate::LeastMarqueePixels))
	{
		return;
	}
	const FBox2D Box = M_Marquee.GetBox();
	for (const FWorldBuilderObject& Object : M_Document->Objects)
	{
		const TOptional<FVector> Center = GetIsOfTool(Object) ? FindObjectCenter(Object) : TOptional<FVector>();
		FVector2D Screen;
		if (Center.IsSet() && Pointer.Project(Center.GetValue(), Screen) && Box.IsInsideOrOn(Screen))
		{
			M_Selection.Add(Object.Key);
		}
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::RememberSelection()
{
	for (const int32 Key : M_Selection)
	{
		if (const FWorldBuilderObject* const Object = M_Document->FindObject(Key))
		{
			M_ObjectsBefore.Add(Key, *Object);
		}
	}
}

// ---------------------------------------------------------------------------------------------- Objects and units

void UWorldBuilderEditor::CutSelection()
{
	if (not GetIsReady() || M_Stroke != EStroke::None || not GetCanCopy())
	{
		return;
	}
	CopySelection();
	DeleteSelection();
}

void UWorldBuilderEditor::SetSelectionOwner(const EWorldBuilderOwner Owner)
{
	EditSelection(LOCTEXT("Owner", "Change owner"), [this, Owner](FWorldBuilderObject& Object)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Object.CatalogId);
		if (Entry && Entry->GetPalette() == EWorldBuilderPalette::Units)
		{
			Object.Owner = Owner;
		}
	});
}

void UWorldBuilderEditor::SetSelectionAirborne(const bool bIsAirborne)
{
	EditSelection(LOCTEXT("Airborne", "Air or ground"), [this, bIsAirborne](FWorldBuilderObject& Object)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Catalog->FindEntry(Object.CatalogId);
		if (Entry && Entry->Category == EWorldBuilderCategory::Aircraft)
		{
			Object.bIsAirborne = bIsAirborne;
		}
	});
}

void UWorldBuilderEditor::SwapStarts(const int32 First, const int32 Second)
{
	const TArray<FWorldBuilderStart>& Now = M_Document->Header.Starts;
	if (not GetIsReady() || M_Stroke != EStroke::None || not Now.IsValidIndex(First) || not Now.IsValidIndex(Second)
		|| First == Second)
	{
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("SwapStarts", "Swap start positions");
	Edit.StartsBefore = Now;
	WorldBuilderStartOwners::SwapStarts(*M_Document, First, Second, Edit);
	Edit.StartsAfter = Now;
	ShowEdit(Edit);
	// The places stay the same, and mirroring would number them its own way again.
	constexpr bool bMayMirror = false;
	AddEdit(MoveTemp(Edit), bMayMirror);
}

#undef LOCTEXT_NAMESPACE
