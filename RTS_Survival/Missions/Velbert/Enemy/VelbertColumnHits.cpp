// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertColumnHits.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "EngineUtils.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"

namespace VelbertColumnHitsPrivate
{
	constexpr double FollowCm = 4000.0;
	// Middle to middle: half a vehicle and the way of a shell between two looks.
	constexpr double HitCm = 900.0;

	/** @return The combat unit of the player that stands nearest to the place a shell came from. */
	const AActor* FindShooter(const UWorld& World, const int32 Player, const FVector& From)
	{
		const UGameUnitManager* const Manager = FRTS_Statics::GetGameUnitManager(&World);
		if (not IsValid(Manager))
		{
			return nullptr;
		}
		const AActor* Nearest = nullptr;
		for (const AActor* const Unit : SkirmishUnitOrders::GetCombatUnitsOfPlayer(*Manager, Player))
		{
			const bool bIsNearer = IsValid(Unit)
				&& (Nearest == nullptr || FVector::DistSquared2D(Unit->GetActorLocation(), From) < FVector::DistSquared2D(Nearest->GetActorLocation(), From));
			Nearest = bIsNearer ? Unit : Nearest;
		}
		return Nearest;
	}
}

void FVelbertColumnHits::Step(const UWorld& World, const TArray<AActor*>& Vehicles, const FString& Meant)
{
	for (auto Shot = M_Near.CreateIterator(); Shot; ++Shot)
	{
		const AProjectile* const Projectile = Shot.Key().Get();
		const bool bIsFlying = IsValid(Projectile) && not Projectile->IsHidden() && Projectile->GetLaunchSerial() == Shot.Value().Serial;
		if (not bIsFlying)
		{
			Report(World, Shot.Value(), Meant);
			Shot.RemoveCurrent();
		}
	}
	if (Vehicles.IsEmpty())
	{
		return;
	}
	for (TActorIterator<AProjectile> Projectile(&World); Projectile; ++Projectile)
	{
		// A shell of the pool that does not fly is hidden.
		if (not Projectile->IsHidden())
		{
			Follow(**Projectile, Vehicles);
		}
	}
}

void FVelbertColumnHits::Follow(const AProjectile& Projectile, const TArray<AActor*>& Vehicles)
{
	const FVector Place = Projectile.GetActorLocation();
	FShot Shot;
	Shot.DistanceCm = VelbertColumnHitsPrivate::FollowCm;
	for (AActor* const Vehicle : Vehicles)
	{
		const double Distance = FVector::Dist(Place, Vehicle->GetActorLocation());
		if (Distance < Shot.DistanceCm)
		{
			Shot.DistanceCm = Distance;
			Shot.Vehicle = Vehicle;
		}
	}
	if (not Shot.Vehicle.IsValid())
	{
		M_Near.Remove(&Projectile);
		return;
	}
	Shot.From = Projectile.GetLaunchLocation();
	Shot.Player = Projectile.GetOwningPlayer();
	Shot.Serial = Projectile.GetLaunchSerial();
	M_Near.Add(&Projectile, Shot);
}

void FVelbertColumnHits::Report(const UWorld& World, const FShot& Shot, const FString& Meant)
{
	AActor* const Vehicle = Shot.Vehicle.Get();
	if (Shot.DistanceCm > VelbertColumnHitsPrivate::HitCm || not IsValid(Vehicle))
	{
		return;
	}
	const AActor* const Shooter = VelbertColumnHitsPrivate::FindShooter(World, Shot.Player, Shot.From);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT column_hit vehicle=%s at_cm=%.0f by_player=%d from=%s shooter=%s health=%.3f meant=[%s]"),
	       *Vehicle->GetName(), Shot.DistanceCm, Shot.Player, *Shot.From.ToCompactString(), *GetNameSafe(Shooter),
	       VelbertUnits::GetHealthShare(*Vehicle), *Meant);
}
