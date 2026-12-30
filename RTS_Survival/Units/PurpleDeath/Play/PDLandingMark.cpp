// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLandingMark.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "UObject/ConstructorHelpers.h"

namespace PDLandingMarkStatics
{
	// /Engine/BasicShapes/Plane is 100 x 100 cm.
	constexpr float PlaneSizeCm = 100.f;
	constexpr float PlanePaddingCm = 100.f;
	// Above grass and small bumps.
	constexpr float PlaneHeightCm = 30.f;
	// The inner ring, as share of the burst.
	constexpr float InnerShare = 0.35f;

	constexpr float LongestFlightSeconds = 15.f;
	constexpr float StepSeconds = 0.1f;

	// Names in the target area materials of the global abilities.
	const FName PlaneLength(TEXT("PlaneLength"));
	const FName PlaneWidth(TEXT("PlaneWidth"));
	const FName StripLength(TEXT("StripLength"));
	const FName AreaRadius(TEXT("AreaRadius"));
	const FName InnerRadius(TEXT("InnerRadius"));
	const FName IsDrawing(TEXT("IsDrawing"));
}

APDLandingMark::APDLandingMark()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	M_Plane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plane"));
	SetRootComponent(M_Plane);
	M_Plane->SetStaticMesh(PlaneMesh.Object);
	M_Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Plane->SetGenerateOverlapEvents(false);
	M_Plane->SetCanEverAffectNavigation(false);
	M_Plane->SetReceivesDecals(false);
	M_Plane->SetCastShadow(false);
}

TOptional<FPDLanding> APDLandingMark::FindLanding(const AProjectile& Projectile)
{
	using namespace PDLandingMarkStatics;
	const UProjectileMovementComponent* const Flight = Projectile.FindComponentByClass<UProjectileMovementComponent>();
	const UWorld* const World = Projectile.GetWorld();
	if (not IsValid(Flight) || not IsValid(World))
	{
		return {};
	}
	const FVector Gravity(0.f, 0.f, World->GetGravityZ() * Flight->ProjectileGravityScale);
	FVector Velocity = Flight->Velocity;
	FVector Place = Projectile.GetActorLocation();
	for (float Seconds = 0.f; Seconds < LongestFlightSeconds; Seconds += StepSeconds)
	{
		const FVector Next = Place + Velocity * StepSeconds + Gravity * (0.5f * StepSeconds * StepSeconds);
		FHitResult Ground;
		if (World->LineTraceSingleByChannel(Ground, Place, Next, COLLISION_TRACE_LANDSCAPE))
		{
			return FPDLanding{Ground.ImpactPoint, Seconds + Ground.Time * StepSeconds};
		}
		Place = Next;
		Velocity += Gravity * StepSeconds;
	}
	return {};
}

APDLandingMark* APDLandingMark::MarkPlace(UWorld& World, const FVector& Place, const float RadiusCm,
                                          const float Seconds, UMaterialInterface* const Material)
{
	if (Seconds <= 0.f || not IsValid(Material))
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APDLandingMark* const Mark = World.SpawnActor<APDLandingMark>(
		Place + FVector::UpVector * PDLandingMarkStatics::PlaneHeightCm, FRotator::ZeroRotator, Parameters);
	if (not IsValid(Mark))
	{
		return nullptr;
	}
	Mark->Show(RadiusCm, *Material);
	Mark->SetLifeSpan(Seconds);
	return Mark;
}

APDLandingMark* APDLandingMark::MarkLandingOf(const AProjectile& Projectile, const float RadiusCm,
                                              UMaterialInterface* const Material)
{
	const TOptional<FPDLanding> Landing = FindLanding(Projectile);
	UWorld* const World = Projectile.GetWorld();
	if (not Landing.IsSet() || Landing->Seconds <= 0.f || not IsValid(Material) || not IsValid(World))
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Place = Landing->Place + FVector::UpVector * PDLandingMarkStatics::PlaneHeightCm;
	APDLandingMark* const Mark = World->SpawnActor<APDLandingMark>(Place, FRotator::ZeroRotator, Parameters);
	if (not IsValid(Mark))
	{
		return nullptr;
	}
	Mark->Show(RadiusCm, *Material);
	Mark->SetLifeSpan(Landing->Seconds);
	return Mark;
}

void APDLandingMark::Show(const float RadiusCm, UMaterialInterface& Material)
{
	using namespace PDLandingMarkStatics;
	const float PlaneSize = 2.f * (RadiusCm + PlanePaddingCm);
	UMaterialInstanceDynamic* const Look = UMaterialInstanceDynamic::Create(&Material, this);
	Look->SetScalarParameterValue(PlaneLength, PlaneSize);
	Look->SetScalarParameterValue(PlaneWidth, PlaneSize);
	Look->SetScalarParameterValue(StripLength, 0.f);
	Look->SetScalarParameterValue(AreaRadius, RadiusCm);
	Look->SetScalarParameterValue(InnerRadius, RadiusCm * InnerShare);
	Look->SetScalarParameterValue(IsDrawing, 1.f);
	M_Plane->SetMaterial(0, Look);
	SetActorScale3D(FVector(PlaneSize / PlaneSizeCm, PlaneSize / PlaneSizeCm, 1.f));
}
