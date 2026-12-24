// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMinimap.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCameraPawn.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPreview.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace WorldBuilderMinimapPrivate
{
	constexpr int32 PictureSize = 512;
	constexpr double SecondsBetweenPictures = 1.5;
	constexpr int32 CapturesPerPicture = 4;
	constexpr float ViewLineWidth = 1.5f;
	constexpr float StartMarkSize = 9.f;
	constexpr float PointMarkSize = 5.f;
	constexpr float StartMarkRim = 1.5f;
	const FLinearColor ViewColor(1.f, 0.85f, 0.35f);
	const FLinearColor RimColor(0.01f, 0.01f, 0.01f);
	const FLinearColor MirrorColor(0.55f, 0.95f, 1.f);
}

void UWorldBuilderMinimap::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	M_Picture = UKismetRenderingLibrary::CreateRenderTarget2D(this, WorldBuilderMinimapPrivate::PictureSize,
	                                                          WorldBuilderMinimapPrivate::PictureSize, RTF_RGBA8_SRGB);
	M_Brush.SetResourceObject(M_Picture);
	M_Brush.ImageSize = FVector2D(WorldBuilderMinimapPrivate::PictureSize);
	SetVisibility(ESlateVisibility::Visible);
	SetClipping(EWidgetClipping::ClipToBounds);
}

void UWorldBuilderMinimap::InitMinimap(UWorldBuilderEditor& Editor)
{
	M_Editor = &Editor;
	M_Editor->OnChanged.AddUObject(this, &UWorldBuilderMinimap::RequestPicture);
	MakeCamera();
}

void UWorldBuilderMinimap::NativeDestruct()
{
	if (IsValid(M_Editor))
	{
		M_Editor->OnChanged.RemoveAll(this);
	}
	if (IsValid(M_Camera))
	{
		M_Camera->Destroy();
	}
	Super::NativeDestruct();
}

bool UWorldBuilderMinimap::GetIsValidEditor() const
{
	if (IsValid(M_Editor))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Editor"), TEXT("GetIsValidEditor"), this);
	return false;
}

bool UWorldBuilderMinimap::GetIsValidCamera() const
{
	if (IsValid(M_Camera) && IsValid(M_Picture))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Camera"), TEXT("GetIsValidCamera"), this);
	return false;
}

// -------------------------------------------------------------------------------------------------------- Picture

void UWorldBuilderMinimap::MakeCamera()
{
	M_Camera = WorldBuilderPreview::SpawnCamera(*GetWorld());
	bM_IsPictureOld = true;
}

void UWorldBuilderMinimap::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (not GetIsValidEditor() || not M_Editor->GetIsReady() || M_Editor->GetIsInStroke())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (bM_IsPictureOld && Now >= M_NextPictureSeconds)
	{
		bM_IsPictureOld = false;
		M_NextPictureSeconds = Now + WorldBuilderMinimapPrivate::SecondsBetweenPictures;
		M_CapturesLeft = WorldBuilderMinimapPrivate::CapturesPerPicture;
	}
	if (M_CapturesLeft > 0)
	{
		--M_CapturesLeft;
		TakePicture();
	}
}

void UWorldBuilderMinimap::TakePicture()
{
	if (not GetIsValidCamera())
	{
		M_CapturesLeft = 0;
		return;
	}
	USceneCaptureComponent2D& Capture = *M_Camera->GetCaptureComponent2D();
	WorldBuilderPreview::SetUpCapture(Capture, *M_Picture, M_Editor->GetDocument()->Header.GetHalfExtentCm());
	Capture.HiddenComponents.Reset();
	Capture.HideComponent(M_Editor->GetStage()->GetLines());
	Capture.CaptureScene();
}

// -------------------------------------------------------------------------------------------------------- Drawing

FVector2D UWorldBuilderMinimap::GetPointOnWidget(const FVector2D& Position, const FVector2D& Size) const
{
	const double Extent = M_Editor->GetDocument()->Header.GetHalfExtentCm() * 2.0;
	constexpr double Middle = 0.5;
	return FVector2D(Position.Y / Extent + Middle, Middle - Position.X / Extent) * Size;
}

AWorldBuilderCameraPawn* UWorldBuilderMinimap::GetView() const
{
	const APlayerController* const Player = GetOwningPlayer();
	return IsValid(Player) ? Cast<AWorldBuilderCameraPawn>(Player->GetPawn()) : nullptr;
}

TArray<FVector2D> UWorldBuilderMinimap::FindSeenGround() const
{
	TArray<FVector2D> Corners;
	const APlayerController* const Player = GetOwningPlayer();
	const AWorldBuilderCameraPawn* const View = GetView();
	int32 Width = 0;
	int32 Height = 0;
	if (not IsValid(View))
	{
		return Corners;
	}
	Player->GetViewportSize(Width, Height);
	const double Farthest = M_Editor->GetDocument()->Header.GetHalfExtentCm() * 4.0;
	const FVector2D Screen(Width, Height);
	for (const FVector2D& Corner : {FVector2D(0.0, 0.0), FVector2D(1.0, 0.0), FVector2D(1.0, 1.0), FVector2D(0.0, 1.0)})
	{
		FVector Eye;
		FVector Direction;
		if (not Player->DeprojectScreenPositionToWorld(Corner.X * Screen.X, Corner.Y * Screen.Y, Eye, Direction))
		{
			return TArray<FVector2D>();
		}
		// A corner above the horizon sees no ground; the line then runs to the edge of the map.
		const double Down = -Direction.Z;
		const double Distance = Down > UE_KINDA_SMALL_NUMBER ? (Eye.Z - View->GetFocusZ()) / Down : Farthest;
		Corners.Add(FVector2D(Eye + Direction * FMath::Clamp(Distance, 0.0, Farthest)));
	}
	return Corners;
}

int32 UWorldBuilderMinimap::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
                                        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
                                        const int32 LayerId, const FWidgetStyle& InWidgetStyle,
                                        const bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle,
	                                       bParentEnabled);
	if (not IsValid(M_Editor) || not M_Editor->GetIsReady())
	{
		return Layer;
	}
	// A capture leaves its alpha undefined.
	FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1, AllottedGeometry.ToPaintGeometry(), &M_Brush,
	                           ESlateDrawEffect::IgnoreTextureAlpha);
	PaintMirrorLines(AllottedGeometry, OutDrawElements, Layer + 2);
	if (M_Editor->GetIsShown(EWorldBuilderLayer::Points))
	{
		PaintPoints(AllottedGeometry, OutDrawElements, Layer + 2);
	}
	if (M_Editor->GetIsShown(EWorldBuilderLayer::Starts))
	{
		PaintStarts(AllottedGeometry, OutDrawElements, Layer + 2);
	}
	PaintView(AllottedGeometry, OutDrawElements, Layer + 4);
	return Layer + 4;
}

void UWorldBuilderMinimap::PaintView(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer) const
{
	TArray<FVector2D> Points = FindSeenGround();
	if (Points.IsEmpty())
	{
		return;
	}
	const FVector2D Size = Geometry.GetLocalSize();
	for (FVector2D& Point : Points)
	{
		Point = GetPointOnWidget(Point, Size);
	}
	const FVector2D First = Points[0];
	Points.Add(First);
	FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None,
	                             WorldBuilderMinimapPrivate::ViewColor, true, WorldBuilderMinimapPrivate::ViewLineWidth);
}

void UWorldBuilderMinimap::PaintMirrorLines(const FGeometry& Geometry, FSlateWindowElementList& Elements,
                                            const int32 Layer) const
{
	constexpr double DashShare = 0.05;
	constexpr double StepShare = 0.09;
	if (not M_Editor->GetIsMirrorOn())
	{
		return;
	}
	const double Edge = M_Editor->GetDocument()->Header.GetHalfExtentCm();
	for (const FVector2D& Seam : WorldBuilderMirror::GetSeams(M_Editor->GetMirrorOptions()))
	{
		const double Length = Edge / Seam.GetAbsMax();
		for (double Along = -Length; Along < Length; Along += Edge * StepShare)
		{
			const TArray<FVector2D> Dash = {
				GetPointOnWidget(Seam * Along, Geometry.GetLocalSize()),
				GetPointOnWidget(Seam * FMath::Min(Along + Edge * DashShare, Length), Geometry.GetLocalSize())
			};
			FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Dash, ESlateDrawEffect::None,
			                             WorldBuilderMinimapPrivate::MirrorColor, true, WorldBuilderMinimapPrivate::ViewLineWidth);
		}
	}
}

void UWorldBuilderMinimap::PaintStarts(const FGeometry& Geometry, FSlateWindowElementList& Elements,
                                       const int32 Layer) const
{
	using namespace WorldBuilderMinimapPrivate;
	const TArray<FWorldBuilderStart>& Starts = M_Editor->GetDocument()->Header.Starts;
	for (int32 Index = 0; Index < Starts.Num(); ++Index)
	{
		PaintMark(Geometry, Elements, Layer, GetPointOnWidget(Starts[Index].Position, Geometry.GetLocalSize()), StartMarkSize,
		          M_Editor->GetStartColor(Index));
	}
}

void UWorldBuilderMinimap::PaintPoints(const FGeometry& Geometry, FSlateWindowElementList& Elements,
                                       const int32 Layer) const
{
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	if (Document.Header.Type == EWorldBuilderMapType::Skirmish)
	{
		return;
	}
	for (const FWorldBuilderPoint& Point : Document.Mission.Points)
	{
		PaintRegion(Geometry, Elements, Layer, Point);
		PaintMark(Geometry, Elements, Layer, GetPointOnWidget(Point.Position, Geometry.GetLocalSize()),
		          WorldBuilderMinimapPrivate::PointMarkSize, FWorldBuilderMissionEditor::GetPointColor());
	}
}

void UWorldBuilderMinimap::PaintRegion(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
                                       const FWorldBuilderPoint& Region) const
{
	if (not Region.GetIsRegion())
	{
		return;
	}
	const bool bIsCircle = Region.Shape == EWorldBuilderRegionShape::Circle;
	// A box is a circle with four corners, which lie further out than its sides.
	constexpr int32 CircleCorners = 24;
	constexpr int32 BoxCorners = 4;
	const int32 Corners = bIsCircle ? CircleCorners : BoxCorners;
	TArray<FVector2D> Outline;
	for (int32 Corner = 0; Corner <= Corners; ++Corner)
	{
		const double Angle = UE_DOUBLE_TWO_PI * (Corner + 0.5) / Corners;
		const FVector2D Direction = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (bIsCircle ? 1.0 : UE_DOUBLE_SQRT_2);
		Outline.Add(GetPointOnWidget(Region.Position + Direction * Region.HalfSize, Geometry.GetLocalSize()));
	}
	FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Outline, ESlateDrawEffect::None,
	                             FWorldBuilderMissionEditor::GetPointColor(), true, WorldBuilderMinimapPrivate::ViewLineWidth);
}

void UWorldBuilderMinimap::PaintMark(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
                                     const FVector2D& Center, const float Side, const FLinearColor& Color)
{
	using namespace WorldBuilderMinimapPrivate;
	const auto PaintSquare = [&](const FVector2D& Size, const FLinearColor& SquareColor, const int32 OnLayer)
	{
		FSlateDrawElement::MakeBox(Elements, OnLayer,
		                           Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size / 2.0)),
		                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, SquareColor);
	};
	PaintSquare(FVector2D(Side + StartMarkRim * 2.f), RimColor, Layer);
	PaintSquare(FVector2D(Side), Color, Layer + 1);
}

// ---------------------------------------------------------------------------------------------------------- Mouse

void UWorldBuilderMinimap::MoveView(const FGeometry& Geometry, const FVector2D& ScreenPosition) const
{
	AWorldBuilderCameraPawn* const View = GetView();
	const FVector2D Size = Geometry.GetLocalSize();
	if (not IsValid(View) || not GetIsValidEditor() || Size.GetMin() <= 0.0)
	{
		return;
	}
	const FVector2D Share = Geometry.AbsoluteToLocal(ScreenPosition) / Size;
	const double Extent = M_Editor->GetDocument()->Header.GetHalfExtentCm() * 2.0;
	constexpr double Middle = 0.5;
	View->LookAt(FVector2D(Middle - Share.Y, Share.X - Middle) * Extent);
}

FReply UWorldBuilderMinimap::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	MoveView(InGeometry, InMouseEvent.GetScreenSpacePosition());
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UWorldBuilderMinimap::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (not HasMouseCapture())
	{
		return FReply::Unhandled();
	}
	MoveView(InGeometry, InMouseEvent.GetScreenSpacePosition());
	return FReply::Handled();
}

FReply UWorldBuilderMinimap::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
}
