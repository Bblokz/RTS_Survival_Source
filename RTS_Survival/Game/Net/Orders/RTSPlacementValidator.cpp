#include "RTSPlacementValidator.h"
#include "RTSOrderRules.h"
#include "RTSOrderLines.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSHedgehogLine.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrackMask.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorSubsystem.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Player/ConstructionPreview/BuildingGridOverlay/BuildingGridOverlay.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PreviewToGridHelpers/PreviewToGridHelpers.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Player/ConstructionPreview/FieldTrenchPlacement/FieldTrenchPlacementComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/BarbedWirePlacement/BarbedWirePlacementComponent.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/BuildRadiusPlacementRules/BuildRadiusPlacementRules.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionAbilityComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSOrderSites
{
	using T = ERTSPlayerCommandType;
	using K = ERTSUnitOrderKind;
	struct FCircle
	{
		FVector Center;
		double Radius;
	};

	TArray<FCircle> Radii(UWorld& World, const int32 Owner, const bool bBarrier)
	{
		TArray<FCircle> Result;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			const auto* const Radius = It->FindComponentByClass<UBuildRadiusComp>();
			if (Radius && Radius->GetIsEnabled() && FRTSPlayers::GetOwningPlayerOfActor(*It) == Owner)
			{
				Result.Add(FCircle{It->GetActorLocation(), bBarrier
					? FBuildRadiusPlacementRules::GetBarrierRadius(Radius->GetRadius()) : Radius->GetRadius()});
			}
		}
		return Result;
	}

	bool Contains(const TArray<FCircle>& Zones, const FVector& Point)
	{
		return Zones.ContainsByPredicate([&Point](const FCircle& Circle)
		{
			return FVector::DistSquared2D(Circle.Center, Point) <= FMath::Square(Circle.Radius);
		});
	}

	template<typename TLine>
	bool Keep(TLine* Line, FRTSPlayerCommand& Command, const bool bValid)
	{
		if (not IsValid(Line))
		{
			return false;
		}
		if (not bValid || not FRTSPlacementValidator::ValidCost(Command.ResourceCosts, Line->GetPieceCount()))
		{
			Line->Destroy();
			return false;
		}
		Command.Target.Actor = Line;
		return true;
	}

	const UFieldConstructionAbilityComponent* FindBuilderAbility(const AActor& Builder, const int32 ConstructionType)
	{
		TInlineComponentArray<UFieldConstructionAbilityComponent*> Abilities(&Builder);
		for (const auto* const Ability : Abilities)
		{
			if (IsValid(Ability) && int32(Ability->GetConstructionType()) == ConstructionType)
			{
				return Ability;
			}
		}
		return nullptr;
	}

	/** @return The ability that judges its own ground, or null when the tiles decide as usual. */
	const UFieldConstructionAbilityComponent* FindOwnGroundAbility(const FRTSPlayerCommand& Command)
	{
		const AActor* const Builder = Command.Type != T::TrainerQueueFieldDefense
			&& Command.UnitOrderKind == K::FieldConstruction && not Command.Units.IsEmpty()
			? Command.Units[0].Unit.Resolve() : nullptr;
		const auto* const Ability = Builder ? FindBuilderAbility(*Builder, Command.CustomType) : nullptr;
		return Ability && Ability->GetChecksOwnGround() ? Ability : nullptr;
	}

	UStaticMesh* Preview(UWorld& World, const FRTSPlayerCommand& Command, bool& bRadius)
	{
		if (Command.Type == T::TrainerQueueFieldDefense)
		{
			auto* const Assets = FRTSPlacementValidator::Spawner(World);
			const auto Type = EBuildingExpansionType(Command.CustomType);
			return Assets && Global_GetIsFieldDefenseBxpType(Type) ? Assets->SyncGetBuildingExpansionPreviewMesh(Type) : nullptr;
		}
		auto* const Builder = Command.Units.IsEmpty() ? nullptr : Command.Units[0].Unit.Resolve();
		if (not Builder)
		{
			return nullptr;
		}
		if (Command.UnitOrderKind == K::CreateBuildingAtLocation)
		{
			auto* const Truck = Cast<ANomadicVehicle>(Builder);
			if (not Truck || not Truck->GetIsInTruckMode() || Truck->GetHasCommandInQueue(EAbilityID::IdCreateBuilding))
			{
				return nullptr;
			}
			const auto* const Component = Truck->GetRTSComponent();
			bRadius = not Component || Component->GetSubtypeAsNomadicSubtype() != ENomadicSubtype::Nomadic_GerHq;
			return Truck->GetPreviewMesh();
		}
		const auto* const Ability = FindBuilderAbility(*Builder, Command.CustomType);
		if (not Ability)
		{
			return nullptr;
		}
		bRadius = Ability->GetFieldConstructionData().bNeedsToBeWithinBuildRadii;
		return Ability->GetPreviewMesh();
	}

	// A player's own aiming aids are no obstacle: the host's preview still stands on the spot while its order runs.
	TArray<AActor*> PlacementAids(UWorld& World, const FRTSPlayerCommand& Command)
	{
		TArray<AActor*> Result;
		for (TActorIterator<ACPPConstructionPreview> It(&World); It; ++It)
		{
			Result.Add(*It);
		}
		for (TActorIterator<ABuildingGridOverlay> It(&World); It; ++It)
		{
			Result.Add(*It);
		}
		if (not Command.Units.IsEmpty())
		{
			Result.Add(Command.Units[0].Unit.Resolve());
		}
		return Result;
	}

	// The probe is built at the world origin and moved afterwards, like the preview's own overlay, so both line up.
	ABuildingGridOverlay* SpawnProbeGrid(UWorld& World)
	{
		const TActorIterator<ABuildingGridOverlay> Existing(&World);
		if (not Existing)
		{
			return nullptr;
		}
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Parameters.ObjectFlags |= RF_Transient;
		auto* const Grid = World.SpawnActor<ABuildingGridOverlay>(Existing->GetClass(), FTransform::Identity, Parameters);
		if (IsValid(Grid))
		{
			Grid->SetActorHiddenInGame(true);
		}
		return Grid;
	}

	float TileStep(const ABuildingGridOverlay& Grid)
	{
		FTransform First, Second;
		if (Grid.GetGridCount() > 1 && Grid.GetInstanceWorldTransform(0, First) && Grid.GetInstanceWorldTransform(1, Second))
		{
			return FMath::Abs(Second.GetLocation().X - First.GetLocation().X);
		}
		return Grid.GetCellSize();
	}

	void CoverTiles(ABuildingGridOverlay& Grid, const FRTSPlayerCommand& Command, UStaticMesh& Mesh,
		const FVector2D& Footprint, TArray<int32>& OutTiles)
	{
		if (Footprint.X > KINDA_SMALL_NUMBER && Footprint.Y > KINDA_SMALL_NUMBER)
		{
			FPreviewToGridHelpers::ComputeGridIndicesForFootprint_GridAligned(&Grid, Grid.GetActorLocation(),
				float(Footprint.X), float(Footprint.Y), OutTiles);
			return;
		}
		auto* const Shape = NewObject<UStaticMeshComponent>(&Grid);
		Shape->SetMobility(EComponentMobility::Movable);
		Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shape->SetCanEverAffectNavigation(false);
		Shape->SetStaticMesh(&Mesh);
		Shape->SetupAttachment(Grid.GetRootComponent());
		Shape->RegisterComponent();
		Shape->SetWorldLocationAndRotation(Grid.GetActorLocation(), Command.Rotation);
		if (Command.Type == T::TrainerQueueFieldDefense)
		{
			FPreviewToGridHelpers::ComputeGridIndicesUnderMeshSilhouette(&Grid, Shape,
				DeveloperSettings::GamePlay::Construction::FieldDefense::MinFootprintTileCoverage, OutTiles);
			return;
		}
		FPreviewToGridHelpers::ComputeGridIndicesUnderPreview(&Grid, Shape, OutTiles);
	}

	/**
	 * @brief Judge the tiles with the overlay the players aim with, so the host cannot refuse a spot shown in green.
	 * @param World Match authority.
	 * @param Command Validated pose.
	 * @param Mesh Host preview asset.
	 * @param OutSite Receives the covered tiles.
	 * @return False when another structure or obstacle takes up one of the tiles.
	 */
	bool TilesFree(UWorld& World, const FRTSPlayerCommand& Command, UStaticMesh& Mesh, FRTSPlacementSite& OutSite)
	{
		const auto Ignored = PlacementAids(World, Command);
		auto* const Grid = SpawnProbeGrid(World);
		if (not IsValid(Grid))
		{
			// The preview allows the spot as well when it has no grid.
			return true;
		}
		const float Step = TileStep(*Grid);
		if (Step <= KINDA_SMALL_NUMBER)
		{
			Grid->Destroy();
			return true;
		}
		OutSite.TileStep = Step;
		Grid->SetActorLocation(FVector(FMath::RoundToDouble(Command.Location.X / Step) * Step,
			FMath::RoundToDouble(Command.Location.Y / Step) * Step, Command.Location.Z));
		Grid->SetExtraOverlapActorsToIgnore(Ignored);
		TArray<int32> Indices;
		CoverTiles(*Grid, Command, Mesh, OutSite.Footprint, Indices);
		for (const int32 Index : Indices)
		{
			FTransform Tile;
			if (Grid->GetInstanceWorldTransform(Index, Tile))
			{
				OutSite.Tiles.Add(FVector2D(Tile.GetLocation()));
			}
		}
		Grid->SetConstructionPreviewSquares(Indices);
		const bool bFree = Grid->AreConstructionPreviewSquaresValid();
		Grid->Destroy();
		return bFree;
	}

	bool InRadius(const TArray<FCircle>& Zones, const FRTSPlacementSite& Place, const FVector& Location)
	{
		// The guest's structures and order are rounded to whole centimetres.
		constexpr double Rounding = 5.;
		return Zones.ContainsByPredicate([&Place, &Location](const FCircle& Circle)
		{
			return FBuildRadiusPlacementRules::GetIsAnySquareInRadius(Place.Tiles, FVector2D(Location),
				FVector2D(Circle.Center), Circle.Radius + Rounding);
		});
	}

	/**
	 * @brief Keep structures off cliffs. The preview judges the exact incline; this only has to stop an impossible
	 * site, so it must never be the stricter of the two.
	 * @param World Match authority.
	 * @param Place Judged tiles.
	 * @param Location Grounded order location.
	 * @return Whether every tile has ground near the height of the order.
	 */
	bool HasSupport(UWorld& World, const FRTSPlacementSite& Place, const FVector& Location)
	{
		constexpr double SlopeLimit = 15.;
		constexpr double Bumps = 2. * DeveloperSettings::GamePlay::Construction::FieldDefense::MaxHeightDeviationFromPlane;
		const double Tangent = FMath::Tan(FMath::DegreesToRadians(SlopeLimit));
		for (const FVector2D& Tile : Place.Tiles)
		{
			FVector Sample(Tile, Location.Z);
			const double Allowed = Tangent * FVector2D::Distance(Tile, FVector2D(Location)) + Bumps;
			if (not FRTSPlacementValidator::Ground(World, Sample) || FMath::Abs(Sample.Z - Location.Z) > Allowed)
			{
				return false;
			}
		}
		return true;
	}

	bool GroundPath(UWorld& World, const FRTSOrderIntent& Order, const TArray<FCircle>& Zones, TArray<FVector2D>& Path,
		double& Length, FVector& Start)
	{
		Length = 0;
		Start = Order.Anchors[0];
		for (auto Point : Order.Anchors)
		{
			if (not FRTSPlacementValidator::Ground(World, Point) || not Contains(Zones, Point))
			{
				return false;
			}
			if (not Path.IsEmpty())
			{
				Length += FVector2D::Distance(FVector2D(Point), Path.Last());
			}
			else
			{
				Start = Point;
			}
			Path.Add(FVector2D(Point));
		}
		return true;
	}
}

bool FRTSPlacementValidator::ValidCost(const TMap<ERTSResourceType, int32>& Costs, const int32 Pieces)
{
	if (Pieces < 1 || Pieces > FRTSOrderLines::Limit || Costs.IsEmpty())
	{
		return false;
	}
	for (const auto& Pair : Costs)
	{
		if (Pair.Value < 0 || Pair.Value > MAX_int32 / Pieces)
		{
			return false;
		}
	}
	return true;
}

ARTSAsyncSpawner* FRTSPlacementValidator::Spawner(UWorld& World)
{
	const auto* const Controller = Cast<ACPPController>(World.GetFirstPlayerController());
	if (Controller && IsValid(Controller->GetRTSAsyncSpawner()))
	{
		return Controller->GetRTSAsyncSpawner();
	}
	TActorIterator<ARTSAsyncSpawner> It(&World);
	return It ? *It : nullptr;
}

bool FRTSPlacementValidator::Ground(UWorld& World, FVector& Location)
{
	const auto* const Map = FRTS_Statics::GetFowManager(&World);
	if (not IsValid(Map) || Location.ContainsNaN() || Map->GetMapExtent() <= 0)
	{
		return false;
	}
	const FVector Offset = Location - Map->GetActorLocation();
	if (not RTSOrderRules::InMap(Offset, Map->GetMapExtent()))
	{
		return false;
	}
	constexpr double Height = 100000.;
	const FVector Center(Location.X, Location.Y, Map->GetActorLocation().Z);
	FHitResult Hit;
	if (not World.LineTraceSingleByChannel(Hit, Center + FVector::UpVector * Height, Center - FVector::UpVector * Height,
		COLLISION_TRACE_LANDSCAPE))
	{
		return false;
	}
	Location = Hit.ImpactPoint;
	return true;
}

bool FRTSPlacementValidator::GroundOrRuinFloor(UWorld& World, FVector& Location)
{
	const FVector Wanted = Location;
	if (not Ground(World, Location))
	{
		return false;
	}
	const auto* const Ruins = World.GetSubsystem<UClimbableRuinSubsystem>();
	if (IsValid(Ruins) && Ruins->GetIsUpstairs(Wanted))
	{
		Location = Wanted;
	}
	return true;
}

bool FRTSPlacementValidator::Site(UWorld& World, const FRTSPlayerCommand& Command, UStaticMesh& Mesh, const bool bNeedsRadius,
	FRTSPlacementSite* const OutSite)
{
	using namespace RTSOrderSites;
	FRTSPlacementSite Local;
	FRTSPlacementSite& Place = OutSite ? *OutSite : Local;
	if (const auto* const OwnGround = FindOwnGroundAbility(Command))
	{
		if (not OwnGround->GetPlacementRefusal(Command.Location, Command.Rotation.Yaw).IsEmpty())
		{
			Place.Refusal = TEXT("builder_ground");
		}
		else if (bNeedsRadius && not Contains(Radii(World, Command.IssuingPlayer, false), Command.Location))
		{
			Place.Refusal = TEXT("radius");
		}
		return Place.Refusal == nullptr;
	}
	if (not TilesFree(World, Command, Mesh, Place))
	{
		Place.Refusal = TEXT("occupied");
	}
	else if (bNeedsRadius && not InRadius(Radii(World, Command.IssuingPlayer, false), Place, Command.Location))
	{
		Place.Refusal = TEXT("radius");
	}
	// The preview lets field constructions stand on any slope.
	else if (Command.UnitOrderKind != K::FieldConstruction && not HasSupport(World, Place, Command.Location))
	{
		Place.Refusal = TEXT("slope");
	}
	return Place.Refusal == nullptr;
}

bool FRTSPlacementValidator::Static(UWorld& World, FRTSPlayerCommand& Command, ERTSOrderReason& OutReason)
{
	bool bRadius = true;
	auto* const Mesh = RTSOrderSites::Preview(World, Command, bRadius);
	FRTSPlacementSite Place;
	if (IsValid(Mesh) && not Site(World, Command, *Mesh, bRadius, &Place))
	{
		OutReason = ERTSOrderReason::Placement;
	}
	if (not IsValid(Mesh) || Place.Refusal)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_ORDER site refused check=%s player=%d type=%u kind=%u custom=%d tiles=%d at=%s"),
			Place.Refusal ? Place.Refusal : TEXT("builder"), Command.IssuingPlayer, uint32(Command.Type),
			uint32(Command.UnitOrderKind), Command.CustomType, Place.Tiles.Num(), *Command.Location.ToCompactString());
		return false;
	}
	auto* const Preview = World.SpawnActor<AStaticPreviewMesh>(Command.Location, Command.Rotation);
	if (not IsValid(Preview))
	{
		return false;
	}
	const TActorIterator<ACPPConstructionPreview> Style(&World);
	if (Style)
	{
		Preview->SetPreviewMesh(Mesh, Style->GetStaticPreviewMaterial());
	}
	else
	{
		Preview->GetPreviewMeshComponent()->SetStaticMesh(Mesh);
	}
	Reserve(*Preview, Command, Place);
	Command.Target.Actor = Preview;
	return true;
}

void FRTSPlacementValidator::Reserve(AStaticPreviewMesh& Preview, const FRTSPlayerCommand& Command,
	const FRTSPlacementSite& Place)
{
	if (Command.Type != ERTSPlayerCommandType::TrainerQueueFieldDefense)
	{
		return;
	}
	if (not Place.Tiles.IsEmpty())
	{
		// Later previews see exactly the tiles that this player saw in green as taken.
		Preview.BlockPlacementTiles(Place.Tiles, Place.TileStep, Command.Location.Z);
		return;
	}
	const auto Bounds = Preview.GetComponentsBoundingBox(true);
	Preview.BlockPlacementFootprint(FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max)), Command.Location.Z);
}

bool FRTSPlacementValidator::Line(UWorld& World, const FRTSOrderIntent& Order, FRTSPlayerCommand& Command)
{
	using namespace RTSOrderSites;
	const auto Zones = Radii(World, Command.IssuingPlayer, true);
	if (Zones.IsEmpty() || Order.Anchors.Num() < 2)
	{
		return false;
	}
	TArray<FVector2D> Path;
	double Length = 0;
	FVector Start;
	if (not GroundPath(World, Order, Zones, Path, Length, Start))
	{
		return false;
	}
	if (Length <= 0)
	{
		return false;
	}
	if (Order.Type == T::StartFieldTrench)
	{
		const auto* const Defaults = GetDefault<UFieldTrenchPlacementComponent>();
		if (Length > Defaults->MaximumTrenchLength)
		{
			return false;
		}
		auto* const Class = Defaults->TrenchClass.LoadSynchronous();
		auto* const Trench = World.SpawnActor<ARTSFieldTrench>(Class ? Class : ARTSFieldTrench::StaticClass(), Start, FRotator::ZeroRotator);
		return Trench && TrenchPlan(*Trench, Path, Command, Defaults->MaximumSlope);
	}
	const auto* const Defaults = GetDefault<UBarbedWirePlacementComponent>();
	if (Order.Subtype > 1 || Length > Defaults->MaximumLineLength)
	{
		return false;
	}
	const auto Class = Defaults->ResolveLineClass(EBarrierLineKind(Order.Subtype));
	auto* const Barrier = World.SpawnActor<ARTSBarbedWireLine>(Class, Start, FRotator::ZeroRotator);
	if (not Barrier)
	{
		return false;
	}
	const auto Spans = ARTSBarbedWireLine::PlanAlongPath(Path, Barrier->GetPieceLength(), Defaults->MaximumLineLength,
		false, Barrier->GetClosingFit());
	Barrier->SetPlannedPieces(Spans, Start.Z);
	for (int32 Index = 0; Index < Barrier->GetPieceCount(); ++Index)
	{
		const auto& Piece = Barrier->GetPieces()[Index];
		if (not Piece.bHasGround || Piece.SlopeDegrees > Defaults->MaximumSlope || Barrier->GetIsPieceOnObstacle(Piece)
			|| not Contains(Zones, Piece.GroundTransform.GetLocation()) || Barrier->GetIsPieceStackedOnOwnKind(Index))
		{
			return Keep(Barrier, Command, false);
		}
	}
	return Keep(Barrier, Command, true);
}

namespace RTSOrderSites
{
	// What a client's trench joins at one end of its path; at most one of the two is set.
	struct FTrenchJoin
	{
		FFieldTrenchAnchorHandle Anchor;
		FFieldTrenchSideJoin Side;

		TOptional<FFieldTrenchOpenPort> GetPort() const
		{
			if (const auto* const Component = Anchor.Get())
			{
				return Component->GetAnchorPort(Anchor.AnchorIndex);
			}
			return Side.IsSet() ? Side.Plan.BranchPort : TOptional<FFieldTrenchOpenPort>();
		}
	};

	FTrenchJoin FindTrenchJoin(const ARTSFieldTrench& Trench, const FVector2D& Point, const int32 Player,
		const FTrenchJoin& Other)
	{
		constexpr float SnapTolerance = 2.f;
		FTrenchJoin Join;
		if (const auto* const Anchors = Trench.GetWorld()->GetSubsystem<UFieldTrenchAnchorSubsystem>())
		{
			Join.Anchor = Anchors->FindFreeAnchorNear(Point, SnapTolerance, Player, Other.Anchor);
		}
		if (Join.Anchor.IsSet())
		{
			return Join;
		}
		// The client's trench may join the side of one of the player's trenches: the same join is found again.
		for (TActorIterator<ARTSFieldTrench> Joined(Trench.GetWorld()); Joined; ++Joined)
		{
			if (*Joined == &Trench || Joined->GetOwningPlayer() != Player)
			{
				continue;
			}
			Join.Side = Joined->FindSideJoinAtBranchPort(Point, Other.Side);
			if (Join.Side.IsSet())
			{
				break;
			}
		}
		return Join;
	}

	// The trench between two joins; empty when it does not end on one, or the pieces do not fit between them.
	TArray<FFieldTrenchPiecePlacement> PlanLink(ARTSFieldTrench& Trench, const TArray<FVector2D>& Path, const int32 Player,
		const FTrenchJoin& Start, FFieldTrenchPlanOptions Options, const float MaximumLength)
	{
		const FTrenchJoin End = Options.StartPort.IsSet() ? FindTrenchJoin(Trench, Path.Last(), Player, Start) : FTrenchJoin();
		Options.EndPort = End.GetPort();
		if (not Options.EndPort.IsSet())
		{
			return {};
		}
		Trench.SetEndAnchor(End.Anchor);
		Trench.SetEndSideJoin(End.Side);
		const float Height = Trench.GetActorLocation().Z;
		auto Pieces = Trench.PlanOnGround(Path, MaximumLength, Height, Options);
		if (Pieces.IsEmpty())
		{
			// The client's copies of the trenches lie on whole centimetres, which can just fit where these do not.
			Options.bAllowsRoundedPorts = true;
			Pieces = Trench.PlanOnGround(Path, MaximumLength, Height, Options);
		}
		if (Pieces.IsEmpty())
		{
			Trench.SetEndAnchor(FFieldTrenchAnchorHandle());
			Trench.SetEndSideJoin(FFieldTrenchSideJoin());
		}
		return Pieces;
	}
}

bool FRTSPlacementValidator::TrenchPlan(ARTSFieldTrench& Trench, const TArray<FVector2D>& Path,
	FRTSPlayerCommand& Command, const float MaxSlope)
{
	using namespace RTSOrderSites;
	if (Path.IsEmpty())
	{
		return Keep(&Trench, Command, false);
	}
	const FTrenchJoin Start = FindTrenchJoin(Trench, Path[0], Command.IssuingPlayer, FTrenchJoin());
	Trench.SetStartAnchor(Start.Anchor);
	Trench.SetStartSideJoin(Start.Side);
	FFieldTrenchPlanOptions Options;
	Options.StartPort = Start.GetPort();
	const float MaximumLength = GetDefault<UFieldTrenchPlacementComponent>()->MaximumTrenchLength;
	auto Pieces = PlanLink(Trench, Path, Command.IssuingPlayer, Start, Options, MaximumLength);
	if (Pieces.IsEmpty())
	{
		Pieces = Trench.PlanOnGround(Path, MaximumLength, Trench.GetActorLocation().Z, Options);
	}
	Trench.SetPlannedPieces(Pieces);
	const auto Zones = Radii(*Trench.GetWorld(), Command.IssuingPlayer, true);
	for (const auto& Piece : Trench.GetPieces())
	{
		if (Piece.SlopeDegrees > MaxSlope || not Contains(Zones, Piece.GroundTransform.GetLocation())
			|| FShieldRailTrackMask::GetIsSiteOnTrack(
				Trench.GetWorld(), Piece.GroundTransform, FVector2D(FShieldRailTrackMask::TrenchHalfSize)))
		{
			return Keep(&Trench, Command, false);
		}
	}
	return Keep(&Trench, Command, true);
}

bool FRTSPlacementValidator::Committed(const FRTSPlayerCommand& Command)
{
	using namespace RTSOrderSites;
	using S = EBuildingExpansionStatus;
	auto* const Target = Command.Target.Resolve();
	if (Command.Type == T::StartBarrierLine)
	{
		const auto* const Barrier = Cast<ARTSBarbedWireLine>(Target);
		return Barrier && Barrier->GetIsUnderConstruction() && Barrier->GetOwningPlayer() == Command.IssuingPlayer;
	}
	if (Command.Type == T::StartFieldTrench)
	{
		const auto* const Trench = Cast<ARTSFieldTrench>(Target);
		return Trench && Trench->GetPieceCount() && Trench->GetOwningPlayer() == Command.IssuingPlayer;
	}
	if (Command.Type == T::CancelBxpConstruction || Command.Type == T::CancelBxpPlacement)
	{
		return not IsValid(Target) || Target->IsActorBeingDestroyed();
	}
	if (Command.Type != T::StartBxpConstruction)
	{
		return true;
	}
	auto* const Expansion = Cast<ABuildingExpansion>(Target);
	if (not IsValid(Expansion))
	{
		return false;
	}
	const S State = Expansion->GetBuildingExpansionStatus();
	if (State == S::BXS_Built || State == S::BXS_BeingUnpacked
		|| (State == S::BXS_BeingBuild && Expansion->GetIsUnfinishedPaidConstruction()))
	{
		return true;
	}
	return false;
}

void FRTSPlacementValidator::Finish(const FRTSPlayerCommand& Command, FRTSOrderReceipt& Result)
{
	using namespace RTSOrderSites;
	auto* const Target = Command.Target.Resolve();
	const bool bPlacement = Command.Type >= T::TrainerQueueFieldDefense && Command.Type < T::ExecuteGlobalAbility;
	if (not bPlacement && Command.UnitOrderKind < K::FieldConstruction)
	{
		return;
	}
	if (Result.Accepted)
	{
		Result.Job = Result.Id;
		return;
	}
	Result.Reason = ERTSOrderReason::Placement;
	if (Target && (Target->IsA<AStaticPreviewMesh>() || Command.Type == T::StartBarrierLine || Command.Type == T::StartFieldTrench))
	{
		Target->Destroy();
	}
}
