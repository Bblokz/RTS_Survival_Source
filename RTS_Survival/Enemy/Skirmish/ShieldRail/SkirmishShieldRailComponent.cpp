// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishShieldRailComponent.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCurve.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPassing.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "SkirmishRailBayPatients.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishShieldRail, Log, All);

namespace SkirmishShieldRailPrivate
{
	constexpr float ThinkSeconds = 1.0f;
	// Limits on one search.
	constexpr int32 LargestCheckCount = 60;
	constexpr int32 LargestPlanCount = 10;
	constexpr int32 WantedPlanCount = 2;
	// After this the search goes on at the next think, so that it never holds up the game for long.
	constexpr double LongestSearchSeconds = 0.05;
	// So many buildings round the HQ, the HQ included, before the next ones rather go to islands.
	constexpr int32 WantedLoopSize = 5;

	// All in centimetres of distance from the HQ.
	constexpr double SharedIslandCost = 600.0;
	constexpr double IslandCost = 2500.0;
	constexpr double FullLoopCost = 6000.0;
	constexpr double InwardExitCost = 2500.0;
	constexpr double UnevennessFactor = 20.0;
	constexpr double TrackFactor = 0.3;
	constexpr double FieldFactor = 2.0;

	constexpr double ReservedClearance = 150.0;
	constexpr double SecondsBetweenFailedSearches = 30.0;
}

USkirmishShieldRailComponent* USkirmishShieldRailComponent::FindActive(const AActor* Controller)
{
	USkirmishShieldRailComponent* Rails =
		IsValid(Controller) ? Controller->FindComponentByClass<USkirmishShieldRailComponent>() : nullptr;
	return IsValid(Rails) && IsValid(Rails->M_Base) ? Rails : nullptr;
}

const ASkirmishEnemyController* USkirmishShieldRailComponent::GetController() const
{
	return Cast<ASkirmishEnemyController>(GetOwner());
}

void USkirmishShieldRailComponent::BeginPlay()
{
	Super::BeginPlay();
	const ASkirmishEnemyController* Controller = GetController();
	if (not IsValid(Controller) || not Controller->GetUsesShieldRails() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	StartBase();
	GetWorld()->GetTimerManager().SetTimer(
		M_ThinkTimer, this, &USkirmishShieldRailComponent::Think, SkirmishShieldRailPrivate::ThinkSeconds, true);
}

void USkirmishShieldRailComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(GetWorld()))
	{
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishShieldRailComponent::StartBase()
{
	const ASkirmishEnemyController* Controller = GetController();
	M_Base = AShieldRailBase::FindOrSpawnForPlayer(*GetWorld(), Controller->GetControlledPlayer());
	if (not IsValid(M_Base))
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish rail AI: no rail base could be made, it builds without rails."));
		return;
	}
	// PlaceHeadquarters does it again when the HQ comes, with the side it faces.
	M_Base->SetHeadquarters(Controller->GetActorLocation(), 0.0);
	UE_LOG(LogSkirmishShieldRail, Log, TEXT("SKIRMISH_RAIL_START player=%d at=%s"), Controller->GetControlledPlayer(),
	       *Controller->GetActorLocation().ToCompactString());
}

double USkirmishShieldRailComponent::PlaceHeadquarters(const FVector& Location, const double PreferredYaw)
{
	if (not IsValid(M_Base) || not M_Base->GetTenants().IsEmpty())
	{
		return PreferredYaw;
	}
	const double Yaw = M_Base->FindExitYaw(Location, PreferredYaw);
	M_Base->SetHeadquarters(Location, Yaw);
	UE_LOG(LogSkirmishShieldRail, Log, TEXT("SKIRMISH_RAIL_HQ player=%d at=%s yaw=%.0f wanted=%.0f"),
	       GetController()->GetControlledPlayer(), *Location.ToCompactString(), Yaw, PreferredYaw);
	return Yaw;
}

const FShieldRailBuilding* USkirmishShieldRailComponent::FindBuilding(const EBuildingExpansionType Type) const
{
	return ShieldRailBuildings::Find(Type);
}

bool USkirmishShieldRailComponent::GetIsSiteReserved(const FTransform& Site, const FVector2D& HalfExtent) const
{
	return IsValid(M_Base) &&
		M_Base->GetIsSiteReserved(Site, HalfExtent, SkirmishShieldRailPrivate::ReservedClearance);
}

TOptional<double> USkirmishShieldRailComponent::GetSiteCost(
	const FShieldRailSite& Site, const FSkirmishRailSiteRequest& Request) const
{
	using namespace SkirmishShieldRailPrivate;
	const FVector2D Home = M_Base->GetState().FindHQ()->Region.Centre;
	const FVector2D Offset = Site.Region.Centre - Home;
	double Cost = Offset.Size();
	if (not Request.Fields.IsEmpty())
	{
		double Nearest = UE_DOUBLE_BIG_NUMBER;
		for (const FVector2D& Field : Request.Fields)
		{
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Site.ActorLocation, Field));
		}
		if (Nearest > Request.LargestFieldDistance)
		{
			return {};
		}
		Cost = Nearest * FieldFactor;
	}
	if (Site.Kind == EShieldRailSiteKind::Loop)
	{
		int32 LoopSize = 0;
		for (const FShieldRailTenant& Tenant : M_Base->GetTenants())
		{
			const FShieldRailPlatform* Platform = M_Base->GetState().FindPlatform(Tenant.RegionId);
			LoopSize += Platform != nullptr && FVector2D::Distance(Platform->Region.Centre, Home) < 7000.0 ? 1 : 0;
		}
		Cost += LoopSize + 1 >= WantedLoopSize ? FullLoopCost : 0.0;
	}
	else
	{
		Cost += Site.Kind == EShieldRailSiteKind::Island ? IslandCost : SharedIslandCost;
	}
	// Units come out at the front of a building; the front should not face the HQ.
	const FVector2D Front = ShieldRailMath::GetDirection(FMath::DegreesToRadians(Site.ActorYawDegrees));
	Cost += InwardExitCost * 0.5 * (1.0 - FVector2D::DotProduct(Front, Offset.GetSafeNormal()));
	return Cost + M_Base->GetUnevenness(Site.Region) * UnevennessFactor;
}

TArray<USkirmishShieldRailComponent::FScoredSite> USkirmishShieldRailComponent::GetSitesByCost(
	const TArray<FShieldRailSite>& Sites, const FSkirmishRailSiteRequest& Request) const
{
	TArray<FScoredSite> Scored;
	for (int32 Index = 0; Index < Sites.Num(); ++Index)
	{
		if (const TOptional<double> Cost = GetSiteCost(Sites[Index], Request))
		{
			Scored.Add({Cost.GetValue(), Index});
		}
	}
	Scored.StableSort([](const FScoredSite& Left, const FScoredSite& Right) { return Left.Cost < Right.Cost; });
	return Scored;
}

TOptional<FTransform> USkirmishShieldRailComponent::KeepPlan(
	const FShieldRailBuildingPlan& Plan, const int32 PlanCount, const double StartSeconds)
{
	M_Plan = Plan;
	UE_LOG(LogSkirmishShieldRail, Log,
	       TEXT("SKIRMISH_RAIL_SITE player=%d type=%d at=%s track_m=%.0f surcharge=%d rebuild=%d plans=%d ms=%.1f"),
	       M_Base->GetOwningPlayer(), static_cast<int32>(Plan.Type), *Plan.Site.GetLocation().ToCompactString(),
	       Plan.Purchase.NewTrackLength / 100.0, GetPlanSurcharge(Plan.Type), Plan.bIsRebuild ? 1 : 0, PlanCount,
	       (FPlatformTime::Seconds() - StartSeconds) * 1000.0);
	return Plan.Site;
}

void USkirmishShieldRailComponent::ContinueSearch(const EBuildingExpansionType Type)
{
	const int32 RegionCount = M_Base->GetState().GetPlatforms().Num();
	if (not GetIsSearching(Type) || M_Search.RegionCount != RegionCount)
	{
		M_Search = FSearch();
		M_Search.Type = Type;
		M_Search.RegionCount = RegionCount;
	}
	M_Search.bIsUnfinished = false;
}

bool USkirmishShieldRailComponent::GetWasRefused(const FTransform& Site) const
{
	return M_Search.RefusedSites.ContainsByPredicate([&Site](const FTransform& Refused)
	{
		return Refused.Equals(Site, 1.0);
	});
}

TOptional<FTransform> USkirmishShieldRailComponent::FindSite(
	const FSkirmishRailSiteRequest& Request, const TFunctionRef<bool(const FTransform&)> GetIsUsable)
{
	using namespace SkirmishShieldRailPrivate;
	const double StartSeconds = FPlatformTime::Seconds();
	DropPlan();
	const FShieldRailBuilding* Building = FindBuilding(Request.Type);
	if (Building == nullptr || not IsValid(M_Base) || not M_Base->GetHasHeadquarters())
	{
		return {};
	}
	const FShieldRailBuildingPlan Rebuild = M_Base->PlanRebuild(Request.Type);
	if (Rebuild.GetIsAllowed() && GetIsUsable(Rebuild.Site))
	{
		return KeepPlan(Rebuild, 0, StartSeconds);
	}
	if (GetWorld()->GetTimeSeconds() < M_NextSearchAt.FindRef(Request.Type))
	{
		return {};
	}
	ContinueSearch(Request.Type);
	M_Base->BeginPlanning(Request.ReservedAreas, {}, Request.Fields);
	FShieldRailSiteQuery Query;
	Query.RegionId = M_Base->GetState().GetNextRegionId();
	Query.IslandAnchors = Request.Fields;
	if (not Request.Fields.IsEmpty())
	{
		Query.IslandRange = FVector2D(2800.0, Request.LargestFieldDistance);
	}
	const TArray<FShieldRailSite> Sites =
		ShieldRailSites::GetSites(*Building, M_Base->GetState().GetRegions(), Query);
	int32 CheckCount = 0;
	int32 PlanCount = 0;
	const double PlanStartSeconds = FPlatformTime::Seconds();
	TMap<EShieldRailRefusal, int32> Refusals;
	TArray<FShieldRailBuildingPlan> Plans;
	double BestCost = UE_DOUBLE_BIG_NUMBER;
	for (const FScoredSite& Scored : GetSitesByCost(Sites, Request))
	{
		if (CheckCount >= LargestCheckCount || M_Search.RefusedSites.Num() >= LargestPlanCount ||
			Plans.Num() >= WantedPlanCount)
		{
			break;
		}
		if (PlanCount > 0 && FPlatformTime::Seconds() - PlanStartSeconds > LongestSearchSeconds)
		{
			M_Search.bIsUnfinished = Plans.IsEmpty();
			break;
		}
		const FShieldRailSite& Site = Sites[Scored.Index];
		if (not M_Base->GetIsGroundFree(Site.Region))
		{
			continue;
		}
		++CheckCount;
		const FTransform ActorSite(FRotator(0.0, Site.ActorYawDegrees, 0.0), FVector(Site.ActorLocation, 0.0));
		if (GetWasRefused(ActorSite) || not GetIsUsable(ActorSite))
		{
			continue;
		}
		++PlanCount;
		FShieldRailBuildingPlan Plan = M_Base->PlanBuilding(*Building, Site.ActorLocation, Site.ActorYawDegrees);
		if (not Plan.GetIsAllowed())
		{
			++Refusals.FindOrAdd(Plan.Purchase.Refusal);
			M_Search.RefusedSites.Add(ActorSite);
			continue;
		}
		const double Cost = Scored.Cost + Plan.Purchase.NewTrackLength * TrackFactor;
		Plans.Insert(MoveTemp(Plan), Cost < BestCost ? 0 : Plans.Num());
		BestCost = FMath::Min(BestCost, Cost);
	}
	if (not Plans.IsEmpty())
	{
		return KeepPlan(Plans[0], PlanCount, StartSeconds);
	}
	if (M_Search.bIsUnfinished)
	{
		return {};
	}
	FString RefusalText;
	for (const TPair<EShieldRailRefusal, int32>& Refusal : Refusals)
	{
		RefusalText += FString::Printf(TEXT("%s=%d "),
			*StaticEnum<EShieldRailRefusal>()->GetNameStringByValue(static_cast<int64>(Refusal.Key)), Refusal.Value);
	}
	++M_FallbackCount;
	M_NextSearchAt.Add(Request.Type, GetWorld()->GetTimeSeconds() + SecondsBetweenFailedSearches);
	UE_LOG(LogSkirmishShieldRail, Log, TEXT("SKIRMISH_RAIL_NO_SITE player=%d type=%d sites=%d checked=%d refused=%d %sms=%.1f"),
	       M_Base->GetOwningPlayer(), static_cast<int32>(Request.Type), Sites.Num(), CheckCount, M_Search.RefusedSites.Num(), *RefusalText,
	       (FPlatformTime::Seconds() - StartSeconds) * 1000.0);
	// Slow, so only when asked for: -LogCmds="LogSkirmishShieldRail Verbose".
	if (CheckCount == 0 && UE_LOG_ACTIVE(LogSkirmishShieldRail, Verbose))
	{
		TArray<FShieldRailRegion> Regions;
		for (const FScoredSite& Scored : GetSitesByCost(Sites, Request))
		{
			Regions.Add(Sites[Scored.Index].Region);
		}
		UE_LOG(LogSkirmishShieldRail, Verbose, TEXT("SKIRMISH_RAIL_GROUND type=%d in_reach=%d %s"),
		       static_cast<int32>(Request.Type), Regions.Num(), *M_Base->DescribeRefusedGround(Regions));
	}
	return {};
}

int32 USkirmishShieldRailComponent::GetPlanSurcharge(const EBuildingExpansionType Type) const
{
	return M_Plan.IsSet() && M_Plan->Type == Type && not M_Plan->bIsRebuild
		       ? AShieldRailBase::GetSurchargeInBuildingPoints(M_Plan->Purchase.NewTrackLength)
		       : 0;
}

void USkirmishShieldRailComponent::CommitPlan(ABuildingExpansion& Building)
{
	if (not M_Plan.IsSet() || M_Plan->Type != Building.GetBuildingExpansionType())
	{
		return;
	}
	if (M_Base->CommitBuilding(M_Plan.GetValue(), Building))
	{
		++M_RailBuildingCount;
	}
	else
	{
		RTSFunctionLibrary::ReportError(TEXT("Skirmish rail AI: the region of ") + Building.GetName() +
			TEXT(" could not be laid; it stands without rails."));
	}
	DropPlan();
}

void USkirmishShieldRailComponent::Think()
{
	const ASkirmishEnemyController* Controller = GetController();
	UEnemyStrategicAIComponent* Economy =
		IsValid(Controller) ? Controller->GetEnemyStrategicAIComponent() : nullptr;
	if (IsValid(Economy) && IsValid(M_Base))
	{
		ThinkRepairs(*Economy);
		// Before the gun cars: they cost as much and come again and again.
		ThinkBays(*Economy);
		ThinkGunCars(*Economy);
		ThinkPassing(*Economy);
	}
}

void USkirmishShieldRailComponent::ThinkPassing(UEnemyStrategicAIComponent& Economy)
{
	constexpr int32 LargestPassingCount = 4;
	const TOptional<FVector> Meeting = M_Base->GetTraffic()->TakeWantedPassingPlace();
	const int32 PassingCount = M_Base->GetState().GetNetwork().GetTracks().FilterByPredicate(
		[](const FShieldRailTrack& Track) { return Track.Source == EShieldRailTrackSource::Passing; }).Num();
	if (not Meeting.IsSet() || PassingCount >= LargestPassingCount)
	{
		return;
	}
	FShieldRailPassingRequest Request;
	Request.Point = FVector2D(Meeting.GetValue());
	Request.bOnlyLinks = true;
	M_Base->BeginPlanning({}, {}, {Request.Point});
	const int32 Revision = M_Base->GetState().GetRevision();
	FShieldRailTrackPlan Plan = M_Base->PlanPassing(Request);
	if (not Plan.GetIsAllowed())
	{
		Request.Kind = EShieldRailPassingKind::Siding;
		Plan = M_Base->PlanPassing(Request);
	}
	if (not Plan.GetIsAllowed())
	{
		return;
	}
	const int32 Cost = FMath::CeilToInt32(
		Plan.Curve.GetLength() * 0.0001 * GetDefault<UShieldRailSettings>()->BuildingPointsPer100Metres);
	const USkirmishConstructionComponent* Construction = GetOwner()->FindComponentByClass<USkirmishConstructionComponent>();
	const int32 Reserved = IsValid(Construction) ? Construction->GetReservedBuildingPoints() : 0;
	if (Economy.GetBuildingPoints() - Reserved < Cost || (Cost > 0 && not Economy.TrySpendBuildingPoints(Cost)))
	{
		return;
	}
	const bool bIsLaid = M_Base->CommitTrack(Plan, Revision);
	UE_LOG(LogSkirmishShieldRail, Log, TEXT("SKIRMISH_RAIL_PASSING kind=%s at=%s cost=%d laid=%d"),
	       Request.Kind == EShieldRailPassingKind::Bay ? TEXT("bay") : TEXT("siding"), *Request.Point.ToString(), Cost,
	       bIsLaid ? 1 : 0);
}

float USkirmishShieldRailComponent::TakeCraneSeconds(const ABuildingExpansion& Building, const float Now)
{
	if (not IsValid(M_Base) || M_Base->FindTenant(&Building) == nullptr)
	{
		return 0.f;
	}
	const float Seconds = M_CraneBuilding == &Building ? Now - M_CraneAskedAt : 0.f;
	M_CraneBuilding = &Building;
	M_CraneAskedAt = Now;
	return M_Base->GetTraffic()->GetIsCraneAt(Building)
		       ? Seconds * (GetDefault<UShieldRailSettings>()->CraneBuildSpeedFactor - 1.f)
		       : 0.f;
}

void USkirmishShieldRailComponent::ThinkGunCars(UEnemyStrategicAIComponent& Economy)
{
	constexpr int32 BuildingsBeforeGuns = 2;
	const double Now = GetWorld()->GetTimeSeconds();
	UShieldRailTrafficComponent& Traffic = *M_Base->GetTraffic();
	const UShieldRailSettings& Settings = *GetDefault<UShieldRailSettings>();
	if (M_GunCarDoneAt >= 0.0)
	{
		if (Now >= M_GunCarDoneAt && Traffic.AddGunCar() != nullptr)
		{
			M_GunCarDoneAt = -1.0;
		}
		return;
	}
	const int32 Cost = Settings.GunCarBuildingPoints;
	const USkirmishConstructionComponent* Construction = GetOwner()->FindComponentByClass<USkirmishConstructionComponent>();
	const int32 Reserved = IsValid(Construction) ? Construction->GetReservedBuildingPoints() : 0;
	const bool bCanAfford = Economy.GetBuildingPoints() - Reserved >= Cost;
	if (M_RailBuildingCount < BuildingsBeforeGuns || not Traffic.GetCanAddGunCar() || not bCanAfford)
	{
		return;
	}
	if (Cost <= 0 || Economy.TrySpendBuildingPoints(Cost))
	{
		M_GunCarDoneAt = Now + Settings.GunCarBuildSeconds;
	}
}

bool USkirmishShieldRailComponent::GetHasBarracksAndFactory() const
{
	bool bHasBarracks = false;
	bool bHasFactory = false;
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		const URTSComponent* Unit = Building->GetRTSComponent();
		if (not IsValid(Unit) || Unit->GetOwningPlayer() != M_Base->GetOwningPlayer() || not Building->GetIsStanding())
		{
			continue;
		}
		bHasBarracks |= Building->GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusBarracks;
		bHasFactory |= Building->GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusFactory;
	}
	return bHasBarracks && bHasFactory;
}

void USkirmishShieldRailComponent::ThinkBays(UEnemyStrategicAIComponent& Economy)
{
	const UShieldRailSettings& Settings = *GetDefault<UShieldRailSettings>();
	const TPair<EBuildingExpansionType, int32> Wanted[] = {
		{EBuildingExpansionType::BTX_RusRailRepairBay, Settings.RepairBayBuildingPoints},
		{EBuildingExpansionType::BTX_RusRailMedBay, Settings.MedBayBuildingPoints}
	};
	UShieldRailHQBaysComponent& Bays = *UShieldRailHQBaysComponent::FindOrAdd(*M_Base);
	SkirmishRailBayPatients::SendIn(*M_Base, Bays);
	if (IsValid(Bays.FindUnfinishedBay()))
	{
		return;
	}
	const USkirmishConstructionComponent* Construction = GetOwner()->FindComponentByClass<USkirmishConstructionComponent>();
	const int32 Reserved = IsValid(Construction) ? Construction->GetReservedBuildingPoints() : 0;
	for (const TPair<EBuildingExpansionType, int32>& Bay : Wanted)
	{
		if (Bays.GetRefusal(Bay.Key) != EShieldRailBayRefusal::None)
		{
			continue;
		}
		const bool bCanBuy = Economy.GetBuildingPoints() - Reserved >= Bay.Value && GetHasBarracksAndFactory();
		if (not bCanBuy || not IsValid(Bays.StartBay(Bay.Key, {})))
		{
			return;
		}
		if (Bay.Value > 0)
		{
			Economy.TrySpendBuildingPoints(Bay.Value);
		}
		UE_LOG(LogSkirmishShieldRail, Log, TEXT("SKIRMISH_RAIL_BAY player=%d type=%d cost=%d"), M_Base->GetOwningPlayer(),
		       static_cast<int32>(Bay.Key), Bay.Value);
		return;
	}
}

void USkirmishShieldRailComponent::ThinkRepairs(UEnemyStrategicAIComponent& Economy)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const double Delay = GetDefault<UShieldRailSettings>()->AIRepairDelaySeconds;
	TArray<FShieldRailSectionId> Due;
	TSet<FShieldRailSectionId> StillCut;
	for (const FShieldRailCut& Cut : M_Base->GetState().GetCuts())
	{
		StillCut.Add(Cut.Section);
		if (Now - M_CutSeenAt.FindOrAdd(Cut.Section, Now) >= Delay && not Cut.bIsBeingRepaired)
		{
			Due.Add(Cut.Section);
		}
	}
	for (auto It = M_CutSeenAt.CreateIterator(); It; ++It)
	{
		if (not StillCut.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	// What switches a building on again first; one repair per think.
	for (const FShieldRailTenant& Tenant : M_Base->GetTenants())
	{
		if (Due.IsEmpty() || not Tenant.Building.IsValid() || M_Base->GetHasSupply(Tenant.RegionId))
		{
			continue;
		}
		for (const FShieldRailSectionId& Section : M_Base->GetState().GetCutsOnRouteToHQ(Tenant.RegionId))
		{
			if (Due.Contains(Section) && TryRepair(Section, Economy))
			{
				return;
			}
		}
	}
	for (const FShieldRailSectionId& Section : Due)
	{
		if (TryRepair(Section, Economy))
		{
			return;
		}
	}
}

bool USkirmishShieldRailComponent::TryRepair(
	const FShieldRailSectionId& Section, UEnemyStrategicAIComponent& Economy)
{
	const int32 Cost = GetDefault<UShieldRailSettings>()->RepairBuildingPoints;
	if (not M_Base->GetCanRepair(Section) || (Cost > 0 && not Economy.TrySpendBuildingPoints(Cost)))
	{
		return false;
	}
	M_Base->StartRepair(Section);
	++M_RepairCount;
	UE_LOG(LogSkirmishShieldRail, Log, TEXT("SKIRMISH_RAIL_REPAIR player=%d track=%d section=%d cost=%d"),
	       M_Base->GetOwningPlayer(), Section.TrackId, Section.SectionIndex, Cost);
	return true;
}
