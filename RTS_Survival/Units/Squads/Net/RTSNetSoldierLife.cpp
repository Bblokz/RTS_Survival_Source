// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Game/Net/Garrison/RTSGarrison.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Components/ChildActorComponent.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace RTSNetSoldierLife
{
	constexpr uint8 TypeMask = 3;
	constexpr uint8 Blast = 4;
	constexpr uint8 RunOver = 8;
	constexpr uint8 Scream = 16;
	constexpr uint8 CrouchedFlag = 32;
	constexpr uint8 Immediate = 64;
	constexpr uint8 Silent = 128;
	constexpr float SpeedSteps = 4.f;
	constexpr float FractionSteps = 255.f;
}

void UWeaponState::NetCopy_WakePose()
{
	auto* const Gun = Cast<AInfantryWeaponMaster>(GetWeaponOwnerObject());
	if (not IsValid(Gun))
	{
		return;
	}
	Gun->NetCopy_WakePose();
}

void AInfantryWeaponMaster::NetCopy_WakePose()
{
	if (not GetIsSquadUnitOwnerValid())
	{
		return;
	}
	M_OwningSquadUnit->NetCopy_WakePose();
}

void ASquadUnit::NetCopy_CacheWeapon()
{
	M_NetWeapon = GetWeaponState();
	NetCopy_WakePose();
}

UWeaponState* AInfantryWeaponMaster::NetPresentationWeapon() const
{
	return GetIsValidWeaponState() ? WeaponState.Get() : nullptr;
}

UWeaponState* ASquadUnit::NetCopy_WeaponState() const
{
	UWeaponState* const Cached = M_NetWeapon.Get();
	if (Cached)
	{
		return Cached;
	}
	// The host polls this for every live soldier. GetWeapons builds a one-element heap array.
	const auto* const Infantry = GetInfantryWeapon();
	return IsValid(Infantry) ? Infantry->NetPresentationWeapon() : nullptr;
}

uint16 ASquadUnit::NetCopy_WeaponRevision() const
{
	return M_NetWeaponRevision;
}

void ASquadUnit::NetCopy_NoteWeapon()
{
	if (not FRTSPlayerStates::NetworkWorlds || not FRTSNetHostEvents::Find(GetWorld()) || not GetIsValidWeapon())
	{
		return;
	}
	// The roster dictionary only contains soldier classes. Weapon changes are rare, reliable whole facets.
	const FString Path = M_InfantryWeapon->GetClass()->GetPathName();
	const FTCHARToUTF8 Utf8(*Path);
	const TConstArrayView<uint8> Bytes(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	FRTSNetEventNotes::NoteObjectState(*this, uint8(ERTSNetFacet::SoldierWeapon), Bytes);
	++M_NetWeaponRevision;
}

void ASquadUnit::NetCopy_ApplyWeapon(const uint16 Revision, const TConstArrayView<uint8> Bytes)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || Bytes.IsEmpty()
		|| not GetIsValidChildWeaponActor())
	{
		return;
	}
	const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
	const FString Path(Converted.Length(), Converted.Get());
	UClass* const WeaponClass = LoadClass<AInfantryWeaponMaster>(nullptr, *Path);
	if (not IsValid(WeaponClass))
	{
		return;
	}
	if (M_ChildWeaponComp->GetChildActorClass() == WeaponClass && GetIsValidWeapon())
	{
		M_NetWeaponRevision = Revision;
		return;
	}
	if (GetIsValidWeapon() && GetIsValidSecondaryWeapon() && not M_InfantryWeapon->GetWeapons().IsEmpty()
		&& IsValid(M_InfantryWeapon->GetWeapons()[0]))
	{
		// As the host does when the soldier swaps: what he held goes on his back.
		M_SecondaryWeapon->SetupSecondaryWeaponMesh(M_InfantryWeapon->GetWeaponMesh(),
			M_InfantryWeapon->GetWeapons()[0]->GetRawWeaponData().WeaponName, M_InfantryWeapon->GetClass());
	}
	M_ChildWeaponComp->SetChildActorClass(WeaponClass);
	auto* const NewWeapon = Cast<AInfantryWeaponMaster>(M_ChildWeaponComp->GetChildActor());
	if (not IsValid(NewWeapon))
	{
		return;
	}
	M_InfantryWeapon = NewWeapon;
	NewWeapon->SetupOwner(this);
	NewWeapon->SetOwningPlayer(GetOwningPlayer());
	M_NetWeaponRevision = Revision;
	NetCopy_CacheWeapon();
	if (GetHasSquadController())
	{
		GetSquadControllerChecked()->UpdateSquadWeaponIcon();
	}
	if (GetIsValidAnimBpSquadUnit())
	{
		AnimBp_SquadUnit->PlaySwitchWeaponMontage(NewWeapon->GetAimOffsetType());
	}
}

void ASquadUnit::NetCopy_NoteDeath(const ERTSDeathType DeathType, const bool bCrouched) const
{
	using namespace RTSNetSoldierLife;
	FRTSNetDeathLook Look;
	Look.Flags = uint8(DeathType) | (bM_WasRunOver ? RunOver : 0) | (bM_NetMayScream ? Scream : 0)
		| (bCrouched ? CrouchedFlag : 0) | (bM_NoDeathVoiceLineOnDeath ? Silent : 0);
	if (DeathType == ERTSDeathType::Kinetic)
	{
		Look.Flags |= M_DeathHit.bIsBlast ? Blast : 0;
		Look.Flags |= M_RagdollSettings.GetShouldSkipDeathMontage(DeathType, GetMesh()) ? Immediate : 0;
		Look.Yaw = FRotator::CompressAxisToByte(M_DeathHit.PushDirection.Rotation().Yaw);
		// RecordDeathHit and vehicle crush both store planar directions.
		Look.PitchSpeed = uint8(FMath::Clamp(FMath::RoundToInt(M_DeathHit.ThrowSpeedScale * SpeedSteps), 0, 15));
		Look.Damage = uint8(FMath::Clamp(FMath::RoundToInt(M_DeathHit.DamageFraction * FractionSteps), 0, 255));
	}
	FRTSNetEventNotes::NoteDeath(*this, Look);
}

void ASquadUnit::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float /*LateSeconds*/)
{
	using namespace RTSNetSoldierLife;
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive())
	{
		return;
	}
	SetUnitDying();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	const bool bConsumed = (Look.Flags & TypeMask) == uint8(ERTSDeathType::Scavenging);
	bM_WasRunOver = (Look.Flags & RunOver) != 0;
	M_DeathHit.bIsBlast = (Look.Flags & Blast) != 0;
	M_DeathHit.DamageFraction = Look.Damage / FractionSteps;
	M_DeathHit.ThrowSpeedScale = (Look.PitchSpeed & 15) / SpeedSteps;
	M_DeathHit.PushDirection = FRotator(0, FRotator::DecompressAxisFromByte(Look.Yaw), 0).Vector();
	if (bM_WasRunOver)
	{
		if (Look.Flags & Scream)
		{
			RunOver_PlayScream();
		}
		RunOver_SpawnBlood(M_DeathHit.PushDirection);
	}
	if (not bConsumed && (Look.Flags & Silent) == 0)
	{
		DetermineDeathVoiceLine();
	}
	bool bSelected = false;
	EAbilityID Command = EAbilityID::IdIdle;
	if (M_NetVisual.Window)
	{
		const auto Empty = FRTSGarrison::Encode(0, 0);
		FRTSGarrison::Apply(*this, Empty);
	}
	UnitDies_HandleSelectionAndCommand(bSelected, Command);
	if (ASquadController* const Squad = M_SquadController; IsValid(Squad))
	{
		Squad->NetCopy_LeaveRoster(this);
	}
	UnitDies_NotifyAnimInstance();
	UnitDies_DestroyInfantryWeapon();
	M_InfantryWeapon = nullptr;
	UnitDies_CleanupComponents();
	if (bConsumed)
	{
		SetActorHiddenInGame(true);
		UnitDies_ScheduleDestruction();
		return;
	}
	if ((Look.Flags & Immediate) && UnitDies_GetFitsRagdollBudget())
	{
		UnitDies_OnDeathMontageFinished();
		return;
	}
	UnitDies_StartDeathSequence((Look.Flags & CrouchedFlag) != 0);
}

void ASquadUnit::UnitDies_EndActor()
{
	if (FRTSNetRole::GetIsConnectedClient(*this) && FRTSNetClientDeaths::IsPlaying(*this))
	{
		FRTSNetClientDeaths::EndActor(*this);
		return;
	}
	Destroy();
}
