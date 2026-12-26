// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailStorage.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicleNavFootprint.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailStorageLayout.h"
#include "ShieldRailStorageSettings.h"
#include "ShieldRailStorageStation.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailStorage, Log, All);

bool FShieldRailStorage::GetIsHost(const AActor& Actor)
{
	return not FRTSNetRole::GetIsConnectedClient(Actor);
}

void FShieldRailStorage::Update(ANomadicVehicle& Headquarters, const bool bIsBuildingMoved)
{
	UResourceDropOff* DropOff = Headquarters.GetResourceDropOff();
	// Also when a part of it failed: that is in the log once.
	const bool bIsPlaced = M_Headquarters.Get() == &Headquarters && M_DropOff.Get() == DropOff;
	if (not bIsPlaced)
	{
		Remove();
		Place(Headquarters, DropOff);
		return;
	}
	if (bIsBuildingMoved && GetIsHost(Headquarters))
	{
		BlockGround(Headquarters);
	}
}

void FShieldRailStorage::Place(ANomadicVehicle& Headquarters, UResourceDropOff* DropOff)
{
	UStaticMeshComponent* Building = Headquarters.GetAttachToMeshComponent();
	if (not IsValid(Building))
	{
		RTSFunctionLibrary::ReportError(TEXT("Shield rail storage: the HQ has no building."));
		return;
	}
	M_Headquarters = &Headquarters;
	M_DropOff = DropOff;
	MakeBins(Headquarters, *Building);
	M_Station = AShieldRailStorageStation::SpawnStation(Headquarters, DropOff);
	if (GetIsHost(Headquarters))
	{
		ChangeExtraStorage(true);
		BlockGround(Headquarters);
	}
	UE_LOG(LogShieldRailStorage, Display, TEXT("SHIELD_RAIL_STORAGE hq=%s storage=%d station=%d"), *Headquarters.GetName(),
	       IsValid(DropOff), M_Station.IsValid());
}

void FShieldRailStorage::MakeBins(ANomadicVehicle& Headquarters, UStaticMeshComponent& Building)
{
	UStaticMesh* Mesh = GetDefault<UShieldRailStorageSettings>()->Bins.LoadSynchronous();
	if (not IsValid(Mesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Shield rail storage: the mesh of the stores cannot be loaded."));
		return;
	}
	UStaticMeshComponent* Bins = NewObject<UStaticMeshComponent>(&Headquarters);
	Bins->SetStaticMesh(Mesh);
	Bins->SetupAttachment(&Building);
	Bins->SetUsingAbsoluteScale(true);
	Bins->SetCollisionProfileName(Building.GetCollisionProfileName());
	Bins->SetCollisionResponseToChannels(Building.GetCollisionResponseToChannels());
	Bins->SetCollisionEnabled(Building.GetCollisionEnabled());
	Bins->SetCanEverAffectNavigation(Building.CanEverAffectNavigation());
	Bins->SetGenerateOverlapEvents(Building.GetGenerateOverlapEvents());
	Bins->RegisterComponent();
	Headquarters.AddInstanceComponent(Bins);
	if (const URTSComponent* Unit = Headquarters.GetRTSComponent(); IsValid(Unit))
	{
		Bins->SetCustomPrimitiveDataVector4(
			FRTS_TeamColor::TeamColorPrimitiveDataIndex,
			FVector4(FRTS_TeamColor::GetTeamColorOfPlayer(&Headquarters, Unit->GetOwningPlayer())));
	}
	M_Bins = Bins;
}

void FShieldRailStorage::BlockGround(ANomadicVehicle& Headquarters) const
{
	UStaticMeshComponent* Building = Headquarters.GetAttachToMeshComponent();
	URTSVehicleNavFootprintComponent* Footprint = URTSVehicleNavFootprintComponent::FindOrCreate(Headquarters);
	if (not IsValid(Building) || not IsValid(Footprint))
	{
		return;
	}
	TArray<FRTSNavKeepClearLane> Lanes = FNomadicVehicleNavFootprint::BuildKeepClearLanes(Headquarters);
	Lanes.Append(ShieldRailStorageLayout::GetBayLanes(Building->GetComponentTransform()));
	Lanes.Append(ShieldRailHQBays::GetWaysIn(Building->GetComponentTransform()));
	Footprint->SetSourceComponents({Building, M_Bins.Get()});
	Footprint->SetKeepClearLanes(Lanes);
	Footprint->SetFootprintEnabled(true);
}

void FShieldRailStorage::ChangeExtraStorage(const bool bIsAdding) const
{
	UResourceDropOff* DropOff = M_DropOff.Get();
	if (not IsValid(DropOff))
	{
		return;
	}
	for (const ShieldRailStorageLayout::FStore& Store : ShieldRailStorageLayout::GetStores())
	{
		const int32 Extra = GetDefault<UShieldRailStorageSettings>()->GetExtraStorage(Store.Resource);
		if (Extra <= 0)
		{
			continue;
		}
		if (bIsAdding)
		{
			DropOff->AddExpansionStorage(Store.Resource, Extra);
			continue;
		}
		DropOff->RemoveExpansionStorage(Store.Resource, Extra);
	}
}

void FShieldRailStorage::Remove()
{
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (IsValid(Headquarters) && Headquarters->IsUnitAlive() && GetIsHost(*Headquarters))
	{
		ChangeExtraStorage(false);
	}
	if (AShieldRailStorageStation* Station = M_Station.Get(); IsValid(Station))
	{
		Station->Destroy();
	}
	if (UStaticMeshComponent* Bins = M_Bins.Get(); IsValid(Bins))
	{
		Bins->DestroyComponent();
	}
	M_Headquarters.Reset();
	M_Station.Reset();
	M_Bins.Reset();
	M_DropOff.Reset();
}
