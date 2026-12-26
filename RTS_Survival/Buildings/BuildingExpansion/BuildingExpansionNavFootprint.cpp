// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "BuildingExpansionNavFootprint.h"

#include "BuildingExpansion.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintComponent.h"

void FBuildingExpansionNavFootprint::EnableOnPlacement(ABuildingExpansion& Expansion)
{
	UStaticMeshComponent* BuildingMesh = Expansion.GetBuildingMeshComponent();
	if (not IsValid(BuildingMesh))
	{
		return;
	}
	URTSVehicleNavFootprintComponent* Footprint = URTSVehicleNavFootprintComponent::FindOrCreate(Expansion);
	if (not IsValid(Footprint))
	{
		return;
	}
	const AActor* OwnerBuilding = Cast<AActor>(Expansion.GetBuildingExpansionOwner().GetObject());
	Footprint->SetSourceComponents({BuildingMesh});
	TArray<FRTSNavKeepClearLane> Lanes = URTSVehicleNavFootprintComponent::GetKeepClearLanesOf(OwnerBuilding);
	Lanes.Append(ShieldRailHQBays::GetWayIntoBay(Expansion.GetBuildingExpansionType(), Expansion.GetActorTransform()));
	Footprint->SetKeepClearLanes(Lanes);
	Footprint->SetFootprintEnabled(true);
}

void FBuildingExpansionNavFootprint::RefreshAfterMeshChange(ABuildingExpansion& Expansion)
{
	URTSVehicleNavFootprintComponent* Footprint = Expansion.FindComponentByClass<URTSVehicleNavFootprintComponent>();
	if (not IsValid(Footprint))
	{
		return;
	}
	Footprint->RefreshFootprint();
}

void FBuildingExpansionNavFootprint::IncludeAttachedActors(ABuildingExpansion& Expansion)
{
	URTSVehicleNavFootprintComponent* Footprint = Expansion.FindComponentByClass<URTSVehicleNavFootprintComponent>();
	UStaticMeshComponent* BuildingMesh = Expansion.GetBuildingMeshComponent();
	if (not IsValid(Footprint) || not IsValid(BuildingMesh))
	{
		return;
	}
	TArray<UPrimitiveComponent*> Sources = {BuildingMesh};
	TArray<AActor*> AttachedActors;
	Expansion.GetAttachedActors(AttachedActors, true, true);
	for (const AActor* AttachedActor : AttachedActors)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(AttachedActor);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && IsValid(Mesh->GetStaticMesh()) && Mesh->IsPhysicsCollisionEnabled())
			{
				Sources.Add(Mesh);
			}
		}
	}
	Footprint->SetSourceComponents(Sources);
}
