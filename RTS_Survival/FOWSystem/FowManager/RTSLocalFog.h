#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"

class APlayerController;

/** @brief Filter only the local controller's presentation and user intent. Gameplay traces stay on the host. */
struct FRTSLocalFog
{
	static bool Allows(const AActor* Actor)
	{
		return not FRTSVisionBindings::Matches || FRTSVisionBindings::Eligible(Actor);
	}
	static void Hide(const APlayerController& Controller, TSet<FPrimitiveComponentId>& Hidden);
	static bool Cursor(const APlayerController& Controller, FHitResult& OutHit);
};
