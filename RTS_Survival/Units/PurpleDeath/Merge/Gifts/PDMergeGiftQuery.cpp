#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftQuery.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "RTS_Survival/FowSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

namespace
{
	// Covers up to 6 m of travel between samples, including 0.5 s at 12 m/s. This only pads candidate discovery.
	constexpr double WireSweepMarginCm = 600.0;

	bool IsGroundPoint(const AActor& Host, const FVector& Point)
	{
		// Accept the cursor's landscape impact and small order-coordinate quantization errors.
		const FVector Probe(0.0, 0.0, 10.0);
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeGround), false, &Host);
		return Host.GetWorld()->LineTraceSingleByChannel(Hit, Point + Probe, Point - Probe,
		                                                COLLISION_TRACE_LANDSCAPE, Params) &&
			Hit.ImpactNormal.Z > 0.0;
	}

	bool CanSeePoint(const AActor& Host, const int32 Owner, const FVector& Point)
	{
		const URTSHostVisibilitySubsystem* const Grid = URTSHostVisibilitySubsystem::GetIfActive(&Host);
		if (IsValid(Grid))
		{
			uint8 VisibleMask = 0;
			return Grid->TryGetMaskAtLocation(Point, VisibleMask) && (VisibleMask & FRTSPlayers::GetFriendlyMask(Owner)) != 0;
		}
		// Solo and local previews may have no host grid. Require this host's actual vision in that case.
		const UFowComp* const Vision = Host.FindComponentByClass<UFowComp>();
		return IsValid(Vision) && Vision->IsActive() && not Vision->Retired() && Vision->GetIsVisionSource() &&
			Vision->GetVisionOwner() == Owner && Vision->GetVisionRadius() > 0.f &&
			FVector::DistSquared2D(Host.GetActorLocation(), Point) <= FMath::Square(Vision->GetVisionRadius());
	}

	FVector Feet(const ASquadUnit& Soldier)
	{
		FVector Location = Soldier.GetActorLocation();
		Location.Z -= Soldier.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		return Location;
	}

	TSet<ASquadUnit*> FindNearbySoldiers(const AActor& Host, const int32 Owner, const FVector& Centre,
	                                    const FVector& HalfExtents, const FQuat& Orientation)
	{
		FCollisionObjectQueryParams Objects;
		FRTSPlayerCollision::AddObjectTypesForOverlapLogic(Objects, FRTSPlayerCollision::GetOverlapLogicForHostilesOf(Owner));
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeSoldiers), false, &Host);
		TArray<FOverlapResult> Overlaps;
		Host.GetWorld()->OverlapMultiByObjectType(Overlaps, Centre, Orientation, Objects,
		                                          FCollisionShape::MakeBox(HalfExtents), Params);
		TSet<ASquadUnit*> Soldiers;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (ASquadUnit* const Soldier = Cast<ASquadUnit>(Overlap.GetActor()); IsValid(Soldier))
			{
				Soldiers.Add(Soldier);
			}
		}
		return Soldiers;
	}
}

bool PDMergeGifts::CanPlaceAt(const AActor& Host, const int32 Owner, const FPDGiftCast& Cast)
{
	return CheckPlacement(Host, Owner, Cast) == EPDMergeResult::Allowed;
}

EPDMergeResult PDMergeGifts::CheckPlacement(const AActor& Host, const int32 Owner, const FPDGiftCast& Cast,
                                           const FPDMergeSettings* Limits)
{
	const FVector Forward = Host.GetActorForwardVector().GetSafeNormal2D();
	const bool bRange = not Limits || InAimRange(Forward, Cast, *Limits);
#if RTS_WITH_MAP_TESTS
	static const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("PDMergeGiftCapture"))
		|| FParse::Param(FCommandLine::Get(), TEXT("PDMergeGuestFanCapture"));
#else
	constexpr bool bCapture = false;
#endif
	const bool bGround = (bRange || bCapture) && IsGroundPoint(Host, Cast.Aim);
	const bool bSight = (bGround || bCapture) && CanSeePoint(Host, Owner, Cast.Aim);
	FHitResult Blocker;
	int32 Passed = 0;
	const bool bClear = (bSight || bCapture) && HasClearAimLine(Host, Owner, Cast, bCapture ? &Blocker : nullptr, &Passed);
#if RTS_WITH_MAP_TESTS
	if (bCapture && Limits)
	{
		const double Distance = FVector::Dist2D(Cast.Origin, Cast.Aim);
		const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, Direction(Cast)), -1., 1.)));
		UE_LOG(LogTemp, Display,
			TEXT("PD_GIFT_PLACEMENT host=%s distance=%.2f min=%.2f max=%.2f angle=%.2f maxAngle=%.2f inRange=%d ground=%d sight=%d clear=%d passed=%d blocker=%s component=%s hit=%s"),
			*GetNameSafe(&Host), Distance, Limits->MinRangeCm, Limits->RangeCm, Angle,
			Cast.Shape == EPDGiftShape::Fan ? Limits->AimHalfAngleDegrees : 180., bRange, bGround, bSight, bClear, Passed,
			*GetNameSafe(Blocker.GetActor()), *GetNameSafe(Blocker.GetComponent()), *Blocker.ImpactPoint.ToString());
	}
#endif
	if (not bRange)
	{
		return EPDMergeResult::OutOfRange;
	}
	if (not bGround)
	{
		return EPDMergeResult::InvalidGround;
	}
	if (not bSight)
	{
		return EPDMergeResult::NoSight;
	}
	return bClear ? EPDMergeResult::Allowed : EPDMergeResult::AimBlocked;
}

TArray<PDMergeGifts::FGiftCandidate> PDMergeGifts::FindFanCandidates(
	const AActor& Host, const int32 Owner, const FPDGiftCast& Cast, const FPDMergeSettings& Settings)
{
	const TSet<ASquadUnit*> Nearby = FindNearbySoldiers(
		Host, Owner, Cast.Origin, FVector(Settings.RangeCm), FQuat::Identity);
	TArray<FGiftCandidate> Candidates;
	for (ASquadUnit* const Soldier : Nearby)
	{
		const FVector Location = Soldier->GetActorLocation();
		if (InFan(Cast, Settings, Location) && CanHit(*Soldier, Owner))
		{
			Candidates.Add(MakeCandidate(*Soldier, Feet(*Soldier), FVector::DistSquared2D(Cast.Origin, Location)));
		}
	}
	return Candidates;
}

PDMergeGifts::FWireSample PDMergeGifts::SampleWireSoldiers(
	const AActor& Host, const int32 Owner, const FPDGiftCast& Cast, const FPDMergeSettings& Settings,
	const FWireSample& Previous, const double Now)
{
	const double Padding = Settings.BurstRadiusCm + WireSweepMarginCm;
	const FVector HalfExtents(Settings.WireWidthCm * 0.5 + Padding,
	                          Settings.WireLengthCm * 0.5 + Padding, Settings.RangeCm);
	const TSet<ASquadUnit*> Nearby = FindNearbySoldiers(Host, Owner, Cast.Aim, HalfExtents, Direction(Cast).ToOrientationQuat());
	FWireSample Current;
	Current.Seconds = Now;
	for (ASquadUnit* const Soldier : Nearby)
	{
		if (CanHit(*Soldier, Owner))
		{
			Current.Feet.Add(Soldier, Feet(*Soldier));
		}
	}
	for (const auto& Entry : Previous.Feet)
	{
		ASquadUnit* const Soldier = Entry.Key.Get();
		if (not Current.Feet.Contains(Entry.Key) && IsValid(Soldier) && CanHit(*Soldier, Owner))
		{
			Current.Feet.Add(Entry.Key, Feet(*Soldier));
			Current.Departed.Add(Entry.Key);
		}
	}
	return Current;
}
