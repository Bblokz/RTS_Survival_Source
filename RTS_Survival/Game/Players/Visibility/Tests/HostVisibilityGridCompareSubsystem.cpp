// Copyright (C) Bas Blokzijl - All rights reserved.

#include "HostVisibilityGridCompareSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectHash.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowType.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSHostVisCompare, Log, All);

#if RTS_WITH_MAP_TESTS

namespace HostVisibilityComparePrivate
{
	const TCHAR* const CompareSwitch = TEXT("HostVisibilityGridCompare");
	constexpr float SampleIntervalSeconds = 1.f;
	constexpr float SummaryIntervalSeconds = 10.f;
	// A participant that joined the fog or moved past a cell this recently may still carry the fog's old answer:
	// the fog's answers come back from the GPU some frames after they were asked.
	constexpr float StaleWindowSeconds = 5.f;
	// A unit this close to the rim of the deciding circle may fall on either side: the grid is exact to a cell,
	// the fog on screen to a texel of its render target.
	constexpr float EdgeToleranceCells = 1.5f;
	constexpr float EdgeToleranceCm = 200.f;
	constexpr int32 MaxGrossDetails = 20;
	constexpr float NoSourceDistance = -1.f;
	constexpr float RatioLogIntervalSeconds = 60.f;
	// The histogram covers distance / radius from RatioMin up to RatioMin + BucketCount * RatioStep (1.20).
	constexpr double RatioMin = 0.60;
	constexpr double RatioStep = 0.02;
	// Keeps a ratio that lies on a bucket edge up to rounding in the bucket that starts there.
	constexpr double RatioEdgeSlack = 1.e-6;

	/** One fog participant as the sample sees it. */
	struct FParticipant
	{
		const UFowComp* FowComponent = nullptr;
		const AActor* Actor = nullptr;
		FVector2D Location = FVector2D::ZeroVector;
		// Zero when the participant gives nobody vision.
		float SourceRadius = 0.f;
		uint8 SourceOwnerBit = 0;
		bool bGivesHumanVision = false;
		bool bRecentlyChanged = false;
	};

	// Everything else that hides a unit (still spawning, parked, packed up) also turns its collision off; the
	// rule RTSFunctionLibrary::RTSIsVisibleTarget goes by.
	bool GetIsHiddenOnlyByFog(const AActor& Actor)
	{
		using DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog;
		return Actor.GetActorEnableCollision() && Actor.Tags.Contains(TagUnitHiddenByFog);
	}

	/**
	 * @brief Finds the vision circle that decides whether the players in PlayerBits see a location: the one the
	 * location lies deepest in, or, outside all of them, the one whose rim is nearest.
	 * @param OutDepth How far inside that circle the location lies; negative outside.
	 * @return The deciding source, or null when those players have no source at all.
	 */
	const FParticipant* FindDecidingSource(const TArray<FParticipant>& Participants, const FVector2D& Location,
	                                       const uint8 PlayerBits, float& OutDepth)
	{
		const FParticipant* DecidingSource = nullptr;
		OutDepth = 0.f;
		for (const FParticipant& EachParticipant : Participants)
		{
			if ((EachParticipant.SourceOwnerBit & PlayerBits) == 0)
			{
				continue;
			}
			const float Depth = EachParticipant.SourceRadius
				- static_cast<float>(FVector2D::Distance(EachParticipant.Location, Location));
			if (DecidingSource == nullptr || Depth > OutDepth)
			{
				DecidingSource = &EachParticipant;
				OutDepth = Depth;
			}
		}
		return DecidingSource;
	}

	/**
	 * @brief Finds the circle that decides whether a location is seen under one scale on every radius: the one
	 * with the smallest distance / radius. The location is seen under scale S exactly when that ratio is <= S.
	 * @param bHumanVisionSources True: the circles that light up the fog of player 1 (Fow_Active). False: the
	 * circles that give the enemy vision (Fow_PassiveEnemyVision). These are the two sets the fog on screen draws.
	 * @param OutRatio Distance / radius for that circle, unscaled radius.
	 * @return The circle, or null when there is none of that kind.
	 */
	const FParticipant* FindSourceOfSmallestRatio(const TArray<FParticipant>& Participants,
	                                              const FVector2D& Location, const bool bHumanVisionSources,
	                                              double& OutRatio)
	{
		const FParticipant* BestSource = nullptr;
		OutRatio = 0.0;
		for (const FParticipant& EachParticipant : Participants)
		{
			if (EachParticipant.SourceRadius <= 0.f || EachParticipant.bGivesHumanVision != bHumanVisionSources)
			{
				continue;
			}
			const double Ratio = FVector2D::Distance(EachParticipant.Location, Location)
				/ static_cast<double>(EachParticipant.SourceRadius);
			if (BestSource == nullptr || Ratio < OutRatio)
			{
				BestSource = &EachParticipant;
				OutRatio = Ratio;
			}
		}
		return BestSource;
	}

	/**
	 * @brief Counts one fog answer in the histogram. Left out: no circle of the other side at all, a ratio
	 * outside the histogram, and a unit or circle that joined or moved lately (its fog answer may be an old one).
	 */
	void AddRatioSample(const TArray<FParticipant>& Participants, const FParticipant& Participant,
	                    const bool bFogSaysSeen, FHostVisibilityRatioHistogram& Histogram)
	{
		double Ratio = 0.0;
		// A unit the fog of player 1 hides and shows is judged by player 1's circles, a unit of player 1 by the
		// enemy's.
		const FParticipant* Source = FindSourceOfSmallestRatio(
			Participants, Participant.Location, not Participant.bGivesHumanVision, Ratio);
		if (Source == nullptr || Participant.bRecentlyChanged || Source->bRecentlyChanged)
		{
			return;
		}
		const int32 Bucket = FMath::FloorToInt32((Ratio - RatioMin) / RatioStep + RatioEdgeSlack);
		if (Ratio < RatioMin || Bucket < 0 || Bucket >= FHostVisibilityRatioHistogram::BucketCount)
		{
			return;
		}
		if (bFogSaysSeen)
		{
			++Histogram.Seen[Bucket];
			return;
		}
		++Histogram.Hidden[Bucket];
	}

	/**
	 * @brief Logs the buckets of one side and the scale that fits them best: the bucket edge T for which
	 * "seen below T, hidden from T on" disagrees with the fewest samples. Ties go to the lowest edge; the highest
	 * edge with as few errors is logged with it.
	 */
	void LogRatioHistogram(const FHostVisibilityRatioHistogram& Histogram, const TCHAR* Side)
	{
		constexpr int32 BucketCount = FHostVisibilityRatioHistogram::BucketCount;
		int64 SeenFromEdgeOn = 0;
		int64 SampleCount = 0;
		for (int32 Bucket = 0; Bucket < BucketCount; ++Bucket)
		{
			UE_LOG(LogRTSHostVisCompare, Display, TEXT("RTS_HOST_VIS_RATIO side=%s bucket=%.2f seen=%lld hidden=%lld"),
			       Side, RatioMin + RatioStep * static_cast<double>(Bucket), Histogram.Seen[Bucket],
			       Histogram.Hidden[Bucket]);
			SeenFromEdgeOn += Histogram.Seen[Bucket];
			SampleCount += Histogram.Seen[Bucket] + Histogram.Hidden[Bucket];
		}
		// Edge 0 is RatioMin: everything counts as hidden, so every seen sample is an error.
		int64 HiddenBelowEdge = 0;
		int64 BestErrors = SeenFromEdgeOn;
		int32 BestEdge = 0;
		int32 LastBestEdge = 0;
		for (int32 Edge = 1; Edge <= BucketCount; ++Edge)
		{
			HiddenBelowEdge += Histogram.Hidden[Edge - 1];
			SeenFromEdgeOn -= Histogram.Seen[Edge - 1];
			const int64 Errors = HiddenBelowEdge + SeenFromEdgeOn;
			if (Errors < BestErrors)
			{
				BestErrors = Errors;
				BestEdge = Edge;
				LastBestEdge = Edge;
			}
			else if (Errors == BestErrors)
			{
				LastBestEdge = Edge;
			}
		}
		if (SampleCount == 0)
		{
			// No sample, no best edge: the lowest edge would read as a measured scale.
			UE_LOG(LogRTSHostVisCompare, Display,
			       TEXT("RTS_HOST_VIS_RATIO_BEST side=%s scale=none errors=0 tied_up_to=none samples=0"), Side);
			return;
		}
		UE_LOG(LogRTSHostVisCompare, Display,
		       TEXT("RTS_HOST_VIS_RATIO_BEST side=%s scale=%.2f errors=%lld tied_up_to=%.2f samples=%lld"), Side,
		       RatioMin + RatioStep * static_cast<double>(BestEdge), BestErrors,
		       RatioMin + RatioStep * static_cast<double>(LastBestEdge), SampleCount);
	}
}

bool UHostVisibilityGridCompareSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), HostVisibilityComparePrivate::CompareSwitch);
}

void UHostVisibilityGridCompareSubsystem::Deinitialize()
{
	LogSummary();
	LogRatioHistograms();
	Super::Deinitialize();
}

void UHostVisibilityGridCompareSubsystem::Tick(const float DeltaTime)
{
	using namespace HostVisibilityComparePrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float NowSeconds = World->GetTimeSeconds();
	if (M_LastSampleSeconds >= 0.f && NowSeconds - M_LastSampleSeconds < SampleIntervalSeconds)
	{
		return;
	}
	M_LastSampleSeconds = NowSeconds;
	TakeSample(NowSeconds);
	if (NowSeconds - M_LastSummarySeconds >= SummaryIntervalSeconds)
	{
		M_LastSummarySeconds = NowSeconds;
		LogSummary();
	}
	if (NowSeconds - M_LastRatioLogSeconds >= RatioLogIntervalSeconds)
	{
		M_LastRatioLogSeconds = NowSeconds;
		LogRatioHistograms();
	}
}

void UHostVisibilityGridCompareSubsystem::TakeSample(const float NowSeconds)
{
	using namespace HostVisibilityComparePrivate;
	using DeveloperSettings::GamePlay::FoW::TagUnitInEnemyVision;
	const UWorld* World = GetWorld();
	const URTSHostVisibilitySubsystem* Grid = URTSHostVisibilitySubsystem::GetIfActive(this);
	const AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	if (Grid == nullptr || not IsValid(FowManager) || Grid->GetRebuildCount() <= 0)
	{
		if (not bM_HasLoggedMissingGrid)
		{
			bM_HasLoggedMissingGrid = true;
			UE_LOG(LogRTSHostVisCompare, Display,
			       TEXT("RTS_HOST_VIS_COMPARE NOTE waiting grid_active=%d fog_manager=%d: nothing is compared until "
				       "the map has a fog manager and the grid was rebuilt once"),
			       Grid != nullptr ? 1 : 0, IsValid(FowManager) ? 1 : 0);
		}
		return;
	}
	++M_SampleIndex;
	M_GridSources = Grid->GetSourceCount();
	M_RebuildMicrosecondsAverage = Grid->GetTotalRebuildMicroseconds() / static_cast<double>(Grid->GetRebuildCount());
	M_RebuildMicrosecondsMax = Grid->GetMaxRebuildMicroseconds();
	const float CellSize = Grid->GetCellSize();

	TArray<UObject*> FowComponents;
	GetObjectsOfClass(UFowComp::StaticClass(), FowComponents, true, RF_ClassDefaultObject,
	                  EInternalObjectFlags::Garbage);
	TArray<FParticipant> Participants;
	Participants.Reserve(FowComponents.Num());
	for (UObject* EachObject : FowComponents)
	{
		UFowComp* FowComponent = Cast<UFowComp>(EachObject);
		const AActor* Actor = IsValid(FowComponent) ? FowComponent->GetOwner() : nullptr;
		if (not IsValid(Actor) || FowComponent->GetWorld() != World
			|| not FowManager->GetIsFowParticipant(FowComponent))
		{
			continue;
		}
		FParticipant Participant;
		Participant.FowComponent = FowComponent;
		Participant.Actor = Actor;
		const FVector ActorLocation = Actor->GetActorLocation();
		Participant.Location = FVector2D(ActorLocation.X, ActorLocation.Y);
		Participant.bGivesHumanVision = FowComponent->GetFowBehaviour() == EFowBehaviour::Fow_Active;
		if (FowComponent->GetIsVisionSource())
		{
			Participant.SourceRadius = FowComponent->GetVisionRadius();
			Participant.SourceOwnerBit = FRTSPlayers::GetPlayerBit(FowComponent->GetVisionOwner());
		}
		Participant.bRecentlyChanged = UpdateTrackAndGetIsRecentlyChanged(
			*FowComponent, Participant.Location, NowSeconds, CellSize);
		Participants.Add(Participant);
	}
	DropTracksOfLeftParticipants();

	const uint8 HumanFriendlyBits = FRTSPlayers::GetFriendlyMask(RTSPlayers::HumanPlayer);
	const float EdgeTolerance = CellSize * EdgeToleranceCells + EdgeToleranceCm;
	for (const FParticipant& EachParticipant : Participants)
	{
		const AActor& Actor = *EachParticipant.Actor;
		const bool bIsHidden = Actor.IsHidden();
		const bool bHasEnemyVisionTag = Actor.Tags.Contains(TagUnitInEnemyVision);
		// What the fog on screen decided, and the players whose grid bits must agree with it.
		bool bFogSaysSeen = false;
		uint8 ViewerBits = 0;
		if (EachParticipant.bGivesHumanVision)
		{
			bFogSaysSeen = bHasEnemyVisionTag;
			ViewerBits = RTSPlayers::AIPlayersMask;
		}
		else
		{
			if (bIsHidden && not GetIsHiddenOnlyByFog(Actor))
			{
				// Hidden by something other than the fog: the fog has no say.
				continue;
			}
			bFogSaysSeen = not bIsHidden;
			ViewerBits = HumanFriendlyBits;
		}
		AddRatioSample(Participants, EachParticipant, bFogSaysSeen,
		               EachParticipant.bGivesHumanVision ? M_ActiveRatios : M_PassiveRatios);
		const uint8 Mask = Grid->GetMaskAtLocation(FVector(EachParticipant.Location.X, EachParticipant.Location.Y, 0.0));
		const bool bGridSaysSeen = (Mask & ViewerBits) != 0;
		++M_Samples;
		if (bFogSaysSeen == bGridSaysSeen)
		{
			++M_Matches;
			continue;
		}

		float Depth = 0.f;
		const FParticipant* DecidingSource = FindDecidingSource(
			Participants, EachParticipant.Location, ViewerBits, Depth);
		if (DecidingSource != nullptr && FMath::Abs(Depth) <= EdgeTolerance)
		{
			++M_EdgeMismatches;
			continue;
		}
		if (EachParticipant.bRecentlyChanged || (DecidingSource != nullptr && DecidingSource->bRecentlyChanged))
		{
			++M_StaleMismatches;
			continue;
		}
		++M_GrossMismatches;
		if (M_GrossDetailsLogged >= MaxGrossDetails)
		{
			continue;
		}
		++M_GrossDetailsLogged;
		const float SourceDistance = DecidingSource != nullptr
			                             ? static_cast<float>(FVector2D::Distance(
				                             DecidingSource->Location, EachParticipant.Location))
			                             : NoSourceDistance;
		UE_LOG(LogRTSHostVisCompare, Warning,
		       TEXT("RTS_HOST_VIS_COMPARE GROSS actor=%s owner=%d vision_owner=%d kind=%s hidden=%d "
			       "enemy_vision_tag=%d mask=%d fog_seen=%d grid_seen=%d nearest_source=%s "
			       "nearest_source_distance=%.0f nearest_source_radius=%.0f time=%.1f"),
		       *Actor.GetName(), FRTSPlayers::GetOwningPlayerOfActor(&Actor),
		       EachParticipant.FowComponent->GetVisionOwner(),
		       EachParticipant.bGivesHumanVision ? TEXT("active") : TEXT("passive"), bIsHidden ? 1 : 0,
		       bHasEnemyVisionTag ? 1 : 0, Mask, bFogSaysSeen ? 1 : 0, bGridSaysSeen ? 1 : 0,
		       DecidingSource != nullptr ? *DecidingSource->Actor->GetName() : TEXT("none"), SourceDistance,
		       DecidingSource != nullptr ? DecidingSource->SourceRadius : NoSourceDistance, NowSeconds);
	}
}

bool UHostVisibilityGridCompareSubsystem::UpdateTrackAndGetIsRecentlyChanged(
	const UObject& FowComponent, const FVector2D& Location, const float NowSeconds, const float CellSize)
{
	FHostVisibilityCompareTrack& Track = M_Tracks.FindOrAdd(FObjectKey(&FowComponent));
	const bool bJustJoined = Track.LastSeenSample == INDEX_NONE;
	if (bJustJoined || FVector2D::Distance(Location, Track.AnchorLocation) > CellSize)
	{
		Track.AnchorLocation = Location;
		Track.LastChangeSeconds = NowSeconds;
	}
	Track.LastSeenSample = M_SampleIndex;
	return NowSeconds - Track.LastChangeSeconds <= HostVisibilityComparePrivate::StaleWindowSeconds;
}

void UHostVisibilityGridCompareSubsystem::DropTracksOfLeftParticipants()
{
	for (auto TrackIterator = M_Tracks.CreateIterator(); TrackIterator; ++TrackIterator)
	{
		if (TrackIterator.Value().LastSeenSample != M_SampleIndex)
		{
			TrackIterator.RemoveCurrent();
		}
	}
}

void UHostVisibilityGridCompareSubsystem::LogSummary() const
{
	UE_LOG(LogRTSHostVisCompare, Display,
	       TEXT("RTS_HOST_VIS_COMPARE samples=%lld match=%lld edge=%lld stale=%lld gross=%lld sources=%d "
		       "rebuild_us_avg=%.1f rebuild_us_max=%.1f"),
	       M_Samples, M_Matches, M_EdgeMismatches, M_StaleMismatches, M_GrossMismatches, M_GridSources,
	       M_RebuildMicrosecondsAverage, M_RebuildMicrosecondsMax);
}

void UHostVisibilityGridCompareSubsystem::LogRatioHistograms() const
{
	HostVisibilityComparePrivate::LogRatioHistogram(M_PassiveRatios, TEXT("passive"));
	HostVisibilityComparePrivate::LogRatioHistogram(M_ActiveRatios, TEXT("active"));
}

#else

bool UHostVisibilityGridCompareSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UHostVisibilityGridCompareSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UHostVisibilityGridCompareSubsystem::Tick(const float DeltaTime)
{
}

void UHostVisibilityGridCompareSubsystem::TakeSample(const float NowSeconds)
{
}

bool UHostVisibilityGridCompareSubsystem::UpdateTrackAndGetIsRecentlyChanged(
	const UObject& FowComponent, const FVector2D& Location, const float NowSeconds, const float CellSize)
{
	return false;
}

void UHostVisibilityGridCompareSubsystem::DropTracksOfLeftParticipants()
{
}

void UHostVisibilityGridCompareSubsystem::LogSummary() const
{
}

void UHostVisibilityGridCompareSubsystem::LogRatioHistograms() const
{
}

#endif

TStatId UHostVisibilityGridCompareSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHostVisibilityGridCompareSubsystem, STATGROUP_Tickables);
}
