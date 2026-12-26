// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FrontBladeComponent.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Tanks/MineRoller/MineRollerComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace FrontBladeStatics
{
	constexpr float SweepHalfHeight = 100.f;
	// The box starts this far behind the edge, so nothing slips in between blade and hull.
	constexpr float DepthBehindEdge = 60.f;
	// A cleared prop slows the vehicle this long; the next one renews it.
	constexpr double PushSeconds = 0.6;
	constexpr float PushTurnRateShare = 0.6f;
}

UFrontBladeComponent::UFrontBladeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UFrontBladeComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATankMaster>(GetOwner());
	UWorld* const World = GetWorld();
	if (not GetIsValidTank() || not IsValid(World))
	{
		SetComponentTickEnabled(false);
		return;
	}
	M_MineRoller = M_Tank->FindComponentByClass<UMineRollerComponent>();
	bM_IsSetUp = M_Motion.Init(*M_Tank, M_Arms);
	// Also when the arms are missing: a plough that can not come down must not clear mines.
	UpdateMineRoller();
	if (not bM_IsSetUp)
	{
		SetComponentTickEnabled(false);
		return;
	}
	// Also on a co-op guest: it looks for the same things to move its blade, but clears nothing.
	World->GetTimerManager().SetTimer(
		M_SweepTimer, this, &UFrontBladeComponent::Update, M_Blade.SweepIntervalSeconds, true);
}

void UFrontBladeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SweepTimer);
	}
	// No validator: at the end of play the tank may be gone already, which is not an error.
	if (M_Tank.IsValid())
	{
		UpdateSlowing(false);
	}
	Super::EndPlay(EndPlayReason);
}

bool UFrontBladeComponent::GetHasBlade(const AActor* const Actor)
{
	const UFrontBladeComponent* const Blade =
		IsValid(Actor) ? Actor->FindComponentByClass<UFrontBladeComponent>() : nullptr;
	return IsValid(Blade) && Blade->GetCanClearProps();
}

bool UFrontBladeComponent::GetCanClearProps() const
{
	return bM_IsSetUp && M_Blade.bClearsProps
		&& (not IsValid(M_Blade.LoweringBehaviour) || bM_IsLoweringBehaviourActive);
}

bool UFrontBladeComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}

void UFrontBladeComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                         FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsValidTank() || not M_Tank->IsUnitAlive())
	{
		return;
	}
	M_Motion.Tick(*M_Tank, M_Arms, DeltaTime, GetWantsDown());
	UpdateMineRoller();
}

void UFrontBladeComponent::UpdateMineRoller() const
{
	// Most blades have no roller, so no error report.
	if (M_MineRoller.IsValid())
	{
		M_MineRoller->SetIsClearingAllowed(GetIsDown());
	}
}

bool UFrontBladeComponent::GetWantsDown() const
{
	if (IsValid(M_Blade.LoweringBehaviour))
	{
		return bM_IsLoweringBehaviourActive;
	}
	return GetWorld()->GetTimeSeconds() < M_DownUntilSeconds;
}

void UFrontBladeComponent::Update()
{
	if (not GetIsValidTank())
	{
		return;
	}
	if (not M_Tank->IsUnitAlive())
	{
		UpdateSlowing(false);
		return;
	}
	UpdateLoweringBehaviour();
	if (M_Blade.bClearsProps)
	{
		LookAhead();
		ClearInFront();
	}
	UpdateSlowing(GetWorld()->GetTimeSeconds() < M_PushingUntilSeconds);
}

void UFrontBladeComponent::UpdateLoweringBehaviour()
{
	if (not IsValid(M_Blade.LoweringBehaviour))
	{
		return;
	}
	const UBehaviourComp* const BehaviourComponent = M_Tank->FindComponentByClass<UBehaviourComp>();
	const UClass* const LoweringClass = M_Blade.LoweringBehaviour.Get();
	// Shown and not own behaviours: on a co-op guest the host's behaviours are only shown.
	bM_IsLoweringBehaviourActive = IsValid(BehaviourComponent)
		&& BehaviourComponent->GetShownBehaviours().ContainsByPredicate(
			[LoweringClass](const UBehaviour* const Shown)
			{
				return IsValid(Shown) && Shown->GetClass() == LoweringClass;
			});
}

void UFrontBladeComponent::LookAhead()
{
	if (IsValid(M_Blade.LoweringBehaviour))
	{
		return;
	}
	TArray<TWeakObjectPtr<ADestructableEnvActor>> Found;
	FindInFront(M_Blade.LookAheadCm, Found);
	if (not Found.IsEmpty())
	{
		M_DownUntilSeconds = GetWorld()->GetTimeSeconds() + M_Blade.RaiseDelaySeconds;
	}
}

void UFrontBladeComponent::ClearInFront()
{
	if (FRTSNetRole::GetIsConnectedClient(GetWorld()) || not GetWantsDown() || M_Motion.GetIsForcedUp())
	{
		return;
	}
	TArray<TWeakObjectPtr<ADestructableEnvActor>> Found;
	FindInFront(M_Blade.ContactLeadCm, Found);
	for (const TWeakObjectPtr<ADestructableEnvActor>& Prop : Found)
	{
		if (Prop.IsValid() && Prop->TryCrushAhead(*M_Tank))
		{
			++M_ClearedCount;
			M_PushingUntilSeconds = GetWorld()->GetTimeSeconds() + FrontBladeStatics::PushSeconds;
		}
	}
}

void UFrontBladeComponent::FindInFront(const float Reach,
                                       TArray<TWeakObjectPtr<ADestructableEnvActor>>& OutFound) const
{
	const FTransform VehicleSpace = RTSFrontParts::GetVehicleSpace(*M_Tank);
	const float HalfDepth = 0.5f * (Reach + FrontBladeStatics::DepthBehindEdge);
	const FVector LocalCentre = M_Arms.EdgeLocation
		+ FVector(HalfDepth - FrontBladeStatics::DepthBehindEdge, 0.0, 0.5 * FrontBladeStatics::SweepHalfHeight);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(
		Overlaps, VehicleSpace.TransformPosition(LocalCentre), VehicleSpace.GetRotation(),
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
		FCollisionShape::MakeBox(FVector(HalfDepth, M_Blade.HalfWidth, FrontBladeStatics::SweepHalfHeight)));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ADestructableEnvActor* const Prop = Cast<ADestructableEnvActor>(Overlap.GetActor());
		if (IsValid(Prop) && GetIsForBlade(*Prop))
		{
			OutFound.AddUnique(Prop);
		}
	}
}

bool UFrontBladeComponent::GetIsForBlade(ADestructableEnvActor& Prop) const
{
	if (Prop.GetIsWorthClearingFor(*M_Tank))
	{
		return true;
	}
	// Fences break through their own component when the hull arrives; the blade only comes down for them.
	const UWallTankBreachComponent* const Breach = Prop.FindComponentByClass<UWallTankBreachComponent>();
	return IsValid(Breach) && Prop.IsUnitAlive() && Breach->GetCanBeBreachedBy(*M_Tank);
}

void UFrontBladeComponent::UpdateSlowing(const bool bIsPushing)
{
	if (bIsPushing == bM_IsSlowed)
	{
		return;
	}
	bM_IsSlowed = bIsPushing;
	if (bIsPushing)
	{
		M_Tank->SetMobilityRestriction(this, M_Blade.PushSpeedShare, FrontBladeStatics::PushTurnRateShare);
		return;
	}
	M_Tank->ClearMobilityRestriction(this);
}
