#include "RTSLocalFog.h"

#include "CollisionQueryParams.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Player/HealthBarCursorPick/HealthBarCursorPick.h"

void FRTSLocalFog::Hide(const APlayerController& Controller, TSet<FPrimitiveComponentId>& Hidden)
{
	const auto* Vision = FRTSVisionBindings::Find(Controller.GetWorld());
	if (Vision && Controller.IsLocalController())
	{
		Vision->HidePrimitives(Hidden);
	}
}

bool FRTSLocalFog::Cursor(const APlayerController& Controller, FHitResult& OutHit)
{
	const auto* Vision = FRTSVisionBindings::Find(Controller.GetWorld());
	if (not Vision)
	{
		const bool bHit = Controller.GetHitResultUnderCursor(ECC_Visibility, false, OutHit);
		return FHealthBarCursorPick::ApplyHealthBarUnderCursor(OutHit) || bHit;
	}
	OutHit = FHitResult();
	FCollisionQueryParams Query;
	Vision->IgnoreHidden(Query);
	float MouseX = 0;
	float MouseY = 0;
	const bool bHit = Controller.GetMousePosition(MouseX, MouseY)
		&& Controller.GetHitResultAtScreenPosition(FVector2D(MouseX, MouseY), ECC_Visibility, Query, OutHit);
	if (FHealthBarCursorPick::ApplyHealthBarUnderCursor(OutHit) || (bHit && Allows(OutHit.GetActor())))
	{
		return true;
	}
	OutHit = FHitResult();
	return false;
}
