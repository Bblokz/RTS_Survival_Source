// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinCourtProbe.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "AIController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavMesh/RecastNavMeshGenerator.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Convoy/SurrenderingCargoTruck/SurrenderingCargoTruck.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeClientTracks.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinCourtProbe, Log, All);

namespace RuinCourtProbePrivate
{
	constexpr double PlaceSeconds = 4.;
	// After many falls the navigation in a gap is built late: ask again until then.
	constexpr double LastPlaceSeconds = 40.;
	constexpr double PlaceAgainSeconds = 2.;
	constexpr double OrderSeconds = 3.;
	// The match ends 45 s after the last return.
	constexpr double LongestSeconds = 34.;
	constexpr double LineSeconds = 2.;
	// The vehicle is sent this far straight ahead, through the gap.
	constexpr double DriveDistance = 1200.;
	// So far behind the gap the goal lies, the deepest that fits: most courts are only 10 to 15 m wide.
	constexpr double GoalDepths[] = {600., 450., 300.};
	constexpr double MinShortGoalDepth = 100.;
	constexpr double ShortStreetDistance = 450.;
	constexpr double ArrivedDistance = 300.;
	constexpr double PlacementTolerance = 150.;
	constexpr double GuestPlacementGrace = 10.;
	constexpr double PlacementLift = 50.;
	constexpr int32 NotChecked = -1;
	const FVector ProjectExtent(100., 100., 400.);

	struct FCourtRoute
	{
		FVector Street = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		bool bFound = false;
	};

	struct FTankCourtNavigation
	{
		const ANavigationData* Data = nullptr;
		const AAIController* Controller = nullptr;
		FSharedConstNavQueryFilter Filter;
	};

	int32 GetWantedLeaves()
	{
		int32 Leaves = 0;
		FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallLeaves="), Leaves);
		return Leaves;
	}

	/** @return Whether this is a fighting tank. Headquarters, trucks and harvesters are tanks by class too. */
	bool GetIsRealTank(const ATankMaster& Tank, const URTSComponent& Unit)
	{
		const bool bIsTruck = Tank.IsA<ANomadicVehicle>() || Tank.IsA<ASurrenderingCargoTruck>();
		const bool bHarvests = Tank.FindComponentByClass<UHarvester>() != nullptr
			|| FStrategicAIHelpers::GetIsHarvesterUnit(Unit.GetUnitType(), Unit.GetUnitSubType());
		return Unit.GetUnitType() == EAllUnitType::UNType_Tank && not bIsTruck && not bHarvests;
	}

	bool IsInCourt(const URuinFallSubsystem::FOpenedCourt& Court, const FVector& Point)
	{
		return Court.Blocks.ContainsByPredicate([&Point](const FBox& Block) { return Block.IsInsideXY(Point); });
	}

	bool ClipGoalDepth(const double Start, const double Direction, const double MinSide, const double MaxSide,
		double& MinDepth, double& MaxDepth)
	{
		if (FMath::IsNearlyZero(Direction))
		{
			return MinSide < Start && Start < MaxSide;
		}
		const double Near = (MinSide - Start) / Direction;
		const double Far = (MaxSide - Start) / Direction;
		MinDepth = FMath::Max(MinDepth, FMath::Min(Near, Far));
		MaxDepth = FMath::Min(MaxDepth, FMath::Max(Near, Far));
		return MinDepth < MaxDepth;
	}

	double FindShortGoalDepth(const URuinFallSubsystem::FOpenedCourt& Court)
	{
		double BestWidth = 0.;
		double BestDepth = 0.;
		for (const FBox& Block : Court.Blocks)
		{
			double First = MinShortGoalDepth;
			double Last = GoalDepths[UE_ARRAY_COUNT(GoalDepths) - 1];
			if (not ClipGoalDepth(Court.Gap.X, Court.Inward.X, Block.Min.X, Block.Max.X, First, Last)
				|| not ClipGoalDepth(Court.Gap.Y, Court.Inward.Y, Block.Min.Y, Block.Max.Y, First, Last)
				|| Last - First <= BestWidth)
			{
				continue;
			}
			BestWidth = Last - First;
			BestDepth = (First + Last) * 0.5;
		}
		return BestDepth;
	}

	FString DescribeTile(const ANavigationData* Data, const FVector& Point)
	{
		const ARecastNavMesh* const Recast = Cast<ARecastNavMesh>(Data);
		int32 X = 0;
		int32 Y = 0;
		if (Recast == nullptr || Recast->GetGenerator() == nullptr || not Recast->GetNavMeshTileXY(Point, X, Y))
		{
			return TEXT("unknown");
		}
		// Recast builds all layers at a tile's XY. This reports pending or running work on this mesh.
		const auto* const Generator = static_cast<const FRecastNavMeshGenerator*>(Recast->GetGenerator());
		const bool bWaiting = Generator->HasDirtyTiles(FBox(Point, Point));
		return FString::Printf(TEXT("%d,%d:%s"), X, Y, bWaiting ? TEXT("waiting") : TEXT("idle"));
	}

	FTankCourtNavigation GetTankNavigation(const UNavigationSystemV1* Navigation, const ATankMaster* Tank, const FVector& Place)
	{
		FTankCourtNavigation Result;
		if (Navigation == nullptr || Tank == nullptr || not Tank->GetNavAgentPropertiesRef().IsValid())
		{
			return Result;
		}
		Result.Controller = Cast<AAIController>(Tank->GetController());
		if (Result.Controller == nullptr)
		{
			return Result;
		}
		Result.Data = Navigation->GetNavDataForProps(Tank->GetNavAgentPropertiesRef(), Place);
		if (Result.Data != nullptr)
		{
			Result.Filter = UNavigationQueryFilter::GetQueryFilter(*Result.Data, Result.Controller,
				Result.Controller->GetDefaultNavigationFilterClass());
			if (not Result.Filter.IsValid())
			{
				Result.Filter = Result.Data->GetDefaultQueryFilter();
			}
		}
		return Result;
	}

	int32 Project(const ANavigationData* Data, const FVector& Point, FNavLocation& Out,
		const FSharedConstNavQueryFilter& Filter = nullptr)
	{
		return Data != nullptr ? int32(Data->ProjectPoint(Point, Out, ProjectExtent, Filter)) : NotChecked;
	}

	void CheckPath(UNavigationSystemV1& Navigation, const FTankCourtNavigation& TankNav,
		const FVector& Street, const FVector& Goal, int32& OutFullPath, int32& OutDirect)
	{
		FPathFindingQuery Query(TankNav.Controller, *TankNav.Data, Street, Goal, TankNav.Filter);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Result = Navigation.FindPathSync(Query);
		OutFullPath = Result.IsSuccessful() && Result.Path.IsValid() && Result.Path->IsValid() && not Result.Path->IsPartial();
		FVector Hit = Goal;
		OutDirect = not TankNav.Data->Raycast(Street, Goal, Hit, TankNav.Filter, TankNav.Controller);
	}

	void InspectDepth(UNavigationSystemV1* Navigation, const ANavigationData* DefaultNav,
		const FTankCourtNavigation& TankNav, const URuinFallSubsystem::FOpenedCourt& Court,
		const double Depth, const bool bShortRoute, FCourtRoute& Route, TArray<FString>& Lines)
	{
		const FVector Goal = Court.Gap + Court.Inward * Depth;
		const double Distance = bShortRoute ? Depth + ShortStreetDistance : DriveDistance;
		const FVector Street = Goal - Court.Inward * Distance;
		const bool bGoalInCourt = IsInCourt(Court, Goal);
		FNavLocation Unused;
		const int32 DefaultGoal = Project(DefaultNav, Goal, Unused);
		const int32 DefaultStreet = Project(DefaultNav, Street, Unused);
		FNavLocation TankGoal;
		FNavLocation TankStreet;
		const int32 GoalFree = Project(TankNav.Data, Goal, TankGoal, TankNav.Filter);
		const int32 StreetFree = Project(TankNav.Data, Street, TankStreet, TankNav.Filter);
		const int32 Inside = GoalFree == 1 ? int32(IsInCourt(Court, TankGoal.Location)) : NotChecked;
		const int32 Outside = StreetFree == 1 ? int32(not IsInCourt(Court, TankStreet.Location)) : NotChecked;
		int32 FullPath = NotChecked;
		int32 Direct = NotChecked;
		if (Navigation != nullptr && GoalFree == 1 && StreetFree == 1)
		{
			CheckPath(*Navigation, TankNav, TankStreet.Location, TankGoal.Location, FullPath, Direct);
		}
		// A path with a bend counts too: the vehicle finds its way in by itself.
		const bool bCanPlace = bGoalInCourt && Inside == 1 && Outside == 1 && FullPath == 1;
		if (bCanPlace && not Route.bFound)
		{
			Route = {TankStreet.Location, TankGoal.Location, true};
		}
		const FString ProjectedGoal = GoalFree == 1 ? TankGoal.Location.ToCompactString() : TEXT("-");
		const FString ProjectedStreet = StreetFree == 1 ? TankStreet.Location.ToCompactString() : TEXT("-");
		Lines.Add(FString::Printf(TEXT("depth=%.0f short=%d goal=%s street=%s goal_in_court=%d default_goal=%d default_street=%d legacy_ok=%d "
			"tank_goal=%d tank_street=%d projected_goal_inside=%d projected_street_outside=%d full_path=%d direct=%d can_place=%d "
			"default_goal_tile=%s default_street_tile=%s tank_goal_tile=%s tank_street_tile=%s projected_goal=%s projected_street=%s"),
			Depth, bShortRoute, *Goal.ToCompactString(), *Street.ToCompactString(), bGoalInCourt, DefaultGoal, DefaultStreet,
			bShortRoute ? NotChecked : int32(bGoalInCourt && DefaultGoal == 1 && DefaultStreet == 1),
			GoalFree, StreetFree, Inside, Outside, FullPath, Direct, bCanPlace,
			*DescribeTile(DefaultNav, Goal), *DescribeTile(DefaultNav, Street),
			*DescribeTile(TankNav.Data, Goal), *DescribeTile(TankNav.Data, Street), *ProjectedGoal, *ProjectedStreet));
	}

	FCourtRoute InspectCourt(UNavigationSystemV1* Navigation, const URuinFallSubsystem::FOpenedCourt& Court,
		const ATankMaster* Tank, TArray<FString>& Lines)
	{
		const ANavigationData* const DefaultNav = Navigation != nullptr
			? Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
		const FTankCourtNavigation TankNav = GetTankNavigation(Navigation, Tank, Court.Gap);
		Lines.Add(FString::Printf(TEXT("inward=%s blocks=%d default_mesh=%s tank_mesh=%s "
			"default_gap_tile=%s tank_gap_tile=%s world_tasks=%d"),
			*Court.Inward.ToCompactString(), Court.Blocks.Num(), *GetNameSafe(DefaultNav), *GetNameSafe(TankNav.Data),
			*DescribeTile(DefaultNav, Court.Gap), *DescribeTile(TankNav.Data, Court.Gap),
			Navigation != nullptr ? Navigation->GetNumRemainingBuildTasks() : NotChecked));
		FCourtRoute Route;
		for (const double Depth : GoalDepths)
		{
			InspectDepth(Navigation, DefaultNav, TankNav, Court, Depth, false, Route, Lines);
		}
		const double ShortDepth = FindShortGoalDepth(Court);
		if (not Route.bFound && ShortDepth > 0.)
		{
			InspectDepth(Navigation, DefaultNav, TankNav, Court, ShortDepth, true, Route, Lines);
		}
		return Route;
	}

	bool GetIsDugIn(const ATankMaster& Tank)
	{
		const UDigInComponent* const DigIn = Tank.FindComponentByClass<UDigInComponent>();
		return IsValid(DigIn) && DigIn->GetIsDiggingInOrDugIn();
	}
}

void ARuinCourtProbeLink::ClientLogCourtSample_Implementation(const TArray<FString>& Lines)
{
	if (GetNetMode() != NM_Client || RuinCourtProbePrivate::GetWantedLeaves() <= 0)
	{
		return;
	}
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const TCHAR* const LocalNav = Navigation != nullptr ? TEXT("present") : TEXT("unavailable");
	for (const FString& Line : Lines)
	{
		UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT guest source=host local_nav=%s %s"), LocalNav, *Line);
	}
}

void ARuinCourtProbeLink::ClientPrepareDrive_Implementation(const uint64 TankId, const FVector& Place, const FVector& Goal)
{
	if (GetNetMode() != NM_Client)
	{
		return;
	}
	if (URuinCourtProbe* const Probe = GetWorld()->GetSubsystem<URuinCourtProbe>())
	{
		Probe->PrepareGuestDrive(TankId, Place, Goal);
	}
}

bool URuinCourtProbe::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return World != nullptr && World->IsGameWorld() && RuinCourtProbePrivate::GetWantedLeaves() > 0;
}

TStatId URuinCourtProbe::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URuinCourtProbe, STATGROUP_Tickables);
}

double URuinCourtProbe::GetSecondsBack(const float DeltaTime)
{
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	const bool bIsBack = Match != nullptr && Match->Resume.IsValid() && Match->Resume->Host.Phase == ERTSReturnPhase::Running
		&& int32(Match->Resume->Host.Generation) > RuinCourtProbePrivate::GetWantedLeaves();
	if (not bIsBack)
	{
		M_SecondsBack = -1.;
		return M_SecondsBack;
	}
	M_SecondsBack = M_SecondsBack < 0. ? 0. : M_SecondsBack + DeltaTime;
	return M_SecondsBack;
}

TArray<ATankMaster*> URuinCourtProbe::FindGuestTanks() const
{
	TArray<ATankMaster*> Tanks;
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		const URTSComponent* const Unit = It->FindComponentByClass<URTSComponent>();
		const bool bIsGuests = IsValid(Unit) && Unit->GetOwningPlayer() == FRTSMatchSlots::Guest && It->IsUnitAlive();
		if (bIsGuests && RuinCourtProbePrivate::GetIsRealTank(**It, *Unit))
		{
			Tanks.Add(*It);
		}
	}
	return Tanks;
}

void URuinCourtProbe::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bM_IsDone || GetSecondsBack(DeltaTime) < 0.)
	{
		return;
	}
	if (GetWorld()->GetNetMode() == NM_Client)
	{
		StepGuest();
		return;
	}
	StepHost();
}

void URuinCourtProbe::StepHost()
{
	if (bM_HasActed)
	{
		WatchDrive();
		return;
	}
	if (M_SecondsBack < FMath::Max(RuinCourtProbePrivate::PlaceSeconds, M_NextLine))
	{
		return;
	}
	M_NextLine = M_SecondsBack + RuinCourtProbePrivate::PlaceAgainSeconds;
	ARuinCourtProbeLink* const GuestLink = GetOrCreateGuestLink();
	TArray<ATankMaster*> Tanks = FindGuestTanks();
	Tanks.RemoveAll([](const ATankMaster* const Tank) { return RuinCourtProbePrivate::GetIsDugIn(*Tank); });
	InspectCourts(Tanks.IsEmpty() ? nullptr : Tanks[0], GuestLink);
	if (not bM_HasActed && M_SecondsBack > RuinCourtProbePrivate::LastPlaceSeconds)
	{
		bM_IsDone = true;
		const URuinFallSubsystem* const Falls = GetWorld()->GetSubsystem<URuinFallSubsystem>();
		UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT none vehicles=%d courts=%d"), Tanks.Num(),
		       Falls != nullptr ? Falls->GetOpenedCourts().Num() : 0);
	}
}

ARuinCourtProbeLink* URuinCourtProbe::GetOrCreateGuestLink()
{
	ACPPController* const Guest = FRTSPlayerStates::GetControllerOfPlayer(this, FRTSMatchSlots::Guest);
	if (not IsValid(Guest) || Guest->GetNetConnection() == nullptr)
	{
		return nullptr;
	}
	if (ARuinCourtProbeLink* const Link = M_GuestLink.Get(); Link != nullptr && Link->GetOwner() == Guest)
	{
		return Link;
	}
	FActorSpawnParameters Parameters;
	Parameters.Owner = Guest;
	Parameters.ObjectFlags |= RF_Transient;
	ARuinCourtProbeLink* const Link = GetWorld()->SpawnActor<ARuinCourtProbeLink>(Parameters);
	M_GuestLink = Link;
	return Link;
}

void URuinCourtProbe::InspectCourts(ATankMaster* Tank, ARuinCourtProbeLink* GuestLink)
{
	using namespace RuinCourtProbePrivate;
	UWorld* const World = GetWorld();
	const URuinFallSubsystem* const Falls = World->GetSubsystem<URuinFallSubsystem>();
	if (Falls == nullptr)
	{
		return;
	}
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const uint64 TankId = Tank != nullptr ? RTSNetSmoke::GetNetIdOfActor(*World, *Tank) : 0;
	const URuinFallSubsystem::FOpenedCourt* ChosenCourt = nullptr;
	FCourtRoute ChosenRoute;
	for (const URuinFallSubsystem::FOpenedCourt& Court : Falls->GetOpenedCourts())
	{
		TArray<FString> Lines;
		const FCourtRoute Route = InspectCourt(Navigation, Court, Tank, Lines);
		const FString Gap = Court.Gap.ToCompactString();
		for (FString& Line : Lines)
		{
			Line = FString::Printf(TEXT("back=%.1f gap=%s tank_id=%llu %s"), M_SecondsBack, *Gap, TankId, *Line);
			UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT host %s"), *Line);
		}
		if (GuestLink != nullptr)
		{
			GuestLink->ClientLogCourtSample(Lines);
		}
		if (Route.bFound && ChosenCourt == nullptr)
		{
			ChosenCourt = &Court;
			ChosenRoute = Route;
		}
	}
	if (ChosenCourt == nullptr || Tank == nullptr || TankId == 0 || GuestLink == nullptr)
	{
		UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT host gate back=%.1f courts=%d route=%d tank_id=%llu guest_link=%d"),
			M_SecondsBack, Falls->GetOpenedCourts().Num(), ChosenCourt != nullptr, TankId, GuestLink != nullptr);
		return;
	}
	if (not PlaceTank(*Tank, ChosenRoute.Street, ChosenCourt->Inward))
	{
		return;
	}
	M_Goal = ChosenRoute.Goal;
	M_Blocks = ChosenCourt->Blocks;
	GuestLink->ClientPrepareDrive(TankId, Tank->GetActorLocation(), M_Goal);
	UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT placed tank_id=%llu at=%s gap=%s goal=%s"), TankId,
		*Tank->GetActorLocation().ToCompactString(), *ChosenCourt->Gap.ToCompactString(), *M_Goal.ToCompactString());
}

bool URuinCourtProbe::PlaceTank(ATankMaster& Tank, const FVector& Street, const FVector& Inward)
{
	const FVector Place = Street + FVector(0., 0., RuinCourtProbePrivate::PlacementLift);
	if (not Tank.SetActorLocationAndRotation(Place, Inward.Rotation(), false, nullptr, ETeleportType::TeleportPhysics))
	{
		UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT host teleport_failed at=%s"), *Place.ToCompactString());
		return false;
	}
	M_Tank = &Tank;
	M_StepAt = M_SecondsBack;
	bM_HasActed = true;
	return true;
}

void URuinCourtProbe::WatchDrive()
{
	using namespace RuinCourtProbePrivate;
	const ATankMaster* const Tank = M_Tank.Get();
	const double Seconds = M_SecondsBack - M_StepAt;
	const FVector Place = Tank != nullptr ? Tank->GetActorLocation() : FVector::ZeroVector;
	const bool bInside = M_Blocks.ContainsByPredicate([&Place](const FBox& Block) { return Block.IsInsideXY(Place); });
	const double Left = FVector::Dist2D(Place, M_Goal);
	const bool bArrived = Tank != nullptr && bInside && Left < ArrivedDistance;
	bM_IsDone = Tank == nullptr || bArrived || Seconds > LongestSeconds;
	if (not bM_IsDone && M_SecondsBack < M_NextLine)
	{
		return;
	}
	M_NextLine = M_SecondsBack + LineSeconds;
	const TCHAR* const State = bArrived ? TEXT("arrived") : bM_IsDone ? TEXT("failed") : TEXT("drives");
	UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT %s seconds=%.1f inside=%d left=%.0f at=%s"),
	       State, Seconds, bInside, Left, *Place.ToCompactString());
}

void URuinCourtProbe::StepGuest()
{
	using namespace RuinCourtProbePrivate;
	ATankMaster* const Placed = M_Tank.Get();
	if (Placed == nullptr)
	{
		if (bM_HasActed)
		{
			UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT guest tank_lost tank_id=%llu"), M_ExpectedTankId);
			bM_IsDone = true;
			return;
		}
		if (M_SecondsBack > LastPlaceSeconds + GuestPlacementGrace)
		{
			UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT guest placement_unseen tank_id=%llu"), M_ExpectedTankId);
			bM_IsDone = true;
		}
		if (bM_IsDone || M_ExpectedTankId == 0)
		{
			return;
		}
		for (ATankMaster* const Tank : FindGuestTanks())
		{
			if (RTSNetSmoke::GetNetIdOfActor(*GetWorld(), *Tank) == M_ExpectedTankId
				&& FVector::Dist(Tank->GetActorLocation(), M_ExpectedPlace) <= PlacementTolerance)
			{
				M_Tank = Tank;
				M_StepAt = M_SecondsBack;
				break;
			}
		}
		return;
	}
	if (not bM_HasActed && M_SecondsBack > M_StepAt + OrderSeconds)
	{
		bM_HasActed = true;
		SendOrder(*Placed);
	}
	if (bM_HasActed && M_SecondsBack > M_NextLine)
	{
		M_NextLine = M_SecondsBack + LineSeconds;
		UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT guest sees left=%.0f at=%s"),
		       FVector::Dist2D(Placed->GetActorLocation(), M_Goal), *Placed->GetActorLocation().ToCompactString());
	}
	bM_IsDone = M_SecondsBack > M_StepAt + LongestSeconds;
}

void URuinCourtProbe::PrepareGuestDrive(const uint64 TankId, const FVector& Place, const FVector& Goal)
{
	M_ExpectedTankId = TankId;
	M_ExpectedPlace = Place;
	M_Goal = Goal;
}

void URuinCourtProbe::SendOrder(ATankMaster& Tank)
{
	FRTSPlayerCommand Move;
	Move.Type = ERTSPlayerCommandType::MoveUnits;
	Move.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
	Move.Units.AddDefaulted_GetRef().Unit.Actor = &Tank;
	Move.Location = M_Goal;
	ACPPController* const Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	const uint32 Request = IsValid(Controller) ? FRTSOrderSession::SubmitIntent(*Controller, Move) : 0;
	UE_LOG(LogRuinCourtProbe, Display, TEXT("RTS_RUINCOURT ordered %s request=%u from=%s goal=%s"), *Tank.GetName(), Request,
	       *Tank.GetActorLocation().ToCompactString(), *M_Goal.ToCompactString());
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinCourtShortGoalTest, "RTS.Ruin.Court.ShortGoal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinCourtShortGoalTest::RunTest(const FString& Parameters)
{
	using namespace RuinCourtProbePrivate;
	URuinFallSubsystem::FOpenedCourt Court;
	Court.Gap = FVector::ZeroVector;
	Court.Inward = FVector(-1., 0., 0.);
	Court.Blocks.Add(FBox(FVector(-250., -50., -100.), FVector(-120., 50., 100.)));
	for (const double Depth : GoalDepths)
	{
		TestFalse(TEXT("The fixed-depth goal misses a shallow court"), IsInCourt(Court, Court.Gap + Court.Inward * Depth));
	}
	const double ShortDepth = FindShortGoalDepth(Court);
	TestTrue(TEXT("The short goal lies inside the court"), IsInCourt(Court, Court.Gap + Court.Inward * ShortDepth));
	Court.Gap.Y = Court.Blocks[0].Max.Y;
	TestEqual(TEXT("A ray on the court boundary has no interior goal"), FindShortGoalDepth(Court), 0.);
	return true;
}
#endif

#else

void ARuinCourtProbeLink::ClientLogCourtSample_Implementation(const TArray<FString>& Lines) {}
void ARuinCourtProbeLink::ClientPrepareDrive_Implementation(uint64 TankId, const FVector& Place, const FVector& Goal) {}
bool URuinCourtProbe::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void URuinCourtProbe::Tick(float DeltaTime) { Super::Tick(DeltaTime); }
TStatId URuinCourtProbe::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(URuinCourtProbe, STATGROUP_Tickables); }

#endif

ARuinCourtProbeLink::ARuinCourtProbeLink()
{
	bReplicates = true;
	bOnlyRelevantToOwner = true;
}
