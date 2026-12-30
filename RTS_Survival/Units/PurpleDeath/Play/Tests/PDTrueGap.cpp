// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDTrueGap.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDBurster.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDContactVehicle.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLatcher.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDRam.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSwarm.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"

namespace PDTrueGapPrivate
{
	bool GetIsWithin(const AActor& Target, const FVector& From, const ECollisionChannel Channel, const float DistanceCm)
	{
		const FCollisionShape Ball = FCollisionShape::MakeSphere(DistanceCm);
		bool bIsWithin = false;
		constexpr bool bIncludeChildActors = true;
		Target.ForEachComponent<UPrimitiveComponent>(bIncludeChildActors, [&](const UPrimitiveComponent* const Part)
		{
			bIsWithin = bIsWithin || (Part->IsQueryCollisionEnabled() && Part->GetCollisionResponseToChannel(Channel) == ECR_Block
				&& Part->OverlapComponent(From, FQuat::Identity, Ball));
		});
		return bIsWithin;
	}

	float GetReachCm(const AActor& Creature)
	{
		if (Creature.IsA<APDCrawler>())
		{
			return PDUnitNumbers::Crawler::StingReachCm;
		}
		if (Creature.IsA<APDRam>())
		{
			return PDUnitNumbers::Ram::DrillReachCm;
		}
		if (Creature.IsA<APDLatcher>())
		{
			return PDUnitNumbers::Latcher::LeapGapCm;
		}
		if (Creature.IsA<APDBurster>())
		{
			return PDUnitNumbers::Burster::BurstReachCm;
		}
		if (Creature.IsA<APDPurpleSwarm>())
		{
			return PDUnitNumbers::PurpleSwarm::EatRadiusCm;
		}
		return Creature.IsA<APDRustSwarm>() ? PDUnitNumbers::RustSwarm::EatRadiusCm : 0.f;
	}

	/** @return Half the hull of a creature that measures from its bow; 0 for all others. */
	float GetHalfLength(const AActor& Creature)
	{
		if (not Creature.IsA<APDContactVehicle>())
		{
			return 0.f;
		}
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(&Creature);
		for (const USkeletalMeshComponent* const Mesh : Meshes)
		{
			const FRTSVehicleFootprint Footprint = RTSVehicleFootprint::BuildFromChassisMesh(Mesh);
			if (Footprint.GetIsValid())
			{
				return Footprint.HalfLength;
			}
		}
		return 0.f;
	}

	FVector GetMiddle(const AActor& Creature, const AActor& Target, const float HalfLength)
	{
		if (const APDContactVehicle* const Vehicle = Cast<APDContactVehicle>(&Creature))
		{
			return Vehicle->GetContactWeapon()->GetBowLocation()
				- Vehicle->GetActorForwardVector().GetSafeNormal2D() * HalfLength;
		}
		FVector Middle = Creature.GetActorLocation();
		if (Creature.IsA<APDSwarm>())
		{
			// It eats from halfway between itself and the ground.
			constexpr double Half = 0.5;
			Middle.Z = FMath::Min(Middle.Z, (Middle.Z + Target.GetActorLocation().Z) * Half);
		}
		return Middle;
	}
}

float PDTrueGap::Find(const AActor& Target, const FVector& From, const ECollisionChannel Channel)
{
	if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Target))
	{
		const float Radius = Soldier->GetCapsuleComponent()->GetScaledCapsuleRadius();
		return FMath::Max(FVector::Dist(From, Soldier->GetActorLocation()) - Radius, 0.f);
	}
	if (not PDTrueGapPrivate::GetIsWithin(Target, From, Channel, FurthestCm))
	{
		return FurthestCm;
	}
	constexpr float ExactCm = 1.f;
	float Within = FurthestCm;
	float Outside = 0.f;
	while (Within - Outside > ExactCm)
	{
		const float Middle = (Within + Outside) * 0.5f;
		(PDTrueGapPrivate::GetIsWithin(Target, From, Channel, Middle) ? Within : Outside) = Middle;
	}
	return Within;
}

float PDTrueGap::GetMostSecondsToStrike(const AActor& Creature)
{
	constexpr float TurnsAndStabs = 6.f;
	// In its reach it still runs on, leaps, finds its hold and only then stings.
	constexpr float LeapsAndStings = 8.f;
	constexpr float Quick = 3.f;
	if (Creature.IsA<APDLatcher>())
	{
		return LeapsAndStings;
	}
	return Creature.IsA<APDRam>() ? TurnsAndStabs : Quick;
}

PDTrueGap::FStand PDTrueGap::FindStand(const AActor& Creature, const TArray<AActor*>& Targets, const ECollisionChannel Channel)
{
	FStand Stand;
	Stand.ReachCm = PDTrueGapPrivate::GetReachCm(Creature);
	if (Stand.ReachCm <= 0.f)
	{
		return Stand;
	}
	const float HalfLength = PDTrueGapPrivate::GetHalfLength(Creature);
	for (const AActor* const Target : Targets)
	{
		if (IsValid(Target))
		{
			const FVector From = PDTrueGapPrivate::GetMiddle(Creature, *Target, HalfLength);
			Stand.GapCm = FMath::Min(Stand.GapCm, Find(*Target, From, Channel) - HalfLength);
		}
	}
	return Stand;
}

#endif
