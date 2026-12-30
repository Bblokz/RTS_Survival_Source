// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_HatchPod.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "PDAbility_HatchPodParts.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySpawn.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDThrowTubeAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDMortarBloom.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDPodTube.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace PDAbilityHatchPodStatics
{
	// Longer than the pack lives, so one Bloom has at most one pack out.
	constexpr int32 CooldownSeconds = 45;
	// The tube cannot lob a pod nearer than this, like its normal pod.
	constexpr float MinimumRangeCm = PDUnitNumbers::MortarBloom::PodMinimumRangeCm;
	// Used while the tube has no weapon yet; otherwise it throws as far as it throws its normal pods.
	constexpr float FallbackRangeCm = 7000.f;
	// Legs planted for as long as before a normal throw: the hatch pod is loaded meanwhile.
	constexpr float PlantSeconds = PDUnitNumbers::MortarBloom::BraceSeconds;
	// A Bloom that never gets to stand gives up after this.
	constexpr float GiveUpSeconds = 10.f;
	constexpr float StepSeconds = 0.1f;

	// How far a place may be moved to find walkable ground: the place itself, then rings round it.
	constexpr float RingStepCm = 250.f;
	constexpr int32 Rings = 3;
	constexpr int32 PlacesPerRing = 8;
	const FVector GroundExtent(100.f, 100.f, 600.f);

	const TCHAR* const PackBlueprint = TEXT("Crawler/Squad_PD_Crawlers");
	const FName MuzzleSocket(TEXT("Muzzle"));
	// Above the tube when it has no muzzle socket.
	constexpr float FallbackMuzzleHeightCm = 200.f;

	const FPDAbilityRegistrar GRegisterPDHatchPod(
		[](const AActor& Actor) { return Actor.IsA<APDMortarBloom>(); },
		[]() -> UClass* { return UPDAbility_HatchPod::StaticClass(); });
}

FText UPDAbility_HatchPod::GetDisplayName() const
{
	return NSLOCTEXT("PurpleDeath", "HatchPodName", "Hatch Pod");
}

FText UPDAbility_HatchPod::GetDescription() const
{
	return FText::Format(NSLOCTEXT("PurpleDeath", "HatchPodDescription",
	                               "Plants its legs and lobs a hatch pod at a place. Two weak Crawlers climb out where "
	                               "it lands and wither after {0} seconds. Cannot reach near places."),
	                     FText::AsNumber(FMath::RoundToInt(UPDHatchedPackComponent::GetLifeSeconds())));
}

int32 UPDAbility_HatchPod::GetCooldownSeconds() const
{
	return PDAbilityHatchPodStatics::CooldownSeconds;
}

float UPDAbility_HatchPod::GetRangeCm() const
{
	const APDMortarBloom* const Bloom = Cast<APDMortarBloom>(GetOwner());
	const APDPodTube* const Tube = IsValid(Bloom) ? Bloom->GetPodTube() : nullptr;
	const float TubeRange = IsValid(Tube) ? Tube->GetTurretRange() : 0.f;
	return TubeRange > PDAbilityHatchPodStatics::MinimumRangeCm ? TubeRange : PDAbilityHatchPodStatics::FallbackRangeCm;
}

bool UPDAbility_HatchPod::GetIsFarEnough(const FVector& From, const FVector& To, const float MinimumCm)
{
	return FVector::DistSquared2D(From, To) >= FMath::Square(MinimumCm);
}

TOptional<FVector> UPDAbility_HatchPod::ChooseLanding(const FVector& Wanted, const float SecondCrawlerOffsetCm,
                                                      const FPDHatchGround Ground)
{
	using namespace PDAbilityHatchPodStatics;
	const auto TryPlace = [&Ground, SecondCrawlerOffsetCm](const FVector& Place) -> TOptional<FVector>
	{
		const TOptional<FVector> First = Ground(Place);
		if (not First.IsSet() || not Ground(First.GetValue() + FVector(SecondCrawlerOffsetCm, 0.f, 0.f)).IsSet())
		{
			return {};
		}
		return First;
	};
	if (const TOptional<FVector> There = TryPlace(Wanted); There.IsSet())
	{
		return There;
	}
	for (int32 Ring = 1; Ring <= Rings; ++Ring)
	{
		for (int32 Index = 0; Index < PlacesPerRing; ++Index)
		{
			const FRotator Direction(0.f, 360.f / PlacesPerRing * Index, 0.f);
			if (const TOptional<FVector> Near = TryPlace(Wanted + Direction.Vector() * (RingStepCm * Ring));
				Near.IsSet())
			{
				return Near;
			}
		}
	}
	return {};
}

TOptional<FVector> UPDAbility_HatchPod::FindLanding(const FVector& Wanted) const
{
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Navigation))
	{
		return {};
	}
	return ChooseLanding(Wanted, PDUnitNumbers::Crawler::SpacingCm, [Navigation](const FVector& Place) -> TOptional<FVector>
	{
		FNavLocation OnPath;
		if (not Navigation->ProjectPointToNavigation(Place, OnPath, PDAbilityHatchPodStatics::GroundExtent))
		{
			return {};
		}
		return OnPath.Location;
	});
}

bool UPDAbility_HatchPod::CanActivate(const FVector& Point, const AActor* Target) const
{
	// Too far is fine: the Bloom walks into range first.
	const APDMortarBloom* const Bloom = Cast<APDMortarBloom>(GetOwner());
	return IsValid(Bloom) && IsValid(Bloom->GetPodTube()) && not GetIsAbilityActive()
		&& GetIsFarEnough(Bloom->GetActorLocation(), Point, PDAbilityHatchPodStatics::MinimumRangeCm)
		&& FindLanding(Point).IsSet();
}

bool UPDAbility_HatchPod::DoAbility(const FVector& Point, AActor* Target)
{
	using namespace PDAbilityHatchPodStatics;
	APDMortarBloom* const Bloom = Cast<APDMortarBloom>(GetOwner());
	ICommands* const Commands = GetOwnerCommands();
	const UWorld* const World = GetWorld();
	const TOptional<FVector> Landing = FindLanding(Point);
	if (not IsValid(Bloom) || Commands == nullptr || not IsValid(World) || not Landing.IsSet())
	{
		return false;
	}
	if (not IsValid(M_PackClass))
	{
		M_PackClass = PDAbilitySpawn::LoadUnitClass(PackBlueprint);
	}
	if (not IsValid(M_PackClass))
	{
		RTSFunctionLibrary::ReportError(TEXT("The hatch pod found no Crawler squad Blueprint for ") + Bloom->GetName());
		return false;
	}
	Commands->SetUnitToIdle();
	Bloom->SetAbilityBrace(true);
	M_Landing = Landing.GetValue();
	M_StageStartSeconds = -1.0;
	M_GiveUpSeconds = World->GetTimeSeconds() + GiveUpSeconds;
	bM_IsThrowing = false;
	SetAbilityActive(true);
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_ThrowTimer, this, &UPDAbility_HatchPod::UpdateThrow, StepSeconds, bLoops);
	return true;
}

void UPDAbility_HatchPod::UpdateThrow()
{
	APDMortarBloom* const Bloom = Cast<APDMortarBloom>(GetOwner());
	ICommands* const Commands = GetOwnerCommands();
	const UWorld* const World = GetWorld();
	// Any order given before the pod has left calls the throw off.
	if (not IsValid(Bloom) || not Bloom->IsUnitAlive() || Commands == nullptr || not IsValid(World)
		|| Commands->GetActiveCommandID() != EAbilityID::IdIdle)
	{
		StopAbility();
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (not bM_IsThrowing)
	{
		UpdatePlanting(*Bloom, Now);
		return;
	}
	const float ReleaseSeconds =
		PDUnitNumbers::MortarBloom::ThrowSeconds * UPDVehicleLegsAnimInstance::GetThrowReleaseFraction();
	if (Now - M_StageStartSeconds >= ReleaseSeconds)
	{
		ReleasePod(*Bloom);
		StopAbility();
	}
}

void UPDAbility_HatchPod::UpdatePlanting(APDMortarBloom& Bloom, const double Now)
{
	if (not Bloom.GetIsBraced())
	{
		M_StageStartSeconds = -1.0;
		if (Now >= M_GiveUpSeconds)
		{
			StopAbility();
		}
		return;
	}
	if (M_StageStartSeconds < 0.0)
	{
		M_StageStartSeconds = Now;
		return;
	}
	if (Now - M_StageStartSeconds >= PDAbilityHatchPodStatics::PlantSeconds)
	{
		StartThrow(Bloom, Now);
	}
}

void UPDAbility_HatchPod::StartThrow(APDMortarBloom& Bloom, const double Now)
{
	APDPodTube* const Tube = Bloom.GetPodTube();
	if (not IsValid(Tube))
	{
		StopAbility();
		return;
	}
	bM_IsThrowing = true;
	M_StageStartSeconds = Now;
	const USkeletalMeshComponent* const TubeMesh = Tube->FindComponentByClass<USkeletalMeshComponent>();
	if (UPDThrowTubeAnimInstance* const Mouth =
		IsValid(TubeMesh) ? Cast<UPDThrowTubeAnimInstance>(TubeMesh->GetAnimInstance()) : nullptr)
	{
		Mouth->PlayThrow(PDUnitNumbers::MortarBloom::ThrowSeconds);
	}
	// The legs of the Bloom throw along with the tube.
	Tube->OnThrow.ExecuteIfBound((M_Landing - Bloom.GetActorLocation()).GetSafeNormal2D());
}

void UPDAbility_HatchPod::ReleasePod(APDMortarBloom& Bloom)
{
	using namespace PDAbilityHatchPodStatics;
	const APDPodTube* const Tube = Bloom.GetPodTube();
	UWorld* const World = GetWorld();
	if (not IsValid(Tube) || not IsValid(World))
	{
		return;
	}
	const USkeletalMeshComponent* const TubeMesh = Tube->FindComponentByClass<USkeletalMeshComponent>();
	const FVector Muzzle = IsValid(TubeMesh) && TubeMesh->DoesSocketExist(MuzzleSocket)
		                       ? TubeMesh->GetSocketLocation(MuzzleSocket)
		                       : Tube->GetActorLocation() + FVector::UpVector * FallbackMuzzleHeightCm;
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APDHatchPod* const Pod = World->SpawnActor<APDHatchPod>(Muzzle, FRotator::ZeroRotator, Parameters);
	if (IsValid(Pod))
	{
		Pod->Launch(M_Landing, GetOwnerPlayer(), M_PackClass);
	}
}

void UPDAbility_HatchPod::OnDeactivated()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThrowTimer);
	}
	bM_IsThrowing = false;
	if (APDMortarBloom* const Bloom = Cast<APDMortarBloom>(GetOwner()))
	{
		Bloom->SetAbilityBrace(false);
	}
}
