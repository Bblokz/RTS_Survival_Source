#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"

#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool UMissionBase::IsBerlinArrival() const
{
	static const FName ArrivalClass(TEXT("Mission_Berlin_Arrival_C"));
	return GetClass()->GetFName() == ArrivalClass
		&& UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("Ger_Berlin");
}

bool UMissionBase::GetIsValidBriefingPrompt() const
{
	if (IsValid(M_BriefingPrompt))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_BriefingPrompt"), TEXT("GetIsValidBriefingPrompt"), this);
	return false;
}

void UMissionBase::ShowBriefingPrompt()
{
	ACPPController* const Controller = FRTS_Statics::GetRTSController(this);
	if (not IsValid(Controller) || not Controller->GetIsValidHoldToSkipWidgetClass())
	{
		return;
	}
	M_BriefingPrompt = CreateWidget<UW_HoldToSkip>(Controller, Controller->M_HoldToSkipWidgetClass);
	if (not GetIsValidBriefingPrompt())
	{
		return;
	}
	constexpr int32 SkipWidgetZOrder = 8;
	M_BriefingPrompt->RequireFreshPress();
	M_BriefingPrompt->AddToViewport(SkipWidgetZOrder);
	M_BriefingPrompt->OnHoldCompleted.AddDynamic(this, &UMissionBase::SkipBriefing);
}

void UMissionBase::ClearBriefingPrompt()
{
	M_BriefingTaskID = INDEX_NONE;
	M_AfterBriefing.Unbind();
	if (M_BriefingPrompt == nullptr || not GetIsValidBriefingPrompt())
	{
		return;
	}
	M_BriefingPrompt->OnHoldCompleted.RemoveDynamic(this, &UMissionBase::SkipBriefing);
	M_BriefingPrompt->StopHold();
	M_BriefingPrompt->RemoveFromParent();
	M_BriefingPrompt = nullptr;
}

void UMissionBase::FinishBriefing()
{
	const FMissionScheduledCallback ContinueMission = M_AfterBriefing;
	ClearBriefingPrompt();
	ContinueMission.ExecuteIfBound();
}

void UMissionBase::SkipBriefing()
{
	if (M_BriefingTaskID == INDEX_NONE || not GetIsScheduledTaskActive(M_BriefingTaskID))
	{
		ClearBriefingPrompt();
		return;
	}
	const FMissionScheduledCallback ContinueMission = M_AfterBriefing;
	CancelScheduledCallback(M_BriefingTaskID);

	// Use Arrival's configured sound so other queued announcements keep their place.
	const FObjectPropertyBase* const CraterLine = FindFProperty<FObjectPropertyBase>(GetClass(), TEXT("CraterLine"));
	USoundBase* const VoiceLine = CraterLine ? Cast<USoundBase>(CraterLine->GetObjectPropertyValue_InContainer(this)) : nullptr;
	UPlayerPortraitManager* const PortraitManager = FRTS_Statics::GetPlayerPortraitManager(this);
	if (IsValid(VoiceLine) && IsValid(PortraitManager))
	{
		PortraitManager->StopPortraitLines({VoiceLine});
	}
	ContinueMission.ExecuteIfBound();
}
