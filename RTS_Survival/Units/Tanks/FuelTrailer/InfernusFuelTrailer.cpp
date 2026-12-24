// Copyright (C) Bas Blokzijl - All rights reserved.

#include "InfernusFuelTrailer.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace InfernusFuelTrailerStatics
{
	const FName WheelLeftSocket = TEXT("Wheel_L");
	const FName WheelRightSocket = TEXT("Wheel_R");
	constexpr float WheelHalfTrackCm = 84.f;
	// The drawbar touches the hull at 45 degrees.
	constexpr float MaxYawDegrees = 40.f;
}

AInfernusFuelTrailer::AInfernusFuelTrailer(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace InfernusFuelTrailerStatics;
	PrimaryActorTick.bCanEverTick = true;
	// The trailer is part of its tank: no selection, no orders, no unit count, no target of its own.
	bDoNotUseRTSComponent = true;

	M_TrailerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrailerMesh"));
	SetRootComponent(M_TrailerMesh);
	M_WheelLeftMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WheelLeftMesh"));
	M_WheelLeftMesh->SetupAttachment(M_TrailerMesh, WheelLeftSocket);
	M_WheelRightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WheelRightMesh"));
	M_WheelRightMesh->SetupAttachment(M_TrailerMesh, WheelRightSocket);

	M_TowSwaySettings.MaxYawDegrees = MaxYawDegrees;
	M_TowSwaySettings.WheelHalfTrackCm = WheelHalfTrackCm;
	M_TowSwaySettings.bPlaceTrailEndOnHook = false;
}

void AInfernusFuelTrailer::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetupCollision();
	M_Tank = Cast<ATrackedTankMaster>(GetAttachParentActor());
	if (not M_Tank.IsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("Fuel trailer is not attached to a tracked tank: ") + GetName());
		return;
	}
	BeginPlay_FollowTankOwner();
	M_Tank->RegisterFuelTrailer(*this);
	UWorld* World = GetWorld();
	if (World && not IsActorBeingDestroyed())
	{
		// The tank reads its health from the game state in its own begin play, which can come after this one.
		World->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateWeakLambda(this, [this]() { SetupHealthFromTank(); }));
	}
}

void AInfernusFuelTrailer::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AActor* Tank = M_Tank.Get();
	if (not IsValid(Tank))
	{
		return;
	}
	FTowSwayComponentBody Body(*M_TrailerMesh, *Tank, M_AxleGroundOffsetCm);
	M_TowSway.Tick(M_TowSwaySettings, Body, DeltaSeconds);
	SpinWheels();
}

void AInfernusFuelTrailer::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (ATrackedTankMaster* Tank = M_Tank.Get())
	{
		Tank->OnFuelTrailerLost();
	}
	ApplyTrailerLostToTank();
	SpawnWreck();
	BP_OnTrailerLost();
	// The tank tells the second player; this actor has no address of its own there.
	SetUnitDying();
	OnUnitDies.Broadcast();
	Destroy();
}

uint8 AInfernusFuelTrailer::NetCopy_ReadHealthByte() const
{
	const float MaxHealth = IsValid(HealthComponent) ? HealthComponent->GetMaxHealth() : 0.f;
	if (MaxHealth <= 0.f)
	{
		return MAX_uint8;
	}
	const float Fraction = HealthComponent->GetCurrentHealth() / MaxHealth;
	return static_cast<uint8>(FMath::Clamp(FMath::CeilToInt32(Fraction * MAX_uint8), 1, int32(MAX_uint8)));
}

void AInfernusFuelTrailer::NetCopy_ApplyHealthByte(const uint8 HealthByte)
{
	if (not IsUnitAlive())
	{
		return;
	}
	if (HealthByte > 0)
	{
		if (GetIsValidHealthComponent())
		{
			HealthComponent->NetCopy_ApplyHealth(HealthComponent->GetMaxHealth() * HealthByte / MAX_uint8, false);
		}
		return;
	}
	BP_OnTrailerLost();
	SetUnitDying();
	Destroy();
}

void AInfernusFuelTrailer::BeginPlay_SetupCollision() const
{
	for (UStaticMeshComponent* Mesh : {M_TrailerMesh.Get(), M_WheelLeftMesh.Get(), M_WheelRightMesh.Get()})
	{
		Mesh->SetSimulatePhysics(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AInfernusFuelTrailer::BeginPlay_FollowTankOwner()
{
	URTSComponent* TankRTSComponent = M_Tank->GetRTSComponent();
	if (not IsValid(TankRTSComponent))
	{
		return;
	}
	SetWeaponCollisionForPlayer(TankRTSComponent->GetOwningPlayer());
	TankRTSComponent->OnOwningPlayerChanged.AddUObject(this, &AInfernusFuelTrailer::OnTankOwnerChanged);
}

void AInfernusFuelTrailer::SetupHealthFromTank()
{
	const UHealthComponent* TankHealth = M_Tank.IsValid() ? M_Tank->GetHealthComponent() : nullptr;
	if (not IsValid(TankHealth) || not GetIsValidHealthComponent() || not IsUnitAlive())
	{
		return;
	}
	const float TrailerHealth = TankHealth->GetMaxHealth() * M_HealthFractionOfTank;
	HealthComponent->SetMaxHealth(TrailerHealth);
}

void AInfernusFuelTrailer::OnTankOwnerChanged(uint8 /*OldOwningPlayer*/, const uint8 NewOwningPlayer)
{
	SetWeaponCollisionForPlayer(NewOwningPlayer);
}

void AInfernusFuelTrailer::SetWeaponCollisionForPlayer(const int32 OwningPlayer) const
{
	// Exactly what a trailer needs: hostile weapon traces hit it, nothing else touches it.
	FRTS_CollisionSetup::SetupShieldCollision(M_TrailerMesh, OwningPlayer);
}

void AInfernusFuelTrailer::ApplyTrailerLostToTank() const
{
	ATrackedTankMaster* Tank = M_Tank.Get();
	if (not IsValid(Tank) || Tank->IsActorBeingDestroyed() || not Tank->IsUnitAlive())
	{
		return;
	}
	UBehaviourComp* BehaviourComponent = Tank->FindComponentByClass<UBehaviourComp>();
	if (not M_TrailerLostBehaviour || not IsValid(BehaviourComponent))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this, "M_TrailerLostBehaviour or the tank's behaviour component", "ApplyTrailerLostToTank", this);
		return;
	}
	BehaviourComponent->AddBehaviour(M_TrailerLostBehaviour);
}

void AInfernusFuelTrailer::SpawnWreck() const
{
	UWorld* World = GetWorld();
	if (not M_TrailerWreckClass || not IsValid(World))
	{
		return;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Wreck = World->SpawnActor<AActor>(M_TrailerWreckClass, GetActorTransform(), Parameters);
	FRTSNetRuntimeActorNotes::NoteRemnantSpawned(Wreck);
}

void AInfernusFuelTrailer::SpinWheels()
{
	const float SpinDegrees = M_WheelSpin.Step(GetActorTransform().TransformPosition(M_AxleGroundOffsetCm),
	                                           GetActorForwardVector(), M_WheelRadiusCm);
	if (FMath::IsNearlyZero(SpinDegrees))
	{
		return;
	}
	// The right wheel is turned 180 degrees about Z, so it turns the other way round its own axis.
	M_WheelLeftMesh->AddLocalRotation(FRotator(-SpinDegrees, 0.f, 0.f));
	M_WheelRightMesh->AddLocalRotation(FRotator(SpinDegrees, 0.f, 0.f));
}
