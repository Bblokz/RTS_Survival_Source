// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAceComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSEnemyAce, Log, All);

namespace EnemyAceConstants
{
	constexpr float UpdateIntervalSeconds = 0.2f;

	constexpr double StuckCheckSeconds = 3.0;
	constexpr float StuckDistance = 100.f;

	// Rings start behind the muzzle brake and run back along the barrel; more kills than fit still count.
	constexpr float FirstRingBehindMuzzle = 110.f;
	constexpr float RingSpacing = 17.f;
	constexpr int32 MaxRings = 14;
	// The engine cylinder is 100 cm wide and high.
	constexpr float RingMeshSize = 100.f;
	constexpr float RingWidthScale = 0.07f;
	const FName RingColorParameter(TEXT("Color"));
	const FLinearColor RingColor(0.72f, 0.70f, 0.62f);
}

UEnemyAceComponent::UEnemyAceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RingMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RingMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	M_RingMesh = RingMesh.Object;
	M_RingMaterial = RingMaterial.Object;
}

void UEnemyAceComponent::StartAce(const FEnemyAceSettings& Settings, const FVector& ExitLocation)
{
	ATankMaster* const Tank = Cast<ATankMaster>(GetOwner());
	UWorld* const World = GetWorld();
	if (not IsValid(Tank) || not IsValid(World) || M_Tank.IsValid())
	{
		RTSFunctionLibrary::ReportError("An enemy ace needs a tank and can only be started once: " + GetPathName());
		return;
	}
	M_Tank = Tank;
	M_Settings = Settings;
	M_Escape.ExitLocation = ExitLocation;
	M_TankDiesHandle = Tank->OnUnitDies.AddUObject(this, &UEnemyAceComponent::OnTankDies);
	TWeakObjectPtr<UEnemyAceComponent> WeakThis(this);
	World->GetTimerManager().SetTimer(M_UpdateTimerHandle, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->UpdateAce();
		}
	}), EnemyAceConstants::UpdateIntervalSeconds, true);
}

void UEnemyAceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopWatching();
	Super::EndPlay(EndPlayReason);
}

bool UEnemyAceComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Tank", "UEnemyAceComponent::GetIsValidTank", this);
	return false;
}

bool UEnemyAceComponent::GetIsMeetingOver() const
{
	return M_State == EEnemyAceState::Escaped || M_State == EEnemyAceState::Killed;
}

void UEnemyAceComponent::SetAceState(const EEnemyAceState NewState)
{
	if (GetIsMeetingOver() || M_State == NewState)
	{
		return;
	}
	M_State = NewState;
	UE_LOG(LogRTSEnemyAce, Display, TEXT("RTS_ACE %s is now %s"), *GetNameSafe(GetOwner()),
	       *UEnum::GetValueAsString(NewState));
	OnAceStateChanged.Broadcast(NewState);
}

void UEnemyAceComponent::StopWatching()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_UpdateTimerHandle);
	}
	if (M_Tank.IsValid())
	{
		M_Tank->OnUnitDies.Remove(M_TankDiesHandle);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Escape
// ---------------------------------------------------------------------------------------------------------------------

void UEnemyAceComponent::UpdateAce()
{
	if (GetIsMeetingOver() || not RTSFunctionLibrary::RTSIsValid(M_Tank.Get()))
	{
		return;
	}
	if (M_State == EEnemyAceState::Escaping)
	{
		UpdateEscape();
		return;
	}
	if (GetIsHurtEnoughToBreakOff())
	{
		StartEscape();
	}
}

bool UEnemyAceComponent::GetIsHurtEnoughToBreakOff() const
{
	const UHealthComponent* const Health = M_Tank->GetHealthComponent();
	return IsValid(Health) && Health->GetHealthPercentage() <= M_Settings.BreakOffHealthRatio;
}

void UEnemyAceComponent::StartEscape()
{
	OrderDriveToExit();
	SetAceState(EEnemyAceState::Escaping);
}

void UEnemyAceComponent::OrderDriveToExit()
{
	const FVector TankLocation = M_Tank->GetActorLocation();
	const FRotator TowardsExit(0.f, (M_Escape.ExitLocation - TankLocation).Rotation().Yaw, 0.f);
	constexpr bool bReplaceOrders = true;
	const ECommandQueueError Error = M_Tank->MoveToLocation(M_Escape.ExitLocation, bReplaceOrders, TowardsExit);
	if (Error != ECommandQueueError::NoError)
	{
		UE_LOG(LogRTSEnemyAce, Warning, TEXT("RTS_ACE drive to the exit was refused: %s"),
		       *UEnum::GetValueAsString(Error));
	}
	M_Escape.LastCheckedLocation = TankLocation;
	M_Escape.NextStuckCheckSeconds = GetWorld()->GetTimeSeconds() + EnemyAceConstants::StuckCheckSeconds;
}

void UEnemyAceComponent::UpdateEscape()
{
	if (FVector::Dist2D(M_Tank->GetActorLocation(), M_Escape.ExitLocation) <= M_Settings.ExitArrivalRadius)
	{
		LeaveMap();
		return;
	}
	if (GetWorld()->GetTimeSeconds() >= M_Escape.NextStuckCheckSeconds)
	{
		KeepDriving();
	}
}

void UEnemyAceComponent::KeepDriving()
{
	const FVector TankLocation = M_Tank->GetActorLocation();
	const bool bHasMoved = FVector::Dist2D(TankLocation, M_Escape.LastCheckedLocation) > EnemyAceConstants::StuckDistance;
	if (not bHasMoved || M_Tank->GetActiveCommandID() != EAbilityID::IdMove)
	{
		UE_LOG(LogRTSEnemyAce, Display, TEXT("RTS_ACE drive to the exit ordered again (moved=%d)"), bHasMoved);
		OrderDriveToExit();
		return;
	}
	M_Escape.LastCheckedLocation = TankLocation;
	M_Escape.NextStuckCheckSeconds = GetWorld()->GetTimeSeconds() + EnemyAceConstants::StuckCheckSeconds;
}

void UEnemyAceComponent::LeaveMap()
{
	StopWatching();
	SetAceState(EEnemyAceState::Escaped);
	// Destroyed without dying, like units that retreat off the map: no wreck and no kill for the player.
	if (GetIsValidTank())
	{
		M_Tank->Destroy();
	}
}

void UEnemyAceComponent::OnTankDies()
{
	SetAceState(EEnemyAceState::Killed);
}

// ---------------------------------------------------------------------------------------------------------------------
// Kill rings
// ---------------------------------------------------------------------------------------------------------------------

void UEnemyAceComponent::NotifyTankKilledActor(const ATankMaster& Killer, AActor* KilledActor)
{
	UEnemyAceComponent* const Ace = Killer.FindComponentByClass<UEnemyAceComponent>();
	if (not IsValid(Ace))
	{
		return;
	}
	Ace->OnTankKilledActor(KilledActor);
}

void UEnemyAceComponent::OnTankKilledActor(AActor* KilledActor)
{
	const bool bIsPlayerTank = IsValid(Cast<ATankMaster>(KilledActor))
		&& FRTSPlayers::IsHumanPlayer(FRTSPlayers::GetOwningPlayerOfActor(KilledActor));
	if (not bIsPlayerTank || M_CountedKills.Contains(KilledActor))
	{
		return;
	}
	M_CountedKills.Add(KilledActor);
	AddKillRing();
	OnAceKill.Broadcast(GetKillCount());
}

#if RTS_WITH_MAP_TESTS
void UEnemyAceComponent::MapTest_AddRings(const int32 RingCount)
{
	for (int32 RingIndex = 0; RingIndex < RingCount; ++RingIndex)
	{
		AddKillRing();
	}
}
#endif

void UEnemyAceComponent::AddKillRing()
{
	using namespace EnemyAceConstants;
	FEnemyAceBarrel Barrel;
	if (M_KillRings.Num() >= MaxRings || not FindBarrel(Barrel))
	{
		return;
	}
	UMeshComponent* const GunMesh = Barrel.GunMesh.Get();
	// Owned by the turret, so the fog hides the rings with it.
	UStaticMeshComponent* const Ring = NewObject<UStaticMeshComponent>(GunMesh->GetOwner());
	Ring->SetMobility(EComponentMobility::Movable);
	Ring->SetStaticMesh(M_RingMesh);
	Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ring->SetGenerateOverlapEvents(false);
	Ring->SetCanEverAffectNavigation(false);
	Ring->SetMaterial(0, M_RingMaterial);
	Ring->RegisterComponent();
	if (UMaterialInstanceDynamic* const Paint = Ring->CreateDynamicMaterialInstance(0))
	{
		Paint->SetVectorParameterValue(RingColorParameter, RingColor);
	}

	const FTransform Muzzle = GunMesh->GetSocketTransform(Barrel.MuzzleSocket);
	const FVector BarrelDirection = GetBarrelDirection(*GunMesh, Muzzle);
	const float BehindMuzzle = FirstRingBehindMuzzle + M_KillRings.Num() * RingSpacing;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, BarrelDirection).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(BarrelDirection, Right);
	const FVector ToBarrelCentre = Right * M_Settings.RingCentreOffset.X + Up * M_Settings.RingCentreOffset.Y;
	const float DiameterScale = M_Settings.RingDiameter / RingMeshSize;
	Ring->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(BarrelDirection).ToQuat(),
	                                   Muzzle.GetLocation() - BarrelDirection * BehindMuzzle + ToBarrelCentre,
	                                   FVector(DiameterScale, DiameterScale, RingWidthScale)));
	// On the muzzle socket, so the rings follow aiming and recoil.
	Ring->AttachToComponent(GunMesh, FAttachmentTransformRules::KeepWorldTransform, Barrel.MuzzleSocket);
	M_KillRings.Add(Ring);
}

bool UEnemyAceComponent::FindBarrel(FEnemyAceBarrel& OutBarrel) const
{
	if (not GetIsValidTank())
	{
		return false;
	}
	float LargestCalibre = 0.f;
	for (const ACPPTurretsMaster* const Turret : M_Tank->GetTurrets())
	{
		UWeaponState* const Weapon = IsValid(Turret) ? Turret->GetLargestCalibreWeapon() : nullptr;
		UMeshComponent* const GunMesh = IsValid(Turret) ? Turret->GetModuleBindingMesh() : nullptr;
		if (not IsValid(Weapon) || not IsValid(GunMesh)
			|| Weapon->GetRawWeaponData().WeaponCalibre <= LargestCalibre)
		{
			continue;
		}
		LargestCalibre = Weapon->GetRawWeaponData().WeaponCalibre;
		OutBarrel.GunMesh = GunMesh;
		OutBarrel.MuzzleSocket = Weapon->GetWeaponSocket();
	}
	return OutBarrel.GunMesh.IsValid() && OutBarrel.GunMesh->DoesSocketExist(OutBarrel.MuzzleSocket);
}

FVector UEnemyAceComponent::GetBarrelDirection(const UMeshComponent& GunMesh, const FTransform& Muzzle)
{
	// Models differ in which socket axis points out of the barrel: take the one that best points away from the turret.
	const FVector AwayFromTurret = (Muzzle.GetLocation() - GunMesh.GetComponentLocation()).GetSafeNormal2D();
	FVector BestDirection = AwayFromTurret;
	float BestDot = 0.f;
	for (const EAxis::Type Axis : {EAxis::X, EAxis::Y, EAxis::Z})
	{
		const FVector Direction = Muzzle.GetUnitAxis(Axis);
		const float Dot = Direction | AwayFromTurret;
		if (FMath::Abs(Dot) > BestDot)
		{
			BestDot = FMath::Abs(Dot);
			BestDirection = Dot > 0.f ? Direction : -Direction;
		}
	}
	return BestDirection;
}
