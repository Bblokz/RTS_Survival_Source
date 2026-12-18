// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

class UWeaponState;
class AProjectile;

/** @brief Package B resolves infantry weapons and vehicle mounts without a class list in the collector. */
struct FRTSNetWeaponSource
{
	const AActor* Owner = nullptr;
	uint8 Weapon = 0;
	uint16 Revision = 0;
	double RadiusCm = 30000;
	bool bHiddenSoldier = false;
};

/** @brief Call before host camera or visibility gates. An unregistered weapon reader produces no traffic. */
struct FRTSNetEventNotes
{
	using FWeaponReader = FRTSNetWeaponSource (*)(const UWeaponState&);
	static void SetWeaponReader(FWeaponReader Reader);
	static FRTSNetAddress AddressOf(const AActor& Actor);
	/**
	 * @brief Defer owner access until the gameplay type is complete at the hook site.
	 * @param Weapon Read through package B's registered reader.
	 * @param NumRounds Host roll for this trigger, or zero to cancel scheduled rounds.
	 * @param RoundIntervalSeconds Ignored for a single round.
	 * @param AimPoint World point before local dispersion.
	 */
	template<typename TWeapon = UWeaponState>
	static void NoteTraceBurst(const UWeaponState& Weapon, const int32 NumRounds, const float RoundIntervalSeconds,
	                           const FVector& AimPoint)
	{
		const UObject* const Owner = static_cast<const TWeapon&>(Weapon).GetWeaponOwnerObject();
		auto* const Host = FRTSNetHostEvents::Find(IsValid(Owner) ? Owner->GetWorld() : nullptr);
		if (not Host)
		{
			return;
		}
		CollectTraceBurst(*Host, Weapon, NumRounds, RoundIntervalSeconds, AimPoint);
	}

	/**
	 * @brief Pair later impacts with the host's actual launch.
	 * @param Shell Supplies match context.
	 * @param Launch Post-dispersion values including the flight limit.
	 * @return Shot id or zero when no launch was recorded.
	 */
	template<typename TShell = AProjectile>
	static uint16 NoteShellLaunched(const AProjectile& Shell, const FRTSNetShellLaunch& Launch)
	{
		const TShell& Projectile = static_cast<const TShell&>(Shell);
		return NoteShellLaunched(static_cast<const AActor&>(Projectile), Launch);
	}
	static uint16 NoteShellLaunched(const AActor& Shell, const FRTSNetShellLaunch& Launch);
	static void NoteShellImpact(uint16 ShotId, const FRTSNetShellImpact& Impact);
	static void NoteDeath(const AActor& Dying, const FRTSNetDeathLook& Look);
	static void NoteBreak(const AActor& MapActor, uint8 Facet, uint16 NewVersion, TConstArrayView<uint8> Delta);
	static void NoteObjectState(const AActor& Actor, uint8 Facet, TConstArrayView<uint8> WholeState);
	static void NoteDrop(UWorld* World, const FVector& Start, const FVector& Ground, uint8 Ability);
	static void NoteOneShot(ERTSNetOneShot Kind, const AActor* Target, const FVector& Point, uint8 Param);
	static void NoteOneShot(UWorld* World, ERTSNetOneShot Kind, const AActor* Target, const FVector& Point, uint8 Param);
	static void NoteAbilityCast(const FRTSNetAbilityCast& Cast);
	static void NotePlayerNotice(uint8 Player, ERTSNetNoticeKind Kind, uint8 Line, const AActor* Source);
	static void NotePlayerNotice(UWorld* World, uint8 Player, ERTSNetNoticeKind Kind, uint8 Line, const AActor* Source);
	static void NoteGrenadeThrow(const AActor& Thrower, uint16 ThrowId, uint8 Settings, const FVector& Target, float Duration);
	static void NoteGrenadeExplode(const AActor& Grenade, uint16 ThrowId, const FVector& Point);
	static void NoteStrafeVolley(const AActor& Aircraft, uint8 Weapon, const FVector& Aim, int16 Ground, uint16 Seed);
	static void NoteKnockdown(const AActor& Soldier, uint8 Yaw);
	static void NoteCrewEscape(const AActor& Source, const AActor& Squad, uint16 Seed, uint8 Survivors);

	// Standalone follows the original destruction path.
	static void DestroyOrLinger(AActor& Actor)
	{
		if (not FRTSNetRole::GetIsNetworkedMatch(Actor.GetWorld()))
		{
			Actor.Destroy();
			return;
		}
		LingerInMatch(Actor);
	}

private:
	static void LingerInMatch(AActor& Actor);
	static void CollectTraceBurst(FRTSNetHostEvents& Host, const UWeaponState& Weapon, int32 NumRounds,
	                              float RoundIntervalSeconds, const FVector& AimPoint);
};
