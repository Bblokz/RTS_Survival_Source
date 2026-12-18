// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSNetStateChannel that carries the client's camera to the host's optimizer.

#include "RTSNetStateChannel.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannelPrivate.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

void ARTSNetStateChannel::BeginPlay_InitClientView()
{
	bM_AppliesClientView = not FParse::Param(FCommandLine::Get(), RTSNetStateChannelPrivate::NoClientViewSwitch);
}

bool ARTSNetStateChannel::FindGroundUnderClientView(const FRTSNetViewReport& Report, double& OutGroundZ)
{
	const UWorld* const World = GetWorld();
	const FRTSNetWireSetup WireSetup = GetWireSetup();
	FHitResult GroundHit;
	// From the camera down: what it hangs above, a roof as well as the land.
	const bool bHasGround = IsValid(World) && World->LineTraceSingleByChannel(
		GroundHit, Report.Location, FVector(Report.Location.X, Report.Location.Y, WireSetup.BoxMin.Z), ECC_Visibility);
	if (bHasGround)
	{
		M_ClientViewGroundZ = GroundHit.Location.Z;
		bM_HasClientViewGround = true;
	}
	if (not bHasGround && not bM_HasClientViewGround && IsValid(World))
	{
		// No ground under the camera and none known from before: it is under the land or beside the map. The
		// land nearest to it, found from the top of the map down.
		const double NearestX = FMath::Clamp(Report.Location.X, WireSetup.BoxMin.X, WireSetup.BoxMax.X);
		const double NearestY = FMath::Clamp(Report.Location.Y, WireSetup.BoxMin.Y, WireSetup.BoxMax.Y);
		bM_HasClientViewGround = World->LineTraceSingleByChannel(
			GroundHit, FVector(NearestX, NearestY, WireSetup.BoxMax.Z), FVector(NearestX, NearestY, WireSetup.BoxMin.Z),
			ECC_Visibility);
		M_ClientViewGroundZ = bM_HasClientViewGround ? GroundHit.Location.Z : M_ClientViewGroundZ;
	}
	// Without any known ground the report is refused: a height limit measured from the bottom of the map's box
	// would put the view far under the land, where it sees nothing of what the client looks at.
	OutGroundZ = M_ClientViewGroundZ;
	return bM_HasClientViewGround;
}

void ARTSNetStateChannel::DropClientView()
{
	if (not bM_HasClientView)
	{
		return;
	}
	bM_HasClientView = false;
	const UWorld* const World = GetWorld();
	URTSPlayerViewsSubsystem* const PlayerViews = IsValid(World) ? World->GetSubsystem<URTSPlayerViewsSubsystem>() : nullptr;
	if (PlayerViews != nullptr && M_ClientViewPlayer != RTSPlayers::NeutralOwner)
	{
		PlayerViews->ClearRemotePlayerView(M_ClientViewPlayer);
	}
	// The place is free for another client; this one takes a free place again with its next report.
	M_ClientViewPlayer = RTSPlayers::NeutralOwner;
}

void ARTSNetStateChannel::SendViewIfDue(const double LocalNowSeconds)
{
	const UWorld* const World = GetWorld();
	const APlayerController* const Controller = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager) || GetNetConnection() == nullptr)
	{
		return;
	}
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	FRTSNetViewReport Report;
	Report.Location = ViewLocation;
	Report.YawDegrees = static_cast<float>(ViewRotation.Yaw);
	Report.PitchDegrees = static_cast<float>(ViewRotation.Pitch);
	Report.FovDegrees = Controller->PlayerCameraManager->GetFOVAngle();
	if (not FRTSNetViewRule::GetIsSendDue(Report, M_ClientViewReport, bM_HasClientView,
	                                      LocalNowSeconds - M_ClientViewSeconds))
	{
		return;
	}
	M_ClientViewReport = Report;
	M_ClientViewSeconds = LocalNowSeconds;
	bM_HasClientView = true;
	++M_Stats.ViewReportsSent;
	ServerReportView(Report.Location, FRTSNetViewRule::PackAngle(Report.YawDegrees),
	                 FRTSNetViewRule::PackAngle(Report.PitchDegrees), FRTSNetViewRule::PackFov(Report.FovDegrees));
}

void ARTSNetStateChannel::ServerReportView_Implementation(const FVector_NetQuantize& Location, const int16 PackedYaw,
                                                          const int16 PackedPitch, const uint8 FovDegrees)
{
	if (not bM_IsHostSide)
	{
		return;
	}
	const double NowSeconds = FPlatformTime::Seconds();
	// Asked before anything is read: a client that floods reports costs one comparison each.
	if (not FRTSNetViewRule::GetIsAcceptDue(bM_HasReadClientView, NowSeconds - M_ClientViewReadSeconds))
	{
		++M_Stats.ViewReportsDropped;
		return;
	}
	// Also for a report that is refused below: reading one costs a trace.
	bM_HasReadClientView = true;
	M_ClientViewReadSeconds = NowSeconds;
	FRTSNetViewReport Report;
	Report.Location = Location;
	Report.YawDegrees = FRTSNetViewRule::UnpackAngle(PackedYaw);
	Report.PitchDegrees = FRTSNetViewRule::UnpackAngle(PackedPitch);
	Report.FovDegrees = static_cast<float>(FovDegrees);
	const FRTSNetWireSetup WireSetup = GetWireSetup();
	FRTSPlayerView View;
	FRTSNetViewReport UsedReport;
	double GroundZ = 0.0;
	const bool bIsTaken = FRTSNetViewRule::GetIsReportUsable(Report, WireSetup.BoxMin, WireSetup.BoxMax)
		&& FindGroundUnderClientView(Report, GroundZ)
		&& FRTSNetViewRule::TryMakeView(Report, WireSetup.BoxMin, WireSetup.BoxMax, GroundZ, UsedReport, View);
	if (not bIsTaken)
	{
		++M_Stats.ViewReportsRefused;
		return;
	}
	const bool bWasClamped = UsedReport.Location.Z != Report.Location.Z || UsedReport.PitchDegrees != Report.PitchDegrees
		|| UsedReport.FovDegrees != Report.FovDegrees;
	M_Stats.ViewReportsClamped += bWasClamped ? 1 : 0;
	M_ClientViewReport = UsedReport;
	M_ClientView = View;
	M_ClientViewSeconds = NowSeconds;
	bM_HasClientView = true;
	++M_Stats.ViewReportsAccepted;
	const UWorld* const World = GetWorld();
	URTSPlayerViewsSubsystem* const PlayerViews = IsValid(World) ? World->GetSubsystem<URTSPlayerViewsSubsystem>() : nullptr;
	if (PlayerViews == nullptr || not bM_AppliesClientView)
	{
		return;
	}
	// From here on the movement of a unit this camera sees is not throttled (URTSOptimizer), and a soldier it
	// sees takes no unseen shortcut (ASquadUnit). What the host shows and plays follows the host's camera only.
	if (M_ClientViewPlayer == RTSPlayers::NeutralOwner)
	{
		// The first free place; none is free when more clients report than the game has players.
		M_ClientViewPlayer = PlayerViews->AddRemotePlayerView(View);
		return;
	}
	PlayerViews->SetRemotePlayerView(M_ClientViewPlayer, View);
}
