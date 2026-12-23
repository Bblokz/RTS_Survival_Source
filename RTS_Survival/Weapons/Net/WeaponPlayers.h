// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"

class UGlobalAbility;
class ALandscapeProxy;
struct FRTSGroundFireSettings;

namespace RTSWeaponReplay
{
	constexpr uint8 CourseFlag = 64;
	constexpr uint8 AttachedFlag = 128;
	constexpr uint8 ExtraSocket = CourseFlag | AttachedFlag;
	constexpr uint8 MountMask = 7;
	constexpr uint8 ActorGoal = 8;
	constexpr uint8 PointGoal = 16;
	constexpr uint8 Aligned = 32;
	constexpr uint8 Loop = 64;
	constexpr uint8 HasYaw = 128;

	/**
	 * @brief Keep yaw last so the sender can ignore changes to yaw alone.
	 * @param Out Poll buffer without the owner address.
	 * @param Goal Actor, point or idle bits.
	 * @param Address Target when known to the connection.
	 * @param Point Ground or fallback position.
	 * @param Yaw Hull-relative angle.
	 * @param bLoop Continuous fire active.
	 * @param bAligned Host gun on target.
	 * @return Bytes written, or zero on failure.
	 */
	inline int32 PackAim(const TArrayView<uint8> Out, const uint8 Goal, const FRTSNetAddress Address,
	                     const FVector& Point, const float Yaw, const bool bLoop, const bool bAligned)
	{
		FRTSNetEvent Event;
		FRTSNetEventBytes Writer(Event);
		Writer.Put(Goal | (bLoop ? Loop : 0) | (bAligned ? Aligned : 0) | (Goal ? HasYaw : 0));
		if (Goal == ActorGoal)
		{
			Writer.Address(Address);
		}
		else if (Goal == PointGoal)
		{
			Writer.Point(Point);
		}
		if (Goal)
		{
			Writer.Put(FRotator::CompressAxisToByte(Yaw));
		}
		if (not Writer.Good() || Out.Num() < Writer.Used())
		{
			return 0;
		}
		FMemory::Memcpy(Out.GetData(), Event.Body, Writer.Used());
		return Writer.Used();
	}


	// Six bits remain after the optional target and course flags. Overmatch replaces the plate text.
	constexpr uint8 AmmoOffset = 17;
	constexpr uint8 Overmatch = 2 * AmmoOffset;
	constexpr uint8 ChipOffset = Overmatch + 2;

	inline bool Continues(const ERTSNetShellResult Result)
	{
		return Result == ERTSNetShellResult::Bounced || Result == ERTSNetShellResult::OverPenetrated ||
			Result == ERTSNetShellResult::PassedWall;
	}
	UGlobalAbility* Ability(UWorld* World, uint8 Type);
	FRTSNetWeaponSource Source(const UWeaponState& State);
	UWeaponState* Weapon(AActor* Owner, uint8 Packed);
	void RegisterMounts();
	/** @brief Client: aim the mounts again after a turret or gunner was replaced, the host only repeats changes. */
	void ReapplyMounts(AActor& Owner);
	ALandscapeProxy* LandscapeAt(UWorld* World, const FVector& Position);
	/**
	 * @brief Use the flame pool directly so the host alone owns burn damage and overlap decisions.
	 * @param World Receiving client.
	 * @param Settings Visual size and duration from the weapon.
	 * @param Position Ground point below the impact.
	 * @param Late Seconds of visible fire already elapsed.
	 */
	void GroundFire(UWorld* World, const FRTSGroundFireSettings& Settings, const FVector& Position, float Late, int32 OwningPlayer);
	void Launch(const FRTSNetEventPlayArgs& Args);
	void Impact(const FRTSNetEventPlayArgs& Args);
	void PlayAbility(const FRTSNetEventPlayArgs& Args);
	void OneShot(const FRTSNetEventPlayArgs& Args);
}

/** @brief Install the initial orientation without normal interpolation during a paused restore. */
struct FRTSResumeAim
{
	static bool Snap(const AActor& Owner, const FRTSNetEvent& Event);
	static bool Observe(const AActor& Owner, FRTSNetEvent& Event);
};
