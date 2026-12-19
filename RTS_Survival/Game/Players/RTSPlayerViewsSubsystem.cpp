// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerViewsSubsystem.h"
#include "RTSPlayerStatesSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Player/CPPController.h"

namespace RTSPlayerViewsStatics
{
	constexpr int32 LocalViewIndex = 0;
	constexpr int32 NumViewsWithOnlyLocalView = 1;
	// Height over width of the screen a player on another machine is taken to have; a wider screen has its
	// corners nearer to the cone's axis.
	constexpr float AssumedRemoteScreenHeightOverWidth = 9.f / 16.f;
	// Added to the corner angle: the reported view is a little old when it is used.
	constexpr float RemoteCornerMarginDegrees = 2.f;
	constexpr float LargestRemoteCornerDegrees = 89.f;

	/** @return Cosine of the angle between a camera's forward and the corners of its screen, with the margin. */
	float MakeRemoteCornerCos(const float CosHalfFov)
	{
		const float HalfFovRad = FMath::Acos(FMath::Clamp(CosHalfFov, 0.f, 1.f));
		const float TanHalfWidth = FMath::Tan(FMath::Min(HalfFovRad, FMath::DegreesToRadians(LargestRemoteCornerDegrees)));
		const float TanCorner = TanHalfWidth * FMath::Sqrt(
			1.f + AssumedRemoteScreenHeightOverWidth * AssumedRemoteScreenHeightOverWidth);
		const float CornerDegrees = FMath::RadiansToDegrees(FMath::Atan(TanCorner)) + RemoteCornerMarginDegrees;
		return FMath::Cos(FMath::DegreesToRadians(FMath::Min(CornerDegrees, LargestRemoteCornerDegrees)));
	}
}

const FRTSPlayerViewList& URTSPlayerViewsSubsystem::RefreshLocalViewAndGetViews(const ACPPController* LocalViewer)
{
	if (FillLocalView(LocalViewer) && M_NumRemoteViews > 0)
	{
		AppendRemoteViews();
	}
	return M_PlayerViews;
}

const FRTSPlayerViewList& URTSPlayerViewsSubsystem::RefreshAndGetLocalView(const ACPPController* LocalViewer)
{
	// The views of other machines are never put into the list here.
	FillLocalView(LocalViewer);
	return M_PlayerViews;
}

bool URTSPlayerViewsSubsystem::FillLocalView(const ACPPController* LocalViewer)
{
	if ((FRTSPlayers::HasMatchRoles() && (not IsValid(LocalViewer) || not LocalViewer->IsLocalController()
		|| LocalViewer->GetWorld() != GetWorld())) || not LocalViewer || not LocalViewer->PlayerCameraManager)
	{
		M_PlayerViews.NumViews = 0;
		return false;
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
	return true;
}

int32 URTSPlayerViewsSubsystem::AddRemotePlayerView(const FRTSPlayerView& View)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(GetWorld());
		if (not Slots)
		{
			return RTSPlayers::NeutralOwner;
		}
		const int32 Remote = Slots->Viewer() == FRTSMatchSlots::Host ? FRTSMatchSlots::Guest : FRTSMatchSlots::Host;
		return not bM_HasRemoteView[Remote] && SetRemotePlayerView(Remote, View) ? Remote : RTSPlayers::NeutralOwner;
	}
	// The first player's place is the local viewer's own.
	for (int32 Player = RTSPlayers::FirstAIPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not bM_HasRemoteView[Player])
		{
			SetRemotePlayerView(Player, View);
			return Player;
		}
	}
	return RTSPlayers::NeutralOwner;
}

bool URTSPlayerViewsSubsystem::SetRemotePlayerView(const int32 Player, const FRTSPlayerView& View)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* const Slots = URTSPlayerStatesSubsystem::Match(GetWorld());
		if (not Slots || Slots->Viewer() == Player || not FRTSPlayers::IsHumanPlayer(Player, FRTSMatchSlots::Roles))
		{
			return false;
		}
	}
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
	M_RemoteCornerCos[Player] = RTSPlayerViewsStatics::MakeRemoteCornerCos(View.CosHalfFov);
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
		const bool bIsCloseBy = FVector::DistSquared(Location, RemoteView.Location)
			<= DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOVSquared;
		if (bIsCloseBy || FVector::DotProduct(RemoteView.Forward, ToLocation) >= M_RemoteCornerCos[Player])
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
