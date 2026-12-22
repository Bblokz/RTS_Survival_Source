// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MiniMapObjectiveAreaSubsystem.h"

#include "Components/Image.h"
#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Actor.h"
#include "Layout/Clipping.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "W_MiniMap.h"

namespace MiniMapAreaPrivate
{
	constexpr float DotDiameter = 5.f;
	constexpr float DotBorder = 1.f;
	constexpr int32 LayerCount = 5;

	struct FAreaCanvas
	{
		const AFowManager& Fog;
		const FGeometry& Image;
		const FGeometry& Widget;
		FSlateWindowElementList& Elements;
		const FSlateFontInfo& Font;
		const FSlateFontMeasure& Measure;
		int32 Layer;
		float Scale;
		float Angle;

		bool Project(const FVector& Location, FVector2D& Point) const
		{
			FVector2D UV;
			if (not Fog.GetMiniMapUVFromWorldLocation(Location, UV))
			{
				return false;
			}
			Point = Widget.AbsoluteToLocal(Image.LocalToAbsolute(UV * Image.GetLocalSize()));
			return true;
		}
	};

	// Find the nearest clear row for the label, expanding the box symmetrically around it.
	double ClearRow(TArray<double>& Rows, const double Desired, const double Clearance)
	{
		Rows.Sort();
		double Below = Desired;
		double Above = Desired;
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			const double Forward = Rows[Index];
			const double Backward = Rows[Rows.Num() - 1 - Index];
			if (FMath::Abs(Forward - Below) < Clearance)
			{
				Below = Forward + Clearance;
			}
			if (FMath::Abs(Backward - Above) < Clearance)
			{
				Above = Backward - Clearance;
			}
		}
		return Below - Desired < Desired - Above ? Below : Above;
	}

	TArray<FVector2f> RoundedBox(const FVector2D& Center, const FVector2D& Extent, const float Angle,
	                            const double Radius)
	{
		constexpr int32 ArcSteps = 6;
		constexpr double QuarterTurn = 90.;
		const FVector2D Corners[] =
		{
			FVector2D(1, 1), FVector2D(-1, 1), FVector2D(-1, -1), FVector2D(1, -1)
		};
		TArray<FVector2f> Points;
		for (int32 Corner = 0; Corner < static_cast<int32>(UE_ARRAY_COUNT(Corners)); ++Corner)
		{
			const FVector2D Origin = Corners[Corner] * (Extent - FVector2D(Radius, Radius));
			for (int32 Step = 0; Step <= ArcSteps; ++Step)
			{
				const double Degrees = QuarterTurn * (Corner + static_cast<double>(Step) / ArcSteps);
				const FVector2D Offset = Origin + FVector2D(Radius, 0).GetRotated(Degrees);
				Points.Add(FVector2f(Center + Offset.GetRotated(-Angle)));
			}
		}
		const FVector2f Start = Points[0];
		Points.Add(Start);
		return Points;
	}

	void DrawFrame(const FAreaCanvas& Canvas, const FMiniMapObjectiveAreaStyle& Style,
	               const FVector2D& Center, const FVector2D& Extent, const FVector2D& TextSize)
	{
		constexpr float CornerRadius = 6.f;
		constexpr float LineWidth = 2.f;
		constexpr float BorderWidth = 5.f;
		TArray<FVector2f> Path = RoundedBox(Center, Extent, Canvas.Angle, CornerRadius * Canvas.Scale);
		const FPaintGeometry Geometry = Canvas.Widget.ToPaintGeometry();
		if (Style.BorderColor.A > 0.f)
		{
			FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.Layer + 1, Geometry, Path,
				ESlateDrawEffect::None, Style.BorderColor, true, BorderWidth * Canvas.Scale);
		}
		FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.Layer + 2, Geometry, MoveTemp(Path),
			ESlateDrawEffect::None, Style.LineColor, true, LineWidth * Canvas.Scale);
		const FPaintGeometry TextGeometry = Canvas.Widget.ToPaintGeometry(TextSize,
			FSlateLayoutTransform(Center - TextSize * 0.5),
			FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(-Canvas.Angle))));
		FSlateDrawElement::MakeText(Canvas.Elements, Canvas.Layer + 3, TextGeometry, Style.Label,
			Canvas.Font, ESlateDrawEffect::None, FLinearColor::White);
	}

	void LayoutArea(const FAreaCanvas& Canvas, const FMiniMapObjectiveArea& Area, TArray<FVector2D>& Dots)
	{
		FBox2D Bounds(ForceInit);
		TArray<double> Rows;
		for (const FVector& Location : Area.InitialLocations)
		{
			FVector2D Point;
			if (Canvas.Project(Location, Point))
			{
				const FVector2D Upright = Point.GetRotated(Canvas.Angle);
				Bounds += Upright;
				Rows.Add(Upright.Y);
			}
		}
		for (const TWeakObjectPtr<AActor>& Target : Area.LiveTargets)
		{
			FVector2D Point;
			if (Target.IsValid() && Canvas.Project(Target->GetActorLocation(), Point))
			{
				Dots.Add(Point);
				Bounds += Point.GetRotated(Canvas.Angle);
			}
		}
		if (Dots.IsEmpty())
		{
			return;
		}

		constexpr double Padding = 8.;
		const FVector2D TextSize = Canvas.Measure.Measure(Area.Style.Label, Canvas.Font);
		const FVector2D HalfText = TextSize * 0.5;
		FVector2D Center = Bounds.GetCenter();
		Center.Y = ClearRow(Rows, Center.Y, HalfText.Y + DotDiameter * Canvas.Scale);
		const FVector2D Extent(FMath::Max(HalfText.X, Bounds.GetExtent().X) + Padding * Canvas.Scale,
			FMath::Max3(HalfText.Y, Bounds.Max.Y - Center.Y, Center.Y - Bounds.Min.Y) + Padding * Canvas.Scale);
		DrawFrame(Canvas, Area.Style, Center.GetRotated(-Canvas.Angle), Extent, TextSize);
	}
}

int32 UW_MiniMap::DrawObjectiveAreas(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements,
                                    const int32 LayerId) const
{
	using namespace MiniMapAreaPrivate;
	const UWorld* const World = GetWorld();
	const auto* const Areas = IsValid(World) ? World->GetSubsystem<UMiniMapObjectiveAreaSubsystem>() : nullptr;
	if (not IsValid(Areas) || Areas->GetAreas().IsEmpty() || not FSlateApplication::IsInitialized())
	{
		return LayerId;
	}
	const AFowManager* const Fog = GetIsValidFowManager();
	const UImage* const Image = GetIsValidMiniMapImg();
	FSlateRenderer* const Renderer = FSlateApplication::Get().GetRenderer();
	if (not IsValid(Fog) || not IsValid(Image) || not Renderer)
	{
		return LayerId;
	}

	constexpr float TacticalScale = 1.5f;
	constexpr float FontSize = 9.f;
	constexpr int32 OutlineSize = 1;
	const float Scale = bM_IsTacticalMapView ? TacticalScale : 1.f;
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(FName(TEXT("Bold")), FontSize * Scale,
		FFontOutlineSettings(OutlineSize));
	const TSharedRef<FSlateFontMeasure> Measure = Renderer->GetFontMeasureService();
	const FAreaCanvas Canvas{*Fog, Image->GetPaintSpaceGeometry(), AllottedGeometry, OutDrawElements,
		Font, *Measure, LayerId, Scale, GetRenderTransformAngle()};
	OutDrawElements.PushClip(FSlateClippingZone(Canvas.Image));
	for (const auto& Entry : Areas->GetAreas())
	{
		if (not Entry.Key.IsValid())
		{
			continue;
		}
		TArray<FVector2D> Dots;
		LayoutArea(Canvas, Entry.Value, Dots);
		for (const FVector2D& Point : Dots)
		{
			DrawMiniMapDisc(Point, (DotDiameter + 2.f * DotBorder) * Scale, FLinearColor::Black,
				AllottedGeometry, OutDrawElements, LayerId + LayerCount - 1);
			DrawMiniMapDisc(Point, DotDiameter * Scale, FLinearColor::Red,
				AllottedGeometry, OutDrawElements, LayerId + LayerCount);
		}
	}
	OutDrawElements.PopClip();
	return LayerId + LayerCount;
}
