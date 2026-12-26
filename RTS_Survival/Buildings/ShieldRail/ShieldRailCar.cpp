// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailCar.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

namespace ShieldRailCarPrivate
{
	// From the middle of the car to its bogies.
	constexpr double HalfWheelBase = 270.0;
	constexpr double Acceleration = 250.0;
	constexpr double DegreesPerSecond = 90.0;
	constexpr double BoomDegreesPerSecond = 25.0;
	constexpr double SinkSeconds = 6.0;
	constexpr double SinkSpeed = 60.0;

	UStaticMeshComponent* SetUpMesh(UStaticMeshComponent* Mesh)
	{
		// The turret takes the hits, and nothing has to walk round a car: it drives over ground that stays open.
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		// Maps paint roads and floors with decals; those would show on top.
		Mesh->SetReceivesDecals(false);
		return Mesh;
	}
}

AShieldRailCar::AShieldRailCar()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	M_Chassis = ShieldRailCarPrivate::SetUpMesh(CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chassis")));
	M_Chassis->SetupAttachment(GetRootComponent());
	M_Boom = ShieldRailCarPrivate::SetUpMesh(CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Boom")));
	M_Boom->SetupAttachment(M_Chassis);
	M_Load = ShieldRailCarPrivate::SetUpMesh(CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Load")));
	M_Load->SetupAttachment(M_Chassis);
	M_Load->SetVisibility(false);
}

AShieldRailCar* AShieldRailCar::SpawnCar(
	UWorld& World, const int32 Player, const EShieldRailCarKind Kind, const FShieldRailCarDesign& Design,
	const FTransform& Location)
{
	if (FRTSNetRole::GetIsConnectedClient(&World))
	{
		return nullptr;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailCar* Car = World.SpawnActor<AShieldRailCar>(StaticClass(), Location, Parameters);
	if (not IsValid(Car))
	{
		return nullptr;
	}
	Car->M_Kind = Kind;
	Car->M_TopSpeed = Design.Speed;
	Car->M_Chassis->SetStaticMesh(Design.Chassis.LoadSynchronous());
	Car->M_Boom->SetStaticMesh(Design.Boom.LoadSynchronous());
	if (Kind != EShieldRailCarKind::Ammo && not Car->SpawnTurret(Player, Design))
	{
		Car->Destroy();
		return nullptr;
	}
	return Car;
}

bool AShieldRailCar::SpawnTurret(const int32 Player, const FShieldRailCarDesign& Design)
{
	UClass* TurretClass = Design.Turret.LoadSynchronous();
	if (not IsValid(TurretClass))
	{
		RTSFunctionLibrary::ReportError(TEXT("Rail car: no turret class ") + Design.Turret.ToString());
		return false;
	}
	FTransform Seat = FTransform(Design.TurretOffset) * GetActorTransform();
	Seat.SetScale3D(FVector(Design.TurretScale));
	AStandaloneTurret* Turret = Cast<AStandaloneTurret>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), TurretClass, Seat, static_cast<uint8>(Player), ESpawnActorCollisionHandlingMethod::AlwaysSpawn));
	if (not IsValid(Turret))
	{
		return false;
	}
	Turret->AttachToComponent(M_Chassis, FAttachmentTransformRules::KeepWorldTransform);
	Turret->SetAutoEngageTargets(false);
	M_Turret = Turret;
	return true;
}

void AShieldRailCar::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AStandaloneTurret* Turret = M_Turret.Get();
	if (EndPlayReason == EEndPlayReason::Destroyed && IsValid(Turret) && Turret->IsUnitAlive())
	{
		Turret->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

void AShieldRailCar::SetLoadMesh(UStaticMesh* Mesh)
{
	M_Load->SetStaticMesh(Mesh);
}

void AShieldRailCar::SetIsLoaded(const bool bIsLoaded)
{
	bM_IsLoaded = bIsLoaded;
	M_Load->SetVisibility(bIsLoaded);
}

void AShieldRailCar::SetIsLoadTurned(const bool bIsTurned)
{
	M_Load->SetRelativeRotation(FRotator(0.0, bIsTurned ? 180.0 : 0.0, 0.0));
}

bool AShieldRailCar::GetIsAlive() const
{
	if (M_Kind == EShieldRailCarKind::Ammo)
	{
		return not bM_IsRetired;
	}
	AStandaloneTurret* Turret = M_Turret.Get();
	return IsValid(Turret) && Turret->IsUnitAlive();
}

void AShieldRailCar::DriveRoute(const FShieldRailWay& Route)
{
	M_Route = Route;
	M_RouteDistance = 0.0;
	bM_IsDriving = Route.Points.Num() > 1;
}

void AShieldRailCar::SetIsStowed(const bool bIsStowed)
{
	bM_IsStowed = bIsStowed;
	AStandaloneTurret* Turret = M_Turret.Get();
	if (not IsValid(Turret))
	{
		return;
	}
	if (bIsStowed)
	{
		Turret->DisableTurret();
		return;
	}
	Turret->SetAutoEngageTargets(false);
}

void AShieldRailCar::PointBoomAt(const FVector& Location)
{
	M_BoomTarget = Location;
}

uint8 AShieldRailCar::NetCopy_ReadBoom() const
{
	return static_cast<uint8>(FMath::RoundToInt32(FRotator::ClampAxis(M_Boom->GetRelativeRotation().Yaw) / 360.0 * 256.0));
}

void AShieldRailCar::NetCopy_ShowBoom(const uint8 Yaw)
{
	M_Boom->SetRelativeRotation(FRotator(0.0, Yaw / 256.0 * 360.0, 0.0));
}

void AShieldRailCar::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not GetIsAlive())
	{
		Sink(DeltaSeconds);
		return;
	}
	Drive(DeltaSeconds);
	TurnBoom(DeltaSeconds);
}

void AShieldRailCar::Drive(const double Seconds)
{
	using namespace ShieldRailCarPrivate;
	if (not bM_IsDriving)
	{
		M_Speed = 0.0;
		return;
	}
	const double Left = M_Route.GetNextStop(M_RouteDistance) - M_RouteDistance;
	const double BrakingSpeed = FMath::Sqrt(2.0 * Acceleration * FMath::Max(Left, 0.0)) + 20.0;
	const double WantedSpeed = bM_IsHeld ? 0.0 : FMath::Min(M_TopSpeed, BrakingSpeed);
	M_Speed = FMath::FInterpConstantTo(M_Speed, WantedSpeed, Seconds, Acceleration * (WantedSpeed < M_Speed ? 2.0 : 1.0));
	if (M_Speed <= 0.0)
	{
		return;
	}
	M_RouteDistance = FMath::Min(M_RouteDistance + M_Speed * Seconds, M_Route.GetLength());
	PlaceOnRoute(Seconds);
	bM_IsDriving = M_RouteDistance < M_Route.GetLength() - 1.0;
}

void AShieldRailCar::PlaceOnRoute(const double Seconds)
{
	using namespace ShieldRailCarPrivate;
	const TPair<FVector, FVector> Wheels = M_Route.GetWheels(M_RouteDistance, HalfWheelBase);
	FVector Direction = (Wheels.Key - Wheels.Value).GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		return;
	}
	// A car that drives back does not turn round.
	Direction *= FVector::DotProduct(Direction, GetActorForwardVector()) < 0.0 ? -1.0 : 1.0;
	const FRotator Rotation = FMath::RInterpConstantTo(
		GetActorRotation(), Direction.Rotation(), Seconds, DegreesPerSecond);
	SetActorLocationAndRotation(M_Route.GetLocation(M_RouteDistance), Rotation);
}

void AShieldRailCar::TurnBoom(const double Seconds)
{
	if (bM_IsStowed || not M_BoomTarget.IsSet() || M_Boom->GetStaticMesh() == nullptr)
	{
		return;
	}
	const FVector Local = GetActorTransform().InverseTransformPosition(M_BoomTarget.GetValue());
	const FRotator Wanted(0.0, FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)), 0.0);
	M_Boom->SetRelativeRotation(FMath::RInterpConstantTo(
		M_Boom->GetRelativeRotation(), Wanted, Seconds, ShieldRailCarPrivate::BoomDegreesPerSecond));
}

void AShieldRailCar::Sink(const double Seconds)
{
	using namespace ShieldRailCarPrivate;
	M_SinkSeconds = FMath::Max(M_SinkSeconds, 0.0) + Seconds;
	// The turret plays its own end; the chassis lies there for a moment and then goes down with it.
	if (M_SinkSeconds > SinkSeconds * 0.5)
	{
		AddActorWorldOffset(FVector(0.0, 0.0, -SinkSpeed * Seconds));
	}
	if (M_SinkSeconds > SinkSeconds)
	{
		Destroy();
	}
}
