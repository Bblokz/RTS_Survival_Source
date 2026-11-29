// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAmmoBearerRoute.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Enemy/ArtilleryBattery/EnemyArtilleryBattery.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace EnemyAmmoBearerRoutePrivate
{
	constexpr float GroundTraceUp = 400.f;
	constexpr float GroundTraceDown = 1500.f;
	constexpr float ArriveDistance = 8.f;
	// How often the battery and the gun pit are checked for having been destroyed.
	constexpr float WatchIntervalSeconds = 1.f;
	constexpr int32 MaxBearers = 2;

	void SetupDecorPrimitive(UPrimitiveComponent* Component)
	{
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(false);
		Component->SetGenerateOverlapEvents(false);
	}
}

AEnemyAmmoBearerRoute::AEnemyAmmoBearerRoute()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;
	Constructor_CreateBearers();
	FowComponent = CreateDefaultSubobject<UFowComp>(TEXT("FowComponent"));
}

void AEnemyAmmoBearerRoute::Constructor_CreateBearers()
{
	using namespace EnemyAmmoBearerRoutePrivate;
	BearerMeshA = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BearerMeshA"));
	BearerMeshA->SetupAttachment(SceneRoot);
	BearerMeshB = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BearerMeshB"));
	BearerMeshB->SetupAttachment(SceneRoot);
	for (USkeletalMeshComponent* Bearer : {BearerMeshA.Get(), BearerMeshB.Get()})
	{
		SetupDecorPrimitive(Bearer);
		Bearer->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		// Scripted scenery: the pose only matters where someone looks.
		Bearer->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	}

	CarriedShellA = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CarriedShellA"));
	CarriedShellA->SetupAttachment(BearerMeshA);
	CarriedShellB = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CarriedShellB"));
	CarriedShellB->SetupAttachment(BearerMeshB);
	for (UStaticMeshComponent* Shell : {CarriedShellA.Get(), CarriedShellB.Get()})
	{
		SetupDecorPrimitive(Shell);
		Shell->SetVisibility(false);
	}
}

void AEnemyAmmoBearerRoute::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (not GetHasValidRoute())
	{
		return;
	}
	// The bearers stand at the stash in the editor too, so the layout reads before play.
	float LaneSign = BearerCount > 1 ? 1.f : 0.f;
	for (USkeletalMeshComponent* Mesh : {BearerMeshA.Get(), BearerMeshB.Get()})
	{
		if (not IsValid(Mesh))
		{
			continue;
		}
		const TArray<FVector> Path = BuildBearerPath(LaneSign);
		const FVector Facing = Path[1] - Path[0];
		Mesh->SetWorldLocationAndRotation(
			FVector(Path[0].X, Path[0].Y, GetGroundZ(Path[0])),
			FRotator(0.f, Facing.Rotation().Yaw + Visuals.MeshYawOffset, 0.f));
		LaneSign = -LaneSign;
	}
	if (IsValid(BearerMeshB))
	{
		BearerMeshB->SetVisibility(BearerCount > 1, /*bPropagateToChildren*/ false);
	}
}

void AEnemyAmmoBearerRoute::BeginPlay()
{
	Super::BeginPlay();
	if (not GetHasValidRoute())
	{
		RTSFunctionLibrary::ReportError("Ammo bearer route " + GetName() + " needs two or more RoutePoints.");
		return;
	}
	if (bOnlyWhileSupplied && not IsValid(Battery))
	{
		RTSFunctionLibrary::ReportError("Ammo bearer route " + GetName() +
			" carries only while its Battery is supplied, but has no Battery set: the bearers never carry.");
	}
	bM_WatchesPit = DeliverToPit != nullptr;
	BeginPlay_InitBearers();
	BeginPlay_StartFow();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_WatchTimerHandle, this, &AEnemyAmmoBearerRoute::WatchBatteryAndPit,
		                                  EnemyAmmoBearerRoutePrivate::WatchIntervalSeconds, true);
	}
	SetActorTickEnabled(not M_Bearers.IsEmpty());
}

void AEnemyAmmoBearerRoute::BeginPlay_InitBearers()
{
	M_Bearers.Reset();
	const TArray<TPair<USkeletalMeshComponent*, UStaticMeshComponent*>> Setups = {
		TPair<USkeletalMeshComponent*, UStaticMeshComponent*>(BearerMeshA.Get(), CarriedShellA.Get()),
		TPair<USkeletalMeshComponent*, UStaticMeshComponent*>(BearerMeshB.Get(), CarriedShellB.Get())
	};
	const int32 Count = FMath::Clamp(BearerCount, 1, EnemyAmmoBearerRoutePrivate::MaxBearers);
	const float NowSeconds = GetNowSeconds();
	float LaneSign = Count > 1 ? 1.f : 0.f;
	for (int32 Index = 0; Index < Setups.Num(); ++Index)
	{
		USkeletalMeshComponent* Mesh = Setups[Index].Key;
		if (not IsValid(Mesh) || not IsValid(Mesh->GetSkeletalMeshAsset()) || Index >= Count)
		{
			if (IsValid(Mesh))
			{
				Mesh->SetVisibility(false, /*bPropagateToChildren*/ true);
			}
			continue;
		}
		FBearer& Bearer = M_Bearers.AddDefaulted_GetRef();
		Bearer.Mesh = Mesh;
		Bearer.Shell = Setups[Index].Value;
		Bearer.Path = BuildBearerPath(LaneSign);
		Bearer.NextTripSeconds = NowSeconds + Index * SecondBearerDelaySeconds;
		LaneSign = -LaneSign;
		// Moved by hand in world space every frame.
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		if (UStaticMeshComponent* Shell = Bearer.Shell.Get())
		{
			Shell->AttachToComponent(Mesh, FAttachmentTransformRules::KeepRelativeTransform, Visuals.CarrySocketName);
			Shell->SetStaticMesh(Visuals.ShellMesh);
			Shell->SetRelativeTransform(Visuals.CarryTransform);
			Shell->SetVisibility(false);
		}
		PlaceBearerAtStash(Bearer);
		SetBearerState(Bearer, EEnemyAmmoBearerState::AtStash, NowSeconds);
	}
}

void AEnemyAmmoBearerRoute::BeginPlay_StartFow()
{
	if (not IsValid(FowComponent))
	{
		return;
	}
	FowComponent->StartFow(EFowBehaviour::Fow_Passive);
}

void AEnemyAmmoBearerRoute::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_WatchTimerHandle);
	}
	M_Bearers.Reset();
	Super::EndPlay(EndPlayReason);
}

// ------------------------------------------------------------------------------------------------------------------
// Battery and pit
// ------------------------------------------------------------------------------------------------------------------

void AEnemyAmmoBearerRoute::WatchBatteryAndPit()
{
	if (bM_HasLeft || not GetIsBatteryOrPitLost())
	{
		return;
	}
	LeaveRoute();
}

bool AEnemyAmmoBearerRoute::GetShouldCarryShells() const
{
	if (not bOnlyWhileSupplied)
	{
		return true;
	}
	return IsValid(Battery) && Battery->GetIsSupplied();
}

bool AEnemyAmmoBearerRoute::GetIsBatteryOrPitLost() const
{
	if (IsValid(Battery) && Battery->GetIsBatteryDestroyed())
	{
		return true;
	}
	// The garbage collector nulls a destroyed pit, so "had a pit at BeginPlay" is remembered separately.
	if (not bM_WatchesPit)
	{
		return false;
	}
	return not RTSFunctionLibrary::RTSIsValid(DeliverToPit.Get());
}

void AEnemyAmmoBearerRoute::LeaveRoute()
{
	bM_HasLeft = true;
	for (const FBearer& Bearer : M_Bearers)
	{
		if (USkeletalMeshComponent* Mesh = Bearer.Mesh.Get())
		{
			Mesh->SetVisibility(false, /*bPropagateToChildren*/ true);
		}
	}
	SetActorTickEnabled(false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_WatchTimerHandle);
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Bearers
// ------------------------------------------------------------------------------------------------------------------

void AEnemyAmmoBearerRoute::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_HasLeft)
	{
		return;
	}
	const float NowSeconds = GetNowSeconds();
	for (FBearer& Bearer : M_Bearers)
	{
		TickBearer(Bearer, NowSeconds, DeltaSeconds);
	}
}

void AEnemyAmmoBearerRoute::TickBearer(FBearer& Bearer, const float NowSeconds, const float DeltaSeconds)
{
	switch (Bearer.State)
	{
	case EEnemyAmmoBearerState::AtStash:
		StartNextTripIfDue(Bearer, NowSeconds);
		break;
	case EEnemyAmmoBearerState::PickingUp:
		TickBearerHandling(Bearer, NowSeconds, /*bPickingUp*/ true);
		break;
	case EEnemyAmmoBearerState::Carrying:
		if (MoveBearerAlongPath(Bearer, Visuals.CarrySpeed, /*Step*/ 1, DeltaSeconds))
		{
			SetBearerState(Bearer, EEnemyAmmoBearerState::PuttingDown, NowSeconds);
		}
		break;
	case EEnemyAmmoBearerState::PuttingDown:
		TickBearerHandling(Bearer, NowSeconds, /*bPickingUp*/ false);
		break;
	case EEnemyAmmoBearerState::Returning:
		if (MoveBearerAlongPath(Bearer, Visuals.WalkSpeed, /*Step*/ -1, DeltaSeconds))
		{
			PlaceBearerAtStash(Bearer);
			Bearer.NextTripSeconds = NowSeconds + Visuals.RestSecondsAtStash;
			SetBearerState(Bearer, EEnemyAmmoBearerState::AtStash, NowSeconds);
		}
		break;
	}
}

void AEnemyAmmoBearerRoute::StartNextTripIfDue(FBearer& Bearer, const float NowSeconds)
{
	if (NowSeconds < Bearer.NextTripSeconds || not GetShouldCarryShells())
	{
		return;
	}
	SetBearerState(Bearer, EEnemyAmmoBearerState::PickingUp, NowSeconds);
}

void AEnemyAmmoBearerRoute::TickBearerHandling(FBearer& Bearer, const float NowSeconds, const bool bPickingUp)
{
	const float HandOverSeconds = Bearer.StateStartSeconds + Visuals.HandleShellSeconds * Visuals.HandOverFraction;
	if (not Bearer.bHandedOver && NowSeconds >= HandOverSeconds)
	{
		Bearer.bHandedOver = true;
		SetShellInArms(Bearer, bPickingUp);
	}
	if (NowSeconds < Bearer.StateStartSeconds + Visuals.HandleShellSeconds)
	{
		return;
	}
	SetShellInArms(Bearer, bPickingUp);
	if (bPickingUp)
	{
		Bearer.TargetIndex = 1;
		SetBearerState(Bearer, EEnemyAmmoBearerState::Carrying, NowSeconds);
		return;
	}
	Bearer.TargetIndex = Bearer.Path.Num() - 2;
	SetBearerState(Bearer, EEnemyAmmoBearerState::Returning, NowSeconds);
}

void AEnemyAmmoBearerRoute::SetBearerState(FBearer& Bearer, const EEnemyAmmoBearerState NewState,
                                           const float NowSeconds)
{
	Bearer.State = NewState;
	Bearer.StateStartSeconds = NowSeconds;
	Bearer.bHandedOver = false;
	UAnimSequenceBase* Walk = Visuals.WalkAnim;
	UAnimSequenceBase* Idle = Visuals.IdleAnim;
	switch (NewState)
	{
	case EEnemyAmmoBearerState::AtStash:
		PlayBearerAnim(Bearer, Idle, /*bLooping*/ true);
		break;
	case EEnemyAmmoBearerState::PickingUp:
		PlayBearerAnim(Bearer, Visuals.PickUpAnim ? Visuals.PickUpAnim.Get() : Idle, Visuals.PickUpAnim == nullptr);
		break;
	case EEnemyAmmoBearerState::Carrying:
		PlayBearerAnim(Bearer, Visuals.CarryAnim ? Visuals.CarryAnim.Get() : Walk, /*bLooping*/ true);
		break;
	case EEnemyAmmoBearerState::PuttingDown:
		PlayBearerAnim(Bearer, Visuals.PutDownAnim ? Visuals.PutDownAnim.Get() : Idle, Visuals.PutDownAnim == nullptr);
		break;
	case EEnemyAmmoBearerState::Returning:
		PlayBearerAnim(Bearer, Walk, /*bLooping*/ true);
		break;
	}
}

void AEnemyAmmoBearerRoute::PlayBearerAnim(FBearer& Bearer, UAnimSequenceBase* Anim, const bool bLooping) const
{
	USkeletalMeshComponent* Mesh = Bearer.Mesh.Get();
	if (not IsValid(Mesh) || not IsValid(Anim))
	{
		return;
	}
	// A loop already playing keeps its phase; a one-shot always restarts.
	if (bLooping && Bearer.PlayingAnim.Get() == Anim)
	{
		return;
	}
	Bearer.PlayingAnim = bLooping ? Anim : nullptr;
	Mesh->PlayAnimation(Anim, bLooping);
	// One-shots (pick up, put down) are fitted to the handling time.
	const float PlayLength = Anim->GetPlayLength();
	const bool bFitToHandleTime = not bLooping && PlayLength > KINDA_SMALL_NUMBER;
	Mesh->SetPlayRate(bFitToHandleTime ? PlayLength / Visuals.HandleShellSeconds : 1.f);
}

bool AEnemyAmmoBearerRoute::MoveBearerAlongPath(FBearer& Bearer, const float Speed, const int32 Step,
                                                const float DeltaSeconds) const
{
	USkeletalMeshComponent* Mesh = Bearer.Mesh.Get();
	if (not IsValid(Mesh) || not Bearer.Path.IsValidIndex(Bearer.TargetIndex))
	{
		return true;
	}
	const FVector Target = Bearer.Path[Bearer.TargetIndex];
	const FVector Location = Mesh->GetComponentLocation();
	FVector ToTarget = Target - Location;
	ToTarget.Z = 0.f;
	const float Distance = ToTarget.Size();
	const float StepLength = Speed * DeltaSeconds;
	const bool bArrived = Distance <= FMath::Max(StepLength, EnemyAmmoBearerRoutePrivate::ArriveDistance);
	FVector NewLocation = bArrived ? Target : Location + ToTarget / Distance * StepLength;
	NewLocation.Z = GetGroundZ(NewLocation);
	if (Distance > KINDA_SMALL_NUMBER)
	{
		Mesh->SetWorldLocationAndRotation(
			NewLocation, FRotator(0.f, ToTarget.Rotation().Yaw + Visuals.MeshYawOffset, 0.f));
	}
	if (not bArrived)
	{
		return false;
	}
	const int32 NextIndex = Bearer.TargetIndex + Step;
	if (not Bearer.Path.IsValidIndex(NextIndex))
	{
		return true;
	}
	Bearer.TargetIndex = NextIndex;
	return false;
}

void AEnemyAmmoBearerRoute::PlaceBearerAtStash(FBearer& Bearer) const
{
	USkeletalMeshComponent* Mesh = Bearer.Mesh.Get();
	if (not IsValid(Mesh) || Bearer.Path.Num() < 2)
	{
		return;
	}
	const FVector Stash = Bearer.Path[0];
	const FVector Facing = Bearer.Path[1] - Stash;
	Mesh->SetWorldLocationAndRotation(FVector(Stash.X, Stash.Y, GetGroundZ(Stash)),
	                                  FRotator(0.f, Facing.Rotation().Yaw + Visuals.MeshYawOffset, 0.f));
}

void AEnemyAmmoBearerRoute::SetShellInArms(const FBearer& Bearer, const bool bInArms) const
{
	if (UStaticMeshComponent* Shell = Bearer.Shell.Get())
	{
		Shell->SetVisibility(bInArms);
	}
}

// ------------------------------------------------------------------------------------------------------------------
// Helpers
// ------------------------------------------------------------------------------------------------------------------

TArray<FVector> AEnemyAmmoBearerRoute::BuildBearerPath(const float LaneSign) const
{
	TArray<FVector> Path;
	const FTransform& ActorTransform = GetActorTransform();
	const int32 PointCount = RoutePoints.Num();
	for (int32 Index = 0; Index < PointCount; ++Index)
	{
		const FVector Point = ActorTransform.TransformPosition(RoutePoints[Index]);
		const FVector Previous = ActorTransform.TransformPosition(RoutePoints[FMath::Max(Index - 1, 0)]);
		const FVector Next = ActorTransform.TransformPosition(RoutePoints[FMath::Min(Index + 1, PointCount - 1)]);
		// Side of the route at this point: perpendicular to the averaged direction of its two segments.
		const FVector Along = FVector(Next.X - Previous.X, Next.Y - Previous.Y, 0.f).GetSafeNormal();
		const FVector Side(-Along.Y, Along.X, 0.f);
		Path.Add(Point + Side * LaneSign * Visuals.LaneOffset);
	}
	return Path;
}

float AEnemyAmmoBearerRoute::GetGroundZ(const FVector& Location) const
{
	using namespace EnemyAmmoBearerRoutePrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return Location.Z;
	}
	// World static only: the landscape and the pits, not units walking past.
	FCollisionObjectQueryParams ObjectParams(ECC_WorldStatic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EnemyAmmoBearerGround), /*bTraceComplex*/ false, this);
	FHitResult Hit;
	const FVector Start(Location.X, Location.Y, Location.Z + GroundTraceUp);
	const FVector End(Location.X, Location.Y, Location.Z - GroundTraceDown);
	if (World->LineTraceSingleByObjectType(Hit, Start, End, ObjectParams, QueryParams))
	{
		return Hit.ImpactPoint.Z;
	}
	return Location.Z;
}

float AEnemyAmmoBearerRoute::GetNowSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

bool AEnemyAmmoBearerRoute::GetHasValidRoute() const
{
	return RoutePoints.Num() >= 2;
}
