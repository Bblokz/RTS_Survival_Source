// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisBlindAttack.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogCoopParisBlind, Log, All);

namespace CoopParisBlindAttackPrivate
{
	constexpr double LookSeconds = 10.0;
	// Defenders walk about, so a circle without cover now can have some a little later.
	constexpr double GiveUpSeconds = 60.0;
	constexpr double IdleSeconds = 60.0;
	constexpr double LongestSeconds = 240.0;
	constexpr int32 FewestPlaces = 3;
	constexpr double ApartCm = 400.0;
	// Defenders fire into the circle from a little outside too.
	constexpr double DefendersBesideCm = 2500.0;
	constexpr double GunHeightCm = 150.0;
	constexpr double VehicleMiddleCm = 100.0;
}

bool FCoopParisBlindAttack::GetIsWanted() const
{
	static const bool bIsAsked = FParse::Param(FCommandLine::Get(), TEXT("ParisBlindAttack"));
	return bIsAsked && M_Stage == EStage::Waits;
}

bool FCoopParisBlindAttack::Owns(const AActor& Unit) const
{
	return M_Stage == EStage::Runs && M_Units.ContainsByPredicate([&Unit](const TWeakObjectPtr<AActor>& Own)
	{
		return Own.Get() == &Unit;
	});
}

void FCoopParisBlindAttack::TryBegin(const UWorld& World, const ASupplyPoint& Point, const ECoopParisCrown Crown,
                                     const TArray<AActor*>& Units, const double Seconds)
{
	using namespace CoopParisBlindAttackPrivate;
	if (not GetIsWanted() || Units.IsEmpty())
	{
		return;
	}
	M_FirstTryAt = M_FirstTryAt <= 0.0 ? Seconds : M_FirstTryAt;
	const uint8 Player = FRTSPlayers::GetOwningPlayerOfActor(Units[0]);
	const TArray<AActor*> Defenders = FindDefenders(World, Point);
	const TArray<FVector> Places = FindHiddenPlaces(World, Point, Defenders, Player);
	if (Defenders.IsEmpty() || Places.Num() < FewestPlaces)
	{
		M_Stage = Seconds - M_FirstTryAt > GiveUpSeconds ? EStage::Over : EStage::Waits;
		UE_LOG(LogCoopParisBlind, Display, TEXT("RTS_PARIS_BLIND t=%.0f %s no ground out of sight: places=%d defenders=%d gives_up=%d"), Seconds,
		       CoopParis::Name(Crown), Places.Num(), Defenders.Num(), M_Stage == EStage::Over ? 1 : 0);
		return;
	}
	M_Stage = EStage::Runs;
	M_Crown = Crown;
	M_Point = &Point;
	M_Player = Player;
	M_StartedAt = Seconds;
	FString Orders;
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		const FVector& Place = Places[Index % Places.Num()];
		ICommands* const Commands = Cast<ICommands>(Units[Index]);
		const int32 Answer = Commands == nullptr ? -1 : static_cast<int32>(Commands->AttackMoveToLocation(Place, true, FRotator::ZeroRotator));
		M_Units.Add(Units[Index]);
		Orders += FString::Printf(TEXT(" [%s to (%.0f,%.0f,%.0f) e%d]"), *Units[Index]->GetName(), Place.X, Place.Y, Place.Z, Answer);
	}
	UE_LOG(LogCoopParisBlind, Display, TEXT("RTS_PARIS_BLIND t=%.0f %s begins player=%d defenders=%d places=%d%s"), Seconds, CoopParis::Name(Crown),
	       Player, Defenders.Num(), Places.Num(), *Orders);
}

void FCoopParisBlindAttack::Step(const UWorld& World, const double Seconds)
{
	using namespace CoopParisBlindAttackPrivate;
	const ASupplyPoint* const Point = M_Point.Get();
	if (M_Stage != EStage::Runs || Seconds < M_NextLook || not IsValid(Point))
	{
		return;
	}
	M_NextLook = Seconds + LookSeconds;
	const TArray<AActor*> Defenders = FindDefenders(World, *Point);
	const FCount Count = CountUnits(World, *Point, Defenders);
	const FString End = FindEnd(*Point, Count, Seconds);
	UE_LOG(LogCoopParisBlind, Display, TEXT("RTS_PARIS_BLIND t=%.0f %s after=%.0f alive=%d/%d order_done=%d inside=%d see_a_defender=%d defenders=%d "
		       "flag_owner=%d flag=%.2f%s%s"),
	       Seconds, CoopParis::Name(M_Crown), Seconds - M_StartedAt, Count.Alive, M_Units.Num(), Count.Free, Count.Inside, Count.Seeing,
	       Defenders.Num(), Point->GetOwningPlayer(), Point->GetCaptureProgress(), End.IsEmpty() ? TEXT("") : TEXT(" END "), *End);
	M_Stage = End.IsEmpty() ? EStage::Runs : EStage::Over;
}

FString FCoopParisBlindAttack::FindEnd(const ASupplyPoint& Point, const FCount& Count, const double Seconds)
{
	using namespace CoopParisBlindAttackPrivate;
	const bool bIsIdle = Count.Alive > 0 && Count.Free == Count.Alive;
	M_IdleSince = not bIsIdle ? 0.0 : M_IdleSince <= 0.0 ? Seconds : M_IdleSince;
	if (Point.GetOwningPlayer() == M_Player)
	{
		return TEXT("flag taken");
	}
	if (Count.Alive == 0)
	{
		return TEXT("all lost");
	}
	if (bIsIdle && Seconds - M_IdleSince >= IdleSeconds)
	{
		return TEXT("stands idle, flag not taken");
	}
	return Seconds - M_StartedAt >= LongestSeconds ? FString(TEXT("out of time, flag not taken")) : FString();
}

FCoopParisBlindAttack::FCount FCoopParisBlindAttack::CountUnits(const UWorld& World, const ASupplyPoint& Point,
                                                                const TArray<AActor*>& Defenders) const
{
	FCount Count;
	for (const TWeakObjectPtr<AActor>& Own : M_Units)
	{
		AActor* const Unit = Own.Get();
		if (not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			continue;
		}
		const FVector At = SkirmishUnitOrders::GetUnitLocation(*Unit);
		const bool bSees = Defenders.ContainsByPredicate([this, &World, &At](const AActor* const Defender)
		{
			return GetSees(World, At, *Defender, M_Player);
		});
		++Count.Alive;
		Count.Free += SkirmishUnitOrders::GetIsFreeForOrders(*Unit) ? 1 : 0;
		Count.Inside += FVector::Dist2D(At, Point.GetActorLocation()) < Point.GetSupplyPointSettings().CaptureRadius ? 1 : 0;
		Count.Seeing += bSees ? 1 : 0;
	}
	return Count;
}

TArray<AActor*> FCoopParisBlindAttack::FindDefenders(const UWorld& World, const ASupplyPoint& Point)
{
	const double ReachCm = Point.GetSupplyPointSettings().CaptureRadius + CoopParisBlindAttackPrivate::DefendersBesideCm;
	TArray<AActor*> Defenders;
	const auto Note = [&Defenders, &Point, ReachCm](AActor* const Unit)
	{
		if (RTSFunctionLibrary::RTSIsValid(Unit) && not Unit->IsA<ANomadicVehicle>()
			&& FRTSPlayers::GetOwningPlayerOfActor(Unit) == FRTSMatchSlots::Soviet
			&& FVector::Dist2D(Unit->GetActorLocation(), Point.GetActorLocation()) < ReachCm)
		{
			Defenders.Add(Unit);
		}
	};
	for (TActorIterator<ASquadUnit> It(&World); It; ++It)
	{
		Note(*It);
	}
	for (TActorIterator<ATankMaster> It(&World); It; ++It)
	{
		Note(*It);
	}
	return Defenders;
}

bool FCoopParisBlindAttack::GetSees(const UWorld& World, const FVector& From, const AActor& Defender, const uint8 Player)
{
	using namespace CoopParisBlindAttackPrivate;
	// A soldier's origin is his middle, a vehicle's its underside.
	const FVector Middle(0.0, 0.0, Defender.IsA<ASquadUnit>() ? 0.0 : VehicleMiddleCm);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CoopParisBlindAttack), false);
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Query, Player);
	FHitResult Hit;
	const bool bIsStopped = World.LineTraceSingleByChannel(Hit, From + FVector::UpVector * GunHeightCm, Defender.GetActorLocation() + Middle,
	                                                       FRTSPlayerCollision::GetWeaponTraceChannel(Player), Query);
	const AActor* const Struck = Hit.GetActor();
	// Another Soviet in the way is something to shoot at as well.
	return not bIsStopped || Struck == &Defender || (IsValid(Struck) && (Struck->IsAttachedTo(&Defender)
		|| FRTSPlayers::GetOwningPlayerOfActor(Struck) == FRTSMatchSlots::Soviet));
}

TArray<FVector> FCoopParisBlindAttack::FindHiddenPlaces(const UWorld& World, const ASupplyPoint& Point, const TArray<AActor*>& Defenders,
                                                        const uint8 Player)
{
	using namespace CoopParisBlindAttackPrivate;
	constexpr double FullTurn = 360.0;
	constexpr double TurnStep = 15.0;
	const double RingShares[] = {0.9, 0.75, 0.6, 0.45};
	const FVector Extent(150.0, 150.0, 500.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	TArray<FVector> Places;
	for (const double Share : RingShares)
	{
		for (double Turn = 0.0; IsValid(Navigation) && Turn < FullTurn; Turn += TurnStep)
		{
			const FVector Wanted = Point.GetActorLocation()
				+ FRotator(0.0, Turn, 0.0).Vector() * Point.GetSupplyPointSettings().CaptureRadius * Share;
			FNavLocation Spot;
			const bool bIsOpen = Navigation->ProjectPointToNavigation(Wanted, Spot, Extent);
			const bool bIsApart = not Places.ContainsByPredicate([&Spot](const FVector& Other)
			{
				return FVector::Dist2D(Other, Spot.Location) < ApartCm;
			});
			const bool bIsHidden = bIsOpen && bIsApart && not Defenders.ContainsByPredicate([&World, &Spot, Player](const AActor* const Defender)
			{
				return GetSees(World, Spot.Location, *Defender, Player);
			});
			if (bIsHidden)
			{
				Places.Add(Spot.Location);
			}
		}
	}
	return Places;
}

#endif
