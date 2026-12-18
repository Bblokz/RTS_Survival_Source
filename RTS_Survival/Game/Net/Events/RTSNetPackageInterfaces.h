// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSNetEventPlayers.h"

class UWeaponStateProjectile;

// Package-side method contracts. These are plain C++ defaults, with no reflected members or required base changes.
// A package can inherit the relevant contract or bind methods with these signatures through its registration file.

/** @brief A reads these values from a soldier and applies them to the drawn puppet. */
struct IRTSNetSoldierPresentation
{
	virtual ~IRTSNetSoldierPresentation() = default;
	virtual int32 NetCopy_ReadCombatState(uint8 Out[5]) const
	{
		return 0;
	}
	virtual void NetCopy_ApplyCombatState(const uint8*, int32, float)
	{
	}
};

/** @brief A supplies the squad Mode field through the shared Look table. */
struct IRTSNetSquadPresentation
{
	virtual ~IRTSNetSquadPresentation() = default;
	virtual uint8 NetCopy_ReadSquadMode() const
	{
		return 0;
	}
	virtual void NetCopy_ApplySquadMode(uint8)
	{
	}
};

/** @brief B plays a host burst without starting local fire decisions. A reads reload state for its combat poll. */
struct IRTSNetWeaponPresentation
{
	virtual ~IRTSNetWeaponPresentation() = default;
	virtual void NetCopy_PlayBurst(int32 NumRounds, float Interval, const FVector& AimPoint, float Late)
	{
	}
	virtual void NetCopy_SetLoopFiring(bool bFiring, const FVector& AimPoint)
	{
	}
	virtual bool GetIsReloading() const
	{
		return false;
	}
	virtual float GetReloadSecondsLeft() const
	{
		return 0;
	}
};

/** @brief B binds the turret and hull implementations through FRTSNetMountAimFns. */
struct IRTSNetMountPresentation
{
	virtual ~IRTSNetMountPresentation() = default;
	virtual int32 NetCopy_ReadAim(TArrayView<uint8>) const
	{
		return 0;
	}
	virtual void NetCopy_ApplyAim(TConstArrayView<uint8>, float)
	{
	}
};

/** @brief B uses these entry points for the projectile, bomb and ICBM players. */
struct IRTSNetProjectilePresentation
{
	virtual ~IRTSNetProjectilePresentation() = default;
	virtual void NetCopy_Launch(const FRTSNetShellLaunch&, UWeaponStateProjectile*, float)
	{
	}
	virtual void NetCopy_Impact(const FRTSNetShellImpact&, float)
	{
	}
};

/** @brief B supplies the version and packed module values for C's Look reader. */
struct IRTSNetModuleReader
{
	virtual ~IRTSNetModuleReader() = default;
	virtual uint32 GetModuleChangeCounter() const
	{
		return 0;
	}
	virtual int32 NetCopy_ReadModules(TArrayView<uint8>) const
	{
		return 0;
	}
};

/** @brief C supplies this for A's repair activity transitions. */
struct IRTSNetRepairPresentation
{
	virtual ~IRTSNetRepairPresentation() = default;
	virtual void NetCopy_ShowRepairLook(bool)
	{
	}
};
