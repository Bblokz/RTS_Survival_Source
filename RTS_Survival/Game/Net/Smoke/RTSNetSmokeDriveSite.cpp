// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeDriveSite.h"

#if RTS_WITH_MAP_TESTS

#include "RTSNetSmokeWorldReader.h"

#include "AI/NavigationSystemBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeDriveSite, Log, All);

namespace RTSNetSmokeDriveSitePrivate
{
	// Between the places of the grid over the map. Finer than the safe distance, so a safe stretch of the map
	// holds several places to choose from.
	constexpr double SiteStepCm = 4000.0;
	// The grid is made coarser for a map so large that it would have more places than this.
	constexpr int32 MaxSitesPerAxis = 60;
	// The room the small drives take: their lanes start within 2400 cm of the anchor and are up to 3000 cm
	// long, the squad the host looks at stands 2600 cm from it.
	constexpr double SmallRoomHalfSizeCm = 3600.0;
	constexpr double SmallRoomSpacingCm = 1200.0;
	constexpr double SpotToleranceCm = 200.0;
	// A site has room when this share of its grid lies on the navigation mesh.
	constexpr double MinShareOfSpots = 0.9;
	const FVector SiteSearchExtent(400.f, 400.f, 2000.f);
	constexpr double GroundTraceHalfHeightCm = 100000.0;
	constexpr double CameraTraceLengthCm = 100000.0;
	// Between two host_camera lines: where the middle of the host's screen then lies on the ground.
	constexpr double CameraSampleEverySeconds = 1.0;
	// The pawn is put back once it lies further than this from where the drive put it.
	constexpr double CameraHoldToleranceCm = 200.0;
	// Each put-back is counted; only the first few are written, a camera pushed every frame would flood the log.
	constexpr int32 MaxCameraPutBackLines = 8;
	// A drive tries its far lane on this many places at most: each costs a trace and a few projections.
	constexpr int32 MaxFarSites = 64;
	constexpr double ScorePerSpot = 1.0e6;

	struct FSiteState
	{
		TWeakObjectPtr<UWorld> World;
		RTSNetSmoke::FSmallDriveSite SmallSite;
		FVector CameraGround = FVector::ZeroVector;
		// Where the small drives put units of the second player so far.
		TArray<FVector> FarPlacesTaken;
		// Where the drive put the camera pawn; only X and Y are held, the height follows the terrain.
		FVector CameraPawnPlace = FVector::ZeroVector;
		double NextCameraSampleSeconds = 0.0;
		// The furthest the pawn was found from its place since the last host_camera line.
		double WorstPawnOffCm = 0.0;
		int32 NumCameraPutBacks = 0;
		bool bHasSearched = false;
		// A drive placed the camera: it is held on the site for as long as a drive ticks.
		bool bIsCameraHeld = false;
	};

	FSiteState& GetSiteState(UWorld& World)
	{
		static FSiteState State;
		if (State.World.Get() != &World)
		{
			State = FSiteState();
			State.World = &World;
		}
		return State;
	}

	/** @return How many places of the small drives' grid around the middle lie on the navigation mesh. */
	int32 CountSmallRoomSpots(UNavigationSystemV1& NavigationSystem, const FVector& Middle, int32& OutNumOfGrid)
	{
		int32 NumSpots = 0;
		OutNumOfGrid = 0;
		for (double OffsetX = -SmallRoomHalfSizeCm; OffsetX <= SmallRoomHalfSizeCm; OffsetX += SmallRoomSpacingCm)
		{
			for (double OffsetY = -SmallRoomHalfSizeCm; OffsetY <= SmallRoomHalfSizeCm; OffsetY += SmallRoomSpacingCm)
			{
				++OutNumOfGrid;
				const FVector Wanted = Middle + FVector(OffsetX, OffsetY, 0.0);
				FNavLocation NavigationLocation;
				NumSpots += NavigationSystem.ProjectPointToNavigation(Wanted, NavigationLocation, SiteSearchExtent)
					            && FVector::Dist2D(NavigationLocation.Location, Wanted) <= SpotToleranceCm
					            ? 1
					            : 0;
			}
		}
		return NumSpots;
	}

	/** @return Whether there is ground under the place, with the navigation mesh at it. */
	bool FindSiteAnchor(const UWorld& World, UNavigationSystemV1& NavigationSystem, const FVector& Above, FVector& OutAnchor)
	{
		FHitResult GroundHit;
		FNavLocation NavigationLocation;
		if (not World.LineTraceSingleByChannel(GroundHit, FVector(Above.X, Above.Y, GroundTraceHalfHeightCm),
		                                       FVector(Above.X, Above.Y, -GroundTraceHalfHeightCm), ECC_Visibility)
			|| not NavigationSystem.ProjectPointToNavigation(GroundHit.Location, NavigationLocation, SiteSearchExtent)
			|| FVector::Dist2D(NavigationLocation.Location, GroundHit.Location) > SpotToleranceCm)
		{
			return false;
		}
		OutAnchor = NavigationLocation.Location;
		return true;
	}

	/** @return Whether the line through the middle of the host's screen meets the ground; where, if so. */
	bool FindScreenMiddleOnGround(const UWorld& World, const ACPPController& Controller, FVector& OutGround)
	{
		if (not IsValid(Controller.PlayerCameraManager))
		{
			return false;
		}
		const FVector TraceStart = Controller.PlayerCameraManager->GetCameraLocation();
		const FVector TraceEnd = TraceStart + Controller.PlayerCameraManager->GetCameraRotation().Vector() * CameraTraceLengthCm;
		FHitResult GroundHit;
		if (not World.LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility))
		{
			return false;
		}
		OutGround = GroundHit.Location;
		return true;
	}

	/**
	 * @brief Switches the host's edge scroll off, the way the minimap does while the cursor is on its controls.
	 * The edge scroll reads the desktop's cursor: with the cursor in the outer 2.5% of where the host's
	 * offscreen window lies, the game pans the camera at up to 57500 cm/s (runs s5_small4, s5_loss10_4).
	 * @return Whether it was off already.
	 */
	bool SwitchOffHostEdgeScroll(UWorld& World)
	{
		UPlayerCameraController* const CameraController = FRTS_Statics::GetPlayerCameraController(&World);
		if (not IsValid(CameraController))
		{
			return false;
		}
		const bool bWasOff = CameraController->GetIsEdgeScrollSuppressed();
		if (not bWasOff)
		{
			CameraController->SetIsEdgeScrollSuppressed(true);
		}
		return bWasOff;
	}

	/** @brief Something of the game moved the camera pawn off the site: back in X and Y, counted and written. */
	void PutHostCameraBack(const ACPPController& Controller, ACameraPawn& CameraPawn, FSiteState& State,
	                       const double NowSeconds, const double OffCm, const TCHAR* const Why,
	                       const bool bWasEdgeScrollOff)
	{
		const FVector MovedTo = CameraPawn.GetActorLocation();
		// The height stays: the game's terrain follow owns it.
		CameraPawn.SetActorLocation(FVector(State.CameraPawnPlace.X, State.CameraPawnPlace.Y, MovedTo.Z));
		++State.NumCameraPutBacks;
		if (State.NumCameraPutBacks > MaxCameraPutBackLines)
		{
			return;
		}
		// The cursor as a share of the viewport tells whether the edge scroll could have done it.
		float MouseX = 0.f;
		float MouseY = 0.f;
		int32 ViewportX = 0;
		int32 ViewportY = 0;
		const bool bHasMouse = Controller.GetMousePosition(MouseX, MouseY);
		Controller.GetViewportSize(ViewportX, ViewportY);
		UE_LOG(LogRTSNetSmokeDriveSite, Display,
		       TEXT("RTS_NET_SMOKE DRIVESITE host_camera_put_back lt=%.3f n=%d why=%s pawn_moved_to=(%.0f,%.0f,%.0f) "
			       "pawn_place=(%.0f,%.0f,%.0f) off_cm=%.0f edge_scroll_was_off=%d has_mouse=%d mouse=(%.3f,%.3f)"),
		       NowSeconds, State.NumCameraPutBacks, Why, MovedTo.X, MovedTo.Y, MovedTo.Z, State.CameraPawnPlace.X,
		       State.CameraPawnPlace.Y, State.CameraPawnPlace.Z, OffCm, bWasEdgeScrollOff ? 1 : 0, bHasMouse ? 1 : 0,
		       ViewportX > 0 ? MouseX / ViewportX : -1.f, ViewportY > 0 ? MouseY / ViewportY : -1.f);
	}

	void SearchSmallSite(UWorld& World, UNavigationSystemV1& NavigationSystem, const double NowSeconds, FSiteState& State)
	{
		RTSNetSmoke::FSmallDriveSite& Site = State.SmallSite;
		TArray<FVector> HostileToHuman;
		TArray<FVector> HostileToFirstAI;
		RTSNetSmoke::ReadDriveSiteHostiles(World, HostileToHuman, HostileToFirstAI);
		TArray<FVector> SafeSites;
		const int32 NumSitesOfMap = RTSNetSmoke::GetSafeDriveSites(NavigationSystem, HostileToHuman, SafeSites);
		double BestScore = -1.0;
		int32 NumWithGround = 0;
		const double SearchStartSeconds = FPlatformTime::Seconds();
		for (const FVector& Above : SafeSites)
		{
			// The first place with all the room: the places come nearest to the hostile units first.
			if (BestScore >= 0.0 && Site.NumSpots >= Site.NumSpotsOfGrid)
			{
				break;
			}
			FVector Anchor = FVector::ZeroVector;
			if (not FindSiteAnchor(World, NavigationSystem, Above, Anchor))
			{
				continue;
			}
			++NumWithGround;
			int32 NumOfGrid = 0;
			const int32 NumSpots = CountSmallRoomSpots(NavigationSystem, Anchor, NumOfGrid);
			const double HostileCm = RTSNetSmoke::GetNearestDriveSiteHostileCm(HostileToHuman, Anchor);
			// Without a place with all the room: the one with the most, the earlier one among equals.
			const double Score = ScorePerSpot * NumSpots;
			if (Score > BestScore)
			{
				BestScore = Score;
				Site.Anchor = Anchor;
				Site.HostileCm = HostileCm;
				Site.NumSpots = NumSpots;
				Site.NumSpotsOfGrid = NumOfGrid;
			}
		}
		Site.bIsFound = BestScore >= 0.0 && Site.NumSpots >= MinShareOfSpots * Site.NumSpotsOfGrid;
		if (not Site.bIsFound)
		{
			Site.FailReason = NumSitesOfMap == 0
				                  ? TEXT("the_navigation_mesh_has_no_bounds_to_look_for_a_site_in")
				                  : SafeSites.IsEmpty()
				                  ? TEXT("no_place_of_the_map_is_out_of_reach_of_the_hostile_units")
				                  : TEXT("no_safe_place_of_the_map_has_room_for_the_drive");
			// The comparison fails the drives' checks on their own failed lines; this one says what was looked at.
			UE_LOG(LogRTSNetSmokeDriveSite, Display,
			       TEXT("RTS_NET_SMOKE DRIVESITE failed lt=%.3f reason=%s sites_of_map=%d safe_sites=%d with_ground=%d "
				       "best_spots=%d of=%d safe_cm=%.0f hostile_units=%d search_ms=%.1f"),
			       NowSeconds, Site.FailReason, NumSitesOfMap, SafeSites.Num(), NumWithGround, Site.NumSpots,
			       Site.NumSpotsOfGrid, RTSNetSmoke::DriveSiteSafeDistanceCm, HostileToHuman.Num(),
			       (FPlatformTime::Seconds() - SearchStartSeconds) * 1000.0);
			return;
		}
		UE_LOG(LogRTSNetSmokeDriveSite, Display,
		       TEXT("RTS_NET_SMOKE DRIVESITE chosen lt=%.3f anchor=(%.0f,%.0f,%.0f) hostile_cm=%.0f safe_cm=%.0f spots=%d "
			       "of=%d sites_of_map=%d safe_sites=%d sites_read=%d hostile_units=%d search_ms=%.1f"),
		       NowSeconds, Site.Anchor.X, Site.Anchor.Y, Site.Anchor.Z, Site.HostileCm,
		       RTSNetSmoke::DriveSiteSafeDistanceCm, Site.NumSpots, Site.NumSpotsOfGrid, NumSitesOfMap, SafeSites.Num(),
		       NumWithGround, HostileToHuman.Num(), (FPlatformTime::Seconds() - SearchStartSeconds) * 1000.0);
		Site.bIsCameraPlaced = RTSNetSmoke::PlaceHostCameraOnDriveSite(World, Site.Anchor, NowSeconds, TEXT("small"));
	}
}

void RTSNetSmoke::ReadDriveSiteHostiles(UWorld& World, TArray<FVector>& OutOfHuman, TArray<FVector>& OutOfFirstAI)
{
	FWorldDigest Digest;
	ReadWorld(World, 1, Digest);
	for (const FUnitRow& Row : Digest.Units)
	{
		const bool bCanFight = Row.Kind == EUnitKind::Vehicle || Row.Kind == EUnitKind::Soldier
			|| Row.Kind == EUnitKind::Squad || Row.Kind == EUnitKind::Bxp;
		if (not bCanFight || not Row.bIsAlive || Row.Owner <= 0)
		{
			continue;
		}
		if (Row.Owner != RTSPlayers::HumanPlayer)
		{
			OutOfHuman.Add(Row.Location);
		}
		if (Row.Owner != RTSPlayers::FirstAIPlayer)
		{
			OutOfFirstAI.Add(Row.Location);
		}
	}
}

double RTSNetSmoke::GetNearestDriveSiteHostileCm(const TArray<FVector>& Places, const FVector& From)
{
	double NearestSquared = FMath::Square(10.0 * DriveSiteSafeDistanceCm);
	for (const FVector& Place : Places)
	{
		NearestSquared = FMath::Min(NearestSquared, FVector::DistSquared2D(Place, From));
	}
	return FMath::Sqrt(NearestSquared);
}

int32 RTSNetSmoke::GetSafeDriveSites(const UNavigationSystemV1& NavigationSystem, const TArray<FVector>& Hostiles,
                                     TArray<FVector>& OutSafeSites)
{
	using namespace RTSNetSmokeDriveSitePrivate;
	OutSafeSites.Reset();
	FBox Bounds = NavigationSystem.GetWorldBounds();
	if (not Bounds.IsValid)
	{
		// A map without bounds volumes: the mesh itself says how far it reaches.
		const ANavigationData* const NavigationData = NavigationSystem.GetDefaultNavDataInstance();
		Bounds = NavigationData != nullptr ? NavigationData->GetBounds() : FBox(ForceInit);
	}
	if (not Bounds.IsValid)
	{
		return 0;
	}
	const FVector Size = Bounds.GetSize();
	const double StepCm = FMath::Max3(SiteStepCm, Size.X / MaxSitesPerAxis, Size.Y / MaxSitesPerAxis);
	int32 NumSites = 0;
	// Half a step inside the edge: a site on the edge of the mesh has no room on one side.
	for (double X = Bounds.Min.X + 0.5 * StepCm; X < Bounds.Max.X; X += StepCm)
	{
		for (double Y = Bounds.Min.Y + 0.5 * StepCm; Y < Bounds.Max.Y; Y += StepCm)
		{
			++NumSites;
			// The distance rides along in Z for the sort below; a site's height is found by a trace later.
			const FVector Site(X, Y, GetNearestDriveSiteHostileCm(Hostiles, FVector(X, Y, 0.0)));
			if (Site.Z >= DriveSiteSafeDistanceCm)
			{
				OutSafeSites.Add(Site);
			}
		}
	}
	// Nearest to the hostile units first, and the grid's order among equals: the searches stop at the first
	// place with all the room, which is then ground of the played part of the map and not one of its corners.
	OutSafeSites.StableSort([](const FVector& Left, const FVector& Right) { return Left.Z < Right.Z; });
	for (FVector& Site : OutSafeSites)
	{
		Site.Z = 0.0;
	}
	return NumSites;
}

bool RTSNetSmoke::PlaceHostCameraOnDriveSite(UWorld& World, const FVector& Ground, const double NowSeconds,
                                             const TCHAR* const DriveName)
{
	using namespace RTSNetSmokeDriveSitePrivate;
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	ACameraPawn* const CameraPawn = IsValid(Controller) ? Controller->GetCameraPawn() : nullptr;
	if (not IsValid(CameraPawn))
	{
		// The comparison fails on this line: the host then looks at none of the drive's units.
		UE_LOG(LogRTSNetSmokeDriveSite, Display,
		       TEXT("RTS_NET_SMOKE DRIVESITE host_camera_failed lt=%.3f drive=%s reason=no_camera_pawn"), NowSeconds, DriveName);
		return false;
	}
	const FVector Before = CameraPawn->GetActorLocation();
	// The pawn is moved by as much as the middle of the screen has to move: whether the camera looks at the
	// pawn's own place or at one beside it, the site ends up in the middle of the screen.
	FVector LooksAtBefore = Before;
	const bool bHasLooksAt = FindScreenMiddleOnGround(World, *Controller, LooksAtBefore);
	const FVector NewLocation = bHasLooksAt
		                            ? FVector(Before.X + Ground.X - LooksAtBefore.X, Before.Y + Ground.Y - LooksAtBefore.Y,
		                                      Before.Z + Ground.Z - LooksAtBefore.Z)
		                            : Ground;
	// The pawn's SetActorLocation is what ACPPController::FocusCameraOnStartLocation uses for the start
	// location. The zoom the game chose for the start stays, so as much of the drive is on the host's screen.
	CameraPawn->SetActorLocation(NewLocation);
	FSiteState& State = GetSiteState(World);
	State.CameraGround = Ground;
	State.CameraPawnPlace = NewLocation;
	State.NextCameraSampleSeconds = NowSeconds + CameraSampleEverySeconds;
	State.WorstPawnOffCm = 0.0;
	// A person who plays the battle keeps the camera.
	State.bIsCameraHeld = not FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlay"));
	if (State.bIsCameraHeld)
	{
		SwitchOffHostEdgeScroll(World);
	}
	UE_LOG(LogRTSNetSmokeDriveSite, Display,
	       TEXT("RTS_NET_SMOKE DRIVESITE host_camera_placed lt=%.3f drive=%s ground=(%.0f,%.0f,%.0f) "
		       "pawn_before=(%.0f,%.0f,%.0f) looked_at_before=(%.0f,%.0f,%.0f) had_looks_at=%d moved_cm=%.0f"),
	       NowSeconds, DriveName, Ground.X, Ground.Y, Ground.Z, Before.X, Before.Y, Before.Z, LooksAtBefore.X,
	       LooksAtBefore.Y, LooksAtBefore.Z, bHasLooksAt ? 1 : 0, FVector::Dist2D(Before, NewLocation));
	return true;
}

void RTSNetSmoke::TickDriveSiteCamera(UWorld& World, const double NowSeconds)
{
	using namespace RTSNetSmokeDriveSitePrivate;
	FSiteState& State = GetSiteState(World);
	if (not State.bIsCameraHeld)
	{
		return;
	}
	ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	ACameraPawn* const CameraPawn = IsValid(Controller) ? Controller->GetCameraPawn() : nullptr;
	if (not IsValid(CameraPawn))
	{
		return;
	}
	// The minimap switches the edge scroll back on when a hover or drag on it ends.
	const bool bWasEdgeScrollOff = SwitchOffHostEdgeScroll(World);
	// The pawn and not the middle of the screen: the camera trails its pawn for some frames, a put-back
	// measured on the screen would be made again and again until it has caught up. No trace per frame either.
	const FVector PawnLocation = CameraPawn->GetActorLocation();
	const double PawnOffCm = FVector::Dist2D(PawnLocation, State.CameraPawnPlace);
	State.WorstPawnOffCm = FMath::Max(State.WorstPawnOffCm, PawnOffCm);
	if (PawnOffCm > CameraHoldToleranceCm)
	{
		PutHostCameraBack(*Controller, *CameraPawn, State, NowSeconds, PawnOffCm, TEXT("pawn_moved"), bWasEdgeScrollOff);
	}
	if (NowSeconds < State.NextCameraSampleSeconds || not IsValid(Controller->PlayerCameraManager))
	{
		return;
	}
	State.NextCameraSampleSeconds = NowSeconds + CameraSampleEverySeconds;
	// Where the middle of the host's screen lies on the ground now: the proof that the camera is on the site.
	const FVector TraceStart = Controller->PlayerCameraManager->GetCameraLocation();
	FVector LooksAt = FVector::ZeroVector;
	const bool bHasGround = FindScreenMiddleOnGround(World, *Controller, LooksAt);
	UE_LOG(LogRTSNetSmokeDriveSite, Display,
	       TEXT("RTS_NET_SMOKE DRIVESITE host_camera lt=%.3f has_ground=%d looks_at=(%.0f,%.0f,%.0f) wanted=(%.0f,%.0f,%.0f) "
		       "off_cm=%.0f camera=(%.0f,%.0f,%.0f) put_back=%d worst_pawn_off_cm=%.0f edge_scroll_was_off=%d"),
	       NowSeconds, bHasGround ? 1 : 0, LooksAt.X, LooksAt.Y, LooksAt.Z, State.CameraGround.X, State.CameraGround.Y,
	       State.CameraGround.Z, bHasGround ? FVector::Dist2D(LooksAt, State.CameraGround) : -1.0, TraceStart.X,
	       TraceStart.Y, TraceStart.Z, State.NumCameraPutBacks, State.WorstPawnOffCm, bWasEdgeScrollOff ? 1 : 0);
	// The pawn stood where it was put for the whole second and the screen still shows another place: the
	// pawn's place itself is wrong (it was measured from a screen that trailed a moving pawn). Moved by what
	// the screen is off; the camera has long caught up with a pawn that stood for a second.
	const double ScreenOffCm = bHasGround ? FVector::Dist2D(LooksAt, State.CameraGround) : 0.0;
	if (ScreenOffCm > CameraHoldToleranceCm && State.WorstPawnOffCm <= CameraHoldToleranceCm)
	{
		State.CameraPawnPlace.X += State.CameraGround.X - LooksAt.X;
		State.CameraPawnPlace.Y += State.CameraGround.Y - LooksAt.Y;
		PutHostCameraBack(*Controller, *CameraPawn, State, NowSeconds, ScreenOffCm, TEXT("screen_off"), bWasEdgeScrollOff);
	}
	State.WorstPawnOffCm = 0.0;
}

void RTSNetSmoke::GetSmallDriveFarSites(UWorld& World, UNavigationSystemV1& NavigationSystem,
                                        const FVector* const ViewLocation, TArray<FVector>& OutGrounds)
{
	using namespace RTSNetSmokeDriveSitePrivate;
	OutGrounds.Reset();
	const FSiteState& State = GetSiteState(World);
	if (not State.SmallSite.bIsFound)
	{
		return;
	}
	TArray<FVector> HostileToHuman;
	TArray<FVector> HostileToFirstAI;
	ReadDriveSiteHostiles(World, HostileToHuman, HostileToFirstAI);
	// The first player's units of the drives stand around the site; the units spawned there since are in the
	// list already, the site itself stands for those still to come.
	HostileToFirstAI.Add(State.SmallSite.Anchor);
	HostileToFirstAI.Append(State.FarPlacesTaken);
	if (ViewLocation != nullptr)
	{
		HostileToFirstAI.Add(*ViewLocation);
	}
	TArray<FVector> SafeSites;
	GetSafeDriveSites(NavigationSystem, HostileToFirstAI, SafeSites);
	for (const FVector& Above : SafeSites)
	{
		FVector Ground = FVector::ZeroVector;
		if (OutGrounds.Num() < MaxFarSites && FindSiteAnchor(World, NavigationSystem, Above, Ground))
		{
			OutGrounds.Add(Ground);
		}
	}
}

void RTSNetSmoke::NoteSmallDriveFarPlaceTaken(UWorld& World, const FVector& Place)
{
	RTSNetSmokeDriveSitePrivate::GetSiteState(World).FarPlacesTaken.Add(Place);
}

const RTSNetSmoke::FSmallDriveSite& RTSNetSmoke::GetSmallDriveSite(UWorld& World, UNavigationSystemV1& NavigationSystem,
                                                                  const double NowSeconds)
{
	using namespace RTSNetSmokeDriveSitePrivate;
	FSiteState& State = GetSiteState(World);
	if (not State.bHasSearched)
	{
		State.bHasSearched = true;
		SearchSmallSite(World, NavigationSystem, NowSeconds, State);
	}
	return State.SmallSite;
}

#endif // RTS_WITH_MAP_TESTS
