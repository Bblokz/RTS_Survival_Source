// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

enum class ERTSNetInfantryActivity : uint8
{
	None, Weld, Shovel, MedicCrouch, MedicStand, Scavenge, March, Parachute, CrewLoop, Seated, Throwing,
	// Welding or digging with the tool of a field construction; Extra says which ability's tool.
	Construct,
	// Firing over or around his cover without looking.
	SprayCrouched, SprayStanding,
	// Works the gun of a trench position.
	OnGun
};

/** @brief Pack just the optional bytes consumed by the soldier state reader. */
struct FRTSNetSoldierState
{
	static constexpr int32 Capacity = 5;
	static constexpr uint8 StanceMask = 3;
	static constexpr uint8 Aim = 4;
	static constexpr uint8 Reload = 8;
	static constexpr uint8 Suppressed = 16;
	static constexpr uint8 Knocked = 32;
	static constexpr uint8 Loop = 64;
	static constexpr uint8 Extended = 128;
	static constexpr float ReloadUnits = 10.f;
	static constexpr uint8 RoleMask = 7;
	static constexpr uint8 Transition = 6;

	uint8 Flags = 0;
	uint8 Yaw = 0;
	uint8 ReloadTicks = 0;
	uint8 Pose = 0;
	ERTSNetInfantryActivity Activity = ERTSNetInfantryActivity::None;
	uint8 Extra = 0;

	// Local only. An uninitialised puppet has no authoritative standing order.
	bool bReceived = false;

	uint32 Word() const
	{
		// Reload is a deadline. Its presence belongs in the comparison, its changing duration does not.
		return uint32(Flags) | (uint32(Pose) << 8) | (uint32(Activity) << 12)
			| (uint32(Extra) << 16) | (uint32(Yaw) << 24);
	}

	bool HasCrewAssignment() const
	{
		// Pack and deploy are one-shot montages, never re-arm them after natural completion.
		return Activity == ERTSNetInfantryActivity::CrewLoop && (Extra & RoleMask) < Transition;
	}

	bool HasExtra() const
	{
		return Activity == ERTSNetInfantryActivity::CrewLoop || Activity == ERTSNetInfantryActivity::Seated
			|| Activity == ERTSNetInfantryActivity::Construct;
	}

	float Remaining(const float Late) const
	{
		return FMath::Max(0.f, ReloadTicks / ReloadUnits - Late);
	}

	int32 Pack(uint8* const Out) const
	{
		int32 Count = 0;
		const uint8 Detail = (uint8(Activity) << 4) | Pose;
		Out[Count++] = Flags | (Detail ? Extended : 0);
		if (Flags & Aim)
		{
			Out[Count++] = Yaw;
		}
		if (Flags & Reload)
		{
			Out[Count++] = ReloadTicks;
		}
		if (Detail)
		{
			Out[Count++] = Detail;
		}
		if (HasExtra())
		{
			Out[Count++] = Extra;
		}
		return Count;
	}

	bool Unpack(const TConstArrayView<uint8> Bytes)
	{
		if (Bytes.IsEmpty() || Bytes.Num() > Capacity)
		{
			return false;
		}
		const uint8 First = Bytes[0];
		const int32 DetailsIndex = 1 + int32(bool(First & Aim)) + int32(bool(First & Reload));
		const int32 Required = DetailsIndex + int32(bool(First & Extended));
		if (Bytes.Num() < Required || (First & StanceMask) == StanceMask)
		{
			return false;
		}
		Flags = First & ~Extended;
		Yaw = Flags & Aim ? Bytes[1] : 0;
		ReloadTicks = Flags & Reload ? Bytes[DetailsIndex - 1] : 0;
		const uint8 Detail = First & Extended ? Bytes[DetailsIndex] : 0;
		Pose = Detail & 15;
		Activity = ERTSNetInfantryActivity(Detail >> 4);
		if (Bytes.Num() != Required + int32(HasExtra()) || Pose > 8 || Activity > ERTSNetInfantryActivity::OnGun)
		{
			return false;
		}
		Extra = HasExtra() ? Bytes[Required] : 0;
		bReceived = true;
		return true;
	}
};

/** @brief Keep the latest order independent of the animation instance and its montage callbacks. */
struct FRTSNetSoldierTarget : FRTSNetSoldierState
{
	double SampleSeconds = 0;
	uint32 StampMs = 0;
#if RTS_WITH_MAP_TESTS
	// An accepted order can survive a roster reset that replaces its presentation body.
	uint64 TraceKey = 0;
	uint32 TraceStamp = 0;
#endif
	double ReloadEnd() const
	{
		return SampleSeconds + ReloadTicks / ReloadUnits;
	}
};

/** @brief Keep transient look ownership on the body, never on a reused roster slot. */
struct FRTSNetSoldierVisual
{
	uint32 Apartment = 0;
	uint16 Window = 0;
	uint32 LookStamp = 0;
	// Client: which field construction's tool is in the soldier's hands.
	int32 ToolIndex = INDEX_NONE;
	// Client: he stands at the gun of a trench position.
	bool bOnGun = false;
	double HoldUntil = 0;
	bool bDirty = true;
	FSoftObjectPath Parachute;
	FSoftObjectPath Canopy;
	TWeakObjectPtr<class UStaticMeshComponent> CanopyShown;
	FString GetParachuteText() const
	{
		return Canopy.IsValid() ? Parachute.ToString() + TEXT("\n") + Canopy.ToString() : Parachute.ToString();
	}
	TSharedPtr<struct FStreamableHandle> Load;
	bool bAttemptedDescent = false;

	bool BeginLook(const uint32 Stamp, const double Now)
	{
		if (Stamp < LookStamp)
		{
			return false;
		}
		constexpr double DeliveryGrace = 0.6;
		LookStamp = Stamp;
		HoldUntil = Now + DeliveryGrace;
		bDirty = true;
		return true;
	}

	bool Waiting(const uint32 Applied, const double Now) const
	{
		return Applied < LookStamp && Now < HoldUntil;
	}
};

/** @brief Per roster stay. A replacement puppet inherits the order, never the old montage timers. */
struct FRTSNetSoldierPresentation
{
	static constexpr double TransitionLimit = 0.45;
	static uint8 CoverDestination(const class USquadUnitAnimInstance& Anim);
	FRTSNetSoldierTarget Target;
	// Only forward progress towards the requested pose can renew this deadline.
	double TransitionDeadline = 0;
	float MontagePosition = 0;
	int32 MontageInstance = INDEX_NONE;
	uint8 MontageAction = 0;
	bool bTickingCover = false;
	bool bPromotedVisibility = false;
	double NextAudit = 0;
	double RetryAfter = 0;
	double ReloadEnd = 0;
	TWeakObjectPtr<class UAnimMontage> ReloadMontage;
	TWeakObjectPtr<class USceneComponent> SeatParent;
	uint8 SeatIndex = 0;
	uint8 TransitionExtra = 0;
	uint32 LastRequest = 0;
	bool bStarted = false;

	/**
	 * @brief Run after local montage callbacks, including on frames without a movement update.
	 * @param Puppet Live copy belonging to this roster stay.
	 * @param Now Client world time in seconds.
	 */
	void Draw(class ASquadUnit& Puppet, double Now);
	void Restore(class ASquadUnit& Puppet);
	void Suspend(class ASquadUnit& Puppet);
private:
	friend class FRTSNetSoldierPresentationTest;
	/**
	 * @brief Let cover callbacks run even when camera optimization would freeze the mesh.
	 * @param Puppet Connected client's roster body.
	 * @param bActive Keep ticking through a cover transition.
	 * @param bCrewActive Preserve the independent crew tick request.
	 */
	void UpdateCoverTick(class ASquadUnit& Puppet, bool bActive, bool bCrewActive);
	/**
	 * @brief Keep a healthy clip playing while bounding a wrong or stalled transition.
	 * @param Anim Animation instance currently drawing the puppet.
	 * @param Now Client world time in seconds.
	 * @return True when the active clip leads to the received pose.
	 */
	bool ObserveTransition(const class USquadUnitAnimInstance& Anim, double Now);
	/**
	 * @brief Compare persistent fields together so local animation changes cannot outlive an order.
	 * @param Puppet Living soldier whose presentation may be corrected.
	 * @param Anim Its current animation instance.
	 * @param Now Client world time in seconds.
	 */
	void Reconcile(class ASquadUnit& Puppet, class USquadUnitAnimInstance& Anim, double Now);
	FRTSNetSoldierState ReadLive(class ASquadUnit& Puppet, class USquadUnitAnimInstance& Anim) const;
	UAnimMontage* FindReload(const class USquadUnitAnimInstance& Anim) const;
	void CorrectPose(class USquadUnitAnimInstance& Anim, double Now, bool bLate);
	void CorrectReload(class USquadUnitAnimInstance& Anim, float Remaining);
	/**
	 * @brief Replay only the transitions needed to reach the latest received state.
	 * @param Puppet Living soldier whose presentation may be corrected.
	 * @param Anim Current animation instance.
	 * @param Live Animation fields observed after local updates.
	 * @param Now Client world time in seconds.
	 */
	void Correct(class ASquadUnit& Puppet, class USquadUnitAnimInstance& Anim, const FRTSNetSoldierState& Live, double Now);
};
