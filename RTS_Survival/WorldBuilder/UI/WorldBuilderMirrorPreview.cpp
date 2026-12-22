// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMirrorPreview.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace WorldBuilderMirrorPreviewPrivate
{
	constexpr float SourceLineWidth = 2.f;
	constexpr float SeamLineWidth = 1.f;
	constexpr float StartSize = 8.f;
	constexpr float StartRim = 1.5f;
	const FLinearColor SourceColor(1.f, 0.72f, 0.1f);
	const FLinearColor SeamColor(1.f, 1.f, 1.f, 0.35f);
	const FLinearColor RimColor(0.01f, 0.01f, 0.01f);
	const FLinearColor DimmedColor(0.f, 0.f, 0.f, 0.62f);

	/** @return A place on a map from -1 to 1 as a share of the picture, whose top is north. */
	FVector2D GetShare(const FVector2D& Position)
	{
		constexpr double Half = 0.5;
		return FVector2D(Half + Position.Y * Half, Half - Position.X * Half);
	}
}

void UWorldBuilderMirrorPreview::InitPreview(UTextureRenderTarget2D* Picture, const FWorldBuilderMirrorOptions& Options,
                                             const TArray<FVector2D>& Starts, const bool bShowResult)
{
	M_Brush.SetResourceObject(Picture);
	M_Shape = WorldBuilderMirror::GetSourceShape(Options);
	M_Maps = WorldBuilderMirror::GetMaps(Options);
	M_Starts = Starts;
	bM_ShowResult = bShowResult;
	bM_ChangesPicture = Options.bHeights || Options.bPaint || Options.bObjects;
	SetClipping(EWidgetClipping::ClipToBounds);
}

int32 UWorldBuilderMirrorPreview::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
                                              const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                              const int32 LayerId, const FWidgetStyle& InWidgetStyle,
                                              const bool bParentEnabled) const
{
	using namespace WorldBuilderMirrorPreviewPrivate;
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle,
	                                       bParentEnabled);
	if (not M_Brush.GetResourceObject() || M_Maps.IsEmpty())
	{
		return Layer;
	}
	// A capture leaves its alpha undefined.
	FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1, AllottedGeometry.ToPaintGeometry(), &M_Brush,
	                           ESlateDrawEffect::IgnoreTextureAlpha);
	if (bM_ShowResult)
	{
		for (int32 Index = 1; Index < M_Maps.Num(); ++Index)
		{
			if (bM_ChangesPicture)
			{
				PaintPiece(AllottedGeometry, OutDrawElements, Layer + 2, M_Maps[Index]);
			}
			PaintOutline(AllottedGeometry, OutDrawElements, Layer + 4, M_Maps[Index], SeamColor, SeamLineWidth);
		}
	}
	else
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer + 2, AllottedGeometry.ToPaintGeometry(),
		                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, DimmedColor);
		PaintPiece(AllottedGeometry, OutDrawElements, Layer + 3, M_Maps[0]);
		PaintOutline(AllottedGeometry, OutDrawElements, Layer + 4, M_Maps[0], SourceColor, SourceLineWidth);
	}
	PaintStarts(AllottedGeometry, OutDrawElements, Layer + 5);
	return Layer + 6;
}

void UWorldBuilderMirrorPreview::PaintPiece(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
                                            const FWorldBuilderMirrorMap& Map) const
{
	using namespace WorldBuilderMirrorPreviewPrivate;
	const FVector2D Size = Geometry.GetLocalSize();
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Triangles;
	for (const FVector2D& Corner : M_Shape)
	{
		Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
			Geometry.GetAccumulatedRenderTransform(), FVector2f(GetShare(Map.Apply(Corner)) * Size),
			FVector2f(GetShare(Corner)), FColor::White));
	}
	// The part has no dents, so a fan from its first corner covers it.
	for (int32 Index = 2; Index < Vertices.Num(); ++Index)
	{
		Triangles.Append({0, static_cast<SlateIndex>(Index - 1), static_cast<SlateIndex>(Index)});
	}
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(M_Brush);
	FSlateDrawElement::MakeCustomVerts(Elements, Layer, Handle, Vertices, Triangles, nullptr, 0, 0,
	                                   ESlateDrawEffect::IgnoreTextureAlpha);
}

void UWorldBuilderMirrorPreview::PaintOutline(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
                                              const FWorldBuilderMirrorMap& Map, const FLinearColor& Color,
                                              const float Width) const
{
	TArray<FVector2D> Points;
	for (int32 Index = 0; Index <= M_Shape.Num(); ++Index)
	{
		Points.Add(WorldBuilderMirrorPreviewPrivate::GetShare(Map.Apply(M_Shape[Index % M_Shape.Num()])) * Geometry.GetLocalSize());
	}
	FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Width);
}

void UWorldBuilderMirrorPreview::PaintStarts(const FGeometry& Geometry, FSlateWindowElementList& Elements,
                                             const int32 Layer) const
{
	using namespace WorldBuilderMirrorPreviewPrivate;
	const FSlateBrush* const Square = FCoreStyle::Get().GetBrush("WhiteBrush");
	const TArray<FLinearColor>& Colors = UWorldBuilderEditor::GetStartColors();
	const auto PaintSquare = [&](const FVector2D& Center, const float Side, const FLinearColor& Color, const int32 OnLayer)
	{
		const FVector2D Size(Side);
		FSlateDrawElement::MakeBox(Elements, OnLayer,
		                           Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size / 2.0)), Square,
		                           ESlateDrawEffect::None, Color);
	};
	for (int32 Index = 0; Index < M_Starts.Num(); ++Index)
	{
		const FVector2D Center = GetShare(M_Starts[Index]) * Geometry.GetLocalSize();
		PaintSquare(Center, StartSize + StartRim * 2.f, RimColor, Layer);
		PaintSquare(Center, StartSize, Colors[Index % Colors.Num()], Layer + 1);
	}
}
