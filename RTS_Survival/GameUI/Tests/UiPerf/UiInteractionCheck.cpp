// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UiInteractionCheck.h"

#include "Blueprint/UserWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Layout/Children.h"
#include "Layout/WidgetPath.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "Slate/SObjectWidget.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSUiInteraction, Log, All);

namespace UiInteractionCheckConstants
{
	const FName ButtonType(TEXT("SButton"));
	const FName ObjectWidgetType(TEXT("SObjectWidget"));
	constexpr int32 HitTestGridPixels = 16;
	constexpr int32 MaxLoggedDifferences = 12;
	// Long enough for the hover light sweeps and fades to end, so both variants show the same moment.
	constexpr double HoverSeconds = 1.0;
	constexpr double AfterShotSeconds = 0.15;
	// Over the world, away from the HUD: the hit test comparison must not depend on what is hovered.
	const FVector2D NeutralPositionShare(0.45, 0.35);
}

void FUiInteractionCheck::BeginState(const FString& StateName, const FString& OutputDirectory, UWorld* const World)
{
	M_StateName = StateName;
	M_OutputDirectory = OutputDirectory;
	M_Targets.Reset();
	M_ReferenceHits.Reset();
	bM_HasReferenceHits = false;
	if (const UGameViewportClient* const Viewport = IsValid(World) ? World->GetGameViewport() : nullptr)
	{
		FVector2D ViewportSize;
		Viewport->GetViewportSize(ViewportSize);
		M_ScreenSize = ViewportSize.IntPoint();
	}
	for (TObjectIterator<UMainGameUI> It; It; ++It)
	{
		const TSharedPtr<SWidget> Hud = It->GetWorld() == World && not It->IsTemplate() ? It->GetCachedWidget() : nullptr;
		if (Hud.IsValid())
		{
			CollectButtons(*Hud, FString());
		}
	}
	UE_LOG(LogRTSUiInteraction, Display, TEXT("UIPERF hover state=%s buttons=%d"), *M_StateName, M_Targets.Num());
}

void FUiInteractionCheck::CollectButtons(SWidget& Widget, const FString& Owner)
{
	const EVisibility Visibility = Widget.GetVisibility();
	if (not Visibility.IsVisible())
	{
		return;
	}
	FString ChildOwner = Owner;
	if (Widget.GetType() == UiInteractionCheckConstants::ObjectWidgetType)
	{
		const UUserWidget* const UserWidget = static_cast<SObjectWidget&>(Widget).GetWidgetObject();
		ChildOwner = IsValid(UserWidget) ? UserWidget->GetName() : Owner;
	}
	const FGeometry& Geometry = Widget.GetTickSpaceGeometry();
	const FVector2D Centre(Geometry.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)));
	const bool bIsOnScreen = Centre.X >= 0.0 && Centre.Y >= 0.0 && Centre.X < M_ScreenSize.X && Centre.Y < M_ScreenSize.Y;
	if (Widget.GetType() == UiInteractionCheckConstants::ButtonType && Visibility.IsHitTestVisible() && bIsOnScreen
		&& not FVector2D(Geometry.GetLocalSize()).IsNearlyZero())
	{
		M_Targets.Add({Widget.AsShared(), ChildOwner});
	}
#if WITH_SLATE_DEBUGGING
	FChildren* const Children = Widget.Debug_GetChildrenForReflector();
#else
	FChildren* const Children = Widget.GetChildren();
#endif
	for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
	{
		CollectButtons(Children->GetChildAt(Index).Get(), ChildOwner);
	}
}

void FUiInteractionCheck::BeginVariant(const FString& VariantName)
{
	M_VariantName = VariantName;
	M_TargetIndex = INDEX_NONE;
	M_TargetStartSeconds = FPlatformTime::Seconds();
	bM_HasShotTarget = false;
	MoveCursorTo(FVector2D(M_ScreenSize) * UiInteractionCheckConstants::NeutralPositionShare);
}

bool FUiInteractionCheck::TickVariant()
{
	const double Seconds = FPlatformTime::Seconds() - M_TargetStartSeconds;
	if (Seconds < UiInteractionCheckConstants::HoverSeconds)
	{
		return true;
	}
	if (not bM_HasShotTarget)
	{
		bM_HasShotTarget = true;
		if (M_TargetIndex == INDEX_NONE)
		{
			CompareHitTest();
		}
		ShootTarget();
		return true;
	}
	if (Seconds < UiInteractionCheckConstants::HoverSeconds + UiInteractionCheckConstants::AfterShotSeconds)
	{
		return true;
	}
	++M_TargetIndex;
	M_TargetStartSeconds = FPlatformTime::Seconds();
	bM_HasShotTarget = false;
	if (M_Targets.IsValidIndex(M_TargetIndex))
	{
		HoverTarget();
		return true;
	}
	MoveCursorTo(FVector2D(M_ScreenSize) * UiInteractionCheckConstants::NeutralPositionShare);
	return false;
}

void FUiInteractionCheck::CompareHitTest()
{
	using namespace UiInteractionCheckConstants;
	FSlateApplication& SlateApplication = FSlateApplication::Get();
	const TArray<TSharedRef<SWindow>> Windows = SlateApplication.GetInteractiveTopLevelWindows();
	const int32 UserIndex = SlateApplication.GetUserIndexForMouse();
	int32 PointIndex = 0;
	int32 Differences = 0;
	TSet<const SWidget*> HitWidgets;
	for (int32 Y = HitTestGridPixels / 2; Y < M_ScreenSize.Y; Y += HitTestGridPixels)
	{
		for (int32 X = HitTestGridPixels / 2; X < M_ScreenSize.X; X += HitTestGridPixels, ++PointIndex)
		{
			const FWidgetPath Path = SlateApplication.LocateWindowUnderMouse(FVector2D(X, Y), Windows, false, UserIndex);
			const TSharedPtr<SWidget> Hit = Path.IsValid() ? Path.GetLastWidget().ToSharedPtr() : nullptr;
			HitWidgets.Add(Hit.Get());
			if (not bM_HasReferenceHits)
			{
				M_ReferenceHits.Add(Hit);
				continue;
			}
			const TSharedPtr<SWidget> Reference = M_ReferenceHits[PointIndex].Pin();
			if (Reference == Hit)
			{
				continue;
			}
			++Differences;
			if (Differences <= MaxLoggedDifferences)
			{
				UE_LOG(LogRTSUiInteraction, Display, TEXT("UIPERF hit differs state=%s variant=%s at %d,%d: %s -> %s"),
				       *M_StateName, *M_VariantName, X, Y, Reference ? *Reference->ToString() : TEXT("none"),
				       Hit ? *Hit->ToString() : TEXT("none"));
			}
		}
	}
	bM_HasReferenceHits = true;
	UE_LOG(LogRTSUiInteraction, Display, TEXT("UIPERF hit test state=%s variant=%s points=%d widgets=%d different=%d"),
	       *M_StateName, *M_VariantName, PointIndex, HitWidgets.Num(), Differences);
}

void FUiInteractionCheck::HoverTarget() const
{
	if (const TSharedPtr<SWidget> Button = M_Targets[M_TargetIndex].Button.Pin())
	{
		MoveCursorTo(FVector2D(Button->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5))));
	}
}

void FUiInteractionCheck::ShootTarget() const
{
	const bool bIsTarget = M_Targets.IsValidIndex(M_TargetIndex);
	const TSharedPtr<SWidget> Button = bIsTarget ? M_Targets[M_TargetIndex].Button.Pin() : nullptr;
	FScreenshotRequest::RequestScreenshot(
		M_OutputDirectory / TEXT("hover") / FString::Printf(TEXT("%s_%03d_%s.png"), *M_StateName, M_TargetIndex + 1,
		                                                    *M_VariantName), true, false);
	if (bIsTarget)
	{
		UE_LOG(LogRTSUiInteraction, Display, TEXT("UIPERF hovered state=%s variant=%s button=%03d hovered=%d owner=%s"),
		       *M_StateName, *M_VariantName, M_TargetIndex + 1, Button.IsValid() && Button->IsHovered() ? 1 : 0,
		       *M_Targets[M_TargetIndex].Name);
	}
}

void FUiInteractionCheck::MoveCursorTo(const FVector2D& Position)
{
	FSlateApplication& SlateApplication = FSlateApplication::Get();
	const FVector2D LastPosition = SlateApplication.GetCursorPos();
	SlateApplication.SetCursorPos(Position);
	const FPointerEvent MouseMove(
		SlateApplication.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, Position, LastPosition,
		TSet<FKey>(), EKeys::Invalid, 0, SlateApplication.GetModifierKeys());
	SlateApplication.ProcessMouseMoveEvent(MouseMove);
}
