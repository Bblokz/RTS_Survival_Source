#include "CoverFinderWorldSubsystem.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Behaviours/Derived/InfantryStress/InfantryStressBehaviour.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/MeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationData.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationSystem.h"
#include "PhysicsEngine/BodyInstance.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderDeveloperSettings.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorker.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverSocketSource.h"
#include "RTS_Survival/Navigation/RTSNavAgentRegistery/RTSNavAgentRegistery.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShowFlags.h"
#include "UnrealClient.h"
DEFINE_LOG_CATEGORY_STATIC(LogRTSCoverFinder, Log, All);
DECLARE_STATS_GROUP(TEXT("RTS Cover Finder"), STATGROUP_RTSCoverFinder, STATCAT_Advanced);
DECLARE_CYCLE_STAT(TEXT("Game-thread sampling"), STAT_RTSCoverFinder_GameThreadSampling, STATGROUP_RTSCoverFinder);
DECLARE_CYCLE_STAT(TEXT("Tactical cover updates"), STAT_RTSCoverFinder_TacticalUpdates, STATGROUP_RTSCoverFinder);
namespace CoverFinderWorldSubsystemPrivate
{
	constexpr float FullCircleDegrees = 360.0f;
	constexpr float SurfaceDistanceToleranceRatio = 0.65f;
	constexpr float MinimumSurfaceDistanceTolerance = 40.0f;
	// A map without populated infantry navigation (menus, the campaign map) postpones the scan; the retries
	// slow down to this interval so such maps do not query navigation every second.
	constexpr float FirstPostponedScanRetrySeconds = 1.0f;
	constexpr float MaxPostponedScanRetrySeconds = 8.0f;
	// Above this footprint an object's scan area is cut down to the navigation tiles it overlaps.
	constexpr float LargeObjectFootprintSquareCentimeters = 2500.0f * 10000.0f;
	// A body whose collision bounds shifted less than this between two scans has not moved: physics settling of a
	// parked vehicle stays below it.
	constexpr float ChangedBodyBoundsTolerance = 10.0f;
	bool GetHaveBodyBoundsChanged(const FBox& PreviousBounds, const FBox& CurrentBounds)
	{
		return not PreviousBounds.Min.Equals(CurrentBounds.Min, ChangedBodyBoundsTolerance) ||
			not PreviousBounds.Max.Equals(CurrentBounds.Max, ChangedBodyBoundsTolerance);
	}

	/** Names a body whose collision bounds the changed-area rescan cannot use, so its owner can be found and fixed. */
	void LogUnusableBodyBounds(
		const UPrimitiveComponent* Component,
		const int32 ItemIndex,
		const FBox& CollisionBounds,
		const TCHAR* Reason)
	{
		UE_LOG(LogRTSCoverFinder, Warning,
			TEXT("RTS_COVER_UNUSABLE_BODY_BOUNDS reason=%s actor=%s component=%s item=%d min=(%s) max=(%s)"),
			Reason,
			*GetNameSafe(IsValid(Component) ? Component->GetOwner() : nullptr),
			*GetNameSafe(Component),
			ItemIndex,
			*CollisionBounds.Min.ToString(),
			*CollisionBounds.Max.ToString());
	}

	/**
	 * -CoverChangedAreaVerify: every rescan is full and also logs how a partial merge would have differed.
	 * -CoverChangedAreaVerify=N: rescans stay partial and every Nth is full, so the logged difference includes what
	 * the kept cover drifted over the partial rescans in between.
	 * @return The verification period in rescans; zero when not verifying.
	 */
	int32 GetChangedAreaVerificationPeriod()
	{
		static const int32 VerificationPeriod = []()
		{
			int32 RequestedPeriod = 0;
			if (FParse::Value(FCommandLine::Get(), TEXT("CoverChangedAreaVerify="), RequestedPeriod))
			{
				return FMath::Max(1, RequestedPeriod);
			}
			return FParse::Param(FCommandLine::Get(), TEXT("CoverChangedAreaVerify")) ? 1 : 0;
		}();
		return VerificationPeriod;
	}

	/** @return True when kept cover found with the first settings may be merged with a scan using the second. */
	bool GetAreChangedAreaSettingsEqual(
		const FCoverFinderSettingsSnapshot& KeptSettings,
		const FCoverFinderSettingsSnapshot& ScanSettings)
	{
		return KeptSettings.SearchGridSpacing == ScanSettings.SearchGridSpacing &&
			KeptSettings.MinimumCrouchCoverHeight == ScanSettings.MinimumCrouchCoverHeight &&
			KeptSettings.MaximumCoverSearchDistance == ScanSettings.MaximumCoverSearchDistance &&
			KeptSettings.GridAxisLookDistance == ScanSettings.GridAxisLookDistance &&
			KeptSettings.StandingPeekGapWidth == ScanSettings.StandingPeekGapWidth &&
			KeptSettings.StandingPeekEdgeInset == ScanSettings.StandingPeekEdgeInset &&
			KeptSettings.CoverPointSpacing == ScanSettings.CoverPointSpacing &&
			KeptSettings.StandingSpaceRadius == ScanSettings.StandingSpaceRadius &&
			KeptSettings.StandingSpaceHeight == ScanSettings.StandingSpaceHeight &&
			KeptSettings.StandingSpaceFloorClearance == ScanSettings.StandingSpaceFloorClearance &&
			KeptSettings.bFindProneCover == ScanSettings.bFindProneCover &&
			KeptSettings.ProneCoverMaximumHeight == ScanSettings.ProneCoverMaximumHeight &&
			KeptSettings.ProneCoverStandOff == ScanSettings.ProneCoverStandOff &&
			KeptSettings.bReaimSlantedHits == ScanSettings.bReaimSlantedHits &&
			KeptSettings.bFindOpenFrameCover == ScanSettings.bFindOpenFrameCover &&
			KeptSettings.AgentRadius == ScanSettings.AgentRadius &&
			KeptSettings.AgentHeight == ScanSettings.AgentHeight;
	}
	// Objects wider than this are walls and wrecks, not trees whose trunk is worth looking for.
	constexpr float MaximumObjectWidthForTrunkMeasurement = 2000.0f;
	constexpr int32 TrunkMeasurementRayCount = 8;
	// With fewer rays hitting, the pivot is not inside anything solid at crouch height.
	constexpr int32 MinimumTrunkMeasurementHits = 4;
	constexpr float TrunkGroundSearchExtent = 250.0f;
	constexpr float TrunkRemeasureDistance = 10.0f;
	// Two re-aimed probes closer together than this, looking the same way, would find the same cover.
	constexpr float ReaimDeduplicationCellSize = 45.0f;
	constexpr float ReaimDeduplicationYawStepDegrees = 30.0f;
	constexpr float CapsuleGroundClearance = 3.0f;
	constexpr float GapContinuityProbeStep = 10.0f;
	constexpr float DebugPointHeight = 45.0f;
	constexpr float DebugSphereRadius = 18.0f;
	constexpr float DebugNormalLength = 85.0f;
	constexpr float DebugArrowHeadSize = 18.0f;
	constexpr float DebugLineThickness = 4.0f;
	constexpr float CaptureMinimumHeight = 1800.0f;
	constexpr float CaptureHeightScale = 0.85f;
	constexpr float CaptureMaximumHeight = 50000.0f;
	constexpr int32 CaptureFrameDelay = 3;
	constexpr int32 StandingEdgeRefinementSteps = 3;
	// Worst case for one direction, including the edge refinement traces of both sides.
	// Heights at which an open frame is probed, and how many of them must hit a beam for it to count as cover.
	constexpr float OpenFrameProbeHeights[] = {30.0f, 50.0f, 70.0f, 90.0f};
	constexpr int32 MinimumOpenFrameHits = 2;
	// The frame probes, the fire-over probe, and the projection and room check of the cover location.
	constexpr int32 OpenFrameQueryCount = UE_ARRAY_COUNT(OpenFrameProbeHeights) + 4;
	// The fire-over probe, the projection of the lying position and the check of its room.
	constexpr int32 ProneCoverQueryCount = 3;
	constexpr int32 MaximumQueriesForOneDirection = 105 + StandingEdgeRefinementSteps * 2 + OpenFrameQueryCount
		+ ProneCoverQueryCount;
	// The sample position is used as it is when it already lies this close to the wanted stand-off.
	constexpr float ProneStandOffTolerance = 20.0f;
	// Room a lying soldier needs: a low capsule along the body, clear of the roots and rubble it lies in.
	constexpr float ProneBodyRadius = 18.0f;
	constexpr float ProneBodyHalfLength = 75.0f;
	constexpr float ProneBodyCenterHeight = 45.0f;
	// The body reaches further back from the soldier's middle than forward of it.
	constexpr float ProneBodyCenterBackOffset = 35.0f;
	constexpr float ProneFiringHeight = 70.0f;
	// World checks of new prone companions per publication; the rest follow with the next scans.
	constexpr int32 MaximumProneCompanionChecksPerPublication = 32;
	const FVector ProneCompanionProjectionExtent(60.0f, 60.0f, 150.0f);
	constexpr float CoverSpatialCellSize = 500.0f;
	constexpr float CrouchFiringHeight = 150.0f;
	constexpr float StandingFiringHeight = 160.0f;
	constexpr int32 MaximumCandidateLaneTests = 8;
	// Prone points get their own, smaller share of the firing-lane tests of one search.
	constexpr int32 MaximumProneCandidateLaneTests = 4;

	/**
	 * Hands out the firing-lane tests of one cover search. Prone points are counted apart from the rest, so
	 * the many prone points of rolling ground add choice without pushing a crouch or standing point out.
	 */
	struct FCoverLaneTestBudget
	{
		int32 RegularTestCount = 0;
		int32 ProneTestCount = 0;

		bool TryTakeTest(const ERTSCoverType CoverType)
		{
			const bool bIsProne = CoverType == ERTSCoverType::Prone;
			int32& TestCount = bIsProne ? ProneTestCount : RegularTestCount;
			if (TestCount >= (bIsProne ? MaximumProneCandidateLaneTests : MaximumCandidateLaneTests))
			{
				return false;
			}
			++TestCount;
			return true;
		}
	};
	const FColor CrouchCoverColor(173, 216, 230);
	const FColor StandingCoverColor(255, 165, 0);
	const FColor TrenchCoverColor(220, 30, 30);
	const FColor ProneCoverColor(160, 60, 220);
	// How far a trench socket may sit from the navmesh and still be moved onto it.
	const FVector CoverSocketProjectionExtent(120.0f, 120.0f, 250.0f);

	// How long a revoked point is remembered; longer than any soldier takes to notice.
	constexpr float RevokedCoverPointMemorySeconds = 30.0f;

	// How long to wait before reading an actor's sockets again when some could not be placed, and how often.
	constexpr float ActorSocketCoverRetrySeconds = 3.0f;
	// A spawned actor's sockets are read again this many times, ActorSocketCoverRetrySeconds apart, so a navmesh
	// rebuild that takes longer under load still moves the points out of the actor's own nav area.
	constexpr int32 SpawnedSocketCoverRereads = 3;
	// Stepping a socket back from its cover to the navmesh: the step, and a projection box only as wide as it.
	constexpr float CoverSocketStepBackInterval = 10.0f;
	const FVector CoverSocketStepBackProjectionExtent(5.0f, 5.0f, 250.0f);
	constexpr int32 MaximumActorSocketCoverRetries = 5;

	// The walk-to spot of an actor socket: tried where the actor says, then further out from the wall.
	constexpr float ActorSocketApproachExtraDistances[] = {0.0f, 90.0f, 180.0f, 300.0f};
	const FVector ActorSocketApproachProjectionExtent(80.0f, 80.0f, 250.0f);
	// Where the street is looked for in front of that spot, to prove infantry can walk to it.
	constexpr float ActorSocketStreetDistances[] = {900.0f, 1500.0f, 2500.0f};
	const FVector ActorSocketStreetProjectionExtent(400.0f, 400.0f, 400.0f);

	FCoverSocketNameParts BuildCoverSocketNameParts(const URTSCoverFinderDeveloperSettings& CoverSettings)
	{
		FCoverSocketNameParts NameParts;
		NameParts.Trench = CoverSettings.M_TrenchCoverSocketNamePart;
		NameParts.Crouch = CoverSettings.M_CrouchCoverSocketNamePart;
		NameParts.StandingLeft = CoverSettings.M_StandingLeftCoverSocketNamePart;
		NameParts.StandingRight = CoverSettings.M_StandingRightCoverSocketNamePart;
		NameParts.Prone = CoverSettings.M_ProneCoverSocketNamePart;
		return NameParts;
	}

	// A cover socket may sit a little above the ground it belongs to, but navmesh further below it than this
	// belongs to something else.
	constexpr float MaximumNavigationDepthBelowCoverSocket = 60.0f;

	// How often a stressed soldier checks what he should be doing.
	constexpr float StressTickSeconds = 0.2f;

	// The first mesh of an actor is the one whose sockets mark its cover. Mesh components without any socket are
	// passed over: a blueprint often leaves an inherited mesh component empty, and its health bar widget is a
	// mesh component too.
	struct FLoadedSocketCoverClass
	{
		UClass* ActorClass = nullptr;
		bool bSnapSoldiersToSockets = false;
	};

	// The listed class closest to the actor's own decides, so a subclass listed again overrules its parent.
	const FLoadedSocketCoverClass* FindMostDerivedSocketCoverClass(
		const AActor& CoverActor,
		const TArray<FLoadedSocketCoverClass>& SocketCoverClasses)
	{
		const FLoadedSocketCoverClass* MostDerivedClass = nullptr;
		for (const FLoadedSocketCoverClass& SocketCoverClass : SocketCoverClasses)
		{
			if (not CoverActor.IsA(SocketCoverClass.ActorClass))
			{
				continue;
			}
			if (MostDerivedClass == nullptr || SocketCoverClass.ActorClass->IsChildOf(MostDerivedClass->ActorClass))
			{
				MostDerivedClass = &SocketCoverClass;
			}
		}
		return MostDerivedClass;
	}

	const UMeshComponent* FindFirstMeshWithSockets(const AActor& CoverActor)
	{
		TInlineComponentArray<UMeshComponent*> MeshComponents(&CoverActor);
		for (const UMeshComponent* MeshComponent : MeshComponents)
		{
			if (IsValid(MeshComponent) && MeshComponent->HasAnySockets())
			{
				return MeshComponent;
			}
		}
		return nullptr;
	}

	FColor GetCoverDebugColor(const ERTSCoverType CoverType)
	{
		switch (CoverType)
		{
		case ERTSCoverType::Crouch:
			return CrouchCoverColor;
		case ERTSCoverType::TrenchStandUp:
			return TrenchCoverColor;
		case ERTSCoverType::Prone:
			return ProneCoverColor;
		case ERTSCoverType::StandingLeft:
		case ERTSCoverType::StandingRight:
		default:
			return StandingCoverColor;
		}
	}

	const FCollisionObjectQueryParams& GetAllCoverObjectQueryParams()
	{
		static const FCollisionObjectQueryParams ObjectQueryParams = []()
		{
			FCollisionObjectQueryParams NewObjectQueryParams;
			NewObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
			NewObjectQueryParams.AddObjectTypesToQuery(ECC_WorldDynamic);
			NewObjectQueryParams.AddObjectTypesToQuery(ECC_PhysicsBody);
			NewObjectQueryParams.AddObjectTypesToQuery(ECC_Vehicle);
			// Hull boxes of enemy vehicles; those of the player are on ECC_Vehicle.
			NewObjectQueryParams.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY_HULL);
			NewObjectQueryParams.AddObjectTypesToQuery(ECC_Destructible);
			NewObjectQueryParams.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
			NewObjectQueryParams.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
			return NewObjectQueryParams;
		}();
		return ObjectQueryParams;
	}

	/** Soldiers and what they carry stand on cover points all the time and must never change the published cover. */
	bool GetIsInfantryActor(const AActor* Actor)
	{
		if (not IsValid(Actor))
		{
			return false;
		}
		// Actors that must not give cover are passed over like soldiers.
		return Actor->ActorHasTag(RTSCoverFinderConstants::NoCoverActorTag) ||
			IsValid(Cast<ACharacter>(Actor)) ||
			IsValid(Cast<ACharacter>(Actor->GetAttachParentActor())) ||
			IsValid(Cast<ACharacter>(Actor->GetOwner()));
	}

	bool GetIsLandscapeComponent(const UPrimitiveComponent* PrimitiveComponent)
	{
		return IsValid(PrimitiveComponent)
			&& PrimitiveComponent->GetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE) == ECR_Block;
	}

	FCollisionQueryParams BuildCoverCollisionQueryParams();

	void AppendEnvironmentScanBounds(
		const FBox& CollisionBounds,
		const float HorizontalExpansion,
		TArray<FBox>& OutEnvironmentBounds)
	{
		if (CollisionBounds.IsValid == 0)
		{
			return;
		}
		FBox EnvironmentBounds = CollisionBounds;
		EnvironmentBounds.Min.X -= HorizontalExpansion;
		EnvironmentBounds.Min.Y -= HorizontalExpansion;
		EnvironmentBounds.Max.X += HorizontalExpansion;
		EnvironmentBounds.Max.Y += HorizontalExpansion;
		EnvironmentBounds.Max.Z = EnvironmentBounds.Min.Z;
		OutEnvironmentBounds.Add(EnvironmentBounds);
	}

	bool TraceEnvironmentCover(
		UWorld& World,
		const FVector& TraceStart,
		const FVector& TraceEnd,
		FHitResult& OutHitResult)
	{
		TArray<FHitResult> HitResults;
		if (not World.LineTraceMultiByObjectType(
			HitResults,
			TraceStart,
			TraceEnd,
			GetAllCoverObjectQueryParams(),
			BuildCoverCollisionQueryParams()))
		{
			return false;
		}

		HitResults.Sort([](const FHitResult& Left, const FHitResult& Right)
		{
			return Left.Distance < Right.Distance;
		});
		for (const FHitResult& HitResult : HitResults)
		{
			if (GetIsLandscapeComponent(HitResult.GetComponent()) ||
				GetIsInfantryActor(HitResult.GetActor()))
			{
				continue;
			}
			OutHitResult = HitResult;
			return true;
		}
		return false;
	}

	bool TraceAllCoverProviders(
		UWorld& World,
		const FVector& TraceStart,
		const FVector& TraceEnd,
		FHitResult& OutHitResult)
	{
		TArray<FHitResult> HitResults;
		if (not World.LineTraceMultiByObjectType(
			HitResults,
			TraceStart,
			TraceEnd,
			GetAllCoverObjectQueryParams(),
			BuildCoverCollisionQueryParams()))
		{
			return false;
		}
		HitResults.Sort([](const FHitResult& Left, const FHitResult& Right)
		{
			return Left.Distance < Right.Distance;
		});
		for (const FHitResult& HitResult : HitResults)
		{
			if (GetIsInfantryActor(HitResult.GetActor()))
			{
				continue;
			}
			OutHitResult = HitResult;
			return true;
		}
		return false;
	}

	bool GetHasNonInfantryOverlap(
		const UWorld& World,
		const FVector& ShapeCenter,
		const FCollisionShape& CollisionShape)
	{
		TArray<FOverlapResult> Overlaps;
		World.OverlapMultiByObjectType(
			Overlaps,
			ShapeCenter,
			FQuat::Identity,
			GetAllCoverObjectQueryParams(),
			CollisionShape,
			BuildCoverCollisionQueryParams());
		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (not GetIsInfantryActor(Overlap.GetActor()))
			{
				return true;
			}
		}
		return false;
	}

	FCollisionQueryParams BuildCoverCollisionQueryParams()
	{
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTSCoverFinder), true);
		QueryParams.bFindInitialOverlaps = true;
		return QueryParams;
	}

	FCollisionQueryParams BuildCoverOverlapQueryParams()
	{
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTSCoverFinderBounds), false);
		QueryParams.bFindInitialOverlaps = true;
		return QueryParams;
	}

	FVector GetSearchDirection(const int32 DirectionIndex)
	{
		const float DirectionAngleDegrees = FullCircleDegrees
			* static_cast<float>(DirectionIndex)
			/ static_cast<float>(RTSCoverFinderConstants::SearchDirectionCount);
		const float DirectionAngleRadians = FMath::DegreesToRadians(DirectionAngleDegrees);
		return FVector(FMath::Cos(DirectionAngleRadians), FMath::Sin(DirectionAngleRadians), 0.0f);
	}

	FVector GetStandingSideDirection(const FVector& SearchDirection, const ERTSCoverType CoverType)
	{
		const FVector RightDirection = FVector::CrossProduct(FVector::UpVector, SearchDirection).GetSafeNormal();
		return CoverType == ERTSCoverType::StandingLeft ? -RightDirection : RightDirection;
	}

	FString BuildDefaultScreenshotName(const UWorld& World)
	{
		const FString SafeMapName = FPaths::MakeValidFileName(World.GetMapName());
		return FString::Printf(TEXT("CoverFinder_%s.png"), *SafeMapName);
	}

	URTSCoverFinderWorldSubsystem* GetCoverSubsystem(UWorld* World)
	{
		URTSCoverFinderWorldSubsystem* GameCoverSubsystem = nullptr;
		if (IsValid(GEngine))
		{
			for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
			{
				UWorld* CandidateWorld = WorldContext.World();
				if (not IsValid(CandidateWorld) || not CandidateWorld->HasBegunPlay())
				{
					continue;
				}
				if (CandidateWorld->WorldType == EWorldType::Game ||
					CandidateWorld->WorldType == EWorldType::PIE)
				{
					GameCoverSubsystem = CandidateWorld->GetSubsystem<URTSCoverFinderWorldSubsystem>();
				}
			}
		}
		return IsValid(GameCoverSubsystem)
			? GameCoverSubsystem
			: IsValid(World) ? World->GetSubsystem<URTSCoverFinderWorldSubsystem>() : nullptr;
	}

	void RunCoverReportCommand(const TArray<FString>&, UWorld* World)
	{
		URTSCoverFinderWorldSubsystem* CoverSubsystem = GetCoverSubsystem(World);
		if (not IsValid(CoverSubsystem))
		{
			UE_LOG(LogRTSCoverFinder, Error, TEXT("RTS.CoverFinder.Report failed: subsystem is unavailable."));
			return;
		}
		CoverSubsystem->LogPerformanceReport();
	}

	void RunCoverRescanCommand(const TArray<FString>&, UWorld* World)
	{
		URTSCoverFinderWorldSubsystem* CoverSubsystem = GetCoverSubsystem(World);
		if (not IsValid(CoverSubsystem))
		{
			UE_LOG(LogRTSCoverFinder, Error, TEXT("RTS.CoverFinder.Rescan failed: subsystem is unavailable."));
			return;
		}
		CoverSubsystem->ForceRescan();
	}

	void RunCoverCaptureCommand(const TArray<FString>& Arguments, UWorld* World)
	{
		URTSCoverFinderWorldSubsystem* CoverSubsystem = GetCoverSubsystem(World);
		if (not IsValid(CoverSubsystem))
		{
			UE_LOG(LogRTSCoverFinder, Error, TEXT("RTS.CoverFinder.Capture failed: subsystem is unavailable."));
			return;
		}
		const FString ScreenshotName = Arguments.IsEmpty() ? FString() : Arguments[0];
		CoverSubsystem->RequestDebugCapture(ScreenshotName);
	}

	void RunTestCoverValidationCommand(const TArray<FString>& Arguments, UWorld* World)
	{
		URTSCoverFinderWorldSubsystem* CoverSubsystem = GetCoverSubsystem(World);
		if (not IsValid(CoverSubsystem))
		{
			UE_LOG(LogRTSCoverFinder, Error, TEXT("RTS.CoverFinder.ValidateTestCover failed: subsystem is unavailable."));
			return;
		}
		constexpr float DefaultValidationDelaySeconds = 15.0f;
		const float DelaySeconds = Arguments.IsEmpty()
			? DefaultValidationDelaySeconds
			: FMath::Max(1.0f, FCString::Atof(*Arguments[0]));
		const bool bCaptureScreenshot = Arguments.Num() > 1 && Arguments[1].Equals(TEXT("capture"));
		CoverSubsystem->RequestTestCoverValidation(DelaySeconds, bCaptureScreenshot);
	}

	FAutoConsoleCommandWithWorldAndArgs GCoverFinderReportCommand(
		TEXT("RTS.CoverFinder.Report"),
		TEXT("Logs the latest cover scan counts and measured game-thread/worker timings."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunCoverReportCommand));

	FAutoConsoleCommandWithWorldAndArgs GCoverFinderRescanCommand(
		TEXT("RTS.CoverFinder.Rescan"),
		TEXT("Requests another cover scan after the active generation completes."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunCoverRescanCommand));

	FAutoConsoleCommandWithWorldAndArgs GCoverFinderCaptureCommand(
		TEXT("RTS.CoverFinder.Capture"),
		TEXT("Rescans, frames the cover points from above, and saves a debug screenshot. Optional filename argument."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunCoverCaptureCommand));

	FAutoConsoleCommandWithWorldAndArgs GCoverFinderValidateTestCoverCommand(
		TEXT("RTS.CoverFinder.ValidateTestCover"),
		TEXT("Runs the TestCover scenario: waits for the cover scan, checks idle cover after the given seconds, then walks the enemy into contact and checks cover use in combat. Add 'capture' as the second argument."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunTestCoverValidationCommand));
}

void FCoverFinderSamplingState::Reset()
{
	SampleLocations.Reset();
	FocusedSamples.Reset();
	PendingTrunkMeasurements.Reset();
	ReaimedSampleCount = 0;
	FarSurfaceSampleCount = 0;
	MeasuredTrunkCount = 0;
	ReusedRingObstacleCount = 0;
	CurrentObstacleCacheId = 0;
	CurrentOriginLocation = FVector::ZeroVector;
	bCurrentFromThinObstacleRing = false;
	QueuedReaimKeys.Reset();
	ObservationChunk.Reset();
	CurrentObservation = FCoverProbeObservation();
	CurrentFocusDirection = FVector::ZeroVector;
	NextSampleIndex = 0;
	CurrentDirectionIndex = 0;
	bHasCurrentObservation = false;
}

void FCoverFinderPerformanceAccumulator::Reset(const double StartSeconds)
{
	ScanStartSeconds = StartSeconds;
	TotalGameThreadSeconds = 0.0;
	MaximumGameThreadFrameSeconds = 0.0;
	SamplingFrameCount = 0;
	ProjectedSampleCount = 0;
	WorldQueryCount = 0;
	StandingSurfaceDirectionCount = 0;
	StandingOpeningCount = 0;
	ValidatedStandingGapCount = 0;
}

bool URTSCoverFinderWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld))
	{
		return false;
	}
	// A preview world has no match and no game instance: there is nobody to find cover for.
	return OuterWorld->IsGameWorld() && OuterWorld->WorldType != EWorldType::GamePreview;
}

void URTSCoverFinderWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(LogRTSCoverFinder, Display, TEXT("RTS_COVER_INITIALIZED world=%s"), *GetNameSafe(GetWorld()));
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		RegisterExplainConsoleCommand();
	}
	M_Worker = MakeUnique<FCoverFinderWorker>();
	if (M_Worker->Start())
	{
		return;
	}

	RTSFunctionLibrary::ReportError(TEXT("Cover finder worker thread could not be created."));
	M_Worker.Reset();
}

void URTSCoverFinderWorldSubsystem::Deinitialize()
{
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UnregisterExplainConsoleCommand();
	}
	RestoreCaptureLighting();
	if (M_Worker != nullptr)
	{
		M_Worker->StopAndWait();
		M_Worker.Reset();
	}
	M_SamplingState.Reset();
	M_PendingThinObstacleSamples.Reset();
	M_PendingReusedRingCandidates.Reset();
	M_PendingTrunkMeasurements.Reset();
	M_ProneCompanionCache.Reset();
	M_ThinObstacleCaches.Reset();
	M_ObstacleKeysByCacheId.Reset();
	M_ChangedArea = FCoverChangedAreaState();
	M_CoverPoints.Reset();
	M_LandscapeCoverPoints.Reset();
	M_EnvironmentCoverPoints.Reset();
	M_AuthoredCoverProviders.Reset();
	M_SocketCoverProviders.Reset();
	M_StressedUnits.Reset();
	M_FreeStressBehaviours.Reset();
	M_SprayMontages.Reset();
	M_BlockingProviderActors.Reset();
	M_BlockingProviderHandles.Reset();
	M_CoverPointIndices.Reset();
	M_CoverSpatialGrid.Reset();
	M_CoverReservations.Reset();
	M_UnreachableCoverPointExpiry.Reset();
	M_RegisteredSquadUnits.Reset();
	M_CachedNavigationTileBounds.Reset();
	Super::Deinitialize();
}

void URTSCoverFinderWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Loaded while the map starts, so the first soldier that gets stressed does not pay for it mid-fight.
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (IsValid(CoverSettings) && CoverSettings->bM_EnableInfantryStress)
	{
		GetInfantryStressBehaviourClass();
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		constexpr float DefaultCommandLineValidationDelaySeconds = 20.0f;
		UE_LOG(
			LogRTSCoverFinder,
			Display,
			TEXT("RTS_COVER_WORLD_BEGIN_PLAY world=%s paused=%s"),
			*InWorld.GetName(),
			InWorld.IsPaused() ? TEXT("true") : TEXT("false"));
		if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderCapture")))
		{
			RequestDebugCapture();
		}
#if RTS_WITH_MAP_TESTS
		StartCommandLineMapTests();
#endif
		if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderValidateTestCover")))
		{
			float ValidationDelaySeconds = DefaultCommandLineValidationDelaySeconds;
			FParse::Value(
				FCommandLine::Get(),
				TEXT("CoverFinderValidationDelay="),
				ValidationDelaySeconds);
			const bool bCaptureValidation = FParse::Param(
				FCommandLine::Get(),
				TEXT("CoverFinderValidationCapture"));
			RequestTestCoverValidation(ValidationDelaySeconds, bCaptureValidation);
		}
	}
}

#if RTS_WITH_MAP_TESTS
void URTSCoverFinderWorldSubsystem::StartCommandLineMapTests()
{
	if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderValidateTrenchCover")))
	{
		M_TrenchCoverScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderValidateRuntimeTrench")))
	{
		M_RuntimeTrenchScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderValidateStress")))
	{
		M_StressScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderMeasureStress")))
	{
		M_StressPerfScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SquadPerfMeasure")))
	{
		M_SquadPerfScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("MedicValidateHeal")))
	{
		M_MedicHealScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SquadMarchValidate")))
	{
		M_SquadMarchScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SquadRetreatDeathValidate")))
	{
		M_SquadRetreatDeathScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("VehicleAvoidanceMeasure")))
	{
		M_VehicleAvoidanceScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("AlliedPassageValidate")))
	{
		M_AlliedVehiclePassageScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("TrenchRampValidate")))
	{
		M_TrenchRampCrossingScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("TraceImpactVfxMeasure")))
	{
		M_TraceImpactVfxPerfScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("B4HowitzerValidate")))
	{
		M_B4HowitzerScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("GerPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("DShKPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("BoforsPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("At53KPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("At53KSectorPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("RailPakBunkerValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("BS3PitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("AmpulometPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("GerSmallPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("GerFlak88PitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("GerFlak88BunkerValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("FlakvierlingBunkerValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("MortarPitValidate")) ||
		FParse::Param(FCommandLine::Get(), TEXT("TwinMG42PitValidate")))
	{
		M_GunPitScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("RedLineTour")))
	{
		M_RedLineTourScenario.Start();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderCountCover")))
	{
		M_CoverCountScenario.Start(FParse::Param(FCommandLine::Get(), TEXT("CoverFinderWriteCountBaseline")));
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("CoverFinderValidateCombatCover")))
	{
		M_CombatCoverScenario.Start();
	}
}

void URTSCoverFinderWorldSubsystem::TickMapTests(const float DeltaTime)
{
	M_TestCoverScenario.Tick(*this, DeltaTime);
	M_CombatCoverScenario.Tick(*this);
	M_CoverCountScenario.Tick(*this);
	M_TrenchCoverScenario.Tick(*this);
	M_RuntimeTrenchScenario.Tick(*this, M_TrenchCoverScenario);
	M_StressScenario.Tick(*this);
	M_StressPerfScenario.Tick(*this);
	M_SquadPerfScenario.Tick(*this);
	M_MedicHealScenario.Tick(*this);
	M_SquadMarchScenario.Tick(*this);
	M_SquadRetreatDeathScenario.Tick(*this);
	M_VehicleAvoidanceScenario.Tick(*this, DeltaTime);
	M_AlliedVehiclePassageScenario.Tick(*this, DeltaTime);
	M_TrenchRampCrossingScenario.Tick(*this, DeltaTime);
	M_TraceImpactVfxPerfScenario.Tick(*this);
	M_B4HowitzerScenario.Tick(*this);
	M_GunPitScenario.Tick(*this);
	M_RedLineTourScenario.Tick(*this);
}
#endif
void URTSCoverFinderWorldSubsystem::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FRTSStartGate::Matches && FRTSStartGate::Held(GetWorld()))
	{
		return;
	}
	// Only the host chooses cover and stress responses. Client puppets consume the chosen pose.
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		if (bM_NetPreviewWantsCover)
		{
			TickCoverSearch(DeltaTime);
		}
		return;
	}
	TickDebugCapture();
#if RTS_WITH_MAP_TESTS
	TickMapTests(DeltaTime);
#endif
	TickStressedUnits(DeltaTime);
	TickCoverSearch(DeltaTime);
	TickTacticalCoverUnits();
}

void URTSCoverFinderWorldSubsystem::TickCoverSearch(const float DeltaTime)
{
	if (not bM_HasRegisteredSocketCover)
	{
		RegisterSocketCoverOnce();
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		TickCommandLineExplain();
	}

	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (IsValid(CoverSettings) && CoverSettings->bM_EnableCoverSearch && M_Worker != nullptr)
	{
		PollWorkerResults();
		if (M_ScanState == ECoverFinderScanState::SamplingWorld)
		{
			ProcessWorldSampling();
		}
		else if (M_ScanState == ECoverFinderScanState::Idle)
		{
			M_TimeUntilNextScan -= DeltaTime;
			if (M_TimeUntilNextScan <= 0.0f)
			{
				BeginScan();
			}
		}
	}
}

TStatId URTSCoverFinderWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSCoverFinderWorldSubsystem, STATGROUP_Tickables);
}

TArray<FRTSCoverPoint> URTSCoverFinderWorldSubsystem::FindCoverPointsInRadius(
	const FVector& SearchLocation,
	const float SearchRadius) const
{
	TArray<FRTSCoverPoint> NearbyCoverPoints;
	ForEachCoverPointInRadius(SearchLocation, SearchRadius, [&NearbyCoverPoints](const FRTSCoverPoint& CoverPoint)
	{
		NearbyCoverPoints.Add(CoverPoint);
	});
	return NearbyCoverPoints;
}

void URTSCoverFinderWorldSubsystem::ForEachCoverPointInRadius(
	const FVector& SearchLocation,
	const float SearchRadius,
	const TFunctionRef<void(const FRTSCoverPoint&)> Visitor) const
{
	const float SearchRadiusSquared = FMath::Square(FMath::Max(0.0f, SearchRadius));
	const FIntPoint MinimumCell = GetCoverSpatialCell(
		SearchLocation - FVector(SearchRadius, SearchRadius, 0.0f));
	const FIntPoint MaximumCell = GetCoverSpatialCell(
		SearchLocation + FVector(SearchRadius, SearchRadius, 0.0f));
	for (int32 CellX = MinimumCell.X; CellX <= MaximumCell.X; ++CellX)
	{
		for (int32 CellY = MinimumCell.Y; CellY <= MaximumCell.Y; ++CellY)
		{
			const TArray<int32>* CellPointIndices = M_CoverSpatialGrid.Find(FIntPoint(CellX, CellY));
			if (CellPointIndices == nullptr)
			{
				continue;
			}
			for (const int32 CoverPointIndex : *CellPointIndices)
			{
				if (not M_CoverPoints.IsValidIndex(CoverPointIndex))
				{
					continue;
				}
				const FRTSCoverPoint& CoverPoint = M_CoverPoints[CoverPointIndex];
				if (FVector::DistSquared(SearchLocation, CoverPoint.Location) <= SearchRadiusSquared)
				{
					Visitor(CoverPoint);
				}
			}
		}
	}
}

void URTSCoverFinderWorldSubsystem::ForceRescan()
{
	M_ChangedArea.bFullRescanRequested = true;
	RequestRescanSoon();
}

void URTSCoverFinderWorldSubsystem::RequestRescanSoon()
{
	if (M_ScanState == ECoverFinderScanState::Idle)
	{
		M_TimeUntilNextScan = 0.0f;
		return;
	}
	bM_ForceRescanAfterCurrent = true;
}

void URTSCoverFinderWorldSubsystem::RegisterSocketCoverOnce()
{
	bM_HasRegisteredSocketCover = true;
	UWorld* World = GetWorld();
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(World) || not IsValid(CoverSettings))
	{
		return;
	}
	FCoverSocketNameParts NameParts;
	NameParts.Trench = CoverSettings->M_TrenchCoverSocketNamePart;
	NameParts.Crouch = CoverSettings->M_CrouchCoverSocketNamePart;
	NameParts.StandingLeft = CoverSettings->M_StandingLeftCoverSocketNamePart;
	NameParts.StandingRight = CoverSettings->M_StandingRightCoverSocketNamePart;
	NameParts.Prone = CoverSettings->M_ProneCoverSocketNamePart;
	TArray<CoverFinderWorldSubsystemPrivate::FLoadedSocketCoverClass> SocketCoverClasses;
	for (const FRTSSocketCoverActorClass& SocketCoverActorClass : CoverSettings->M_SocketCoverActorClasses)
	{
		UClass* CoverActorClass = SocketCoverActorClass.ActorClass.LoadSynchronous();
		if (not IsValid(CoverActorClass))
		{
			RTSFunctionLibrary::ReportError(
				"Cover finder: socket cover actor class " + SocketCoverActorClass.ActorClass.ToString() +
				" set in the cover settings could not be loaded.");
			continue;
		}
		SocketCoverClasses.Add({CoverActorClass, SocketCoverActorClass.bSnapSoldiersToSockets});
	}
	// An actor derived from two of the listed classes is still only read once.
	TSet<const AActor*> RegisteredActors;
	int32 SocketPointCount = 0;
	for (const CoverFinderWorldSubsystemPrivate::FLoadedSocketCoverClass& SocketCoverClass : SocketCoverClasses)
	{
		for (TActorIterator<AActor> CoverActorIterator(World, SocketCoverClass.ActorClass); CoverActorIterator;
		     ++CoverActorIterator)
		{
			AActor* CoverActor = *CoverActorIterator;
			if (not IsValid(CoverActor) || RegisteredActors.Contains(CoverActor))
			{
				continue;
			}
			RegisteredActors.Add(CoverActor);
			const CoverFinderWorldSubsystemPrivate::FLoadedSocketCoverClass* ActorSocketCoverClass =
				CoverFinderWorldSubsystemPrivate::FindMostDerivedSocketCoverClass(*CoverActor, SocketCoverClasses);
			TArray<FRTSCoverPoint> SocketPoints = BuildSocketCoverPoints(
				*CoverActor,
				NameParts,
				ActorSocketCoverClass != nullptr && ActorSocketCoverClass->bSnapSoldiersToSockets);
			SocketPointCount += SocketPoints.Num();
			const uint64 RegistrationId = RegisterAuthoredCoverProvider(CoverActor, MoveTemp(SocketPoints));
			if (RegistrationId != 0)
			{
				M_SocketCoverProviders.Add(RegistrationId, CoverActor);
			}
		}
	}
	RegisterActorSocketCover(RegisteredActors);
	const TArray<FSpawnedSocketCoverRead> AwaitingSpawnedActors = MoveTemp(M_SpawnedSocketCoverAwaitingRegistration);
	M_SpawnedSocketCoverAwaitingRegistration.Reset();
	for (const FSpawnedSocketCoverRead& AwaitingRead : AwaitingSpawnedActors)
	{
		AActor* CoverActor = AwaitingRead.CoverActor.Get();
		if (IsValid(CoverActor) && not RegisteredActors.Contains(CoverActor))
		{
			RegisteredActors.Add(CoverActor);
			RegisterSocketCoverOfSpawnedActor(
				CoverActor, AwaitingRead.CoverSockets, AwaitingRead.bSnapSoldiersToSockets);
		}
	}
	M_SocketCoverActorCount = RegisteredActors.Num();
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Display,
			TEXT("RTS_COVER_SOCKETS classes=%d actors=%d actors_with_cover=%d cover_points=%d"),
			CoverSettings->M_SocketCoverActorClasses.Num(),
			M_SocketCoverActorCount,
			M_SocketCoverProviders.Num(),
			SocketPointCount);
	}
}

TArray<FRTSCoverPoint> URTSCoverFinderWorldSubsystem::BuildSocketCoverPoints(
	const AActor& CoverActor,
	const FCoverSocketNameParts& NameParts,
	const bool bSnapSoldiersToSockets) const
{
	const UMeshComponent* CoverMesh = CoverFinderWorldSubsystemPrivate::FindFirstMeshWithSockets(CoverActor);
	if (not IsValid(CoverMesh))
	{
		if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
		{
			UE_LOG(
				LogRTSCoverFinder,
				Verbose,
				TEXT("RTS_COVER_SOCKET_NONE actor=%s class=%s reason=no_mesh_with_sockets"),
				*CoverActor.GetName(),
				*GetNameSafe(CoverActor.GetClass()));
		}
		return TArray<FRTSCoverPoint>();
	}
	TArray<FRTSSpawnedCoverSocket> MeshSockets;
	for (const FName& SocketName : CoverMesh->GetAllSocketNames())
	{
		MeshSockets.Add({SocketName, CoverMesh->GetSocketTransform(SocketName, RTS_World)});
	}
	TArray<FRTSCoverPoint> SocketPoints = BuildCoverPointsFromSockets(
		CoverActor, MeshSockets, NameParts, bSnapSoldiersToSockets, FSharedConstNavQueryFilter());
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		if (SocketPoints.IsEmpty())
		{
			UE_LOG(
				LogRTSCoverFinder,
				Verbose,
				TEXT("RTS_COVER_SOCKET_NONE actor=%s class=%s reason=no_cover_socket_names mesh=%s sockets=%d"),
				*CoverActor.GetName(),
				*GetNameSafe(CoverActor.GetClass()),
				*CoverMesh->GetName(),
				MeshSockets.Num());
		}
	}
	return SocketPoints;
}

TArray<FRTSCoverPoint> URTSCoverFinderWorldSubsystem::BuildCoverPointsFromSockets(
	const AActor& CoverActor,
	const TArray<FRTSSpawnedCoverSocket>& CoverSockets,
	const FCoverSocketNameParts& NameParts,
	const bool bSnapSoldiersToSockets,
	const FSharedConstNavQueryFilter& NavigationFilter) const
{
	TArray<FRTSCoverPoint> SocketPoints;
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* NavigationData = GetCharacterNavigationData();
	for (const FRTSSpawnedCoverSocket& CoverSocket : CoverSockets)
	{
		ERTSCoverType SocketCoverType = ERTSCoverType::Crouch;
		if (not FCoverFinderAlgorithms::TryGetSocketCoverType(CoverSocket.SocketName.ToString(), NameParts, SocketCoverType))
		{
			continue;
		}
		const FTransform& SocketTransform = CoverSocket.WorldTransform;
		const FVector FacingDirection = SocketTransform.GetRotation().GetForwardVector().GetSafeNormal2D();
		FRTSCoverPoint& SocketPoint = SocketPoints.AddDefaulted_GetRef();
		SocketPoint.CoverType = SocketCoverType;
		// The normal points from the cover to the soldier, so it is the opposite of where he looks.
		SocketPoint.CoverNormal = FacingDirection.IsNearlyZero() ? FVector::ForwardVector : -FacingDirection;
		SocketPoint.Location = SocketTransform.GetLocation();
		SocketPoint.SnapLocation = SocketTransform.GetLocation();
		// Soldiers walk to the point, so it is moved onto the navmesh when that is close by.
		FNavLocation ProjectedSocketLocation;
		bool bFoundNavigation = TryStepCoverSocketBackToNavigation(CoverSocket, NavigationFilter, ProjectedSocketLocation);
		if (not bFoundNavigation)
		{
			bFoundNavigation = IsValid(NavigationSystem) && IsValid(NavigationData) &&
				NavigationSystem->ProjectPointToNavigation(
					SocketPoint.Location,
					ProjectedSocketLocation,
					CoverFinderWorldSubsystemPrivate::CoverSocketProjectionExtent,
					NavigationData,
					NavigationFilter);
		}
		// Navmesh well below the socket is not where a soldier steps to from it: it is a patch underneath the
		// actor, cut off from the rest of the map. A soldier put there could never walk anywhere again.
		const bool bIsOnNavigation = bFoundNavigation &&
			SocketPoint.SnapLocation.Z - ProjectedSocketLocation.Location.Z <=
			CoverFinderWorldSubsystemPrivate::MaximumNavigationDepthBelowCoverSocket;
		if (bIsOnNavigation)
		{
			SocketPoint.Location = ProjectedSocketLocation.Location;
		}
		else if (CoverSocket.MaxStepBackToNavigation > 0.0f)
		{
			// A spawned actor's socket with no infantry navmesh near it, such as one against a wall, is a point no
			// soldier could ever reach.
			if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
			{
				UE_LOG(
					LogRTSCoverFinder,
					Verbose,
					TEXT("RTS_COVER_SOCKET_SKIPPED actor=%s socket=%s reason=no_infantry_navmesh_within_step_back"),
					*CoverActor.GetName(),
					*CoverSocket.SocketName.ToString());
			}
			SocketPoints.Pop(EAllowShrinking::No);
			continue;
		}
		else if (bFoundNavigation)
		{
			if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
			{
				UE_LOG(
					LogRTSCoverFinder,
					Verbose,
					TEXT("RTS_COVER_SOCKET_SKIPPED actor=%s socket=%s reason=navmesh_only_%.0f_cm_below_socket"),
					*CoverActor.GetName(),
					*CoverSocket.SocketName.ToString(),
					SocketPoint.SnapLocation.Z - ProjectedSocketLocation.Location.Z);
			}
			SocketPoints.Pop(EAllowShrinking::No);
			continue;
		}
		// Without a navmesh point to walk to and return to there is nothing to snap from.
		SocketPoint.bSnapSoldierToSocket = bSnapSoldiersToSockets && bIsOnNavigation;
		if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
		{
			UE_LOG(
				LogRTSCoverFinder,
				Verbose,
				TEXT("RTS_COVER_SOCKET actor=%s socket=%s type=%s on_navigation=%d location=%s snap=%d socket_offset_cm=(%.0f flat, %.0f up)"),
				*CoverActor.GetName(),
				*CoverSocket.SocketName.ToString(),
				*UEnum::GetValueAsString(SocketCoverType),
				bIsOnNavigation ? 1 : 0,
				*SocketPoint.Location.ToCompactString(),
				SocketPoint.bSnapSoldierToSocket ? 1 : 0,
				FVector::Dist2D(SocketPoint.SnapLocation, SocketPoint.Location),
				SocketPoint.SnapLocation.Z - SocketPoint.Location.Z);
		}
	}
	return SocketPoints;
}

bool URTSCoverFinderWorldSubsystem::TryStepCoverSocketBackToNavigation(
	const FRTSSpawnedCoverSocket& CoverSocket,
	const FSharedConstNavQueryFilter& NavigationFilter,
	FNavLocation& OutNavigationLocation) const
{
	using namespace CoverFinderWorldSubsystemPrivate;
	if (CoverSocket.MaxStepBackToNavigation <= 0.0f)
	{
		return false;
	}
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* NavigationData = GetCharacterNavigationData();
	if (not IsValid(NavigationSystem) || not IsValid(NavigationData))
	{
		return false;
	}
	const FVector SocketLocation = CoverSocket.WorldTransform.GetLocation();
	// The socket looks at its cover, so back is against its forward axis.
	const FVector AwayFromCover = -CoverSocket.WorldTransform.GetRotation().GetForwardVector().GetSafeNormal2D();
	for (float StepBack = 0.0f; StepBack <= CoverSocket.MaxStepBackToNavigation; StepBack += CoverSocketStepBackInterval)
	{
		if (NavigationSystem->ProjectPointToNavigation(
			SocketLocation + AwayFromCover * StepBack,
			OutNavigationLocation,
			CoverSocketStepBackProjectionExtent,
			NavigationData,
			NavigationFilter))
		{
			return true;
		}
	}
	return false;
}

void URTSCoverFinderWorldSubsystem::ReportActorSocketCoverClassMissingInEditor(
	const TSoftClassPtr<AActor>& SoftActorClass)
{
#if WITH_EDITOR
	if (SoftActorClass.IsNull() || FPackageName::DoesPackageExist(SoftActorClass.GetLongPackageName()))
	{
		return;
	}
	RTSFunctionLibrary::ReportError(
		"Cover finder: actor socket cover class " + SoftActorClass.ToString() +
		" set in the cover settings does not exist.");
#endif
}

void URTSCoverFinderWorldSubsystem::RegisterActorSocketCover(TSet<const AActor*>& InOutRegisteredActors)
{
	UWorld* World = GetWorld();
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(World) || not IsValid(CoverSettings))
	{
		return;
	}
	for (const TSoftClassPtr<AActor>& SoftActorClass : CoverSettings->M_ActorSocketCoverClasses)
	{
		// An actor in the world keeps its class loaded, so a class that is not loaded has no actors to register.
		// A packaged build only holds the class when a cooked map places such an actor.
		UClass* CoverActorClass = SoftActorClass.Get();
		if (not IsValid(CoverActorClass))
		{
			ReportActorSocketCoverClassMissingInEditor(SoftActorClass);
			continue;
		}
		for (TActorIterator<AActor> CoverActorIterator(World, CoverActorClass); CoverActorIterator; ++CoverActorIterator)
		{
			AActor* CoverActor = *CoverActorIterator;
			if (not IsValid(CoverActor) || InOutRegisteredActors.Contains(CoverActor))
			{
				continue;
			}
			InOutRegisteredActors.Add(CoverActor);
			RefreshCoverSocketsOfActor(CoverActor);
		}
	}
	TArray<TWeakObjectPtr<AActor>> AwaitingActors = MoveTemp(M_ActorSocketSourcesAwaitingRegistration);
	M_ActorSocketSourcesAwaitingRegistration.Reset();
	for (const TWeakObjectPtr<AActor>& AwaitingActor : AwaitingActors)
	{
		AActor* CoverActor = AwaitingActor.Get();
		if (not IsValid(CoverActor) || InOutRegisteredActors.Contains(CoverActor))
		{
			continue;
		}
		InOutRegisteredActors.Add(CoverActor);
		RefreshCoverSocketsOfActor(CoverActor);
	}
}

TArray<FRTSCoverPoint> URTSCoverFinderWorldSubsystem::BuildActorSocketCoverPoints(
	const AActor& CoverActor,
	const TArray<FRTSActorCoverSocket>& CoverSockets,
	int32& OutOffNavigationCount) const
{
	OutOffNavigationCount = 0;
	TArray<FRTSCoverPoint> SocketPoints;
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* NavigationData = GetCharacterNavigationData();
	if (not IsValid(CoverSettings) || not IsValid(NavigationSystem) || not IsValid(NavigationData))
	{
		return SocketPoints;
	}
	const FCoverSocketNameParts NameParts = CoverFinderWorldSubsystemPrivate::BuildCoverSocketNameParts(*CoverSettings);
	const TSubclassOf<UNavigationQueryFilter> InfantryFilterClass = CoverSettings->M_ActorSocketInfantryNavFilter.LoadSynchronous();
	const FSharedConstNavQueryFilter InfantryFilter = InfantryFilterClass != nullptr
		? UNavigationQueryFilter::GetQueryFilter(*NavigationData, GetWorld(), InfantryFilterClass)
		: FSharedConstNavQueryFilter();
	int32& OffNavigationCount = OutOffNavigationCount;
	for (const FRTSActorCoverSocket& CoverSocket : CoverSockets)
	{
		ERTSCoverType SocketCoverType = ERTSCoverType::Crouch;
		if (not FCoverFinderAlgorithms::TryGetSocketCoverType(CoverSocket.SocketName.ToString(), NameParts, SocketCoverType))
		{
			continue;
		}
		// The soldier walks to the approach location and is placed on the socket from there, so only the
		// approach location has to be on the navigation mesh.
		FVector WalkableApproachLocation = FVector::ZeroVector;
		if (not TryFindWalkableApproach(CoverSocket, *NavigationData, InfantryFilter, WalkableApproachLocation))
		{
			++OffNavigationCount;
			continue;
		}
		const FVector FacingDirection = CoverSocket.WorldTransform.GetRotation().GetForwardVector().GetSafeNormal2D();
		FRTSCoverPoint& SocketPoint = SocketPoints.AddDefaulted_GetRef();
		SocketPoint.CoverType = SocketCoverType;
		// The normal points from the cover to the soldier, so it is the opposite of where he looks.
		SocketPoint.CoverNormal = FacingDirection.IsNearlyZero() ? FVector::ForwardVector : -FacingDirection;
		SocketPoint.Location = WalkableApproachLocation;
		SocketPoint.SnapLocation = CoverSocket.WorldTransform.GetLocation();
		SocketPoint.bSnapSoldierToSocket = true;
		SocketPoint.bIsEmplacementOperatorSlot = CoverSocket.bIsEmplacementOperatorSlot;
		SocketPoint.Emplacement = CoverSocket.Emplacement;
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Display,
			TEXT("RTS_COVER_ACTOR_SOCKETS actor=%s usable_sockets=%d cover_points=%d approach_off_navigation=%d"),
			*CoverActor.GetName(),
			CoverSockets.Num(),
			SocketPoints.Num(),
			OffNavigationCount);
	}
	return SocketPoints;
}

bool URTSCoverFinderWorldSubsystem::TryFindWalkableApproach(
	const FRTSActorCoverSocket& CoverSocket,
	const ANavigationData& NavigationData,
	const FSharedConstNavQueryFilter& InfantryFilter,
	FVector& OutApproachLocation) const
{
	using namespace CoverFinderWorldSubsystemPrivate;
	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	if (not IsValid(NavigationSystem))
	{
		return false;
	}
	const FVector Facing = CoverSocket.WorldTransform.GetRotation().GetForwardVector().GetSafeNormal2D();
	for (const float ExtraDistance : ActorSocketApproachExtraDistances)
	{
		FNavLocation Approach;
		if (not NavigationSystem->ProjectPointToNavigation(
			CoverSocket.ApproachLocation + Facing * ExtraDistance,
			Approach,
			ActorSocketApproachProjectionExtent,
			&NavigationData,
			InfantryFilter))
		{
			continue;
		}
		// Reachable means: a complete path leads here from somewhere further up the street.
		for (const float StreetDistance : ActorSocketStreetDistances)
		{
			FNavLocation Street;
			if (not NavigationSystem->ProjectPointToNavigation(
				Approach.Location + Facing * StreetDistance,
				Street,
				ActorSocketStreetProjectionExtent,
				&NavigationData,
				InfantryFilter))
			{
				continue;
			}
			const FPathFindingQuery Query(nullptr, NavigationData, Street.Location, Approach.Location, InfantryFilter);
			const FPathFindingResult PathResult = NavigationSystem->FindPathSync(Query);
			if (PathResult.IsSuccessful() && PathResult.Path.IsValid() && not PathResult.Path->IsPartial())
			{
				OutApproachLocation = Approach.Location;
				return true;
			}
		}
	}
	return false;
}

TSet<int64> URTSCoverFinderWorldSubsystem::CollectPublishedPointIds(const uint64 RegistrationId) const
{
	TSet<int64> PointIds;
	if (RegistrationId == 0)
	{
		return PointIds;
	}
	for (const FRTSCoverPoint& PublishedPoint : M_CoverPoints)
	{
		if (PublishedPoint.ProviderRegistrationId == RegistrationId)
		{
			PointIds.Add(PublishedPoint.PointId);
		}
	}
	return PointIds;
}

void URTSCoverFinderWorldSubsystem::RefreshCoverSocketsOfActor(AActor* CoverActor)
{
	const IRTSCoverSocketSource* CoverSocketSource = Cast<IRTSCoverSocketSource>(CoverActor);
	const UWorld* World = GetWorld();
	if (CoverSocketSource == nullptr || not IsValid(World))
	{
		return;
	}
	// Before the map start registration there is no navigation data to place the sockets with; that
	// registration reads every listed actor itself, and the ones that asked before it.
	if (not bM_HasRegisteredSocketCover)
	{
		M_ActorSocketSourcesAwaitingRegistration.AddUnique(CoverActor);
		return;
	}
	uint64 PreviousRegistrationId = 0;
	for (const TPair<uint64, TWeakObjectPtr<AActor>>& SocketCoverProvider : M_SocketCoverProviders)
	{
		if (SocketCoverProvider.Value.Get() == CoverActor)
		{
			PreviousRegistrationId = SocketCoverProvider.Key;
			break;
		}
	}
	const TSet<int64> PreviouslyPublishedPointIds = CollectPublishedPointIds(PreviousRegistrationId);
	if (PreviousRegistrationId != 0)
	{
		M_SocketCoverProviders.Remove(PreviousRegistrationId);
		M_AuthoredCoverProviders.Remove(PreviousRegistrationId);
	}
	TArray<FRTSActorCoverSocket> CoverSockets;
	CoverSocketSource->GetUsableCoverSockets(CoverSockets);
	int32 OffNavigationCount = 0;
	const uint64 RegistrationId = RegisterAuthoredCoverProvider(
		CoverActor, BuildActorSocketCoverPoints(*CoverActor, CoverSockets, OffNavigationCount));
	if (OffNavigationCount > 0)
	{
		FActorSocketCoverRetry& Retry = M_ActorSocketCoverRetries.FindOrAdd(CoverActor);
		Retry.NextAttemptWorldSeconds =
			World->GetTimeSeconds() + CoverFinderWorldSubsystemPrivate::ActorSocketCoverRetrySeconds;
	}
	else
	{
		M_ActorSocketCoverRetries.Remove(CoverActor);
	}
	if (RegistrationId != 0)
	{
		M_SocketCoverProviders.Add(RegistrationId, CoverActor);
	}
	else
	{
		// Registering nothing does not republish, and the previous points still have to go.
		RebuildPublishedCoverPoints();
		DrawPublishedCover();
	}
	const float RememberUntilWorldSeconds =
		World->GetTimeSeconds() + CoverFinderWorldSubsystemPrivate::RevokedCoverPointMemorySeconds;
	for (const int64 PreviousPointId : PreviouslyPublishedPointIds)
	{
		if (not GetIsCoverPointPublished(PreviousPointId))
		{
			M_RevokedCoverPointExpiry.Add(PreviousPointId, RememberUntilWorldSeconds);
		}
	}
}

void URTSCoverFinderWorldSubsystem::RetryActorSocketCover()
{
	const UWorld* World = GetWorld();
	if (M_ActorSocketCoverRetries.IsEmpty() || not IsValid(World))
	{
		return;
	}
	const float WorldSeconds = World->GetTimeSeconds();
	TArray<AActor*, TInlineAllocator<8>> ActorsToRead;
	for (auto RetryIterator = M_ActorSocketCoverRetries.CreateIterator(); RetryIterator; ++RetryIterator)
	{
		AActor* CoverActor = RetryIterator.Key().Get();
		const bool bGaveUp = RetryIterator.Value().AttemptCount >=
			CoverFinderWorldSubsystemPrivate::MaximumActorSocketCoverRetries;
		if (not IsValid(CoverActor) || bGaveUp)
		{
			RetryIterator.RemoveCurrent();
			continue;
		}
		if (WorldSeconds >= RetryIterator.Value().NextAttemptWorldSeconds)
		{
			++RetryIterator.Value().AttemptCount;
			ActorsToRead.Add(CoverActor);
		}
	}
	// Reading an actor changes the map of retries, so it is done after the walk over that map.
	for (AActor* CoverActor : ActorsToRead)
	{
		RefreshCoverSocketsOfActor(CoverActor);
	}
}

void URTSCoverFinderWorldSubsystem::RegisterSocketCoverOfSpawnedActor(
	AActor* CoverActor,
	const TArray<FRTSSpawnedCoverSocket>& CoverSockets,
	const bool bSnapSoldiersToSockets)
{
	const UWorld* World = GetWorld();
	if (not IsValid(CoverActor) || not IsValid(World))
	{
		return;
	}
	FSpawnedSocketCoverRead SocketCoverRead;
	SocketCoverRead.CoverActor = CoverActor;
	SocketCoverRead.CoverSockets = CoverSockets;
	SocketCoverRead.bSnapSoldiersToSockets = bSnapSoldiersToSockets;
	// Before the map start registration there may be no navigation data to place the sockets with.
	if (not bM_HasRegisteredSocketCover)
	{
		M_SpawnedSocketCoverAwaitingRegistration.Add(SocketCoverRead);
		return;
	}
	ReadSocketCoverOfSpawnedActor(*CoverActor, CoverSockets, bSnapSoldiersToSockets);
	M_SpawnedSocketCoverRereads.RemoveAll([CoverActor](const FSpawnedSocketCoverRead& PendingRead)
	{
		return PendingRead.CoverActor.Get() == CoverActor;
	});
	SocketCoverRead.ReadAtWorldSeconds =
		World->GetTimeSeconds() + CoverFinderWorldSubsystemPrivate::ActorSocketCoverRetrySeconds;
	SocketCoverRead.RereadsLeft = CoverFinderWorldSubsystemPrivate::SpawnedSocketCoverRereads;
	M_SpawnedSocketCoverRereads.Add(SocketCoverRead);
}

void URTSCoverFinderWorldSubsystem::UnregisterSocketCoverOfActor(const AActor* CoverActor)
{
	M_SpawnedSocketCoverAwaitingRegistration.RemoveAll([CoverActor](const FSpawnedSocketCoverRead& PendingRead)
	{
		return PendingRead.CoverActor.Get() == CoverActor;
	});
	M_SpawnedSocketCoverRereads.RemoveAll([CoverActor](const FSpawnedSocketCoverRead& PendingRead)
	{
		return PendingRead.CoverActor.Get() == CoverActor;
	});
	const uint64 RegistrationId = FindSocketCoverRegistration(CoverActor);
	if (RegistrationId == 0)
	{
		return;
	}
	M_SocketCoverProviders.Remove(RegistrationId);
	UnregisterAuthoredCoverProvider(RegistrationId);
}

uint64 URTSCoverFinderWorldSubsystem::FindSocketCoverRegistration(const AActor* CoverActor) const
{
	if (CoverActor == nullptr)
	{
		return 0;
	}
	for (const TPair<uint64, TWeakObjectPtr<AActor>>& SocketCoverProvider : M_SocketCoverProviders)
	{
		if (SocketCoverProvider.Value.Get() == CoverActor)
		{
			return SocketCoverProvider.Key;
		}
	}
	return 0;
}

void URTSCoverFinderWorldSubsystem::ReadSocketCoverOfSpawnedActor(
	AActor& CoverActor,
	const TArray<FRTSSpawnedCoverSocket>& CoverSockets,
	const bool bSnapSoldiersToSockets)
{
	const UWorld* World = GetWorld();
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	const ANavigationData* NavigationData = GetCharacterNavigationData();
	if (not IsValid(World) || not IsValid(CoverSettings))
	{
		return;
	}
	const TSubclassOf<UNavigationQueryFilter> InfantryFilterClass =
		CoverSettings->M_ActorSocketInfantryNavFilter.LoadSynchronous();
	const FSharedConstNavQueryFilter InfantryFilter = InfantryFilterClass != nullptr && IsValid(NavigationData)
		? UNavigationQueryFilter::GetQueryFilter(*NavigationData, GetWorld(), InfantryFilterClass)
		: FSharedConstNavQueryFilter();
	const uint64 PreviousRegistrationId = FindSocketCoverRegistration(&CoverActor);
	TArray<FRTSCoverPoint> SocketPoints = BuildCoverPointsFromSockets(
		CoverActor,
		CoverSockets,
		CoverFinderWorldSubsystemPrivate::BuildCoverSocketNameParts(*CoverSettings),
		bSnapSoldiersToSockets,
		InfantryFilter);
	// Re-registering hands out new point ids and revokes the old ones, which sends soldiers holding them away.
	if (GetAreSocketPointsUnchanged(PreviousRegistrationId, SocketPoints))
	{
		return;
	}
	const TSet<int64> PreviouslyPublishedPointIds = CollectPublishedPointIds(PreviousRegistrationId);
	if (PreviousRegistrationId != 0)
	{
		M_SocketCoverProviders.Remove(PreviousRegistrationId);
		M_AuthoredCoverProviders.Remove(PreviousRegistrationId);
	}
	const uint64 RegistrationId = RegisterAuthoredCoverProvider(&CoverActor, MoveTemp(SocketPoints));
	if (RegistrationId != 0)
	{
		M_SocketCoverProviders.Add(RegistrationId, &CoverActor);
	}
	else if (PreviousRegistrationId != 0)
	{
		// Registering nothing does not republish, and the previous points still have to go.
		RebuildPublishedCoverPoints();
		DrawPublishedCover();
	}
	const float RememberUntilWorldSeconds =
		World->GetTimeSeconds() + CoverFinderWorldSubsystemPrivate::RevokedCoverPointMemorySeconds;
	for (const int64 PreviousPointId : PreviouslyPublishedPointIds)
	{
		if (not GetIsCoverPointPublished(PreviousPointId))
		{
			M_RevokedCoverPointExpiry.Add(PreviousPointId, RememberUntilWorldSeconds);
		}
	}
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Verbose,
			TEXT("RTS_COVER_SPAWNED_SOCKETS actor=%s registration=%llu points=%d"),
			*CoverActor.GetName(),
			RegistrationId,
			CollectPublishedPointIds(RegistrationId).Num());
	}
}

bool URTSCoverFinderWorldSubsystem::GetAreSocketPointsUnchanged(
	const uint64 PreviousRegistrationId,
	const TArray<FRTSCoverPoint>& SocketPoints) const
{
	// Navmesh projections of the same socket land within this of each other.
	constexpr float SamePointToleranceCm = 1.0f;
	const TArray<FRTSCoverPoint>* PreviousPoints = M_AuthoredCoverProviders.Find(PreviousRegistrationId);
	if (PreviousPoints == nullptr || PreviousPoints->Num() != SocketPoints.Num())
	{
		return false;
	}
	for (int32 PointIndex = 0; PointIndex < SocketPoints.Num(); ++PointIndex)
	{
		const FRTSCoverPoint& PreviousPoint = (*PreviousPoints)[PointIndex];
		const FRTSCoverPoint& SocketPoint = SocketPoints[PointIndex];
		if (PreviousPoint.CoverType != SocketPoint.CoverType ||
			PreviousPoint.bIsEmplacementOperatorSlot != SocketPoint.bIsEmplacementOperatorSlot ||
			PreviousPoint.Emplacement != SocketPoint.Emplacement ||
			not PreviousPoint.Location.Equals(SocketPoint.Location, SamePointToleranceCm))
		{
			return false;
		}
	}
	return true;
}

void URTSCoverFinderWorldSubsystem::RereadSpawnedSocketCover()
{
	const UWorld* World = GetWorld();
	if (M_SpawnedSocketCoverRereads.IsEmpty() || not IsValid(World))
	{
		return;
	}
	const float WorldSeconds = World->GetTimeSeconds();
	TArray<FSpawnedSocketCoverRead, TInlineAllocator<8>> DueReads;
	for (int32 ReadIndex = M_SpawnedSocketCoverRereads.Num() - 1; ReadIndex >= 0; --ReadIndex)
	{
		FSpawnedSocketCoverRead& PendingRead = M_SpawnedSocketCoverRereads[ReadIndex];
		if (PendingRead.CoverActor.IsValid() && WorldSeconds < PendingRead.ReadAtWorldSeconds)
		{
			continue;
		}
		if (not PendingRead.CoverActor.IsValid())
		{
			M_SpawnedSocketCoverRereads.RemoveAtSwap(ReadIndex);
			continue;
		}
		DueReads.Add(PendingRead);
		--PendingRead.RereadsLeft;
		PendingRead.ReadAtWorldSeconds = WorldSeconds + CoverFinderWorldSubsystemPrivate::ActorSocketCoverRetrySeconds;
		if (PendingRead.RereadsLeft <= 0)
		{
			M_SpawnedSocketCoverRereads.RemoveAtSwap(ReadIndex);
		}
	}
	// Reading republishes the cover, so it is done after the walk over the list.
	for (const FSpawnedSocketCoverRead& DueRead : DueReads)
	{
		if (AActor* CoverActor = DueRead.CoverActor.Get())
		{
			ReadSocketCoverOfSpawnedActor(*CoverActor, DueRead.CoverSockets, DueRead.bSnapSoldiersToSockets);
		}
	}
}

int32 URTSCoverFinderWorldSubsystem::ForgetCoverAtFallenPart(const AActor& Provider, const FBox& FallenPart)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not FallenPart.IsValid)
	{
		return 0;
	}
	const auto GetWasBehindPart = [this, &Provider, &FallenPart](const FRTSCoverPoint& CoverPoint)
	{
		// From the soldier's chest height straight at the wall he hides behind.
		constexpr double CoverHeight = 60.;
		constexpr double ReachToWall = 150.;
		const FVector Start = CoverPoint.GetHoldLocation() + FVector(0., 0., CoverHeight);
		const FVector ToWall = -CoverPoint.CoverNormal.GetSafeNormal2D() * ReachToWall;
		return ResolveBlockingProvider(CoverPoint) == &Provider &&
			FMath::LineBoxIntersection(FallenPart, Start, Start + ToWall, ToWall);
	};
	constexpr double SoldierReach = 300.;
	ForEachCoverPointInRadius(FallenPart.GetCenter(), FallenPart.GetExtent().Size() + SoldierReach,
		[this, &GetWasBehindPart](const FRTSCoverPoint& CoverPoint)
		{
			if (GetWasBehindPart(CoverPoint))
			{
				ReportCoverPointUnreachable(CoverPoint.PointId);
			}
		});
	const float RememberUntilWorldSeconds =
		World->GetTimeSeconds() + CoverFinderWorldSubsystemPrivate::RevokedCoverPointMemorySeconds;
	int32 SoldierCount = 0;
	for (const TWeakObjectPtr<ASquadUnit>& SquadUnit : M_RegisteredSquadUnits)
	{
		if (not SquadUnit.IsValid() || not SquadUnit->GetHasCoverAssignment() ||
			not GetWasBehindPart(SquadUnit->GetCoverRuntimeState().AssignedCoverPoint))
		{
			continue;
		}
		++SoldierCount;
		// A suppressed soldier stays down; he leaves as soon as he looks at his cover again.
		M_RevokedCoverPointExpiry.Add(SquadUnit->GetCoverRuntimeState().AssignedCoverPoint.PointId, RememberUntilWorldSeconds);
		if (not SquadUnit->GetIsSuppressed())
		{
			SquadUnit->ClearCoverState();
		}
	}
	return SoldierCount;
}

bool URTSCoverFinderWorldSubsystem::GetWasCoverPointRevoked(const int64 PointId) const
{
	return M_RevokedCoverPointExpiry.Contains(PointId);
}

void URTSCoverFinderWorldSubsystem::RemoveSocketCoverOfDestroyedActors()
{
	TArray<uint64, TInlineAllocator<4>> RegistrationsToRemove;
	for (const TPair<uint64, TWeakObjectPtr<AActor>>& SocketCoverProvider : M_SocketCoverProviders)
	{
		if (not SocketCoverProvider.Value.IsValid())
		{
			RegistrationsToRemove.Add(SocketCoverProvider.Key);
		}
	}
	// Unregistering republishes the cover, so it is done after the walk over the map.
	for (const uint64 RegistrationId : RegistrationsToRemove)
	{
		M_SocketCoverProviders.Remove(RegistrationId);
		UnregisterAuthoredCoverProvider(RegistrationId);
	}
}

uint64 URTSCoverFinderWorldSubsystem::RegisterAuthoredCoverProvider(
	AActor* ProviderActor,
	TArray<FRTSCoverPoint>&& CoverPoints)
{
	if (CoverPoints.IsEmpty())
	{
		return 0;
	}

	uint64 RegistrationId = M_NextProviderRegistrationId;
	while (RegistrationId == 0 || M_AuthoredCoverProviders.Contains(RegistrationId))
	{
		++RegistrationId;
	}
	M_NextProviderRegistrationId = RegistrationId + 1;
	const uint64 BlockingProviderHandle = FindOrAddBlockingProviderHandle(ProviderActor);
	for (FRTSCoverPoint& CoverPoint : CoverPoints)
	{
		CoverPoint.ProviderRegistrationId = RegistrationId;
		CoverPoint.BlockingProviderHandle = BlockingProviderHandle;
		CoverPoint.CoverNormal = CoverPoint.CoverNormal.GetSafeNormal2D();
		if (CoverPoint.CoverNormal.IsNearlyZero())
		{
			CoverPoint.CoverNormal = FVector::ForwardVector;
		}
	}

	M_AuthoredCoverProviders.Add(RegistrationId, MoveTemp(CoverPoints));
	RebuildPublishedCoverPoints();
	DrawPublishedCover();
	return RegistrationId;
}

void URTSCoverFinderWorldSubsystem::UnregisterAuthoredCoverProvider(const uint64 RegistrationId)
{
	if (RegistrationId == 0)
	{
		return;
	}

	TArray<FRTSCoverPoint> RemovedProviderPoints;
	if (not M_AuthoredCoverProviders.RemoveAndCopyValue(RegistrationId, RemovedProviderPoints))
	{
		return;
	}

	RemoveGeneratedDuplicates(RemovedProviderPoints);
	RebuildPublishedCoverPoints();
	DrawPublishedCover();
	// The actor that held the provider left or changed, which the next scan finds by itself.
	RequestRescanSoon();
}

void URTSCoverFinderWorldSubsystem::RegisterSquadUnit(ASquadUnit* SquadUnit)
{
	if (not IsValid(SquadUnit))
	{
		return;
	}
	M_RegisteredSquadUnits.AddUnique(TWeakObjectPtr<ASquadUnit>(SquadUnit));
}

void URTSCoverFinderWorldSubsystem::UnregisterSquadUnit(ASquadUnit* SquadUnit)
{
	if (not IsValid(SquadUnit))
	{
		return;
	}
	const int64 ReservedPointId = SquadUnit->GetCoverRuntimeState().AssignedCoverPoint.PointId;
	ReleaseCoverReservation(*SquadUnit, ReservedPointId);
	M_RegisteredSquadUnits.Remove(TWeakObjectPtr<ASquadUnit>(SquadUnit));
	M_NextTacticalUnitIndex = FMath::Min(M_NextTacticalUnitIndex, M_RegisteredSquadUnits.Num());
}

float URTSCoverFinderWorldSubsystem::GetAutomaticCoverSearchRadius(const ASquadUnit& SquadUnit) const
{
	constexpr float MinimumSearchRadius = 100.0f;
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(CoverSettings))
	{
		return MinimumSearchRadius;
	}
	// Every AI player's soldiers use the AI's radius; unset owners keep the default one, as before.
	const float SearchRadius = FRTSPlayers::IsValidAIPlayer(SquadUnit.GetOwningPlayer())
		? CoverSettings->M_EnemyAutomaticCoverSearchRadius
		: CoverSettings->M_AutomaticCoverSearchRadius;
	return FMath::Max(MinimumSearchRadius, SearchRadius);
}

bool URTSCoverFinderWorldSubsystem::TryReserveBestCoverPoint(
	ASquadUnit& SquadUnit,
	AActor* TargetActor,
	const FVector& TargetLocation,
	FRTSCoverPoint& OutCoverPoint,
	const float MaximumDistanceToTarget)
{
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(CoverSettings) || M_CoverPoints.IsEmpty())
	{
		return false;
	}
	const float SearchRadius = GetAutomaticCoverSearchRadius(SquadUnit);
	const TArray<FRTSCoverPoint> BestCandidates = GatherBestTacticalCoverCandidates(
		SquadUnit,
		TargetActor,
		TargetLocation,
		SearchRadius,
		MaximumDistanceToTarget);
	for (const FRTSCoverPoint& CoverPoint : BestCandidates)
	{
		if (IsValid(TargetActor) && not GetHasTargetSpecificFiringLane(
			SquadUnit,
			CoverPoint,
			*TargetActor,
			TargetLocation))
		{
			continue;
		}
		M_CoverReservations.Add(CoverPoint.PointId, TWeakObjectPtr<ASquadUnit>(&SquadUnit));
		OutCoverPoint = CoverPoint;
		return true;
	}
	return false;
}

/** A candidate point with its combat score, so only the best few get a firing-lane trace. */
struct FRTSScoredCombatCoverPoint
{
	FRTSCoverPoint CoverPoint;
	float Score = 0.0f;
};

FRTSCombatCoverSettings URTSCoverFinderWorldSubsystem::BuildCombatCoverSettings() const
{
	FRTSCombatCoverSettings CombatSettings;
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(CoverSettings))
	{
		return CombatSettings;
	}
	CombatSettings.MaximumAimYawDegrees = FMath::Clamp(CoverSettings->M_CombatCoverMaximumAimYawDegrees, 20.0f, 90.0f);
	CombatSettings.ProtectedHalfAngleDegrees = FMath::Clamp(
		CoverSettings->M_CombatCoverProtectedHalfAngleDegrees,
		10.0f,
		90.0f);
	CombatSettings.ProtectionWeight = FMath::Max(0.0f, CoverSettings->M_CombatCoverProtectionWeight);
	CombatSettings.FacingWeight = FMath::Max(0.0f, CoverSettings->M_CombatCoverFacingWeight);
	CombatSettings.TravelWeight = FMath::Max(0.0f, CoverSettings->M_CombatCoverTravelWeight);
	CombatSettings.TravelReferenceDistance = FMath::Max(100.0f, CoverSettings->M_CombatCoverRepositionRadius);
	CombatSettings.MinimumScoreGain = FMath::Max(0.0f, CoverSettings->M_CombatCoverMinimumScoreGain);
	CombatSettings.MinimumEngagementRangeRatio = FMath::Clamp(
		CoverSettings->M_CombatCoverMinimumEngagementRangeRatio,
		0.0f,
		0.9f);
	CombatSettings.MaximumAdvanceTowardTarget = FMath::Max(0.0f, CoverSettings->M_CombatCoverMaximumAdvanceDistance);
	return CombatSettings;
}

int32 URTSCoverFinderWorldSubsystem::AddCoverKeepOutZone(const FRTSCoverKeepOutZone& Zone)
{
	FRTSCoverKeepOutZone& Added = M_CoverKeepOutZones.Add_GetRef(Zone);
	Added.ZoneId = M_NextCoverKeepOutZoneId++;
	return Added.ZoneId;
}

bool URTSCoverFinderWorldSubsystem::UpdateCoverKeepOutZone(const FRTSCoverKeepOutZone& Zone)
{
	FRTSCoverKeepOutZone* const Existing = M_CoverKeepOutZones.FindByPredicate(
		[&Zone](const FRTSCoverKeepOutZone& Candidate) { return Candidate.ZoneId == Zone.ZoneId; });
	if (Existing == nullptr)
	{
		return false;
	}
	*Existing = Zone;
	return true;
}

void URTSCoverFinderWorldSubsystem::RemoveCoverKeepOutZone(const int32 ZoneId)
{
	M_CoverKeepOutZones.RemoveAll([ZoneId](const FRTSCoverKeepOutZone& Zone) { return Zone.ZoneId == ZoneId; });
}

bool URTSCoverFinderWorldSubsystem::GetIsInCoverKeepOutZone(const FVector& Location, const int32 OwningPlayer) const
{
	for (const FRTSCoverKeepOutZone& Zone : M_CoverKeepOutZones)
	{
		if (Zone.OwningPlayer != OwningPlayer)
		{
			continue;
		}
		const FVector2D Offset = FVector2D(Location.X, Location.Y) - Zone.Start;
		const float Along = FVector2D::DotProduct(Offset, Zone.Forward);
		const float Across = FMath::Abs(FVector2D::CrossProduct(Zone.Forward, Offset));
		if (Along >= -Zone.BehindLength && Along <= Zone.AheadLength && Across <= Zone.HalfWidth)
		{
			return true;
		}
	}
	return false;
}

bool URTSCoverFinderWorldSubsystem::GetIsCoverPointAvailableToUnit(
	const FRTSCoverPoint& CoverPoint,
	const ASquadUnit& SquadUnit) const
{
	if (GetIsPointReservedByAnotherUnit(CoverPoint.PointId, SquadUnit) ||
		GetIsCoverPointTemporarilyUnreachable(CoverPoint.PointId) ||
		SquadUnit.GetIsCoverPointRejectedForTarget(CoverPoint.PointId))
	{
		return false;
	}
	if (CoverPoint.BlockingProviderHandle != 0 && not IsValid(ResolveBlockingProvider(CoverPoint)))
	{
		return false;
	}
	const UClimbableRuinSubsystem* const ClimbableRuins = GetWorld()->GetSubsystem<UClimbableRuinSubsystem>();
	const FVector UnitFeet = SquadUnit.GetActorLocation() - FVector::UpVector * SquadUnit.GetSimpleCollisionHalfHeight();
	if (IsValid(ClimbableRuins) && (ClimbableRuins->GetIsOnOtherFloor(UnitFeet, CoverPoint.Location) ||
		ClimbableRuins->GetIsOnSteps(CoverPoint.Location)))
	{
		return false;
	}
	// A pole has cover on every side but no room for a whole squad.
	return CoverPoint.ThinObstacleId == 0 ||
		GetThinObstacleReservationCount(CoverPoint.ThinObstacleId, &SquadUnit) < CoverPoint.ThinObstacleCapacity;
}

bool URTSCoverFinderWorldSubsystem::TryReserveStressRetreatCoverPoint(
	ASquadUnit& SquadUnit,
	const FVector& ThreatLocation,
	const float MaximumDisplacement,
	const float MaximumDistanceToThreat,
	FRTSCoverPoint& OutCoverPoint)
{
	// A point barely further away is not worth giving up cover for, and of two that are equally far from the
	// threat the one that needs the shorter run in the open wins.
	constexpr float MinimumRetreatGain = 300.0f;
	constexpr float RunDistanceCostRatio = 0.5f;
	if (M_CoverPoints.IsEmpty())
	{
		return false;
	}
	const FVector UnitLocation = SquadUnit.GetActorLocation();
	const float CurrentThreatDistance = FVector::Dist2D(UnitLocation, ThreatLocation);
	const FRTSCombatCoverSettings CombatSettings = BuildCombatCoverSettings();
	// The points are looked at where they are stored: nothing is published or removed during the search.
	const FRTSCoverPoint* BestPoint = nullptr;
	float BestScore = 0.0f;
	int32 CandidateCount = 0;
	ForEachCoverPointInRadius(UnitLocation, MaximumDisplacement, [&](const FRTSCoverPoint& CoverPoint)
	{
		++CandidateCount;
		const float ThreatDistance = FVector::Dist2D(CoverPoint.Location, ThreatLocation);
		const float RetreatGain = ThreatDistance - CurrentThreatDistance;
		const bool bOutOfWeaponRange = MaximumDistanceToThreat > 0.0f && ThreatDistance > MaximumDistanceToThreat;
		if (RetreatGain < MinimumRetreatGain || bOutOfWeaponRange)
		{
			return;
		}
		// The cheap comparisons come first; whether the point is free and shields him is only asked of a
		// point that would beat the best one so far.
		const float Score = RetreatGain - RunDistanceCostRatio * FVector::Dist2D(CoverPoint.Location, UnitLocation);
		const bool bIsBetter = BestPoint == nullptr || Score > BestScore;
		if (bIsBetter && GetIsCoverPointAvailableToUnit(CoverPoint, SquadUnit) &&
			FRTSCombatCoverScoring::GetCanAimAt(CoverPoint, ThreatLocation, CombatSettings))
		{
			BestPoint = &CoverPoint;
			BestScore = Score;
		}
	});
	M_TacticalPerformanceSnapshot.CandidateChecksLastFrame += CandidateCount;
	if (BestPoint == nullptr)
	{
		return false;
	}
	M_CoverReservations.Add(BestPoint->PointId, TWeakObjectPtr<ASquadUnit>(&SquadUnit));
	OutCoverPoint = *BestPoint;
	return true;
}

TSubclassOf<UInfantryStressBehaviour> URTSCoverFinderWorldSubsystem::GetInfantryStressBehaviourClass()
{
	if (bM_HasLoadedInfantryStressBehaviourClass)
	{
		return M_InfantryStressBehaviourClass;
	}
	bM_HasLoadedInfantryStressBehaviourClass = true;
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(CoverSettings))
	{
		return nullptr;
	}
	M_InfantryStressBehaviourClass = CoverSettings->M_InfantryStressBehaviourClass.LoadSynchronous();
	if (not IsValid(M_InfantryStressBehaviourClass))
	{
		RTSFunctionLibrary::ReportError(
			"Cover finder: the infantry stress behaviour class " +
			CoverSettings->M_InfantryStressBehaviourClass.ToString() +
			" set in Project Settings > Infantry Cover Finder > Infantry Stress could not be loaded."
			" Stressed soldiers fall back to the native behaviour.");
		M_InfantryStressBehaviourClass = UInfantryStressBehaviour::StaticClass();
	}
	return M_InfantryStressBehaviourClass;
}

UInfantryStressBehaviour* URTSCoverFinderWorldSubsystem::AcquireInfantryStressBehaviour()
{
	const TSubclassOf<UInfantryStressBehaviour> BehaviourClass = GetInfantryStressBehaviourClass();
	if (not IsValid(BehaviourClass))
	{
		return nullptr;
	}
	while (not M_FreeStressBehaviours.IsEmpty())
	{
		UInfantryStressBehaviour* FreeBehaviour = M_FreeStressBehaviours.Pop(EAllowShrinking::No);
		if (IsValid(FreeBehaviour) && FreeBehaviour->GetClass() == BehaviourClass)
		{
			return FreeBehaviour;
		}
	}
	return NewObject<UInfantryStressBehaviour>(this, BehaviourClass);
}

void URTSCoverFinderWorldSubsystem::ReleaseInfantryStressBehaviour(UInfantryStressBehaviour* Behaviour)
{
	if (not IsValid(Behaviour))
	{
		return;
	}
	M_FreeStressBehaviours.Add(Behaviour);
}

void URTSCoverFinderWorldSubsystem::RegisterStressedUnit(ASquadUnit& SquadUnit)
{
	if (M_StressedUnits.IsEmpty())
	{
		M_SecondsUntilStressTick = CoverFinderWorldSubsystemPrivate::StressTickSeconds;
	}
	M_StressedUnits.AddUnique(TWeakObjectPtr<ASquadUnit>(&SquadUnit));
}

void URTSCoverFinderWorldSubsystem::UnregisterStressedUnit(const ASquadUnit& SquadUnit)
{
	M_StressedUnits.RemoveSingleSwap(TWeakObjectPtr<ASquadUnit>(const_cast<ASquadUnit*>(&SquadUnit)), EAllowShrinking::No);
}

void URTSCoverFinderWorldSubsystem::TickStressedUnits(const float DeltaTime)
{
	if (M_StressedUnits.IsEmpty())
	{
		return;
	}
	M_SecondsUntilStressTick -= DeltaTime;
	if (M_SecondsUntilStressTick > 0.0f)
	{
		return;
	}
	M_SecondsUntilStressTick = CoverFinderWorldSubsystemPrivate::StressTickSeconds;
	// Backwards: a soldier whose stress ends on this tick takes itself out, which moves the last one, already
	// ticked, into its place.
	for (int32 UnitIndex = M_StressedUnits.Num() - 1; UnitIndex >= 0; --UnitIndex)
	{
		if (not M_StressedUnits.IsValidIndex(UnitIndex))
		{
			continue;
		}
		ASquadUnit* StressedUnit = M_StressedUnits[UnitIndex].Get();
		if (not IsValid(StressedUnit))
		{
			M_StressedUnits.RemoveAtSwap(UnitIndex, 1, EAllowShrinking::No);
			continue;
		}
		StressedUnit->TickStress();
	}
}

UAnimMontage* URTSCoverFinderWorldSubsystem::FindOrAddSprayMontage(
	UAnimSequenceBase* SprayAnimation,
	const FName SlotName,
	const float BlendSeconds)
{
	if (not IsValid(SprayAnimation))
	{
		return nullptr;
	}
	if (const TObjectPtr<UAnimMontage>* SharedMontage = M_SprayMontages.Find(SprayAnimation))
	{
		const UAnimMontage* FoundMontage = SharedMontage->Get();
		const bool bIsOnWantedSlot = IsValid(FoundMontage) && FoundMontage->SlotAnimTracks.Num() > 0 &&
			FoundMontage->SlotAnimTracks[0].SlotName == SlotName;
		if (bIsOnWantedSlot)
		{
			return SharedMontage->Get();
		}
	}
	UAnimMontage* NewMontage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(
		SprayAnimation,
		SlotName,
		BlendSeconds,
		BlendSeconds);
	if (IsValid(NewMontage))
	{
		M_SprayMontages.Add(SprayAnimation, NewMontage);
	}
	return NewMontage;
}

bool URTSCoverFinderWorldSubsystem::TryReserveCombatCoverPoint(
	ASquadUnit& SquadUnit,
	AActor& TargetActor,
	const FRTSCombatCoverThreats& Threats,
	const float WeaponRange,
	const FRTSCoverPoint* OccupiedCoverPoint,
	FRTSCoverPoint& OutCoverPoint)
{
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(CoverSettings) || M_CoverPoints.IsEmpty())
	{
		return false;
	}
	const FRTSCombatCoverSettings CombatSettings = BuildCombatCoverSettings();
	const FRTSCombatCoverDistanceLimits DistanceLimits = FRTSCombatCoverScoring::BuildDistanceLimits(
		WeaponRange,
		CombatSettings);
	const FVector UnitLocation = SquadUnit.GetActorLocation();
	const float SearchRadius = OccupiedCoverPoint != nullptr
		? CombatSettings.TravelReferenceDistance
		: GetAutomaticCoverSearchRadius(SquadUnit);
	// A point the unit cannot aim from any more is worth leaving for anything usable.
	float ScoreToBeat = TNumericLimits<float>::Lowest();
	float OccupiedScore = 0.0f;
	if (OccupiedCoverPoint != nullptr && FRTSCombatCoverScoring::TryScoreCoverPoint(
		*OccupiedCoverPoint, UnitLocation, Threats, CombatSettings, OccupiedScore))
	{
		ScoreToBeat = OccupiedScore + CombatSettings.MinimumScoreGain;
	}

	const TArray<FRTSCoverPoint> NearbyPoints = FindCoverPointsInRadius(UnitLocation, SearchRadius);
	M_TacticalPerformanceSnapshot.CandidateChecksLastFrame += NearbyPoints.Num();
	TArray<FRTSScoredCombatCoverPoint> ScoredCandidates;
	ScoredCandidates.Reserve(NearbyPoints.Num());
	for (const FRTSCoverPoint& CoverPoint : NearbyPoints)
	{
		float CandidateScore = 0.0f;
		if (not GetIsCombatCoverCandidate(
				CoverPoint, SquadUnit, OccupiedCoverPoint, Threats.PrimaryTargetLocation, DistanceLimits) ||
			not FRTSCombatCoverScoring::TryScoreCoverPoint(
				CoverPoint, UnitLocation, Threats, CombatSettings, CandidateScore) ||
			CandidateScore < ScoreToBeat)
		{
			continue;
		}
		ScoredCandidates.Add({CoverPoint, CandidateScore});
	}
	ScoredCandidates.Sort([](const FRTSScoredCombatCoverPoint& Left, const FRTSScoredCombatCoverPoint& Right)
	{
		return Left.Score > Right.Score;
	});

	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Verbose,
			TEXT("RTS_COVER_COMBAT_SEARCH unit=%s occupied=%d occupied_score=%.2f nearby=%d better=%d best_score=%.2f threats=%d"),
			*SquadUnit.GetName(),
			OccupiedCoverPoint != nullptr ? 1 : 0,
			OccupiedScore,
			NearbyPoints.Num(),
			ScoredCandidates.Num(),
			ScoredCandidates.IsEmpty() ? 0.0f : ScoredCandidates[0].Score,
			Threats.ThreatLocations.Num());
	}
	CoverFinderWorldSubsystemPrivate::FCoverLaneTestBudget LaneTestBudget;
	for (const FRTSScoredCombatCoverPoint& ScoredCandidate : ScoredCandidates)
	{
		const FRTSCoverPoint& CoverPoint = ScoredCandidate.CoverPoint;
		if (not LaneTestBudget.TryTakeTest(CoverPoint.CoverType) ||
			not GetHasTargetSpecificFiringLane(SquadUnit, CoverPoint, TargetActor, Threats.PrimaryTargetLocation))
		{
			continue;
		}
		M_CoverReservations.Add(CoverPoint.PointId, TWeakObjectPtr<ASquadUnit>(&SquadUnit));
		OutCoverPoint = CoverPoint;
		return true;
	}
	return false;
}

bool URTSCoverFinderWorldSubsystem::GetIsCombatCoverCandidate(
	const FRTSCoverPoint& CoverPoint,
	const ASquadUnit& SquadUnit,
	const FRTSCoverPoint* OccupiedCoverPoint,
	const FVector& TargetLocation,
	const FRTSCombatCoverDistanceLimits& DistanceLimits) const
{
	const bool bIsOccupiedPoint = OccupiedCoverPoint != nullptr && CoverPoint.PointId == OccupiedCoverPoint->PointId;
	if (bIsOccupiedPoint || not FRTSCombatCoverScoring::GetIsWithinDistanceLimits(
		CoverPoint, SquadUnit.GetActorLocation(), TargetLocation, DistanceLimits))
	{
		return false;
	}
	return GetIsCoverPointAvailableToUnit(CoverPoint, SquadUnit);
}

TArray<FRTSCoverPoint> URTSCoverFinderWorldSubsystem::GatherBestTacticalCoverCandidates(
	const ASquadUnit& SquadUnit,
	const AActor* TargetActor,
	const FVector& TargetLocation,
	const float SearchRadius,
	const float MaximumDistanceToTarget)
{
	const FVector UnitLocation = SquadUnit.GetActorLocation();
	TArray<FRTSCoverPoint> BestCandidates = FindCoverPointsInRadius(UnitLocation, SearchRadius);
	M_TacticalPerformanceSnapshot.CandidateChecksLastFrame += BestCandidates.Num();
	const bool bLimitTargetDistance = IsValid(TargetActor) && MaximumDistanceToTarget > 0.0f;
	const float MaximumDistanceToTargetSquared = FMath::Square(MaximumDistanceToTarget);
	// Keep-out zones only hold for cover taken without a target: under fire a soldier still uses every cover.
	const bool bApplyKeepOutZones = not IsValid(TargetActor) && not M_CoverKeepOutZones.IsEmpty();
	const int32 OwningPlayer = SquadUnit.GetOwningPlayer();
	BestCandidates.RemoveAll([&](const FRTSCoverPoint& CoverPoint)
	{
		if (bApplyKeepOutZones && GetIsInCoverKeepOutZone(CoverPoint.Location, OwningPlayer))
		{
			return true;
		}
		if (bLimitTargetDistance &&
			FVector::DistSquared(CoverPoint.Location, TargetLocation) > MaximumDistanceToTargetSquared)
		{
			return true;
		}
		if (not GetIsCoverPointAvailableToUnit(CoverPoint, SquadUnit))
		{
			return true;
		}
		return IsValid(TargetActor) && not GetIsCandidateProtectedFromTarget(CoverPoint, TargetLocation);
	});
	// A free spot behind an emplacement (a trench position's gun) is taken as if it lay this much nearer: of the
	// soldiers who settle into a trench by themselves, the first one mans its gun.
	constexpr float EmplacementOperatorHeadStartCm = 800.0f;
	const auto GetRankingDistance = [&UnitLocation](const FRTSCoverPoint& CoverPoint)
	{
		return FVector::Dist(UnitLocation, CoverPoint.Location) -
			(CoverPoint.bIsEmplacementOperatorSlot ? EmplacementOperatorHeadStartCm : 0.0f);
	};
	BestCandidates.Sort([&GetRankingDistance](const FRTSCoverPoint& Left, const FRTSCoverPoint& Right)
	{
		return GetRankingDistance(Left) < GetRankingDistance(Right);
	});
	CoverFinderWorldSubsystemPrivate::FCoverLaneTestBudget LaneTestBudget;
	BestCandidates.RemoveAll([&LaneTestBudget](const FRTSCoverPoint& CoverPoint)
	{
		return not LaneTestBudget.TryTakeTest(CoverPoint.CoverType);
	});
	return BestCandidates;
}

bool URTSCoverFinderWorldSubsystem::TryReserveCoverPointById(
	ASquadUnit& SquadUnit,
	const int64 PointId,
	FRTSCoverPoint& OutCoverPoint)
{
	const int32* CoverPointIndex = M_CoverPointIndices.Find(PointId);
	const bool bIsPublished = CoverPointIndex != nullptr && M_CoverPoints.IsValidIndex(*CoverPointIndex);
	const bool bIsTaken = bIsPublished && GetIsPointReservedByAnotherUnit(PointId, SquadUnit);
	const bool bIsUnreachable = bIsPublished && GetIsCoverPointTemporarilyUnreachable(PointId);
	const bool bObstacleIsFull = bIsPublished && M_CoverPoints[*CoverPointIndex].ThinObstacleId != 0 &&
		GetThinObstacleReservationCount(M_CoverPoints[*CoverPointIndex].ThinObstacleId, &SquadUnit) >=
		M_CoverPoints[*CoverPointIndex].ThinObstacleCapacity;
	if (not bIsPublished || bIsTaken || bIsUnreachable || bObstacleIsFull)
	{
		if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
		{
			UE_LOG(
				LogRTSCoverFinder,
				Verbose,
				TEXT("RTS_COVER_RESERVE_REFUSED unit=%s point=%lld published=%d taken_by=%s unreachable=%d obstacle_full=%d"),
				*SquadUnit.GetName(),
				PointId,
				bIsPublished ? 1 : 0,
				bIsTaken ? *GetNameSafe(GetCoverReservationOwner(PointId)) : TEXT("nobody"),
				bIsUnreachable ? 1 : 0,
				bObstacleIsFull ? 1 : 0);
		}
		return false;
	}
	M_CoverReservations.Add(PointId, TWeakObjectPtr<ASquadUnit>(&SquadUnit));
	OutCoverPoint = M_CoverPoints[*CoverPointIndex];
	return true;
}

const ASquadUnit* URTSCoverFinderWorldSubsystem::GetCoverReservationOwner(const int64 PointId) const
{
	const TWeakObjectPtr<ASquadUnit>* ReservingUnit = M_CoverReservations.Find(PointId);
	return ReservingUnit != nullptr ? ReservingUnit->Get() : nullptr;
}

void URTSCoverFinderWorldSubsystem::ReleaseCoverReservation(
	const ASquadUnit& SquadUnit,
	const int64 PointId)
{
	if (PointId == 0)
	{
		return;
	}
	const TWeakObjectPtr<ASquadUnit>* ReservingUnit = M_CoverReservations.Find(PointId);
	if (ReservingUnit == nullptr || ReservingUnit->Get() != &SquadUnit)
	{
		return;
	}
	M_CoverReservations.Remove(PointId);
}

void URTSCoverFinderWorldSubsystem::ReportCoverPointUnreachable(const int64 PointId)
{
	const UWorld* World = GetWorld();
	if (PointId == 0 || not IsValid(World))
	{
		return;
	}
	// Long enough to stop a queue of units trying the same slot, short enough to recover once a blocker leaves.
	constexpr float UnreachablePointTimeoutSeconds = 30.0f;
	M_UnreachableCoverPointExpiry.Add(PointId, World->GetTimeSeconds() + UnreachablePointTimeoutSeconds);
}

bool URTSCoverFinderWorldSubsystem::GetIsCoverPointTemporarilyUnreachable(const int64 PointId) const
{
	const UWorld* World = GetWorld();
	const float* ExpiryWorldSeconds = M_UnreachableCoverPointExpiry.Find(PointId);
	return ExpiryWorldSeconds != nullptr && IsValid(World) && World->GetTimeSeconds() < *ExpiryWorldSeconds;
}

bool URTSCoverFinderWorldSubsystem::GetIsCoverPointPublished(const int64 PointId) const
{
	return PointId != 0 && M_CoverPointIndices.Contains(PointId);
}

AActor* URTSCoverFinderWorldSubsystem::ResolveBlockingProvider(const FRTSCoverPoint& CoverPoint) const
{
	if (CoverPoint.BlockingProviderHandle == 0)
	{
		return nullptr;
	}
	const TWeakObjectPtr<AActor>* ProviderActor = M_BlockingProviderActors.Find(
		CoverPoint.BlockingProviderHandle);
	return ProviderActor != nullptr ? ProviderActor->Get() : nullptr;
}

void URTSCoverFinderWorldSubsystem::GatherCoverObstacleActors(
	const FRTSCoverPoint& CoverPoint,
	TArray<AActor*>& OutObstacleActors) const
{
	// The space between the soldier and his cover, a little wider than he is and as tall.
	constexpr float ObstacleBoxDepth = 180.0f;
	constexpr float ObstacleBoxHalfWidth = 70.0f;
	AActor* ProviderActor = ResolveBlockingProvider(CoverPoint);
	if (IsValid(ProviderActor))
	{
		OutObstacleActors.AddUnique(ProviderActor);
	}
	const UWorld* World = GetWorld();
	const FVector TowardCover = -CoverPoint.CoverNormal.GetSafeNormal2D();
	if (not IsValid(World) || TowardCover.IsNearlyZero())
	{
		return;
	}
	const float BoxHalfHeight = M_ActiveSettings.AgentHeight * 0.5f;
	const FVector BoxCenter = CoverPoint.Location
		+ TowardCover * (ObstacleBoxDepth * 0.5f)
		+ FVector::UpVector * (BoxHalfHeight + CoverFinderWorldSubsystemPrivate::CapsuleGroundClearance);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(
		Overlaps,
		BoxCenter,
		TowardCover.ToOrientationQuat(),
		CoverFinderWorldSubsystemPrivate::GetAllCoverObjectQueryParams(),
		FCollisionShape::MakeBox(FVector(ObstacleBoxDepth * 0.5f, ObstacleBoxHalfWidth, BoxHalfHeight)),
		CoverFinderWorldSubsystemPrivate::BuildCoverOverlapQueryParams());
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (GetIsScannableEnvironmentComponent(Overlap.GetComponent()) && IsValid(Overlap.GetActor()))
		{
			OutObstacleActors.AddUnique(Overlap.GetActor());
		}
	}
}

bool URTSCoverFinderWorldSubsystem::GetHasTargetSpecificFiringLane(
	const ASquadUnit& SquadUnit,
	const FRTSCoverPoint& CoverPoint,
	const AActor& TargetActor,
	const FVector& TargetLocation)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	// The lane is traced like the soldier's own shot: on its weapon channel, passing through its own and allied units.
	const int32 SquadOwningPlayer = SquadUnit.GetOwningPlayer();
	const ECollisionChannel TargetTraceChannel = FRTSPlayerCollision::GetWeaponTraceChannel(SquadOwningPlayer);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTSCoverFiringLane), true);
	QueryParams.AddIgnoredActor(&SquadUnit);
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(QueryParams, SquadOwningPlayer);
	FHitResult HitResult;
	++M_TacticalPerformanceSnapshot.FiringLaneTracesLastFrame;
	const FVector LaneStart = BuildFiringLaneStart(SquadUnit, CoverPoint);
	const bool bBlockingHit = World->LineTraceSingleByChannel(
		HitResult,
		LaneStart,
		TargetLocation,
		TargetTraceChannel,
		QueryParams);
	const AActor* HitActor = HitResult.GetActor();
	// Another enemy standing in front of the target is still something this unit may shoot, so the lane stays open.
	const int32 HitOwningPlayer = bBlockingHit
		? FRTSPlayerCollision::GetOwningPlayerOfHit(HitActor, HitResult.GetComponent())
		: INDEX_NONE;
	// INDEX_NONE (map geometry) and neutral owners must not count: AreHostile reads any odd owner as the first AI
	// player.
	const bool bHitOtherEnemy = HitOwningPlayer > 0 && FRTSPlayers::AreHostile(SquadOwningPlayer, HitOwningPlayer);
	const bool bHitTarget = bBlockingHit && (HitActor == &TargetActor || bHitOtherEnemy ||
		(IsValid(HitActor) && HitActor->IsOwnedBy(&TargetActor)) ||
		(IsValid(HitActor) && TargetActor.IsOwnedBy(HitActor)));
	M_TacticalPerformanceSnapshot.FiringLaneRejectionsLastFrame += bHitTarget ? 0 : 1;
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Verbose,
			TEXT("Firing lane %s unit=%s type=%d target=%s hit=%s comp=%s lane_cm=%.0f hit_cm=%.0f start_z_above_target=%.0f"),
			bHitTarget ? TEXT("open") : TEXT("rejected"),
			*SquadUnit.GetName(),
			static_cast<int32>(CoverPoint.CoverType),
			*TargetActor.GetName(),
			bBlockingHit ? *GetNameSafe(HitActor) : TEXT("nothing"),
			bBlockingHit ? *GetNameSafe(HitResult.GetComponent()) : TEXT("-"),
			FVector::Dist(LaneStart, TargetLocation),
			bBlockingHit ? HitResult.Distance : -1.0f,
			LaneStart.Z - TargetLocation.Z);
	}
	return bHitTarget;
}

bool URTSCoverFinderWorldSubsystem::GetIsCoverPointValidAgainstTarget(
	const ASquadUnit& SquadUnit,
	const FRTSCoverPoint& CoverPoint,
	const AActor& TargetActor,
	const FVector& TargetLocation)
{
	if (not GetIsCandidateProtectedFromTarget(CoverPoint, TargetLocation))
	{
		return false;
	}
	return GetHasTargetSpecificFiringLane(SquadUnit, CoverPoint, TargetActor, TargetLocation);
}

FVector URTSCoverFinderWorldSubsystem::GetStandingPeekOffset(const FRTSCoverPoint& CoverPoint) const
{
	// Crouch and prone cover fire from where they are, and a soldier in a trench stands up without stepping aside.
	if (RTSCoverTypes::GetFiresFromProtectedPose(CoverPoint.CoverType) ||
		CoverPoint.CoverType == ERTSCoverType::TrenchStandUp)
	{
		return FVector::ZeroVector;
	}
	constexpr float MinimumPeekOffset = 84.0f;
	const FVector SideDirection = CoverFinderWorldSubsystemPrivate::GetStandingSideDirection(
		-CoverPoint.CoverNormal,
		CoverPoint.CoverType);
	return SideDirection * FMath::Max(M_CachedAgentRadius * 2.0f, MinimumPeekOffset);
}

uint64 URTSCoverFinderWorldSubsystem::FindOrAddBlockingProviderHandle(AActor* ProviderActor)
{
	if (not IsValid(ProviderActor) || CoverFinderWorldSubsystemPrivate::GetIsInfantryActor(ProviderActor))
	{
		return 0;
	}
	const TWeakObjectPtr<AActor> WeakProviderActor(ProviderActor);
	if (const uint64* ExistingHandle = M_BlockingProviderHandles.Find(WeakProviderActor))
	{
		return *ExistingHandle;
	}

	uint64 ProviderHandle = M_NextBlockingProviderHandle;
	while (ProviderHandle == 0 || M_BlockingProviderActors.Contains(ProviderHandle))
	{
		++ProviderHandle;
	}
	M_NextBlockingProviderHandle = ProviderHandle + 1;
	M_BlockingProviderActors.Add(ProviderHandle, WeakProviderActor);
	M_BlockingProviderHandles.Add(WeakProviderActor, ProviderHandle);
	return ProviderHandle;
}

void URTSCoverFinderWorldSubsystem::RebuildCoverSpatialGrid()
{
	M_CoverPointIndices.Reset();
	M_CoverSpatialGrid.Reset();
	for (int32 CoverPointIndex = 0; CoverPointIndex < M_CoverPoints.Num(); ++CoverPointIndex)
	{
		const FRTSCoverPoint& CoverPoint = M_CoverPoints[CoverPointIndex];
		M_CoverPointIndices.Add(CoverPoint.PointId, CoverPointIndex);
		M_CoverSpatialGrid.FindOrAdd(GetCoverSpatialCell(CoverPoint.Location)).Add(CoverPointIndex);
	}
}

void URTSCoverFinderWorldSubsystem::TickTacticalCoverUnits()
{
	SCOPE_CYCLE_COUNTER(STAT_RTSCoverFinder_TacticalUpdates);
	const double StartSeconds = FPlatformTime::Seconds();
	M_TacticalPerformanceSnapshot.UnitUpdatesLastFrame = 0;
	M_TacticalPerformanceSnapshot.CandidateChecksLastFrame = 0;
	M_TacticalPerformanceSnapshot.FiringLaneTracesLastFrame = 0;
	M_TacticalPerformanceSnapshot.FiringLaneRejectionsLastFrame = 0;
	RemoveInvalidTacticalReferences();

	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	const UWorld* World = GetWorld();
	// Units cannot move while paused, so deciding now would only reserve points nobody can walk to.
	const bool bWorldIsPaused = IsValid(World) && World->IsPaused();
	if (not IsValid(CoverSettings) || not CoverSettings->bM_EnableAutomaticCoverUse || bWorldIsPaused)
	{
		M_TacticalPerformanceSnapshot.RegisteredUnitCount = M_RegisteredSquadUnits.Num();
		M_TacticalPerformanceSnapshot.ReservedPointCount = M_CoverReservations.Num();
		M_TacticalPerformanceSnapshot.GameThreadMillisecondsLastFrame = 0.0f;
		return;
	}

	const int32 MaximumUpdates = FMath::Clamp(
		CoverSettings->M_MaximumTacticalUnitUpdatesPerFrame,
		1,
		64);
	const int32 UpdatesToPerform = FMath::Min(MaximumUpdates, M_RegisteredSquadUnits.Num());
	while (M_TacticalPerformanceSnapshot.UnitUpdatesLastFrame < UpdatesToPerform &&
		not M_RegisteredSquadUnits.IsEmpty())
	{
		if (M_NextTacticalUnitIndex >= M_RegisteredSquadUnits.Num())
		{
			M_NextTacticalUnitIndex = 0;
		}
		ASquadUnit* SquadUnit = M_RegisteredSquadUnits[M_NextTacticalUnitIndex].Get();
		++M_NextTacticalUnitIndex;
		if (not IsValid(SquadUnit))
		{
			continue;
		}
		SquadUnit->UpdatePlannedMoveArrival();
		SquadUnit->UpdateAutomaticCover(*this);
		++M_TacticalPerformanceSnapshot.UnitUpdatesLastFrame;
	}

	M_TacticalPerformanceSnapshot.RegisteredUnitCount = M_RegisteredSquadUnits.Num();
	M_TacticalPerformanceSnapshot.ReservedPointCount = M_CoverReservations.Num();
	M_TacticalPerformanceSnapshot.GameThreadMillisecondsLastFrame = static_cast<float>(
		(FPlatformTime::Seconds() - StartSeconds) * 1000.0);
	M_TacticalPerformanceSnapshot.MaximumGameThreadMilliseconds = FMath::Max(
		M_TacticalPerformanceSnapshot.MaximumGameThreadMilliseconds,
		M_TacticalPerformanceSnapshot.GameThreadMillisecondsLastFrame);
}

void URTSCoverFinderWorldSubsystem::RemoveInvalidTacticalReferences()
{
	M_RegisteredSquadUnits.RemoveAll([](const TWeakObjectPtr<ASquadUnit>& SquadUnit)
	{
		return not SquadUnit.IsValid();
	});
	for (auto ReservationIterator = M_CoverReservations.CreateIterator(); ReservationIterator; ++ReservationIterator)
	{
		if (not ReservationIterator.Value().IsValid() ||
			not M_CoverPointIndices.Contains(ReservationIterator.Key()))
		{
			ReservationIterator.RemoveCurrent();
		}
	}
	const UWorld* World = GetWorld();
	const float WorldSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.0f;
	for (auto UnreachableIterator = M_UnreachableCoverPointExpiry.CreateIterator(); UnreachableIterator;
	     ++UnreachableIterator)
	{
		if (WorldSeconds >= UnreachableIterator.Value())
		{
			UnreachableIterator.RemoveCurrent();
		}
	}
	for (auto RevokedIterator = M_RevokedCoverPointExpiry.CreateIterator(); RevokedIterator; ++RevokedIterator)
	{
		if (WorldSeconds >= RevokedIterator.Value())
		{
			RevokedIterator.RemoveCurrent();
		}
	}
	for (auto ProviderIterator = M_BlockingProviderHandles.CreateIterator(); ProviderIterator; ++ProviderIterator)
	{
		if (ProviderIterator.Key().IsValid())
		{
			continue;
		}
		M_BlockingProviderActors.Remove(ProviderIterator.Value());
		ProviderIterator.RemoveCurrent();
	}
	M_NextTacticalUnitIndex = FMath::Min(M_NextTacticalUnitIndex, M_RegisteredSquadUnits.Num());
	RemoveSocketCoverOfDestroyedActors();
	RetryActorSocketCover();
	RereadSpawnedSocketCover();
}

FIntPoint URTSCoverFinderWorldSubsystem::GetCoverSpatialCell(const FVector& Location) const
{
	return FIntPoint(
		FMath::FloorToInt(Location.X / CoverFinderWorldSubsystemPrivate::CoverSpatialCellSize),
		FMath::FloorToInt(Location.Y / CoverFinderWorldSubsystemPrivate::CoverSpatialCellSize));
}

FVector URTSCoverFinderWorldSubsystem::BuildFiringLaneStart(
	const ASquadUnit& SquadUnit,
	const FRTSCoverPoint& CoverPoint) const
{
	if (CoverPoint.CoverType == ERTSCoverType::Crouch)
	{
		return CoverPoint.GetHoldLocation() + FVector::UpVector * CoverFinderWorldSubsystemPrivate::CrouchFiringHeight;
	}
	if (CoverPoint.CoverType == ERTSCoverType::Prone)
	{
		return CoverPoint.GetHoldLocation() + FVector::UpVector * CoverFinderWorldSubsystemPrivate::ProneFiringHeight;
	}
	// Tested from where this unit's expose animation ends, so an open lane means the real muzzle is clear.
	const FVector ExposedOffset = SquadUnit.GetStandingCoverExposedWorldOffset(
		CoverPoint,
		GetStandingPeekOffset(CoverPoint));
	return CoverPoint.GetHoldLocation() + ExposedOffset
		+ FVector::UpVector * CoverFinderWorldSubsystemPrivate::StandingFiringHeight;
}

bool URTSCoverFinderWorldSubsystem::GetIsCandidateProtectedFromTarget(
	const FRTSCoverPoint& CoverPoint,
	const FVector& TargetLocation) const
{
	// The cover aim offsets decide how far to the side a target may be before the point is useless against it.
	return FRTSCombatCoverScoring::GetCanAimAt(CoverPoint, TargetLocation, BuildCombatCoverSettings());
}

bool URTSCoverFinderWorldSubsystem::GetIsPointReservedByAnotherUnit(
	const int64 PointId,
	const ASquadUnit& SquadUnit) const
{
	const TWeakObjectPtr<ASquadUnit>* ReservingUnit = M_CoverReservations.Find(PointId);
	return ReservingUnit != nullptr && ReservingUnit->IsValid() && ReservingUnit->Get() != &SquadUnit;
}

void URTSCoverFinderWorldSubsystem::LogPerformanceReport() const
{
	int32 CrouchCoverCount = 0;
	int32 StandingLeftCoverCount = 0;
	int32 StandingRightCoverCount = 0;
	int32 ProneCoverCount = 0;
	int32 AuthoredCoverCount = 0;
	for (const FRTSCoverPoint& CoverPoint : M_CoverPoints)
	{
		if (CoverPoint.ProviderRegistrationId != 0)
		{
			++AuthoredCoverCount;
		}
		switch (CoverPoint.CoverType)
		{
		case ERTSCoverType::Crouch:
			++CrouchCoverCount;
			break;
		case ERTSCoverType::StandingLeft:
			++StandingLeftCoverCount;
			break;
		case ERTSCoverType::StandingRight:
			++StandingRightCoverCount;
			break;
		case ERTSCoverType::Prone:
			++ProneCoverCount;
			break;
		default:
			break;
		}
	}
	UE_LOG(
		LogRTSCoverFinder,
		Display,
		TEXT("RTS_COVER_PERF domain=%s samples=%d projected=%d queries=%d raw=%d points=%d authored=%d landscape_cached=%d environment_cached=%d crouch=%d standing_left=%d standing_right=%d prone=%d prone_lost=%d prone_companions=%d high_directions=%d openings=%d valid_gaps=%d gt_total_ms=%.3f gt_avg_frame_ms=%.3f gt_max_frame_ms=%.3f worker_ms=%.3f wall_ms=%.3f"),
		M_ActiveScanDomain == ECoverFinderScanDomain::Landscape ? TEXT("landscape") : TEXT("environment"),
		M_LastPerformanceSnapshot.PlannedSampleCount,
		M_LastPerformanceSnapshot.ProjectedSampleCount,
		M_LastPerformanceSnapshot.WorldQueryCount,
		M_LastPerformanceSnapshot.RawCandidateCount,
		M_LastPerformanceSnapshot.CoverPointCount,
		AuthoredCoverCount,
		M_LandscapeCoverPoints.Num(),
		M_EnvironmentCoverPoints.Num(),
		CrouchCoverCount,
		StandingLeftCoverCount,
		StandingRightCoverCount,
		ProneCoverCount,
		M_PronePointsLostAtLastPublication,
		M_ProneCompanionCache.Num(),
		M_LastPerformanceSnapshot.StandingSurfaceDirectionCount,
		M_LastPerformanceSnapshot.StandingOpeningCount,
		M_LastPerformanceSnapshot.ValidatedStandingGapCount,
		M_LastPerformanceSnapshot.TotalGameThreadMilliseconds,
		M_LastPerformanceSnapshot.AverageGameThreadMillisecondsPerSamplingFrame,
		M_LastPerformanceSnapshot.MaximumGameThreadMillisecondsInOneSamplingFrame,
		M_LastPerformanceSnapshot.WorkerMilliseconds,
		M_LastPerformanceSnapshot.WallClockMilliseconds);
	UE_LOG(
		LogRTSCoverFinder,
		Display,
		TEXT("RTS_COVER_TACTICAL_PERF registered=%d reserved=%d updates_frame=%d candidate_checks_frame=%d lane_traces_frame=%d gt_frame_ms=%.3f gt_max_ms=%.3f"),
		M_TacticalPerformanceSnapshot.RegisteredUnitCount,
		M_TacticalPerformanceSnapshot.ReservedPointCount,
		M_TacticalPerformanceSnapshot.UnitUpdatesLastFrame,
		M_TacticalPerformanceSnapshot.CandidateChecksLastFrame,
		M_TacticalPerformanceSnapshot.FiringLaneTracesLastFrame,
		M_TacticalPerformanceSnapshot.GameThreadMillisecondsLastFrame,
		M_TacticalPerformanceSnapshot.MaximumGameThreadMilliseconds);
}

void URTSCoverFinderWorldSubsystem::RequestDebugCapture(const FString& ScreenshotName)
{
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UWorld* World = GetWorld();
		if (not IsValid(World))
		{
			return;
		}

		const FString RequestedName = ScreenshotName.IsEmpty()
			? CoverFinderWorldSubsystemPrivate::BuildDefaultScreenshotName(*World)
			: FPaths::MakeValidFileName(ScreenshotName);
		const FString ScreenshotDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("CoverFinderDebug"));
		IFileManager::Get().MakeDirectory(*ScreenshotDirectory, true);
		M_PendingScreenshotPath = FPaths::Combine(ScreenshotDirectory, RequestedName);
		bM_CaptureAfterScan = true;
		ForceRescan();
	}
}

void URTSCoverFinderWorldSubsystem::RequestTestCoverValidation(
	const float DelaySeconds,
	const bool bCaptureScreenshot)
{
	// The scenario unpauses the game and orders squads around, so it only exists in cover-debug builds.
#if RTS_WITH_MAP_TESTS
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		M_TestCoverScenario.Start(DelaySeconds, bCaptureScreenshot);
	}
#endif
}

const URTSCoverFinderDeveloperSettings* URTSCoverFinderWorldSubsystem::GetCoverFinderSettings() const
{
	const URTSCoverFinderDeveloperSettings* CoverSettings = URTSCoverFinderDeveloperSettings::Get();
	if (IsValid(CoverSettings))
	{
		return CoverSettings;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("URTSCoverFinderDeveloperSettings default object"),
		TEXT("GetCoverFinderSettings"),
		this);
	return nullptr;
}

const ANavigationData* URTSCoverFinderWorldSubsystem::FindNavigationDataForAgent(
	const FNavDataConfig& AgentConfig) const
{
	// No error report here: a world without navigation for this agent is a normal state for the cover finder,
	// which then postpones its scan.
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(NavigationSystem))
	{
		return nullptr;
	}
	return NavigationSystem->GetNavDataForProps(static_cast<const FNavAgentProperties&>(AgentConfig));
}

const ANavigationData* URTSCoverFinderWorldSubsystem::GetCharacterNavigationData() const
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return nullptr;
	}

	URTSNavAgentRegistry* NavAgentRegistry = URTSNavAgentRegistry::Get(World);
	if (not IsValid(NavAgentRegistry))
	{
		return nullptr;
	}

	const FNavDataConfig* CharacterConfig = NavAgentRegistry->FindAgentConfig(World, ERTSNavAgents::Character);
	if (CharacterConfig == nullptr)
	{
		return nullptr;
	}
	return FindNavigationDataForAgent(*CharacterConfig);
}

bool URTSCoverFinderWorldSubsystem::GatherNavigationScanInputs(
	TArray<FBox>& OutTileBounds,
	float& OutAgentRadius,
	float& OutAgentHeight)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}

	URTSNavAgentRegistry* NavAgentRegistry = URTSNavAgentRegistry::Get(World);
	if (not IsValid(NavAgentRegistry))
	{
		return false;
	}

	const FNavDataConfig* CharacterConfig = NavAgentRegistry->FindAgentConfig(World, ERTSNavAgents::Character);
	if (CharacterConfig == nullptr)
	{
		return false;
	}
	OutAgentRadius = CharacterConfig->AgentRadius;
	OutAgentHeight = CharacterConfig->AgentHeight;

	const ANavigationData* NavigationData = FindNavigationDataForAgent(*CharacterConfig);
	const ARecastNavMesh* RecastNavMesh = Cast<ARecastNavMesh>(NavigationData);
	if (not IsValid(RecastNavMesh))
	{
		return false;
	}

	TArray<FNavTileRef> NavigationTileReferences;
	RecastNavMesh->GetAllNavMeshTiles(NavigationTileReferences);
	M_LastScanBounds = FBox(ForceInit);
	for (const FNavTileRef NavigationTileReference : NavigationTileReferences)
	{
		const FBox NavigationTileBounds = RecastNavMesh->GetNavMeshTileBounds(NavigationTileReference);
		if (NavigationTileBounds.IsValid == 0)
		{
			continue;
		}
		OutTileBounds.Add(NavigationTileBounds);
		M_LastScanBounds += NavigationTileBounds;
	}
	return not OutTileBounds.IsEmpty();
}

bool URTSCoverFinderWorldSubsystem::GatherEnvironmentScanBounds(
	TArray<FBox>& OutEnvironmentBounds)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || M_LastScanBounds.IsValid == 0)
	{
		return false;
	}

	TArray<FOverlapResult> EnvironmentOverlaps;
	World->OverlapMultiByObjectType(
		EnvironmentOverlaps,
		M_LastScanBounds.GetCenter(),
		FQuat::Identity,
		CoverFinderWorldSubsystemPrivate::GetAllCoverObjectQueryParams(),
		FCollisionShape::MakeBox(M_LastScanBounds.GetExtent()),
		CoverFinderWorldSubsystemPrivate::BuildCoverOverlapQueryParams());

	++M_EnvironmentScanIndex;
	// Wide enough to hold the row of grid positions that looks at the object from GridAxisLookDistance away.
	const float HorizontalExpansion = FMath::Max(
		M_ActiveSettings.MaximumCoverSearchDistance + M_ActiveSettings.AgentRadius,
		M_ActiveSettings.GridAxisLookDistance);
	// First every body is compared with the last scan: which rings are probed again depends on what changed.
	TArray<FBox> ChangedAreas;
	TArray<int32> ScannableOverlapIndices;
	TArray<FBox> ScannableCollisionBounds;
	ScannableOverlapIndices.Reserve(EnvironmentOverlaps.Num());
	ScannableCollisionBounds.Reserve(EnvironmentOverlaps.Num());
	for (int32 OverlapIndex = 0; OverlapIndex < EnvironmentOverlaps.Num(); ++OverlapIndex)
	{
		const FOverlapResult& EnvironmentOverlap = EnvironmentOverlaps[OverlapIndex];
		if (not GetIsScannableEnvironmentComponent(EnvironmentOverlap.GetComponent()))
		{
			continue;
		}
		const FBox CollisionBounds = GetOverlapCollisionBounds(EnvironmentOverlap);
		if (CollisionBounds.Min.ContainsNaN() || CollisionBounds.Max.ContainsNaN())
		{
			// Bounds that are not numbers say nothing about where the body is, so nothing can be sampled around
			// it; left untracked, the area it stood in before is sampled again as that of a body that left.
			CoverFinderWorldSubsystemPrivate::LogUnusableBodyBounds(
				EnvironmentOverlap.GetComponent(), EnvironmentOverlap.ItemIndex, CollisionBounds, TEXT("not_finite"));
			continue;
		}
		TrackBodyChange(
			FCoverObstacleKey{EnvironmentOverlap.GetComponent(), EnvironmentOverlap.ItemIndex},
			CollisionBounds,
			ChangedAreas);
		ScannableOverlapIndices.Add(OverlapIndex);
		ScannableCollisionBounds.Add(CollisionBounds);
	}
	RemoveVanishedBodies(ChangedAreas);
	PrepareChangedAreaScan(ChangedAreas);

	for (int32 ScannableIndex = 0; ScannableIndex < ScannableOverlapIndices.Num(); ++ScannableIndex)
	{
		const FOverlapResult& EnvironmentOverlap = EnvironmentOverlaps[ScannableOverlapIndices[ScannableIndex]];
		const FBox& CollisionBounds = ScannableCollisionBounds[ScannableIndex];
		const FVector FootprintSize = CollisionBounds.GetSize();
		const bool bIsLargeObject = FootprintSize.X * FootprintSize.Y >
			CoverFinderWorldSubsystemPrivate::LargeObjectFootprintSquareCentimeters;
		if (bIsLargeObject)
		{
			AppendLargeObjectScanBounds(
				CollisionBounds.ExpandBy(FVector(HorizontalExpansion, HorizontalExpansion, 0.0f)),
				OutEnvironmentBounds);
			if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
			{
				UE_LOG(
					LogRTSCoverFinder,
					Verbose,
					TEXT("RTS_COVER_LARGE_SCAN_OBJECT actor=%s component=%s footprint_m=(%.0f x %.0f): sampled only on the navigation tiles it overlaps"),
					*GetNameSafe(EnvironmentOverlap.GetActor()),
					*GetNameSafe(EnvironmentOverlap.GetComponent()),
					FootprintSize.X / 100.0f,
					FootprintSize.Y / 100.0f);
			}
			continue;
		}
		CoverFinderWorldSubsystemPrivate::AppendEnvironmentScanBounds(
			CollisionBounds,
			HorizontalExpansion,
			OutEnvironmentBounds);
		if (M_ActiveSettings.bProbeThinObstacles)
		{
			PlanThinObstacleProbing(EnvironmentOverlap, CollisionBounds);
		}
	}
	RemoveUnseenThinObstacleCaches();
	return not OutEnvironmentBounds.IsEmpty();
}

void URTSCoverFinderWorldSubsystem::TrackBodyChange(
	const FCoverObstacleKey& BodyKey,
	const FBox& CollisionBounds,
	TArray<FBox>& InOutChangedAreas)
{
	const float InfluenceDistance = GetChangedAreaInfluenceDistance();
	const FVector Influence(InfluenceDistance, InfluenceDistance, 0.0f);
	FCoverTrackedBody* TrackedBody = M_ChangedArea.TrackedBodies.Find(BodyKey);
	const bool bHasChanged = TrackedBody == nullptr ||
		CoverFinderWorldSubsystemPrivate::GetHaveBodyBoundsChanged(TrackedBody->CollisionBounds, CollisionBounds);
	// A body that covers more cells than the whole scan most likely reports broken bounds.
	const FBox NoClampBounds(ForceInit);
	if (bHasChanged && FCoverFinderAlgorithms::GetChangedAreaCellCount(CollisionBounds, NoClampBounds) >
		FCoverFinderAlgorithms::GetChangedAreaCellCount(M_LastScanBounds, NoClampBounds))
	{
		CoverFinderWorldSubsystemPrivate::LogUnusableBodyBounds(
			BodyKey.Component.Get(), BodyKey.ItemIndex, CollisionBounds, TEXT("oversized"));
	}
	if (TrackedBody == nullptr)
	{
		M_ChangedArea.TrackedBodies.Add(BodyKey, FCoverTrackedBody{CollisionBounds, M_EnvironmentScanIndex});
		InOutChangedAreas.Add(CollisionBounds.ExpandBy(Influence));
		return;
	}
	TrackedBody->LastSeenScanIndex = M_EnvironmentScanIndex;
	if (not bHasChanged)
	{
		return;
	}
	InOutChangedAreas.Add(TrackedBody->CollisionBounds.ExpandBy(Influence));
	InOutChangedAreas.Add(CollisionBounds.ExpandBy(Influence));
	TrackedBody->CollisionBounds = CollisionBounds;
}

void URTSCoverFinderWorldSubsystem::RemoveVanishedBodies(TArray<FBox>& InOutChangedAreas)
{
	const float InfluenceDistance = GetChangedAreaInfluenceDistance();
	const FVector Influence(InfluenceDistance, InfluenceDistance, 0.0f);
	for (auto BodyIterator = M_ChangedArea.TrackedBodies.CreateIterator(); BodyIterator; ++BodyIterator)
	{
		if (BodyIterator.Value().LastSeenScanIndex == M_EnvironmentScanIndex)
		{
			continue;
		}
		InOutChangedAreas.Add(BodyIterator.Value().CollisionBounds.ExpandBy(Influence));
		BodyIterator.RemoveCurrent();
	}
}

float URTSCoverFinderWorldSubsystem::GetChangedAreaInfluenceDistance() const
{
	// Mirrors StartNextObservation: a grid position may slide this far onto the navmesh.
	constexpr float GridProjectionSlideRatio = 0.45f;
	// A grid position's far look or re-aim places a second probe just off the surface it hit; that probe looks
	// back at the same surface only, so it reaches the stand-off past the first probe and no further.
	const float ProbeReach = FMath::Max(M_ActiveSettings.MaximumCoverSearchDistance, M_ActiveSettings.GridAxisLookDistance) +
		FCoverFinderAlgorithms::GetProbeStandOffDistance(M_ActiveSettings);
	// Prone probes look past the face they hit; standing probes test a gap beside the soldier.
	const float BeyondReach = RTSCoverFinderConstants::ProneCoverClearDepth +
		M_ActiveSettings.StandingPeekGapWidth + 2.0f * M_ActiveSettings.StandingSpaceRadius;
	return M_ActiveSettings.SearchGridSpacing * GridProjectionSlideRatio + ProbeReach + BeyondReach;
}

bool URTSCoverFinderWorldSubsystem::GetMayRescanOnlyChangedAreas() const
{
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	return IsValid(CoverSettings) && CoverSettings->bM_RescanOnlyChangedAreas &&
		M_ChangedArea.bWorkerKeepsCells &&
		CoverFinderWorldSubsystemPrivate::GetAreChangedAreaSettingsEqual(M_ChangedArea.KeptCellsSettings, M_ActiveSettings);
}

void URTSCoverFinderWorldSubsystem::PrepareChangedAreaScan(const TArray<FBox>& ChangedAreas)
{
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	const bool bMayMerge = GetMayRescanOnlyChangedAreas() && not M_ChangedArea.bFullRescanRequested;
	const int32 VerificationPeriod = CoverFinderWorldSubsystemPrivate::GetChangedAreaVerificationPeriod();
	const bool bVerify = bMayMerge && VerificationPeriod > 0 &&
		++M_ChangedArea.MergeableScanCount % VerificationPeriod == 0;
	FCoverChangedAreaScan& Scan = M_ChangedArea.ActiveScan;
	Scan = FCoverChangedAreaScan();
	Scan.bIsPartial = bMayMerge && not bVerify;
	Scan.bVerifyPartialMerge = bVerify;
	Scan.RefreshScanCount = IsValid(CoverSettings) ? FMath::Max(0, CoverSettings->M_ChangedAreaRefreshScans) : 0;
	Scan.RefreshSlot = Scan.RefreshScanCount > 0 ? M_ChangedArea.NextRefreshSlot % Scan.RefreshScanCount : 0;
	M_ChangedArea.NextRefreshSlot = Scan.RefreshSlot + 1;
	// Samples and ring probes only exist where the scan looks, so cells further out are never asked for. The
	// margin keeps every cell a body on the edge of the scan can affect.
	const float CellBoundsMargin = GetChangedAreaInfluenceDistance() + RTSCoverFinderConstants::ChangedAreaCellSize;
	const FBox CellBounds = M_LastScanBounds.ExpandBy(FVector(CellBoundsMargin, CellBoundsMargin, 0.0f));
	const bool bAreCellsWithinBudget = FCoverFinderAlgorithms::TryAppendChangedAreaCells(
		ChangedAreas,
		CellBounds,
		RTSCoverFinderConstants::ChangedAreaMaximumCellCount,
		Scan.ChangedCells);
	if (not bAreCellsWithinBudget)
	{
		// Too much changed to list cell by cell: sample everything, which needs no cells.
		if (Scan.bIsPartial || Scan.bVerifyPartialMerge)
		{
			UE_LOG(LogRTSCoverFinder, Warning,
				TEXT("RTS_COVER_CHANGED_AREA_OVER_BUDGET changed_areas=%d cell_budget=%lld: this scan samples everything"),
				ChangedAreas.Num(),
				RTSCoverFinderConstants::ChangedAreaMaximumCellCount);
		}
		Scan.bIsPartial = false;
		Scan.bVerifyPartialMerge = false;
	}
	M_ChangedArea.ActiveScanOwnChangedCells = Scan.ChangedCells;
	Scan.ChangedCells.Append(M_ChangedArea.CarriedOverCells);
	M_ChangedArea.CarriedOverCells.Reset();

	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	M_ChangedArea.bNavigationBuildAtScanStart = IsValid(NavigationSystem) &&
		NavigationSystem->IsNavigationBuildInProgress();
	M_ChangedArea.bFullRescanRequested = false;
	// Until this scan's result is accepted the worker's kept cover may be half replaced.
	M_ChangedArea.bWorkerKeepsCells = false;
}

bool URTSCoverFinderWorldSubsystem::GetIsRingProbeDue(
	const FCoverThinObstacleCache& ObstacleCache,
	const FBox& RingBounds) const
{
	if (ObstacleCache.LastRingProbeScanIndex == INDEX_NONE)
	{
		return true;
	}
	if (M_ChangedArea.ActiveScan.bIsPartial)
	{
		// The partial scan keeps the grid's cover only where nothing changed; the same goes for rings.
		return FCoverFinderAlgorithms::GetIsRescannedCell(
			FCoverFinderAlgorithms::GetChangedAreaCell(RingBounds.GetCenter()),
			M_ChangedArea.ActiveScan);
	}
	// The cache id staggers the refreshes, so the obstacles of a map take turns instead of all coming due at once.
	const int32 RefreshScanCount = FMath::Max(1, M_ActiveSettings.ThinObstacleRefreshScanCount);
	return (M_EnvironmentScanIndex + static_cast<int32>(ObstacleCache.CacheId)) % RefreshScanCount == 0;
}

void URTSCoverFinderWorldSubsystem::AcceptChangedAreaScan(const FCoverGenerationResult& GenerationResult)
{
	M_ChangedArea.bWorkerKeepsCells = true;
	M_ChangedArea.KeptCellsSettings = M_ActiveSettings;
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const bool bNavigationBuildNow = IsValid(NavigationSystem) && NavigationSystem->IsNavigationBuildInProgress();
	if (M_ChangedArea.ActiveScan.bIsPartial && (M_ChangedArea.bNavigationBuildAtScanStart || bNavigationBuildNow))
	{
		M_ChangedArea.CarriedOverCells = MoveTemp(M_ChangedArea.ActiveScanOwnChangedCells);
	}
	M_ChangedArea.ActiveScanOwnChangedCells.Reset();
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(LogRTSCoverFinder, Display,
			TEXT("RTS_COVER_CHANGED_AREA_RESULT generation=%llu partial=%d kept_candidates=%d points=%d republished=%d publish_ms=%.3f gather_ms=%.3f carried_cells=%d verify_only_full=%d verify_only_partial=%d verify_unmatched_full=%d verify_unmatched_partial=%d verify_unmatched_full_kept=%d verify_unmatched_full_near_changed=%d"),
			GenerationResult.Generation,
			M_ChangedArea.ActiveScan.bIsPartial ? 1 : 0,
			GenerationResult.KeptCandidateCount,
			M_EnvironmentCoverPoints.Num(),
			M_ChangedArea.bLastScanRepublished ? 1 : 0,
			M_ChangedArea.LastPublishMilliseconds,
			M_ChangedArea.LastGatherMilliseconds,
			M_ChangedArea.CarriedOverCells.Num(),
			GenerationResult.VerifyOnlyInFullCount,
			GenerationResult.VerifyOnlyInPartialCount,
			GenerationResult.VerifyUnmatchedFullCount,
			GenerationResult.VerifyUnmatchedPartialCount,
			GenerationResult.VerifyUnmatchedFullInKeptCellsCount,
			GenerationResult.VerifyUnmatchedFullNearChangedCount);
		LogChangedAreaVerifyDetails(GenerationResult);
	}
}

void URTSCoverFinderWorldSubsystem::LogChangedAreaVerifyDetails(const FCoverGenerationResult& GenerationResult) const
{
	if (CoverFinderWorldSubsystemPrivate::GetChangedAreaVerificationPeriod() == 0)
	{
		return;
	}
	// Every scan's changed cells, so an unmatched point can be checked offline against the scans after it.
	constexpr int32 CellsPerLogLine = 200;
	TArray<FIntPoint> ChangedCells = M_ChangedArea.ActiveScan.ChangedCells.Array();
	for (int32 FirstCellIndex = 0; FirstCellIndex < ChangedCells.Num(); FirstCellIndex += CellsPerLogLine)
	{
		FString CellList;
		const int32 EndCellIndex = FMath::Min(ChangedCells.Num(), FirstCellIndex + CellsPerLogLine);
		for (int32 CellIndex = FirstCellIndex; CellIndex < EndCellIndex; ++CellIndex)
		{
			CellList += FString::Printf(TEXT("%d,%d;"), ChangedCells[CellIndex].X, ChangedCells[CellIndex].Y);
		}
		UE_LOG(LogRTSCoverFinder, Display, TEXT("RTS_COVER_CHANGED_AREA_CELLS generation=%llu cells=%s"),
			GenerationResult.Generation, *CellList);
	}
	for (const FRTSCoverPoint& UnmatchedPoint : GenerationResult.VerifyUnmatchedFullSamples)
	{
		const FIntPoint PointCell = FCoverFinderAlgorithms::GetChangedAreaCell(UnmatchedPoint.Location);
		UE_LOG(LogRTSCoverFinder, Display,
			TEXT("RTS_COVER_CHANGED_AREA_UNMATCHED generation=%llu x=%.0f y=%.0f z=%.0f cell=%d,%d type=%d"),
			GenerationResult.Generation,
			UnmatchedPoint.Location.X,
			UnmatchedPoint.Location.Y,
			UnmatchedPoint.Location.Z,
			PointCell.X,
			PointCell.Y,
			static_cast<int32>(UnmatchedPoint.CoverType));
	}
}

void URTSCoverFinderWorldSubsystem::LogChangedAreaPlan(const FCoverSamplePlanResult& PlanResult) const
{
	if (M_ActiveScanDomain != ECoverFinderScanDomain::Environment)
	{
		return;
	}
	UE_LOG(LogRTSCoverFinder, Display,
		TEXT("RTS_COVER_CHANGED_AREA_PLAN generation=%llu partial=%d verify=%d samples=%d full_scan_samples=%d sampled_pct=%.1f changed_cells=%d refresh_slot=%d/%d"),
		PlanResult.Generation,
		PlanResult.bIsPartial ? 1 : 0,
		M_ChangedArea.ActiveScan.bVerifyPartialMerge ? 1 : 0,
		M_SamplingState.SampleLocations.Num(),
		PlanResult.FullScanSampleCount,
		PlanResult.FullScanSampleCount > 0 ? 100.0 * M_SamplingState.SampleLocations.Num() / PlanResult.FullScanSampleCount : 0.0,
		M_ChangedArea.ActiveScan.ChangedCells.Num(),
		M_ChangedArea.ActiveScan.RefreshSlot,
		M_ChangedArea.ActiveScan.RefreshScanCount);
}

bool URTSCoverFinderWorldSubsystem::GetAreEnvironmentPointsUnchanged(
	const TArray<FRTSCoverPoint>& NewEnvironmentPoints) const
{
	if (NewEnvironmentPoints.Num() != M_EnvironmentCoverPoints.Num())
	{
		return false;
	}
	// Finalized points come in a fixed order with IDs made from their values, so equal lists match one by one.
	for (int32 PointIndex = 0; PointIndex < NewEnvironmentPoints.Num(); ++PointIndex)
	{
		if (NewEnvironmentPoints[PointIndex].PointId != M_EnvironmentCoverPoints[PointIndex].PointId)
		{
			return false;
		}
	}
	return true;
}

void URTSCoverFinderWorldSubsystem::AppendLargeObjectScanBounds(
	const FBox& ExpandedObjectBounds,
	TArray<FBox>& OutEnvironmentBounds) const
{
	for (const FBox& NavigationTileBounds : M_CachedNavigationTileBounds)
	{
		if (not NavigationTileBounds.IntersectXY(ExpandedObjectBounds))
		{
			continue;
		}
		// The tile keeps its own height: samples are projected onto the navmesh from the middle of the tile,
		// the same way the landscape scan does it, wherever the large object's own floor may be.
		FBox ClippedTileBounds = NavigationTileBounds;
		ClippedTileBounds.Min.X = FMath::Max(ClippedTileBounds.Min.X, ExpandedObjectBounds.Min.X);
		ClippedTileBounds.Min.Y = FMath::Max(ClippedTileBounds.Min.Y, ExpandedObjectBounds.Min.Y);
		ClippedTileBounds.Max.X = FMath::Min(ClippedTileBounds.Max.X, ExpandedObjectBounds.Max.X);
		ClippedTileBounds.Max.Y = FMath::Min(ClippedTileBounds.Max.Y, ExpandedObjectBounds.Max.Y);
		OutEnvironmentBounds.Add(ClippedTileBounds);
	}
}

void URTSCoverFinderWorldSubsystem::PlanThinObstacleProbing(
	const FOverlapResult& Overlap,
	const FBox& CollisionBounds)
{
	const bool bIsThinByCollision = FCoverFinderAlgorithms::GetIsThinObstacle(CollisionBounds, M_ActiveSettings);
	const FVector CollisionSize = CollisionBounds.GetSize();
	// Instances share one component, so there is no pivot per instance to measure a trunk around.
	const bool bMayHaveTrunk = Overlap.ItemIndex == INDEX_NONE &&
		CollisionSize.Z >= M_ActiveSettings.MinimumCrouchCoverHeight &&
		FMath::Max(CollisionSize.X, CollisionSize.Y) <=
		CoverFinderWorldSubsystemPrivate::MaximumObjectWidthForTrunkMeasurement;
	if (not bIsThinByCollision && not bMayHaveTrunk)
	{
		return;
	}
	const FCoverObstacleKey ObstacleKey{Overlap.GetComponent(), Overlap.ItemIndex};
	FCoverThinObstacleCache& ObstacleCache = FindOrAddThinObstacleCache(ObstacleKey, CollisionBounds);
	ObstacleCache.LastSeenScanIndex = M_EnvironmentScanIndex;
	if (not bIsThinByCollision && not ObstacleCache.bHasMeasuredTrunk)
	{
		// Measured inside the scan's frame budget; the ring follows in the same scan.
		M_PendingTrunkMeasurements.Add({ObstacleKey, CollisionBounds});
		return;
	}
	const FBox RingBounds = bIsThinByCollision ? CollisionBounds : ObstacleCache.TrunkBounds;
	const bool bHasRing = (bIsThinByCollision || ObstacleCache.bFoundTrunk) &&
		FCoverFinderAlgorithms::GetIsThinObstacle(RingBounds, M_ActiveSettings);
	if (not bHasRing)
	{
		ObstacleCache.CoverRadius = 0.0f;
		return;
	}
	if (GetIsRingProbeDue(ObstacleCache, RingBounds) &&
		M_PendingThinObstacleSamples.Num() < RTSCoverFinderConstants::MaxFocusedSamples)
	{
		ScheduleRingProbe(ObstacleCache, RingBounds, M_PendingThinObstacleSamples);
		return;
	}
	// The designer may have changed the width per soldier since the ring was probed.
	ObstacleCache.SoldierCapacity = FCoverFinderAlgorithms::GetThinObstacleSoldierCapacity(RingBounds, M_ActiveSettings);
	M_PendingReusedRingCandidates.Append(ObstacleCache.RingCandidates);
	++M_PendingReusedRingObstacleCount;
}

void URTSCoverFinderWorldSubsystem::TagThinObstacleCoverPoints()
{
	constexpr int32 MaximumCapacityOnPoint = 255;
	// Obstacles are looked up through a coarse grid so a forest does not compare every point with every tree.
	TMap<FIntPoint, TArray<const FCoverThinObstacleCache*>> ObstaclesPerCell;
	for (const TPair<FCoverObstacleKey, FCoverThinObstacleCache>& CacheEntry : M_ThinObstacleCaches)
	{
		if (CacheEntry.Value.CoverRadius > 0.0f)
		{
			ObstaclesPerCell.FindOrAdd(GetCoverSpatialCell(CacheEntry.Value.RingCenter)).Add(&CacheEntry.Value);
		}
	}
	if (ObstaclesPerCell.IsEmpty())
	{
		return;
	}
	for (FRTSCoverPoint& CoverPoint : M_CoverPoints)
	{
		// Authored points are placed by a designer and keep whatever capacity the designer intended: none.
		// A soldier lying beside a tree does not shelter behind its trunk, so he takes none of its room either.
		if (CoverPoint.ProviderRegistrationId != 0 || CoverPoint.CoverType == ERTSCoverType::Prone)
		{
			continue;
		}
		const FIntPoint PointCell = GetCoverSpatialCell(CoverPoint.Location);
		float NearestDistanceSquared = TNumericLimits<float>::Max();
		for (int32 CellOffsetX = -1; CellOffsetX <= 1; ++CellOffsetX)
		{
			for (int32 CellOffsetY = -1; CellOffsetY <= 1; ++CellOffsetY)
			{
				const TArray<const FCoverThinObstacleCache*>* CellObstacles =
					ObstaclesPerCell.Find(PointCell + FIntPoint(CellOffsetX, CellOffsetY));
				if (CellObstacles == nullptr)
				{
					continue;
				}
				for (const FCoverThinObstacleCache* Obstacle : *CellObstacles)
				{
					const float DistanceSquared = FVector::DistSquared2D(CoverPoint.Location, Obstacle->RingCenter);
					if (DistanceSquared > FMath::Square(Obstacle->CoverRadius) || DistanceSquared >= NearestDistanceSquared)
					{
						continue;
					}
					NearestDistanceSquared = DistanceSquared;
					CoverPoint.ThinObstacleId = Obstacle->CacheId;
					CoverPoint.ThinObstacleCapacity = static_cast<uint8>(
						FMath::Clamp(Obstacle->SoldierCapacity, 1, MaximumCapacityOnPoint));
				}
			}
		}
	}
}

int32 URTSCoverFinderWorldSubsystem::GetThinObstacleReservationCount(
	const uint32 ThinObstacleId,
	const ASquadUnit* IgnoredUnit,
	const TSet<const ASquadUnit*>* IgnoredUnits) const
{
	if (ThinObstacleId == 0)
	{
		return 0;
	}
	int32 ReservationCount = 0;
	for (const TPair<int64, TWeakObjectPtr<ASquadUnit>>& Reservation : M_CoverReservations)
	{
		const ASquadUnit* ReservingUnit = Reservation.Value.Get();
		const int32* CoverPointIndex = M_CoverPointIndices.Find(Reservation.Key);
		const bool bCounts = IsValid(ReservingUnit) && ReservingUnit != IgnoredUnit &&
			(IgnoredUnits == nullptr || not IgnoredUnits->Contains(ReservingUnit)) &&
			CoverPointIndex != nullptr && M_CoverPoints.IsValidIndex(*CoverPointIndex) &&
			M_CoverPoints[*CoverPointIndex].ThinObstacleId == ThinObstacleId;
		ReservationCount += bCounts ? 1 : 0;
	}
	return ReservationCount;
}

int32 URTSCoverFinderWorldSubsystem::GetOverCapacityThinObstacleCount() const
{
	TMap<uint32, int32> ReservationsPerObstacle;
	TMap<uint32, int32> CapacityPerObstacle;
	for (const TPair<int64, TWeakObjectPtr<ASquadUnit>>& Reservation : M_CoverReservations)
	{
		const int32* CoverPointIndex = M_CoverPointIndices.Find(Reservation.Key);
		if (not Reservation.Value.IsValid() || CoverPointIndex == nullptr || not M_CoverPoints.IsValidIndex(*CoverPointIndex))
		{
			continue;
		}
		const FRTSCoverPoint& CoverPoint = M_CoverPoints[*CoverPointIndex];
		if (CoverPoint.ThinObstacleId == 0)
		{
			continue;
		}
		++ReservationsPerObstacle.FindOrAdd(CoverPoint.ThinObstacleId);
		CapacityPerObstacle.Add(CoverPoint.ThinObstacleId, CoverPoint.ThinObstacleCapacity);
	}
	int32 OverCapacityCount = 0;
	for (const TPair<uint32, int32>& ObstacleReservations : ReservationsPerObstacle)
	{
		OverCapacityCount += ObstacleReservations.Value > CapacityPerObstacle.FindRef(ObstacleReservations.Key) ? 1 : 0;
	}
	return OverCapacityCount;
}

FCoverThinObstacleCache& URTSCoverFinderWorldSubsystem::FindOrAddThinObstacleCache(
	const FCoverObstacleKey& Key,
	const FBox& CollisionBounds)
{
	FCoverThinObstacleCache& ObstacleCache = M_ThinObstacleCaches.FindOrAdd(Key);
	if (ObstacleCache.CacheId == 0)
	{
		ObstacleCache.CacheId = M_NextObstacleCacheId++;
		ObstacleCache.BoundsCenter = CollisionBounds.GetCenter();
		M_ObstacleKeysByCacheId.Add(ObstacleCache.CacheId, Key);
		return ObstacleCache;
	}
	const bool bHasMoved = FVector::DistSquared(ObstacleCache.BoundsCenter, CollisionBounds.GetCenter()) >
		FMath::Square(CoverFinderWorldSubsystemPrivate::TrunkRemeasureDistance);
	if (bHasMoved)
	{
		ObstacleCache.BoundsCenter = CollisionBounds.GetCenter();
		ObstacleCache.RingCandidates.Reset();
		ObstacleCache.LastRingProbeScanIndex = INDEX_NONE;
		ObstacleCache.bHasMeasuredTrunk = false;
		ObstacleCache.bFoundTrunk = false;
	}
	return ObstacleCache;
}

void URTSCoverFinderWorldSubsystem::ScheduleRingProbe(
	FCoverThinObstacleCache& InOutCache,
	const FBox& RingBounds,
	TArray<FCoverFocusedSample>& OutSamples) const
{
	InOutCache.RingCandidates.Reset();
	InOutCache.LastRingProbeScanIndex = M_EnvironmentScanIndex;
	InOutCache.RingCenter = RingBounds.GetCenter();
	InOutCache.CoverRadius = FCoverFinderAlgorithms::GetThinObstacleCoverRadius(RingBounds, M_ActiveSettings);
	InOutCache.SoldierCapacity = FCoverFinderAlgorithms::GetThinObstacleSoldierCapacity(RingBounds, M_ActiveSettings);
	const int32 FirstRingSampleIndex = OutSamples.Num();
	FCoverFinderAlgorithms::AppendThinObstacleSamples(RingBounds, M_ActiveSettings, OutSamples);
	for (int32 SampleIndex = FirstRingSampleIndex; SampleIndex < OutSamples.Num(); ++SampleIndex)
	{
		OutSamples[SampleIndex].ObstacleCacheId = InOutCache.CacheId;
	}
}

void URTSCoverFinderWorldSubsystem::ProcessNextTrunkMeasurement(int32& InOutFrameWorldQueries)
{
	// One navmesh projection for the ground plus the rays.
	constexpr int32 QueriesPerMeasurement = CoverFinderWorldSubsystemPrivate::TrunkMeasurementRayCount + 1;
	const FCoverPendingTrunkMeasurement PendingMeasurement =
		M_SamplingState.PendingTrunkMeasurements.Pop(EAllowShrinking::No);
	FCoverThinObstacleCache* ObstacleCache = M_ThinObstacleCaches.Find(PendingMeasurement.Key);
	const UPrimitiveComponent* PrimitiveComponent = PendingMeasurement.Key.Component.Get();
	if (ObstacleCache == nullptr || not IsValid(PrimitiveComponent))
	{
		return;
	}
	InOutFrameWorldQueries += QueriesPerMeasurement;
	M_PerformanceAccumulator.WorldQueryCount += QueriesPerMeasurement;
	++M_SamplingState.MeasuredTrunkCount;
	ObstacleCache->bHasMeasuredTrunk = true;
	ObstacleCache->bFoundTrunk = TryMeasureTrunk(
		*PrimitiveComponent,
		PendingMeasurement.CollisionBounds,
		ObstacleCache->TrunkBounds);
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Verbose,
			TEXT("RTS_COVER_TRUNK_MEASURED actor=%s found=%d trunk_cm=(%.0f x %.0f) collision_cm=(%.0f x %.0f) at=%s"),
			*GetNameSafe(PrimitiveComponent->GetOwner()),
			ObstacleCache->bFoundTrunk ? 1 : 0,
			ObstacleCache->bFoundTrunk ? ObstacleCache->TrunkBounds.GetSize().X : 0.0f,
			ObstacleCache->bFoundTrunk ? ObstacleCache->TrunkBounds.GetSize().Y : 0.0f,
			PendingMeasurement.CollisionBounds.GetSize().X,
			PendingMeasurement.CollisionBounds.GetSize().Y,
			*PrimitiveComponent->GetComponentLocation().ToString());
	}
	const bool bMayProbeRing = ObstacleCache->bFoundTrunk &&
		FCoverFinderAlgorithms::GetIsThinObstacle(ObstacleCache->TrunkBounds, M_ActiveSettings) &&
		M_SamplingState.FocusedSamples.Num() < RTSCoverFinderConstants::MaxFocusedSamples;
	if (bMayProbeRing)
	{
		ScheduleRingProbe(*ObstacleCache, ObstacleCache->TrunkBounds, M_SamplingState.FocusedSamples);
	}
}

void URTSCoverFinderWorldSubsystem::StoreRingCandidates(const FCoverProbeObservation& Observation)
{
	const FCoverObstacleKey* ObstacleKey = M_ObstacleKeysByCacheId.Find(M_SamplingState.CurrentObstacleCacheId);
	FCoverThinObstacleCache* ObstacleCache = ObstacleKey != nullptr ? M_ThinObstacleCaches.Find(*ObstacleKey) : nullptr;
	if (ObstacleCache == nullptr)
	{
		return;
	}
	// Classified here as well as on the worker: the worker's result is merged into one published list, while
	// the cache needs to know which candidates belong to this obstacle.
	TArray<FCoverProbeObservation> SingleObservation;
	SingleObservation.Add(Observation);
	FCoverFinderAlgorithms::AppendClassifiedCandidates(
		SingleObservation,
		M_ActiveSettings,
		ObstacleCache->RingCandidates);
}

void URTSCoverFinderWorldSubsystem::RemoveUnseenThinObstacleCaches()
{
	for (auto CacheIterator = M_ThinObstacleCaches.CreateIterator(); CacheIterator; ++CacheIterator)
	{
		// Destroyed, or no longer overlapping the navigable world: its cover must not be reused.
		if (CacheIterator.Value().LastSeenScanIndex == M_EnvironmentScanIndex)
		{
			continue;
		}
		M_ObstacleKeysByCacheId.Remove(CacheIterator.Value().CacheId);
		CacheIterator.RemoveCurrent();
	}
}

bool URTSCoverFinderWorldSubsystem::TryMeasureTrunk(
	const UPrimitiveComponent& PrimitiveComponent,
	const FBox& CollisionBounds,
	FBox& OutTrunkBounds) const
{
	using namespace CoverFinderWorldSubsystemPrivate;
	const FVector Pivot = PrimitiveComponent.GetComponentLocation();
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* NavigationData = GetCharacterNavigationData();
	if (not IsValid(NavigationSystem) || not IsValid(NavigationData) || not CollisionBounds.IsInsideXY(Pivot))
	{
		return false;
	}
	// The trunk itself is not walkable; the navmesh next to it tells how high the ground is there.
	FNavLocation GroundNextToPivot;
	if (not NavigationSystem->ProjectPointToNavigation(
		Pivot,
		GroundNextToPivot,
		FVector(TrunkGroundSearchExtent, TrunkGroundSearchExtent, CollisionBounds.GetSize().Z + M_ActiveSettings.AgentHeight),
		NavigationData))
	{
		return false;
	}
	const float ProbeHeight = GroundNextToPivot.Location.Z + M_ActiveSettings.MinimumCrouchCoverHeight;
	const FVector RayEnd(Pivot.X, Pivot.Y, ProbeHeight);
	// Longer than the object is wide, so every ray starts outside it wherever the pivot sits.
	const float RayLength = FVector2D(CollisionBounds.GetSize().X, CollisionBounds.GetSize().Y).Size();
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTSCoverTrunk), true);
	FBox TrunkSlice(ForceInit);
	int32 HitCount = 0;
	for (int32 RayIndex = 0; RayIndex < TrunkMeasurementRayCount; ++RayIndex)
	{
		const float AngleRadians = FMath::DegreesToRadians(
			FullCircleDegrees * static_cast<float>(RayIndex) / static_cast<float>(TrunkMeasurementRayCount));
		const FVector RayStart = RayEnd + FVector(FMath::Cos(AngleRadians), FMath::Sin(AngleRadians), 0.0f) * RayLength;
		FHitResult TrunkHit;
		// Non-const in the engine although a trace changes nothing about the component.
		if (const_cast<UPrimitiveComponent&>(PrimitiveComponent).LineTraceComponent(TrunkHit, RayStart, RayEnd, QueryParams))
		{
			TrunkSlice += TrunkHit.ImpactPoint;
			++HitCount;
		}
	}
	if (HitCount < MinimumTrunkMeasurementHits)
	{
		return false;
	}
	OutTrunkBounds = FBox(
		FVector(TrunkSlice.Min.X, TrunkSlice.Min.Y, GroundNextToPivot.Location.Z),
		FVector(TrunkSlice.Max.X, TrunkSlice.Max.Y, CollisionBounds.Max.Z));
	return true;
}

bool URTSCoverFinderWorldSubsystem::GetIsScannableEnvironmentComponent(const UPrimitiveComponent* PrimitiveComponent)
{
	if (not IsValid(PrimitiveComponent) ||
		CoverFinderWorldSubsystemPrivate::GetIsLandscapeComponent(PrimitiveComponent))
	{
		return false;
	}
	return not CoverFinderWorldSubsystemPrivate::GetIsInfantryActor(PrimitiveComponent->GetOwner());
}

FBox URTSCoverFinderWorldSubsystem::GetOverlapCollisionBounds(const FOverlapResult& Overlap)
{
	const UPrimitiveComponent* PrimitiveComponent = Overlap.GetComponent();
	if (not IsValid(PrimitiveComponent))
	{
		return FBox(ForceInit);
	}
	// Foliage and other instanced meshes are one component; each instance has a body of its own.
	const UInstancedStaticMeshComponent* InstancedComponent = Cast<UInstancedStaticMeshComponent>(PrimitiveComponent);
	const bool bHasInstanceBody = IsValid(InstancedComponent) &&
		InstancedComponent->InstanceBodies.IsValidIndex(Overlap.ItemIndex) &&
		InstancedComponent->InstanceBodies[Overlap.ItemIndex] != nullptr;
	const FBodyInstance* CollisionBody = bHasInstanceBody
		? InstancedComponent->InstanceBodies[Overlap.ItemIndex]
		: PrimitiveComponent->GetBodyInstance();
	if (CollisionBody != nullptr && CollisionBody->IsValidBodyInstance())
	{
		const FBox BodyBounds = CollisionBody->GetBodyBounds();
		if (BodyBounds.IsValid != 0)
		{
			return BodyBounds;
		}
	}
	return PrimitiveComponent->Bounds.GetBox();
}

FCoverFinderSettingsSnapshot URTSCoverFinderWorldSubsystem::BuildSettingsSnapshot(
	const float AgentRadius,
	const float AgentHeight) const
{
	FCoverFinderSettingsSnapshot Snapshot;
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(CoverSettings))
	{
		return Snapshot;
	}

	Snapshot.SearchGridSpacing = FMath::Clamp(CoverSettings->M_SearchGridSpacing, 60.0f, 300.0f);
	Snapshot.MinimumCrouchCoverHeight = FMath::Clamp(
		CoverSettings->M_MinimumCrouchCoverHeight,
		RTSCoverFinderConstants::LowerSupportProbeHeight + 1.0f,
		RTSCoverFinderConstants::StandingCoverHeight - 1.0f);
	Snapshot.MaximumCoverSearchDistance = FMath::Clamp(
		CoverSettings->M_MaximumCoverSearchDistance,
		60.0f,
		300.0f);
	Snapshot.StandingPeekGapWidth = FMath::Clamp(CoverSettings->M_StandingPeekGapWidth, 80.0f, 250.0f);
	Snapshot.StandingPeekEdgeInset = FMath::Clamp(CoverSettings->M_StandingPeekEdgeInset, 0.0f, 80.0f);
	Snapshot.CoverPointSpacing = FMath::Clamp(CoverSettings->M_CoverPointSpacing, 50.0f, 250.0f);
	Snapshot.GameThreadBudgetMilliseconds = FMath::Max(
		0.05f,
		bM_EnvironmentScanComplete
			? CoverSettings->M_GameThreadBudgetMilliseconds
			: CoverSettings->M_FirstScanGameThreadBudgetMilliseconds);
	Snapshot.StandingSpaceRadius = FMath::Clamp(CoverSettings->M_StandingSpaceRadius, 10.0f, 60.0f);
	Snapshot.StandingSpaceHeight = FMath::Clamp(CoverSettings->M_StandingSpaceHeight, 60.0f, 200.0f);
	Snapshot.StandingSpaceFloorClearance = FMath::Clamp(CoverSettings->M_StandingSpaceFloorClearance, 0.0f, 90.0f);
	Snapshot.ThinObstacleMaximumWidth = FMath::Clamp(CoverSettings->M_ThinObstacleMaximumWidth, 20.0f, 400.0f);
	Snapshot.ThinObstacleRingSampleCount = FMath::Clamp(CoverSettings->M_ThinObstacleRingSamples, 4, 16);
	Snapshot.ThinObstacleRefreshScanCount = FMath::Clamp(CoverSettings->M_ThinObstacleRefreshScans, 1, 60);
	Snapshot.ThinObstacleWidthPerSoldier = FMath::Clamp(CoverSettings->M_ThinObstacleWidthPerSoldier, 20.0f, 400.0f);
	Snapshot.OpenFrameCoverStandOff = FMath::Clamp(CoverSettings->M_OpenFrameCoverStandOff, 30.0f, 250.0f);
	Snapshot.OpenFramePointsPerObstacle = FMath::Clamp(CoverSettings->M_OpenFramePointsPerObstacle, 1, 16);
	Snapshot.bFindOpenFrameCover = CoverSettings->bM_FindOpenFrameCover;
	Snapshot.bProbeThinObstacles = CoverSettings->bM_ProbeThinObstacles;
	Snapshot.bReaimSlantedHits = CoverSettings->bM_ReaimSlantedHits;
	Snapshot.bFindProneCover = CoverSettings->bM_FindProneCover;
	Snapshot.ProneCoverMaximumHeight = FMath::Clamp(
		CoverSettings->M_ProneCoverMaximumHeight,
		RTSCoverFinderConstants::LowerSupportProbeHeight + 1.0f,
		Snapshot.MinimumCrouchCoverHeight - 1.0f);
	Snapshot.ProneCoverMaximumFaceNormalZ = FMath::Cos(FMath::DegreesToRadians(
		FMath::Clamp(CoverSettings->M_ProneCoverMinimumSlopeDegrees, 10.0f, 80.0f)));
	Snapshot.ProneCoverStandOff = FMath::Clamp(CoverSettings->M_ProneCoverStandOff, 40.0f, 160.0f);
	// A scan keeps every prone point it finds; they are thinned out at publication, where the points that
	// were published before can be kept. Thinning each scan by itself would pick different ones every time.
	Snapshot.ProneCoverPointSpacing = Snapshot.CoverPointSpacing;
	Snapshot.ProneCompanionChancePercent = FMath::Clamp(CoverSettings->M_ProneCompanionChancePercent, 0, 100);
	Snapshot.ProneCompanionOffset = FMath::Clamp(CoverSettings->M_ProneCompanionOffset, 80.0f, 400.0f);
	Snapshot.AgentRadius = FMath::Max(1.0f, AgentRadius);
	Snapshot.AgentHeight = FMath::Max(RTSCoverFinderConstants::InfantryHeight, AgentHeight);
	// A grid position closer to a surface than a soldier's radius cannot be stood on, so the nearest row that
	// can see that surface may be a whole grid step further away.
	Snapshot.GridAxisLookDistance = CoverSettings->bM_LookFurtherAlongGridAxes
		? FMath::Max(Snapshot.MaximumCoverSearchDistance, Snapshot.SearchGridSpacing + Snapshot.AgentRadius)
		: Snapshot.MaximumCoverSearchDistance;
	Snapshot.SurfaceDistanceTolerance = FMath::Max(
		CoverFinderWorldSubsystemPrivate::MinimumSurfaceDistanceTolerance,
		Snapshot.MaximumCoverSearchDistance * CoverFinderWorldSubsystemPrivate::SurfaceDistanceToleranceRatio);
	return Snapshot;
}

FCoverFinderSettingsSnapshot URTSCoverFinderWorldSubsystem::BuildPublicationSettings() const
{
	FCoverFinderSettingsSnapshot PublicationSettings = M_ActiveSettings;
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	if (not IsValid(CoverSettings))
	{
		return PublicationSettings;
	}
	PublicationSettings.CoverPointSpacing = FMath::Clamp(
		CoverSettings->M_CoverPointSpacing,
		50.0f,
		250.0f);
	PublicationSettings.bFindProneCover = CoverSettings->bM_FindProneCover;
	PublicationSettings.ProneCoverPointSpacing = FMath::Clamp(CoverSettings->M_ProneCoverPointSpacing, 90.0f, 3000.0f);
	PublicationSettings.ProneCompanionChancePercent = FMath::Clamp(CoverSettings->M_ProneCompanionChancePercent, 0, 100);
	PublicationSettings.ProneCompanionOffset = FMath::Clamp(CoverSettings->M_ProneCompanionOffset, 80.0f, 400.0f);
	return PublicationSettings;
}

void URTSCoverFinderWorldSubsystem::PostponeScanWithBackoff()
{
	using namespace CoverFinderWorldSubsystemPrivate;
	const bool bIsFirstPostponement = M_PostponedScanRetrySeconds <= 0.0f;
	M_PostponedScanRetrySeconds = bIsFirstPostponement
		                              ? FirstPostponedScanRetrySeconds
		                              : FMath::Min(M_PostponedScanRetrySeconds * 2.0f, MaxPostponedScanRetrySeconds);
	M_TimeUntilNextScan = M_PostponedScanRetrySeconds;
	if (bIsFirstPostponement)
	{
		UE_LOG(LogRTSCoverFinder, Warning,
		       TEXT("Cover scan postponed: Character Recast navigation has no populated tiles; retrying."));
	}
}

void URTSCoverFinderWorldSubsystem::BeginScan()
{
	const double ScanStartSeconds = FPlatformTime::Seconds();
	TArray<FBox> ScanBounds;
	if (not PrepareScanInputs(ScanBounds))
	{
		PostponeScanWithBackoff();
		return;
	}
	M_PostponedScanRetrySeconds = 0.0f;

	++M_ActiveGeneration;
	if (M_ActiveGeneration == 0)
	{
		++M_ActiveGeneration;
	}
	M_SamplingState.Reset();
	M_SamplingState.FocusedSamples = MoveTemp(M_PendingThinObstacleSamples);
	M_SamplingState.PendingTrunkMeasurements = MoveTemp(M_PendingTrunkMeasurements);
	M_SamplingState.ReusedRingObstacleCount = M_PendingReusedRingObstacleCount;
	M_PendingThinObstacleSamples.Reset();
	M_PendingTrunkMeasurements.Reset();
	M_PerformanceAccumulator.Reset(ScanStartSeconds);
	M_PerformanceAccumulator.TotalGameThreadSeconds = FPlatformTime::Seconds() - ScanStartSeconds;
	M_LastPerformanceSnapshot = FRTSCoverFinderPerformance();
	M_ScanState = ECoverFinderScanState::WaitingForPlan;
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Display,
			TEXT("RTS_COVER_SCAN_STARTED generation=%llu domain=%s bounds=%d grid_cm=%.1f budget_ms=%.3f"),
			M_ActiveGeneration,
			M_ActiveScanDomain == ECoverFinderScanDomain::Landscape ? TEXT("landscape") : TEXT("environment"),
			ScanBounds.Num(),
			M_ActiveSettings.SearchGridSpacing,
			M_ActiveSettings.GameThreadBudgetMilliseconds);
	}
	const bool bIsEnvironmentScan = M_ActiveScanDomain == ECoverFinderScanDomain::Environment;
	M_Worker->EnqueuePlanRequest(
		M_ActiveGeneration,
		MoveTemp(ScanBounds),
		M_ActiveSettings,
		bIsEnvironmentScan,
		bIsEnvironmentScan ? M_ChangedArea.ActiveScan : FCoverChangedAreaScan());
	// After the plan request, which starts the worker's generation: cover of rings that are not probed this scan.
	if (not M_PendingReusedRingCandidates.IsEmpty())
	{
		M_Worker->EnqueueCandidateChunk(M_ActiveGeneration, MoveTemp(M_PendingReusedRingCandidates));
	}
	M_PendingReusedRingCandidates.Reset();
}

bool URTSCoverFinderWorldSubsystem::PrepareScanInputs(TArray<FBox>& OutScanBounds)
{
	if (M_CachedNavigationTileBounds.IsEmpty())
	{
		if (not GatherNavigationScanInputs(
			M_CachedNavigationTileBounds,
			M_CachedAgentRadius,
			M_CachedAgentHeight))
		{
			return false;
		}
	}

	M_ActiveSettings = BuildSettingsSnapshot(M_CachedAgentRadius, M_CachedAgentHeight);
	M_PendingThinObstacleSamples.Reset();
	M_PendingReusedRingCandidates.Reset();
	M_PendingTrunkMeasurements.Reset();
	M_PendingReusedRingObstacleCount = 0;
	if (not bM_LandscapeScanComplete)
	{
		M_ActiveScanDomain = ECoverFinderScanDomain::Landscape;
		OutScanBounds = M_CachedNavigationTileBounds;
		return true;
	}

	M_ActiveScanDomain = ECoverFinderScanDomain::Environment;
	const double GatherStartSeconds = FPlatformTime::Seconds();
	GatherEnvironmentScanBounds(OutScanBounds);
	M_ChangedArea.LastGatherMilliseconds = (FPlatformTime::Seconds() - GatherStartSeconds) * 1000.0;
	return true;
}

void URTSCoverFinderWorldSubsystem::PollWorkerResults()
{
	FCoverSamplePlanResult PlanResult;
	while (M_Worker->DequeueSamplePlan(PlanResult))
	{
		AcceptSamplePlan(MoveTemp(PlanResult));
	}

	FCoverGenerationResult GenerationResult;
	while (M_Worker->DequeueGenerationResult(GenerationResult))
	{
		AcceptGenerationResult(MoveTemp(GenerationResult));
	}
}

void URTSCoverFinderWorldSubsystem::AcceptSamplePlan(FCoverSamplePlanResult&& PlanResult)
{
	if (PlanResult.Generation != M_ActiveGeneration || M_ScanState != ECoverFinderScanState::WaitingForPlan)
	{
		return;
	}

	M_SamplingState.SampleLocations = MoveTemp(PlanResult.SampleLocations);
	M_LastPerformanceSnapshot.PlannedSampleCount = M_SamplingState.SampleLocations.Num();
	M_ScanState = ECoverFinderScanState::SamplingWorld;
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Display,
			TEXT("RTS_COVER_PLAN_READY generation=%llu samples=%d worker_ms=%.3f"),
			PlanResult.Generation,
			M_SamplingState.SampleLocations.Num(),
			PlanResult.WorkerMilliseconds);
		LogChangedAreaPlan(PlanResult);
	}
	if (PlanResult.bWasTruncated)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Warning,
			TEXT("Cover sample plan reached its %d-location safety limit."),
			RTSCoverFinderConstants::MaxSampleLocations);
	}
}

void URTSCoverFinderWorldSubsystem::AcceptGenerationResult(FCoverGenerationResult&& GenerationResult)
{
	if (GenerationResult.Generation != M_ActiveGeneration
		|| M_ScanState != ECoverFinderScanState::WaitingForWorker)
	{
		return;
	}

	PublishPerformanceSnapshot(GenerationResult);
	M_ScanState = ECoverFinderScanState::Idle;
	if (M_ActiveScanDomain == ECoverFinderScanDomain::Landscape)
	{
		M_LandscapeCoverPoints = MoveTemp(GenerationResult.CoverPoints);
		bM_LandscapeScanComplete = true;
		RebuildPublishedCoverPoints();
		M_LastPerformanceSnapshot.CoverPointCount = M_CoverPoints.Num();
		M_TimeUntilNextScan = 0.0f;
		DrawPublishedCover();
		LogPerformanceReport();
		return;
	}

	// A quiet partial scan finds what is published already; publishing it again would cost the merge for nothing.
	const double PublishStartSeconds = FPlatformTime::Seconds();
	if (not bM_EnvironmentScanComplete || not GetAreEnvironmentPointsUnchanged(GenerationResult.CoverPoints))
	{
		M_EnvironmentCoverPoints = MoveTemp(GenerationResult.CoverPoints);
		RebuildPublishedCoverPoints();
		M_ChangedArea.bLastScanRepublished = true;
	}
	else
	{
		M_ChangedArea.bLastScanRepublished = false;
	}
	M_ChangedArea.LastPublishMilliseconds = (FPlatformTime::Seconds() - PublishStartSeconds) * 1000.0;
	bM_EnvironmentScanComplete = true;
	AcceptChangedAreaScan(GenerationResult);
	M_LastPerformanceSnapshot.CoverPointCount = M_CoverPoints.Num();
	const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
	M_TimeUntilNextScan = bM_ForceRescanAfterCurrent || not IsValid(CoverSettings)
		? 0.0f
		: FMath::Max(1.0f, CoverSettings->M_RescanIntervalSeconds);
	bM_ForceRescanAfterCurrent = false;
	DrawPublishedCover();
	LogPerformanceReport();
	if (bM_CaptureAfterScan)
	{
		PrepareDebugCapture();
	}
}

void URTSCoverFinderWorldSubsystem::ProcessWorldSampling()
{
	SCOPE_CYCLE_COUNTER(STAT_RTSCoverFinder_GameThreadSampling);
	const double FrameStartSeconds = FPlatformTime::Seconds();
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* NavigationData = GetCharacterNavigationData();
	if (not IsValid(NavigationSystem) || not IsValid(NavigationData))
	{
		M_ScanState = ECoverFinderScanState::Idle;
		M_TimeUntilNextScan = 1.0f;
		return;
	}

	int32 FrameWorldQueries = 0;
	bool bPerformedQuery = false;
	while (M_SamplingState.GetHasWorkLeft())
	{
		if (FrameWorldQueries >= RTSCoverFinderConstants::MaxWorldQueriesPerFrame)
		{
			break;
		}

		const double ElapsedMilliseconds = (FPlatformTime::Seconds() - FrameStartSeconds) * 1000.0;
		if (bPerformedQuery && ElapsedMilliseconds >= M_ActiveSettings.GameThreadBudgetMilliseconds)
		{
			break;
		}

		const bool bMayMeasureTrunk = not M_SamplingState.bHasCurrentObservation &&
			not M_SamplingState.PendingTrunkMeasurements.IsEmpty();
		if (bMayMeasureTrunk)
		{
			ProcessNextTrunkMeasurement(FrameWorldQueries);
			bPerformedQuery = true;
			continue;
		}

		if (not M_SamplingState.bHasCurrentObservation)
		{
			++FrameWorldQueries;
			++M_PerformanceAccumulator.WorldQueryCount;
			bPerformedQuery = true;
			StartNextObservation(*NavigationSystem, *NavigationData, FrameWorldQueries);
			continue;
		}

		if (M_SamplingState.CurrentDirectionIndex >= GetCurrentSampleDirectionCount())
		{
			CompleteCurrentObservation();
			continue;
		}

		if (FrameWorldQueries + CoverFinderWorldSubsystemPrivate::MaximumQueriesForOneDirection
			> RTSCoverFinderConstants::MaxWorldQueriesPerFrame)
		{
			break;
		}
		SampleCurrentDirection(*NavigationSystem, *NavigationData, FrameWorldQueries);
		bPerformedQuery = true;
	}

	RecordSamplingFrame(FrameStartSeconds);
	if (not M_SamplingState.GetHasWorkLeft())
	{
		FinishWorldSampling();
	}
}

bool URTSCoverFinderWorldSubsystem::GetNextPlannedSample(FCoverFocusedSample& OutSample) const
{
	const int32 GridSampleCount = M_SamplingState.SampleLocations.Num();
	if (M_SamplingState.NextSampleIndex < GridSampleCount)
	{
		OutSample = FCoverFocusedSample();
		OutSample.Location = M_SamplingState.SampleLocations[M_SamplingState.NextSampleIndex];
		return false;
	}
	OutSample = M_SamplingState.FocusedSamples[M_SamplingState.NextSampleIndex - GridSampleCount];
	return true;
}

int32 URTSCoverFinderWorldSubsystem::GetCurrentSampleDirectionCount() const
{
	return M_SamplingState.GetIsSamplingFocusedSample() ? 1 : RTSCoverFinderConstants::SearchDirectionCount;
}

FVector URTSCoverFinderWorldSubsystem::GetCurrentSampleDirection() const
{
	return M_SamplingState.GetIsSamplingFocusedSample()
		? M_SamplingState.CurrentFocusDirection
		: CoverFinderWorldSubsystemPrivate::GetSearchDirection(M_SamplingState.CurrentDirectionIndex);
}

float URTSCoverFinderWorldSubsystem::GetCurrentKneeProbeReach() const
{
	// Rows of grid positions lie a full grid step apart only along the two grid axes; seen along a diagonal
	// they lie closer together than the search distance reaches.
	constexpr int32 GridAxisDirectionCount = 4;
	constexpr int32 GridAxisDirectionStep = RTSCoverFinderConstants::SearchDirectionCount / GridAxisDirectionCount;
	const bool bLooksAlongGridAxis = M_ActiveScanDomain == ECoverFinderScanDomain::Environment &&
		not M_SamplingState.GetIsSamplingFocusedSample() &&
		M_SamplingState.CurrentDirectionIndex % GridAxisDirectionStep == 0;
	return bLooksAlongGridAxis
		? M_ActiveSettings.GridAxisLookDistance
		: M_ActiveSettings.MaximumCoverSearchDistance;
}

bool URTSCoverFinderWorldSubsystem::StartNextObservation(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	int32& InOutFrameWorldQueries)
{
	if (M_SamplingState.NextSampleIndex < 0 || M_SamplingState.NextSampleIndex >= M_SamplingState.GetSampleCount())
	{
		return false;
	}

	FCoverFocusedSample PlannedSample;
	const bool bIsFocusedSample = GetNextPlannedSample(PlannedSample);
	// A grid position may slide to the nearest navmesh; an aimed probe must stay where it was aimed from.
	const float HorizontalProjectionExtent = bIsFocusedSample
		? M_ActiveSettings.AgentRadius
		: M_ActiveSettings.SearchGridSpacing * 0.45f;
	const FVector ProjectionExtent(
		HorizontalProjectionExtent,
		HorizontalProjectionExtent,
		M_ActiveSettings.AgentHeight);
	FNavLocation ProjectedLocation;
	if (not NavigationSystem.ProjectPointToNavigation(
		PlannedSample.Location,
		ProjectedLocation,
		ProjectionExtent,
		&NavigationData))
	{
		++M_SamplingState.NextSampleIndex;
		return false;
	}
	const FVector FocusDirection = bIsFocusedSample
		? (PlannedSample.AimLocation - ProjectedLocation.Location).GetSafeNormal2D()
		: FVector::ZeroVector;
	const bool bHasNothingToAimAt = bIsFocusedSample && FocusDirection.IsNearlyZero();
	if (bHasNothingToAimAt || not GetCanInfantryOccupyLocation(ProjectedLocation.Location, InOutFrameWorldQueries))
	{
		++M_SamplingState.NextSampleIndex;
		return false;
	}

	M_SamplingState.CurrentObservation = FCoverProbeObservation();
	M_SamplingState.CurrentObservation.ProjectedLocation = ProjectedLocation.Location;
	// A grid position is its own origin; an aimed probe belongs to the grid position or ring that asked for it.
	M_SamplingState.CurrentOriginLocation = bIsFocusedSample ? PlannedSample.OriginLocation : PlannedSample.Location;
	M_SamplingState.bCurrentFromThinObstacleRing = bIsFocusedSample &&
		(PlannedSample.ObstacleCacheId != 0 || PlannedSample.bFromThinObstacleRing);
	M_SamplingState.CurrentObservation.OriginLocation = M_SamplingState.CurrentOriginLocation;
	M_SamplingState.CurrentObservation.bFromThinObstacleRing = M_SamplingState.bCurrentFromThinObstacleRing;
	M_SamplingState.CurrentObservation.DirectionalObservations.Reserve(
		bIsFocusedSample ? 1 : RTSCoverFinderConstants::SearchDirectionCount);
	M_SamplingState.CurrentFocusDirection = FocusDirection;
	M_SamplingState.CurrentFocusDistance = bIsFocusedSample
		? FVector::Dist2D(PlannedSample.AimLocation, ProjectedLocation.Location)
		: 0.0f;
	M_SamplingState.CurrentObstacleCacheId = PlannedSample.ObstacleCacheId;
	M_SamplingState.bCurrentSampleMayFindOpenFrameCover = PlannedSample.bMayFindOpenFrameCover;
	M_SamplingState.CurrentDirectionIndex = 0;
	M_SamplingState.bHasCurrentObservation = true;
	++M_PerformanceAccumulator.ProjectedSampleCount;
	return true;
}

void URTSCoverFinderWorldSubsystem::QueueReaimedSample(
	const FVector& SampleLocation,
	const FCoverDirectionalObservation& DirectionObservation)
{
	FCoverFocusedSample ReaimedSample;
	if (not FCoverFinderAlgorithms::TryBuildReaimedSample(
		SampleLocation,
		DirectionObservation.SearchDirection,
		DirectionObservation.CrouchTrace,
		M_ActiveSettings,
		ReaimedSample))
	{
		return;
	}
	QueueAimedSampleOnce(ReaimedSample);
}

void URTSCoverFinderWorldSubsystem::QueueFarSurfaceSample(
	const FVector& SampleLocation,
	const FCoverDirectionalObservation& DirectionObservation)
{
	FCoverFocusedSample FacingSample;
	if (not FCoverFinderAlgorithms::TryBuildFacingSample(
		SampleLocation,
		DirectionObservation.SearchDirection,
		DirectionObservation.LowerTrace,
		M_ActiveSettings,
		FacingSample))
	{
		return;
	}
	M_SamplingState.FarSurfaceSampleCount += QueueAimedSampleOnce(FacingSample) ? 1 : 0;
}

bool URTSCoverFinderWorldSubsystem::QueueAimedSampleOnce(const FCoverFocusedSample& ReaimedSample)
{
	if (M_SamplingState.FocusedSamples.Num() >= RTSCoverFinderConstants::MaxFocusedSamples)
	{
		return false;
	}
	const FVector ReaimDirection = (ReaimedSample.AimLocation - ReaimedSample.Location).GetSafeNormal2D();
	const FIntVector ReaimKey(
		FMath::RoundToInt32(ReaimedSample.Location.X / CoverFinderWorldSubsystemPrivate::ReaimDeduplicationCellSize),
		FMath::RoundToInt32(ReaimedSample.Location.Y / CoverFinderWorldSubsystemPrivate::ReaimDeduplicationCellSize),
		FMath::RoundToInt32(ReaimDirection.Rotation().Yaw /
			CoverFinderWorldSubsystemPrivate::ReaimDeduplicationYawStepDegrees));
	bool bAlreadyQueued = false;
	M_SamplingState.QueuedReaimKeys.Add(ReaimKey, &bAlreadyQueued);
	if (bAlreadyQueued)
	{
		return false;
	}
	const int32 QueuedIndex = M_SamplingState.FocusedSamples.Add(ReaimedSample);
	M_SamplingState.FocusedSamples[QueuedIndex].OriginLocation = M_SamplingState.CurrentOriginLocation;
	M_SamplingState.FocusedSamples[QueuedIndex].bFromThinObstacleRing = M_SamplingState.bCurrentFromThinObstacleRing;
	++M_SamplingState.ReaimedSampleCount;
	return true;
}

void URTSCoverFinderWorldSubsystem::SampleCurrentDirection(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	int32& InOutFrameWorldQueries)
{
	FCoverDirectionalObservation DirectionObservation;
	DirectionObservation.SearchDirection = GetCurrentSampleDirection();
	const FVector& ProtectedLocation = M_SamplingState.CurrentObservation.ProjectedLocation;
	// Knee height first: every kind of cover needs something there, so open ground costs this one probe.
	DirectionObservation.LowerTrace = TraceCoverReach(
		ProtectedLocation,
		DirectionObservation.SearchDirection,
		RTSCoverFinderConstants::LowerSupportProbeHeight,
		GetCurrentKneeProbeReach(),
		InOutFrameWorldQueries,
		ECoverFinderTraceDomain::ActiveScan);
	const bool bOnlySeenFromAfar = DirectionObservation.LowerTrace.bBlockingHit &&
		DirectionObservation.LowerTrace.Distance > M_ActiveSettings.MaximumCoverSearchDistance;
	if (bOnlySeenFromAfar)
	{
		// Out of reach for this position, as it always was; a probe right in front of the surface judges it.
		QueueFarSurfaceSample(ProtectedLocation, DirectionObservation);
		DirectionObservation.LowerTrace = FCoverTraceObservation();
	}
	const bool bCrouchSurface = DirectionObservation.LowerTrace.bBlockingHit && SampleRegularCoverHeights(
		NavigationSystem,
		NavigationData,
		ProtectedLocation,
		DirectionObservation,
		InOutFrameWorldQueries);
	// Only the ring probes of a thin obstacle look for an open frame; grid probes keep the regular rule alone.
	const bool bMayFindOpenFrame = M_ActiveSettings.bFindOpenFrameCover &&
		M_SamplingState.CurrentObstacleCacheId != 0 &&
		M_SamplingState.bCurrentSampleMayFindOpenFrameCover;
	if (bMayFindOpenFrame && not bCrouchSurface)
	{
		SampleOpenFrameCover(
			NavigationSystem,
			NavigationData,
			ProtectedLocation,
			M_SamplingState.CurrentFocusDistance,
			DirectionObservation,
			InOutFrameWorldQueries);
	}
	const bool bMayBeProneCover = M_ActiveSettings.bFindProneCover && DirectionObservation.LowerTrace.bBlockingHit &&
		not bCrouchSurface && not DirectionObservation.bOpenFrameCover;
	if (bMayBeProneCover)
	{
		SampleProneCover(NavigationSystem, NavigationData, ProtectedLocation, DirectionObservation, InOutFrameWorldQueries);
	}

	M_SamplingState.CurrentObservation.DirectionalObservations.Add(MoveTemp(DirectionObservation));
	++M_SamplingState.CurrentDirectionIndex;
}

bool URTSCoverFinderWorldSubsystem::SampleRegularCoverHeights(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	const FVector& ProtectedLocation,
	FCoverDirectionalObservation& InOutDirectionObservation,
	int32& InOutFrameWorldQueries)
{
	InOutDirectionObservation.CrouchTrace = TraceCoverHeight(
		ProtectedLocation,
		InOutDirectionObservation.SearchDirection,
		M_ActiveSettings.MinimumCrouchCoverHeight,
		InOutFrameWorldQueries);
	if (not InOutDirectionObservation.CrouchTrace.bBlockingHit)
	{
		return false;
	}
	// Only grid probes ask for a second look, and only at objects: the result of that look is final.
	const bool bMayReaim = M_ActiveSettings.bReaimSlantedHits &&
		M_ActiveScanDomain == ECoverFinderScanDomain::Environment &&
		not M_SamplingState.GetIsSamplingFocusedSample();
	if (bMayReaim)
	{
		QueueReaimedSample(ProtectedLocation, InOutDirectionObservation);
	}
	if (not FCoverFinderAlgorithms::GetIsSameSurface(
		InOutDirectionObservation.LowerTrace,
		InOutDirectionObservation.CrouchTrace,
		M_ActiveSettings))
	{
		return false;
	}
	InOutDirectionObservation.StandingTrace = TraceCoverHeight(
		ProtectedLocation,
		InOutDirectionObservation.SearchDirection,
		RTSCoverFinderConstants::StandingCoverHeight,
		InOutFrameWorldQueries);
	if (FCoverFinderAlgorithms::GetIsSameSurface(
		InOutDirectionObservation.CrouchTrace,
		InOutDirectionObservation.StandingTrace,
		M_ActiveSettings))
	{
		SampleStandingSides(
			NavigationSystem,
			NavigationData,
			ProtectedLocation,
			InOutDirectionObservation,
			InOutFrameWorldQueries);
	}
	return true;
}

void URTSCoverFinderWorldSubsystem::SampleProneCover(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	const FVector& ProbeLocation,
	FCoverDirectionalObservation& InOutDirectionObservation,
	int32& InOutFrameWorldQueries)
{
	const FVector ProbeDirection = InOutDirectionObservation.SearchDirection.GetSafeNormal2D();
	InOutDirectionObservation.ProneFireOverTrace = TraceCoverHeight(
		ProbeLocation,
		ProbeDirection,
		M_ActiveSettings.ProneCoverMaximumHeight,
		InOutFrameWorldQueries);
	if (not FCoverFinderAlgorithms::GetIsProneCoverEvidence(InOutDirectionObservation, M_ActiveSettings))
	{
		return;
	}
	// The soldier lies at the stand-off from the face, wherever along the probe that face was found.
	const float DistanceToLyingPosition = InOutDirectionObservation.LowerTrace.Distance -
		M_ActiveSettings.ProneCoverStandOff;
	FVector LyingLocation = ProbeLocation;
	if (FMath::Abs(DistanceToLyingPosition) > CoverFinderWorldSubsystemPrivate::ProneStandOffTolerance)
	{
		FNavLocation ProjectedLyingLocation;
		++InOutFrameWorldQueries;
		++M_PerformanceAccumulator.WorldQueryCount;
		if (not NavigationSystem.ProjectPointToNavigation(
			ProbeLocation + ProbeDirection * DistanceToLyingPosition,
			ProjectedLyingLocation,
			FVector(M_ActiveSettings.AgentRadius, M_ActiveSettings.AgentRadius, M_ActiveSettings.AgentHeight),
			&NavigationData))
		{
			return;
		}
		LyingLocation = ProjectedLyingLocation.Location;
	}
	++InOutFrameWorldQueries;
	++M_PerformanceAccumulator.WorldQueryCount;
	if (not GetCanInfantryLieAt(LyingLocation, ProbeDirection))
	{
		return;
	}
	InOutDirectionObservation.ProneCoverLocation = LyingLocation;
	InOutDirectionObservation.bHasProneLyingSpace = true;
}

bool URTSCoverFinderWorldSubsystem::GetCanInfantryLieAt(
	const FVector& GroundLocation,
	const FVector& FacingDirection) const
{
	using namespace CoverFinderWorldSubsystemPrivate;
	const UWorld* World = GetWorld();
	const FVector BodyDirection = FacingDirection.GetSafeNormal2D();
	if (not IsValid(World) || BodyDirection.IsNearlyZero())
	{
		return false;
	}
	const FVector BodyCenter = GroundLocation - BodyDirection * ProneBodyCenterBackOffset +
		FVector::UpVector * ProneBodyCenterHeight;
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(
		Overlaps,
		BodyCenter,
		FRotationMatrix::MakeFromZ(BodyDirection).ToQuat(),
		GetAllCoverObjectQueryParams(),
		FCollisionShape::MakeCapsule(ProneBodyRadius, ProneBodyHalfLength),
		BuildCoverCollisionQueryParams());
	for (const FOverlapResult& Overlap : Overlaps)
	{
		// The navmesh already vouches for the ground, and a soldier lying there must not unpublish the point.
		if (not GetIsLandscapeComponent(Overlap.GetComponent()) && not GetIsInfantryActor(Overlap.GetActor()))
		{
			return false;
		}
	}
	return true;
}

void URTSCoverFinderWorldSubsystem::SampleOpenFrameCover(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	const FVector& ProbeLocation,
	const float DistanceToObstacleCentre,
	FCoverDirectionalObservation& InOutDirectionObservation,
	int32& InOutFrameWorldQueries)
{
	UWorld* World = GetWorld();
	const FVector ProbeDirection = InOutDirectionObservation.SearchDirection.GetSafeNormal2D();
	if (not IsValid(World) || ProbeDirection.IsNearlyZero() || DistanceToObstacleCentre <= 0.0f)
	{
		return;
	}
	// Through the whole obstacle: a beam on its far side still stands between the soldier and the enemy.
	const FVector ProbeReach = ProbeDirection * (DistanceToObstacleCentre * 2.0f);
	const auto TraceThroughFrame = [&](const float Height, FHitResult& OutHit)
	{
		++InOutFrameWorldQueries;
		++M_PerformanceAccumulator.WorldQueryCount;
		const FVector TraceStart = ProbeLocation + FVector::UpVector * Height;
		return CoverFinderWorldSubsystemPrivate::TraceEnvironmentCover(*World, TraceStart, TraceStart + ProbeReach, OutHit);
	};
	int32 FrameHitCount = 0;
	float NearestBeamDistance = TNumericLimits<float>::Max();
	AActor* FrameActor = nullptr;
	for (const float ProbeHeight : CoverFinderWorldSubsystemPrivate::OpenFrameProbeHeights)
	{
		FHitResult FrameHit;
		if (not TraceThroughFrame(ProbeHeight, FrameHit))
		{
			continue;
		}
		++FrameHitCount;
		if (FrameHit.Distance < NearestBeamDistance)
		{
			NearestBeamDistance = FrameHit.Distance;
			FrameActor = FrameHit.GetActor();
		}
	}
	// A crouching soldier fires over his cover; something as tall as he is when standing is not crouch cover.
	FHitResult FireOverHit;
	if (FrameHitCount < CoverFinderWorldSubsystemPrivate::MinimumOpenFrameHits ||
		TraceThroughFrame(CoverFinderWorldSubsystemPrivate::CrouchFiringHeight, FireOverHit))
	{
		return;
	}

	// As close as the stand-off allows, and never further away than the probe already is.
	const FVector WantedLocation = ProbeLocation + ProbeDirection *
		FMath::Max(0.0f, NearestBeamDistance - M_ActiveSettings.OpenFrameCoverStandOff);
	FNavLocation ProjectedCoverLocation;
	++InOutFrameWorldQueries;
	++M_PerformanceAccumulator.WorldQueryCount;
	const bool bCanStandCloser = NavigationSystem.ProjectPointToNavigation(
		WantedLocation,
		ProjectedCoverLocation,
		FVector(M_ActiveSettings.AgentRadius, M_ActiveSettings.AgentRadius, M_ActiveSettings.AgentHeight),
		&NavigationData) && GetCanInfantryOccupyLocation(ProjectedCoverLocation.Location, InOutFrameWorldQueries);
	InOutDirectionObservation.OpenFrameCoverLocation = bCanStandCloser ? ProjectedCoverLocation.Location : ProbeLocation;
	InOutDirectionObservation.OpenFrameProviderHandle = FindOrAddBlockingProviderHandle(FrameActor);
	InOutDirectionObservation.bOpenFrameCover = true;
}

void URTSCoverFinderWorldSubsystem::SampleStandingSides(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	const FVector& ProtectedLocation,
	FCoverDirectionalObservation& DirectionObservation,
	int32& InOutFrameWorldQueries)
{
	const FVector CoverNormal = FCoverFinderAlgorithms::BuildCoverNormal(
		DirectionObservation.StandingTrace,
		DirectionObservation.SearchDirection);
	const float FaceAlignment = FVector::DotProduct(
		CoverNormal,
		-DirectionObservation.SearchDirection.GetSafeNormal2D());
	if (FaceAlignment < RTSCoverFinderConstants::MinimumStandingFaceAlignment)
	{
		return;
	}

	++M_PerformanceAccumulator.StandingSurfaceDirectionCount;
	const FVector CoverFacingDirection = -CoverNormal;
	const FVector LeftDirection = CoverFinderWorldSubsystemPrivate::GetStandingSideDirection(
		CoverFacingDirection,
		ERTSCoverType::StandingLeft);
	const FVector RightDirection = -LeftDirection;
	DirectionObservation.bLeftGapOpen = SampleStandingGap(
		NavigationSystem,
		NavigationData,
		ProtectedLocation,
		CoverFacingDirection,
		LeftDirection,
		InOutFrameWorldQueries,
		DirectionObservation.LeftCoverLocation);
	DirectionObservation.bRightGapOpen = SampleStandingGap(
		NavigationSystem,
		NavigationData,
		ProtectedLocation,
		CoverFacingDirection,
		RightDirection,
		InOutFrameWorldQueries,
		DirectionObservation.RightCoverLocation);
}

void URTSCoverFinderWorldSubsystem::CompleteCurrentObservation()
{
	if (M_SamplingState.CurrentObstacleCacheId != 0)
	{
		StoreRingCandidates(M_SamplingState.CurrentObservation);
		M_SamplingState.CurrentObstacleCacheId = 0;
	}
	M_SamplingState.ObservationChunk.Add(MoveTemp(M_SamplingState.CurrentObservation));
	M_SamplingState.CurrentObservation = FCoverProbeObservation();
	M_SamplingState.bHasCurrentObservation = false;
	M_SamplingState.CurrentDirectionIndex = 0;
	++M_SamplingState.NextSampleIndex;
	if (M_SamplingState.ObservationChunk.Num() >= RTSCoverFinderConstants::ObservationChunkSize)
	{
		FlushObservationChunk();
	}
}

void URTSCoverFinderWorldSubsystem::FlushObservationChunk()
{
	if (M_SamplingState.ObservationChunk.IsEmpty())
	{
		return;
	}
	TArray<FCoverProbeObservation> CompletedChunk = MoveTemp(M_SamplingState.ObservationChunk);
	M_SamplingState.ObservationChunk.Reset();
	M_Worker->EnqueueObservationChunk(M_ActiveGeneration, MoveTemp(CompletedChunk));
}

void URTSCoverFinderWorldSubsystem::FinishWorldSampling()
{
	FlushObservationChunk();
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		UE_LOG(
			LogRTSCoverFinder,
			Display,
			TEXT("RTS_COVER_AIMED_PROBES generation=%llu grid_samples=%d thin_obstacle_probes=%d reaimed_probes=%d far_look_probes=%d thin_obstacles_reused=%d trunks_measured=%d thin_obstacles_known=%d"),
			M_ActiveGeneration,
			M_SamplingState.SampleLocations.Num(),
			M_SamplingState.FocusedSamples.Num() - M_SamplingState.ReaimedSampleCount,
			M_SamplingState.ReaimedSampleCount - M_SamplingState.FarSurfaceSampleCount,
			M_SamplingState.FarSurfaceSampleCount,
			M_SamplingState.ReusedRingObstacleCount,
			M_SamplingState.MeasuredTrunkCount,
			M_ThinObstacleCaches.Num());
	}
	M_Worker->EnqueueFinalizeRequest(M_ActiveGeneration);
	M_ScanState = ECoverFinderScanState::WaitingForWorker;
	M_SamplingState.SampleLocations.Reset();
	M_SamplingState.FocusedSamples.Reset();
	M_SamplingState.QueuedReaimKeys.Reset();
}

bool URTSCoverFinderWorldSubsystem::SampleStandingGap(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	const FVector& ProtectedLocation,
	const FVector& SearchDirection,
	const FVector& SideDirection,
	int32& InOutFrameWorldQueries,
	FVector& OutCoverLocation)
{
	float LastCoveredOffset = 0.0f;
	float FirstOpenOffset = 0.0f;
	if (not FindStandingOpening(
		ProtectedLocation,
		SearchDirection,
		SideDirection,
		InOutFrameWorldQueries,
		LastCoveredOffset,
		FirstOpenOffset))
	{
		return false;
	}
	++M_PerformanceAccumulator.StandingOpeningCount;
	if (not GetIsStandingGapIntervalOpen(
		NavigationSystem,
		NavigationData,
		ProtectedLocation,
		SearchDirection,
		SideDirection,
		FirstOpenOffset,
		InOutFrameWorldQueries))
	{
		return false;
	}
	++M_PerformanceAccumulator.ValidatedStandingGapCount;

	// The sampled opening is only accurate to one search step; expose animations step a fixed distance, so the
	// point is anchored to the real edge instead of to wherever the sample happened to land.
	const float EdgeOffset = RefineStandingEdgeOffset(
		ProtectedLocation,
		SearchDirection,
		SideDirection,
		LastCoveredOffset,
		FirstOpenOffset,
		InOutFrameWorldQueries);
	const float CoverPointOffset = FMath::Max(0.0f, EdgeOffset - M_ActiveSettings.StandingPeekEdgeInset);
	const FVector RequestedCoverLocation = ProtectedLocation + SideDirection * CoverPointOffset;
	const FVector ProjectionExtent(
		M_ActiveSettings.AgentRadius,
		M_ActiveSettings.AgentRadius,
		M_ActiveSettings.AgentHeight * 0.5f);
	FNavLocation ProjectedCoverLocation;
	++InOutFrameWorldQueries;
	++M_PerformanceAccumulator.WorldQueryCount;
	if (not NavigationSystem.ProjectPointToNavigation(
		RequestedCoverLocation,
		ProjectedCoverLocation,
		ProjectionExtent,
		&NavigationData))
	{
		return false;
	}
	OutCoverLocation = ProjectedCoverLocation.Location;
	return true;
}

float URTSCoverFinderWorldSubsystem::RefineStandingEdgeOffset(
	const FVector& ProtectedLocation,
	const FVector& SearchDirection,
	const FVector& SideDirection,
	const float LastCoveredOffset,
	const float FirstOpenOffset,
	int32& InOutFrameWorldQueries)
{
	float CoveredOffset = LastCoveredOffset;
	float OpenOffset = FirstOpenOffset;
	for (int32 RefinementStep = 0;
		RefinementStep < CoverFinderWorldSubsystemPrivate::StandingEdgeRefinementSteps;
		++RefinementStep)
	{
		const float MiddleOffset = (CoveredOffset + OpenOffset) * 0.5f;
		const FCoverTraceObservation StandingTrace = TraceCoverHeight(
			ProtectedLocation + SideDirection * MiddleOffset,
			SearchDirection,
			RTSCoverFinderConstants::StandingCoverHeight,
			InOutFrameWorldQueries);
		if (StandingTrace.bBlockingHit)
		{
			CoveredOffset = MiddleOffset;
			continue;
		}
		OpenOffset = MiddleOffset;
	}
	return CoveredOffset;
}

bool URTSCoverFinderWorldSubsystem::FindStandingOpening(
	const FVector& ProtectedLocation,
	const FVector& SearchDirection,
	const FVector& SideDirection,
	int32& InOutFrameWorldQueries,
	float& OutLastCoveredOffset,
	float& OutFirstOpenOffset)
{
	const float SearchStep = FMath::Max(25.0f, M_ActiveSettings.AgentRadius);
	const float MaximumEndSearchDistance = M_ActiveSettings.SearchGridSpacing * 1.25f;
	OutLastCoveredOffset = 0.0f;
	for (float SideOffset = SearchStep;
		SideOffset <= MaximumEndSearchDistance;
		SideOffset += SearchStep)
	{
		const FVector SampleLocation = ProtectedLocation + SideDirection * SideOffset;
		const FCoverTraceObservation StandingTrace = TraceCoverHeight(
			SampleLocation,
			SearchDirection,
			RTSCoverFinderConstants::StandingCoverHeight,
			InOutFrameWorldQueries);
		if (StandingTrace.bBlockingHit)
		{
			OutLastCoveredOffset = SideOffset;
			continue;
		}

		OutFirstOpenOffset = SideOffset;
		return true;
	}
	return false;
}

bool URTSCoverFinderWorldSubsystem::GetIsStandingGapIntervalOpen(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	const FVector& ProtectedLocation,
	const FVector& SearchDirection,
	const FVector& SideDirection,
	const float FirstOpenOffset,
	int32& InOutFrameWorldQueries)
{
	if (not GetIsStandingGapTraceIntervalClear(
		ProtectedLocation,
		SearchDirection,
		SideDirection,
		FirstOpenOffset,
		InOutFrameWorldQueries))
	{
		return false;
	}

	const float CapsuleRadius = M_ActiveSettings.AgentRadius;
	const float FirstCapsuleCenterOffset = FirstOpenOffset + CapsuleRadius;
	const float LastCapsuleCenterOffset = FirstOpenOffset
		+ M_ActiveSettings.StandingPeekGapWidth
		- CapsuleRadius;
	if (LastCapsuleCenterOffset < FirstCapsuleCenterOffset)
	{
		return false;
	}

	const float ValidationStep = FMath::Max(25.0f, M_ActiveSettings.AgentRadius);
	for (float CapsuleCenterOffset = FirstCapsuleCenterOffset;
		CapsuleCenterOffset < LastCapsuleCenterOffset;
		CapsuleCenterOffset += ValidationStep)
	{
		const FVector RequestedLocation = ProtectedLocation
			+ SideDirection * CapsuleCenterOffset;
		if (not GetIsStandingGapPositionOpen(
			NavigationSystem,
			NavigationData,
			RequestedLocation,
			SearchDirection,
			InOutFrameWorldQueries))
		{
			return false;
		}
	}

	const FVector EndLocation = ProtectedLocation
		+ SideDirection * LastCapsuleCenterOffset;
	return GetIsStandingGapPositionOpen(
		NavigationSystem,
		NavigationData,
		EndLocation,
		SearchDirection,
		InOutFrameWorldQueries);
}

bool URTSCoverFinderWorldSubsystem::GetIsStandingGapTraceIntervalClear(
	const FVector& ProtectedLocation,
	const FVector& SearchDirection,
	const FVector& SideDirection,
	const float FirstOpenOffset,
	int32& InOutFrameWorldQueries)
{
	const float LastOpenOffset = FirstOpenOffset + M_ActiveSettings.StandingPeekGapWidth;
	for (float SideOffset = FirstOpenOffset;
		SideOffset < LastOpenOffset;
		SideOffset += CoverFinderWorldSubsystemPrivate::GapContinuityProbeStep)
	{
		const FVector SampleLocation = ProtectedLocation + SideDirection * SideOffset;
		const FCoverTraceObservation GapTrace = TraceCoverHeight(
			SampleLocation,
			SearchDirection,
			M_ActiveSettings.MinimumCrouchCoverHeight,
			InOutFrameWorldQueries,
			ECoverFinderTraceDomain::AllCoverProviders);
		if (GapTrace.bBlockingHit)
		{
			return false;
		}
	}

	const FVector LastSampleLocation = ProtectedLocation + SideDirection * LastOpenOffset;
	const FCoverTraceObservation LastGapTrace = TraceCoverHeight(
		LastSampleLocation,
		SearchDirection,
		M_ActiveSettings.MinimumCrouchCoverHeight,
		InOutFrameWorldQueries,
		ECoverFinderTraceDomain::AllCoverProviders);
	return not LastGapTrace.bBlockingHit;
}

bool URTSCoverFinderWorldSubsystem::GetIsStandingGapPositionOpen(
	const UNavigationSystemV1& NavigationSystem,
	const ANavigationData& NavigationData,
	const FVector& RequestedLocation,
	const FVector& SearchDirection,
	int32& InOutFrameWorldQueries)
{
	const FVector ProjectionExtent(
		M_ActiveSettings.AgentRadius,
		M_ActiveSettings.AgentRadius,
		M_ActiveSettings.AgentHeight * 0.5f);
	FNavLocation ProjectedGapLocation;
	++InOutFrameWorldQueries;
	++M_PerformanceAccumulator.WorldQueryCount;
	if (not NavigationSystem.ProjectPointToNavigation(
		RequestedLocation,
		ProjectedGapLocation,
		ProjectionExtent,
		&NavigationData))
	{
		return false;
	}

	const float MaximumProjectionOffset = M_ActiveSettings.AgentRadius;
	if (FVector::DistSquared2D(RequestedLocation, ProjectedGapLocation.Location)
		> FMath::Square(MaximumProjectionOffset))
	{
		return false;
	}

	if (not GetCanInfantryOccupyLocation(ProjectedGapLocation.Location, InOutFrameWorldQueries))
	{
		return false;
	}

	const FCoverTraceObservation CrouchTrace = TraceCoverHeight(
		ProjectedGapLocation.Location,
		SearchDirection,
		M_ActiveSettings.MinimumCrouchCoverHeight,
		InOutFrameWorldQueries,
		ECoverFinderTraceDomain::AllCoverProviders);
	return not CrouchTrace.bBlockingHit;
}

bool URTSCoverFinderWorldSubsystem::GetCanInfantryOccupyLocation(
	const FVector& GroundLocation,
	int32& InOutFrameWorldQueries)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}

	FVector CapsuleCenter = FVector::ZeroVector;
	const FCollisionShape CapsuleShape = BuildStandingSpaceShape(GroundLocation, CapsuleCenter);
	++InOutFrameWorldQueries;
	++M_PerformanceAccumulator.WorldQueryCount;
	if (not World->OverlapAnyTestByObjectType(
		CapsuleCenter,
		FQuat::Identity,
		CoverFinderWorldSubsystemPrivate::GetAllCoverObjectQueryParams(),
		CapsuleShape,
		CoverFinderWorldSubsystemPrivate::BuildCoverCollisionQueryParams()))
	{
		return true;
	}

	// Only pay for the full overlap list when something is there: a soldier occupying the slot must not unpublish it.
	++InOutFrameWorldQueries;
	++M_PerformanceAccumulator.WorldQueryCount;
	return not CoverFinderWorldSubsystemPrivate::GetHasNonInfantryOverlap(*World, CapsuleCenter, CapsuleShape);
}

FCollisionShape URTSCoverFinderWorldSubsystem::BuildStandingSpaceShape(
	const FVector& GroundLocation,
	FVector& OutShapeCenter) const
{
	const float ColumnRadius = FMath::Min(M_ActiveSettings.StandingSpaceRadius, M_ActiveSettings.AgentRadius);
	const float ColumnBottom = FMath::Max(
		CoverFinderWorldSubsystemPrivate::CapsuleGroundClearance,
		M_ActiveSettings.StandingSpaceFloorClearance);
	// A capsule cannot be shorter than it is wide.
	const float ColumnHalfHeight = FMath::Max(
		ColumnRadius,
		(M_ActiveSettings.StandingSpaceHeight - ColumnBottom) * 0.5f);
	OutShapeCenter = GroundLocation + FVector::UpVector * (ColumnBottom + ColumnHalfHeight);
	return FCollisionShape::MakeCapsule(ColumnRadius, ColumnHalfHeight);
}

FCoverTraceObservation URTSCoverFinderWorldSubsystem::TraceCoverHeight(
	const FVector& GroundLocation,
	const FVector& SearchDirection,
	const float Height,
	int32& InOutFrameWorldQueries,
	const ECoverFinderTraceDomain TraceDomain)
{
	return TraceCoverReach(
		GroundLocation,
		SearchDirection,
		Height,
		M_ActiveSettings.MaximumCoverSearchDistance,
		InOutFrameWorldQueries,
		TraceDomain);
}

FCoverTraceObservation URTSCoverFinderWorldSubsystem::TraceCoverReach(
	const FVector& GroundLocation,
	const FVector& SearchDirection,
	const float Height,
	const float ReachDistance,
	int32& InOutFrameWorldQueries,
	const ECoverFinderTraceDomain TraceDomain)
{
	FCoverTraceObservation Observation;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return Observation;
	}

	const FVector TraceStart = GroundLocation + FVector::UpVector * Height;
	const FVector TraceEnd = TraceStart + SearchDirection * ReachDistance;
	FHitResult HitResult;
	++InOutFrameWorldQueries;
	++M_PerformanceAccumulator.WorldQueryCount;
	if (TraceDomain == ECoverFinderTraceDomain::AllCoverProviders)
	{
		Observation.bBlockingHit = CoverFinderWorldSubsystemPrivate::TraceAllCoverProviders(
			*World,
			TraceStart,
			TraceEnd,
			HitResult);
	}
	else if (M_ActiveScanDomain == ECoverFinderScanDomain::Landscape)
	{
		Observation.bBlockingHit = World->LineTraceSingleByChannel(
			HitResult,
			TraceStart,
			TraceEnd,
			COLLISION_TRACE_LANDSCAPE,
			CoverFinderWorldSubsystemPrivate::BuildCoverCollisionQueryParams());
	}
	else
	{
		Observation.bBlockingHit = CoverFinderWorldSubsystemPrivate::TraceEnvironmentCover(
			*World,
			TraceStart,
			TraceEnd,
			HitResult);
	}
	if (not Observation.bBlockingHit)
	{
		return Observation;
	}

	Observation.Distance = HitResult.Distance;
	Observation.ImpactNormal = HitResult.ImpactNormal;
	if (TraceDomain != ECoverFinderTraceDomain::ActiveScan ||
		M_ActiveScanDomain == ECoverFinderScanDomain::Environment)
	{
		Observation.BlockingProviderHandle = FindOrAddBlockingProviderHandle(HitResult.GetActor());
	}
	return Observation;
}

void URTSCoverFinderWorldSubsystem::RebuildPublishedCoverPoints()
{
	int32 CandidateCount = M_LandscapeCoverPoints.Num() + M_EnvironmentCoverPoints.Num();
	for (const TPair<uint64, TArray<FRTSCoverPoint>>& ProviderEntry : M_AuthoredCoverProviders)
	{
		CandidateCount += ProviderEntry.Value.Num();
	}

	TArray<FRTSCoverPoint> CombinedCandidates;
	CombinedCandidates.Reserve(CandidateCount);
	CombinedCandidates.Append(M_LandscapeCoverPoints);
	CombinedCandidates.Append(M_EnvironmentCoverPoints);
	for (const TPair<uint64, TArray<FRTSCoverPoint>>& ProviderEntry : M_AuthoredCoverProviders)
	{
		CombinedCandidates.Append(ProviderEntry.Value);
	}

	TSet<int64> PublishedPronePointIds;
	for (const FRTSCoverPoint& PublishedPoint : M_CoverPoints)
	{
		if (PublishedPoint.CoverType == ERTSCoverType::Prone)
		{
			PublishedPronePointIds.Add(PublishedPoint.PointId);
		}
	}
	M_CoverPoints = FCoverFinderAlgorithms::FinalizeCandidates(
		MoveTemp(CombinedCandidates),
		BuildPublicationSettings(),
		&PublishedPronePointIds);
	AppendProneCompanionPoints(PublishedPronePointIds);
	M_PronePointsLostAtLastPublication = PublishedPronePointIds.Num();
	for (const FRTSCoverPoint& PublishedPoint : M_CoverPoints)
	{
		M_PronePointsLostAtLastPublication -= PublishedPronePointIds.Contains(PublishedPoint.PointId) ? 1 : 0;
	}
	M_LastPerformanceSnapshot.CoverPointCount = M_CoverPoints.Num();
	TagThinObstacleCoverPoints();
	RebuildCoverSpatialGrid();
}

void URTSCoverFinderWorldSubsystem::AppendProneCompanionPoints(const TSet<int64>& PublishedPronePointIds)
{
	++M_PublicationIndex;
	const FCoverFinderSettingsSnapshot PublicationSettings = BuildPublicationSettings();
	TArray<FRTSCoverPoint> Companions;
	int32 WorldCheckCount = 0;
	for (const FRTSCoverPoint& SourcePoint : M_CoverPoints)
	{
		FRTSCoverPoint ProposedCompanion;
		if (not FCoverFinderAlgorithms::TryBuildProneCompanion(SourcePoint, PublicationSettings, ProposedCompanion))
		{
			continue;
		}
		FCoverProneCompanionCacheEntry* CacheEntry = M_ProneCompanionCache.Find(SourcePoint.PointId);
		if (CacheEntry == nullptr)
		{
			if (WorldCheckCount >= CoverFinderWorldSubsystemPrivate::MaximumProneCompanionChecksPerPublication)
			{
				continue;
			}
			++WorldCheckCount;
			CacheEntry = &M_ProneCompanionCache.Add(SourcePoint.PointId);
			CacheEntry->bHasLyingSpace = TryPlaceProneCompanion(ProposedCompanion);
			CacheEntry->Companion = ProposedCompanion;
		}
		CacheEntry->LastUsedPublicationIndex = M_PublicationIndex;
		if (CacheEntry->bHasLyingSpace)
		{
			Companions.Add(CacheEntry->Companion);
		}
	}
	for (auto CacheIterator = M_ProneCompanionCache.CreateIterator(); CacheIterator; ++CacheIterator)
	{
		if (CacheIterator.Value().LastUsedPublicationIndex != M_PublicationIndex)
		{
			CacheIterator.RemoveCurrent();
		}
	}
	FCoverFinderAlgorithms::AppendSpacedPronePoints(
		MoveTemp(Companions),
		PublicationSettings,
		M_CoverPoints,
		&PublishedPronePointIds);
}

bool URTSCoverFinderWorldSubsystem::TryPlaceProneCompanion(FRTSCoverPoint& InOutCompanion) const
{
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	const ANavigationData* NavigationData = GetCharacterNavigationData();
	if (not IsValid(NavigationSystem) || not IsValid(NavigationData))
	{
		return false;
	}
	FNavLocation ProjectedLocation;
	if (not NavigationSystem->ProjectPointToNavigation(
		InOutCompanion.Location,
		ProjectedLocation,
		CoverFinderWorldSubsystemPrivate::ProneCompanionProjectionExtent,
		NavigationData))
	{
		return false;
	}
	InOutCompanion.Location = ProjectedLocation.Location;
	return GetCanInfantryLieAt(InOutCompanion.Location, -InOutCompanion.CoverNormal);
}

void URTSCoverFinderWorldSubsystem::RemoveGeneratedDuplicates(
	const TArray<FRTSCoverPoint>& RemovedProviderPoints)
{
	const float MinimumSpacing = BuildPublicationSettings().CoverPointSpacing;
	const auto GetMatchesRemovedProvider = [&RemovedProviderPoints, MinimumSpacing](
		const FRTSCoverPoint& GeneratedPoint)
	{
		for (const FRTSCoverPoint& RemovedPoint : RemovedProviderPoints)
		{
			if (FCoverFinderAlgorithms::GetAreDuplicateCandidates(
				GeneratedPoint,
				RemovedPoint,
				MinimumSpacing))
			{
				return true;
			}
		}
		return false;
	};

	M_LandscapeCoverPoints.RemoveAll(GetMatchesRemovedProvider);
	M_EnvironmentCoverPoints.RemoveAll(GetMatchesRemovedProvider);
}

void URTSCoverFinderWorldSubsystem::RecordSamplingFrame(const double FrameStartSeconds)
{
	const double FrameSeconds = FPlatformTime::Seconds() - FrameStartSeconds;
	M_PerformanceAccumulator.TotalGameThreadSeconds += FrameSeconds;
	M_PerformanceAccumulator.MaximumGameThreadFrameSeconds = FMath::Max(
		M_PerformanceAccumulator.MaximumGameThreadFrameSeconds,
		FrameSeconds);
	++M_PerformanceAccumulator.SamplingFrameCount;
}

void URTSCoverFinderWorldSubsystem::PublishPerformanceSnapshot(
	const FCoverGenerationResult& GenerationResult)
{
	M_LastPerformanceSnapshot.ProjectedSampleCount = M_PerformanceAccumulator.ProjectedSampleCount;
	M_LastPerformanceSnapshot.WorldQueryCount = M_PerformanceAccumulator.WorldQueryCount;
	M_LastPerformanceSnapshot.CoverPointCount = GenerationResult.CoverPoints.Num();
	M_LastPerformanceSnapshot.RawCandidateCount = GenerationResult.RawCandidateCount;
	M_LastPerformanceSnapshot.StandingSurfaceDirectionCount =
		M_PerformanceAccumulator.StandingSurfaceDirectionCount;
	M_LastPerformanceSnapshot.StandingOpeningCount = M_PerformanceAccumulator.StandingOpeningCount;
	M_LastPerformanceSnapshot.ValidatedStandingGapCount =
		M_PerformanceAccumulator.ValidatedStandingGapCount;
	M_LastPerformanceSnapshot.TotalGameThreadMilliseconds = static_cast<float>(
		M_PerformanceAccumulator.TotalGameThreadSeconds * 1000.0);
	M_LastPerformanceSnapshot.MaximumGameThreadMillisecondsInOneSamplingFrame = static_cast<float>(
		M_PerformanceAccumulator.MaximumGameThreadFrameSeconds * 1000.0);
	M_LastPerformanceSnapshot.AverageGameThreadMillisecondsPerSamplingFrame =
		M_PerformanceAccumulator.SamplingFrameCount > 0
			? M_LastPerformanceSnapshot.TotalGameThreadMilliseconds
			/ static_cast<float>(M_PerformanceAccumulator.SamplingFrameCount)
			: 0.0f;
	M_LastPerformanceSnapshot.WorkerMilliseconds = GenerationResult.WorkerMilliseconds;
	M_LastPerformanceSnapshot.WallClockMilliseconds = static_cast<float>(
		(FPlatformTime::Seconds() - M_PerformanceAccumulator.ScanStartSeconds) * 1000.0);
}

void URTSCoverFinderWorldSubsystem::DrawPublishedCover() const
{
	if constexpr (DeveloperSettings::Debugging::GCoverFinder_Compile_DebugSymbols)
	{
		const URTSCoverFinderDeveloperSettings* CoverSettings = GetCoverFinderSettings();
		UWorld* World = GetWorld();
		if (not IsValid(CoverSettings) || not CoverSettings->bM_DrawDetectedCover || not IsValid(World))
		{
			return;
		}

		for (const FRTSCoverPoint& CoverPoint : M_CoverPoints)
		{
			const bool bCrouchCover = RTSCoverTypes::GetFiresFromProtectedPose(CoverPoint.CoverType);
			const bool bTrenchCover = CoverPoint.CoverType == ERTSCoverType::TrenchStandUp;
			const FColor DrawColor = CoverFinderWorldSubsystemPrivate::GetCoverDebugColor(CoverPoint.CoverType);
			const FVector DrawLocation = CoverPoint.Location
				+ FVector::UpVector * CoverFinderWorldSubsystemPrivate::DebugPointHeight;
			DrawDebugSphere(
				World,
				DrawLocation,
				CoverFinderWorldSubsystemPrivate::DebugSphereRadius,
				8,
				DrawColor,
				false,
				CoverSettings->M_DebugDrawDurationSeconds,
				0,
				CoverFinderWorldSubsystemPrivate::DebugLineThickness);
			// Crouch and prone cover show their normal, a trench where the soldier looks, standing cover the
			// side it peeks to.
			const FVector ArrowDirection = bCrouchCover
				? CoverPoint.CoverNormal
				: bTrenchCover
				? -CoverPoint.CoverNormal
				: CoverFinderWorldSubsystemPrivate::GetStandingSideDirection(
					-CoverPoint.CoverNormal,
					CoverPoint.CoverType);
			DrawDebugDirectionalArrow(
				World,
				DrawLocation,
				DrawLocation + ArrowDirection * CoverFinderWorldSubsystemPrivate::DebugNormalLength,
				CoverFinderWorldSubsystemPrivate::DebugArrowHeadSize,
				DrawColor,
				false,
				CoverSettings->M_DebugDrawDurationSeconds,
				0,
				CoverFinderWorldSubsystemPrivate::DebugLineThickness);
		}
		for (const TPair<int64, TWeakObjectPtr<ASquadUnit>>& Reservation : M_CoverReservations)
		{
			const ASquadUnit* SquadUnit = Reservation.Value.Get();
			const int32* CoverPointIndex = M_CoverPointIndices.Find(Reservation.Key);
			if (not IsValid(SquadUnit) || CoverPointIndex == nullptr ||
				not M_CoverPoints.IsValidIndex(*CoverPointIndex))
			{
				continue;
			}
			DrawDebugLine(
				World,
				SquadUnit->GetActorLocation() + FVector::UpVector * CoverFinderWorldSubsystemPrivate::DebugPointHeight,
				M_CoverPoints[*CoverPointIndex].Location +
					FVector::UpVector * CoverFinderWorldSubsystemPrivate::DebugPointHeight,
				FColor::Cyan,
				false,
				CoverSettings->M_DebugDrawDurationSeconds,
				0,
				CoverFinderWorldSubsystemPrivate::DebugLineThickness);
		}
	}
}

void URTSCoverFinderWorldSubsystem::PrepareDebugCapture()
{
	bM_CaptureAfterScan = false;
	UWorld* World = GetWorld();
	APlayerController* PlayerController = IsValid(World) ? World->GetFirstPlayerController() : nullptr;
	if (not IsValid(PlayerController))
	{
		UE_LOG(LogRTSCoverFinder, Error, TEXT("Cover debug capture failed: no player controller."));
		return;
	}

	FBox FrameBounds(ForceInit);
	for (const FRTSCoverPoint& CoverPoint : M_CoverPoints)
	{
		FrameBounds += CoverPoint.Location;
	}
	if (FrameBounds.IsValid == 0)
	{
		FrameBounds = M_LastScanBounds;
	}
	if (FrameBounds.IsValid == 0)
	{
		return;
	}

	const FVector BoundsSize = FrameBounds.GetSize();
	const float LargestHorizontalExtent = FMath::Max(BoundsSize.X, BoundsSize.Y);
	const float CameraHeight = FMath::Clamp(
		LargestHorizontalExtent * CoverFinderWorldSubsystemPrivate::CaptureHeightScale,
		CoverFinderWorldSubsystemPrivate::CaptureMinimumHeight,
		CoverFinderWorldSubsystemPrivate::CaptureMaximumHeight);
	const FVector CameraLocation = FrameBounds.GetCenter() + FVector::UpVector * CameraHeight;
	ACameraActor* CameraActor = World->SpawnActor<ACameraActor>(CameraLocation, FRotator(-90.0f, 0.0f, 0.0f));
	if (not IsValid(CameraActor))
	{
		UE_LOG(LogRTSCoverFinder, Error, TEXT("Cover debug capture failed: camera actor could not be spawned."));
		return;
	}
	CameraActor->GetCameraComponent()->SetFieldOfView(70.0f);
	PlayerController->SetViewTarget(CameraActor);
	if (GEngine != nullptr && GEngine->GameViewport != nullptr)
	{
		bM_CaptureLightingWasEnabled = GEngine->GameViewport->EngineShowFlags.Lighting;
		bM_RestoreCaptureLighting = true;
		ApplyViewMode(VMI_Unlit, true, GEngine->GameViewport->EngineShowFlags);
	}
	M_CaptureFramesRemaining = CoverFinderWorldSubsystemPrivate::CaptureFrameDelay;
}

void URTSCoverFinderWorldSubsystem::TickDebugCapture()
{
	if (M_CaptureFramesRemaining == -1)
	{
		RestoreCaptureLighting();
		M_CaptureFramesRemaining = 0;
		return;
	}
	if (M_CaptureFramesRemaining <= 0)
	{
		return;
	}

	--M_CaptureFramesRemaining;
	if (M_CaptureFramesRemaining > 0)
	{
		return;
	}
	FScreenshotRequest::RequestScreenshot(M_PendingScreenshotPath, false, false);
	M_CaptureFramesRemaining = -1;
	UE_LOG(LogRTSCoverFinder, Display, TEXT("RTS_COVER_SCREENSHOT_REQUESTED path=%s"), *M_PendingScreenshotPath);
}

void URTSCoverFinderWorldSubsystem::RestoreCaptureLighting()
{
	if (not bM_RestoreCaptureLighting)
	{
		return;
	}
	if (GEngine != nullptr && GEngine->GameViewport != nullptr)
	{
		const EViewModeIndex RestoredViewMode = bM_CaptureLightingWasEnabled ? VMI_Lit : VMI_Unlit;
		ApplyViewMode(RestoredViewMode, true, GEngine->GameViewport->EngineShowFlags);
	}
	bM_RestoreCaptureLighting = false;
}
