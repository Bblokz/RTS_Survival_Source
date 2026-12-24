// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BridgeSiteCheck.h"

#include "BridgeLayZone.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

#define LOCTEXT_NAMESPACE "AssaultBridge"

namespace BridgeSiteConstants
{
	constexpr float TraceUp = 600.f;
	constexpr float TraceDown = 1500.f;
	constexpr float SampleStep = 20.f;
	// Ground this far below the deck line no longer carries the bridge.
	constexpr float FirmGroundTolerance = 25.f;
	constexpr float BearingX = 310.f;
}

bool FBridgeSiteCheck::TraceGroundZ(const UWorld& World, const FVector& Location, const FCollisionQueryParams& Params,
                                    float& OutZ)
{
	FHitResult Hit;
	const FVector Up(0.f, 0.f, BridgeSiteConstants::TraceUp);
	const FVector Down(0.f, 0.f, BridgeSiteConstants::TraceDown);
	if (not World.LineTraceSingleByChannel(Hit, Location + Up, Location - Down, COLLISION_TRACE_LANDSCAPE, Params))
	{
		return false;
	}
	OutZ = Hit.ImpactPoint.Z;
	return true;
}

FBridgeSite FBridgeSiteCheck::Evaluate(const UWorld& World, const FVector& Centre, const float Yaw,
                                       const FAssaultBridgeMissionOptions& Options, const TArray<AActor*>& Ignored)
{
	using namespace BridgeSiteConstants;
	FBridgeSite Site;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AssaultBridgeSite), false);
	Params.AddIgnoredActors(Ignored);

	const FVector Forward = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	float BankZ[2] = {-UE_BIG_NUMBER, -UE_BIG_NUMBER};
	for (int32 End = 0; End < 2; ++End)
	{
		const float Along = End == 0 ? -BearingX : BearingX;
		for (const float Across : {-AssaultBridgeShape::LaneCentreY, AssaultBridgeShape::LaneCentreY})
		{
			float LaneZ = 0.f;
			if (not TraceGroundZ(World, Centre + Forward * Along + Right * Across, Params, LaneZ))
			{
				return Site;
			}
			// The bridge is stiff: it rests on the higher lane.
			BankZ[End] = FMath::Max(BankZ[End], LaneZ);
		}
	}

	const float HeightDifference = BankZ[1] - BankZ[0];
	if (FMath::Abs(HeightDifference) > Options.MaxBankHeightDifference)
	{
		Site.Issue = EBridgeSiteIssue::BanksTooUneven;
		return Site;
	}
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(HeightDifference, 2.f * BearingX));
	const FVector Seat(Centre.X, Centre.Y, (BankZ[0] + BankZ[1]) * 0.5f);
	Site.BridgeTransform = FTransform(FRotator(Pitch, Yaw, 0.f), Seat);
	Site.Issue = CheckGroundUnderDeck(World, Site.BridgeTransform, Options, Params, Site.GapWidth);
	return Site;
}

EBridgeSiteIssue FBridgeSiteCheck::CheckGroundUnderDeck(const UWorld& World, const FTransform& Bridge,
                                                        const FAssaultBridgeMissionOptions& Options,
                                                        const FCollisionQueryParams& Params, float& OutGapWidth)
{
	using namespace BridgeSiteConstants;
	float GapStart = UE_BIG_NUMBER;
	float GapEnd = -UE_BIG_NUMBER;
	for (float Along = -AssaultBridgeShape::HalfLength; Along <= AssaultBridgeShape::HalfLength; Along += SampleStep)
	{
		for (const float Across : {-AssaultBridgeShape::LaneCentreY, 0.f, AssaultBridgeShape::LaneCentreY})
		{
			const FVector OnDeckLine = Bridge.TransformPosition(FVector(Along, Across, 0.f));
			float GroundZ = 0.f;
			const bool bHasGround = TraceGroundZ(World, OnDeckLine, Params, GroundZ);
			if (bHasGround && GroundZ > OnDeckLine.Z + AssaultBridgeShape::UndersideZ)
			{
				return EBridgeSiteIssue::ObstacleUnderBridge;
			}
			if (not bHasGround || GroundZ < OnDeckLine.Z - FirmGroundTolerance)
			{
				GapStart = FMath::Min(GapStart, Along);
				GapEnd = FMath::Max(GapEnd, Along);
			}
		}
	}
	if (GapEnd < GapStart)
	{
		return EBridgeSiteIssue::None;
	}
	OutGapWidth = GapEnd - GapStart + SampleStep;
	const float FirmHalf = Options.MaxGapWidth * 0.5f;
	const bool bBothEndsFirm = GapStart > -FirmHalf - SampleStep && GapEnd < FirmHalf + SampleStep;
	return bBothEndsFirm ? EBridgeSiteIssue::None : EBridgeSiteIssue::GapTooWide;
}

ABridgeLayZone* FBridgeSiteCheck::FindZone(const UWorld& World, const FVector& Location)
{
	for (TActorIterator<ABridgeLayZone> It(&World); It; ++It)
	{
		if (IsValid(*It) && It->GetContains(Location))
		{
			return *It;
		}
	}
	return nullptr;
}

FText FBridgeSiteCheck::GetIssueText(const EBridgeSiteIssue Issue)
{
	switch (Issue)
	{
	case EBridgeSiteIssue::BanksTooUneven: return LOCTEXT("Uneven", "The banks are too uneven for the bridge");
	case EBridgeSiteIssue::GapTooWide: return LOCTEXT("Wide", "The bridge does not reach firm ground");
	case EBridgeSiteIssue::ObstacleUnderBridge: return LOCTEXT("Obstacle", "Something is in the way of the bridge");
	case EBridgeSiteIssue::NoWayOnOrOff: return LOCTEXT("NoWay", "Units cannot reach this end of the bridge");
	case EBridgeSiteIssue::OutsideBridgeZone: return LOCTEXT("Zone", "The bridge is not meant for this place");
	case EBridgeSiteIssue::NoGround: return LOCTEXT("NoGround", "No ground for the bridge");
	case EBridgeSiteIssue::NoStand: return LOCTEXT("NoStand", "The bridge layer cannot get into position");
	case EBridgeSiteIssue::NoBridge: return LOCTEXT("NoBridge", "There is no bridge to pick up");
	case EBridgeSiteIssue::InUse: return LOCTEXT("InUse", "The bridge is still in use");
	default: return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
