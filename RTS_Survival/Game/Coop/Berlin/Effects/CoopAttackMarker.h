#pragma once

#include "CoopPatrolMarker.h"

struct FCoopDeparture;
enum class ECoopSource : uint8;
enum class EMinimapIconType : uint8;

/** @brief Travels in the Icon field of a group row. Zero is not a valid icon on the wire. */
enum class ECoopGroupIcon : uint8
{
	Rail = 1, Wave, Battalion, Boss, Runners
};

/** @brief The icons the solo mission draws for the same group. */
struct FCoopGroupArt
{
	EMinimapIconType Heading;
	EMinimapIconType Badge;

	/** @param Icon Value from the wire. An unknown one is drawn as an ordinary wave. */
	static FCoopGroupArt Of(uint32 Icon);
};

/** @brief One departed attack column, followed until its last unit dies. */
struct FCoopAttackGroup
{
	ECoopGroupIcon Icon = ECoopGroupIcon::Wave;
	FName Source;
	uint8 Seat = 0;
	TArray<uint64> Tickets;
	FCoopPatrolMarker Track;
	// Position in the wire range. Unset while every slot is taken.
	TOptional<uint32> Slot;
};

/**
 * @brief Hand a fixed range of public marker rows to an open-ended number of attack columns.
 * Columns beyond the range wait in departure order and appear when an earlier one is destroyed.
 */
struct FCoopAttackMarkers
{
	static constexpr uint32 RunnerId = CoopMissionWire::RunnerGroupMarker;
	static constexpr uint32 First = CoopMissionWire::FirstAttackMarker;
	static constexpr uint32 Count = CoopMissionWire::LastAttackMarker - First + 1;
	static_assert(RunnerId == CoopMissionWire::LastPatrolMarker + 1 && First == RunnerId + 1);

	static bool IsGroup(const uint32 Id)
	{
		return Id >= RunnerId && Id <= CoopMissionWire::LastAttackMarker;
	}

	/** @return Unset for sources without a solo minimap icon and for patrols, which have their own rows. */
	static TOptional<ECoopGroupIcon> IconOf(ECoopSource Source);

	/**
	 * @brief Build a group row without any unit identity.
	 * @param Id Row in the group range.
	 * @param Icon Selects the art on both viewers.
	 * @param Stage Owner that removes the row when it ends, or None to outlive stages.
	 * @param Track Sampled position. An absent group yields a removal.
	 */
	static FCoopRow Row(uint32 Id, ECoopGroupIcon Icon, EBerlinStage Stage, const FCoopPatrolMarker& Track);

	void Add(const FCoopDeparture& Departure);
	/**
	 * @brief Release the slots of destroyed columns before admitting waiting ones.
	 * @param Follow Moves the group's track and returns false once nobody is left.
	 * @param Rows Receives removals first, then one row per shown column.
	 */
	void Sample(TFunctionRef<bool(FCoopAttackGroup&)> Follow, TArray<FCoopRow>& Rows);
	void Reset();

private:
	TArray<FCoopAttackGroup> M_Groups;
	TOptional<uint32> FreeSlot() const;
};
