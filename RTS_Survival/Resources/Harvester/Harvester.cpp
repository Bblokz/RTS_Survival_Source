// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Resources/Harvester/HarvesterText.h"

#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "AIController.h"
#include "AITypes.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Resources/Harvester/HarvesterInterface/HarvesterInterface.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include  "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Resources/Harvester/HarvesterInterface/HarvesterInterface.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/Resource.h"
#include "Components/StaticMeshComponent.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Resources/UnloadStation/UnloadStationTypes.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHarvester, Log, All);

namespace HarvesterWatchdogPrivate
{
	// Longest harvest montage in the project at play rate 1 (Pz I, Pz IV, T-34 Breaker: 10 s), with slack.
	constexpr float NominalHarvestMontageSeconds = 12.f;
	constexpr float WatchdogSlackSeconds = 6.f;
}

namespace HarvesterAutonomousPrivate
{
	// How often an idle autonomous (AI) harvester looks again for a field, or for a drop-off for its cargo.
	constexpr float AutonomousHarvestRetrySeconds = 10.f;
	// The first attempt after StartAutonomousHarvest; short so a harvester that just spawned starts at once, but late
	// enough for BeginPlay and the async resource data to be in place.
	constexpr float AutonomousHarvestFirstAttemptSeconds = 0.5f;
	// Nearest fields asked from the async thread; blacklisted and fully occupied ones are skipped.
	constexpr int32 AutonomousResourceCandidates = 8;
	constexpr uint8 HumanPlayer = 1;
}

namespace HarvesterCargoPackPrivate
{
	bool CanShowFeedback(const UHarvester& Harvester)
	{
		return not FRTSPlayers::HasMatchRoles() ||
			FRTSPlayers::IsActorAlliedToPlayer(Harvester.GetOwner(), FRTSPlayerStates::GetLocalPlayer(&Harvester));
	}

	// Small, growth-free Blueprints of each cargo type; ChildBps is always cooked.
	const TCHAR* const RadixitePackClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal."
			"Resource_Radixite_Crystal_NoDecal_C");
	const TCHAR* const MetalPackClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C");
	constexpr float RadixitePackScale = 0.45f;
	constexpr float MetalPackScale = 0.5f;
	// Clear of the hull (about 3.5 m half length) and of the harvest spots around the pack.
	constexpr float PackDistanceFromHarvester = 900.f;
	// How far a candidate spot may be moved onto the navmesh; further means the spot is inside a building or cliff.
	const FVector PackNavProjectionExtent(250.f, 250.f, 600.f);
	constexpr float PackGroundTraceUp = 600.f;
	constexpr float PackGroundTraceDown = 1500.f;
	constexpr float DumpTextHeight = 300.f;
	constexpr float DumpTextWrapAt = 400.f;
	constexpr float DumpTextRiseDeltaZ = 75.f;
	constexpr float DumpTextVisibleSeconds = 2.f;
	constexpr float DumpTextFadeOutSeconds = 1.f;
	// A pack dumped from a bay queue stays this far from the waiting slots and the bays' approach points.
	constexpr float QueuePackClearanceCm = 600.f;
	// Waiting slots kept clear (slot 0 and the ones behind it).
	constexpr int32 QueuePackKeepClearSlots = 4;
}

// Sets default values for this component's properties
UHarvester::UHarvester()
	: M_HarvestStatus(), M_AllowedResources(),
	  M_PlayerResourceManager(nullptr), M_AIController(nullptr),
	  bM_IsAbleToHarvest(true), M_TargetResourceType(), M_OwnerMeshComponent(nullptr), M_ResourceAcceptanceRadius(0),
	  M_HarvestingTime(0), M_CurrentDropOffMoveGoal(FVector::ZeroVector),
	  M_DropOffMoveDestination(EDropOffMoveDestination::DropOffPoint)
{
	TargetResource = nullptr;
	PrimaryComponentTick.bCanEverTick = false;
	M_OccupiedHarvestingLocation.Location = FVector::ZeroVector;
	M_OccupiedHarvestingLocation.Direction = EHarvestLocationDirection::INVALID;
	InitDefaultCargoPackSettings();
}

void UHarvester::InitDefaultCargoPackSettings()
{
	using namespace HarvesterCargoPackPrivate;
	FHarvesterCargoPackSettings RadixitePack;
	RadixitePack.PackClass = TSoftClassPtr<ACPPResourceMaster>(FSoftObjectPath(RadixitePackClassPath));
	RadixitePack.PackScale = RadixitePackScale;
	CargoPackSettings.Add(ERTSResourceType::Resource_Radixite, RadixitePack);
	FHarvesterCargoPackSettings MetalPack;
	MetalPack.PackClass = TSoftClassPtr<ACPPResourceMaster>(FSoftObjectPath(MetalPackClassPath));
	MetalPack.PackScale = MetalPackScale;
	CargoPackSettings.Add(ERTSResourceType::Resource_Metal, MetalPack);
}

TArray<ERTSResourceType> UHarvester::GetAllowedResourceTypes()
{
	return M_AllowedResources;
}

TWeakObjectPtr<UResourceComponent> UHarvester::GetTargetResource() const
{
	return TargetResource;
}

void UHarvester::UpgradeCapacityForResource(const int32 ExtraCapacity, const ERTSResourceType ResourceType)
{
	if (ExtraCapacity <= 0)
	{
		return;
	}

	for (const ERTSResourceType AllowedResource : M_AllowedResources)
	{
		if (AllowedResource != ResourceType)
		{
			continue;
		}

		FHarvesterCargoSlot* CargoSlot = M_CargoSpace.Find(ResourceType);
		if (CargoSlot == nullptr)
		{
			return;
		}

		CargoSlot->MaxCapacity += ExtraCapacity * HarvesterYield::CargoCapacityMultiplier;
		return;
	}
}

void UHarvester::UpgradeCapcityForResource(const int32 ExtraCapacity, const ERTSResourceType ResourceType)
{
	UpgradeCapacityForResource(ExtraCapacity, ResourceType);
}

void UHarvester::UpgradeHarvestingAnimationPlayRate(const float NewHarvestingAnimationPlayRate)
{
	if (NewHarvestingAnimationPlayRate <= 0.f)
	{
		return;
	}

	HarvestingAnimationPlayRate = NewHarvestingAnimationPlayRate;
}

float UHarvester::GetHarvestAnimationPlayRate() const
{
	return HarvestingAnimationPlayRate;
}

int32 UHarvester::GetDropOffAmount()
{
	if (M_CargoSpace.Contains(M_TargetResourceType))
	{
		return M_CargoSpace[M_TargetResourceType].CurrentAmount;
	}
	FString Name = "Owner Not Valid";
	if (const AActor* Owner = GetOwner())
	{
		Name = Owner->GetName();
	}
	RTSFunctionLibrary::ReportError("Last targeted resource type not in harvester cargo!"
		"\n Resource type: " + Global_GetResourceTypeAsString(M_TargetResourceType) +
		"Harvester: " + Name);
	return int32();
}

int32 UHarvester::SpaceLeftForTargetResource()
{
	if (M_CargoSpace.Contains(M_TargetResourceType))
	{
		return M_CargoSpace[M_TargetResourceType].MaxCapacity - M_CargoSpace[M_TargetResourceType].CurrentAmount;
	}
	return int32();
}

void UHarvester::RotateTowardsTargetLocation(const FVector& TargetLocation)
{
	AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	FRotator OwnerRotation = Owner->GetActorRotation();
	const FRotator TargetRotation = UKismetMathLibrary::FindLookAtRotation(GetHarvesterLocation(), TargetLocation);
	OwnerRotation.Yaw = TargetRotation.Yaw;
	Owner->SetActorRotation(OwnerRotation, ETeleportType::TeleportPhysics);
}

bool UHarvester::SetTargetResource(TWeakObjectPtr<UResourceComponent> NewTargetResource)
{
	if (NewTargetResource.IsValid() && M_CargoSpace.Contains(NewTargetResource->GetResourceType()))
	{
		TargetResource = NewTargetResource;
		M_TargetResourceType = TargetResource->GetResourceType();
		return true;
	}
	return false;
}

bool UHarvester::GetIsTargetResourceHarvestable() const
{
	return TargetResource.IsValid() && TargetResource->StillContainsResources();
}

bool UHarvester::GetIsUsableDropOffForCargo(const UResourceDropOff& DropOff) const
{
	// A crane drop-off without a bin for this cargo (metal at the refinery) refuses it: find one that takes it.
	return DropOff.GetIsDropOffActive() && DropOff.GetAcceptsHarvesterCargo(M_TargetResourceType)
		&& DropOff.GetDropOffCapacity(M_TargetResourceType) > 0
		&& not M_DropOffBlacklist.Contains(TWeakObjectPtr<UResourceDropOff>(const_cast<UResourceDropOff*>(&DropOff)));
}

bool UHarvester::GetHasTargetDropOffCapacity() const
{
	return M_TargetDropOff.IsValid() && M_TargetDropOff->GetIsDropOffActive()
		&& M_TargetDropOff->GetAcceptsHarvesterCargo(M_TargetResourceType)
		&& M_TargetDropOff->GetDropOffCapacity(M_TargetResourceType) > 0;
}

FVector UHarvester::GetHarvesterLocation() const
{
	if (const AActor* Owner = GetOwner())
	{
		return Owner->GetActorLocation();
	}
	return FVector(0.f, 0.f, 0.f);
}

bool UHarvester::GetIsCargoFull(const ERTSResourceType ResourceType) const
{
	if (M_CargoSpace.Contains(ResourceType))
	{
		return M_CargoSpace[ResourceType].IsFull();
	}
	FString Name = "Owner Not Valid";
	if (const AActor* Owner = GetOwner())
	{
		Name = Owner->GetName();
	}
	RTSFunctionLibrary::ReportError("Provided resource type is not in harvester cargo!"
		"\n Resource type: " + Global_GetResourceTypeAsString(ResourceType) +
		"Harvester: " + Name);
	return false;
}

bool UHarvester::AddHarvestedResourcesToCargo(const int32 Amount, const ERTSResourceType ResourceType)
{
	if (M_CargoSpace.Contains(ResourceType))
	{
		if (M_CargoSpace[ResourceType].MaxCapacity < M_CargoSpace[ResourceType].CurrentAmount + Amount)
		{
			M_CargoSpace[ResourceType].CurrentAmount = M_CargoSpace[ResourceType].MaxCapacity;
			return true;
		}
		M_CargoSpace[ResourceType].AddResource(Amount);
		if (GetIsValidOwnerHarvesterInterface())
		{
			M_IOwnerHarvesterInterface->OnResourceStorageChanged(GetPercentageCapacityFilled(ResourceType), ResourceType);
		}
		return M_CargoSpace[ResourceType].IsFull();
	}
	FString Name = "Owner Not Valid";
	if (const AActor* Owner = GetOwner())
	{
		Name = Owner->GetName();
	}
	RTSFunctionLibrary::ReportError(
		"Attempted to add harvester cargo for a resource type this harvester does not support!"
		"Resource type: " + Global_GetResourceTypeAsString(ResourceType) +
		"Harvester: " + Name);
	return true;
}

namespace HarvesterFilePrivate
{
    // Dedicated mission intakes retain a harvester's assignment until the player orders another destination.
    void ClearSingleLoadDestination(TWeakObjectPtr<UResourceDropOff>& Destination)
    {
        if (not Destination.IsValid() || not Destination->GetIsDropOffActive() || not Destination->KeepsOrderedDeliveryDestination())
        {
            Destination.Reset();
        }
    }
}

void UHarvester::ResetHarvesterTargets()
{
	M_TargetResourceType = ERTSResourceType::Resource_None;
	M_TargetDropOff = nullptr;
	HarvesterFilePrivate::ClearSingleLoadDestination(M_PlayerChosenDropOff);
	TargetResource = nullptr;
	M_TargetResourceTypeAfterDropOff = ERTSResourceType::Resource_None;
}

bool UHarvester::GetIsWorker(const AActor* Actor)
{
	const UHarvester* const Harvester = IsValid(Actor) ? Actor->FindComponentByClass<UHarvester>() : nullptr;
	return IsValid(Harvester) && not Harvester->GetIsCombatUnit();
}

int32 UHarvester::GetPercentageCapacityFilled(const ERTSResourceType ResourceType) const
{
	if (M_CargoSpace.Contains(ResourceType))
	{
		return (M_CargoSpace[ResourceType].CurrentAmount * 100) / M_CargoSpace[ResourceType].MaxCapacity;
	}
	return int32();
}

bool UHarvester::CheckHasOtherCargo(TWeakObjectPtr<UResourceComponent> NewTargetResource,
                                    const AResourceUnloadStation* DumpAtQueueOf)
{
	if (not NewTargetResource.IsValid())
	{
		return false;
	}
	for (auto EachResoruce : M_CargoSpace)
	{
		if (EachResoruce.Value.ResourceType != NewTargetResource->GetResourceType() && EachResoruce.Value.CurrentAmount > 0)
		{
			TargetResource = NewTargetResource;
			M_TargetResourceType = EachResoruce.Value.ResourceType;
			M_TargetResourceTypeAfterDropOff = NewTargetResource->GetResourceType();
			// Ordered away from a bay queue: the player wants the new resource now, not another wait for a bay.
			if (DumpAtQueueOf != nullptr && TryDumpCargoForPendingResourceSwitch(DumpAtQueueOf))
			{
				return true;
			}
			HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
			return true;
		}
	}
	return false;
}

void UHarvester::ResetHarvesterLocation()
{
	if (M_OccupiedHarvestingLocation.Location.IsNearlyZero())
	{
		return;
	}
	if (M_OccupiedResource.IsValid())
	{
		M_OccupiedResource->RegisterOccupiedLocation(M_OccupiedHarvestingLocation, false, this);
	}
	M_OccupiedResource = nullptr;
	M_OccupiedHarvestingLocation.Direction = EHarvestLocationDirection::INVALID;
	M_OccupiedHarvestingLocation.Location = FVector::ZeroVector;
}

void UHarvester::OnCargoNotFullAfterHarvesting()
{
	const EResourceValidation Validation = GetCanHarvestResource();
	if (Validation == EResourceValidation::IsValidForHarvest)
	{
		HarvestAIExecuteAction(EHarvesterAIAction::PlayHarvestAnimation);
		return;
	}
	ResetHarvesterLocation();
	const EHarvesterAIAction Action = ResourceValidationIntoAction(Validation);
	HarvestAIExecuteAction(Action);
}
#include "RTS_Survival/Game/Net/Players/RTSOwnerHarvest.inl"

void UHarvester::SetupGameResourceManagerReference(const UWorld* World)
{
	AGameStateBase* GameState = World->GetGameState();
	if (!IsValid(GameState))
	{
		RTSFunctionLibrary::ReportError("Gamestate is null at SetupGameResourceManagerReference in Harvester"
			"\n Harvester: " + GetName());
		return;
	}
	ACPPGameState* CPPGameState = Cast<ACPPGameState>(GameState);
	if (!IsValid(CPPGameState))
	{
		RTSFunctionLibrary::ReportFailedCastError("GameState", "CPPGameState",
		                                          "UHarvester::SetupGameResourceManagerReference");
		return;
	}
	M_GameResourceManager = CPPGameState->GetGameResourceManager();
	if (!IsValid(M_GameResourceManager))
	{
		RTSFunctionLibrary::ReportError("Harvester could not get access to GameResourceManager"
			" in SetupGameResourceManagerReference"
			"\n Harvester: " + GetName());
	}
}

void UHarvester::OnHarvestedAddReturnCargoAbility() const
{
	if (not M_CommandOwner.IsValid() || M_CommandOwner->HasAbility(EAbilityID::IdReturnCargo))
	{
		return;
	}
	M_CommandOwner->AddAbility(EAbilityID::IdReturnCargo);
}

void UHarvester::OnCargoEmptyRemoveReturnCargoAbility() const
{
	if (not M_CommandOwner.IsValid() || not M_CommandOwner->HasAbility(EAbilityID::IdReturnCargo))
	{
		return;
	}
	M_CommandOwner->RemoveAbility(EAbilityID::IdReturnCargo);
}

bool UHarvester::GetIsHarvesterIdle() const
{
	if (not M_CommandOwner.IsValid() || M_CommandOwner->GetActiveCommandID() != EAbilityID::IdIdle)
	{
		return false;
	}
	return true;
}

void UHarvester::CheckHarvesterIdle()
{
	// A fighting tank that stands idle after a battle must not drive back to the field on its own.
	if (bM_IsCombatUnit)
	{
		return;
	}
	// The autonomous loop runs its own idle check (TickAutonomousHarvest) and must not switch resource type.
	if (GetIsHarvestingAutonomously() || !GetIsHarvesterIdle())
	{
		return;
	}
	const ERTSResourceType MostFullType = GetResourceTypeOfMostFullCargo();
	if (MostFullType != ERTSResourceType::Resource_None)
	{
		TGuardValue<bool> OwnOrder(bM_IssuingOwnReturnCargo, true);
		M_CommandOwner->ReturnCargo(true);
		return;
	}
	if (M_TargetResourceType != ERTSResourceType::Resource_None)
	{
		IdleHarvester_AsyncFindTargetResource();
	}
}

void UHarvester::IdleHarvester_AsyncFindTargetResource()
{
	if (not IsValid(M_GameResourceManager))
	{
		return;
	}
	TWeakObjectPtr<UHarvester> WeakThis(this);
	M_GameResourceManager->AsyncRequestClosestResource(
		GetHarvesterLocation(),
		8,
		M_TargetResourceType,
		[WeakThis](const TArray<TWeakObjectPtr<UResourceComponent>>& Resources)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			if (const UHarvester* This = WeakThis.Get())
			{
				This->AsyncOnReceiveResourceForIdle(Resources);
			}
		}
	);
	HarvestDebug("IDLE Started async request to find closest resource!", FColor::Green);
}

void UHarvester::AsyncOnReceiveResourceForIdle(TArray<TWeakObjectPtr<UResourceComponent>> Resources) const
{
	if (!GetIsHarvesterIdle())
	{
		return;
	}
	for (const TWeakObjectPtr<UResourceComponent>& Resource : Resources)
	{
		if (!Resource.IsValid())
		{
			continue;
		}
		// NEW: respect blacklists even for idle auto-pick
		if (M_ResourceBlacklist.Contains(Resource)
			|| (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->CanHarvest(GetOwner(), Resource->GetOwner())))
		{
			continue;
		}
		M_CommandOwner->HarvestResource(Resource.Get()->GetOwner(), true);
		return;
	}
}

void UHarvester::ExecuteHarvestResourceCommand(UResourceComponent* NewTargetResource)
{
	// Only the order that OnHarvestOrderInterruptsCommand saw arrive at the queue, this frame, may dump the cargo.
	const AResourceUnloadStation* DumpAtQueueOf = M_QueueDumpOrder.Frame == GFrameCounter
		                                              ? M_QueueDumpOrder.Station.Get()
		                                              : nullptr;
	M_QueueDumpOrder = FHarvesterQueueDumpOrder();
	ResetHarvesterLocation();
	ResetHarvesterTargets();
	if (CheckHasOtherCargo(NewTargetResource, DumpAtQueueOf))
	{
		return;
	}
	if (SetTargetResource(NewTargetResource))
	{
		const EResourceValidation Validation = GetCanHarvestResource();
		HarvestDebug("Start validation: " + GetStringResourceValidation(Validation), FColor::Green);
		const EHarvesterAIAction Action = ResourceValidationIntoAction(Validation);
		HarvestDebug("Start action: " + GetStringHarvesterAIStatus(Action), FColor::Green);
		HarvestAIExecuteAction(Action);
		return;
	}
	HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
	HarvestDebug(
		"Terminate harvest command immediately as resource is not valid or resource type not in cargo space",
		FColor::Red);
}

void UHarvester::ExecuteReturnCargoCommand(AActor* PlayerChosenDropOffActor)
{
	StopRunningHarvestLogicForReturnCargo();
	M_PlayerChosenDropOff.Reset();
	if (UResourceDropOff* ChosenDropOff = GetDropOffOfActor(PlayerChosenDropOffActor))
	{
		const ERTSResourceType ChosenType = GetCargoTypeDeliverableTo(*ChosenDropOff);
		if (ChosenType != ERTSResourceType::Resource_None)
		{
			HarvestDebug("Player chose drop-off " + GetNameSafe(PlayerChosenDropOffActor), FColor::Green);
			M_PlayerChosenDropOff = ChosenDropOff;
			M_TargetResourceType = ChosenType;
			HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
			return;
		}
		// Taken since the click (storage filled, packed up): the closest drop-off that takes the cargo, as before.
		HarvestDebug("Chosen drop-off no longer takes the cargo; use the closest one.", FColor::Orange);
	}
	const ERTSResourceType MostFullType = GetResourceTypeOfMostFullCargo();
	if (MostFullType == ERTSResourceType::Resource_None)
	{
		FinishReturnCargoCommand();
		return;
	}
	M_TargetResourceType = MostFullType;
	HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
}

void UHarvester::StopRunningHarvestLogicForReturnCargo()
{
	if (M_HarvestStatus == EHarvesterAIAction::NoHarvestingAction)
	{
		return;
	}
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s return cargo stops %s"), *GetNameSafe(GetOwner()),
	       *GetStringHarvesterAIStatus(M_HarvestStatus));
	TerminateHarvestCommand();
}

UResourceDropOff* UHarvester::GetDropOffOfActor(const AActor* Actor)
{
	if (not IsValid(Actor))
	{
		return nullptr;
	}
	if (UResourceDropOff* OwnDropOff = Actor->FindComponentByClass<UResourceDropOff>())
	{
		return OwnDropOff;
	}
	// The crane, trolleys and bins are the station's own actor, not the building's.
	if (const AResourceUnloadStation* Station = Cast<AResourceUnloadStation>(Actor))
	{
		return Station->GetDropOff();
	}
	return nullptr;
}

ERTSResourceType UHarvester::GetCargoTypeDeliverableTo(const UResourceDropOff& DropOff,
                                                       bool* bOutBlockedByCapacity) const
{
	if (bOutBlockedByCapacity != nullptr)
	{
		*bOutBlockedByCapacity = false;
	}
	if (not DropOff.GetIsDropOffActive() || DropOff.GetOwningPlayer() != static_cast<int8>(GetOwningPlayer()))
	{
		return ERTSResourceType::Resource_None;
	}
	bool bHasFullStorage = false;
	int32 FullestAmount = 0;
	ERTSResourceType FullestType = ERTSResourceType::Resource_None;
	for (const auto& CargoSlot : M_CargoSpace)
	{
		const ERTSResourceType Type = CargoSlot.Value.ResourceType;
		if (CargoSlot.Value.CurrentAmount <= FullestAmount || not DropOff.GetAcceptsHarvesterCargo(Type))
		{
			continue;
		}
		if (DropOff.GetDropOffCapacity(Type) <= 0)
		{
			bHasFullStorage |= DropOff.GetIsStorageFullForResource(Type);
			continue;
		}
		FullestAmount = CargoSlot.Value.CurrentAmount;
		FullestType = Type;
	}
	if (bOutBlockedByCapacity != nullptr)
	{
		*bOutBlockedByCapacity = bHasFullStorage && FullestType == ERTSResourceType::Resource_None;
	}
	return FullestType;
}

bool UHarvester::TryUsePlayerChosenDropOff()
{
	UResourceDropOff* ChosenDropOff = M_PlayerChosenDropOff.Get();
	if (ChosenDropOff == nullptr)
	{
		return false;
	}
	// A blacklisted choice had its bays unreachable three times in a row: give up on it rather than loop.
	const bool bIsUsable = ChosenDropOff->GetIsDropOffActive()
		&& ChosenDropOff->GetOwningPlayer() == static_cast<int8>(GetOwningPlayer())
		&& ChosenDropOff->GetAcceptsHarvesterCargo(M_TargetResourceType)
		&& ChosenDropOff->GetDropOffCapacity(M_TargetResourceType) > 0
		&& not M_DropOffBlacklist.Contains(M_PlayerChosenDropOff);
	if (not bIsUsable)
	{
		HarvestDebug("Player-chosen drop-off is gone, full, refuses the cargo or unreachable; use the closest one.",
		             FColor::Orange);
		M_PlayerChosenDropOff.Reset();
		return false;
	}
	bM_PlayerOrderedReturnCargo = false;
	M_TargetDropOff = ChosenDropOff;
	HarvestAIExecuteAction(EHarvesterAIAction::MoveToDropOff);
	return true;
}

void UHarvester::FinishHarvestCommand()
{
	ResetHarvesterLocation();
	if (M_CommandOwner.IsValid())
	{
		M_CommandOwner->DoneExecutingCommand(EAbilityID::IdHarvestResource);
	}
}

void UHarvester::FinishReturnCargoCommand() const
{
	if (M_CommandOwner.IsValid())
	{
		M_CommandOwner->DoneExecutingCommand(EAbilityID::IdReturnCargo);
	}
}

void UHarvester::OnHarvestAnimationFinished()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		NetCopy_RepeatHarvesting();
		return;
	}
	if (M_HarvestStatus != EHarvesterAIAction::PlayHarvestAnimation)
	{
		// A montage that ended after the harvester moved on (watchdog, new command); nothing to finish.
		return;
	}
	StopHarvestAnimationWatchdog();
	SetOwnerKeepsMontagesTicking(false);
	const EResourceValidation Validation = GetCanHarvestResource();
	if (Validation == EResourceValidation::IsValidForHarvest)
	{
		HarvestAIExecuteAction(EHarvesterAIAction::HarvestResource);
		return;
	}
	ResetHarvesterLocation();
	const EHarvesterAIAction Action = ResourceValidationIntoAction(Validation);
	HarvestDebug(
		"Animation finished Harvest action as resource could not be harvested: " +
		GetStringHarvesterAIStatus(Action), FColor::Orange);
	HarvestAIExecuteAction(Action);
}

void UHarvester::TerminateHarvestCommand()
{
	switch (M_HarvestStatus)
	{
	case EHarvesterAIAction::NoHarvestingAction:
		return;
	case EHarvesterAIAction::MoveToResource:
	case EHarvesterAIAction::MoveToDropOff:
	case EHarvesterAIAction::UnstuckTowardsResource:
	case EHarvesterAIAction::UnstuckTowardsDropOff:
		if (GetIsValidAIController())
		{
			if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
			{
				PathFollowingComponent->OnRequestFinished.RemoveAll(this);
			}
			M_AIController->StopMovement();
		}
		break;
	case EHarvesterAIAction::PlayHarvestAnimation:
		StopHarvestAnimationWatchdog();
		SetOwnerKeepsMontagesTicking(false);
		if (GetIsValidOwnerHarvesterInterface())
		{
			M_IOwnerHarvesterInterface->Execute_StopHarvesterAnimation(GetOwner());
		}
		OnHarvestAnimation.Broadcast(false);
		break;
	case EHarvesterAIAction::AsyncFindResource:
	case EHarvesterAIAction::AsyncFindDropOff:
	case EHarvesterAIAction::WaitForUnloadBay:
		if (GetIsValidAIController())
		{
			if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
			{
				PathFollowingComponent->OnRequestFinished.RemoveAll(this);
			}
			M_AIController->StopMovement();
		}
		break;
	case EHarvesterAIAction::MoveToUnloadBayApproach:
	case EHarvesterAIAction::ReverseIntoUnloadBay:
		StopUnloadMovement();
		break;
	case EHarvesterAIAction::HarvestResource:
	case EHarvesterAIAction::DropOff:
	case EHarvesterAIAction::FinishHarvestCommand:
	case EHarvesterAIAction::CraneUnloading:
		break;
	}
	// Keep delivered cargo credited and the remaining cargo on board when an order interrupts unloading.
	ReleaseUnloadBay();
	LeaveUnloadQueue();
	M_UnloadQueue.RouteFailures = 0;
	M_UnloadQueue.Diverts = 0;
	HarvesterFilePrivate::ClearSingleLoadDestination(M_PlayerChosenDropOff);
	HarvestDebug("Harvester terminated logic: " + GetStringHarvesterAIStatus(M_HarvestStatus), FColor::Red);
	ResetHarvesterLocation();
	M_HarvestStatus = EHarvesterAIAction::NoHarvestingAction;
}

int32 UHarvester::GetMaxCapacityForTargetResource(int32& OutCurrentAmount, ERTSResourceType& OutResource) const
{
	if (M_CargoSpace.Contains(M_TargetResourceType))
	{
		OutCurrentAmount = M_CargoSpace[M_TargetResourceType].CurrentAmount;
		OutResource = M_TargetResourceType;
		return M_CargoSpace[M_TargetResourceType].MaxCapacity;
	}
	for (const auto& CargoSlot : M_CargoSpace)
	{
		if (CargoSlot.Value.MaxCapacity != 0)
		{
			OutCurrentAmount = CargoSlot.Value.CurrentAmount;
			OutResource = CargoSlot.Value.ResourceType;
			return CargoSlot.Value.MaxCapacity;
		}
	}
	const FString OwnerName = IsValid(GetOwner()) ? GetOwner()->GetName() : "NULL";
	RTSFunctionLibrary::ReportError("Could not get any non-zero cargo space for any resource in harvester: " + GetName()
		+ "Of owner: " + OwnerName);
	OutCurrentAmount = 0;
	return 0;
}

void UHarvester::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetupAnimatedTextWidgetPoolManager();

	if (const UWorld* World = GetWorld())
	{
		SetupPlayerResourceManagerReference(World);
		SetupGameResourceManagerReference(World);
		FTimerDelegate Delegate;
		Delegate.BindUObject(this, &UHarvester::CheckHarvesterIdle);
		// A client's harvesters give themselves no orders: the idle check runs on the host only.
		if (not FRTSNetRole::GetIsConnectedClient(World))
		{
			World->GetTimerManager().SetTimer(M_CheckHarvesterIdleTimer, Delegate,
			                                  DeveloperSettings::GamePlay::Resources::HarvesterIdleCheckInterval,
			                                  true, 0.f);
		}

		// NEW: clear blacklists every 30 seconds
		World->GetTimerManager().SetTimer(
			M_BlacklistClearTimer, this, &UHarvester::ClearHarvestBlacklists, 30.f, true, 30.f);
	}
	M_CommandOwner = Cast<ICommands>(GetOwner());
	if (!M_CommandOwner.IsValid())
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "ICommands", "BeginPlay");
	}
}

void UHarvester::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetHarvesterLocation();
	ReleaseUnloadBay();
	LeaveUnloadQueue();
	Super::EndPlay(EndPlayReason);
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckHarvesterIdleTimer);
		World->GetTimerManager().ClearTimer(M_BlacklistClearTimer);
		World->GetTimerManager().ClearTimer(M_AutonomousHarvestTimer);
		World->GetTimerManager().ClearTimer(M_HarvestAnimationWatchdog);
	}
}

void UHarvester::SetupHarvester(
	const TArray<ERTSResourceType> NewAllowedResources,
	TMap<ERTSResourceType, int32> MaxCargoPerResource,
	const float AcceptanceRadiusResource,
	UMeshComponent* OwnerMeshComponent, const float HarvesterRadius, const bool bUseExactCargoCapacity)
{
	const int32 BaseCargoMultiplier = bUseExactCargoCapacity
		                                    ? HarvesterYield::ExactCargoCapacityMultiplier
		                                    : HarvesterYield::CargoCapacityMultiplier;
	M_AllowedResources = NewAllowedResources;
	for (ERTSResourceType ResourceType : M_AllowedResources)
	{
		if (MaxCargoPerResource.Contains(ResourceType))
		{
			FHarvesterCargoSlot CargoSlot;
			CargoSlot.ResourceType = ResourceType;
			CargoSlot.MaxCapacity = MaxCargoPerResource[ResourceType] * BaseCargoMultiplier;
			CargoSlot.CurrentAmount = 0;
			M_CargoSpace.Add(ResourceType, CargoSlot);
		}
		else
		{
			RTSFunctionLibrary::ReportErrorVariableNotInitialised(this,
			                                                      "MaxCargoPerResource for M_ResourceType: " +
			                                                      Global_GetResourceTypeAsString(ResourceType),
			                                                      "SetupHarvester",
			                                                      this->GetOwner());
		}
	}
	if (AcceptanceRadiusResource <= 0)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "AcceptanceRadiusResource",
		                                                      "SetupHarvester", this->GetOwner());
		M_ResourceAcceptanceRadius = 100.f;
	}
	else
	{
		M_ResourceAcceptanceRadius = AcceptanceRadiusResource;
	}
	IHarvesterInterface* OwnerAsHarvesterInterface = Cast<IHarvesterInterface>(GetOwner());
	if (OwnerAsHarvesterInterface)
	{
		M_IOwnerHarvesterInterface = TWeakInterfacePtr<IHarvesterInterface>(OwnerAsHarvesterInterface);
	}
	else
	{
		RTSFunctionLibrary::ReportFailedCastError("Owner", "IHarvesterInterface", "SetupHarvester");
	}
	M_AIController = Cast<AAIController>(Cast<APawn>(GetOwner())->GetController());
	if (not IsValid(M_AIController) && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "AIController", "SetupHarvester");
	}
	if (IsValid(OwnerMeshComponent))
	{
		M_OwnerMeshComponent = OwnerMeshComponent;
		M_OwnerMeshComponent->SetGenerateOverlapEvents(true);
		M_OwnerMeshComponent->SetCollisionResponseToChannel(ECC_Visibility, ECR_Overlap);
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "OwnerMeshComponent", "SetupHarvester");
	}
	if (HarvesterRadius <= 0)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "HarvesterRadius",
		                                                      "SetupHarvester", this->GetOwner());
		M_HarvesterRadius = 100.f;
	}
	else
	{
		M_HarvesterRadius = HarvesterRadius;
	}
}

void UHarvester::HarvestAIExecuteAction(const EHarvesterAIAction Action)
{
	// A client's harvesters do no work: no field is harvested and no cargo dropped off there. The end of the
	// command still runs, so the order does not stay behind as the active one.
	if (Action != EHarvesterAIAction::FinishHarvestCommand && FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_HarvestStatus = Action;
	switch (Action)
	{
	case EHarvesterAIAction::MoveToResource:
		HarvestAIAction_MoveToTargetResource();
		break;
	case EHarvesterAIAction::PlayHarvestAnimation:
		// Success path → clear one-teleport marker for this goal to avoid stale entries.
		if (TargetResource.IsValid())
		{
			M_TeleportedOnce_Resource.Remove(TargetResource);
		}
		HarvestAIAction_PlayHarvesterAnimation();
		break;
	case EHarvesterAIAction::HarvestResource:
		HarvestAIAction_HarvestTargetResource();
		break;
	case EHarvesterAIAction::AsyncFindDropOff:
		HarvestAIAction_AsyncGetDropOff();
		break;
	case EHarvesterAIAction::MoveToDropOff:
		HarvestAIAction_MoveToDropOff();
		break;
	case EHarvesterAIAction::DropOff:
		// Success path → clear one-teleport marker for this goal to avoid stale entries.
		if (M_TargetDropOff.IsValid())
		{
			M_TeleportedOnce_DropOff.Remove(M_TargetDropOff);
		}
		HarvestAIAction_DropOffResources();
		break;
	case EHarvesterAIAction::AsyncFindResource:
		HarvestAIAction_AsyncGetResource();
		break;
	case EHarvesterAIAction::FinishHarvestCommand:
		FinishHarvestCommand();
		break;
	case EHarvesterAIAction::MoveToUnloadBayApproach:
		HarvestAIAction_MoveToUnloadBayApproach();
		break;
	case EHarvesterAIAction::ReverseIntoUnloadBay:
		HarvestAIAction_ReverseIntoUnloadBay();
		break;
	case EHarvesterAIAction::CraneUnloading:
		break;
	case EHarvesterAIAction::WaitForUnloadBay:
		HarvestAIAction_WaitForUnloadBay();
		break;
	case EHarvesterAIAction::UnstuckTowardsResource:
	case EHarvesterAIAction::UnstuckTowardsDropOff:
		RTSFunctionLibrary::ReportError("Harvester attempted to execute UnstuckTorResource from AIAction"
			"\n This should only happen after a failed movement attempt and not in"
			"function : HarvestAIExecuteAction");
		break;
	case EHarvesterAIAction::NoHarvestingAction:
		break;
	}
}

EResourceValidation UHarvester::GetCanHarvestResource()
{
	if (TargetResource.IsValid())
	{
		if (!GetIsCargoFull(M_TargetResourceType))
		{
			if (TargetResource->StillContainsResources())
			{
				return EResourceValidation::IsValidForHarvest;
			}
			return EResourceValidation::ResourceEmpty;
		}
		return EResourceValidation::CargoFull;
	}
	return EResourceValidation::ResourceNotValid;
}

EHarvesterAIAction UHarvester::ResourceValidationIntoAction(EResourceValidation ResourceValidation)
{
	switch (ResourceValidation)
	{
	case EResourceValidation::IsValidForHarvest:
		return EHarvesterAIAction::MoveToResource;
	case EResourceValidation::ResourceEmpty:
		return EHarvesterAIAction::AsyncFindResource;
	case EResourceValidation::CargoFull:
		return EHarvesterAIAction::AsyncFindDropOff;
	case EResourceValidation::ResourceNotValid:
		{
			const ERTSResourceType MostFullType = GetResourceTypeOfMostFullCargo();
			if (MostFullType == ERTSResourceType::Resource_None)
			{
				return EHarvesterAIAction::AsyncFindResource;
			}
			M_TargetResourceType = MostFullType;
			return EHarvesterAIAction::MoveToDropOff;
		}
	}
	HarvestDebug("Something went wrong in ResourceValidationIntoAction"
	             "\n Switch does not return properly", FColor::Red);
	return EHarvesterAIAction::FinishHarvestCommand;
}

ERTSResourceType UHarvester::GetResourceTypeOfMostFullCargo()
{
	int32 MostFullAmount = 0;
	ERTSResourceType MostFullType = ERTSResourceType::Resource_None;
	for (const auto& CargoSlot : M_CargoSpace)
	{
		if (CargoSlot.Value.CurrentAmount > MostFullAmount)
		{
			MostFullAmount = CargoSlot.Value.CurrentAmount;
			MostFullType = CargoSlot.Value.ResourceType;
		}
	}
	return MostFullType;
}

void UHarvester::HarvestAIAction_MoveToTargetResource()
{
	const FVector HarvesterLocation = GetHarvesterLocation();
	if (not GetIsValidAIController() || not TargetResource.IsValid())
	{
		HarvestDebug("Failed to move to resource, cancelling harvesting command...", FColor::Red);
		HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
		return;
	}

	if (TargetResource->IsResourceFullyOccupiedByHarvesters())
	{
		OnUnableToMoveToResource(ECannotMoveToResource::ResourceFullyOccupied);
		return;
	}
	if (not TargetResource->GetHarvestLocationClosestTo(HarvesterLocation, this, M_HarvesterRadius,
	                                                    M_OccupiedHarvestingLocation))
	{
		OnUnableToMoveToResource(ECannotMoveToResource::CannotProjectLocation);
		return;
	}

	const EPathFollowingRequestResult::Type MoveResult = M_AIController->MoveToLocation(
		M_OccupiedHarvestingLocation.Location, M_ResourceAcceptanceRadius);
	if (MoveResult == EPathFollowingRequestResult::Type::RequestSuccessful)
	{
		if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
		{
			HarvestDebug("Successfully made request to move to resource", FColor::Green);
			PathFollowingComponent->OnRequestFinished.AddUObject(
				this, &UHarvester::OnMoveToTargetResourceFinished);
			TargetResource->RegisterOccupiedLocation(M_OccupiedHarvestingLocation, true, this);
			M_OccupiedResource = TargetResource;
			return;
		}
	}
	else if ((FVector::Distance(HarvesterLocation, M_OccupiedHarvestingLocation.Location) < M_ResourceAcceptanceRadius))
	{
		HarvestDebug("Move request to resource failed but Harvester is close enough!", FColor::Orange);
		TargetResource->RegisterOccupiedLocation(M_OccupiedHarvestingLocation, true, this);
		M_OccupiedResource = TargetResource;
		OnMoveToTargetResourceFinished(FAIRequestID(), FPathFollowingResult(EPathFollowingResult::Success));
		return;
	}
	HarvestDebug("Not close enough: Harvester failed to REQUEST move to RESOURCE!"
	             "\n Unstuck...", FColor::Orange);
	UnstuckHarvesterTowardsLocation(HarvesterLocation,
	                                M_OccupiedHarvestingLocation.Location,
	                                EHarvesterAIAction::MoveToResource);
}

void UHarvester::OnUnableToMoveToResource(const ECannotMoveToResource Reason)
{
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s cannot use field %s: %s"), *GetNameSafe(GetOwner()),
	       TargetResource.IsValid() ? *GetNameSafe(TargetResource->GetOwner()) : TEXT("None"),
	       *Global_GetCannotMoveToResourceAsString(Reason));
	if constexpr (DeveloperSettings::Debugging::GHarvestResources_Compile_DebugSymbols)
	{
		const FString ReasonString = Global_GetCannotMoveToResourceAsString(Reason);
		HarvestDebug("Harvester cannot move to resource: " + ReasonString, FColor::Orange);
		if (not M_NotReachableResources.Contains(TargetResource))
		{
			M_NotReachableResources.Add(TargetResource);
		}
	}
	HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindResource);
}

void UHarvester::OnMoveToTargetResourceFinished(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	if (M_HarvestStatus == NoHarvestingAction)
	{
		return;
	}
	if (GetIsValidAIController())
	{
		if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
		{
			PathFollowingComponent->OnRequestFinished.RemoveAll(this);
		}
	}
	if (!GetIsTargetResourceHarvestable())
	{
		UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s reached field %s but it is gone or empty"),
		       *GetNameSafe(GetOwner()), TargetResource.IsValid() ? *GetNameSafe(TargetResource->GetOwner()) : TEXT("None"));
		HarvestDebug("Resource not valid or empty, find new one!", FColor::Cyan);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindResource);
		return;
	}
	const bool bDidMoveRequestSucceed = Result.Code == EPathFollowingResult::Success;
	if (not bDidMoveRequestSucceed)
	{
		if (GetIsHarvesterCloseEnoughToGoal(M_OccupiedHarvestingLocation.Location))
		{
			HarvestDebug("Harvester failed to reach resource by request but is close enough!", FColor::Orange);
		}
		else
		{
			// Try a real unstuck first (to a projected midpoint), not immediate teleport.
			const FVector GoalLocation = M_OccupiedHarvestingLocation.Location;
			ResetHarvesterLocation(); // free the spot before trying recovery
			HarvestDebug("Move to resource failed; attempt UNSTUCK (no instant teleport)", FColor::Orange);
			UnstuckHarvesterTowardsLocation(GetHarvesterLocation(),
			                                GoalLocation,
			                                EHarvesterAIAction::MoveToResource);
			return;
		}
	}

	if (not GetIsHarvesterCloseEnoughToGoal(M_OccupiedHarvestingLocation.Location))
	{
		const FVector GoalLocation = M_OccupiedHarvestingLocation.Location;
		ResetHarvesterLocation(); // free the spot before trying recovery
		HarvestDebug("Move to resource reported success but harvester is not close enough; re-attempt movement", FColor::Orange);
		UnstuckHarvesterTowardsLocation(GetHarvesterLocation(),
		                                GoalLocation,
		                                EHarvesterAIAction::MoveToResource);
		return;
	}

	HarvestAIExecuteAction(EHarvesterAIAction::PlayHarvestAnimation);
}

void UHarvester::HarvestAIAction_PlayHarvesterAnimation()
{
	if (not GetIsValidOwnerHarvesterInterface())
	{
		HarvestDebug("Harvester interface not valid, cannot play harvesting animation", FColor::Red);
		HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
		return;
	}
	if (TargetResource.IsValid())
	{
		RotateTowardsTargetLocation(TargetResource->GetResourceLocationNotThreadSafe());
	}
	SetOwnerKeepsMontagesTicking(true);
	M_IOwnerHarvesterInterface->Execute_PlayHarvesterAnimation(GetOwner());
	OnHarvestAnimation.Broadcast(true);
	StartHarvestAnimationWatchdog();
}

void UHarvester::SetOwnerKeepsMontagesTicking(const bool bKeepTicking) const
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	// Not every harvester owner is optimised; without an optimizer its meshes always tick.
	if (URTSOptimizer* Optimizer = Owner->FindComponentByClass<URTSOptimizer>())
	{
		Optimizer->SetKeepMontagesTicking(bKeepTicking);
	}
}

void UHarvester::StartHarvestAnimationWatchdog()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	using namespace HarvesterWatchdogPrivate;
	const float Seconds = NominalHarvestMontageSeconds / FMath::Max(HarvestingAnimationPlayRate, 0.05f)
		+ WatchdogSlackSeconds;
	World->GetTimerManager().SetTimer(M_HarvestAnimationWatchdog, this, &UHarvester::OnHarvestAnimationWatchdog,
	                                  Seconds, false);
}

void UHarvester::StopHarvestAnimationWatchdog()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_HarvestAnimationWatchdog);
	}
}

void UHarvester::OnHarvestAnimationWatchdog()
{
	if (M_HarvestStatus != EHarvesterAIAction::PlayHarvestAnimation)
	{
		return;
	}
	++M_HarvestWatchdogFinishCount;
	if (not bM_HasLoggedHarvestWatchdog)
	{
		bM_HasLoggedHarvestWatchdog = true;
		// Safety net only: the optimizer keeps the montage ticking off-screen, and the Blueprint wires OnCompleted only,
		// so an interrupted or failed montage ends up here.
		UE_LOG(LogRTSHarvester, Warning, TEXT("RTS_HARVESTER harvest animation of %s never reported its end; the "
			       "watchdog finishes it (montage interrupted or failed to play?). hidden=%d"),
		       *GetNameSafe(GetOwner()), IsValid(GetOwner()) && GetOwner()->IsHidden() ? 1 : 0);
	}
	OnHarvestAnimationFinished();
}

void UHarvester::HarvestAIAction_AsyncGetResource()
{
	if (IsValid(M_GameResourceManager))
	{
		TWeakObjectPtr<UHarvester> WeakThis(this);
		M_GameResourceManager->AsyncRequestClosestResource(
			GetHarvesterLocation(),
			32,
			M_TargetResourceType,
			[WeakThis](const TArray<TWeakObjectPtr<UResourceComponent>>& Resources)
			{
				if (not WeakThis.IsValid())
				{
					return;
				}
				if (UHarvester* This = WeakThis.Get())
				{
					This->AsyncOnReceiveResource(Resources);
				}
			}
		);
		HarvestDebug("Started async request to find closest resource!", FColor::Green);
	}
	else
	{
		HarvestDebug(
			"HarvestAIAction_AsyncStartRequestGetResource:: No valid game resource manager; terminate harvest command",
			FColor::Red);
		HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
	}
}

void UHarvester::AsyncOnReceiveResource(TArray<TWeakObjectPtr<UResourceComponent>> Resources)
{
	if (M_HarvestStatus != EHarvesterAIAction::AsyncFindResource)
	{
		return;
	}
	for (auto EachFoundResource : Resources)
	{
		if (!EachFoundResource.IsValid())
		{
			continue;
		}
		if (M_NotReachableResources.Contains(EachFoundResource) || M_ResourceBlacklist.Contains(EachFoundResource)
			|| (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->CanHarvest(GetOwner(), EachFoundResource->GetOwner())))
		{
			continue;
		}
		if (EachFoundResource->GetResourceType() == M_TargetResourceType && EachFoundResource->StillContainsResources()
			&& !EachFoundResource->IsResourceFullyOccupiedByHarvesters())
		{
			SetTargetResource(EachFoundResource);
			HarvestDebug("Found valid resource to harvest!", FColor::Green);
			HarvestAIExecuteAction(EHarvesterAIAction::MoveToResource);
			return;
		}
	}
	if (M_CargoSpace.Contains(M_TargetResourceType) && M_CargoSpace[M_TargetResourceType].CurrentAmount > 0)
	{
		HarvestDebug("Harvester could not find valid resource but has resources in cargo; find drop off",
		             FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	HarvestDebug("NO Resource found and nothing to drop off; cancelling harvesting command", FColor::Red);
	HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
}

void UHarvester::HarvestAIAction_AsyncGetDropOff()
{
	// A new search: the queue spot and the failed docking tries belonged to the previous target.
	LeaveUnloadQueue();
	M_UnloadQueue.RouteFailures = 0;
	if (TryUsePlayerChosenDropOff())
	{
		return;
	}
	if (not IsValid(M_GameResourceManager))
	{
		HarvestDebug(
			"HarvestAIAction_AsyncStartRequestGetDropOff:: No valid game resource manager; terminate harvest command",
			FColor::Red);
		HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
		return;
	}

	TWeakObjectPtr<UHarvester> WeakThis(this);
	// Only drop-offs of the harvester's own player: an AI harvester delivers to its own refinery.
	M_GameResourceManager->AsyncRequestClosestDropOffs(
		GetHarvesterLocation(),
		8,
		GetOwningPlayer(),
		GetDropOffAmount(),
		M_TargetResourceType,
		[WeakThis](const TArray<TWeakObjectPtr<UResourceDropOff>>& DropOffs)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			if (UHarvester* This = WeakThis.Get())
			{
				This->AsyncOnReceivedDropOffs(DropOffs);
			}
		}
	);
	HarvestDebug("Started async request to find closest drop-off!", FColor::Green);
}

void UHarvester::AsyncOnReceivedDropOffs(const TArray<TWeakObjectPtr<UResourceDropOff>>& DropOffs)
{
	if (M_HarvestStatus != EHarvesterAIAction::AsyncFindDropOff)
	{
		return;
	}
	const bool bPlayerOrdered = bM_PlayerOrderedReturnCargo;
	bM_PlayerOrderedReturnCargo = false;
	// Not simply the nearest: a station whose bays are all taken (and harvesters queued) loses to one a bit further
	// away with a free bay.
	UResourceDropOff* QuickestDropOff = nullptr;
	float QuickestSeconds = TNumericLimits<float>::Max();
	for (const TWeakObjectPtr<UResourceDropOff>& EachDropOff : DropOffs)
	{
		UResourceDropOff* DropOff = EachDropOff.Get();
		if (not IsValid(DropOff) || not GetIsUsableDropOffForCargo(*DropOff))
		{
			continue;
		}
		const float Seconds = GetEstimatedSecondsUntilUnloadAt(*DropOff);
		if (Seconds < QuickestSeconds)
		{
			QuickestSeconds = Seconds;
			QuickestDropOff = DropOff;
		}
	}
	if (IsValid(QuickestDropOff))
	{
		M_TargetDropOff = QuickestDropOff;
		HarvestAIExecuteAction(EHarvesterAIAction::MoveToDropOff);
		return;
	}

	if (TryClearIgnoredDropOffsForImmediateRetry())
	{
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}

	if (TryDumpCargoForPendingResourceSwitch())
	{
		return;
	}

	if (GetHasFullDropOffForCargo(M_TargetResourceType))
	{
		// A drop-off takes this cargo but its storage is full: the harvester keeps the cargo and tries again when
		// idle, so it is waiting, not stuck.
		ShowWaitingForDropOffText(true, bPlayerOrdered);
	}
	else
	{
		OnNoDropOffsFound_DisplayMessage();
	}
	HarvestDebug("No valid drop-off available; terminate harvest command", FColor::Red);
	HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
}

void UHarvester::HarvestAIAction_MoveToDropOff()
{
	if (not GetIsValidAIController())
	{
		HarvestDebug("Failed to move to drop off, cancelling harvesting command...", FColor::Red);
		HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
		return;
	}
	if (not M_TargetDropOff.IsValid())
	{
		return;
	}
	if (not M_TargetDropOff->GetAcceptsHarvesterCargo(M_TargetResourceType))
	{
		HarvestDebug("Drop-off refuses this cargo (no bin for it); find another one.", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	M_LastDropOffLocation = M_TargetDropOff->GetDropOffLocationNotThreadSafe();
	// A crane drop-off: a reserved bay or the queue for one, never the instant drop-off below.
	if (TryStartUnloadStationRoute())
	{
		return;
	}

	const FVector TargetLocation = M_TargetDropOff->GetDropOffLocationNotThreadSafe();
	if (TryRequestMoveToDropOffLocation(TargetLocation, EDropOffMoveDestination::DropOffPoint))
	{
		return;
	}

	HarvestDebug("Harvester failed to request movement to the normal drop-off point; try its backup location.",
	             FColor::Orange);
	HandleDropOffNavigationFailure();
}

bool UHarvester::TryRequestMoveToDropOffLocation(
	const FVector& TargetLocation,
	const EDropOffMoveDestination MoveDestination)
{
	M_CurrentDropOffMoveGoal = TargetLocation;
	M_DropOffMoveDestination = MoveDestination;
	const EPathFollowingRequestResult::Type MoveResult = M_AIController->MoveToLocation(
		TargetLocation,
		M_ResourceAcceptanceRadius);
	if (MoveResult == EPathFollowingRequestResult::RequestSuccessful)
	{
		if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
		{
			PathFollowingComponent->OnRequestFinished.AddUObject(this, &UHarvester::OnMoveToDropOffFinished);
		}
		return true;
	}

	if (not GetIsHarvesterCloseEnoughToCurrentDropOffGoal())
	{
		return false;
	}

	HarvestDebug("Drop-off move request was not started because the harvester is already close enough.",
	             FColor::Orange);
	OnMoveToDropOffFinished(FAIRequestID(), FPathFollowingResult(EPathFollowingResult::Success));
	return true;
}

void UHarvester::HandleDropOffNavigationFailure()
{
	const FVector HarvesterLocation = GetHarvesterLocation();
	if (M_DropOffMoveDestination == EDropOffMoveDestination::DropOffPoint && M_TargetDropOff.IsValid())
	{
		FVector BackupDropOffLocation;
		if (not M_TargetDropOff->GetProjectedBackupDropOffLocation(HarvesterLocation, BackupDropOffLocation))
		{
			HarvestDebug("Could not project the drop-off backup location; only now use unstuck recovery.",
			             FColor::Orange);
		}
		else
		{
			HarvestDebug("Using projected backup location for the failed drop-off path.", FColor::Orange);
			if (TryRequestMoveToDropOffLocation(
				BackupDropOffLocation,
				EDropOffMoveDestination::BackupLocation))
			{
				return;
			}
			HarvestDebug("Move request to the projected drop-off backup failed; only now use unstuck recovery.",
			             FColor::Orange);
		}
	}
	else
	{
		HarvestDebug("Navigation to the projected drop-off backup failed; only now use unstuck recovery.",
		             FColor::Orange);
	}

	UnstuckHarvesterTowardsLocation(
		HarvesterLocation,
		M_CurrentDropOffMoveGoal,
		EHarvesterAIAction::MoveToDropOff);
}

void UHarvester::RetryDropOffNavigationAfterRecovery()
{
	if (not GetHasTargetDropOffCapacity())
	{
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}

	if (M_DropOffMoveDestination != EDropOffMoveDestination::BackupLocation)
	{
		HarvestAIExecuteAction(EHarvesterAIAction::MoveToDropOff);
		return;
	}

	M_HarvestStatus = EHarvesterAIAction::MoveToDropOff;
	HarvestDebug("Recovery finished; retry the retained projected drop-off backup location.", FColor::Orange);
	const FVector RetainedBackupLocation = M_CurrentDropOffMoveGoal;
	if (TryRequestMoveToDropOffLocation(
		RetainedBackupLocation,
		EDropOffMoveDestination::BackupLocation))
	{
		return;
	}

	HandleDropOffNavigationFailure();
}

void UHarvester::OnMoveToDropOffFinished(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	if (M_HarvestStatus == NoHarvestingAction)
	{
		return;
	}
	if (GetIsValidAIController())
	{
		if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
		{
			PathFollowingComponent->OnRequestFinished.RemoveAll(this);
		}
	}

	if (not GetHasTargetDropOffCapacity())
	{
		HarvestDebug("Drop off not valid or FULL, find new one!", FColor::Cyan);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}

	// A crane's overflow point is open ground: the path follower stops up to the agent radius short of it, outside
	// the 3D acceptance check, so its success counts as arrived there.
	if (Result.Code == EPathFollowingResult::Success
		&& (GetIsHarvesterCloseEnoughToCurrentDropOffGoal() || GetIsTargetDropOffUsingOverflowPoint()))
	{
		HarvestDebug("at drop off location; Drop off resources", FColor::Green);
		HarvestAIExecuteAction(EHarvesterAIAction::DropOff);
		return;
	}

	if (GetIsHarvesterCloseEnoughToCurrentDropOffGoal())
	{
		HarvestDebug("Harvester failed to reach drop of by request but is close enough!", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::DropOff);
		return;
	}
	HarvestDebug("Move to drop-off ended before reaching its goal; try drop-off fallback navigation.",
	             FColor::Orange);
	HandleDropOffNavigationFailure();
}

bool UHarvester::GetIsHarvesterCloseEnoughToGoal(const FVector& GoalLocation) const
{
	const FVector HarvesterLocation = GetHarvesterLocation();
	return FVector::Distance(HarvesterLocation, GoalLocation) < M_ResourceAcceptanceRadius;
}

bool UHarvester::GetIsHarvesterCloseEnoughToCurrentDropOffGoal() const
{
	const FVector DropOffReferenceLocation = GetCurrentDropOffReferenceLocation();
	if (M_DropOffMoveDestination != EDropOffMoveDestination::BackupLocation)
	{
		return GetIsHarvesterCloseEnoughToGoal(DropOffReferenceLocation);
	}

	using DeveloperSettings::GamePlay::Navigation::HarvesterBackupDropOffAcceptanceMargin;
	const float BackupAcceptanceRadius = M_ResourceAcceptanceRadius
		+ HarvesterBackupDropOffAcceptanceMargin;
	return FVector::DistSquared2D(GetHarvesterLocation(), DropOffReferenceLocation)
		<= FMath::Square(BackupAcceptanceRadius);
}

bool UHarvester::GetIsTargetDropOffUsingOverflowPoint() const
{
	if (not M_TargetDropOff.IsValid())
	{
		return false;
	}
	const AResourceUnloadStation* Station = M_TargetDropOff->GetUnloadStation();
	FVector OverflowLocation;
	return IsValid(Station) && Station->GetOverflowDropOffLocation(OverflowLocation);
}

FVector UHarvester::GetCurrentDropOffReferenceLocation() const
{
	if (M_DropOffMoveDestination == EDropOffMoveDestination::BackupLocation)
	{
		return M_CurrentDropOffMoveGoal;
	}

	if (M_TargetDropOff.IsValid())
	{
		return M_TargetDropOff->GetDropOffLocationNotThreadSafe();
	}

	return M_CurrentDropOffMoveGoal;
}

void UHarvester::HarvestAIAction_HarvestTargetResource()
{
	if (not TargetResource.IsValid())
	{
		HarvestDebug("On harvesting resource: no valid resource, find new one...", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindResource);
		return;
	}

	const int32 AmountHarvested = TargetResource->HarvestResource(SpaceLeftForTargetResource(),
	                                                               HarvesterYield::HarvestYieldMultiplier);
	if (AmountHarvested > 0)
	{
		OnHarvestedAddReturnCargoAbility();
	}
	if (AddHarvestedResourcesToCargo(AmountHarvested, M_TargetResourceType))
	{
		HarvestDebug("Cargo is full! Find drop off", FColor::Green);
		ResetHarvesterLocation();
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	HarvestDebug("Cargo not full!", FColor::Green);
	OnCargoNotFullAfterHarvesting();
}

void UHarvester::HarvestAIAction_DropOffResources()
{
	if (not M_TargetDropOff.IsValid())
	{
		HarvestDebug("Drop off not valid at dropoff action!, find new one...", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	if (not M_TargetDropOff->GetAcceptsHarvesterCargo(M_TargetResourceType))
	{
		HarvestDebug("Drop-off refuses this cargo (no bin for it); find another one.", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	if (IsValid(GetTargetDropOffCraneStation()))
	{
		// Safety net: cargo a crane unloads only arrives through a bay (route or queue), never in one step here.
		HarvestDebug("Crane drop-off reached the instant drop-off; take the bay route instead.", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::MoveToDropOff);
		return;
	}
	++M_InstantDropOffCount;
	RotateTowardsTargetLocation(M_TargetDropOff->GetDropOffLocationNotThreadSafe());
	const int32 AmountLeft = M_TargetDropOff->DropOffResources(M_TargetResourceType, GetDropOffAmount());
	if (M_CargoSpace.Contains(M_TargetResourceType))
	{
		M_CargoSpace[M_TargetResourceType].CurrentAmount = AmountLeft;
		if (GetIsValidOwnerHarvesterInterface())
		{
			M_IOwnerHarvesterInterface->OnResourceStorageChanged(GetPercentageCapacityFilled(M_TargetResourceType),
			                                                     M_TargetResourceType);
		}
	}
	HarvestDebug("Amount left after drop off: " + FString::FromInt(AmountLeft), FColor::Green);
	if (AmountLeft)
	{
		HarvestDebug("Positive amount left after drop off, find new drop off location...", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
	}
	else
	{
		OnDroppedOffAllTargetResources();
	}
}

bool UHarvester::TryDumpCargoForPendingResourceSwitch(const AResourceUnloadStation* QueueStation)
{
	if (M_TargetResourceTypeAfterDropOff == ERTSResourceType::Resource_None
		|| M_TargetResourceTypeAfterDropOff == M_TargetResourceType
		|| not M_CargoSpace.Contains(M_TargetResourceTypeAfterDropOff))
	{
		return false;
	}

	FHarvesterCargoSlot* CargoSlot = M_CargoSpace.Find(M_TargetResourceType);
	if (CargoSlot == nullptr || CargoSlot->CurrentAmount <= 0)
	{
		return false;
	}

	// No drop-off can take the old cargo (storage full): leave it on the ground so the player's new order runs now and
	// nothing is lost; any harvester can mine the pack later. Without a pack the cargo is discarded as before.
	const int32 DumpedAmount = CargoSlot->CurrentAmount;
	const ERTSResourceType DumpedType = M_TargetResourceType;
	const ACPPResourceMaster* Pack = SpawnCargoPack(DumpedType, DumpedAmount, QueueStation);
	if (IsValid(Pack))
	{
		ShowCargoDumpedText(Pack->GetActorLocation(), DumpedType, DumpedAmount);
	}
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s dumped %d %s for a resource switch: pack %s"),
	       *GetNameSafe(GetOwner()), DumpedAmount, *Global_GetResourceTypeAsString(DumpedType),
	       IsValid(Pack) ? *Pack->GetName() : TEXT("none (cargo lost)"));
	CargoSlot->CurrentAmount = 0;
	M_TargetDropOff.Reset();
	if (GetIsValidOwnerHarvesterInterface())
	{
		M_IOwnerHarvesterInterface->OnResourceStorageChanged(0, DumpedType);
	}
	OnDroppedOffAllTargetResources();
	return true;
}

ACPPResourceMaster* UHarvester::SpawnCargoPack(const ERTSResourceType ResourceType, const int32 Amount,
                                               const AResourceUnloadStation* QueueStation)
{
	const FHarvesterCargoPackSettings* PackSettings = CargoPackSettings.Find(ResourceType);
	UClass* PackClass = PackSettings ? PackSettings->PackClass.LoadSynchronous() : nullptr;
	UWorld* World = GetWorld();
	if (not IsValid(PackClass) || not World)
	{
		RTSFunctionLibrary::ReportError("Harvester has no cargo pack class for its dumped cargo; the cargo is lost."
			"\n Resource type: " + Global_GetResourceTypeAsString(ResourceType) + "\n Harvester: " + GetName());
		return nullptr;
	}
	const FTransform PackTransform(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), GetCargoPackLocation(QueueStation));
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACPPResourceMaster* Pack = World->SpawnActor<ACPPResourceMaster>(PackClass, PackTransform, SpawnParameters);
	UResourceComponent* PackResource = IsValid(Pack) ? Pack->GetResourceComponent() : nullptr;
	if (not IsValid(PackResource))
	{
		RTSFunctionLibrary::ReportError("Harvester could not spawn its cargo pack; the cargo is lost."
			"\n Harvester: " + GetName());
		return nullptr;
	}
	// Scaled after spawning: the resource Blueprints set their own actor scale in the construction script.
	FinishPackMeshCompilation(*Pack);
	Pack->SetActorScale3D(Pack->GetActorScale3D() * PackSettings->PackScale);
	// BeginPlay ran inside SpawnActor and multiplied the Blueprint's own amount: the pack holds exactly the cargo.
	PackResource->SetExactAmount(Amount);
	M_LastCargoPack = Pack;
	return Pack;
}

ACPPResourceMaster* UHarvester::SpawnPack(
	UWorld& World, const ERTSResourceType ResourceType, const int32 Amount, const FVector& Location)
{
	const FHarvesterCargoPackSettings* PackSettings = GetDefault<UHarvester>()->CargoPackSettings.Find(ResourceType);
	UClass* PackClass = PackSettings ? PackSettings->PackClass.LoadSynchronous() : nullptr;
	if (not IsValid(PackClass) || Amount <= 0)
	{
		RTSFunctionLibrary::ReportError("No cargo pack for " + Global_GetResourceTypeAsString(ResourceType)
			+ "; the cargo is lost.");
		return nullptr;
	}
	constexpr double TraceReach = 500.0;
	const FVector Up(0.0, 0.0, TraceReach);
	FHitResult Ground;
	const bool bHasGround = World.LineTraceSingleByObjectType(
		Ground, Location + Up, Location - Up, FCollisionObjectQueryParams(ECC_WorldStatic));
	const FTransform Place(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), bHasGround ? Ground.Location : Location);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACPPResourceMaster* Pack = World.SpawnActor<ACPPResourceMaster>(PackClass, Place, SpawnParameters);
	if (not IsValid(Pack) || not IsValid(Pack->GetResourceComponent()))
	{
		RTSFunctionLibrary::ReportError("Could not spawn a cargo pack; the cargo is lost.");
		return nullptr;
	}
	FinishPackMeshCompilation(*Pack);
	Pack->SetActorScale3D(Pack->GetActorScale3D() * PackSettings->PackScale);
	Pack->GetResourceComponent()->SetExactAmount(Amount);
	return Pack;
}

void UHarvester::FinishPackMeshCompilation(const AActor& Pack)
{
#if WITH_EDITOR
	// Editor only: a mesh still compiling would finish inside the nav octree update the rescale starts, and that
	// re-entrant update asserts (MTAccessDetector). Cooked games compile nothing at runtime.
	TArray<UStaticMesh*> PackMeshes;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Pack);
	for (const UStaticMeshComponent* EachMeshComponent : MeshComponents)
	{
		UStaticMesh* Mesh = IsValid(EachMeshComponent) ? EachMeshComponent->GetStaticMesh() : nullptr;
		if (IsValid(Mesh))
		{
			PackMeshes.AddUnique(Mesh);
		}
	}
	FStaticMeshCompilingManager::Get().FinishCompilation(PackMeshes);
#endif
}

void UHarvester::GetQueueDumpPackCandidates(const AResourceUnloadStation& Station, const FVector& HarvesterLocation,
                                            TArray<FVector>& OutDirections, TArray<FVector>& OutKeepClear) const
{
	using namespace HarvesterCargoPackPrivate;
	const FVector StationLocation = Station.GetActorLocation();
	// The waiting line runs from the station through slot 0 and on; the harvester's own drop-off point can be slot 0
	// itself (single-bay overflow point), so it cannot give the direction.
	FVector Along = (Station.GetWaitingLocation(0) - StationLocation).GetSafeNormal2D();
	if (Along.IsNearlyZero())
	{
		Along = (HarvesterLocation - StationLocation).GetSafeNormal2D();
	}
	const FVector Across(-Along.Y, Along.X, 0.f);
	// Straight across first, then across and back from the station; each pair starts with the side farther from it.
	OutDirections.Reset();
	const auto AddPair = [&](const FVector& A, const FVector& B)
	{
		const float DistanceA = FVector::Dist2D(HarvesterLocation + A * PackDistanceFromHarvester, StationLocation);
		const float DistanceB = FVector::Dist2D(HarvesterLocation + B * PackDistanceFromHarvester, StationLocation);
		OutDirections.Add(DistanceA >= DistanceB ? A : B);
		OutDirections.Add(DistanceA >= DistanceB ? B : A);
	};
	AddPair(Across, -Across);
	AddPair((Across + Along).GetSafeNormal2D(), (Along - Across).GetSafeNormal2D());
	OutKeepClear.Reset();
	for (int32 Slot = 0; Slot < QueuePackKeepClearSlots; ++Slot)
	{
		OutKeepClear.Add(Station.GetWaitingLocation(Slot));
	}
	for (int32 BayIndex = 0; BayIndex < Station.GetBayCount(); ++BayIndex)
	{
		OutKeepClear.Add(Station.GetApproachLocation(BayIndex, *this));
	}
}

FVector UHarvester::GetCargoPackLocation(const AResourceUnloadStation* QueueStation) const
{
	using namespace HarvesterCargoPackPrivate;
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return GetHarvesterLocation();
	}
	const FVector HarvesterLocation = Owner->GetActorLocation();
	const FVector Forward = Owner->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = Owner->GetActorRightVector().GetSafeNormal2D();
	TArray<FVector> Candidates = {Right, -Right, Forward, -Forward};
	// Spots the pack must stay clear of: a queue's waiting slots and its bays' approaches.
	TArray<FVector> KeepClear;
	if (IsValid(QueueStation))
	{
		GetQueueDumpPackCandidates(*QueueStation, HarvesterLocation, Candidates, KeepClear);
	}
	else if (not M_LastDropOffLocation.IsNearlyZero())
	{
		// Away from the drop-off first, so the pack does not end up in an unload bay or on the approach.
		const FVector AwayFromDropOff = (HarvesterLocation - M_LastDropOffLocation).GetSafeNormal2D();
		Candidates.Sort([&AwayFromDropOff](const FVector& A, const FVector& B)
		{
			return (A | AwayFromDropOff) > (B | AwayFromDropOff);
		});
	}
	const auto GetIsClear = [&KeepClear](const FVector& Spot)
	{
		return not KeepClear.ContainsByPredicate([&Spot](const FVector& Keep)
		{
			return FVector::Dist2D(Spot, Keep) < QueuePackClearanceCm;
		});
	};
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FVector PackLocation = HarvesterLocation + Candidates[0] * PackDistanceFromHarvester;
	bool bFoundOnNavMesh = false;
	for (const FVector& Direction : Candidates)
	{
		FNavLocation Projected;
		const FVector Candidate = HarvesterLocation + Direction * PackDistanceFromHarvester;
		if (not NavigationSystem || not NavigationSystem->ProjectPointToNavigation(Candidate, Projected,
		                                                                           PackNavProjectionExtent))
		{
			continue;
		}
		if (GetIsClear(Projected.Location))
		{
			PackLocation = Projected.Location;
			bFoundOnNavMesh = true;
			break;
		}
		// Blocking a slot or approach beats no spot at all; keep the first one in case nothing is clear.
		if (not bFoundOnNavMesh)
		{
			PackLocation = Projected.Location;
			bFoundOnNavMesh = true;
		}
	}
	// Seat the pack on the ground under the navmesh point (the navmesh floats a little above it).
	FHitResult GroundHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HarvesterCargoPackGround), false, Owner);
	const FVector TraceStart = PackLocation + FVector(0.f, 0.f, PackGroundTraceUp);
	const FVector TraceEnd = PackLocation - FVector(0.f, 0.f, PackGroundTraceDown);
	if (GetWorld()->LineTraceSingleByObjectType(GroundHit, TraceStart, TraceEnd,
	                                            FCollisionObjectQueryParams(ECC_WorldStatic), QueryParams))
	{
		PackLocation = GroundHit.Location;
	}
	return PackLocation;
}

namespace HarvesterText
{
	void ShowDump(UAnimatedTextWidgetPoolManager& Pool, const FVector& PackLocation,
	              const ERTSResourceType ResourceType, const int32 Amount)
	{
		using namespace HarvesterCargoPackPrivate;
		const ERTSRichText Style = ResourceType == ERTSResourceType::Resource_Radixite
			                           ? ERTSRichText::Text_Radixite
			                           : ResourceType == ERTSResourceType::Resource_Metal
			                           ? ERTSRichText::Text_Metal
			                           : ERTSRichText::Text_Popup;
		const FString Text = FRTSRichTextConverter::MakeRTSRich(
			FString::Printf(TEXT("Cargo dumped: %d %s"), Amount, *Global_GetResourceTypeDisplayString(ResourceType)),
			Style);
		FRTSVerticalAnimTextSettings Settings;
		Settings.DeltaZ = DumpTextRiseDeltaZ;
		Settings.VisibleDuration = DumpTextVisibleSeconds;
		Settings.FadeOutDuration = DumpTextFadeOutSeconds;
		Pool.ShowAnimatedText(Text, PackLocation + FVector(0.f, 0.f, DumpTextHeight), false,
		                      DumpTextWrapAt, ETextJustify::Type::Center, Settings);
	}

	void Show(UAnimatedTextWidgetPoolManager& Pool, const FRTSNetCue& Cue)
	{
		const EMessage Message = EMessage(Cue.Param);
		const TCHAR* const WarningText = Warning(Message);
		if (not WarningText)
		{
			if (Cue.Amount > 0 && Cue.Param <= DumpId(ERTSResourceType::Blueprint_Construction))
			{
				ShowDump(Pool, Cue.Point.GetValue(), ERTSResourceType(Cue.Param - uint8(EMessage::Dumped)), Cue.Amount);
			}
			return;
		}

		constexpr float WrapWidth = 400.f;
		FRTSVerticalAnimTextSettings Settings;
		constexpr float WarningRiseCm = 75.f;
		constexpr float WarningVisibleSeconds = 1.5f;
		constexpr float WarningFadeSeconds = 1.f;
		Settings.DeltaZ = WarningRiseCm;
		Settings.VisibleDuration = WarningVisibleSeconds;
		Settings.FadeOutDuration = WarningFadeSeconds;
		const ERTSRichText Style = Message == EMessage::NoDropOff ? ERTSRichText::Text_Bad14 : ERTSRichText::Text_GBeh;
		Pool.ShowAnimatedText(FRTSRichTextConverter::MakeRTSRich(WarningText, Style), Cue.Point.GetValue(),
		                      false, WrapWidth, ETextJustify::Type::Center, Settings);
	}

	void Present(const UHarvester& Harvester, UAnimatedTextWidgetPoolManager& Pool,
	             const FVector& Location, const uint8 Message, const int32 Amount = 0)
	{
		FRTSNetCue Cue;
		Cue.Kind = ERTSNetCue::HarvesterText;
		Cue.Param = Message;
		Cue.Amount = Amount;
		Cue.Point = Location;
		if (const AActor* const Owner = Harvester.GetOwner())
		{
			FRTSNetCues::Note(*Owner, Cue, ERTSNetCueAudience::Seers);
		}
		Show(Pool, Cue);
	}

	void Play(const FRTSNetCuePlayArgs& Args)
	{
		if (Args.bEndStateOnly || not Args.Cue.Point.IsSet())
		{
			return;
		}
		auto* const Pool = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(&Args.World);
		if (not IsValid(Pool))
		{
			return;
		}
		Show(*Pool, Args.Cue);
	}

	const bool Registered = []
	{
		FRTSNetCues::Register(ERTSNetCue::HarvesterText, Play);
		return true;
	}();
}

bool UHarvester::GetIsValidAnimatedTextWidgetPoolManager() const
{
	if (M_AnimatedTextWidgetPoolManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_AnimatedTextWidgetPoolManager",
		"GetIsValidAnimatedTextWidgetPoolManager", this);
	return false;
}

void UHarvester::ShowCargoDumpedText(const FVector& PackLocation, const ERTSResourceType ResourceType,
                                     const int32 Amount) const
{
	if (not GetIsOwnedByHumanPlayer() ||
		not HarvesterCargoPackPrivate::CanShowFeedback(*this) || not GetIsValidAnimatedTextWidgetPoolManager())
	{
		return;
	}
	HarvesterText::Present(*this, *M_AnimatedTextWidgetPoolManager.Get(), PackLocation,
	                       HarvesterText::DumpId(ResourceType), Amount);
}

bool UHarvester::GetIsValidOwnerHarvesterInterface() const
{
	if (M_IOwnerHarvesterInterface.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_IOwnerHarvesterInterface",
		"GetIsValidOwnerHarvesterInterface",
		this);
	return false;
}

void UHarvester::OnDroppedOffAllTargetResources()
{
	M_UnloadQueue.RouteFailures = 0;
	M_UnloadQueue.Diverts = 0;
	// Economy deliveries return to closest-drop-off selection after this load.
	HarvesterFilePrivate::ClearSingleLoadDestination(M_PlayerChosenDropOff);
	OnCargoEmptyRemoveReturnCargoAbility();
	if (M_TargetResourceTypeAfterDropOff != ERTSResourceType::Resource_None)
	{
		M_TargetResourceType = M_TargetResourceTypeAfterDropOff;
		M_TargetResourceTypeAfterDropOff = ERTSResourceType::Resource_None;
		HarvestDebug("Switched ResourceType to Target Before Drop off Old Cargo", FColor::Blue);
	}
	const EResourceValidation Validation = GetCanHarvestResource();
	HarvestDebug("Resource validation after drop off: " + GetStringResourceValidation(Validation),
	             FColor::Green);
	const EHarvesterAIAction Action = ResourceValidationIntoAction(Validation);
	HarvestDebug("Action after drop off: " + GetStringHarvesterAIStatus(Action), FColor::Green);
	HarvestAIExecuteAction(Action);
}

void UHarvester::UnstuckHarvesterTowardsLocation(
	const FVector& HarvesterLocation,
	const FVector& GoalLocation,
	const EHarvesterAIAction ActionOnUnstuck)
{
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

	const FVector Midpoint = (HarvesterLocation + GoalLocation) / 2;

	FNavLocation ProjectedMidpoint;
	const FVector Extent(500.f, 500.f, 100.f);

	if (GetIsValidAIController() && NavSys && NavSys->ProjectPointToNavigation(Midpoint, ProjectedMidpoint, Extent))
	{
		const EPathFollowingRequestResult::Type MoveResult = M_AIController->MoveToLocation(
			/* FIX: actually move to the projected midpoint */ ProjectedMidpoint.Location, M_ResourceAcceptanceRadius);
		if (MoveResult == EPathFollowingRequestResult::Type::RequestSuccessful)
		{
			if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
			{
				M_HarvestStatus = ActionOnUnstuck == EHarvesterAIAction::MoveToResource
					                  ? EHarvesterAIAction::UnstuckTowardsResource
					                  : EHarvesterAIAction::UnstuckTowardsDropOff;
				HarvestDebug("Successfully made request to move to UNSTUCK midpoint", FColor::Orange);
				PathFollowingComponent->OnRequestFinished.AddUObject(
					this, &UHarvester::OnFinishedUnStuck);
				return;
			}
		}
	}
	// If we can't even issue the unstuck move, consider teleport (guarded).
	TeleportHarvesterTowardsLocation(HarvesterLocation, GoalLocation, ActionOnUnstuck);
}

void UHarvester::OnFinishedUnStuck(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	if (M_HarvestStatus == NoHarvestingAction)
	{
		return;
	}
	if (GetIsValidAIController())
	{
		if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
		{
			PathFollowingComponent->OnRequestFinished.RemoveAll(this);
		}
	}
	const EHarvesterAIAction ActionAfterUnstuck = M_HarvestStatus == EHarvesterAIAction::UnstuckTowardsResource
		                                              ? EHarvesterAIAction::MoveToResource
		                                              : EHarvesterAIAction::MoveToDropOff;
	if (Result.Flags == EPathFollowingResult::Success)
	{
		if (ActionAfterUnstuck == EHarvesterAIAction::MoveToDropOff)
		{
			RetryDropOffNavigationAfterRecovery();
			return;
		}

		HarvestAIExecuteAction(ActionAfterUnstuck);
		return;
	}
	HarvestDebug("OnFinishedUnStuck:: no successful move, attempt to teleport harvester (guarded)", FColor::Orange);
	if (M_HarvestStatus == EHarvesterAIAction::UnstuckTowardsResource)
	{
		if (TargetResource.IsValid() && TargetResource->GetHarvestLocationClosestTo(GetHarvesterLocation(),
			this, M_HarvesterRadius, M_OccupiedHarvestingLocation))
		{
			TeleportHarvesterTowardsLocation(GetHarvesterLocation(),
			                                 M_OccupiedHarvestingLocation.Location,
			                                 ActionAfterUnstuck);
			return;
		}
		OnUnableToMoveToResource(ECannotMoveToResource::CannotProjectLocation);
	}
	else
	{
		if (M_TargetDropOff.IsValid())
		{
			TeleportHarvesterTowardsLocation(GetHarvesterLocation(),
			                                 GetCurrentDropOffReferenceLocation(),
			                                 ActionAfterUnstuck);
			return;
		}
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
	}
}

/**
 * @brief Guarded teleport:
 *  - Only allow one teleport per current goal (resource or drop-off).
 *  - If a second teleport would be needed, blacklist the goal and branch to re-acquire a new one.
 */
void UHarvester::TeleportHarvesterTowardsLocation(
	const FVector& HarvesterLocation,
	const FVector& GoalLocation,
	const EHarvesterAIAction ActionOnTeleportSuccessful)
{
	// First, decide if teleport is allowed for this goal, or whether we must blacklist instead.
	if (!ConsumeTeleportAllowanceOrBlacklist(ActionOnTeleportSuccessful))
	{
		// Goal was blacklisted; re-acquire a new one.
		if (ActionOnTeleportSuccessful == EHarvesterAIAction::MoveToResource
			|| ActionOnTeleportSuccessful == EHarvesterAIAction::UnstuckTowardsResource)
		{
			ResetHarvesterLocation();
			HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindResource);
		}
		else
		{
			HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		}
		return;
	}

	// Compute a point 200 units towards the goal and try to project+teleport there.
	const FVector Direction = (GoalLocation - HarvesterLocation).GetSafeNormal();
	const FVector DirectionPoint = HarvesterLocation + Direction * 200.f;

	// Try to project DirectionPoint to nav and use that location if possible
	bool bProjectedOK = false;
	FVector ProjectedPoint = DirectionPoint;
	RTSFunctionLibrary::GetLocationProjected(this, DirectionPoint, true, bProjectedOK, 2);
	// NOTE: RTSFunctionLibrary::GetLocationProjected does not return the out location,
	// so we fall back to DirectionPoint even on success. Teleport is physics-safe anyway.

	if (TryTeleportHarvesterToLocation(ProjectedPoint))
	{
		HarvestDebug("Successfully teleported harvester closer to Goal (guarded)", FColor::Purple);
		if (ActionOnTeleportSuccessful == EHarvesterAIAction::MoveToDropOff)
		{
			RetryDropOffNavigationAfterRecovery();
			return;
		}

		HarvestAIExecuteAction(ActionOnTeleportSuccessful);
		return;
	}

	HarvestDebug("Failed to teleport harvester closer to position, cancelling harvesting command...", FColor::Red);
	HarvestAIExecuteAction(EHarvesterAIAction::FinishHarvestCommand);
}

bool UHarvester::TryTeleportHarvesterToLocation(const FVector& TeleportLocation)
{
	if (AActor* Owner = GetOwner())
	{
		return Owner->SetActorLocation(TeleportLocation, false, nullptr, ETeleportType::ResetPhysics);
	}
	return false;
}

bool UHarvester::GetIsValidAIController()
{
	if (IsValid(M_AIController))
	{
		return true;
	}
	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		M_AIController = Cast<AAIController>(OwnerPawn->GetController());
		if (IsValid(M_AIController))
		{
			return true;
		}
	}
	// A client holds no AI controllers: nothing is wrong, the host drives the harvester.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	RTSFunctionLibrary::ReportError("AI controller is not valid in Harvester!"
		"\n Harvester: " + GetName());
	return false;
}

// ---------------- NEW: Blacklist helpers ----------------

void UHarvester::ClearHarvestBlacklists()
{
	M_ResourceBlacklist.Empty();
	M_DropOffBlacklist.Empty();
	M_TeleportedOnce_Resource.Empty();
	M_TeleportedOnce_DropOff.Empty();
	HarvestDebug("Cleared harvester blacklists & teleport markers", FColor::Cyan);
}

bool UHarvester::TryClearIgnoredDropOffsForImmediateRetry()
{
	if (M_DropOffBlacklist.IsEmpty())
	{
		return false;
	}

	M_DropOffBlacklist.Empty();
	M_TeleportedOnce_DropOff.Empty();
	HarvestDebug("Cleared ignored drop-offs and retrying drop-off search immediately", FColor::Cyan);
	return true;
}

bool UHarvester::ConsumeTeleportAllowanceOrBlacklist(const EHarvesterAIAction ActionGroup)
{
	// Resource goal?
	if (ActionGroup == EHarvesterAIAction::MoveToResource || ActionGroup == EHarvesterAIAction::UnstuckTowardsResource)
	{
		if (!TargetResource.IsValid())
		{
			return false;
		}
		if (!M_TeleportedOnce_Resource.Contains(TargetResource))
		{
			M_TeleportedOnce_Resource.Add(TargetResource);
			return true; // first teleport allowed
		}
		// second teleport request -> blacklist
		if (!M_ResourceBlacklist.Contains(TargetResource))
		{
			M_ResourceBlacklist.Add(TargetResource);
			const FString RName = TargetResource.IsValid() && TargetResource->GetOwner()
				                     ? TargetResource->GetOwner()->GetName()
				                     : FString("UnknownResource");
			HarvestDebug("BLACKLIST RESOURCE (multiple teleports needed): " + RName, FColor::Red);
		}
		return false;
	}

	// DropOff goal?
	if (ActionGroup == EHarvesterAIAction::MoveToDropOff || ActionGroup == EHarvesterAIAction::UnstuckTowardsDropOff)
	{
		if (!M_TargetDropOff.IsValid())
		{
			return false;
		}
		if (!M_TeleportedOnce_DropOff.Contains(M_TargetDropOff))
		{
			M_TeleportedOnce_DropOff.Add(M_TargetDropOff);
			return true; // first teleport allowed
		}
		// second teleport request -> blacklist
		if (!M_DropOffBlacklist.Contains(M_TargetDropOff))
		{
			M_DropOffBlacklist.Add(M_TargetDropOff);
			const FString DName = M_TargetDropOff.IsValid() && M_TargetDropOff->GetOwner()
				                     ? M_TargetDropOff->GetOwner()->GetName()
				                     : FString("UnknownDropOff");
			HarvestDebug("BLACKLIST DROPOFF (multiple teleports needed): " + DName, FColor::Red);
		}
		return false;
	}

	// Default: disallow
	return false;
}

void UHarvester::OnNoDropOffsFound_DisplayMessage()
{
	// The message is feedback for the human about his own harvesters.
	if(not GetWorld() || not GetIsOwnedByHumanPlayer() ||
		not HarvesterCargoPackPrivate::CanShowFeedback(*this))
	{
		return;
	}
	const float TimeNow = GetWorld()->GetTimeSeconds();
	if (TimeNow - M_LastNoDropOffMessageTime <= DeveloperSettings::GamePlay::Navigation::MinTimeBetweenDropOffNotificationHarvester)
	{
		return;
	}
	M_LastNoDropOffMessageTime = TimeNow;
	if (not GetIsValidAnimatedTextWidgetPoolManager())
	{
		return;
	}
	HarvesterText::Present(*this, *M_AnimatedTextWidgetPoolManager.Get(), GetHarvesterLocation(),
	                       uint8(HarvesterText::EMessage::NoDropOff));
}

void UHarvester::ShowWaitingForDropOffText(const bool bStorageFull, const bool bForce)
{
	// Feedback for the human about his own harvesters.
	if (not GetWorld() || not GetIsOwnedByHumanPlayer() ||
		not HarvesterCargoPackPrivate::CanShowFeedback(*this) || not GetIsValidAnimatedTextWidgetPoolManager())
	{
		return;
	}
	const float TimeNow = GetWorld()->GetTimeSeconds();
	if (not bForce && TimeNow - M_LastWaitingForDropOffMessageTime
		<= DeveloperSettings::GamePlay::Navigation::MinTimeBetweenDropOffNotificationHarvester)
	{
		return;
	}
	M_LastWaitingForDropOffMessageTime = TimeNow;
	using HarvesterText::EMessage;
	const EMessage Message = bStorageFull ? EMessage::StorageFull : EMessage::Waiting;
	HarvesterText::Present(*this, *M_AnimatedTextWidgetPoolManager.Get(), GetHarvesterLocation(), uint8(Message));
}

bool UHarvester::GetHasFullDropOffForCargo(const ERTSResourceType ResourceType) const
{
	if (ResourceType == ERTSResourceType::Resource_None || not IsValid(M_GameResourceManager))
	{
		return false;
	}
	for (const TWeakObjectPtr<UResourceDropOff>& EachDropOff :
	     M_GameResourceManager->GetCopyOfResourceDropOffsOfPlayer(GetOwningPlayer()))
	{
		// Only drop-offs that store this cargo at all (refinery metal storage is 0: that is a refusal, not full).
		const UResourceDropOff* DropOff = EachDropOff.Get();
		if (not IsValid(DropOff) || not DropOff->GetIsDropOffActive() || not DropOff->GetAcceptsHarvesterCargo(ResourceType))
		{
			continue;
		}
		if (DropOff->GetIsStorageFullForResource(ResourceType))
		{
			return true;
		}
	}
	return false;
}

uint8 UHarvester::GetOwningPlayer() const
{
	const AActor* Owner = GetOwner();
	const URTSComponent* OwnerRTSComponent = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(OwnerRTSComponent))
	{
		RTSFunctionLibrary::ReportError("Harvester owner has no RTS component; treated as owned by player 1."
			"\n Harvester: " + GetName());
		return FRTSPlayers::HasMatchRoles() ? RTSPlayers::NeutralOwner : HarvesterAutonomousPrivate::HumanPlayer;
	}
	return OwnerRTSComponent->GetOwningPlayer();
}

bool UHarvester::GetIsOwnedByHumanPlayer() const
{
	const AActor* Owner = GetOwner();
	const URTSComponent* OwnerRTSComponent = IsValid(Owner) ? Owner->FindComponentByClass<URTSComponent>() : nullptr;
	// Quiet: without an RTS component the harvester behaves as before (the human's).
	return IsValid(OwnerRTSComponent) ? FRTSPlayers::IsHumanPlayer(OwnerRTSComponent->GetOwningPlayer())
		: not FRTSPlayers::HasMatchRoles();
}

void UHarvester::StartAutonomousHarvest(const ERTSResourceType ResourceType)
{
	using namespace HarvesterAutonomousPrivate;
	if (ResourceType == ERTSResourceType::Resource_None)
	{
		RTSFunctionLibrary::ReportError("StartAutonomousHarvest called without a resource type."
			"\n Harvester: " + GetName());
		return;
	}
	// Before SetupHarvester (Blueprint BeginPlay) the cargo slots are not known yet; the tick checks again.
	if (not M_CargoSpace.IsEmpty() && not M_CargoSpace.Contains(ResourceType))
	{
		RTSFunctionLibrary::ReportError("StartAutonomousHarvest: this harvester has no cargo slot for "
			+ Global_GetResourceTypeAsString(ResourceType) + "\n Harvester: " + GetName());
		return;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// A client's harvesters give themselves no harvest orders: the host's harvester works by itself.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	M_AutonomousResourceType = ResourceType;
	bM_AutonomousStartPending = true;
	World->GetTimerManager().SetTimer(M_AutonomousHarvestTimer, this, &UHarvester::TickAutonomousHarvest,
	                                  AutonomousHarvestRetrySeconds, true, AutonomousHarvestFirstAttemptSeconds);
}

void UHarvester::StopAutonomousHarvest()
{
	M_AutonomousResourceType = ERTSResourceType::Resource_None;
	bM_AutonomousStartPending = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AutonomousHarvestTimer);
	}
}

void UHarvester::TickAutonomousHarvest()
{
	if (not GetIsHarvestingAutonomously() || not GetIsValidCommandOwner())
	{
		return;
	}
	if (not M_CargoSpace.IsEmpty() && not M_CargoSpace.Contains(M_AutonomousResourceType))
	{
		RTSFunctionLibrary::ReportError("Autonomous harvest stopped: no cargo slot for "
			+ Global_GetResourceTypeAsString(M_AutonomousResourceType) + "\n Harvester: " + GetName());
		StopAutonomousHarvest();
		return;
	}
	if (not bM_AutonomousStartPending && not GetIsHarvesterIdle())
	{
		return;
	}
	if (GetResourceTypeOfMostFullCargo() != ERTSResourceType::Resource_None)
	{
		// Deliver what is on board first (also cargo of another type); the next idle tick looks for a field again.
		bM_AutonomousStartPending = false;
		TGuardValue<bool> OwnOrder(bM_IssuingOwnReturnCargo, true);
		M_CommandOwner->ReturnCargo(true);
		return;
	}
	AutonomousHarvest_AsyncFindResource();
}

void UHarvester::AutonomousHarvest_AsyncFindResource()
{
	if (not IsValid(M_GameResourceManager))
	{
		// Not set up yet (called before BeginPlay); the next tick tries again.
		return;
	}
	TWeakObjectPtr<UHarvester> WeakThis(this);
	M_GameResourceManager->AsyncRequestClosestResource(
		GetHarvesterLocation(),
		HarvesterAutonomousPrivate::AutonomousResourceCandidates,
		M_AutonomousResourceType,
		[WeakThis](const TArray<TWeakObjectPtr<UResourceComponent>>& Resources)
		{
			if (UHarvester* This = WeakThis.Get())
			{
				This->AsyncOnReceiveResourceForAutonomous(Resources);
			}
		}
	);
	HarvestDebug("AUTONOMOUS: started async request to find the closest field", FColor::Green);
}

void UHarvester::AsyncOnReceiveResourceForAutonomous(const TArray<TWeakObjectPtr<UResourceComponent>>& Resources)
{
	if (not GetIsHarvestingAutonomously() || not GetIsValidCommandOwner())
	{
		return;
	}
	if (not bM_AutonomousStartPending && not GetIsHarvesterIdle())
	{
		return;
	}
	for (const TWeakObjectPtr<UResourceComponent>& Resource : Resources)
	{
		if (not Resource.IsValid() || M_ResourceBlacklist.Contains(Resource))
		{
			continue;
		}
		if (Resource->GetResourceType() != M_AutonomousResourceType || not Resource->StillContainsResources()
			|| Resource->IsResourceFullyOccupiedByHarvesters()
			|| (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->CanHarvest(GetOwner(), Resource->GetOwner())))
		{
			continue;
		}
		// The normal harvest command: when this field runs dry the state machine moves on to the next nearest one.
		const ECommandQueueError Error = M_CommandOwner->HarvestResource(Resource->GetOwner(), true);
		if (Error != ECommandQueueError::NoError)
		{
			RTSFunctionLibrary::ReportError("Autonomous harvester could not be ordered to harvest (error "
				+ FString::FromInt(static_cast<int32>(Error)) + "); is IdHarvestResource on its command card?"
				"\n Harvester: " + GetName());
			return;
		}
		bM_AutonomousStartPending = false;
		return;
	}
	HarvestDebug("AUTONOMOUS: no field found, retry later", FColor::Orange);
}

bool UHarvester::GetIsValidCommandOwner()
{
	if (M_CommandOwner.IsValid())
	{
		return true;
	}
	M_CommandOwner = Cast<ICommands>(GetOwner());
	if (M_CommandOwner.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_CommandOwner",
		"UHarvester::GetIsValidCommandOwner",
		this);
	return false;
}

void UHarvester::BeginPlay_SetupAnimatedTextWidgetPoolManager()
{
	M_AnimatedTextWidgetPoolManager =  FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(this);
}

// ------------------------------------------------------------------------------------------------ crane unload station

namespace HarvesterUnloadPrivate
{
	constexpr float ApproachAcceptanceRadius = 150.f;
	// Close enough to the approach point to start reversing from where the move ended.
	constexpr float ApproachReachedDistance = 450.f;
	constexpr float ReverseAcceptanceRadius = 60.f;
	constexpr float ReverseTimeoutSeconds = 18.f;
	// Stall check while reversing: the harvester must move at least the step within the stall time, or the guided slide
	// takes over. A grace period covers starting to roll.
	constexpr float ReverseProgressCheckSeconds = 0.5f;
	constexpr float ReverseProgressStepCm = 25.f;
	// Turning on the spot is progress too (tracks pivot).
	constexpr float ReverseProgressStepDegrees = 10.f;
	constexpr float ReverseStallSeconds = 1.5f;
	constexpr float ReverseStartGraceSeconds = 1.f;
	// The last stretch into the bay is a short guided slide; further than this means the reverse went wrong.
	constexpr float MaxGuidedSlideDistance = 1300.f;
	constexpr float GuidedSlideSpeed = 260.f;
	constexpr float GuidedTurnDegreesPerSecond = 90.f;
	constexpr float MinGuidedSlideSeconds = 0.35f;
	constexpr float DockAlignTickSeconds = 0.02f;
	const FName CargoSocketNames[] = {FName(TEXT("Crystals")), FName(TEXT("Cargo"))};
	// The approach comes at the station's height; this box finds the navmesh under or over it (station origins are not
	// always on the ground) without jumping to another level of the terrain far away.
	const FVector ApproachProjectionExtent(150.f, 150.f, 800.f);
	// Waiting for a bay: how often the harvester asks the station, and how close to its waiting slot counts as there.
	constexpr float UnloadQueuePollSeconds = 0.5f;
	constexpr float WaitingSlotReachedDistance = 300.f;
	// A waiting slot may land on a prop or rock: search wider than for the approach.
	const FVector WaitingSlotProjectionExtent(600.f, 600.f, 800.f);
	// Failed tries to get into a bay of one drop-off in one trip before the harvester tries another drop-off.
	constexpr int32 MaxUnloadRouteFailures = 3;
	// A harvester claims a bay or a queue place only this close to the station (cm, from the building's origin):
	// one claimed from a distant field would hold an empty bay for its whole drive. Covers the farthest first waiting
	// slot (the Soviet crane's overflow point, ~30 m out).
	constexpr float UnloadClaimRadius = 5000.f;
	// Choosing between drop-offs: paths are longer than the straight line, and harvesters below top speed in turns.
	constexpr float DrivePathLengthFactor = 1.3f;
	// Used when the harvester has no track path follower to ask for its speed (cm/s).
	constexpr float FallbackDriveSpeed = 400.f;
	constexpr float MinUsableDriveSpeed = 50.f;
	// Leaving a queue for a free bay elsewhere must win at least this much time: an AI decision, or a player's Return
	// Cargo click (they asked for the quicker drop-off, so a smaller margin).
	constexpr float DivertMarginSeconds = 10.f;
	constexpr float PlayerDivertMarginSeconds = 3.f;
	// No crossing the map for a free bay (cm, straight line to the other drop-off).
	constexpr float MaxDivertDistanceCm = 15000.f;
	// Per trip: a newcomer can still take the free bay first, and the harvester must not bounce back and forth.
	constexpr int32 MaxDivertsPerTrip = 2;
	// How often a queued harvester looks for a quicker free bay elsewhere.
	constexpr float DivertCheckSeconds = 2.f;
}

FVector UHarvester::GetUnloadApproachOnNavMesh(const FVector& Approach) const
{
	return ProjectOntoHarvesterNavMesh(Approach, HarvesterUnloadPrivate::ApproachProjectionExtent);
}

FVector UHarvester::ProjectOntoHarvesterNavMesh(const FVector& Location, const FVector& Extent) const
{
	const UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(NavSystem) || not IsValid(M_AIController))
	{
		return Location;
	}
	const ANavigationData* NavData = NavSystem->GetNavDataForProps(M_AIController->GetNavAgentPropertiesRef(), Location);
	FNavLocation Projected;
	if (NavSystem->ProjectPointToNavigation(Location, Projected, Extent, NavData))
	{
		return Projected.Location;
	}
	return Location;
}

FVector UHarvester::GetCargoWorldLocation() const
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return FVector::ZeroVector;
	}
	TArray<UMeshComponent*> Meshes;
	Owner->GetComponents<UMeshComponent>(Meshes);
	for (const FName& SocketName : HarvesterUnloadPrivate::CargoSocketNames)
	{
		for (const UMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->DoesSocketExist(SocketName))
			{
				return Mesh->GetSocketLocation(SocketName);
			}
		}
	}
	// No cargo socket: the middle of the hull, two metres up.
	return Owner->GetActorLocation() + FVector(0.f, 0.f, 200.f);
}

const UMeshComponent* UHarvester::GetCargoMeshComponent() const
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return nullptr;
	}
	TArray<UMeshComponent*> Meshes;
	Owner->GetComponents<UMeshComponent>(Meshes);
	for (const FName& SocketName : HarvesterUnloadPrivate::CargoSocketNames)
	{
		for (const UMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->DoesSocketExist(SocketName))
			{
				return Mesh;
			}
		}
	}
	return nullptr;
}

int32 UHarvester::GetCraneCargoAmount() const
{
	const FHarvesterCargoSlot* Slot = M_CargoSpace.Find(M_TargetResourceType);
	return Slot ? Slot->CurrentAmount : 0;
}

float UHarvester::GetCraneCargoFillFraction() const
{
	const FHarvesterCargoSlot* Slot = M_CargoSpace.Find(M_TargetResourceType);
	if (Slot == nullptr || Slot->MaxCapacity <= 0)
	{
		return 0.f;
	}
	return FMath::Clamp(static_cast<float>(Slot->CurrentAmount) / Slot->MaxCapacity, 0.f, 1.f);
}

int32 UHarvester::Crane_DeliverChunk(const int32 ChunkAmount, const FVector& TextLocation, bool& bOutStorageFull)
{
	bOutStorageFull = false;
	FHarvesterCargoSlot* Slot = M_CargoSpace.Find(M_TargetResourceType);
	if (Slot == nullptr || not M_TargetDropOff.IsValid())
	{
		bOutStorageFull = true;
		return 0;
	}
	const int32 Load = FMath::Min(ChunkAmount, Slot->CurrentAmount);
	if (Load <= 0)
	{
		return 0;
	}
	// One step: the drop-off credits what fits and the cargo loses exactly that, so nothing is lost or doubled.
	const int32 AmountLeft = M_TargetDropOff->DropOffResourcesFromCrane(M_TargetResourceType, Load, TextLocation);
	const int32 Delivered = Load - AmountLeft;
	Slot->CurrentAmount -= Delivered;
	bOutStorageFull = AmountLeft > 0;
	if (GetIsValidOwnerHarvesterInterface())
	{
		M_IOwnerHarvesterInterface->OnResourceStorageChanged(GetPercentageCapacityFilled(M_TargetResourceType),
		                                                     M_TargetResourceType);
	}
	return Delivered;
}

void UHarvester::Crane_OnUnloadEnded(const EUnloadEndReason Reason)
{
	StopUnloadProgressBar();
	// The station already freed the bay.
	M_UnloadStation.Reset();
	M_UnloadBayIndex = INDEX_NONE;
	const bool bWasUsingStation = M_HarvestStatus == EHarvesterAIAction::MoveToUnloadBayApproach
		|| M_HarvestStatus == EHarvesterAIAction::ReverseIntoUnloadBay
		|| M_HarvestStatus == EHarvesterAIAction::CraneUnloading;
	if (not bWasUsingStation)
	{
		return;
	}
	StopUnloadMovement();
	HarvestDebug("Crane unload ended, reason: " + FString::FromInt(static_cast<int32>(Reason)), FColor::Green);
	if (Reason == EUnloadEndReason::CargoEmpty)
	{
		OnDroppedOffAllTargetResources();
		return;
	}
	HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
}

bool UHarvester::GetIsQueuedAtUnloadStation(const AResourceUnloadStation& Station) const
{
	return M_HarvestStatus == EHarvesterAIAction::WaitForUnloadBay && M_UnloadQueue.Station.Get() == &Station;
}

bool UHarvester::GetIsDrivingInToUnloadStation(const AResourceUnloadStation& Station) const
{
	return GetIsQueuedAtUnloadStation(Station) && M_UnloadQueue.Slot == INDEX_NONE;
}

const AResourceUnloadStation* UHarvester::GetUnloadPreviewStation(int32& OutBayIndex) const
{
	OutBayIndex = INDEX_NONE;
	if (M_HarvestStatus != EHarvesterAIAction::MoveToUnloadBayApproach
		&& M_HarvestStatus != EHarvesterAIAction::ReverseIntoUnloadBay)
	{
		return GetWaitingUnloadStation();
	}
	if (not GetIsValidUnloadStation())
	{
		return nullptr;
	}
	const AResourceUnloadStation* Station = M_UnloadStation.Get();
	if (Station->GetBayHarvester(M_UnloadBayIndex) != this || Station->GetIsBayDocked(M_UnloadBayIndex))
	{
		return nullptr;
	}
	OutBayIndex = M_UnloadBayIndex;
	return Station;
}

bool UHarvester::GetIsWaitingInUnloadQueue() const
{
	return M_HarvestStatus == EHarvesterAIAction::WaitForUnloadBay && M_UnloadQueue.Slot != INDEX_NONE
		&& M_UnloadQueue.Station.IsValid();
}

bool UHarvester::TryAbsorbReturnCargoOrderWhileQueued(const AActor* PlayerChosenDropOffActor)
{
	if (not GetIsWaitingInUnloadQueue())
	{
		bM_PlayerOrderedReturnCargo = not bM_IssuingOwnReturnCargo;
		return false;
	}
	if (PlayerChosenDropOffActor != nullptr)
	{
		const UResourceDropOff* ChosenDropOff = GetDropOffOfActor(PlayerChosenDropOffActor);
		if (ChosenDropOff != M_TargetDropOff.Get())
		{
			// The player picked another building: leave this queue and go there.
			bM_PlayerOrderedReturnCargo = true;
			return false;
		}
		// Already waiting at the chosen building: keep the place, and never divert from the player's pick.
		M_PlayerChosenDropOff = M_TargetDropOff;
		HarvestDebug("Return cargo to the drop-off it already queues at: keep the place.", FColor::Green);
		ShowWaitingForDropOffText(false, true);
		return true;
	}
	// The order asks for the cargo to go home now: a free bay elsewhere that is quicker than this queue wins.
	if (TryDivertToQuickerDropOff(not bM_IssuingOwnReturnCargo))
	{
		return true;
	}
	// Resetting would leave the queue and join it again at the back; the harvester already does what was ordered.
	HarvestDebug("Return cargo ordered while queued for a bay: keep the place.", FColor::Green);
	ShowWaitingForDropOffText(false, true);
	return true;
}

void UHarvester::OnHarvestOrderInterruptsCommand()
{
	M_QueueDumpOrder = FHarvesterQueueDumpOrder();
	if (GetIsWaitingInUnloadQueue())
	{
		M_QueueDumpOrder.Station = M_UnloadQueue.Station;
		M_QueueDumpOrder.Frame = GFrameCounter;
	}
}

void UHarvester::MapTest_SetCargo(const ERTSResourceType ResourceType, const int32 Amount)
{
	FHarvesterCargoSlot* Slot = M_CargoSpace.Find(ResourceType);
	if (Slot == nullptr)
	{
		return;
	}
	Slot->CurrentAmount = FMath::Clamp(Amount, 0, Slot->MaxCapacity);
	M_TargetResourceType = ResourceType;
	if (GetIsValidOwnerHarvesterInterface())
	{
		M_IOwnerHarvesterInterface->OnResourceStorageChanged(GetPercentageCapacityFilled(ResourceType), ResourceType);
	}
	OnHarvestedAddReturnCargoAbility();
}

AResourceUnloadStation* UHarvester::GetTargetDropOffCraneStation() const
{
	if (not M_TargetDropOff.IsValid())
	{
		return nullptr;
	}
	AResourceUnloadStation* Station = M_TargetDropOff->GetUnloadStation();
	if (not IsValid(Station) || not Station->GetUnloadsResourceByCrane(M_TargetResourceType))
	{
		return nullptr;
	}
	return Station;
}

bool UHarvester::TryStartUnloadStationRoute()
{
	AResourceUnloadStation* Station = GetTargetDropOffCraneStation();
	if (not IsValid(Station))
	{
		return false;
	}
	if (not GetIsNearUnloadStation(*Station))
	{
		// Claim nothing from afar: a bay held during a long drive would stand empty while others wait beside it.
		HarvestAIExecuteAction(EHarvesterAIAction::WaitForUnloadBay);
		return true;
	}
	int32 BayIndex = INDEX_NONE;
	switch (Station->TryReserveBay(*this, BayIndex))
	{
	case EUnloadBayReservation::Reserved:
		M_UnloadStation = Station;
		M_UnloadBayIndex = BayIndex;
		HarvestDebug("Reserved unload bay " + FString::FromInt(BayIndex), FColor::Green);
		HarvestAIExecuteAction(EHarvesterAIAction::MoveToUnloadBayApproach);
		return true;
	case EUnloadBayReservation::AllBaysTaken:
		if (TryDivertToQuickerDropOff(false))
		{
			return true;
		}
		HarvestAIExecuteAction(EHarvesterAIAction::WaitForUnloadBay);
		return true;
	case EUnloadBayReservation::Unavailable:
		return false;
	}
	return false;
}

void UHarvester::HarvestAIAction_WaitForUnloadBay()
{
	AResourceUnloadStation* Station = GetTargetDropOffCraneStation();
	UWorld* World = GetWorld();
	if (not IsValid(Station) || not IsValid(World))
	{
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	// Before joining: the station keeps only harvesters that report themselves queued there.
	M_UnloadQueue.Station = Station;
	M_UnloadQueue.Slot = INDEX_NONE;
	if (GetIsNearUnloadStation(*Station))
	{
		JoinUnloadQueue(*Station);
	}
	else
	{
		// Far out: drive in first; the poll asks for a bay (or a queue place) once the harvester is near. Until then
		// it counts in the station's wait estimates, so others do not all head for the same free bay.
		HarvestDebug("Drive to the unload station before claiming a bay.", FColor::Yellow);
		Station->RegisterInboundHarvester(*this);
		MoveToUnloadWaitingSlot();
	}
	World->GetTimerManager().SetTimer(M_UnloadQueue.PollTimer, this, &UHarvester::PollUnloadBayWhileWaiting,
	                                  HarvesterUnloadPrivate::UnloadQueuePollSeconds, true);
}

void UHarvester::JoinUnloadQueue(AResourceUnloadStation& Station)
{
	M_UnloadQueue.Slot = Station.JoinWaitQueue(*this);
	HarvestDebug("All unload bays taken; wait in slot " + FString::FromInt(M_UnloadQueue.Slot), FColor::Yellow);
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s waits for an unload bay slot=%d"), *GetNameSafe(GetOwner()),
	       M_UnloadQueue.Slot);
	ShowWaitingForDropOffText(false, false);
	MoveToUnloadWaitingSlot();
}

bool UHarvester::GetIsNearUnloadStation(const AResourceUnloadStation& Station) const
{
	return FVector::Dist2D(GetHarvesterLocation(), Station.GetActorLocation())
		<= HarvesterUnloadPrivate::UnloadClaimRadius;
}

void UHarvester::MoveToUnloadWaitingSlot()
{
	using namespace HarvesterUnloadPrivate;
	const AResourceUnloadStation* Station = M_UnloadQueue.Station.Get();
	if (not IsValid(Station) || not GetIsValidAIController())
	{
		return;
	}
	// Not queued yet (still driving in): head for the first slot.
	const int32 Slot = FMath::Max(0, M_UnloadQueue.Slot);
	const FVector WaitLocation = ProjectOntoHarvesterNavMesh(Station->GetWaitingLocation(Slot),
	                                                         WaitingSlotProjectionExtent);
	M_CurrentDropOffMoveGoal = WaitLocation;
	if (FVector::Dist2D(GetHarvesterLocation(), WaitLocation) <= WaitingSlotReachedDistance)
	{
		return;
	}
	// No finish callback: the harvester waits wherever the move ends (another waiter may stand in the way), and the
	// poll takes it to the bay as soon as one is free.
	M_AIController->MoveToLocation(WaitLocation, ApproachAcceptanceRadius);
}

void UHarvester::PollUnloadBayWhileWaiting()
{
	AResourceUnloadStation* Station = M_UnloadQueue.Station.Get();
	if (M_HarvestStatus != EHarvesterAIAction::WaitForUnloadBay)
	{
		LeaveUnloadQueue();
		return;
	}
	if (not GetHasTargetDropOffCapacity() || not IsValid(Station) || Station != GetTargetDropOffCraneStation())
	{
		HarvestDebug("Waited-for drop-off is gone, full or packed up; find another.", FColor::Orange);
		LeaveUnloadQueue();
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	const bool bIsInQueue = M_UnloadQueue.Slot != INDEX_NONE;
	if (not bIsInQueue && not GetIsNearUnloadStation(*Station))
	{
		if (GetIsValidAIController() && M_AIController->GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			OnUnloadRouteFailed(TEXT("the drive to the unload station ended far from it"));
		}
		return;
	}
	int32 BayIndex = INDEX_NONE;
	const EUnloadBayReservation Reservation = Station->TryReserveBay(*this, BayIndex);
	if (Reservation == EUnloadBayReservation::AllBaysTaken)
	{
		if (TryDivertWhileWaitingForBay(bIsInQueue))
		{
			return;
		}
		if (not bIsInQueue)
		{
			JoinUnloadQueue(*Station);
		}
		return;
	}
	LeaveUnloadQueue();
	if (Reservation == EUnloadBayReservation::Unavailable)
	{
		// The station turned out to have no bays: the drop-off's old way.
		HarvestAIExecuteAction(EHarvesterAIAction::MoveToDropOff);
		return;
	}
	M_UnloadStation = Station;
	M_UnloadBayIndex = BayIndex;
	// End the drive to the waiting slot first, so nothing of it can finish into the approach move.
	if (GetIsValidAIController())
	{
		M_AIController->StopMovement();
	}
	HarvestDebug("Bay " + FString::FromInt(BayIndex) + " is free after waiting", FColor::Green);
	HarvestAIExecuteAction(EHarvesterAIAction::MoveToUnloadBayApproach);
}

void UHarvester::LeaveUnloadQueue()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_UnloadQueue.PollTimer);
	}
	if (AResourceUnloadStation* Station = M_UnloadQueue.Station.Get())
	{
		Station->LeaveWaitQueue(this);
	}
	M_UnloadQueue.Station.Reset();
	M_UnloadQueue.Slot = INDEX_NONE;
}

float UHarvester::GetEstimatedDriveSpeed() const
{
	using namespace HarvesterUnloadPrivate;
	const UTrackPathFollowingComponent* TrackFollower = IsValid(M_AIController)
		                                                    ? Cast<UTrackPathFollowingComponent>(
			                                                    M_AIController->GetPathFollowingComponent())
		                                                    : nullptr;
	if (not IsValid(TrackFollower) || TrackFollower->BP_GetDesiredSpeed() < MinUsableDriveSpeed)
	{
		return FallbackDriveSpeed;
	}
	return TrackFollower->BP_GetDesiredSpeed();
}

float UHarvester::GetEstimatedSecondsUntilUnloadAt(const UResourceDropOff& DropOff) const
{
	using namespace HarvesterUnloadPrivate;
	const float DriveDistance = FVector::Dist2D(GetHarvesterLocation(), DropOff.GetDropOffLocationNotThreadSafe())
		* DrivePathLengthFactor;
	const float DriveSeconds = DriveDistance / GetEstimatedDriveSpeed();
	const AResourceUnloadStation* Station = DropOff.GetUnloadStation();
	if (not IsValid(Station) || not Station->GetUnloadsResourceByCrane(M_TargetResourceType))
	{
		return DriveSeconds;
	}
	// The bay wait runs while the harvester drives, so only the longer of the two counts.
	return FMath::Max(DriveSeconds, Station->GetEstimatedBayWaitSeconds(*this));
}

UResourceDropOff* UHarvester::FindQuickerCraneDropOff(const float MaxSeconds) const
{
	using namespace HarvesterUnloadPrivate;
	if (not IsValid(M_GameResourceManager))
	{
		return nullptr;
	}
	UResourceDropOff* QuickestDropOff = nullptr;
	float QuickestSeconds = MaxSeconds;
	const FVector HarvesterLocation = GetHarvesterLocation();
	for (const TWeakObjectPtr<UResourceDropOff>& EachDropOff :
	     M_GameResourceManager->GetCopyOfResourceDropOffsOfPlayer(GetOwningPlayer()))
	{
		UResourceDropOff* DropOff = EachDropOff.Get();
		// Crane drop-offs only: leaving a queue must not turn into an instant drop-off somewhere.
		const AResourceUnloadStation* Station = IsValid(DropOff) ? DropOff->GetUnloadStation() : nullptr;
		if (DropOff == M_TargetDropOff.Get() || not IsValid(Station)
			|| not Station->GetUnloadsResourceByCrane(M_TargetResourceType) || not GetIsUsableDropOffForCargo(*DropOff)
			|| FVector::Dist2D(HarvesterLocation, DropOff->GetDropOffLocationNotThreadSafe()) > MaxDivertDistanceCm)
		{
			continue;
		}
		const float Seconds = GetEstimatedSecondsUntilUnloadAt(*DropOff);
		if (Seconds < QuickestSeconds)
		{
			QuickestSeconds = Seconds;
			QuickestDropOff = DropOff;
		}
	}
	return QuickestDropOff;
}

bool UHarvester::TryDivertToQuickerDropOff(const bool bPlayerOrdered)
{
	using namespace HarvesterUnloadPrivate;
	const UResourceDropOff* CurrentDropOff = M_TargetDropOff.Get();
	// The player clicked this building: wait for its bays however long (ExecuteReturnCargoCommand).
	if (M_PlayerChosenDropOff.IsValid())
	{
		return false;
	}
	if (M_UnloadQueue.Diverts >= MaxDivertsPerTrip || not IsValid(CurrentDropOff)
		|| not IsValid(GetTargetDropOffCraneStation()))
	{
		return false;
	}
	const float CurrentSeconds = GetEstimatedSecondsUntilUnloadAt(*CurrentDropOff);
	const float MarginSeconds = bPlayerOrdered ? PlayerDivertMarginSeconds : DivertMarginSeconds;
	if (CurrentSeconds <= MarginSeconds)
	{
		return false;
	}
	UResourceDropOff* QuickerDropOff = FindQuickerCraneDropOff(CurrentSeconds - MarginSeconds);
	if (not IsValid(QuickerDropOff))
	{
		return false;
	}
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s leaves %s (wait ~%.0f s) for a free bay at %s (~%.0f s)%s"),
	       *GetNameSafe(GetOwner()), *GetNameSafe(CurrentDropOff->GetOwner()), CurrentSeconds,
	       *GetNameSafe(QuickerDropOff->GetOwner()), GetEstimatedSecondsUntilUnloadAt(*QuickerDropOff),
	       bPlayerOrdered ? TEXT(" (player order)") : TEXT(""));
	HarvestDebug("All bays taken here; a free bay elsewhere is quicker.", FColor::Green);
	++M_UnloadQueue.Diverts;
	M_UnloadQueue.RouteFailures = 0;
	LeaveUnloadQueue();
	if (GetIsValidAIController())
	{
		M_AIController->StopMovement();
	}
	M_TargetDropOff = QuickerDropOff;
	HarvestAIExecuteAction(EHarvesterAIAction::MoveToDropOff);
	return true;
}

bool UHarvester::TryDivertWhileWaitingForBay(const bool bIsInQueue)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	// Just arrived (about to queue): look now. Queued: every DivertCheckSeconds, as bays elsewhere free up.
	if (bIsInQueue && Now < M_UnloadQueue.NextDivertCheckSeconds)
	{
		return false;
	}
	M_UnloadQueue.NextDivertCheckSeconds = Now + HarvesterUnloadPrivate::DivertCheckSeconds;
	return TryDivertToQuickerDropOff(false);
}

void UHarvester::OnUnloadRouteFailed(const FString& Reason)
{
	AbandonUnloadStation();
	++M_UnloadQueue.RouteFailures;
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s unload route failed (%d of %d): %s"), *GetNameSafe(GetOwner()),
	       M_UnloadQueue.RouteFailures, HarvesterUnloadPrivate::MaxUnloadRouteFailures, *Reason);
	if (M_UnloadQueue.RouteFailures < HarvesterUnloadPrivate::MaxUnloadRouteFailures)
	{
		HarvestDebug(Reason + "; queue for a bay again.", FColor::Orange);
		HarvestAIExecuteAction(EHarvesterAIAction::WaitForUnloadBay);
		return;
	}
	// This drop-off's bays cannot be reached from here: try another one for a while (the blacklist clears itself).
	HarvestDebug(Reason + "; give up on this drop-off for now.", FColor::Red);
	if (M_TargetDropOff.IsValid())
	{
		M_DropOffBlacklist.Add(M_TargetDropOff);
	}
	HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
}

void UHarvester::HarvestAIAction_MoveToUnloadBayApproach()
{
	using namespace HarvesterUnloadPrivate;
	if (not GetIsValidAIController() || not GetIsValidUnloadStation())
	{
		OnUnloadRouteFailed(TEXT("no controller or station for the bay approach"));
		return;
	}
	const FVector Approach = GetUnloadApproachOnNavMesh(M_UnloadStation->GetApproachLocation(M_UnloadBayIndex, *this));
	M_CurrentDropOffMoveGoal = Approach;
	const EPathFollowingRequestResult::Type MoveResult = M_AIController->MoveToLocation(
		Approach, ApproachAcceptanceRadius);
	if (MoveResult == EPathFollowingRequestResult::RequestSuccessful)
	{
		UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s heads for unload bay %d approach=%s from=%s"),
		       *GetNameSafe(GetOwner()), M_UnloadBayIndex, *Approach.ToCompactString(),
		       *GetHarvesterLocation().ToCompactString());
		if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
		{
			PathFollowingComponent->OnRequestFinished.AddUObject(this, &UHarvester::OnMoveToUnloadBayApproachFinished);
		}
		return;
	}
	if (FVector::Dist2D(GetHarvesterLocation(), Approach) < ApproachReachedDistance)
	{
		HarvestAIExecuteAction(EHarvesterAIAction::ReverseIntoUnloadBay);
		return;
	}
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s no path to unload bay %d approach=%s from=%s result=%d"),
	       *GetNameSafe(GetOwner()), M_UnloadBayIndex, *Approach.ToCompactString(),
	       *GetHarvesterLocation().ToCompactString(), static_cast<int32>(MoveResult));
	OnUnloadRouteFailed(TEXT("no path to the unload bay"));
}

void UHarvester::OnMoveToUnloadBayApproachFinished(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	if (M_HarvestStatus != EHarvesterAIAction::MoveToUnloadBayApproach)
	{
		return;
	}
	if (GetIsValidAIController())
	{
		if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
		{
			PathFollowingComponent->OnRequestFinished.RemoveAll(this);
		}
	}
	if (FVector::Dist2D(GetHarvesterLocation(), M_CurrentDropOffMoveGoal) < HarvesterUnloadPrivate::ApproachReachedDistance)
	{
		HarvestAIExecuteAction(EHarvesterAIAction::ReverseIntoUnloadBay);
		return;
	}
	UE_LOG(LogRTSHarvester, Log, TEXT("RTS_HARVESTER %s did not reach unload bay %d approach=%s at=%s"),
	       *GetNameSafe(GetOwner()), M_UnloadBayIndex, *M_CurrentDropOffMoveGoal.ToCompactString(),
	       *GetHarvesterLocation().ToCompactString());
	OnUnloadRouteFailed(TEXT("did not reach the unload bay approach"));
}

void UHarvester::HarvestAIAction_ReverseIntoUnloadBay()
{
	using namespace HarvesterUnloadPrivate;
	FTransform Dock;
	if (not GetIsValidAIController() || not GetIsValidUnloadStation()
		|| not M_UnloadStation->GetDockTransform(M_UnloadBayIndex, *this, Dock))
	{
		OnUnloadRouteFailed(TEXT("no dock transform for the bay"));
		return;
	}
	M_DockAlignTarget = Dock;
	M_CurrentDropOffMoveGoal = Dock.GetLocation();
	SetForceReverse(not M_UnloadStation->GetDocksForward());
	const EPathFollowingRequestResult::Type MoveResult = M_AIController->MoveToLocation(
		Dock.GetLocation(), ReverseAcceptanceRadius);
	if (MoveResult != EPathFollowingRequestResult::RequestSuccessful)
	{
		// Already there or no path into the bay: the guided slide covers the rest.
		SetForceReverse(false);
		StartDockAlignment();
		return;
	}
	if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
	{
		PathFollowingComponent->OnRequestFinished.AddUObject(this, &UHarvester::OnReverseIntoUnloadBayFinished);
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_ReverseIntoBayTimeout, this, &UHarvester::OnReverseIntoUnloadBayTimedOut,
		                                  ReverseTimeoutSeconds, false);
		M_ReverseLastMovedLocation = GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
		M_ReverseLastMovedYaw = GetOwner() ? GetOwner()->GetActorRotation().Yaw : 0.f;
		// Negative: the grace period counts down before a lack of progress counts as a stall.
		M_ReverseSecondsWithoutProgress = -ReverseStartGraceSeconds;
		World->GetTimerManager().SetTimer(M_ReverseProgressTimer, this, &UHarvester::CheckReverseIntoUnloadBayProgress,
		                                  ReverseProgressCheckSeconds, true);
	}
}

void UHarvester::CheckReverseIntoUnloadBayProgress()
{
	using namespace HarvesterUnloadPrivate;
	const AActor* Owner = GetOwner();
	if (M_HarvestStatus != EHarvesterAIAction::ReverseIntoUnloadBay || not IsValid(Owner))
	{
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_ReverseProgressTimer);
		}
		return;
	}
	const FVector Location = Owner->GetActorLocation();
	const float Yaw = Owner->GetActorRotation().Yaw;
	const bool bMoved = FVector::Dist2D(Location, M_ReverseLastMovedLocation) >= ReverseProgressStepCm;
	const bool bTurned = FMath::Abs(FMath::FindDeltaAngleDegrees(M_ReverseLastMovedYaw, Yaw)) >= ReverseProgressStepDegrees;
	if (bMoved || bTurned)
	{
		M_ReverseLastMovedLocation = Location;
		M_ReverseLastMovedYaw = Yaw;
		M_ReverseSecondsWithoutProgress = FMath::Min(M_ReverseSecondsWithoutProgress, 0.f);
		return;
	}
	M_ReverseSecondsWithoutProgress += ReverseProgressCheckSeconds;
	if (M_ReverseSecondsWithoutProgress < ReverseStallSeconds)
	{
		return;
	}
	HarvestDebug("Reversing into the unload bay stalled; guide the rest.", FColor::Orange);
	StopUnloadMovement();
	StartDockAlignment();
}

void UHarvester::OnReverseIntoUnloadBayFinished(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	if (M_HarvestStatus != EHarvesterAIAction::ReverseIntoUnloadBay)
	{
		return;
	}
	StopUnloadMovement();
	StartDockAlignment();
}

void UHarvester::OnReverseIntoUnloadBayTimedOut()
{
	if (M_HarvestStatus != EHarvesterAIAction::ReverseIntoUnloadBay)
	{
		return;
	}
	HarvestDebug("Reversing into the unload bay took too long; guide the rest.", FColor::Orange);
	StopUnloadMovement();
	StartDockAlignment();
}

void UHarvester::StartDockAlignment()
{
	using namespace HarvesterUnloadPrivate;
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (not IsValid(Owner) || not IsValid(World) || not GetIsValidUnloadStation()
		|| not M_UnloadStation->GetDockTransform(M_UnloadBayIndex, *this, M_DockAlignTarget))
	{
		OnUnloadRouteFailed(TEXT("no dock transform for the guided slide"));
		return;
	}
	const float Distance = FVector::Dist2D(Owner->GetActorLocation(), M_DockAlignTarget.GetLocation());
	if (Distance > MaxGuidedSlideDistance)
	{
		OnUnloadRouteFailed(FString::Printf(TEXT("ended %.0f cm from the unload bay, too far for the guided slide"),
		                                    Distance));
		return;
	}
	M_DockAlignStart = Owner->GetActorTransform();
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(M_DockAlignStart.Rotator().Yaw,
	                                                               M_DockAlignTarget.Rotator().Yaw));
	M_DockAlignDuration = FMath::Max3(MinGuidedSlideSeconds, Distance / GuidedSlideSpeed,
	                                  YawError / GuidedTurnDegreesPerSecond);
	M_DockAlignElapsed = 0.f;
	World->GetTimerManager().SetTimer(M_DockAlignTimer, this, &UHarvester::TickDockAlignment, DockAlignTickSeconds, true);
}

void UHarvester::TickDockAlignment()
{
	AActor* Owner = GetOwner();
	if (not IsValid(Owner) || M_HarvestStatus != EHarvesterAIAction::ReverseIntoUnloadBay)
	{
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_DockAlignTimer);
		}
		return;
	}
	M_DockAlignElapsed += HarvesterUnloadPrivate::DockAlignTickSeconds;
	const float Alpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(M_DockAlignElapsed / M_DockAlignDuration, 0.f, 1.f));
	FVector Location = FMath::Lerp(M_DockAlignStart.GetLocation(), M_DockAlignTarget.GetLocation(), Alpha);
	Location.Z = Owner->GetActorLocation().Z;
	const float StartYaw = M_DockAlignStart.Rotator().Yaw;
	const float Yaw = StartYaw + FMath::FindDeltaAngleDegrees(StartYaw, M_DockAlignTarget.Rotator().Yaw) * Alpha;
	FRotator Rotation = Owner->GetActorRotation();
	Rotation.Yaw = Yaw;
	Owner->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()))
	{
		if (Root->IsSimulatingPhysics())
		{
			Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Root->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		}
	}
	if (Alpha < 1.f)
	{
		return;
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_DockAlignTimer);
	}
	OnDockedAtUnloadBay();
}

void UHarvester::OnDockedAtUnloadBay()
{
	if (not GetIsValidUnloadStation() || not M_TargetDropOff.IsValid())
	{
		AbandonUnloadStation();
		HarvestAIExecuteAction(EHarvesterAIAction::AsyncFindDropOff);
		return;
	}
	M_HarvestStatus = EHarvesterAIAction::CraneUnloading;
	HarvestDebug("Docked in unload bay " + FString::FromInt(M_UnloadBayIndex), FColor::Green);
	// Before the station call: a station that cannot take the cargo ends the unload at once, which stops the bar.
	StartUnloadProgressBar();
	M_UnloadStation->OnHarvesterDocked(M_UnloadBayIndex, *this, *M_TargetDropOff, M_TargetResourceType,
	                                   GetCraneCargoAmount());
}

void UHarvester::SetForceReverse(const bool bReverse)
{
	if (not IsValid(M_AIController))
	{
		return;
	}
	if (UTrackPathFollowingComponent* TrackPathFollowing = Cast<UTrackPathFollowingComponent>(
		M_AIController->GetPathFollowingComponent()))
	{
		TrackPathFollowing->SetReverse(bReverse);
		// The harvester often arrives facing the bay: turn the rear onto it on the spot, not in a wide backing arc.
		TrackPathFollowing->SetPivotRearToTargetBeforeReverse(bReverse);
	}
}

void UHarvester::StopUnloadMovement()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ReverseIntoBayTimeout);
		World->GetTimerManager().ClearTimer(M_ReverseProgressTimer);
		World->GetTimerManager().ClearTimer(M_DockAlignTimer);
	}
	if (not IsValid(M_AIController))
	{
		return;
	}
	if (UPathFollowingComponent* PathFollowingComponent = M_AIController->GetPathFollowingComponent())
	{
		PathFollowingComponent->OnRequestFinished.RemoveAll(this);
	}
	M_AIController->StopMovement();
	SetForceReverse(false);
}

void UHarvester::AbandonUnloadStation()
{
	StopUnloadMovement();
	ReleaseUnloadBay();
}

void UHarvester::ReleaseUnloadBay()
{
	StopUnloadProgressBar();
	if (M_UnloadBayIndex == INDEX_NONE)
	{
		M_UnloadStation.Reset();
		return;
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ReverseIntoBayTimeout);
		World->GetTimerManager().ClearTimer(M_ReverseProgressTimer);
		World->GetTimerManager().ClearTimer(M_DockAlignTimer);
	}
	if (AResourceUnloadStation* Station = M_UnloadStation.Get())
	{
		Station->ReleaseBay(M_UnloadBayIndex, this);
	}
	M_UnloadStation.Reset();
	M_UnloadBayIndex = INDEX_NONE;
}

bool UHarvester::GetIsValidUnloadStation() const
{
	if (M_UnloadStation.IsValid() && M_UnloadBayIndex != INDEX_NONE)
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_UnloadStation", "GetIsValidUnloadStation", this);
	return false;
}

// ===== unload progress bar (health bar ActionProgressBar) =====

namespace HarvesterUnloadProgressBar
{
	// Seconds between bar refreshes (the bar is small on screen; 20 Hz reads as smooth).
	constexpr float RefreshInterval = 0.05f;
	// The time estimate alone never fills the bar: the last part waits for the last credited load.
	constexpr float MaxTimeEstimateFill = 0.97f;
}

void UHarvester::StartUnloadProgressBar()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	StopUnloadProgressBar();
	M_UnloadProgress.bIsActive = true;
	M_UnloadProgress.InitialCargo = GetCraneCargoAmount();
	M_UnloadProgress.StartSeconds = World->GetTimeSeconds();
	// A part-full harvester unloads in its share of the time (the station runs its rig faster).
	M_UnloadProgress.ExpectedSeconds = M_UnloadStation.IsValid()
		                                   ? M_UnloadStation->GetExpectedUnloadSeconds()
		                                   * M_UnloadStation->GetUnloadTimeFraction(*this)
		                                   : 0.f;
	M_UnloadProgress.Fill = 0.f;

	// The player sees how long the unload takes without selecting the harvester; the bar's own settings return after.
	const AActor* Owner = GetOwner();
	if (UHealthComponent* HealthComponent = IsValid(Owner) ? Owner->FindComponentByClass<UHealthComponent>() : nullptr)
	{
		HealthComponent->SetHealthBarForcedVisible(true);
		M_UnloadProgress.ForcedHealthComponent = HealthComponent;
	}

	TWeakObjectPtr<UHarvester> WeakThis(this);
	FTimerDelegate RefreshDelegate;
	RefreshDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnUnloadProgressBarRefresh();
	});
	World->GetTimerManager().SetTimer(M_UnloadProgress.RefreshTimer, RefreshDelegate,
	                                  HarvesterUnloadProgressBar::RefreshInterval, /*bLoop=*/true);
	OnUnloadProgressBarRefresh();
}

void UHarvester::StopUnloadProgressBar()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_UnloadProgress.RefreshTimer);
	}
	if (UHealthComponent* HealthComponent = M_UnloadProgress.ForcedHealthComponent.Get())
	{
		HealthComponent->SetHealthBarForcedVisible(false);
	}
	M_UnloadProgress.ForcedHealthComponent.Reset();
	M_UnloadProgress.bIsActive = false;
	M_UnloadProgress.Fill = 0.f;
	if (not M_UnloadProgress.bIsShown)
	{
		return;
	}
	M_UnloadProgress.bIsShown = false;
	if (UW_HealthBar* HealthWidget = M_UnloadProgress.HealthWidget.Get())
	{
		HealthWidget->SetActionProgressVisible(false);
	}
}

void UHarvester::OnUnloadProgressBarRefresh()
{
	if (not M_UnloadProgress.bIsActive)
	{
		StopUnloadProgressBar();
		return;
	}
	M_UnloadProgress.Fill = FMath::Max(M_UnloadProgress.Fill, GetUnloadProgressFill());
	ShowUnloadProgressFill();
}

void UHarvester::ShowUnloadProgressFill()
{
	// May be null for a while: the health component can create its widget later (e.g. when it first shows).
	UW_HealthBar* HealthWidget = GetUnloadProgressHealthWidget();
	if (not IsValid(HealthWidget))
	{
		return;
	}
	if (not M_UnloadProgress.bIsShown)
	{
		M_UnloadProgress.bIsShown = true;
		HealthWidget->SetActionProgressVisible(true);
	}
	HealthWidget->SetActionProgress(M_UnloadProgress.Fill);
}

float UHarvester::GetUnloadProgressFill() const
{
	float CargoFill = 0.f;
	if (M_UnloadProgress.InitialCargo > 0)
	{
		const float CargoLeft = static_cast<float>(GetCraneCargoAmount()) / M_UnloadProgress.InitialCargo;
		CargoFill = 1.f - FMath::Clamp(CargoLeft, 0.f, 1.f);
	}
	float TimeFill = 0.f;
	const UWorld* World = GetWorld();
	if (IsValid(World) && M_UnloadProgress.ExpectedSeconds > 0.f)
	{
		const double Elapsed = World->GetTimeSeconds() - M_UnloadProgress.StartSeconds;
		TimeFill = FMath::Min(static_cast<float>(Elapsed / M_UnloadProgress.ExpectedSeconds),
		                      HarvesterUnloadProgressBar::MaxTimeEstimateFill);
	}
	return FMath::Clamp(FMath::Max(CargoFill, TimeFill), 0.f, 1.f);
}
UW_HealthBar* UHarvester::GetUnloadProgressHealthWidget()
{
	if (UW_HealthBar* CachedWidget = M_UnloadProgress.HealthWidget.Get())
	{
		return CachedWidget;
	}
	// The cached widget is gone (or never resolved); a new one starts with its bar collapsed.
	M_UnloadProgress.bIsShown = false;
	const AActor* Owner = GetOwner();
	const UHealthComponent* HealthComponent = IsValid(Owner) ? Owner->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(HealthComponent))
	{
		return nullptr;
	}
	UW_HealthBar* HealthWidget = HealthComponent->GetHealthBarWidget();
	if (not IsValid(HealthWidget))
	{
		return nullptr;
	}
	if (not HealthWidget->GetHasActionProgressBar())
	{
		if (not M_UnloadProgress.bHasReportedMissingBar)
		{
			M_UnloadProgress.bHasReportedMissingBar = true;
			RTSFunctionLibrary::ReportWarning(TEXT("Harvester: the health widget ") + HealthWidget->GetClass()->GetName()
				+ TEXT(" has no ActionProgressBar; unload progress is not shown for ") + Owner->GetName()
				+ TEXT(". Use W_BpHealthBar_Harvester."));
		}
		return nullptr;
	}
	M_UnloadProgress.HealthWidget = HealthWidget;
	return HealthWidget;
}
bool UHarvester::MapTest_GetUnloadProgress(float& OutFill) const
{
	OutFill = M_UnloadProgress.Fill;
	return M_UnloadProgress.bIsShown;
}
