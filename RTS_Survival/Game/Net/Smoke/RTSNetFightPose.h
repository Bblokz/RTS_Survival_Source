// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "CoreMinimal.h"

class AActor;
class ASquadUnit;
struct FRTSNetEvent;

namespace RTSNetFightPose
{
	enum class EWriter : uint8
	{
		Initial,
		EnterCover,
		Peek,
		ReturnCover,
		CancelCover,
		ExitFallback,
		StopAll,
		ExitComplete,
		ReturnFallback,
		ExitUnavailable,
		NetClear,
		IdleCrouch,
		WalkStand,
		NetStance,
		CrewStart,
		CrewTransition,
		CrewClear,
		CrewEnd,
		CrewLoopEnd,
		CrewReload,
		CrewReloadEnd,
		Reload,
		WeaponEnd,
		FireSingle,
		FireBurst,
		Throw,
		March,
		MarchEnd,
		Parachute,
		ParachuteEnd,
		Heal,
		Shovel,
		Weld,
		Aim,
		StopAim,
		Activity,
		Knock,
		Seat,
		Loop,
		Trigger,
		StopFire,
		BurstEnd,
		ReloadStop,
		ReloadDone,
		Rebuild,
		DeathHold
	};

	extern bool bTracing;
	extern double RenderTime;
	void Reset();
	void Weapon(const UObject* Source, EWriter Writer);
	void ReadWeapon(const ASquadUnit& Soldier, const UObject* Source);
	void Write(const AActor* Owner, EWriter Writer);
	void Sent(const FRTSNetEvent& Event, uint32 Stamp);
	void Applied(const ASquadUnit& Soldier, uint64 Key, uint32 Stamp);
	void Decide(const ASquadUnit& Soldier, const TCHAR* Decision);
	void Observe(const ASquadUnit& Soldier);
	FString Describe(const ASquadUnit& Soldier);
	uint32 LastChangeMs(uint64 SoldierKey);
	void DumpHistory();
}

#define RTS_FIGHT_WRITE(Owner, Id) do { if (RTSNetFightPose::bTracing) { RTSNetFightPose::Write(Owner, RTSNetFightPose::EWriter::Id); } } while (false)
#define RTS_FIGHT_WEAPON(Id) do { if (RTSNetFightPose::bTracing) { RTSNetFightPose::Weapon(this, RTSNetFightPose::EWriter::Id); } } while (false)
#define RTS_FIGHT_DECIDE(Id) do { if (RTSNetFightPose::bTracing) { RTSNetFightPose::Decide(Puppet, Id); } } while (false)
#else
#define RTS_FIGHT_WRITE(Owner, Id)
#define RTS_FIGHT_DECIDE(Id)
#define RTS_FIGHT_WEAPON(Id)
#endif

// Animation writers also invalidate the connected puppet in builds without tracing.
#define RTS_NET_WEAPON_WRITE(Id) do { if (bM_NetClient) { NetCopy_WakePose(); } RTS_FIGHT_WEAPON(Id); } while (false)
#define RTS_SOLDIER_ANIM_DIRTY() do { if (bM_NetAnimClient) { bM_NetPoseDirty = true; } } while (false)
#define RTS_SOLDIER_ANIM_WRITE(Id) do { RTS_SOLDIER_ANIM_DIRTY(); RTS_FIGHT_WRITE(GetOwningActor(), Id); } while (false)
