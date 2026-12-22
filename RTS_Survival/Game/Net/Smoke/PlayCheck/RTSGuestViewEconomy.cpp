#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/EnergyComponent/EnergyComp.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSale.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/ResourceConverter/ResourceConverterComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSGuestViewEconomy
{
	constexpr auto Cargo = ERTSResourceType::Resource_Radixite;

	bool SellFixture(AActor* const Target, const uint8 Player)
	{
		if (not IsValid(Target) || FRTSPlayers::GetOwningPlayerOfActor(Target) != Player
			|| FRTSOrderSale::Seller(Target) != Player || not IsValid(FRTSOrderSale::Manager(Target)))
		{
			return false;
		}
		// Mirror the executor's single-target scope. Local control alone would reject the guest's own sale.
		TGuardValue<AActor*> SaleGuard(FRTSOrderSale::Verified, Target);
		FRTSSellQuote Quote;
		return RTSSellRules::ExecuteSale(Target, Quote);
	}

	bool Complete(ABuildingExpansion* const Building, const uint8 Player, const FVector& Spot)
	{
		auto* const Identity = IsValid(Building) ? Building->GetRTSComponent() : nullptr;
		if (not IsValid(Identity))
		{
			return false;
		}
		if (Identity->GetOwningPlayer() != Player)
		{
			Identity->SetOwningPlayerRuntime(Player);
		}
		if (Identity->GetOwningPlayer() != Player)
		{
			return false;
		}
		// Follow the field-defense trainer so sale has both a completed structure and a paid price.
		constexpr int32 Paid = 200;
		Building->StartFieldDefenseConstruction(Spot, FRotator::ZeroRotator);
		Building->SetPaidFieldDefenseCost({{Cargo, Paid}});
		Building->FinishFieldDefenseConstruction();
		return IsValid(Building) && Building->GetStatus() == EBuildingExpansionStatus::BXS_Built;
	}

	bool FillStores(UWorld& World, const uint8 Player)
	{
		bool bFound = false;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			auto* const Store = It->FindComponentByClass<UResourceDropOff>();
			if (not IsValid(Store) || Store->GetOwningPlayer() != Player || not Store->GetIsDropOffActive()
				|| not Store->GetAcceptsHarvesterCargo(Cargo) || not Store->GetResourcesSupported().Contains(Cargo))
			{
				continue;
			}
			const int32 Space = Store->GetDropOffCapacity(Cargo);
			if (Space > 0)
			{
				Store->DropOffResources(Cargo, Space);
			}
			bFound = true;
			if (not Store->GetIsStorageFullForResource(Cargo))
			{
				return false;
			}
		}
		return bFound;
	}

	bool PrepareRecipe(UPlayerResourceManager& Wallet, const UResourceConverterComponent& Machine)
	{
		// The recipe is Blueprint data. A full destination suppresses the tick just like a missing input.
		const auto* const Property = FindFProperty<FStructProperty>(Machine.GetClass(), TEXT("M_Settings"));
		if (not Property || Property->Struct != FResourceConverterSettings::StaticStruct())
		{
			return false;
		}
		const auto* const Settings = Property->ContainerPtrToValuePtr<FResourceConverterSettings>(&Machine);
		const auto Deltas = Settings->Tick.ResourceDeltas;
		for (const auto& Delta : Deltas)
		{
			const int32 Amount = Wallet.GetResourceAmount(Delta.Key);
			const int32 Capacity = Wallet.GetResourceStorage(Delta.Key);
			const int64 After = int64(Amount) + Delta.Value;
			if (FMath::Abs(int64(Delta.Value)) > Capacity)
			{
				return false;
			}
			if (After < 0 && not Wallet.AddResource(Delta.Key, int32(-After)))
			{
				return false;
			}
			if (After > Capacity && not Wallet.PayForCosts({{Delta.Key, int32(After - Capacity)}}))
			{
				return false;
			}
		}
		return not Deltas.IsEmpty();
	}
}

bool FGuestViewSeat::Expansion(UWorld& World, const EUnit Key, const EBuildingExpansionType Type)
{
	if (Units.Contains(Key))
	{
		if (Failed(Key))
		{
			Finish(false, TEXT("expansion_failed"));
			return false;
		}
		return ReadyAt.Contains(Key) && World.GetTimeSeconds() >= ReadyAt.FindRef(Key);
	}
	auto* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	FVector Spot;
	if (not IsValid(Spawner) || not Ground(World, Key, Spot))
	{
		Finish(false, TEXT("no_expansion_ground"));
		return false;
	}
	const TWeakObjectPtr<URTSGuestViewPlayCheck> Check(World.GetSubsystem<URTSGuestViewPlayCheck>());
	Units.Add(Key);
	const bool bAsked = Spawner->AsyncSpawnFieldDefenseExpansion(Type,
		[Check, Key, Spot, SeatId = Player](ABuildingExpansion* Building)
		{
			if (not Check.IsValid())
			{
				return;
			}
			const bool bBuilt = RTSGuestViewEconomy::Complete(Building, SeatId, Spot);
			if (Check.IsValid())
			{
				Check->Seat(SeatId).Remember(Key, bBuilt ? Building : nullptr);
			}
		});
	if (not bAsked)
	{
		Remember(Key, nullptr);
		Finish(false, TEXT("expansion_refused"));
	}
	return false;
}

bool FGuestViewSeat::Deploy(UWorld& World, const EUnit Key, const ENomadicSubtype Type)
{
	if (not Begin(World, Key, FTrainingOption(EAllUnitType::UNType_Nomadic, uint8(Type))))
	{
		return false;
	}
	auto* const Truck = Cast<ANomadicVehicle>(Live(Key));
	if (not Truck || Truck->GetNomadicStatus() == ENomadStatus::CreatingTruck)
	{
		Finish(false, TEXT("invalid_truck"));
		return false;
	}
	if (Truck->GetNomadicStatus() == ENomadStatus::Building)
	{
		return true;
	}
	Waiting = TEXT("deploy_timeout");
	if (Stage == 0)
	{
		++Stage;
		if (Truck->GetIsInTruckMode() && Truck->CreateBuildingAtLocation(Truck->GetActorLocation(),
			FRotator::ZeroRotator, true) != ECommandQueueError::NoError)
		{
			Finish(false, TEXT("deploy_refused"));
		}
		return false;
	}
	return not Truck->GetIsInTruckMode() && Truck->ShippingTest_ForceFinishConversionToBuilding();
}

void FGuestViewSeat::Sell(UWorld& World)
{
	const bool bPit = Expansion(World, EUnit::Pit, EBuildingExpansionType::BTX_GerPak40Pit);
	const bool bBase = Deploy(World, EUnit::Barracks, ENomadicSubtype::Nomadic_GerBarracks);
	if (not bPit || not bBase)
	{
		return;
	}
	auto* const Truck = Cast<ANomadicVehicle>(Live(EUnit::Barracks));
	auto* const Identity = Truck ? Truck->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(Identity) || Identity->GetOwningPlayer() != Player
		|| Identity->GetUnitSubType() != uint8(ENomadicSubtype::Nomadic_GerBarracks)
		|| Truck == EnemyMissionPlayers::LivingHQ(&World, Player) || Truck->GetNomadicStatus() != ENomadStatus::Building)
	{
		return Finish(false, TEXT("unsafe_sale"));
	}
	const bool bSoldPit = RTSGuestViewEconomy::SellFixture(Live(EUnit::Pit), Player);
	const bool bSoldTruck = RTSGuestViewEconomy::SellFixture(Truck, Player);
	Finish(bSoldPit && bSoldTruck, bSoldPit ? TEXT("truck_sale") : TEXT("pit_sale"));
}

void FGuestViewSeat::Power(UWorld& World)
{
	if (not Deploy(World, EUnit::Refinery, ENomadicSubtype::Nomadic_GerRefinery))
	{
		return;
	}
	auto* const Grid = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, Player);
	auto* const Building = Live(EUnit::Refinery);
	auto* const Energy = Building ? Building->FindComponentByClass<UEnergyComp>() : nullptr;
	if (not IsValid(Grid) || not IsValid(Energy))
	{
		return Finish(false, TEXT("no_grid"));
	}
	constexpr int32 Reserve = 10000;
	const int32 Previous = Grid->GetPlayerEnergySupply() - Grid->GetPlayerEnergyDemand();
	Energy->UpgradeEnergy(-FMath::Max(Previous, 0) - Reserve);
	const int32 Balance = Grid->GetPlayerEnergySupply() - Grid->GetPlayerEnergyDemand();
	Finish(Balance < 0 && Balance < Previous, TEXT("grid_unchanged"));
}

void FGuestViewSeat::Income(UWorld& World)
{
	using namespace RTSGuestViewEconomy;
	constexpr int32 Amount = 25;
	for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
	{
		auto* const Store = It->GetResourceDropOff();
		if (not IsValid(Store) || Store->GetOwningPlayer() != Player || not Store->GetIsDropOffActive()
			|| not Store->GetHasCapacityForDropOff(Cargo, Amount))
		{
			continue;
		}
		return Finish(Store->DropOffResources(Cargo, Amount) == 0, TEXT("income_refused"));
	}
	Finish(false, TEXT("no_storage"));
}

void FGuestViewSeat::Harvest(UWorld& World)
{
	using namespace RTSGuestViewEconomy;
	if (not Tank(World, EUnit::Harvester, ETankSubtype::Tank_PzI_Harvester))
	{
		return;
	}
	auto* const Loader = Live(EUnit::Harvester)->FindComponentByClass<UHarvester>();
	if (not IsValid(Loader) || not Loader->GetCanHarvestResource(Cargo))
	{
		return Finish(false, TEXT("no_harvester"));
	}
	constexpr int32 CargoAmount = 10;
	if (Stage == 0)
	{
		if (not FillStores(World, Player))
		{
			return Finish(false, TEXT("storage_not_full"));
		}
		Loader->MapTest_SetCargo(Cargo, CargoAmount);
		if (Loader->MapTest_GetCargo(Cargo) <= 0)
		{
			return Finish(false, TEXT("no_cargo"));
		}
		Loader->TryAbsorbReturnCargoOrderWhileQueued();
		Loader->ExecuteReturnCargoCommand();
		if (not IsValid(Loader) || Loader->MapTest_GetHarvestStatus() != EHarvesterAIAction::AsyncFindDropOff)
		{
			return Finish(false, TEXT("search_refused"));
		}
		Waiting = TEXT("cargo_timeout");
		++Stage;
		return;
	}
	const auto Status = Loader->MapTest_GetHarvestStatus();
	if (Status != EHarvesterAIAction::AsyncFindDropOff)
	{
		const bool bFinished = Status == EHarvesterAIAction::FinishHarvestCommand
			|| Status == EHarvesterAIAction::NoHarvestingAction;
		Finish(bFinished && Loader->MapTest_GetCargo(Cargo) > 0,
			TEXT("found_dropoff"));
	}
}

void FGuestViewSeat::Converter(UWorld& World)
{
	if (not Expansion(World, EUnit::Converter, EBuildingExpansionType::BTX_RefConverter))
	{
		return;
	}
	auto* const Machine = Live(EUnit::Converter)->FindComponentByClass<UResourceConverterComponent>();
	if (not IsValid(Machine) || not Machine->GetHasBeenInitialized())
	{
		return Finish(false, TEXT("no_converter"));
	}
	auto* const Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, Player);
	if (not IsValid(Wallet) || not RTSGuestViewEconomy::PrepareRecipe(*Wallet, *Machine))
	{
		return Finish(false, TEXT("converter_storage"));
	}
	Machine->SetResourceConversionEnabled(true);
	// A request survives suspension. Only a running timer makes the text possible.
	const auto* const Enabled = FindFProperty<FBoolProperty>(Machine->GetClass(), TEXT("bM_Enabled"));
	Finish(Machine->GetIsConversionRequested() && Enabled && Enabled->GetPropertyValue_InContainer(Machine),
		TEXT("converter_suspended"));
}
#endif
