#pragma once

#include "CoreMinimal.h"

class AActor;
class APlayerController;
class UWorld;
struct FRTSStartWire;

/** @brief Owned by the start barrier, retaining its registration token until world cleanup. */
struct FRTSSlotSession
{
	uint64 Token = 0;
	uint32 Generation = 0;

	bool Install(UWorld& World, uint32 InGeneration);
	bool Admit(APlayerController& Controller, bool bHostSeat) const;
	bool Prepare(UWorld& World, FRTSStartWire& Body) const;
	/** @brief Keep the shared control enum in S1 while enforcing direction and order here.
	 * @param World Barrier world.
	 * @param Body Opened reliable packet, cursor past the envelope.
	 * @param Reply Non-null only for SlotTable, filled with SlotsApplied.
	 * @param Endpoint Owner of the admitted link.
	 * @return False on a bad binding, stale state or differing bytes.
	 */
	bool Receive(UWorld& World, const FRTSStartWire& Body, FRTSStartWire* Reply, AActor* Endpoint) const;
	bool Ready(const UWorld* World) const;
	bool Activate(UWorld& World) const;
	void Shutdown(UWorld* World);
};
