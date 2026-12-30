// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
// The weapon headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailShellCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailRoundhouseComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrain.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailAmmoComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailJointTest, Log, All);

// -ShieldRailJoint: the train shares its base with everything else that can stand on the rails.
namespace ShieldRailJointTest
{
	constexpr int32 WantedLoads = 2;
	const EBuildingExpansionType Neighbours[] = {
		EBuildingExpansionType::BTX_RusRailMagazine, EBuildingExpansionType::BTX_RusRailCraneYard,
		EBuildingExpansionType::BTX_RusRailB4Mound, EBuildingExpansionType::BTX_RusRailBarrelThrower,
		EBuildingExpansionType::BTX_RusRailKatyusha, EBuildingExpansionType::BTX_RusRailTurret180
	};
	const EBuildingExpansionType Bays[] = {
		EBuildingExpansionType::BTX_RusRailRepairBay, EBuildingExpansionType::BTX_RusRailMedBay
	};
	const TCHAR* const HarvesterPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker.Rus_Harvester_T34Breaker_C");

	/** A cannon without loads: is there track where its ammunition car has to stand? */
	void LogTrackAt(const FShieldRailNetwork& Network, const TCHAR* Cannon, const FVector& Place)
	{
		constexpr double Reach = 1500.0;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			double Gap = 0.0;
			const double Nearest = Stretch.Curve.GetNearestDistance(FVector2D(Place), Gap);
			if (Gap > Reach)
			{
				continue;
			}
			const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
			UE_LOG(LogShieldRailJointTest, Display,
			       TEXT("RTS_SHIELD_JOINT track at %s place=%s gap=%.0f track=%d source=%d built=%d cuts=%d from=%.0f length=%.0f nearest=%.0f start=%s then=%s end=%s"),
			       Cannon, *Place.ToCompactString(), Gap, Stretch.TrackId, static_cast<int32>(Track->Source),
			       Track->bIsBuilt ? 1 : 0, Track->CutSections.Num(), Stretch.TrackStart, Stretch.Curve.GetLength(), Nearest,
			       *Stretch.Curve.GetPoint(0.0).ToString(), *Stretch.Curve.GetPoint(600.0).ToString(),
			       *Stretch.Curve.GetPoint(Stretch.Curve.GetLength()).ToString());
		}
	}

	/** @return A place round a centre from where this harvester can leave; it does not fit through every gap. */
	TOptional<FVector> FindHarvesterStart(AActor& Harvester, const FVector& Centre, const TArray<FVector>& Goals)
	{
		// As it drives itself: its controller has the size and the filter.
		const APawn* Pawn = Cast<APawn>(&Harvester);
		AAIController* Controller = Pawn == nullptr ? nullptr : Cast<AAIController>(Pawn->GetController());
		if (not IsValid(Controller))
		{
			return {};
		}
		constexpr double TurnStep = 30.0;
		for (const double Distance : {2500.0, 3500.0, 5000.0})
		{
			for (double Turn = 0.0; Turn < 360.0; Turn += TurnStep)
			{
				const FVector From = Centre + FRotator(0.0, Turn, 0.0).RotateVector(FVector(Distance, 0.0, 0.0));
				const FVector* Goal = Goals.FindByPredicate([Controller, &From](const FVector& To)
				{
					const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
						Controller->GetWorld(), From, To, Controller, Controller->GetDefaultNavigationFilterClass());
					return IsValid(Path) && Path->IsValid() && not Path->IsPartial();
				});
				if (Goal != nullptr)
				{
					return From;
				}
			}
		}
		return {};
	}

	/** @return The first place that takes the building, as the enemy looks for it. */
	FShieldRailBuildingPlan FindPlan(AShieldRailBase& Base, const FShieldRailBuilding& Design)
	{
		Base.BeginPlanning();
		FShieldRailSiteQuery Query;
		Query.RegionId = Base.GetState().GetNextRegionId();
		for (const FShieldRailSite& Site : ShieldRailSites::GetSites(Design, Base.GetState().GetRegions(), Query))
		{
			if (not Base.GetIsGroundFree(Site.Region))
			{
				continue;
			}
			const FShieldRailBuildingPlan Plan = Base.PlanBuilding(Design, Site.ActorLocation, Site.ActorYawDegrees);
			if (Plan.GetIsAllowed())
			{
				return Plan;
			}
		}
		return FShieldRailBuildingPlan();
	}
}

ABuildingExpansion* UShieldRailTrainTestSubsystem::FindTenant(const EBuildingExpansionType Type) const
{
	const FShieldRailTenant* Tenant = FindBase()->GetTenants().FindByPredicate([Type](const FShieldRailTenant& Other)
	{
		return Other.Type == Type;
	});
	return Tenant == nullptr ? nullptr : Cast<ABuildingExpansion>(Tenant->Building.Get());
}

bool UShieldRailTrainTestSubsystem::BuildNeighbours()
{
	AShieldRailBase* Base = FindBase();
	const int32 Index = M_NeighbourCount++;
	const EBuildingExpansionType Type = ShieldRailJointTest::Neighbours[Index];
	const FShieldRailBuildingPlan Plan = ShieldRailJointTest::FindPlan(*Base, *ShieldRailBuildings::Find(Type));
	const bool bIsBuilt = Plan.GetIsAllowed() &&
		IsValid(UShieldRailConstructionComponent::FindOrAdd(*Base)->StartBuilding(Plan));
	// Small maps do not have room for all of them.
	UE_LOG(LogShieldRailJointTest, Display, TEXT("RTS_SHIELD_JOINT neighbour %d built=%d at=%s"), static_cast<int32>(Type),
	       bIsBuilt ? 1 : 0, *Plan.Site.GetLocation().ToCompactString());
	LogCannonTracks();
	return M_NeighbourCount == UE_ARRAY_COUNT(ShieldRailJointTest::Neighbours);
}

void UShieldRailTrainTestSubsystem::LogCannonTracks() const
{
	const AShieldRailBase* Base = FindBase();
	for (const FShieldRailTenant& Tenant : Base->GetTenants())
	{
		const FShieldRailPlatform* Platform = Base->GetState().FindPlatform(Tenant.RegionId);
		if (Platform != nullptr && Platform->Region.GetHasSpur())
		{
			const FVector Place(ShieldRailSpur::GetCarPlace(Platform->Region), Platform->TopHeight);
			ShieldRailJointTest::LogTrackAt(Base->GetState().GetNetwork(), *GetNameSafe(Tenant.Building.Get()), Place);
		}
	}
}

bool UShieldRailTrainTestSubsystem::WaitForNeighbours()
{
	for (const FShieldRailTenant& Tenant : FindBase()->GetTenants())
	{
		const ABuildingExpansion* Building = Cast<ABuildingExpansion>(Tenant.Building.Get());
		if (IsValid(Building) && not Building->GetIsStanding())
		{
			return false;
		}
	}
	return true;
}

bool UShieldRailTrainTestSubsystem::BuyPassingPlaces()
{
	UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	for (const EBuildingExpansionType Type :
	     {EBuildingExpansionType::BTX_RusRailPassingBay, EBuildingExpansionType::BTX_RusRailSiding})
	{
		FillStorage();
		ClickMenu(FindHeadquarters()->GetTrainerComponent(), Type);
		const FShieldRailNetwork& Network = FindBase()->GetState().GetNetwork();
		const int32 Before = Network.GetTracks().Num();
		const TArray<FShieldRailStretch> Stretches = Network.GetStretches();
		for (int32 Index = 0; Index < Stretches.Num() && Network.GetTracks().Num() == Before; ++Index)
		{
			const FVector Spot = Stretches[Index].Curve.GetLocation(Stretches[Index].Curve.GetLength() * 0.5);
			if (Placement->GetIsPlacing() && Placement->MapTest_GetFitsAt(Spot))
			{
				(void)Placement->OnPrimaryClick(Spot);
			}
		}
		UE_LOG(LogShieldRailJointTest, Display, TEXT("RTS_SHIELD_JOINT passing place %d bought=%d"), static_cast<int32>(Type),
		       Network.GetTracks().Num() > Before ? 1 : 0);
		Placement->MapTest_SetCursorOverride({});
		GetPlayer()->StopShieldRailPlacement();
		LogCannonTracks();
	}
	return true;
}

bool UShieldRailTrainTestSubsystem::BuyCarsAndBays()
{
	UTrainerComponent* Trainer = FindHeadquarters()->GetTrainerComponent();
	const AShieldRailBase* Base = FindBase();
	const UShieldRailTrafficComponent* Traffic = Base->GetTraffic();
	const UShieldRailShellCartComponent* ShellCarts = UShieldRailShellCartComponent::FindOrAdd(*FindBase());
	const UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(*FindBase());
	FillStorage();
	for (const EBuildingExpansionType Type : ShieldRailJointTest::Bays)
	{
		if (not IsValid(Bays->FindBay(Type)))
		{
			ClickMenu(Trainer, Type);
			return false;
		}
	}
	// All at once: they wait in the queue of the HQ.
	const bool bIsMissing = Traffic->GetGunCarCount() == 0 || ShellCarts->GetCartCount() == 0 ||
		not IsValid(Base->GetCarts()) || Base->GetCarts()->GetCartCount() == 0;
	if (bIsMissing && not Trainer->GetIsQueueEmpty())
	{
		return false;
	}
	if (Traffic->GetGunCarCount() == 0)
	{
		ClickMenu(Trainer, EBuildingExpansionType::BTX_RusRailGunCar50MM);
	}
	if (ShellCarts->GetCartCount() == 0)
	{
		ClickMenu(Trainer, EBuildingExpansionType::BTX_RusRailShellCart);
	}
	if (not IsValid(Base->GetCarts()) || Base->GetCarts()->GetCartCount() == 0)
	{
		ClickMenu(Trainer, EBuildingExpansionType::BTX_RusRailDropCart);
	}
	return not bIsMissing;
}

bool UShieldRailTrainTestSubsystem::StartEverything()
{
	for (const FShieldRailTenant& Tenant : FindBase()->GetTenants())
	{
		ABuildingExpansion* Building = Cast<ABuildingExpansion>(Tenant.Building.Get());
		const UShieldRailAmmoComponent* Ammo =
			IsValid(Building) ? Building->FindComponentByClass<UShieldRailAmmoComponent>() : nullptr;
		if (not IsValid(Ammo) || Building->GetTurrets().IsEmpty() || Building->GetAllWeapons().IsEmpty())
		{
			continue;
		}
		// Away from the HQ, so that it does not stand in the line of fire.
		constexpr double ShareOfRange = 0.7;
		const FVector Away = (Building->GetActorLocation() - FindHeadquarters()->GetActorLocation()).GetSafeNormal2D();
		Building->GetTurrets()[0]->SetEngageGroundLocation(
			Building->GetActorLocation() + Away * Building->GetAllWeapons()[0]->GetRange() * ShareOfRange);
		M_Cannons.Add(Building);
	}
	SendHarvesterToYard();
	Check(not M_Cannons.IsEmpty(), FString::Printf(TEXT("%d cannons fire"), M_Cannons.Num()));
	return true;
}

void UShieldRailTrainTestSubsystem::SendHarvesterToYard()
{
	const ABuildingExpansion* Yard = FindTenant(EBuildingExpansionType::BTX_RusRailCraneYard);
	UClass* Class = LoadClass<AActor>(nullptr, ShieldRailJointTest::HarvesterPath);
	if (not IsValid(Yard) || not IsValid(Class))
	{
		return;
	}
	constexpr double StartDistance = 3500.0;
	// A harvester takes the nearest place: this one is to use the cart.
	const UShieldRailCartComponent* Carts = FindBase()->GetCarts();
	const bool bHasCart = IsValid(Carts) && not Carts->GetCarts().IsEmpty() && Carts->GetCarts()[0].Car.IsValid();
	const FVector Home = bHasCart ? Carts->GetCarts()[0].Car->GetActorLocation() : Yard->GetActorLocation();
	const FVector HQ = FindHeadquarters()->GetActorLocation();
	const FVector Away = (Home - HQ).GetSafeNormal2D();
	const FVector Behind = Home + Away * StartDistance;
	AActor* Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), Class, FTransform(Behind + FVector(0.0, 0.0, 200.0)),
		RTSPlayers::HumanPlayer, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (not IsValid(Actor))
	{
		return;
	}
	// Where a harvester drives to before it stops beside the cart.
	const FTransform Cart = bHasCart ? Carts->GetCarts()[0].Car->GetActorTransform() : Yard->GetActorTransform();
	const TOptional<FVector> Found = ShieldRailJointTest::FindHarvesterStart(*Actor, Home, {
		Cart.TransformPositionNoScale(FVector(1800.0, 900.0, 0.0)),
		Cart.TransformPositionNoScale(FVector(-1800.0, -900.0, 0.0))});
	const FVector Start = Found.Get(Behind);
	UE_LOG(LogShieldRailJointTest, Display, TEXT("RTS_SHIELD_JOINT harvester start=%s has_way=%d"),
	       *Start.ToCompactString(), Found.IsSet() ? 1 : 0);
	// Its physics body does not follow when the actor is put elsewhere, so another one takes its place.
	Actor->Destroy();
	Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), Class, FTransform(Start + FVector(0.0, 0.0, 200.0)),
		RTSPlayers::HumanPlayer, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (not IsValid(Actor))
	{
		return;
	}
	M_OreHarvester = Actor->FindComponentByClass<UHarvester>();
	// The match starts with full stores, and a cart brings nothing to a full HQ. Paid, so that player and stores agree.
	if (UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager())
	{
		const int32 Most = Resources->GetResourceAmount(ERTSResourceType::Resource_Radixite) * 9 / 10;
		(void)Resources->PayForCosts({{ERTSResourceType::Resource_Radixite, Most}});
	}
	SendHarvesterAgain();
}

void UShieldRailTrainTestSubsystem::SendHarvesterAgain()
{
	constexpr int32 Cargo = 400;
	UHarvester* Harvester = M_OreHarvester.Get();
	ICommands* Commands = IsValid(Harvester) ? Cast<ICommands>(Harvester->GetOwner()) : nullptr;
	const UShieldRailCartComponent* Carts = FindBase()->GetCarts();
	const bool bHasCart = IsValid(Carts) && not Carts->GetCarts().IsEmpty() && Carts->GetCarts()[0].Car.IsValid();
	if (Commands == nullptr || not bHasCart || Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Radixite) > 0)
	{
		return;
	}
	const FShieldRailCart& Cart = Carts->GetCarts()[0];
	if (Cart.Step != EShieldRailCartStep::AtStop || FindBase()->GetTraffic()->GetIsMakingWay(*Cart.Car))
	{
		return;
	}
	Harvester->MapTest_SetCargo(ERTSResourceType::Resource_Radixite, Cargo);
	(void)Commands->ReturnCargo(true);
}

bool UShieldRailTrainTestSubsystem::BlockCannon()
{
	for (const TWeakObjectPtr<const ABuildingExpansion>& Cannon : M_Cannons)
	{
		const UShieldRailAmmoComponent* CannonAmmo =
			Cannon.IsValid() ? Cannon->FindComponentByClass<UShieldRailAmmoComponent>() : nullptr;
		const TOptional<FVector> Place = IsValid(CannonAmmo) ? CannonAmmo->FindPlaceAtGun() : TOptional<FVector>();
		if (Place.IsSet())
		{
			ShieldRailJointTest::LogTrackAt(FindBase()->GetState().GetNetwork(), *Cannon->GetName(), Place.GetValue());
		}
	}
	// For looking at many layouts in a row.
	if (not FPlatformMisc::GetEnvironmentVariable(TEXT("SHIELD_JOINT_LAYOUT_ONLY")).IsEmpty())
	{
		Finish();
		return false;
	}
	UShieldRailTrafficComponent* Traffic = FindBase()->GetTraffic();
	const FShieldRailNetwork& Network = FindBase()->GetState().GetNetwork();
	AShieldRailCar* GunCar = nullptr;
	for (const FShieldRailDriver& Driver : Traffic->GetDrivers())
	{
		GunCar = Driver.Car != nullptr && Driver.Car->GetKind() == EShieldRailCarKind::Gun ? Driver.Car.Get() : GunCar;
	}
	const UShieldRailAmmoComponent* Ammo =
		M_Cannons.IsEmpty() ? nullptr : M_Cannons[0]->FindComponentByClass<UShieldRailAmmoComponent>();
	const TOptional<FVector> AtGun = IsValid(Ammo) ? Ammo->FindPlaceAtGun() : TOptional<FVector>();
	if (not IsValid(GunCar) || not AtGun.IsSet())
	{
		Check(false, TEXT("there is a gun car and a cannon to block"));
		return true;
	}
	// Just outside the dead end, where its ammunition car has to come by.
	constexpr double Spacing = 400.0;
	constexpr double OutsideDeadEnd = 1800.0;
	FVector Goal = FVector::ZeroVector;
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, Spacing))
	{
		const FVector Place = ShieldRailTravel::GetLocation(Network, Spot);
		const double Distance = FVector::Dist2D(Place, AtGun.GetValue());
		if (Distance > OutsideDeadEnd && (Goal.IsZero() || Distance < FVector::Dist2D(Goal, AtGun.GetValue())))
		{
			Goal = Place;
		}
	}
	const bool bIsSent = Traffic->OrderCar(*GunCar, Goal);
	UE_LOG(LogShieldRailJointTest, Display, TEXT("RTS_SHIELD_JOINT gun car before %s at=%s drives_now=%d"),
	       *M_Cannons[0]->GetName(), *Goal.ToCompactString(), bIsSent ? 1 : 0);
	return true;
}

int32 UShieldRailTrainTestSubsystem::CountServedCannons(const bool bIsLogged) const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<const ABuildingExpansion>& Cannon : M_Cannons)
	{
		const UShieldRailAmmoComponent* Ammo =
			Cannon.IsValid() ? Cannon->FindComponentByClass<UShieldRailAmmoComponent>() : nullptr;
		const int32 Loads = IsValid(Ammo) ? Ammo->GetDeliveryCount() : 0;
		Count += Loads >= ShieldRailJointTest::WantedLoads ? 1 : 0;
		UE_CLOG(bIsLogged, LogShieldRailJointTest, Display, TEXT("RTS_SHIELD_JOINT cannon %s loads=%d"),
		        *GetNameSafe(Cannon.Get()), Loads);
	}
	return Count;
}

bool UShieldRailTrainTestSubsystem::WatchTogether()
{
	constexpr double LongestTime = 900.0;
	constexpr double ShortestTime = 240.0;
	constexpr double LogInterval = 20.0;
	constexpr double TrainWay = 40000.0;
	const AShieldRailBase* Base = FindBase();
	const int32 ShellLoads = UShieldRailShellCartComponent::FindOrAdd(*FindBase())->GetDeliveryCount();
	const int32 OreLoads = IsValid(Base->GetCarts()) ? Base->GetCarts()->GetDeliveryCount() : 0;
	const bool bIsLogged = GetStepSeconds() > M_NextJointLog;
	const int32 Served = CountServedCannons(bIsLogged);
	if (bIsLogged)
	{
		M_NextJointLog += LogInterval;
		UE_LOG(LogShieldRailJointTest, Display,
		       TEXT("RTS_SHIELD_JOINT t=%.0f served=%d of %d shell_loads=%d ore_loads=%d train_m=%.0f waits=%d through=%d cuts=%d"),
		       GetStepSeconds(), Served, M_Cannons.Num(), ShellLoads, OreLoads, M_Driven / 100.0,
		       Base->GetTraffic()->GetWaitCount(), Base->GetTraffic()->GetDroveThroughCount(),
		       Base->GetState().GetCuts().Num());
		LogCars();
		if (OreLoads == 0)
		{
			SendHarvesterAgain();
		}
	}
	if (not TakeJointPictures())
	{
		return false;
	}
	const bool bIsAllDone = Served == M_Cannons.Num() && ShellLoads > 0 && OreLoads > 0 && M_Driven > TrainWay;
	if (GetStepSeconds() < ShortestTime || (not bIsAllDone && GetStepSeconds() < LongestTime))
	{
		return false;
	}
	(void)CountServedCannons(true);
	Check(Served == M_Cannons.Num(), FString::Printf(TEXT("%d of %d cannons got two loads"), Served, M_Cannons.Num()));
	Check(ShellLoads > 0, FString::Printf(TEXT("the shell cart served a gun, %d times"), ShellLoads));
	Check(OreLoads > 0, FString::Printf(TEXT("the drop-off cart brought ore to the HQ, %d times"), OreLoads));
	Check(M_Train.IsValid() && M_Driven > TrainWay, FString::Printf(TEXT("the train drove %.0f m"), M_Driven / 100.0));
	Check(Base->GetTraffic()->GetDroveThroughCount() == 0,
	      FString::Printf(TEXT("no car drove through another, %d times"), Base->GetTraffic()->GetDroveThroughCount()));
	return true;
}

bool UShieldRailTrainTestSubsystem::TakeJointPictures()
{
	constexpr float NearZoom = 4200.f;
	constexpr float FarZoom = 14000.f;
	const FVector Headquarters = FindHeadquarters()->GetActorLocation();
	if (not TakePicture(TEXT("j1_base"), Headquarters, FarZoom) || not TakePicture(TEXT("j2_hq"), Headquarters, NearZoom))
	{
		return false;
	}
	for (const FShieldRailTenant& Tenant : FindBase()->GetTenants())
	{
		const AActor* Building = Tenant.Building.Get();
		const FString Name = FString::Printf(TEXT("j3_building_%d"), static_cast<int32>(Tenant.Type));
		if (IsValid(Building) && not TakePicture(Name, Building->GetActorLocation(), NearZoom))
		{
			return false;
		}
	}
	const AShieldRailBase* Base = FindBase();
	for (const FShieldRailDriver& Driver : Base->GetTraffic()->GetDrivers())
	{
		const FString Name = FString::Printf(TEXT("j4_car_%d"), static_cast<int32>(Driver.Car->GetKind()));
		if (not TakePicture(Name, Driver.Car->GetActorLocation(), NearZoom))
		{
			return false;
		}
	}
	return true;
}

void UShieldRailTrainTestSubsystem::KeepNeighboursAlive() const
{
	const auto Heal = [](const AActor* Actor)
	{
		UHealthComponent* Health = IsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() > 0.f)
		{
			Health->SetCurrentHealth(Health->GetMaxHealth());
		}
	};
	if (not IsValid(FindBase()))
	{
		return;
	}
	Heal(M_Train.Get());
	for (const FShieldRailTenant& Tenant : FindBase()->GetTenants())
	{
		Heal(Tenant.Building.Get());
	}
}
#endif
