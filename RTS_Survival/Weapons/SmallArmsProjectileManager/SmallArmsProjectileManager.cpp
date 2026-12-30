// Copyright (C) Bas Blokzijl - All rights reserved.


#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"

#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Audio/BulletFlyBy/BulletFlyByAudioSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/MuzzleVfx/SmallArmsMuzzleVfxBatcher.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/TraceImpactVfx/TraceImpactVfxBatcher.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/TankShellTrail/TankShellTrailBatcher.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/AircraftStrafeImpactBatcher.h"
#include "RTS_Survival/Weapons/BulletStream/BulletStreamComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace SmallArmsProjectileManagerPrivate
{
	// User parameter of the projectile Niagara system that drives how many particles it spawns.
	const FName NiagaraPoolSizeVarName = TEXT("Pool");
	// The tank projectile pool grows by this many slots when barrages and guns use all of them at once.
	constexpr int32 TankProjectilePoolGrowStep = 16;
	// A hard cap so a runaway (projectiles that never return) cannot spawn actors without end.
	constexpr int32 MaxTankProjectilePoolSize = 512;
	// Idle manager ticks (0.25 s each) before the tracer system is hidden; covers any tracer tail after impact.
	constexpr int32 IdleTicksBeforeHidingTracers = 2;
}


ASmallArmsProjectileManager::ASmallArmsProjectileManager()
{
	PrimaryActorTick.TickInterval = 0.25;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	M_LastActivatedProjectileIndex = -1;
	M_NiagaraComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("NiagaraComponent"));
	M_TraceImpactVfxBatcher = CreateDefaultSubobject<UTraceImpactVfxBatcher>(TEXT("TraceImpactVfxBatcher"));
	M_SmallArmsMuzzleVfxBatcher = CreateDefaultSubobject<USmallArmsMuzzleVfxBatcher>(TEXT("SmallArmsMuzzleVfxBatcher"));
	M_AircraftStrafeImpactBatcher = CreateDefaultSubobject<UAircraftStrafeImpactBatcher>(TEXT("AircraftStrafeImpactBatcher"));
	M_TankShellTrailBatcher = CreateDefaultSubobject<UTankShellTrailBatcher>(TEXT("TankShellTrailBatcher"));
}

void ASmallArmsProjectileManager::FireProjectile(
	const FVector& Position,
	const FVector& EndPosition,
	const int32 Type,
	const float StartTime)
{
	if (not GetIsValidNiagaraComponent())
	{
		return;
	}
	const int32 Index = FindDormantProjectileIndexReleasingExpired();
	if (Index == INDEX_NONE)
	{
		OnPoolSaturated();
		return;
	}
	const double LifeTime = FVector::Dist(Position, EndPosition) /
		DeveloperSettings::GamePlay::Projectile::SmallArmsProjectileSpeed;
	// Index is valid.
	M_LastActivatedProjectileIndex = Index;
	SetProjectileValues(
		Position,
		EndPosition,
		Type,
		StartTime,
		LifeTime,
		Index);
	if (bM_AreTracersHidden)
	{
		SetTracersHidden(false);
		UpdateNiagaraWithData();
	}
	if (UBulletFlyByAudioSubsystem* const FlyByAudio = M_FlyByAudio.Get())
	{
		FlyByAudio->OnTracerFired(Position, EndPosition, StartTime);
	}
}

AProjectile* ASmallArmsProjectileManager::GetDormantTankProjectile()
{
	using namespace SmallArmsProjectileManagerPrivate;
	if (AProjectile* DormantProjectile = M_TankProjectilesPool.GetDormantProjectile())
	{
		return DormantProjectile;
	}
	// Every slot is in flight (barrage shells share the pool with every tank gun): grow it rather than fail the shot.
	const int32 CurrentSize = M_TankProjectilesPool.Projectiles.Num();
	if (CurrentSize >= MaxTankProjectilePoolSize)
	{
		return nullptr;
	}
	UWorld* World = GetWorld();
	URTSCameraShakeSubsystem* CameraShakeSubsystem = IsValid(World) ? World->GetSubsystem<URTSCameraShakeSubsystem>() : nullptr;
	const int32 Added = M_TankProjectilesPool.GrowPool(
		this, World, M_TankProjectileClass, GetActorLocation(),
		FMath::Min(TankProjectilePoolGrowStep, MaxTankProjectilePoolSize - CurrentSize), CameraShakeSubsystem);
	UE_LOG(LogTemp, Display, TEXT("Tank projectile pool grew by %d to %d slots."), Added, CurrentSize + Added);
	return Added > 0 ? M_TankProjectilesPool.GetDormantProjectile() : nullptr;
}


// Called when the game starts or when spawned
void ASmallArmsProjectileManager::BeginPlay()
{
	Super::BeginPlay();
	M_World = GetWorld();
	M_FlyByAudio = IsValid(GetWorld()) ? GetWorld()->GetSubsystem<UBulletFlyByAudioSubsystem>() : nullptr;
}

void ASmallArmsProjectileManager::InitProjectileManager(UNiagaraSystem* ProjectileSystem,
                                                        const TSubclassOf<AProjectile> TankProjectileClass)
{
	if (not EnsureSystemIsValid(ProjectileSystem) || not GetIsValidNiagaraComponent())
	{
		return;
	}
	M_NiagaraComponent->SetAsset(ProjectileSystem);
	// The system spawns one particle per pool slot; a slot without a particle would never be drawn.
	M_NiagaraComponent->SetVariableInt(
		SmallArmsProjectileManagerPrivate::NiagaraPoolSizeVarName,
		FSoA_SmallArmsProjectilesPool::PoolSize);
	M_NiagaraComponent->Activate();
	PrimaryActorTick.SetTickFunctionEnable(true);
	M_NiagaraComponent->SetFloatParameter(FName(*NiagaraProjectileSpeedVarName),
	                                      DeveloperSettings::GamePlay::Projectile::SmallArmsProjectileSpeed);
	M_TankProjectileClass = TankProjectileClass;
	M_TankProjectilesPool.CreateProjectilesForPool(
		this, GetWorld(), TankProjectileClass, GetActorLocation());

	URTSCameraShakeSubsystem* CameraShakeSubsystem = GetWorld()->GetSubsystem<URTSCameraShakeSubsystem>();
	if (not CameraShakeSubsystem)
	{
		RTSFunctionLibrary::ReportError("Failed to set camera shake subsystem on tank projectile pool.");
		return;
	}

	M_TankProjectilesPool.SetCameraShakeSubsystemForProjectiles(CameraShakeSubsystem);
}


void ASmallArmsProjectileManager::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (M_NetFlights)
	{
		NetCopy_AdvanceFlights();
	}
	UpdateProjectiles();
	Debug_AmountProjectilesActive();
}

bool ASmallArmsProjectileManager::EnsureSystemIsValid(TObjectPtr<UNiagaraSystem> System) const
{
	if (not IsValid(System))
	{
		RTSFunctionLibrary::ReportError("Attempted to init projectile manager with invalid system.");
		return false;
	}
	return true;
}

bool ASmallArmsProjectileManager::EnsureWorldIsValid()
{
	if (not M_World.IsValid())
	{
		RTSFunctionLibrary::ReportError("World is invalid on projectile manager: " + GetName() +
			"\n Attempting repair...");
		M_World = GetWorld();
		return M_World.IsValid();
	}
	return true;
}


bool ASmallArmsProjectileManager::GetIsValidNiagaraComponent()
{
	if (IsValid(M_NiagaraComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("NiagaraComponent is invalid on projectile manager: " + GetName() +
		"\n Attempting repair...");
	M_NiagaraComponent = NewObject<UNiagaraComponent>(this);
	return IsValid(M_NiagaraComponent);
}

void ASmallArmsProjectileManager::OnPoolSaturated()
{
	if (bM_HasReportedPoolSaturation)
	{
		return;
	}
	// Reported once: in a large fight this would otherwise repeat for every shot fired.
	bM_HasReportedPoolSaturation = true;
	RTSFunctionLibrary::ReportError("Projectile pool is saturated! No projectiles left."
		"\n Further saturation is not reported; consider raising SmallArmsProjectilePoolSize.");
}

int32 ASmallArmsProjectileManager::FindDormantProjectileIndexReleasingExpired()
{
	bool bIsPoolSaturated = false;
	const int32 DormantIndex = FindDormantProjectileIndex(bIsPoolSaturated);
	if (not bIsPoolSaturated)
	{
		return DormantIndex;
	}
	// The tick only releases expired projectiles every so often; between ticks they still occupy their slots.
	if (not EnsureWorldIsValid() || ReleaseExpiredProjectiles(M_World->GetTimeSeconds()) <= 0)
	{
		return INDEX_NONE;
	}
	const int32 ReleasedIndex = FindDormantProjectileIndex(bIsPoolSaturated);
	return bIsPoolSaturated ? INDEX_NONE : ReleasedIndex;
}

int32 ASmallArmsProjectileManager::ReleaseExpiredProjectiles(const double CurrentTime)
{
	int32 ReleasedCount = 0;
	for (int32 i = 0; i < FSoA_SmallArmsProjectilesPool::PoolSize; ++i)
	{
		if (not M_SmallArmsProjectilePool.bIsActive[i])
		{
			continue;
		}
		const FVector& TypeStartTimeLifeTime = M_SmallArmsProjectilePool.ProjectileTypesStartTimeLifeTime[i];
		if (CurrentTime - TypeStartTimeLifeTime.Y <= TypeStartTimeLifeTime.Z)
		{
			continue;
		}
		Debug_ProjectilePooling("Projectile at index: " + FString::FromInt(i) + " has expired.");
		M_SmallArmsProjectilePool.bIsActive[i] = false;
		++ReleasedCount;
	}
	return ReleasedCount;
}

int32 ASmallArmsProjectileManager::FindDormantProjectileIndex(bool& bOutIsPoolSaturated) const
{
	// Start looking from the last activated projectile.
	const int32 StartIndex = (M_LastActivatedProjectileIndex + 1) % FSoA_SmallArmsProjectilesPool::PoolSize;
	constexpr int32 MaxSteps = FSoA_SmallArmsProjectilesPool::PoolSize;
	for (int32 i = 0; i < MaxSteps; ++i)
	{
		const int32 Index = (StartIndex + i) % FSoA_SmallArmsProjectilesPool::PoolSize;
		if (not M_SmallArmsProjectilePool.bIsActive[Index])
		{
			bOutIsPoolSaturated = false;
			return Index;
		}
	}
	bOutIsPoolSaturated = true;
	return -1;
}

void ASmallArmsProjectileManager::SetProjectileValues(const FVector& Position, const FVector& EndPosition,
                                                      const int32 Type, const float StartTime, const double LifeTime,
                                                      const int32 ProjectileIndex)
{
	M_SmallArmsProjectilePool.bIsActive[ProjectileIndex] = true;
	M_SmallArmsProjectilePool.Positions[ProjectileIndex] = Position;
	M_SmallArmsProjectilePool.EndPositions[ProjectileIndex] = EndPosition;
	const FVector TypeAndTime = FVector(Type, StartTime, LifeTime);
	M_SmallArmsProjectilePool.ProjectileTypesStartTimeLifeTime[ProjectileIndex] = TypeAndTime;
}

void ASmallArmsProjectileManager::UpdateProjectiles()
{
	if (not EnsureWorldIsValid())
	{
		return;
	}
	ReleaseExpiredProjectiles(M_World->GetTimeSeconds());
	UpdateNiagaraWithData();
	UpdateTracerVisibility();
}

void ASmallArmsProjectileManager::UpdateTracerVisibility()
{
	if (GetHasActiveProjectile())
	{
		M_TicksWithoutActiveProjectiles = 0;
		return;
	}
	if (bM_AreTracersHidden)
	{
		return;
	}
	++M_TicksWithoutActiveProjectiles;
	if (M_TicksWithoutActiveProjectiles < SmallArmsProjectileManagerPrivate::IdleTicksBeforeHidingTracers)
	{
		return;
	}
	SetTracersHidden(true);
}

bool ASmallArmsProjectileManager::GetHasActiveProjectile() const
{
	for (int32 i = 0; i < FSoA_SmallArmsProjectilesPool::PoolSize; ++i)
	{
		if (M_SmallArmsProjectilePool.bIsActive[i])
		{
			return true;
		}
	}
	return false;
}

void ASmallArmsProjectileManager::SetTracersHidden(const bool bShouldHideTracers)
{
	if (not GetIsValidNiagaraComponent())
	{
		return;
	}
	bM_AreTracersHidden = bShouldHideTracers;
	M_TicksWithoutActiveProjectiles = 0;
	M_NiagaraComponent->SetVisibility(not bShouldHideTracers);
}

void ASmallArmsProjectileManager::UpdateNiagaraWithData()
{
	if (not GetIsValidNiagaraComponent())
	{
		return;
	}
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(
		M_NiagaraComponent, FName(*NiagaraPositionArrayName), M_SmallArmsProjectilePool.Positions);
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(
		M_NiagaraComponent, FName(*NiagaraEndPositionArrayName), M_SmallArmsProjectilePool.EndPositions);
	UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(
		M_NiagaraComponent, FName(*NiagaraTypeArrayName), M_SmallArmsProjectilePool.ProjectileTypesStartTimeLifeTime);
}

void ASmallArmsProjectileManager::Debug_ProjectilePooling(const FString& Message) const
{
	if constexpr (DeveloperSettings::Debugging::GProjectilePooling_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message, FColor::Purple);
	}
}

bool ASmallArmsProjectileManager::GetHasStreamImpactFlash(const EWeaponName WeaponName)
{
	return WeaponName == EWeaponName::STG44_7_92MM;
}

void ASmallArmsProjectileManager::DrawStreamImpactFlash(const FVector& LaunchLocation, const FVector& HitLocation)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (not IsValid(M_StreamImpactFlash))
	{
		// Not attached: the glows are placed in world space, away from the manager.
		M_StreamImpactFlash = NewObject<UBulletStreamComponent>(this);
		M_StreamImpactFlash->Configure(FWeaponVFX(), 0.f, EBulletStreamStyle::ImpactFlash);
		M_StreamImpactFlash->RegisterComponent();
	}
	M_StreamImpactFlash->Emit(LaunchLocation, HitLocation, true);
}

void ASmallArmsProjectileManager::Debug_AmountProjectilesActive() const
{
	if constexpr (DeveloperSettings::Debugging::GProjectilePooling_Compile_DebugSymbols)
	{
		int32 ActiveProjectiles = 0;
		for (int32 i = 0; i < FSoA_SmallArmsProjectilesPool::PoolSize; ++i)
		{
			if (M_SmallArmsProjectilePool.bIsActive[i])
			{
				++ActiveProjectiles;
			}
		}
		RTSFunctionLibrary::PrintString("Amount of active projectiles: " + FString::FromInt(ActiveProjectiles),
		                                FColor::Red);
	}
}

void ASmallArmsProjectileManager::OnTankProjectileDormant(const int32 Index)
{
	if (not M_TankProjectilesPool.bIsActive.IsValidIndex(Index))
	{
		RTSFunctionLibrary::ReportError("Tank projectile index is invalid: " + FString::FromInt(Index) +
			"\n At function: OnTankProjectileDormant");
		return;
	}
	M_TankProjectilesPool.bIsActive[Index] = false;
}

