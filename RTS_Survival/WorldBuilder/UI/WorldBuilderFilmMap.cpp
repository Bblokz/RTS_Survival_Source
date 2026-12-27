// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmMap.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "WorldBuilderTimeline.h"

namespace WorldBuilderFilmMapPrivate
{
	constexpr double MarkSize = 22.0;
	constexpr double SmallMarkSize = 14.0;
	constexpr double GrabPixels = 14.0;
	constexpr double LeastLookLength = 22.0;
	// Of the distance, to each side.
	constexpr double LookWidth = 0.45;
	constexpr double LeastMovePixels = 3.0;
	constexpr float PathWidth = 1.5f;
	constexpr float ChosenPathWidth = 2.5f;
	constexpr int32 NumberSize = 9;
	constexpr double Middle = 0.5;
	const FLinearColor ChosenColor = FLinearColor::FromSRGBColor(FColor(0xff, 0xd2, 0x3f));
	const FLinearColor CameraColor = FLinearColor::FromSRGBColor(FColor(0x9c, 0xc8, 0xf0));
	const FLinearColor DarkColor = FLinearColor::FromSRGBColor(FColor(0x14, 0x22, 0x30));

	/** A round plate with a rim. */
	FSlateBrush MakePlate(const FLinearColor& Fill, const FLinearColor& Rim)
	{
		constexpr float RimWidth = 1.5f;
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(FSlateColor(Rim), RimWidth);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
		return Brush;
	}

	FString GetLabel(const FWorldBuilderMission& Mission, const FWorldBuilderFilmHandle& Handle)
	{
		if (Handle.Kind == EWorldBuilderFilmHandle::Effect)
		{
			return FString();
		}
		const FString Number = FString::FromInt(WorldBuilderShots::GetNumberInFilm(Mission.Shots, Handle.Item.Index));
		switch (Handle.Kind)
		{
		case EWorldBuilderFilmHandle::ShotStart: return Number + TEXT("a");
		case EWorldBuilderFilmHandle::ShotEnd: return Number + TEXT("b");
		default: return Number;
		}
	}
}

void UWorldBuilderFilmMap::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Visible);
	SetClipping(EWidgetClipping::ClipToBounds);
}

void UWorldBuilderFilmMap::InitMap(UWorldBuilderEditor& Editor, UTextureRenderTarget2D* const Picture)
{
	M_Editor = &Editor;
	M_Brush.SetResourceObject(Picture);
}

bool UWorldBuilderFilmMap::GetIsReady() const
{
	return IsValid(M_Editor) && M_Editor->GetIsReady();
}

double UWorldBuilderFilmMap::GetExtentCm() const
{
	return M_Editor->GetDocument()->Header.GetHalfExtentCm() * 2.0;
}

FVector2D UWorldBuilderFilmMap::GetOnWidget(const FVector2D& Place, const FVector2D& Size) const
{
	using namespace WorldBuilderFilmMapPrivate;
	return FVector2D(Place.Y / GetExtentCm() + Middle, Middle - Place.X / GetExtentCm()) * Size;
}

FVector2D UWorldBuilderFilmMap::GetOnMap(const FVector2D& OnWidget, const FVector2D& Size) const
{
	using namespace WorldBuilderFilmMapPrivate;
	const FVector2D Share = OnWidget / FVector2D(FMath::Max(Size.X, 1.0), FMath::Max(Size.Y, 1.0));
	return FVector2D(Middle - Share.Y, Share.X - Middle) * GetExtentCm();
}

// -------------------------------------------------------------------------------------------------------- Drawing

int32 UWorldBuilderFilmMap::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                                        FSlateWindowElementList& OutDrawElements, const int32 LayerId, const FWidgetStyle& InWidgetStyle,
                                        const bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (not GetIsReady())
	{
		return Layer;
	}
	// A capture leaves its alpha undefined.
	FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1, AllottedGeometry.ToPaintGeometry(), &M_Brush, ESlateDrawEffect::IgnoreTextureAlpha);
	PaintPaths(AllottedGeometry, OutDrawElements, Layer + 2);
	const FWorldBuilderFilmEditor& Film = M_Editor->GetMission().GetFilms();
	int32 Top = Layer + 3;
	for (const FWorldBuilderFilmHandle& Handle : WorldBuilderFilmHandles::List(M_Editor->GetDocument()->Mission, Film.GetFilm(), Film.GetSelected()))
	{
		PaintLook(AllottedGeometry, OutDrawElements, Top, Handle);
		PaintHandle(AllottedGeometry, OutDrawElements, Top + 1, Handle);
		Top += 3;
	}
	return Top;
}

void UWorldBuilderFilmMap::PaintPaths(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer) const
{
	using namespace WorldBuilderFilmMapPrivate;
	const FWorldBuilderFilmEditor& Film = M_Editor->GetMission().GetFilms();
	const TArray<FWorldBuilderShot>& Shots = M_Editor->GetDocument()->Mission.Shots;
	const FVector2D Size(Geometry.GetLocalSize());
	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		if (Shots[Index].Flight != Film.GetFilm())
		{
			continue;
		}
		const bool bIsChosen = Film.GetSelected() == FWorldBuilderFilmItem{EWorldBuilderFilmItem::Shot, Index};
		const TArray<FVector2D> Way = {GetOnWidget(WorldBuilderShots::GetStartView(Shots[Index]).Focus, Size),
			GetOnWidget(WorldBuilderShots::GetEndView(Shots[Index]).Focus, Size)};
		constexpr bool bIsSmooth = true;
		FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Way, ESlateDrawEffect::None,
		                             bIsChosen ? ChosenColor : CameraColor, bIsSmooth, bIsChosen ? ChosenPathWidth : PathWidth);
	}
}

void UWorldBuilderFilmMap::PaintLook(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
                                     const FWorldBuilderFilmHandle& Handle) const
{
	using namespace WorldBuilderFilmMapPrivate;
	const bool bIsChosen = Handle.Item == M_Editor->GetMission().GetFilms().GetSelected();
	if (not bIsChosen || Handle.Kind == EWorldBuilderFilmHandle::Effect)
	{
		return;
	}
	const FWorldBuilderShot& Shot = M_Editor->GetDocument()->Mission.Shots[Handle.Item.Index];
	const FWorldBuilderView View = Handle.Kind == EWorldBuilderFilmHandle::ShotEnd ? WorldBuilderShots::GetEndView(Shot) : WorldBuilderShots::GetStartView(Shot);
	const FVector2D Size(Geometry.GetLocalSize());
	const FVector2D Focus = GetOnWidget(Handle.Place, Size);
	const double AwayCm = View.DistanceCm * FMath::Cos(FMath::DegreesToRadians(View.Pitch));
	const double Away = FMath::Max(AwayCm / GetExtentCm() * Size.X, LeastLookLength);
	// North is up here and along X on the map, so the same angle turns the same way.
	const FVector2D Eye = Focus + FVector2D(0.0, Away).GetRotated(View.Yaw);
	const FVector2D Side = FVector2D(Away * LookWidth, 0.0).GetRotated(View.Yaw);
	const TArray<FVector2D> Wedge = {Focus - Side, Eye, Focus + Side, Focus - Side};
	constexpr bool bIsSmooth = true;
	FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Wedge, ESlateDrawEffect::None, ChosenColor, bIsSmooth, PathWidth);
}

void UWorldBuilderFilmMap::PaintHandle(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
                                       const FWorldBuilderFilmHandle& Handle) const
{
	using namespace WorldBuilderFilmMapPrivate;
	const bool bIsChosen = Handle.Item == M_Editor->GetMission().GetFilms().GetSelected();
	const bool bIsEffect = Handle.Kind == EWorldBuilderFilmHandle::Effect;
	const FVector2D Center = GetOnWidget(Handle.Place, FVector2D(Geometry.GetLocalSize()));
	const FLinearColor Fill = bIsEffect ? UWorldBuilderTimeline::GetTrackColor(EWorldBuilderFilmTrack::World) : bIsChosen ? ChosenColor : DarkColor;
	const FSlateBrush Plate = MakePlate(Fill, bIsChosen ? (bIsEffect ? ChosenColor : DarkColor) : CameraColor);
	const FString Label = GetLabel(M_Editor->GetDocument()->Mission, Handle);
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", NumberSize);
	const FVector2D TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Label, Font);
	constexpr double SideRoom = 8.0;
	const FVector2D PlateSize = bIsEffect ? FVector2D(SmallMarkSize) : FVector2D(FMath::Max(MarkSize, TextSize.X + SideRoom), MarkSize);
	FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(PlateSize, FSlateLayoutTransform(Center - PlateSize / 2.0)), &Plate,
	                           ESlateDrawEffect::None, Plate.TintColor.GetSpecifiedColor());
	FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(Center - TextSize / 2.0)), Label,
	                            Font, ESlateDrawEffect::None, bIsChosen ? DarkColor : FLinearColor::White);
}

// ---------------------------------------------------------------------------------------------------------- Mouse

FReply UWorldBuilderFilmMap::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	using namespace WorldBuilderFilmMapPrivate;
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || not GetIsReady())
	{
		return FReply::Handled();
	}
	const FVector2D Size(InGeometry.GetLocalSize());
	const FVector2D Place = GetOnMap(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()), Size);
	const FWorldBuilderFilmEditor& Film = M_Editor->GetMission().GetFilms();
	const double Radius = GrabPixels * GetExtentCm() / FMath::Max(Size.X, 1.0);
	const TOptional<FWorldBuilderFilmHandle> Found = WorldBuilderFilmHandles::FindNear(
		WorldBuilderFilmHandles::List(M_Editor->GetDocument()->Mission, Film.GetFilm(), Film.GetSelected()), Film.GetSelected(), Place, Radius);
	bM_IsLooking = not Found.IsSet();
	if (Found.IsSet())
	{
		M_Held = WorldBuilderFilmHandles::Grab(*Found, InMouseEvent.IsShiftDown());
		M_Offset = Found->Place - Place;
		bM_HasMoved = false;
		if (OnPick)
		{
			OnPick(*M_Held);
		}
	}
	else if (OnLook)
	{
		OnLook(Place);
	}
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UWorldBuilderFilmMap::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (not HasMouseCapture() || not GetIsReady())
	{
		return FReply::Unhandled();
	}
	const FVector2D Size(InGeometry.GetLocalSize());
	const FVector2D Place = GetOnMap(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()), Size);
	if (bM_IsLooking && OnLook)
	{
		OnLook(Place);
	}
	if (not M_Held.IsSet())
	{
		return FReply::Handled();
	}
	const double Moved = FVector2D::Distance(GetOnWidget(Place + M_Offset, Size), GetOnWidget(M_Held->Place, Size));
	bM_HasMoved = bM_HasMoved || Moved >= WorldBuilderFilmMapPrivate::LeastMovePixels;
	if (bM_HasMoved)
	{
		constexpr bool bIsFinal = false;
		MoveHeld(Place + M_Offset, bIsFinal);
	}
	return FReply::Handled();
}

void UWorldBuilderFilmMap::MoveHeld(const FVector2D& Place, const bool bIsFinal)
{
	FWorldBuilderFilmHandle Moved = *M_Held;
	Moved.Place = Place;
	WorldBuilderFilmHandles::Move(M_Editor->GetMission().GetFilms(), Moved, Place, GetExtentCm() / 2.0, bIsFinal);
	if (OnMoved)
	{
		OnMoved(Moved);
	}
}

void UWorldBuilderFilmMap::CancelDrag()
{
	if (M_Held.IsSet() && bM_HasMoved && GetIsReady())
	{
		constexpr bool bIsFinal = true;
		MoveHeld(M_Held->Place, bIsFinal);
	}
	M_Held.Reset();
	bM_IsLooking = false;
}

FReply UWorldBuilderFilmMap::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (not HasMouseCapture())
	{
		return FReply::Handled();
	}
	if (M_Held.IsSet() && bM_HasMoved && GetIsReady())
	{
		M_Editor->GetMission().FinishEdit();
	}
	M_Held.Reset();
	bM_IsLooking = false;
	return FReply::Handled().ReleaseMouseCapture();
}

void UWorldBuilderFilmMap::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
	if (M_Held.IsSet() && bM_HasMoved && GetIsReady())
	{
		M_Editor->GetMission().FinishEdit();
	}
	M_Held.Reset();
	bM_IsLooking = false;
}
