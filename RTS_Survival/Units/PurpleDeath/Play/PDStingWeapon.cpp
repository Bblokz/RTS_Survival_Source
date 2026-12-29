// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDStingWeapon.h"

#include "Components/StaticMeshComponent.h"
#include "PDReach.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadAnimationEnums/SquadAnimationEnums.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "WeaponStateSting.h"

APDStingWeapon::APDStingWeapon()
{
	M_StingPoint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StingPoint"));
	M_StingPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_StingPoint->SetCanEverAffectNavigation(false);
	SetRootComponent(M_StingPoint);
	TargetPreference = ETargetPreference::Infantry;
}

void APDStingWeapon::BeginPlay()
{
	Super::BeginPlay();
	SetWeaponAimOffsetType(ESquadWeaponAimOffset::Rifle);
	SetupOwner(GetParentActor());

	static const FName StingName(TEXT("PD_CrawlerSting"));
	FInitWeaponStatTrace Sting;
	Sting.OwningPlayer = GetOwningPLayerForWeaponInit();
	Sting.WeaponName = StingName;
	Sting.WeaponBurstMode = EWeaponFireMode::Single;
	Sting.WeaponOwner = TScriptInterface<IWeaponOwner>(this);
	Sting.MeshComponent = WeaponMesh;
	Sting.WeaponVFX = StabVfx;
	SetupTraceWeapon(Sting);
}

UWeaponStateTrace* APDStingWeapon::CreateTraceState(const EWeaponName /*WeaponName*/)
{
	UWeaponStateSting* const Sting = NewObject<UWeaponStateSting>(this);
	Sting->SetPoison(PDUnitNumbers::Crawler::PoisonDamagePerSecond, PDUnitNumbers::Crawler::PoisonSeconds);
	return Sting;
}

double APDStingWeapon::GetSquaredDistanceToTarget(const FVector& From, const FVector& TargetLocation)
{
	const AActor* const Target = GetCurrentTargetActor();
	if (not IsValid(Target))
	{
		return Super::GetSquaredDistanceToTarget(From, TargetLocation);
	}
	FVector Surface = TargetLocation;
	return FMath::Square(PDReach::FindNearestSurface(
		*Target, From, FRTSPlayerCollision::GetWeaponTraceChannel(GetOwningPLayerForWeaponInit()), Surface));
}
