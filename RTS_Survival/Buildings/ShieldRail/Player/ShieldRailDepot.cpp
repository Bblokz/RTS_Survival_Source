// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailDepot.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailDropOffSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailHarvestCartSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailMagazineSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrainSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPassing.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

namespace ShieldRailDepotPrivate
{
	// The last price goes on for the rest.
	int32 GetPrice(const TArray<int32>& Prices, const int32 DesignIndex)
	{
		return Prices.IsEmpty() ? 0 : Prices[FMath::Clamp(DesignIndex, 0, Prices.Num() - 1)];
	}
}

EShieldRailDepotItem ShieldRailDepot::GetItem(const EBuildingExpansionType Type)
{
	if (Type == EBuildingExpansionType::BTX_RusRailPlate)
	{
		return EShieldRailDepotItem::Plate;
	}
	if (Type == EBuildingExpansionType::BTX_RusRailTrack)
	{
		return EShieldRailDepotItem::Track;
	}
	if (Type == EBuildingExpansionType::BTX_RusRailPassingBay || Type == EBuildingExpansionType::BTX_RusRailSiding)
	{
		return EShieldRailDepotItem::Passing;
	}
	if (Type == EBuildingExpansionType::BTX_RusRailDropCart)
	{
		return EShieldRailDepotItem::DropCart;
	}
	if (Type == EBuildingExpansionType::BTX_RusRailWheelCart)
	{
		return EShieldRailDepotItem::WheelCart;
	}
	if (Type == EBuildingExpansionType::BTX_RusRailShellCart)
	{
		return EShieldRailDepotItem::ShellCart;
	}
	if (Type == EBuildingExpansionType::BTX_RusRailTrainOrder)
	{
		return EShieldRailDepotItem::TrainOrder;
	}
	if (Type >= EBuildingExpansionType::BTX_RusRailWagonMotor && Type <= EBuildingExpansionType::BTX_RusRailWagonTroop)
	{
		return EShieldRailDepotItem::Wagon;
	}
	if (ShieldRailHQBays::Find(Type) != nullptr)
	{
		return EShieldRailDepotItem::HQBay;
	}
	if (GetGunDesign(Type) != INDEX_NONE)
	{
		return EShieldRailDepotItem::GunCar;
	}
	return ShieldRailBuildings::Find(Type) != nullptr ? EShieldRailDepotItem::Building : EShieldRailDepotItem::None;
}

bool ShieldRailDepot::GetIsCar(const EBuildingExpansionType Type)
{
	const EShieldRailDepotItem Item = GetItem(Type);
	return Item == EShieldRailDepotItem::GunCar || Item == EShieldRailDepotItem::DropCart ||
		Item == EShieldRailDepotItem::WheelCart || Item == EShieldRailDepotItem::ShellCart;
}

EShieldRailPassingKind ShieldRailDepot::GetPassingKind(const EBuildingExpansionType Type)
{
	return Type == EBuildingExpansionType::BTX_RusRailSiding ? EShieldRailPassingKind::Siding : EShieldRailPassingKind::Bay;
}

EShieldRailWagonKind ShieldRailDepot::GetWagonKind(const EBuildingExpansionType Type)
{
	switch (Type)
	{
	case EBuildingExpansionType::BTX_RusRailWagonRocket:
		return EShieldRailWagonKind::Rocket;
	case EBuildingExpansionType::BTX_RusRailWagonFlak:
		return EShieldRailWagonKind::Flak;
	case EBuildingExpansionType::BTX_RusRailWagonTroop:
		return EShieldRailWagonKind::Troop;
	default:
		return EShieldRailWagonKind::Motor;
	}
}

int32 ShieldRailDepot::GetGunDesign(const EBuildingExpansionType Type)
{
	switch (Type)
	{
	case EBuildingExpansionType::BTX_RusRailGunCar50MM:
		return 0;
	case EBuildingExpansionType::BTX_RusRailGunCarAuto:
		return 1;
	case EBuildingExpansionType::BTX_RusRailGunCar100MM:
		return 2;
	default:
		return INDEX_NONE;
	}
}

bool ShieldRailDepot::TryGetCosts(const EBuildingExpansionType Type, TMap<ERTSResourceType, int32>& OutCosts)
{
	const UShieldRailSettings* Settings = GetDefault<UShieldRailSettings>();
	switch (GetItem(Type))
	{
	case EShieldRailDepotItem::Plate:
		OutCosts = {{ERTSResourceType::Resource_Metal, Settings->EmptyPlateMetal}};
		return true;
	case EShieldRailDepotItem::Track:
		// Of a hundred metres; what is really paid follows the length that is laid.
		OutCosts = AShieldRailBase::GetTrackCosts(10000.0, true);
		return true;
	case EShieldRailDepotItem::Passing:
		OutCosts = AShieldRailBase::GetTrackCosts(ShieldRailPassing::GetTrackLength(GetPassingKind(Type)), true);
		return true;
	case EShieldRailDepotItem::GunCar:
		OutCosts = {
			{ERTSResourceType::Resource_Radixite,
			 ShieldRailDepotPrivate::GetPrice(Settings->GunCarRadixite, GetGunDesign(Type))},
			{ERTSResourceType::Resource_Metal, ShieldRailDepotPrivate::GetPrice(Settings->GunCarMetal, GetGunDesign(Type))}
		};
		return true;
	case EShieldRailDepotItem::DropCart:
		OutCosts = {
			{ERTSResourceType::Resource_Radixite, GetDefault<UShieldRailDropOffSettings>()->CartRadixite},
			{ERTSResourceType::Resource_Metal, GetDefault<UShieldRailDropOffSettings>()->CartMetal}
		};
		return true;
	case EShieldRailDepotItem::WheelCart:
		OutCosts = {
			{ERTSResourceType::Resource_Radixite, GetDefault<UShieldRailHarvestCartSettings>()->PriceRadixite},
			{ERTSResourceType::Resource_Metal, GetDefault<UShieldRailHarvestCartSettings>()->PriceMetal}
		};
		return true;
	case EShieldRailDepotItem::ShellCart:
		OutCosts = {
			{ERTSResourceType::Resource_Radixite, GetDefault<UShieldRailMagazineSettings>()->CartRadixite},
			{ERTSResourceType::Resource_Metal, GetDefault<UShieldRailMagazineSettings>()->CartMetal}
		};
		return true;
	case EShieldRailDepotItem::Wagon:
		{
			const FShieldRailWagonDesign& Design = GetDefault<UShieldRailTrainSettings>()->GetDesign(GetWagonKind(Type));
			OutCosts = {
				{ERTSResourceType::Resource_Radixite, Design.Radixite}, {ERTSResourceType::Resource_Metal, Design.Metal}
			};
			return true;
		}
	case EShieldRailDepotItem::TrainOrder:
		OutCosts.Reset();
		return true;
	default:
		break;
	}
	const FShieldRailPlayerPrice* Price = Settings->FindPlayerPrice(Type);
	if (Price == nullptr || (Price->Radixite <= 0 && Price->Metal <= 0))
	{
		return false;
	}
	OutCosts = {{ERTSResourceType::Resource_Radixite, Price->Radixite}, {ERTSResourceType::Resource_Metal, Price->Metal}};
	return true;
}

float ShieldRailDepot::GetBuildSeconds(const EBuildingExpansionType Type)
{
	const UShieldRailSettings* Settings = GetDefault<UShieldRailSettings>();
	const EShieldRailDepotItem Item = GetItem(Type);
	if (GetIsCar(Type))
	{
		return Settings->PlayerCarBuildSeconds;
	}
	if (Item == EShieldRailDepotItem::Wagon)
	{
		return GetDefault<UShieldRailTrainSettings>()->GetDesign(GetWagonKind(Type)).BuildSeconds;
	}
	const FShieldRailPlayerPrice* Price = Settings->FindPlayerPrice(Type);
	return Price == nullptr ? 0.f : Price->BuildSeconds;
}
