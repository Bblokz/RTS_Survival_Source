// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrafficComponent.h"

#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "Roundhouse/ShieldRailTrain.h"
#include "ShieldRailBase.h"
#include "ShieldRailHQBaysComponent.h"
#include "ShieldRailExit.h"
#include "ShieldRailMeetings.h"
#include "ShieldRailNetwork.h"
#include "ShieldRailSettings.h"
#include "ShieldRailShed.h"
#include "ShieldRailSpur.h"
#include "SupplyLine/ShieldRailSupplyRun.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailTraffic, Log, All);

namespace ShieldRailTrafficPrivate
{
	constexpr float ThinkSeconds = 1.0f;
	constexpr double PostSpacing = 900.0;
	constexpr double SmallestPostDistance = 1800.0;
	// Middle to middle.
	constexpr double SafeDistance = ShieldRailMeetings::SafeDistance;
	// Guns stay further from a crane, which turns its arm.
	constexpr double CraneClearance = 1500.0;
	constexpr double HeldBeforePassing = 5.0;
	// While a car near it is on its way to a waiting place, which solves it without driving through anybody.
	constexpr double HeldWhileOthersWait = 20.0;
	// While the armoured train keeps the other car there.
	constexpr double HeldWhileTrainPasses = 100.0;
	// While the other one is loaded or emptied.
	constexpr double HeldWhileBusy = 60.0;
	constexpr double LongestDriveToWait = 40.0;
	// For cars that already stand before each other: the nearest places may all be behind the one that has to pass.
	constexpr int32 RouteCountWhenHeld = 40;
	constexpr double LongestWait = 120.0;
	// A crane that waits builds nothing, and a car that a player sent somewhere is wanted there.
	constexpr double CraneWaitCost = 6.0;
	constexpr double OrderedWaitCost = 40.0;
	constexpr double BadPostReach = 2500.0;
	constexpr double BadPostSeconds = 600.0;
	constexpr double PassingSeconds = 4.0;
	// Longer than the train needs for a round.
	constexpr double LongestWaitForTrain = 180.0;
	// After this the train stops where the way of the car is free, for the time of an errand, and then goes on for a while.
	constexpr double PatienceWithTrain = 45.0;
	constexpr double LongestLetBy = 30.0;
	constexpr double TrainGoesOnSeconds = 20.0;
	constexpr double SameGoal = 250.0;
	constexpr double CraneReach = 3500.0;
	// A car that is farther than this from whole track stands on destroyed track.
	constexpr double StrandedDistance = 600.0;
	// Along the way to the place in the hall: here the door starts to open for a cart, and here the cart waits until it is.
	constexpr double DoorOpensAt = 6500.0;
	constexpr double DoorWaitAt = 4200.0;
	constexpr double ThreatRadius = 16000.0;
	constexpr int32 ThreatCount = 4;

	const UShieldRailSettings& GetSettings()
	{
		return *GetDefault<UShieldRailSettings>();
	}
}

UShieldRailTrafficComponent::UShieldRailTrafficComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
}

const AShieldRailBase* UShieldRailTrafficComponent::GetBase() const
{
	return Cast<AShieldRailBase>(GetOwner());
}

void UShieldRailTrafficComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(
		M_ThinkTimer, this, &UShieldRailTrafficComponent::Think, ShieldRailTrafficPrivate::ThinkSeconds, true);
}

void UShieldRailTrafficComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	for (const FShieldRailDriver& Driver : M_Drivers)
	{
		if (IsValid(Driver.Car))
		{
			Driver.Car->Destroy();
		}
	}
	Super::EndPlay(EndPlayReason);
}

int32 UShieldRailTrafficComponent::GetGunCarCount() const
{
	return M_Drivers.FilterByPredicate([](const FShieldRailDriver& Driver)
	{
		return IsValid(Driver.Car) && Driver.Car->GetKind() == EShieldRailCarKind::Gun;
	}).Num();
}

int32 UShieldRailTrafficComponent::GetGunCarLimit() const
{
	const UShieldRailSettings& Settings = ShieldRailTrafficPrivate::GetSettings();
	const double Metres = GetBase()->GetState().GetBuiltTrackLength() / 100.0;
	return FMath::Min(Settings.LargestGunCarCount, FMath::FloorToInt32(Metres / Settings.TrackMetresPerGunCar));
}

bool UShieldRailTrafficComponent::GetCanAddGunCar() const
{
	return not ShieldRailTrafficPrivate::GetSettings().GunCars.IsEmpty() && GetGunCarCount() < GetGunCarLimit();
}

AShieldRailCar* UShieldRailTrafficComponent::AddGunCar(const int32 DesignIndex)
{
	const TArray<FShieldRailCarDesign>& Designs = ShieldRailTrafficPrivate::GetSettings().GunCars;
	if (not GetCanAddGunCar())
	{
		return nullptr;
	}
	const int32 Index = Designs.IsValidIndex(DesignIndex) ? DesignIndex : M_NextGunDesign++ % Designs.Num();
	return AddCar(EShieldRailCarKind::Gun, Designs[Index]);
}

FShieldRailSpot UShieldRailTrafficComponent::FindFreeParking(const FVector2D& Point) const
{
	const FShieldRailNetwork& Network = GetOpenNetwork();
	FShieldRailSpot Nearest;
	double NearestDistance = UE_DOUBLE_BIG_NUMBER;
	const TArray<FShieldRailObstacle> Spurs = GetSpurs();
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(
		     Network, ShieldRailTrafficPrivate::PostSpacing, Spurs))
	{
		const FVector Location = ShieldRailTravel::GetLocation(Network, Spot);
		const double Distance = FVector2D::Distance(FVector2D(Location), Point);
		const bool bIsTaken = M_Drivers.ContainsByPredicate([&Location](const FShieldRailDriver& Driver)
		{
			const bool bIsForCart = IsValid(Driver.Car) && Driver.Car->GetKind() == EShieldRailCarKind::Cart &&
				Driver.bHasGoal && FVector::Dist2D(Driver.Goal, Location) < ShieldRailTrafficPrivate::SafeDistance;
			return bIsForCart || (IsValid(Driver.Car) && FVector::Dist2D(Driver.Car->GetActorLocation(), Location) <
				ShieldRailTrafficPrivate::SafeDistance);
		});
		if (not bIsTaken && Distance < NearestDistance)
		{
			Nearest = Spot;
			NearestDistance = Distance;
		}
	}
	return Nearest;
}

TArray<FShieldRailObstacle> UShieldRailTrafficComponent::GetSpurs() const
{
	TArray<FShieldRailObstacle> Spurs;
	for (const FShieldRailPlatform& Platform : GetBase()->GetState().GetPlatforms())
	{
		Spurs.Append(ShieldRailSpur::GetAllKeptFree(Platform.Region));
	}
	Spurs.Append(GetTrainTracks());
	return Spurs;
}

TArray<FShieldRailObstacle> UShieldRailTrafficComponent::GetTrainTracks() const
{
	const FShieldRailBaseState& State = GetBase()->GetState();
	TArray<FShieldRailObstacle> Areas;
	for (const FShieldRailTenant& Tenant : GetBase()->GetTenants())
	{
		const FShieldRailPlatform* Platform = State.FindPlatform(Tenant.RegionId);
		const ABuildingExpansion* Building = Cast<ABuildingExpansion>(Tenant.Building.Get());
		// The crane may stand there while it builds the roundhouse.
		if (Platform != nullptr && IsValid(Building) && Building->GetIsStanding())
		{
			Areas.Append(ShieldRailTrainRightOfWay::GetExitsKeptFree(State.GetNetwork(), Platform->Region));
			if (Platform->Region.bHasSupplyLine)
			{
				Areas.Append(ShieldRailSpur::GetAllKeptFree(Platform->Region));
			}
		}
	}
	return Areas;
}

bool UShieldRailTrafficComponent::GetStandsOnTrainTrack(const FShieldRailDriver& Driver) const
{
	return GetCanBeSentAway(Driver) &&
		ShieldRailTravel::GetIsKeptFree(GetTrainTracks(), FVector2D(Driver.Car->GetActorLocation()));
}

FShieldRailSpot UShieldRailTrafficComponent::FindGoalSpot(const FShieldRailDriver& Driver) const
{
	if (Driver.bIsEnteringShed)
	{
		return ShieldRailExit::FindCarSpot(GetBase()->GetState().GetNetwork());
	}
	const bool bIsAmmoCar = Driver.Car->GetKind() == EShieldRailCarKind::Ammo;
	return ShieldRailTravel::FindNearestSpot(
		GetBase()->GetState().GetNetwork(), FVector2D(Driver.Goal), false,
		bIsAmmoCar ? TArray<FShieldRailObstacle>() : GetSpurs());
}

bool UShieldRailTrafficComponent::GetIsInHall(const FShieldRailDriver& Driver) const
{
	const FShieldRailPlatform* HQ = GetBase()->GetState().FindHQ();
	return HQ != nullptr && IsValid(Driver.Car) &&
		ShieldRailExit::GetIsInHall(HQ->Region, FVector2D(Driver.Car->GetActorLocation()));
}

FShieldRailSpot UShieldRailTrafficComponent::FindStart(const EShieldRailCarKind Kind) const
{
	const AShieldRailShed* Shed = GetBase()->GetShed();
	const FShieldRailPlatform* HQ = GetBase()->GetState().FindHQ();
	const bool bCanStart = HQ != nullptr && IsValid(Shed) && Shed->GetState() == EShieldRailShedState::Standing;
	if (not bCanStart)
	{
		return {};
	}
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailTrack* Exit = ShieldRailExit::Find(Network);
	const bool bIsCut = Exit != nullptr && Exit->bIsBuilt && not Exit->CutSections.IsEmpty();
	// A lost crane has to come back even so: it is what helps to build the base up again.
	if (Exit == nullptr || (bIsCut && Kind == EShieldRailCarKind::Crane))
	{
		return FindFreeParking(HQ->Region.Centre);
	}
	const bool bIsHallTaken =
		M_Drivers.ContainsByPredicate([this](const FShieldRailDriver& Driver)
		{
			return Driver.bIsEnteringShed || GetIsInHall(Driver);
		});
	return bIsHallTaken ? FShieldRailSpot() : ShieldRailExit::FindCarSpot(Network);
}

AShieldRailCar* UShieldRailTrafficComponent::AddCar(const EShieldRailCarKind Kind, const FShieldRailCarDesign& Design)
{
	const FShieldRailSpot Start = FindStart(Kind);
	if (not Start.GetIsValid())
	{
		return nullptr;
	}
	const FShieldRailCurve& Curve = GetBase()->GetState().GetNetwork().FindStretch(Start.StretchId)->Curve;
	const FTransform Location(Curve.GetDirection3D(Start.Distance).Rotation(), Curve.GetLocation(Start.Distance));
	AShieldRailCar* Car =
		AShieldRailCar::SpawnCar(*GetWorld(), GetBase()->GetOwningPlayer(), Kind, Design, Location);
	if (not IsValid(Car))
	{
		return nullptr;
	}
	FShieldRailDriver& Driver = M_Drivers.AddDefaulted_GetRef();
	Driver.Car = Car;
	Driver.bIsLeavingShed = GetIsInHall(Driver);
	if (Driver.bIsLeavingShed)
	{
		Car->SetIsStowed(true);
		Car->SetIsHeld(true);
	}
	UE_LOG(LogShieldRailTraffic, Log, TEXT("SHIELD_RAIL_CAR player=%d kind=%s at=%s cars=%d from_shed=%d"),
	       GetBase()->GetOwningPlayer(),
	       *StaticEnum<EShieldRailCarKind>()->GetNameStringByValue(static_cast<int64>(Kind)).ToLower(),
	       *Location.GetLocation().ToCompactString(), M_Drivers.Num(), Driver.bIsLeavingShed ? 1 : 0);
	return Car;
}

void UShieldRailTrafficComponent::ThinkLeaving(FShieldRailDriver& Driver) const
{
	if (Driver.bIsEnteringShed && GetIsInHall(Driver))
	{
		Driver.Car->SetIsStowed(true);
	}
	if (not Driver.bIsLeavingShed)
	{
		return;
	}
	if (not GetIsInHall(Driver))
	{
		Driver.bIsLeavingShed = false;
		Driver.Car->SetIsStowed(false);
		UE_LOG(LogShieldRailTraffic, Log, TEXT("SHIELD_RAIL_CAR_OUT player=%d car=%s"), GetBase()->GetOwningPlayer(),
		       *Driver.Car->GetName());
		return;
	}
	// Whatever else woke the turret up.
	Driver.Car->SetIsStowed(true);
	const FShieldRailSpot Parking = FindFreeParking(FVector2D(Driver.Car->GetActorLocation()));
	if (not Driver.bHasGoal && Parking.GetIsValid())
	{
		SetGoal(Driver, ShieldRailTravel::GetLocation(GetBase()->GetState().GetNetwork(), Parking), false);
	}
}

AShieldRailCar* UShieldRailTrafficComponent::FindCarOfTurret(const AActor* Turret) const
{
	const FShieldRailDriver* Driver = M_Drivers.FindByPredicate([Turret](const FShieldRailDriver& Candidate)
	{
		return IsValid(Candidate.Car) && Turret != nullptr && Candidate.Car->GetTurret() == Turret;
	});
	return Driver == nullptr ? nullptr : Driver->Car.Get();
}

bool UShieldRailTrafficComponent::OrderCar(AShieldRailCar& Car, const FVector& Location)
{
	FShieldRailDriver* Driver = M_Drivers.FindByPredicate([&Car](const FShieldRailDriver& Candidate)
	{
		return Candidate.Car == &Car;
	});
	if (Driver == nullptr)
	{
		return false;
	}
	Driver->MadeWayFor.Reset();
	SetGoal(*Driver, Location, true);
	return Car.GetIsDriving() || Driver->bIsWaiting;
}

AShieldRailCar* UShieldRailTrafficComponent::AddAmmoCar(const FShieldRailCarDesign& Design)
{
	return AddCar(EShieldRailCarKind::Ammo, Design);
}

AShieldRailCar* UShieldRailTrafficComponent::AddCart(const FShieldRailCarDesign& Design)
{
	return AddCar(EShieldRailCarKind::Cart, Design);
}

FShieldRailDriver* UShieldRailTrafficComponent::FindDriver(const AShieldRailCar& Car)
{
	return M_Drivers.FindByPredicate([&Car](const FShieldRailDriver& Driver) { return Driver.Car == &Car; });
}

const FShieldRailDriver* UShieldRailTrafficComponent::FindDriver(const AShieldRailCar& Car) const
{
	return M_Drivers.FindByPredicate([&Car](const FShieldRailDriver& Driver) { return Driver.Car == &Car; });
}

void UShieldRailTrafficComponent::DriveCart(AShieldRailCar& Car, const FVector& Place)
{
	FShieldRailDriver* Driver = FindDriver(Car);
	if (Driver == nullptr)
	{
		return;
	}
	Driver->bIsEnteringShed = false;
	Driver->bIsLeavingShed = GetIsInHall(*Driver);
	// Also when it was on its way there before and got lost.
	Driver->bHasGoal = false;
	SetGoal(*Driver, Place, true);
}

void UShieldRailTrafficComponent::DriveCartIntoHall(AShieldRailCar& Car)
{
	FShieldRailDriver* Driver = FindDriver(Car);
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailSpot Spot = ShieldRailExit::FindCarSpot(Network);
	if (Driver == nullptr || not Spot.GetIsValid())
	{
		return;
	}
	Driver->bIsEnteringShed = true;
	Driver->bHasGoal = false;
	SetGoal(*Driver, ShieldRailTravel::GetLocation(Network, Spot), true);
}

bool UShieldRailTrafficComponent::GetCanEnterHall(const AShieldRailCar& Car) const
{
	const AShieldRailShed* Shed = GetBase()->GetShed();
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailSpot Spot = ShieldRailExit::FindCarSpot(Network);
	const bool bIsOpen = IsValid(Shed) && Shed->GetState() == EShieldRailShedState::Standing && Spot.GetIsValid();
	const bool bIsTaken = M_Drivers.ContainsByPredicate([this, &Car](const FShieldRailDriver& Driver)
	{
		return Driver.Car != &Car && (Driver.bIsEnteringShed || Driver.bIsLeavingShed || GetIsInHall(Driver));
	});
	const FShieldRailSpot From = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Car.GetActorLocation()));
	FShieldRailWay Way;
	return bIsOpen && not bIsTaken && From.GetIsValid() && ShieldRailTravel::FindRoute(Network, From, Spot, Way);
}

bool UShieldRailTrafficComponent::GetIsMakingWay(const AShieldRailCar& Car) const
{
	const FShieldRailDriver* Driver = FindDriver(Car);
	if (Driver == nullptr)
	{
		return false;
	}
	const bool bIsAside = Driver->bMayGoAside && not Driver->MadeWayFor.IsExplicitlyNull();
	return Driver->bIsWaiting || Driver->bMakesWayForTrain || bIsAside;
}

bool UShieldRailTrafficComponent::GetIsInHall(const AShieldRailCar& Car) const
{
	const FShieldRailDriver* Driver = FindDriver(Car);
	return Driver != nullptr && GetIsInHall(*Driver);
}

bool UShieldRailTrafficComponent::GetIsCartBeforeDoor() const
{
	return M_Drivers.ContainsByPredicate([](const FShieldRailDriver& Driver)
	{
		return Driver.bIsEnteringShed && IsValid(Driver.Car) && Driver.Car->GetIsDriving() && not Driver.bIsWaiting &&
			Driver.Car->GetRoute().GetLength() - Driver.Car->GetRouteDistance() < ShieldRailTrafficPrivate::DoorOpensAt;
	});
}

bool UShieldRailTrafficComponent::GetMustWaitForDoor(const FShieldRailDriver& Driver) const
{
	const AShieldRailShed* Shed = GetBase()->GetShed();
	if (not Driver.bIsEnteringShed || Driver.bIsWaiting || not IsValid(Shed) || Shed->GetIsOpen())
	{
		return false;
	}
	const double Left = Driver.Car->GetRoute().GetLength() - Driver.Car->GetRouteDistance();
	return Left < ShieldRailTrafficPrivate::DoorWaitAt && not GetIsInHall(Driver);
}

bool UShieldRailTrafficComponent::GetHasWay(const AShieldRailCar& Car, const FVector& Place) const
{
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailSpot From = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Car.GetActorLocation()));
	const FShieldRailSpot Goal = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Place), false, GetSpurs());
	FShieldRailWay Way;
	return From.GetIsValid() && Goal.GetIsValid() && ShieldRailTravel::FindRoute(Network, From, Goal, Way);
}

void UShieldRailTrafficComponent::SetIsBusy(const AShieldRailCar& Car, const bool bIsBusy)
{
	FShieldRailDriver* Driver = FindDriver(Car);
	if (Driver == nullptr || Driver->bIsBusy == bIsBusy)
	{
		return;
	}
	Driver->bIsBusy = bIsBusy;
	if (bIsBusy)
	{
		return;
	}
	// Those behind it were patient because it was busy. Now it can go aside: they ask for that, and wait anew.
	for (FShieldRailDriver& Other : M_Drivers)
	{
		if (&Other != Driver && IsValid(Other.Car) && Other.HeldSeconds > 0.0 && FindInTheWay(Other) == Driver)
		{
			Other.HeldSeconds = 0.0;
		}
	}
}

void UShieldRailTrafficComponent::LetGoAside(const AShieldRailCar& Car)
{
	if (FShieldRailDriver* Driver = FindDriver(Car))
	{
		Driver->bMayGoAside = true;
	}
}

bool UShieldRailTrafficComponent::GetIsHoldingUpOthers(const AShieldRailCar& Car)
{
	const FShieldRailDriver* Driver = FindDriver(Car);
	if (Driver == nullptr)
	{
		return false;
	}
	if (M_TrainPresence.GetIsThere() && ShieldRailTrainRightOfWay::FindMeeting(MakeCarOnTrack(*Driver), M_TrainPresence) !=
		EShieldRailTrainMeeting::None)
	{
		return true;
	}
	return M_Drivers.ContainsByPredicate([this, Driver](const FShieldRailDriver& Other)
	{
		if (&Other == Driver || not IsValid(Other.Car))
		{
			return false;
		}
		const bool bStandsBehind = Other.HeldSeconds > 0.0 && FindInTheWay(Other) == Driver;
		return bStandsBehind || (Other.bIsWaiting && Other.WaitsFor == Driver->Car);
	});
}

TOptional<FVector> UShieldRailTrafficComponent::FindPlaceOnTrack(const FVector& Point) const
{
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Point), false, GetSpurs());
	return Spot.GetIsValid() ? TOptional<FVector>(ShieldRailTravel::GetLocation(Network, Spot)) : TOptional<FVector>();
}

TArray<FTransform> UShieldRailTrafficComponent::GetCartPlaces() const
{
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	TArray<FTransform> Places;
	for (const FShieldRailSpot& Spot : GetCartSpots(Network))
	{
		Places.Add(ShieldRailTravel::GetPlace(Network, Spot));
	}
	return Places;
}

TArray<FShieldRailSpot> UShieldRailTrafficComponent::GetCartSpots(const FShieldRailNetwork& Network) const
{
	return ShieldRailTravel::GetParkingSpots(Network, ShieldRailTrafficPrivate::PostSpacing, GetSpurs());
}

bool UShieldRailTrafficComponent::GetHasArrived(const AShieldRailCar& Car) const
{
	constexpr double SamePlace = 150.0;
	return M_Drivers.ContainsByPredicate([&Car](const FShieldRailDriver& Driver)
	{
		return Driver.Car == &Car && Driver.bHasGoal && not Driver.bIsWaiting && not Driver.bMakesWayForTrain &&
			not Car.GetIsDriving() &&
			FVector::Dist2D(Driver.Goal, Car.GetActorLocation()) < SamePlace;
	});
}

TOptional<FVector> UShieldRailTrafficComponent::FindLoadingPlace(const double LargestDistance) const
{
	const FShieldRailBaseState& State = GetBase()->GetState();
	const FShieldRailPlatform* HQ = State.FindHQ();
	if (HQ == nullptr || State.GetIsHQLost())
	{
		return {};
	}
	const FShieldRailSpot Spot = FindFreeParking(HQ->Region.Centre);
	const FVector Place = ShieldRailTravel::GetLocation(State.GetNetwork(), Spot);
	const bool bIsNear = Spot.GetIsValid() && HQ->Region.GetOutline().GetDistance(FVector2D(Place)) < LargestDistance;
	return bIsNear ? TOptional<FVector>(Place) : TOptional<FVector>();
}

void UShieldRailTrafficComponent::ReleaseCar(AShieldRailCar& Car)
{
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		Driver.bIsOrdered = Driver.bIsOrdered && Driver.Car != &Car;
	}
}

void UShieldRailTrafficComponent::LoseCarsInHall()
{
	for (const FShieldRailDriver& Driver : M_Drivers)
	{
		if (GetIsInHall(Driver))
		{
			Driver.Car->Destroy();
		}
	}
	M_Drivers.RemoveAll([](const FShieldRailDriver& Driver) { return not IsValid(Driver.Car); });
}

void UShieldRailTrafficComponent::Think()
{
	M_Drivers.RemoveAll([](const FShieldRailDriver& Driver) { return not IsValid(Driver.Car) || not Driver.Car->GetIsAlive(); });
	FollowTrain();
	KeepCrane();
	LookForThreats();
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		if (Driver.Car->GetKind() == EShieldRailCarKind::Crane && not Driver.bIsOrdered &&
			Driver.MadeWayFor.IsExplicitlyNull())
		{
			ThinkCrane(Driver);
		}
	}
	ThinkMadeWay();
	ThinkGuns();
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		ThinkLeaving(Driver);
	}
	ThinkWaiting();
	const int32 Revision = GetBase()->GetState().GetTravelRevision();
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		const bool bHasToDrive = Driver.RouteRevision != Revision || GetStandsOnTrainTrack(Driver);
		if (Driver.bHasGoal && bHasToDrive && not Driver.bMakesWayForTrain)
		{
			DriveToGoal(Driver);
		}
	}
	SolveMeetingsAhead();
	ThinkTrain();
}

void UShieldRailTrafficComponent::KeepCrane()
{
	const bool bHasCrane = M_Drivers.ContainsByPredicate([](const FShieldRailDriver& Driver)
	{
		return Driver.Car->GetKind() == EShieldRailCarKind::Crane;
	});
	const double Now = GetWorld()->GetTimeSeconds();
	if (bHasCrane)
	{
		M_CraneBackAt = Now + ShieldRailTrafficPrivate::GetSettings().CraneReturnSeconds;
		return;
	}
	if (Now >= M_CraneBackAt)
	{
		AddCar(EShieldRailCarKind::Crane, ShieldRailTrafficPrivate::GetSettings().CraneCar);
	}
}

void UShieldRailTrafficComponent::LookForThreats()
{
	const FShieldRailPlatform* HQ = GetBase()->GetState().FindHQ();
	UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
	if (bM_IsLookingForThreats || HQ == nullptr || not IsValid(Units) || GetGunCarCount() == 0)
	{
		return;
	}
	bM_IsLookingForThreats = true;
	Units->RequestClosestTargets(
		FVector(HQ->Region.Centre, HQ->TopHeight), ShieldRailTrafficPrivate::ThreatRadius,
		ShieldRailTrafficPrivate::ThreatCount, GetBase()->GetOwningPlayer(), ETargetPreference::Tank,
		[WeakThis = TWeakObjectPtr<UShieldRailTrafficComponent>(this)](const TArray<AActor*>& Targets)
		{
			UShieldRailTrafficComponent* This = WeakThis.Get();
			if (not IsValid(This))
			{
				return;
			}
			This->bM_IsLookingForThreats = false;
			This->M_Threats.Reset();
			for (const AActor* Target : Targets)
			{
				if (IsValid(Target))
				{
					This->M_Threats.Add(Target->GetActorLocation());
				}
			}
		});
}

void UShieldRailTrafficComponent::ThinkCrane(FShieldRailDriver& Driver) const
{
	for (const FShieldRailTenant& Tenant : GetBase()->GetTenants())
	{
		const ABuildingExpansion* Building = Cast<ABuildingExpansion>(Tenant.Building.Get());
		if (IsValid(Building) && not Building->GetIsStanding())
		{
			SetGoal(Driver, Building->GetActorLocation(), false);
			Driver.Car->PointBoomAt(Building->GetActorLocation());
			return;
		}
	}
	const UShieldRailHQBaysComponent* Bays = GetBase()->FindComponentByClass<UShieldRailHQBaysComponent>();
	if (const ABuildingExpansion* Bay = IsValid(Bays) ? Bays->FindUnfinishedBay() : nullptr)
	{
		SetGoal(Driver, Bay->GetActorLocation(), false);
		Driver.Car->PointBoomAt(Bay->GetActorLocation());
		return;
	}
	LeaveCartPlace(Driver);
}

bool UShieldRailTrafficComponent::GetCanStayWhereItMadeWay(const FShieldRailDriver& Driver) const
{
	const bool bMadeWay = Driver.bIsWaiting || Driver.bMakesWayForTrain;
	if (not bMadeWay || Driver.Car->GetIsDriving())
	{
		return false;
	}
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailSpot Here = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Driver.Car->GetActorLocation()));
	const FShieldRailStretch* Stretch = Network.FindStretch(Here.StretchId);
	const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : Network.FindTrack(Stretch->TrackId);
	return Track != nullptr && Track->Source != EShieldRailTrackSource::Passing;
}

bool UShieldRailTrafficComponent::GetCanBeSentAway(const FShieldRailDriver& Driver)
{
	return not Driver.bIsOrdered && GetIsParked(Driver);
}

bool UShieldRailTrafficComponent::GetIsParked(const FShieldRailDriver& Driver)
{
	return IsValid(Driver.Car) && not Driver.Car->GetIsDriving() && not Driver.bIsBusy &&
		not Driver.bIsWaiting && not Driver.bIsLeavingShed && not Driver.bMakesWayForTrain;
}

void UShieldRailTrafficComponent::LeaveCartPlace(FShieldRailDriver& Driver) const
{
	// A crane without work can wait for ever: the armoured train does not go home for it.
	Driver.TrainSeconds = 0.0;
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailDriver* Passer = M_Drivers.FindByPredicate([&Driver](const FShieldRailDriver& Other)
	{
		return IsValid(Other.Car) && Other.Car == Driver.WaitsFor;
	});
	const bool bIsBehindCart = Driver.bIsWaiting && not Driver.Car->GetIsDriving() && Passer != nullptr &&
		Passer->Car->GetKind() == EShieldRailCarKind::Cart && not Passer->Car->GetIsDriving() && not Passer->bIsWaiting;
	if (bIsBehindCart || GetCanStayWhereItMadeWay(Driver))
	{
		// It stays where it made way: it has no work, and back at its old place it would be in the way again.
		Driver.bMakesWayForTrain = false;
		SetGoal(Driver, Driver.Car->GetActorLocation(), false);
		EndWaiting(Driver);
		return;
	}
	const FShieldRailSpot Goal = Driver.bHasGoal ? FindGoalSpot(Driver) : FShieldRailSpot();
	if (not Goal.GetIsValid())
	{
		return;
	}
	const FVector Place = ShieldRailTravel::GetLocation(Network, Goal);
	const bool bIsAtCart = M_Drivers.ContainsByPredicate([&Place](const FShieldRailDriver& Other)
	{
		return IsValid(Other.Car) && Other.Car->GetKind() == EShieldRailCarKind::Cart && Other.bHasGoal &&
			FVector::Dist2D(Other.Goal, Place) < ShieldRailTrafficPrivate::SafeDistance;
	});
	const FShieldRailSpot Parking = bIsAtCart ? FindFreeParking(FVector2D(Place)) : FShieldRailSpot();
	if (Parking.GetIsValid())
	{
		SetGoal(Driver, ShieldRailTravel::GetLocation(Network, Parking), false);
	}
}

TArray<FVector> UShieldRailTrafficComponent::GetGuardPosts(const int32 Count) const
{
	using namespace ShieldRailTrafficPrivate;
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FVector Home(GetBase()->GetState().FindHQ()->Region.Centre, 0.0);
	TArray<FVector> Free;
	const TArray<FShieldRailObstacle> Spurs = GetSpurs();
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, PostSpacing, Spurs))
	{
		const FVector Location = ShieldRailTravel::GetLocation(Network, Spot);
		const bool bIsAtCrane = M_Drivers.ContainsByPredicate([&Location](const FShieldRailDriver& Driver)
		{
			const bool bIsKeptClear = IsValid(Driver.Car) && (Driver.Car->GetKind() == EShieldRailCarKind::Crane ||
				Driver.Car->GetKind() == EShieldRailCarKind::Cart);
			return bIsKeptClear && FVector::Dist2D(
				Driver.bHasGoal ? Driver.Goal : Driver.Car->GetActorLocation(), Location) < CraneClearance;
		});
		const double Now = GetWorld()->GetTimeSeconds();
		const bool bIsInTheWay = M_BadPosts.ContainsByPredicate([&Location, Now](const TPair<FVector, double>& Bad)
		{
			return Now < Bad.Value && FVector::Dist2D(Bad.Key, Location) < BadPostReach;
		});
		if (not bIsAtCrane && not bIsInTheWay)
		{
			Free.Add(Location);
		}
	}
	TArray<FVector> Posts;
	while (Posts.Num() < Count && not Free.IsEmpty())
	{
		// The nearest to an enemy; without one, as far from the HQ and the other guns as the track goes.
		int32 Best = 0;
		double BestScore = -UE_DOUBLE_BIG_NUMBER;
		for (int32 Index = 0; Index < Free.Num(); ++Index)
		{
			double Score = FVector::Dist2D(Free[Index], Home) * 0.5;
			for (const FVector& Post : Posts)
			{
				Score = FMath::Min(Score, FVector::Dist2D(Free[Index], Post));
			}
			if (not M_Threats.IsEmpty())
			{
				Score = -FVector::Dist2D(Free[Index], M_Threats[Posts.Num() % M_Threats.Num()]);
			}
			if (Score > BestScore)
			{
				Best = Index;
				BestScore = Score;
			}
		}
		const FVector Post = Free[Best];
		Posts.Add(Post);
		Free.RemoveAll([&Post](const FVector& Other) { return FVector::Dist2D(Post, Other) < SmallestPostDistance; });
	}
	return Posts;
}

void UShieldRailTrafficComponent::ThinkMadeWay()
{
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		if (Driver.MadeWayFor.IsExplicitlyNull())
		{
			continue;
		}
		Driver.AsideSeconds += ShieldRailTrafficPrivate::ThinkSeconds;
		const AShieldRailCar* PasserCar = Driver.MadeWayFor.Get();
		const FShieldRailDriver* Passer = IsValid(PasserCar) ? FindDriver(*PasserCar) : nullptr;
		// A passer that waits drives away from the place at first, and comes back.
		const bool bIsPast = Passer == nullptr || (not Passer->bIsWaiting && not Passer->bMakesWayForTrain &&
			ShieldRailMeetings::GetIsPast(MakeMover(*Passer), Driver.LeftPlace));
		if (bIsPast || Driver.AsideSeconds > ShieldRailTrafficPrivate::LongestWait)
		{
			Driver.MadeWayFor.Reset();
		}
	}
}

void UShieldRailTrafficComponent::ThinkGuns()
{
	TArray<FShieldRailDriver*> Guards;
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		if (Driver.Car->GetKind() == EShieldRailCarKind::Gun && not Driver.bIsOrdered)
		{
			Guards.Add(&Driver);
		}
	}
	if (Guards.IsEmpty() || not GetBase()->GetHasHeadquarters())
	{
		return;
	}
	for (const FVector& Post : GetGuardPosts(Guards.Num()))
	{
		int32 Nearest = 0;
		for (int32 Index = 1; Index < Guards.Num(); ++Index)
		{
			const double Distance = FVector::Dist2D(Guards[Index]->Car->GetActorLocation(), Post);
			Nearest = Distance < FVector::Dist2D(Guards[Nearest]->Car->GetActorLocation(), Post) ? Index : Nearest;
		}
		// One that makes way keeps its post, so that no other gun goes there meanwhile.
		if (Guards[Nearest]->MadeWayFor.IsExplicitlyNull())
		{
			SetGoal(*Guards[Nearest], Post, false);
		}
		Guards.RemoveAt(Nearest);
	}
}

void UShieldRailTrafficComponent::SetGoal(FShieldRailDriver& Driver, const FVector& Goal, const bool bIsOrdered) const
{
	Driver.bIsOrdered = bIsOrdered;
	if (Driver.bHasGoal && FVector::Dist2D(Driver.Goal, Goal) < ShieldRailTrafficPrivate::SameGoal)
	{
		return;
	}
	Driver.Goal = Goal;
	Driver.bHasGoal = true;
	DriveToGoal(Driver);
}

void UShieldRailTrafficComponent::DriveToGoal(FShieldRailDriver& Driver) const
{
	if (Driver.bIsWaiting || Driver.bMakesWayForTrain)
	{
		return;
	}
	const FShieldRailNetwork& Network = GetOpenNetwork();
	Driver.RouteRevision = GetBase()->GetState().GetTravelRevision();
	const FShieldRailSpot From =
		ShieldRailTravel::FindNearestSpot(Network, FVector2D(Driver.Car->GetActorLocation()));
	const FShieldRailSpot Goal = FindGoalSpot(Driver);
	const bool bIsStranded = From.GetIsValid() && FVector::Dist2D(ShieldRailTravel::GetLocation(Network, From),
		Driver.Car->GetActorLocation()) > ShieldRailTrafficPrivate::StrandedDistance;
	FShieldRailWay Route;
	if (not bIsStranded && From.GetIsValid() && Goal.GetIsValid() && ShieldRailTravel::FindRoute(Network, From, Goal, Route))
	{
		Driver.Car->DriveRoute(Route);
		return;
	}
	Driver.Car->StopDriving();
	if (M_ClosedNetwork.IsSet() && not bIsStranded)
	{
		// Perhaps only the train is in between: it looks again soon.
		Driver.RouteRevision = INDEX_NONE;
	}
}

TOptional<FVector> UShieldRailTrafficComponent::TakeWantedPassingPlace()
{
	const TOptional<FVector> Place = M_WantedPassingPlace;
	M_WantedPassingPlace.Reset();
	return Place;
}

FShieldRailMover UShieldRailTrafficComponent::MakeMover(const FShieldRailDriver& Driver) const
{
	FShieldRailMover Mover;
	Mover.Location = Driver.Car->GetActorLocation();
	Mover.Way = Driver.Car->GetRoute();
	Mover.Distance = Driver.Car->GetRouteDistance();
	Mover.Speed = FMath::Max(1.0, Driver.Car->GetTopSpeed());
	Mover.bIsDriving = Driver.Car->GetIsDriving();
	return Mover;
}

FShieldRailMover UShieldRailTrafficComponent::MakeOnwardMover(const FShieldRailDriver& Driver) const
{
	const FShieldRailNetwork& Network = GetOpenNetwork();
	FShieldRailMover Mover = MakeMover(Driver);
	Mover.Distance = 0.0;
	const FShieldRailSpot From = ShieldRailTravel::FindNearestSpot(Network, FVector2D(Mover.Location));
	const FShieldRailSpot Goal = FindGoalSpot(Driver);
	Mover.bIsDriving = From.GetIsValid() && Goal.GetIsValid() &&
		ShieldRailTravel::FindRoute(Network, From, Goal, Mover.Way) && Mover.Way.Points.Num() > 1;
	return Mover;
}

bool UShieldRailTrafficComponent::GetIsWaitedFor(const FShieldRailDriver& Driver) const
{
	return M_Drivers.ContainsByPredicate([&Driver](const FShieldRailDriver& Other)
	{
		return Other.bIsWaiting && Other.WaitsFor == Driver.Car;
	});
}

void UShieldRailTrafficComponent::EndWaiting(FShieldRailDriver& Driver) const
{
	Driver.bIsWaiting = false;
	Driver.WaitsFor.Reset();
	Driver.WaitSeconds = 0.0;
	DriveToGoal(Driver);
}

void UShieldRailTrafficComponent::ThinkWaiting()
{
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		if (Driver.bIsWaiting)
		{
			Driver.WaitSeconds += ShieldRailTrafficPrivate::ThinkSeconds;
			// Cars without an order have time.
			Driver.KeptSeconds += Driver.bIsOrdered ? ShieldRailTrafficPrivate::ThinkSeconds : 0.0;
			ThinkWaiting(Driver);
		}
		else if (Driver.KeptSeconds > 0.0 && GetHasArrived(*Driver.Car))
		{
			Driver.KeptSeconds = 0.0;
		}
	}
}

void UShieldRailTrafficComponent::ThinkWaiting(FShieldRailDriver& Driver)
{
	using namespace ShieldRailTrafficPrivate;
	const FShieldRailBaseState& State = GetBase()->GetState();
	const bool bIsUnderWay = Driver.Car->GetIsDriving();
	const bool bTakesTooLong = Driver.WaitSeconds > (bIsUnderWay ? LongestDriveToWait : LongestWait);
	const FShieldRailDriver* Passer = M_Drivers.FindByPredicate([&Driver](const FShieldRailDriver& Other)
	{
		return Other.Car == Driver.WaitsFor;
	});
	// Track was cut or laid, or the other one goes somewhere else now.
	const bool bIsPlaceBad = Driver.RouteRevision != State.GetTravelRevision() || (Passer != nullptr &&
		Passer->Car->GetIsDriving() &&
		not ShieldRailMeetings::GetIsClearOf(State.GetNetwork(), Driver.WaitingPlace, MakeMover(*Passer)));
	if (bTakesTooLong || bIsPlaceBad || Passer == nullptr)
	{
		EndWaiting(Driver);
		return;
	}
	if (bIsUnderWay)
	{
		return;
	}
	const FShieldRailMover Onward = MakeOnwardMover(Driver);
	if (GetIsParked(*Passer) && ShieldRailMeetings::GetWillMeet(Onward, MakeMover(*Passer)))
	{
		// The other one has arrived and would stand in the way for good: now that one has to make way.
		EndWaiting(Driver);
		return;
	}
	if (not ShieldRailMeetings::GetCanGoOn(Onward, MakeMover(*Passer)))
	{
		return;
	}
	// Another one may come right behind.
	for (const FShieldRailDriver& Next : M_Drivers)
	{
		if (Next.Car == Driver.Car || Next.bIsWaiting || Next.bIsLeavingShed || not Next.Car->GetIsDriving())
		{
			continue;
		}
		const FShieldRailMover Mover = MakeMover(Next);
		if (not ShieldRailMeetings::GetCanGoOn(Onward, Mover) &&
			ShieldRailMeetings::GetIsClearOf(State.GetNetwork(), Driver.WaitingPlace, Mover))
		{
			Driver.WaitsFor = Next.Car;
			return;
		}
	}
	EndWaiting(Driver);
}

void UShieldRailTrafficComponent::SolveMeetingsAhead()
{
	for (int32 FirstIndex = 0; FirstIndex < M_Drivers.Num(); ++FirstIndex)
	{
		for (int32 SecondIndex = FirstIndex + 1; SecondIndex < M_Drivers.Num(); ++SecondIndex)
		{
			FShieldRailDriver& First = M_Drivers[FirstIndex];
			FShieldRailDriver& Second = M_Drivers[SecondIndex];
			// One that is still on its way to a waiting place can meet a third car there.
			const bool bCanSolve = not (First.bIsWaiting && Second.bIsWaiting) &&
				(not First.bIsWaiting || First.Car->GetIsDriving()) && (not Second.bIsWaiting || Second.Car->GetIsDriving()) &&
				not First.bIsLeavingShed && not Second.bIsLeavingShed;
			if (bCanSolve && ShieldRailMeetings::GetWillMeet(MakeMover(First), MakeMover(Second)))
			{
				TryArrangeMeeting(First, Second);
			}
		}
	}
}

bool UShieldRailTrafficComponent::FindWaitingPlace(
	const FShieldRailDriver& Waiter, const FShieldRailDriver& Passer, FShieldRailWaitingPlace& OutPlace) const
{
	// Others wait until this one is by, or the other one goes nowhere. One that stands can go aside, whoever waits for it.
	const bool bIsAwaited = Waiter.Car->GetIsDriving() && GetIsWaitedFor(Waiter);
	const bool bIsHeld = Waiter.HeldSeconds > 0.0 || Passer.HeldSeconds > 0.0;
	// One that let the train by moves again only for a car that already stands before it.
	const bool bMustStayForTrain = Waiter.bMakesWayForTrain && (Waiter.Car->GetIsDriving() || not bIsHeld);
	if (Waiter.bIsLeavingShed || Waiter.bIsBusy || bMustStayForTrain || bIsAwaited || not Passer.Car->GetIsDriving())
	{
		return false;
	}
	const int32 RouteCount = bIsHeld ? ShieldRailTrafficPrivate::RouteCountWhenHeld : ShieldRailMeetings::DefaultRouteCount;
	TArray<FShieldRailMover> UnderWay;
	for (const FShieldRailDriver& Other : M_Drivers)
	{
		if (IsValid(Other.Car) && Other.Car != Waiter.Car && Other.bIsWaiting && Other.Car->GetIsDriving())
		{
			UnderWay.Add(MakeMover(Other));
		}
	}
	const FShieldRailMover WaiterMover = MakeMover(Waiter);
	const FShieldRailMover PasserMover = MakeMover(Passer);
	const TArray<FVector> Taken = GetTakenPlaces(Waiter, &Passer);
	if (ShieldRailMeetings::FindWaitingPlace(
		GetOpenNetwork(), WaiterMover, PasserMover, Taken, OutPlace, UnderWay, RouteCount))
	{
		return true;
	}
	if (not UnderWay.IsEmpty() && ShieldRailMeetings::FindWaitingPlace(
		GetOpenNetwork(), WaiterMover, PasserMover, Taken, OutPlace, UnderWay, ShieldRailTrafficPrivate::RouteCountWhenHeld))
	{
		return true;
	}
	// A place behind another car that makes way is still better than none.
	return not UnderWay.IsEmpty() && ShieldRailMeetings::FindWaitingPlace(
		GetOpenNetwork(), WaiterMover, PasserMover, Taken, OutPlace, {}, RouteCount);
}

TArray<FVector> UShieldRailTrafficComponent::GetTakenPlaces(
	const FShieldRailDriver& Waiter, const FShieldRailDriver* Passer) const
{
	TArray<FVector> Taken;
	for (const FShieldRailDriver& Other : M_Drivers)
	{
		if (not IsValid(Other.Car) || Other.Car == Waiter.Car || (Passer != nullptr && Other.Car == Passer->Car))
		{
			continue;
		}
		if (Other.bIsWaiting || Other.bMakesWayForTrain)
		{
			Taken.Add(Other.WaitingPlace);
		}
		else if (not Other.Car->GetIsDriving())
		{
			Taken.Add(Other.Car->GetActorLocation());
		}
		else if (const TOptional<FVector> Stop = MakeMover(Other).GetStopWithin(ShieldRailTrafficPrivate::LongestDriveToWait))
		{
			// It is about to stand there: a car that waits beside it would be shut in.
			Taken.Add(Stop.GetValue());
		}
	}
	return Taken;
}

void UShieldRailTrafficComponent::StartWaiting(
	FShieldRailDriver& Waiter, const FShieldRailDriver& Passer, const FShieldRailWaitingPlace& Place)
{
	if (not Waiter.bHasGoal)
	{
		// It comes back to where it stood.
		Waiter.Goal = Waiter.Car->GetActorLocation();
		Waiter.bHasGoal = true;
	}
	Waiter.bIsWaiting = true;
	Waiter.bMakesWayForTrain = false;
	Waiter.WaitsFor = Passer.Car;
	Waiter.WaitingPlace = Place.Location;
	Waiter.WaitSeconds = 0.0;
	Waiter.HeldSeconds = 0.0;
	Waiter.RouteRevision = GetBase()->GetState().GetTravelRevision();
	Waiter.Car->DriveRoute(Place.Way);
	++M_WaitCount;
	UE_LOG(LogShieldRailTraffic, Log, TEXT("SHIELD_RAIL_WAIT player=%d car=%s for=%s at=%s seconds=%.0f"),
	       GetBase()->GetOwningPlayer(), *Waiter.Car->GetName(), *Passer.Car->GetName(),
	       *Place.Location.ToCompactString(), Place.Seconds);
}

bool UShieldRailTrafficComponent::TryArrangeWithWaiter(FShieldRailDriver& Free, FShieldRailDriver& Waiter)
{
	if (Waiter.WaitsFor == Free.Car)
	{
		return false;
	}
	FShieldRailWaitingPlace Place;
	const bool bDoesFreeGoFirst = Free.KeptSeconds > Waiter.KeptSeconds;
	if (not bDoesFreeGoFirst && Waiter.Car->GetIsDriving() && FindWaitingPlace(Free, Waiter, Place))
	{
		StartWaiting(Free, Waiter, Place);
		return true;
	}
	// It waits in the way of this one, or drives towards it: another place then.
	if (FindWaitingPlace(Waiter, Free, Place))
	{
		StartWaiting(Waiter, Free, Place);
		return true;
	}
	if (bDoesFreeGoFirst && Waiter.Car->GetIsDriving() && FindWaitingPlace(Free, Waiter, Place))
	{
		StartWaiting(Free, Waiter, Place);
		return true;
	}
	return false;
}

bool UShieldRailTrafficComponent::TryMoveWaiter(FShieldRailDriver& Waiter, const FShieldRailDriver& Other)
{
	const FShieldRailDriver* Passer = not Waiter.WaitsFor.IsValid() ? nullptr : FindDriver(*Waiter.WaitsFor);
	FShieldRailWaitingPlace Place;
	if (Passer == nullptr || not FindWaitingPlace(Waiter, *Passer, Place))
	{
		return false;
	}
	FShieldRailMover Moving = MakeMover(Waiter);
	Moving.Way = Place.Way;
	Moving.Distance = 0.0;
	Moving.bIsDriving = true;
	if (ShieldRailMeetings::GetWillMeet(Moving, MakeMover(Other)))
	{
		return false;
	}
	StartWaiting(Waiter, *Passer, Place);
	return true;
}

bool UShieldRailTrafficComponent::TryArrangeMeeting(FShieldRailDriver& First, FShieldRailDriver& Second)
{
	if (First.bIsWaiting && Second.bIsWaiting)
	{
		// Both make way for a third one, and one of the two places is behind the other car.
		return TryMoveWaiter(First, Second) || TryMoveWaiter(Second, First);
	}
	if (First.bIsWaiting || Second.bIsWaiting)
	{
		return TryArrangeWithWaiter(First.bIsWaiting ? Second : First, First.bIsWaiting ? First : Second);
	}
	const auto GetCost = [](const FShieldRailDriver& Waiter, const FShieldRailWaitingPlace& Place)
	{
		return Place.Seconds + Waiter.KeptSeconds + (Waiter.bIsOrdered ? ShieldRailTrafficPrivate::OrderedWaitCost : 0.0) +
			(Waiter.Car->GetKind() == EShieldRailCarKind::Crane ? ShieldRailTrafficPrivate::CraneWaitCost : 0.0);
	};
	FShieldRailWaitingPlace FirstPlace;
	FShieldRailWaitingPlace SecondPlace;
	const bool bCanFirstWait = FindWaitingPlace(First, Second, FirstPlace);
	const bool bCanSecondWait = FindWaitingPlace(Second, First, SecondPlace);
	if (not bCanFirstWait && not bCanSecondWait)
	{
		const FShieldRailMover Driving = MakeMover(First.Car->GetIsDriving() ? First : Second);
		const double Gap = FVector::Dist2D(First.Car->GetActorLocation(), Second.Car->GetActorLocation());
		M_WantedPassingPlace = Driving.Way.GetLocation(Driving.Distance + Gap * 0.5);
		return false;
	}
	const bool bDoesFirstWait = bCanFirstWait &&
		(not bCanSecondWait || GetCost(First, FirstPlace) <= GetCost(Second, SecondPlace));
	FShieldRailDriver& Waiter = bDoesFirstWait ? First : Second;
	const FShieldRailDriver& Passer = bDoesFirstWait ? Second : First;
	StartWaiting(Waiter, Passer, bDoesFirstWait ? FirstPlace : SecondPlace);
	return true;
}

bool UShieldRailTrafficComponent::GetMustLetIn(const FShieldRailDriver& Driver) const
{
	return M_Drivers.ContainsByPredicate([this, &Driver](const FShieldRailDriver& Other)
	{
		return Other.bIsWaiting && IsValid(Other.Car) && Other.WaitsFor == Driver.Car &&
			ShieldRailMeetings::GetMustLetIn(MakeMover(Driver), MakeMover(Other));
	});
}

bool UShieldRailTrafficComponent::GetIsCraneAt(const AActor& Building) const
{
	return M_Drivers.ContainsByPredicate([&Building](const FShieldRailDriver& Driver)
	{
		return IsValid(Driver.Car) && Driver.Car->GetKind() == EShieldRailCarKind::Crane && Driver.Car->GetIsAlive() &&
			not Driver.Car->GetIsDriving() && FVector::Dist2D(Driver.Car->GetActorLocation(), Building.GetActorLocation()) <
			ShieldRailTrafficPrivate::CraneReach;
	});
}

void UShieldRailTrafficComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (const AShieldRailTrain* Train = M_Train.Get(); IsValid(Train))
	{
		M_TrainPresence = Train->MakePresence();
	}
	KeepDistance(DeltaTime);
	HoldTrain();
}

void UShieldRailTrafficComponent::KeepDistance(const double Seconds)
{
	using namespace ShieldRailTrafficPrivate;
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		if (not IsValid(Driver.Car) || not Driver.Car->GetIsDriving())
		{
			continue;
		}
		const AShieldRailShed* Shed = GetBase()->GetShed();
		if (Driver.bIsLeavingShed && IsValid(Shed) && not Shed->GetIsOpen())
		{
			Driver.Car->SetIsHeld(true);
			continue;
		}
		Driver.PassSeconds = FMath::Max(0.0, Driver.PassSeconds - Seconds);
		// Nothing drives through the armoured train, however long that takes.
		if (Driver.bIsHeldByTrain || ShieldRailTrainRightOfWay::GetMustHold(
			MakeMover(Driver), M_TrainPresence, Driver.Car->GetSpeed()))
		{
			Driver.Car->SetIsHeld(true);
			continue;
		}
		Driver.bIsHeldBySupplyTrain = GetMustWaitForSupplyTrain(Driver);
		if (Driver.bIsHeldBySupplyTrain || GetMustLetIn(Driver) || GetMustWaitForDoor(Driver))
		{
			Driver.Car->SetIsHeld(true);
			continue;
		}
		FShieldRailDriver* Other = Driver.PassSeconds > 0.0 ? nullptr : FindInTheWay(Driver);
		Driver.Car->SetIsHeld(Other != nullptr);
		if (Other == nullptr)
		{
			Driver.HeldSeconds = 0.0;
			continue;
		}
		HoldBehind(Driver, *Other, Seconds);
	}
}

const FShieldRailNetwork& UShieldRailTrafficComponent::GetOpenNetwork() const
{
	return M_ClosedNetwork.IsSet() ? M_ClosedNetwork.GetValue() : GetBase()->GetState().GetNetwork();
}

FShieldRailCarOnTrack UShieldRailTrafficComponent::MakeCarOnTrack(const FShieldRailDriver& Driver) const
{
	return {MakeMover(Driver), FVector2D(Driver.Car->GetActorForwardVector()).GetSafeNormal()};
}

void UShieldRailTrafficComponent::FollowTrain()
{
	if (not M_Train.IsValid())
	{
		M_Train = AShieldRailTrain::FindForPlayer(GetWorld(), GetBase()->GetOwningPlayer());
	}
	const AShieldRailTrain* Train = M_Train.Get();
	M_TrainPresence = IsValid(Train) ? Train->MakePresence() : FShieldRailTrainPresence();
	M_ClosedNetwork.Reset();
	if (not M_TrainPresence.GetIsThere())
	{
		return;
	}
	TArray<FVector> Cars;
	for (const FShieldRailDriver& Driver : M_Drivers)
	{
		Cars.Add(Driver.Car->GetActorLocation());
	}
	M_ClosedNetwork =
		ShieldRailTrainRightOfWay::CloseTrackUnder(GetBase()->GetState().GetNetwork(), M_TrainPresence, Cars);
}

bool UShieldRailTrafficComponent::GetIsStillLetBy() const
{
	const AShieldRailCar* Car = M_LetByCar.Get();
	const FShieldRailDriver* Driver = IsValid(Car) ? FindDriver(*Car) : nullptr;
	if (Driver == nullptr || not M_TrainPresence.GetIsThere() || GetWorld()->GetTimeSeconds() > M_LetByUntil)
	{
		return false;
	}
	const bool bHasNextGoal = FVector::Dist2D(Driver->Goal, M_LetByGoal) > ShieldRailTrafficPrivate::SameGoal;
	return not bHasNextGoal || ShieldRailTrainRightOfWay::FindMeeting(MakeCarOnTrack(*Driver), M_TrainPresence) !=
		EShieldRailTrainMeeting::None;
}

void UShieldRailTrafficComponent::LetCarBy()
{
	using namespace ShieldRailTrafficPrivate;
	const double Now = GetWorld()->GetTimeSeconds();
	if (GetIsStillLetBy())
	{
		return;
	}
	if (not M_LetByCar.IsExplicitlyNull())
	{
		M_LetByCar.Reset();
		M_NextLetByAt = Now + TrainGoesOnSeconds;
	}
	const AShieldRailTrain* Train = M_Train.Get();
	if (Now < M_NextLetByAt || not IsValid(Train) || Train->GetIsShunting() || not M_TrainPresence.GetIsThere())
	{
		return;
	}
	FShieldRailDriver* Longest = nullptr;
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		const bool bIsKept = (Driver.bMakesWayForTrain || Driver.bIsHeldByTrain) && Driver.bHasGoal &&
			Driver.TrainSeconds > PatienceWithTrain;
		const bool bIsLongest = Longest == nullptr || Driver.TrainSeconds > Longest->TrainSeconds;
		if (bIsKept && bIsLongest && ShieldRailTrainRightOfWay::GetCanLetBy(
			{MakeOnwardMover(Driver), MakeCarOnTrack(Driver).Forward}, M_TrainPresence))
		{
			Longest = &Driver;
		}
	}
	if (Longest == nullptr)
	{
		return;
	}
	M_LetByCar = Longest->Car;
	M_LetByGoal = Longest->Goal;
	M_LetByUntil = Now + LongestLetBy;
	Longest->TrainSeconds = 0.0;
	UE_LOG(LogShieldRailTraffic, Log, TEXT("SHIELD_RAIL_LET_BY player=%d car=%s to=%s"), GetBase()->GetOwningPlayer(),
	       *Longest->Car->GetName(), *M_LetByGoal.ToCompactString());
}

void UShieldRailTrafficComponent::ThinkTrain()
{
	LetCarBy();
	double LongestSeconds = 0.0;
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		ThinkTrain(Driver);
		// Runs down again instead of starting over, so that a car that is sent to and fro counts as kept back too.
		const bool bIsKeptBack = Driver.bIsHeldByTrain || Driver.bMakesWayForTrain;
		Driver.TrainSeconds = FMath::Max(
			0.0, Driver.TrainSeconds + (bIsKeptBack ? 1.0 : -1.0) * ShieldRailTrafficPrivate::ThinkSeconds);
		LongestSeconds = FMath::Max(LongestSeconds, Driver.TrainSeconds);
	}
	AShieldRailTrain* Train = M_Train.Get();
	if (IsValid(Train) && LongestSeconds > ShieldRailTrafficPrivate::LongestWaitForTrain)
	{
		Train->LeaveTrackForOthers();
	}
}

void UShieldRailTrafficComponent::ThinkTrain(FShieldRailDriver& Driver)
{
	Driver.bIsHeldByTrain = false;
	if (not M_TrainPresence.GetIsThere())
	{
		if (Driver.bMakesWayForTrain)
		{
			Driver.bMakesWayForTrain = false;
			DriveToGoal(Driver);
		}
		return;
	}
	const bool bIsInHall = GetIsInHall(Driver);
	if (bIsInHall && Driver.bIsLeavingShed)
	{
		Driver.bIsHeldByTrain = ShieldRailTrainRightOfWay::FindMeeting(MakeCarOnTrack(Driver), M_TrainPresence) !=
			EShieldRailTrainMeeting::None;
	}
	// A shell cart unloads on the loop itself, where the train passes.
	const bool bMayStay = Driver.bIsBusy && Driver.Car->GetKind() != EShieldRailCarKind::Ammo;
	if (bIsInHall || bMayStay)
	{
		return;
	}
	FShieldRailWayGivingQuery Query;
	Query.Car = MakeCarOnTrack(Driver);
	Query.bIsMakingWay = Driver.bMakesWayForTrain;
	Query.bIsBriefAtGoal = Driver.bHasGoal && not Driver.bIsWaiting && Driver.Car->GetKind() == EShieldRailCarKind::Ammo;
	if (Driver.bHasGoal)
	{
		constexpr double AtGoal = 200.0;
		Query.Onward = MakeOnwardMover(Driver);
		const FVector Goal = ShieldRailTravel::GetLocation(GetOpenNetwork(), FindGoalSpot(Driver));
		Query.bIsAtGoal = FVector::Dist2D(Goal, Driver.Car->GetActorLocation()) < AtGoal;
	}
	Query.Taken = GetTakenPlaces(Driver, nullptr);
	const FShieldRailWayGiving Giving = ShieldRailTrainRightOfWay::Decide(
		GetOpenNetwork(), Query, Driver.Car == M_LetByCar ? M_TrainPresence.MakeStopping() : M_TrainPresence);
	Driver.bIsHeldByTrain = Giving.Step == EShieldRailWayGivingStep::Hold;
	if (Giving.Step == EShieldRailWayGivingStep::ToGoal)
	{
		Driver.bMakesWayForTrain = false;
		EndWaiting(Driver);
	}
	if (Giving.Step != EShieldRailWayGivingStep::MakeWay)
	{
		return;
	}
	if (not Driver.bHasGoal)
	{
		// It comes back to where it stood.
		Driver.Goal = Driver.Car->GetActorLocation();
		Driver.bHasGoal = true;
	}
	Driver.bIsWaiting = false;
	Driver.WaitsFor.Reset();
	Driver.bMakesWayForTrain = true;
	Driver.WaitingPlace = Giving.Way.GetLocation(Giving.Way.GetLength());
	Driver.Car->DriveRoute(Giving.Way);
	UE_LOG(LogShieldRailTraffic, Verbose, TEXT("SHIELD_RAIL_FOR_TRAIN player=%d car=%s to=%s"), GetBase()->GetOwningPlayer(),
	       *Driver.Car->GetName(), *Driver.WaitingPlace.ToCompactString());
}

void UShieldRailTrafficComponent::HoldTrain() const
{
	AShieldRailTrain* Train = M_Train.Get();
	if (not IsValid(Train))
	{
		return;
	}
	TArray<FShieldRailCarOnTrack> Cars;
	bool bMustLetIn = M_LetByCar.IsValid();
	const FShieldRailMover TrainMover = M_TrainPresence.GetIsThere() ? M_TrainPresence.MakeMover() : FShieldRailMover();
	for (const FShieldRailDriver& Driver : M_Drivers)
	{
		if (not IsValid(Driver.Car) || GetIsInHall(Driver))
		{
			continue;
		}
		Cars.Add(MakeCarOnTrack(Driver));
		bMustLetIn |= Driver.bMakesWayForTrain && M_TrainPresence.GetIsThere() &&
			ShieldRailMeetings::GetMustLetIn(TrainMover, Cars.Last().Mover);
	}
	Train->SetRoomAhead(bMustLetIn ? 0.0 : FMath::Min(
		ShieldRailTrainRightOfWay::GetRoomAhead(M_TrainPresence, Cars), GetTrainRoomToSupplyTrain()));
}

void UShieldRailTrafficComponent::SetHeldCrossings(const UObject* SupplyTrain, const TArray<FVector2D>& Crossings)
{
	if (Crossings.IsEmpty())
	{
		M_HeldCrossings.Remove(SupplyTrain);
		return;
	}
	M_HeldCrossings.Add(SupplyTrain, Crossings);
}

bool UShieldRailTrafficComponent::GetIsCrossingTaken(const FVector2D& Crossing) const
{
	const bool bIsTakenByCar = M_Drivers.ContainsByPredicate([this, &Crossing](const FShieldRailDriver& Driver)
	{
		return IsValid(Driver.Car) && not GetIsInHall(Driver) &&
			ShieldRailSupplyCrossing::GetIsTakenBy(MakeMover(Driver), Crossing, Driver.Car->GetSpeed());
	});
	const TOptional<double> TrainRoom = ShieldRailSupplyCrossing::GetTrainRoom(M_TrainPresence, Crossing);
	return bIsTakenByCar ||
		(TrainRoom.IsSet() && TrainRoom.GetValue() < ShieldRailSupplyCrossing::RoomForArmouredTrain);
}

bool UShieldRailTrafficComponent::GetMustWaitForSupplyTrain(const FShieldRailDriver& Driver) const
{
	if (M_HeldCrossings.IsEmpty())
	{
		return false;
	}
	const FShieldRailMover Mover = MakeMover(Driver);
	for (const TPair<TWeakObjectPtr<const UObject>, TArray<FVector2D>>& Held : M_HeldCrossings)
	{
		for (const FVector2D& Crossing : Held.Value)
		{
			if (ShieldRailSupplyCrossing::GetMustHold(Mover, Crossing, Driver.Car->GetSpeed()))
			{
				return true;
			}
		}
	}
	return false;
}

double UShieldRailTrafficComponent::GetTrainRoomToSupplyTrain() const
{
	double Room = UE_DOUBLE_BIG_NUMBER;
	for (const TPair<TWeakObjectPtr<const UObject>, TArray<FVector2D>>& Held : M_HeldCrossings)
	{
		for (const FVector2D& Crossing : Held.Value)
		{
			Room = FMath::Min(Room, ShieldRailSupplyCrossing::GetTrainRoom(M_TrainPresence, Crossing).Get(Room));
		}
	}
	return Room;
}

void UShieldRailTrafficComponent::HoldBehind(FShieldRailDriver& Driver, FShieldRailDriver& Other, const double Seconds)
{
	using namespace ShieldRailTrafficPrivate;
	if (Driver.HeldSeconds <= 0.0)
	{
		SolveMeeting(Driver, Other);
	}
	else if (FMath::FloorToInt32(Driver.HeldSeconds + Seconds) > FMath::FloorToInt32(Driver.HeldSeconds))
	{
		// Once a second: what kept the other one there may be over.
		TryArrangeMeeting(Driver, Other);
	}
	Driver.HeldSeconds += Seconds;
	const bool bGoesAside = Other.Car->GetIsDriving() && Other.MadeWayFor == Driver.Car;
	// One that made way for the train goes on as soon as that is by.
	const bool bIsBeingSolved = Driver.bIsWaiting || Other.bIsWaiting || bGoesAside || GetIsWaitedFor(Other);
	// Its train seconds run down slowly, so that this does not end the moment the train is by.
	const bool bIsKeptByTrain = Other.bIsHeldByTrain || Other.bIsHeldBySupplyTrain || Other.bMakesWayForTrain || Other.TrainSeconds > 0.0;
	const double Patience = bIsKeptByTrain ? HeldWhileTrainPasses
		: Other.bIsBusy ? HeldWhileBusy
		: bIsBeingSolved ? HeldWhileOthersWait : HeldBeforePassing;
	if (Driver.HeldSeconds <= Patience)
	{
		return;
	}
	Driver.PassSeconds = PassingSeconds;
	Driver.HeldSeconds = 0.0;
	++M_DroveThroughCount;
	UE_LOG(LogShieldRailTraffic, Log,
	       TEXT("SHIELD_RAIL_THROUGH player=%d car=%s other=%s at=%s waiting=%d other_at=%s driving=%d other_waits=%d busy=%d waited_for=%d"),
	       GetBase()->GetOwningPlayer(), *Driver.Car->GetName(), *Other.Car->GetName(),
	       *Driver.Car->GetActorLocation().ToCompactString(), Driver.bIsWaiting ? 1 : 0,
	       *Other.Car->GetActorLocation().ToCompactString(), Other.Car->GetIsDriving() ? 1 : 0,
	       Other.bIsWaiting ? 1 : 0, Other.bIsBusy ? 1 : 0, GetIsWaitedFor(Other) ? 1 : 0);
}

FShieldRailDriver* UShieldRailTrafficComponent::FindInTheWay(const FShieldRailDriver& Driver)
{
	using namespace ShieldRailTrafficPrivate;
	const FVector Here = Driver.Car->GetActorLocation();
	const FVector Ahead = Driver.Car->GetRoute().GetLocation(Driver.Car->GetRouteDistance() + SafeDistance);
	return M_Drivers.FindByPredicate([&](const FShieldRailDriver& Other)
	{
		if (not IsValid(Other.Car) || Other.Car == Driver.Car)
		{
			return false;
		}
		const FVector There = Other.Car->GetActorLocation();
		const bool bIsAhead = FVector::DotProduct(There - Here, Ahead - Here) > 0.0;
		return bIsAhead && FVector::Dist2D(Here, There) < SafeDistance &&
			FMath::PointDistToSegment(There, Here, Ahead) < SafeDistance * 0.4;
	});
}

void UShieldRailTrafficComponent::SolveMeeting(FShieldRailDriver& Driver, FShieldRailDriver& Other)
{
	using namespace ShieldRailTrafficPrivate;
	if (TryArrangeMeeting(Driver, Other) || Driver.bIsWaiting || Other.bIsWaiting)
	{
		return;
	}
	const bool bIsSameKind = Driver.Car->GetKind() == Other.Car->GetKind();
	const bool bIsFree = not Driver.bIsOrdered && not Other.bIsOrdered && Other.bHasGoal;
	if (bIsSameKind && bIsFree)
	{
		// Two guns are as good as each other: each takes the place on its own side.
		Swap(Driver.Goal, Other.Goal);
		DriveToGoal(Driver);
		DriveToGoal(Other);
		return;
	}
	// Also one that a player sent there. That one stays aside: going back each time would hold up the others for ever.
	const bool bCanGoAside = Other.Car->GetKind() == EShieldRailCarKind::Gun ||
		(Other.Car->GetKind() == EShieldRailCarKind::Crane && GetCanBeSentAway(Other)) ||
		(Other.bMayGoAside && GetIsParked(Other));
	if (not bCanGoAside || Other.bMakesWayForTrain)
	{
		return;
	}
	// The nearest place off the route of the car that has to pass.
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FVector OtherPlace = Other.Car->GetActorLocation();
	TArray<FShieldRailSpot> Spots = ShieldRailTravel::GetParkingSpots(Network, PostSpacing, GetSpurs());
	Spots.RemoveAll([this, &Network, &Other](const FShieldRailSpot& Spot)
	{
		const FVector Location = ShieldRailTravel::GetLocation(Network, Spot);
		const bool bIsTaken = M_Drivers.ContainsByPredicate([&Other, &Location](const FShieldRailDriver& Third)
		{
			return Third.Car != Other.Car && IsValid(Third.Car) && not Third.Car->GetIsDriving() &&
				FVector::Dist2D(Third.Car->GetActorLocation(), Location) < SafeDistance;
		});
		if (bIsTaken)
		{
			return true;
		}
		// There it would have to make way again, for the train.
		return M_TrainPresence.GetIsThere() &&
			M_TrainPresence.Way.GetGapTo(ShieldRailTravel::GetLocation(Network, Spot), 0.0) <= SafeDistance;
	});
	const TOptional<FVector> Refuge = ShieldRailMeetings::FindRefuge(Network, Spots, OtherPlace, MakeMover(Driver));
	if (not Refuge.IsSet())
	{
		return;
	}
	if (not Other.bIsOrdered && Other.Car->GetKind() == EShieldRailCarKind::Gun)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		M_BadPosts.RemoveAll([Now](const TPair<FVector, double>& Bad) { return Now >= Bad.Value; });
		M_BadPosts.Emplace(OtherPlace, Now + BadPostSeconds);
	}
	Other.LeftPlace = OtherPlace;
	Other.MadeWayFor = Driver.Car;
	Other.AsideSeconds = 0.0;
	Other.Goal = Refuge.GetValue();
	Other.bHasGoal = true;
	DriveToGoal(Other);
	UE_LOG(LogShieldRailTraffic, Log, TEXT("SHIELD_RAIL_ASIDE player=%d car=%s for=%s to=%s"),
	       GetBase()->GetOwningPlayer(), *Other.Car->GetName(), *Driver.Car->GetName(), *Other.Goal.ToCompactString());
}
