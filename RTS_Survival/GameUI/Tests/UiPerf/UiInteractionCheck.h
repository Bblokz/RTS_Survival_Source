// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class SWidget;
class UWorld;

/**
 * @brief Checks that a UI optimisation changes nothing for the mouse, while the UI snapshot tool holds a HUD state.
 * For every variant it hovers each HUD button in turn and takes a screenshot, and records which widget is under the
 * cursor on a grid over the whole screen. A stale hover look or a wrong click area shows up as a difference between the
 * variants. Part of FUiPerfRecorder (-UiPerfHoverSweep); compare the screenshots with ui_perf_hover.py.
 */
class FUiInteractionCheck
{
public:
	void BeginState(const FString& StateName, const FString& OutputDirectory, UWorld* World);
	void BeginVariant(const FString& VariantName);

	/** @return Whether the variant still needs frames. Call once per frame. */
	bool TickVariant();

private:
	struct FHoverTarget
	{
		TWeakPtr<SWidget> Button;
		FString Name;
	};

	TArray<FHoverTarget> M_Targets;
	TArray<TWeakPtr<SWidget>> M_ReferenceHits;
	FString M_StateName;
	FString M_OutputDirectory;
	FString M_VariantName;
	int32 M_TargetIndex = INDEX_NONE;
	double M_TargetStartSeconds = 0.0;
	bool bM_HasShotTarget = false;
	bool bM_HasReferenceHits = false;
	FIntPoint M_ScreenSize = FIntPoint::ZeroValue;

	void CollectButtons(SWidget& Widget, const FString& Owner);
	void CompareHitTest();
	void HoverTarget() const;
	void ShootTarget() const;
	static void MoveCursorTo(const FVector2D& Position);
};
