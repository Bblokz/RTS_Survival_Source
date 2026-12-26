// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPictureFrame.h"

#include "Engine/LocalPlayer.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace WorldBuilderPictureFramePrivate
{
	constexpr double RimWidth = 2.0;
	constexpr double EdgeWidth = 6.0;
	const FLinearColor BackColor = FLinearColor::FromSRGBColor(FColor(0x12, 0x15, 0x18));
	const FLinearColor EdgeColor = FLinearColor::FromSRGBColor(FColor(0x05, 0x06, 0x07));
	const FLinearColor RimColor = FLinearColor::FromSRGBColor(FColor(0x5a, 0x5d, 0x57));
	const FLinearColor FilmColor = FLinearColor::FromSRGBColor(FColor(0xff, 0xd2, 0x3f));

	/** Draws everything between an outer and an inner box. */
	void PaintAround(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer, const FBox2D& Outer,
	                 const FBox2D& Inner, const FLinearColor& Color)
	{
		const FBox2D Sides[] = {
			FBox2D(Outer.Min, FVector2D(Outer.Max.X, Inner.Min.Y)), FBox2D(FVector2D(Outer.Min.X, Inner.Max.Y), Outer.Max),
			FBox2D(FVector2D(Outer.Min.X, Inner.Min.Y), FVector2D(Inner.Min.X, Inner.Max.Y)),
			FBox2D(FVector2D(Inner.Max.X, Inner.Min.Y), FVector2D(Outer.Max.X, Inner.Max.Y))
		};
		for (const FBox2D& Side : Sides)
		{
			FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Side.GetSize(), FSlateLayoutTransform(Side.Min)),
			                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
		}
	}
}

FWorldBuilderScreenPart FWorldBuilderScreenPart::Fit(const FVector2D& Corner, const FVector2D& Room, const FVector2D& Screen)
{
	FWorldBuilderScreenPart Part;
	if (Screen.GetMin() <= 0.0 || Room.GetMin() <= 0.0)
	{
		return Part;
	}
	const double Share = FMath::Min((Room / Screen).GetMin(), 1.0);
	Part.Size = FVector2D(Share);
	constexpr double Middle = 0.5;
	Part.Origin = (Corner + (Room - Screen * Share) * Middle) / Screen;
	return Part;
}

void UWorldBuilderPictureFrame::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UWorldBuilderPictureFrame::InitFrame(const FMargin& Margins)
{
	M_Margins = Margins;
}

void UWorldBuilderPictureFrame::UpdatePicture()
{
	ULocalPlayer* const Player = GetOwningLocalPlayer();
	const FVector2D Screen(GetCachedGeometry().GetLocalSize());
	if (not IsValid(Player) || Screen.GetMin() <= 0.0)
	{
		return;
	}
	const FVector2D Corner(M_Margins.Left, M_Margins.Top);
	const FVector2D Room = Screen - Corner - FVector2D(M_Margins.Right, M_Margins.Bottom);
	const FWorldBuilderScreenPart Part = FWorldBuilderScreenPart::Fit(Corner, Room, Screen);
	M_Picture = FBox2D(Part.Origin * Screen, (Part.Origin + Part.Size) * Screen);
	Player->Origin = Part.Origin;
	Player->Size = Part.Size;
}

void UWorldBuilderPictureFrame::Restore()
{
	Restore(GetOwningLocalPlayer());
}

void UWorldBuilderPictureFrame::Restore(ULocalPlayer* const Player)
{
	if (IsValid(Player))
	{
		Player->Origin = FVector2D::ZeroVector;
		Player->Size = FVector2D::UnitVector;
	}
}

void UWorldBuilderPictureFrame::NativeDestruct()
{
	Restore();
	Super::NativeDestruct();
}

bool UWorldBuilderPictureFrame::GetIsOnPicture(const FVector2D& ScreenPosition) const
{
	return M_Picture.IsInside(GetCachedGeometry().AbsoluteToLocal(ScreenPosition));
}

int32 UWorldBuilderPictureFrame::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                                             FSlateWindowElementList& OutDrawElements, const int32 LayerId,
                                             const FWidgetStyle& InWidgetStyle, const bool bParentEnabled) const
{
	using namespace WorldBuilderPictureFramePrivate;
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FBox2D Whole(FVector2D::ZeroVector, FVector2D(AllottedGeometry.GetLocalSize()));
	const FBox2D Rim = M_Picture.ExpandBy(RimWidth);
	const FBox2D Edge = Rim.ExpandBy(EdgeWidth);
	PaintAround(AllottedGeometry, OutDrawElements, Layer + 1, Whole, Edge, BackColor);
	PaintAround(AllottedGeometry, OutDrawElements, Layer + 1, Edge, Rim, EdgeColor);
	PaintAround(AllottedGeometry, OutDrawElements, Layer + 1, Rim, M_Picture, bM_ShowsFilm ? FilmColor : RimColor);
	return Layer + 1;
}
