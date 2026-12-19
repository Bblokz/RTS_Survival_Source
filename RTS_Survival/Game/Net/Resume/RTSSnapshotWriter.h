#pragma once

#include "RTSResumeWire.h"

/** @brief A refused send retains the same part and never consumes window credit. */
struct FRTSSnapshotWriter : FRTSSectionCursor
{
	FRTSStartWire Blocks[RTSResumeWire::Sections];
	uint32 Acked = 0;
	int32 Bytes = 0;
	bool bSealed = false;
	FString Error;
	uint64 LastKey = 0;
	uint8 LastKind = 0, Building = 0;

	/** @brief Require canonical provider and stable key order before sealing.
	 * @param Target Dependency section.
	 * @param Kind Provider code within section.
	 * @param Key Stable identity.
	 * @param Row Quantized canonical facts.
	 * @return False invalidates this attempt.
	 */
	bool Add(ERTSSnapshotSection Target, uint8 Kind, uint64 Key, const TArray<uint8>& Row);
	bool Seal();
	bool Pump(TFunctionRef<bool(ERTSControl, const FRTSStartWire&)> Send);
	bool Receive(ERTSControl Kind, FRTSStartWire& Body);
};
