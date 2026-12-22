// Copyright (C) Bas Blokzijl - All rights reserved.

// The async spawner with several requests in flight while requesters, callback owners, trainers and expansion owners
// die. Classes rotate per run, so that loads are really pending in as many runs as possible.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Tests/MissionMapTestLibrary.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSCrashSuite::Training::AsyncSpawn
{
	const TCHAR* const OwnerPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const GermanHqPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const TCHAR* const RequestClassPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/SteelFistAssaultSquad/Squad_Ger_Faust.Squad_Ger_Faust_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Ger_SquadTW_Pak40_75MM.Ger_SquadTW_Pak40_75MM_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_SVT.Rus_Squad_SVT_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T_R.Ger_Vehicle_Panzer38T_R_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers.Squad_Ger_SturmPioneers_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/T2/Rus_T2Squad_RedHammer.Rus_T2Squad_RedHammer_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_AA.Ger_Vehicle_PanzerIII_AA_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C")
	};

	constexpr int32 HumanPlayer = 1;
	constexpr int32 RequestCount = 5;
	constexpr int32 QueuedSeconds = 3;
	constexpr float SpawnSpacing = 700.f;
	constexpr float HqSpacing = 2200.f;
	constexpr float SettleSeconds = 0.5f;
	constexpr float ConversionStartSeconds = 1.f;
	constexpr float BuildTimeoutSeconds = 30.f;
	constexpr float LoadTimeoutSeconds = 12.f;
	constexpr float AfterKillSeconds = 4.f;

	// Shared with the spawn callbacks, which can fire after the run.
	struct FRequestState
	{
		TWeakObjectPtr<AActor> Owner;
		TArray<TWeakObjectPtr<AActor>> Delivered;
		int32 Callbacks = 0;
	};

	struct FHqState
	{
		TWeakObjectPtr<ANomadicVehicle> First;
		TWeakObjectPtr<ANomadicVehicle> Second;
		FTrainingOption FirstOption;
	};

	int32 GRunCounter = 0;

	void RequestUnits(FScenario& Scenario, const TSharedRef<FRequestState>& State)
	{
		ACPPController* Player = Scenario.GetPlayer();
		ARTSAsyncSpawner* Spawner = IsValid(Player) ? Player->GetRTSAsyncSpawner() : nullptr;
		if (not Scenario.Check(IsValid(Spawner) && State->Owner.IsValid(), TEXT("request_setup")))
		{
			return;
		}
		++GRunCounter;
		for (int32 Request = 0; Request < RequestCount; ++Request)
		{
			const int32 ClassIndex = (GRunCounter * RequestCount + Request) % static_cast<int32>(UE_ARRAY_COUNT(RequestClassPaths));
			const TSoftClassPtr<AActor> AssetClass{FSoftObjectPath(RequestClassPaths[ClassIndex])};
			const bool bIsRequested = Spawner->AsyncSpawnClassAtLocation(
				AssetClass, FTrainingOption(), Scenario.GetGround(FVector((Request + 1) * SpawnSpacing, 0.f, 0.f)),
				State->Owner, Request, [State](const FTrainingOption&, AActor* SpawnedActor, const int32)
				{
					++State->Callbacks;
					State->Delivered.Add(SpawnedActor);
				}, FRotator::ZeroRotator, HumanPlayer);
			(void)Scenario.Check(bIsRequested, TEXT("spawn_requested"));
		}
	}

	bool GetIsGone(const TWeakObjectPtr<ANomadicVehicle>& WeakHq)
	{
		return not RTSFunctionLibrary::RTSIsValid(WeakHq.Get());
	}

	TArray<AActor*> GetOwnerAndDelivered(const FRequestState& State)
	{
		TArray<AActor*> Actors{State.Owner.Get()};
		for (const TWeakObjectPtr<AActor>& Unit : State.Delivered)
		{
			Actors.Add(Unit.Get());
		}
		return Actors;
	}

	void OrderDelivered(const FRequestState& State, const FVector& Destination)
	{
		for (const TWeakObjectPtr<AActor>& Unit : State.Delivered)
		{
			ICommands* Commands = Cast<ICommands>(Unit.Get());
			if (Commands != nullptr && RTSFunctionLibrary::RTSIsValid(Unit.Get()))
			{
				(void)Commands->MoveToLocation(Destination, true, FRotator::ZeroRotator);
			}
		}
	}

	bool GetIsHqReady(const TWeakObjectPtr<ANomadicVehicle>& WeakHq)
	{
		ANomadicVehicle* Hq = WeakHq.Get();
		UTrainerComponent* Trainer = IsValid(Hq) ? Hq->GetTrainerComponent() : nullptr;
		if (IsValid(Trainer) && Trainer->GetIsAbleToTrain())
		{
			return true;
		}
		if (IsValid(Hq))
		{
			(void)Hq->ShippingTest_ForceFinishConversionToBuilding();
		}
		return false;
	}

	void SpawnAndOrderHq(FScenario& Scenario, TWeakObjectPtr<ANomadicVehicle>& OutHq, const float SideOffset)
	{
		OutHq = Scenario.SpawnUnitAs<ANomadicVehicle>(GermanHqPath, HumanPlayer,
		                                              Scenario.GetGround(FVector(0.f, SideOffset, 0.f)));
	}

	void OrderBuilding(FScenario& Scenario, const TWeakObjectPtr<ANomadicVehicle>& WeakHq)
	{
		ANomadicVehicle* Hq = WeakHq.Get();
		if (not Scenario.Check(IsValid(Hq), TEXT("hq_spawned")))
		{
			return;
		}
		const ECommandQueueError Error = Hq->CreateBuildingAtLocation(Hq->GetActorLocation(), Hq->GetActorRotation(),
		                                                              true);
		(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("hq_build_ordered"));
	}

	TArray<FTrainingOption> GetSpawnableOptions(const UTrainerComponent& Trainer)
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

	void QueueOne(FScenario& Scenario, const TWeakObjectPtr<ANomadicVehicle>& WeakHq, const int32 OptionOffset,
	              FTrainingOption& OutOption)
	{
		ANomadicVehicle* Hq = WeakHq.Get();
		UTrainerComponent* Trainer = IsValid(Hq) ? Hq->GetTrainerComponent() : nullptr;
		const TArray<FTrainingOption> Options = IsValid(Trainer)
			                                        ? GetSpawnableOptions(*Trainer)
			                                        : TArray<FTrainingOption>();
		if (not Scenario.Check(not Options.IsEmpty(), TEXT("trainer_has_unit_option")))
		{
			return;
		}
		OutOption = Options[(GRunCounter + OptionOffset) % Options.Num()];
		FTrainingQueueItem Item;
		Item.ItemID = OutOption;
		Item.TotalTrainingTime = QueuedSeconds;
		Item.RemainingTrainingTime = QueuedSeconds;
		Item.WidgetIndex = Trainer->GetTrainingOptions().IndexOfByKey(OutOption);
		bool bStarted = false;
		(void)Scenario.Check(Trainer->TryAddToQueue(Item, bStarted), TEXT("item_queued"));
	}

	bool GetHasTrainingProgress(const TWeakObjectPtr<ANomadicVehicle>& WeakHq)
	{
		ANomadicVehicle* Hq = WeakHq.Get();
		const UTrainerComponent* Trainer = IsValid(Hq) ? Hq->GetTrainerComponent() : nullptr;
		float Progress = 0.f;
		return GetIsGone(WeakHq)
			|| (IsValid(Trainer) && Trainer->GetActiveTrainingProgress(Progress) && Progress > 0.f);
	}

	void AddTwoHqs(FScenario& Scenario, const TSharedRef<FHqState>& State)
	{
		Scenario.Do(TEXT("spawn hqs"), [&Scenario, State]
		{
			++GRunCounter;
			SpawnAndOrderHq(Scenario, State->First, -HqSpacing);
			SpawnAndOrderHq(Scenario, State->Second, HqSpacing);
		});
		Scenario.Wait(SettleSeconds);
		Scenario.Do(TEXT("order buildings"), [&Scenario, State]
		{
			OrderBuilding(Scenario, State->First);
			OrderBuilding(Scenario, State->Second);
		});
		Scenario.Wait(ConversionStartSeconds);
		Scenario.WaitUntil(TEXT("both can train"), [State]
		{
			const bool bIsFirstReady = GetIsHqReady(State->First);
			const bool bIsSecondReady = GetIsHqReady(State->Second);
			return bIsFirstReady && bIsSecondReady;
		}, BuildTimeoutSeconds);
		Scenario.Do(TEXT("queue on both"), [&Scenario, State]
		{
			FTrainingOption SecondOption;
			QueueOne(Scenario, State->First, 0, State->FirstOption);
			QueueOne(Scenario, State->Second, 1, SecondOption);
		});
	}

	TArray<AActor*> GetBothHqs(const FHqState& State)
	{
		return TArray<AActor*>{State.First.Get(), State.Second.Get()};
	}

	void CancelFirst(FScenario& Scenario, const FHqState& State)
	{
		ANomadicVehicle* Hq = State.First.Get();
		ACPPController* Player = Scenario.GetPlayer();
		UTrainerComponent* Trainer = IsValid(Hq) ? Hq->GetTrainerComponent() : nullptr;
		if (not IsValid(Trainer) || not IsValid(Player) || not RTSFunctionLibrary::RTSIsValid(Hq))
		{
			return;
		}
		Player->SelectSingleUnitFromUI(Hq);
		(void)Scenario.Check(Trainer->SetOptionOnHold(State.FirstOption, true), TEXT("option_held"));
		(void)Scenario.Check(Trainer->RemoveLastInstanceOfTypeFromQueue(State.FirstOption), TEXT("option_cancelled"));
	}

	void StartExpansionPlacement(FScenario& Scenario, const FHqState& State)
	{
		ANomadicVehicle* Hq = State.First.Get();
		if (not Scenario.Check(IsValid(Hq), TEXT("expansion_owner")))
		{
			return;
		}
		const TArray<FBxpOptionData> Options = Hq->GetUnlockedBuildingExpansionTypes();
		if (not Scenario.Check(not Options.IsEmpty(), TEXT("hq_has_expansions")))
		{
			return;
		}
		const EBuildingExpansionType Type = Options[GRunCounter % Options.Num()].ExpansionType;
		(void)Scenario.Check(UMissionMapTestLibrary::MapTest_StartBxpPlacement(Hq, Type), TEXT("placement_started"));
	}

	// A preview that survived its owner or the run is cancelled with the escape key, as the player would.
	void CancelLeftoverPlacement(const FScenario& Scenario)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player) || not Player->MapTest_GetIsBxpWaitingForPlacement())
		{
			return;
		}
		if (UFunction* Escape = Player->FindFunction(TEXT("OnHitEscape")))
		{
			Player->ProcessEvent(Escape, nullptr);
		}
		// The press opens the menu when the preview was already gone.
		Player->CloseEscapeMenu();
	}
}

using namespace RTSCrashSuite;

// Several loads in flight for one requester, which dies before the first and between the deliveries.
RTS_CRASH_SCENARIO(FTrainingSpawnBurst, "Training.AsyncSpawn.Burst", EGroup::Field, TEXT("requested"),
                   TEXT("delivered"))
{
	using namespace Training::AsyncSpawn;
	const TSharedRef<FRequestState> State = MakeShared<FRequestState>();
	// A step earlier, so that the squad has its soldiers when a damage kill looks for them.
	Scenario.Do(TEXT("spawn requester"), [&Scenario, State]
	{
		State->Owner = Scenario.SpawnUnit(OwnerPath, HumanPlayer, Scenario.GetGround(FVector::ZeroVector));
	});
	Scenario.Wait(ConversionStartSeconds);
	Scenario.Do(TEXT("request units"), [&Scenario, State] { RequestUnits(Scenario, State); });
	Scenario.KillPoint(TEXT("requested"), [State] { return TArray<AActor*>{State->Owner.Get()}; });
	// After the owner died the callbacks are rightly skipped, so this only has to be reached without a kill.
	Scenario.WaitUntil(TEXT("first delivery"), [State]
	{
		return State->Callbacks > 0 || not RTSFunctionLibrary::RTSIsValid(State->Owner.Get());
	}, LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("delivered"), [State] { return GetOwnerAndDelivered(*State); });
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("order the delivered"), [&Scenario, State]
	{
		OrderDelivered(*State, Scenario.GetGround(FVector(0.f, SpawnSpacing * RequestCount, 0.f)));
	});
	Scenario.Wait(AfterKillSeconds);
}

// Two buildings reach their load threshold in the same tick; one or both die with requests in the spawner.
RTS_CRASH_SCENARIO(FTrainingTwoTrainers, "Training.AsyncSpawn.TwoTrainers", EGroup::Field, TEXT("queued"),
                   TEXT("loading"))
{
	using namespace Training::AsyncSpawn;
	const TSharedRef<FHqState> State = MakeShared<FHqState>();
	AddTwoHqs(Scenario, State);
	Scenario.KillPoint(TEXT("queued"), [State] { return GetBothHqs(*State); });
	Scenario.WaitUntil(TEXT("first tick"), [State]
	{
		return GetHasTrainingProgress(State->First) || GetHasTrainingProgress(State->Second);
	}, LoadTimeoutSeconds);
	Scenario.KillPoint(TEXT("loading"), [State] { return GetBothHqs(*State); });
	// No wait for both units: the second request cancels the first one's load (see the handback).
	Scenario.Wait(2.f * AfterKillSeconds);
}

// The first building cancels its item while the second one's class is the load in flight.
RTS_CRASH_SCENARIO(FTrainingCancelOtherLoad, "Training.AsyncSpawn.CancelBesideLoad", EGroup::Field, TEXT("cancelled"))
{
	using namespace Training::AsyncSpawn;
	const TSharedRef<FHqState> State = MakeShared<FHqState>();
	AddTwoHqs(Scenario, State);
	Scenario.WaitUntil(TEXT("first tick"), [State] { return GetHasTrainingProgress(State->First); },
	                   LoadTimeoutSeconds);
	Scenario.Do(TEXT("cancel the first"), [&Scenario, State] { CancelFirst(Scenario, *State); });
	Scenario.KillPoint(TEXT("cancelled"), [State] { return GetBothHqs(*State); });
	Scenario.Wait(2.f * AfterKillSeconds);
	Scenario.Do(TEXT("reset selection"), [&Scenario]
	{
		if (ACPPController* Player = Scenario.GetPlayer())
		{
			Player->ResetSelectionArrays();
		}
	});
}

// The building dies while its expansion loads for placement, and while the loaded one is being placed.
RTS_CRASH_SCENARIO(FTrainingExpansionPlacement, "Training.AsyncSpawn.ExpansionPlacement", EGroup::Field,
                   TEXT("loading"), TEXT("placing"))
{
	using namespace Training::AsyncSpawn;
	const TSharedRef<FHqState> State = MakeShared<FHqState>();
	Scenario.Do(TEXT("spawn hq"), [&Scenario, State]
	{
		++GRunCounter;
		SpawnAndOrderHq(Scenario, State->First, 0.f);
	});
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("order building"), [&Scenario, State] { OrderBuilding(Scenario, State->First); });
	Scenario.Wait(ConversionStartSeconds);
	Scenario.WaitUntil(TEXT("hq built"), [State] { return GetIsHqReady(State->First); }, BuildTimeoutSeconds);
	Scenario.Do(TEXT("start placement"), [&Scenario, State] { StartExpansionPlacement(Scenario, *State); });
	Scenario.KillPoint(TEXT("loading"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.WaitUntil(TEXT("preview waits for placement"), [&Scenario, State]
	{
		const ACPPController* Player = Scenario.GetPlayer();
		return GetIsGone(State->First) || (IsValid(Player) && Player->MapTest_GetIsBxpWaitingForPlacement());
	}, LoadTimeoutSeconds);
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("placing"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("cancel leftover placement"), [&Scenario] { CancelLeftoverPlacement(Scenario); });
}

#endif // RTS_WITH_CRASH_SUITE
