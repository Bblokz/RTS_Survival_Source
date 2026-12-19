#pragma once

#include "RTSOrderCodec.h"
#include "UObject/ObjectKey.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowAbilityTypes/TowAbilityTypes.h"

namespace RTSOrderRules
{
	inline bool AllowResearch(const bool bLegalLoadout, const bool bRegisteredEffect, const bool bSameFaction)
	{
		return bLegalLoadout && bRegisteredEffect && bSameFaction;
	}

	inline bool CanTow(const int32 Driver, const int32 Target, const bool bTeamGun, const uint8 Subtype)
	{
		const auto Expected = bTeamGun ? ETowedActorTarget::TowTeamWeapon : ETowedActorTarget::TowVehicle;
		return Driver > 0 && Driver == Target && Subtype == uint8(Expected);
	}

	inline bool CargoAccess(const bool bHostile, const bool bHostileOccupant)
	{
		return not bHostile && not bHostileOccupant;
	}

	inline bool RallyTarget(const bool bVisible, const bool bUsable)
	{
		return bVisible && bUsable;
	}

	inline bool CanPack(const bool bDeployed, const bool bSold)
	{
		return bDeployed && not bSold;
	}

	inline bool CanCancel(const EAbilityID Active, const bool bLocked, const bool bSold)
	{
		return not bLocked && not bSold && (Active == EAbilityID::IdCreateBuilding || Active == EAbilityID::IdConvertToVehicle);
	}

	inline bool HasHome(const int32 Owner, const int32 HeadquartersOwner, const bool bAlive)
	{
		return bAlive && Owner == HeadquartersOwner;
	}

	inline bool Targetless(const FRTSOrderIntent& Order)
	{
		return Order.Point.IsZero() && Order.Yaw == 0 && not Order.Flags && Order.Anchors.IsEmpty();
	}

	inline FRotator Facing(const FVector& Origin, const FRTSOrderIntent& Order)
	{
		return Order.Subtype ? (Order.Point - Origin).Rotation() : FRotator(0, Order.Yaw, 0);
	}

	inline bool UsesPlanner(const FRTSOrderIntent& Order)
	{
		return Order.Type == ERTSPlayerCommandType::MoveUnits || Order.Kind == ERTSUnitOrderKind::PatrolToLocation
			|| Order.Kind == ERTSUnitOrderKind::MarchToLocation;
	}

	inline bool InMap(const FVector& Offset, const double Extent)
	{
		return not Offset.ContainsNaN() && FMath::IsFinite(Extent) && Extent > 0
			&& FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)) <= Extent;
	}

	inline uint32 WithIdentity(const uint32 Previous, const UObject* Component)
	{
		return HashCombineFast(Previous, IsValid(Component) ? GetTypeHash(FObjectKey(Component)) : 0);
	}
}
