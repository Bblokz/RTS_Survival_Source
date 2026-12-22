// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSCrashSuite::Vehicles::Harvest
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 HarvesterCount = 3;
	constexpr int32 CargoAmount = 300;
	constexpr int32 StorageFill = 10000000;
	constexpr float SettleSeconds = 1.5f;
	constexpr float ShortSeconds = 0.5f;
	constexpr float ConvertDelaySeconds = 1.f;
	constexpr float AfterKillSeconds = 5.f;
	constexpr float DeployTimeoutSeconds = 40.f;
	constexpr float EventTimeoutSeconds = 25.f;
	constexpr float HarvesterForward = 2600.f;
	constexpr float HarvesterSpacing = 700.f;
	constexpr float FieldForward = 3600.f;
	constexpr float SecondFieldSide = 1500.f;

	const TCHAR* const HqTruck = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/"
		"Ger_HQ_Truck.Ger_HQ_Truck_C");
	const TCHAR* const HarvesterClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/"
		"Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C");
	const TCHAR* const RadixiteField = TEXT(
		"/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/"
		"Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C");

	struct FEconomy
	{
		TWeakObjectPtr<ANomadicVehicle> Hq;
		TArray<TWeakObjectPtr<AActor>> Harvesters;
		TArray<TWeakObjectPtr<AActor>> Fields;
		TWeakObjectPtr<AActor> Stopped;
		int32 MetalBefore = 0;
	};

	using FState = TSharedRef<FEconomy>;

	TArray<AActor*> One(AActor* Actor)
	{
		TArray<AActor*> Result;
		if (IsValid(Actor))
		{
			Result.Add(Actor);
		}
		return Result;
	}

	AActor* GetAt(const TArray<TWeakObjectPtr<AActor>>& Actors, const int32 Index)
	{
		return Actors.IsValidIndex(Index) ? Actors[Index].Get() : nullptr;
	}

	UHarvester* GetHarvester(AActor* Actor)
	{
		if (not IsValid(Actor) || not RTSFunctionLibrary::RTSIsValid(Actor))
		{
			return nullptr;
		}
		return Actor->FindComponentByClass<UHarvester>();
	}

	bool GetIsAnyHarvesterInStatus(const FState& State, const EHarvesterAIAction Status)
	{
		return State->Harvesters.ContainsByPredicate([Status](const TWeakObjectPtr<AActor>& Actor)
		{
			const UHarvester* Harvester = GetHarvester(Actor.Get());
			return Harvester && Harvester->MapTest_GetHarvestStatus() == Status;
		});
	}

	/** @return The first harvester in the status; empty when none, which fails the kill point. */
	TArray<AActor*> InStatus(const FState& State, const EHarvesterAIAction Status)
	{
		for (const TWeakObjectPtr<AActor>& Actor : State->Harvesters)
		{
			const UHarvester* Harvester = GetHarvester(Actor.Get());
			if (Harvester && Harvester->MapTest_GetHarvestStatus() == Status)
			{
				return One(Actor.Get());
			}
		}
		return {};
	}

	AResourceUnloadStation* FindStation(const FScenario& Scenario, const FState& State)
	{
		const ANomadicVehicle* Hq = State->Hq.Get();
		if (not Hq)
		{
			return nullptr;
		}
		for (TActorIterator<AResourceUnloadStation> Station(&Scenario.GetWorld()); Station; ++Station)
		{
			if (Station->GetAttachParentActor() == Hq)
			{
				return *Station;
			}
		}
		return nullptr;
	}

	void SpawnDeployedHq(FScenario& Scenario, const FState& State)
	{
		Scenario.Do(TEXT("spawn hq truck"), [&Scenario, State]
		{
			State->Hq = Scenario.SpawnUnitAs<ANomadicVehicle>(HqTruck, HumanPlayer, Scenario.GetArena());
			(void)Scenario.Check(State->Hq.IsValid(), TEXT("hq_spawned"));
		});
		Scenario.Wait(SettleSeconds);
		Scenario.Do(TEXT("order deploy"), [State]
		{
			if (ANomadicVehicle* Hq = State->Hq.Get())
			{
				(void)Hq->CreateBuildingAtLocation(Hq->GetActorLocation(), FRotator::ZeroRotator, true);
			}
		});
		Scenario.Wait(ConvertDelaySeconds);
		Scenario.WaitUntil(TEXT("unload station up"), [&Scenario, State]
		{
			ANomadicVehicle* Hq = State->Hq.Get();
			if (not Hq)
			{
				return true;
			}
			if (Hq->GetNomadicStatus() != ENomadStatus::Building)
			{
				(void)Hq->ShippingTest_ForceFinishConversionToBuilding();
				return false;
			}
			AResourceUnloadStation* Station = FindStation(Scenario, State);
			Scenario.Track(Station);
			return IsValid(Station);
		}, DeployTimeoutSeconds);
	}

	void SpawnHarvesters(FScenario& Scenario, const FState& State, const int32 Count)
	{
		Scenario.Do(TEXT("spawn harvesters"), [&Scenario, State, Count]
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector Offset(HarvesterForward, (Index - 1) * HarvesterSpacing, 0.f);
				AActor* Harvester = Scenario.SpawnUnit(HarvesterClass, HumanPlayer, Scenario.GetGround(Offset));
				(void)Scenario.Check(IsValid(Harvester), TEXT("harvester_spawned"));
				State->Harvesters.Add(Harvester);
			}
		});
		Scenario.Wait(SettleSeconds);
	}

	void SpawnFields(FScenario& Scenario, const FState& State)
	{
		Scenario.Do(TEXT("spawn fields"), [&Scenario, State]
		{
			UClass* FieldClass = LoadClass<ACPPResourceMaster>(nullptr, RadixiteField);
			if (not Scenario.Check(FieldClass != nullptr, TEXT("field_class")))
			{
				return;
			}
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			for (const float Side : {0.f, SecondFieldSide})
			{
				const FVector Location = Scenario.GetGround(FVector(FieldForward, Side, 0.f));
				AActor* Field = Scenario.GetWorld().SpawnActor<ACPPResourceMaster>(
					FieldClass, FTransform(Location), Parameters);
				Scenario.Track(Field);
				State->Fields.Add(Field);
			}
		});
		Scenario.Wait(ShortSeconds);
	}

	void OrderHarvest(FScenario& Scenario, const FState& State)
	{
		AActor* Harvester = GetAt(State->Harvesters, 0);
		AActor* Field = GetAt(State->Fields, 0);
		if (GetHarvester(Harvester) && IsValid(Field))
		{
			const ECommandQueueError Error = Cast<ICommands>(Harvester)->HarvestResource(Field, true);
			(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("harvest_ordered"));
		}
	}

	/** Also the order given to survivors: they look for a drop off again, with whatever is left. */
	void OrderReturnCargo(const FState& State)
	{
		for (const TWeakObjectPtr<AActor>& Actor : State->Harvesters)
		{
			UHarvester* Harvester = GetHarvester(Actor.Get());
			if (not Harvester)
			{
				continue;
			}
			Harvester->MapTest_SetCargo(ERTSResourceType::Resource_Radixite, CargoAmount);
			(void)Cast<ICommands>(Actor.Get())->ReturnCargo(true);
		}
	}

	void BuildUnloadingBase(FScenario& Scenario, const FState& State, const int32 Count)
	{
		SpawnDeployedHq(Scenario, State);
		SpawnHarvesters(Scenario, State, Count);
		Scenario.Do(TEXT("return cargo"), [State] { OrderReturnCargo(State); });
	}

	void WaitForStatus(FScenario& Scenario, const FState& State, const EHarvesterAIAction Status)
	{
		Scenario.WaitUntil(TEXT("harvester status"),
		                   [State, Status] { return GetIsAnyHarvesterInStatus(State, Status); }, EventTimeoutSeconds);
	}

	void SendSurvivorsBack(FScenario& Scenario, const FState& State)
	{
		Scenario.Wait(ShortSeconds);
		Scenario.Do(TEXT("survivors return again"), [State] { OrderReturnCargo(State); });
		Scenario.Wait(AfterKillSeconds);
	}
}

using namespace RTSCrashSuite;

// The field or the harvester goes while driving to it and while the harvest montage and its watchdog run.
RTS_CRASH_SCENARIO(FVehiclesHarvestField, "Vehicles.Harvester.Field", EGroup::Field,
                   TEXT("ordered_field"), TEXT("driving_harvester"), TEXT("driving_field"),
                   TEXT("harvesting_harvester"), TEXT("harvesting_field"))
{
	using namespace Vehicles::Harvest;
	const FState State = MakeShared<FEconomy>();
	SpawnDeployedHq(Scenario, State);
	SpawnHarvesters(Scenario, State, 1);
	SpawnFields(Scenario, State);
	const FVictimGetter Harvester = [State] { return One(GetAt(State->Harvesters, 0)); };
	const FVictimGetter Field = [State] { return One(GetAt(State->Fields, 0)); };
	Scenario.Do(TEXT("harvest"), [&Scenario, State] { OrderHarvest(Scenario, State); });
	Scenario.KillPoint(TEXT("ordered_field"), Field);
	Scenario.Wait(ConvertDelaySeconds);
	Scenario.KillPoint(TEXT("driving_harvester"), Harvester);
	Scenario.KillPoint(TEXT("driving_field"), Field);
	Scenario.WaitUntil(TEXT("harvesting"), [State]
	{
		return GetIsAnyHarvesterInStatus(State, EHarvesterAIAction::PlayHarvestAnimation)
			|| GetIsAnyHarvesterInStatus(State, EHarvesterAIAction::HarvestResource);
	}, EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("harvesting_harvester"), Harvester);
	Scenario.KillPoint(TEXT("harvesting_field"), Field);
	Scenario.Wait(AfterKillSeconds);
}

// Autonomous (AI) harvesting searches for fields and drop offs asynchronously while they disappear.
RTS_CRASH_SCENARIO(FVehiclesHarvestAutonomous, "Vehicles.Harvester.Autonomous", EGroup::Field,
                   TEXT("searching_harvester"), TEXT("searching_field"), TEXT("working"))
{
	using namespace Vehicles::Harvest;
	const FState State = MakeShared<FEconomy>();
	SpawnDeployedHq(Scenario, State);
	SpawnHarvesters(Scenario, State, 1);
	SpawnFields(Scenario, State);
	const FVictimGetter Harvester = [State] { return One(GetAt(State->Harvesters, 0)); };
	const FVictimGetter Field = [State] { return One(GetAt(State->Fields, 0)); };
	Scenario.Do(TEXT("start autonomous"), [&Scenario, State]
	{
		UHarvester* Component = GetHarvester(GetAt(State->Harvesters, 0));
		if (Scenario.Check(Component != nullptr, TEXT("harvester_ready")))
		{
			Component->StartAutonomousHarvest(ERTSResourceType::Resource_Radixite);
		}
	});
	Scenario.KillPoint(TEXT("searching_harvester"), Harvester);
	Scenario.KillPoint(TEXT("searching_field"), Field);
	Scenario.Wait(AfterKillSeconds);
	Scenario.KillPoint(TEXT("working"), Field);
	Scenario.Wait(AfterKillSeconds);
}

// The drop off (truck or its station) or the harvester dies between the drop off search and the bay.
RTS_CRASH_SCENARIO(FVehiclesHarvestDropOff, "Vehicles.Harvester.DropOff", EGroup::Field,
                   TEXT("searching_hq"), TEXT("searching_harvester"), TEXT("driving_hq"), TEXT("driving_station"))
{
	using namespace Vehicles::Harvest;
	const FState State = MakeShared<FEconomy>();
	BuildUnloadingBase(Scenario, State, 1);
	Scenario.KillPoint(TEXT("searching_hq"), [State] { return One(State->Hq.Get()); });
	Scenario.KillPoint(TEXT("searching_harvester"), [State] { return One(GetAt(State->Harvesters, 0)); });
	Scenario.Wait(ConvertDelaySeconds);
	Scenario.KillPoint(TEXT("driving_hq"), [State] { return One(State->Hq.Get()); });
	Scenario.KillPoint(TEXT("driving_station"),
	                   [&Scenario, State] { return One(FindStation(Scenario, State)); });
	SendSurvivorsBack(Scenario, State);
}

// Three harvesters on one station: reverse alignment, crane cycle and queue, each losing a participant.
RTS_CRASH_SCENARIO(FVehiclesHarvestQueue, "Vehicles.Harvester.UnloadQueue", EGroup::Field,
                   TEXT("reversing"), TEXT("docked"), TEXT("waiting"), TEXT("station"), TEXT("hq"))
{
	using namespace Vehicles::Harvest;
	const FState State = MakeShared<FEconomy>();
	BuildUnloadingBase(Scenario, State, HarvesterCount);
	WaitForStatus(Scenario, State, EHarvesterAIAction::ReverseIntoUnloadBay);
	Scenario.KillPoint(TEXT("reversing"),
	                   [State] { return InStatus(State, EHarvesterAIAction::ReverseIntoUnloadBay); });
	WaitForStatus(Scenario, State, EHarvesterAIAction::CraneUnloading);
	Scenario.KillPoint(TEXT("docked"), [State] { return InStatus(State, EHarvesterAIAction::CraneUnloading); });
	WaitForStatus(Scenario, State, EHarvesterAIAction::WaitForUnloadBay);
	Scenario.KillPoint(TEXT("waiting"), [State] { return InStatus(State, EHarvesterAIAction::WaitForUnloadBay); });
	Scenario.KillPoint(TEXT("station"), [&Scenario, State] { return One(FindStation(Scenario, State)); });
	Scenario.KillPoint(TEXT("hq"), [State] { return One(State->Hq.Get()); });
	SendSurvivorsBack(Scenario, State);
}

// The crane cycle is interrupted by orders: the truck packs up, or the docked harvester is told to stop.
RTS_CRASH_SCENARIO(FVehiclesHarvestInterrupt, "Vehicles.Harvester.UnloadInterrupted", EGroup::Field,
                   TEXT("stopped"), TEXT("packing_hq"), TEXT("packing_harvester"), TEXT("packed"))
{
	using namespace Vehicles::Harvest;
	const FState State = MakeShared<FEconomy>();
	BuildUnloadingBase(Scenario, State, HarvesterCount);
	WaitForStatus(Scenario, State, EHarvesterAIAction::CraneUnloading);
	Scenario.Do(TEXT("stop docked harvester"), [State]
	{
		const TArray<AActor*> Docked = InStatus(State, EHarvesterAIAction::CraneUnloading);
		if (not Docked.IsEmpty())
		{
			State->Stopped = Docked[0];
			(void)Cast<ICommands>(Docked[0])->StopCommand();
		}
	});
	Scenario.KillPoint(TEXT("stopped"), [State] { return One(State->Stopped.Get()); });
	Scenario.Wait(ConvertDelaySeconds);
	Scenario.Do(TEXT("pack up hq"), [&Scenario, State]
	{
		ACPPController* Controller = Scenario.GetPlayer();
		ANomadicVehicle* Hq = State->Hq.Get();
		if (IsValid(Controller) && Hq && RTSFunctionLibrary::RTSIsValid(Hq))
		{
			Controller->ConvertBackToVehicle(Hq);
		}
	});
	Scenario.KillPoint(TEXT("packing_hq"), [State] { return One(State->Hq.Get()); });
	Scenario.KillPoint(TEXT("packing_harvester"), [State] { return One(GetAt(State->Harvesters, 0)); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.KillPoint(TEXT("packed"), [State] { return One(State->Hq.Get()); });
	SendSurvivorsBack(Scenario, State);
}

// Full storage and a change of resource make the harvester leave its cargo behind as a new field.
RTS_CRASH_SCENARIO(FVehiclesHarvestDump, "Vehicles.Harvester.CargoDump", EGroup::Field,
                   TEXT("pack"), TEXT("harvester"))
{
	using namespace Vehicles::Harvest;
	const FState State = MakeShared<FEconomy>();
	SpawnDeployedHq(Scenario, State);
	SpawnHarvesters(Scenario, State, 1);
	SpawnFields(Scenario, State);
	const FVictimGetter Pack = [State]
	{
		const UHarvester* Component = GetHarvester(GetAt(State->Harvesters, 0));
		return One(Component ? Component->MapTest_GetLastCargoPack() : nullptr);
	};
	Scenario.Do(TEXT("fill metal storage and switch"), [&Scenario, State]
	{
		UPlayerResourceManager* Manager = FRTS_Statics::GetPlayerResourceManager(&Scenario.GetWorld());
		UHarvester* Component = GetHarvester(GetAt(State->Harvesters, 0));
		if (not Scenario.Check(IsValid(Manager) && Component, TEXT("dump_setup")))
		{
			return;
		}
		State->MetalBefore = Manager->GetResourceAmount(ERTSResourceType::Resource_Metal);
		(void)Manager->AddResource(ERTSResourceType::Resource_Metal, StorageFill);
		Component->MapTest_SetCargo(ERTSResourceType::Resource_Metal, CargoAmount);
		OrderHarvest(Scenario, State);
	});
	Scenario.WaitUntil(TEXT("pack dumped"), [Pack] { return not Pack().IsEmpty(); }, EventTimeoutSeconds);
	Scenario.Do(TEXT("harvest the pack"), [&Scenario, State, Pack]
	{
		const TArray<AActor*> Packs = Pack();
		for (AActor* Dumped : Packs)
		{
			Scenario.Track(Dumped);
		}
		AActor* Harvester = GetAt(State->Harvesters, 0);
		if (GetHarvester(Harvester) && not Packs.IsEmpty())
		{
			(void)Cast<ICommands>(Harvester)->HarvestResource(Packs[0], true);
		}
	});
	Scenario.KillPoint(TEXT("pack"), Pack);
	Scenario.KillPoint(TEXT("harvester"), [State] { return One(GetAt(State->Harvesters, 0)); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("restore metal"), [&Scenario, State]
	{
		if (UPlayerResourceManager* Manager = FRTS_Statics::GetPlayerResourceManager(&Scenario.GetWorld()))
		{
			const int32 Added = Manager->GetResourceAmount(ERTSResourceType::Resource_Metal) - State->MetalBefore;
			(void)Manager->AddResource(ERTSResourceType::Resource_Metal, -Added);
		}
	});
}

#endif // RTS_WITH_CRASH_SUITE
