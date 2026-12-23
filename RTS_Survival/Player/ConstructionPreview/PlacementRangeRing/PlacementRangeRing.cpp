// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PlacementRangeRing.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/ERTSRadiusType.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PlacementRangeRingPrivate
{
	// As high above the ground as the ring around a hovered unit.
	constexpr float RingVerticalOffset = 25.0f;

	URTSRadiusPoolSubsystem* GetRadiusPool(const UObject& WorldContextObject)
	{
		const UWorld* World = WorldContextObject.GetWorld();
		return IsValid(World) ? World->GetSubsystem<URTSRadiusPoolSubsystem>() : nullptr;
	}
}

void FPlacementRangeRing::Show(AActor& PlacementActor, const FLongestWeaponRange& WeaponRange)
{
	Hide(PlacementActor);
	URTSRadiusPoolSubsystem* RadiusPool = PlacementRangeRingPrivate::GetRadiusPool(PlacementActor);
	if (not WeaponRange.GetHasWeapon() || not IsValid(RadiusPool))
	{
		return;
	}
	M_WeaponRange = WeaponRange;
	const bool bHasYawLimit = WeaponRange.TurretYawLimit > 0.0f;
	M_RadiusId = RadiusPool->CreateRTSRadius(
		PlacementActor.GetActorLocation(),
		WeaponRange.Range,
		bHasYawLimit ? ERTSRadiusType::FullCircle_TeamWeaponArc : ERTSRadiusType::FUllCircle_Weaponrange,
		/*LifeTime=*/0.0f);
	if (M_RadiusId < 0)
	{
		RTSFunctionLibrary::ReportError("Could not create the weapon range ring of a placement."
			"\n See FPlacementRangeRing::Show");
		return;
	}
	if (bHasYawLimit)
	{
		RadiusPool->UpdateRTSRadiusArc(M_RadiusId, WeaponRange.TurretYawLimit);
	}
	RadiusPool->AttachRTSRadiusToActorYawOnly(
		M_RadiusId, &PlacementActor, FVector(0.0f, 0.0f, PlacementRangeRingPrivate::RingVerticalOffset));
}

void FPlacementRangeRing::Hide(const UObject& WorldContextObject)
{
	// An id the pool already took back must not be hidden again: the pool reports that as an error.
	if (GetIsShown(WorldContextObject))
	{
		PlacementRangeRingPrivate::GetRadiusPool(WorldContextObject)->HideRTSRadiusById(M_RadiusId);
	}
	M_RadiusId = INDEX_NONE;
	M_WeaponRange = FLongestWeaponRange();
}

bool FPlacementRangeRing::GetIsShown(const UObject& WorldContextObject) const
{
	const URTSRadiusPoolSubsystem* RadiusPool = PlacementRangeRingPrivate::GetRadiusPool(WorldContextObject);
	return M_RadiusId >= 0 && IsValid(RadiusPool) && RadiusPool->GetIsRTSRadiusIdActive(M_RadiusId);
}
