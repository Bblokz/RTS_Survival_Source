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
	constexpr double LongestDriveToWait = 40.0;
	constexpr double LongestWait = 120.0;
	// A crane that waits builds nothing, and a car that a player sent somewhere is wanted there.
	constexpr double CraneWaitCost = 6.0;
	constexpr double OrderedWaitCost = 10.0;
	constexpr double PassingSeconds = 4.0;
	// Longer than the train needs for a round.
	constexpr double LongestWaitForTrain = 180.0;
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
	return Spurs;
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
	return Driver != nullptr && (Driver->bIsWaiting || Driver->bMakesWayForTrain);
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
	if (FShieldRailDriver* Driver = FindDriver(Car))
	{
		Driver->bIsBusy = bIsBusy;
	}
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
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(
		     Network, ShieldRailTrafficPrivate::PostSpacing, GetSpurs()))
	{
		const FShieldRailCurve& Curve = Network.FindStretch(Spot.StretchId)->Curve;
		const FRotator Direction(0.0, Curve.GetDirection3D(Spot.Distance).Rotation().Yaw, 0.0);
		Places.Emplace(Direction, Curve.GetLocation(Spot.Distance));
	}
	return Places;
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
		if (Driver.Car->GetKind() == EShieldRailCarKind::Crane && not Driver.bIsOrdered)
		{
			ThinkCrane(Driver);
		}
	}
	ThinkGuns();
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		ThinkLeaving(Driver);
	}
	ThinkWaiting();
	const int32 Revision = GetBase()->GetState().GetTravelRevision();
	for (FShieldRailDriver& Driver : M_Drivers)
	{
		if (Driver.bHasGoal && Driver.RouteRevision != Revision && not Driver.bMakesWayForTrain)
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

void UShieldRailTrafficComponent::LeaveCartPlace(FShieldRailDriver& Driver) const
{
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	const FShieldRailDriver* Passer = M_Drivers.FindByPredicate([&Driver](const FShieldRailDriver& Other)
	{
		return IsValid(Other.Car) && Other.Car == Driver.WaitsFor;
	});
	const bool bIsBehindCart = Driver.bIsWaiting && not Driver.Car->GetIsDriving() && Passer != nullptr &&
		Passer->Car->GetKind() == EShieldRailCarKind::Cart && not Passer->Car->GetIsDriving() && not Passer->bIsWaiting;
	if (bIsBehindCart)
	{
		// It stays where it made way: it has no work, and the cart would have to leave its stop for it.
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
		if (not bIsAtCrane)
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
		SetGoal(*Guards[Nearest], Post, false);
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
			ThinkWaiting(Driver);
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
			const bool bAreFree = not First.bIsWaiting && not Second.bIsWaiting && not First.bIsLeavingShed &&
				not Second.bIsLeavingShed;
			if (bAreFree && ShieldRailMeetings::GetWillMeet(MakeMover(First), MakeMover(Second)))
			{
				TryArrangeMeeting(First, Second);
			}
		}
	}
}

bool UShieldRailTrafficComponent::FindWaitingPlace(
	const FShieldRailDriver& Waiter, const FShieldRailDriver& Passer, FShieldRailWaitingPlace& OutPlace) const
{
	// Others wait for this one already, or the other one goes nowhere.
	if (Waiter.bIsLeavingShed || Waiter.bIsBusy || Waiter.bMakesWayForTrain || GetIsWaitedFor(Waiter) || not Passer.Car->GetIsDriving())
	{
		return false;
	}
	return ShieldRailMeetings::FindWaitingPlace(
		GetOpenNetwork(), MakeMover(Waiter), MakeMover(Passer), GetTakenPlaces(Waiter, &Passer), OutPlace);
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
	}
	return Taken;
}

bool UShieldRailTrafficComponent::TryArrangeMeeting(FShieldRailDriver& First, FShieldRailDriver& Second)
{
	const auto GetCost = [](const FShieldRailDriver& Waiter, const FShieldRailWaitingPlace& Place)
	{
		return Place.Seconds + (Waiter.bIsOrdered ? ShieldRailTrafficPrivate::OrderedWaitCost : 0.0) +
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
	const FShieldRailWaitingPlace& Place = bDoesFirstWait ? FirstPlace : SecondPlace;
	if (not Waiter.bHasGoal)
	{
		// It comes back to where it stood.
		Waiter.Goal = Waiter.Car->GetActorLocation();
		Waiter.bHasGoal = true;
	}
	Waiter.bIsWaiting = true;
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
		if (Driver.bIsHeldByTrain || ShieldRailTrainRightOfWay::GetMustHold(MakeMover(Driver), M_TrainPresence))
		{
			Driver.Car->SetIsHeld(true);
			continue;
		}
		if (GetMustLetIn(Driver) || GetMustWaitForDoor(Driver))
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

void UShieldRailTrafficComponent::ThinkTrain()
{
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
	if (bIsInHall || Driver.bIsBusy)
	{
		return;
	}
	FShieldRailWayGivingQuery Query;
	Query.Car = MakeCarOnTrack(Driver);
	Query.bIsMakingWay = Driver.bMakesWayForTrain;
	if (Driver.bHasGoal)
	{
		constexpr double AtGoal = 200.0;
		Query.Onward = MakeOnwardMover(Driver);
		const FVector Goal = ShieldRailTravel::GetLocation(GetOpenNetwork(), FindGoalSpot(Driver));
		Query.bIsAtGoal = FVector::Dist2D(Goal, Driver.Car->GetActorLocation()) < AtGoal;
	}
	Query.Taken = GetTakenPlaces(Driver, nullptr);
	const FShieldRailWayGiving Giving = ShieldRailTrainRightOfWay::Decide(GetOpenNetwork(), Query, M_TrainPresence);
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
	bool bMustLetIn = false;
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
	Train->SetRoomAhead(bMustLetIn ? 0.0 : ShieldRailTrainRightOfWay::GetRoomAhead(M_TrainPresence, Cars));
}

void UShieldRailTrafficComponent::HoldBehind(FShieldRailDriver& Driver, FShieldRailDriver& Other, const double Seconds)
{
	using namespace ShieldRailTrafficPrivate;
	if (Driver.HeldSeconds <= 0.0)
	{
		SolveMeeting(Driver, Other);
	}
	Driver.HeldSeconds += Seconds;
	const bool bIsBeingSolved = Driver.bIsWaiting || Other.bIsWaiting || GetIsWaitedFor(Other);
	if (Driver.HeldSeconds <= (bIsBeingSolved ? HeldWhileOthersWait : HeldBeforePassing))
	{
		return;
	}
	Driver.PassSeconds = PassingSeconds;
	Driver.HeldSeconds = 0.0;
	++M_DroveThroughCount;
	UE_LOG(LogShieldRailTraffic, Log, TEXT("SHIELD_RAIL_THROUGH player=%d car=%s other=%s at=%s"),
	       GetBase()->GetOwningPlayer(), *Driver.Car->GetName(), *Other.Car->GetName(),
	       *Driver.Car->GetActorLocation().ToCompactString());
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
	if (Driver.bIsWaiting || Other.bIsWaiting || TryArrangeMeeting(Driver, Other))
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
	const bool bMakesWay = not Other.bIsOrdered && Other.Car->GetKind() == EShieldRailCarKind::Gun;
	if (not bMakesWay)
	{
		return;
	}
	// The nearest place off the route of the car that has to pass.
	const FShieldRailNetwork& Network = GetBase()->GetState().GetNetwork();
	double Nearest = UE_DOUBLE_BIG_NUMBER;
	FVector Refuge = Other.Goal;
	const TArray<FShieldRailObstacle> Spurs = GetSpurs();
	for (const FShieldRailSpot& Spot : ShieldRailTravel::GetParkingSpots(Network, PostSpacing, Spurs))
	{
		const FVector Location = ShieldRailTravel::GetLocation(Network, Spot);
		const double Distance = FVector::Dist2D(Location, Other.Car->GetActorLocation());
		if (Distance < Nearest && Driver.Car->GetRoute().GetGapTo(Location, Driver.Car->GetRouteDistance()) > SafeDistance)
		{
			Nearest = Distance;
			Refuge = Location;
		}
	}
	Other.Goal = Refuge;
	Other.bHasGoal = true;
	DriveToGoal(Other);
}
