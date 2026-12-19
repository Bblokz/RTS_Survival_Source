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
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorSubsystem.h"
#include "RTS_Survival/Buildings/FieldTrench/Anchors/FieldTrenchAnchorComponent.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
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
		TInlineComponentArray<UFieldConstructionAbilityComponent*> Abilities(Builder);
		for (const auto* const Ability : Abilities)
		{
			if (IsValid(Ability) && int32(Ability->GetConstructionType()) == Command.CustomType)
			{
				bRadius = Ability->GetFieldConstructionData().bNeedsToBeWithinBuildRadii;
				return Ability->GetPreviewMesh();
			}
		}
		return nullptr;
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

bool FRTSPlacementValidator::Site(UWorld& World, const FRTSPlayerCommand& Command, UStaticMesh& Mesh, const bool bNeedsRadius)
{
	using namespace RTSOrderSites;
	if (bNeedsRadius && not Contains(Radii(World, Command.IssuingPlayer, false), Command.Location))
	{
		return false;
	}
	const auto Bounds = Mesh.GetBounds();
	const FVector Extent = Bounds.BoxExtent;
	const FQuat Orientation = Command.Rotation.Quaternion();
	const FVector Center = Command.Location + Orientation.RotateVector(Bounds.Origin);
	constexpr double SlopeLimit = 15.;
	const double Tangent = FMath::Tan(FMath::DegreesToRadians(SlopeLimit));
	for (const double East : {-Extent.X, Extent.X})
	{
		for (const double North : {-Extent.Y, Extent.Y})
		{
			FVector Sample = Center + Orientation.RotateVector(FVector(East, North, 0));
			if (not Ground(World, Sample) || FMath::Abs(Sample.Z - Command.Location.Z) > Tangent * Extent.Size2D())
			{
				return false;
			}
		}
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(COLLISION_OBJ_BUILDING_PLACEMENT);
	FCollisionQueryParams Query;
	if (not Command.Units.IsEmpty())
	{
		Query.AddIgnoredActor(Command.Units[0].Unit.Resolve());
	}
	return not World.OverlapAnyTestByObjectType(Center, Orientation, Objects, FCollisionShape::MakeBox(Extent), Query);
}

bool FRTSPlacementValidator::Static(UWorld& World, FRTSPlayerCommand& Command)
{
	bool bRadius = true;
	auto* const Mesh = RTSOrderSites::Preview(World, Command, bRadius);
	if (not IsValid(Mesh) || not Site(World, Command, *Mesh, bRadius))
	{
		return false;
	}
	auto* const Preview = World.SpawnActor<AStaticPreviewMesh>(Command.Location, Command.Rotation);
	if (not IsValid(Preview))
	{
		return false;
	}
	Preview->GetPreviewMeshComponent()->SetStaticMesh(Mesh);
	if (Command.Type == ERTSPlayerCommandType::TrainerQueueFieldDefense)
	{
		const auto Bounds = Preview->GetComponentsBoundingBox(true);
		Preview->BlockPlacementFootprint(FBox2D(FVector2D(Bounds.Min), FVector2D(Bounds.Max)), Command.Location.Z);
	}
	Command.Target.Actor = Preview;
	return true;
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

bool FRTSPlacementValidator::TrenchPlan(ARTSFieldTrench& Trench, const TArray<FVector2D>& Path,
	FRTSPlayerCommand& Command, const float MaxSlope)
{
	using namespace RTSOrderSites;
	const auto* const Anchors = Trench.GetWorld()->GetSubsystem<UFieldTrenchAnchorSubsystem>();
	constexpr float SnapTolerance = 2.f;
	FFieldTrenchPlanOptions Options;
	if (Anchors)
	{
		const auto Anchor = Anchors->FindFreeAnchorNear(Path[0], SnapTolerance, Command.IssuingPlayer);
		if (const auto* const Component = Anchor.Get())
		{
			Options.StartPort = Component->GetAnchorPort(Anchor.AnchorIndex);
			Trench.SetStartAnchor(Anchor);
		}
	}
	const auto Pieces = Trench.PlanOnGround(Path, GetDefault<UFieldTrenchPlacementComponent>()->MaximumTrenchLength,
		Trench.GetActorLocation().Z, Options);
	Trench.SetPlannedPieces(Pieces);
	const auto Zones = Radii(*Trench.GetWorld(), Command.IssuingPlayer, true);
	for (const auto& Piece : Trench.GetPieces())
	{
		if (Piece.SlopeDegrees > MaxSlope || not Contains(Zones, Piece.GroundTransform.GetLocation()))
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
