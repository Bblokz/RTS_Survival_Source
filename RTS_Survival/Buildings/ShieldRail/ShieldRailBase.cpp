// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailBase.h"

#include "Magazine/ShieldRailMagazineComponent.h"
#include "Magazine/ShieldRailShellBehaviours.h"

#include "Roundhouse/ShieldRailRoundhouseComponent.h"

#include "DropOff/ShieldRailCartComponent.h"
#include "DropOff/ShieldRailCraneYardComponent.h"

#include "ShieldRailAmmoComponent.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "ShieldRailBuildings.h"
#include "ShieldRailGround.h"
#include "ShieldRailHQBaysComponent.h"
#include "ShieldRailLayout.h"
#include "ShieldRailLoopOutline.h"
#include "ShieldRailObstacles.h"
#include "ShieldRailPathLines.h"
#include "ShieldRailPieceSet.h"
#include "ShieldRailPlateActor.h"
#include "ShieldRailSettings.h"
#include "ShieldRailShed.h"
#include "ShieldRailSupplyComponent.h"
#include "ShieldRailNetPart.h"
#include "ShieldRailTrackActor.h"
#include "ShieldRailTrafficComponent.h"
#include "SupplyLine/ShieldRailSupplyTrain.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailBase, Log, All);

namespace ShieldRailBasePrivate
{
	// The top of a platform over the ground, as the plateaus of the other Soviet buildings.
	constexpr double PlateTop = 12.0;
	// How deep the sides of a platform go, less some earth to stand in.
	constexpr double DeepestSkirt = 100.0;
	// How far a platform may rise over the ground in its middle to clear a bump at its edge.
	constexpr double LargestLift = 60.0;

	const UShieldRailSettings& GetSettings()
	{
		return *GetDefault<UShieldRailSettings>();
	}

	double GetPaidMetres(const double Length, const double FreeMetres)
	{
		return FMath::Max(0.0, Length / 100.0 - FreeMetres);
	}

	bool GetIsStanding(const FShieldRailTenant& Tenant)
	{
		const AActor* Building = Tenant.Building.Get();
		return IsValid(Building) && RTSFunctionLibrary::RTSIsValid(const_cast<AActor*>(Building));
	}
}

AShieldRailBase::AShieldRailBase()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetCanBeDamaged(false);
	M_Traffic = CreateDefaultSubobject<UShieldRailTrafficComponent>(TEXT("Traffic"));
	M_Carts = CreateDefaultSubobject<UShieldRailCartComponent>(TEXT("Carts"));
	M_Net = CreateDefaultSubobject<UShieldRailNetComponent>(TEXT("Net"));
	M_PathLines = CreateDefaultSubobject<UShieldRailPathLinesComponent>(TEXT("PathLines"));
}

AShieldRailBase* AShieldRailBase::FindForPlayer(const UWorld* World, const int32 Player)
{
	if (not IsValid(World))
	{
		return nullptr;
	}
	for (TActorIterator<AShieldRailBase> Base(World); Base; ++Base)
	{
		if (Base->M_Player == Player)
		{
			return *Base;
		}
	}
	return nullptr;
}

AShieldRailBase* AShieldRailBase::FindOrSpawnForPlayer(UWorld& World, const int32 Player)
{
	return FRTSNetRole::GetIsConnectedClient(&World) ? nullptr : NetCopy_FindOrSpawnForPlayer(World, Player);
}

void AShieldRailBase::NetCopy_Show(TArray<FShieldRailPlatform> Platforms, FShieldRailNetwork Network)
{
	M_State.Restore(MoveTemp(Platforms), MoveTemp(Network));
	ShowBase();
}

AShieldRailBase* AShieldRailBase::NetCopy_FindOrSpawnForPlayer(UWorld& World, const int32 Player)
{
	if (AShieldRailBase* Known = FindForPlayer(&World, Player))
	{
		return Known;
	}
	AShieldRailBase* Base = World.SpawnActor<AShieldRailBase>();
	if (IsValid(Base))
	{
		Base->M_Player = Player;
		Base->SpawnViews();
	}
	return Base;
}

void AShieldRailBase::SpawnViews()
{
	M_PieceSet = ShieldRailBasePrivate::GetSettings().PieceSet.LoadSynchronous();
	M_Ground = MakeShared<FShieldRailGround>(*GetWorld());
	M_Terrain.GroundHeight = [Ground = M_Ground](const FVector2D& Point) { return Ground->GetHeight(Point); };
	M_TrackActor = GetWorld()->SpawnActor<AShieldRailTrackActor>();
	M_PlateActor = GetWorld()->SpawnActor<AShieldRailPlateActor>();
	M_Shed = AShieldRailShed::SpawnShed(*this);
	if (GetIsValidTrackActor())
	{
		M_TrackActor->SetPieceSet(M_PieceSet);
	}
	if (GetIsValidPlateActor())
	{
		M_PlateActor->SetPieceSet(M_PieceSet);
	}
}

void AShieldRailBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_TrackActor))
	{
		M_TrackActor->Destroy();
	}
	if (IsValid(M_PlateActor))
	{
		M_PlateActor->Destroy();
	}
	if (IsValid(M_Shed))
	{
		M_Shed->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

bool AShieldRailBase::GetIsValidTrackActor() const
{
	if (IsValid(M_TrackActor))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_TrackActor", "GetIsValidTrackActor", this);
	return false;
}

bool AShieldRailBase::GetIsValidPlateActor() const
{
	if (IsValid(M_PlateActor))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_PlateActor", "GetIsValidPlateActor", this);
	return false;
}

double AShieldRailBase::FindExitYaw(const FVector& Location, const double PreferredYaw)
{
	// The strip that the exit track, its bends and the front of the loop take.
	constexpr double StripDistance = 3300.0;
	const FVector2D StripHalfExtent(1250.0, 1900.0);
	BeginPlanning();
	double Best = PreferredYaw;
	double LeastUneven = UE_DOUBLE_BIG_NUMBER;
	for (const double Turn : {0.0, 90.0, -90.0, 180.0})
	{
		FShieldRailRegion Strip;
		Strip.YawDegrees = PreferredYaw + Turn;
		Strip.Centre = FVector2D(Location) + FVector2D(StripDistance, 0.0).GetRotated(Strip.YawDegrees);
		Strip.HalfExtent = StripHalfExtent;
		if (not GetIsGroundFree(Strip))
		{
			continue;
		}
		const double Unevenness = GetUnevenness(Strip);
		if (Unevenness <= ShieldRailBasePrivate::LargestLift)
		{
			return Strip.YawDegrees;
		}
		if (Unevenness < LeastUneven)
		{
			LeastUneven = Unevenness;
			Best = Strip.YawDegrees;
		}
	}
	return Best;
}

void AShieldRailBase::SetHeadquarters(const FVector& Location, const double YawDegrees)
{
	FShieldRailPlatform Platform;
	Platform.Region = ShieldRailBuildings::MakeHQRegion(1, FVector2D(Location), YawDegrees);
	if (not FindTopHeight(Platform.Region, Platform.TopHeight))
	{
		// The HQ stands where it stands: its platform follows, however uneven the ground is.
		Platform.TopHeight = Location.Z + ShieldRailBasePrivate::PlateTop;
	}
	M_Tenants.Reset();
	M_State.SetHeadquarters(Platform);
	OnStateChanged();
}

void AShieldRailBase::BeginPlanning(
	const TArray<FShieldRailObstacle>& ExtraBlockedAreas, const TArray<const AActor*>& IgnoredActors,
	const TArray<FVector2D>& PointsOfInterest)
{
	const FShieldRailPlatform* HQ = M_State.FindHQ();
	if (HQ == nullptr)
	{
		return;
	}
	FShieldRailObstacleQuery Query;
	Query.Regions = M_State.GetRegions();
	Query.Area = ShieldRailObstacles::GetAreaAround(Query.Regions, PointsOfInterest);
	Query.Height = HQ->TopHeight;
	Query.IgnoredActors = IgnoredActors;
	M_Terrain.BlockedAreas = ExtraBlockedAreas;
	M_IgnoredActors.Reset();
	Algo::Transform(IgnoredActors, M_IgnoredActors, [](const AActor* Actor) { return MakeWeakObjectPtr(Actor); });
	ShieldRailObstacles::AddFromWorld(*GetWorld(), Query, M_Terrain);
}

bool AShieldRailBase::FindTopHeight(const FShieldRailRegion& Region, double& OutTopHeight) const
{
	using namespace ShieldRailBasePrivate;
	const FVector2D Range = M_Ground->GetRange(Region.Centre, Region.YawDegrees, Region.HalfExtent);
	// Plates that touch are one floor.
	for (const FShieldRailPlatform& Platform : M_State.GetPlatforms())
	{
		if (ShieldRailLoopOutline::GetDoPlatesTouch(Platform.Region, Region))
		{
			OutTopHeight = Platform.TopHeight;
			return OutTopHeight >= Range.Y && OutTopHeight - Range.X <= DeepestSkirt;
		}
	}
	OutTopHeight = Range.Y + PlateTop;
	return OutTopHeight - Range.X <= DeepestSkirt &&
		OutTopHeight - M_Ground->GetHeight(Region.Centre) <= LargestLift;
}

bool AShieldRailBase::GetIsGroundFree(const FShieldRailRegion& Region) const
{
	const FShieldRailObstacle Outline = Region.GetOutline();
	const bool bIsBlocked = M_Terrain.BlockedAreas.ContainsByPredicate([&Outline](const FShieldRailObstacle& Area)
	{
		return Outline.GetDoesOverlap(Area, 0.0);
	});
	double TopHeight = 0.0;
	return not bIsBlocked && FindTopHeight(Region, TopHeight);
}

FString AShieldRailBase::DescribeRefusedGround(const TArray<FShieldRailRegion>& Regions) const
{
	constexpr int32 NamedBlockerCount = 4;
	TMap<int32, int32> HitsOfArea;
	int32 SteepCount = 0;
	int32 BlockedCount = 0;
	for (const FShieldRailRegion& Region : Regions)
	{
		const FShieldRailObstacle Outline = Region.GetOutline();
		bool bIsBlocked = false;
		for (int32 AreaIndex = 0; AreaIndex < M_Terrain.BlockedAreas.Num(); ++AreaIndex)
		{
			if (Outline.GetDoesOverlap(M_Terrain.BlockedAreas[AreaIndex], 0.0))
			{
				++HitsOfArea.FindOrAdd(AreaIndex);
				bIsBlocked = true;
			}
		}
		double TopHeight = 0.0;
		BlockedCount += bIsBlocked ? 1 : 0;
		SteepCount += FindTopHeight(Region, TopHeight) ? 0 : 1;
	}
	HitsOfArea.ValueSort([](const int32 Left, const int32 Right) { return Left > Right; });
	FString Text = FString::Printf(TEXT("areas=%d blocked=%d steep=%d"),
	                               M_Terrain.BlockedAreas.Num(), BlockedCount, SteepCount);
	int32 NamedCount = 0;
	for (const TPair<int32, int32>& Hits : HitsOfArea)
	{
		if (NamedCount++ >= NamedBlockerCount)
		{
			break;
		}
		const FShieldRailObstacle& Area = M_Terrain.BlockedAreas[Hits.Key];
		Text += FString::Printf(TEXT(" [x%d at=%.0f,%.0f radius=%.0f %s]"), Hits.Value, Area.BoundsCentre.X,
		                        Area.BoundsCentre.Y, Area.BoundsRadius,
		                        *ShieldRailObstacles::GetNameAt(*GetWorld(), Area.BoundsCentre));
	}
	return Text;
}

double AShieldRailBase::GetUnevenness(const FShieldRailRegion& Region) const
{
	const FVector2D Range = M_Ground->GetRange(Region.Centre, Region.YawDegrees, Region.HalfExtent);
	return Range.Y - Range.X;
}

FShieldRailBuildingPlan AShieldRailBase::PlanBuilding(
	const FShieldRailBuilding& Building, const FVector2D& ActorLocation, const double ActorYawDegrees,
	const FShieldRailPlanOptions& Options) const
{
	FShieldRailBuildingPlan Plan;
	Plan.Type = Building.Type;
	FShieldRailPlatform Platform;
	Platform.Region = Building.MakeRegion(M_State.GetNextRegionId(), ActorLocation, ActorYawDegrees);
	if (not FindTopHeight(Platform.Region, Platform.TopHeight))
	{
		Plan.Purchase.Refusal = EShieldRailRefusal::TooSteep;
		return Plan;
	}
	Plan.Site = FTransform(FRotator(0.0, ActorYawDegrees, 0.0),
	                       FVector(ActorLocation, Platform.TopHeight
	                               - (Building.bIsOriginOnPlate ? 0.0 : ShieldRailBasePrivate::PlateTop)));
	FShieldRailTerrain Terrain = M_Terrain;
	if (Building.GetHasSupplyLine())
	{
		Terrain.WholeMap = GetWholeMap();
	}
	Plan.Purchase = M_State.PlanRegion(Platform, Terrain, Options);
	return Plan;
}

TSharedPtr<const FShieldRailWholeMap> AShieldRailBase::GetWholeMap() const
{
	// Previews plan while the mouse moves, and this looks at everything on the map.
	constexpr double KeptSeconds = 5.0;
	const double Now = GetWorld()->GetTimeSeconds();
	if (M_WholeMap.IsValid() && Now - M_WholeMapTime < KeptSeconds)
	{
		return M_WholeMap;
	}
	const AFowManager* FowManager = FRTS_Statics::GetFowManager(this);
	const FShieldRailPlatform* HQ = M_State.FindHQ();
	if (HQ == nullptr || not IsValid(FowManager) || FowManager->GetMapExtent() <= 0.f)
	{
		return nullptr;
	}
	const double StartTime = FPlatformTime::Seconds();
	const TSharedRef<FShieldRailWholeMap> Map = MakeShared<FShieldRailWholeMap>();
	const FVector2D Centre(FowManager->GetActorLocation());
	const FVector2D Half(FowManager->GetMapExtent());
	Map->PlayArea = FBox2D(Centre - Half, Centre + Half);
	FShieldRailObstacleQuery Query;
	Query.Regions = M_State.GetRegions();
	Query.Area = Map->PlayArea;
	Query.Height = HQ->TopHeight;
	for (const TWeakObjectPtr<const AActor>& Actor : M_IgnoredActors)
	{
		Query.IgnoredActors.Add(Actor.Get());
	}
	FShieldRailTerrain Terrain;
	Terrain.GroundHeight = M_Terrain.GroundHeight;
	ShieldRailObstacles::AddFromWorld(*GetWorld(), Query, Terrain);
	Map->BlockedAreas = MoveTemp(Terrain.BlockedAreas);
	UE_LOG(LogShieldRailBase, Verbose, TEXT("SHIELD_RAIL_WHOLE_MAP metres=%.0f obstacles=%d ms=%.1f"),
	       Half.X / 50.0, Map->BlockedAreas.Num(), (FPlatformTime::Seconds() - StartTime) * 1000.0);
	M_WholeMap = Map;
	M_WholeMapTime = Now;
	return M_WholeMap;
}

bool AShieldRailBase::CommitPlate(const FShieldRailBuildingPlan& Plan)
{
	const FShieldRailPurchase& Purchase = Plan.Purchase;
	if (Plan.bIsRebuild || not M_State.Commit(Purchase))
	{
		return false;
	}
	UE_LOG(LogShieldRailBase, Log, TEXT("SHIELD_RAIL_PLATE player=%d region=%d at=%s track_m=%.0f"), M_Player,
	       Purchase.Platform.Region.Id, *Purchase.Platform.Region.Centre.ToString(), Purchase.NewTrackLength / 100.0);
	OnStateChanged();
	return true;
}

FShieldRailBuildingPlan AShieldRailBase::PlanRebuild(const EBuildingExpansionType Type) const
{
	FShieldRailBuildingPlan Plan;
	Plan.Type = Type;
	Plan.Purchase.Refusal = EShieldRailRefusal::NotConnected;
	const FShieldRailTenant* Empty = M_Tenants.FindByPredicate([Type](const FShieldRailTenant& Tenant)
	{
		return Tenant.Type == Type && not ShieldRailBasePrivate::GetIsStanding(Tenant);
	});
	if (Empty != nullptr && not M_State.GetIsHQLost())
	{
		Plan.bIsRebuild = true;
		Plan.Site = Empty->Site;
		Plan.Purchase.Platform = *M_State.FindPlatform(Empty->RegionId);
	}
	return Plan;
}

bool AShieldRailBase::CommitBuilding(const FShieldRailBuildingPlan& Plan, AActor& Building)
{
	if (not Plan.GetIsAllowed() || (not Plan.bIsRebuild && not M_State.Commit(Plan.Purchase)))
	{
		return false;
	}
	const int32 RegionId = Plan.Purchase.Platform.Region.Id;
	M_Tenants.RemoveAll([RegionId](const FShieldRailTenant& Tenant) { return Tenant.RegionId == RegionId; });
	FShieldRailTenant& Tenant = M_Tenants.AddDefaulted_GetRef();
	Tenant.RegionId = RegionId;
	Tenant.Type = Plan.Type;
	Tenant.Site = Plan.Site;
	Tenant.Building = &Building;
	UShieldRailSupplyComponent::FindOrAdd(Building, RegionId);
	const bool bIsRoundhouse = Plan.Type == EBuildingExpansionType::BTX_RusRailRoundhouse;
	if (bIsRoundhouse)
	{
		UShieldRailRoundhouseComponent::FindOrAdd(Building, *this, RegionId);
	}
	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(Plan.Type);
	if (Design != nullptr && Design->GetHasOwnAmmoCar())
	{
		UShieldRailAmmoComponent::FindOrAdd(Building, *this, RegionId);
	}
	if (Design != nullptr && Design->GetHasSupplyLine())
	{
		(void)AShieldRailSupplyTrain::FindOrSpawn(*this, RegionId);
	}
	if (Plan.Type == EBuildingExpansionType::BTX_RusRailCraneYard)
	{
		UShieldRailCraneYardComponent::FindOrAdd(Building, *this);
	}
	if (Plan.Type == EBuildingExpansionType::BTX_RusRailMagazine)
	{
		UShieldRailMagazineComponent::FindOrAdd(Building, *this, RegionId);
		UShieldRailKindAbility::AddAll(Building);
	}
	UE_LOG(LogShieldRailBase, Log, TEXT("SHIELD_RAIL_REGION player=%d region=%d building=%s at=%s track_m=%.0f loop_sides=%d rebuild=%d"),
	       M_Player, RegionId, *Building.GetName(), *Plan.Site.GetLocation().ToCompactString(),
	       Plan.Purchase.NewTrackLength / 100.0, Plan.Purchase.LoopSideCount, Plan.bIsRebuild ? 1 : 0);
	OnStateChanged();
	return true;
}

FShieldRailTrackPlan AShieldRailBase::PlanTrack(const TArray<FVector2D>& Points, const double SnapDistance) const
{
	return M_State.PlanTrack(Points, M_Terrain, SnapDistance);
}

FShieldRailTrackPlan AShieldRailBase::PlanPassing(const FShieldRailPassingRequest& Request) const
{
	return M_State.PlanPassing(Request, M_Terrain);
}

bool AShieldRailBase::CommitTrack(const FShieldRailTrackPlan& TrackPlan, const int32 PlanRevision)
{
	if (not M_State.CommitTrack(TrackPlan, PlanRevision))
	{
		return false;
	}
	OnStateChanged();
	return true;
}

void AShieldRailBase::ShowBuildingPlan(const FShieldRailBuildingPlan& Plan)
{
	const FShieldRailPurchase& Purchase = Plan.Purchase;
	if (not Plan.GetIsAllowed() || Plan.bIsRebuild)
	{
		HidePlan();
		return;
	}
	if (not GetIsValidTrackActor() || not GetIsValidPlateActor())
	{
		return;
	}
	bM_IsPlanShown = true;
	TArray<FShieldRailRegion> Regions = M_State.GetRegions();
	Regions.Add(Purchase.Platform.Region);
	M_TrackActor->ShowNetwork(Purchase.Network);
	M_PlateActor->ShowPlates(
		Regions, Purchase.Network, M_State.GetTerrainWithPlatforms(M_Terrain, &Purchase.Platform));
}

void AShieldRailBase::ShowTrackPlan(const FShieldRailTrackPlan& TrackPlan)
{
	if (not TrackPlan.GetIsAllowed())
	{
		HidePlan();
		return;
	}
	if (GetIsValidTrackActor())
	{
		bM_IsPlanShown = true;
		M_TrackActor->ShowNetwork(TrackPlan.Network);
	}
}

void AShieldRailBase::HidePlan()
{
	if (bM_IsPlanShown)
	{
		bM_IsPlanShown = false;
		ShowBase();
	}
}

int32 AShieldRailBase::GetSurchargeInBuildingPoints(const double NewTrackLength)
{
	const UShieldRailSettings& Settings = ShieldRailBasePrivate::GetSettings();
	return FMath::RoundToInt32(ShieldRailBasePrivate::GetPaidMetres(NewTrackLength, Settings.FreeTrackMetres) * 0.01 *
		Settings.BuildingPointsPer100Metres);
}

TMap<ERTSResourceType, int32> AShieldRailBase::GetTrackCosts(const double NewTrackLength, const bool bIsHandLaid)
{
	const UShieldRailSettings& Settings = ShieldRailBasePrivate::GetSettings();
	const double Metres =
		ShieldRailBasePrivate::GetPaidMetres(NewTrackLength, bIsHandLaid ? 0.0 : Settings.FreeTrackMetres);
	const double Factor = Metres * 0.01 * (bIsHandLaid ? Settings.HandLaidCostFactor : 1.0);
	TMap<ERTSResourceType, int32> Costs = {
		{ERTSResourceType::Resource_Radixite, FMath::RoundToInt32(Factor * Settings.RadixitePer100Metres)},
		{ERTSResourceType::Resource_Metal, FMath::RoundToInt32(Factor * Settings.MetalPer100Metres)}
	};
	return Costs.FilterByPredicate([](const TPair<ERTSResourceType, int32>& Cost) { return Cost.Value > 0; });
}

bool AShieldRailBase::GetCanRepair(const FShieldRailSectionId& Section) const
{
	FShieldRailBaseState Trial = M_State;
	return Trial.StartRepair(Section, ShieldRailBasePrivate::GetSettings());
}

bool AShieldRailBase::StartRepair(const FShieldRailSectionId& Section)
{
	return M_State.StartRepair(Section, ShieldRailBasePrivate::GetSettings());
}

TArray<FShieldRailSectionId> AShieldRailBase::GetRepairsOfRoute(const int32 RegionId) const
{
	return M_State.GetCutsOnRouteToHQ(RegionId).FilterByPredicate([this](const FShieldRailSectionId& Section)
	{
		return GetCanRepair(Section);
	});
}

bool AShieldRailBase::RemoveEmptyRegion(const int32 RegionId)
{
	const FShieldRailRemoval Removal = PlanRemoval(RegionId);
	return Removal.CutOffRegions.IsEmpty() && CommitRemoval(Removal);
}

bool AShieldRailBase::CommitRemoval(const FShieldRailRemoval& Removal)
{
	const int32 RegionId = Removal.RegionId;
	const bool bIsInUse = M_Tenants.ContainsByPredicate([RegionId](const FShieldRailTenant& Tenant)
	{
		return Tenant.RegionId == RegionId && ShieldRailBasePrivate::GetIsStanding(Tenant);
	});
	if (bIsInUse || not M_State.CommitRemoval(Removal))
	{
		return false;
	}
	M_Tenants.RemoveAll([RegionId](const FShieldRailTenant& Tenant) { return Tenant.RegionId == RegionId; });
	OnStateChanged();
	return true;
}

const FShieldRailTenant* AShieldRailBase::FindTenant(const AActor* Building) const
{
	return M_Tenants.FindByPredicate([Building](const FShieldRailTenant& Tenant) { return Tenant.Building == Building; });
}

bool AShieldRailBase::GetHasSupply(const int32 RegionId) const
{
	return M_State.GetHasSupply(RegionId, ShieldRailBasePrivate::GetSettings());
}

bool AShieldRailBase::GetIsSiteReserved(
	const FTransform& Site, const FVector2D& HalfExtent, const double Clearance) const
{
	return M_State.GetIsReserved(
		FShieldRailObstacle::MakeBox(FVector2D(Site.GetLocation()), Site.Rotator().Yaw, HalfExtent), Clearance);
}

void AShieldRailBase::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CheckHeadquarters();
	const FShieldRailChanges Changes = M_State.Advance(DeltaSeconds, ShieldRailBasePrivate::GetSettings());
	if (Changes.GetHasAny())
	{
		ReportCuts(Changes);
		OnStateChanged(true);
	}
}

void AShieldRailBase::CheckHeadquarters()
{
	const bool bIsLost = IsValid(M_Shed) && M_Shed->GetState() == EShieldRailShedState::Lost;
	if (not bIsLost || not GetHasHeadquarters() || M_State.GetIsHQLost() || FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	const FShieldRailChanges Changes =
		M_State.LoseHeadquarters(ShieldRailBasePrivate::GetSettings().LostHQTrackMetres * 100.0);
	UE_LOG(LogShieldRailBase, Log, TEXT("SHIELD_RAIL_HQ_LOST player=%d sections=%d"), M_Player, Changes.Cut.Num());
	M_Traffic->LoseCarsInHall();
	if (UShieldRailHQBaysComponent* Bays = FindComponentByClass<UShieldRailHQBaysComponent>())
	{
		Bays->LoseBays();
	}
	OnStateChanged();
}

void AShieldRailBase::OnStateChanged(const bool bCanKeepPlan)
{
	if (not bCanKeepPlan || not bM_IsPlanShown)
	{
		bM_IsPlanShown = false;
		ShowBase();
	}
	UpdateSupply();
	OnChanged.Broadcast(*this);
}

void AShieldRailBase::ShowBase() const
{
	if (not GetIsValidTrackActor() || not GetIsValidPlateActor())
	{
		return;
	}
	TArray<FShieldRailPiece> Pieces = ShieldRailLayout::MakeLayout(M_State.GetNetwork());
	if (not FRTSPlayerStates::IsLocalPlayer(this, M_Player) || M_State.GetIsHQLost())
	{
		// Planned track and the red repair previews are for the owner alone, while there is an HQ to repair it for.
		Pieces.RemoveAll([](const FShieldRailPiece& Piece) { return Piece.Look != EShieldRailLook::Built; });
	}
	M_TrackActor->ShowLayout(Pieces);
	M_PlateActor->ShowPlates(M_State.GetRegions(), M_State.GetNetwork(), M_State.GetTerrainWithPlatforms(M_Terrain));
}

void AShieldRailBase::UpdateSupply()
{
	for (const FShieldRailTenant& Tenant : M_Tenants)
	{
		AActor* Building = Tenant.Building.Get();
		if (not IsValid(Building))
		{
			continue;
		}
		UShieldRailSupplyComponent* Supply = UShieldRailSupplyComponent::FindOrAdd(*Building, Tenant.RegionId);
		const bool bHasSupply = GetHasSupply(Tenant.RegionId);
		if (Supply->GetHasSupply() != bHasSupply)
		{
			UE_LOG(LogShieldRailBase, Log, TEXT("SHIELD_RAIL_SUPPLY player=%d region=%d building=%s supply=%d"), M_Player,
			       Tenant.RegionId, *Building->GetName(), bHasSupply ? 1 : 0);
			Supply->SetHasSupply(bHasSupply);
		}
	}
}

void AShieldRailBase::ReportCuts(const FShieldRailChanges& Changes) const
{
	for (const FShieldRailSectionId& Section : Changes.Cut)
	{
		UE_LOG(LogShieldRailBase, Log, TEXT("SHIELD_RAIL_CUT player=%d track=%d section=%d at=%s"), M_Player,
		       Section.TrackId, Section.SectionIndex, *M_State.GetSectionLocation(Section).ToCompactString());
	}
	for (const FShieldRailSectionId& Section : Changes.Repaired)
	{
		UE_LOG(LogShieldRailBase, Log, TEXT("SHIELD_RAIL_REPAIRED player=%d track=%d section=%d"), M_Player,
		       Section.TrackId, Section.SectionIndex);
	}
}

void AShieldRailBase::NotifyExplosion(
	const AActor& Causer, const FVector& Epicentre, const float Radius, const float Damage,
	const ERTSDamageType DamageType, const int32 AttackingPlayer)
{
	using namespace ShieldRailBasePrivate;
	const bool bIsHarmless = Damage < GetSettings().SmallestBlastDamage || DamageType == ERTSDamageType::Fire ||
		DamageType == ERTSDamageType::Radiation;
	const UWorld* World = Causer.GetWorld();
	if (bIsHarmless || not IsValid(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	for (TActorIterator<AShieldRailBase> Base(World); Base; ++Base)
	{
		constexpr double HighestOverTrack = 600.0;
		const FShieldRailPlatform* HQ = Base->M_State.FindHQ();
		const bool bIsFriendly =
			AttackingPlayer != INDEX_NONE && not FRTSPlayers::AreHostile(AttackingPlayer, Base->M_Player);
		if (HQ == nullptr || bIsFriendly ||
			Epicentre.Z - Base->M_Ground->GetHeight(FVector2D(Epicentre)) > HighestOverTrack)
		{
			continue;
		}
		const FShieldRailChanges Changes =
			Base->M_State.ApplyBlast({FVector2D(Epicentre), Radius, Damage}, GetSettings());
		if (Changes.GetHasAny())
		{
			Base->ReportCuts(Changes);
			Base->OnStateChanged(true);
		}
	}
}
