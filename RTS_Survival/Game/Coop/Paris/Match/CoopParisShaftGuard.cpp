// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisShaftGuard.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "AIController.h"
#include "CoopParisMap.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Environment/ParisCatacombs/ParisCatacombEntrance.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisShaftGuardPrivate
{
	// The pit in the landscape.
	constexpr double ShaftRadiusCm = 610.0;
	// A running soldier covers less than the difference between two steps of the host.
	constexpr double GuardRadiusCm = 1200.0;
	// A soldier's middle is above the street; craters and kerbs are not this deep.
	constexpr double BelowStreetCm = 150.0;

	/** @return Unset where the map has no shaft. */
	TOptional<FVector> GetShaft(const FCoopParisMap& Map, const int32 Index)
	{
		const AParisCatacombEntrance* const Entrance = Map.Entrances[Index].Get();
		return IsValid(Entrance) ? Entrance->GetNestTransform().GetLocation() : TOptional<FVector>();
	}

	/** @return The walkable street nearest to the soldier, seen from the middle of the shaft. */
	TOptional<FVector> FindStreet(UWorld& World, const ASquadUnit& Soldier, const FVector& Shaft)
	{
		constexpr double Radii[] = {700.0, 900.0, 1200.0};
		constexpr int32 Directions = 16;
		constexpr double FullCircle = 360.0;
		const FVector Extent(80.0, 80.0, 150.0);
		const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const ANavigationData* const Data = IsValid(Navigation)
			? Navigation->GetNavDataForProps(Soldier.GetNavAgentPropertiesRef(), Shaft) : nullptr;
		if (Data == nullptr)
		{
			return {};
		}
		const double FirstYaw = (Soldier.GetActorLocation() - Shaft).Rotation().Yaw;
		for (int32 Try = 0; Try < UE_ARRAY_COUNT(Radii) * Directions; ++Try)
		{
			// Turns away from the soldier's own side to the left and the right in turns.
			const int32 Place = Try % Directions;
			const double Turn = (Place % 2 == 0 ? 1.0 : -1.0) * ((Place + 1) / 2) * FullCircle / Directions;
			const FVector Outwards = FRotator(0.0, FirstYaw + Turn, 0.0).Vector();
			FNavLocation Spot;
			if (Navigation->ProjectPointToNavigation(Shaft + Outwards * Radii[Try / Directions], Spot, Extent, Data))
			{
				return Spot.Location;
			}
		}
		return {};
	}
}

int32 FCoopParisShaftGuard::FindShaft(const FCoopParisMap& Map, const FVector& Place, const double RadiusCm)
{
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		const TOptional<FVector> Shaft = CoopParisShaftGuardPrivate::GetShaft(Map, Index);
		if (Shaft.IsSet() && FVector::Dist2D(Shaft.GetValue(), Place) < RadiusCm)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool FCoopParisShaftGuard::GetIsInShaft(const FCoopParisMap& Map, const FVector& Place)
{
	using namespace CoopParisShaftGuardPrivate;
	const int32 Index = FindShaft(Map, Place, ShaftRadiusCm);
	return Index != INDEX_NONE && Place.Z < GetShaft(Map, Index).GetValue().Z - BelowStreetCm;
}

void FCoopParisShaftGuard::Step(UWorld& World, const FCoopParisMap& Map)
{
	using namespace CoopParisShaftGuardPrivate;
	for (TActorIterator<ASquadUnit> It(&World); It; ++It)
	{
		ASquadUnit* const Soldier = *It;
		if (not RTSFunctionLibrary::RTSIsValid(Soldier))
		{
			continue;
		}
		const FVector Place = Soldier->GetActorLocation();
		const int32 Near = FindShaft(Map, Place, GuardRadiusCm);
		GuardEdge(*Soldier, Near != INDEX_NONE);
		if (Near != INDEX_NONE && GetIsInShaft(Map, Place))
		{
			Lift(World, *Soldier, GetShaft(Map, Near).GetValue());
		}
	}
}

void FCoopParisShaftGuard::GuardEdge(ASquadUnit& Soldier, const bool bIsNear)
{
	const bool bWasNear = M_Guarded.Contains(&Soldier);
	UCharacterMovementComponent* const Movement = Soldier.GetCharacterMovement();
	if (bIsNear == bWasNear || not IsValid(Movement))
	{
		return;
	}
	const UCharacterMovementComponent* const Usual = Soldier.GetClass()->GetDefaultObject<ASquadUnit>()->GetCharacterMovement();
	Movement->bCanWalkOffLedges = not bIsNear && (not IsValid(Usual) || Usual->bCanWalkOffLedges);
	if (bIsNear)
	{
		M_Guarded.Add(&Soldier);
		return;
	}
	M_Guarded.Remove(&Soldier);
}

void FCoopParisShaftGuard::Lift(UWorld& World, ASquadUnit& Soldier, const FVector& Shaft)
{
	const FVector From = Soldier.GetActorLocation();
	const TOptional<FVector> Street = CoopParisShaftGuardPrivate::FindStreet(World, Soldier, Shaft);
	if (not Street.IsSet())
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_PARIS shaft: no street found for %s at %s"), *Soldier.GetName(), *From.ToCompactString());
		return;
	}
	const FVector To = Street.GetValue() + FVector::UpVector * Soldier.GetSimpleCollisionHalfHeight();
	constexpr bool bIsATest = false;
	// Soldiers may stand close together; the movement moves them apart again.
	constexpr bool bNoCheck = true;
	Soldier.TeleportTo(To, Soldier.GetActorRotation(), bIsATest, bNoCheck);
	Soldier.GetCharacterMovement()->StopMovementImmediately();
	const AAIController* const Controller = Cast<AAIController>(Soldier.GetController());
	const UPathFollowingComponent* const Following = IsValid(Controller) ? Controller->GetPathFollowingComponent() : nullptr;
	const FNavPathSharedPtr Path = IsValid(Following) ? Following->GetPath() : nullptr;
	if (Path.IsValid())
	{
		// The rest of this path starts in the pit.
		Path->Invalidate();
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_PARIS shaft: %s lifted from %s to %s"), *Soldier.GetName(), *From.ToCompactString(),
	       *To.ToCompactString());
}
