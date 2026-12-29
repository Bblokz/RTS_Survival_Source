// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDQuillWalker.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "PDQuillTurret.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace PDQuillWalkerStatics
{
	constexpr float BraceCheckSeconds = 0.1f;
	// The hull rocks a little on its legs and from its own shot.
	constexpr float StandingSpeedCms = 15.f;
	// It stands this long before it starts to plant its legs, so a short stop on the way changes nothing.
	constexpr float StandBeforeBraceSeconds = 0.3f;
}

APDQuillWalker::APDQuillWalker(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Wider than a light tank, but it steps between houses instead of breaking them.
	NavAgentType = ERTSNavAgents::MediumTank;
}

FPDHull APDQuillWalker::GetHull() const
{
	using namespace PDUnitNumbers::QuillWalker;
	return {ETankSubtype::Tank_PD_QuillWalker, ArmorFront, ArmorSide, ArmorRear};
}

APDQuillTurret* APDQuillWalker::GetQuillTurret() const
{
	return IsValid(M_TurretSlot) ? Cast<APDQuillTurret>(M_TurretSlot->GetChildActor()) : nullptr;
}

bool APDQuillWalker::GetIsBraced() const
{
	return GetIsPartDeployed(DeployedPartChannels::External);
}

void APDQuillWalker::PostInitializeComponents()
{
	PostInitializeComponents_CreateTurret();
	Super::PostInitializeComponents();
	OnDeployedPartsChanged.AddUObject(this, &APDQuillWalker::OnBraceChanged);
}

void APDQuillWalker::PostInitializeComponents_CreateTurret()
{
	static const FName BodyName(TEXT("TrackMesh"));
	USceneComponent* Body = nullptr;
	for (USkeletalMeshComponent* const Mesh : TInlineComponentArray<USkeletalMeshComponent*>(this))
	{
		Body = Mesh->GetFName() == BodyName ? Mesh : Body;
	}
	if (not IsValid(Body) || not QuillTurretClass)
	{
		RTSFunctionLibrary::ReportError("The Quill Walker has no TrackMesh or no QuillTurretClass: " + GetName());
		return;
	}
	M_TurretSlot = NewObject<UChildActorComponent>(this, TEXT("QuillTurretSlot"));
	M_TurretSlot->SetupAttachment(Body, TurretSocket);
	M_TurretSlot->SetChildActorClass(QuillTurretClass);
	M_TurretSlot->RegisterComponent();
}

void APDQuillWalker::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	APDQuillTurret* const Turret = GetQuillTurret();
	const UWorld* const World = GetWorld();
	if (not IsValid(Turret) || not IsValid(World))
	{
		RTSFunctionLibrary::ReportError("The Quill Walker has no quill: " + GetName());
		return;
	}
	Turret->OnQuillShot.BindUObject(this, &APDQuillWalker::OnQuillShot);
	SetupTurret(Turret);
	Turret->SetIsHoldingFire(true);
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_BraceTimer, this, &APDQuillWalker::UpdateBrace,
	                                  PDQuillWalkerStatics::BraceCheckSeconds, bLoops);
}

void APDQuillWalker::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_BraceTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void APDQuillWalker::UpdateBrace()
{
	using namespace PDQuillWalkerStatics;
	APDQuillTurret* const Turret = GetQuillTurret();
	if (not IsUnitAlive() || not IsValid(Turret))
	{
		return;
	}
	const float SecondsStill = M_StandStill.Update(*this, BraceCheckSeconds, StandingSpeedCms);
	const bool bBraces = SecondsStill >= StandBeforeBraceSeconds && Turret->GetHasTargetOrGroundOrder();
	M_SecondsBraced = bBraces ? M_SecondsBraced + BraceCheckSeconds : 0.f;
	SetDeployedPart(DeployedPartChannels::External, bBraces);
	const bool bHoldsFire = M_SecondsBraced < PDUnitNumbers::QuillWalker::BraceSeconds;
	Turret->SetIsHoldingFire(bHoldsFire);
	if (bHoldsFire)
	{
		Turret->GrowNextQuill();
	}
}

void APDQuillWalker::OnBraceChanged()
{
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		Legs->SetBraced(GetIsBraced());
	}
}

void APDQuillWalker::OnQuillShot()
{
	const APDQuillTurret* const Turret = GetQuillTurret();
	UPDVehicleLegsAnimInstance* const Legs = GetLegs();
	if (not IsValid(Turret) || not IsValid(Legs))
	{
		return;
	}
	constexpr float NormalShot = 1.f;
	Legs->PlayRecoil(NormalShot, -Turret->GetQuillDirection());
}
