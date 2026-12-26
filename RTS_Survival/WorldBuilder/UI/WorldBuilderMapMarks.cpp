// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMapMarks.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMapMarks"

namespace WorldBuilderMapMarksPrivate
{
	constexpr int32 NameSize = 15;
	constexpr int32 KeySize = 20;
	constexpr double StartNameHeightCm = 2700.0;
	constexpr float ArrowWidth = 3.f;
	constexpr float HoveredArrowWidth = 6.f;
	constexpr float StalkWidth = 1.5f;
	constexpr float StalkOpacity = 0.6f;
	constexpr double BlockSize = 13.0;
	constexpr double HoveredBlockSize = 18.0;
	constexpr double ArrowHead = 16.0;
	constexpr double ArrowHeadAngle = 26.0;
	constexpr float MarqueeWidth = 1.5f;
	constexpr double BucketSize = 48.0;
	const FVector2D BucketOffset(12.0, -52.0);
	constexpr double KeyGap = 30.0;
	const FVector2D PlateEdge(8.0, 3.0);
	const FLinearColor PlateColor(0.f, 0.f, 0.f, 0.68f);
	const FLinearColor MarqueeFill(0.15f, 0.8f, 1.f, 0.12f);
	const FLinearColor MarqueeRim(0.15f, 0.8f, 1.f);
	const FLinearColor KeyColor(1.f, 0.72f, 0.1f);
}

void UWorldBuilderMapMarks::InitMarks(UWorldBuilderEditor* Editor, UTexture2D* Bucket)
{
	M_Editor = Editor;
	M_Bucket.SetResourceObject(Bucket);
	M_Bucket.ImageSize = FVector2D(WorldBuilderMapMarksPrivate::BucketSize);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

int32 UWorldBuilderMapMarks::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
                                         const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                         const int32 LayerId, const FWidgetStyle& InWidgetStyle, const bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle,
	                                       bParentEnabled);
	if (not IsValid(M_Editor) || not M_Editor->GetIsReady())
	{
		return Layer;
	}
	const FCanvas Canvas{AllottedGeometry, OutDrawElements, Layer + 1};
	const bool bIsForFilms = M_Editor->GetSettings().Tool == EWorldBuilderTool::Intro;
	if (not bIsForFilms && M_Editor->GetIsShown(EWorldBuilderLayer::Starts))
	{
		PaintStartNames(Canvas);
	}
	PaintGizmo(Canvas);
	PaintTurnKeys(Canvas);
	PaintMarquee(Canvas);
	PaintBucket(Canvas);
	return Layer + 2;
}

bool UWorldBuilderMapMarks::Project(const FVector& World, FVector2D& OutPlace) const
{
	constexpr bool bIsPlayerRelative = false;
	return UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), World, OutPlace, bIsPlayerRelative);
}

FVector2D UWorldBuilderMapMarks::FromPixels(const FVector2D& Pixels) const
{
	return Pixels / FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), UE_KINDA_SMALL_NUMBER);
}

void UWorldBuilderMapMarks::PaintPlate(const FCanvas& Canvas, const FText& Text, const FVector2D& Center, const int32 TextSize,
                                       const FLinearColor& Color) const
{
	using namespace WorldBuilderMapMarksPrivate;
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", TextSize);
	const FVector2D Size(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font));
	const FVector2D Corner = Center - Size * 0.5;
	FSlateDrawElement::MakeBox(Canvas.Elements, Canvas.Layer,
	                           Canvas.Geometry.ToPaintGeometry(Size + PlateEdge * 2.0, FSlateLayoutTransform(Corner - PlateEdge)),
	                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, PlateColor);
	FSlateDrawElement::MakeText(Canvas.Elements, Canvas.Layer + 1,
	                            Canvas.Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner)), Text, Font,
	                            ESlateDrawEffect::None, Color);
}

void UWorldBuilderMapMarks::PaintStartNames(const FCanvas& Canvas) const
{
	using namespace WorldBuilderMapMarksPrivate;
	const FWorldBuilderMapHeader& Header = M_Editor->GetDocument()->Header;
	for (int32 Index = 0; Index < Header.Starts.Num(); ++Index)
	{
		const FVector2D& Position = Header.Starts[Index].Position;
		const double Ground = M_Editor->GetTerrain()->GetGroundZ(FVector(Position, 0.0));
		FVector2D Place;
		if (Project(FVector(Position, Ground + StartNameHeightCm), Place))
		{
			PaintPlate(Canvas, WorldBuilderOwners::GetStartName(Index, Header.Type), Place, NameSize, M_Editor->GetStartColor(Index));
		}
	}
}

void UWorldBuilderMapMarks::PaintGizmo(const FCanvas& Canvas) const
{
	using namespace WorldBuilderMapMarksPrivate;
	const FWorldBuilderGizmo& Gizmo = M_Editor->GetGizmo();
	FVector2D Middle;
	if (not Gizmo.GetIsShown() || not Project(Gizmo.GetOrigin(), Middle))
	{
		return;
	}
	for (const FWorldBuilderGizmoHandle& Handle : Gizmo.GetHandles())
	{
		const bool bIsHovered = Gizmo.GetHovered() == Handle;
		const FLinearColor Color = bIsHovered ? KeyColor : FWorldBuilderGizmo::GetColor(Handle);
		if (Handle.Part == EWorldBuilderGizmoPart::Turn)
		{
			PaintArc(Canvas, Gizmo.GetArc(Handle.Axis), Color, bIsHovered ? HoveredArrowWidth : ArrowWidth);
			continue;
		}
		const bool bIsArrow = Handle.Part == EWorldBuilderGizmoPart::Move;
		FVector2D End;
		if (not Project(bIsArrow ? Gizmo.GetTip(Handle.Axis) : Gizmo.GetBlock(Handle), End))
		{
			continue;
		}
		if (bIsArrow)
		{
			PaintArrow(Canvas, Middle, End, Color, bIsHovered ? HoveredArrowWidth : ArrowWidth);
			continue;
		}
		PaintLines(Canvas, {Middle, End}, Color.CopyWithNewOpacity(StalkOpacity), StalkWidth);
		PaintBlock(Canvas, End, Color, bIsHovered ? HoveredBlockSize : BlockSize);
	}
}

void UWorldBuilderMapMarks::PaintLines(const FCanvas& Canvas, const TArray<FVector2D>& Points, const FLinearColor& Color,
                                       const float Width) const
{
	constexpr bool bAntialias = true;
	// A dark line below keeps the gizmo readable on bright ground.
	constexpr float Rim = 2.5f;
	constexpr float RimOpacity = 0.6f;
	const FPaintGeometry Paint = Canvas.Geometry.ToPaintGeometry();
	FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.Layer, Paint, Points, ESlateDrawEffect::None,
	                             FLinearColor(0.f, 0.f, 0.f, RimOpacity * Color.A), bAntialias, Width + Rim);
	FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.Layer + 1, Paint, Points, ESlateDrawEffect::None, Color, bAntialias, Width);
}

void UWorldBuilderMapMarks::PaintArc(const FCanvas& Canvas, const TArray<FVector>& Arc, const FLinearColor& Color,
                                     const float Width) const
{
	TArray<FVector2D> Points;
	for (const FVector& Place : Arc)
	{
		FVector2D Point;
		if (Project(Place, Point))
		{
			Points.Add(Point);
		}
	}
	if (Points.Num() > 1)
	{
		PaintLines(Canvas, Points, Color, Width);
	}
}

void UWorldBuilderMapMarks::PaintBlock(const FCanvas& Canvas, const FVector2D& Center, const FLinearColor& Color,
                                       const double Size) const
{
	constexpr double Rim = 2.0;
	const auto PaintSquare = [&](const double Side, const int32 Layer, const FLinearColor& Fill)
	{
		FSlateDrawElement::MakeBox(Canvas.Elements, Layer,
		                           Canvas.Geometry.ToPaintGeometry(FVector2D(Side), FSlateLayoutTransform(Center - FVector2D(Side * 0.5))),
		                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Fill);
	};
	PaintSquare(Size + Rim * 2.0, Canvas.Layer, FLinearColor::Black);
	PaintSquare(Size, Canvas.Layer + 1, Color);
}

void UWorldBuilderMapMarks::PaintArrow(const FCanvas& Canvas, const FVector2D& From, const FVector2D& To,
                                       const FLinearColor& Color, const float Width) const
{
	using namespace WorldBuilderMapMarksPrivate;
	PaintLines(Canvas, {From, To}, Color, Width);
	const FVector2D Back = (From - To).GetSafeNormal() * ArrowHead;
	PaintLines(Canvas, {To + Back.GetRotated(ArrowHeadAngle), To, To + Back.GetRotated(-ArrowHeadAngle)}, Color, Width);
}

void UWorldBuilderMapMarks::PaintMarquee(const FCanvas& Canvas) const
{
	using namespace WorldBuilderMapMarksPrivate;
	const TOptional<FBox2D> Marquee = M_Editor->GetMarquee();
	if (not Marquee.IsSet())
	{
		return;
	}
	const FVector2D Min = FromPixels(Marquee->Min);
	const FVector2D Max = FromPixels(Marquee->Max);
	FSlateDrawElement::MakeBox(Canvas.Elements, Canvas.Layer,
	                           Canvas.Geometry.ToPaintGeometry(Max - Min, FSlateLayoutTransform(Min)),
	                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, MarqueeFill);
	const TArray<FVector2D> Outline = {Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y), Min};
	constexpr bool bAntialias = false;
	FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.Layer + 1, Canvas.Geometry.ToPaintGeometry(), Outline,
	                             ESlateDrawEffect::None, MarqueeRim, bAntialias, MarqueeWidth);
}

void UWorldBuilderMapMarks::PaintBucket(const FCanvas& Canvas) const
{
	using namespace WorldBuilderMapMarksPrivate;
	const FWorldBuilderPointer& Pointer = M_Editor->GetPointer();
	if (not M_Editor->GetIsBucket() || not Pointer.bIsOnGround || not M_Bucket.GetResourceObject())
	{
		return;
	}
	const FVector2D Corner = FromPixels(Pointer.Screen) + BucketOffset;
	FSlateDrawElement::MakeBox(Canvas.Elements, Canvas.Layer,
	                           Canvas.Geometry.ToPaintGeometry(FVector2D(BucketSize), FSlateLayoutTransform(Corner)), &M_Bucket);
}

void UWorldBuilderMapMarks::PaintTurnKeys(const FCanvas& Canvas) const
{
	using namespace WorldBuilderMapMarksPrivate;
	const FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	const FWorldBuilderPointer& Pointer = M_Editor->GetPointer();
	const FBox Bounds = M_Editor->GetIsPlacing() && not M_Editor->GetIsInStroke() && Pointer.bIsOnGround
		                    ? M_Editor->GetStage()->GetObjectBounds(Settings.PlaceId) : FBox(ForceInit);
	if (not Bounds.IsValid)
	{
		return;
	}
	const FWorldBuilderCatalogEntry* const Entry = M_Editor->GetCatalog()->FindEntry(Settings.PlaceId);
	const float Scale = Entry && Entry->bCanScale ? Settings.PlaceScale : 1.f;
	FVector GhostPlace(M_Editor->GetPlacePosition(Pointer), 0.0);
	GhostPlace.Z = M_Editor->GetTerrain()->GetGroundZ(GhostPlace);
	const FTransform Ghost(FRotator(0.0, Settings.PlaceYaw, 0.0), GhostPlace, FVector(Scale));
	FBox2D Covered(ForceInit);
	constexpr int32 CornerCount = 8;
	for (int32 Corner = 0; Corner < CornerCount; ++Corner)
	{
		const FVector Local((Corner & 1) ? Bounds.Max.X : Bounds.Min.X, (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
		                    (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
		FVector2D Place;
		if (not Project(Ghost.TransformPosition(Local), Place))
		{
			return;
		}
		Covered += Place;
	}
	const double Height = Covered.GetCenter().Y;
	PaintPlate(Canvas, LOCTEXT("TurnLeft", "<"), FVector2D(Covered.Min.X - KeyGap, Height), KeySize, KeyColor);
	PaintPlate(Canvas, LOCTEXT("TurnRight", ">"), FVector2D(Covered.Max.X + KeyGap, Height), KeySize, KeyColor);
}

#undef LOCTEXT_NAMESPACE
