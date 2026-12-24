#include "SkirmishFuelRoute.h"

#include "SkirmishSiteChecks.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryDepotComponent.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryNodeComponent.h"

namespace
{
	const TCHAR* BarrelClassPath = TEXT("/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Airport/BP_Airport_Dest_BarrelStack.BP_Airport_Dest_BarrelStack_C");
	const TCHAR* TruckClassPath = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Rus_ArmoredCar_ZilFuel.Rus_ArmoredCar_ZilFuel_C");
	constexpr double BarrelSetback = 550.;
	constexpr double TruckSetback = 850.;
	constexpr double RouteLength = 5000.;
	const FVector2D BarrelFootprint(190., 190.);
	const FVector2D TruckFootprint(350., 150.);

	bool ClearGround(UWorld& World, const FVector& Position, const FRotator& Rotation, const FVector2D& Footprint, FVector& Ground)
	{
		FHitResult Hit;
		if (not SkirmishSiteChecks::TraceGround(World, Position, Hit))
		{
			return false;
		}
		Ground = Hit.ImpactPoint;
		const FTransform Site(Rotation, Ground);
		return SkirmishSiteChecks::IsSiteClear(World, Site, Footprint, {Hit.GetActor()})
			&& SkirmishSiteChecks::CanSeatBuilding(World, Site, Footprint);
	}

	void AddNode(ABuildingExpansion& Building, EFuelDeliveryNodeRole Role, const FVector& Ground, const FRotator& Heading)
	{
		auto* Node = NewObject<UFuelDeliveryNodeComponent>(&Building);
		Building.AddInstanceComponent(Node);
		Node->SetNodeRole(Role);
		Node->SetWorldLocationAndRotation(Ground, Heading);
		Node->RegisterComponent();
	}

	bool TrySide(ABuildingExpansion& Building, const FVector& FootprintCentre, const FVector& Side, const double Edge,
	             UClass& BarrelClass)
	{
		UWorld& World = *Building.GetWorld();
		const FVector Tangent = FVector::CrossProduct(FVector::UpVector, Side);
		const FRotator Heading = Tangent.Rotation();
		const FVector Stack = FootprintCentre + Side * (Edge + BarrelSetback);
		FVector BarrelGround, ParkGround;
		if (not ClearGround(World, Stack, Heading, BarrelFootprint, BarrelGround)
			|| not ClearGround(World, Stack + Side * TruckSetback, Heading, TruckFootprint, ParkGround))
		{
			return false;
		}
		const auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const FVector ProjectionExtent(150., 150., 350.);
		FNavLocation Park;
		if (not IsValid(Nav) || not Nav->ProjectPointToNavigation(ParkGround, Park, ProjectionExtent))
		{
			return false;
		}
		for (const double Sign : {1., -1.})
		{
			const FRotator Inbound = (Tangent * Sign).Rotation();
			FVector SpawnGround;
			FNavLocation Spawn;
			if (not ClearGround(World, ParkGround - Tangent * (Sign * RouteLength), Inbound, TruckFootprint, SpawnGround)
				|| not Nav->ProjectPointToNavigation(SpawnGround, Spawn, ProjectionExtent))
			{
				continue;
			}
			const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(&World, Spawn.Location, Park.Location);
			if (not IsValid(Path) || not Path->IsValid() || Path->IsPartial())
			{
				continue;
			}
			ADestructableEnvActor* Barrels = World.SpawnActor<ADestructableEnvActor>(&BarrelClass, BarrelGround, Heading);
			if (not IsValid(Barrels))
			{
				continue;
			}
			// The guest does not build this route itself, so without this it never sees the barrels.
			FRTSNetRuntimeActorNotes::NoteRemnantSpawned(Barrels);
			AddNode(Building, EFuelDeliveryNodeRole::TruckPark, Park.Location, Inbound);
			AddNode(Building, EFuelDeliveryNodeRole::TruckSpawn, Spawn.Location, Inbound);
			auto* Depot = NewObject<UFuelDeliveryDepotComponent>(&Building);
			Building.AddInstanceComponent(Depot);
			Depot->ConfigureBuildingSupply(TSoftClassPtr<AActor>(FSoftObjectPath(TruckClassPath)));
			Depot->RegisterComponent();
			UE_LOG(LogTemp, Log, TEXT("SKIRMISH_FUEL_ROUTE building=%s barrels=%s park=%s spawn=%s"),
				*Building.GetName(), *Barrels->GetName(), *Park.Location.ToString(), *Spawn.Location.ToString());
			return true;
		}
		return false;
	}
}

void SkirmishFuelRoute::Establish(ABuildingExpansion& Building, const FVector2D& BuildingHalfExtent,
                                  const FVector2D& FootprintOffset)
{
	if (not Building.IsUnitAlive() || Building.FindComponentByClass<UFuelDeliveryDepotComponent>())
	{
		return;
	}
	UClass* BarrelClass = LoadClass<ADestructableEnvActor>(nullptr, BarrelClassPath);
	if (not IsValid(BarrelClass))
	{
		return;
	}
	const FVector Forward = Building.GetActorForwardVector();
	const FVector Right = Building.GetActorRightVector();
	const FVector Centre = Building.GetActorTransform().TransformPosition(FVector(FootprintOffset, 0.));
	// The barrels and the truck bay stay off the side units leave by: the trainer's exit (the factory's +X), or
	// the +Y dock of a building that trains nothing.
	const TOptional<SkirmishSiteChecks::FTrainingExitPose> Exit = SkirmishSiteChecks::FindBuiltTrainingExit(Building);
	const FVector ExitSide = Exit.IsSet() ? Exit->Transform.GetRotation().GetForwardVector().GetSafeNormal2D() : Right;
	const struct
	{
		FVector Side;
		double Edge;
	} Sides[] = {{-Right, BuildingHalfExtent.Y}, {-Forward, BuildingHalfExtent.X}, {Forward, BuildingHalfExtent.X},
	             {Right, BuildingHalfExtent.Y}};
	constexpr double ExitSideCosine = 0.7;
	for (const auto& Side : Sides)
	{
		if (FVector::DotProduct(Side.Side, ExitSide) < ExitSideCosine
			&& TrySide(Building, Centre, Side.Side, Side.Edge, *BarrelClass))
		{
			return;
		}
	}
	constexpr float RetrySeconds = 25.f;
	FTimerHandle Retry;
	Building.GetWorldTimerManager().SetTimer(Retry, FTimerDelegate::CreateWeakLambda(&Building,
		[&Building, BuildingHalfExtent, FootprintOffset]()
	{
		Establish(Building, BuildingHalfExtent, FootprintOffset);
	}), RetrySeconds, false);
}
