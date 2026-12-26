// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawCitadelOpening.h"

#include "WarsawCitadelWall.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavAreas/NavArea_Null.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSVehicleWreckShakeSubsystem.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WarsawCitadelOpeningConstants
{
	const FVector DefaultWayBlockExtent(500.f, 500.f, 300.f);
	const FRotator BlastMarkDown(-90.f, 0.f, 0.f);
	// The mark is wide and flat: it must not fade at the farthest zoom.
	constexpr float BlastMarkFadeScreenSize = 0.004f;
	constexpr float SoundVolume = 1.f;
	constexpr float SoundPitch = 1.f;
	constexpr float SoundStartTime = 0.f;
	constexpr float DoorsShut = 0.f;
	constexpr float DoorsAside = 1.f;
}

AWarsawCitadelOpening::AWarsawCitadelOpening(const FObjectInitializer& ObjectInitializer)
	: ADestructableEnvActor(ObjectInitializer)
{
	// Only on while a leaf slides or the masonry goes down.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	OpeningRoot = CreateDefaultSubobject<USceneComponent>(TEXT("OpeningRoot"));
	SetRootComponent(OpeningRoot);

	StaticMesh = CreateOpeningMesh(TEXT("StaticMesh"));
	ClosedMesh = CreateOpeningMesh(TEXT("ClosedMesh"));
	LeafLeft = CreateOpeningMesh(TEXT("LeafLeft"));
	LeafRight = CreateOpeningMesh(TEXT("LeafRight"));
	OpenMesh = CreateOpeningMesh(TEXT("OpenMesh"));
	CreateBlastMark();
	CreateWayBlock();
}

UStaticMeshComponent* AWarsawCitadelOpening::CreateOpeningMesh(const FName& MeshName)
{
	UStaticMeshComponent* const Mesh = CreateDefaultSubobject<UStaticMeshComponent>(MeshName);
	Mesh->SetupAttachment(OpeningRoot);
	Mesh->SetCanEverAffectNavigation(false);
	return Mesh;
}

void AWarsawCitadelOpening::CreateBlastMark()
{
	BlastMark = CreateDefaultSubobject<UDecalComponent>(TEXT("BlastMark"));
	BlastMark->SetupAttachment(OpeningRoot);
	BlastMark->SetRelativeRotation(WarsawCitadelOpeningConstants::BlastMarkDown);
	BlastMark->FadeScreenSize = WarsawCitadelOpeningConstants::BlastMarkFadeScreenSize;
	BlastMark->SetVisibility(false);
}

void AWarsawCitadelOpening::CreateWayBlock()
{
	WayBlock = CreateDefaultSubobject<UBoxComponent>(TEXT("WayBlock"));
	WayBlock->SetupAttachment(OpeningRoot);
	WayBlock->SetBoxExtent(WarsawCitadelOpeningConstants::DefaultWayBlockExtent);
	WayBlock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WayBlock->SetGenerateOverlapEvents(false);
	WayBlock->SetHiddenInGame(true);
	WayBlock->bDynamicObstacle = true;
	WayBlock->SetAreaClassOverride(UNavArea_Null::StaticClass());
}

void AWarsawCitadelOpening::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (not bM_IsStateRequested)
	{
		M_State = StartState;
	}
	ApplyLook();
	ApplyNavigation();
}

void AWarsawCitadelOpening::BeginPlay()
{
	Super::BeginPlay();
	if (not bM_IsStateRequested)
	{
		M_State = StartState;
	}
	BeginPlay_SetupCollision();
	AWarsawCitadelWall::KeepHolesAtZeroHealth(*this);
	ApplyLook();
	ApplyNavigation();
	if (M_State == EWarsawCitadelOpeningState::Open)
	{
		// Opened before the game began: a checkpoint, or the start state.
		EndLifeOfOpenedGate();
	}
}

void AWarsawCitadelOpening::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		for (FTimerHandle& BurstTimer : M_BurstTimers)
		{
			World->GetTimerManager().ClearTimer(BurstTimer);
		}
	}
	M_BurstTimers.Reset();
	Super::EndPlay(EndPlayReason);
}

void AWarsawCitadelOpening::BeginPlay_SetupCollision() const
{
	constexpr bool bOverlapTanks = false;
	for (UStaticMeshComponent* const Mesh :
	     {StaticMesh.Get(), ClosedMesh.Get(), LeafLeft.Get(), LeafRight.Get(), OpenMesh.Get()})
	{
		FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision(Mesh, bOverlapTanks);
	}
}

void AWarsawCitadelOpening::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	bM_IsStateRequested = true;
	switch (State)
	{
	case static_cast<int32>(EWarsawCitadelOpeningState::Closed):
		Close();
		break;
	case static_cast<int32>(EWarsawCitadelOpeningState::Open):
		Open(bInstant);
		break;
	default:
		RTSFunctionLibrary::ReportError("Unknown Warsaw state " + FString::FromInt(State) + " for " + GetName());
		break;
	}
}

int32 AWarsawCitadelOpening::GetWarsawState_Implementation() const
{
	return static_cast<int32>(M_State);
}

bool AWarsawCitadelOpening::GetIsPassable() const
{
	if (M_State == EWarsawCitadelOpeningState::Open)
	{
		return not bM_IsCollapsing;
	}
	return bM_AreDoorsWantedOpen && not GetAreDoorsMoving();
}

void AWarsawCitadelOpening::OnUnitDies(const ERTSDeathType DeathType)
{
	const bool bWasAlive = IsUnitAlive();
	Super::OnUnitDies(DeathType);
	if (not bWasAlive || not bDamageOpens)
	{
		return;
	}
	constexpr bool bInstant = false;
	Open(bInstant);
}

void AWarsawCitadelOpening::Open(const bool bInstant)
{
	if (M_State == EWarsawCitadelOpeningState::Open)
	{
		// The mission repeats its calls; a collapse that is running ends by itself.
		return;
	}
	M_State = EWarsawCitadelOpeningState::Open;
	if (HasActorBegunPlay())
	{
		EndLifeOfOpenedGate();
	}
	if (bInstant || not HasActorBegunPlay())
	{
		FinishCollapse();
		return;
	}
	StartCollapse();
}

void AWarsawCitadelOpening::EndLifeOfOpenedGate()
{
	if (not bDamageOpens || not IsUnitAlive())
	{
		return;
	}
	// A gate opened by the mission is as dead as one that was shot, so nobody keeps firing at it.
	TriggerDestroyActor(ERTSDeathType::Kinetic);
}

void AWarsawCitadelOpening::Close()
{
	if (M_State == EWarsawCitadelOpeningState::Closed)
	{
		return;
	}
	if (not IsUnitAlive())
	{
		RTSFunctionLibrary::ReportError("A broken Citadel gate cannot be shut again: " + GetName());
		return;
	}
	M_State = EWarsawCitadelOpeningState::Closed;
	bM_IsCollapsing = false;
	bM_IsWaitingForDust = false;
	ApplyLook();
	ApplyNavigation();
}

void AWarsawCitadelOpening::StartCollapse()
{
	PlayBursts();
	PlayOpeningSound(Sounds.BreakSound, Sounds.BreakAttenuation, Sounds.BreakConcurrency);
	RequestBreakShake();
	bM_IsCollapsing = true;
	M_CollapseTime = 0.f;
	if (SwapDelaySeconds <= 0.f)
	{
		BreakUp();
		return;
	}
	bM_IsWaitingForDust = true;
	SetActorTickEnabled(true);
}

void AWarsawCitadelOpening::BreakUp()
{
	bM_IsWaitingForDust = false;
	M_CollapseTime = 0.f;
	ThrowPieces();
	if (CollapseDepth <= 0.f)
	{
		FinishCollapse();
		return;
	}
	ApplyLook();
	ApplyNavigation();
	SetActorTickEnabled(true);
}

void AWarsawCitadelOpening::ThrowPieces() const
{
	TInlineComponentArray<UWallHoleDamageComponent*> HoleComponents(this);
	for (UWallHoleDamageComponent* const HoleComponent : HoleComponents)
	{
		// Pieces fly from what breaks, not from the walls that stay.
		if (HoleComponent->GetWallMeshComponent() == StaticMesh)
		{
			continue;
		}
		constexpr bool bHideAndDestroyOwner = false;
		HoleComponent->CollapseIntoPieces(bHideAndDestroyOwner);
	}
}

void AWarsawCitadelOpening::RequestBreakShake() const
{
	if (BreakShakeStrength <= 0.f || not IsValid(WayBlock))
	{
		return;
	}
	// The subsystem drops it when the opening is off screen or far away.
	URTSVehicleWreckShakeSubsystem::RequestWreckShake(this, WayBlock->Bounds.GetBox(), EVehicleWreckShakeWeight::Heavy,
	                                                  BreakShakeStrength);
}

void AWarsawCitadelOpening::FinishCollapse()
{
	bM_IsCollapsing = false;
	bM_IsWaitingForDust = false;
	ApplyLook();
	ApplyNavigation();
	OnOpeningOpened.Broadcast();
}

void AWarsawCitadelOpening::SetDoorsOpen(const bool bOpen, const bool bInstant)
{
	if (M_State == EWarsawCitadelOpeningState::Open || not IsValid(LeafLeft->GetStaticMesh())
		|| bM_AreDoorsWantedOpen == bOpen)
	{
		return;
	}
	bM_AreDoorsWantedOpen = bOpen;
	if (bInstant)
	{
		M_DoorShare = bOpen ? WarsawCitadelOpeningConstants::DoorsAside : WarsawCitadelOpeningConstants::DoorsShut;
		ApplyLeafPositions();
		ApplyNavigation();
		return;
	}
	USoundConcurrency* const NoConcurrency = nullptr;
	PlayOpeningSound(Sounds.DoorSound, Sounds.DoorAttenuation, NoConcurrency);
	// Shutting blocks the way at once; opening frees it when the leaves are aside.
	ApplyNavigation();
	SetActorTickEnabled(true);
}

void AWarsawCitadelOpening::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_IsCollapsing)
	{
		TickCollapse(DeltaSeconds);
	}
	else if (GetAreDoorsMoving())
	{
		TickDoors(DeltaSeconds);
	}
	if (not bM_IsCollapsing && not GetAreDoorsMoving())
	{
		SetActorTickEnabled(false);
	}
}

void AWarsawCitadelOpening::TickCollapse(const float DeltaSeconds)
{
	M_CollapseTime += DeltaSeconds;
	if (bM_IsWaitingForDust)
	{
		if (M_CollapseTime >= SwapDelaySeconds)
		{
			BreakUp();
		}
		return;
	}
	const float TimeShare = FMath::Clamp(M_CollapseTime / CollapseSeconds, 0.f, 1.f);
	if (TimeShare >= 1.f)
	{
		FinishCollapse();
		return;
	}
	// Falling masonry gathers speed.
	ApplyCollapseDepth(FMath::Square(TimeShare));
}

void AWarsawCitadelOpening::TickDoors(const float DeltaSeconds)
{
	const float Target = bM_AreDoorsWantedOpen
		                     ? WarsawCitadelOpeningConstants::DoorsAside
		                     : WarsawCitadelOpeningConstants::DoorsShut;
	M_DoorShare = FMath::FInterpConstantTo(M_DoorShare, Target, DeltaSeconds, 1.f / DoorMoveSeconds);
	ApplyLeafPositions();
	if (not GetAreDoorsMoving())
	{
		ApplyNavigation();
	}
}

bool AWarsawCitadelOpening::GetAreDoorsMoving() const
{
	if (M_State == EWarsawCitadelOpeningState::Open)
	{
		return false;
	}
	const float Target = bM_AreDoorsWantedOpen
		                     ? WarsawCitadelOpeningConstants::DoorsAside
		                     : WarsawCitadelOpeningConstants::DoorsShut;
	return not FMath::IsNearlyEqual(M_DoorShare, Target);
}

void AWarsawCitadelOpening::ApplyLook() const
{
	const bool bIsOpen = M_State == EWarsawCitadelOpeningState::Open && not bM_IsWaitingForDust;
	SetMeshInUse(StaticMesh, true);
	SetMeshInUse(ClosedMesh, not bIsOpen);
	SetMeshInUse(LeafLeft, not bIsOpen);
	SetMeshInUse(LeafRight, not bIsOpen);
	SetMeshInUse(OpenMesh, bIsOpen);
	if (IsValid(BlastMark))
	{
		BlastMark->SetVisibility(bIsOpen);
	}
	constexpr float NotSunk = 0.f;
	ApplyCollapseDepth(NotSunk);
	if (bM_IsCollapsing && IsValid(ClosedMesh))
	{
		// Still seen while it goes down, but shells and clicks already pass.
		ClosedMesh->SetVisibility(true);
	}
	ApplyLeafPositions();
}

void AWarsawCitadelOpening::SetMeshInUse(UStaticMeshComponent* const Mesh, const bool bInUse) const
{
	if (not IsValid(Mesh))
	{
		return;
	}
	Mesh->SetVisibility(bInUse);
	Mesh->SetCollisionEnabled(bInUse ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void AWarsawCitadelOpening::ApplyLeafPositions() const
{
	if (not IsValid(LeafLeft) || not IsValid(LeafRight))
	{
		return;
	}
	// The leaf meshes have their pivot on the hinge and are modelled in the shut position.
	LeafLeft->SetRelativeRotation(FRotator(0.f, LeafSwingDegrees * M_DoorShare, 0.f));
	LeafRight->SetRelativeRotation(FRotator(0.f, -LeafSwingDegrees * M_DoorShare, 0.f));
}

void AWarsawCitadelOpening::ApplyCollapseDepth(const float SunkShare) const
{
	if (not IsValid(ClosedMesh))
	{
		return;
	}
	ClosedMesh->SetRelativeLocation(FVector(0.f, 0.f, -CollapseDepth * SunkShare));
}

void AWarsawCitadelOpening::ApplyNavigation() const
{
	if (not IsValid(WayBlock))
	{
		return;
	}
	WayBlock->SetCanEverAffectNavigation(not GetIsPassable());
}

void AWarsawCitadelOpening::PlayBursts()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const TWeakObjectPtr<AWarsawCitadelOpening> WeakThis(this);
	for (const FWarsawCitadelBurst& Burst : Bursts)
	{
		const auto SpawnBurst = [WeakThis, Burst]()
		{
			if (not WeakThis.IsValid() || not IsValid(Burst.Effect))
			{
				return;
			}
			const FTransform& ActorTransform = WeakThis->GetActorTransform();
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(WeakThis.Get(), Burst.Effect,
			                                               ActorTransform.TransformPosition(Burst.Offset),
			                                               FRotator::ZeroRotator, FVector(Burst.Scale));
		};
		if (Burst.DelaySeconds <= 0.f)
		{
			SpawnBurst();
			continue;
		}
		constexpr bool bLoop = false;
		FTimerHandle& BurstTimer = M_BurstTimers.AddDefaulted_GetRef();
		World->GetTimerManager().SetTimer(BurstTimer, FTimerDelegate::CreateLambda(SpawnBurst), Burst.DelaySeconds, bLoop);
	}
}

void AWarsawCitadelOpening::PlayOpeningSound(USoundBase* const Sound, USoundAttenuation* const Attenuation,
                                             USoundConcurrency* const Concurrency) const
{
	if (not IsValid(Sound))
	{
		return;
	}
	UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), FRotator::ZeroRotator,
	                                      WarsawCitadelOpeningConstants::SoundVolume,
	                                      WarsawCitadelOpeningConstants::SoundPitch,
	                                      WarsawCitadelOpeningConstants::SoundStartTime, Attenuation, Concurrency);
}
