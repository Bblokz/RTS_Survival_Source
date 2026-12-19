// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerResourceSafetyNetSubsystem.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/EconomyAndOwnership.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "BuildingFreeDropSpots.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/GA_ResourceDrop.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

FPlayerResourceSafetyNetSeat& UPlayerResourceSafetyNetSubsystem::SeatFor(const uint8 Player)
{
	return Player == FRTSMatchSlots::Guest ? M_Guest : M_Host;
}

UPlayerResourceSafetyNetSubsystem* UPlayerResourceSafetyNetSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	return IsValid(World) ? World->GetSubsystem<UPlayerResourceSafetyNetSubsystem>() : nullptr;
}

void UPlayerResourceSafetyNetSubsystem::StartSafetyNet(const FPlayerResourceSafetyNetSettings& Settings,
                                                       UMissionBase* StartedBy)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// A client watches no resources and drops no crates: the host's safety net does, and its crates are shown here.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	if (Settings.RequiredPurchases.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Player resource safety net started without required purchases; it does "
			"nothing.");
		return;
	}
	M_Settings = Settings;
	M_StartedBy = StartedBy;
	if (not CacheDropSettings())
	{
		return;
	}
	bM_IsWatching = true;
	bM_ReportedMissingCosts = false;
	M_Host.ShortfallStartWorldSeconds = -1.f;
	M_Guest.ShortfallStartWorldSeconds = -1.f;
	World->GetTimerManager().SetTimer(M_CheckTimer, this, &UPlayerResourceSafetyNetSubsystem::CheckResources,
	                                  M_Settings.CheckIntervalSeconds, true);
}

void UPlayerResourceSafetyNetSubsystem::StopSafetyNet()
{
	bM_IsWatching = false;
	M_StartedBy.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimer);
	}
}

int32 UPlayerResourceSafetyNetSubsystem::GetOutstandingCrateCount() const
{
	return CountCrates(M_Host) + (FRTSPlayers::HasMatchRoles() ? CountCrates(M_Guest) : 0);
}

int32 UPlayerResourceSafetyNetSubsystem::CountCrates(const FPlayerResourceSafetyNetSeat& Seat)
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AParachutedResourcePayload>& Falling : Seat.FallingCrates)
	{
		Count += Falling.IsValid() ? 1 : 0;
	}
	for (const TWeakObjectPtr<ASupplyCratePickup>& Landed : Seat.LandedCrates)
	{
		Count += Landed.IsValid() ? 1 : 0;
	}
	return Count;
}

TMap<ERTSResourceType, int32> UPlayerResourceSafetyNetSubsystem::GetRequiredResources() const
{
	return RequiredForPlayer(FRTSPlayerStates::GetLocalPlayer(this));
}

TMap<ERTSResourceType, int32> UPlayerResourceSafetyNetSubsystem::RequiredForPlayer(const uint8 Player) const
{
	TMap<ERTSResourceType, int32> Required;
	for (const FPlayerResourceSafetyNetPurchase& Purchase : M_Settings.RequiredPurchases)
	{
		if (GetIsPurchaseOwned(Player, Purchase))
		{
			continue;
		}
		const auto Costs = GetPurchaseCost(Player, Purchase);
		for (const TPair<ERTSResourceType, int32>& Cost : Costs)
		{
			int32& Needed = Required.FindOrAdd(Cost.Key);
			Needed = FMath::Max(Needed, Cost.Value);
		}
	}
	return Required;
}

void UPlayerResourceSafetyNetSubsystem::Deinitialize()
{
	StopSafetyNet();
	Super::Deinitialize();
}

void UPlayerResourceSafetyNetSubsystem::CheckResources()
{
	if (GetShouldStop())
	{
		StopSafetyNet();
		return;
	}
	bool bStillNeeded = false;
	RTSEconomyAndOwnership::ForEachHuman([this, &bStillNeeded](const uint8 Player)
	{
		if (bM_IsWatching)
		{
			bStillNeeded |= CheckPlayerResources(Player);
		}
	});
	if (not bStillNeeded)
	{
		StopSafetyNet();
	}
}

bool UPlayerResourceSafetyNetSubsystem::CheckPlayerResources(const uint8 Player)
{
	FPlayerResourceSafetyNetSeat& Seat = SeatFor(Player);
	// Nothing can be bought before the HQ stands, so being broke before that is not a shortfall.
	if (not GetIsPlayerHQStanding(Player))
	{
		Seat.ShortfallStartWorldSeconds = -1.f;
		return true;
	}
	if (not GetHasUnownedPurchase(Player))
	{
		Seat.ShortfallStartWorldSeconds = -1.f;
		// Every required purchase is owned: the tutorial no longer depends on the player's money.
		return false;
	}
	const TMap<ERTSResourceType, int32> Required = RequiredForPlayer(Player);
	if (Required.IsEmpty())
	{
		if (not bM_ReportedMissingCosts)
		{
			bM_ReportedMissingCosts = true;
			RTSFunctionLibrary::ReportError("Player resource safety net: a required purchase is not owned but has no "
				"valid cost; no crates can be sized.");
		}
		return true;
	}
	const bool bIsShort = not GetShortfall(Player, Required).IsEmpty();
	const float Now = bIsShort ? GetWorldSeconds() : 0.f;
	if (not Seat.HasSustainedShortfall(bIsShort, Now, M_Settings.ShortfallSeconds))
	{
		return true;
	}
	if (CountCrates(Seat) > 0 || not Seat.CanDrop(Now, M_Settings))
	{
		return true;
	}
	SendDrop(Player, Required);
	return true;
}

bool UPlayerResourceSafetyNetSubsystem::GetShouldStop() const
{
	// A mission that completes or fails stops the net itself (UMissionBase::StopPlayerResourceSafetyNetIfOwner).
	return not M_StartedBy.IsValid();
}

bool UPlayerResourceSafetyNetSubsystem::GetHasUnownedPurchase(const uint8 Player) const
{
	return M_Settings.RequiredPurchases.ContainsByPredicate([this, Player](const FPlayerResourceSafetyNetPurchase& Purchase)
	{
		return not GetIsPurchaseOwned(Player, Purchase);
	});
}

bool UPlayerResourceSafetyNetSubsystem::GetIsPlayerHQStanding(const uint8 Player) const
{
	ANomadicVehicle* HQ = FRTSPlayers::HasMatchRoles()
		? FRTSControllerBinding::Headquarters(this, Player) : FRTS_Statics::GetPlayerHq(this);
	return RTSFunctionLibrary::RTSIsValid(HQ) && HQ->GetNomadicStatus() == ENomadStatus::Building;
}

bool UPlayerResourceSafetyNetSubsystem::GetIsPurchaseOwned(const uint8 Player, const FPlayerResourceSafetyNetPurchase& Purchase) const
{
	if (not Purchase.bIsBuildingExpansion)
	{
		return GetIsUnitOwned(Player, Purchase.Unit);
	}
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	return IsValid(UnitManager) && UnitManager->GetPlayerBxpTotalCountOfTypes(
		Player, {Purchase.BuildingExpansion}) > 0;
}

bool UPlayerResourceSafetyNetSubsystem::GetIsUnitOwned(const uint8 Player, const FTrainingOption& Unit) const
{
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(UnitManager))
	{
		return false;
	}
	if (Unit.UnitType == EAllUnitType::UNType_Squad)
	{
		return UnitManager->GetPlayerSquadCountOfTypes(Player,
		                                               {static_cast<ESquadSubtype>(Unit.SubtypeValue)}) > 0;
	}
	// Nomadics (trucks and buildings) are told apart by class and nomadic subtype, as GetPlayerNomadicsOfType does;
	// a harvester is trained as a tank option but may register as a harvester, so other vehicles match on the tank
	// subtype whatever their unit type.
	const bool bWantsNomadic = Unit.UnitType == EAllUnitType::UNType_Nomadic;
	for (const ATankMaster* Tank : UnitManager->GetTanksOfPlayerView(Player))
	{
		const URTSComponent* RTSComponent = IsValid(Tank) ? Tank->GetRTSComponent() : nullptr;
		if (not IsValid(RTSComponent) || Tank->IsA<ANomadicVehicle>() != bWantsNomadic)
		{
			continue;
		}
		const uint8 Subtype = bWantsNomadic
			                      ? static_cast<uint8>(RTSComponent->GetSubtypeAsNomadicSubtype())
			                      : static_cast<uint8>(RTSComponent->GetSubtypeAsTankSubtype());
		if (Subtype == Unit.SubtypeValue)
		{
			return true;
		}
	}
	return false;
}

TMap<ERTSResourceType, int32> UPlayerResourceSafetyNetSubsystem::GetPurchaseCost(const uint8 Player,
	const FPlayerResourceSafetyNetPurchase& Purchase) const
{
	bool bIsValidCost = false;
	if (FRTSPlayers::HasMatchRoles())
	{
		const FTrainingOption Option = Purchase.bIsBuildingExpansion
			? FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Purchase.BuildingExpansion))
			: Purchase.Unit;
		const auto* const Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(this, Player);
		return IsValid(Wallet) ? Wallet->GetResourceCostsOfTrainingOption(Option, bIsValidCost)
			: TMap<ERTSResourceType, int32>();
	}
	if (Purchase.bIsBuildingExpansion)
	{
		const FBxpData BxpData = FRTS_Statics::BP_GetPlayerBxpData(Purchase.BuildingExpansion, this, bIsValidCost);
		return bIsValidCost ? BxpData.Cost.ResourceCosts : TMap<ERTSResourceType, int32>();
	}
	TMap<ERTSResourceType, int32> Cost = FRTS_Statics::GetResourceCostsOfTrainingOption(Purchase.Unit, bIsValidCost,
		this);
	return bIsValidCost ? Cost : TMap<ERTSResourceType, int32>();
}

TMap<ERTSResourceType, int32> UPlayerResourceSafetyNetSubsystem::GetShortfall(const uint8 Player,
	const TMap<ERTSResourceType, int32>& Required) const
{
	TMap<ERTSResourceType, int32> Shortfall;
	const UPlayerResourceManager* ResourceManager = FRTSPlayers::HasMatchRoles()
		? FRTSPlayerStates::GetResourceManagerOfPlayer(this, Player) : FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(ResourceManager))
	{
		return Shortfall;
	}
	for (const TPair<ERTSResourceType, int32>& Need : Required)
	{
		const int32 Missing = Need.Value - ResourceManager->GetResourceAmount(Need.Key);
		if (Missing > 0)
		{
			Shortfall.Add(Need.Key, Missing);
		}
	}
	return Shortfall;
}

bool FPlayerResourceSafetyNetSeat::HasSustainedShortfall(const bool bIsShort, const float Now, const float Duration)
{
	if (not bIsShort)
	{
		ShortfallStartWorldSeconds = -1.f;
		return false;
	}
	if (ShortfallStartWorldSeconds < 0.f)
	{
		ShortfallStartWorldSeconds = Now;
	}
	return Now - ShortfallStartWorldSeconds >= Duration;
}

bool FPlayerResourceSafetyNetSeat::CanDrop(const float Now, const FPlayerResourceSafetyNetSettings& Settings) const
{
	return DropCount < Settings.MaxDrops && (LastDropWorldSeconds < 0.f
		|| Now - LastDropWorldSeconds >= Settings.MinSecondsBetweenDrops);
}

bool UPlayerResourceSafetyNetSubsystem::CacheDropSettings()
{
	const URTSGlobalAbilitySettings* AbilitySettings = GetDefault<URTSGlobalAbilitySettings>();
	UGlobalAbilitySetDataAsset* AbilitySet = IsValid(AbilitySettings)
		                                         ? AbilitySettings->GlobalAbilityDataAsset.LoadSynchronous()
		                                         : nullptr;
	const UGA_ResourceDrop* SupplyDrop = IsValid(AbilitySet)
		                                     ? Cast<UGA_ResourceDrop>(
			                                     AbilitySet->GetGLobalAbilityForTypeAsCopyFromTemplate(
				                                     M_Settings.SupplyDropAbility))
		                                     : nullptr;
	if (not IsValid(SupplyDrop))
	{
		RTSFunctionLibrary::ReportError("Player resource safety net: " + UEnum::GetValueAsString(
			M_Settings.SupplyDropAbility) + " is not a resource drop ability in the global ability data asset; "
			"the safety net does not start.");
		return false;
	}
	M_DropSettings = SupplyDrop->GetResourceDropSettings();
	M_DropSettings.PayloadKind = EResourceDropPayloadKind::Pickup;
	M_DropSettings.PickupSettings = M_Settings.CrateLooks;
	return true;
}

TMap<ERTSResourceType, int32> UPlayerResourceSafetyNetSubsystem::BuildCrateContents(const uint8 Player,
	const TMap<ERTSResourceType, int32>& Required) const
{
	TMap<ERTSResourceType, int32> PerCrate;
	const UPlayerResourceManager* ResourceManager = FRTSPlayers::HasMatchRoles()
		? FRTSPlayerStates::GetResourceManagerOfPlayer(this, Player) : FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(ResourceManager))
	{
		return PerCrate;
	}
	const int32 Crates = FMath::Max(1, M_Settings.CratesPerDrop);
	const int32 RoundTo = FMath::Max(1, M_Settings.RoundCrateContentsTo);
	for (const TPair<ERTSResourceType, int32>& Need : Required)
	{
		const int32 Target = FMath::CeilToInt(static_cast<float>(Need.Value) * (1.f + M_Settings.ExtraFraction));
		const int32 TopUp = Target - ResourceManager->GetResourceAmount(Need.Key);
		if (TopUp <= 0)
		{
			continue;
		}
		const int32 Share = FMath::DivideAndRoundUp(TopUp, Crates);
		PerCrate.Add(Need.Key, FMath::DivideAndRoundUp(Share, RoundTo) * RoundTo);
	}
	return PerCrate;
}

void UPlayerResourceSafetyNetSubsystem::SendDrop(const uint8 Player, const TMap<ERTSResourceType, int32>& Required)
{
	UWorld* World = GetWorld();
	const ANomadicVehicle* HQ = FRTSPlayers::HasMatchRoles()
		? FRTSControllerBinding::Headquarters(this, Player) : FRTS_Statics::GetPlayerHq(this);
	if (not IsValid(World) || not IsValid(HQ))
	{
		return;
	}
	M_DropSettings.PickupSettings.ResourcesPerPickup = BuildCrateContents(Player, Required);
	if (M_DropSettings.PickupSettings.ResourcesPerPickup.IsEmpty())
	{
		return;
	}
	const FVector Anchor = HQ->GetActorLocation() + FVector(M_Settings.DropOffsetFromHQ.X,
	                                                        M_Settings.DropOffsetFromHQ.Y, 0.f);
	TArray<FVector> Spots;
	for (int32 CrateIndex = 0; CrateIndex < M_Settings.CratesPerDrop; ++CrateIndex)
	{
		const auto GetIsFarFromOtherCrates = [&Spots, this](const FVector& Candidate)
		{
			return not Spots.ContainsByPredicate([&Candidate, this](const FVector& Taken)
			{
				return FVector::Dist2D(Candidate, Taken) < M_Settings.CrateSpacing;
			});
		};
		FVector Spot;
		if (FBuildingFreeDropSpots::FindBuildingFreeSpot(this, Anchor, M_Settings.CrateBuildingClearance,
		                                                 GetIsFarFromOtherCrates, Spot)
			&& SpawnFallingCrate(Player, *World, Spot))
		{
			Spots.Add(Spot);
		}
	}
	if (Spots.IsEmpty())
	{
		RTSFunctionLibrary::ReportError("Player resource safety net found no spot clear of buildings near the HQ; "
			"no crates were dropped.");
		return;
	}
	FPlayerResourceSafetyNetSeat& Seat = SeatFor(Player);
	++Seat.DropCount;
	Seat.LastDropWorldSeconds = GetWorldSeconds();
	Seat.ShortfallStartWorldSeconds = -1.f;
	FVector Centre = FVector::ZeroVector;
	for (const FVector& Spot : Spots)
	{
		Centre += Spot / static_cast<float>(Spots.Num());
	}
	M_LastDropLocation = Centre;
	OnDropSent.Broadcast(Centre);
	RTSFunctionLibrary::PrintString(FString::Printf(TEXT("Resource safety net: %d supply crates dropped (drop %d)"),
	                                                Spots.Num(), Seat.DropCount));
}

bool UPlayerResourceSafetyNetSubsystem::SpawnFallingCrate(const uint8 Player, UWorld& World, const FVector& GroundLocation)
{
	const FVector ReleaseLocation = GroundLocation + FVector(0.f, 0.f, M_Settings.ReleaseHeight);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AParachutedResourcePayload* Crate = World.SpawnActor<AParachutedResourcePayload>(
		AParachutedResourcePayload::StaticClass(), FTransform(ReleaseLocation), SpawnParameters);
	if (not IsValid(Crate))
	{
		return false;
	}
	Crate->OnPayloadLanded.AddUObject(this, &UPlayerResourceSafetyNetSubsystem::OnCrateLanded, Player);
	Crate->StartFall(ReleaseLocation, GroundLocation, ASupplyCratePickup::StaticClass(), M_DropSettings);
	SeatFor(Player).FallingCrates.Add(Crate);
	return true;
}

void UPlayerResourceSafetyNetSubsystem::OnCrateLanded(AParachutedResourcePayload* Payload, AActor* SpawnedResource,
                                                       const uint8 Player)
{
	FPlayerResourceSafetyNetSeat& Seat = SeatFor(Player);
	Seat.FallingCrates.RemoveAll([Payload](const TWeakObjectPtr<AParachutedResourcePayload>& Falling)
	{
		return not Falling.IsValid() || Falling.Get() == Payload;
	});
	Seat.LandedCrates.RemoveAll([](const TWeakObjectPtr<ASupplyCratePickup>& Landed)
	{
		return not Landed.IsValid();
	});
	if (ASupplyCratePickup* Crate = Cast<ASupplyCratePickup>(SpawnedResource))
	{
		Seat.LandedCrates.Add(Crate);
	}
}

float UPlayerResourceSafetyNetSubsystem::GetWorldSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}
