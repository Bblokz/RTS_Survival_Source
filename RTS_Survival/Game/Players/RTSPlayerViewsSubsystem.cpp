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
	if (M_NumRemoteViews > 0)
	{
		AppendRemoteViews();
	}
	return M_PlayerViews;
}

bool URTSPlayerViewsSubsystem::SetRemotePlayerView(const int32 Player, const FRTSPlayerView& View)
{
	if (not FRTSPlayers::IsValidPlayer(Player))
	{
		return false;
	}
	if (not bM_HasRemoteView[Player])
	{
		bM_HasRemoteView[Player] = true;
		++M_NumRemoteViews;
	}
	M_RemoteViews[Player] = View;
	return true;
}

void URTSPlayerViewsSubsystem::ClearRemotePlayerView(const int32 Player)
{
	if (not FRTSPlayers::IsValidPlayer(Player) || not bM_HasRemoteView[Player])
	{
		return;
	}
	bM_HasRemoteView[Player] = false;
	--M_NumRemoteViews;
}

bool URTSPlayerViewsSubsystem::GetIsInAnyRemoteView(const FVector& Location) const
{
	if (M_NumRemoteViews <= 0)
	{
		return false;
	}
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not bM_HasRemoteView[Player])
		{
			continue;
		}
		const FRTSPlayerView& RemoteView = M_RemoteViews[Player];
		const FVector ToLocation = (Location - RemoteView.Location).GetSafeNormal();
		if (FVector::DotProduct(RemoteView.Forward, ToLocation) >= RemoteView.CosHalfFov)
		{
			return true;
		}
	}
	return false;
}

void URTSPlayerViewsSubsystem::AppendRemoteViews()
{
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		// The list holds one view per player; the local viewer already took one place.
		if (not bM_HasRemoteView[Player] || M_PlayerViews.NumViews >= RTSPlayers::MaxPlayers)
		{
			continue;
		}
		M_PlayerViews.Views[M_PlayerViews.NumViews] = M_RemoteViews[Player];
		++M_PlayerViews.NumViews;
	}
}
