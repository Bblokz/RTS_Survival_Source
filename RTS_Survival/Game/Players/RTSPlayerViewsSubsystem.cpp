// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerViewsSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "RTS_Survival/Player/CPPController.h"

namespace RTSPlayerViewsStatics
{
	constexpr int32 LocalViewIndex = 0;
	constexpr int32 NumViewsWithOnlyLocalView = 1;
}

const FRTSPlayerViewList& URTSPlayerViewsSubsystem::RefreshLocalViewAndGetViews(const ACPPController* LocalViewer)
{
	if (not LocalViewer || not LocalViewer->PlayerCameraManager)
	{
		M_PlayerViews.NumViews = 0;
		return M_PlayerViews;
	}

	FVector CamLoc;
	FRotator CamRotation;
	LocalViewer->GetPlayerViewPoint(CamLoc, CamRotation);

	// half-angle in radians
	const float HalfFovRad = FMath::DegreesToRadians(LocalViewer->PlayerCameraManager->GetFOVAngle() * 0.5f);

	FRTSPlayerView& LocalView = M_PlayerViews.Views[RTSPlayerViewsStatics::LocalViewIndex];
	LocalView.Location = CamLoc;
	LocalView.Forward = CamRotation.Vector();
	LocalView.CosHalfFov = FMath::Cos(HalfFovRad);
	M_PlayerViews.NumViews = RTSPlayerViewsStatics::NumViewsWithOnlyLocalView;
	return M_PlayerViews;
}
