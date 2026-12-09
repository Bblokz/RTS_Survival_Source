// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Layout/SlateRect.h"
#include "Styling/SlateBrush.h"
#include "W_DivisionEntryTimerPanel.generated.h"

class UCanvasPanelSlot;
class UMissionDivisionEntryDirector;
struct FMissionDivisionArrival;
class UPanelWidget;
class UTextBlock;
class UVerticalBox;
class UW_MissionTimer;

/** What the division timer panel shows. */
enum class EDivisionTimerPanelMode : uint8
{
	// No division counting down: the panel is closed.
	Hidden,
	// Counting down to the next waiting division.
	Countdown,
	// The division the panel counted down for is spawning at its entry point.
	Arriving,
	// That division arrived; shown for a few seconds before the panel slides away.
	Arrived
};

/** Slide state of the panel; OpenAlpha runs from 0 (hidden behind the minimap panel) to 1 (fully out). */
struct FDivisionTimerPanelOpenState
{
	bool bIsOpen = false;
	float OpenAlpha = 0.f;
	// False while a render transform other than the resting one is applied, so the resting one is set once.
	bool bHasRestingTransform = true;
};

/** Which division the panel last counted down for, so ARRIVING / ARRIVED is only ever shown for that one. */
struct FDivisionTimerPanelArrivalTracking
{
	int32 ShownArrivalIndex = INDEX_NONE;
	// World seconds at which the panel first saw that division Arrived; negative until then.
	float ArrivedSinceWorldSeconds = -1.f;
	// Whole seconds last written to the countdown text, to skip identical text updates.
	int32 LastShownCountdownSeconds = INDEX_NONE;
};

/**
 * @brief HUD panel attached to the left side of the minimap panel that counts down to the next enemy world division
 * entering the mission map (UMissionDivisionEntryDirector). Builds its own widget tree; UMainGameUI adds it to its
 * main canvas and calls PlaceBesideMiniMapPanel. It slides out from behind the minimap panel while a countdown runs
 * and back in when no division waits any more; maps without a mission manager never show it.
 */
UCLASS()
class RTS_SURVIVAL_API UW_DivisionEntryTimerPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Anchors the panel on its canvas so its right edge tucks under the minimap panel's left edge at every
	 * resolution, below the mission timer band. The panel must already be a child of the same canvas.
	 * @param MiniMapPanelPlate The plate behind the minimap (HudTopPanel); may be null, then the minimap is used.
	 * @param MiniMap The minimap widget; gives the panel's top edge.
	 */
	void PlaceBesideMiniMapPanel(const UWidget* MiniMapPanelPlate, const UWidget* MiniMap);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	// Weak: the director is a component of the level's mission manager, which may come and go independently.
	UPROPERTY()
	TWeakObjectPtr<UMissionDivisionEntryDirector> M_Director;

	FDelegateHandle M_ArrivalsChangedHandle;
	FTimerHandle M_DirectorLookupTimerHandle;
	FTimerHandle M_RefreshTimerHandle;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_HeaderText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_DivisionNameText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_EntryLabelText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_CountdownText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_MoreWaitingText;

	FDivisionTimerPanelOpenState M_OpenState;

	FDivisionTimerPanelArrivalTracking M_ArrivalTracking;

	// Local-unit downward shift (render translation) that keeps the panel clear of a mission timer laid out over it.
	float M_MissionTimerClearanceOffset = 0.f;

	// False until PlaceBesideMiniMapPanel attached the panel; an unplaced panel never opens.
	bool bM_IsPlacedBesideMiniMap = false;

	// ---- Widget tree ----
	void BuildWidgetTree();
	UTextBlock* AddTextLine(UVerticalBox& Column, const FName Typeface, const int32 FontSize,
	                        const FLinearColor& Color, const FMargin& LinePadding);
	void AddCountdownRow(UVerticalBox& Column);
	void AddDivider(UVerticalBox& Column);
	FSlateBrush MakePlateBrush() const;

	// ---- Placement ----
	static UCanvasPanelSlot* GetCanvasSlotOnCanvas(const UWidget* Widget, const UPanelWidget* Canvas);
	float GetPanelTopOnCanvas(const UCanvasPanelSlot& EdgeSlot, const UCanvasPanelSlot* MiniMapSlot) const;

	// ---- Director ----
	void StartDirectorLookup();
	// Timer callback; a map without a mission manager has no director, so a failed lookup is not an error.
	void TryFindDirector();
	void BindToDirector(UMissionDivisionEntryDirector& Director);
	void UnbindFromDirector();
	// No error report: a missing director is the normal state of maps without a mission manager.
	bool GetHasFoundDirector() const { return M_Director.IsValid(); }
	void OnDivisionArrivalsChanged();

	// ---- Refresh ----
	// Timer callback (0.25 s): reads the remaining time from the director, never from an own countdown.
	void RefreshPanel();

	/**
	 * @brief Picks what to show from the director's schedule; ARRIVING / ARRIVED only for the division the panel
	 * counted down for, so a panel created late never flashes a stale arrival.
	 * @param Director The level's division director.
	 * @param OutArrivalIndex The arrival to show; INDEX_NONE when hidden.
	 * @return The mode the panel should be in.
	 */
	EDivisionTimerPanelMode DecidePanelMode(const UMissionDivisionEntryDirector& Director, int32& OutArrivalIndex);

	EDivisionTimerPanelMode DecideModeOfShownArrival(const FMissionDivisionArrival& ShownArrival);

	void ShowCountdown(const UMissionDivisionEntryDirector& Director, const int32 ArrivalIndex);
	void ShowArrivalState(const FMissionDivisionArrival& Arrival, const EDivisionTimerPanelMode Mode);
	void SetDivisionTexts(const FMissionDivisionArrival& Arrival) const;
	static FText FormatCountdown(const int32 WholeSeconds);

	// ---- Slide animation ----
	void Open();
	void Close(const bool bAnimate);
	void ApplyOpenAlpha();

	// ---- Mission timer clearance ----
	// Moves the panel down below any mission timer that would overlap it (or its slide path) on screen.
	void UpdateMissionTimerClearance();
	/** @return Lowest screen-space bottom of the mission timers overlapping PanelRect; negative when none does. */
	float GetOverlappingMissionTimerBottom(const FSlateRect& PanelRect) const;
	static float GetMissionTimerOverlapBottom(const UW_MissionTimer& MissionTimer, const FSlateRect& PanelRect);

	bool GetIsValidPanelTexts() const;
};
