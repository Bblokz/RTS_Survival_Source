#include "SkirmishDefenseLineComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "AirDropField/AirDropFieldComponent.h"
#include "SkirmishConstructionComponent.h"
#include "SkirmishEnemyController.h"
#include "SkirmishScoutingComponent.h"
#include "SkirmishSiteChecks.h"
#include "Algo/Reverse.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
DEFINE_LOG_CATEGORY_STATIC(LogSkirmishDefenseLines, Log, All);
namespace SkirmishDefenseLinePrivate
{
	using EBxp = EBuildingExpansionType;
	constexpr float LineThinkInterval = 3.f;
	constexpr float LineFirstThinkDelay = 5.f;
	// A home base that never raises its full core still digs in after this long, once two buildings stand.
	constexpr float HomeFallbackSeconds = 300.f;
	constexpr float ExpansionSeparation = 8500.f;
	constexpr float ExpansionSiteRadius = 4500.f;
	constexpr float HomeSiteRadius = 7000.f;
	// The line ring lies this far outside the base's farthest building, between these radii.
	constexpr float LineMargin = 1300.f;
	constexpr float HomeMinRadius = 4600.f;
	constexpr float HomeMaxRadius = 7000.f;
	constexpr float ExpansionMinRadius = 3000.f;
	constexpr float ExpansionMaxRadius = 5200.f;
	// Approaches closer than this (degrees) share one line pair.
	constexpr float ApproachMergeDegrees = 40.f;
	constexpr int32 HomeMaxApproaches = 2;
	constexpr int32 ExpansionMaxApproaches = 1;
	constexpr float ThreatMergeDistance = 3000.f;
	// Threats nearer than this weigh the same: distance only ranks approaches, it does not decide them.
	constexpr float MinimumThreatWeightDistance = 1000.f;
	// How far past the ring an approach road is kept open; beyond it no line reaches.
	constexpr float RoadKeptBeyondRadius = 3000.f;
	constexpr float ReplanSeconds = 45.f;
	// Attack routes from the hostile starts are traced at the first think and refreshed this often (buildings change
	// the navmesh). A route from a start weighs this many times a scouted structure's straight-line threat: a start is
	// where attacks are launched from; a seen pit is not.
	constexpr float RouteRefreshSeconds = 60.f;
	constexpr float StartRouteWeightScale = 4.f;
	// A line: its slot this far to the side of the road, a spur this long straight in, then the fire trench.
	const float SlotLateralOffsets[] = {1300.f, 1800.f, 2400.f};
	// A standing crane adds an outer line on each side, its slot past where the first line's section ends
	// (2400 + 1800 at most), so the two lines run on along the ring with a short gap between them.
	const float CraneSlotLateralOffsets[] = {4300.f, 4900.f, 5500.f};
	constexpr int32 CraneExtraApproaches = 1;
	constexpr float CraneMetresScale = 1.8f;
	// Two lines whose paths come this close would dig into each other.
	constexpr float LinePathClearance = 600.f;
	constexpr float SpurLength = 450.f;
	constexpr float SpurPointSpacing = 75.f;
	constexpr float SectionLength = 1800.f;
	constexpr float ArcPointSpacing = 300.f;
	// The biggest rear-port pit (BS-3) stands this far out of its port, with this half extent: the slot is checked
	// for it, so any slot pit fits.
	constexpr float SlotPitOffset = 700.f;
	constexpr float SlotPitHalfExtent = 750.f;
	// A line shorter than this (spur included) is no line: the trench goes again.
	constexpr float MinimumLineLength = 900.f;
	constexpr float HomeMaxMetres = 100.f;
	constexpr float ExpansionMaxMetres = 50.f;
	constexpr float DigCooldownSeconds = 12.f;
	// A pit on a slot faces out of the base within this many degrees.
	constexpr float SlotFacingToleranceDegrees = 50.f;
	// The finished pit's anchor must be this close to the cap it replaces.
	constexpr float JoinToleranceCm = 40.f;
	constexpr float ProductionClearance = 700.f;
	constexpr float ProductionApron = 1800.f;
	constexpr float OtherClearance = 350.f;
	constexpr float ResourceNodeClearance = 900.f;
	constexpr float LaneClearance = 650.f;
	constexpr float LaneServiceRadius = 6500.f;
	constexpr float RoadClearance = 650.f;
	constexpr float ReservationMargin = 400.f;
	constexpr float ReservedPitZone = 900.f;
	const TCHAR* const PitMeshFolder = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/");
	FVector2D YawVector(const float YawDegrees)
	{
		const float Radians = FMath::DegreesToRadians(YawDegrees);
		return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
	}
	bool IsProductionType(const EBxp Type)
	{
		return Type == EBxp::BTX_RusBarracks || Type == EBxp::BTX_RusFactory || Type == EBxp::BTX_RusAssemblyYard
			|| Type == EBxp::BTX_RusIndustrialRefinery || Type == EBxp::BTX_RusResearchCenter
			|| Type == EBxp::BTX_RusConstructionCrane || Type == EBxp::BTX_RusColdMortar;
	}
	FVector ClosestPointOnSegmentXY(const FVector& Point, const FVector& Start, const FVector& End)
	{
		const FVector2D Closest = FMath::ClosestPointOnSegment2D(FVector2D(Point), FVector2D(Start), FVector2D(End));
		return FVector(Closest, Point.Z);
	}
	float DistanceToPolyline2D(const FVector& Point, const TArray<FVector>& Polyline)
	{
		float Best = TNumericLimits<float>::Max();
		for (int32 Index = 0; Index + 1 < Polyline.Num(); ++Index)
		{
			const FVector Closest = ClosestPointOnSegmentXY(Point, Polyline[Index], Polyline[Index + 1]);
			Best = FMath::Min(Best, static_cast<float>(FVector::Dist2D(Closest, Point)));
		}
		return Best;
	}
	/** The mesh the pit shows once built, for pits whose Blueprint default mesh has no trench port. */
	FString GetFallbackPitMeshPath(const EBxp Type)
	{
		const TCHAR* Mesh = nullptr;
		switch (Type)
		{
		case EBxp::BTX_RusDShKPit: Mesh = TEXT("RusDShKPit/Meshes/SM_DShKPit");
			break;
		case EBxp::BTX_Rus53KPit: Mesh = TEXT("Rus53KPit/Meshes/SM_53KPit");
			break;
		case EBxp::BTX_RusBS3Pit: Mesh = TEXT("RusBS3Pit/Meshes/SM_BS3Pit");
			break;
		case EBxp::BTX_Rus120MortarPit: Mesh = TEXT("RusMortarPit/Meshes/SM_Rus120MortarPit");
			break;
		default:
			return FString();
		}
		const FString Asset = FString(PitMeshFolder) + Mesh;
		return Asset + TEXT(".") + FPaths::GetCleanFilename(Asset);
	}
	/**
	 * @return Index of the End cap that closes the line's start: the trench's first piece when it was laid, appended
	 * last when a pit on the slot went and the trench closed its start again. INDEX_NONE while a pit holds the start.
	 */
	int32 FindStartCapIndex(const ARTSFieldTrench& Trench, const FVector2D& LineStart, TOptional<FFieldTrenchOpenPort>& OutPort)
	{
		constexpr float StartToleranceCm = 150.f;
		const TArray<FFieldTrenchPieceRuntime>& Pieces = Trench.GetPieces();
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			if (Pieces[Index].Placement.Piece != EFieldTrenchPiece::End)
			{
				continue;
			}
			const TOptional<FFieldTrenchOpenPort> Port = FieldTrenchLayout::GetPlacedPort(Pieces[Index].Placement, 0);
			if (Port.IsSet() && FVector2D::Distance(Port->Location, LineStart) <= StartToleranceCm)
			{
				OutPort = Port;
				return Index;
			}
		}
		return INDEX_NONE;
	}
	/**
	 * @brief Whether the line's slot lost its pit a moment ago and may not take the next one yet: the wreck still
	 * stands on it, the trench has not closed its start with a cap again, or what the pit left behind still lies
	 * on the site.
	 * @param Line The line; the moment its slot is first seen like this is noted on it.
	 * @param Now The world's time in seconds.
	 * @return False once the slot has been like this longer than a pit takes to sink away: it is not waited for.
	 */
	bool GetIsSlotComingFree(const FSkirmishDefenseLine& Line, const double Now)
	{
		constexpr double MaxSlotWaitSeconds = 30.0;
		const ARTSFieldTrench* Trench = Line.Trench.Get();
		const ABuildingExpansion* Pit = Line.Pit.Get();
		const bool bHasLivingPit = IsValid(Pit) && UEnemyFallbackSubsystem::GetIsUnitActorAlive(Pit);
		if (not Line.bHadPit || not IsValid(Trench) || bHasLivingPit || Line.Path.IsEmpty())
		{
			return false;
		}
		// The cap being back does not end the wait: the site is often not clear yet in that moment, and a pit
		// built off the lines then took the base's last defense room, so the line stayed empty.
		if (Line.PitSeenDeadSeconds < 0.0)
		{
			Line.PitSeenDeadSeconds = Now;
		}
		return Now - Line.PitSeenDeadSeconds <= MaxSlotWaitSeconds;
	}

	bool TryReadPortSocket(const UStaticMesh* Mesh, const FTransform& MeshToPit, FVector2D& OutLocation, float& OutYaw)
	{
		if (not IsValid(Mesh))
		{
			return false;
		}
		for (const UStaticMeshSocket* Socket : Mesh->Sockets)
		{
			if (not IsValid(Socket) || not Socket->SocketName.ToString().StartsWith(UFieldTrenchAnchorComponent::SocketPrefix))
			{
				continue;
			}
			const FTransform SocketToMesh(Socket->RelativeRotation, Socket->RelativeLocation);
			const FTransform SocketToPit = SocketToMesh * MeshToPit;
			const FVector Forward = SocketToPit.GetRotation().GetForwardVector();
			OutLocation = FVector2D(SocketToPit.GetLocation());
			OutYaw = FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X));
			return true;
		}
		return false;
	}
}

namespace SDL = SkirmishDefenseLinePrivate;

bool USkirmishDefenseLineComponent::FKeepOut::IsKeptOut(const FVector& Point) const
{
	for (const FBuildingFootprint& Building : Buildings)
	{
		const FVector Local = Building.Transform.InverseTransformPosition(Point);
		const FBox2D& Box = Building.LocalBox;
		if (Local.X >= Box.Min.X - Building.Clearance && Local.X <= Box.Max.X + Building.Clearance
			&& Local.Y >= Box.Min.Y - Building.Clearance && Local.Y <= Box.Max.Y + Building.Clearance + Building.ApronLength)
		{
			return true;
		}
	}
	for (const FVector& Node : ResourceNodes)
	{
		if (FVector::DistSquared2D(Node, Point) < FMath::Square(SDL::ResourceNodeClearance))
		{
			return true;
		}
	}
	for (const TPair<FVector, FVector>& Lane : Lanes)
	{
		if (FVector::Dist2D(SDL::ClosestPointOnSegmentXY(Point, Lane.Key, Lane.Value), Point) < SDL::LaneClearance)
		{
			return true;
		}
	}
	for (const TArray<FVector>& Road : Roads)
	{
		if (SDL::DistanceToPolyline2D(Point, Road) < SDL::RoadClearance)
		{
			return true;
		}
	}
	return false;
}

void USkirmishDefenseLineComponent::BeginPlay()
{
	Super::BeginPlay();
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UWorld* World = GetWorld();
	// Strike Division bases are nomadic trucks with German pits; the lines are the Soviet base's.
	if (not IsValid(Controller) || not IsValid(World) || not Controller->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this) || Controller->GetIsStrikeDivision())
	{
		return;
	}
	M_FirstThinkTime = World->GetTimeSeconds();
	World->GetTimerManager().SetTimer(M_ThinkTimer, this, &USkirmishDefenseLineComponent::Think, SDL::LineThinkInterval, true,
	                                  SDL::LineFirstThinkDelay);
}

void USkirmishDefenseLineComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishDefenseLineComponent::Think()
{
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Controller) || Controller->GetIsStrikeDivision() || not IsValid(GetWorld()))
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	UpdateSites(*Controller);
	// Routes are known from the start, before any line is planned: the base planner places its first buildings by them.
	for (FSkirmishDefenseSite& Site : M_Sites)
	{
		if (Now >= Site.NextRouteTime)
		{
			UpdateRoutes(Site, *Controller);
			Site.NextRouteTime = Now + SDL::RouteRefreshSeconds;
		}
	}
	if (not GetCanPlan(*Controller))
	{
		return;
	}
	FKeepOut KeepOut = MakeKeepOut();
	const auto AddAllRoads = [this](FKeepOut& Into)
	{
		Into.Roads.Reset();
		for (const FSkirmishDefenseSite& Site : M_Sites)
		{
			Into.Roads.Append(Site.ApproachPaths);
		}
	};
	AddAllRoads(KeepOut);
	for (FSkirmishDefenseSite& Site : M_Sites)
	{
		const bool bWantsPlan = not Site.bIsPlanned
			|| (Site.ApproachYaws.Num() < GetMaxApproaches(Site) && Now >= Site.NextReplanTime);
		if (bWantsPlan && GetIsSiteReady(Site))
		{
			// Traced again now: buildings started since the last trace block the road, and a road through one is no road.
			UpdateRoutes(Site, *Controller);
			Site.NextRouteTime = Now + SDL::RouteRefreshSeconds;
			PlanApproaches(Site, *Controller, KeepOut);
			Site.NextReplanTime = Now + SDL::ReplanSeconds;
		}
	}
	// Every site's roads stay open, also where another site's lines run; planning may have found new ones.
	AddAllRoads(KeepOut);
	for (FSkirmishDefenseSite& Site : M_Sites)
	{
		if (not Site.bIsPlanned || (not Site.bIsHome && not GetIsSiteReady(Site)))
		{
			continue;
		}
		if (bM_HasStandingCrane)
		{
			ExtendLinesForCrane(Site, KeepOut);
		}
		TryDigNextLine(Site, KeepOut, Now);
	}
}

int32 USkirmishDefenseLineComponent::GetMaxApproaches(const FSkirmishDefenseSite& Site) const
{
	const int32 Base = Site.bIsHome ? SDL::HomeMaxApproaches : SDL::ExpansionMaxApproaches;
	return Base + (bM_HasStandingCrane ? SDL::CraneExtraApproaches : 0);
}

float USkirmishDefenseLineComponent::GetMaxMetres(const FSkirmishDefenseSite& Site) const
{
	const float Base = Site.bIsHome ? SDL::HomeMaxMetres : SDL::ExpansionMaxMetres;
	return bM_HasStandingCrane ? Base * SDL::CraneMetresScale : Base;
}

void USkirmishDefenseLineComponent::ExtendLinesForCrane(FSkirmishDefenseSite& Site, const FKeepOut& KeepOut)
{
	for (; Site.CraneExtendedApproaches < Site.ApproachYaws.Num(); ++Site.CraneExtendedApproaches)
	{
		const float ApproachYaw = Site.ApproachYaws[Site.CraneExtendedApproaches];
		const int32 LinesBefore = Site.Lines.Num();
		for (const float Side : {1.f, -1.f})
		{
			(void)TryAddLine(Site, ApproachYaw, Side, KeepOut, SDL::CraneSlotLateralOffsets);
		}
		for (int32 Index = LinesBefore; Index < Site.Lines.Num(); ++Index)
		{
			Site.Lines[Index].bCraneLine = true;
		}
		// An approach whose outer lines found no room is not retried: the ring there is taken or blocked.
		UE_LOG(LogSkirmishDefenseLines, Log, TEXT("SKIRMISH_DEFENSE_LINE_CRANE_EXTENDED site=%s home=%d approach_yaw=%.1f lines=%d"),
		       *Site.Centre.ToCompactString(), Site.bIsHome ? 1 : 0, ApproachYaw, Site.Lines.Num() - LinesBefore);
	}
}

bool USkirmishDefenseLineComponent::GetCanPlan(const ASkirmishEnemyController& Controller) const
{
	if (Controller.GetIsStrikeDivision() || not IsValid(GetWorld()))
	{
		return false;
	}
	const UEnemyStrategicAIComponent* StrategicAI = Controller.GetEnemyStrategicAIComponent();
	const UEnemyBaseTrenchComponent* Trenches = Controller.GetEnemyBaseTrenchComponent();
	return IsValid(StrategicAI) && StrategicAI->GetIsAllowedBuilding() && IsValid(Trenches)
		&& Trenches->GetSettings().bEnabled;
}

void USkirmishDefenseLineComponent::UpdateSites(const ASkirmishEnemyController& Controller)
{
	const int32 Player = Controller.GetControlledPlayer();
	M_OwnBuildings.Reset();
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->IsUnitAlive() && FRTSPlayers::GetOwningPlayerOfActor(*Building) == Player)
		{
			M_OwnBuildings.Add(*Building);
		}
	}
	const bool bHadStandingCrane = bM_HasStandingCrane;
	bM_HasStandingCrane = M_OwnBuildings.ContainsByPredicate([](const TWeakObjectPtr<ABuildingExpansion>& Building)
	{
		return Building.IsValid() && Building->GetIsStanding()
			&& Building->GetBuildingExpansionType() == SDL::EBxp::BTX_RusConstructionCrane;
	});
	if (bHadStandingCrane != bM_HasStandingCrane)
	{
		UE_LOG(LogSkirmishDefenseLines, Log, TEXT("SKIRMISH_DEFENSE_LINE_CRANE player=%d standing=%d"), Player,
		       bM_HasStandingCrane ? 1 : 0);
	}
	if (M_Sites.IsEmpty())
	{
		FSkirmishDefenseSite& Home = M_Sites.AddDefaulted_GetRef();
		Home.Centre = Controller.GetActorLocation();
		Home.bIsHome = true;
	}
	// A deployed expansion truck opens a new perimeter.
	for (const TWeakObjectPtr<ABuildingExpansion>& Building : M_OwnBuildings)
	{
		if (not Building.IsValid() || not Building->GetIsStanding()
			|| not Building->ActorHasTag(SkirmishConstruction::OutpostTag))
		{
			continue;
		}
		const FVector Location = Building->GetActorLocation();
		const bool bNearSite = M_Sites.ContainsByPredicate([&Location](const FSkirmishDefenseSite& Site)
		{
			return FVector::DistSquared2D(Site.Centre, Location) < FMath::Square(SDL::ExpansionSeparation);
		});
		if (not bNearSite)
		{
			FSkirmishDefenseSite& Expansion = M_Sites.AddDefaulted_GetRef();
			Expansion.Centre = Location;
		}
	}
}

bool USkirmishDefenseLineComponent::GetIsSiteReady(const FSkirmishDefenseSite& Site) const
{
	const float SiteRadius = Site.bIsHome ? SDL::HomeSiteRadius : SDL::ExpansionSiteRadius;
	bool bBarracks = false;
	bool bFactory = false;
	bool bRefinery = false;
	int32 Standing = 0;
	for (const TWeakObjectPtr<ABuildingExpansion>& Building : M_OwnBuildings)
	{
		if (not Building.IsValid() || not Building->GetIsStanding()
			|| FVector::DistSquared2D(Building->GetActorLocation(), Site.Centre) > FMath::Square(SiteRadius))
		{
			continue;
		}
		++Standing;
		const SDL::EBxp Type = Building->GetBuildingExpansionType();
		bBarracks |= Type == SDL::EBxp::BTX_RusBarracks;
		bFactory |= Type == SDL::EBxp::BTX_RusFactory;
		bRefinery |= Type == SDL::EBxp::BTX_RusIndustrialRefinery;
		if (not Site.bIsHome && Building->ActorHasTag(SkirmishConstruction::OutpostTag))
		{
			return true;
		}
	}
	if (not Site.bIsHome)
	{
		return false;
	}
	// The core decides the base's shape; the lines go around it, not through where it still grows.
	const bool bWaitedLongEnough = GetWorld()->GetTimeSeconds() - M_FirstThinkTime >= SDL::HomeFallbackSeconds && Standing >= 2;
	return (bBarracks && bFactory && bRefinery) || bWaitedLongEnough;
}

USkirmishDefenseLineComponent::FKeepOut USkirmishDefenseLineComponent::MakeKeepOut() const
{
	FKeepOut KeepOut;
	TArray<FVector> Refineries;
	for (const TWeakObjectPtr<ABuildingExpansion>& Building : M_OwnBuildings)
	{
		if (not Building.IsValid())
		{
			continue;
		}
		// The footprint of the mesh, not of the actor: attachments and effects reach far beyond the building.
		const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Building->GetRootComponent());
		if (not IsValid(Mesh) || not IsValid(Mesh->GetStaticMesh()))
		{
			continue;
		}
		const FBox MeshBox = Mesh->GetStaticMesh()->GetBoundingBox();
		const FVector Scale = Mesh->GetComponentScale();
		FBuildingFootprint& Footprint = KeepOut.Buildings.AddDefaulted_GetRef();
		Footprint.Transform = FTransform(Building->GetActorRotation(), Mesh->GetComponentLocation());
		Footprint.LocalBox = FBox2D(FVector2D(MeshBox.Min * Scale), FVector2D(MeshBox.Max * Scale));
		const bool bProduction = SDL::IsProductionType(Building->GetBuildingExpansionType());
		Footprint.Clearance = bProduction ? SDL::ProductionClearance : SDL::OtherClearance;
		const TOptional<SkirmishSiteChecks::FTrainingExitPose> Exit = SkirmishSiteChecks::FindBuiltTrainingExit(*Building);
		// A training building's units leave by its exit (the factory's +X): that lane is kept clear instead of +Y.
		Footprint.ApronLength = bProduction && not Exit.IsSet() ? SDL::ProductionApron : 0.f;
		const FRotator BuildingRotation = Building->GetActorRotation();
		if (Exit.IsSet())
		{
			const SkirmishSiteChecks::FExitLane Lane = SkirmishSiteChecks::MakeExitLane(Exit->Transform, Exit->bVehicle);
			FBuildingFootprint& LaneFootprint = KeepOut.Buildings.AddDefaulted_GetRef();
			LaneFootprint.Transform = Lane.ToTransform(Building->GetActorLocation().Z);
			// Back to the door: the lane starts a little in front of the exit.
			constexpr double LaneBackToExit = 100.;
			LaneFootprint.LocalBox = FBox2D(FVector2D(-Lane.HalfLength - LaneBackToExit, -Lane.HalfWidth),
			                                FVector2D(Lane.HalfLength, Lane.HalfWidth));
			LaneFootprint.Clearance = SDL::OtherClearance;
		}
		// Solid parts beside a base building's main mesh (the refinery's crane platform and annex) block trenches too.
		TInlineComponentArray<UStaticMeshComponent*> Parts(Building.Get());
		for (const UStaticMeshComponent* Part : Parts)
		{
			if (not bProduction || Part == Mesh || not IsValid(Part->GetStaticMesh())
				|| Part->GetCollisionEnabled() != ECollisionEnabled::QueryAndPhysics)
			{
				continue;
			}
			const FBox PartBox = Part->GetStaticMesh()->GetBoundingBox();
			const FVector PartScale = Part->GetComponentScale();
			FBuildingFootprint& PartFootprint = KeepOut.Buildings.AddDefaulted_GetRef();
			PartFootprint.Transform = FTransform(BuildingRotation, Part->GetComponentLocation());
			PartFootprint.LocalBox = FBox2D(FVector2D(PartBox.Min * PartScale), FVector2D(PartBox.Max * PartScale));
			PartFootprint.Clearance = SDL::OtherClearance;
		}
		if (Building->FindComponentByClass<USovietRefineryComponent>())
		{
			Refineries.Add(Building->GetActorLocation());
		}
		// An air drop field's landing pad lies beside its tower, outside the tower mesh: keep the lines off it too.
		if (const UAirDropFieldComponent* AirDropField = Building->FindComponentByClass<UAirDropFieldComponent>())
		{
			const float PadHalf = AirDropField->GetPadHalfExtent();
			FBuildingFootprint& Pad = KeepOut.Buildings.AddDefaulted_GetRef();
			Pad.Transform = FTransform(Building->GetActorRotation(), AirDropField->GetLandingPoint());
			Pad.LocalBox = FBox2D(FVector2D(-PadHalf, -PadHalf), FVector2D(PadHalf, PadHalf));
			Pad.Clearance = SDL::OtherClearance;
			Pad.ApronLength = 0.f;
		}
	}
	for (TActorIterator<ACPPResourceMaster> Field(GetWorld()); Field; ++Field)
	{
		const UResourceComponent* Resources = Field->GetResourceComponent();
		if (not IsValid(Resources) || Resources->GetTotalAmount() <= 0)
		{
			continue;
		}
		const FVector Node = Field->GetActorLocation();
		KeepOut.ResourceNodes.Add(Node);
		for (const FVector& Refinery : Refineries)
		{
			if (FVector::DistSquared2D(Node, Refinery) < FMath::Square(SDL::LaneServiceRadius))
			{
				KeepOut.Lanes.Emplace(Refinery, Node);
			}
		}
	}
	return KeepOut;
}

void USkirmishDefenseLineComponent::PlanApproaches(FSkirmishDefenseSite& Site, const ASkirmishEnemyController& Controller,
                                                   const FKeepOut& KeepOut)
{
	if (not Site.bIsPlanned)
	{
		Site.Radius = FindLineRadius(Site);
	}
	struct FApproach
	{
		float Yaw;
		float Weight;
		TArray<FVector> Road;
	};
	TArray<FApproach> Approaches;
	const auto AddApproach = [&Approaches](const float Yaw, const float Weight, TArray<FVector>&& Road)
	{
		FApproach* Same = Approaches.FindByPredicate([Yaw](const FApproach& Approach)
		{
			return FMath::Abs(FRotator::NormalizeAxis(Approach.Yaw - Yaw)) < SDL::ApproachMergeDegrees;
		});
		if (Same)
		{
			Same->Weight += Weight;
			return;
		}
		Approaches.Add({Yaw, Weight, MoveTemp(Road)});
	};
	// The hostile starts' own routes first: where their attacks really come in.
	const bool bUseRoutes = SkirmishSiteChecks::GetIsRoutePlanningEnabled();
	for (const FSkirmishThreatRoute& Route : bUseRoutes ? Site.Routes : TArray<FSkirmishThreatRoute>())
	{
		TArray<FVector> Road(Route.Points);
		Algo::Reverse(Road);
		const TOptional<float> Yaw = GetApproachYawOfRoad(Site, Road);
		if (Yaw.IsSet())
		{
			AddApproach(Yaw.GetValue(), Route.Weight * SDL::StartRouteWeightScale, MoveTemp(Road));
		}
	}
	for (const FVector& Threat : GetThreatPoints(Controller))
	{
		// A start with a traced route is already counted; its straight line would only duplicate it.
		const bool bRouted = bUseRoutes && Site.Routes.ContainsByPredicate([&Threat](const FSkirmishThreatRoute& Route)
		{
			return FVector::DistSquared2D(Route.Origin, Threat) < FMath::Square(SDL::ThreatMergeDistance);
		});
		if (bRouted)
		{
			continue;
		}
		TArray<FVector> Road;
		const TOptional<float> Yaw = FindApproachYaw(Site, Threat, Road);
		if (not Yaw.IsSet())
		{
			continue;
		}
		// Nearer enemies are the likelier attackers.
		const float Weight = 1.f / FMath::Max(SDL::MinimumThreatWeightDistance, static_cast<float>(FVector::Dist2D(Threat, Site.Centre)));
		AddApproach(Yaw.GetValue(), Weight, MoveTemp(Road));
	}
	if (Approaches.IsEmpty() && not Site.bHasReportedNoApproach)
	{
		Site.bHasReportedNoApproach = true;
		UE_LOG(LogSkirmishDefenseLines, Warning, TEXT("SKIRMISH_DEFENSE_LINE_NO_APPROACH player=%d site=%s home=%d radius=%.0f threats=%d"),
		       Controller.GetControlledPlayer(), *Site.Centre.ToCompactString(), Site.bIsHome ? 1 : 0, Site.Radius,
		       GetThreatPoints(Controller).Num());
	}
	Approaches.Sort([](const FApproach& First, const FApproach& Second) { return First.Weight > Second.Weight; });
	// Known roads stay open, also for this plan's own lines.
	FKeepOut PlanKeepOut = KeepOut;
	for (const FApproach& Approach : Approaches)
	{
		PlanKeepOut.Roads.Add(Approach.Road);
	}
	const int32 MaxApproaches = GetMaxApproaches(Site);
	for (FApproach& Approach : Approaches)
	{
		if (Site.ApproachYaws.Num() >= MaxApproaches)
		{
			break;
		}
		const bool bKnown = Site.ApproachYaws.ContainsByPredicate([&Approach](const float Yaw)
		{
			return FMath::Abs(FRotator::NormalizeAxis(Yaw - Approach.Yaw)) < SDL::ApproachMergeDegrees;
		});
		if (bKnown)
		{
			continue;
		}
		const int32 LinesBefore = Site.Lines.Num();
		for (const float Side : {1.f, -1.f})
		{
			(void)TryAddLine(Site, Approach.Yaw, Side, PlanKeepOut, SDL::SlotLateralOffsets);
		}
		// An approach that got no line (a cliff, the map edge, buildings) is still remembered, so it is not retried
		// every replan; its road stays open.
		Site.ApproachYaws.Add(Approach.Yaw);
		Site.ApproachPaths.Add(MoveTemp(Approach.Road));
		UE_LOG(LogSkirmishDefenseLines, Log,
		       TEXT("SKIRMISH_DEFENSE_LINE_PLANNED player=%d site=%s home=%d radius=%.0f approach_yaw=%.1f lines=%d"),
		       Controller.GetControlledPlayer(), *Site.Centre.ToCompactString(), Site.bIsHome ? 1 : 0, Site.Radius,
		       Approach.Yaw, Site.Lines.Num() - LinesBefore);
	}
	Site.bIsPlanned = Site.bIsPlanned || not Site.ApproachYaws.IsEmpty();
}

float USkirmishDefenseLineComponent::FindLineRadius(const FSkirmishDefenseSite& Site) const
{
	const float SiteRadius = Site.bIsHome ? SDL::HomeSiteRadius : SDL::ExpansionSiteRadius;
	float Farthest = 0.f;
	for (const TWeakObjectPtr<ABuildingExpansion>& Building : M_OwnBuildings)
	{
		const UStaticMeshComponent* Mesh = Building.IsValid()
			? Cast<UStaticMeshComponent>(Building->GetRootComponent()) : nullptr;
		if (not IsValid(Mesh) || not IsValid(Mesh->GetStaticMesh()))
		{
			continue;
		}
		const float Distance = FVector::Dist2D(Building->GetActorLocation(), Site.Centre);
		if (Distance > SiteRadius)
		{
			continue;
		}
		const FBox MeshBox = Mesh->GetStaticMesh()->GetBoundingBox();
		const float Reach = FVector2D(MeshBox.GetExtent() * Mesh->GetComponentScale()).Size();
		Farthest = FMath::Max(Farthest, Distance + Reach);
	}
	return Site.bIsHome
		? FMath::Clamp(Farthest + SDL::LineMargin, SDL::HomeMinRadius, SDL::HomeMaxRadius)
		: FMath::Clamp(Farthest + SDL::LineMargin, SDL::ExpansionMinRadius, SDL::ExpansionMaxRadius);
}

TArray<FVector> USkirmishDefenseLineComponent::GetThreatPoints(const ASkirmishEnemyController& Controller) const
{
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		return FCoopEnemyPolicy::Active->DefenceOrigins();
	}
	const int32 Player = Controller.GetControlledPlayer();
	TArray<FVector> Threats;
	const auto AddThreat = [&Threats](const FVector& Location)
	{
		const bool bKnown = Threats.ContainsByPredicate([&Location](const FVector& Threat)
		{
			return FVector::DistSquared2D(Threat, Location) < FMath::Square(SDL::ThreatMergeDistance);
		});
		if (not bKnown)
		{
			Threats.Add(Location);
		}
	};
	if (const USkirmishScoutingComponent* Scouting = Controller.FindComponentByClass<USkirmishScoutingComponent>())
	{
		for (const FVector& Structure : Scouting->GetKnownHostileStructureLocations())
		{
			AddThreat(Structure);
		}
	}
	// Start positions are no secret in a skirmish: where hostile sides begin is where attacks come from.
	for (TActorIterator<ASkirmishEnemyController> Other(GetWorld()); Other; ++Other)
	{
		if (*Other != &Controller && FRTSPlayers::AreHostile(Player, Other->GetControlledPlayer()))
		{
			AddThreat(Other->GetActorLocation());
		}
	}
	FVector HumanHQ;
	if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) && FEnemyAttackRoute::FindPlayerHQLocation(this, HumanHQ))
	{
		AddThreat(HumanHQ);
	}
	return Threats;
}

namespace SkirmishDefenseLinePrivate
{
	/**
	 * @brief Finds where a road from a site's centre leaves the ring its lines stand on.
	 * @param Site The site; its centre and radius give the ring.
	 * @param Road The road, starting at or near the centre.
	 * @return The crossing relative to the centre; unset when the whole road stays inside the ring.
	 */
	TOptional<FVector2D> FindRingCrossing(const FSkirmishDefenseSite& Site, const TArray<FVector>& Road)
	{
		const float RadiusSquared = FMath::Square(Site.Radius);
		for (int32 Index = 0; Index + 1 < Road.Num(); ++Index)
		{
			const FVector& From = Road[Index];
			const FVector& To = Road[Index + 1];
			if (FVector::DistSquared2D(To, Site.Centre) < RadiusSquared)
			{
				continue;
			}
			// The segment leaves the ring: find where along it (2D), from inside or from a start already outside.
			const FVector2D Start(From - Site.Centre);
			const FVector2D Delta(To - From);
			const float A = Delta.SizeSquared();
			const float B = 2.f * FVector2D::DotProduct(Start, Delta);
			const float C = Start.SizeSquared() - RadiusSquared;
			const float Discriminant = B * B - 4.f * A * C;
			float T = 0.f;
			if (A > KINDA_SMALL_NUMBER && Discriminant >= 0.f && C < 0.f)
			{
				T = (-B + FMath::Sqrt(Discriminant)) / (2.f * A);
			}
			return Start + Delta * FMath::Clamp(T, 0.f, 1.f);
		}
		return {};
	}
}

TOptional<float> USkirmishDefenseLineComponent::FindApproachYaw(const FSkirmishDefenseSite& Site, const FVector& Threat,
                                                                TArray<FVector>& OutRoad) const
{
	if (FVector::DistSquared2D(Threat, Site.Centre) <= FMath::Square(Site.Radius))
	{
		return {};
	}
	UWorld* World = GetWorld();
	OutRoad = {Site.Centre, Threat};
	if (const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, Site.Centre, Threat))
	{
		// A partial path still shows which way the road leaves the base.
		if (Path->IsValid() && Path->PathPoints.Num() >= 2)
		{
			OutRoad = Path->PathPoints;
		}
	}
	TOptional<float> Yaw = GetApproachYawOfRoad(Site, OutRoad);
	if (not Yaw.IsSet())
	{
		// The path ended inside the ring: the centre is boxed in by the base's own buildings, or the threat cannot be
		// reached from it. The straight line still tells which side the threat is on; without it the site got no lines.
		OutRoad = {Site.Centre, Threat};
		Yaw = GetApproachYawOfRoad(Site, OutRoad);
	}
	return Yaw;
}

TOptional<float> USkirmishDefenseLineComponent::GetApproachYawOfRoad(const FSkirmishDefenseSite& Site,
                                                                     TArray<FVector>& InOutRoad) const
{
	const TOptional<FVector2D> Crossing = SDL::FindRingCrossing(Site, InOutRoad);
	if (not Crossing.IsSet())
	{
		return {};
	}
	// Only the stretch around the ring matters for the lines; the rest of the road is far away.
	const float KeptRadius = Site.Radius + SDL::RoadKeptBeyondRadius;
	InOutRoad.RemoveAll([&Site, KeptRadius](const FVector& Point)
	{
		return FVector::DistSquared2D(Point, Site.Centre) > FMath::Square(KeptRadius);
	});
	if (InOutRoad.Num() < 2)
	{
		InOutRoad = {Site.Centre, Site.Centre + FVector(Crossing->GetSafeNormal() * KeptRadius, 0.f)};
	}
	return FMath::RadiansToDegrees(FMath::Atan2(Crossing->Y, Crossing->X));
}

bool USkirmishDefenseLineComponent::TryAddLine(FSkirmishDefenseSite& Site, const float ApproachYaw, const float Side,
                                               const FKeepOut& KeepOut, const TConstArrayView<float> SlotLateralOffsets) const
{
	const FVector2D Centre(Site.Centre);
	for (const float Lateral : SlotLateralOffsets)
	{
		const float SlotYaw = ApproachYaw + Side * FMath::RadiansToDegrees(Lateral / Site.Radius);
		const FVector2D Outward = SDL::YawVector(SlotYaw);
		const FVector2D Port = Centre + Outward * (Site.Radius + SDL::SpurLength);
		const FVector2D PitCentre = Port + Outward * SDL::SlotPitOffset;
		if (not GetIsPitZoneUsable(Site, PitCentre, KeepOut))
		{
			continue;
		}
		FSkirmishDefenseLine Line;
		Line.Outward = Outward;
		Line.PlannedPitCentre = PitCentre;
		// Dense points along the spur keep the trench's first piece straight in from the port: the pit's socket faces
		// the way the trench leaves its start cap.
		for (float Along = 0.f; Along < SDL::SpurLength; Along += SDL::SpurPointSpacing)
		{
			Line.Path.Add(Port - Outward * Along);
		}
		for (float Along = 0.f; Along <= SDL::SectionLength; Along += SDL::ArcPointSpacing)
		{
			const float ArcYaw = SlotYaw + Side * FMath::RadiansToDegrees(Along / Site.Radius);
			Line.Path.Add(Centre + SDL::YawVector(ArcYaw) * Site.Radius);
		}
		// Lines of neighbouring approaches (and a crane's outer lines) run along the same ring.
		if (not GetIsPathClearOfLines(Line.Path))
		{
			continue;
		}
		Site.Lines.Add(MoveTemp(Line));
		return true;
	}
	return false;
}

bool USkirmishDefenseLineComponent::GetIsPathClearOfLines(const TArray<FVector2D>& Path) const
{
	const float ClearanceSquared = FMath::Square(SDL::LinePathClearance);
	for (const FSkirmishDefenseSite& Other : M_Sites)
	{
		for (const FSkirmishDefenseLine& Line : Other.Lines)
		{
			for (const FVector2D& Point : Path)
			{
				for (int32 Index = 0; Index + 1 < Line.Path.Num(); ++Index)
				{
					const FVector2D Closest = FMath::ClosestPointOnSegment2D(Point, Line.Path[Index], Line.Path[Index + 1]);
					if (FVector2D::DistSquared(Closest, Point) < ClearanceSquared)
					{
						return false;
					}
				}
			}
		}
	}
	return true;
}

bool USkirmishDefenseLineComponent::GetIsPitZoneUsable(const FSkirmishDefenseSite& Site, const FVector2D& PitCentre,
                                                       const FKeepOut& KeepOut) const
{
	for (const FSkirmishDefenseSite& Other : M_Sites)
	{
		for (const FSkirmishDefenseLine& Line : Other.Lines)
		{
			if (FVector2D::Distance(Line.PlannedPitCentre, PitCentre) < 2.f * SDL::SlotPitHalfExtent + SDL::ReservedPitZone)
			{
				return false;
			}
		}
	}
	const UWorld& World = *GetWorld();
	FHitResult Ground;
	if (not SkirmishSiteChecks::TraceGround(World, FVector(PitCentre, Site.Centre.Z), Ground))
	{
		return false;
	}
	const FVector2D HalfExtent(SDL::SlotPitHalfExtent, SDL::SlotPitHalfExtent);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(PitCentre.Y - Site.Centre.Y, PitCentre.X - Site.Centre.X));
	const FTransform PitSite(FRotator(0.f, Yaw, 0.f), Ground.Location);
	for (const float X : {-1.f, 0.f, 1.f})
	{
		for (const float Y : {-1.f, 0.f, 1.f})
		{
			if (KeepOut.IsKeptOut(PitSite.TransformPosition(FVector(X * HalfExtent.X, Y * HalfExtent.Y, 0.f))))
			{
				return false;
			}
		}
	}
	return SkirmishSiteChecks::CanSeatBuilding(World, PitSite, HalfExtent)
		&& SkirmishSiteChecks::IsSiteClear(World, PitSite, HalfExtent, {Ground.GetActor()});
}

void USkirmishDefenseLineComponent::TryDigNextLine(FSkirmishDefenseSite& Site, const FKeepOut& KeepOut, const float Now)
{
	const float MaxMetres = GetMaxMetres(Site);
	if (Now < Site.NextDigTime || Site.DugMetres >= MaxMetres)
	{
		return;
	}
	FSkirmishDefenseLine* Line = Site.Lines.FindByPredicate([](const FSkirmishDefenseLine& Candidate)
	{
		return not Candidate.bDigAttempted;
	});
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UEnemyBaseTrenchComponent* Trenches = IsValid(Controller) ? Controller->GetEnemyBaseTrenchComponent() : nullptr;
	if (Line == nullptr || not IsValid(Trenches))
	{
		return;
	}
	Line->bDigAttempted = true;
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->War() && Line->Path.ContainsByPredicate([&Site](const FVector2D& Point)
	{
		return not FCoopEnemyPolicy::Active->Local(FVector(Point,Site.Centre.Z));
	}))
	{
		return;
	}
	Site.NextDigTime = Now + SDL::DigCooldownSeconds;
	FEnemyTrenchDigArea Area;
	Area.Centre = Site.Centre;
	Area.BuildRadius = Site.Radius + SDL::SpurLength + 2.f * SDL::SlotPitOffset;
	Area.bBlockedByDestructibles = true;
	Area.IsKeptOut = [KeepOut](const FVector& Point) { return KeepOut.IsKeptOut(Point); };
	const float MaxLength = FMath::Min(SDL::SpurLength + SDL::SectionLength + 300.f, (MaxMetres - Site.DugMetres) * 100.f);
	ARTSFieldTrench* Trench = Trenches->DigPlannedTrench(Area, Line->Path, MaxLength);
	if (not IsValid(Trench))
	{
		UE_LOG(LogSkirmishDefenseLines, Log, TEXT("SKIRMISH_DEFENSE_LINE_SKIPPED site=%s start=%s reason=no_piece_fits"),
		       *Site.Centre.ToCompactString(), *Line->Path[0].ToString());
		return;
	}
	float Length = 0.f;
	for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
	{
		Length += Piece.Placement.LengthCm;
	}
	if (Length < SDL::MinimumLineLength)
	{
		// A stub is no line; the slot would hang on a trench that defends nothing.
		Trench->Destroy();
		UE_LOG(LogSkirmishDefenseLines, Log, TEXT("SKIRMISH_DEFENSE_LINE_SKIPPED site=%s start=%s reason=too_short length=%.0f"),
		       *Site.Centre.ToCompactString(), *Line->Path[0].ToString(), Length);
		return;
	}
	Line->Trench = Trench;
	Site.DugMetres += Length / 100.f;
	UE_LOG(LogSkirmishDefenseLines, Log, TEXT("SKIRMISH_DEFENSE_LINE_DUG site=%s trench=%s length_m=%.1f pieces=%d site_total_m=%.1f"),
	       *Site.Centre.ToCompactString(), *GetNameSafe(Trench), Length / 100.f, Trench->GetPieceCount(), Site.DugMetres);
}

USkirmishDefenseLineComponent::FSocketPose USkirmishDefenseLineComponent::GetTrenchPortPose(
	const EBuildingExpansionType Type, UClass* PitClass) const
{
	if (const FSocketPose* Cached = M_SocketPoses.Find(PitClass))
	{
		return *Cached;
	}
	FSocketPose Pose;
	const ABuildingExpansion* Defaults = IsValid(PitClass) ? Cast<ABuildingExpansion>(PitClass->GetDefaultObject()) : nullptr;
	const UStaticMeshComponent* RootMesh = IsValid(Defaults) ? Cast<UStaticMeshComponent>(Defaults->GetRootComponent()) : nullptr;
	if (IsValid(RootMesh))
	{
		// The root mesh is the pit itself: its frame is the pit's.
		Pose.bIsValid = SDL::TryReadPortSocket(RootMesh->GetStaticMesh(), FTransform::Identity, Pose.Location, Pose.Yaw);
	}
	if (not Pose.bIsValid)
	{
		// The Blueprint may default to its construction mesh; the built mesh carries the socket.
		const FString MeshPath = SDL::GetFallbackPitMeshPath(Type);
		const UStaticMesh* BuiltMesh = MeshPath.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *MeshPath);
		Pose.bIsValid = SDL::TryReadPortSocket(BuiltMesh, FTransform::Identity, Pose.Location, Pose.Yaw);
	}
	M_SocketPoses.Add(PitClass, Pose);
	return Pose;
}

void USkirmishDefenseLineComponent::GetFreeSlotSites(const EBuildingExpansionType Type, UClass* PitClass,
                                                     TArray<FSkirmishDefenseSlotSite>& OutSlots) const
{
	const FSocketPose Socket = GetTrenchPortPose(Type, PitClass);
	if (not Socket.bIsValid)
	{
		return;
	}
	for (int32 SiteIndex = 0; SiteIndex < M_Sites.Num(); ++SiteIndex)
	{
		const FSkirmishDefenseSite& Site = M_Sites[SiteIndex];
		if (not Site.bIsHome && not GetIsSiteReady(Site))
		{
			continue;
		}
		const TArray<FSkirmishDefenseLine>& Lines = Site.Lines;
		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			const FSkirmishDefenseLine& Line = Lines[LineIndex];
			const ARTSFieldTrench* Trench = Line.Trench.Get();
			if (not IsValid(Trench) || Line.Pit.IsValid() || Trench->GetPieceCount() < 2)
			{
				continue;
			}
			TOptional<FFieldTrenchOpenPort> CapPort;
			const int32 StartCapIndex = SDL::FindStartCapIndex(*Trench, Line.Path[0], CapPort);
			if (StartCapIndex == INDEX_NONE)
			{
				continue;
			}
			const FFieldTrenchPieceRuntime& StartCap = Trench->GetPieces()[StartCapIndex];
			// The pit's socket goes on the cap's port, facing the same way: into the trench.
			const float PitYaw = FRotator::NormalizeAxis(CapPort->Yaw - Socket.Yaw);
			const FVector2D PitForward = SDL::YawVector(PitYaw);
			if (FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(PitForward, Line.Outward), -1.f, 1.f)))
				> SDL::SlotFacingToleranceDegrees)
			{
				// A side-port pit (the mortar's) would face along the line, not out of the base.
				continue;
			}
			const FVector2D PitLocation = CapPort->Location - Socket.Location.GetRotated(PitYaw);
			FSkirmishDefenseSlotSite& Slot = OutSlots.AddDefaulted_GetRef();
			Slot.SlotId = FIntPoint(SiteIndex, LineIndex);
			Slot.Site = FTransform(FRotator(0.f, PitYaw, 0.f), FVector(PitLocation, StartCap.GroundTransform.GetLocation().Z));
			Slot.Trench = Line.Trench;
		}
	}
}

bool USkirmishDefenseLineComponent::GetIsWaitingForDeadPitSlot(const EBuildingExpansionType Type, UClass* PitClass) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not GetTrenchPortPose(Type, PitClass).bIsValid)
	{
		return false;
	}
	return GetIsAnySlotComingFree();
}

bool USkirmishDefenseLineComponent::GetIsAnySlotComingFree() const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	for (const FSkirmishDefenseSite& Site : M_Sites)
	{
		if (not Site.bIsHome && not GetIsSiteReady(Site))
		{
			continue;
		}
		for (const FSkirmishDefenseLine& Line : Site.Lines)
		{
			if (SDL::GetIsSlotComingFree(Line, Now))
			{
				return true;
			}
		}
	}
	return false;
}

void USkirmishDefenseLineComponent::ClaimSlot(const FIntPoint SlotId, ABuildingExpansion& Pit)
{
	if (M_Sites.IsValidIndex(SlotId.X) && M_Sites[SlotId.X].Lines.IsValidIndex(SlotId.Y))
	{
		FSkirmishDefenseLine& Line = M_Sites[SlotId.X].Lines[SlotId.Y];
		Line.Pit = &Pit;
		Line.bPitJoined = false;
		Line.bHadPit = true;
		Line.PitSeenDeadSeconds = -1.0;
	}
}

void USkirmishDefenseLineComponent::OnDefenseFinished(ABuildingExpansion& Pit)
{
	for (FSkirmishDefenseSite& Site : M_Sites)
	{
		for (FSkirmishDefenseLine& Line : Site.Lines)
		{
			if (Line.Pit.Get() != &Pit)
			{
				continue;
			}
			ARTSFieldTrench* Trench = Line.Trench.Get();
			UFieldTrenchAnchorComponent* Anchors = Pit.FindComponentByClass<UFieldTrenchAnchorComponent>();
			TOptional<FFieldTrenchOpenPort> CapPort;
			if (not IsValid(Trench) || not IsValid(Anchors)
				|| SDL::FindStartCapIndex(*Trench, Line.Path[0], CapPort) == INDEX_NONE)
			{
				UE_LOG(LogSkirmishDefenseLines, Warning, TEXT("SKIRMISH_DEFENSE_SLOT_JOIN pit=%s joined=0 reason=no_start_cap"),
				       *Pit.GetName());
				return;
			}
			// The pit's anchor nearest the cap: the one posed onto it.
			FFieldTrenchAnchorHandle Handle;
			Handle.Component = Anchors;
			float BestDistance = TNumericLimits<float>::Max();
			for (int32 AnchorIndex = 0; AnchorIndex < Anchors->GetAnchorCount() && CapPort.IsSet(); ++AnchorIndex)
			{
				const float Distance = FVector2D::Distance(Anchors->GetAnchorPort(AnchorIndex).Location, CapPort->Location);
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Handle.AnchorIndex = AnchorIndex;
				}
			}
			Line.bPitJoined = Handle.IsSet() && BestDistance <= SDL::JoinToleranceCm && Trench->TryJoinStartToAnchor(Handle);
			UE_LOG(LogSkirmishDefenseLines, Log,
			       TEXT("SKIRMISH_DEFENSE_SLOT_JOIN pit=%s trench=%s joined=%d port_error_cm=%.1f"),
			       *Pit.GetName(), *Trench->GetName(), Line.bPitJoined ? 1 : 0, BestDistance);
			return;
		}
	}
}

bool USkirmishDefenseLineComponent::GetIsSiteReserved(const FTransform& Site, const FVector2D& HalfExtent) const
{
	const auto IsInFootprint = [&Site, &HalfExtent](const FVector2D& Point, const float Margin)
	{
		const FVector Local = Site.InverseTransformPosition(FVector(Point, Site.GetLocation().Z));
		return FMath::Abs(Local.X) <= HalfExtent.X + Margin && FMath::Abs(Local.Y) <= HalfExtent.Y + Margin;
	};
	for (const FSkirmishDefenseSite& DefenseSite : M_Sites)
	{
		for (const FSkirmishDefenseLine& Line : DefenseSite.Lines)
		{
			const ARTSFieldTrench* Trench = Line.Trench.Get();
			if (IsValid(Trench))
			{
				for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
				{
					if (IsInFootprint(FVector2D(Piece.GroundTransform.GetLocation()), SDL::ReservationMargin))
					{
						return true;
					}
				}
			}
			else if (not Line.bDigAttempted)
			{
				for (const FVector2D& Point : Line.Path)
				{
					if (IsInFootprint(Point, SDL::ReservationMargin))
					{
						return true;
					}
				}
			}
			const bool bSlotOpen = IsValid(Trench) || not Line.bDigAttempted;
			if (bSlotOpen && not Line.Pit.IsValid() && IsInFootprint(Line.PlannedPitCentre, SDL::ReservedPitZone))
			{
				return true;
			}
		}
	}
	return false;
}

TArray<FVector> USkirmishDefenseLineComponent::GetAttackOrigins(const ASkirmishEnemyController& Controller) const
{
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		return FCoopEnemyPolicy::Active->DefenceOrigins();
	}
	const int32 Player = Controller.GetControlledPlayer();
	TArray<FVector> Origins;
	for (TActorIterator<ASkirmishEnemyController> Other(GetWorld()); Other; ++Other)
	{
		if (*Other != &Controller && FRTSPlayers::AreHostile(Player, Other->GetControlledPlayer()))
		{
			Origins.Add(Other->GetActorLocation());
		}
	}
	FVector HumanHQ;
	if (FRTSPlayers::AreHostile(Player, RTSPlayers::HumanPlayer) && FEnemyAttackRoute::FindPlayerHQLocation(this, HumanHQ))
	{
		Origins.Add(HumanHQ);
	}
	return Origins;
}

void USkirmishDefenseLineComponent::UpdateRoutes(FSkirmishDefenseSite& Site, const ASkirmishEnemyController& Controller)
{
	UWorld& World = *GetWorld();
	const ANavigationData* NavData = SkirmishSiteChecks::FindAttackNavData(World);
	TArray<FSkirmishThreatRoute> Routes;
	for (const FVector& Origin : GetAttackOrigins(Controller))
	{
		FSkirmishThreatRoute Route;
		Route.Origin = Origin;
		bool bPartial = true;
		Route.Points = SkirmishSiteChecks::FindStagedPath(World, NavData, Origin, Site.Centre, bPartial);
		// Without any route the straight line still tells the side; a base keeps tanks out of its core, so a route
		// usually stops at its edge and the attack carries on to the centre.
		if (Route.Points.Num() < 2)
		{
			Route.Points = {Origin};
		}
		if (FVector::DistSquared2D(Route.Points.Last(), Site.Centre) > 1.)
		{
			Route.Points.Add(Site.Centre);
		}
		double Length = 0.;
		for (int32 Index = 1; Index < Route.Points.Num(); ++Index)
		{
			Length += FVector::Dist2D(Route.Points[Index - 1], Route.Points[Index]);
		}
		Route.Weight = 1.f / FMath::Max(SDL::MinimumThreatWeightDistance, static_cast<float>(Length));
		const bool bWasKnown = Site.Routes.ContainsByPredicate([&Origin](const FSkirmishThreatRoute& Known)
		{
			return FVector::DistSquared2D(Known.Origin, Origin) < 1.;
		});
		if (not bWasKnown)
		{
			UE_LOG(LogSkirmishDefenseLines, Log, TEXT("SKIRMISH_THREAT_ROUTE player=%d site=%s home=%d origin=%s length_m=%.0f partial=%d points=%d"),
			       Controller.GetControlledPlayer(), *Site.Centre.ToCompactString(), Site.bIsHome ? 1 : 0,
			       *Origin.ToCompactString(), Length / 100., bPartial ? 1 : 0, Route.Points.Num());
		}
		Routes.Add(MoveTemp(Route));
	}
	Routes.Sort([](const FSkirmishThreatRoute& First, const FSkirmishThreatRoute& Second) { return First.Weight > Second.Weight; });
	Site.Routes = MoveTemp(Routes);
}

TArray<FSkirmishRouteEntry> USkirmishDefenseLineComponent::GetRouteEntries(const FVector& Anchor, const float Radius) const
{
	TArray<FSkirmishRouteEntry> Entries;
	const FSkirmishDefenseSite* Nearest = nullptr;
	double NearestDistance = FMath::Square(SDL::ExpansionSeparation);
	for (const FSkirmishDefenseSite& Site : M_Sites)
	{
		const double Distance = FVector::DistSquared2D(Site.Centre, Anchor);
		if (not Site.Routes.IsEmpty() && Distance < NearestDistance)
		{
			Nearest = &Site;
			NearestDistance = Distance;
		}
	}
	if (Nearest == nullptr)
	{
		return Entries;
	}
	const double RadiusSquared = FMath::Square(Radius);
	for (const FSkirmishThreatRoute& Route : Nearest->Routes)
	{
		// Walking in from the origin, the first point inside the ring. A long straight segment can pass through the
		// ring with both ends outside it: the crossing is solved on the segment, not looked for at its points.
		for (int32 Index = 1; Index < Route.Points.Num(); ++Index)
		{
			const FVector2D From(Route.Points[Index - 1] - Anchor);
			const FVector2D Delta = FVector2D(Route.Points[Index] - Anchor) - From;
			const double A = Delta.SizeSquared();
			const double B = 2. * FVector2D::DotProduct(From, Delta);
			const double C = From.SizeSquared() - RadiusSquared;
			if (C <= 0.)
			{
				Entries.Add({Route.Points[Index - 1], Route.Weight, Route.Points});
				break;
			}
			const double Discriminant = B * B - 4. * A * C;
			if (A < KINDA_SMALL_NUMBER || Discriminant < 0.)
			{
				continue;
			}
			const double T = (-B - FMath::Sqrt(Discriminant)) / (2. * A);
			if (T < 0. || T > 1.)
			{
				continue;
			}
			const FVector Entry = FMath::Lerp(Route.Points[Index - 1], Route.Points[Index], T);
			Entries.Add({Entry, Route.Weight, Route.Points});
			break;
		}
	}
	return Entries;
}

TArray<FVector> USkirmishDefenseLineComponent::GetApproachTargets(const FVector& Anchor) const
{
	TArray<FVector> Targets;
	const FSkirmishDefenseSite* Nearest = nullptr;
	double NearestDistance = FMath::Square(SDL::ExpansionSeparation);
	for (const FSkirmishDefenseSite& Site : M_Sites)
	{
		const double Distance = FVector::DistSquared2D(Site.Centre, Anchor);
		if (Site.bIsPlanned && Distance < NearestDistance)
		{
			Nearest = &Site;
			NearestDistance = Distance;
		}
	}
	if (Nearest == nullptr)
	{
		return Targets;
	}
	for (const float Yaw : Nearest->ApproachYaws)
	{
		Targets.Add(Nearest->Centre + FVector(SDL::YawVector(Yaw) * (Nearest->Radius + SDL::RoadKeptBeyondRadius), 0.f));
	}
	return Targets;
}

bool USkirmishDefenseLineComponent::GetIsOnApproachRoad(const FTransform& Site, const FVector2D& HalfExtent) const
{
	for (const FSkirmishDefenseSite& DefenseSite : M_Sites)
	{
		for (const TArray<FVector>& Road : DefenseSite.ApproachPaths)
		{
			for (const float X : {-1.f, 0.f, 1.f})
			{
				for (const float Y : {-1.f, 0.f, 1.f})
				{
					const FVector Corner = Site.TransformPosition(FVector(X * HalfExtent.X, Y * HalfExtent.Y, 0.f));
					if (SDL::DistanceToPolyline2D(Corner, Road) < SDL::RoadClearance)
					{
						return true;
					}
				}
			}
		}
	}
	return false;
}

int32 USkirmishDefenseLineComponent::GetJoinedPitCount() const
{
	int32 Joined = 0;
	for (const FSkirmishDefenseSite& Site : M_Sites)
	{
		for (const FSkirmishDefenseLine& Line : Site.Lines)
		{
			Joined += Line.bPitJoined && Line.Pit.IsValid() ? 1 : 0;
		}
	}
	return Joined;
}

float USkirmishDefenseLineComponent::GetDugMetres() const
{
	float Metres = 0.f;
	for (const FSkirmishDefenseSite& Site : M_Sites)
	{
		Metres += Site.DugMetres;
	}
	return Metres;
}
