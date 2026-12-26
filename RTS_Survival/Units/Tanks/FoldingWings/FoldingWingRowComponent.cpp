// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FoldingWingRowComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/ChildActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/FoldingWingRules.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "TimerManager.h"

namespace FoldingWingRowConstants
{
	constexpr float StandStillInterval = 0.25f;
	// cm/s; a parked vehicle rocks a little when it fires.
	constexpr float StandingSpeed = 15.f;
	// The turret's own Blueprint has set it up by then.
	constexpr float FirstTurretPitchDelay = 0.5f;
	// Outside every range a gun can reach, so it leaves the turret's own maximum alone.
	constexpr float FreePitch = 90.f;
	// Bits of the byte that tells clients which plates are gone.
	constexpr int32 MaxSharedPlates = 8;
}

UFoldingWingRowComponent::UFoldingWingRowComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Only ticks while the parts move.
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

UFoldingWingRowComponent* UFoldingWingRowComponent::FindDigInRow(const AActor* Vehicle)
{
	if (not IsValid(Vehicle))
	{
		return nullptr;
	}
	const TInlineComponentArray<UFoldingWingRowComponent*> WingRows(Vehicle);
	UFoldingWingRowComponent* const* const DigInRow = WingRows.FindByPredicate(
		[](const UFoldingWingRowComponent* const WingRow)
		{
			return IsValid(WingRow) && WingRow->M_Trigger == EFoldingWingTrigger::DigIn;
		});
	return DigInRow != nullptr ? *DigInRow : nullptr;
}

void UFoldingWingRowComponent::BeginPlay()
{
	Super::BeginPlay();
	ATrackedTankMaster* const Tank = Cast<ATrackedTankMaster>(GetOwner());
	if (not IsValid(Tank))
	{
		RTSFunctionLibrary::ReportError("UFoldingWingRowComponent needs a tracked tank as owner: " + GetName());
		return;
	}
	M_Tank = Tank;
	BeginPlay_FindWings(*Tank);
	BeginPlay_FindAnimatedMeshes(*Tank);
	BeginPlay_FollowArmorPanels(*Tank);
	ApplyDeployAlpha();
	BeginPlay_FollowTrigger(*Tank);
	BeginPlay_StartTimers();
}

void UFoldingWingRowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StandStillTimer);
		World->GetTimerManager().ClearTimer(M_FirstTurretPitchTimer);
	}
	// No validators: at the end of play these may be gone already, which is not an error.
	if (M_ArmorPanels.IsValid())
	{
		M_ArmorPanels->GetOnAddOnArmorPanelsChanged().RemoveAll(this);
	}
	if (M_ModeAbility.IsValid())
	{
		M_ModeAbility->GetOnModeActiveChanged().RemoveAll(this);
	}
	if (M_Tank.IsValid())
	{
		M_Tank->OnDigInPhaseChanged.RemoveAll(this);
		M_Tank->OnDeployedPartsChanged.RemoveAll(this);
		// Only the row was taken off a living vehicle; it must be able to drive again.
		if (EndPlayReason == EEndPlayReason::Destroyed && not M_Tank->IsActorBeingDestroyed())
		{
			ACPPTurretsMaster* const Turret = bM_HoldsFireUntilOpen ? FindTurret() : nullptr;
			if (IsValid(Turret))
			{
				Turret->SetIsHoldingFire(false);
			}
			ReleaseHull();
			ReleaseOrders();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UFoldingWingRowComponent::BeginPlay_FindWings(const ATrackedTankMaster& Tank)
{
	M_WingStates.Reset(M_Wings.Num());
	for (const FFoldingWingSettings& Settings : M_Wings)
	{
		FFoldingWingState& State = M_WingStates.AddDefaulted_GetRef();
		State.Wing = Tank.FindComponentByTag<USceneComponent>(Settings.WingTag);
		if (not IsValid(State.Wing))
		{
			RTSFunctionLibrary::ReportError("UFoldingWingRowComponent: no component with tag "
				+ Settings.WingTag.ToString() + " on " + GetNameSafe(&Tank));
			State.bIsIntact = false;
			continue;
		}
		State.FoldedRotation = State.Wing->GetRelativeRotation().Quaternion();
		if (not Settings.RamBarrelTag.IsNone() && not Settings.RamRodTag.IsNone())
		{
			State.RamBarrel = Tank.FindComponentByTag<USceneComponent>(Settings.RamBarrelTag);
			State.RamRod = Tank.FindComponentByTag<USceneComponent>(Settings.RamRodTag);
		}
	}
}

void UFoldingWingRowComponent::BeginPlay_FindAnimatedMeshes(const ATrackedTankMaster& Tank)
{
	M_AnimatedMeshes.Reset(M_Animations.Num());
	for (const FFoldingAnimationSettings& Settings : M_Animations)
	{
		USkeletalMeshComponent* const AnimatedMesh = Tank.FindComponentByTag<USkeletalMeshComponent>(Settings.MeshTag);
		if (not IsValid(AnimatedMesh) || not IsValid(Settings.OpenAnimation))
		{
			RTSFunctionLibrary::ReportError("UFoldingWingRowComponent: no skeletal mesh with tag "
				+ Settings.MeshTag.ToString() + ", or no animation for it, on " + GetNameSafe(&Tank));
			M_AnimatedMeshes.Add(nullptr);
			continue;
		}
		AnimatedMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		AnimatedMesh->SetAnimation(Settings.OpenAnimation);
		M_AnimatedMeshes.Add(AnimatedMesh);
	}
}

void UFoldingWingRowComponent::BeginPlay_FollowArmorPanels(const ATrackedTankMaster& Tank)
{
	const bool bHasPlates = M_Wings.ContainsByPredicate([](const FFoldingWingSettings& Settings)
	{
		return Settings.PanelIndex != INDEX_NONE;
	});
	if (not bHasPlates)
	{
		return;
	}
	const TInlineComponentArray<UAddOnArmorPanelsComponent*> PanelComponents(&Tank);
	UAddOnArmorPanelsComponent* const* const HullPanels = PanelComponents.FindByPredicate(
		[](const UAddOnArmorPanelsComponent* const Panels)
		{
			return IsValid(Panels) && not Panels->GetIsOnTurret();
		});
	M_ArmorPanels = HullPanels != nullptr ? *HullPanels : nullptr;
	if (not GetIsValidArmorPanels())
	{
		return;
	}
	M_ArmorPanels->GetOnAddOnArmorPanelsChanged().AddUObject(this, &UFoldingWingRowComponent::OnArmorPanelsChanged);
	if (FRTSNetRole::GetIsConnectedClient(Tank))
	{
		M_Tank->OnDeployedPartsChanged.AddUObject(this, &UFoldingWingRowComponent::NetCopy_ReadLostPlates);
		NetCopy_ReadLostPlates();
		return;
	}
	// A loaded vehicle may have lost plates before this component began to listen.
	OnArmorPanelsChanged(M_ArmorPanels->GetHiddenPanelMask(), false);
}

void UFoldingWingRowComponent::BeginPlay_FollowTrigger(ATrackedTankMaster& Tank)
{
	switch (M_Trigger)
	{
	case EFoldingWingTrigger::DigIn:
		Tank.OnDigInPhaseChanged.AddUObject(this, &UFoldingWingRowComponent::OnDigInPhaseChanged);
		// A copy that joins late may already be dug in.
		OnDigInPhaseChanged(Tank.NetCopy_ReadDigIn());
		return;
	case EFoldingWingTrigger::ModeAbility:
		BeginPlay_FollowModeAbility(Tank);
		break;
	default:
		break;
	}
	if (bM_FoldsInBeforeDriving && M_Trigger == EFoldingWingTrigger::StandingStill)
	{
		Tank.SetRowToFoldBeforeDriving(this);
	}
	if (M_Trigger == EFoldingWingTrigger::StandingStill && not GetDoesHostShareOpening())
	{
		return;
	}
	Tank.OnDeployedPartsChanged.AddUObject(this, &UFoldingWingRowComponent::OnDeployedPartsChanged);
	OnDeployedPartsChanged();
}

void UFoldingWingRowComponent::BeginPlay_FollowModeAbility(ATrackedTankMaster& Tank)
{
	if (FRTSNetRole::GetIsConnectedClient(Tank))
	{
		return;
	}
	M_ModeAbility = Tank.FindComponentByClass<UModeAbilityComponent>();
	if (not M_ModeAbility.IsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
			this, "M_ModeAbility", "UFoldingWingRowComponent::BeginPlay_FollowModeAbility", GetOwner());
		return;
	}
	M_ModeAbility->GetOnModeActiveChanged().AddUObject(this, &UFoldingWingRowComponent::OnModeActiveChanged);
	OnModeActiveChanged(M_ModeAbility->GetIsModeActive());
}

void UFoldingWingRowComponent::BeginPlay_StartTimers()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	using namespace FoldingWingRowConstants;
	const bool bFollowsHost = GetDoesHostShareOpening() && FRTSNetRole::GetIsConnectedClient(World);
	if (M_Trigger == EFoldingWingTrigger::StandingStill && not bFollowsHost)
	{
		World->GetTimerManager().SetTimer(M_StandStillTimer, this, &UFoldingWingRowComponent::CheckStandingStill,
		                                  StandStillInterval, true);
	}
	if (not M_TurretTag.IsNone())
	{
		World->GetTimerManager().SetTimer(M_FirstTurretPitchTimer, this,
		                                  &UFoldingWingRowComponent::OnTurretReady, FirstTurretPitchDelay, false);
	}
}

bool UFoldingWingRowComponent::GetIsValidArmorPanels() const
{
	if (M_ArmorPanels.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_ArmorPanels", "UFoldingWingRowComponent::GetIsValidArmorPanels", GetOwner());
	return false;
}

bool UFoldingWingRowComponent::GetIsWingIntact(const int32 WingIndex) const
{
	return M_WingStates.IsValidIndex(WingIndex) && M_WingStates[WingIndex].bIsIntact;
}

bool UFoldingWingRowComponent::GetHasAnyIntactWing() const
{
	return M_WingStates.IsEmpty() || M_WingStates.ContainsByPredicate([](const FFoldingWingState& State)
	{
		return State.bIsIntact;
	});
}

int32 UFoldingWingRowComponent::FindIntactWingClosestTo(const FVector& WorldLocation) const
{
	int32 ClosestWing = INDEX_NONE;
	double ClosestDistanceSquared = TNumericLimits<double>::Max();
	for (int32 WingIndex = 0; WingIndex < M_WingStates.Num(); ++WingIndex)
	{
		const FFoldingWingState& State = M_WingStates[WingIndex];
		if (not State.bIsIntact || not IsValid(State.Wing))
		{
			continue;
		}
		const FVector Centre = State.Wing->GetComponentTransform().TransformPosition(M_Wings[WingIndex].PlateCentre);
		const double DistanceSquared = FVector::DistSquared(Centre, WorldLocation);
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			ClosestWing = WingIndex;
		}
	}
	return ClosestWing;
}

void UFoldingWingRowComponent::KnockOffWing(const int32 WingIndex)
{
	if (not GetIsWingIntact(WingIndex) || M_Wings[WingIndex].PanelIndex == INDEX_NONE || not GetIsValidArmorPanels())
	{
		return;
	}
	// The answer comes back through OnArmorPanelsChanged, the same road as damage on the folded plates.
	(void)M_ArmorPanels->KnockOffPanel(M_Wings[WingIndex].PanelIndex);
}

void UFoldingWingRowComponent::OnArmorPanelsChanged(const int32 HiddenPanelMask, const bool bThrowsDebris)
{
	const bool bIsCopy = M_Tank.IsValid() && FRTSNetRole::GetIsConnectedClient(*M_Tank);
	if (bIsCopy && not (M_ArmorPanels.IsValid() && M_ArmorPanels->GetHasBlownOffPanelsOnDeath()))
	{
		return;
	}
	for (int32 WingIndex = 0; WingIndex < M_WingStates.Num(); ++WingIndex)
	{
		const int32 PanelIndex = M_Wings[WingIndex].PanelIndex;
		if (PanelIndex != INDEX_NONE)
		{
			SetWingIntact(WingIndex, (HiddenPanelMask & (1 << PanelIndex)) == 0);
		}
	}
	ShareLostPlates();
}

void UFoldingWingRowComponent::ShareLostPlates() const
{
	if (not M_Tank.IsValid())
	{
		return;
	}
	const int32 SharedPlates = FMath::Min(M_WingStates.Num(), FoldingWingRowConstants::MaxSharedPlates);
	int32 LostPlates = 0;
	for (int32 WingIndex = 0; WingIndex < SharedPlates; ++WingIndex)
	{
		LostPlates |= M_WingStates[WingIndex].bIsIntact ? 0 : 1 << WingIndex;
	}
	M_Tank->SetLostPlates(static_cast<uint8>(LostPlates));
}

void UFoldingWingRowComponent::NetCopy_ReadLostPlates()
{
	const int32 SharedPlates = FMath::Min(M_WingStates.Num(), FoldingWingRowConstants::MaxSharedPlates);
	for (int32 WingIndex = 0; M_Tank.IsValid() && WingIndex < SharedPlates; ++WingIndex)
	{
		if (M_Wings[WingIndex].PanelIndex != INDEX_NONE)
		{
			SetWingIntact(WingIndex, not M_Tank->GetIsPlateLost(WingIndex));
		}
	}
}

void UFoldingWingRowComponent::SetWingIntact(const int32 WingIndex, const bool bIsIntact)
{
	FFoldingWingState& State = M_WingStates[WingIndex];
	if (State.bIsIntact == bIsIntact || not IsValid(State.Wing))
	{
		return;
	}
	State.bIsIntact = bIsIntact;
	for (USceneComponent* const Part : {State.Wing.Get(), State.RamBarrel.Get(), State.RamRod.Get()})
	{
		if (IsValid(Part))
		{
			Part->SetVisibility(bIsIntact, true);
		}
	}
	M_OnWingIntactChanged.Broadcast(WingIndex, bIsIntact);
}

void UFoldingWingRowComponent::OnDigInPhaseChanged(const uint8 NewPhase)
{
	constexpr uint8 MovablePhase = 0;
	SetIsOpening(NewPhase != MovablePhase);
}

void UFoldingWingRowComponent::OnModeActiveChanged(const bool bIsModeActive)
{
	if (M_Tank.IsValid())
	{
		// Comes back through OnDeployedPartsChanged, here and on the clients.
		M_Tank->SetDeployedPart(DeployedPartChannels::ModeAbility, bIsModeActive);
	}
}

void UFoldingWingRowComponent::SetDeployed(const bool bIsDeployed)
{
	if (M_Trigger != EFoldingWingTrigger::External || not M_Tank.IsValid())
	{
		return;
	}
	M_Tank->SetDeployedPart(DeployedPartChannels::External, bIsDeployed);
}

void UFoldingWingRowComponent::OnDeployedPartsChanged()
{
	if (not M_Tank.IsValid())
	{
		return;
	}
	const int32 Channel = M_Trigger == EFoldingWingTrigger::ModeAbility
		? DeployedPartChannels::ModeAbility
		: DeployedPartChannels::External;
	SetIsOpening(M_Tank->GetIsPartDeployed(Channel));
}

void UFoldingWingRowComponent::CheckStandingStill()
{
	if (not M_Tank.IsValid())
	{
		return;
	}
	using namespace FoldingWingRowConstants;
	const float SecondsStill = M_StandStill.Update(*M_Tank, StandStillInterval, StandingSpeed);
	if (GetDoesHostShareOpening())
	{
		const bool bWaitsForFoldIn = M_OrderHold.GetIsHolding() || GetIsFoldingIn();
		ShareIsOpening(FoldingWingRules::GetMayBeOpen(
			SecondsStill, M_SecondsStillBeforeOpening, bWaitsForFoldIn, M_Tank->GetActiveCommandID()));
		return;
	}
	SetIsOpening(SecondsStill > 0.f && SecondsStill >= M_SecondsStillBeforeOpening);
}

bool UFoldingWingRowComponent::GetDoesHostShareOpening() const
{
	return bM_FoldsInBeforeDriving && M_Trigger == EFoldingWingTrigger::StandingStill;
}

void UFoldingWingRowComponent::ShareIsOpening(const bool bIsOpening)
{
	if (M_Tank.IsValid() && M_Tank->IsUnitAlive())
	{
		// Comes back through OnDeployedPartsChanged, here and on the clients.
		M_Tank->SetDeployedPart(DeployedPartChannels::External, bIsOpening);
	}
}

bool UFoldingWingRowComponent::FoldInBeforeMovement(const bool bIsOrder)
{
	if (not GetDoesHostShareOpening() || not GetIsLivingHostTank())
	{
		return false;
	}
	// The vehicle is about to move: the time it stood still before that no longer counts.
	M_StandStill.Restart();
	if (GetIsFoldedIn())
	{
		return false;
	}
	ShareIsOpening(false);
	if (bIsOrder)
	{
		HoldOrdersUntilFoldedIn();
	}
	return true;
}

void UFoldingWingRowComponent::SetIsOpening(const bool bIsOpening)
{
	const float NewTargetAlpha = bIsOpening ? 1.f : 0.f;
	if (FMath::IsNearlyEqual(M_TargetAlpha, NewTargetAlpha))
	{
		return;
	}
	M_TargetAlpha = NewTargetAlpha;
	SetComponentTickEnabled(true);
	ApplyFoldedCollision();
	if (bIsOpening && bM_HoldsVehicleInPlace)
	{
		HoldHull();
	}
}

void UFoldingWingRowComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                             FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float SwingSeconds = M_TargetAlpha > M_DeployAlpha ? M_SwingOutSeconds : M_SwingInSeconds;
	M_DeployAlpha = FMath::FInterpConstantTo(M_DeployAlpha, M_TargetAlpha, DeltaTime, 1.f / SwingSeconds);
	if (not FMath::IsNearlyEqual(M_DeployAlpha, M_TargetAlpha))
	{
		ApplyDeployAlpha();
		return;
	}
	M_DeployAlpha = M_TargetAlpha;
	SetComponentTickEnabled(false);
	ApplyDeployAlpha();
	if (GetIsFoldedIn())
	{
		OnFoldedIn();
	}
}

void UFoldingWingRowComponent::ApplyDeployAlpha()
{
	for (int32 WingIndex = 0; WingIndex < M_WingStates.Num(); ++WingIndex)
	{
		const FFoldingWingState& State = M_WingStates[WingIndex];
		if (not IsValid(State.Wing))
		{
			continue;
		}
		const FFoldingWingSettings& Settings = M_Wings[WingIndex];
		const float SwingAlpha = FMath::SmoothStep(
			static_cast<float>(Settings.MoveWindow.X), static_cast<float>(Settings.MoveWindow.Y), M_DeployAlpha);
		// Scaled angles and no slerp: some leaves turn further than half a circle. Lost plates swing along unseen, so
		// a repaired one comes back in the right place.
		const FRotator Swing = Settings.OpenRotation * SwingAlpha;
		State.Wing->SetRelativeRotation(State.FoldedRotation * Swing.Quaternion());
		AimRam(Settings, State);
		UpdateDebrisStart(WingIndex);
	}
	ApplyAnimations();
	ApplyTurretMinPitch();
	ApplyTurretHoldFire();
}

void UFoldingWingRowComponent::ApplyAnimations() const
{
	for (int32 AnimationIndex = 0; AnimationIndex < M_AnimatedMeshes.Num(); ++AnimationIndex)
	{
		USkeletalMeshComponent* const AnimatedMesh = M_AnimatedMeshes[AnimationIndex];
		if (IsValid(AnimatedMesh))
		{
			const float PlayLength = M_Animations[AnimationIndex].OpenAnimation->GetPlayLength();
			AnimatedMesh->SetPosition(M_DeployAlpha * PlayLength, false);
		}
	}
}

void UFoldingWingRowComponent::ApplyFoldedCollision()
{
	const bool bMustBeOff = not GetIsFoldedIn();
	if (M_FoldedCollisionTag.IsNone() || bM_IsFoldedCollisionOff == bMustBeOff || not M_Tank.IsValid())
	{
		return;
	}
	UPrimitiveComponent* const FoldedCollision =
		M_Tank->FindComponentByTag<UPrimitiveComponent>(M_FoldedCollisionTag);
	if (not IsValid(FoldedCollision))
	{
		RTSFunctionLibrary::ReportError("UFoldingWingRowComponent: no collision mesh with tag "
			+ M_FoldedCollisionTag.ToString() + " on " + GetNameSafe(GetOwner()));
		return;
	}
	bM_IsFoldedCollisionOff = bMustBeOff;
	if (bMustBeOff)
	{
		M_FoldedCollisionSetting = FoldedCollision->GetCollisionEnabled();
		FoldedCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}
	FoldedCollision->SetCollisionEnabled(M_FoldedCollisionSetting);
}

void UFoldingWingRowComponent::OnTurretReady()
{
	bM_IsTurretReady = true;
	ApplyTurretMinPitch();
	if (bM_HoldsFireUntilOpen && not IsValid(FindTurret()))
	{
		RTSFunctionLibrary::ReportError("UFoldingWingRowComponent: no turret on a child actor component with tag "
			+ M_TurretTag.ToString() + ", so nothing holds its fire, on " + GetNameSafe(GetOwner()));
	}
	ApplyTurretHoldFire();
}

ACPPTurretsMaster* UFoldingWingRowComponent::FindTurret() const
{
	const UChildActorComponent* const Mount = M_Tank.IsValid() && not M_TurretTag.IsNone()
		? M_Tank->FindComponentByTag<UChildActorComponent>(M_TurretTag) : nullptr;
	return IsValid(Mount) ? Cast<ACPPTurretsMaster>(Mount->GetChildActor()) : nullptr;
}

void UFoldingWingRowComponent::ApplyTurretHoldFire() const
{
	if (not bM_HoldsFireUntilOpen)
	{
		return;
	}
	ACPPTurretsMaster* const Turret = FindTurret();
	if (IsValid(Turret))
	{
		Turret->SetIsHoldingFire(M_DeployAlpha < 1.f);
	}
}

void UFoldingWingRowComponent::ApplyTurretMinPitch() const
{
	if (not bM_IsTurretReady || M_TurretTag.IsNone() || not M_Tank.IsValid())
	{
		return;
	}
	ACPPTurretsMaster* const Turret = FindTurret();
	// The turret goes before the vehicle when it dies.
	if (IsValid(Turret))
	{
		const float MinPitch = FMath::Lerp(M_TurretMinPitchFolded, M_TurretMinPitchOpen, M_DeployAlpha);
		Turret->SetAnimationPitchLimits(MinPitch, FoldingWingRowConstants::FreePitch);
	}
}

void UFoldingWingRowComponent::AimRam(const FFoldingWingSettings& Settings, const FFoldingWingState& State) const
{
	if (not IsValid(State.RamBarrel) || not IsValid(State.RamRod) || not IsValid(GetOwner()))
	{
		return;
	}
	const FVector Anchor = State.RamBarrel->GetComponentLocation();
	const FVector Lug = State.Wing->GetComponentTransform().TransformPosition(Settings.RamLug);
	const FVector VehicleUp = GetOwner()->GetActorUpVector();
	const FVector AlongRam = Lug - Anchor;
	State.RamBarrel->SetWorldRotation(FRotationMatrix::MakeFromXZ(AlongRam, VehicleUp).ToQuat());
	State.RamRod->SetWorldLocationAndRotation(Lug, FRotationMatrix::MakeFromXZ(-AlongRam, VehicleUp).ToQuat());
}

void UFoldingWingRowComponent::UpdateDebrisStart(const int32 WingIndex) const
{
	const int32 PanelIndex = M_Wings[WingIndex].PanelIndex;
	// The panels install a tick after this component; until the first swing the centres of their layout are right.
	const UStaticMeshComponent* const PanelMesh = M_ArmorPanels.IsValid() ? M_ArmorPanels->GetPanelMesh() : nullptr;
	if (PanelIndex == INDEX_NONE || not IsValid(PanelMesh))
	{
		return;
	}
	const FVector WorldCentre =
		M_WingStates[WingIndex].Wing->GetComponentTransform().TransformPosition(M_Wings[WingIndex].PlateCentre);
	M_ArmorPanels->SetPanelCentreOverride(
		PanelIndex, PanelMesh->GetComponentTransform().InverseTransformPosition(WorldCentre));
}

void UFoldingWingRowComponent::OnFoldedIn()
{
	ApplyFoldedCollision();
	ReleaseHull();
	ReleaseOrders();
}

void UFoldingWingRowComponent::HoldHull()
{
	if (not M_Tank.IsValid() || not M_Tank->IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*M_Tank))
	{
		return;
	}
	M_Tank->SetHullHeldByParts(this);
}

void UFoldingWingRowComponent::HoldOrdersUntilFoldedIn()
{
	if (M_Tank.IsValid())
	{
		M_OrderHold.Set(*M_Tank, *this, true);
	}
}

void UFoldingWingRowComponent::ReleaseOrders()
{
	if (GetIsLivingHostTank())
	{
		M_OrderHold.Set(*M_Tank, *this, false);
	}
}

bool UFoldingWingRowComponent::GetIsLivingHostTank() const
{
	return M_Tank.IsValid() && M_Tank->IsUnitAlive() && not FRTSNetRole::GetIsConnectedClient(*M_Tank);
}

void UFoldingWingRowComponent::ReleaseHull()
{
	if (bM_HoldsVehicleInPlace && GetIsLivingHostTank())
	{
		M_Tank->SetHullHeldByParts(nullptr);
	}
}
