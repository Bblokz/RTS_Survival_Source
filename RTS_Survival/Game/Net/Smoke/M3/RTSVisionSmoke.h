#pragma once

#include "CoreMinimal.h"

/** @brief Exercise actual participants, cargo, capture and private drops after the start barrier. */
struct FRTSVisionSmoke
{
	using FRow = TFunctionRef<void(const FString&, const FString&, const FString&)>;
	using FAttack = TFunctionRef<bool(AActor&, AActor*, int32)>;
	/** @brief Exercise S4 validation without issuing speculative damage on either peer.
	 * @param World Live fixture.
	 * @param SimulationMs Display stamp on guest or authoritative simulation stamp on host.
	 * @param Row Shared smoke recorder.
	 * @param Attack Production attack-actor admission predicate.
	 */
	void Step(UWorld& World, uint64 SimulationMs, FRow Row, FAttack Attack);
private:
	int32 M_Checkpoint = 0;
	bool bM_Drove = false;
	bool bM_Ok = true;
	int32 M_Leaks = 0;
	int32 M_Late = 0;
	int32 M_MissedRefreshes = 0;
};
