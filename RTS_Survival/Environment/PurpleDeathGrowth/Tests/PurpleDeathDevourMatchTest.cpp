// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourMatchTest.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevour.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisDirector.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDevourTest, Log, All);

namespace PurpleDevourKeepNests
{
	void MendVehicle(AActor* const Vehicle)
	{
		UHealthComponent* const Health = IsValid(Vehicle) ? Vehicle->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health) && Health->GetCurrentHealth() > 0.f && not FPurpleDeathDevour::GetIsTaken(*Vehicle))
		{
			(void)Health->Heal(Health->GetMaxHealth());
		}
	}
}

#if RTS_WITH_MAP_TESTS
namespace PurpleDevourKeepNests
{
	void Start(UWorld* const World)
	{
		constexpr float StepSeconds = 0.25f;
		constexpr bool bLoops = true;
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World]
		{
			UPurpleDeathGrowthSubsystem* const Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
			for (const TCHAR* const Id : {TEXT("Nest_Tower"), TEXT("Nest_Arc"), TEXT("Nest_Invalides")})
			{
				(void)(IsValid(Growth) && Growth->HealBody(Id, 1.f));
			}
		}), StepSeconds, bLoops);
	}

	// For a script: parked tanks shoot at the nest whose cover shall take them.
	FAutoConsoleCommandWithWorld Command(TEXT("RTS.PurpleDevour.KeepNests"),
		TEXT("Test: heals the three nests of Paris four times a second."), FConsoleCommandWithWorldDelegate::CreateStatic(&Start));

	void KeepVehicles(UWorld* const World)
	{
		constexpr float StepSeconds = 0.25f;
		constexpr bool bLoops = true;
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World]
		{
			for (TActorIterator<ATankMaster> It(World); It; ++It)
			{
				MendVehicle(*It);
			}
		}), StepSeconds, bLoops);
	}

	// For a script: spines pierce a parked light tank before the cover can take it.
	FAutoConsoleCommandWithWorld VehicleCommand(TEXT("RTS.PurpleDevour.KeepVehicles"),
		TEXT("Test: repairs all vehicles four times a second."), FConsoleCommandWithWorldDelegate::CreateStatic(&KeepVehicles));

	void Report(UWorld* const World)
	{
		const UPurpleDeathGrowthSubsystem* const Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
		if (not IsValid(Growth))
		{
			return;
		}
		const FPurpleDeathDevourStats& Stats = Growth->GetDevour().GetStats();
		UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_OWN mean_ms=%.4f worst_ms=%.2f ticks=%d wrapped=%d sections=%d houses_gone=%d "
			       "taken=%d gone=%d caught=%d freed=%d street=%d rows_per_minute=%d"), Stats.GetMeanMs(), Stats.WorstMs, Stats.NumTicks, Stats.NumWrapped,
		       Stats.NumSectionsFallen, Stats.NumHousesGone, Stats.NumTaken, Stats.NumGone, Stats.NumCaught, Stats.NumFreed,
		       Stats.NumStreetPieces, Stats.MostRowsPerMinute);
	}

	FAutoConsoleCommandWithWorld ReportCommand(TEXT("RTS.PurpleDevour.Report"),
		TEXT("Test: writes counts and cost of what the growth devours."), FConsoleCommandWithWorldDelegate::CreateStatic(&Report));
}
#endif

bool UPurpleDeathDevourMatchTest::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("RTSPurpleDevourTest"));
#else
	return false;
#endif
}

TStatId UPurpleDeathDevourMatchTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPurpleDeathDevourMatchTest, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS

namespace PurpleDeathDevourMatchTest
{
	constexpr double StepSeconds = 0.5;
	constexpr double ReportSeconds = 20.0;
	constexpr double LongestSeconds = 1300.0;
	// Long enough for the other side to reach its own verdict.
	constexpr double QuitAfterSeconds = 40.0;
	// The guest first: when the host closes, a guest goes back to the main menu as for a player, and this test with its world.
	constexpr double GuestQuitsEarlierSeconds = 20.0;
	constexpr float NestReachCm = 9000.f;
	constexpr float FrontCmPerSecond = 100.f;
	constexpr float NestCircleCm = 2500.f;
	constexpr float GrownShare = 0.6f;
	constexpr double LeaveAfterSeconds = 20.0;
	constexpr double ShootAfterSeconds = 10.0;
	constexpr double LeaveWayCm = 9000.0;
	constexpr float RegrownShare = 0.15f;
	constexpr int32 MaxTries = 12;

	enum class EEnd : uint8 { Taken, Leaves, Shot, Last };

	struct FKind
	{
		const TCHAR* Name;
		ETankSubtype Tank;
		EEnd End;
	};

	const FKind Kinds[] = {
		{TEXT("light"), ETankSubtype::Tank_Pz38t, EEnd::Taken},
		{TEXT("medium"), ETankSubtype::Tank_PzIV_H, EEnd::Taken},
		{TEXT("heavy"), ETankSubtype::Tank_Tiger, EEnd::Taken},
		{TEXT("leaver"), ETankSubtype::Tank_PzIV_H, EEnd::Leaves},
		{TEXT("shot"), ETankSubtype::Tank_PzIV_H, EEnd::Shot},
		{TEXT("carrier"), ETankSubtype::Tank_Sdkfz251_Transport, EEnd::Taken},
		{TEXT("last"), ETankSubtype::Tank_Pz38t, EEnd::Last}};
	constexpr int32 LastKind = UE_ARRAY_COUNT(Kinds) - 1;

	bool GetIsAlive(AActor* const Unit)
	{
		return IsValid(Unit) && Unit->IsUnitAlive();
	}
}

void UPurpleDeathDevourMatchTest::Deinitialize()
{
	if (URuinFallSubsystem* const Ruins = GetWorld()->GetSubsystem<URuinFallSubsystem>())
	{
		Ruins->OnSectionLanded.Remove(M_LandedHandle);
	}
	Super::Deinitialize();
}

bool UPurpleDeathDevourMatchTest::GetIsHost() const
{
	return GetWorld()->GetNetMode() != NM_Client;
}

const FPurpleDeathBody* UPurpleDeathDevourMatchTest::FindNest(const UPurpleDeathGrowthSubsystem& Growth)
{
	for (const ECoopParisCrown Crown : {ECoopParisCrown::Arc, ECoopParisCrown::Invalides, ECoopParisCrown::Tower})
	{
		const FPurpleDeathBody* const Nest = Growth.FindBody(CoopParis::NestId(Crown));
		if (Nest != nullptr && Nest->GetIsAlive())
		{
			return Nest;
		}
	}
	return nullptr;
}

void UPurpleDeathDevourMatchTest::OpenNest(UPurpleDeathGrowthSubsystem& Growth) const
{
	const UCoopParisDirector* const Director = GetWorld()->GetSubsystem<UCoopParisDirector>();
	if (not IsValid(Director) || Director->GetStatus() == nullptr)
	{
		return;
	}
	ECoopParisCrown Best = ECoopParisCrown::Arc;
	double BestCm = TNumericLimits<double>::Max();
	for (const ECoopParisCrown Crown : {ECoopParisCrown::Arc, ECoopParisCrown::Invalides, ECoopParisCrown::Tower})
	{
		for (TActorIterator<ADestructableEnvActor> It(GetWorld()); It; ++It)
		{
			const double Cm = URuinFallSubsystem::GetIsSectionRuin(**It)
				? FVector::Dist2D(It->GetActorLocation(), Director->GetMap().GetNest(Crown)) : TNumericLimits<double>::Max();
			Best = Cm < BestCm ? Crown : Best;
			BestCm = FMath::Min(BestCm, Cm);
		}
	}
	using namespace PurpleDeathDevourMatchTest;
	Growth.SetDangerous(true);
	const bool bIsOpen = Growth.OpenNest(CoopParis::NestId(Best), Director->GetMap().GetNest(Best), NestReachCm, FrontCmPerSecond);
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST nest %s open=%d nearest house at %.0f m"), *CoopParis::NestId(Best).ToString(),
	       bIsOpen ? 1 : 0, BestCm / 100.0);
}

void UPurpleDeathDevourMatchTest::Tick(const float DeltaTime)
{
	using namespace PurpleDeathDevourMatchTest;
	Super::Tick(DeltaTime);
	const double Now = FPlatformTime::Seconds();
	UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	if (M_QuitSeconds > 0.0)
	{
		if (Now > M_QuitSeconds && IsValid(Growth))
		{
			// The last count of the units, long after the last vehicle has gone: none may have stayed behind.
			Report(*Growth);
		}
		if (Now > M_QuitSeconds)
		{
			FPlatformMisc::RequestExit(false);
			M_QuitSeconds = TNumericLimits<double>::Max();
		}
		return;
	}
	if (not IsValid(Growth) || Match == nullptr || not Match->bReleased)
	{
		return;
	}
	const FPurpleDeathBody* const Nest = FindNest(*Growth);
	if (M_StartSeconds <= 0.0)
	{
		if (Nest != nullptr)
		{
			Start(*Growth, Now);
		}
		else if (GetIsHost() && Now > M_NextStepSeconds)
		{
			M_NextStepSeconds = Now + StepSeconds;
			OpenNest(*Growth);
		}
		return;
	}
	M_WorstTickMs = FMath::Max(M_WorstTickMs, Growth->GetLastTickMs());
	M_SumTickMs += Growth->GetLastTickMs();
	++M_NumTicks;
	if (Now < M_NextStepSeconds)
	{
		return;
	}
	M_NextStepSeconds = Now + StepSeconds;
	if (GetIsHost() && Nest != nullptr)
	{
		// The parked tanks shoot at it, and it must last longer than they do.
		constexpr float Everything = 1.f;
		(void)Growth->HealBody(Nest->Id, Everything);
		WatchParked(*Growth, Nest->Location, Now);
	}
	Judge(*Growth, Now);
}

void UPurpleDeathDevourMatchTest::Start(UPurpleDeathGrowthSubsystem& Growth, const double Now)
{
	M_StartSeconds = Now;
	if (URuinFallSubsystem* const Ruins = GetWorld()->GetSubsystem<URuinFallSubsystem>())
	{
		M_LandedHandle = Ruins->OnSectionLanded.AddUObject(this, &UPurpleDeathDevourMatchTest::OnSectionLanded);
	}
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST start side=%s dangerous=%d"), GetIsHost() ? TEXT("host") : TEXT("guest"),
	       Growth.GetIsDangerous() ? 1 : 0);
}

bool UPurpleDeathDevourMatchTest::FindPlace(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Nest, FVector& OutPlace) const
{
	constexpr double ApartCm = 900.0;
	constexpr double NearestCm = 1000.0;
	constexpr double RingCm = 350.0;
	constexpr int32 Rings = 6;
	constexpr int32 TurnsPerRing = 24;
	constexpr double FullCircle = 360.0;
	const FVector Extent(150.0, 150.0, 600.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	for (int32 Try = 0; IsValid(Navigation) && Try < Rings * TurnsPerRing; ++Try)
	{
		const double Yaw = FullCircle * (Try % TurnsPerRing) / TurnsPerRing;
		const FVector Wish = Nest + FRotator(0.0, Yaw, 0.0).Vector() * (NearestCm + RingCm * (Try / TurnsPerRing));
		FNavLocation Spot;
		if (not Navigation->ProjectPointToNavigation(Wish, Spot, Extent) || not Growth.IsCovered(Spot.Location))
		{
			continue;
		}
		const bool bIsTaken = M_Parked.ContainsByPredicate([&Spot](const FParked& Other)
		{
			return Other.Unit.IsValid() && FVector::Dist2D(Other.Unit->GetActorLocation(), Spot.Location) < ApartCm;
		});
		if (not bIsTaken)
		{
			OutPlace = Spot.Location;
			return true;
		}
	}
	return false;
}

void UPurpleDeathDevourMatchTest::Park(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Nest, const int32 Kind,
                                       const double Now)
{
	const PurpleDeathDevourMatchTest::FKind& Wanted = PurpleDeathDevourMatchTest::Kinds[Kind];
	constexpr double LiftCm = 60.0;
	FVector Place = FVector::ZeroVector;
	const bool bHasPlace = FindPlace(Growth, Nest, Place);
	const FTransform Spot((Place - Nest).GetSafeNormal2D().Rotation(), Place + FVector::UpVector * LiftCm);
	AActor* const Unit = bHasPlace
		? Spawn(FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Wanted.Tank)), Spot) : nullptr;
	const TOptional<EPurpleDeathVehicleSize> Size = IsValid(Unit)
		? FPurpleDeathDevourVehicles::GetSize(*Unit) : TOptional<EPurpleDeathVehicleSize>();
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST park %s unit=%s size=%d place=%s"), Wanted.Name, *GetNameSafe(Unit),
	       Size.IsSet() ? static_cast<int32>(Size.GetValue()) : INDEX_NONE, *Place.ToCompactString());
	if (not IsValid(Unit))
	{
		return;
	}
	FParked& Parked = M_Parked.AddDefaulted_GetRef();
	Parked.Name = Wanted.Name;
	Parked.Unit = Unit;
	Parked.SpawnedAt = Now;
	Parked.Kind = Kind;
	if (Wanted.Tank == ETankSubtype::Tank_Sdkfz251_Transport)
	{
		Parked.Passengers = Cast<ASquadController>(Spawn(
			FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Ger_Scavengers)), Spot));
	}
}

AActor* UPurpleDeathDevourMatchTest::Spawn(const FTrainingOption& Option, const FTransform& Spot) const
{
	const ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(GetWorld());
	UClass* const UnitClass = IsValid(Spawner)
		? Spawner->GetTrainingOptionClassForPlayer(Option, FRTSMatchSlots::Host).LoadSynchronous() : nullptr;
	return UnitClass != nullptr
		? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), UnitClass, Spot, FRTSMatchSlots::Host) : nullptr;
}

void UPurpleDeathDevourMatchTest::StepPassengers(FParked& Parked)
{
	ASquadController* const Squad = Parked.Passengers.Get();
	UCargoSquad* const Cargo = IsValid(Squad) ? Squad->FindComponentByClass<UCargoSquad>() : nullptr;
	if (not IsValid(Cargo) || not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	if (not Parked.bHasBoarded)
	{
		constexpr bool bSwapAbilities = true;
		Parked.bHasBoarded = Cargo->EnterCargoImmediateInternal(Parked.Unit.Get(), bSwapAbilities);
		UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST squad gets in=%d"), Parked.bHasBoarded ? 1 : 0);
		return;
	}
	if (bM_HavePassengersLeft || Cargo->GetIsInsideCargo())
	{
		return;
	}
	bM_HavePassengersLeft = true;
	constexpr bool bSwapAbilities = true;
	const bool bGotInAgain = Cargo->EnterCargoImmediateInternal(Parked.Unit.Get(), bSwapAbilities);
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST squad got out at share %.2f with %d soldiers, gets in again=%d"),
	       FPurpleDeathDevour::GetClockShare(*Parked.Unit), Squad->GetSquadUnitsChecked().Num(), bGotInAgain ? 1 : 0);
}

void UPurpleDeathDevourMatchTest::DriveOut(AActor& Unit, const FVector& Nest) const
{
	const FVector Outwards = (Unit.GetActorLocation() - Nest).GetSafeNormal2D();
	const FVector Extent(1500.0, 1500.0, 1500.0);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Spot;
	ICommands* const Commands = Cast<ICommands>(&Unit);
	const FVector Wish = Nest + Outwards * PurpleDeathDevourMatchTest::LeaveWayCm;
	if (Commands == nullptr || not IsValid(Navigation) || not Navigation->ProjectPointToNavigation(Wish, Spot, Extent))
	{
		UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST leaver has no way out"));
		return;
	}
	constexpr bool bReplacesOrders = true;
	const ECommandQueueError Result = Commands->MoveToLocation(Spot.Location, bReplacesOrders, Outwards.Rotation());
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST leaver drives out, order=%d"), static_cast<int32>(Result));
}

void UPurpleDeathDevourMatchTest::Shoot(AActor& Unit) const
{
	// What a shell does, until it is dead: the limit of the cover's own damage must not protect it.
	constexpr float ShellDamage = 400.f;
	constexpr int32 MaxShells = 20;
	const FDamageEvent Shell = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	int32 Shells = 0;
	while (Shells < MaxShells && PurpleDeathDevourMatchTest::GetIsAlive(&Unit))
	{
		++Shells;
		(void)Unit.TakeDamage(ShellDamage, Shell, nullptr, nullptr);
	}
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST shot %d times in the cover, dead=%d"), Shells,
	       PurpleDeathDevourMatchTest::GetIsAlive(&Unit) ? 0 : 1);
}

void UPurpleDeathDevourMatchTest::WatchParked(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Nest, const double Now)
{
	using namespace PurpleDeathDevourMatchTest;
	if (not bM_HasParked && Growth.GetCoveredFraction(Nest, NestCircleCm) > GrownShare)
	{
		bM_HasParked = true;
		for (int32 Kind = 0; Kind < LastKind; ++Kind)
		{
			Park(Growth, Nest, Kind, Now);
		}
	}
	// Backwards: a vehicle that enemies shot is parked again at the end of the list.
	for (int32 Index = M_Parked.Num() - 1; Index >= 0; --Index)
	{
		if (not M_Parked[Index].bIsOver)
		{
			StepParked(Growth, Index, Nest, Now);
		}
	}
}

void UPurpleDeathDevourMatchTest::StepParked(const UPurpleDeathGrowthSubsystem& Growth, const int32 Index, const FVector& Nest,
                                             const double Now)
{
	using namespace PurpleDeathDevourMatchTest;
	FParked& Parked = M_Parked[Index];
	AActor* const Unit = Parked.Unit.Get();
	if (not GetIsAlive(Unit))
	{
		EndParked(Growth, Index, Nest, Now);
		return;
	}
	Parked.bWasTaken |= FPurpleDeathDevour::GetIsTaken(*Unit);
	StepPassengers(Parked);
	const EEnd End = Kinds[Parked.Kind].End;
	if (End != EEnd::Shot)
	{
		// The spines would pierce a light one before the cover can take it.
		PurpleDevourKeepNests::MendVehicle(Unit);
	}
	const double Age = Now - Parked.SpawnedAt;
	if (End == EEnd::Leaves && Age > LeaveAfterSeconds)
	{
		Parked.bIsOver = true;
		UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST leaver share for the AI %.2f"), FPurpleDeathDevour::GetClockShare(*Unit));
		DriveOut(*Unit, Nest);
	}
	if (End == EEnd::Shot && Age > ShootAfterSeconds)
	{
		Parked.bIsOver = true;
		Shoot(*Unit);
		bM_WasShotDead = not GetIsAlive(Parked.Unit.Get());
	}
}

void UPurpleDeathDevourMatchTest::EndParked(const UPurpleDeathGrowthSubsystem& Growth, const int32 Index, const FVector& Nest,
                                            const double Now)
{
	FParked& Parked = M_Parked[Index];
	Parked.bIsOver = true;
	bM_IsLateGone |= Parked.bWasTaken && Parked.Kind == PurpleDeathDevourMatchTest::LastKind;
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST %s is gone after %.1f s, %s"), Parked.Name, Now - Parked.SpawnedAt,
	       Parked.bWasTaken ? TEXT("taken") : TEXT("killed by others"));
	if (Parked.bWasTaken || M_NumTries >= PurpleDeathDevourMatchTest::MaxTries)
	{
		return;
	}
	++M_NumTries;
	const int32 Kind = Parked.Kind;
	Park(Growth, Nest, Kind, Now);
}

void UPurpleDeathDevourMatchTest::OnSectionLanded(const FRuinSectionEvent& Event)
{
	FBox& Stood = M_Fallen.FindOrAdd(Event.Ruin, FBox(ForceInit));
	Stood += Event.StoodIn;
	if (Event.bWasLast)
	{
		M_FreedPlaces.Add(Stood);
	}
}

float UPurpleDeathDevourMatchTest::GetCoveredShare(const UPurpleDeathGrowthSubsystem& Growth, const FBox& Place)
{
	int32 NumCells = 0;
	int32 NumCovered = 0;
	for (double X = Place.Min.X; X <= Place.Max.X; X += PurpleDeath::CellCm)
	{
		for (double Y = Place.Min.Y; Y <= Place.Max.Y; Y += PurpleDeath::CellCm)
		{
			++NumCells;
			NumCovered += Growth.IsCovered(FVector(X, Y, 0.0)) ? 1 : 0;
		}
	}
	return NumCells > 0 ? static_cast<float>(NumCovered) / NumCells : 0.f;
}

bool UPurpleDeathDevourMatchTest::GetIsAnyFreedPlaceCovered(const UPurpleDeathGrowthSubsystem& Growth) const
{
	return M_FreedPlaces.ContainsByPredicate([&Growth](const FBox& Place)
	{
		return GetCoveredShare(Growth, Place) > PurpleDeathDevourMatchTest::RegrownShare;
	});
}

bool UPurpleDeathDevourMatchTest::GetHasReturned() const
{
	const FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	return Match != nullptr && Match->Resume.IsValid() && Match->Resume->Host.Generation > 1;
}

bool UPurpleDeathDevourMatchTest::GetHasPassedMain(const UPurpleDeathGrowthSubsystem& Growth) const
{
	constexpr int32 NumParkedToLose = 4;
	const FPurpleDeathDevourStats& Stats = Growth.GetDevour().GetStats();
	const bool bHostSawAll = not GetIsHost() || (bM_WasShotDead && bM_HavePassengersLeft);
	return bHostSawAll && Stats.NumGone >= NumParkedToLose && Stats.NumFreed >= 1 && Stats.NumHousesGone >= 1 &&
		GetIsAnyFreedPlaceCovered(Growth);
}

bool UPurpleDeathDevourMatchTest::StepReturn(const UPurpleDeathGrowthSubsystem& Growth, const double Now)
{
	constexpr double LookSeconds = 1.0;
	FRTSMatchStart* const Match = FRTSMatchStart::Find(GetWorld());
	const FPurpleDeathDevourStats& Stats = Growth.GetDevour().GetStats();
	if (GetIsHost())
	{
		return bM_IsLateGone && GetHasReturned() && Match->Resume->Host.Phase == ERTSReturnPhase::Running;
	}
	if (GetHasReturned())
	{
		// This world began with the return: the only vehicle that it can have seen sink is the last one.
		return Stats.NumTaken >= 1 && Stats.NumGone >= 1;
	}
	if (M_LeaveSeconds <= 0.0 && Stats.NumTaken > M_NumTakenInMain)
	{
		M_LeaveSeconds = Now + LookSeconds;
	}
	if (M_LeaveSeconds > 0.0 && Now > M_LeaveSeconds && Match->Resume.IsValid())
	{
		UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST guest drops out while a vehicle sinks, time=%.1f"), Growth.GetGrowthTime());
		M_LeaveSeconds = TNumericLimits<double>::Max();
		Match->Resume->Lost(*Match, Match->Resume->Host.Generation);
	}
	return false;
}

void UPurpleDeathDevourMatchTest::Report(const UPurpleDeathGrowthSubsystem& Growth) const
{
	const FPurpleDeathDevourStats& Stats = Growth.GetDevour().GetStats();
	const UGameUnitManager* const Units = FRTS_Statics::GetGameUnitManager(GetWorld());
	constexpr uint8 Owner = FRTSMatchSlots::Host;
	UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST side=%s time=%.0f climbed=%d wrapped=%d sections=%d houses_gone=%d "
		       "place_covered=%d caught=%d freed=%d taken=%d gone=%d street=%d tick_ms mean=%.3f worst=%.2f own_ms mean=%.4f worst=%.2f rows_per_minute=%d tanks=%d soldiers=%d"),
	       GetIsHost() ? TEXT("host") : TEXT("guest"), Growth.GetGrowthTime(), Stats.NumClimbed, Stats.NumWrapped,
	       Stats.NumSectionsFallen, Stats.NumHousesGone, GetIsAnyFreedPlaceCovered(Growth) ? 1 : 0, Stats.NumCaught, Stats.NumFreed,
	       Stats.NumTaken, Stats.NumGone, Stats.NumStreetPieces, M_SumTickMs / FMath::Max(M_NumTicks, 1), M_WorstTickMs, Stats.GetMeanMs(), Stats.WorstMs,
	       Stats.MostRowsPerMinute, IsValid(Units) ? Units->GetTanksOfPlayerView(Owner).Num() : INDEX_NONE,
	       IsValid(Units) ? Units->GetSquadUnitsOfPlayerView(Owner).Num() : INDEX_NONE);
}

void UPurpleDeathDevourMatchTest::Judge(const UPurpleDeathGrowthSubsystem& Growth, const double Now)
{
	using namespace PurpleDeathDevourMatchTest;
	const TCHAR* const Side = GetIsHost() ? TEXT("host") : TEXT("guest");
	const bool bWasInMain = not bM_HasPassedMain;
	bM_HasPassedMain = bM_HasPassedMain || GetHasReturned() || GetHasPassedMain(Growth);
	if (bWasInMain && bM_HasPassedMain)
	{
		M_NumTakenInMain = Growth.GetDevour().GetStats().NumTaken;
		UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST first part done side=%s returned=%d"), Side, GetHasReturned() ? 1 : 0);
		Report(Growth);
	}
	const FPurpleDeathBody* const Nest = FindNest(Growth);
	if (bWasInMain && bM_HasPassedMain && GetIsHost() && Nest != nullptr)
	{
		Park(Growth, Nest->Location, LastKind, Now);
	}
	const bool bHasPassed = bM_HasPassedMain && StepReturn(Growth, Now);
	const bool bIsDone = bHasPassed || Now - M_StartSeconds > LongestSeconds;
	if (not bIsDone && Now < M_NextReportSeconds)
	{
		return;
	}
	M_NextReportSeconds = Now + ReportSeconds;
	Report(Growth);
	if (bIsDone)
	{
		M_QuitSeconds = Now + QuitAfterSeconds - (GetIsHost() ? 0.0 : GuestQuitsEarlierSeconds);
		UE_LOG(LogPurpleDevourTest, Display, TEXT("RTS_PD_TEST RESULT %s side=%s"), bHasPassed ? TEXT("PASS") : TEXT("FAIL"), Side);
	}
}

#else

void UPurpleDeathDevourMatchTest::Deinitialize()
{
	Super::Deinitialize();
}

void UPurpleDeathDevourMatchTest::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
}

#endif
