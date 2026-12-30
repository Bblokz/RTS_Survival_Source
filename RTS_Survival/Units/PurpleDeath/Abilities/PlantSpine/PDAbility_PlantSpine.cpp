// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_PlantSpine.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "NavigationSystem.h"
#include "PDAbility_PlantSpine_Actor.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySpawn.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillTurret.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace PDAbilityPlantSpineStatics
{
	// ---- Balance. First values for the owner to tune; the spine's own are in PDAbility_PlantSpine_Actor.cpp. ----
	// Longer than the spine lives (30 s), so there is a gap without one.
	constexpr int32 CooldownSeconds = 45;
	// Well short of the Walker's own quill: it has to come forward for this.
	constexpr float CastRangeCm = 2500.f;

	// ---- Flight ----
	constexpr float QuillCmPerSecond = 3000.f;
	constexpr float ShortestFlightSeconds = 0.4f;
	constexpr float LongestFlightSeconds = 1.2f;
	constexpr float ArcHeightCm = 400.f;
	// The growth's needle is thin and 1.2 m long; this makes a quill of it.
	const FVector FlyingQuillScale(3.f, 4.f, 4.f);
	// When the turret or its socket is not there: about the height of the muzzle.
	constexpr float FallbackLaunchHeightCm = 700.f;

	// How far the clicked point may be from ground that units can reach.
	const FVector NavExtent(200.f, 200.f, 500.f);
	constexpr float GroundProbeCm = 300.f;

	const FName MuzzleSocket(TEXT("Muzzle"));
	const TCHAR* const FlyingQuillPath =
		TEXT("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Meshes/SM_PD_Needle.SM_PD_Needle");
	const TCHAR* const SpineBlueprintPackage =
		TEXT("/Game/RTS_Survival/Units/PurpleDeath/QuillWalker/BP_PD_PlantedSpine");
	const TCHAR* const SpineBlueprintName = TEXT("QuillWalker/BP_PD_PlantedSpine");
}

namespace
{
	const FPDAbilityRegistrar GRegisterPDPlantSpine(
		[](const AActor& Actor) { return Actor.IsA<APDQuillWalker>(); },
		[]() -> UClass* { return UPDAbility_PlantSpine::StaticClass(); });
}

UPDAbility_PlantSpine::UPDAbility_PlantSpine()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

FText UPDAbility_PlantSpine::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "PlantSpineName", "Plant Spine");
}

FText UPDAbility_PlantSpine::GetDescription() const
{
	return NSLOCTEXT("PDAbility", "PlantSpineDescription",
	                 "Shoots a quill into the ground. It grows into a spine that throws needles at nearby enemies, "
	                 "mostly soldiers, for 30 seconds. It can be destroyed. One at a time.");
}

int32 UPDAbility_PlantSpine::GetCooldownSeconds() const
{
	return PDAbilityPlantSpineStatics::CooldownSeconds;
}

float UPDAbility_PlantSpine::GetRangeCm() const
{
	return PDAbilityPlantSpineStatics::CastRangeCm;
}

APDPlantedSpine* UPDAbility_PlantSpine::GetPlantedSpine() const
{
	return M_Spine.Get();
}

float UPDAbility_PlantSpine::GetFlightSeconds(const float DistanceCm)
{
	using namespace PDAbilityPlantSpineStatics;
	return FMath::Clamp(DistanceCm / QuillCmPerSecond, ShortestFlightSeconds, LongestFlightSeconds);
}

FVector UPDAbility_PlantSpine::GetFlightPlace(const FVector& Start, const FVector& End, const float Share)
{
	const float Clamped = FMath::Clamp(Share, 0.f, 1.f);
	const float Height = 4.f * Clamped * (1.f - Clamped) * PDAbilityPlantSpineStatics::ArcHeightCm;
	return FMath::Lerp(Start, End, Clamped) + FVector(0.f, 0.f, Height);
}

bool UPDAbility_PlantSpine::CanActivate(const FVector& Point, const AActor* Target) const
{
	AActor* const Owner = GetOwner();
	if (bM_IsFlying || not IsValid(Owner) || not Owner->IsUnitAlive() || GetOwnerPlayer() == 0)
	{
		return false;
	}
	return FindPlantPlace(Point).IsSet();
}

TOptional<FVector> UPDAbility_PlantSpine::FindPlantPlace(const FVector& Point) const
{
	using namespace PDAbilityPlantSpineStatics;
	const UWorld* const World = GetWorld();
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FNavLocation OnPath;
	if (not IsValid(World) || not IsValid(Navigation) || not Navigation->ProjectPointToNavigation(Point, OnPath, NavExtent))
	{
		return {};
	}
	// The navigation mesh floats a little over the ground.
	const FVector Probe(0.f, 0.f, GroundProbeCm);
	FHitResult Ground;
	if (World->LineTraceSingleByObjectType(Ground, OnPath.Location + Probe, OnPath.Location - Probe,
	                                       FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		return Ground.ImpactPoint;
	}
	return OnPath.Location;
}

bool UPDAbility_PlantSpine::DoAbility(const FVector& Point, AActor* Target)
{
	const APDQuillWalker* const Walker = Cast<APDQuillWalker>(GetOwner());
	const TOptional<FVector> Place = FindPlantPlace(Point);
	if (not IsValid(Walker) || not Place.IsSet())
	{
		return false;
	}
	LaunchQuill(*Walker, Place.GetValue());
	return true;
}

FVector UPDAbility_PlantSpine::GetLaunchPlace(const APDQuillWalker& Walker) const
{
	using namespace PDAbilityPlantSpineStatics;
	const AActor* const Turret = Walker.GetQuillTurret();
	const USkeletalMeshComponent* const Quill = IsValid(Turret)
		                                            ? Turret->FindComponentByClass<USkeletalMeshComponent>()
		                                            : nullptr;
	if (IsValid(Quill) && Quill->DoesSocketExist(MuzzleSocket))
	{
		return Quill->GetSocketLocation(MuzzleSocket);
	}
	return Walker.GetActorLocation() + FVector(0.f, 0.f, FallbackLaunchHeightCm);
}

void UPDAbility_PlantSpine::LaunchQuill(const APDQuillWalker& Walker, const FVector& Place)
{
	M_FlightStart = GetLaunchPlace(Walker);
	M_FlightEnd = Place;
	M_FlightSeconds = GetFlightSeconds(FVector::Dist(M_FlightStart, M_FlightEnd));
	M_FlightAge = 0.f;
	bM_IsFlying = true;
	MakeFlyingQuill();
	PlayLegRecoil();
	SetComponentTickEnabled(true);
}

void UPDAbility_PlantSpine::MakeFlyingQuill()
{
	using namespace PDAbilityPlantSpineStatics;
	AActor* const Owner = GetOwner();
	if (not IsValid(Owner) || not FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FString(FlyingQuillPath))))
	{
		return;
	}
	UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, FlyingQuillPath);
	if (not IsValid(Mesh))
	{
		return;
	}
	M_FlyingQuill = NewObject<UStaticMeshComponent>(Owner);
	M_FlyingQuill->SetMobility(EComponentMobility::Movable);
	M_FlyingQuill->SetupAttachment(Owner->GetRootComponent());
	M_FlyingQuill->SetUsingAbsoluteLocation(true);
	M_FlyingQuill->SetUsingAbsoluteRotation(true);
	M_FlyingQuill->SetUsingAbsoluteScale(true);
	M_FlyingQuill->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_FlyingQuill->SetCanEverAffectNavigation(false);
	(void)M_FlyingQuill->SetStaticMesh(Mesh);
	M_FlyingQuill->RegisterComponent();
	M_FlyingQuill->SetWorldScale3D(FlyingQuillScale);
	M_FlyingQuill->SetWorldLocationAndRotation(M_FlightStart, (M_FlightEnd - M_FlightStart).Rotation());
}

void UPDAbility_PlantSpine::PlayLegRecoil() const
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(Owner);
	for (const USkeletalMeshComponent* const Mesh : Meshes)
	{
		if (UPDVehicleLegsAnimInstance* const Legs = Cast<UPDVehicleLegsAnimInstance>(Mesh->GetAnimInstance()))
		{
			constexpr float NormalShot = 1.f;
			Legs->PlayRecoil(NormalShot, -(M_FlightEnd - M_FlightStart).GetSafeNormal2D());
			return;
		}
	}
}

void UPDAbility_PlantSpine::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not bM_IsFlying)
	{
		SetComponentTickEnabled(false);
		return;
	}
	M_FlightAge += DeltaTime;
	const float Share = M_FlightAge / FMath::Max(M_FlightSeconds, UE_KINDA_SMALL_NUMBER);
	if (Share >= 1.f)
	{
		StopFlight();
		PlantSpine();
		return;
	}
	if (IsValid(M_FlyingQuill))
	{
		constexpr float AheadShare = 0.02f;
		const FVector Here = GetFlightPlace(M_FlightStart, M_FlightEnd, Share);
		const FVector Ahead = GetFlightPlace(M_FlightStart, M_FlightEnd, Share + AheadShare);
		M_FlyingQuill->SetWorldLocationAndRotation(Here, (Ahead - Here).Rotation());
	}
}

void UPDAbility_PlantSpine::PlantSpine()
{
	UWorld* const World = GetWorld();
	const AActor* const Owner = GetOwner();
	const uint8 Player = GetOwnerPlayer();
	if (World == nullptr || not IsValid(Owner) || Player == 0)
	{
		return;
	}
	if (APDPlantedSpine* const Old = M_Spine.Get())
	{
		Old->Wither();
	}
	const FRotator Facing(0.f, (M_FlightEnd - M_FlightStart).Rotation().Yaw, 0.f);
	M_Spine = Cast<APDPlantedSpine>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, GetSpineClass(), FTransform(Facing, M_FlightEnd), Player));
	if (not M_Spine.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("The planted spine of the Quill Walker was not spawned: ")
			+ Owner->GetName());
	}
}

void UPDAbility_PlantSpine::StopFlight()
{
	bM_IsFlying = false;
	SetComponentTickEnabled(false);
	if (IsValid(M_FlyingQuill))
	{
		M_FlyingQuill->DestroyComponent();
	}
	M_FlyingQuill = nullptr;
}

UClass* UPDAbility_PlantSpine::GetSpineClass()
{
	using namespace PDAbilityPlantSpineStatics;
	if (FPackageName::DoesPackageExist(FString(SpineBlueprintPackage)))
	{
		UClass* const Blueprint = PDAbilitySpawn::LoadUnitClass(SpineBlueprintName);
		if (Blueprint != nullptr && Blueprint->IsChildOf(APDPlantedSpine::StaticClass()))
		{
			return Blueprint;
		}
	}
	return APDPlantedSpine::StaticClass();
}

void UPDAbility_PlantSpine::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// A quill in the air is lost with its Walker; a spine that stands stays until its time is up.
	StopFlight();
	Super::EndPlay(EndPlayReason);
}
