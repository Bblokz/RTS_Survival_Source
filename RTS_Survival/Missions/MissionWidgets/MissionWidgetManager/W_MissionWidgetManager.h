#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "W_MissionWidgetManager.generated.h"

class UVerticalBox;
class UW_GlobalAbilityPanel;
class UW_Mission;

/**
 * @brief The HUD's mission list: hands pooled UW_Mission widgets to missions, keeps major objectives on top and
 * slides the list clear of the ability sidebar handed over with SetAbilitySidebar.
 * @note InitMissionWidgetReferences: call in blueprint with the pooled mission widgets.
 */
UCLASS()
class RTS_SURVIVAL_API UW_MissionWidgetManager : public UUserWidget
{
	GENERATED_BODY()
public:
	/** return A valid mission widget that has no mission assigned. Null if non available. */
	UW_Mission* GetFreeMissionWidget();

	/**
	 * @brief The mission widgets that show an active mission, in the order the mission panel lists them.
	 * @param OutMissionWidgets Filled with the in-use widgets; silent, the tactical map polls it.
	 */
	void GetMissionWidgetsInUse(TArray<UW_Mission*>& OutMissionWidgets) const;

	/**
	 * @brief Called by a mission widget when it starts showing a mission; it joins the end of its objective group.
	 * @param MissionWidget The widget that was just initialised for a mission.
	 */
	void OnMissionWidgetAdded(UW_Mission* MissionWidget);

	/** Called by a mission widget when its objective type changed on a refresh, so it moves to its new group. */
	void OnMissionWidgetObjectiveTypeChanged();

	/** The ability sidebar shares the left screen edge; the list slides right while the open sidebar covers it. */
	void SetAbilitySidebar(UW_GlobalAbilityPanel* AbilitySidebar);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void InitMissionWidgetReferences(TArray<UW_Mission*> MissionWidgets);
	

private:
	/**
	 * Widgets for missions that are currently active.
	 */
	UPROPERTY()
	TArray<UW_Mission*> M_MissionWidgets;

	/**
	 * In-use widgets in the order their missions were added; the stable tie-break inside an objective group.
	 * Pooled widgets are reused from the first free slot, so the pool order alone does not reflect add order.
	 */
	UPROPERTY()
	TArray<TObjectPtr<UW_Mission>> M_MissionWidgetsInAddOrder;

	bool EnsureMissionWidgetIsValid(const UW_Mission* MissionWidget) const;

	// Unset on HUDs that never handed one over; the list then stays where the designer put it.
	UPROPERTY()
	TWeakObjectPtr<UW_GlobalAbilityPanel> M_AbilitySidebar;

	// Render translation currently applied to the mission list to clear the sidebar, in the list's local units.
	float M_SidebarClearanceOffset = 0.f;

	/** The box holding the pooled mission widgets; the part of this widget that slides. */
	UWidget* GetMissionListWidget() const;

	/**
	 * @brief Measured against where the list rests without the offset, so the answer does not flip once it moved.
	 * @param MissionList The sliding mission list.
	 * @return How far right the list has to sit, in its local units; zero while nothing overlaps.
	 */
	float GetWantedSidebarClearance(const UWidget& MissionList) const;

	/**
	 * @brief Orders the list major objectives first, then bonus (then any later type), each group in add order;
	 * free (collapsed) widgets go last. Also reorders M_MissionWidgets so GetMissionWidgetsInUse matches the panel.
	 */
	void SortMissionWidgetsByObjectiveType();

	/** Moves the pooled widgets in their vertical box to M_MissionWidgets' order, live Slate included. */
	void ApplyMissionWidgetOrderToPanel();
	void RebuildLiveVerticalBoxSlots(UVerticalBox& VerticalBox) const;

		
};
