// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormBiteComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PDDrillTouch.h"
#include "PDWormBiteState.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDReach.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDWormBiteStatics
{
	// The trace starts this far behind the bow, so that it also hits something the bow is pressed into.
	constexpr float StartBehindBowCm = 100.f;
	// The target may have moved this far since the strike began.
	constexpr float MovedCm = 200.f;
	// The path to a target ends at the edge of the room that others keep round it, which can be just outside the reach.
	constexpr float StandsShortCm = 80.f;
	constexpr float StandingSpeedCms = 20.f;
	// The mouth of a drill goes round in a ring of about 1.5 m: bored only up to the plate it passes the corner of a hull by.
	constexpr float BoresPastPlateCm = 100.f;

	FVector GetPlaceInHull(const AActor& Vehicle, const FVector& Plate)
	{
		const FVector ToMiddle = Vehicle.GetActorLocation() - Plate;
		return Plate + FVector(ToMiddle.X, ToMiddle.Y, 0.0).GetClampedToMaxSize(BoresPastPlateCm);
	}
}

void UPDWormBiteComponent::InitBite(USkeletalMeshComponent& Chassis, const int32 OwningPlayer, const FPDWormBite& Bite)
{
	M_Chassis = &Chassis;
	M_Bite = Bite;
	M_Footprint = RTSVehicleFootprint::BuildFromChassisMesh(&Chassis);
	if (not M_Footprint.GetIsValid())
	{
		RTSFunctionLibrary::ReportError("The worm's mesh has no collision body, so its bite has no place: "
			+ GetNameSafe(GetOwner()));
	}
	CreateBitePoint(Chassis);
	FHullWeaponSettings Settings;
	Settings.MinMaxYaw = FVector2D(-Bite.YawDegrees, Bite.YawDegrees);
	InitHullWeaponComponent(M_BitePoint, Settings);

	FInitWeaponStatTrace Weapon;
	Weapon.OwningPlayer = OwningPlayer;
	Weapon.WeaponName = Bite.Weapon;
	Weapon.WeaponBurstMode = EWeaponFireMode::Single;
	Weapon.WeaponOwner = TScriptInterface<IWeaponOwner>(this);
	Weapon.MeshComponent = M_BitePoint;
	Weapon.WeaponVFX = BiteVfx;
	SetupTraceWeapon(Weapon);
}

void UPDWormBiteComponent::CreateBitePoint(USkeletalMeshComponent& Chassis)
{
	M_BitePoint = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("BitePoint"));
	M_BitePoint->SetupAttachment(&Chassis);
	M_BitePoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_BitePoint->SetCanEverAffectNavigation(false);
	M_BitePoint->RegisterComponent();
	M_BitePoint->SetWorldLocation(GetBowLocation()
		- Chassis.GetForwardVector().GetSafeNormal2D() * PDWormBiteStatics::StartBehindBowCm);
}

UWeaponStateTrace* UPDWormBiteComponent::CreateTraceState()
{
	UPDWormBiteState* const State = NewObject<UPDWormBiteState>(this);
	State->InitBite(*this, M_Bite.WindUpSeconds);
	State->OnWindUp.BindUObject(this, &UPDWormBiteComponent::OnStateWindsUp);
	State->OnStab.BindUObject(this, &UPDWormBiteComponent::OnStateHits);
	M_State = State;
	return State;
}

FVector UPDWormBiteComponent::GetMiddle() const
{
	const AActor* const Vehicle = GetOwner();
	if (not IsValid(Vehicle) || not M_Chassis.IsValid())
	{
		return FVector::ZeroVector;
	}
	const FVector2D Forward = FVector2D(Vehicle->GetActorForwardVector()).GetSafeNormal();
	return FVector(M_Footprint.GetWorldCenter(FVector2D(Vehicle->GetActorLocation()), Forward),
		M_Chassis->GetComponentLocation().Z + RTSVehicleFootprint::GetChassisCollisionBox(
			M_Chassis.Get(), FTransform::Identity).GetCenter().Z);
}

FVector UPDWormBiteComponent::GetBowLocation() const
{
	const AActor* const Vehicle = GetOwner();
	return IsValid(Vehicle)
		? GetMiddle() + Vehicle->GetActorForwardVector().GetSafeNormal2D() * M_Footprint.HalfLength
		: FVector::ZeroVector;
}

bool UPDWormBiteComponent::GetIsTargetInRange(const FVector& TargetLocation, const FVector& /*WeaponLocation*/) const
{
	const AActor* const Target = GetCurrentTargetActor();
	if (not IsValid(Target))
	{
		// Ordered to attack the ground.
		return FVector::DistSquared2D(GetBowLocation(), TargetLocation) <= FMath::Square(M_Bite.ReachCm);
	}
	return GetIsBeside(*Target);
}

float UPDWormBiteComponent::FindGap(const AActor& Target, const FVector& From, FVector& OutSurface) const
{
	const AActor* const Vehicle = GetOwner();
	const URTSComponent* const RTS = IsValid(Vehicle) ? Vehicle->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(RTS))
	{
		return TNumericLimits<float>::Max();
	}
	return PDReach::FindNearestSurface(
		Target, From, FRTSPlayerCollision::GetWeaponTraceChannel(RTS->GetOwningPlayer()), OutSurface);
}

bool UPDWormBiteComponent::GetIsBeside(const AActor& Target) const
{
	const AActor* const Vehicle = GetOwner();
	const bool bStands = IsValid(Vehicle) && Vehicle->GetVelocity().SizeSquared2D() < FMath::Square(PDWormBiteStatics::StandingSpeedCms);
	FVector Unused;
	return FindGap(Target, GetMiddle(), Unused)
		<= M_Footprint.HalfLength + M_Bite.ReachCm + (bStands ? PDWormBiteStatics::StandsShortCm : 0.f);
}

FVector UPDWormBiteComponent::FindBiteGoal()
{
	const AActor* const Target = GetCurrentTargetActor();
	if (not IsValid(Target))
	{
		constexpr int32 OnlyWeapon = 0;
		return GetTargetLocation(OnlyWeapon);
	}
	FVector Surface = Target->GetActorLocation();
	(void)FindGap(*Target, IsValid(M_BitePoint) ? M_BitePoint->GetComponentLocation() : GetMiddle(), Surface);
	const bool bBoresIn = M_Bite.bWaitsForMouth && Target->IsA<ATankMaster>();
	return bBoresIn ? PDWormBiteStatics::GetPlaceInHull(*Target, Surface) : Surface;
}

float UPDWormBiteComponent::GetGapToPrey(const FVector& Neck, const FVector& Mouth) const
{
	const AActor* const Target = GetCurrentTargetActor();
	if (not IsValid(Target))
	{
		return TNumericLimits<float>::Max();
	}
	// Of a squad, the soldier that the bite hits.
	const FVector Bow = IsValid(M_BitePoint) ? M_BitePoint->GetComponentLocation() : GetMiddle();
	const AActor& Body = PDReach::FindNearestBody(*Target, Bow);
	const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Body);
	const UCapsuleComponent* const Capsule = IsValid(Soldier) ? Soldier->GetCapsuleComponent() : nullptr;
	if (IsValid(Capsule))
	{
		return FPDDrillTouch::GetGapToSoldier(Neck, Mouth, Capsule->GetComponentLocation(),
			Capsule->GetScaledCapsuleHalfHeight(), Capsule->GetScaledCapsuleRadius());
	}
	for (const float Distance : {FPDDrillTouch::TouchCm, FPDDrillTouch::FarthestCm})
	{
		if (GetIsWithin(Body, Mouth, Distance))
		{
			return Distance;
		}
	}
	return TNumericLimits<float>::Max();
}

bool UPDWormBiteComponent::GetIsWithin(const AActor& Vehicle, const FVector& Place, const float DistanceCm) const
{
	const AActor* const Worm = GetOwner();
	const URTSComponent* const RTS = IsValid(Worm) ? Worm->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(RTS))
	{
		return false;
	}
	const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(RTS->GetOwningPlayer());
	const FCollisionShape Ball = FCollisionShape::MakeSphere(DistanceCm);
	bool bIsWithin = false;
	constexpr bool bIncludeChildActors = true;
	Vehicle.ForEachComponent<UPrimitiveComponent>(bIncludeChildActors, [&](const UPrimitiveComponent* const Part)
	{
		bIsWithin = bIsWithin || (Part->IsQueryCollisionEnabled() && Part->GetCollisionResponseToChannel(Channel) == ECR_Block
			&& Part->OverlapComponent(Place, FQuat::Identity, Ball));
	});
	return bIsWithin;
}

bool UPDWormBiteComponent::GetStillReachesTarget() const
{
	const AActor* const Target = GetCurrentTargetActor();
	if (not IsValid(Target))
	{
		return false;
	}
	FVector Unused;
	return FindGap(*Target, GetMiddle(), Unused) <= M_Footprint.HalfLength + M_Bite.ReachCm + PDWormBiteStatics::MovedCm;
}

AActor* UPDWormBiteComponent::GetPreyBeside() const
{
	AActor* const Target = GetCurrentTargetActor();
	return IsValid(Target) && GetIsBeside(*Target) ? Target : nullptr;
}

void UPDWormBiteComponent::SetHoldsBack(const bool bHoldsBack)
{
	if (bM_HoldsBack == bHoldsBack || not M_State.IsValid())
	{
		return;
	}
	bM_HoldsBack = bHoldsBack;
	M_State->SetModuleFireRestriction(this, bHoldsBack);
}

void UPDWormBiteComponent::HurtThroughArmor(AActor& Target, const float Damage)
{
	if (M_State.IsValid())
	{
		M_State->HurtThroughArmor(Target, Damage);
	}
}

void UPDWormBiteComponent::CancelBite()
{
	if (M_State.IsValid())
	{
		M_State->CancelBite();
	}
}
