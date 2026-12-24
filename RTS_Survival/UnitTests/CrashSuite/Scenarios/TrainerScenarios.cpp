// Copyright (C) Bas Blokzijl - All rights reserved.

// Training queues: the trainer, the hidden pre-spawned unit, the requirement, the rally target or the field defense
// dies while an item waits, loads or finishes. Every scenario builds its own German HQ through the game's own order.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/W_TrainingItem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Requirement/UnitRequirement/UnitRequirement.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSCrashSuite::Training::Trainer
{
	const TCHAR* const GermanHqPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const TCHAR* const RequiredSquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	// A target every squad can act on (capture), as the rally target test uses it.
	const TCHAR* const RallyTargetPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/Bunkers/BP_CaptureBunker_37MM.BP_CaptureBunker_37MM_C");
	// The sale refuses a headquarters.
	const TCHAR* const GermanBarracksPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT1/OpelBlitz_Barracks/Ger_Barracks_Truck.Ger_Barracks_Truck_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 ShortTrainingSeconds = 3;
	constexpr int32 LongTrainingSeconds = 30;
	constexpr int32 ItemsInQueue = 3;
	constexpr int32 ItemRadixiteCost = 30;
	constexpr float SpawnSettleSeconds = 0.5f;
	constexpr float ConversionStartSeconds = 1.f;
	constexpr float BuildTimeoutSeconds = 30.f;
	constexpr float LoadTimeoutSeconds = 12.f;
	constexpr float AfterKillSeconds = 4.f;
	constexpr float RequirementCheckSeconds = 1.5f;
	constexpr float PitDistance = 1600.f;
	constexpr float TargetDistance = 900.f;

	struct FTrainerState
	{
		TWeakObjectPtr<ANomadicVehicle> Hq;
		TWeakObjectPtr<AActor> Helper;
		TWeakObjectPtr<AActor> Hidden;
		TWeakObjectPtr<ABuildingExpansion> Pit;
		TArray<TWeakObjectPtr<AActor>> ExpansionsBefore;
		FTrainingOption Option;
		FTrainingOption SecondOption;
		TMap<ERTSResourceType, int32> ResourcesBefore;
		TArray<TWeakObjectPtr<UUserWidget>> Widgets;
		int32 QueuedBeforeClick = 0;
	};

	// Which option a run trains: another class per run keeps some loads cold.
	int32 GRunCounter = 0;

	UTrainerComponent* GetTrainer(const FTrainerState& State)
	{
		ANomadicVehicle* Hq = State.Hq.Get();
		return IsValid(Hq) ? Hq->GetTrainerComponent() : nullptr;
	}

	// Null once the HQ is dead: the player cannot give orders to a wreck.
	UTrainerComponent* GetLivingTrainer(const FTrainerState& State)
	{
		return RTSFunctionLibrary::RTSIsValid(State.Hq.Get()) ? GetTrainer(State) : nullptr;
	}

	TArray<AActor*> GetHqVictim(const FTrainerState& State)
	{
		return TArray<AActor*>{State.Hq.Get()};
	}

	// Waits end early once the building is gone: nothing they wait for can happen any more.
	bool GetIsTrainerGone(const FTrainerState& State)
	{
		return not RTSFunctionLibrary::RTSIsValid(State.Hq.Get());
	}

	int32 GetQueuedTotal(const FTrainerState& State)
	{
		const UTrainerComponent* Trainer = GetTrainer(State);
		if (not IsValid(Trainer))
		{
			return 0;
		}
		int32 ActiveIndex = INDEX_NONE;
		int32 SecondsLeft = 0;
		bool bIsShort = false;
		int32 Queued = 0;
		for (const TPair<FTrainingOption, int32>& Count
		     : Trainer->GetCurrentTrainingQueueState(ActiveIndex, SecondsLeft, bIsShort))
		{
			Queued += Count.Value;
		}
		return Queued;
	}

	TArray<FTrainingOption> GetUnitOptions(const UTrainerComponent& Trainer)
	{
		TArray<FTrainingOption> Options = Trainer.GetTrainingOptions();
		const ARTSAsyncSpawner* Spawner = Trainer.GetAsyncSpawner();
		Options.RemoveAll([Spawner](const FTrainingOption& Option)
		{
			return Option.IsNone() || Option.UnitType == EAllUnitType::UNType_BuildingExpansion
				|| not IsValid(Spawner) || not Spawner->GetHasClassForTrainingOption(Option);
		});
		return Options;
	}

	FTrainingOption ChooseOption(const UTrainerComponent& Trainer, const int32 Offset, const bool bPreferSquad)
	{
		TArray<FTrainingOption> Options = GetUnitOptions(Trainer);
		const bool bHasSquad = Options.ContainsByPredicate([](const FTrainingOption& Option)
		{
			return Option.UnitType == EAllUnitType::UNType_Squad;
		});
		if (bPreferSquad && bHasSquad)
		{
			Options.RemoveAll([](const FTrainingOption& Option) { return Option.UnitType != EAllUnitType::UNType_Squad; });
		}
		return Options.IsEmpty() ? FTrainingOption() : Options[(GRunCounter + Offset) % Options.Num()];
	}

	// Built field for field as the training menu builds a clicked item.
	FTrainingQueueItem MakeItem(const UTrainerComponent& Trainer, const FTrainingOption& Option, const int32 Seconds,
	                            const int32 RadixiteCost)
	{
		FTrainingQueueItem Item;
		Item.ItemID = Option;
		Item.TotalTrainingTime = Seconds;
		Item.RemainingTrainingTime = Seconds;
		Item.WidgetIndex = Trainer.GetTrainingOptions().IndexOfByKey(Option);
		if (RadixiteCost > 0)
		{
			Item.TotalResourceCosts.Add(ERTSResourceType::Resource_Radixite, RadixiteCost);
			Item.RemainingResourceCosts = Item.TotalResourceCosts;
		}
		return Item;
	}

	void QueueItem(FScenario& Scenario, UTrainerComponent& Trainer, const FTrainingQueueItem& Item)
	{
		bool bStarted = false;
		(void)Scenario.Check(Trainer.TryAddToQueue(Item, bStarted), TEXT("item_queued"));
	}

	void QueueOptions(FScenario& Scenario, FTrainerState& State, const int32 Count, const int32 Seconds,
	                  const bool bPreferSquad)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		if (not Scenario.Check(IsValid(Trainer), TEXT("trainer_alive_for_queue")))
		{
			return;
		}
		State.Option = ChooseOption(*Trainer, 0, bPreferSquad);
		State.SecondOption = ChooseOption(*Trainer, 1, bPreferSquad);
		if (not Scenario.Check(not State.Option.IsNone(), TEXT("trainer_has_unit_option")))
		{
			return;
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FTrainingOption& Option = Index % 2 == 0 ? State.Option : State.SecondOption;
			QueueItem(Scenario, *Trainer, MakeItem(*Trainer, Option, Seconds, 0));
		}
	}

	void OrderBuilding(FScenario& Scenario, const FTrainerState& State)
	{
		ANomadicVehicle* Hq = State.Hq.Get();
		if (not Scenario.Check(IsValid(Hq), TEXT("hq_spawned")))
		{
			return;
		}
		const ECommandQueueError Error = Hq->CreateBuildingAtLocation(Hq->GetActorLocation(), Hq->GetActorRotation(),
		                                                              true);
		(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("hq_build_ordered"));
	}

	bool GetIsHqReady(const FTrainerState& State)
	{
		const UTrainerComponent* Trainer = GetTrainer(State);
		if (IsValid(Trainer) && Trainer->GetIsAbleToTrain())
		{
			return true;
		}
		// Headless runs never draw the truck, so its expansion montage may never finish on its own.
		if (ANomadicVehicle* Hq = State.Hq.Get())
		{
			(void)Hq->ShippingTest_ForceFinishConversionToBuilding();
		}
		return false;
	}

	// State->Hq is the training building; a barracks where the scenario needs one that can be sold.
	void AddBuiltHq(FScenario& Scenario, const TSharedRef<FTrainerState>& State,
	                const TCHAR* BuildingPath = GermanHqPath)
	{
		Scenario.Do(TEXT("spawn building"), [&Scenario, State, BuildingPath]
		{
			++GRunCounter;
			State->Hq = Scenario.SpawnUnitAs<ANomadicVehicle>(BuildingPath, HumanPlayer,
			                                                  Scenario.GetGround(FVector::ZeroVector));
		});
		Scenario.Wait(SpawnSettleSeconds);
		Scenario.Do(TEXT("order building"), [&Scenario, State] { OrderBuilding(Scenario, *State); });
		Scenario.Wait(ConversionStartSeconds);
		Scenario.WaitUntil(TEXT("hq can train"), [State] { return GetIsHqReady(*State); }, BuildTimeoutSeconds);
	}

	bool GetHasTrainingProgress(const FTrainerState& State)
	{
		float Progress = 0.f;
		const UTrainerComponent* Trainer = GetTrainer(State);
		return GetIsTrainerGone(State)
			|| (IsValid(Trainer) && Trainer->GetActiveTrainingProgress(Progress) && Progress > 0.f);
	}

	// The unit the spawner holds hidden at the building until its item completes.
	bool FindHiddenUnit(const FScenario& Scenario, FTrainerState& State)
	{
		const UTrainerComponent* Trainer = GetTrainer(State);
		const ARTSAsyncSpawner* Spawner = IsValid(Trainer) ? Trainer->GetAsyncSpawner() : nullptr;
		UClass* UnitClass = IsValid(Spawner) ? Spawner->GetTrainingOptionClass(State.Option).Get() : nullptr;
		if (GetIsTrainerGone(State))
		{
			return true;
		}
		if (UnitClass == nullptr)
		{
			return false;
		}
		for (TActorIterator<AActor> It(&Scenario.GetWorld(), UnitClass); It; ++It)
		{
			State.Hidden = *It;
			return true;
		}
		return false;
	}

	void CancelActiveOption(FScenario& Scenario, const FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Trainer) || not IsValid(Player))
		{
			return;
		}
		Player->SelectSingleUnitFromUI(State.Hq.Get());
		const int32 QueuedBefore = GetQueuedTotal(State);
		(void)Scenario.Check(Trainer->SetOptionOnHold(State.Option, true), TEXT("active_option_held"));
		(void)Scenario.Check(Trainer->RemoveLastInstanceOfTypeFromQueue(State.Option), TEXT("active_option_cancelled"));
		(void)Scenario.Check(GetQueuedTotal(State) == QueuedBefore - 1, TEXT("one_item_left_the_queue"));
	}

	// The option to cancel is queued once, at the head, so that removing "the last one" removes the loading item.
	void QueueSingleHead(FScenario& Scenario, FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		if (not Scenario.Check(IsValid(Trainer), TEXT("trainer_alive_for_queue")))
		{
			return;
		}
		State.Option = ChooseOption(*Trainer, 0, false);
		State.SecondOption = ChooseOption(*Trainer, 1, false);
		if (not Scenario.Check(not (State.Option == State.SecondOption), TEXT("two_different_options")))
		{
			return;
		}
		QueueItem(Scenario, *Trainer, MakeItem(*Trainer, State.Option, ShortTrainingSeconds, 0));
		for (int32 Index = 1; Index < ItemsInQueue; ++Index)
		{
			QueueItem(Scenario, *Trainer, MakeItem(*Trainer, State.SecondOption, ShortTrainingSeconds, 0));
		}
	}

	void ResetSelection(const FScenario& Scenario)
	{
		if (ACPPController* Player = Scenario.GetPlayer())
		{
			Player->ResetSelectionArrays();
		}
	}

	void RememberResources(const FScenario& Scenario, FTrainerState& State)
	{
		const ACPPController* Player = Scenario.GetPlayer();
		const UPlayerResourceManager* Resources = IsValid(Player) ? Player->GetPlayerResourceManager() : nullptr;
		if (not IsValid(Resources))
		{
			return;
		}
		for (const ERTSResourceType Resource : {
			     ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
			     ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel
		     })
		{
			State.ResourcesBefore.Add(Resource, Resources->GetResourceAmount(Resource));
		}
	}

	void RestoreResources(const FScenario& Scenario, const FTrainerState& State)
	{
		const ACPPController* Player = Scenario.GetPlayer();
		UPlayerResourceManager* Resources = IsValid(Player) ? Player->GetPlayerResourceManager() : nullptr;
		if (not IsValid(Resources))
		{
			return;
		}
		for (const TPair<ERTSResourceType, int32>& Saved : State.ResourcesBefore)
		{
			const int32 Difference = Resources->GetResourceAmount(Saved.Key) - Saved.Value;
			if (Difference > 0)
			{
				Resources->SubtractResource(Saved.Key, Difference);
			}
			if (Difference < 0)
			{
				(void)Resources->AddResource(Saved.Key, -Difference);
			}
		}
	}

	TArray<FTrainingOption> GetPitOptions(const UTrainerComponent& Trainer)
	{
		TArray<FTrainingOption> Options = Trainer.GetTrainingOptions();
		Options.RemoveAll([](const FTrainingOption& Option)
		{
			const EBuildingExpansionType Type = static_cast<EBuildingExpansionType>(Option.SubtypeValue);
			// Trenches, barriers and trench positions never go through the queue.
			return Option.IsNone() || Option.UnitType != EAllUnitType::UNType_BuildingExpansion
				|| Type == EBuildingExpansionType::BTX_GerFieldTrench
				|| Type == EBuildingExpansionType::BTX_GerBarbedWireLine
				|| Type == EBuildingExpansionType::BTX_GerHedgehogLine
				|| Global_GetIsTrenchModificationBxpType(Type);
		});
		return Options;
	}

	void QueuePit(FScenario& Scenario, FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		if (not Scenario.Check(IsValid(Trainer), TEXT("trainer_alive_for_pit")))
		{
			return;
		}
		const TArray<FTrainingOption> Pits = GetPitOptions(*Trainer);
		if (not Scenario.Check(not Pits.IsEmpty(), TEXT("trainer_has_field_defense")))
		{
			return;
		}
		State.ExpansionsBefore.Reset();
		for (TActorIterator<ABuildingExpansion> It(&Scenario.GetWorld()); It; ++It)
		{
			State.ExpansionsBefore.Add(*It);
		}
		const FTrainingOption PitOption = Pits[GRunCounter % Pits.Num()];
		FFieldDefensePlacement Placement;
		Placement.BxpType = static_cast<EBuildingExpansionType>(PitOption.SubtypeValue);
		Placement.Location = Scenario.GetGround(FVector(PitDistance, 0.f, 0.f));
		(void)Scenario.Check(Trainer->AddFieldDefenseToQueue(
			                     MakeItem(*Trainer, PitOption, LongTrainingSeconds, 0), nullptr, Placement),
		                     TEXT("field_defense_queued"));
	}

	bool FindPit(const FScenario& Scenario, FTrainerState& State)
	{
		for (TActorIterator<ABuildingExpansion> It(&Scenario.GetWorld()); It; ++It)
		{
			if (not State.ExpansionsBefore.Contains(*It))
			{
				State.Pit = *It;
				return true;
			}
		}
		return false;
	}

	// Queues the first unit option of the tab the menu opens on, so that its button is on screen.
	void QueueShownOption(FScenario& Scenario, FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		if (not Scenario.Check(IsValid(Trainer) && not Trainer->GetTrainingSubSections().IsEmpty(), TEXT("menu_setup")))
		{
			return;
		}
		const TArray<FTrainingOption> UnitOptions = GetUnitOptions(*Trainer);
		for (const FTrainingOption& Option : Trainer->GetTrainingSubSections()[0].Options)
		{
			if (UnitOptions.Contains(Option))
			{
				State.Option = Option;
				break;
			}
		}
		if (not Scenario.Check(not State.Option.IsNone(), TEXT("shown_tab_has_unit_option")))
		{
			return;
		}
		QueueItem(Scenario, *Trainer, MakeItem(*Trainer, State.Option, ShortTrainingSeconds, 0));
	}

	void CollectTrainingWidgets(FScenario& Scenario, FTrainerState& State)
	{
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&Scenario.GetWorld(), Widgets, UW_TrainingItem::StaticClass(), false);
		for (UUserWidget* Widget : Widgets)
		{
			const UW_TrainingItem* Item = Cast<UW_TrainingItem>(Widget);
			if (IsValid(Item) && Item->GetTrainingItemState().ItemID == State.Option)
			{
				State.Widgets.Add(Widget);
			}
		}
		(void)Scenario.Check(not State.Widgets.IsEmpty(), TEXT("training_button_found"));
		State.QueuedBeforeClick = GetQueuedTotal(State);
	}

	void ClickTrainingWidgets(const FTrainerState& State)
	{
		struct FClickParameters
		{
			bool bIsLeftClick;
		};
		for (const TWeakObjectPtr<UUserWidget>& Widget : State.Widgets)
		{
			UW_TrainingItem* Item = Cast<UW_TrainingItem>(Widget.Get());
			UFunction* Click = IsValid(Item) ? Item->FindFunction(TEXT("OnClickedTrainingItem")) : nullptr;
			if (Click == nullptr)
			{
				continue;
			}
			// Left queues another, right holds or cancels.
			for (const bool bIsLeftClick : {true, false})
			{
				FClickParameters Parameters{bIsLeftClick};
				Item->ProcessEvent(Click, &Parameters);
			}
		}
	}

	// The player keeps queueing on the trainer when it survived (one victim was something else).
	void QueueOnSurvivor(FScenario& Scenario, FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		if (not IsValid(Trainer) || State.Option.IsNone())
		{
			return;
		}
		QueueItem(Scenario, *Trainer, MakeItem(*Trainer, State.Option, ShortTrainingSeconds, 0));
	}

	void SpawnRequiredSquad(FScenario& Scenario, FTrainerState& State)
	{
		State.Helper = Scenario.SpawnUnit(RequiredSquadPath, HumanPlayer,
		                                  Scenario.GetGround(FVector(TargetDistance, TargetDistance, 0.f)));
	}

	void QueueWithRequirement(FScenario& Scenario, FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		const AActor* Required = State.Helper.Get();
		const URTSComponent* RequiredRts = IsValid(Required) ? Required->FindComponentByClass<URTSComponent>() : nullptr;
		if (not Scenario.Check(IsValid(Trainer) && IsValid(RequiredRts), TEXT("requirement_setup")))
		{
			return;
		}
		State.Option = ChooseOption(*Trainer, 0, true);
		State.SecondOption = ChooseOption(*Trainer, 1, true);
		for (int32 Index = 0; Index < ItemsInQueue; ++Index)
		{
			UUnitRequirement* Requirement = NewObject<UUnitRequirement>(Trainer);
			Requirement->InitUnitRequirement(RequiredRts->GetUnitTrainingOption());
			(void)Scenario.Check(Requirement->CheckIsRequirementMet(Trainer, false), TEXT("requirement_met_at_queue"));
			FTrainingQueueItem Item = MakeItem(*Trainer, State.Option, ShortTrainingSeconds, 0);
			Item.RequirementKey = Trainer->RegisterRequirementSnapshot(Requirement);
			QueueItem(Scenario, *Trainer, Item);
		}
		QueueItem(Scenario, *Trainer, MakeItem(*Trainer, State.SecondOption, ShortTrainingSeconds, 0));
	}

	void SetRallyOnTarget(FScenario& Scenario, FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		UClass* TargetClass = LoadClass<AActor>(nullptr, RallyTargetPath);
		AActor* Target = TargetClass != nullptr
			                 ? Scenario.GetWorld().SpawnActor<AActor>(
				                 TargetClass, Scenario.GetGround(FVector(TargetDistance, -TargetDistance, 0.f)),
				                 FRotator::ZeroRotator)
			                 : nullptr;
		Scenario.Track(Target);
		State.Helper = Target;
		if (not Scenario.Check(IsValid(Trainer) && IsValid(Target), TEXT("rally_setup")))
		{
			return;
		}
		Trainer->MoveRallyPointToTarget(Target->GetActorLocation(), Target, ERallyPointAction::Capture);
		bool bIsOnTarget = false;
		for (TActorIterator<ARTSRallyPointActor> It(&Scenario.GetWorld()); It; ++It)
		{
			bIsOnTarget |= It->GetRallyTarget() == Target;
		}
		(void)Scenario.Check(bIsOnTarget, TEXT("rally_point_on_target"));
	}

	// The player's own way to place a field defense: preview at the spot, then the confirming click.
	void StartPitPlacement(FScenario& Scenario, FTrainerState& State)
	{
		UTrainerComponent* Trainer = GetLivingTrainer(State);
		ACPPController* Player = Scenario.GetPlayer();
		if (not Scenario.Check(IsValid(Trainer) && IsValid(Player), TEXT("placement_setup")))
		{
			return;
		}
		const TArray<FTrainingOption> Pits = GetPitOptions(*Trainer);
		if (not Scenario.Check(not Pits.IsEmpty(), TEXT("trainer_has_field_defense")))
		{
			return;
		}
		Player->StartFieldDefensePlacement(
			Trainer, MakeItem(*Trainer, Pits[GRunCounter % Pits.Num()], LongTrainingSeconds, 0), nullptr);
	}

	void ConfirmPitPlacement(FScenario& Scenario)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player) || not Player->MapTest_GetIsFieldDefensePreviewActive())
		{
			return;
		}
		float InclineDegrees = 0.f;
		const bool bIsPlaced = Player->MapTest_PlaceFieldDefenseAt(
			Scenario.GetGround(FVector(PitDistance, 0.f, 0.f)), InclineDegrees);
		(void)Scenario.Check(bIsPlaced || Scenario.GetHasKilled(), TEXT("field_defense_placed"));
	}

	// A preview that survived its trainer or the run is cancelled with escape; then no menu may stay open.
	void CancelLeftoverPlacement(const FScenario& Scenario)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player) || not Player->MapTest_GetIsFieldDefensePreviewActive())
		{
			return;
		}
		if (UFunction* Escape = Player->FindFunction(TEXT("OnHitEscape")))
		{
			Player->ProcessEvent(Escape, nullptr);
		}
		Player->CloseEscapeMenu();
	}

	void SellHq(FScenario& Scenario, const FTrainerState& State)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player) || not State.Hq.IsValid())
		{
			return;
		}
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::SellActor;
		Command.Target.Actor = State.Hq.Get();
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(*Player, Command, Result);
		(void)Scenario.Check(Scenario.GetHasKilled() || Result.bActionResult, TEXT("hq_sold"));
	}

	void OrderPackUp(FScenario& Scenario, const FTrainerState& State)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player) || not RTSFunctionLibrary::RTSIsValid(State.Hq.Get()))
		{
			return;
		}
		FRTSPlayerCommand Command;
		Command.Type = ERTSPlayerCommandType::UnitOrder;
		Command.UnitOrderKind = ERTSUnitOrderKind::ConvertToVehicle;
		Command.Flags = RTSPlayerCommandFlags::ResetQueue;
		Command.Units.AddDefaulted_GetRef().Unit.Actor = State.Hq.Get();
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(*Player, Command, Result);
	}
}

using namespace RTSCrashSuite;

// The building dies right after queueing, while the first unit's class loads and in the tick the unit is released.
RTS_CRASH_SCENARIO(FTrainingQueueTrainerDies, "Training.Trainer.QueueDies", EGroup::Field, TEXT("queued"),
                   TEXT("loading"), TEXT("released"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("queue"), [&Scenario, State]
	{
		QueueOptions(Scenario, *State, ItemsInQueue, ShortTrainingSeconds, false);
	});
	Scenario.KillPoint(TEXT("queued"), [State] { return GetHqVictim(*State); });
	Scenario.WaitUntil(TEXT("first tick"), [State] { return GetHasTrainingProgress(*State); }, LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("loading"), [State] { return GetHqVictim(*State); });
	Scenario.WaitUntil(TEXT("unit pre-spawned"), [&Scenario, State] { return FindHiddenUnit(Scenario, *State); },
	                   LoadTimeoutSeconds);
	Scenario.WaitUntil(TEXT("unit released"), [State]
	{
		return GetIsTrainerGone(*State) || GetQueuedTotal(*State) < ItemsInQueue;
	}, LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("released"), [State] { return TArray<AActor*>{State->Hq.Get(), State->Hidden.Get()}; });
	Scenario.Wait(AfterKillSeconds);
}

// The unit held hidden at the building dies before its item completes; the queue has to go on.
RTS_CRASH_SCENARIO(FTrainingHiddenUnitDies, "Training.Trainer.HiddenUnitDies", EGroup::Field, TEXT("held"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("queue"), [&Scenario, State]
	{
		QueueOptions(Scenario, *State, ItemsInQueue, ShortTrainingSeconds, false);
	});
	Scenario.WaitUntil(TEXT("unit pre-spawned"), [&Scenario, State] { return FindHiddenUnit(Scenario, *State); },
	                   LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("held"), [State] { return TArray<AActor*>{State->Hidden.Get()}; });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("queue again"), [&Scenario, State] { QueueOnSurvivor(Scenario, *State); });
	Scenario.Wait(AfterKillSeconds);
}

// The unit that the queued items require dies: the requirement check empties the head while it counts or loads.
RTS_CRASH_SCENARIO(FTrainingRequirementDies, "Training.Trainer.RequirementDies", EGroup::Field, TEXT("queued"),
                   TEXT("loading"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("spawn required squad"), [&Scenario, State] { SpawnRequiredSquad(Scenario, *State); });
	Scenario.Wait(ConversionStartSeconds);
	Scenario.Do(TEXT("queue"), [&Scenario, State] { QueueWithRequirement(Scenario, *State); });
	Scenario.KillPoint(TEXT("queued"), [State] { return TArray<AActor*>{State->Helper.Get()}; });
	Scenario.WaitUntil(TEXT("first tick"), [State] { return GetHasTrainingProgress(*State); }, LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("loading"), [State] { return TArray<AActor*>{State->Helper.Get()}; });
	Scenario.Wait(RequirementCheckSeconds);
	Scenario.Do(TEXT("queue on the trainer again"), [&Scenario, State] { QueueOnSurvivor(Scenario, *State); });
	Scenario.Wait(AfterKillSeconds);
}

// The rally point sits on a unit that dies before the trained unit gets, or carries out, its rally order.
RTS_CRASH_SCENARIO(FTrainingRallyTargetDies, "Training.Trainer.RallyTargetDies", EGroup::Field, TEXT("set"),
                   TEXT("held"), TEXT("released"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("rally on target"), [&Scenario, State] { SetRallyOnTarget(Scenario, *State); });
	Scenario.KillPoint(TEXT("set"), [State] { return TArray<AActor*>{State->Helper.Get()}; });
	Scenario.Do(TEXT("queue"), [&Scenario, State]
	{
		QueueOptions(Scenario, *State, ItemsInQueue, ShortTrainingSeconds, true);
	});
	Scenario.WaitUntil(TEXT("unit pre-spawned"), [&Scenario, State] { return FindHiddenUnit(Scenario, *State); },
	                   LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("held"), [State] { return TArray<AActor*>{State->Helper.Get()}; });
	Scenario.WaitUntil(TEXT("unit released"), [State]
	{
		return GetIsTrainerGone(*State) || GetQueuedTotal(*State) < ItemsInQueue;
	}, LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("released"), [State] { return TArray<AActor*>{State->Helper.Get()}; });
	Scenario.Wait(2.f * AfterKillSeconds);
}

// The player cancels the item whose unit is loading; then the building dies on what is left of the queue.
RTS_CRASH_SCENARIO(FTrainingCancelLoading, "Training.Trainer.CancelWhileLoading", EGroup::Field, TEXT("cancelled"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("queue"), [&Scenario, State] { QueueSingleHead(Scenario, *State); });
	Scenario.WaitUntil(TEXT("first tick"), [State] { return GetHasTrainingProgress(*State); }, LoadTimeoutSeconds);
	Scenario.Do(TEXT("cancel the loading item"), [&Scenario, State] { CancelActiveOption(Scenario, *State); });
	Scenario.KillPoint(TEXT("cancelled"), [State] { return GetHqVictim(*State); });
	Scenario.Wait(2.f * AfterKillSeconds);
	Scenario.Do(TEXT("reset selection"), [&Scenario] { ResetSelection(Scenario); });
}

// The building dies while the player holds the field defense preview, and while the placed one waits behind a unit.
RTS_CRASH_SCENARIO(FTrainingPlannedPit, "Training.FieldDefense.Planned", EGroup::Field, TEXT("placing"),
                   TEXT("planned"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("queue unit, start placement"), [&Scenario, State]
	{
		QueueOptions(Scenario, *State, 1, LongTrainingSeconds, false);
		StartPitPlacement(Scenario, *State);
	});
	Scenario.Wait(SpawnSettleSeconds);
	Scenario.Do(TEXT("preview shown"), [&Scenario]
	{
		const ACPPController* Player = Scenario.GetPlayer();
		(void)Scenario.Check(IsValid(Player) && Player->MapTest_GetIsFieldDefensePreviewActive(),
		                     TEXT("preview_active"));
	});
	Scenario.KillPoint(TEXT("placing"), [State] { return GetHqVictim(*State); });
	Scenario.Wait(SpawnSettleSeconds);
	Scenario.Do(TEXT("confirm placement"), [&Scenario] { ConfirmPitPlacement(Scenario); });
	Scenario.KillPoint(TEXT("planned"), [State] { return GetHqVictim(*State); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("cancel leftover placement"), [&Scenario] { CancelLeftoverPlacement(Scenario); });
}

// The building dies while the pit's class loads and while it is dug; the pit itself dies while it is dug.
RTS_CRASH_SCENARIO(FTrainingBuildingPit, "Training.FieldDefense.Head", EGroup::Field, TEXT("loading"),
                   TEXT("digging"), TEXT("pit"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("queue pit"), [&Scenario, State] { QueuePit(Scenario, *State); });
	Scenario.KillPoint(TEXT("loading"), [State] { return GetHqVictim(*State); });
	Scenario.WaitUntil(TEXT("pit spawned"), [&Scenario, State]
	{
		return GetIsTrainerGone(*State) || FindPit(Scenario, *State);
	},
	                   LoadTimeoutSeconds);
	Scenario.Wait(RequirementCheckSeconds);
	Scenario.KillPoint(TEXT("digging"), [State] { return GetHqVictim(*State); });
	Scenario.KillPoint(TEXT("pit"), [State] { return TArray<AActor*>{State->Pit.Get()}; });
	Scenario.Wait(AfterKillSeconds);
}

// The training menu still shows the dead building's options and the player clicks one.
RTS_CRASH_SCENARIO(FTrainingMenuClick, "Training.Menu.ClickAfterDeath", EGroup::Field, TEXT("shown"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("select hq"), [&Scenario, State]
	{
		if (ACPPController* Player = Scenario.GetPlayer())
		{
			Player->SelectSingleUnitFromUI(State->Hq.Get());
		}
	});
	Scenario.Wait(SpawnSettleSeconds);
	Scenario.Do(TEXT("queue"), [&Scenario, State]
	{
		RememberResources(Scenario, *State);
		QueueShownOption(Scenario, *State);
	});
	Scenario.Wait(SpawnSettleSeconds);
	Scenario.Do(TEXT("find the button"), [&Scenario, State] { CollectTrainingWidgets(Scenario, *State); });
	Scenario.KillPoint(TEXT("shown"), [State] { return GetHqVictim(*State); });
	Scenario.Do(TEXT("click the button"), [&Scenario, State]
	{
		ClickTrainingWidgets(*State);
		(void)Scenario.Check(Scenario.GetHasKilled() || GetQueuedTotal(*State) > State->QueuedBeforeClick,
		                     TEXT("click_queued_an_item"));
	});
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("reset selection and resources"), [&Scenario, State]
	{
		ResetSelection(Scenario);
		RestoreResources(Scenario, *State);
	});
}

// A building with a paying queue is sold after it, or the unit it holds, died.
RTS_CRASH_SCENARIO(FTrainingSell, "Training.Trainer.Sell", EGroup::Field, TEXT("paying"), TEXT("held"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State, GermanBarracksPath);
	Scenario.Do(TEXT("queue paid items"), [&Scenario, State]
	{
		RememberResources(Scenario, *State);
		UTrainerComponent* Trainer = GetLivingTrainer(*State);
		ACPPController* Player = Scenario.GetPlayer();
		if (not Scenario.Check(IsValid(Trainer) && IsValid(Player), TEXT("sell_setup")))
		{
			return;
		}
		const bool bIsFunded = Player->GetPlayerResourceManager()->AddResource(
			ERTSResourceType::Resource_Radixite, ItemsInQueue * ItemRadixiteCost);
		(void)Scenario.Check(bIsFunded, TEXT("resources_added"));
		State->Option = ChooseOption(*Trainer, 0, false);
		for (int32 Index = 0; Index < ItemsInQueue; ++Index)
		{
			QueueItem(Scenario, *Trainer, MakeItem(*Trainer, State->Option, ShortTrainingSeconds, ItemRadixiteCost));
		}
	});
	Scenario.WaitUntil(TEXT("first payment"), [State] { return GetHasTrainingProgress(*State); }, LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("paying"), [State] { return GetHqVictim(*State); });
	Scenario.WaitUntil(TEXT("unit pre-spawned"), [&Scenario, State] { return FindHiddenUnit(Scenario, *State); },
	                   LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("held"), [State] { return TArray<AActor*>{State->Hidden.Get()}; });
	Scenario.Do(TEXT("sell"), [&Scenario, State] { SellHq(Scenario, *State); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("restore resources"), [&Scenario, State] { RestoreResources(Scenario, *State); });
}

// The HQ packs up into a truck while a unit loads, then dies during the conversion.
RTS_CRASH_SCENARIO(FTrainingPackUp, "Training.Trainer.PackUp", EGroup::Field, TEXT("packing"))
{
	using namespace Training::Trainer;
	const TSharedRef<FTrainerState> State = MakeShared<FTrainerState>();
	AddBuiltHq(Scenario, State);
	Scenario.Do(TEXT("queue"), [&Scenario, State]
	{
		QueueOptions(Scenario, *State, ItemsInQueue, ShortTrainingSeconds, false);
	});
	Scenario.WaitUntil(TEXT("first tick"), [State] { return GetHasTrainingProgress(*State); }, LoadTimeoutSeconds);
	Scenario.Do(TEXT("pack up"), [&Scenario, State] { OrderPackUp(Scenario, *State); });
	Scenario.WaitUntil(TEXT("training stopped"), [State]
	{
		const UTrainerComponent* Trainer = GetTrainer(*State);
		return GetIsTrainerGone(*State) || (IsValid(Trainer) && not Trainer->GetIsAbleToTrain());
	}, LoadTimeoutSeconds);
	Scenario.Wait(SpawnSettleSeconds);
	Scenario.KillPoint(TEXT("packing"), [State] { return GetHqVictim(*State); });
	Scenario.Wait(2.f * AfterKillSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
