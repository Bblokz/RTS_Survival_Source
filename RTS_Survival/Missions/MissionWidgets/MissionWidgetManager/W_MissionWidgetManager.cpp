#include "W_MissionWidgetManager.h"

#include "Algo/StableSort.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/GlobalAbilitySystem/UI/GlobalAbilityPanel/W_GlobalAbilityPanel.h"
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Widgets/SBoxPanel.h"

namespace MissionWidgetManagerOrder
{
	// Lower ranks list higher; types added after Bonus fall in behind both.
	int32 GetObjectiveTypeRank(const EMissionObjectiveType ObjectiveType)
	{
		switch (ObjectiveType)
		{
		case EMissionObjectiveType::Major:
			return 0;
		case EMissionObjectiveType::Bonus:
			return 1;
		default:
			return 2;
		}
	}
}

namespace MissionWidgetManagerSidebar
{
	// Space left between the ability sidebar and the pushed mission list, in the list's local units.
	constexpr float GapToSidebar = 8.f;
	constexpr float SlideInterpSpeed = 12.f;
	constexpr float SlideSnapDistance = 0.5f;

	// The furthest right edge of the sidebar parts lying over this mission, never less than the edge passed in.
	float GetCoveringRight(const FSlateRect& MissionRect, const TArray<FSlateRect>& SidebarRects, float CoveringRight)
	{
		for (const FSlateRect& SidebarRect : SidebarRects)
		{
			if (FSlateRect::DoRectanglesIntersect(MissionRect, SidebarRect))
			{
				CoveringRight = FMath::Max(CoveringRight, SidebarRect.Right);
			}
		}
		return CoveringRight;
	}
}

UW_Mission* UW_MissionWidgetManager::GetFreeMissionWidget()
{
	for (UW_Mission* EachWidget : M_MissionWidgets)
	{
		if (not EnsureMissionWidgetIsValid(EachWidget))
		{
			continue;
		}

		if (EachWidget->GetIsFreeWidget())
		{
			return EachWidget;
		}
	}
	return nullptr;
}

void UW_MissionWidgetManager::GetMissionWidgetsInUse(TArray<UW_Mission*>& OutMissionWidgets) const
{
	OutMissionWidgets.Reset();
	for (UW_Mission* const EachWidget : M_MissionWidgets)
	{
		if (IsValid(EachWidget) && not EachWidget->GetIsFreeWidget())
		{
			OutMissionWidgets.Add(EachWidget);
		}
	}
}

void UW_MissionWidgetManager::OnMissionWidgetAdded(UW_Mission* MissionWidget)
{
	if (not EnsureMissionWidgetIsValid(MissionWidget))
	{
		return;
	}
	// A reused widget is a new entry, so it moves to the back of the add order.
	M_MissionWidgetsInAddOrder.Remove(MissionWidget);
	M_MissionWidgetsInAddOrder.Add(MissionWidget);
	SortMissionWidgetsByObjectiveType();
}

void UW_MissionWidgetManager::OnMissionWidgetObjectiveTypeChanged()
{
	SortMissionWidgetsByObjectiveType();
}

void UW_MissionWidgetManager::SetAbilitySidebar(UW_GlobalAbilityPanel* AbilitySidebar)
{
	M_AbilitySidebar = AbilitySidebar;
}

void UW_MissionWidgetManager::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	UWidget* const MissionList = GetMissionListWidget();
	if (not IsValid(MissionList))
	{
		return;
	}
	const float WantedOffset = GetWantedSidebarClearance(*MissionList);
	if (WantedOffset == M_SidebarClearanceOffset)
	{
		return;
	}
	float NewOffset = FMath::FInterpTo(M_SidebarClearanceOffset, WantedOffset, InDeltaTime,
	                                   MissionWidgetManagerSidebar::SlideInterpSpeed);
	if (FMath::IsNearlyEqual(NewOffset, WantedOffset, MissionWidgetManagerSidebar::SlideSnapDistance))
	{
		NewOffset = WantedOffset;
	}
	// Add the change only, so a translation authored in the designer survives.
	FVector2D Translation = MissionList->GetRenderTransform().Translation;
	Translation.X += NewOffset - M_SidebarClearanceOffset;
	MissionList->SetRenderTranslation(Translation);
	M_SidebarClearanceOffset = NewOffset;
}

UWidget* UW_MissionWidgetManager::GetMissionListWidget() const
{
	if (M_MissionWidgets.IsEmpty() || not IsValid(M_MissionWidgets[0]))
	{
		return nullptr;
	}
	return M_MissionWidgets[0]->GetParent();
}

float UW_MissionWidgetManager::GetWantedSidebarClearance(const UWidget& MissionList) const
{
	// No sidebar to clear is normal (test HUDs, the first frames), so this stays silent.
	if (not M_AbilitySidebar.IsValid())
	{
		return 0.f;
	}
	TArray<FSlateRect> SidebarRects;
	M_AbilitySidebar->GetOpenSidebarRects(SidebarRects);
	const FGeometry& ListGeometry = MissionList.GetCachedGeometry();
	if (SidebarRects.IsEmpty() || ListGeometry.Scale <= 0.f)
	{
		return 0.f;
	}

	// The cached geometry still carries the offset applied last frame; take it out to test the resting place.
	const float AppliedShift = M_SidebarClearanceOffset * ListGeometry.Scale;
	const float RestingListLeft = ListGeometry.GetRenderBoundingRect().Left - AppliedShift;
	// Stays at the list's own edge while nothing lies over a mission.
	float CoveringRight = RestingListLeft;
	for (const UW_Mission* const EachWidget : M_MissionWidgets)
	{
		FSlateRect MissionRect;
		if (not IsValid(EachWidget) || not EachWidget->TryGetShownRect(MissionRect))
		{
			continue;
		}
		MissionRect.Left -= AppliedShift;
		MissionRect.Right -= AppliedShift;
		CoveringRight = MissionWidgetManagerSidebar::GetCoveringRight(MissionRect, SidebarRects, CoveringRight);
	}
	if (CoveringRight <= RestingListLeft)
	{
		return 0.f;
	}
	// The whole list moves as one block past the sidebar, so the plates stay aligned with each other.
	return (CoveringRight - RestingListLeft) / ListGeometry.Scale + MissionWidgetManagerSidebar::GapToSidebar;
}

void UW_MissionWidgetManager::InitMissionWidgetReferences(const TArray<UW_Mission*> MissionWidgets)
{
	M_MissionWidgets = MissionWidgets;
	M_MissionWidgetsInAddOrder.Reset();
	for (UW_Mission* EachWidget : M_MissionWidgets)
	{
		if (not EnsureMissionWidgetIsValid(EachWidget))
		{
			continue;
		}

		EachWidget->SetMissionWidgetManager(this);
		EachWidget->MarkWidgetAsFree();
	}
}

bool UW_MissionWidgetManager::EnsureMissionWidgetIsValid(const UW_Mission* MissionWidget) const
{
	if (IsValid(MissionWidget))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Invalid mission widget on mission widget manager.");
	return false;
}

void UW_MissionWidgetManager::SortMissionWidgetsByObjectiveType()
{
	// Drop entries whose mission ended; their widget is free again and joins the back when reused.
	M_MissionWidgetsInAddOrder.RemoveAll([](const TObjectPtr<UW_Mission>& EachWidget)
	{
		return not IsValid(EachWidget) || EachWidget->GetIsFreeWidget();
	});

	TArray<UW_Mission*> SortedWidgets;
	SortedWidgets.Reserve(M_MissionWidgets.Num());
	for (UW_Mission* const EachWidget : M_MissionWidgetsInAddOrder)
	{
		SortedWidgets.Add(EachWidget);
	}
	// Stable so missions of the same objective type keep the order they were added in.
	Algo::StableSortBy(SortedWidgets, [](const UW_Mission* EachWidget)
	{
		return MissionWidgetManagerOrder::GetObjectiveTypeRank(EachWidget->GetObjectiveType());
	});

	// Free widgets are collapsed; keeping them behind the in-use ones keeps the list compact and the pool complete.
	for (UW_Mission* const EachWidget : M_MissionWidgets)
	{
		if (IsValid(EachWidget) && not SortedWidgets.Contains(EachWidget))
		{
			SortedWidgets.Add(EachWidget);
		}
	}

	if (SortedWidgets == M_MissionWidgets)
	{
		return;
	}
	M_MissionWidgets = SortedWidgets;
	ApplyMissionWidgetOrderToPanel();
}

void UW_MissionWidgetManager::ApplyMissionWidgetOrderToPanel()
{
	if (M_MissionWidgets.IsEmpty() || not IsValid(M_MissionWidgets[0]))
	{
		return;
	}
	UVerticalBox* const VerticalBox = Cast<UVerticalBox>(M_MissionWidgets[0]->GetParent());
	if (not IsValid(VerticalBox))
	{
		RTSFunctionLibrary::ReportError("Mission widgets are not in a vertical box on the mission widget manager; "
			"major / bonus objective order is not applied.\nAt: " + GetName());
		return;
	}

	// Place the pooled widgets as one block from the first one's index, so any other child keeps its place before it.
	int32 TargetIndex = INDEX_NONE;
	for (UW_Mission* const EachWidget : M_MissionWidgets)
	{
		const int32 ChildIndex = VerticalBox->GetChildIndex(EachWidget);
		if (ChildIndex != INDEX_NONE && (TargetIndex == INDEX_NONE || ChildIndex < TargetIndex))
		{
			TargetIndex = ChildIndex;
		}
	}
	if (TargetIndex == INDEX_NONE)
	{
		return;
	}
	for (UW_Mission* const EachWidget : M_MissionWidgets)
	{
		if (VerticalBox->GetChildIndex(EachWidget) == INDEX_NONE)
		{
			continue;
		}
		VerticalBox->ShiftChild(TargetIndex, EachWidget);
		++TargetIndex;
	}
	RebuildLiveVerticalBoxSlots(*VerticalBox);
}

void UW_MissionWidgetManager::RebuildLiveVerticalBoxSlots(UVerticalBox& VerticalBox) const
{
	// ShiftChild only reorders the UMG slots; the live SVerticalBox keeps its order until it is rebuilt.
	const TSharedPtr<SWidget> LiveWidget = VerticalBox.GetCachedWidget();
	if (not LiveWidget.IsValid() || LiveWidget->GetType() != FName(TEXT("SVerticalBox")))
	{
		// Not constructed yet: the first RebuildWidget builds the slots in the new UMG order.
		return;
	}
	const TSharedRef<SVerticalBox> LiveVerticalBox = StaticCastSharedRef<SVerticalBox>(LiveWidget.ToSharedRef());

	// Hold every child's Slate widget while the slots are cleared so the mission widgets are not destroyed and
	// rebuilt (that would re-run their Construct and reset running typewriter text and animations).
	TArray<TSharedRef<SWidget>> ChildWidgetsKeptAlive;
	for (UWidget* const EachChild : VerticalBox.GetAllChildren())
	{
		const TSharedPtr<SWidget> ChildWidget = IsValid(EachChild) ? EachChild->GetCachedWidget() : nullptr;
		if (ChildWidget.IsValid())
		{
			ChildWidgetsKeptAlive.Add(ChildWidget.ToSharedRef());
		}
	}

	LiveVerticalBox->ClearChildren();
	for (UPanelSlot* const EachSlot : VerticalBox.GetSlots())
	{
		if (UVerticalBoxSlot* const VerticalSlot = Cast<UVerticalBoxSlot>(EachSlot))
		{
			VerticalSlot->BuildSlot(LiveVerticalBox);
		}
	}
}
