#pragma once

#include "../../Missions/View/CoopMissionView.h"
#include "../../Missions/Host/CoopMissionContracts.h"

struct FCoopHudHome
{
	uint8 Owner = 0;
	ECoopHome State = ECoopHome::Pending;
	bool bLocal = false;
	bool operator==(const FCoopHudHome&) const = default;
};

struct FCoopHudPlate
{
	uint32 Stage = 0;
	uint32 Order = 0;
	uint32 Progress = 0;
	uint32 Target = 0;
	TArray<FCoopHudHome> Homes;
	TOptional<uint32> FadeStart;
	bool operator==(const FCoopHudPlate&) const = default;
};

struct FCoopHudTimer
{
	uint32 Stage = 0;
	uint32 Seconds = 0;
	bool bHeld = false;
	bool operator==(const FCoopHudTimer&) const = default;
};

/** @brief Apply complete viewer samples, retaining only transition history across frames. */
struct FCoopHudModel
{
	static constexpr uint32 FadeMs = 800;
	TMap<uint64, FCoopHudPlate> Plates;
	TMap<uint32, FCoopHudTimer> Timers;
	TMap<uint32, FCoopRow> Markers;
	TMap<uint32, FCoopRow> Loops;
	TArray<FCoopRow> Cues;
	ECoopResult Result = ECoopResult::Running;
	bool bShowResult = false;
	bool bFilmActive = false;
	// Preserve delivery order even when a film outlasts the journal's live window.
	TArray<FCoopRow> PendingVoices;
	TOptional<FCoopRow> TakeVoice(uint32 Stamp);

	/**
	 * @brief Derive the viewer's display without advancing simulation or replaying old edges.
	 * @param Picture Visibility-filtered rows and newly delivered live events.
	 * @param LocalOwner Seat to label as local on the shared HQ plate.
	 */
	void Apply(const FCoopMissionPicture& Picture, uint8 LocalOwner);

private:
	uint32 M_LastCue = 0;
};
