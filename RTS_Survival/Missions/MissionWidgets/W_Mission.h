#pragma once
#include "ProtoRichTextBlock.h"
#include "Blueprint/UserWidget.h"
#include "MissionWidgetState/MissionWidgetState.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/Game/GameState/HideGameUI/RTSUIElement.h" // <- add
#include "RTS_Survival/Missions/MissionWidgets/ObjectivePlate/MissionObjectivePlateWidgets.h"

#include "W_Mission.generated.h"

class AConvoy;
class AEnemyConvoyRoute;
class UAudioComponent;
class UMissionBase;
class UMissionObjectivePlateSettings;
class USoundBase;
class UW_MissionWidgetManager;
class URichTextBlock;
class UVerticalBox;
class UWidgetSwitcher;
enum class EMissionWidgetState : uint8;

/**
 * @brief Mission widget instances are pooled and reconfigured by missions through init/refresh calls.
 * With UMissionObjectivePlateSettings::bUseObjectivePlates the widget replaces W_BP_Mission's designer layout
 * at initialisation with a C++ built objective plate (major / bonus); the Blueprint graph keeps driving the
 * title and buttons. The description typewriter and its looping sound run in C++ the first time a mission's
 * description shows. See Source/Docs/UI/MissionObjectivePlates.md.
 */
UCLASS(meta=(DisableNativeTick))
class UW_Mission : public UUserWidget, public IRTSUIElement 
{
	GENERATED_BODY()

public:
	void InitMissionWidget(const FMissionWidgetState& WidgetState,
	                       UMissionBase* AssociatedMission,
	                       const bool bUseNextAsExpanded,
	                       const bool bStartAsCollapsedWidget);

	void RefreshMissionWidget(const FMissionWidgetState& WidgetState);
	void EnsureMissionShowsTitleOnly();

	void MarkWidgetAsFree();

	void StartConvoyCountdown(UMissionScheduler* Scheduler);

	/** The pool owner, told when this widget is added or changes objective type so it can keep major on top. */
	void SetMissionWidgetManager(UW_MissionWidgetManager* WidgetManager);

	inline bool GetIsFreeWidget() const { return not bM_IsInUse; };

	/** The title and description last shown; the tactical map lists in-use missions with them. */
	const FMissionWidgetState& GetShownWidgetState() const { return M_ShownWidgetState; }

	/** The text blocks whose styles the tactical map's mission cards copy, so rich text tags look the same. */
	URichTextBlock* GetRichTitleBlock() const { return M_RichTitle; }
	URichTextBlock* GetRichDescriptionBlock() const;

	EMissionObjectiveType GetObjectiveType() const { return M_ShownWidgetState.ObjectiveType; }

	/** True while the objective plate shows the description (expanded or expanded with OK / Next). */
	bool GetIsShowingDescription() const { return GetIsExpandedState(); }

	/**
	 * Broadcasts the plate's knob (or, while it is hidden, title) button click, as a player click would.
	 * @return False without an objective plate.
	 */
	bool SimulateClickObjectiveToggle();

	/**
	 * @brief The screen space this mission covers, without the empty indent in front of a bonus plate.
	 * @param OutRect Desktop space rect, only written when returning true.
	 * @return False while the widget is free, hidden or not painted yet.
	 */
	bool TryGetShownRect(FSlateRect& OutRect) const;

	/** True when the plate's knob, title and OK / Next buttons all have their click handlers bound. */
	bool GetAreObjectivePlateButtonsBound() const;

	// IRTSUIElement
	virtual void OnHideAllGameUI(const bool bHide) override;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "Objective")
	void OnChangeWidgetState(const EMissionWidgetState NewState, EMissionTextSpeed NewTextSpeed);

	UFUNCTION(BlueprintCallable)
	void OnClickedNextMission();

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetWidgetState(const EMissionWidgetState NewState);

	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	UWidgetSwitcher* M_Switcher;

	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	URichTextBlock* M_RichTitle;

	UPROPERTY(meta = (BindWidget), BlueprintReadOnly)
	UProtoRichTextBlock* M_RichDescription;

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable)
	bool GetIsNextButtonExpandedWidget() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, NotBlueprintable)
	EMissionWidgetNextButton GetNextButtonType() const;

private:
	UPROPERTY()
	EMissionWidgetState M_WidgetState;

	UPROPERTY()
	TWeakObjectPtr<UMissionBase> M_AssociatedMission;

	// Sorts the mission list (major objectives above bonus); unset on widgets not pooled by a manager.
	UPROPERTY()
	TWeakObjectPtr<UW_MissionWidgetManager> M_MissionWidgetManager;

	// Title and description of the last init or refresh.
	UPROPERTY()
	FMissionWidgetState M_ShownWidgetState;

	// Keep the authored description intact across refreshes and pooled widget reuse.
	FText M_BaseDescription;
	int32 M_ConvoySeconds = INDEX_NONE;
	FTimerHandle M_ConvoyCountdownTimer;

	UPROPERTY()
	TWeakObjectPtr<AEnemyConvoyRoute> M_CountdownRoute;

	void StopConvoyCountdown();
	void UpdateConvoyCountdown(const UMissionScheduler* Scheduler);
	void ApplyDescription();

	UFUNCTION()
	void OnObjectiveConvoyStarted(AEnemyConvoyRoute* Route, AConvoy* Convoy);

	// In-use (allocated in list) vs free (pooled).
	UPROPERTY()
	bool bM_IsInUse = false;

	// Global “hide all UI” latch.
	UPROPERTY()
	bool bM_WasHiddenByAllGameUI = false;

	bool GetIsValidRichTextBlocks() const;
	bool EnsureAssociatedMissionIsValid(const TWeakObjectPtr<UMissionBase> MissionBase) const;

	// Special type of widget with next button that immediately completes the mission.
	UPROPERTY()
	bool bM_UseNextAsExpandedWidget = false;

	// The button used in the expanded version of the widget that will complete the current mission when clicked.
	UPROPERTY()
	EMissionWidgetNextButton M_NextButtonType = EMissionWidgetNextButton::Btn_Next;

	// Final visibility gate: global-hide wins; otherwise show if in-use.
	void ApplyVisibilityPolicy();
	bool GetIsExpandedState() const;

	// ---- Objective plate (W_MissionObjectivePlate.cpp) ----

	// Built in NativeOnInitialized when the settings ask for it; empty keeps W_BP_Mission's own layout.
	UPROPERTY()
	FMissionObjectivePlateWidgets M_ObjectivePlate;

	/** Moves the title / description into a new C++ plate and makes the plate the widget tree's root. */
	void BuildObjectivePlate();
	bool BuildObjectivePlate_LoadMaterials(const UMissionObjectivePlateSettings& Settings);
	/** Builds indent, stack, plate frame and shield; returns the column the header and body go into. */
	UVerticalBox* BuildObjectivePlate_Frame(const UMissionObjectivePlateSettings& Settings);
	// Gunmetal plate with a backplate, else the soft scrim (design B).
	void BuildObjectivePlate_PlateBrush(const UMissionObjectivePlateSettings& Settings);
	UWidget* BuildObjectivePlate_Shield(const UMissionObjectivePlateSettings& Settings);
	UWidget* BuildObjectivePlate_Header(const UMissionObjectivePlateSettings& Settings);
	UWidget* BuildObjectivePlate_TitleColumn(const UMissionObjectivePlateSettings& Settings);
	UWidget* BuildObjectivePlate_Knob();
	UWidget* BuildObjectivePlate_Body(const UMissionObjectivePlateSettings& Settings);
	UWidget* BuildObjectivePlate_ConfirmRow(const UMissionObjectivePlateSettings& Settings);
	void BuildObjectivePlate_KnobMaterials(const UMissionObjectivePlateSettings& Settings);

	/** Shows / hides and resizes the plate's parts for the current widget state and objective type. */
	void ApplyObjectivePlateState();
	bool GetIsValidObjectivePlate() const;
	void ApplyObjectivePlate_TypeVisuals(const bool bIsBonus, const bool bIsExpanded);
	// Rendered emblem when loaded, else shield + glass icon.
	void ApplyObjectivePlate_ShieldMaterials(const bool bIsBonus);
	void ApplyObjectivePlate_Sizes(const bool bIsBonus, const bool bIsExpanded);
	/**
	 * @brief Sizes the shield / emblem image. An emblem's canvas carries its drop shadow around the body, so the
	 * canvas is larger than the body and pulled up-left until the body sits where the shield would.
	 * @param BodySize The visible shield / emblem body in UI units, which the plate layout is built around.
	 */
	void ApplyObjectivePlate_ShieldImageSize(const FVector2D& BodySize);
	/**
	 * @brief Without a backplate the knob sits beside the emblem's lower-right corner, where both emblem shapes taper,
	 * so it keeps one spot on every row instead of trailing the title.
	 * @param BodySize The visible emblem body in UI units; the stack's origin is its top-left corner.
	 * @param KnobSize Edge length of the knob in UI units.
	 * @return Where the title column must start (from the body's left edge) to clear the knob.
	 */
	float ApplyObjectivePlate_DockedKnob(const FVector2D& BodySize, const float KnobSize);

	/**
	 * @brief The plate's buttons route through C++ (unlike W_BP_Mission's own buttons) so the plate follows the
	 * state, then fire the Blueprint event that drives the switcher, typewriter and button text.
	 * @param NewState The state to show.
	 */
	void RequestWidgetStateFromPlate(const EMissionWidgetState NewState);

	UFUNCTION()
	void OnClickedObjectiveToggle();

	UFUNCTION()
	void OnClickedObjectiveConfirm();

	// ---- Description typewriter (W_MissionDescriptionTypewriter.cpp) ----

	// The description already typed (or was skipped) for the mission this widget shows; later expands show it whole.
	UPROPERTY()
	bool bM_HasTypedDescription = false;

	UPROPERTY()
	bool bM_IsTypingDescription = false;

	// Picked at random when the typing starts and replayed back to back until it ends.
	UPROPERTY()
	TObjectPtr<USoundBase> M_TypewriterLoopSound = nullptr;

	UPROPERTY()
	TObjectPtr<UAudioComponent> M_TypewriterSoundComponent = nullptr;

	/** Sets the description, wrapped so Proto types every untagged run; rich text tags stay as written. */
	void SetDescriptionText(const FText& Description);

	/**
	 * @brief Types the description letter by letter with a looping typewriter sound, once per mission.
	 * Call after the widget state and plate are applied, so the text is visible and wrapped.
	 * @param TextSpeed The mission's text speed: a fixed total duration, or TS_None for the settings' letter pace.
	 */
	void TryStartDescriptionTypewriter(const EMissionTextSpeed TextSpeed);

	/** Shows the rest of the description at once and stops the sound; the description counts as typed. */
	void FinishDescriptionTypewriter();

	// Proto changes and fades letters without telling Slate, and the HUD only redraws widgets that report a change
	// (UMainGameUI::RebuildWidget). So the description is redrawn every frame while it types, until its last letters
	// have faded in; not longer, because Proto draws every letter as an element of its own.
	FTimerHandle M_StopRedrawTimer;
	void RedrawDescriptionEveryFrame();
	void StopRedrawingAfterLetterFade();
	void StopRedrawingDescription();

	USoundBase* PickTypewriterLoopSound() const;
	void PlayTypewriterLoopSound();
	void StopTypewriterSound();

	UFUNCTION()
	void HandleDescriptionPrintFinished(bool bStoppedEarly);

	UFUNCTION()
	void HandleTypewriterSoundFinished();

	static float GetDescriptionLetterInterval(const FText& Description, const EMissionTextSpeed TextSpeed);
};
