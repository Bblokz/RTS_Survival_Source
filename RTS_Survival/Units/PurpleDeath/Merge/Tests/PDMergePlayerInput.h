#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Templates/Function.h"

class ACPPController;
struct FHitResult;
struct FRTSPlayerCommand;
struct FRTSPlayerCommandResult;
enum class EPDMergeResult : uint8;

namespace PDMergeUI
{
	struct FMergePreview;
}

namespace PDMergePlayerInputTest
{
	bool IsRequested();

	/**
	 * @brief Use the existing input runner to drive the opt-in map case.
	 * @param LifetimeOwner Owns the asynchronous spawn callbacks.
	 * @param World The standalone game world under test.
	 * @param Controller The runner's local player, when available.
	 * @param InvokeController Calls an existing bound input event synchronously.
	 * @param SetShiftHeld Drives the runner's existing modifier hook synchronously.
	 */
	void Tick(UObject& LifetimeOwner, UWorld& World, ACPPController* Controller,
		TFunctionRef<bool(const TCHAR*)> InvokeController, TFunctionRef<bool(bool)> SetShiftHeld);
	bool TryReadWorldCursor(const ACPPController& Controller, FHitResult& OutHit);
	bool TryReadGiftGround(const ACPPController& Controller, FVector& OutPoint);
	void ObserveSubmit(const ACPPController& Controller, const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandResult& Result);
	void ObserveMergePreview(const ACPPController& Controller, const PDMergeUI::FMergePreview& Preview);
	void ObserveGiftPreview(const ACPPController& Controller, const FVector* GroundPoint, EPDMergeResult Verdict);
}
#endif
