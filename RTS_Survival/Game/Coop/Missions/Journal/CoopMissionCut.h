#pragma once

#include "CoopMissionJournal.h"

class UCoopMissionView;

/** @brief Carry a complete schema-2 cut through S7 section five as individual MissionState bodies. */
struct FCoopMissionCut
{
	uint32 Revision = 0;
	uint32 Digest = 0;
	uint32 RowCount = 0;
	CoopMissionWire::FParts Bodies;

	bool Capture(const FCoopMissionJournal& Journal);
	bool Append(const TArray<uint8>& Body);
	bool Apply(UCoopMissionView& View, uint64 Generation) const;
};
