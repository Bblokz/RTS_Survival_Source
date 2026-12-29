// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawShellMarks.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawEnemyRules.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "UObject/ConstructorHelpers.h"

namespace WarsawShellMarksPrivate
{
	constexpr int32 HarvestPlayer = 2;
	// No other gun of the Harvest in this mission is this big.
	constexpr int32 BatteryMm = 152;
	constexpr float LookEverySeconds = 0.2f;
	constexpr double PlaneCm = 100.0;
	constexpr double PaddingCm = 100.0;
	constexpr double LiftCm = 25.0;
	constexpr double TraceCm = 10000.0;
	// Inside this part of the ring a tank dies.
	constexpr double DeadlyShare = 0.75;

	// The target ring of the enemy's freeze strike; its folder is always cooked.
	const TCHAR* const RingPath = TEXT("/Game/RTS_Survival/Materials/AimMaterials/TargetAreas/M_TargetArea_V2Rocket.M_TargetArea_V2Rocket");

	bool GetIsFlying(const AProjectile* const Shell)
	{
		return IsValid(Shell) && not Shell->IsHidden() && Shell->GetOwningPlayer() == HarvestPlayer
			&& Shell->GetWeaponCalibre() == BatteryMm;
	}

	FVector FindGround(const UWorld& World, const FVector& Place)
	{
		const FVector Up(0.0, 0.0, TraceCm);
		FHitResult Hit;
		return World.LineTraceSingleByChannel(Hit, Place + Up, Place - Up, COLLISION_TRACE_LANDSCAPE) ? Hit.ImpactPoint : Place;
	}
}

AWarsawShellMark::AWarsawShellMark()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Plane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plane"));
	SetRootComponent(M_Plane);
	M_Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Plane->SetCanEverAffectNavigation(false);
	M_Plane->SetCastShadow(false);
	static const ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	M_Plane->SetStaticMesh(Plane.Object);
}

void AWarsawShellMark::Show(UMaterialInterface& Material, const double RadiusCm)
{
	using namespace WarsawShellMarksPrivate;
	const double Size = 2.0 * (RadiusCm + PaddingCm);
	UMaterialInstanceDynamic* const Ring = UMaterialInstanceDynamic::Create(&Material, this);
	Ring->SetScalarParameterValue(TEXT("PlaneLength"), Size);
	Ring->SetScalarParameterValue(TEXT("PlaneWidth"), Size);
	Ring->SetScalarParameterValue(TEXT("StripLength"), 0.f);
	Ring->SetScalarParameterValue(TEXT("AreaRadius"), RadiusCm);
	Ring->SetScalarParameterValue(TEXT("InnerRadius"), RadiusCm * DeadlyShare);
	Ring->SetScalarParameterValue(TEXT("IsDrawing"), 1.f);
	M_Plane->SetMaterial(0, Ring);
	SetActorScale3D(FVector(Size / PlaneCm, Size / PlaneCm, 1.0));
}

void UWarsawShellMarks::Begin(const float RadiusCm)
{
	using namespace WarsawShellMarksPrivate;
	M_RadiusCm = RadiusCm;
	M_Material = LoadObject<UMaterialInterface>(nullptr, RingPath);
	if (not IsValid(M_Material))
	{
		RTSFunctionLibrary::ReportError(TEXT("Warsaw: the ring for shells of the battery is missing."));
		return;
	}
	constexpr bool bIsRepeated = true;
	GetWorld()->GetTimerManager().SetTimer(M_Timer, FTimerDelegate::CreateUObject(this, &UWarsawShellMarks::Look),
	                                       LookEverySeconds, bIsRepeated);
}

void UWarsawShellMarks::End()
{
	GetWorld()->GetTimerManager().ClearTimer(M_Timer);
	for (const TPair<TWeakObjectPtr<AProjectile>, TWeakObjectPtr<AWarsawShellMark>>& Mark : M_Marks)
	{
		if (Mark.Value.IsValid())
		{
			(void)Mark.Value->Destroy();
		}
	}
	M_Marks.Reset();
}

void UWarsawShellMarks::Look()
{
	using namespace WarsawShellMarksPrivate;
	for (auto Mark = M_Marks.CreateIterator(); Mark; ++Mark)
	{
		if (GetIsFlying(Mark->Key.Get()))
		{
			continue;
		}
		if (Mark->Value.IsValid())
		{
			(void)Mark->Value->Destroy();
		}
		Mark.RemoveCurrent();
	}
	for (TActorIterator<AProjectile> It(GetWorld()); It; ++It)
	{
		if (GetIsFlying(*It) && not M_Marks.Contains(*It))
		{
			AddMark(**It);
		}
	}
}

void UWarsawShellMarks::AddMark(AProjectile& Shell)
{
	using namespace WarsawShellMarksPrivate;
	const UProjectileMovementComponent* const Movement = Shell.FindComponentByClass<UProjectileMovementComponent>();
	if (not IsValid(Movement) || Movement->Velocity.IsNearlyZero())
	{
		return;
	}
	const FVector From = Shell.GetActorLocation();
	// First as if the ground were level with the gun, then with the ground found there.
	FVector Place = From;
	constexpr int32 Rounds = 3;
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		Place = FindGround(*GetWorld(), WarsawEnemyRules::GetLanding(From, Movement->Velocity, Movement->GetGravityZ(), Place.Z));
	}
	AWarsawShellMark* const Mark = GetWorld()->SpawnActor<AWarsawShellMark>(Place + FVector(0.0, 0.0, LiftCm), FRotator::ZeroRotator);
	if (not IsValid(Mark))
	{
		return;
	}
	Mark->Show(*M_Material, M_RadiusCm);
	M_Marks.Add(&Shell, Mark);
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW battery mark=%s at=(%.1f, %.1f)"), *Shell.GetName(), Place.X / PlaneCm, Place.Y / PlaneCm);
}
