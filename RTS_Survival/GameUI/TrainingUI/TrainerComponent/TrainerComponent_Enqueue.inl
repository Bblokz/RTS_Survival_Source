namespace RTSTrainingAdmission
{
	bool Accept(const bool bCapacity, const int32 Count, const FTrainingOption& Option, TSet<FTrainingOption>& Held)
	{
		if (not bCapacity)
		{
			return false;
		}
		// A hold covers the items that were queued when the player held the option, not a newly queued first one.
		if (Count <= 0)
		{
			Held.Remove(Option);
		}
		return true;
	}
}

bool UTrainerComponent::SubmitTrainingItem(const FTrainingQueueItem& TrainingItem)
{
	bool bStarted = false;
	return TryAddToQueue(TrainingItem, bStarted) && (bStarted || FRTSPlayers::HasMatchRoles());
}

bool UTrainerComponent::AddToQueue(const FTrainingQueueItem& TrainingItem)
{
	bool bStarted = false;
	return TryAddToQueue(TrainingItem, bStarted) && bStarted;
}

bool UTrainerComponent::TryAddToQueue(const FTrainingQueueItem& TrainingItem, bool& bStarted)
{
	bStarted = false;
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return false;
	}
	if (not M_TrainingEnabled.bIsAbleToTrain || not M_OwningTrainer.IsValid())
	{
		RTSFunctionLibrary::ReportError("cannot remove from queue as training queue is disabled or owning trainer is"
			"not valid!"
			+ GetName());
		return false;
	}
	if (not M_TQueueCounts.Contains(TrainingItem.ItemID))
	{
		RTSFunctionLibrary::ReportError("Clicked on item for which there is no space in the queue."
			"\n in function UTrainerComponent::AddToQueue"
			"\n ItemID: " + TrainingItem.ItemID.GetTrainingName());
		return false;
	}
	// Nothing trains while the queue is empty or every queued item waits on hold.
	const bool bHadTrainingItem = not M_TTrainingQueue.IsEmpty() && not GetIsActiveItemWaitingOnHold();
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	const bool bCapacity = not bMatch || (M_LastOwnerJob != MAX_uint32 && FRTSOwnerView::CanAppend(*this));
	if (not RTSTrainingAdmission::Accept(bCapacity, M_TQueueCounts[TrainingItem.ItemID], TrainingItem.ItemID, M_HeldOptions))
	{
		return false;
	}
	if (bMatch)
	{
		FTrainingQueueItem Job = TrainingItem;
		FRTSOwnerView::InvalidateQueue(*this);
		Job.OwnerJob = ++M_LastOwnerJob;
		M_TTrainingQueue.Enqueue(MoveTemp(Job));
	}
	else
	{
		M_TTrainingQueue.Enqueue(TrainingItem);
	}
	M_OwningTrainer->OnTrainingItemAddedToQueue(TrainingItem.ItemID);
	// Count this item in the queue.
	M_TQueueCounts[TrainingItem.ItemID]++;
	// Start the queue timer if this is the first item that trains.
	if (not bHadTrainingItem)
	{
		const bool bPassedHeldItems = BringFirstReleasedItemToFront();
		if (not GetIsActiveItemWaitingOnHold())
		{
			if (bPassedHeldItems)
			{
				// The held head waits behind the new item; the bar starts over for the new item.
				StopQueueTimer(EStopTrainingQueueTimerReason::QueuePaused_RemovedActive_ResetProgressBar_QueueNotEmpty);
			}
			StartQueueTimer(false);
		}
	}
	RefreshTrainingMenuIfPrimary();
	bStarted = not bHadTrainingItem;
	return true;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSTrainingHoldTest, "RTS.Net.Orders.TrainingHold",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSTrainingHoldTest::RunTest(const FString&)
{
	const FTrainingOption Option;
	TSet<FTrainingOption> Held;
	Held.Add(Option);
	TestFalse(TEXT("Refusal"), RTSTrainingAdmission::Accept(false, 0, Option, Held));
	TestTrue(TEXT("Refusal preserves hold"), Held.Contains(Option));
	TestTrue(TEXT("Queue behind held job"), RTSTrainingAdmission::Accept(true, 1, Option, Held) && Held.Contains(Option));
	TestTrue(TEXT("New first job clears hold"), RTSTrainingAdmission::Accept(true, 0, Option, Held) && Held.IsEmpty());
	return true;
}
#endif
