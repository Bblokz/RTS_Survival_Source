#include "W_Mission.h"

#include "Components/RichTextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "RTS_Survival/Enemy/Convoy/Convoy.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRouteActor/EnemyConvoyRoute.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Missions/MissionWidgets/MissionWidgetManager/W_MissionWidgetManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

void UW_Mission::InitMissionWidget(const FMissionWidgetState& WidgetState,
                                   UMissionBase* AssociatedMission,
                                   const bool bUseNextAsExpanded,
                                   const bool bStartAsCollapsedWidget)
{
	if (not EnsureAssociatedMissionIsValid(AssociatedMission) || not GetIsValidRichTextBlocks())
	{
		return;
	}

	EMissionWidgetState WidgetType = bStartAsCollapsedWidget
		                                 ? EMissionWidgetState::OMS_Minimized
		                                 : EMissionWidgetState::OMS_Expanded;

	bM_UseNextAsExpandedWidget = bUseNextAsExpanded;
	if (bM_UseNextAsExpandedWidget && WidgetType == EMissionWidgetState::OMS_Expanded)
	{
		WidgetType = EMissionWidgetState::OMS_ExpandedNext;
	}

	StopConvoyCountdown();
	M_AssociatedMission = AssociatedMission;
	bM_IsInUse = true;
	M_WidgetState = WidgetType;
	M_ShownWidgetState = WidgetState;
	M_RichTitle->SetText(WidgetState.MissionTitle);
	M_BaseDescription = WidgetState.MissionDescription;
	ApplyDescription();
	// A new mission types its description again, whenever it first shows.
	bM_HasTypedDescription = false;
	M_NextButtonType = WidgetState.NextButtonType;

	// Respect global-hide and pooling state.
	ApplyVisibilityPolicy();

	ApplyObjectivePlateState();
	// C++ owns the typewriter; the Blueprint's TextSpeed animations would type and play a second sound.
	OnChangeWidgetState(WidgetType, EMissionTextSpeed::TS_None);
	TryStartDescriptionTypewriter(WidgetState.TextSpeed);

	// After the state is set so the manager sorts on this mission's objective type.
	if (M_MissionWidgetManager.IsValid())
	{
		M_MissionWidgetManager->OnMissionWidgetAdded(this);
	}
}

void UW_Mission::RefreshMissionWidget(const FMissionWidgetState& WidgetState)
{
	if (not GetIsValidRichTextBlocks())
	{
		return;
	}

	const bool bObjectiveTypeChanged = M_ShownWidgetState.ObjectiveType != WidgetState.ObjectiveType;
	M_ShownWidgetState = WidgetState;
	M_RichTitle->SetText(WidgetState.MissionTitle);
	M_BaseDescription = WidgetState.MissionDescription;
	ApplyDescription();
	M_NextButtonType = WidgetState.NextButtonType;
	ApplyObjectivePlateState();
	// Free widgets are collapsed and sorted last anyway; only a shown mission needs to move to its new group.
	if (bObjectiveTypeChanged && bM_IsInUse && M_MissionWidgetManager.IsValid())
	{
		M_MissionWidgetManager->OnMissionWidgetObjectiveTypeChanged();
	}
}

void UW_Mission::StartConvoyCountdown(UMissionScheduler* Scheduler)
{
	const UMissionBase* const Mission = M_AssociatedMission.Get();
	if (not IsValid(Mission) || not GetWorld() || M_ConvoyCountdownTimer.IsValid())
	{
		return;
	}

	// Convoy stages identify their placed route by a Blueprint name property, even before StartRoute.
	static const FName RouteIdName(TEXT("RouteId"));
	const FNameProperty* const Property = FindFProperty<FNameProperty>(Mission->GetClass(), RouteIdName);
	if (not Property)
	{
		return;
	}
	const FName RouteId = Property->GetPropertyValue_InContainer(Mission);
	if (RouteId.IsNone())
	{
		return;
	}
	AEnemyConvoyRoute* const Route = AEnemyConvoyRoute::FindEnemyConvoyRoute(Mission, RouteId);
	if (not IsValid(Route) || Route->GetStartedConvoyCount() > 0)
	{
		return;
	}

	M_CountdownRoute = Route;
	Route->OnConvoyStarted.AddUniqueDynamic(this, &UW_Mission::OnObjectiveConvoyStarted);
	const TWeakObjectPtr<UMissionScheduler> WeakScheduler = Scheduler;
	// Sample across scheduler/route timer boundaries, but only redraw on a changed whole second.
	constexpr float SampleIntervalSeconds = 0.1f;
	GetWorld()->GetTimerManager().SetTimer(M_ConvoyCountdownTimer,
		FTimerDelegate::CreateWeakLambda(this, [this, WeakScheduler]()
		{
			UpdateConvoyCountdown(WeakScheduler.Get());
		}), SampleIntervalSeconds, true);
	UpdateConvoyCountdown(Scheduler);
}

void UW_Mission::UpdateConvoyCountdown(const UMissionScheduler* Scheduler)
{
	const AEnemyConvoyRoute* const Route = M_CountdownRoute.Get();
	if (not IsValid(Route) || not EnsureAssociatedMissionIsValid(M_AssociatedMission))
	{
		StopConvoyCountdown();
		ApplyDescription();
		return;
	}

	float Seconds = Route->GetSecondsUntilNextConvoy();
	if (not Route->GetIsRouteRunning() && IsValid(Scheduler))
	{
		// Only these callbacks start a route. Ignore simultaneous camera and voice callbacks.
		static const FName GapOver(TEXT("OnGapOver"));
		static const FName AfterBriefing(TEXT("BeginFuelRunAfterBriefing"));
		const int32 WaitSeconds = FMath::Max(Scheduler->GetPendingCallbackSeconds(M_AssociatedMission.Get(), GapOver),
			Scheduler->GetPendingCallbackSeconds(M_AssociatedMission.Get(), AfterBriefing));
		if (WaitSeconds >= 0)
		{
			Seconds = WaitSeconds + Route->GetFirstConvoyDelaySeconds();
		}
	}
	const int32 DisplaySeconds = Seconds > 0.f ? FMath::CeilToInt(Seconds) : INDEX_NONE;
	if (DisplaySeconds == INDEX_NONE)
	{
		StopConvoyCountdown();
		ApplyDescription();
		return;
	}
	if (M_ConvoySeconds == DisplaySeconds || bM_IsTypingDescription)
	{
		return;
	}
	M_ConvoySeconds = DisplaySeconds;
	ApplyDescription();
}

void UW_Mission::ApplyDescription()
{
	M_ShownWidgetState.MissionDescription = M_BaseDescription;
	if (M_ConvoySeconds > 0)
	{
		constexpr int32 SecondsPerMinute = 60;
		const FText Time = FText::FromString(FString::Printf(TEXT("%d:%02d"),
			M_ConvoySeconds / SecondsPerMinute, M_ConvoySeconds % SecondsPerMinute));
		const FText Arrival = FText::Format(NSLOCTEXT("Mission", "ConvoyArrival", "Convoy arrives in {0}"), Time);
		M_ShownWidgetState.MissionDescription = M_BaseDescription.IsEmpty() ? Arrival
			: FText::Format(INVTEXT("{0}\n{1}"), M_BaseDescription, Arrival);
	}
	if (not GetIsValidRichTextBlocks())
	{
		return;
	}
	SetDescriptionText(M_ShownWidgetState.MissionDescription);
}

void UW_Mission::OnObjectiveConvoyStarted(AEnemyConvoyRoute* Route, AConvoy* Convoy)
{
	if (Route != M_CountdownRoute.Get())
	{
		return;
	}
	StopConvoyCountdown();
	ApplyDescription();
}

void UW_Mission::StopConvoyCountdown()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ConvoyCountdownTimer);
	}
	if (AEnemyConvoyRoute* const Route = M_CountdownRoute.Get())
	{
		Route->OnConvoyStarted.RemoveDynamic(this, &UW_Mission::OnObjectiveConvoyStarted);
	}
	M_CountdownRoute.Reset();
	M_ConvoySeconds = INDEX_NONE;
}

URichTextBlock* UW_Mission::GetRichDescriptionBlock() const
{
	return M_RichDescription;
}

void UW_Mission::EnsureMissionShowsTitleOnly()
{
	if (not GetIsExpandedState())
	{
		return;
	}

	FinishDescriptionTypewriter();
	constexpr EMissionWidgetState CollapsedState = EMissionWidgetState::OMS_Minimized;
	M_WidgetState = CollapsedState;
	ApplyObjectivePlateState();
	OnChangeWidgetState(CollapsedState, EMissionTextSpeed::TS_None);
}

void UW_Mission::MarkWidgetAsFree()
{
	StopConvoyCountdown();
	M_BaseDescription = FText::GetEmpty();
	FinishDescriptionTypewriter();
	bM_HasTypedDescription = false;
	M_WidgetState = EMissionWidgetState::OMS_Minimized;
	OnChangeWidgetState(EMissionWidgetState::OMS_Minimized, EMissionTextSpeed::TS_None);
	SetVisibility(ESlateVisibility::Collapsed);
	bM_IsInUse = false;
	M_AssociatedMission.Reset();
	M_ShownWidgetState = FMissionWidgetState();
	ApplyObjectivePlateState();
}

void UW_Mission::SetMissionWidgetManager(UW_MissionWidgetManager* WidgetManager)
{
	M_MissionWidgetManager = WidgetManager;
}

void UW_Mission::OnHideAllGameUI(const bool bHide)
{
	if (bHide)
	{
		if (bM_WasHiddenByAllGameUI)
		{
			return;
		}
		bM_WasHiddenByAllGameUI = true;
		FinishDescriptionTypewriter();
		ApplyVisibilityPolicy();
		return;
	}

	// Un-hide
	if (not bM_WasHiddenByAllGameUI)
	{
		return;
	}
	bM_WasHiddenByAllGameUI = false;
	ApplyVisibilityPolicy();
	// An objective issued while the UI was hidden (cinematic, camera tour) types now that the player sees it.
	TryStartDescriptionTypewriter(M_ShownWidgetState.TextSpeed);
}


void UW_Mission::OnClickedNextMission()
{
	if (M_WidgetState != EMissionWidgetState::OMS_ExpandedNext)
	{
		RTSFunctionLibrary::ReportError("The player clicked on next for a mission but that mission was not set to the "
			"expanded next state!");
	}
	if (not EnsureAssociatedMissionIsValid(M_AssociatedMission))
	{
		return;
	}
	M_AssociatedMission->OnMissionComplete();
}

void UW_Mission::SetWidgetState(const EMissionWidgetState NewState)
{
	M_WidgetState = NewState;
}

bool UW_Mission::GetIsNextButtonExpandedWidget() const
{
	return bM_UseNextAsExpandedWidget;
}

EMissionWidgetNextButton UW_Mission::GetNextButtonType() const
{
	return M_NextButtonType;
}


bool UW_Mission::GetIsValidRichTextBlocks() const
{
	if (IsValid(M_RichDescription) && IsValid(M_RichTitle))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("One of the rich text blocks is not valid on mission widget: " + GetName());
	return false;
}

bool UW_Mission::EnsureAssociatedMissionIsValid(const TWeakObjectPtr<UMissionBase> MissionBase) const
{
	if (not MissionBase.IsValid())
	{
		RTSFunctionLibrary::ReportError("Invalid mission base on mission widget: " + GetName());
		return false;
	}
	return true;
}

void UW_Mission::ApplyVisibilityPolicy()
{
	// If not in use, keep collapsed regardless of global hide.
	if (not bM_IsInUse)
	{
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// Global hide wins; otherwise visible.
	if (bM_WasHiddenByAllGameUI)
	{
		SetVisibility(ESlateVisibility::Hidden);
		return;
	}

	SetVisibility(ESlateVisibility::Visible);
}

bool UW_Mission::GetIsExpandedState() const
{
	return M_WidgetState == EMissionWidgetState::OMS_Expanded
		|| M_WidgetState == EMissionWidgetState::OMS_ExpandedNext;
}
