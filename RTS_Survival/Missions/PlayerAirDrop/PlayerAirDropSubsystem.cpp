// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlayerAirDropSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAirDelivery.h"

#include "Engine/World.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftDrop/GA_AircraftDrop.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GliderDrop/GA_GliderTankDrop.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/GA_Paratroopers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace
{
	UGlobalAbilitySetDataAsset* GetAbilitySet()
	{
		const URTSGlobalAbilitySettings* Settings = GetDefault<URTSGlobalAbilitySettings>();
		return IsValid(Settings) ? Settings->GlobalAbilityDataAsset.LoadSynchronous() : nullptr;
	}
}

UPlayerAirDropSubsystem* UPlayerAirDropSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	return IsValid(World) ? World->GetSubsystem<UPlayerAirDropSubsystem>() : nullptr;
}

bool UPlayerAirDropSubsystem::DeliverPlayerUnitsByAir(const FVector& LandingPoint, const FPlayerAirDropPayload& Payload)
{
	UGlobalAbilitiesManager* Manager = nullptr;
	const TArray<UGlobalAbility*> Abilities = CreatePayloadAbilities(Payload, Manager);
	LaunchAbilities(Abilities, Manager, LandingPoint, Payload.OwningPlayer);
	return not Abilities.IsEmpty();
}

bool UPlayerAirDropSubsystem::DeliverPlayerUnitsByAirThen(const FVector& LandingPoint,
                                                          const FPlayerAirDropPayload& Payload,
                                                          TFunction<void()> OnDelivered,
                                                          TFunction<void(AActor*)> OnUnitDown)
{
	UGlobalAbilitiesManager* Manager = nullptr;
	const TArray<UGlobalAbility*> Abilities = CreatePayloadAbilities(Payload, Manager);
	if (Abilities.IsEmpty())
	{
		return false;
	}
	// Registered before launch: an ability that cannot fly ends inside ExecuteAbilityAtLocation.
	FPendingAirDropDelivery& Delivery = M_PendingDeliveries.AddDefaulted_GetRef();
	for (UGlobalAbility* Ability : Abilities)
	{
		Delivery.AbilitiesInFlight.Add(Ability);
		if (OnUnitDown)
		{
			ReportUnitsOf(*Ability, OnUnitDown);
		}
	}
	Delivery.OnDelivered = MoveTemp(OnDelivered);
	LaunchAbilities(Abilities, Manager, LandingPoint, Payload.OwningPlayer);
	return true;
}

void UPlayerAirDropSubsystem::ReportUnitsOf(UGlobalAbility& Ability, const TFunction<void(AActor*)>& OnUnitDown)
{
	if (UGA_AircraftDrop* CargoPlane = Cast<UGA_AircraftDrop>(&Ability))
	{
		CargoPlane->OnUnitReleased.AddLambda([OnUnitDown](UGA_AircraftDrop*, AActor* Unit) { OnUnitDown(Unit); });
	}
	if (UGA_Paratroopers* Parachute = Cast<UGA_Paratroopers>(&Ability))
	{
		Parachute->OnSquadLanded.AddLambda([OnUnitDown](ASquadController* Squad) { OnUnitDown(Squad); });
	}
}

TArray<UGlobalAbility*> UPlayerAirDropSubsystem::CreatePayloadAbilities(const FPlayerAirDropPayload& Payload,
                                                                         UGlobalAbilitiesManager*& OutManager) const
{
	TArray<UGlobalAbility*> Abilities;
	if (Payload.GetIsEmpty())
	{
		RTSFunctionLibrary::ReportError("DeliverPlayerUnitsByAir got an empty payload.");
		return Abilities;
	}
	OutManager = GlobalAirDelivery::Manager(GetWorld(), Payload.OwningPlayer);
	if (not IsValid(OutManager))
	{
		RTSFunctionLibrary::ReportError("DeliverPlayerUnitsByAir: the player has no global ability manager.");
		return Abilities;
	}
	const bool bCargoPlaneCarriesSquads = not Payload.bParachuteSquads;
	if (not Payload.Vehicles.IsEmpty() || (bCargoPlaneCarriesSquads && not Payload.Squads.IsEmpty()))
	{
		if (UGlobalAbility* CargoPlane = CreateCargoPlaneCopy(Payload))
		{
			Abilities.Add(CargoPlane);
		}
	}
	if (Payload.bParachuteSquads && not Payload.Squads.IsEmpty())
	{
		if (UGlobalAbility* Parachute = CreateParachuteCopy(Payload))
		{
			Abilities.Add(Parachute);
		}
	}
	return Abilities;
}

void UPlayerAirDropSubsystem::LaunchAbilities(const TArray<UGlobalAbility*>& Abilities,
                                              UGlobalAbilitiesManager* Manager, const FVector& LandingPoint,
                                              const int32 OwningPlayer)
{
	for (UGlobalAbility* Ability : Abilities)
	{
		StartRunningAbility(Ability, Manager, OwningPlayer);
		Ability->ExecuteAbilityAtLocation(LandingPoint);
	}
}

bool UPlayerAirDropSubsystem::DeliverPlayerTankByGlider(const FVector& StopLocation, const EGlobalAbility GliderAbility,
                                                        const bool bUseFixedApproach, const float ApproachFromYaw,
                                                        const int32 OwningPlayer)
{
	UGlobalAbilitiesManager* Manager = GlobalAirDelivery::Manager(GetWorld(), OwningPlayer);
	if (not IsValid(Manager))
	{
		RTSFunctionLibrary::ReportError("DeliverPlayerTankByGlider: the player has no global ability manager.");
		return false;
	}
	UGlobalAbilitySetDataAsset* AbilitySet = GetAbilitySet();
	UGA_GliderTankDrop* Glider = IsValid(AbilitySet)
		                             ? Cast<UGA_GliderTankDrop>(
			                             AbilitySet->GetGLobalAbilityForTypeAsCopyFromTemplate(GliderAbility))
		                             : nullptr;
	if (not IsValid(Glider))
	{
		RTSFunctionLibrary::ReportError("Player glider drop: " + UEnum::GetValueAsString(GliderAbility) +
			" is not a glider tank drop ability in the global ability data asset.");
		return false;
	}
	StartRunningAbility(Glider, Manager, OwningPlayer);
	if (bUseFixedApproach)
	{
		Glider->ExecuteFromDirection(StopLocation, FRotator(0.f, ApproachFromYaw, 0.f).Vector());
	}
	else
	{
		Glider->ExecuteAbilityAtLocation(StopLocation);
	}
	return true;
}

void UPlayerAirDropSubsystem::StartRunningAbility(UGlobalAbility* Ability, UGlobalAbilitiesManager* Manager,
                                                 const int32 OwningPlayer)
{
	ACPPController* PlayerController = Cast<ACPPController>(Manager->GetOwner());
	M_RunningAbilities.Add(Ability);
	Ability->OnGlobalAbilityEnded.AddUObject(this, &UPlayerAirDropSubsystem::HandleAbilityEnded);
	Ability->InitGlobalAbility(GlobalAirDelivery::Recipient(OwningPlayer, FRTSPlayers::HasMatchRoles()),
	                           Manager, PlayerController);
}

UGlobalAbility* UPlayerAirDropSubsystem::CreateCargoPlaneCopy(const FPlayerAirDropPayload& Payload) const
{
	UGlobalAbilitySetDataAsset* AbilitySet = GetAbilitySet();
	UGA_AircraftDrop* Copy = IsValid(AbilitySet)
		                         ? Cast<UGA_AircraftDrop>(
			                         AbilitySet->GetGLobalAbilityForTypeAsCopyFromTemplate(Payload.CargoPlaneAbility))
		                         : nullptr;
	if (not IsValid(Copy))
	{
		RTSFunctionLibrary::ReportError("Player air drop: " + UEnum::GetValueAsString(Payload.CargoPlaneAbility) +
			" is not an aircraft drop ability in the global ability data asset.");
		return nullptr;
	}
	const TArray<ESquadSubtype> CargoSquads = Payload.bParachuteSquads ? TArray<ESquadSubtype>() : Payload.Squads;
	Copy->SetDropPayload(Payload.Vehicles, CargoSquads);
	Copy->SetDropPayloadClassOverrides(Payload.VehicleClassOverrides);
	Copy->SetBuildingClearanceRadius(Payload.BuildingClearanceRadius);
	return Copy;
}

UGlobalAbility* UPlayerAirDropSubsystem::CreateParachuteCopy(const FPlayerAirDropPayload& Payload) const
{
	UGlobalAbilitySetDataAsset* AbilitySet = GetAbilitySet();
	UGA_Paratroopers* Copy = IsValid(AbilitySet)
		                         ? Cast<UGA_Paratroopers>(
			                         AbilitySet->GetGLobalAbilityForTypeAsCopyFromTemplate(Payload.ParachuteAbility))
		                         : nullptr;
	if (not IsValid(Copy))
	{
		RTSFunctionLibrary::ReportError("Player air drop: " + UEnum::GetValueAsString(Payload.ParachuteAbility) +
			" is not a paratrooper ability in the global ability data asset.");
		return nullptr;
	}
	Copy->SetCinematicSquadSubtypes(Payload.Squads);
	return Copy;
}

void UPlayerAirDropSubsystem::HandleAbilityEnded(UGlobalAbility* Ability)
{
	M_RunningAbilities.Remove(Ability);
	RunFinishedDeliveries(Ability);
}

void UPlayerAirDropSubsystem::RunFinishedDeliveries(const UGlobalAbility* EndedAbility)
{
	// Collected first: a callback may start a new delivery, which adds to M_PendingDeliveries.
	TArray<TFunction<void()>> FinishedCallbacks;
	for (int32 DeliveryIndex = M_PendingDeliveries.Num() - 1; DeliveryIndex >= 0; --DeliveryIndex)
	{
		FPendingAirDropDelivery& Delivery = M_PendingDeliveries[DeliveryIndex];
		Delivery.AbilitiesInFlight.RemoveAll([EndedAbility](const TWeakObjectPtr<UGlobalAbility>& InFlight)
		{
			return not InFlight.IsValid() || InFlight.Get() == EndedAbility;
		});
		if (not Delivery.AbilitiesInFlight.IsEmpty())
		{
			continue;
		}
		FinishedCallbacks.Add(MoveTemp(Delivery.OnDelivered));
		M_PendingDeliveries.RemoveAt(DeliveryIndex);
	}
	for (const TFunction<void()>& OnDelivered : FinishedCallbacks)
	{
		if (OnDelivered)
		{
			OnDelivered();
		}
	}
}
