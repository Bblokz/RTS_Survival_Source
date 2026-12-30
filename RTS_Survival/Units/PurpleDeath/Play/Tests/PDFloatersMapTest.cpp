// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDFloatersMapTest.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavAreas/NavArea_Null.h"
#include "NavigationSystem.h"
#include "NavModifierComponent.h"
#include "PDUnitsMapTest.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCarrier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDFogCoverComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDFloatTest, Log, All);

namespace PDFloatersMapTestPrivate
{
	constexpr float AnchorX = -12145.f;
	constexpr float AnchorY = -20000.f;
	constexpr double SettleSeconds = 4.0;
	constexpr int32 PackSize = 6;
	const FVector Along(0.f, 1.f, 0.f);
	const FVector Across(1.f, 0.f, 0.f);
	const FVector WallSize(3000.f, 150.f, 320.f);
	const FVector HouseSize(1600.f, 800.f, 900.f);
	constexpr float ObstacleAheadCm = 2000.f;
	constexpr float TripCm = 4200.f;

	ICommands* GetCommands(const TWeakObjectPtr<AActor>& Unit)
	{
		return Cast<ICommands>(Unit.Get());
	}

	void Attack(const TWeakObjectPtr<AActor>& Unit, const TWeakObjectPtr<AActor>& Target)
	{
		ICommands* const Commands = GetCommands(Unit);
		if (Commands != nullptr && Target.IsValid())
		{
			(void)Commands->AttackActor(Target.Get(), true);
		}
	}

	/** @return Whether the vehicles have no way at this place. */
	bool GetIsClosedForVehicles(const AActor* const Vehicle, const FVector& Place)
	{
		const APawn* const Pawn = Cast<APawn>(Vehicle);
		const UNavigationSystemV1* const Navigation = IsValid(Pawn)
			? FNavigationSystem::GetCurrent<UNavigationSystemV1>(Pawn->GetWorld()) : nullptr;
		if (not IsValid(Navigation))
		{
			return false;
		}
		const ANavigationData* const Paths = Navigation->GetNavDataForProps(Pawn->GetNavAgentPropertiesRef(), Place);
		const FVector Extent(100.f, 100.f, 1000.f);
		FNavLocation Found;
		return Paths != nullptr && not Navigation->ProjectPointToNavigation(Place, Found, Extent, Paths);
	}
}

bool UPDFloatersMapTest::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("PDFloatTest"));
}

TStatId UPDFloatersMapTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDFloatersMapTest, STATGROUP_Tickables);
}

double UPDFloatersMapTest::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UPDFloatersMapTest::Check(const bool bPassed, const FString& What, const FString& Details)
{
	M_NumPassed += bPassed ? 1 : 0;
	M_NumFailed += bPassed ? 0 : 1;
	UE_LOG(LogPDFloatTest, Display, TEXT("PD_UNITS_TEST CHECK %s Floaters_P%d %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       M_Side, *What, *Details);
}

void UPDFloatersMapTest::AddStep(const TCHAR* const Name, const float TimeoutSeconds, TFunction<void()> Start,
                                 TFunction<bool()> IsDone, const bool bNeedsFloater)
{
	M_Steps.Add({Name, MoveTemp(Start), MoveTemp(IsDone), TimeoutSeconds, bNeedsFloater});
}

void UPDFloatersMapTest::Tick(const float DeltaTime)
{
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_Step == INDEX_NONE)
	{
		if (not UPDUnitsMapTest::StartMatch(*World))
		{
			return;
		}
		M_MatchStart = M_MatchStart < 0.0 ? World->GetTimeSeconds() : M_MatchStart;
		if (World->GetTimeSeconds() - M_MatchStart < PDFloatersMapTestPrivate::SettleSeconds)
		{
			return;
		}
		UPDUnitsMapTest::AddMissingRows(*World);
		UPDUnitsMapTest::ClearEnemies(*World);
		M_Anchor = UPDUnitsMapTest::PutOnGround(*this, FVector(PDFloatersMapTestPrivate::AnchorX, PDFloatersMapTestPrivate::AnchorY, 0.f));
		MakeSteps();
		NextStep();
		return;
	}
	if (not M_Steps.IsValidIndex(M_Step))
	{
		return;
	}
	for (const TWeakObjectPtr<AActor>& Unit : {M_Floater, M_Pack, M_Other})
	{
		UFowComp* const Fow = bM_FogOfWarDecides && Unit == M_Pack && Unit.IsValid() ? Unit->FindComponentByClass<UFowComp>() : nullptr;
		if (IsValid(Fow))
		{
			// Everybody has vision there. Without a graphics card the fog of war never answers by itself.
			constexpr float InSight = 1.f;
			Fow->OnFowVisibilityUpdated(InSight);
			continue;
		}
		UPDUnitsMapTest::ShowToEverybody(Unit.Get());
	}
	LogState();
	NoteWay();
	const FStep& Step = M_Steps[M_Step];
	const bool bIsDone = Step.IsDone();
	if (not bIsDone && GetStepSeconds() < Step.TimeoutSeconds)
	{
		return;
	}
	Check(bIsDone, Step.Name, FString::Printf(TEXT("seconds=%.1f"), GetStepSeconds()));
	if (not bIsDone && Step.bIsVital)
	{
		M_Step = M_Steps.Num();
		Finish();
		return;
	}
	NextStep();
}

void UPDFloatersMapTest::NextStep()
{
	++M_Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
	if (M_Steps.IsValidIndex(M_Step) && M_Steps[M_Step].bNeedsFloater && not M_Floater.IsValid())
	{
		Check(false, TEXT("lost_it_too_soon"), M_Steps[M_Step].Name);
		M_Step = M_Steps.Num();
		Finish();
		return;
	}
	if (M_Steps.IsValidIndex(M_Step))
	{
		M_Steps[M_Step].Start();
		return;
	}
	constexpr int32 LastSide = 2;
	if (M_Side < LastSide)
	{
		++M_Side;
		M_Step = INDEX_NONE;
		M_Steps.Reset();
		MakeSteps();
		NextStep();
		return;
	}
	Finish();
}

void UPDFloatersMapTest::Finish()
{
	UE_LOG(LogPDFloatTest, Display, TEXT("PD_UNITS_TEST RESULT %s passed=%d failed=%d"),
	       M_NumFailed == 0 && M_NumPassed > 0 ? TEXT("PASS") : TEXT("FAIL"), M_NumPassed, M_NumFailed);
	APlayerController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (IsValid(Controller) && not FParse::Param(FCommandLine::Get(), TEXT("PDFloatStay")))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

// ---- What it does ----

void UPDFloatersMapTest::MakeSteps()
{
	FString Only;
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDFloatOnly="), Only);
	const auto GetIsAsked = [&Only](const TCHAR* const Name) { return Only.IsEmpty() || Only.Contains(Name); };
	if (GetIsAsked(TEXT("carrier")))
	{
		MakeSteps_Boarding();
		MakeSteps_Travelling();
		MakeSteps_Fighting();
	}
	if (GetIsAsked(TEXT("purple")))
	{
		MakeSteps_PurpleSwarm();
	}
	if (GetIsAsked(TEXT("rust")))
	{
		MakeSteps_RustSwarm();
	}
	if (GetIsAsked(TEXT("fog")))
	{
		MakeSteps_SporeFog();
	}
	if (GetIsAsked(TEXT("hiding")))
	{
		MakeSteps_Hiding();
	}
}

void UPDFloatersMapTest::MakeSteps_Boarding()
{
	using namespace PDFloatersMapTestPrivate;
	AddStep(TEXT("spawns"), 60.f, [this]()
	{
		Spawn(static_cast<uint8>(EAllUnitType::UNType_Tank), static_cast<uint8>(ETankSubtype::Tank_PD_Carrier), false, M_Anchor, M_Floater);
		Spawn(static_cast<uint8>(EAllUnitType::UNType_Squad), static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers), false,
		      M_Anchor + Across * 1200.f, M_Pack);
		Spawn(static_cast<uint8>(EAllUnitType::UNType_Squad), static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k), false,
		      M_Anchor - Across * 1200.f, M_Other);
	}, [this]()
	{
		return GetStepSeconds() > SettleSeconds && UPDUnitsMapTest::GetIsReady(M_Floater.Get())
			&& UPDUnitsMapTest::GetIsReady(M_Pack.Get()) && UPDUnitsMapTest::GetIsReady(M_Other.Get());
	}, false);
	M_Steps.Last().bIsVital = true;
	AddStep(TEXT("stands_on_the_ground"), 12.f, []() {}, [this]()
	{
		return GetIsDown() && GetCarrier()->GetFooting() == EVehicleFooting::AboveGround;
	});
	AddStep(TEXT("soldiers_do_not_stay_on_it"), 45.f, [this]()
	{
		(void)GetCommands(M_Other)->EnterCargo(M_Floater.Get(), true);
	}, [this]()
	{
		constexpr double Started = 1.0;
		const TArray<AActor*> Bodies = UPDUnitsMapTest::GetBodies(M_Other.Get());
		const bool bAllOff = not Bodies.ContainsByPredicate([](const AActor* const Body) { return IsValid(Body->GetAttachParentActor()); });
		return GetStepSeconds() > Started && M_Other.IsValid() && GetCommands(M_Other)->GetIsUnitIdle() && bAllOff
			&& GetCarrier() != nullptr && GetCarrier()->GetCargo()->GetIsEmpty();
	});
	AddStep(TEXT("pack_refuses_other_seats"), 1.f, [this]() { SendAway(M_Other); }, [this]()
	{
		return GetCommands(M_Pack)->EnterCargo(M_Pack.Get(), true) == ECommandQueueError::AbilityNotAllowed;
	});
	AddStep(TEXT("pack_climbs_on"), 45.f, [this]() { (void)GetCommands(M_Pack)->EnterCargo(M_Floater.Get(), true); },
	        [this]() { return GetCarrier() != nullptr && GetCarrier()->GetNumCarried() == PackSize; });
}

void UPDFloatersMapTest::MakeSteps_Travelling()
{
	using namespace PDFloatersMapTestPrivate;
	AddStep(TEXT("travels_with_the_pack"), 40.f, [this]()
	{
		const FVector Here = M_Floater->GetActorLocation();
		Build(Here + Along * ObstacleAheadCm, WallSize);
		Travel(Here + Along * TripCm);
	}, [this]() { return GetHasArrived(); });
	AddStep(TEXT("went_over_the_wall"), 0.f, []() {}, [this]()
	{
		constexpr float NearlyStraightCm = 200.f;
		UE_LOG(LogPDFloatTest, Display, TEXT("PD_UNITS_TEST WAY over_wall=%.0f aside=%.0f"), M_Way.LowestOverWall, M_Way.FurthestAside);
		return M_Way.LowestOverWall > 0.f && M_Way.LowestOverWall < TripCm && M_Way.FurthestAside < NearlyStraightCm;
	});
	AddStep(TEXT("comes_down_with_the_pack"), 12.f, []() {},
	        [this]() { return GetIsDown() && GetCarrier()->GetNumCarried() == PackSize; });
	AddStep(TEXT("travels_back"), 60.f, [this]()
	{
		const FVector Here = M_Floater->GetActorLocation();
		Travel(Here - Along * TripCm);
		// Built after the order: its first way leads straight through, and it has to find the one round it.
		const FWay Way = M_Way;
		Build(Here - Along * ObstacleAheadCm, HouseSize);
		M_Way.From = Way.From;
		M_Way.Goal = Way.Goal;
		// As the buildings do it: the navigation here only changes by modifiers.
		UNavModifierComponent* const Closed = NewObject<UNavModifierComponent>(M_Obstacle.Get());
		Closed->SetAreaClass(UNavArea_Null::StaticClass());
		Closed->RegisterComponent();
	}, [this]() { return GetHasArrived(); });
	AddStep(TEXT("vehicles_have_no_way_through_the_house"), 20.f, []() {},
	        [this]() { return GetIsClosedForVehicles(M_Floater.Get(), M_Way.Obstacle.GetCenter()); });
	AddStep(TEXT("went_round_the_house"), 0.f, []() {}, [this]()
	{
		constexpr float HalfBodyCm = 200.f;
		UE_LOG(LogPDFloatTest, Display, TEXT("PD_UNITS_TEST WAY nearest=%.0f aside=%.0f"), M_Way.Nearest, M_Way.FurthestAside);
		return M_Way.Nearest > HalfBodyCm && M_Way.FurthestAside > HouseSize.X * 0.5f;
	});
	AddStep(TEXT("drops_the_pack"), 20.f, [this]()
	{
		SendAway(M_Obstacle);
		(void)GetCommands(M_Floater)->ExitCargo(false);
	}, [this]() { return GetCarrier()->GetNumCarried() == 0 && GetNumPackOnGround() == PackSize; });
	AddStep(TEXT("pack_walks_again"), 25.f, [this]()
	{
		M_Way.Goal = UPDUnitsMapTest::PutOnGround(*this, M_Floater->GetActorLocation() + Across * 1500.f);
		(void)GetCommands(M_Pack)->MoveToLocation(M_Way.Goal, true, FRotator::ZeroRotator);
	}, [this]()
	{
		constexpr float NearCm = 700.f;
		const TArray<AActor*> Bodies = UPDUnitsMapTest::GetBodies(M_Pack.Get());
		return Bodies.Num() == PackSize && not Bodies.ContainsByPredicate([this](const AActor* const Body)
		{
			return FVector::Dist2D(Body->GetActorLocation(), M_Way.Goal) > NearCm;
		});
	});
	AddStep(TEXT("pack_climbs_on_again"), 45.f, [this]() { (void)GetCommands(M_Pack)->EnterCargo(M_Floater.Get(), true); },
	        [this]() { return GetCarrier()->GetNumCarried() == PackSize; });
}

void UPDFloatersMapTest::MakeSteps_ShotBy(const TCHAR* const Name, const uint8 TankSubtype)
{
	AddStep(*FString::Printf(TEXT("%s_is_there"), Name), 40.f, [this, TankSubtype]()
	{
		constexpr float DistanceCm = 3500.f;
		SendAway(M_Other);
		Spawn(static_cast<uint8>(EAllUnitType::UNType_Tank), TankSubtype, true,
		      M_Floater->GetActorLocation() + PDFloatersMapTestPrivate::Across * DistanceCm, M_Other);
	}, [this]() { return UPDUnitsMapTest::GetIsReady(M_Other.Get()) && GetStepSeconds() > 2.0; });
	M_Steps.Last().bIsVital = true;
	AddStep(*FString::Printf(TEXT("%s_hits_it"), Name), 45.f, [this]()
	{
		M_HealthBefore = UPDUnitsMapTest::GetHealth(M_Floater.Get());
		PDFloatersMapTestPrivate::Attack(M_Other, M_Floater);
	}, [this]() { return UPDUnitsMapTest::GetHealth(M_Floater.Get()) < M_HealthBefore; });
}

void UPDFloatersMapTest::MakeSteps_Fighting()
{
	using namespace PDFloatersMapTestPrivate;
	const bool bIsOfHuman = M_Side == 1;
	MakeSteps_ShotBy(TEXT("flak"), static_cast<uint8>(bIsOfHuman ? ETankSubtype::Tank_T34_AA : ETankSubtype::Tank_PzIII_AA));
	MakeSteps_ShotBy(TEXT("tank"), static_cast<uint8>(bIsOfHuman ? ETankSubtype::Tank_T34_85 : ETankSubtype::Tank_PzIV_H));
	AddStep(TEXT("dies_and_drops_the_pack_alive"), 3.f, [this]()
	{
		SendAway(M_Other);
		M_PackHealth = UPDUnitsMapTest::GetHealth(M_Pack.Get());
		UPDUnitsMapTest::Kill(M_Floater.Get());
	}, [this]()
	{
		const float Kept = UPDUnitsMapTest::GetHealth(M_Pack.Get()) / FMath::Max(M_PackHealth, 1.f);
		constexpr float Tolerance = 0.02f;
		return M_PackHealth > 0.f && GetNumPackOnGround() == PackSize
			&& FMath::IsNearlyEqual(Kept, PDUnitNumbers::Carrier::DropHealthShare, Tolerance);
	});
	AddStep(TEXT("lies_on_the_ground"), 4.f, []() {}, [this]()
	{
		return GetCarrier() != nullptr && GetCarrier()->GetIsLyingDead() && GetIsDown();
	});
	AddStep(TEXT("is_cleared"), 25.f, []() {}, [this]() { return not M_Floater.IsValid(); }, false);
	AddStep(TEXT("next"), 3.f, [this]() { SendAway(M_Pack); }, [this]() { return not M_Pack.IsValid(); }, false);
}

void UPDFloatersMapTest::MakeSteps_Pair(const TCHAR* const Name, const uint8 Floater, const uint8 OtherType,
                                        const uint8 OtherSubtype, const float DistanceCm)
{
	AddStep(*FString::Printf(TEXT("%s_spawns"), Name), 60.f, [this, Floater, OtherType, OtherSubtype, DistanceCm]()
	{
		SendAway(M_Floater);
		SendAway(M_Other);
		Spawn(static_cast<uint8>(EAllUnitType::UNType_Tank), Floater, false, M_Anchor, M_Floater);
		Spawn(OtherType, OtherSubtype, true, M_Anchor + PDFloatersMapTestPrivate::Along * DistanceCm, M_Other);
		// Else it goes before the wall stands.
		Build(M_Anchor + PDFloatersMapTestPrivate::Along * DistanceCm * 0.5f, PDFloatersMapTestPrivate::WallSize);
	}, [this]()
	{
		return GetStepSeconds() > PDFloatersMapTestPrivate::SettleSeconds
			&& UPDUnitsMapTest::GetIsReady(M_Floater.Get()) && UPDUnitsMapTest::GetIsReady(M_Other.Get());
	}, false);
	M_Steps.Last().bIsVital = true;
}

void UPDFloatersMapTest::MakeSteps_Share(const TCHAR* const Name, const ERTSDamageType Damage, const float ShareExpected)
{
	AddStep(*FString::Printf(TEXT("%s_feels_%.2f"), Name, ShareExpected), 0.f, []() {}, [this, Damage, ShareExpected]()
	{
		constexpr float Hit = 40.f;
		constexpr float Tolerance = 0.03f;
		const float Before = UPDUnitsMapTest::GetHealth(M_Floater.Get());
		(void)M_Floater->TakeDamage(Hit, FRTSWeaponHelpers::MakeBasicDamageEvent(Damage), nullptr, nullptr);
		const float Felt = (Before - UPDUnitsMapTest::GetHealth(M_Floater.Get())) / Hit;
		UE_LOG(LogPDFloatTest, Display, TEXT("PD_UNITS_TEST WAY felt=%.3f"), Felt);
		return FMath::IsNearlyEqual(Felt, ShareExpected, Tolerance);
	});
}

void UPDFloatersMapTest::MakeSteps_PurpleSwarm()
{
	constexpr float DistanceCm = 1600.f;
	MakeSteps_Pair(TEXT("purple"), static_cast<uint8>(ETankSubtype::Tank_PD_PurpleSwarm),
	               static_cast<uint8>(EAllUnitType::UNType_Squad),
	               static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k), DistanceCm);
	MakeSteps_Share(TEXT("purple_bullets"), ERTSDamageType::Kinetic, PDUnitNumbers::PurpleSwarm::DirectFelt);
	AddStep(TEXT("purple_eats_soldiers_behind_the_wall"), 60.f, [this]()
	{
		PDFloatersMapTestPrivate::Attack(M_Floater, M_Other);
	}, [this]() { return not M_Other.IsValid() || UPDUnitsMapTest::GetBodies(M_Other.Get()).IsEmpty(); });
	AddStep(TEXT("purple_went_over_the_wall"), 0.f, []() {}, [this]()
	{
		UE_LOG(LogPDFloatTest, Display, TEXT("PD_UNITS_TEST WAY over_wall=%.0f"), M_Way.LowestOverWall);
		constexpr float InWallCm = -60.f;
		return M_Way.LowestOverWall > InWallCm && M_Way.LowestOverWall < DistanceCm;
	});
	AddStep(TEXT("purple_is_idle_again"), 6.f, []() {},
	        [this]() { return PDFloatersMapTestPrivate::GetCommands(M_Floater)->GetIsUnitIdle(); });
}

void UPDFloatersMapTest::MakeSteps_RustSwarm()
{
	constexpr float DistanceCm = 2000.f;
	MakeSteps_Pair(TEXT("rust"), static_cast<uint8>(ETankSubtype::Tank_PD_RustSwarm),
	               static_cast<uint8>(EAllUnitType::UNType_Tank), static_cast<uint8>(ETankSubtype::Tank_PzIV_H), DistanceCm);
	AddStep(TEXT("rust_thins_armour_and_jams_the_turret"), 45.f, [this]()
	{
		M_HealthBefore = UPDUnitsMapTest::GetHealth(M_Other.Get());
		M_TurretSpeed = GetTurretSpeed();
		PDFloatersMapTestPrivate::Attack(M_Floater, M_Other);
	}, [this]()
	{
		using namespace PDUnitNumbers::RustSwarm;
		const UArmorCalculation* const Plates = M_Other.IsValid() ? M_Other->FindComponentByClass<UArmorCalculation>() : nullptr;
		constexpr float Tolerance = 0.01f;
		return IsValid(Plates) && FMath::IsNearlyEqual(Plates->GetTimedArmorMultiplier(), ArmorShare, Tolerance)
			&& M_TurretSpeed > 0.f && FMath::IsNearlyEqual(GetTurretSpeed(), M_TurretSpeed * TurretTurnShare, Tolerance * M_TurretSpeed)
			&& UPDUnitsMapTest::GetHealth(M_Other.Get()) < M_HealthBefore;
	});
	AddStep(TEXT("rust_wears_off"), 15.f, [this]() { SendAway(M_Floater); }, [this]()
	{
		const UArmorCalculation* const Plates = M_Other.IsValid() ? M_Other->FindComponentByClass<UArmorCalculation>() : nullptr;
		constexpr float Tolerance = 0.01f;
		return IsValid(Plates) && FMath::IsNearlyEqual(Plates->GetTimedArmorMultiplier(), 1.f, Tolerance)
			&& FMath::IsNearlyEqual(GetTurretSpeed(), M_TurretSpeed, Tolerance * M_TurretSpeed);
	}, false);
}

void UPDFloatersMapTest::MakeSteps_SporeFog()
{
	using namespace PDUnitNumbers::SporeFog;
	constexpr float DistanceCm = 1700.f;
	MakeSteps_Pair(TEXT("fog"), static_cast<uint8>(ETankSubtype::Tank_PD_SporeFog),
	               static_cast<uint8>(EAllUnitType::UNType_Squad),
	               static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k), DistanceCm);
	MakeSteps_Share(TEXT("fog_fire"), ERTSDamageType::Fire, FireFelt);
	AddStep(TEXT("fog_blinds_who_stands_in_it"), 60.f, [this]()
	{
		SendAway(M_Obstacle);
		Travel(M_Other->GetActorLocation());
	}, [this]()
	{
		// They look for cover meanwhile.
		constexpr float InItCm = EffectRadiusCm * 0.5f;
		const TArray<AActor*> Soldiers = UPDUnitsMapTest::GetBodies(M_Other.Get());
		if (GetHasArrived() && not Soldiers.IsEmpty()
			&& FVector::Dist2D(Soldiers[0]->GetActorLocation(), M_Floater->GetActorLocation()) > InItCm)
		{
			Travel(Soldiers[0]->GetActorLocation());
		}
		return FMath::IsNearlyEqual(GetVisionShare(), VisionShare, 0.01f);
	});
	AddStep(TEXT("fog_is_slow"), 3.f, []() {}, [this]()
	{
		constexpr float Fastest = 150.f;
		return M_Floater->GetVelocity().Size2D() <= Fastest;
	});
	AddStep(TEXT("fog_dies_and_they_see_again"), 20.f, [this]() { UPDUnitsMapTest::Kill(M_Floater.Get()); }, [this]()
	{
		return not M_Floater.IsValid() && FMath::IsNearlyEqual(GetVisionShare(), 1.f, 0.01f);
	}, false);
	AddStep(TEXT("fog_next"), 3.f, [this]() { SendAway(M_Other); }, [this]() { return not M_Other.IsValid(); }, false);
}

void UPDFloatersMapTest::MakeSteps_Hiding()
{
	using namespace PDFloatersMapTestPrivate;
	constexpr float GunDistanceCm = 3500.f;
	const auto AddSpawn = [this](const TCHAR* const Name, const ETankSubtype Hidden, const ETankSubtype Hostile)
	{
		AddStep(Name, 60.f, [this, Hidden, Hostile]()
		{
			constexpr float BesideCm = 500.f;
			SendAway(M_Floater);
			SendAway(M_Pack);
			SendAway(M_Other);
			bM_FogOfWarDecides = true;
			constexpr uint8 Vehicle = static_cast<uint8>(EAllUnitType::UNType_Tank);
			Spawn(Vehicle, static_cast<uint8>(ETankSubtype::Tank_PD_SporeFog), false, M_Anchor, M_Floater);
			Spawn(Vehicle, static_cast<uint8>(Hidden), false, M_Anchor + Across * BesideCm, M_Pack);
			Spawn(Vehicle, static_cast<uint8>(Hostile), true, M_Anchor + Across * GunDistanceCm, M_Other);
		}, [this]()
		{
			return GetStepSeconds() > SettleSeconds && UPDUnitsMapTest::GetIsReady(M_Floater.Get())
				&& UPDUnitsMapTest::GetIsReady(M_Pack.Get()) && UPDUnitsMapTest::GetIsReady(M_Other.Get());
		}, false);
	};
	AddSpawn(TEXT("hiding_spawns"), ETankSubtype::Tank_PzIV_Harvester, ETankSubtype::Tank_T34_85);
	AddStep(TEXT("fog_hides_its_own_side"), 5.f, []() {}, [this]() { return not GetIsHiddenUnitSeenBy(true) && GetIsHiddenUnitSeenBy(false); });
	AddStep(TEXT("hidden_unit_stays_with_its_player"), 0.f, []() {}, [this]()
	{
		const USelectionComponent* const Selection = M_Pack.IsValid() ? M_Pack->FindComponentByClass<USelectionComponent>() : nullptr;
		const UFowComp* const Fow = M_Pack.IsValid() ? M_Pack->FindComponentByClass<UFowComp>() : nullptr;
		// The screen of a co-op match is made by RTSVisionView, which does not ask the fog of war component.
		if (GetWorld()->GetNetMode() != NM_Standalone && M_Side != 1)
		{
			return IsValid(Selection) && Selection->GetCanBeSelected();
		}
		// Player 1 is the one who looks at this screen.
		const bool bIsOnMyScreen = M_Side == 1;
		return IsValid(Selection) && Selection->GetCanBeSelected() && IsValid(Fow) && M_Pack->IsHidden() != bIsOnMyScreen
			&& Fow->GetMiniMapRuntimeState().bM_ShouldDrawMiniMapIcon == bIsOnMyScreen;
	});
	AddStep(TEXT("gun_finds_nothing_in_the_fog"), 12.f, [this]()
	{
		M_HealthBefore = UPDUnitsMapTest::GetHealth(M_Pack.Get());
		(void)GetCommands(M_Other)->AttackActor(M_Pack.Get(), true);
	}, [this]()
	{
		constexpr double LongEnough = 10.0;
		return GetStepSeconds() > LongEnough && M_Pack.IsValid() && UPDUnitsMapTest::GetHealth(M_Pack.Get()) >= M_HealthBefore;
	});
	AddStep(TEXT("without_the_fog_it_is_hit"), 30.f, [this]()
	{
		SendAway(M_Floater);
		(void)GetCommands(M_Other)->AttackActor(M_Pack.Get(), true);
	}, [this]() { return not M_Pack.IsValid() || UPDUnitsMapTest::GetHealth(M_Pack.Get()) < M_HealthBefore; }, false);
	AddSpawn(TEXT("hidden_gun_spawns"), ETankSubtype::Tank_T34_85, ETankSubtype::Tank_PzIV_Harvester);
	AddStep(TEXT("its_shot_gives_it_away"), 40.f, [this]() { (void)GetCommands(M_Pack)->AttackActor(M_Other.Get(), true); }, [this]()
	{
		const UPDFogCoverComponent* const Cover = M_Pack.IsValid() ? M_Pack->FindComponentByClass<UPDFogCoverComponent>() : nullptr;
		return IsValid(Cover) && Cover->GetIsGivenAway() && GetIsHiddenUnitSeenBy(true);
	});
	AddStep(TEXT("silent_it_is_hidden_again"), 12.f, [this]() { SendAway(M_Other); }, [this]() { return not GetIsHiddenUnitSeenBy(true); });
	AddStep(TEXT("hiding_next"), 6.f, [this]()
	{
		SendAway(M_Floater);
		SendAway(M_Pack);
		bM_FogOfWarDecides = false;
	}, [this]()
	{
		// The last shell still flies, and the next creatures are put in its way.
		constexpr double ShellsAreDown = 3.0;
		return GetStepSeconds() > ShellsAreDown && not M_Pack.IsValid();
	}, false);
}

// ---- Helpers ----

bool UPDFloatersMapTest::GetIsHiddenUnitSeenBy(const bool bEnemy) const
{
	return M_Pack.IsValid() && RTSFunctionLibrary::RTSIsVisibleTarget(M_Pack.Get(), GetSeat(bEnemy));
}

float UPDFloatersMapTest::GetTurretSpeed() const
{
	const ATankMaster* const Tank = Cast<ATankMaster>(M_Other.Get());
	const TArray<ACPPTurretsMaster*> Turrets = IsValid(Tank) ? Tank->GetTurrets() : TArray<ACPPTurretsMaster*>();
	return Turrets.IsEmpty() || not IsValid(Turrets[0]) ? 0.f : Turrets[0]->GetTurretRotationSpeed();
}

float UPDFloatersMapTest::GetVisionShare() const
{
	const TArray<AActor*> Soldiers = UPDUnitsMapTest::GetBodies(M_Other.Get());
	const UFowComp* const Fow = Soldiers.IsEmpty() ? nullptr : Soldiers[0]->FindComponentByClass<UFowComp>();
	return IsValid(Fow) && Fow->GetBaseVisionRadius() > 0.f ? Fow->GetVisionRadius() / Fow->GetBaseVisionRadius() : 0.f;
}

APDFloater* UPDFloatersMapTest::GetFloater() const
{
	return Cast<APDFloater>(M_Floater.Get());
}

APDCarrier* UPDFloatersMapTest::GetCarrier() const
{
	return Cast<APDCarrier>(M_Floater.Get());
}

int32 UPDFloatersMapTest::GetSeat(const bool bEnemy) const
{
	const bool bIsFirst = (M_Side == 1) != bEnemy;
	return bIsFirst ? 1 : FRTSPlayers::EnemySeat();
}

void UPDFloatersMapTest::Spawn(const uint8 Type, const uint8 Subtype, const bool bEnemy, const FVector& Place,
                               TWeakObjectPtr<AActor>& OutUnit)
{
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FTrainingOption Option(static_cast<EAllUnitType>(Type), Subtype);
	OutUnit.Reset();
	if (not IsValid(Spawner) || not Spawner->GetHasClassForTrainingOption(Option))
	{
		Check(false, TEXT("spawner_knows_it"), Option.GetTrainingName());
		return;
	}
	const TWeakObjectPtr<UPDFloatersMapTest> WeakThis(this);
	constexpr int32 AnyId = 0;
	(void)Spawner->AsyncSpawnOptionAtLocation(Option, UPDUnitsMapTest::PutOnGround(*this, Place), this, AnyId,
		[WeakThis, &OutUnit](const FTrainingOption&, AActor* const Actor, const int32)
		{
			// OutUnit is a member of this subsystem.
			if (WeakThis.IsValid())
			{
				OutUnit = Actor;
			}
		}, FRotator(0.f, 90.f, 0.f), GetSeat(bEnemy));
}

void UPDFloatersMapTest::SendAway(TWeakObjectPtr<AActor>& Unit) const
{
	for (AActor* const Body : UPDUnitsMapTest::GetBodies(Unit.Get()))
	{
		Body->Destroy();
	}
	if (Unit.IsValid())
	{
		Unit->Destroy();
	}
	Unit.Reset();
}

void UPDFloatersMapTest::Build(const FVector& Middle, const FVector& Size)
{
	SendAway(M_Obstacle);
	const FVector Foot = UPDUnitsMapTest::PutOnGround(*this, Middle);
	const FVector Centre = Foot + FVector(0.f, 0.f, Size.Z * 0.5f);
	AStaticMeshActor* const Block = GetWorld()->SpawnActor<AStaticMeshActor>(Centre, FRotator::ZeroRotator);
	UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (not IsValid(Block) || not IsValid(Cube))
	{
		Check(false, TEXT("builds_obstacle"));
		return;
	}
	constexpr float CubeCm = 100.f;
	UStaticMeshComponent* const Mesh = Block->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetWorldScale3D(Size / CubeCm);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetCollisionObjectType(ECC_WorldStatic);
	Mesh->SetCanEverAffectNavigation(true);
	M_Obstacle = Block;
	M_Way = FWay();
	M_Way.Obstacle = FBox::BuildAABB(Centre, Size * 0.5f);
}

void UPDFloatersMapTest::Travel(const FVector& Goal)
{
	const FBox Obstacle = M_Way.Obstacle;
	M_Way = FWay();
	M_Way.Obstacle = Obstacle;
	M_Way.From = M_Floater->GetActorLocation();
	M_Way.Goal = UPDUnitsMapTest::PutOnGround(*this, Goal);
	(void)PDFloatersMapTestPrivate::GetCommands(M_Floater)->MoveToLocation(M_Way.Goal, true, FRotator::ZeroRotator);
}

void UPDFloatersMapTest::NoteWay()
{
	const APDFloater* const Floater = GetFloater();
	if (Floater == nullptr || not Floater->GetIsUnderway())
	{
		return;
	}
	const FVector Place = Floater->GetActorLocation();
	M_Way.FurthestAside = FMath::Max(M_Way.FurthestAside, static_cast<float>(FMath::Abs(Place.X - M_Way.From.X)));
	if (not M_Way.Obstacle.IsValid)
	{
		return;
	}
	const FVector Middle(Place.X, Place.Y, M_Way.Obstacle.GetCenter().Z);
	M_Way.Nearest = FMath::Min(M_Way.Nearest, FMath::Sqrt(static_cast<float>(M_Way.Obstacle.ComputeSquaredDistanceToPoint(Middle))));
	if (not M_Way.Obstacle.IsInsideXY(Place))
	{
		return;
	}
	M_Way.LowestOverWall = FMath::Min(M_Way.LowestOverWall, static_cast<float>(Place.Z - M_Way.Obstacle.Max.Z));
}

bool UPDFloatersMapTest::GetHasArrived() const
{
	constexpr float ArrivedCm = 150.f;
	const APDFloater* const Floater = GetFloater();
	return Floater != nullptr && not Floater->GetIsUnderway()
		&& FVector::Dist2D(Floater->GetActorLocation(), M_Way.Goal) < ArrivedCm;
}

bool UPDFloatersMapTest::GetIsDown() const
{
	const APDFloater* const Floater = GetFloater();
	if (Floater == nullptr)
	{
		return false;
	}
	constexpr float DownCm = 60.f;
	const FVector Place = Floater->GetActorLocation();
	return FMath::Abs(Place.Z - UPDUnitsMapTest::PutOnGround(*this, Place).Z) < DownCm;
}

int32 UPDFloatersMapTest::GetNumPackOnGround() const
{
	constexpr float StandingCm = 200.f;
	int32 NumOnGround = 0;
	for (const AActor* const Body : UPDUnitsMapTest::GetBodies(M_Pack.Get()))
	{
		const FVector Place = Body->GetActorLocation();
		const float Height = Place.Z - UPDUnitsMapTest::PutOnGround(*this, Place).Z;
		NumOnGround += not IsValid(Body->GetAttachParentActor()) && FMath::Abs(Height) < StandingCm ? 1 : 0;
	}
	return NumOnGround;
}

void UPDFloatersMapTest::LogState()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const APDFloater* const Floater = GetFloater();
	if (Now < M_NextLog || Floater == nullptr)
	{
		return;
	}
	constexpr double LogEverySeconds = 1.0;
	M_NextLog = Now + LogEverySeconds;
	ICommands* const Pack = PDFloatersMapTestPrivate::GetCommands(M_Pack);
	ICommands* const Other = PDFloatersMapTestPrivate::GetCommands(M_Other);
	const TArray<AActor*> Crawlers = UPDUnitsMapTest::GetBodies(M_Pack.Get());
	const TArray<AActor*> Soldiers = UPDUnitsMapTest::GetBodies(M_Other.Get());
	UE_LOG(LogPDFloatTest, Display, TEXT("PD_UNITS_TEST STATE %s at=%s ground=%.0f v=%s underway=%d carried=%d health=%.0f pack=%s first=%s other=%s other_health=%.0f soldier=%s"),
	       M_Steps.IsValidIndex(M_Step) ? *M_Steps[M_Step].Name : TEXT("-"), *Floater->GetActorLocation().ToCompactString(),
	       UPDUnitsMapTest::PutOnGround(*this, Floater->GetActorLocation()).Z, *Floater->GetVelocity().ToCompactString(),
	       Floater->GetIsUnderway(), GetCarrier() != nullptr ? GetCarrier()->GetNumCarried() : 0, UPDUnitsMapTest::GetHealth(M_Floater.Get()),
	       Pack != nullptr ? *UEnum::GetValueAsString(Pack->GetActiveCommandID()) : TEXT("-"),
	       Crawlers.IsEmpty() ? TEXT("-") : *Crawlers[0]->GetActorLocation().ToCompactString(),
	       Other != nullptr ? *UEnum::GetValueAsString(Other->GetActiveCommandID()) : TEXT("-"),
	       UPDUnitsMapTest::GetHealth(M_Other.Get()),
	       Soldiers.IsEmpty() ? TEXT("-") : *Soldiers[0]->GetActorLocation().ToCompactString());
}

#else

bool UPDFloatersMapTest::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDFloatersMapTest::Tick(float DeltaTime) {}
TStatId UPDFloatersMapTest::GetStatId() const { return TStatId(); }

#endif
