// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScalePlan.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeDriveSite.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetSmokeScalePlan, Log, All);

namespace RTSNetSmokeScalePlanPrivate
{
	const TCHAR* const SoldiersOption = TEXT("NetSmokeScaleSoldiers=");
	const TCHAR* const VehiclesOption = TEXT("NetSmokeScaleVehicles=");
	const TCHAR* const MarchSecondsOption = TEXT("NetSmokeScaleMarchSeconds=");
	constexpr int32 DefaultSoldiers = 300;
	constexpr int32 DefaultVehicles = 60;
	constexpr int32 MaxSoldiers = 800;
	constexpr int32 MaxVehicles = 160;
	constexpr float DefaultMarchSeconds = 45.f;
	// The first squads are planned as if each had this many soldiers: more than any has, so the first plan
	// never holds more soldiers than were asked for and the rounds after it add what is missing.
	constexpr int32 SoldiersPerSquadForFirstPlan = 10;
	// The fewest soldiers a squad is taken to have when the far block is sized.
	constexpr int32 FewestSoldiersPerSquad = 4;
	// The march starts this long after the plan: after the last round of added squads and their spawns.
	constexpr double MarchAfterStartSeconds = 17.0;
	// One unit in this many belongs to the block nobody looks at.
	constexpr int32 FarOneIn = 4;
	// Spreads the moments of the units' orders evenly over the period whatever their number.
	constexpr double GoldenRatioFraction = 0.6180339887498949;

	// The near block, around the ground under the host's camera: vehicles on the side of negative Y, squads on
	// the other, each part this far from the middle. From 5500 cm up with a view of 90 degrees the client's
	// screen is 11000 cm wide (Y) and 6200 high (X); the cone the host tests reaches further (to the screen's
	// corners and a margin), so every unit of the block counts as on the client's screen.
	constexpr float PartOffsetYCm = 3000.f;
	const FVector2D NearVehiclePartHalfSize(3200.0, 2400.0);
	const FVector2D NearSquadPartHalfSize(3150.0, 2450.0);
	const FVector2D FarVehiclePartHalfSize(2000.0, 1200.0);
	const FVector2D FarSquadPartHalfSize(1750.0, 1050.0);
	constexpr float FarPartOffsetYCm = 1800.f;
	constexpr float VehicleSpacingCm = 800.f;
	constexpr float SquadSpacingCm = 700.f;
	constexpr float SpotToleranceCm = 200.f;
	const FVector SpotSearchExtent(400.f, 400.f, 2000.f);
	constexpr float GroundTraceHalfHeightCm = 100000.f;

	void SplitFightLines(FRTSNetSmokeScalePlan::FPart& First, FRTSNetSmokeScalePlan::FPart& Second)
	{
		Second = First;
		First.Spots.Sort([](const FVector& Left, const FVector& Right)
		{
			return Left.X < Right.X;
		});
		const int32 Count = (First.Spots.Num() + 1) / 2;
		Second.Spots.Reset();
		for (int32 Index = First.Spots.Num() - 1; Index >= Count; --Index)
		{
			Second.Spots.Add(First.Spots[Index]);
		}
		First.Spots.SetNum(Count);
		Second.NumTaken = 0;
	}

	/** Fills the part with the places of a grid over it that lie on the navigation mesh, nearest to its middle first. */
	void FindSpots(UNavigationSystemV1& NavigationSystem, const FVector& Middle, const FVector2D& HalfSize,
	               const float SpacingCm, FRTSNetSmokeScalePlan::FPart& OutPart)
	{
		OutPart.Middle = Middle;
		OutPart.HalfSize = HalfSize;
		OutPart.Spots.Reset();
		OutPart.NumTaken = 0;
		for (double OffsetX = -HalfSize.X; OffsetX <= HalfSize.X; OffsetX += SpacingCm)
		{
			for (double OffsetY = -HalfSize.Y; OffsetY <= HalfSize.Y; OffsetY += SpacingCm)
			{
				const FVector Wanted = Middle + FVector(OffsetX, OffsetY, 0.0);
				FNavLocation NavigationLocation;
				if (NavigationSystem.ProjectPointToNavigation(Wanted, NavigationLocation, SpotSearchExtent)
					&& FVector::Dist2D(NavigationLocation.Location, Wanted) <= SpotToleranceCm)
				{
					OutPart.Spots.Add(NavigationLocation.Location);
				}
			}
		}
		OutPart.Spots.Sort([&Middle](const FVector& Left, const FVector& Right)
		{
			return FVector::DistSquared2D(Left, Middle) < FVector::DistSquared2D(Right, Middle);
		});
	}

	// A site has room when it holds this share of each kind of unit wanted there.
	constexpr double MinShareOfUnitsWanted = 0.9;
	// The host's camera is left where the game put it: to compare with the runs before the camera was placed.
	const TCHAR* const HostCameraStaysOption = TEXT("NetSmokeScaleHostCameraStays");

	/** One place a block could stand, with what was found there. */
	struct FSite
	{
		FVector Middle = FVector::ZeroVector;
		FRTSNetSmokeScalePlan::FPart Vehicles;
		FRTSNetSmokeScalePlan::FPart Squads;
		// To the nearest unit of another player that can fight.
		double HostileCm = 0.0;
		double Score = -1.0;
		bool bHasRoom = false;
		bool bIsSafe = false;
	};

	/**
	 * @brief Looks at one place: the ground under it, the free spots of the two parts and the nearest enemy.
	 * The score puts room for the units first, then being out of reach, then more spots, then further away.
	 * @return False without ground there.
	 */
	bool ReadSite(const UWorld& World, UNavigationSystemV1& NavigationSystem, const FVector& Above,
	              const float PartOffsetCm, const FVector2D& VehicleHalfSize, const FVector2D& SquadHalfSize,
	              const int32 NumVehiclesWanted, const int32 NumSquadsWanted, const TArray<FVector>& Hostiles,
	              FSite& OutSite)
	{
		FHitResult GroundHit;
		if (not World.LineTraceSingleByChannel(GroundHit, FVector(Above.X, Above.Y, GroundTraceHalfHeightCm),
		                                       FVector(Above.X, Above.Y, -GroundTraceHalfHeightCm), ECC_Visibility))
		{
			return false;
		}
		OutSite.Middle = GroundHit.Location;
		FindSpots(NavigationSystem, GroundHit.Location - FVector(0.f, PartOffsetCm, 0.f), VehicleHalfSize, VehicleSpacingCm,
		          OutSite.Vehicles);
		FindSpots(NavigationSystem, GroundHit.Location + FVector(0.f, PartOffsetCm, 0.f), SquadHalfSize, SquadSpacingCm,
		          OutSite.Squads);
		const int32 NumVehicles = FMath::Min(OutSite.Vehicles.Spots.Num(), NumVehiclesWanted);
		const int32 NumSquads = FMath::Min(OutSite.Squads.Spots.Num(), NumSquadsWanted);
		OutSite.HostileCm = RTSNetSmoke::GetNearestDriveSiteHostileCm(Hostiles, GroundHit.Location);
		OutSite.bHasRoom = NumVehicles >= MinShareOfUnitsWanted * NumVehiclesWanted
			&& NumSquads >= MinShareOfUnitsWanted * NumSquadsWanted;
		OutSite.bIsSafe = OutSite.HostileCm >= RTSNetSmoke::DriveSiteSafeDistanceCm;
		OutSite.Score = (OutSite.bHasRoom ? 2.0e9 : 0.0) + (OutSite.bIsSafe ? 1.0e9 : 0.0)
			+ 1.0e5 * (NumVehicles + NumSquads);
		return true;
	}

	/**
	 * @brief The first of the places with a spot for every unit wanted; without one the best of them: room for
	 * the share of units that is enough first, then more spots. The places come in a fixed order (nearest to
	 * the hostile units first), so the same map gives the same site.
	 * @return How many places had ground; OutBest.Score stays negative when none had.
	 */
	int32 FindBestSite(const UWorld& World, UNavigationSystemV1& NavigationSystem, const TArray<FVector>& Places,
	                   const float PartOffsetCm, const FVector2D& VehicleHalfSize, const FVector2D& SquadHalfSize,
	                   const int32 NumVehiclesWanted, const int32 NumSquadsWanted, const TArray<FVector>& Hostiles,
	                   FSite& OutBest)
	{
		int32 NumSitesRead = 0;
		for (const FVector& Above : Places)
		{
			FSite Site;
			if (not ReadSite(World, NavigationSystem, Above, PartOffsetCm, VehicleHalfSize, SquadHalfSize,
			                 NumVehiclesWanted, NumSquadsWanted, Hostiles, Site))
			{
				continue;
			}
			++NumSitesRead;
			const bool bIsAllWanted = Site.Vehicles.Spots.Num() >= NumVehiclesWanted
				&& Site.Squads.Spots.Num() >= NumSquadsWanted;
			if (Site.Score > OutBest.Score)
			{
				OutBest = MoveTemp(Site);
			}
			if (bIsAllWanted)
			{
				break;
			}
		}
		return NumSitesRead;
	}
}

bool FRTSNetSmokeScalePlan::PlanUnit(const ARTSAsyncSpawner& Spawner, FPart& Part, const FTrainingOption& Option,
                                     const int32 OwningPlayer, const bool bIsVehicle, const bool bIsFar)
{
	if (not Part.Spots.IsValidIndex(Part.NumTaken) || not Spawner.GetHasClassForTrainingOption(Option))
	{
		return false;
	}
	FRTSNetSmokeScaleUnit& Unit = Units->AddDefaulted_GetRef();
	Unit.Option = Option;
	Unit.Spot = Part.Spots[Part.NumTaken++];
	Unit.AreaMiddle = Part.Middle;
	Unit.AreaHalfSize = Part.HalfSize;
	Unit.OwningPlayer = OwningPlayer;
	Unit.bIsVehicle = bIsVehicle;
	Unit.bIsFar = bIsFar;
	// Its own moment within the period, the same whenever it was planned.
	const int32 Index = Units->Num() - 1;
	Unit.NextOrderSeconds = MarchStartSeconds
		+ OrderPeriodSeconds * FMath::Frac(Index * RTSNetSmokeScalePlanPrivate::GoldenRatioFraction);
	return true;
}

int32 FRTSNetSmokeScalePlan::PlanVehicles(const ARTSAsyncSpawner& Spawner, const int32 NumWanted)
{
	using namespace RTSNetSmokeScalePlanPrivate;
	const ETankSubtype NearTanks[] = {ETankSubtype::Tank_PzIV_H, ETankSubtype::Tank_Puma, ETankSubtype::Tank_PzII_Luchs,
		ETankSubtype::Tank_PantherD};
	const ETankSubtype FarTanks[] = {ETankSubtype::Tank_T34_76, ETankSubtype::Tank_T26};
	int32 NumPlanned = 0;
	for (int32 Index = 0; Index < NumWanted; ++Index)
	{
		const bool bIsFar = bFight ? Index % 2 != 0 : Index % FarOneIn == FarOneIn - 1;
		const ETankSubtype Subtype = bIsFar ? FarTanks[Index % UE_ARRAY_COUNT(FarTanks)]
			                             : NearTanks[Index % UE_ARRAY_COUNT(NearTanks)];
		const FTrainingOption Option(EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype));
		NumPlanned += PlanUnit(Spawner, bIsFar ? FarVehicles : NearVehicles, Option,
		                       bIsFar ? RTSPlayers::FirstAIPlayer : RTSPlayers::HumanPlayer, true, bIsFar) ? 1 : 0;
	}
	return NumPlanned;
}

int32 FRTSNetSmokeScalePlan::PlanSquads(const ARTSAsyncSpawner& Spawner, const int32 NumWanted)
{
	using namespace RTSNetSmokeScalePlanPrivate;
	const ESquadSubtype NearSubtypes[] = {ESquadSubtype::Squad_Ger_JagerTruppKar98k, ESquadSubtype::Squad_Ger_LMGSquad};
	int32 NumPlanned = 0;
	for (int32 Index = 0; Index < NumWanted; ++Index)
	{
		// Counted over every squad ever planned, so the rounds keep the share of the far block.
		const int32 SquadNumber = NumSquadsPlanned + Index;
		const bool bIsFar = bFight ? SquadNumber % 2 != 0 : SquadNumber % FarOneIn == FarOneIn - 1;
		const ESquadSubtype Subtype = bIsFar ? ESquadSubtype::Squad_Rus_Mosin
			                              : NearSubtypes[SquadNumber % UE_ARRAY_COUNT(NearSubtypes)];
		const FTrainingOption Option(EAllUnitType::UNType_Squad, static_cast<uint8>(Subtype));
		NumPlanned += PlanUnit(Spawner, bIsFar ? FarSquads : NearSquads, Option,
		                       bIsFar ? RTSPlayers::FirstAIPlayer : RTSPlayers::HumanPlayer, false, bIsFar) ? 1 : 0;
	}
	NumSquadsPlanned += NumWanted;
	return NumPlanned;
}

bool FRTSNetSmokeScalePlan::Make(UWorld& World, const ACPPController& Controller,
                                 UNavigationSystemV1& NavigationSystem, const ARTSAsyncSpawner& Spawner,
                                 const double NowSeconds, const TCHAR*& OutFailReason)
{
	using namespace RTSNetSmokeScalePlanPrivate;
	int32 SoldiersAsked = DefaultSoldiers;
	int32 VehiclesAsked = DefaultVehicles;
	float MarchSeconds = DefaultMarchSeconds;
	FParse::Value(FCommandLine::Get(), SoldiersOption, SoldiersAsked);
	FParse::Value(FCommandLine::Get(), VehiclesOption, VehiclesAsked);
	FParse::Value(FCommandLine::Get(), MarchSecondsOption, MarchSeconds);
	SoldiersWanted = FMath::Clamp(SoldiersAsked, 0, MaxSoldiers);
	VehiclesWanted = FMath::Clamp(VehiclesAsked, 0, MaxVehicles);
	StartSeconds = NowSeconds;
	MarchStartSeconds = NowSeconds + MarchAfterStartSeconds;
	MarchEndSeconds = MarchStartSeconds + FMath::Max(static_cast<double>(MarchSeconds), 0.0);
	NumSquadsPlanned = 0;
	Units = MakeShared<TArray<FRTSNetSmokeScaleUnit>>();
	TArray<FVector> HostileToNear;
	TArray<FVector> HostileToFar;
	RTSNetSmoke::ReadDriveSiteHostiles(World, HostileToNear, HostileToFar);
	if (bFight)
	{
		HostileToNear.Append(HostileToFar);
	}
	// Each block is looked for with room for the most squads the rounds can come to.
	const int32 MostSquads = FMath::DivideAndRoundUp(SoldiersWanted, FewestSoldiersPerSquad);
	const int32 FarVehiclesWanted = bFight ? 0 : VehiclesWanted / FarOneIn;
	const int32 FarSquadsWanted = bFight ? 0 : FMath::DivideAndRoundUp(MostSquads, FarOneIn);
	// Only places out of reach of the hostile units are looked at, over the whole map: where the game put the
	// host's camera does not matter.
	const double SearchStartSeconds = FPlatformTime::Seconds();
	TArray<FVector> SafeNearSites;
	const int32 NumSitesOfMap = RTSNetSmoke::GetSafeDriveSites(NavigationSystem, HostileToNear, SafeNearSites);
	FSite Near;
	const int32 NumNearSitesRead = FindBestSite(World, NavigationSystem, SafeNearSites, PartOffsetYCm,
	                                            NearVehiclePartHalfSize, NearSquadPartHalfSize,
	                                            VehiclesWanted - FarVehiclesWanted, MostSquads - FarSquadsWanted,
	                                            HostileToNear, Near);
	if (NumNearSitesRead == 0 || not Near.bHasRoom)
	{
		// The drive fails rather than march within reach of guns or with units missing.
		UE_LOG(LogRTSNetSmokeScalePlan, Display,
		       TEXT("RTS_NET_SMOKE SCALEDRIVE no_site lt=%.3f sites_of_map=%d safe_sites=%d with_ground=%d "
			       "best_vehicle_spots=%d best_squad_spots=%d safe_cm=%.0f hostile_units=%d"),
		       NowSeconds, NumSitesOfMap, SafeNearSites.Num(), NumNearSitesRead, Near.Vehicles.Spots.Num(),
		       Near.Squads.Spots.Num(), RTSNetSmoke::DriveSiteSafeDistanceCm, HostileToNear.Num());
		OutFailReason = SafeNearSites.IsEmpty()
			                ? TEXT("no_place_of_the_map_is_out_of_reach_of_the_hostile_units")
			                : TEXT("no_safe_place_of_the_map_has_room_for_the_near_block");
		return false;
	}
	const FVector Anchor = Near.Middle;
	NearVehicles = MoveTemp(Near.Vehicles);
	NearSquads = MoveTemp(Near.Squads);
	// The far block must not be near the near block either: its units are the near block's enemies.
	HostileToFar.Add(Anchor);
	TArray<FVector> SafeFarSites;
	RTSNetSmoke::GetSafeDriveSites(NavigationSystem, HostileToFar, SafeFarSites);
	FSite Far;
	const int32 NumFarSitesRead = FindBestSite(World, NavigationSystem, SafeFarSites, FarPartOffsetYCm,
	                                           FarVehiclePartHalfSize, FarSquadPartHalfSize, FarVehiclesWanted,
	                                           FarSquadsWanted, HostileToFar, Far);
	const bool bHasFarBlock = NumFarSitesRead > 0 && Far.bHasRoom;
	const double SearchMilliseconds = (FPlatformTime::Seconds() - SearchStartSeconds) * 1000.0;
	if (not bHasFarBlock && FarVehiclesWanted + FarSquadsWanted > 0)
	{
		UE_LOG(LogRTSNetSmokeScalePlan, Display,
		       TEXT("RTS_NET_SMOKE SCALEDRIVE no_site lt=%.3f block=far safe_sites=%d with_ground=%d best_vehicle_spots=%d "
			       "best_squad_spots=%d safe_cm=%.0f search_ms=%.1f"),
		       NowSeconds, SafeFarSites.Num(), NumFarSitesRead, Far.Vehicles.Spots.Num(), Far.Squads.Spots.Num(),
		       RTSNetSmoke::DriveSiteSafeDistanceCm, SearchMilliseconds);
		OutFailReason = TEXT("no_safe_place_of_the_map_has_room_for_the_far_block");
		return false;
	}
	if (bHasFarBlock)
	{
		FarVehicles = MoveTemp(Far.Vehicles);
		FarSquads = MoveTemp(Far.Squads);
	}
	// The host looks at the near block, as the client does: a host that looks elsewhere moves the block's
	// soldiers in steps, and how many of them it steps would hang on where the game put its camera.
	const bool bCameraStays = FParse::Param(FCommandLine::Get(), HostCameraStaysOption);
	const bool bIsCameraPlaced = not bCameraStays
		&& RTSNetSmoke::PlaceHostCameraOnDriveSite(World, Anchor, NowSeconds, TEXT("scale"));
	if (bCameraStays)
	{
		// Said, so that the comparison does not take the missing placement for a failure.
		UE_LOG(LogRTSNetSmokeScalePlan, Display, TEXT("RTS_NET_SMOKE DRIVESITE host_camera_stays lt=%.3f drive=scale"),
		       NowSeconds);
	}
	if (bFight)
	{
		SplitFightLines(NearVehicles, FarVehicles);
		SplitFightLines(NearSquads, FarSquads);
	}
	const int32 NumVehicles = PlanVehicles(Spawner, VehiclesWanted);
	const int32 NumSquads = PlanSquads(Spawner, FMath::DivideAndRoundUp(SoldiersWanted, SoldiersPerSquadForFirstPlan));
	UE_LOG(LogRTSNetSmokeScalePlan, Display,
	       TEXT("RTS_NET_SMOKE SCALEDRIVE started lt=%.3f anchor=(%.0f,%.0f,%.0f) soldiers_wanted=%d vehicles_wanted=%d "
		       "vehicles_planned=%d squads_planned=%d near_vehicle_spots=%d near_squad_spots=%d has_far_block=%d "
		       "far=(%.0f,%.0f,%.0f) far_vehicle_spots=%d far_squad_spots=%d march_start=%.3f march_end=%.3f "
		       "order_period=%.1f sites_of_map=%d near_safe_sites=%d near_sites_read=%d near_has_room=%d "
		       "near_hostile_cm=%.0f far_safe_sites=%d far_has_room=%d far_hostile_cm=%.0f safe_cm=%.0f hostile_units=%d "
		       "host_camera_placed=%d search_ms=%.1f"),
	       NowSeconds, Anchor.X, Anchor.Y, Anchor.Z, SoldiersWanted, VehiclesWanted, NumVehicles, NumSquads,
	       NearVehicles.Spots.Num(), NearSquads.Spots.Num(), bHasFarBlock ? 1 : 0, FarVehicles.Middle.X,
	       FarVehicles.Middle.Y, FarVehicles.Middle.Z, FarVehicles.Spots.Num(), FarSquads.Spots.Num(), MarchStartSeconds,
	       MarchEndSeconds, OrderPeriodSeconds, NumSitesOfMap, SafeNearSites.Num(), NumNearSitesRead,
	       Near.bHasRoom ? 1 : 0, Near.HostileCm, SafeFarSites.Num(), Far.bHasRoom ? 1 : 0, Far.HostileCm,
	       RTSNetSmoke::DriveSiteSafeDistanceCm, HostileToNear.Num(), bIsCameraPlaced ? 1 : 0, SearchMilliseconds);
	if (Units->Num() == 0)
	{
		OutFailReason = TEXT("no_unit_could_be_planned");
		return false;
	}
	return true;
}

void FRTSNetSmokeScalePlan::TopUpSquads(const ARTSAsyncSpawner& Spawner, const int32 Round, const double NowSeconds)
{
	int32 NumSoldiers = 0;
	int32 NumSquads = 0;
	int32 NumSquadsUnderWay = 0;
	for (const FRTSNetSmokeScaleUnit& Unit : *Units)
	{
		if (Unit.bIsVehicle)
		{
			continue;
		}
		const ASquadController* const Squad = Cast<ASquadController>(Unit.Actor.Get());
		if (not IsValid(Squad))
		{
			// Asked for and not standing yet: counted below as if it had as many soldiers as the others.
			NumSquadsUnderWay += Unit.bWasSpawned ? 0 : 1;
			continue;
		}
		int32 NumOfSquad = 0;
		for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			NumOfSquad += IsValid(Soldier) ? 1 : 0;
		}
		NumSoldiers += NumOfSquad;
		NumSquads += NumOfSquad > 0 ? 1 : 0;
	}
	int32 NumAdded = 0;
	if (NumSquads > 0 && NumSoldiers < SoldiersWanted)
	{
		const double SoldiersPerSquad = static_cast<double>(NumSoldiers) / NumSquads;
		const double Missing = SoldiersWanted - NumSoldiers - NumSquadsUnderWay * SoldiersPerSquad;
		NumAdded = PlanSquads(Spawner, FMath::Max(FMath::RoundToInt32(Missing / SoldiersPerSquad), 0));
	}
	UE_LOG(LogRTSNetSmokeScalePlan, Display,
	       TEXT("RTS_NET_SMOKE SCALEDRIVE top_up lt=%.3f round=%d soldiers=%d squads=%d under_way=%d wanted=%d added=%d"),
	       NowSeconds, Round, NumSoldiers, NumSquads, NumSquadsUnderWay, SoldiersWanted, NumAdded);
}

#endif // RTS_WITH_MAP_TESTS
