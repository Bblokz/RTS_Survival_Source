// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisBaseYard.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoopParisClosedGround.h"
#include "EngineUtils.h"
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishFuelDepot.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishFuelRoute.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisYard, Log, All);

namespace CoopParisBaseYardPrivate
{
	using EBxp = EBuildingExpansionType;
	constexpr double BoxHalfHeightCm = 600.0;
	// As far as a refinery sends its harvesters.
	constexpr double HarvestReachCm = 6500.0;
	// The planner builds nothing this close to a hostile building.
	constexpr double HostileReachCm = 3500.0;

	// In the build order of the planner. Found by Saved/Paris/mission/base_ground/slide.py: inside the playable ground, off all
	// ruins, clear of the barracks, the factory and the repair post, and with ways for harvesters.
	const FCoopParisYardPlace Places[] =
	{
		{EBxp::BTX_RusIndustrialRefinery, TEXT("RusBuildings/SovietRefinery/Rus_Building_SovietRefinery_G2_Concrete"), 15, 16.f,
		 {-1015.0, -29815.0}, 0.0},
		{EBxp::BTX_RusFuelDepot, TEXT("RusBunkers/Rus_BXP_FuelDepot"), 15, 16.f, {7350.0, -33350.0}, 180.0},
		{EBxp::BTX_RusResearchCenter, TEXT("RusBuildings/Rus_Building_ResearchCenter_Concrete"), 25, 22.f,
		 {10935.0, -32995.0}, 0.0},
		{EBxp::BTX_RusAirDropField, TEXT("RusBuildings/AirDropField/Rus_Bxp_AirDropField_Concrete"), 30, 24.f,
		 {3700.0, -22530.0}, 270.0},
		{EBxp::BTX_RusConstructionCrane, TEXT("RusBuildings/ConstructionCrane/Rus_Bxp_ConstructionCrane_Concrete"), 20, 18.f,
		 {10505.0, -25760.0}, 180.0},
		{EBxp::BTX_RusColdMortar, TEXT("RusBuildings/ColdMortar/Rus_Bxp_ColdMortar_Concrete"), 40, 30.f, {7575.0, -24625.0}, 180.0}
	};

	bool GetIsOwned(ABuildingExpansion& Building, const int32 Player)
	{
		return Building.IsUnitAlive() && FRTSPlayers::GetOwningPlayerOfActor(&Building) == Player;
	}

	bool GetIsGunPosition(const EBxp Type)
	{
		FVector2D HalfExtent;
		FVector2D Offset;
		bool bFacesThreat = false;
		return USkirmishConstructionComponent::GetRecipeFootprint(Type, HalfExtent, Offset, bFacesThreat) && bFacesThreat;
	}

	/** @return Whether a refinery here would have work: the planner does not want one without. */
	bool GetHasField(const UWorld& World, const FVector& Refinery)
	{
		for (TActorIterator<ACPPResourceMaster> It(&World); It; ++It)
		{
			const UResourceComponent* const Field = It->GetResourceComponent();
			const bool bIsHarvested = IsValid(Field) && Field->GetTotalAmount() > 0
				&& (Field->GetResourceType() == ERTSResourceType::Resource_Radixite
					|| Field->GetResourceType() == ERTSResourceType::Resource_Metal);
			if (bIsHarvested && FVector::Dist2D(It->GetActorLocation(), Refinery) < HarvestReachCm)
			{
				return true;
			}
		}
		return false;
	}

	bool GetIsEnemyNear(const UWorld& World, const FVector& Site, const int32 Player)
	{
		for (TActorIterator<ABuildingExpansion> It(&World); It; ++It)
		{
			if (It->IsUnitAlive() && FRTSPlayers::IsActorHostileToPlayer(*It, Player)
				&& FVector::Dist2D(It->GetActorLocation(), Site) < HostileReachCm)
			{
				return true;
			}
		}
		return false;
	}

	/** @brief What the planner does with a finished building of these types. */
	void ConnectFuel(ABuildingExpansion& Building, const EBxp Type, const FVector& Home)
	{
		FVector2D HalfExtent;
		FVector2D Offset;
		bool bFacesThreat = false;
		if (Type == EBxp::BTX_RusIndustrialRefinery
			&& USkirmishConstructionComponent::GetRecipeFootprint(Type, HalfExtent, Offset, bFacesThreat))
		{
			SkirmishFuelRoute::Establish(Building, HalfExtent, Offset);
		}
		if (Type == EBxp::BTX_RusFuelDepot)
		{
			SkirmishFuelDepot::Establish(Building, Home);
		}
	}

	ABuildingExpansion* Spawn(UWorld& World, const FCoopParisYardPlace& Place, const FTransform& Transform, const int32 Player)
	{
		UClass* const Class = FCoopParisBaseYard::LoadBuilding(Place);
		if (not IsValid(Class))
		{
			return nullptr;
		}
		return Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			World, Class, Transform, static_cast<uint8>(Player), ESpawnActorCollisionHandlingMethod::AlwaysSpawn,
			[](AActor& Actor)
			{
				if (ABuildingExpansion* const Building = Cast<ABuildingExpansion>(&Actor))
				{
					Building->PrepareForStandaloneConstruction();
				}
			}));
	}
}

// ---------------------------------------------------------------------------------------------------------- Places

TConstArrayView<FCoopParisYardPlace> FCoopParisBaseYard::GetPlaces()
{
	return CoopParisBaseYardPrivate::Places;
}

UClass* FCoopParisBaseYard::LoadBuilding(const FCoopParisYardPlace& Place)
{
	return LoadClass<ABuildingExpansion>(nullptr, *FString::Printf(
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/%s.%s_C"), Place.Asset,
		*FPaths::GetCleanFilename(Place.Asset)));
}

TOptional<FCoopParisYardSite> FCoopParisBaseYard::FindSite(const UWorld& World, const FCoopParisYardPlace& Place)
{
	FCoopParisYardSite Site;
	FVector2D Offset;
	bool bFacesThreat = false;
	if (not USkirmishConstructionComponent::GetRecipeFootprint(Place.Type, Site.HalfExtent, Offset, bFacesThreat))
	{
		return {};
	}
	const FTransform Turned(FRotator(0.0, Place.Yaw, 0.0), FVector(Place.Location, 0.0));
	FHitResult Ground;
	if (not SkirmishSiteChecks::TraceGround(World, Turned.TransformPosition(FVector(Offset, 0.0)), Ground))
	{
		return {};
	}
	Site.Footprint = FTransform(Turned.GetRotation(), Ground.Location);
	Site.Building = FTransform(Turned.GetRotation(), Site.Footprint.TransformPosition(FVector(-Offset, 0.0)));
	Site.Ground = Ground.GetActor();
	return Site;
}

const TCHAR* FCoopParisBaseYard::FindProblem(const UWorld& World, const FCoopParisYardSite& Site, const AActor* const Box)
{
	if (not SkirmishSiteChecks::IsSiteClear(World, Site.Footprint, Site.HalfExtent, {Site.Ground.Get(), Box}))
	{
		return TEXT("not_clear");
	}
	return SkirmishSiteChecks::CanSeatBuilding(World, Site.Footprint, Site.HalfExtent) ? nullptr : TEXT("cannot_seat");
}

AActor* FCoopParisBaseYard::KeepFree(UWorld& World, const FCoopParisYardSite& Site)
{
	AActor* const Holder = World.SpawnActor<AActor>();
	if (not IsValid(Holder))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: a place of the Soviet base is not kept free."));
		return nullptr;
	}
	FCoopParisClosedGround::AddBox(*Holder, Site.Footprint, FVector(Site.HalfExtent, CoopParisBaseYardPrivate::BoxHalfHeightCm));
	return Holder;
}

// ----------------------------------------------------------------------------------------------------------- Match

void FCoopParisBaseYard::Start(ASkirmishEnemyController& Controller)
{
	using namespace CoopParisBaseYardPrivate;
	TArray<EBxp> Order = SkirmishConstruction::MakeBuildOrder(Controller.GetBuildFocus(), Controller.GetPersonality());
	// The planner adds the repair post itself, once the headquarters has unpacked.
	Order.Insert(EBxp::BTX_RusRepairPost, Order.Find(EBxp::BTX_RusIndustrialRefinery) + 1);
	TMap<EBxp, int32> Prices;
	for (const FCoopParisYardPlace& Place : Places)
	{
		Prices.Add(Place.Type, Place.Cost);
	}
	M_Watch.Start(Order, Prices);
	M_Boxes.SetNum(UE_ARRAY_COUNT(Places));
	bM_IsRunning = true;
	Step(Controller);
}

void FCoopParisBaseYard::Step(ASkirmishEnemyController& Controller)
{
	UWorld* const World = Controller.GetWorld();
	if (not bM_IsRunning || not IsValid(World) || not IsValid(Controller.GetEnemyStrategicAIComponent()))
	{
		return;
	}
	StepConstruction(Controller);
	const FCoopParisYardSeen Seen = Look(Controller);
	M_Watch.Look(Seen);
	UpdateBoxes(*World, Seen);
	if (M_Construction.Place != INDEX_NONE)
	{
		return;
	}
	const int32 Next = FindNext(Controller);
	if (Next == INDEX_NONE)
	{
		GiveBackSavings(Controller);
		return;
	}
	if (Save(Controller, Next))
	{
		Build(Controller, Next);
	}
}

void FCoopParisBaseYard::Dismiss()
{
	bM_IsRunning = false;
	for (const TWeakObjectPtr<AActor>& Box : M_Boxes)
	{
		if (Box.IsValid())
		{
			Box->Destroy();
		}
	}
	M_Boxes.Reset();
}

FCoopParisYardSeen FCoopParisBaseYard::Look(const ASkirmishEnemyController& Controller)
{
	using namespace CoopParisBaseYardPrivate;
	const int32 Player = Controller.GetControlledPlayer();
	FCoopParisYardSeen Seen;
	Seen.Now = Controller.GetWorld()->GetTimeSeconds();
	Seen.Points = Controller.GetEnemyStrategicAIComponent()->GetBuildingPoints();
	TArray<EBxp> Fresh;
	for (TActorIterator<ABuildingExpansion> It(Controller.GetWorld()); It; ++It)
	{
		if (not GetIsOwned(**It, Player))
		{
			continue;
		}
		const EBxp Type = It->GetBuildingExpansionType();
		++Seen.Counts.FindOrAdd(Type);
		const bool bIsMine = M_Construction.Building.Get() == *It;
		// An outpost comes with a truck and a queue of its own.
		const bool bIsOutpost = It->ActorHasTag(SkirmishConstruction::OutpostTag);
		Seen.bIsPlannerBuilding |= not bIsMine && not bIsOutpost && not It->GetIsStanding() && not GetIsGunPosition(Type);
		bool bWasKnown = false;
		M_Known.Add(*It, &bWasKnown);
		if (not bWasKnown && not bIsMine && not bIsOutpost)
		{
			Fresh.Add(Type);
		}
	}
	// A crane has a queue of its own for gun positions; they say nothing about the order of the base queue.
	const bool bHasCrane = Seen.Counts.FindRef(EBxp::BTX_RusConstructionCrane) > 0;
	Seen.Started = Fresh.FilterByPredicate([bHasCrane](const EBxp Type) { return not bHasCrane || not GetIsGunPosition(Type); });
	return Seen;
}

void FCoopParisBaseYard::UpdateBoxes(UWorld& World, const FCoopParisYardSeen& Seen)
{
	using namespace CoopParisBaseYardPrivate;
	for (int32 Index = 0; Index < M_Boxes.Num(); ++Index)
	{
		AActor* const Box = M_Boxes[Index].Get();
		const bool bIsMissing = Seen.Counts.FindRef(Places[Index].Type) == 0;
		if (bIsMissing == IsValid(Box))
		{
			continue;
		}
		if (not bIsMissing)
		{
			Box->Destroy();
			M_Boxes[Index] = nullptr;
			continue;
		}
		const TOptional<FCoopParisYardSite> Site = FindSite(World, Places[Index]);
		M_Boxes[Index] = Site.IsSet() ? KeepFree(World, *Site) : nullptr;
	}
}

// ---------------------------------------------------------------------------------------------------- Construction

void FCoopParisBaseYard::StepConstruction(const ASkirmishEnemyController& Controller)
{
	using namespace CoopParisBaseYardPrivate;
	if (M_Construction.Place == INDEX_NONE)
	{
		return;
	}
	ABuildingExpansion* const Building = M_Construction.Building.Get();
	if (not IsValid(Building) || not Building->IsUnitAlive())
	{
		// Shot while it rose: the points are lost, as they are for the planner.
		M_Construction = FConstruction();
		return;
	}
	const FCoopParisYardPlace& Place = Places[M_Construction.Place];
	const float Elapsed = static_cast<float>(Controller.GetWorld()->GetTimeSeconds() - M_Construction.StartedAt);
	constexpr bool bIsPaused = false;
	Building->SyncFieldDefenseConstructionProgress(Place.Seconds, Elapsed, bIsPaused);
	if (Elapsed < Place.Seconds)
	{
		return;
	}
	Building->FinishFieldDefenseConstruction();
	M_Construction = FConstruction();
	if (not Building->GetIsStanding())
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: a building of the Soviet base was not finished: ") + Building->GetName());
		Building->Destroy();
		return;
	}
	ConnectFuel(*Building, Place.Type, Controller.GetActorLocation());
	UE_LOG(LogCoopParisYard, Display, TEXT("RTS_PARIS yard: %s stands at %s yaw=%.0f"), *Building->GetName(),
	       *Building->GetActorLocation().ToCompactString(), Building->GetActorRotation().Yaw);
}

int32 FCoopParisBaseYard::FindNext(const ASkirmishEnemyController& Controller) const
{
	using namespace CoopParisBaseYardPrivate;
	const UWorld& World = *Controller.GetWorld();
	for (int32 Index = 0; Index < M_Boxes.Num(); ++Index)
	{
		if (not M_Watch.GetIsRefused(Places[Index].Type))
		{
			continue;
		}
		const TOptional<FCoopParisYardSite> Site = FindSite(World, Places[Index]);
		const bool bIsUseless = Places[Index].Type == EBxp::BTX_RusIndustrialRefinery
			&& not GetHasField(World, FVector(Places[Index].Location, 0.0));
		if (Site.IsSet() && not bIsUseless && FindProblem(World, *Site, M_Boxes[Index].Get()) == nullptr
			&& not GetIsEnemyNear(World, Site->Footprint.GetLocation(), Controller.GetControlledPlayer()))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool FCoopParisBaseYard::Save(const ASkirmishEnemyController& Controller, const int32 Place)
{
	UEnemyStrategicAIComponent& Economy = *Controller.GetEnemyStrategicAIComponent();
	const int32 Cost = GetPlaces()[Place].Cost;
	const int32 Part = FMath::Min(Cost - M_Savings, Economy.GetBuildingPoints());
	if (Part > 0 && Economy.TrySpendBuildingPoints(Part))
	{
		M_Savings += Part;
	}
	return M_Savings >= Cost;
}

void FCoopParisBaseYard::GiveBackSavings(const ASkirmishEnemyController& Controller)
{
	if (M_Savings > 0)
	{
		Controller.GetEnemyStrategicAIComponent()->AddBuildingPoints(M_Savings);
	}
	M_Savings = 0;
}

void FCoopParisBaseYard::Build(const ASkirmishEnemyController& Controller, const int32 Place)
{
	using namespace CoopParisBaseYardPrivate;
	UWorld& World = *Controller.GetWorld();
	const TOptional<FCoopParisYardSite> Site = FindSite(World, Places[Place]);
	ABuildingExpansion* const Building = Site.IsSet()
		? Spawn(World, Places[Place], Site->Building, Controller.GetControlledPlayer()) : nullptr;
	if (not IsValid(Building))
	{
		RTSFunctionLibrary::ReportError(FString(TEXT("Coop Paris: could not begin a building of the Soviet base: ")) + Places[Place].Asset);
		Dismiss();
		GiveBackSavings(Controller);
		return;
	}
	Building->StartFieldDefenseConstruction(Site->Building.GetLocation(), Site->Building.Rotator());
	if (Building->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild)
	{
		RTSFunctionLibrary::ReportError(FString(TEXT("Coop Paris: a building of the Soviet base does not rise: ")) + Places[Place].Asset);
		Building->Destroy();
		Dismiss();
		GiveBackSavings(Controller);
		return;
	}
	// More was saved only when a dearer building came up before.
	M_Savings -= Places[Place].Cost;
	GiveBackSavings(Controller);
	M_Construction = {Building, Place, World.GetTimeSeconds()};
	UE_LOG(LogCoopParisYard, Display, TEXT("RTS_PARIS yard: the planner has no room, %s begins on its fixed place, cost=%d seconds=%.0f"),
	       *Building->GetName(), Places[Place].Cost, Places[Place].Seconds);
}
