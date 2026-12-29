// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCoopChecks.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHatch.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace ShieldRailCoopChecksPrivate
{
	const ANomadicVehicle* FindRotunda(const UWorld& World, const int32 Player)
	{
		const FSoftObjectPath Wanted = GetDefault<UShieldRailSettings>()->ShedBuilding.ToSoftObjectPath();
		for (TActorIterator<ANomadicVehicle> Vehicle(&World); Vehicle; ++Vehicle)
		{
			const UStaticMeshComponent* Building = Vehicle->GetAttachToMeshComponent();
			if (FRTSPlayers::GetOwningPlayerOfActor(*Vehicle) == Player && IsValid(Building) &&
				FSoftObjectPath(Building->GetStaticMesh()) == Wanted)
			{
				return *Vehicle;
			}
		}
		return nullptr;
	}

	int32 CountHatchSoldiers(const ANomadicVehicle& Headquarters)
	{
		TInlineComponentArray<UShieldRailHatchPost*> Posts(&Headquarters);
		int32 Count = 0;
		for (UShieldRailHatchPost* const Post : Posts)
		{
			Count += RTSFunctionLibrary::RTSIsValid(Post->GetMountedTurret()) ? 1 : 0;
		}
		return Count;
	}

	bool GetHasStandingBay(const UWorld& World, const int32 Player, const EBuildingExpansionType Type)
	{
		for (TActorIterator<ABuildingExpansion> Building(&World); Building; ++Building)
		{
			const URTSComponent* Unit = Building->GetRTSComponent();
			if (IsValid(Unit) && Unit->GetOwningPlayer() == Player && Unit->GetSubtypeAsBxpSubtype() == Type &&
				Building->GetIsStanding())
			{
				return true;
			}
		}
		return false;
	}
}

FString ShieldRailCoopChecks::FindFault(const UWorld& World, const int32 RailPlayer)
{
	using namespace ShieldRailCoopChecksPrivate;
	const ANomadicVehicle* const Headquarters = FindRotunda(World, RailPlayer);
	if (not IsValid(Headquarters))
	{
		return TEXT("no Rotunda");
	}
	TArray<FString> Faults;
	const int32 WantedSoldiers = GetDefault<UShieldRailSettings>()->HQHatchSoldiers.Num();
	if (const int32 Soldiers = CountHatchSoldiers(*Headquarters); Soldiers != WantedSoldiers)
	{
		Faults.Add(FString::Printf(TEXT("%d of %d soldiers in the hatch"), Soldiers, WantedSoldiers));
	}
	for (const FShieldRailHQBayPlace& Place : ShieldRailHQBays::GetPlaces())
	{
		if (not GetHasStandingBay(World, RailPlayer, Place.Type))
		{
			Faults.Add(FString(TEXT("no ")) + Place.Asset);
		}
	}
	return FString::Join(Faults, TEXT(", "));
}

#endif
