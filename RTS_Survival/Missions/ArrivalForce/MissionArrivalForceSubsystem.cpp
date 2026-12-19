// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MissionArrivalForceSubsystem.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "MissionArrivalForceData.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/UnitData/UnitCost.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogMissionArrivalForce, Log, All);

namespace MissionArrivalForceConstants
{
	// A fresh unit needs its AI controller and command queue before it takes an order.
	constexpr float FirstOrderDelaySeconds = 0.75f;
	// Squads take orders once every soldier has spawned.
	constexpr float SquadLoadPollSeconds = 0.5f;
	constexpr float SquadLoadMaxSeconds = 15.f;
	constexpr float HQDeployDelaySeconds = 0.5f;
	constexpr float GroundTraceHalfHeight = 50000.f;
}

bool UMissionArrivalForceSubsystem::StartArrivalForce(const UObject* WorldContextObject,
                                                     UMissionArrivalForceData* ArrivalForce)
{
	const UWorld* const World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	UMissionArrivalForceSubsystem* const Subsystem = World ? World->GetSubsystem<UMissionArrivalForceSubsystem>()
		                                                    : nullptr;
	if (not IsValid(Subsystem))
	{
		RTSFunctionLibrary::ReportError("StartArrivalForce: no world or arrival force subsystem.");
		return false;
	}
	return Subsystem->Start(ArrivalForce);
}

bool UMissionArrivalForceSubsystem::Start(UMissionArrivalForceData* ArrivalForce)
{
	if (bM_HasStarted)
	{
		RTSFunctionLibrary::ReportError("StartArrivalForce: the arrival force of this world already started.");
		return false;
	}
	if (not IsValid(ArrivalForce))
	{
		RTSFunctionLibrary::ReportError("StartArrivalForce got no arrival force data asset.");
		return false;
	}
	if (not IsValid(FRTS_Statics::GetAsyncSpawner(this)))
	{
		RTSFunctionLibrary::ReportError("StartArrivalForce found no async spawner.");
		return false;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		UWorld* const World = GetWorld();
		FVector HostStart;
		FVector GuestStart;
		EMiniMapStartDirection Direction;
		if (not World || World->GetNetMode() == NM_Client
			|| not FRTSControllerBinding::ResolveStart(*World, FRTSMatchSlots::Host, HostStart, Direction)
			|| not FRTSControllerBinding::ResolveStart(*World, FRTSMatchSlots::Guest, GuestStart, Direction)
			|| EnemyMissionPlayers::ArrivalOffset(HostStart, GuestStart).IsNearlyZero())
		{
			RTSFunctionLibrary::ReportError("Arrival requires two distinct authoritative player starts.");
			return false;
		}
		M_Arrivals[FRTSMatchSlots::Guest].Offset = EnemyMissionPlayers::ArrivalOffset(HostStart, GuestStart);
	}
	bM_HasStarted = true;
	M_Data = ArrivalForce;
	UE_LOG(LogMissionArrivalForce, Display, TEXT("RTS_ARRIVAL start %s, faction %d"), *ArrivalForce->GetName(),
	       static_cast<int32>(FRTS_Statics::GetPlayerFaction(this)));
	StartHQ(FRTSMatchSlots::Host);
	ScheduleColumns(FRTSMatchSlots::Host);
	if (FRTSPlayers::HasMatchRoles())
	{
		StartHQ(FRTSMatchSlots::Guest);
		ScheduleColumns(FRTSMatchSlots::Guest);
	}
	return true;
}

// ------------------------------------------------------------------
// HQ
// ------------------------------------------------------------------

bool UMissionArrivalForceSubsystem::GetIsValidData() const
{
	if (IsValid(M_Data))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Data", "GetIsValidData", this);
	return false;
}

void UMissionArrivalForceSubsystem::StartHQ(const uint8 Player)
{
	ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this);
	// A profile HQ (map without DoNotLoadProfileUnits) is used as it is: no second HQ, no second profile start.
	ANomadicVehicle* const ExistingHQ = FRTSPlayers::HasMatchRoles()
		? EnemyMissionPlayers::LivingHQ(this, Player) : IsValid(PlayerController) ? PlayerController->GetPlayerHq() : nullptr;
	if (IsValid(ExistingHQ))
	{
		TakeOverHQ(Player, ExistingHQ, false);
		return;
	}
	if (not M_Data->bSpawnHQ)
	{
		return;
	}
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const TWeakObjectPtr<UMissionArrivalForceSubsystem> WeakThis(this);
	const bool bQueued = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq)),
		GetGroundLocation(M_Data->HQLocation + M_Arrivals[Player].Offset),
		this,
		INDEX_NONE,
		[WeakThis, Player](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnHQSpawned(Player, SpawnedActor);
			}
		},
		FRotator(0.f, M_Data->HQYaw, 0.f),
		Player);
	if (not bQueued)
	{
		RTSFunctionLibrary::ReportError("StartArrivalForce could not queue the HQ spawn.");
	}
}

void UMissionArrivalForceSubsystem::OnHQSpawned(const uint8 Player, AActor* SpawnedActor)
{
	ANomadicVehicle* const HQ = Cast<ANomadicVehicle>(SpawnedActor);
	if (not IsValid(HQ) || (FRTSPlayers::HasMatchRoles() && FRTSPlayers::GetOwningPlayerOfActor(HQ) != Player))
	{
		RTSFunctionLibrary::ReportError("StartArrivalForce: the HQ spawn returned no nomadic vehicle for the requested seat.");
		return;
	}
	TakeOverHQ(Player, HQ, true);
}

void UMissionArrivalForceSubsystem::TakeOverHQ(const uint8 Player, ANomadicVehicle* HQ, const bool bGrantProfileStart)
{
	M_Arrivals[Player].HQ = HQ;
	// M3's owner session grants each start once the registered HQ has storage.
	if (FRTSPlayers::HasMatchRoles())
	{
		if (UPlayerResourceManager* const Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(this, Player))
		{
			Wallet->SetupPlayerHQDropOffReference(HQ);
		}
	}
	else if (bGrantProfileStart)
	{
		if (ACPPController* const PlayerController = FRTS_Statics::GetRTSController(this))
		{
			PlayerController->RegisterPlayerHQ(HQ);
			// With DoNotLoadProfileUnits the profile load never completes by itself: this applies the start
			// resources and HQ cards, without a bonus.
			PlayerController->MissionOnHqSpawned(FUnitCost());
		}
	}
	HQ->OnNomadFinishedConvertToBuilding.AddUObject(this, &UMissionArrivalForceSubsystem::OnHQFinishedDeploying, Player);
	if (FRTSPlayers::HasMatchRoles() && HQ->GetNomadicStatus() == ENomadStatus::Building)
	{
		OnHQFinishedDeploying(Player);
		return;
	}
	if (not M_Data->bDeployHQAtOnce || not HQ->GetIsInTruckMode())
	{
		return;
	}
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Player]()
	{
		DeployHQ(Player);
	}), MissionArrivalForceConstants::HQDeployDelaySeconds, false);
}

void UMissionArrivalForceSubsystem::DeployHQ(const uint8 Player) const
{
	ANomadicVehicle* const HQ = M_Arrivals[Player].HQ.Get();
	if (not IsValid(HQ) || not HQ->GetIsInTruckMode())
	{
		return;
	}
	const FVector Location = HQ->GetActorLocation();
	const FRotator Rotation(0.f, HQ->GetActorRotation().Yaw, 0.f);
	const ECommandQueueError Error = HQ->CreateBuildingAtLocation(Location, Rotation, true);
	if (Error != ECommandQueueError::NoError)
	{
		RTSFunctionLibrary::ReportError("StartArrivalForce: the HQ refused its deploy order.");
	}
}

void UMissionArrivalForceSubsystem::OnHQFinishedDeploying(const uint8 Player)
{
	M_Arrivals[Player].bHasHQDeployed = true;
	UE_LOG(LogMissionArrivalForce, Display, TEXT("RTS_ARRIVAL HQ deployed, %d harvesters start"),
	       M_Arrivals[Player].WaitingHarvesters.Num());
	const TArray<TWeakObjectPtr<AActor>> Harvesters = M_Arrivals[Player].WaitingHarvesters;
	M_Arrivals[Player].WaitingHarvesters.Reset();
	for (const TWeakObjectPtr<AActor>& Harvester : Harvesters)
	{
		OrderHarvest(Harvester.Get());
	}
}

// ------------------------------------------------------------------
// Columns
// ------------------------------------------------------------------

void UMissionArrivalForceSubsystem::ScheduleColumns(const uint8 Player)
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	const TArray<FMissionArrivalUnit>& Units = M_Data->GetUnitsForFaction(
		FRTSPlayers::HasMatchRoles() ? FRTSPlayerStates::FactionFor(this, Player) : FRTS_Statics::GetPlayerFaction(this));
	TArray<int32> NextSlotPerEntry;
	NextSlotPerEntry.Init(0, M_Data->EntryPoints.Num());
	for (const FMissionArrivalUnit& Unit : Units)
	{
		if (not M_Data->EntryPoints.IsValidIndex(Unit.EntryPointIndex) || not Unit.Unit.GetIsSet())
		{
			RTSFunctionLibrary::ReportError("Arrival force " + M_Data->GetName() + ": a unit has no valid entry point "
				"or no unit picked; it is skipped.");
			continue;
		}
		for (int32 Copy = 0; Copy < Unit.Count; ++Copy)
		{
			const int32 EntryIndex = Unit.EntryPointIndex;
			const int32 SlotIndex = NextSlotPerEntry[EntryIndex]++;
			const float Delay = M_Data->EntryPoints[EntryIndex].StartDelaySeconds
				+ SlotIndex * M_Data->SpawnIntervalSeconds;
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(
				                                  this, [this, Player, Unit, EntryIndex, SlotIndex]()
				                                  {
					                                  SpawnUnit(Player, Unit, EntryIndex, SlotIndex);
				                                  }), FMath::Max(Delay, 0.01f), false);
		}
	}
}

void UMissionArrivalForceSubsystem::SpawnUnit(const uint8 Player, const FMissionArrivalUnit& Unit, const int32 EntryIndex,
                                              const int32 SlotIndex)
{
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner) || not GetIsValidData())
	{
		return;
	}
	const FVector Forward = GetColumnForward(EntryIndex);
	const FVector Right(-Forward.Y, Forward.X, 0.f);
	const float Side = (SlotIndex % 2 == 0 ? 1.f : -1.f) * M_Data->SpawnSideOffset;
	const FVector SpawnLocation = GetGroundLocation(M_Data->EntryPoints[EntryIndex].SpawnLocation + M_Arrivals[Player].Offset + Right * Side);
	const FRotator Facing(0.f, Forward.Rotation().Yaw, 0.f);
	const FTrainingOption Option = Unit.Unit.ToTrainingOption();
	const TWeakObjectPtr<UMissionArrivalForceSubsystem> WeakThis(this);
	auto OnSpawned = [WeakThis, Player, EntryIndex, SlotIndex](const FTrainingOption&, AActor* SpawnedActor, const int32)
	{
		if (WeakThis.IsValid())
		{
			WeakThis->OnUnitSpawned(Player, SpawnedActor, EntryIndex, SlotIndex);
		}
	};
	const bool bQueued = Unit.ExactClass.IsNull()
		                     ? Spawner->AsyncSpawnOptionAtLocation(Option, SpawnLocation, this, SlotIndex, OnSpawned,
		                                                           Facing, Player)
		                     : Spawner->AsyncSpawnClassAtLocation(Unit.ExactClass, Option, SpawnLocation, this,
		                                                          SlotIndex, OnSpawned, Facing,
		                                                          Player);
	if (not bQueued)
	{
		RTSFunctionLibrary::ReportError("Arrival force " + M_Data->GetName() + " could not queue a unit spawn.");
	}
}

void UMissionArrivalForceSubsystem::OnUnitSpawned(const uint8 Player, AActor* SpawnedActor, const int32 EntryIndex, const int32 SlotIndex)
{
	if (not IsValid(SpawnedActor))
	{
		return;
	}
	if (IsValid(SpawnedActor->FindComponentByClass<UHarvester>()))
	{
		if (M_Arrivals[Player].bHasHQDeployed)
		{
			UWorld* const World = GetWorld();
			const TWeakObjectPtr<AActor> WeakHarvester(SpawnedActor);
			FTimerHandle Handle;
			if (World)
			{
				World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakHarvester]()
				{
					OrderHarvest(WeakHarvester.Get());
				}), MissionArrivalForceConstants::FirstOrderDelaySeconds, false);
			}
			return;
		}
		M_Arrivals[Player].WaitingHarvesters.Add(SpawnedActor);
	}
	TryOrderToSlot(Player, SpawnedActor, EntryIndex, SlotIndex, -MissionArrivalForceConstants::FirstOrderDelaySeconds);
}

void UMissionArrivalForceSubsystem::TryOrderToSlot(const uint8 Player, TWeakObjectPtr<AActor> WeakUnit, const int32 EntryIndex,
                                                   const int32 SlotIndex, const float SecondsWaited)
{
	using namespace MissionArrivalForceConstants;
	AActor* const Unit = WeakUnit.Get();
	UWorld* const World = GetWorld();
	if (not IsValid(Unit) || World == nullptr)
	{
		return;
	}
	const ASquadController* const Squad = Cast<ASquadController>(Unit);
	const bool bMustWait = SecondsWaited < 0.f
		|| (IsValid(Squad) && not Squad->GetIsSquadFullyLoaded() && SecondsWaited < SquadLoadMaxSeconds);
	if (bMustWait)
	{
		const float WaitStep = SecondsWaited < 0.f ? -SecondsWaited : SquadLoadPollSeconds;
		const float NextWaited = SecondsWaited < 0.f ? 0.f : SecondsWaited + SquadLoadPollSeconds;
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(
			                                  this, [this, Player, WeakUnit, EntryIndex, SlotIndex, NextWaited]()
			                                  {
				                                  TryOrderToSlot(Player, WeakUnit, EntryIndex, SlotIndex, NextWaited);
			                                  }), WaitStep, false);
		return;
	}
	ICommands* const Commands = Cast<ICommands>(Unit);
	if (Commands == nullptr)
	{
		return;
	}
	const FRotator Facing(0.f, GetLineForward(EntryIndex).Rotation().Yaw, 0.f);
	(void)Commands->MoveToLocation(GetSlotLocation(Player, EntryIndex, SlotIndex), true, Facing);
}

FVector UMissionArrivalForceSubsystem::GetColumnForward(const int32 EntryIndex) const
{
	const FMissionArrivalEntryPoint& Entry = M_Data->EntryPoints[EntryIndex];
	FVector Forward = (Entry.GatherLocation - Entry.SpawnLocation).GetSafeNormal2D();
	return Forward.IsNearlyZero() ? FVector::ForwardVector : Forward;
}

FVector UMissionArrivalForceSubsystem::GetLineForward(const int32 EntryIndex) const
{
	const FMissionArrivalEntryPoint& Entry = M_Data->EntryPoints[EntryIndex];
	if (not Entry.bUseLineYaw)
	{
		return GetColumnForward(EntryIndex);
	}
	return FRotator(0.f, Entry.LineYaw, 0.f).Vector();
}

FVector UMissionArrivalForceSubsystem::GetSlotLocation(const uint8 Player, const int32 EntryIndex, const int32 SlotIndex) const
{
	const int32 PerRow = FMath::Max(1, M_Data->SlotsPerRow);
	const int32 Row = SlotIndex / PerRow;
	const int32 Column = SlotIndex % PerRow;
	const FVector Forward = GetLineForward(EntryIndex);
	const FVector Right(-Forward.Y, Forward.X, 0.f);
	// Rows fill backwards from the gather point, the way the column arrived (or against LineYaw).
	const FVector Slot = M_Data->EntryPoints[EntryIndex].GatherLocation + M_Arrivals[Player].Offset
		+ Right * ((Column - (PerRow - 1) * 0.5f) * M_Data->SlotSpacing)
		- Forward * (Row * M_Data->SlotSpacing);
	bool bProjected = false;
	const FVector Projected = RTSFunctionLibrary::GetLocationProjected(this, GetGroundLocation(Slot), true, bProjected);
	return bProjected ? Projected : GetGroundLocation(Slot);
}

void UMissionArrivalForceSubsystem::OrderHarvest(AActor* Harvester) const
{
	ICommands* const Commands = Cast<ICommands>(Harvester);
	UWorld* const World = GetWorld();
	if (Commands == nullptr || World == nullptr)
	{
		return;
	}
	ACPPResourceMaster* Closest = nullptr;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();
	for (TActorIterator<ACPPResourceMaster> It(World); It; ++It)
	{
		const UResourceComponent* const Resource = It->GetResourceComponent();
		if (not IsValid(Resource) || Resource->GetResourceType() != ERTSResourceType::Resource_Radixite)
		{
			continue;
		}
		const float DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), Harvester->GetActorLocation());
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			Closest = *It;
		}
	}
	if (IsValid(Closest))
	{
		(void)Commands->HarvestResource(Closest, true);
	}
}

FVector UMissionArrivalForceSubsystem::GetGroundLocation(const FVector& Point) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not FMath::IsNearlyZero(Point.Z))
	{
		return Point;
	}
	using MissionArrivalForceConstants::GroundTraceHalfHeight;
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(MissionArrivalForceGround), false);
	if (World->LineTraceSingleByChannel(Hit, FVector(Point.X, Point.Y, GroundTraceHalfHeight),
	                                    FVector(Point.X, Point.Y, -GroundTraceHalfHeight), ECC_Visibility, Params))
	{
		return Hit.ImpactPoint;
	}
	return Point;
}
