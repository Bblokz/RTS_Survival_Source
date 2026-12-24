// Copyright (C) Bas Blokzijl - All rights reserved.


#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/GameUI/MiniMap/MapObjectFilters/RTSMapObjectFilterSubsystem.h"

#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "GameFramework/Pawn.h"
#include "Sockets.h"
#include "Components/MeshComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceStorageOwner/ResourceStorageOwner.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"


namespace ResourceFieldAmountPrivate
{
	// DT_ResourceSettings row RadixiteCrystal. LargePoint is a single spike grown by fields,
	// unlike the three RadixiteCrystalLarge variants. Never infer the tier from a rolled amount.
	bool IsSmallCrystal(const ERTSResourceType ResourceType, const AActor* const Owner)
	{
		if (ResourceType != ERTSResourceType::Resource_Radixite || not IsValid(Owner))
		{
			return false;
		}
		static const TArray<FName> SmallCrystalClasses =
		{
			TEXT("Resource_Radixite_Crystal_C"),
			TEXT("Resource_Radixite_Crystal_NoDecal_C"),
			TEXT("Resource_Radixite_Crystal_SmallDecal_C"),
			TEXT("Resource_Radixite_Crystal_SmDecal_Growth_C"),
			TEXT("Resource_Radixite_Crystal_LargePoint_C")
		};
		// Walk the class chain so Blueprint children of a small crystal count as small too.
		for (const UClass* Class = Owner->GetClass(); Class != nullptr; Class = Class->GetSuperClass())
		{
			if (SmallCrystalClasses.Contains(Class->GetFName()))
			{
				return true;
			}
		}
		return false;
	}

	int32 GetFieldAmountMultiplier(const ERTSResourceType ResourceType)
	{
		switch (ResourceType)
		{
		case ERTSResourceType::Resource_Radixite:
			return ResourceFieldAmount::RadixiteMultiplier;
		case ERTSResourceType::Resource_Metal:
			return ResourceFieldAmount::MetalMultiplier;
		default:
			return 1;
		}
	}
}

// Sets default values for this component's properties
UResourceComponent::UResourceComponent()
	: ResourceType(ERTSResourceType::Resource_None),
	  AmountPerHarvest(0),
	  TotalAmount(0),
	  GatherType(EGatherType::Gather_None),
	  M_OriginalTotalAmount(0)
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;

	// ...
}

void UResourceComponent::RegisterOccupiedLocation(
	const FHarvestLocation& HarvestingPosition,
	const bool bIsOccupied,
	UHarvester* RequestingHarvester)
{
	if (not M_IsHarvestLocationDirectionTaken.Contains(HarvestingPosition.Direction))
	{
		const FString OwnerName = IsValid(GetOwner()) ? GetOwner()->GetName() : "NULL";
		RTSFunctionLibrary::ReportError("Failed to change state of HarvestingPosition as occupied or not."
			"\n at function RegisterOccupiedLocation in ResourceComponent.cpp."
			"\n At this resource, this PositionDirection is not recongnized: " +
			Global_GetHarvestLocationDirectionAsString(HarvestingPosition.Direction) +
			"\n Resource: " + OwnerName);
		return;
	}

	if (bIsOccupied)
	{
		if (not IsValid(RequestingHarvester))
		{
			RTSFunctionLibrary::ReportError("Cannot reserve a harvest location without a valid harvester."
				"\n at function RegisterOccupiedLocation in ResourceComponent.cpp.");
			return;
		}

		for (auto& EachOccupant : M_HarvestLocationOccupants)
		{
			if (EachOccupant.Value.Get() == RequestingHarvester)
			{
				M_IsHarvestLocationDirectionTaken[EachOccupant.Key] = false;
				EachOccupant.Value = nullptr;
			}
		}

		M_IsHarvestLocationDirectionTaken[HarvestingPosition.Direction] = true;
		M_HarvestLocationOccupants.FindOrAdd(HarvestingPosition.Direction) = RequestingHarvester;
		return;
	}

	const TWeakObjectPtr<UHarvester>* CurrentOccupant = M_HarvestLocationOccupants.Find(HarvestingPosition.Direction);
	if (CurrentOccupant && CurrentOccupant->IsValid() && CurrentOccupant->Get() != RequestingHarvester)
	{
		return;
	}

	M_IsHarvestLocationDirectionTaken[HarvestingPosition.Direction] = false;
	M_HarvestLocationOccupants.Remove(HarvestingPosition.Direction);
}


void UResourceComponent::SetExactAmount(const int32 NewAmount)
{
	TotalAmount = FMath::Max(0, NewAmount);
	M_OriginalTotalAmount = TotalAmount;
	bM_HasFieldAmountBonus = true;
	OnAmountChanged.Broadcast();
}

float UResourceComponent::GetFractionLeft() const
{
	if (M_OriginalTotalAmount <= 0)
	{
		return 1.f;
	}
	return FMath::Clamp(static_cast<float>(TotalAmount) / static_cast<float>(M_OriginalTotalAmount), 0.f, 1.f);
}

void UResourceComponent::ApplyFieldAmountBonus()
{
	if (bM_HasFieldAmountBonus)
	{
		return;
	}
	bM_HasFieldAmountBonus = true;
	if (TotalAmount <= 0)
	{
		return;
	}
#if RTS_WITH_MAP_TESTS
	M_AmountBeforeFieldBonus = TotalAmount;
#endif
	TotalAmount *= ResourceFieldAmountPrivate::GetFieldAmountMultiplier(ResourceType);
	if (ResourceFieldAmountPrivate::IsSmallCrystal(ResourceType, GetOwner()))
	{
		// Small crystals keep 70% of their amount (first cut to 50%, eased back to 70% after play tests).
		constexpr int32 SmallCrystalPercent = 70;
		TotalAmount = FMath::DivideAndRoundUp(TotalAmount * SmallCrystalPercent, 100);
	}
	// The depletion visuals scale with the result.
	M_OriginalTotalAmount = TotalAmount;
	OnAmountChanged.Broadcast();
}

int32 UResourceComponent::HarvestResource(const int32 MaxAmountHarvesterCapacity, const int32 YieldMultiplier)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return 0;
	}
	if (StillContainsResources())
	{
		// The standard yield of one cut, capped by what the harvester can store and by what is left.
		const int32 StandardYield = AmountPerHarvest * FMath::Max(1, YieldMultiplier);
		const int32 AmountHarvested = FMath::Max(0, FMath::Min3(StandardYield, MaxAmountHarvesterCapacity, TotalAmount));
		TotalAmount -= AmountHarvested;
		if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
		{
			NetNoteAmount();
		}
		// Before the owner callbacks: an empty resource collapses there, and its chunks must be current first.
		OnAmountChanged.Broadcast();
		if (M_ResourceOwner && IsValid(M_ResourceOwner.GetObject()))
		{
			int32 PercentageResourcesFilled = M_OriginalTotalAmount > 0
				                                        ? FMath::CeilToInt(
					                                        static_cast<float>(100 * TotalAmount /
						                                        M_OriginalTotalAmount))
				                                        : 0;
			// A partial last cut can leave less than 1% (e.g. 608 - 600). Keep the stump until empty.
			if (PercentageResourcesFilled == 0 && TotalAmount > 0
				&& ResourceFieldAmountPrivate::IsSmallCrystal(ResourceType, GetOwner()))
			{
				PercentageResourcesFilled = 1;
			}
			M_ResourceOwner->OnResourceStorageChanged(PercentageResourcesFilled, ResourceType);
			if (PercentageResourcesFilled == 0)
			{
				M_ResourceOwner->OnResourceStorageEmpty();
			}
			if constexpr (DeveloperSettings::Debugging::GHarvestResources_Compile_DebugSymbols)
			{
				DebugPercentage(PercentageResourcesFilled);
			}
		}
		return AmountHarvested;
	}
	return int32();
}

bool UResourceComponent::GetHarvestLocationClosestTo(const FVector& HarvesterLocation,
                                                     UHarvester* RequestingHarvester,
                                                     const float HarvesterRadius, FHarvestLocation& OutHarvestLocation)
{
	const TArray<EHarvestLocationDirection> VacantDirections = GetVacantDirections(RequestingHarvester);
	TArray<FHarvestLocation> PositionsFree = GenerateHarvestLocations(HarvesterRadius, VacantDirections,
	                                                                  HarvesterLocation);
	if (PositionsFree.Num() == 0)
	{
		const FString OwnerName = IsValid(GetOwner()) ? GetOwner()->GetName() : "NULL";
		RTSFunctionLibrary::ReportError(
			"Harvester Requesting harvesting location but all locations are taken on resource:"
			"\n " + OwnerName);
		return false;
	}

	PositionsFree.Sort([&HarvesterLocation](const FHarvestLocation& A, const FHarvestLocation& B) -> bool
	{
		return FVector::DistSquared(A.Location, HarvesterLocation) <
			FVector::DistSquared(B.Location, HarvesterLocation);
	});
	// Project onto the requesting harvester's own navmesh (a tank agent): the default (infantry) navmesh has nooks
	// between nav blockers, such as a radixite pool's crater, that no tank can reach.
	const ANavigationData* HarvesterNavData = GetHarvesterNavData(RequestingHarvester);
	for (auto EachPosition : PositionsFree)
	{
		if (GetHarvesterPositionProjected(EachPosition, HarvesterNavData))
		{
			OutHarvestLocation = EachPosition;
			return true;
		}
	}
	return false;
}


const ANavigationData* UResourceComponent::GetHarvesterNavData(const UHarvester* RequestingHarvester) const
{
	const APawn* HarvesterPawn = IsValid(RequestingHarvester) ? Cast<APawn>(RequestingHarvester->GetOwner()) : nullptr;
	if (not IsValid(M_NavigationSystem) || not IsValid(HarvesterPawn))
	{
		return nullptr;
	}
	return M_NavigationSystem->GetNavDataForProps(HarvesterPawn->GetNavAgentPropertiesRef(),
	                                              HarvesterPawn->GetNavAgentLocation());
}

bool UResourceComponent::GetHarvesterPositionProjected(
	FHarvestLocation& OutHarvesterPosition, const ANavigationData* HarvesterNavData) const
{
	using DeveloperSettings::GamePlay::Navigation::HarvesterPositionProjectedExtent;
	if (not IsValid(M_NavigationSystem))
	{
		return false;
	}
	FNavLocation ProjectedLocation;
	const FVector Extent = FVector(HarvesterPositionProjectedExtent, HarvesterPositionProjectedExtent,
	                               HarvesterPositionProjectedExtent);
	const FVector OriginalHarvestLocation = OutHarvesterPosition.Location;
	const bool ProjectionSuccesfull = M_NavigationSystem->ProjectPointToNavigation(
		OriginalHarvestLocation, ProjectedLocation, Extent, HarvesterNavData);
	if (ProjectionSuccesfull)
	{
		OutHarvesterPosition.Location = ProjectedLocation.Location;
		return true;
	}
	return false;
}


void UResourceComponent::DebugPercentage(const int32 PercentageLeft)
{
	const AActor* Owner = GetOwner();
	if (IsValid(Owner))
	{
		const FVector OwnerLocation = Owner->GetActorLocation();
		const FVector DebugLocation = OwnerLocation + FVector(0.f, 0.f, 400.f);
		const FString DebugMessage = "Percentage left: " + FString::FromInt(PercentageLeft);
		DrawDebugString(GetWorld(), DebugLocation, DebugMessage, nullptr, FColor::Green, 5.f, false);
	}
}

void UResourceComponent::InitializeHarvesterPositionsAsVacant(const int32 MaxHarvesters)
{
	// Setup a hierarchy so that the postions are as far away from eachother as possible.
	TArray<EHarvestLocationDirection> DirectionHierarchy = {
		EHarvestLocationDirection::North,
		EHarvestLocationDirection::South,
		EHarvestLocationDirection::West,
		EHarvestLocationDirection::East,
		EHarvestLocationDirection::NorthEast,
		EHarvestLocationDirection::SouthWest,
		EHarvestLocationDirection::NorthWest,
		EHarvestLocationDirection::SouthEast,
	};
	for (auto EachDirection : DirectionHierarchy)
	{
		if (M_IsHarvestLocationDirectionTaken.Num() >= MaxHarvesters)
		{
			break;
		}
		// Initialize as not occupied.
		M_IsHarvestLocationDirectionTaken.Add(EachDirection, false);
	}
	InitializeDirectionVectors();
}

void UResourceComponent::InitializeDirectionVectors()
{
	// Clear any existing direction vectors to avoid stale data
	M_DirectionVectors.Empty();

	// Iterate through each direction in M_IsHarvestLocationDirectionTaken
	for (const auto& EachDirectionPair : M_IsHarvestLocationDirectionTaken)
	{
		EHarvestLocationDirection Direction = EachDirectionPair.Key;

		// Skip the INVALID direction as it does not represent a usable direction
		if (Direction == EHarvestLocationDirection::INVALID)
		{
			continue;
		}

		FVector DirectionVector;

		// Determine the base vector for each direction without considering rotation
		switch (Direction)
		{
		case EHarvestLocationDirection::North:
			// Forward direction
			DirectionVector = FVector(1, 0, 0);
			break;

		case EHarvestLocationDirection::NorthEast:
			// Diagonal between forward and right
			DirectionVector = FVector(1, 1, 0).GetSafeNormal();
			break;

		case EHarvestLocationDirection::East:
			// Right direction
			DirectionVector = FVector(0, 1, 0);
			break;

		case EHarvestLocationDirection::SouthEast:
			// Diagonal between backward and right
			DirectionVector = FVector(-1, 1, 0).GetSafeNormal();
			break;

		case EHarvestLocationDirection::South:
			// Backward direction
			DirectionVector = FVector(-1, 0, 0);
			break;

		case EHarvestLocationDirection::SouthWest:
			// Diagonal between backward and left
			DirectionVector = FVector(-1, -1, 0).GetSafeNormal();
			break;

		case EHarvestLocationDirection::West:
			// Left direction
			DirectionVector = FVector(0, -1, 0);
			break;

		case EHarvestLocationDirection::NorthWest:
			// Diagonal between forward and left
			DirectionVector = FVector(1, -1, 0).GetSafeNormal();
			break;

		default:
			// Handle any unexpected enum values
			RTSFunctionLibrary::ReportError("Encountered an unknown harvester position direction!");
			continue;
		}

		// Store the calculated direction vector in the map
		M_DirectionVectors.Add(Direction, DirectionVector);
	}
}


TArray<EHarvestLocationDirection> UResourceComponent::GetVacantDirections(const UHarvester* RequestingHarvester) const
{
	TArray<EHarvestLocationDirection> VacantDirections;
	for (const auto EachDirection : M_IsHarvestLocationDirectionTaken)
	{
		const TWeakObjectPtr<UHarvester>* CurrentOccupant = M_HarvestLocationOccupants.Find(EachDirection.Key);
		const bool bHasValidOccupant = CurrentOccupant && CurrentOccupant->IsValid();
		const bool bIsOccupiedByRequester = CurrentOccupant && CurrentOccupant->Get() == RequestingHarvester;
		if (not EachDirection.Value || not bHasValidOccupant || bIsOccupiedByRequester)
		{
			VacantDirections.Add(EachDirection.Key);
		}
	}
	return VacantDirections;
}

TArray<FHarvestLocation> UResourceComponent::GenerateHarvestLocations(const float HarvesterRadius,
                                                                      const TArray<EHarvestLocationDirection>
                                                                      & PositionDirections,
                                                                      const FVector& HarvesterLocation)
{
	TArray<FHarvestLocation> Locations;
	FHarvestLocation HarvesterPosition;
	if (!IsValid(GetOwner()))
	{
		// In case things go wrong; do not nav to a zero vector.
		HarvesterPosition.Direction = EHarvestLocationDirection::INVALID;
		HarvesterPosition.Location = HarvesterLocation;
		Locations.Add(HarvesterPosition);
		return Locations;
	}
	const FVector RootResourceLocation = M_CachedOwnerLocation;

	const float TotalRadius = HarvesterRadius + M_ResourceInnerRadius;

	// Iterate through each specified direction to generate harvest positions
	for (const EHarvestLocationDirection Direction : PositionDirections)
	{
		if (M_DirectionVectors.Contains(Direction))
		{
			FVector DirectionVector = M_DirectionVectors[Direction];
			const FVector HarvestPosition = RootResourceLocation + (DirectionVector * TotalRadius);
			HarvesterPosition.Direction = Direction;
			HarvesterPosition.Location = HarvestPosition;
			Locations.Add(HarvesterPosition);
		}
		else
		{
			FString OwnerName = IsValid(GetOwner()) ? GetOwner()->GetName() : "NULL";
			FString DirectionName = Global_GetHarvestLocationDirectionAsString(Direction);
			RTSFunctionLibrary::ReportError("Direction vector not found for direction: " + DirectionName +
				"\n This should not happen as there have to be an equal amount of direction vectors"
				"saved as there are valid harveter direction postions."
				"at function GenerateHarvestPositions"
				"\n Owner of resource: " + OwnerName);
		}
	}
	if constexpr (DeveloperSettings::Debugging::GHarvestResources_Compile_DebugSymbols)
	{
		DebugGeneratedLocations(Locations);
	}
	return Locations;
}

void UResourceComponent::DebugGeneratedLocations(const TArray<FHarvestLocation>& GeneratedLocations)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (const FHarvestLocation& HarvesterPos : GeneratedLocations)
	{
		FVector DebugPosition = HarvesterPos.Location + FVector(0.0f, 0.0f, 100.0f);
		FString DirectionString = Global_GetHarvestLocationDirectionAsString(HarvesterPos.Direction);

		DrawDebugString(
			World,
			DebugPosition,
			DirectionString,
			nullptr,
			FColor::Yellow,
			5.0f,
			true
		);
	}
}


FVector UResourceComponent::GetResourceLocationNotThreadSafe()
{
	return M_CachedOwnerLocation;
}

bool UResourceComponent::IsResourceFullyOccupiedByHarvesters() const
{
	for (const auto EachHarvestDirection : M_IsHarvestLocationDirectionTaken)
	{
		const TWeakObjectPtr<UHarvester>* CurrentOccupant = M_HarvestLocationOccupants.Find(EachHarvestDirection.Key);
		const bool bHasValidOccupant = CurrentOccupant && CurrentOccupant->IsValid();
		if (not EachHarvestDirection.Value || not bHasValidOccupant)
		{
			return false;
		}
	}
	return true;
}


int32 UResourceComponent::GetCurrentHarvesters() const
{
	int32 Count = 0;
	for (const auto EachHarvestDirection : M_IsHarvestLocationDirectionTaken)
	{
		const TWeakObjectPtr<UHarvester>* CurrentOccupant = M_HarvestLocationOccupants.Find(EachHarvestDirection.Key);
		const bool bHasValidOccupant = CurrentOccupant && CurrentOccupant->IsValid();
		if (EachHarvestDirection.Value && bHasValidOccupant)
		{
			Count++;
		}
	}
	return Count;
}

void UResourceComponent::InitResourceComponent(
	const int32 MaxHarvesters,
	const float ResourceInnerRadius)
{
	if (not IsValid(GetOwner()))
	{
		RTSFunctionLibrary::ReportError("Owner is not valid in InitResourceComponent"
			"\n at function InitResourceComponent in ResourceComponent.cpp."
			"\n failed to create threadsafe position of resource.");
	}
	if (MaxHarvesters <= 0)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "MaxHarvesters",
		                                                      "InitResourceComponent", GetOwner());
		M_MaxHarvesters = 1;
	}
	else
	{
		M_MaxHarvesters = MaxHarvesters;
	}
	if (M_MaxHarvesters > 8)
	{
		RTSFunctionLibrary::ReportError("Warning, resources do not support more than 8 harvesting positions."
			"\n provided: " + FString::FromInt(M_MaxHarvesters) +
			" at function InitResourceComponent in ResourceComponent.cpp."
			"\n for resource: " + GetOwner()->GetName() +
			"\n setting to 8.");
		M_MaxHarvesters = 8;
	}
	InitializeHarvesterPositionsAsVacant(M_MaxHarvesters);

	if (ResourceInnerRadius <= 0)
	{
		RTSFunctionLibrary::ReportError("very small backupradius set; possibly not navigable; adjusting to 25");
		M_ResourceInnerRadius = 25.f;
	}
	else
	{
		M_ResourceInnerRadius = ResourceInnerRadius;
	}
}

// Called when the game starts
void UResourceComponent::BeginPlay()
{
	Super::BeginPlay();
	// The map object filters only need the resource type and owner location; they skip empty resources themselves.
	RegisterWithMapObjectFilters();

	if(not IsValid(GetOwner()))
	{
		RTSFunctionLibrary::ReportError("Resource Owner Invalid?!"
								  "\n Component: " + GetName());
		return;
	}

	bool bIsInitialised = true;
	if (ResourceType == ERTSResourceType::Resource_None)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "ResourceType",
		                                                      "BeginPlay", GetOwner());
		bIsInitialised = false;
	}
	if (AmountPerHarvest <= 0)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "AmountPerHarvest",
		                                                      "BeginPlay", GetOwner());
		AmountPerHarvest = 1;
		bIsInitialised = false;
	}
	if (TotalAmount <= 0)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "TotalAmount",
		                                                      "BeginPlay", GetOwner());
		M_OriginalTotalAmount = TotalAmount;
		bIsInitialised = false;
	}
	else
	{
		// The owner applies the field bonus after its Blueprint BeginPlay (ApplyFieldAmountBonus).
		M_OriginalTotalAmount = TotalAmount;
	}
	if (GatherType == EGatherType::Gather_None)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "GatherType",
		                                                      "BeginPlay", GetOwner());
		bIsInitialised = false;
	}
	if (AActor* Owner = GetOwner())
	{
		M_ResourceOwner.SetInterface(Cast<IResourceStorageOwner>(Owner));
		M_ResourceOwner.SetObject(GetOwner());
		if (!IsValid(M_ResourceOwner.GetObject()))
		{
			RTSFunctionLibrary::ReportFailedCastError("Owner", "IResourceStorageOwner",
			                                          "BeginPlay");
			bIsInitialised = false;
		}
	}
	else
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "Owner",
		                                                  "BeginPlay");
		bIsInitialised = false;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		M_CachedOwnerLocation = GetOwnerLocation(FVector::ZeroVector);
		return;
	}
	if (bIsInitialised)
	{
		RegisterWithGameResourceManager();
	}
	if (UWorld* World = GetWorld())
	{
		M_NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	}
	if (not IsValid(M_NavigationSystem))
	{
		RTSFunctionLibrary::ReportError("Navigation system not found in ResourceComponent.cpp"
			"\n at function BeginPlay in ResourceComponent.cpp.");
	}
	// Make sure this is done AFTER the navigation system is set.
	M_CachedOwnerLocation = GetOwnerLocation(FVector::ZeroVector); 
	
}

void UResourceComponent::RegisterWithGameResourceManager()
{
	if (const UWorld* World = GetWorld())
	{
		if (AGameStateBase* GameStateBase = World->GetGameState())
		{
			if (const ACPPGameState* CPPGameState = Cast<ACPPGameState>(GameStateBase))
			{
				if (UGameResourceManager* GameResourceManager = CPPGameState->GetGameResourceManager())
				{
					GameResourceManager->RegisterMapResource(this, true);
				}
				else
				{
					RTSFunctionLibrary::ReportNullErrorInitialisation(this, "GameResourceManager",
					                                                  "RegisterWithGameResourceManager");
				}
			}
			else
			{
				RTSFunctionLibrary::ReportFailedCastError("GameStateBase", "CPPGameState",
				                                          "RegisterWithGameResourceManager");
			}
		}
		else
		{
			RTSFunctionLibrary::ReportNullErrorInitialisation(this, "GameStateBase",
			                                                  "RegisterWithGameResourceManager");
		}
	}
}

void UResourceComponent::RegisterWithMapObjectFilters()
{
	// Only stored for the tactical map's discovered resource filters; nothing runs while they are off.
	const UWorld* const World = GetWorld();
	URTSMapObjectFilterSubsystem* const MapObjectFilters = IsValid(World)
		                                                       ? World->GetSubsystem<URTSMapObjectFilterSubsystem>()
		                                                       : nullptr;
	if (IsValid(MapObjectFilters))
	{
		MapObjectFilters->RegisterResource(*this);
	}
}

FVector UResourceComponent::GetOwnerLocation(const FVector& FallBackLocation) const
{
	const AActor* Owner = GetOwner();
	if (IsValid(Owner))
	{

		return Owner->GetActorLocation();
	}
	RTSFunctionLibrary::ReportNullErrorInitialisation(this, "Owner",
	                                                  "GetOwnerLocation");
	return FallBackLocation;
}
