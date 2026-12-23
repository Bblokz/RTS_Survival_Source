// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Animation/AnimMontage.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Scavenging/ScavengerComponent/ScavengerComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionAbilityComponent.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace RTSNetInfantry
{
	using FState = FRTSNetSoldierState;
	using EActivity = ERTSNetInfantryActivity;
	using EPose = ESquadIdleAnimationPose;
	constexpr uint8 Side = 128;
	constexpr uint8 RoleMask = FState::RoleMask;
	constexpr uint8 Transition = FState::Transition;
	constexpr uint8 FirstGun = uint8(ESquadSubtype::Squad_Ger_PaK38);
	constexpr uint8 UseSquadSubtype = 15;

	EPose Protected(const EPose Pose)
	{
		switch (Pose)
		{
		case EPose::StandingPeekLeft:
			return EPose::StandingCoverLeft;
		case EPose::StandingPeekRight:
			return EPose::StandingCoverRight;
		case EPose::TrenchPeek:
			return EPose::TrenchCover;
		default:
			return Pose;
		}
	}
}

void ASquadUnit::NetCopy_ReadActivity(FRTSNetSoldierState& State) const
{
	using namespace RTSNetInfantry;
	const auto& Anim = *AnimBp_SquadUnit;
	const AActor* const Carrier = GetAttachParentActor();
	const UCargo* const Cargo = IsValid(Carrier) ? Carrier->FindComponentByClass<UCargo>() : nullptr;
	const int32 Seat = Cargo ? Cargo->NetCopy_SeatIndex(GetAttachParentSocketName()) : INDEX_NONE;
	if (Seat >= 0 && Seat <= MAX_uint8)
	{
		State.Activity = EActivity::Seated;
		State.Extra = uint8(Seat);
		return;
	}
	const auto* const Position = Cast<ARTSTrenchModification>(GetOperatedEmplacement());
	if (IsValid(Position) && Position->NetCopy_GetIsOperatorActive())
	{
		State.Activity = EActivity::OnGun;
		return;
	}
	const auto& Crew = Anim.M_TeamWeaponCrewAnimRuntime;
	if (Crew.bM_IsActive || Crew.bM_IsTransitionPlaying)
	{
		const uint8 Subtype = uint8(Crew.M_TeamWeaponSquadSubtype) - FirstGun;
		const auto* const Team = Crew.bM_IsTransitionPlaying ? Cast<ATeamWeaponController>(GetSquadControllerChecked()) : nullptr;
		const bool bPacking = Team && Team->GetTeamWeaponState() == ETeamWeaponState::Packing;
		const uint8 CrewRoleCode = Crew.bM_IsTransitionPlaying ? Transition + uint8(bPacking) : uint8(Crew.M_CrewRole);
		State.Activity = EActivity::CrewLoop;
		const UAnimMontage* const React = Crew.M_ActiveEntry.Montage;
		if (Crew.bM_IsReactPlaying && IsValid(React) && Anim.Montage_IsPlaying(React))
		{
			const float Rate = FMath::Max(Anim.Montage_GetPlayRate(React) * React->RateScale, KINDA_SMALL_NUMBER);
			const float Seconds = (React->GetPlayLength() - Anim.Montage_GetPosition(React)) / Rate;
			State.Flags |= FState::Reload;
			State.ReloadTicks = uint8(FMath::Clamp(FMath::RoundToInt(Seconds * FState::ReloadUnits), 1, 255));
		}
		State.Extra = CrewRoleCode | (FMath::Min(Subtype, UseSquadSubtype) << 3) | (Crew.bM_IsOnWeaponRightSide ? Side : 0);
		return;
	}
	if (bM_NetThrowing)
	{
		State.Activity = EActivity::Throwing;
	}
	else if (Anim.GetMedicHealStance() != ESquadMedicHealStance::None)
	{
		State.Activity = Anim.GetMedicHealStance() == ESquadMedicHealStance::Crouch
			? EActivity::MedicCrouch : EActivity::MedicStand;
	}
	else if (Anim.M_ActiveParachuteMontage)
	{
		State.Activity = EActivity::Parachute;
	}
	else if (Anim.bM_MarchAnimationRequested)
	{
		State.Activity = EActivity::March;
	}
	else if (Anim.GetIsCoverSprayPlaying())
	{
		State.Activity = Anim.M_WantedSprayStance == ESquadCoverSprayStance::Standing
			? EActivity::SprayStanding : EActivity::SprayCrouched;
	}
	else if (Anim.GetIsShovellingMontagePlaying())
	{
		State.Activity = EActivity::Shovel;
		NetCopy_ReadTool(State);
	}
	else if (Anim.AimPositionMontages.Welding && Anim.Montage_IsPlaying(Anim.AimPositionMontages.Welding))
	{
		State.Activity = M_ScavengeEquipmentMesh ? EActivity::Scavenge : EActivity::Weld;
		if (State.Activity == EActivity::Weld)
		{
			NetCopy_ReadTool(State);
		}
	}
}

void ASquadUnit::NetCopy_ReadTool(FRTSNetSoldierState& State) const
{
	const int32 Tool = UFieldConstructionAbilityComponent::Net_FindTool(*this);
	if (Tool >= 0 && Tool <= MAX_uint8)
	{
		State.Activity = ERTSNetInfantryActivity::Construct;
		State.Extra = static_cast<uint8>(Tool);
	}
}

void ASquadUnit::NetCopy_SetTool(const int32 Tool)
{
	if (M_NetVisual.ToolIndex != INDEX_NONE && M_NetVisual.ToolIndex != Tool)
	{
		if (auto* const Old = UFieldConstructionAbilityComponent::Net_GetByIndex(*this, M_NetVisual.ToolIndex))
		{
			Old->NetCopy_TakeTool(*this);
		}
		constexpr float BlendOut = 0.1f;
		const auto& Montages = AnimBp_SquadUnit->AimPositionMontages;
		for (const UAnimMontage* const Montage : {ToRawPtr(Montages.Shovelling), ToRawPtr(Montages.Welding)})
		{
			if (IsValid(Montage))
			{
				AnimBp_SquadUnit->Montage_Stop(BlendOut, Montage);
			}
		}
	}
	M_NetVisual.ToolIndex = Tool;
	if (auto* const Next = Tool == INDEX_NONE ? nullptr : UFieldConstructionAbilityComponent::Net_GetByIndex(*this, Tool))
	{
		Next->NetCopy_StartWork(*this);
	}
}

int32 ASquadUnit::NetCopy_ReadCombatState(uint8 Out[5], const bool bPresentationTarget) const
{
	using namespace RTSNetInfantry;
	const auto* const Anim = GetAnimBP_SquadUnit();
	if (not IsValid(Anim) || not Out)
	{
		return 0;
	}
	FState State;
	State.Flags = uint8(Anim->GetAimPosition());
	State.Flags |= GetIsSuppressed() ? FState::Suppressed : 0;
	State.Flags |= bM_NetKnocked ? FState::Knocked : 0;
	// Expose/return commit the idle pose at montage end. Start the remote clip
	// with the host's transition, not a second full montage duration later.
	State.Pose = bPresentationTarget && Anim->GetIsCoverTransitionMontageActive()
		? FRTSNetSoldierPresentation::CoverDestination(*Anim) : uint8(Anim->GetIdleAnimationPose());
	if (Anim->bAimToTarget)
	{
		State.Flags |= FState::Aim;
		State.Yaw = FRotator::CompressAxisToByte(Anim->AimOffsetAngle);
	}
	NetCopy_ReadActivity(State);
	const UWeaponState* const Weapon = NetCopy_WeaponState();
#if RTS_WITH_MAP_TESTS
	if (RTSNetFightPose::bTracing)
	{
		RTSNetFightPose::ReadWeapon(*this, Weapon);
	}
#endif
	if (not IsValid(Weapon))
	{
		return State.Pack(Out);
	}
	if (State.Activity != EActivity::CrewLoop && Weapon->GetIsReloading())
	{
		State.Flags |= FState::Reload;
		State.ReloadTicks = uint8(FMath::Clamp(FMath::RoundToInt(Weapon->GetReloadSecondsLeft() * FState::ReloadUnits), 1, 255));
	}
	if (Weapon->NetCopy_IsLoopFiring())
	{
		State.Flags |= FState::Loop;
	}
	return State.Pack(Out);
}

void USquadUnitAnimInstance::NetCopy_SetPose(const ESquadIdleAnimationPose Pose, const bool bLate)
{
	using namespace RTSNetInfantry;
	if (Pose == IdleAnimationPose && not GetIsCoverTransitionMontageActive())
	{
		return;
	}
	ForceCompleteCoverTransition();
	if (Pose == IdleAnimationPose)
	{
		return;
	}
	if (Pose == EPose::Regular)
	{
		if (not ExitCover())
		{
			ClearCoverAnimationRuntime();
			RTS_SOLDIER_ANIM_WRITE(NetClear);
		}
	}
	else if (GetIsPeekPose(IdleAnimationPose) && Protected(IdleAnimationPose) == Pose)
	{
		ReturnToStandingCover();
	}
	else
	{
		// The last movement sample can still have velocity when the first cover sample arrives.
		MovementState = ESquadMovementAnimState::Idle;
		if (IdleAnimationPose != Protected(Pose))
		{
			EnterCover(Protected(Pose), bLate || GetIsPeekPose(Pose));
		}
		if (GetIsPeekPose(Pose))
		{
			StartStandingCoverPeek();
		}
	}
	if (bLate)
	{
		// Exposed to Regular can chain a return into a second exit clip.
		ForceCompleteCoverTransition();
		ForceCompleteCoverTransition();
	}
}

void USquadUnitAnimInstance::NetCopy_SetStance(const ESquadAimPosition Stance)
{
	if (GetAimPosition() == Stance || GetIsCoverTransitionMontageActive())
	{
		return;
	}
	AimOffsets.UpdateAOForNewAimPosition(Stance);
	RTS_SOLDIER_ANIM_WRITE(NetStance);
	if (GetIsCoverAnimationActive() || GetIsTeamWeaponCrewAnimationActive() || GetAimPosition() == ESquadAimPosition::Prone)
	{
		AimPositionMontages.AimPosition = Stance;
		return;
	}
	UAnimMontage* Montage = nullptr;
	if (Stance == ESquadAimPosition::Crouch)
	{
		Montage = AimPositionMontages.GetToCrouchAimPositionMontage(AimOffsets.M_AimOffsetType);
	}
	else if (Stance == ESquadAimPosition::Standing)
	{
		Montage = AimPositionMontages.GetToStandingAimPositionMontage(AimOffsets.M_AimOffsetType);
	}
	AimPositionMontages.AimPosition = Stance;
	if (IsValid(Montage))
	{
		StartMontage(Montage, false);
	}
}

void ASquadUnit::NetCopy_StartCrew(const uint8 Extra)
{
	using namespace RTSNetInfantry;
	const uint8 Index = (Extra >> 3) & UseSquadSubtype;
	const bool bNeedsTeam = Index == UseSquadSubtype || (Extra & RoleMask) >= Transition;
	const auto* const Team = bNeedsTeam ? Cast<ATeamWeaponController>(GetSquadControllerChecked()) : nullptr;
	const ESquadSubtype Subtype = Index == UseSquadSubtype && Team
		? Team->NetCopy_CrewSubtype() : ESquadSubtype(FirstGun + Index);
	const uint8 CrewRoleCode = Extra & RoleMask;
	if (CrewRoleCode < Transition)
	{
		AnimBp_SquadUnit->StartTeamWeaponCrewAnimation(ECrewPositionType(CrewRoleCode), Subtype, (Extra & Side) != 0);
		return;
	}
	if (not Team)
	{
		return;
	}
	const ATeamWeapon* const Gun = Team->GetControlledTeamWeaponNoReport();
	const bool bPack = CrewRoleCode > Transition;
	if (IsValid(Gun))
	{
		AnimBp_SquadUnit->PlayTeamWeaponCrewTransition(bPack ? ETeamWeaponCrewTransition::Pack :
			ETeamWeaponCrewTransition::Deploy, Subtype, Gun->GetCrewRoleNearestTo(GetActorLocation()),
			(Extra & Side) != 0, Gun->GetDeploymentTime());
	}
}

void ASquadUnit::NetCopy_StartMarch()
{
	const auto* const Team = Cast<ATeamWeaponController>(GetSquadControllerChecked());
	const ATeamWeapon* const Gun = Team ? Team->GetControlledTeamWeaponNoReport() : nullptr;
	if (IsValid(Gun) && Gun->GetIsCarriedByCrew())
	{
		const auto& Carry = Gun->GetCarrySettings();
		AnimBp_SquadUnit->StartMarchAnimation(Carry.CarryWalkMontage, Carry.CarryWalkNaturalSpeed);
		return;
	}
	AnimBp_SquadUnit->StartMarchAnimation();
}

void ASquadUnit::NetCopy_SetParachute(const TConstArrayView<uint8> Bytes)
{
	if (Bytes.IsEmpty() || not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
	const FString Told(Converted.Length(), Converted.Get());
	FString MontageText = Told;
	FString CanopyText;
	Told.Split(TEXT("\n"), &MontageText, &CanopyText);
	const FSoftObjectPath ParachutePath(MontageText);
	const FSoftObjectPath CanopyPath(CanopyText);
	if (not ParachutePath.IsValid() || (M_NetVisual.Parachute == ParachutePath && M_NetVisual.Canopy == CanopyPath))
	{
		return;
	}
	M_NetVisual.Parachute = ParachutePath;
	M_NetVisual.Canopy = CanopyPath;
	M_NetVisual.bAttemptedDescent = false;
	M_NetVisual.bDirty = true;
	M_NetVisual.Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		CanopyPath.IsValid() ? TArray<FSoftObjectPath>{ParachutePath, CanopyPath} : TArray<FSoftObjectPath>{ParachutePath},
		FStreamableDelegate::CreateWeakLambda(this, [this, ParachutePath]()
		{
			if (M_NetVisual.Parachute == ParachutePath)
			{
				M_NetVisual.bDirty = true;
			}
		}));
}

void ASquadUnit::NetCopy_ShowCanopy(const bool bShow)
{
	if (auto* const Old = M_NetVisual.CanopyShown.Get())
	{
		Old->DestroyComponent();
		M_NetVisual.CanopyShown = nullptr;
	}
	auto* const CanopyMesh = bShow ? Cast<UStaticMesh>(M_NetVisual.Canopy.ResolveObject()) : nullptr;
	if (not IsValid(CanopyMesh) || not IsValid(GetMesh()))
	{
		return;
	}
	auto* const Canopy = NewObject<UStaticMeshComponent>(this);
	Canopy->SetStaticMesh(CanopyMesh);
	Canopy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Canopy->SetCanEverAffectNavigation(false);
	Canopy->SetupAttachment(GetMesh());
	Canopy->RegisterComponent();
	M_NetVisual.CanopyShown = Canopy;
}

void ASquadUnit::NetCopy_ChangeEquipment(const ERTSNetInfantryActivity Old, const ERTSNetInfantryActivity Next)
{
	using namespace RTSNetInfantry;
	if (Old == EActivity::Parachute && Next != EActivity::Parachute)
	{
		AnimBp_SquadUnit->StopParachuteDescentAnimation();
		NetCopy_ShowCanopy(false);
	}
	if (Next == EActivity::Parachute && not M_NetVisual.bAttemptedDescent)
	{
		if (auto* const Montage = Cast<UAnimMontage>(M_NetVisual.Parachute.ResolveObject()))
		{
			M_NetVisual.bAttemptedDescent = true;
			AnimBp_SquadUnit->StartParachuteDescentAnimation(Montage);
			NetCopy_ShowCanopy(true);
		}
	}
	if (Old == EActivity::Scavenge)
	{
		if (auto* const Effect = M_ScavengeEquipmentEffect.Get())
		{
			Effect->DestroyComponent();
		}
		if (auto* const EquipmentMesh = M_ScavengeEquipmentMesh.Get())
		{
			EquipmentMesh->DestroyComponent();
		}
		M_ScavengeEquipmentEffect = nullptr;
		M_ScavengeEquipmentMesh = nullptr;
	}
	if (Next == EActivity::Scavenge && not M_ScavengeEquipmentMesh && GetHasValidScavengerComp())
	{
		const auto& Gear = *M_ScavengerComponent;
		OnScavengeStart_SetupScavengeEquipmentMesh(Gear.ScavengeEquipment, Gear.ScavengeSocketName,
			Gear.ScavengeEffect, Gear.ScavengeEffectSocketName);
	}
}

void ASquadUnit::NetCopy_ApplyActivity(const ERTSNetInfantryActivity Old, const FRTSNetSoldierState& State)
{
	using namespace RTSNetInfantry;
	auto& Anim = *AnimBp_SquadUnit;
	NetCopy_ChangeEquipment(Old, State.Activity);
	if (State.Activity != EActivity::Construct)
	{
		// Before the next activity starts: both can use the same montage.
		NetCopy_SetTool(INDEX_NONE);
	}
	RTS_FIGHT_WRITE(this, Activity);
	bM_NetThrowing = State.Activity == EActivity::Throwing;
	if ((Old == EActivity::OnGun) != (State.Activity == EActivity::OnGun))
	{
		// Without his gun here yet this stays false, and the activity is tried again.
		const bool bOnGun = ARTSTrenchModification::NetCopy_ShowOperator(*this, State.Activity == EActivity::OnGun);
		M_NetVisual.bOnGun = bOnGun;
		if (IsValid(M_InfantryWeapon))
		{
			// His hands are on the gun.
			M_InfantryWeapon->SetActorHiddenInGame(bOnGun);
		}
	}
	if (Old == EActivity::Seated)
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
	if (Old == EActivity::March)
	{
		Anim.StopMarchAnimation();
	}
	if (Old == EActivity::CrewLoop)
	{
		Anim.StopTeamWeaponCrewAnimation();
		Anim.StopTeamWeaponCrewTransition();
	}
	if (Old == EActivity::Weld || Old == EActivity::Scavenge || Old == EActivity::Shovel)
	{
		constexpr float BlendOut = 0.1f;
		UAnimMontage* const Montage = Old == EActivity::Shovel ? Anim.AimPositionMontages.Shovelling : Anim.AimPositionMontages.Welding;
		if (IsValid(Montage))
		{
			Anim.Montage_Stop(BlendOut, Montage);
		}
	}
	if (Old == EActivity::Weld || State.Activity == EActivity::Weld)
	{
		if (auto* const Repair = FindComponentByClass<URepairComponent>())
		{
			Repair->NetCopy_ShowRepairLook(State.Activity == EActivity::Weld);
		}
	}
	const auto Spray = State.Activity == EActivity::SprayStanding ? ESquadCoverSprayStance::Standing :
		State.Activity == EActivity::SprayCrouched ? ESquadCoverSprayStance::Crouch : ESquadCoverSprayStance::None;
	Anim.SetCoverSpray(Spray);
	const auto Stance = State.Activity == EActivity::MedicCrouch ? ESquadMedicHealStance::Crouch :
		State.Activity == EActivity::MedicStand ? ESquadMedicHealStance::Standing : ESquadMedicHealStance::None;
	Anim.SetMedicHeal(Stance);
	switch (State.Activity)
	{
	case EActivity::CrewLoop:
		NetCopy_StartCrew(State.Extra);
		break;
	case EActivity::March:
		NetCopy_StartMarch();
		break;
	case EActivity::Shovel:
		Anim.PlayShovellingMontage();
		break;
	case EActivity::Construct:
		NetCopy_SetTool(State.Extra);
		break;
	case EActivity::Weld:
	case EActivity::Scavenge:
		Anim.PlayWeldingMontage();
		break;
	default:
		break;
	}
}

void ASquadUnit::NetCopy_ApplyCombatState(const uint8* Bytes, const int32 Size, const float LateSeconds)
{
	FRTSNetSoldierTarget Received;
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive()
		|| not Bytes || Size <= 0 || not Received.Unpack(MakeArrayView(Bytes, Size)))
	{
		return;
	}
	// The roster, animation instance and weapon can become ready on different frames.
	Received.SampleSeconds = GetWorld()->GetTimeSeconds() - LateSeconds;
	const auto* const Event = FRTSNetSoldierStateFns::Applying;
	Received.StampMs = Event ? Event->StampMs : 0;
	M_NetVisual.bDirty = true;
	if (Received.Activity != M_NetCombat.Activity)
	{
		M_NetVisual.bAttemptedDescent = false;
	}
#if RTS_WITH_MAP_TESTS
	constexpr double LoadTraceStartSeconds = 210.;
	if (Event && FRTSNetSmokeFight::RenderStamp() >= LoadTraceStartSeconds && FRTSNetSmokeFight::LoadDrive())
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE SETTLE_APPLY key=%llu stamp_ms=%u late=%.4f combat=%s"),
			Event->Address.Key(), Event->StampMs, LateSeconds, *BytesToHex(Bytes, Size));
	}
	if (Event && RTSNetFightPose::bTracing)
	{
		Received.TraceKey = Event->Address.Key();
		Received.TraceStamp = Event->StampMs;
		RTSNetFightPose::Applied(*this, Received.TraceKey, Received.TraceStamp);
	}
#endif
	M_NetCombat = Received;
}

void USquadUnitAnimInstance::NativeBeginPlay()
{
	Super::NativeBeginPlay();
	if ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld())) && FRTSNetHostEvents::Enabled(GetWorld()))
	{
		NetCopy_EnablePoseTracking();
	}
}

void USquadUnitAnimInstance::NetCopy_EnablePoseTracking()
{
	bM_NetAnimClient = true;
	bM_NetPoseDirty = true;
	OnMontageStarted.AddUniqueDynamic(this, &USquadUnitAnimInstance::NetCopy_MontageStarted);
	OnMontageEnded.AddUniqueDynamic(this, &USquadUnitAnimInstance::NetCopy_MontageEnded);
}

void USquadUnitAnimInstance::NetCopy_MontageStarted(UAnimMontage*)
{
	bM_NetPoseDirty = true;
}

void USquadUnitAnimInstance::NetCopy_MontageEnded(UAnimMontage*, bool)
{
	bM_NetPoseDirty = true;
}

bool ASquadUnit::NetCopy_BeginPoseLook(const uint32 Stamp)
{
	return FRTSNetRole::GetIsConnectedClient(*this) && Stamp >= M_NetCombat.StampMs
		&& M_NetVisual.BeginLook(Stamp, GetWorld()->GetTimeSeconds());
}

void ASquadUnit::NetCopy_SetThrowing(const bool bThrowing)
{
	if (bM_NetThrowing != bThrowing)
	{
		M_NetVisual.bDirty = bM_IsHostDrivenPuppet;
		RTS_FIGHT_WRITE(this, Throw);
	}
	bM_NetThrowing = bThrowing;
}

void ASquadUnit::NetCopy_SetKnocked(const bool bKnocked)
{
	if (bM_NetKnocked != bKnocked)
	{
		M_NetVisual.bDirty = bM_IsHostDrivenPuppet;
		RTS_FIGHT_WRITE(this, Knock);
	}
	bM_NetKnocked = bKnocked;
}
