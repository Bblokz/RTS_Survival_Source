// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BattalionTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMusterData.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopVehicleRescue.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSBattalionTest, Log, All);

namespace BattalionTest
{
	const TCHAR* Switch = TEXT("BattalionValidate");
	constexpr int32 HumanSeat = 1;
	// The player's HQ deploys first.
	constexpr double SettleSeconds = 20.;
	// Faster than the game's 70 s on Hard, and nobody may be left behind (only in this process, never saved).
	constexpr float SecondsPerTank = 20.f;
	constexpr float ArrivalWaitSeconds = 900.f;
	// The battalion on the attack is left alone this long: no new tank may come meanwhile.
	constexpr double AttackSeconds = 420.;
	// An attacker this near a unit or building of the player may stand still to fight.
	constexpr double FightCm = 12000.;
	constexpr double BaseCm = 25000.;
	constexpr double SinkAfterSeconds = 30.;
	// The bed of the harbour, and of the river next to it.
	const FVector Beds[] = {FVector(10600., -44500., -200.), FVector(14500., -44500., -200.)};
	constexpr double GiveUpSeconds = 1500.;
	constexpr double SampleSeconds = 1.;
	constexpr double MovedCm = 200.;
	constexpr double StuckSeconds = 90.;
	constexpr double MusterCm = 4000.;
	constexpr float KillDamage = 1.0e7f;
	const EAircraftSubtype Aircraft[] = {EAircraftSubtype::Aircraft_Ju87, EAircraftSubtype::Aircraft_Me410,
		EAircraftSubtype::Aircraft_Bf109, EAircraftSubtype::Aircraft_Horten229};
}

bool UBattalionTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), BattalionTest::Switch);
#else
	return false;
#endif
}

TStatId UBattalionTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBattalionTestSubsystem, STATGROUP_Tickables);
}

void UBattalionTestSubsystem::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	using namespace BattalionTest;
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Finished)
	{
		return;
	}
	auto* const Player = FRTS_Statics::GetRTSController(World);
	if (IsValid(Player) && Player->GetIsGameOnPause())
	{
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		return;
	}
	const double Now = World->GetTimeSeconds();
	const double InStep = Now - M_StepSeconds;
	if (M_Step == EStep::Settle)
	{
		if (InStep >= SettleSeconds)
		{
			Begin();
		}
		return;
	}
	if (Now >= M_NextSample)
	{
		M_NextSample = Now + SampleSeconds;
		ProtectPlayer();
		Sample();
		SampleWater();
		SampleAttack();
		if (M_Step == EStep::FirstAttacks && InStep >= SinkAfterSeconds && M_SunkAt < 0.)
		{
			SinkTanks();
		}
	}
	const int32 Launched = M_Muster.IsValid() ? M_Muster->GetLaunchedBattalionCount() : 0;
	if (InStep > GiveUpSeconds || not M_Muster.IsValid())
	{
		Check(false, TEXT("battalion_attacks_in_time"), FString::Printf(TEXT("launched=%d"), Launched));
		CheckBattalion(M_Step == EStep::SecondGathers ? 2 : 1);
		Finish();
	}
	else if (M_Step == EStep::FirstGathers && Launched == 1)
	{
		CheckAircraft();
		CheckBattalion(1);
		M_SpawnedAtLaunch = M_Tanks.Num();
		SetStep(EStep::FirstAttacks, TEXT("first battalion attacks"));
	}
	else if (M_Step == EStep::FirstAttacks && InStep >= AttackSeconds)
	{
		Check(M_Tanks.Num() == M_SpawnedAtLaunch, TEXT("next_battalion_waits_for_the_first"),
		      FString::Printf(TEXT("%d new"), M_Tanks.Num() - M_SpawnedAtLaunch));
		CheckAttack(1);
		int32 Out = 0;
		constexpr double MaxSeconds = 30.;
		for (const auto& Tank : M_Sunk)
		{
			const double* const After = M_OutAfter.Find(Tank);
			Out += Tank.IsValid() && After && *After < MaxSeconds && not GetIsInWater(Tank->GetActorLocation());
		}
		Check(M_Sunk.Num() == 2 && Out == 2, TEXT("tanks_on_the_water_bed_get_out"),
		      FString::Printf(TEXT("%d of %d"), Out, M_Sunk.Num()));
		DestroyBattalion();
		SetStep(EStep::SecondGathers, TEXT("first battalion destroyed"));
	}
	else if (M_Step == EStep::SecondGathers && Launched == 2)
	{
		CheckBattalion(2);
		CheckPace();
		SetStep(EStep::SecondAttacks, TEXT("second battalion attacks"));
	}
	else if (M_Step == EStep::SecondAttacks && InStep >= AttackSeconds)
	{
		CheckAttack(2);
		constexpr double MaxWetSeconds = 15.;
		Check(M_Water.Num() > 0 && M_LongestWet < MaxWetSeconds, TEXT("no_enemy_tank_stays_in_the_water"),
		      FString::Printf(TEXT("%d got in by themselves, longest %.0f s"), M_WetCount, M_LongestWet));
		Finish();
	}
#endif
}

void UBattalionTestSubsystem::Begin()
{
	const TActorIterator<AEnemyBattalionMuster> It(GetWorld());
	M_Muster = It ? *It : nullptr;
	if (not M_Muster.IsValid() || not IsValid(M_Muster->MusterData))
	{
		Check(false, TEXT("battalion_on_the_map"), TEXT(""));
		Finish();
		return;
	}
	auto& Data = *M_Muster->MusterData;
	Check(FMath::IsNearlyEqual(Data.NextBattalionPeriodMultiplier, 1.25f), TEXT("next_battalion_25_percent_slower"),
	      FString::SanitizeFloat(Data.NextBattalionPeriodMultiplier));
	for (auto* const Level : {&Data.NewToRTS, &Data.Normal, &Data.Hard, &Data.Brutal})
	{
		Level->SecondsPerAddedUnit = BattalionTest::SecondsPerTank;
	}
	Data.MaxWaitForArrivalsSeconds = BattalionTest::ArrivalWaitSeconds;
	for (TActorIterator<AStaticMeshActor> Mesh(GetWorld()); Mesh; ++Mesh)
	{
		const auto* const Surface = Mesh->GetStaticMeshComponent();
		const auto* const Material = IsValid(Surface) ? Surface->GetMaterial(0) : nullptr;
		if (IsValid(Material) && Material->GetName().Contains(TEXT("Water")))
		{
			M_Water.Add(Surface->Bounds.GetBox());
			UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST INFO water %s %s"), *Material->GetName(),
			       *M_Water.Last().ToString());
		}
	}
	SpawnAircraft();
	AEnemyBattalionMuster::StartAllBattalionMusters(this);
	SetStep(EStep::FirstGathers, TEXT("muster started"));
}

void UBattalionTestSubsystem::SpawnAircraft()
{
	auto* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		return;
	}
	const FVector Place(0., 0., 4000.);
	const TWeakObjectPtr<UBattalionTestSubsystem> Weak(this);
	for (const EAircraftSubtype Type : BattalionTest::Aircraft)
	{
		const int32 Id = int32(Type);
		Spawner->AsyncSpawnOptionAtLocation(FTrainingOption(EAllUnitType::UNType_Aircraft, uint8(Type)),
			Place + FVector(3000. * Id, 0., 0.), this, Id,
			[Weak](const FTrainingOption&, AActor* const Plane, const int32 SpawnId)
			{
				const auto* const Health = IsValid(Plane) ? Plane->FindComponentByClass<UHealthComponent>() : nullptr;
				if (Weak.IsValid() && IsValid(Health))
				{
					Weak->M_AircraftHealth.Add(SpawnId, Health->GetMaxHealth());
				}
				if (IsValid(Plane))
				{
					// Nothing of the player may stand along the tanks' way.
					Plane->Destroy();
				}
			}, FRotator::ZeroRotator, BattalionTest::HumanSeat);
	}
}

void UBattalionTestSubsystem::CheckAircraft()
{
	// The Me 410 had the Stuka's health; the Horten had the mean of the Stuka and the Bf 109. Those two did not change.
	const float Stuka = M_AircraftHealth.FindRef(int32(EAircraftSubtype::Aircraft_Ju87));
	const float Me410 = M_AircraftHealth.FindRef(int32(EAircraftSubtype::Aircraft_Me410));
	const float Fighter = M_AircraftHealth.FindRef(int32(EAircraftSubtype::Aircraft_Bf109));
	const float Horten = M_AircraftHealth.FindRef(int32(EAircraftSubtype::Aircraft_Horten229));
	Check(Stuka > 0.f && FMath::IsNearlyEqual(Me410, 2.f * Stuka, 1.f), TEXT("me410_spawns_with_double_health"),
	      FString::Printf(TEXT("%.0f, Ju 87 %.0f"), Me410, Stuka));
	Check(Stuka > 0.f && Fighter > 0.f && FMath::IsNearlyEqual(Horten, Stuka + Fighter, 1.f),
	      TEXT("horten229_spawns_with_double_health"),
	      FString::Printf(TEXT("%.0f, before %.0f"), Horten, (Stuka + Fighter) / 2.f));
}

void UBattalionTestSubsystem::ProtectPlayer()
{
	M_PlayerPlaces.Reset();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const auto* const Component = It->FindComponentByClass<URTSComponent>();
		if (IsValid(Component) && Component->GetOwningPlayer() == BattalionTest::HumanSeat)
		{
			It->SetCanBeDamaged(false);
			M_PlayerPlaces.Add(It->GetActorLocation());
		}
	}
}

void UBattalionTestSubsystem::Sample()
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Member : M_Muster->M_MusteringUnits)
	{
		AActor* const Unit = Member.Unit.Get();
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit))
		{
			continue;
		}
		FBattalionTestTank* Tank = M_Tanks.Find(Unit);
		if (Tank == nullptr)
		{
			Tank = &M_Tanks.Add(Unit);
			Tank->Name = Unit->GetName();
			Tank->SpawnedAt = Tank->LastMovedAt = Now;
			Tank->LastMoved = Unit->GetActorLocation();
			Tank->Battalion = M_Muster->GetLaunchedBattalionCount() + 1;
			M_Spawns[FMath::Clamp(Tank->Battalion - 1, 0, 1)].Add(Now);
			UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST INFO spawn %s battalion %d at %s"), *Tank->Name,
			       Tank->Battalion, *Tank->LastMoved.ToCompactString());
		}
		if (Tank->ArrivedAt >= 0.)
		{
			continue;
		}
		if (M_Muster->GetHasUnitArrived(Member))
		{
			Tank->ArrivedAt = Now;
			continue;
		}
		if (FVector::Dist2D(Unit->GetActorLocation(), Tank->LastMoved) > BattalionTest::MovedCm)
		{
			Tank->LastMoved = Unit->GetActorLocation();
			Tank->LastMovedAt = Now;
		}
		Tank->LongestStill = FMath::Max(Tank->LongestStill, Now - Tank->LastMovedAt);
	}
}

void UBattalionTestSubsystem::SampleWater()
{
	for (const auto& Tank : M_Sunk)
	{
		if (Tank.IsValid() && not M_OutAfter.Contains(Tank) && not GetIsInWater(Tank->GetActorLocation()))
		{
			M_OutAfter.Add(Tank, GetWorld()->GetTimeSeconds() - M_SunkAt);
			UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST INFO out of the water: %s after %.0f s at %s"),
			       *Tank->GetName(), M_OutAfter[Tank], *Tank->GetActorLocation().ToCompactString());
		}
	}
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		const auto* const Component = It->FindComponentByClass<URTSComponent>();
		if (not IsValid(Component) || Component->GetOwningPlayer() == BattalionTest::HumanSeat)
		{
			continue;
		}
		const FVector Place = It->GetActorLocation();
		if (M_Sunk.Contains(*It) || not It->IsUnitAlive())
		{
			continue;
		}
		const double Now = GetWorld()->GetTimeSeconds();
		if (not GetIsInWater(Place))
		{
			M_WetSince.Remove(*It);
			continue;
		}
		if (const double* const Since = M_WetSince.Find(*It))
		{
			M_LongestWet = FMath::Max(M_LongestWet, Now - *Since);
			continue;
		}
		M_WetSince.Add(*It, Now);
		++M_WetCount;
		UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST INFO in the water: %s at %s"),
		       *It->GetName(), *Place.ToCompactString());
	}
}

bool UBattalionTestSubsystem::GetIsInWater(const FVector& Place) const
{
	return M_Water.ContainsByPredicate([&Place](const FBox& Water)
	{
		return Water.IsInsideXY(Place) && Place.Z < Water.Max.Z;
	});
}

void UBattalionTestSubsystem::SinkTanks()
{
	M_SunkAt = GetWorld()->GetTimeSeconds();
	for (const auto& Unit : M_Muster->M_AttackingUnits)
	{
		if (M_Sunk.Num() == UE_ARRAY_COUNT(BattalionTest::Beds) || not Unit.IsValid())
		{
			continue;
		}
		const FVector Bed = BattalionTest::Beds[M_Sunk.Num()];
		FHitResult Ground;
		constexpr double Reach = 2000.;
		constexpr double Lift = 100.;
		const FCollisionObjectQueryParams Landscape(ECC_WorldStatic);
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Bed, Bed - FVector(0., 0., Reach), Landscape))
		{
			FCoopVehicleRescue::Move(*Unit, Ground.ImpactPoint + FVector(0., 0., Lift), Unit->GetActorRotation());
			M_Sunk.Add(Unit);
			UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST INFO put in the water: %s at %s, wet=%d"),
			       *Unit->GetName(), *Unit->GetActorLocation().ToCompactString(),
			       GetIsInWater(Unit->GetActorLocation()));
		}
	}
}

void UBattalionTestSubsystem::SampleAttack()
{
	FVector HQ;
	const bool bAttacking = M_Step == EStep::FirstAttacks || M_Step == EStep::SecondAttacks;
	if (not bAttacking || not FEnemyAttackRoute::FindPlayerHQLocation(this, HQ, 0, M_Muster->GetEnemyPlayer()))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Unit : M_Muster->M_AttackingUnits)
	{
		if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Unit.Get()))
		{
			continue;
		}
		const FVector Place = Unit->GetActorLocation();
		FBattalionTestAttacker* Tank = M_Attackers.Find(Unit);
		if (Tank == nullptr)
		{
			Tank = &M_Attackers.Add(Unit);
			Tank->Name = Unit->GetName();
			Tank->LastMoved = Place;
			Tank->LastMovedAt = Now;
			Tank->NearestHQ = FVector::Dist2D(Place, HQ);
		}
		Tank->NearestHQ = FMath::Min(Tank->NearestHQ, FVector::Dist2D(Place, HQ));
		Tank->NearestOpponent = MAX_dbl;
		for (const FVector& Opponent : M_PlayerPlaces)
		{
			Tank->NearestOpponent = FMath::Min(Tank->NearestOpponent, FVector::Dist2D(Place, Opponent));
		}
		if (FVector::Dist2D(Place, Tank->LastMoved) > BattalionTest::MovedCm
			|| Tank->NearestOpponent < BattalionTest::FightCm)
		{
			Tank->LastMoved = Place;
			Tank->LastMovedAt = Now;
		}
		if (Now - Tank->LastMovedAt > Tank->LongestStill)
		{
			Tank->LongestStill = Now - Tank->LastMovedAt;
			Tank->StoodAt = Place;
		}
	}
}

void UBattalionTestSubsystem::CheckAttack(const int32 Battalion)
{
	int32 Lost = 0;
	int32 Stuck = 0;
	for (const auto& Entry : M_Attackers)
	{
		const FBattalionTestAttacker& Tank = Entry.Value;
		const bool bAlive = UEnemyFallbackSubsystem::GetIsUnitActorAlive(Entry.Key.Get());
		const bool bFought = Tank.NearestOpponent < BattalionTest::FightCm || Tank.NearestHQ < BattalionTest::BaseCm;
		// The two from the water start again from the harbour and wait for each other; they only have to get out.
		const bool bSunk = M_Sunk.Contains(Entry.Key);
		Lost += not bFought && not bSunk;
		Stuck += Tank.LongestStill >= BattalionTest::StuckSeconds && not bSunk;
		UE_LOG(LogRTSBattalionTest, Display,
		       TEXT("RTS_BATTALION_TEST INFO attack %s %s nearest HQ %.0f m, opponent %.0f m, stood %.0f s at %s, now %s"),
		       *Tank.Name, bAlive ? TEXT("alive") : TEXT("dead"), Tank.NearestHQ / 100., Tank.NearestOpponent / 100.,
		       Tank.LongestStill, *Tank.StoodAt.ToCompactString(),
		       bAlive ? *Entry.Key->GetActorLocation().ToCompactString() : TEXT("-"));
	}
	Check(M_Attackers.Num() == M_Muster->GetMaxUnits() && Lost == 0, TEXT("all_attackers_reach_the_player"),
	      FString::Printf(TEXT("battalion %d: %d of %d"), Battalion, M_Attackers.Num() - Lost, M_Attackers.Num()));
	Check(Stuck == 0, TEXT("no_attacker_stuck"), FString::Printf(TEXT("battalion %d: %d stuck"), Battalion, Stuck));
	M_Attackers.Reset();
}

void UBattalionTestSubsystem::DestroyBattalion()
{
	int32 Killed = 0;
	const TArray<TWeakObjectPtr<AActor>> Attackers = M_Muster->M_AttackingUnits;
	for (const auto& Attacker : Attackers)
	{
		if (Attacker.IsValid())
		{
			UGameplayStatics::ApplyDamage(Attacker.Get(), BattalionTest::KillDamage, nullptr, nullptr,
			                              UDamageType::StaticClass());
			++Killed;
		}
	}
	UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST INFO %d attacking tanks shot"), Killed);
}

void UBattalionTestSubsystem::CheckBattalion(const int32 Battalion)
{
	int32 Count = 0;
	int32 Arrived = 0;
	int32 Stuck = 0;
	for (const auto& Entry : M_Tanks)
	{
		const FBattalionTestTank& Tank = Entry.Value;
		if (Tank.Battalion != Battalion)
		{
			continue;
		}
		++Count;
		const AActor* const Unit = Entry.Key.Get();
		// The last tank can reach its slot between two samples: the battalion leaves in that same moment.
		const bool bAtMuster = IsValid(Unit) && M_Muster.IsValid()
			&& FVector::Dist2D(Unit->GetActorLocation(), M_Muster->GetActorLocation()) < BattalionTest::MusterCm;
		Arrived += Tank.ArrivedAt >= 0. || bAtMuster;
		Stuck += Tank.LongestStill >= BattalionTest::StuckSeconds;
		UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST INFO %s way %.0f s, stood still %.0f s, now %s"),
		       *Tank.Name, Tank.ArrivedAt - Tank.SpawnedAt, Tank.LongestStill,
		       IsValid(Unit) ? *Unit->GetActorLocation().ToCompactString() : TEXT("dead"));
	}
	const FString Detail = FString::Printf(TEXT("battalion %d: %d of %d"), Battalion, Arrived, Count);
	const int32 Expected = M_Muster.IsValid() ? M_Muster->GetMaxUnits() : 0;
	Check(Count == Expected && Arrived == Count, TEXT("all_tanks_get_from_the_harbour_to_the_muster"), Detail);
	Check(Stuck == 0, TEXT("no_tank_stuck_on_the_way"), FString::Printf(TEXT("%d stuck"), Stuck));
}

void UBattalionTestSubsystem::CheckPace()
{
	double Pace[2] = {0., 0.};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const TArray<double>& Times = M_Spawns[Index];
		Pace[Index] = Times.Num() > 1 ? (Times.Last() - Times[0]) / (Times.Num() - 1) : 0.;
	}
	const double Ratio = Pace[0] > 0. ? Pace[1] / Pace[0] : 0.;
	Check(FMath::IsNearlyEqual(Ratio, 1.25, 0.05), TEXT("second_battalion_gathers_25_percent_slower"),
	      FString::Printf(TEXT("%.1f s then %.1f s per tank, x%.2f"), Pace[0], Pace[1], Ratio));
}

void UBattalionTestSubsystem::SetStep(const EStep Step, const TCHAR* Name)
{
	M_Step = Step;
	M_StepSeconds = GetWorld()->GetTimeSeconds();
	UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST step %s at %.0f s"), Name, M_StepSeconds);
}

void UBattalionTestSubsystem::Check(const bool bCondition, const TCHAR* Name, const FString& Detail)
{
	UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), Name, *Detail);
	M_Failed += not bCondition;
}

void UBattalionTestSubsystem::Finish()
{
	UE_LOG(LogRTSBattalionTest, Display, TEXT("RTS_BATTALION_TEST SUMMARY %s failed=%d"),
	       M_Failed ? TEXT("FAIL") : TEXT("PASS"), M_Failed);
	M_Step = EStep::Finished;
	if (APlayerController* const Player = GetWorld()->GetFirstPlayerController())
	{
		Player->ConsoleCommand(TEXT("quit"));
	}
}
