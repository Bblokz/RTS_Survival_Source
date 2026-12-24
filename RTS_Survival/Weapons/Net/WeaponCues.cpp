// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Net/WeaponCues.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Weapons/SniperWeapon/WeaponStateSniper.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "TimerManager.h"

namespace RTSWeaponCuesPrivate
{
	constexpr float MillisecondsPerSecond = 1000.f;

	bool GetIsInBlueprint(const UObject& Object, const TCHAR* Event)
	{
		return Object.GetClass()->IsFunctionImplementedInScript(FName(Event));
	}

	/** @brief Most tank turrets show nothing when they reload, and a tank reloads after every shot. */
	bool GetIsReloadShown(const UObject& Gun)
	{
		if (const auto* const Turret = Cast<ACPPTurretsMaster>(&Gun))
		{
			// A crewed gun or a trench gunner is the turret's owner and plays the reload itself.
			const UObject* const Owner = Turret->NetCopy_GetOwner();
			return (IsValid(Owner) && not Owner->IsA<ATankMaster>())
				|| GetIsInBlueprint(Gun, TEXT("ReloadWeapon")) || GetIsInBlueprint(Gun, TEXT("BP_OnReloadFinished"));
		}
		return Gun.IsA<AStandaloneTurret>() && (GetIsInBlueprint(Gun, TEXT("BP_ReloadWeapon"))
			|| GetIsInBlueprint(Gun, TEXT("BP_OnReloadFinished")));
	}

	const bool Registered = []
	{
		for (const ERTSNetCue Kind : {ERTSNetCue::WeaponReload, ERTSNetCue::WeaponCharge, ERTSNetCue::SniperAim})
		{
			FRTSNetCues::Register(Kind, UWeaponState::NetCopy_PlayCue);
		}
		return true;
	}();
}

void FRTSWeaponCues::Note(const UWeaponState& Weapon, const ERTSNetCue Kind, const int32 Milliseconds,
                          const TOptional<FVector>& Point)
{
	const FRTSNetWeaponSource Source = RTSWeaponReplay::Source(Weapon);
	if (not IsValid(Source.Owner))
	{
		return;
	}
	FRTSNetCue Cue;
	Cue.Kind = Kind;
	Cue.Param = Source.Weapon;
	Cue.Amount = Milliseconds;
	Cue.Point = Point;
	constexpr bool bMayGetLost = true;
	FRTSNetCues::Note(*Source.Owner, Cue, ERTSNetCueAudience::Seers, bMayGetLost);
}

void FRTSWeaponCues::NoteReload(const UWeaponState& Weapon, const float ReloadSeconds)
{
	const UObject* const Gun = Weapon.GetWeaponOwnerObject();
	if (not IsValid(Gun) || (not Weapon.IsA<URailgunWeaponState>() && not RTSWeaponCuesPrivate::GetIsReloadShown(*Gun)))
	{
		return;
	}
	Note(Weapon, ERTSNetCue::WeaponReload,
	     FMath::RoundToInt(ReloadSeconds * RTSWeaponCuesPrivate::MillisecondsPerSecond));
}

void UWeaponState::NetCopy_PlayCue(const FRTSNetCuePlayArgs& Args)
{
	auto* const Weapon = RTSWeaponReplay::Weapon(Args.Target, Args.Cue.Param);
	if (Args.bEndStateOnly || not IsValid(Weapon) || not Weapon->bM_NetClient)
	{
		return;
	}
	const float Seconds = Args.Cue.Amount / RTSWeaponCuesPrivate::MillisecondsPerSecond;
	switch (Args.Cue.Kind)
	{
	case ERTSNetCue::WeaponReload:
		return Weapon->NetCopy_Reload(Seconds - Args.LateSeconds);
	case ERTSNetCue::WeaponCharge:
		if (auto* const Railgun = Cast<URailgunWeaponState>(Weapon))
		{
			Railgun->NetCopy_Charge(Seconds > 0.f);
		}
		return;
	case ERTSNetCue::SniperAim:
		if (auto* const Sniper = Cast<UWeaponStateSniper>(Weapon))
		{
			Sniper->NetCopy_Aim(Args.Cue.Point.Get(FVector::ZeroVector));
		}
		return;
	default:
		return;
	}
}

void UWeaponState::NetCopy_Reload(const float Seconds)
{
	if (not IsValid(World) || not IsValid(WeaponOwner.GetObject()) || Seconds <= 0.f)
	{
		return;
	}
	// The host sends the reload pose of soldiers with the rest of what they do.
	const bool bIsSoldier = WeaponOwner.GetObject()->IsA<AInfantryWeaponMaster>();
	if (not bIsSoldier)
	{
		WeaponOwner->OnReloadStart(WeaponIndex, Seconds);
	}
	World->GetTimerManager().SetTimer(M_NetReload, FTimerDelegate::CreateWeakLambda(this, [this, bIsSoldier]
	{
		if (not IsValid(WeaponOwner.GetObject()))
		{
			return;
		}
		if (not bIsSoldier)
		{
			WeaponOwner->OnReloadFinished(WeaponIndex);
		}
		if (IsA<URailgunWeaponState>())
		{
			// Other weapons refill racks here, and those follow the host's own count.
			OnReloadFinished_PostReload();
		}
	}), Seconds, false);
}
