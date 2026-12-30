// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Haul.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDLasher.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackPhysicsMovementComp/TrackPhysicsMovement.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDAbilityHaul, Log, All);

namespace PDAbilityHaulStatics
{
	constexpr int32 CooldownSeconds = 3;

	// About 4.5 km/h: a fifth of what a tank drives, and under half of what the Reclaimer makes with a wreck.
	constexpr float DragSpeedCms = 130.f;
	// The most it asks of the physics to really make that speed against tracks and brakes.
	constexpr float MostBoost = 4.f;
	constexpr float BoostGainPerSecond = 3.f;
	constexpr float MostTurnDegreesPerSecond = 20.f;
	constexpr float AlignSeconds = 0.5f;

	// It pulls towards the point this far ahead; short, so that no corner of the way is cut.
	constexpr float LookAheadCm = 150.f;
	constexpr float SearchAheadCm = 600.f;
	// Home may move and others may shove the hull, so the way is looked for again.
	constexpr float PlanSeconds = 2.f;
	constexpr float SoonestPlanSeconds = 0.5f;
	constexpr float StrayedCm = 300.f;

	// Less way than this in a window is a stall; after this many in a row it gives up.
	constexpr float StallWindowSeconds = 3.f;
	constexpr float StallWayCm = 100.f;
	constexpr int32 MostStalls = 3;

	// Arrived at the end of the way, or this close to home: headquarters and nests stand on ground nobody enters.
	constexpr float ArrivedAtWayEndCm = 150.f;
	constexpr float ArrivedAtHomeCm = 1200.f;

	// Longer than a physics step; renewed every frame while it drags.
	constexpr float BraceOffSeconds = 0.25f;

	const FVector StartNavExtent(500.f, 500.f, 500.f);
	const FVector HomeNavExtent(2000.f, 2000.f, 1000.f);

	/** @return The body that physics moves; null for a hull that is dug in or otherwise held in place. */
	UPrimitiveComponent* FindHullBody(const AActor& Vehicle)
	{
		UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Vehicle.GetRootComponent());
		return IsValid(Root) && Root->IsSimulatingPhysics() ? Root : nullptr;
	}

	const FPDAbilityRegistrar GRegisterPDHaul(
		[](const AActor& Actor) { return Actor.IsA<APDLasher>(); },
		[]() -> UClass* { return UPDAbility_Haul::StaticClass(); });
}

// ---------------------------------------------------------------------------------------------------- rules

float PDHaulRules::DistanceAlong(const TArray<FVector>& Way, const FVector& Location, const float FromDistance,
                                 const float SearchAheadCm)
{
	const FVector Flat(1.0, 1.0, 0.0);
	const float Furthest = FromDistance + SearchAheadCm;
	float SegmentStart = 0.f;
	float Best = FromDistance;
	double BestSquared = TNumericLimits<double>::Max();
	for (int32 Index = 1; Index < Way.Num(); ++Index)
	{
		const FVector Start = Way[Index - 1] * Flat;
		const float Length = static_cast<float>(FVector::Dist2D(Way[Index - 1], Way[Index]));
		const float SegmentEnd = SegmentStart + Length;
		if (Length > UE_KINDA_SMALL_NUMBER && SegmentEnd >= FromDistance && SegmentStart <= Furthest)
		{
			const FVector Direction = (Way[Index] * Flat - Start) / Length;
			const float Projected = SegmentStart
				+ static_cast<float>(FVector::DotProduct(Location * Flat - Start, Direction));
			const float On = FMath::Clamp(Projected, FMath::Max(SegmentStart, FromDistance),
			                              FMath::Min(SegmentEnd, Furthest));
			const double Squared = FVector::DistSquared2D(Start + Direction * (On - SegmentStart), Location);
			if (Squared < BestSquared)
			{
				BestSquared = Squared;
				Best = On;
			}
		}
		SegmentStart = SegmentEnd;
	}
	return Best;
}

FVector PDHaulRules::PointAt(const TArray<FVector>& Way, const float Distance)
{
	if (Way.IsEmpty())
	{
		return FVector::ZeroVector;
	}
	float Left = FMath::Max(Distance, 0.f);
	for (int32 Index = 1; Index < Way.Num(); ++Index)
	{
		const float Length = static_cast<float>(FVector::Dist2D(Way[Index - 1], Way[Index]));
		if (Left <= Length && Length > UE_KINDA_SMALL_NUMBER)
		{
			return FMath::Lerp(Way[Index - 1], Way[Index], Left / Length);
		}
		Left -= Length;
	}
	return Way.Last();
}

float PDHaulRules::YawRateDegrees(const float HullYaw, const float TravelYaw, const float AlignSeconds,
                                  const float MostDegreesPerSecond)
{
	float Turn = FMath::FindDeltaAngleDegrees(HullYaw, TravelYaw);
	// Stern first is as good as bow first.
	if (FMath::Abs(Turn) > 90.f)
	{
		Turn -= FMath::Sign(Turn) * 180.f;
	}
	return FMath::Clamp(Turn / FMath::Max(AlignSeconds, UE_KINDA_SMALL_NUMBER), -MostDegreesPerSecond,
	                    MostDegreesPerSecond);
}

float PDHaulRules::StepBoost(const float Boost, const float MeasuredSpeed, const float WantedSpeed,
                             const float GainPerSecond, const float MostBoost, const float DeltaSeconds)
{
	const float Short = (WantedSpeed - MeasuredSpeed) / FMath::Max(WantedSpeed, 1.f);
	return FMath::Clamp(Boost + FMath::Clamp(Short, -1.f, 1.f) * GainPerSecond * DeltaSeconds, 1.f, MostBoost);
}

bool PDHaulRules::ChooseHome(const FVector& From, const TOptional<FVector>& Headquarters,
                             const TArray<FVector>& Buildings, FVector& OutHome)
{
	if (Headquarters.IsSet())
	{
		OutHome = Headquarters.GetValue();
		return true;
	}
	double NearestSquared = TNumericLimits<double>::Max();
	for (const FVector& Building : Buildings)
	{
		const double Squared = FVector::DistSquared2D(From, Building);
		if (Squared < NearestSquared)
		{
			NearestSquared = Squared;
			OutHome = Building;
		}
	}
	return not Buildings.IsEmpty();
}

// ---------------------------------------------------------------------------------------------------- ability

UPDAbility_Haul::UPDAbility_Haul()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

FText UPDAbility_Haul::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "HaulName", "Haul");
}

FText UPDAbility_Haul::GetDescription() const
{
	return NSLOCTEXT("PDAbility", "HaulDescription",
	                 "While coiled on a vehicle, drags it slowly towards your lines. Press again to stop.");
}

int32 UPDAbility_Haul::GetCooldownSeconds() const
{
	return PDAbilityHaulStatics::CooldownSeconds;
}

bool UPDAbility_Haul::CanActivate(const FVector& /*Point*/, const AActor* /*Target*/) const
{
	const ATankMaster* const Prey = GetHaulablePrey();
	FVector Home = FVector::ZeroVector;
	return Prey != nullptr && FindHome(Prey->GetActorLocation(), Home)
		&& FVector::Dist2D(Prey->GetActorLocation(), Home) > PDAbilityHaulStatics::ArrivedAtHomeCm;
}

ATankMaster* UPDAbility_Haul::GetHaulablePrey() const
{
	APDLasher* const Lasher = Cast<APDLasher>(GetOwner());
	if (not IsValid(Lasher) || not Lasher->IsUnitAlive() || Lasher->GetHold() != EPDLasherHold::Coiled)
	{
		return nullptr;
	}
	ATankMaster* const Prey = Lasher->GetPrey();
	if (not IsValid(Prey) || not Prey->IsUnitAlive() || not Prey->GetIsOnGround() || Prey->GetIsSwallowed())
	{
		return nullptr;
	}
	// A deployed building is not dragged off its foundation.
	const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Prey);
	if (Nomadic != nullptr && not Nomadic->GetIsInTruckMode())
	{
		return nullptr;
	}
	return PDAbilityHaulStatics::FindHullBody(*Prey) != nullptr ? Prey : nullptr;
}

bool UPDAbility_Haul::FindHome(const FVector& From, FVector& OutHome) const
{
	const UWorld* const World = GetWorld();
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(this);
	const uint8 Player = GetOwnerPlayer();
	if (not IsValid(World) || not IsValid(Units) || Player == 0)
	{
		return false;
	}
	TOptional<FVector> Headquarters;
	if (const ANomadicVehicle* const HQ = Units->GetHQForPlayer(Player); IsValid(HQ))
	{
		Headquarters = HQ->GetActorLocation();
	}
	TArray<FVector> Buildings;
	if (not Headquarters.IsSet())
	{
		for (const ABuildingExpansion* const Bxp : Units->GetPlayerBxps(Player))
		{
			if (IsValid(Bxp) && Bxp->GetIsStanding())
			{
				Buildings.Add(Bxp->GetActorLocation());
			}
		}
		for (ATankMaster* const Tank : Units->GetPlayerTanks(Player))
		{
			const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(Tank);
			if (IsValid(Nomadic) && not Nomadic->GetIsInTruckMode())
			{
				Buildings.Add(Nomadic->GetActorLocation());
			}
		}
		// The Purple Death has no headquarters; its nests are its buildings.
		const UPurpleDeathGrowthSubsystem* const Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
		if (IsValid(Growth) && Growth->GetGrowthOwner() == Player)
		{
			for (int32 Source = 0; Source < Growth->GetField().GetNumSources(); ++Source)
			{
				const FPurpleDeathBody* const Body = Growth->FindBody(Growth->FindBodyOfSource(Source));
				if (Body != nullptr && Body->GetIsAlive() && Body->Kind != EPurpleDeathBodyKind::Artery)
				{
					Buildings.Add(Body->Location);
				}
			}
		}
	}
	return PDHaulRules::ChooseHome(From, Headquarters, Buildings, OutHome);
}

bool UPDAbility_Haul::PlanWay(ATankMaster& Prey)
{
	using namespace PDAbilityHaulStatics;
	M_SecondsSincePlan = 0.f;
	UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(Navigation))
	{
		return false;
	}
	// As the vehicle would drive there itself: the mesh made for its size.
	const AAIController* const Controller = Prey.GetAIController();
	const FNavAgentProperties& Agent = IsValid(Controller)
		                                   ? Controller->GetNavAgentPropertiesRef()
		                                   : Prey.GetNavAgentPropertiesRef();
	const FVector From = Prey.GetActorLocation();
	const ANavigationData* const Paths = Navigation->GetNavDataForProps(Agent, From);
	FNavLocation Start;
	FNavLocation Goal;
	if (Paths == nullptr
		|| not Navigation->ProjectPointToNavigation(From, Start, StartNavExtent, Paths)
		|| not Navigation->ProjectPointToNavigation(M_Home, Goal, HomeNavExtent, Paths))
	{
		return false;
	}
	FPathFindingQuery Query(&Prey, *Paths, Start.Location, Goal.Location);
	Query.SetAllowPartialPaths(true);
	const FPathFindingResult Found = Navigation->FindPathSync(Query);
	if (not Found.IsSuccessful() || not Found.Path.IsValid() || Found.Path->GetPathPoints().Num() < 2)
	{
		return false;
	}
	M_Way.Reset();
	for (const FNavPathPoint& PathPoint : Found.Path->GetPathPoints())
	{
		M_Way.Add(PathPoint.Location);
	}
	M_AlongWay = 0.f;
	return true;
}

bool UPDAbility_Haul::GetHasArrived(const FVector& Place) const
{
	using namespace PDAbilityHaulStatics;
	return M_Way.IsEmpty()
		|| FVector::Dist2D(Place, M_Way.Last()) <= ArrivedAtWayEndCm
		|| FVector::Dist2D(Place, M_Home) <= ArrivedAtHomeCm;
}

bool UPDAbility_Haul::DoAbility(const FVector& /*Point*/, AActor* /*Target*/)
{
	ATankMaster* const Prey = GetHaulablePrey();
	if (Prey == nullptr || not FindHome(Prey->GetActorLocation(), M_Home) || not PlanWay(*Prey))
	{
		return false;
	}
	M_Prey = Prey;
	M_Boost = 1.f;
	M_NumStalls = 0;
	M_SecondsInStallWindow = 0.f;
	M_LastPlace = Prey->GetActorLocation();
	M_StallPlace = M_LastPlace;
	SetPreyBlocksNavigation(*Prey, false);
	SetAbilityActive(true);
	SetComponentTickEnabled(true);
	UE_LOG(LogPDAbilityHaul, Verbose, TEXT("PD_HAUL %s drags %s to %s"), *GetNameSafe(GetOwner()), *Prey->GetName(),
	       *M_Home.ToCompactString());
	return true;
}

void UPDAbility_Haul::OnDeactivated()
{
	SetComponentTickEnabled(false);
	ATankMaster* const Prey = M_Prey.Get();
	M_Prey.Reset();
	M_Way.Reset();
	// A vehicle that died is left to its death.
	if (not IsValid(Prey) || not Prey->IsUnitAlive())
	{
		return;
	}
	if (UPrimitiveComponent* const Body = PDAbilityHaulStatics::FindHullBody(*Prey))
	{
		Body->SetPhysicsLinearVelocity(FVector(0.0, 0.0, Body->GetPhysicsLinearVelocity().Z));
		Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
	// One that has orders looks after this itself.
	ICommands* const Commands = Cast<ICommands>(Prey);
	if (Commands != nullptr && Commands->GetActiveCommandID() == EAbilityID::IdIdle)
	{
		SetPreyBlocksNavigation(*Prey, true);
	}
}

void UPDAbility_Haul::SetPreyBlocksNavigation(ATankMaster& Prey, const bool bBlocks)
{
	if (URTSNavCollision* const NavCollision = Prey.FindComponentByClass<URTSNavCollision>())
	{
		NavCollision->EnableAffectNavmesh(bBlocks);
	}
}

void UPDAbility_Haul::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                    FActorComponentTickFunction* ThisTickFunction)
{
	using namespace PDAbilityHaulStatics;
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsAbilityActive() || DeltaTime <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	ATankMaster* const Prey = GetHaulablePrey();
	// Let go, died, or on another vehicle by now.
	if (Prey == nullptr || Prey != M_Prey.Get())
	{
		StopAbility();
		return;
	}
	const FVector Place = Prey->GetActorLocation();
	M_SecondsSincePlan += DeltaTime;
	const bool bHasStrayed = FVector::Dist2D(Place, PDHaulRules::PointAt(M_Way, M_AlongWay)) > StrayedCm;
	if (M_SecondsSincePlan >= PlanSeconds || (bHasStrayed && M_SecondsSincePlan >= SoonestPlanSeconds))
	{
		FVector Home = FVector::ZeroVector;
		if (not FindHome(Place, Home))
		{
			StopAbility();
			return;
		}
		M_Home = Home;
		(void)PlanWay(*Prey);
	}
	if (GetHasArrived(Place) || not UpdateStall(*Prey, DeltaTime))
	{
		StopAbility();
		return;
	}
	Pull(*Prey, DeltaTime);
}

bool UPDAbility_Haul::UpdateStall(ATankMaster& Prey, const float DeltaSeconds)
{
	using namespace PDAbilityHaulStatics;
	M_SecondsInStallWindow += DeltaSeconds;
	if (M_SecondsInStallWindow < StallWindowSeconds)
	{
		return true;
	}
	M_SecondsInStallWindow = 0.f;
	const bool bIsStalled = FVector::Dist2D(Prey.GetActorLocation(), M_StallPlace) < StallWayCm;
	M_StallPlace = Prey.GetActorLocation();
	M_NumStalls = bIsStalled ? M_NumStalls + 1 : 0;
	if (M_NumStalls >= MostStalls)
	{
		UE_LOG(LogPDAbilityHaul, Verbose, TEXT("PD_HAUL %s cannot drag %s any further"), *GetNameSafe(GetOwner()),
		       *Prey.GetName());
		return false;
	}
	if (bIsStalled)
	{
		(void)PlanWay(Prey);
	}
	return true;
}

void UPDAbility_Haul::Pull(ATankMaster& Prey, const float DeltaSeconds)
{
	using namespace PDAbilityHaulStatics;
	UPrimitiveComponent* const Body = FindHullBody(Prey);
	if (Body == nullptr)
	{
		return;
	}
	const FVector Place = Prey.GetActorLocation();
	M_AlongWay = PDHaulRules::DistanceAlong(M_Way, Place, M_AlongWay, SearchAheadCm);
	const FVector Direction = (PDHaulRules::PointAt(M_Way, M_AlongWay + LookAheadCm) - Place).GetSafeNormal2D();
	const float Measured = static_cast<float>(FVector::DotProduct(Place - M_LastPlace, Direction)) / DeltaSeconds;
	M_LastPlace = Place;
	M_Boost = PDHaulRules::StepBoost(M_Boost, Measured, DragSpeedCms, BoostGainPerSecond, MostBoost, DeltaSeconds);

	// The tracks would brace against being shoved and stop it.
	if (UTrackPhysicsMovement* const Tracks = Prey.FindComponentByClass<UTrackPhysicsMovement>())
	{
		Tracks->StartKnockback(BraceOffSeconds);
	}
	Body->WakeRigidBody();
	const float Speed = DragSpeedCms * M_Boost;
	// Height is left to physics: it lies on the ground and falls as before.
	Body->SetPhysicsLinearVelocity(FVector(Direction.X * Speed, Direction.Y * Speed,
	                                       Body->GetPhysicsLinearVelocity().Z));
	FVector Spin = Body->GetPhysicsAngularVelocityInDegrees();
	Spin.Z = PDHaulRules::YawRateDegrees(static_cast<float>(Prey.GetActorRotation().Yaw),
	                                     static_cast<float>(Direction.Rotation().Yaw), AlignSeconds,
	                                     MostTurnDegreesPerSecond);
	Body->SetPhysicsAngularVelocityInDegrees(Spin);
}
