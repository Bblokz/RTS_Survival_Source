#pragma once

#include "RTSVisionBindings.h"

/** @brief Adapt the frozen S6 image to S7 Private rows and verify by re-encoding applied facts. */
struct FRTSVisionResume
{
	using FWrite = TFunctionRef<bool(uint64, const TArray<uint8>&)>;
	static bool Capture(FRTSVisionBindings& Vision, FWrite Write);
	void Start();
	bool Apply(uint64 Key, const TArray<uint8>& Row);
	/** @brief Keep the overlay up through identity, first pose and history installation.
	 * @param Vision Receiving guest.
	 * @param World Exact world of the new connection.
	 * @param FrozenMs Host simulation cut.
	 * @return False when the snapshot cannot be installed or observed.
	 */
	bool Resolve(FRTSVisionBindings& Vision, UWorld& World, uint64 FrozenMs);
	bool Observe(uint64 Key, TArray<uint8>& Out) const;
private:
	static constexpr int32 Page = 60 * 1024;
	static constexpr int32 Limit = RTSVision::HistoryBytes + 22 + RTSVision::MaxRows * (52 + 33);
	FRTSStartWire M_Image;
	TArray<uint8> M_Observed;
};
