// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WeevilCrawler.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleDamageEvent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace WeevilCrawlerConstants
{
	constexpr float GroundTraceHalfHeight = 1000.f;
	constexpr float PathPointReachedDistance = 45.f;
	constexpr float SpotReachedDistance = 80.f;
	// Infantry-sized agent: the crawler fits wherever a soldier walks.
	constexpr float AgentRadius = 45.f;
	constexpr float AgentHeight = 150.f;
	// It only drives at full speed when it roughly faces its next point.
	constexpr float FullSpeedYawDegrees = 35.f;
	constexpr float TurningSpeedScale = 0.35f;
	const FName FuseSocketName(TEXT("Fuse"));
}

AWeevilCrawler::AWeevilCrawler(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	CrawlerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrawlerMesh"));
	SetRootComponent(CrawlerMesh);
	CrawlerMesh->SetCanEverAffectNavigation(false);
	CrawlerMesh->CanCharacterStepUpOn = ECB_No;
}

void AWeevilCrawler::Release(const uint8 NewOwningPlayer, AActor* Target, const FVector& TargetLocation,
                             const FVector& RollOffLocation)
{
	if (M_State != EWeevilCrawlerState::Waiting || not GetIsValidRTSComponent())
	{
		return;
	}
	RTSComponent->SetOwningPlayerRuntime(NewOwningPlayer);
	constexpr bool bBlockAlliedProjectiles = false;
	constexpr bool bOverlapTanks = true;
	FRTS_CollisionSetup::SetupFieldConstructionMeshCollision(CrawlerMesh, NewOwningPlayer, bBlockAlliedProjectiles,
	                                                         bOverlapTanks);
	M_Target = Target;
	M_TargetLocation = TargetLocation;
	M_RollOffStart = GetActorTransform();
	M_RollOffLocation = RollOffLocation;
	M_State = EWeevilCrawlerState::RollingOff;
}

void AWeevilCrawler::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (M_State != EWeevilCrawlerState::RollingOff && M_State != EWeevilCrawlerState::Driving)
	{
		return;
	}
	M_StateSeconds += DeltaSeconds;
	M_LifeSeconds += DeltaSeconds;
	if (M_LifeSeconds >= CrawlerSettings.MaxLifeSeconds)
	{
		constexpr float FullBlast = 1.f;
		Detonate(nullptr, FullBlast);
		return;
	}
	if (M_State == EWeevilCrawlerState::RollingOff)
	{
		TickRollOff();
		return;
	}
	TickDrive(DeltaSeconds);
}

void AWeevilCrawler::TickRollOff()
{
	const float Alpha = FMath::Clamp(M_StateSeconds / FMath::Max(CrawlerSettings.RollOffSeconds, KINDA_SMALL_NUMBER),
	                                 0.f, 1.f);
	FVector Ground = M_RollOffLocation;
	FVector Normal = FVector::UpVector;
	ProjectToGround(Ground, Normal);
	const FRotator Level(0.f, M_RollOffStart.Rotator().Yaw, 0.f);
	// It gathers speed on the ramp and drops the last bit.
	const float Eased = FMath::Square(Alpha);
	SetActorLocationAndRotation(FMath::Lerp(M_RollOffStart.GetLocation(), Ground, Eased),
	                            FQuat::Slerp(M_RollOffStart.GetRotation(), Level.Quaternion(), Eased));
	if (Alpha < 1.f)
	{
		return;
	}
	M_State = EWeevilCrawlerState::Driving;
	M_StateSeconds = 0.f;
	UpdatePath();
}

void AWeevilCrawler::TickDrive(const float DeltaSeconds)
{
	constexpr float FullBlast = 1.f;
	if (GetIsFuseTouchingTarget())
	{
		Detonate(M_Target.Get(), FullBlast);
		return;
	}
	if (GetHasReachedSpot())
	{
		Detonate(nullptr, FullBlast);
		return;
	}
	M_SecondsToRepath -= DeltaSeconds;
	if (M_SecondsToRepath <= 0.f)
	{
		UpdatePath();
	}
	while (M_PathPoints.IsValidIndex(M_NextPathPoint)
		&& FVector::DistSquared2D(M_PathPoints[M_NextPathPoint], GetActorLocation())
		< FMath::Square(WeevilCrawlerConstants::PathPointReachedDistance))
	{
		++M_NextPathPoint;
	}
	// The navmesh stops short of a hull or a wall; the last stretch goes straight at it.
	MoveTowards(M_PathPoints.IsValidIndex(M_NextPathPoint) ? M_PathPoints[M_NextPathPoint] : GetGoalLocation(),
	            DeltaSeconds);
}

FVector AWeevilCrawler::GetGoalLocation() const
{
	return M_Target.IsValid() ? M_Target->GetActorLocation() : M_TargetLocation;
}

void AWeevilCrawler::UpdatePath()
{
	using namespace WeevilCrawlerConstants;
	M_SecondsToRepath = CrawlerSettings.RepathSeconds;
	if (M_Target.IsValid())
	{
		// Keeps the last known spot for when the target dies on the way.
		M_TargetLocation = M_Target->GetActorLocation();
	}
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavAgentProperties Agent;
	Agent.AgentRadius = AgentRadius;
	Agent.AgentHeight = AgentHeight;
	const ANavigationData* NavData = IsValid(NavigationSystem) ? NavigationSystem->GetNavDataForProps(Agent) : nullptr;
	if (not IsValid(NavData))
	{
		RTSFunctionLibrary::ReportError(TEXT("Weevil crawler found no navigation data; it drives straight on."));
		return;
	}
	FPathFindingQuery Query(this, *NavData, GetActorLocation(), GetGoalLocation());
	Query.SetAllowPartialPaths(true);
	const FPathFindingResult Path = NavigationSystem->FindPathSync(Agent, Query);
	if (not Path.IsSuccessful() || not Path.Path.IsValid())
	{
		return;
	}
	M_PathPoints.Reset();
	for (const FNavPathPoint& Point : Path.Path->GetPathPoints())
	{
		M_PathPoints.Add(Point.Location);
	}
	// Point 0 is where the crawler stands.
	M_NextPathPoint = 1;
}

void AWeevilCrawler::MoveTowards(const FVector& Point, const float DeltaSeconds)
{
	using namespace WeevilCrawlerConstants;
	const FVector ToPoint = (Point - GetActorLocation()).GetSafeNormal2D();
	if (ToPoint.IsNearlyZero())
	{
		return;
	}
	const float CurrentYaw = GetActorRotation().Yaw;
	const float TargetYaw = ToPoint.Rotation().Yaw;
	const float NewYaw = FMath::FixedTurn(CurrentYaw, TargetYaw, CrawlerSettings.TurnSpeed * DeltaSeconds);
	const float YawLeft = FMath::Abs(FMath::FindDeltaAngleDegrees(NewYaw, TargetYaw));
	const float Speed = CrawlerSettings.DriveSpeed * (YawLeft > FullSpeedYawDegrees ? TurningSpeedScale : 1.f);
	const FVector Forward = FRotator(0.f, NewYaw, 0.f).Vector();
	FVector NewLocation = GetActorLocation() + Forward * Speed * DeltaSeconds;
	FVector Normal = FVector::UpVector;
	ProjectToGround(NewLocation, Normal);
	SetActorLocationAndRotation(NewLocation, FRotationMatrix::MakeFromZX(Normal, Forward).ToQuat());
}

bool AWeevilCrawler::ProjectToGround(FVector& InOutLocation, FVector& OutNormal) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Offset(0.f, 0.f, WeevilCrawlerConstants::GroundTraceHalfHeight);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WeevilGround), false, this);
	FHitResult Hit;
	if (not World->LineTraceSingleByChannel(Hit, InOutLocation + Offset, InOutLocation - Offset,
	                                        COLLISION_TRACE_LANDSCAPE, Params))
	{
		return false;
	}
	InOutLocation = Hit.ImpactPoint;
	OutNormal = Hit.ImpactNormal;
	return true;
}

bool AWeevilCrawler::GetIsFuseTouchingTarget() const
{
	if (not M_Target.IsValid())
	{
		return false;
	}
	const FVector Fuse = CrawlerMesh->GetSocketLocation(WeevilCrawlerConstants::FuseSocketName);
	FVector Closest;
	float Nearest = TNumericLimits<float>::Max();
	TInlineComponentArray<UPrimitiveComponent*> Primitives(M_Target.Get());
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		if (not IsValid(Primitive) || Primitive->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const float Distance = Primitive->GetClosestPointOnCollision(Fuse, Closest);
		// Negative: this body cannot answer (no simple collision); 0: the fuse is inside it.
		if (Distance >= 0.f)
		{
			Nearest = FMath::Min(Nearest, Distance);
		}
	}
	return Nearest <= CrawlerSettings.FuseDistance;
}

bool AWeevilCrawler::GetHasReachedSpot() const
{
	return not M_Target.IsValid() && FVector::DistSquared2D(GetActorLocation(), M_TargetLocation)
		<= FMath::Square(WeevilCrawlerConstants::SpotReachedDistance);
}

void AWeevilCrawler::UnitDies(const ERTSDeathType DeathType)
{
	if (M_State != EWeevilCrawlerState::Detonated)
	{
		Detonate(nullptr, CrawlerSettings.ShotDownBlastScale);
		return;
	}
	Super::UnitDies(DeathType);
}

void AWeevilCrawler::Detonate(AActor* DirectTarget, const float BlastScale)
{
	if (M_State == EWeevilCrawlerState::Detonated)
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// Set first: the splash may come back to this actor.
	M_State = EWeevilCrawlerState::Detonated;
	if (IsValid(DirectTarget))
	{
		DealDirectDamage(*DirectTarget, BlastScale);
	}
	DealSplashDamage(DirectTarget, BlastScale);
	BlastSettings.CollapseFX.CreateFX(this);
	UnitDies(ERTSDeathType::Kinetic);
}

void AWeevilCrawler::DealDirectDamage(AActor& Target, const float BlastScale)
{
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	const float Damage = BlastScale * FRTSWeaponHelpers::GetDamageWithFlux(
		BlastSettings.AverageDamage, static_cast<int32>(DamageFluxPercentage));
	if (Damage <= 0.f)
	{
		return;
	}
	FDamageEvent BasicEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	UArmorCalculation* Armor = Target.FindComponentByClass<UArmorCalculation>();
	if (not IsValid(Armor))
	{
		Target.TakeDamage(Damage, BasicEvent, GetInstigatorController(), this);
		return;
	}
	FVehicleModuleDamageEvent MineEvent = FVehicleModuleDamageEvent::MakeExplosionEvent(
		Armor, EVehicleModuleDelivery::Mine, GetActorLocation(), Damage, GetUniqueID(), BasicEvent.DamageTypeClass);
	Target.TakeDamage(Damage, MineEvent, GetInstigatorController(), this);
}

void AWeevilCrawler::DealSplashDamage(AActor* DirectTarget, const float BlastScale)
{
	if (BlastSettings.AOERange <= 0.f || BlastSettings.AOEDamage <= 0.f || not GetIsValidRTSComponent())
	{
		return;
	}
	TArray<TWeakObjectPtr<AActor>> Ignored = {this};
	if (IsValid(DirectTarget))
	{
		Ignored.Add(DirectTarget);
	}
	// The controller outlives this actor, which is gone before the async splash lands.
	AActor* const Causer = GetDamageCauserController();
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		IsValid(Causer) ? Causer : this, GetActorLocation(), BlastSettings.AOERange,
		BlastSettings.AOEDamage * BlastScale, BlastSettings.AOEFallOffScaler, BlastSettings.FullArmorPen,
		BlastSettings.ArmorPenFallOff, BlastSettings.MaxArmorPen, ERTSDamageType::Kinetic,
		FAoeInstigator::HostilesOf(RTSComponent->GetOwningPlayer()), EShieldDamageSource::Mine, Ignored,
		EVehicleModuleSplashPolicy::DamageExternalModules);
}

AActor* AWeevilCrawler::GetDamageCauserController() const
{
	const int32 OwningPlayer = RTSComponent->GetOwningPlayer();
	if (FRTSPlayers::IsHumanPlayer(OwningPlayer))
	{
		return FRTSPlayerStates::GetControllerOfPlayer(this, OwningPlayer);
	}
	return FRTS_Statics::GetEnemyControllerForPlayer(this, OwningPlayer);
}
