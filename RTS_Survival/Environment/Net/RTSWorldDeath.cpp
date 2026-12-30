// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/Audio/Ambience/RTSHostBoundSpotSubsystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"

namespace RTSWorldDeath
{
	constexpr uint8 Regular = 1;
	constexpr uint8 Vertical = 2;
	constexpr uint8 Impulse = 3;
	constexpr uint8 CrushRegular = 4;
}

FOnDestructableEnvActorDied& ADestructableEnvActor::GetWallPresentationDelegate()
{
	return FRTSNetRole::GetIsConnectedClient(*this) ? M_NetWallPresentation : OnDestructableEnvActorDied;
}

void ADestructableEnvActor::NetPrepareCrush(UPrimitiveComponent* Other, const bool bSweep, const FHitResult& Hit)
{
	if (not IsUnitAlive())
	{
		return;
	}
	FVector Direction = FVector::ZeroVector;
	M_NetDeath.Flags = RTSWorldDeath::CrushRegular;
	if (M_CrushDeathType == ECrushDeathType::VerticalCollapse)
	{
		M_NetDeath.Flags = RTSWorldDeath::Vertical;
		Direction = FVerticalCollapseOnCrushed::ComputeFallDirection(M_VerticalCollapseOnCrushed.M_TargetPrimitive,
		                                                           Other, bSweep, Hit);
	}
	else if (M_CrushDeathType == ECrushDeathType::Impulse)
	{
		M_NetDeath.Flags = RTSWorldDeath::Impulse;
		Direction = FImpulseOnCrushed::ComputeImpulseDirection(M_ImpulseOnCrushed.M_TargetPrimitive, Other, bSweep, Hit);
	}
	M_NetDeath.Yaw = FRotator::CompressAxisToByte(Direction.Rotation().Yaw);
	if (IsValid(Other))
	{
		M_NetDeath.CrusherSpeed = uint16(FMath::Min(Other->GetComponentVelocity().Size(), double(MAX_uint16)));
	}
}

void ADestructableEnvActor::NetNoteDeath(const ERTSDeathType DeathType)
{
	if (M_NetDeath.Flags == 0)
	{
		M_NetDeath.Flags = RTSWorldDeath::Regular;
		M_NetDeath.Yaw = uint8(FMath::RandRange(0, int32(MAX_uint8)));
	}
	M_NetDeath.Seed = uint16(DeathType);
	const uint8 Dead[] = {M_NetDeath.Flags, M_NetDeath.Yaw};
	FRTSNetEventNotes::NoteObjectState(*this, uint8(ERTSNetFacet::Dead), Dead);
	FRTSNetEventNotes::NoteDeath(*this, M_NetDeath);
}

void ADestructableEnvActor::NetCopy_PrepareDeath()
{
	// Subclasses detach their own fixtures before the common collapse. The base has none.
}

void ADestructableEnvActor::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float LateSeconds)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || M_NetDeath.Flags != 0)
	{
		return;
	}
	if (not IsUnitAlive())
	{
		// A snapshot can precede even the first copy of a delayed Death.
		SetActorHiddenInGame(false);
		SetActorTickEnabled(true);
	}
	NetCopy_PrepareDeath();
	M_NetDeath = Look;
	const uint8 Dead[] = {Look.Flags, Look.Yaw};
	RTSWorldEvent::Report(*this, ERTSNetFacet::Dead, Dead);
	SetUnitDying();
	OnUnitDies_NotifyConnectionComponents();
	M_NetWallPresentation.Broadcast();
	if (not IsValid(this))
	{
		return;
	}
	BP_OnUnitDies(ERTSDeathType(Look.Seed));
	if (not IsValid(this) || Look.Flags == RTSWorldDeath::Regular)
	{
		return;
	}
	OnDestructibleCollapse.Broadcast();
	if (not IsValid(this))
	{
		return;
	}
	const FVector Direction = RTSWorldEvent::Direction(Look.Yaw);
	if (Look.Flags == RTSWorldDeath::Vertical)
	{
		M_VerticalCollapseOnCrushed.NetFall(GetWorld(), Direction, false);
	}
	else if (Look.Flags == RTSWorldDeath::Impulse)
	{
		M_ImpulseOnCrushed.NetImpulse(GetWorld(), Direction, Look.CrusherSpeed);
	}
}

void ADestructableEnvActor::NetCopy_ApplyDead(const TConstArrayView<uint8> State)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || State.Num() != 2)
	{
		return;
	}
	SetUnitDying();
	M_NetDeath.Flags = State[0];
	M_NetDeath.Yaw = State[1];
	RTSWorldEvent::Report(*this, ERTSNetFacet::Dead, State);
	// Not the presentation delegate: other listeners play the collapse on it, and an old death stays silent.
	const UWorld* const World = GetWorld();
	if (URTSHostBoundSpotSubsystem* const Spots = World ? World->GetSubsystem<URTSHostBoundSpotSubsystem>() : nullptr)
	{
		Spots->EndSpotsOf(*this);
	}
	const URuinSectionComponent* const Ruin = FindComponentByClass<URuinSectionComponent>();
	if (IsValid(Ruin) && Ruin->GetIsUsable())
	{
		// Its walls fall one by one, by their own record; what is left of the house stays, as on the host.
		return;
	}
	SetActorEnableCollision(false);
	if (State[0] == RTSWorldDeath::Vertical)
	{
		M_VerticalCollapseOnCrushed.NetFall(GetWorld(), RTSWorldEvent::Direction(State[1]), true);
		return;
	}
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

bool FVerticalCollapseOnCrushed::GetIsValidTargetPrimitive() const
{
	if (IsValid(M_TargetPrimitive))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(TEXT("Vertical crush target primitive unavailable"));
	return false;
}

bool FImpulseOnCrushed::GetIsValidTargetPrimitive() const
{
	if (IsValid(M_TargetPrimitive))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(TEXT("Impulse crush target primitive unavailable"));
	return false;
}

void FVerticalCollapseOnCrushed::NetFall(UWorld* World, const FVector& Direction, const bool bSilent)
{
	if (not World || not GetIsValidTargetPrimitive() || (bM_CollapseQueued && not bM_NetSilentFall))
	{
		return;
	}
	if (bM_NetSilentFall)
	{
		M_TargetPrimitive->SetWorldRotation(M_Anim.M_InitialWorldRotation);
	}
	bM_NetSilentFall = bSilent;
	bM_CollapseQueued = true;
	M_TargetPrimitive->SetMobility(EComponentMobility::Movable);
	M_TargetPrimitive->SetSimulatePhysics(false);
	const FVector Axis = ComputeAxisFromFallDir(Direction);
	const FQuat Initial = M_TargetPrimitive->GetComponentQuat();
	if (bSilent)
	{
		M_Anim.M_InitialWorldRotation = Initial;
		M_TargetPrimitive->SetWorldRotation(FQuat(Axis, UE_HALF_PI) * Initial);
		return;
	}
	constexpr float Duration = 0.85f;
	constexpr float FallDegrees = 90.f;
	PlayCollapseSound(World, M_TargetPrimitive->GetComponentLocation());
	StartCollapseTimer(World, TWeakObjectPtr<UPrimitiveComponent>(M_TargetPrimitive), Axis, Initial,
	                   Duration / M_CollapseSpeedScale, FallDegrees, M_CollapseTickHandle);
}

void FImpulseOnCrushed::NetImpulse(UWorld* World, const FVector& Direction, const float Speed)
{
	if (bM_IsImpulseSet || not World || not GetIsValidTargetPrimitive())
	{
		return;
	}
	bM_IsImpulseSet = true;
	const TWeakObjectPtr<UPrimitiveComponent> WeakTarget(M_TargetPrimitive);
	const float Scale = M_CrushImpulseScale;
	const auto Delegate = FTimerDelegate::CreateLambda([WeakTarget, Direction, Speed, Scale]()
	{
		UPrimitiveComponent* const Target = WeakTarget.Get();
		if (IsValid(Target) && Target->IsSimulatingPhysics())
		{
			ApplyImpulseField(Target, Direction, FMath::Max(0.f, Speed * Target->GetMass() * Scale), Target->GetComponentLocation());
		}
	});
	World->GetTimerManager().SetTimer(M_ImpulseHandle, Delegate, M_TimeTillImpulse, false);
}
