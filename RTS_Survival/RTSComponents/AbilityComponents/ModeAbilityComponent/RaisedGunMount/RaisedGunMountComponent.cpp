// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RaisedGunMountComponent.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/AssaultTank/AssaultTank.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace RaisedGunMountStatics
{
	constexpr float AICheckIntervalSeconds = 1.5f;
	constexpr int32 ArmsPerStage = 2;
	// Below this the platform faces the hull's front closely enough to go down through its slot.
	constexpr float SlewStowToleranceDegrees = 0.5f;

	float GetWindowAlpha(const float Phase, const FVector2D& Window)
	{
		const float Length = FMath::Max(static_cast<float>(Window.Y - Window.X), UE_KINDA_SMALL_NUMBER);
		return FMath::SmoothStep(0.f, 1.f, (Phase - static_cast<float>(Window.X)) / Length);
	}
}

URaisedGunMountComponent::URaisedGunMountComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URaisedGunMountComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<AAssaultTank>(GetOwner());
	if (not GetIsValidTank())
	{
		return;
	}
	M_FowComponent = M_Tank->FindComponentByClass<UFowComp>();
	BeginPlay_FindOwnerParts();
	M_Tank->SetRaisedGunMount(this);
	BeginPlay_StartAITimer();
}

void URaisedGunMountComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_AITimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool URaisedGunMountComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}

bool URaisedGunMountComponent::GetIsValidFowComponent() const
{
	if (M_FowComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_FowComponent", "GetIsValidFowComponent", GetOwner());
	return false;
}

void URaisedGunMountComponent::BeginPlay_FindOwnerParts()
{
	for (const FName Name : M_PlatformComponentNames)
	{
		AddLiftedPart(Name, true);
	}
	for (const FName Name : M_CarriageComponentNames)
	{
		AddLiftedPart(Name, false);
	}
	for (const FRaisedMountSwingPart& Part : M_SwingParts)
	{
		if (USceneComponent* const Component = FindPart(Part.ComponentName))
		{
			FRaisedMountResolvedSwing& Swing = M_ResolvedSwings.AddDefaulted_GetRef();
			Swing.Component = Component;
			Swing.StowedTransform = Component->GetRelativeTransform();
			Swing.RaisedTransform = Part.RaisedTransform;
			Swing.MoveWindow = Part.MoveWindow;
		}
	}
	for (const FName Name : M_Scissor.ArmComponentNames)
	{
		// Kept even when missing, so the other arms stay in their own stage.
		M_ScissorArms.Add(FindPart(Name));
	}
}

USceneComponent* URaisedGunMountComponent::FindPart(const FName ComponentName) const
{
	TInlineComponentArray<USceneComponent*> SceneComponents(GetOwner());
	for (USceneComponent* const Component : SceneComponents)
	{
		if (IsValid(Component) && Component->GetFName() == ComponentName)
		{
			return Component;
		}
	}
	RTSFunctionLibrary::ReportError("Raised gun mount: no scene component named " + ComponentName.ToString()
		+ " on " + GetNameSafe(GetOwner()));
	return nullptr;
}

void URaisedGunMountComponent::AddLiftedPart(const FName ComponentName, const bool bSlews)
{
	USceneComponent* const Component = FindPart(ComponentName);
	if (not IsValid(Component))
	{
		return;
	}
	FRaisedMountLiftedPart& Part = M_LiftedParts.AddDefaulted_GetRef();
	Part.Component = Component;
	Part.StowedTransform = Component->GetRelativeTransform();
	Part.bSlews = bSlews;
}

void URaisedGunMountComponent::OnModeActivated()
{
	Super::OnModeActivated();
	if (not GetIsValidTank())
	{
		return;
	}
	M_Tank->SetHullAnchoredByGunMount(true);
	SetComponentTickEnabled(true);
}

void URaisedGunMountComponent::OnModeDeactivated()
{
	Super::OnModeDeactivated();
	M_State.TargetSlewYaw = 0.f;
	SetVisionRaised(false);
	SetComponentTickEnabled(true);
}

bool URaisedGunMountComponent::TurnPlatform(const float Degrees)
{
	if (not GetIsModeActive() || not GetIsFullyRaised())
	{
		return false;
	}
	M_State.TargetSlewYaw = FRotator::NormalizeAxis(M_State.SlewYaw + Degrees);
	return true;
}

bool URaisedGunMountComponent::LowerBeforeHullMoves()
{
	if (GetIsStowed())
	{
		return false;
	}
	// The hold stops the order that is starting now and keeps it; ending the hold starts it again.
	SetHoldingOrders(true);
	if (GetIsModeActive())
	{
		EndModeWithoutCommand();
	}
	return true;
}

void URaisedGunMountComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                             FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not M_Tank.IsValid() || not M_Tank->IsUnitAlive())
	{
		SetComponentTickEnabled(false);
		return;
	}
	TickSlewAndLean(DeltaTime);
	TickPhase(DeltaTime);
	ApplyPose();
	if (GetIsStowed())
	{
		OnStowed();
	}
}

void URaisedGunMountComponent::TickPhase(const float DeltaTime)
{
	const float Step = DeltaTime / FMath::Max(M_RaiseSeconds, UE_KINDA_SMALL_NUMBER);
	if (GetIsModeActive())
	{
		M_State.Phase = FMath::Min(M_State.Phase + Step, 1.f);
		SetVisionRaised(GetIsFullyRaised());
		return;
	}
	const bool bFacesFront = FMath::Abs(M_State.SlewYaw) <= RaisedGunMountStatics::SlewStowToleranceDegrees;
	if (bFacesFront && FMath::IsNearlyZero(M_State.LeanPitch))
	{
		M_State.Phase = FMath::Max(M_State.Phase - Step, 0.f);
	}
}

void URaisedGunMountComponent::TickSlewAndLean(const float DeltaTime)
{
	M_State.SlewYaw = FMath::FixedTurn(M_State.SlewYaw, M_State.TargetSlewYaw, M_SlewDegreesPerSecond * DeltaTime);
	M_State.LeanPitch = FMath::FInterpConstantTo(M_State.LeanPitch, GetWantedLean(), DeltaTime, M_LeanDegreesPerSecond);
}

float URaisedGunMountComponent::GetWantedLean() const
{
	if (not GetIsModeActive() || not GetIsFullyRaised())
	{
		return 0.f;
	}
	for (const ACPPTurretsMaster* const Turret : M_Tank->GetTurrets())
	{
		const AActor* const Target = IsValid(Turret) ? Turret->GetCurrentTargetActor() : nullptr;
		if (not IsValid(Target))
		{
			continue;
		}
		const float TargetPitch = (Target->GetActorLocation() - Turret->GetActorLocation()).Rotation().Pitch;
		return FMath::Clamp(TargetPitch - M_LowestGunPitch, -M_MaxLeanDegrees, 0.f);
	}
	return 0.f;
}

void URaisedGunMountComponent::ApplyPose() const
{
	using namespace RaisedGunMountStatics;
	const float LiftAlpha = GetWindowAlpha(M_State.Phase, M_LiftWindow);
	const FTransform ToPivot(-M_PlatformPivot);
	const FTransform Lift(M_PlatformPivot + FVector(0.f, 0.f, M_LiftHeightCm * LiftAlpha));
	const FTransform Turn(FRotator(M_State.LeanPitch, M_State.SlewYaw, 0.f));
	for (const FRaisedMountLiftedPart& Part : M_LiftedParts)
	{
		if (not IsValid(Part.Component))
		{
			continue;
		}
		const FTransform AtPivot = Part.StowedTransform * ToPivot;
		Part.Component->SetRelativeTransform(Part.bSlews ? AtPivot * Turn * Lift : AtPivot * Lift);
	}
	for (const FRaisedMountResolvedSwing& Swing : M_ResolvedSwings)
	{
		if (not IsValid(Swing.Component))
		{
			continue;
		}
		FTransform Pose;
		Pose.Blend(Swing.StowedTransform, Swing.RaisedTransform, GetWindowAlpha(M_State.Phase, Swing.MoveWindow));
		Swing.Component->SetRelativeTransform(Pose);
	}
	ApplyScissorPose(LiftAlpha);
}

void URaisedGunMountComponent::ApplyScissorPose(const float LiftAlpha) const
{
	using namespace RaisedGunMountStatics;
	const int32 Stages = M_ScissorArms.Num() / ArmsPerStage;
	if (Stages <= 0 || M_Scissor.ArmLengthCm <= 0.f)
	{
		return;
	}
	const float StageHeight = (M_Scissor.FoldedHeightCm + M_LiftHeightCm * LiftAlpha) / Stages;
	const float Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(StageHeight / M_Scissor.ArmLengthCm, 0.f, 1.f)));
	for (int32 ArmIndex = 0; ArmIndex < Stages * ArmsPerStage; ++ArmIndex)
	{
		USceneComponent* const Arm = M_ScissorArms[ArmIndex];
		if (not IsValid(Arm))
		{
			continue;
		}
		const int32 Stage = ArmIndex / ArmsPerStage;
		// The arms alternate between stages, so every end pivot meets the arm that continues it.
		const bool bLeansForward = (ArmIndex + Stage) % ArmsPerStage == 0;
		FVector Location = Arm->GetRelativeLocation();
		Location.Z = M_Scissor.BaseHeightCm + StageHeight * (Stage + 0.5f);
		Arm->SetRelativeLocationAndRotation(Location, FRotator(bLeansForward ? Pitch : -Pitch, 0.f, 0.f));
	}
}

void URaisedGunMountComponent::OnStowed()
{
	SetComponentTickEnabled(false);
	M_Tank->SetHullAnchoredByGunMount(false);
	SetHoldingOrders(false);
}

void URaisedGunMountComponent::SetVisionRaised(const bool bRaised)
{
	if (M_State.bIsVisionRaised == bRaised || not GetIsValidFowComponent())
	{
		return;
	}
	M_State.bIsVisionRaised = bRaised;
	// Relative to the present radius: a level-up or field kit may have changed it while the gun was up.
	const float Factor = bRaised ? M_RaisedVisionMultiplier : 1.f / M_RaisedVisionMultiplier;
	M_FowComponent->SetVisionRadius(M_FowComponent->GetBaseVisionRadius() * Factor);
}

void URaisedGunMountComponent::SetHoldingOrders(const bool bHold)
{
	if (M_State.bIsHoldingOrders == bHold || not GetIsValidTank())
	{
		return;
	}
	UCommandData* const CommandData = M_Tank->GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return;
	}
	// Set first: ending the hold starts the order that waited, which asks this component again.
	M_State.bIsHoldingOrders = bHold;
	if (bHold)
	{
		CommandData->BeginCommandExecutionHold(this);
		return;
	}
	CommandData->EndCommandExecutionHold(this);
}

void URaisedGunMountComponent::BeginPlay_StartAITimer()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_AITimer, this, &URaisedGunMountComponent::AICheck,
	                                  RaisedGunMountStatics::AICheckIntervalSeconds, true);
}

void URaisedGunMountComponent::AICheck()
{
	if (not GetIsValidTank() || not M_Tank->IsUnitAlive())
	{
		return;
	}
	const URTSComponent* const RTSComponent = M_Tank->GetRTSComponent();
	if (not IsValid(RTSComponent) || not FRTSPlayers::IsAIPlayer(RTSComponent->GetOwningPlayer()))
	{
		return;
	}
	const bool bEnemyInReach = GetIsEnemyInReach();
	if (not GetIsModeActive())
	{
		if (bEnemyInReach && GetIsStowed() && M_Tank->GetIsUnitIdle())
		{
			M_State.SecondsWithoutEnemy = 0.f;
			BeginModeWithoutCommand();
		}
		return;
	}
	M_State.SecondsWithoutEnemy = bEnemyInReach
		? 0.f
		: M_State.SecondsWithoutEnemy + RaisedGunMountStatics::AICheckIntervalSeconds;
	if (M_State.SecondsWithoutEnemy >= M_AILowerDelaySeconds)
	{
		EndModeWithoutCommand();
	}
}

bool URaisedGunMountComponent::GetIsEnemyInReach() const
{
	float Range = 0.f;
	for (const ACPPTurretsMaster* const Turret : M_Tank->GetTurrets())
	{
		Range = IsValid(Turret) ? FMath::Max(Range, Turret->GetMaxWeaponRange()) : Range;
	}
	UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (Range <= 0.f || not IsValid(UnitManager))
	{
		return false;
	}
	const float ReachSquared = FMath::Square(Range * M_AIEngageRangeFactor);
	const FVector Location = M_Tank->GetActorLocation();
	const auto GetIsNear = [ReachSquared, Location](const AActor* const Unit)
	{
		return IsValid(Unit) && FVector::DistSquared2D(Unit->GetActorLocation(), Location) <= ReachSquared;
	};
	const uint8 HostileMask = FRTSPlayers::GetHostileMask(M_Tank->GetRTSComponent()->GetOwningPlayer());
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not FRTSPlayers::IsPlayerInMask(Player, HostileMask))
		{
			continue;
		}
		const uint8 PlayerId = static_cast<uint8>(Player);
		if (UnitManager->GetTanksOfPlayerView(PlayerId).ContainsByPredicate(GetIsNear)
			|| UnitManager->GetSquadUnitsOfPlayerView(PlayerId).ContainsByPredicate(GetIsNear))
		{
			return true;
		}
	}
	return false;
}
