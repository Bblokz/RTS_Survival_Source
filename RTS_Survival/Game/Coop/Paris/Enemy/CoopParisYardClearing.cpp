// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisYardClearing.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoopParisBaseYard.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace CoopParisYardClearingPrivate
{
	// As high as the planner looks, and above the bumps of the ground.
	constexpr double HalfHeightCm = 425.0;
	constexpr double LiftCm = 20.0;
	constexpr int32 MostNames = 4;

	/** @return The squad or vehicle that this actor is or belongs to, or null for anything that cannot drive off. */
	AActor* FindUnit(AActor* const Actor)
	{
		if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(Actor))
		{
			return Soldier->GetHasSquadController() ? Soldier->GetSquadControllerChecked().Get() : nullptr;
		}
		return IsValid(Actor) && Actor->IsA<ATankMaster>() && not Actor->IsA<ANomadicVehicle>() ? Actor : nullptr;
	}
}

bool FCoopParisYardClearing::GetIsNavigationOnly(const UPrimitiveComponent& Component)
{
	const UBoxComponent* const Box = Cast<UBoxComponent>(&Component);
	return IsValid(Box) && Box->bDynamicObstacle && Box->CanEverAffectNavigation() && IsValid(Box->GetOwner())
		&& Box->GetOwner()->IsA<ANomadicVehicle>();
}

FString FCoopParisYardClearing::DescribeHeadquarters(const UWorld& World, const int32 Player)
{
	FString Text;
	for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
	{
		TInlineComponentArray<UPrimitiveComponent*> Components(*It);
		const bool bIsUnpacked = FRTSPlayers::GetOwningPlayerOfActor(*It) == Player
			&& Components.ContainsByPredicate([](const UPrimitiveComponent* const One) { return GetIsNavigationOnly(*One); });
		if (not bIsUnpacked)
		{
			continue;
		}
		for (const UPrimitiveComponent* const Component : Components)
		{
			const bool bCounts = GetIsNavigationOnly(*Component) || (Component->IsA<UStaticMeshComponent>() && Component->IsCollisionEnabled());
			const FBox Bounds = Component->Bounds.GetBox();
			Text += bCounts ? FString::Printf(TEXT(" [%s.%s x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f]"), *It->GetName(), *Component->GetName(),
			                                  Bounds.Min.X, Bounds.Max.X, Bounds.Min.Y, Bounds.Max.Y, Bounds.Min.Z, Bounds.Max.Z) : FString();
		}
	}
	return Text;
}

FCoopParisYardHindrance FCoopParisYardClearing::Find(const UWorld& World, const FCoopParisYardSite& Site, const AActor* const Box)
{
	using namespace CoopParisYardClearingPrivate;
	FCollisionObjectQueryParams Objects;
	for (const ECollisionChannel Channel : {COLLISION_OBJ_BUILDING_PLACEMENT, COLLISION_OBJ_ENEMY, COLLISION_OBJ_PLAYER,
	                                        ECC_Pawn, ECC_WorldStatic, ECC_WorldDynamic})
	{
		Objects.AddObjectTypesToQuery(Channel);
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CoopParisYardPlace), false);
	Query.AddIgnoredActor(Site.Ground.Get());
	Query.AddIgnoredActor(Box);
	TArray<FOverlapResult> Hits;
	World.OverlapMultiByObjectType(Hits, Site.Footprint.GetLocation() + FVector(0.0, 0.0, HalfHeightCm + LiftCm),
	                               Site.Footprint.GetRotation(), Objects,
	                               FCollisionShape::MakeBox(FVector(Site.HalfExtent, HalfHeightCm)), Query);
	FCoopParisYardHindrance Hindrance;
	TArray<FString> Names;
	for (const FOverlapResult& Hit : Hits)
	{
		const UPrimitiveComponent* const Component = Hit.GetComponent();
		if (not IsValid(Component) || GetIsNavigationOnly(*Component))
		{
			continue;
		}
		AActor* const Unit = FindUnit(Hit.GetActor());
		Hindrance.bIsSolid |= not IsValid(Unit);
		if (IsValid(Unit))
		{
			Hindrance.Units.AddUnique(Unit);
		}
		if (Names.Num() < MostNames)
		{
			Names.AddUnique(GetNameSafe(Hit.GetActor()) + TEXT(".") + GetNameSafe(Component));
		}
	}
	Names.Sort();
	Hindrance.Names = FString::Join(Names, TEXT(" "));
	return Hindrance;
}

int32 FCoopParisYardClearing::SendOff(const UWorld& World, const FCoopParisYardSite& Site, const FCoopParisYardHindrance& Hindrance,
                                      const int32 Player)
{
	constexpr double SearchCm = 300.0;
	int32 Sent = 0;
	for (const TWeakObjectPtr<AActor>& Entry : Hindrance.Units)
	{
		AActor* const Unit = Entry.Get();
		ICommands* const Commands = Cast<ICommands>(Unit);
		const bool bIsMine = RTSFunctionLibrary::RTSIsValid(Unit) && FRTSPlayers::GetOwningPlayerOfActor(Unit) == Player;
		if (not bIsMine || Commands == nullptr || not Commands->GetIsUnitIdle() || IsValid(Unit->FindComponentByClass<UHarvester>()))
		{
			continue;
		}
		const TOptional<FVector> Beside = FindGroundBeside(World, Site, SkirmishUnitOrders::GetUnitLocation(*Unit));
		Sent += Beside.IsSet() && SkirmishUnitOrders::IssueMove(*Unit, *Beside, SearchCm) == ESkirmishOrderResult::Issued ? 1 : 0;
	}
	return Sent;
}

TOptional<FVector> FCoopParisYardClearing::FindGroundBeside(const UWorld& World, const FCoopParisYardSite& Site, const FVector& From)
{
	// A squad stands in a circle of about 4 m round its middle.
	constexpr double BesideCm = 900.0;
	constexpr double StepCm = 600.0;
	constexpr double LeastCm = 600.0;
	const FVector Extent(200.0, 200.0, 500.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	const FVector2D Reach = Site.HalfExtent + FVector2D(BesideCm);
	TOptional<FVector> Nearest;
	for (double X = -Reach.X; IsValid(Navigation) && X <= Reach.X + 1.0; X += StepCm)
	{
		for (double Y = -Reach.Y; Y <= Reach.Y + 1.0; Y += StepCm)
		{
			const bool bIsBeside = FMath::Abs(X) > Reach.X - StepCm || FMath::Abs(Y) > Reach.Y - StepCm;
			FNavLocation Spot;
			if (not bIsBeside || not Navigation->ProjectPointToNavigation(Site.Footprint.TransformPosition(FVector(X, Y, 0.0)), Spot, Extent))
			{
				continue;
			}
			const FVector Local = Site.Footprint.InverseTransformPosition(Spot.Location);
			const bool bIsOff = FMath::Abs(Local.X) > Site.HalfExtent.X + LeastCm || FMath::Abs(Local.Y) > Site.HalfExtent.Y + LeastCm;
			// Houses and the other places of the base lie under boxes of this type.
			const bool bIsKept = World.OverlapAnyTestByObjectType(
				Spot.Location + FVector::UpVector * CoopParisYardClearingPrivate::HalfHeightCm, FQuat::Identity,
				FCollisionObjectQueryParams(COLLISION_OBJ_BUILDING_PLACEMENT), FCollisionShape::MakeSphere(CoopParisYardClearingPrivate::LiftCm));
			const bool bIsNearer = not Nearest.IsSet()
				|| FVector::DistSquared2D(Spot.Location, From) < FVector::DistSquared2D(*Nearest, From);
			if (bIsOff && not bIsKept && bIsNearer)
			{
				Nearest = Spot.Location;
			}
		}
	}
	return Nearest;
}
