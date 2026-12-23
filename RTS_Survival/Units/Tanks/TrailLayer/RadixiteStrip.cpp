// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/TrailLayer/RadixiteStrip.h"

#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace RadixiteStripConstants
{
	constexpr float BurnIntervalSeconds = 0.5f;
	constexpr float DecalFadeSeconds = 4.f;
	constexpr float DecalHalfDepthCm = 120.f;
	// Decals overlap a little past the burning radius so the strip reads as one wet band.
	constexpr float DecalSizeMultiplier = 1.15f;
	// Soldiers on a roof or bridge above the strip do not stand in it.
	constexpr float MaxHeightDifferenceCm = 250.f;
}

ARadixiteStrip::ARadixiteStrip()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARadixiteStrip::InitStrip(const FRadixiteStripSettings& Settings, const uint8 OwningPlayer)
{
	M_Settings = Settings;
	M_OwningPlayer = OwningPlayer;
	GetWorldTimerManager().SetTimer(M_BurnTimer, this, &ARadixiteStrip::Burn,
	                                RadixiteStripConstants::BurnIntervalSeconds, true);
}

void ARadixiteStrip::AddPatch(const FTransform& GroundTransform)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	FStripPatch& Patch = M_Patches.AddDefaulted_GetRef();
	Patch.Location = GroundTransform.GetLocation();
	Patch.DriesAtSeconds = static_cast<float>(World->GetTimeSeconds()) + M_Settings.PatchLifeSeconds;
	SpawnPatchDecal(GroundTransform);
}

void ARadixiteStrip::SpawnPatchDecal(const FTransform& GroundTransform)
{
	using namespace RadixiteStripConstants;
	if (M_Settings.DecalMaterials.IsEmpty())
	{
		return;
	}
	UMaterialInterface* DecalMaterial =
		M_Settings.DecalMaterials[FMath::RandHelper(M_Settings.DecalMaterials.Num())];
	if (not IsValid(DecalMaterial))
	{
		return;
	}
	const float DecalHalfSizeCm = M_Settings.PatchRadiusCm * DecalSizeMultiplier;
	// Decals project along their X axis: pitch down, random roll around it.
	const FRotator DecalRotation(-90.f, FMath::FRandRange(0.f, 360.f), 0.f);
	UDecalComponent* PatchDecal = UGameplayStatics::SpawnDecalAtLocation(
		this, DecalMaterial, FVector(DecalHalfDepthCm, DecalHalfSizeCm, DecalHalfSizeCm),
		GroundTransform.GetLocation(), DecalRotation, 0.f);
	if (not IsValid(PatchDecal))
	{
		return;
	}
	const float FadeSeconds = FMath::Min(DecalFadeSeconds, M_Settings.PatchLifeSeconds);
	PatchDecal->SetFadeOut(M_Settings.PatchLifeSeconds - FadeSeconds, FadeSeconds, false);
}

void ARadixiteStrip::RemoveDryPatches()
{
	const float CurrentTimeSeconds = GetWorld()->GetTimeSeconds();
	M_Patches.RemoveAll([CurrentTimeSeconds](const FStripPatch& Patch)
	{
		return Patch.DriesAtSeconds <= CurrentTimeSeconds;
	});
}

void ARadixiteStrip::Burn()
{
	const bool bHadPatches = not M_Patches.IsEmpty();
	RemoveDryPatches();
	if (M_Patches.IsEmpty())
	{
		if (bHadPatches)
		{
			// Dried up. The sprayer starts a new strip if it is still going.
			Destroy();
		}
		return;
	}
	FBox StripBounds(ForceInit);
	for (const FStripPatch& Patch : M_Patches)
	{
		StripBounds += Patch.Location;
	}
	++M_BurnBeat;
	const float SearchRadiusCm = StripBounds.GetExtent().Size() + M_Settings.PatchRadiusCm;
	const uint32 BurnBeat = M_BurnBeat;
	const TWeakObjectPtr<ARadixiteStrip> WeakThis(this);
	FRTS_AOE::ApplyToActorsAsync(
		this, StripBounds.GetCenter(), SearchRadiusCm, FAoeInstigator::HostilesOf(M_OwningPlayer),
		[WeakThis, BurnBeat](AActor& FoundActor)
		{
			ASquadUnit* Soldier = Cast<ASquadUnit>(&FoundActor);
			if (not WeakThis.IsValid() || not IsValid(Soldier))
			{
				return;
			}
			WeakThis->BurnSoldier(*Soldier, BurnBeat);
		});
}

void ARadixiteStrip::BurnSoldier(ASquadUnit& Soldier, const uint32 BurnBeat)
{
	uint32& LastBurnBeat = M_LastBurnBeatBySoldier.FindOrAdd(&Soldier);
	if (LastBurnBeat == BurnBeat || not GetIsOnStrip(Soldier.GetActorLocation()))
	{
		return;
	}
	LastBurnBeat = BurnBeat;
	const FDamageEvent BurnDamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Fire);
	Soldier.TakeDamage(M_Settings.DamagePerSecond * RadixiteStripConstants::BurnIntervalSeconds, BurnDamageEvent,
	                   nullptr, this);
}

bool ARadixiteStrip::GetIsOnStrip(const FVector& Location) const
{
	const float PatchRadiusSquared = FMath::Square(M_Settings.PatchRadiusCm);
	return M_Patches.ContainsByPredicate([&Location, PatchRadiusSquared](const FStripPatch& Patch)
	{
		return FVector::DistSquared2D(Patch.Location, Location) <= PatchRadiusSquared
			&& FMath::Abs(Patch.Location.Z - Location.Z) <= RadixiteStripConstants::MaxHeightDifferenceCm;
	});
}
