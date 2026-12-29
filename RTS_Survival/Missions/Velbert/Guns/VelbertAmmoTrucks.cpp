// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertAmmoTrucks.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunRoads.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsRules.h"

namespace VelbertAmmoTrucksPrivate
{
	constexpr int32 MostConvoys = 2;
	const FName AmmoPath = TEXT("ammo");
	// The units of a convoy appear behind each other on the road.
	constexpr double ColumnGapCm = 1200.0;
}

void UVelbertAmmoTrucks::Begin(AVelbertDirector& Director)
{
	M_Director = &Director;
}

void UVelbertAmmoTrucks::Clear()
{
	for (FVelbertAmmoConvoy& Convoy : M_Convoys)
	{
		for (FVelbertDriver& Driver : Convoy.Drivers)
		{
			VelbertDrivers::Remove(Driver);
		}
	}
	// A unit that still loads finds nobody who waits for it and is taken off the map.
	M_Convoys.Reset();
}

void UVelbertAmmoTrucks::Depart(const int32 GunPlace)
{
	using namespace VelbertAmmoTrucksPrivate;
	const AVelbertDirector* const Director = M_Director.Get();
	const TArray<FVector> Way = IsValid(Director) ? MakeWay(GunPlace) : TArray<FVector>();
	const bool bIsFull = M_Convoys.Num() >= MostConvoys;
	if (bIsFull || Way.IsEmpty() || Director->GetForces().AmmoTruck.Units.IsEmpty())
	{
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT truck stays away: convoys=%d points=%d"), M_Convoys.Num(), Way.Num());
		return;
	}
	const FVelbertGunPost Goal = VelbertGunRoads::FindUnloading(*Director, GunPlace);
	const double Yaw = VelbertGunsRules::GetYawTo(Way[0], Way.Num() > 1 ? Way[1] : Goal.Place);
	const FVector Forward = FRotator(0.0, Yaw, 0.0).Vector();
	FVelbertAmmoConvoy& Convoy = M_Convoys.AddDefaulted_GetRef();
	Convoy.GunPlace = GunPlace;
	for (const FEnemyPlacementUnit& Kind : Director->GetForces().AmmoTruck.Units)
	{
		const int32 Index = Convoy.Drivers.Num();
		FVelbertDriver& Driver = Convoy.Drivers.AddDefaulted_GetRef();
		Driver.Kind = Kind;
		Driver.Id = M_NextId++;
		Driver.bIsMain = Index == 0;
		Driver.Start = VelbertUnits::Project(*Director, Way[0] - Forward * ColumnGapCm * Index);
		Driver.StartYaw = Yaw;
		VelbertDrivers::SendOn(Driver, Way, Goal.Place, Goal.Yaw, Director->GetTuning().Fighters.ConvoyStartGapSeconds * Index);
	}
}

void UVelbertAmmoTrucks::Step(const float Seconds)
{
	if (not M_Director.IsValid() || VelbertUnits::GetIsGroundUnfinished(*M_Director))
	{
		return;
	}
	for (FVelbertAmmoConvoy& Convoy : M_Convoys)
	{
		if (RequestNext(Convoy))
		{
			// One per step, so a convoy never costs one long frame.
			break;
		}
	}
	for (int32 Index = M_Convoys.Num() - 1; Index >= 0; --Index)
	{
		StepConvoy(M_Convoys[Index], Seconds);
		const bool bHasUnits = M_Convoys[Index].Drivers.ContainsByPredicate(
			[](const FVelbertDriver& Driver) { return Driver.GetIsLiving() || Driver.GetIsComing(); });
		if (not bHasUnits)
		{
			M_Convoys.RemoveAt(Index);
		}
	}
}

TArray<FVector> UVelbertAmmoTrucks::GetPlaces() const
{
	TArray<FVector> Places;
	for (const FVelbertAmmoConvoy& Convoy : M_Convoys)
	{
		if (const FVelbertDriver* const Truck = FindLivingTruck(Convoy))
		{
			Places.Add(VelbertDrivers::GetPlace(*Truck));
		}
	}
	return Places;
}

bool UVelbertAmmoTrucks::KillOne()
{
	for (const FVelbertAmmoConvoy& Convoy : M_Convoys)
	{
		if (const FVelbertDriver* const Truck = FindLivingTruck(Convoy))
		{
			VelbertDrivers::Kill(*Truck);
			return true;
		}
	}
	return false;
}

TArray<FVector> UVelbertAmmoTrucks::MakeWay(const int32 GunPlace) const
{
	const AVelbertDirector& Director = *M_Director;
	TArray<FVector> Way = Director.GetGroundPath(VelbertAmmoTrucksPrivate::AmmoPath);
	if (not Way.IsEmpty())
	{
		Way.Append(VelbertGunRoads::FindRoad(Director, 0, GunPlace));
	}
	return Way;
}

bool UVelbertAmmoTrucks::RequestNext(FVelbertAmmoConvoy& Convoy)
{
	FVelbertDriver* const Driver = Convoy.Drivers.FindByPredicate(
		[](const FVelbertDriver& Each) { return Each.Phase == EVelbertDriverPhase::Waiting; });
	if (not Driver)
	{
		return false;
	}
	Driver->Phase = EVelbertDriverPhase::Loading;
	VelbertUnits::RequestShield(*M_Director, *this, Driver->Kind, Driver->Start, static_cast<float>(Driver->StartYaw),
	                            [WeakThis = MakeWeakObjectPtr(this), Id = Driver->Id](AActor* const Unit)
	                            {
		                            FVelbertDriver* const Found = WeakThis.IsValid() ? WeakThis->FindDriver(Id) : nullptr;
		                            VelbertDrivers::TakeArrived(Found, Unit);
	                            });
	return true;
}

void UVelbertAmmoTrucks::StepConvoy(FVelbertAmmoConvoy& Convoy, const float Seconds)
{
	const FVelbertFighterNumbers& Numbers = M_Director->GetTuning().Fighters;
	NoticeLoss(Convoy);
	FollowGuns(Convoy);
	for (FVelbertDriver& Driver : Convoy.Drivers)
	{
		if (not Driver.GetIsLiving())
		{
			continue;
		}
		VelbertDrivers::StepRoad(Driver, Seconds, Numbers);
		// A truck that is stuck for good must not keep the next one away; nobody shot it, so nothing is lost.
		if (not Driver.bIsOnRoad || Driver.StuckOrders > Numbers.StuckOrders)
		{
			UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT truck %s id=%d"), Driver.bIsOnRoad ? TEXT("stuck, removed") : TEXT("arrived"), Driver.Id);
			VelbertDrivers::Remove(Driver);
		}
	}
}

void UVelbertAmmoTrucks::NoticeLoss(FVelbertAmmoConvoy& Convoy)
{
	for (FVelbertDriver& Driver : Convoy.Drivers)
	{
		if (not VelbertDrivers::NoticeDeath(Driver) || not Driver.bIsMain || Convoy.bIsTruckLost)
		{
			continue;
		}
		Convoy.bIsTruckLost = true;
		// Without guns no salvo can miss the shells.
		if (not M_Director->GetState().Guns.bIsDestroyed)
		{
			M_Director->EditRules().NoteTruckLost();
		}
	}
}

void UVelbertAmmoTrucks::FollowGuns(FVelbertAmmoConvoy& Convoy)
{
	const int32 GunPlace = M_Director->GetState().Guns.Place;
	if (GunPlace <= Convoy.GunPlace)
	{
		return;
	}
	const TArray<FVector> Road = VelbertGunRoads::FindRoad(*M_Director, Convoy.GunPlace, GunPlace);
	const FVelbertGunPost Goal = VelbertGunRoads::FindUnloading(*M_Director, GunPlace);
	Convoy.GunPlace = GunPlace;
	for (FVelbertDriver& Driver : Convoy.Drivers)
	{
		VelbertDrivers::SendOn(Driver, Road, Goal.Place, Goal.Yaw, 0.f);
	}
}

FVelbertDriver* UVelbertAmmoTrucks::FindDriver(const int32 Id)
{
	for (FVelbertAmmoConvoy& Convoy : M_Convoys)
	{
		if (FVelbertDriver* const Driver = Convoy.Drivers.FindByPredicate([Id](const FVelbertDriver& Each) { return Each.Id == Id; }))
		{
			return Driver;
		}
	}
	return nullptr;
}

const FVelbertDriver* UVelbertAmmoTrucks::FindLivingTruck(const FVelbertAmmoConvoy& Convoy)
{
	return Convoy.Drivers.FindByPredicate([](const FVelbertDriver& Driver) { return Driver.bIsMain && Driver.GetIsLiving(); });
}
