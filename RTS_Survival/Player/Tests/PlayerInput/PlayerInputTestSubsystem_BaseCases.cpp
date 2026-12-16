// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerInputTestSubsystem.h"

#include "PlayerInputTestPrivate.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/SellMode/W_SellConfirmDialog.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/W_TrainingItem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/TechTree/TechItem/TechItem.h"
#include "RTS_Survival/TechTree/TechTreeBaseWidget/TechTree.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace PlayerInputTestBaseCases
{
	/** @brief What the tech tree shows of one item; its properties are Blueprint-facing, so they are read by name. */
	struct FTechItemView
	{
		ETechnology Technology = ETechnology::Tech_NONE;
		TMap<ERTSResourceType, int32> Costs;
		TArray<ETechnology> RequiredTechnologies;
	};

	ETechnology ReadTechnologyOfItem(const UTechItem* TechItem)
	{
		const FProperty* TechnologyProperty = FindFProperty<FProperty>(
			UTechItem::StaticClass(), FName(TEXT("Technology")));
		if (not IsValid(TechItem) || TechnologyProperty == nullptr
			|| TechnologyProperty->GetSize() != sizeof(ETechnology))
		{
			return ETechnology::Tech_NONE;
		}
		return *TechnologyProperty->ContainerPtrToValuePtr<ETechnology>(TechItem);
	}

	bool ReadTechItem(const UTechItem* TechItem, FTechItemView& OutView)
	{
		const FStructProperty* CostProperty = FindFProperty<FStructProperty>(
			UTechItem::StaticClass(), FName(TEXT("TechCost")));
		const FArrayProperty* RequirementsProperty = FindFProperty<FArrayProperty>(
			UTechItem::StaticClass(), FName(TEXT("Requirements")));
		if (not IsValid(TechItem) || CostProperty == nullptr || RequirementsProperty == nullptr
			|| CostProperty->Struct != FTechCost::StaticStruct())
		{
			return false;
		}
		OutView.Technology = ReadTechnologyOfItem(TechItem);
		OutView.Costs = CostProperty->ContainerPtrToValuePtr<FTechCost>(TechItem)->M_ResourceCostsMap;
		FScriptArrayHelper Requirements(
			RequirementsProperty, RequirementsProperty->ContainerPtrToValuePtr<void>(TechItem));
		const FObjectPropertyBase* RequirementProperty = CastField<FObjectPropertyBase>(RequirementsProperty->Inner);
		for (int32 Index = 0; RequirementProperty != nullptr && Index < Requirements.Num(); ++Index)
		{
			const UTechItem* RequiredItem = Cast<UTechItem>(
				RequirementProperty->GetObjectPropertyValue(Requirements.GetRawPtr(Index)));
			OutView.RequiredTechnologies.Add(ReadTechnologyOfItem(RequiredItem));
		}
		return OutView.Technology != ETechnology::Tech_NONE;
	}

	/** @return Whether a click on this item starts its research now: unresearched, unlocked and with a price. */
	bool GetCanResearchNow(const FTechItemView& View, const UPlayerTechManager& TechManager)
	{
		if (TechManager.HasTechResearched(View.Technology) || TechManager.GetIsResearchInProgress(View.Technology)
			|| not PlayerInputTestPrivate::GetHasPositiveAmount(View.Costs))
		{
			return false;
		}
		for (const ETechnology RequiredTechnology : View.RequiredTechnologies)
		{
			if (not TechManager.HasTechResearched(RequiredTechnology))
			{
				return false;
			}
		}
		return true;
	}

	ARTSRallyPointActor* FindRallyPointOf(const AActor& Trainer)
	{
		// The trainer keeps its rally point private; it spawns it with the trainer's actor as owner.
		for (TActorIterator<ARTSRallyPointActor> It(Trainer.GetWorld()); It; ++It)
		{
			if (It->GetOwner() == &Trainer)
			{
				return *It;
			}
		}
		return nullptr;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// 9. train_and_cancel: a left click on a training item queues it, two right clicks hold and cancel it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_TrainAndCancel()
{
	using namespace PlayerInputTestPrivate;
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	UTrainerComponent* Trainer = IsValid(Headquarters) ? Headquarters->GetTrainerComponent() : nullptr;
	if (not IsValid(Trainer))
	{
		FailCaseSetup(TEXT("no unpacked HQ with a trainer"));
		return;
	}
	if (M_Step == 1)
	{
		// What the training menu's building buttons do; the menu then shows this trainer's options.
		SelectUnit(Headquarters);
		AdvanceStep();
		return;
	}
	if (M_Step == 2 && GetStepRealSeconds() >= StepSettleRealSeconds)
	{
		TrainAndCancel_ClickOption(*Trainer);
		return;
	}
	if (M_Step == 3 && GetStepGameSeconds() >= TrainingPaySeconds)
	{
		TrainAndCancel_CheckPayment(*Trainer);
		TrainAndCancel_HoldOption(*Trainer);
		return;
	}
	if (M_Step == 4 && GetStepRealSeconds() >= StepSettleRealSeconds)
	{
		TrainAndCancel_CancelOption(*Trainer);
	}
}

void UPlayerInputTestSubsystem::TrainAndCancel_ClickOption(UTrainerComponent& Trainer)
{
	const UW_TrainingItem* TrainingItem = FindUnlockedTrainingItemWidget(Trainer);
	if (not Trainer.GetIsAbleToTrain() || not Trainer.GetIsQueueEmpty() || not IsValid(TrainingItem))
	{
		FailCaseSetup(FString::Printf(
			TEXT("the training menu shows no unlocked unit of the selected HQ (able_to_train=%d queue_empty=%d)"),
			Trainer.GetIsAbleToTrain() ? 1 : 0, Trainer.GetIsQueueEmpty() ? 1 : 0));
		return;
	}
	M_TrainOption = TrainingItem->GetTrainingItemState().ItemID;
	M_ResourcesBefore = ReadResources();
	if (not ClickTrainingItemWidget(M_TrainOption, true))
	{
		FailCaseSetup(TEXT("the training item widget has no OnClickedTrainingItem(bool) function"));
		return;
	}
	int32 TotalQueued = 0;
	const int32 QueuedOfOption = GetQueuedCount(Trainer, M_TrainOption, TotalQueued);
	Check(QueuedOfOption == 1 && TotalQueued == 1, TEXT("train_and_cancel_left_click_queues_one_item"),
	      FString::Printf(TEXT("option=%s queued_of_option=%d queued_total=%d"), *M_TrainOption.GetTrainingName(),
	                      QueuedOfOption, TotalQueued));
	AdvanceStep();
}

void UPlayerInputTestSubsystem::TrainAndCancel_CheckPayment(UTrainerComponent& Trainer)
{
	using namespace PlayerInputTestPrivate;
	// Training is paid per second of the queue, not on the click: the stock is down by what the item paid so far.
	const TMap<ERTSResourceType, int32> PaidProgress = Trainer.GetPaidProgressOfQueue();
	const TMap<ERTSResourceType, int32> ResourcesNow = ReadResources();
	bool bStockDownByPaidProgress = true;
	for (const TPair<ERTSResourceType, int32>& Paid : PaidProgress)
	{
		bStockDownByPaidProgress &= M_ResourcesBefore.FindRef(Paid.Key) - ResourcesNow.FindRef(Paid.Key) == Paid.Value;
	}
	Check(GetHasPositiveAmount(PaidProgress), TEXT("train_and_cancel_item_pays_while_it_trains"),
	      TEXT("paid=") + ResourceMapText(PaidProgress));
	Check(bStockDownByPaidProgress, TEXT("train_and_cancel_resources_reduced_by_paid_cost"),
	      FString::Printf(TEXT("paid=%s before=%s now=%s"), *ResourceMapText(PaidProgress),
	                      *ResourceMapText(M_ResourcesBefore), *ResourceMapText(ResourcesNow)));
}

void UPlayerInputTestSubsystem::TrainAndCancel_HoldOption(UTrainerComponent& Trainer)
{
	if (not ClickTrainingItemWidget(M_TrainOption, false))
	{
		FailCaseSetup(TEXT("the queued option's training item widget is gone"));
		return;
	}
	int32 TotalQueued = 0;
	const int32 QueuedOfOption = GetQueuedCount(Trainer, M_TrainOption, TotalQueued);
	Check(Trainer.GetIsOptionOnHold(M_TrainOption) && QueuedOfOption == 1,
	      TEXT("train_and_cancel_first_right_click_holds_the_item"),
	      FString::Printf(TEXT("on_hold=%d queued_of_option=%d"), Trainer.GetIsOptionOnHold(M_TrainOption) ? 1 : 0,
	                      QueuedOfOption));
	AdvanceStep();
}

void UPlayerInputTestSubsystem::TrainAndCancel_CancelOption(UTrainerComponent& Trainer)
{
	using namespace PlayerInputTestPrivate;
	// Read before the cancel: only the resources the item paid are compared, income of others does not matter.
	const TMap<ERTSResourceType, int32> PaidProgress = Trainer.GetPaidProgressOfQueue();
	if (not ClickTrainingItemWidget(M_TrainOption, false))
	{
		FailCaseSetup(TEXT("the held option's training item widget is gone"));
		return;
	}
	const TMap<ERTSResourceType, int32> ResourcesNow = ReadResources();
	bool bRefunded = true;
	for (const TPair<ERTSResourceType, int32>& Paid : PaidProgress)
	{
		bRefunded &= ResourcesNow.FindRef(Paid.Key) == M_ResourcesBefore.FindRef(Paid.Key);
	}
	Check(Trainer.GetIsQueueEmpty(), TEXT("train_and_cancel_second_right_click_empties_the_queue"));
	Check(bRefunded, TEXT("train_and_cancel_cancel_refunds_the_paid_cost"),
	      FString::Printf(TEXT("paid=%s before=%s now=%s"), *ResourceMapText(PaidProgress),
	                      *ResourceMapText(M_ResourcesBefore), *ResourceMapText(ResourcesNow)));
	FinishCase();
}

UW_TrainingItem* UPlayerInputTestSubsystem::FindTrainingItemWidget(const FTrainingOption& Option) const
{
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Widgets, UW_TrainingItem::StaticClass(), false);
	for (UUserWidget* Widget : Widgets)
	{
		UW_TrainingItem* TrainingItem = Cast<UW_TrainingItem>(Widget);
		if (IsValid(TrainingItem) && TrainingItem->GetTrainingItemState().ItemID == Option)
		{
			return TrainingItem;
		}
	}
	return nullptr;
}

UW_TrainingItem* UPlayerInputTestSubsystem::FindUnlockedTrainingItemWidget(const UTrainerComponent& Trainer) const
{
	for (const FTrainingOption& Option : Trainer.GetTrainingOptions())
	{
		// A field defense item starts a placement instead of queueing.
		if (Option.IsNone() || Option.UnitType == EAllUnitType::UNType_BuildingExpansion)
		{
			continue;
		}
		UW_TrainingItem* TrainingItem = FindTrainingItemWidget(Option);
		if (not IsValid(TrainingItem))
		{
			continue;
		}
		const FTrainingWidgetState State = TrainingItem->GetTrainingItemState();
		if (State.TrainingStatus == ETrainingItemStatus::TS_Unlocked
			&& State.TrainingStatusSecondRequirement == ETrainingItemStatus::TS_Unlocked)
		{
			return TrainingItem;
		}
	}
	return nullptr;
}

bool UPlayerInputTestSubsystem::ClickTrainingItemWidget(const FTrainingOption& Option, const bool bIsLeftClick) const
{
	// What the item's button calls when the player clicks it.
	struct FClickParameters
	{
		bool bIsLeftClick;
	};
	UW_TrainingItem* TrainingItem = FindTrainingItemWidget(Option);
	UFunction* ClickFunction = IsValid(TrainingItem)
		                           ? TrainingItem->FindFunction(FName(PlayerInputTestPrivate::TrainingItemClickFunction))
		                           : nullptr;
	if (ClickFunction == nullptr || ClickFunction->ParmsSize != sizeof(FClickParameters))
	{
		return false;
	}
	FClickParameters Parameters{bIsLeftClick};
	TrainingItem->ProcessEvent(ClickFunction, &Parameters);
	return true;
}

int32 UPlayerInputTestSubsystem::GetQueuedCount(const UTrainerComponent& Trainer, const FTrainingOption& Option,
                                                int32& OutTotalQueued) const
{
	int32 ActiveOptionIndex = INDEX_NONE;
	int32 TimeRemaining = 0;
	bool bIsPausedByResources = false;
	const TMap<FTrainingOption, int32> QueueState = Trainer.GetCurrentTrainingQueueState(
		ActiveOptionIndex, TimeRemaining, bIsPausedByResources);
	OutTotalQueued = 0;
	for (const TPair<FTrainingOption, int32>& Queued : QueueState)
	{
		OutTotalQueued += Queued.Value;
	}
	return QueueState.FindRef(Option);
}

// ---------------------------------------------------------------------------------------------------------------
// 10. rally_point: with a trainer selected, a right click on ground moves its rally point there
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_RallyPoint()
{
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	UTrainerComponent* Trainer = IsValid(Headquarters) ? Headquarters->GetTrainerComponent() : nullptr;
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain() || not Trainer->GetUsesRallyPoint())
	{
		FailCaseSetup(TEXT("no unpacked HQ whose trainer uses a rally point"));
		return;
	}
	if (M_Step == 1)
	{
		SelectUnit(Headquarters);
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() >= PlayerInputTestPrivate::StepSettleRealSeconds)
	{
		RallyPoint_ClickAndCheck(*Headquarters);
	}
}

void UPlayerInputTestSubsystem::RallyPoint_ClickAndCheck(ANomadicVehicle& Headquarters)
{
	using namespace PlayerInputTestPrivate;
	const ARTSRallyPointActor* RallyPoint = PlayerInputTestBaseCases::FindRallyPointOf(Headquarters);
	FVector HitLocation = FVector::ZeroVector;
	FString Reason = TEXT("the HQ has no rally point actor");
	bool bCursorOnGround = false;
	for (const FVector& Offset : RallySpotOffsets)
	{
		FVector Spot;
		// Away from where the rally point already is, so the check cannot pass without the click.
		const bool bIsNewSpot = IsValid(RallyPoint)
			&& GlobalAbilityHelpers::TryFindGroundLocation(this, Headquarters.GetActorLocation() + Offset, Spot)
			&& FVector::Dist2D(RallyPoint->GetActorLocation(), Spot) > 2.f * RallyPointToleranceCm;
		if (bIsNewSpot && PointCursorAt(Spot, nullptr, HitLocation, Reason))
		{
			bCursorOnGround = true;
			break;
		}
	}
	if (not bCursorOnGround || not RightClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	const float RallyError = FVector::Dist2D(RallyPoint->GetActorLocation(), HitLocation);
	Check(RallyError <= RallyPointToleranceCm, TEXT("rally_point_moves_to_the_clicked_ground"),
	      FString::Printf(TEXT("rally=%s clicked=%s error=%.0f"), *RallyPoint->GetActorLocation().ToCompactString(),
	                      *HitLocation.ToCompactString(), RallyError));
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 11. research: a click on a tech tree item starts its research and pays for it
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Research()
{
	using namespace PlayerInputTestPrivate;
	ACPPController* Controller = GetController();
	if (M_Step == 1)
	{
		UMainGameUI* MainGameUI = Controller->GetMainMenuUI();
		if (not IsValid(MainGameUI))
		{
			FailCaseSetup(TEXT("no main game UI to open the tech tree from"));
			return;
		}
		// What the tech tree button does; the tree loads, covers the screen and pauses the game.
		bM_IsTechTreeOpen = true;
		MainGameUI->OpenTechTree();
		AdvanceStep();
		return;
	}
	if (M_Step > 2)
	{
		Research_CloseTechTree();
		return;
	}
	TArray<UUserWidget*> TechItems;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), TechItems, UTechItem::StaticClass(), false);
	if (not TechItems.IsEmpty())
	{
		Research_ClickTechItemAndCheck();
		AdvanceStep();
		return;
	}
	if (GetStepRealSeconds() > TechTreeLoadTimeoutRealSeconds)
	{
		Check(false, TEXT("research_setup"), TEXT("the tech tree showed no tech items after its button was used"));
		AdvanceStep();
	}
}

void UPlayerInputTestSubsystem::Research_ClickTechItemAndCheck()
{
	using namespace PlayerInputTestPrivate;
	const UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	TArray<UUserWidget*> TechItems;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), TechItems, UTechItem::StaticClass(), false);
	UTechItem* ItemToClick = nullptr;
	PlayerInputTestBaseCases::FTechItemView ViewToClick;
	for (UUserWidget* Widget : TechItems)
	{
		PlayerInputTestBaseCases::FTechItemView View;
		UTechItem* TechItem = Cast<UTechItem>(Widget);
		if (IsValid(TechManager) && PlayerInputTestBaseCases::ReadTechItem(TechItem, View)
			&& PlayerInputTestBaseCases::GetCanResearchNow(View, *TechManager))
		{
			ItemToClick = TechItem;
			ViewToClick = View;
			break;
		}
	}
	if (not IsValid(ItemToClick))
	{
		Check(false, TEXT("research_setup"),
		      FString::Printf(TEXT("none of the %d tech items is unresearched, unlocked and priced"), TechItems.Num()));
		return;
	}
	const TMap<ERTSResourceType, int32> ResourcesBefore = ReadResources();
	// What the item's button calls when the player clicks it.
	ItemToClick->OnClickedTech();
	const TMap<ERTSResourceType, int32> ResourcesAfter = ReadResources();
	bool bPaid = true;
	for (const TPair<ERTSResourceType, int32>& Cost : ViewToClick.Costs)
	{
		bPaid &= ResourcesBefore.FindRef(Cost.Key) - ResourcesAfter.FindRef(Cost.Key) == Cost.Value;
	}
	const FString TechnologyText = UEnum::GetValueAsString(ViewToClick.Technology);
	Check(TechManager->GetIsResearchInProgress(ViewToClick.Technology), TEXT("research_click_starts_the_research"),
	      TechnologyText);
	Check(bPaid, TEXT("research_click_pays_the_cost"),
	      FString::Printf(TEXT("%s cost=%s before=%s after=%s"), *TechnologyText, *ResourceMapText(ViewToClick.Costs),
	                      *ResourceMapText(ResourcesBefore), *ResourceMapText(ResourcesAfter)));
}

void UPlayerInputTestSubsystem::Research_CloseTechTree()
{
	ACPPController* Controller = GetController();
	TArray<UUserWidget*> TechTrees;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), TechTrees, UTechTree::StaticClass(), false);
	for (UUserWidget* TechTree : TechTrees)
	{
		// What the tree's back button does: world rendering back on, the game UI back and the game unpaused.
		UFunction* BackFunction = IsValid(TechTree)
			                          ? TechTree->FindFunction(FName(PlayerInputTestPrivate::TechTreeBackFunction))
			                          : nullptr;
		if (BackFunction != nullptr && BackFunction->ParmsSize == 0)
		{
			TechTree->ProcessEvent(BackFunction, nullptr);
		}
	}
	if (Controller->GetIsPlayerInTechTree())
	{
		// The tree never showed or has no back function: leave it the hard way, the sell mode refuses to run in it.
		LogNote(TEXT("tech tree closed without its back button"));
		Controller->SetIsPlayerInTechTree(false);
		UGameViewportClient* ViewportClient = GetWorld()->GetGameViewport();
		if (IsValid(ViewportClient))
		{
			ViewportClient->bDisableWorldRendering = false;
		}
	}
	bM_IsTechTreeOpen = false;
	FinishCase();
}

// ---------------------------------------------------------------------------------------------------------------
// 12. sell: in sell mode a left click on a building and the confirm button sell it for a refund
// ---------------------------------------------------------------------------------------------------------------

void UPlayerInputTestSubsystem::TickCase_Sell()
{
	using namespace PlayerInputTestPrivate;
	ACPPController* Controller = GetController();
	ANomadicVehicle* Factory = M_Factory.Get();
	if (M_Step == 4)
	{
		if (GetStepRealSeconds() < SellTeardownRealSeconds)
		{
			return;
		}
		Check(not IsValid(Factory), TEXT("sell_building_is_gone"), GetNameSafe(Factory));
		FinishCase();
		return;
	}
	if (not IsValid(Factory) || Factory->GetNomadicStatus() != ENomadStatus::Building)
	{
		FailCaseSetup(TEXT("no unpacked factory to sell"));
		return;
	}
	if (M_Step == 1)
	{
		// What the minimap's sell button does on a click.
		Controller->ToggleSellMode();
		if (not Controller->GetIsSellModeActive())
		{
			FailCaseSetup(TEXT("the sell button did not start the sell mode"));
			return;
		}
		AdvanceStep();
		return;
	}
	if (M_Step == 2 && GetStepRealSeconds() >= StepSettleRealSeconds)
	{
		Sell_ClickBuilding(*Factory);
		return;
	}
	if (M_Step == 3 && GetStepRealSeconds() >= SellDialogGraceRealSeconds)
	{
		Sell_ConfirmAndCheck(*Factory);
	}
}

void UPlayerInputTestSubsystem::Sell_ClickBuilding(ANomadicVehicle& Factory)
{
	FVector HitLocation;
	FString Reason;
	if (not PointCursorAtActor(&Factory, HitLocation, Reason) || not LeftClick())
	{
		FailCaseSetup(Reason);
		return;
	}
	Check(not Factory.GetIsBeingSold(), TEXT("sell_click_does_not_sell_before_the_confirm"));
	if (not GetIsSellConfirmDialogOpen())
	{
		FailCaseSetup(TEXT("the click on the building opened no sell confirm dialog"));
		return;
	}
	AdvanceStep();
}

void UPlayerInputTestSubsystem::Sell_ConfirmAndCheck(ANomadicVehicle& Factory)
{
	using namespace PlayerInputTestPrivate;
	// Read in the same frame as the sale: income cannot pass for the refund.
	const TMap<ERTSResourceType, int32> ResourcesBefore = ReadResources();
	if (not PressSellConfirm())
	{
		FailCaseSetup(TEXT("the sell confirm dialog has no OnSellClicked function"));
		return;
	}
	const TMap<ERTSResourceType, int32> ResourcesAfter = ReadResources();
	TMap<ERTSResourceType, int32> Refund;
	bool bNothingLost = true;
	for (const TPair<ERTSResourceType, int32>& Before : ResourcesBefore)
	{
		const int32 Gained = ResourcesAfter.FindRef(Before.Key) - Before.Value;
		bNothingLost &= Gained >= 0;
		if (Gained > 0)
		{
			Refund.Add(Before.Key, Gained);
		}
	}
	Check(Factory.GetIsBeingSold(), TEXT("sell_confirm_sells_the_building"));
	Check(GetHasPositiveAmount(Refund) && bNothingLost, TEXT("sell_confirm_pays_a_refund"),
	      TEXT("refund=") + ResourceMapText(Refund));
	AdvanceStep();
}

bool UPlayerInputTestSubsystem::GetIsSellConfirmDialogOpen() const
{
	TArray<UUserWidget*> Dialogs;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Dialogs, UW_SellConfirmDialog::StaticClass(), false);
	for (const UUserWidget* Widget : Dialogs)
	{
		const UW_SellConfirmDialog* Dialog = Cast<UW_SellConfirmDialog>(Widget);
		if (IsValid(Dialog) && Dialog->GetIsOpen())
		{
			return true;
		}
	}
	return false;
}

bool UPlayerInputTestSubsystem::PressSellConfirm() const
{
	TArray<UUserWidget*> Dialogs;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Dialogs, UW_SellConfirmDialog::StaticClass(), false);
	for (UUserWidget* Widget : Dialogs)
	{
		UW_SellConfirmDialog* Dialog = Cast<UW_SellConfirmDialog>(Widget);
		// The dialog's Sell button handler: closes the plate, then answers the sell mode.
		UFunction* SellClicked = IsValid(Dialog) && Dialog->GetIsOpen()
			                         ? Dialog->FindFunction(FName(PlayerInputTestPrivate::SellConfirmFunction))
			                         : nullptr;
		if (SellClicked != nullptr && SellClicked->ParmsSize == 0)
		{
			Dialog->ProcessEvent(SellClicked, nullptr);
			return true;
		}
	}
	return false;
}

#endif
