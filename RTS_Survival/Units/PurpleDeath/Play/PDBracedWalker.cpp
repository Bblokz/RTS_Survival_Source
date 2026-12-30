// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDBracedWalker.h"

#include "PDUnitNumbers.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "TimerManager.h"

namespace PDBracedWalkerStatics
{
	constexpr float BraceCheckSeconds = 0.1f;
	// The hull rocks a little on its legs.
	constexpr float StandingSpeedCms = 15.f;
	// Planted legs hold through its own shot and a hit on it; only driving off lifts them.
	constexpr float BracedStandingSpeedCms = 80.f;
	// It stands this long before it starts to plant its legs, so a short stop on the way changes nothing.
	constexpr float StandBeforeBraceSeconds = 0.3f;
	// It keeps its legs planted this long for the next target.
	constexpr float KeepBraceSeconds = 1.f;
}

APDBracedWalker::APDBracedWalker(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

ACPPTurretsMaster* APDBracedWalker::GetCarriedTurret() const
{
	return IsValid(M_TurretSlot) ? Cast<ACPPTurretsMaster>(M_TurretSlot->GetChildActor()) : nullptr;
}

bool APDBracedWalker::GetIsBraced() const
{
	return GetIsPartDeployed(DeployedPartChannels::External);
}

void APDBracedWalker::PostInitializeComponents()
{
	PostInitializeComponents_CreateTurret();
	Super::PostInitializeComponents();
	OnDeployedPartsChanged.AddUObject(this, &APDBracedWalker::OnBraceChanged);
}

void APDBracedWalker::PostInitializeComponents_CreateTurret()
{
	static const FName BodyName(TEXT("TrackMesh"));
	USceneComponent* Body = nullptr;
	for (USkeletalMeshComponent* const Mesh : TInlineComponentArray<USkeletalMeshComponent*>(this))
	{
		Body = Mesh->GetFName() == BodyName ? Mesh : Body;
	}
	if (not IsValid(Body) || not TurretClass)
	{
		RTSFunctionLibrary::ReportError("A braced Purple Death walker has no TrackMesh or no TurretClass: " + GetName());
		return;
	}
	M_TurretSlot = NewObject<UChildActorComponent>(this, TEXT("CarriedTurretSlot"));
	M_TurretSlot->SetupAttachment(Body, TurretSocket);
	M_TurretSlot->SetChildActorClass(TurretClass);
	M_TurretSlot->RegisterComponent();
}

void APDBracedWalker::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	ACPPTurretsMaster* const Turret = GetCarriedTurret();
	const UWorld* const World = GetWorld();
	if (not IsValid(Turret) || not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("A braced Purple Death walker has no weapon: " + GetName());
		return;
	}
	SetupTurret(Turret);
	OnTurretReady(*Turret);
	Turret->SetIsHoldingFire(true);
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_BraceTimer, this, &APDBracedWalker::UpdateBrace,
	                                  PDBracedWalkerStatics::BraceCheckSeconds, bLoops);
}

void APDBracedWalker::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_BraceTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool APDBracedWalker::GetWantsBrace(const ACPPTurretsMaster& Turret)
{
	using namespace PDBracedWalkerStatics;
	const bool bIsBraced = GetIsBraced();
	const float SecondsStill = M_StandStill.Update(*this, BraceCheckSeconds,
	                                               bIsBraced ? BracedStandingSpeedCms : StandingSpeedCms, not bIsBraced);
	M_SecondsWithoutTarget = Turret.GetHasTargetOrGroundOrder() || bM_IsBracedForAbility
		? 0.f : M_SecondsWithoutTarget + BraceCheckSeconds;
	if (bIsBraced)
	{
		return SecondsStill > 0.f && M_SecondsWithoutTarget < KeepBraceSeconds;
	}
	return SecondsStill >= StandBeforeBraceSeconds && M_SecondsWithoutTarget <= 0.f;
}

void APDBracedWalker::UpdateBrace()
{
	ACPPTurretsMaster* const Turret = GetCarriedTurret();
	if (not IsUnitAlive() || not IsValid(Turret))
	{
		return;
	}
	const bool bBraces = GetWantsBrace(*Turret);
	M_SecondsBraced = bBraces ? M_SecondsBraced + PDBracedWalkerStatics::BraceCheckSeconds : 0.f;
	SetDeployedPart(DeployedPartChannels::External, bBraces);
	const bool bHoldsFire = bM_IsBracedForAbility || M_SecondsBraced < GetBraceSeconds();
	Turret->SetIsHoldingFire(bHoldsFire);
	if (bHoldsFire)
	{
		OnWaitsForBrace(*Turret);
	}
}

void APDBracedWalker::OnBraceChanged()
{
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		Legs->SetBraced(GetIsBraced());
	}
}

float APDBracedWalker::GetFootMarkCm() const
{
	return PDUnitNumbers::FootMarks::WalkerCm;
}
