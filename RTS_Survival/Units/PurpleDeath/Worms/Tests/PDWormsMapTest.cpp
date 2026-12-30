// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormsMapTest.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDReach.h"
#include "RTS_Survival/Units/PurpleDeath/Play/Tests/PDUnitsMapTest.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDBurrower.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDLasher.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDReclaimer.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDDrillTouch.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDRootRunner.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDWormsTest, Log, All);

namespace PDWormsMapTestPrivate
{
	struct FCase
	{
		const TCHAR* Name;
		ETankSubtype Subtype;
		int32 Side;
		const TCHAR* Path;
	};

	/**
	 * @brief By lines in all directions, so that it checks the bite, which asks with a ball. The distance functions of the
	 * engine leave out hulls whose collision is their mesh.
	 * @return From the place to the nearest side of the victim, from without or within.
	 */
	float GetTrueGap(const AActor& Victim, const FVector& Place, const ECollisionChannel Channel)
	{
		constexpr int32 NumLines = 64;
		constexpr float LineCm = 400.f;
		const FCollisionQueryParams Params(FName(TEXT("PDWormsMapTest")), false);
		float Nearest = TNumericLimits<float>::Max();
		constexpr bool bIncludeChildActors = true;
		Victim.ForEachComponent<UPrimitiveComponent>(bIncludeChildActors, [&](UPrimitiveComponent* const Part)
		{
			if (not Part->IsQueryCollisionEnabled() || Part->GetCollisionResponseToChannel(Channel) != ECR_Block)
			{
				return;
			}
			for (int32 Line = 0; Line < NumLines; ++Line)
			{
				// Evenly over a ball.
				const double Up = 1.0 - (2.0 * Line + 1.0) / NumLines;
				const double Flat = FMath::Sqrt(1.0 - Up * Up);
				const double Round = UE_DOUBLE_GOLDEN_RATIO * UE_DOUBLE_TWO_PI * Line;
				const FVector End = Place + FVector(Flat * FMath::Cos(Round), Flat * FMath::Sin(Round), Up) * LineCm;
				FHitResult Hit;
				if (Part->LineTraceComponent(Hit, Place, End, Params))
				{
					Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Place, Hit.ImpactPoint)));
				}
			}
		});
		return Nearest;
	}

	/** For the log: the bite's own answer, the true one and that of the lines a stab uses. */
	FString DescribeGaps(const APDWorm& Worm, const AActor& Victim, const int32 Seat)
	{
		const UPDWormAnimInstance* const Body = Worm.GetWormBody();
		if (not IsValid(Body))
		{
			return TEXT("-");
		}
		const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(Seat);
		const FVector Mouth = Body->GetMouthPlace();
		FVector Unused;
		return FString::Printf(TEXT("%.0f/%.0f/%.0f"), FMath::Min(Worm.GetBite()->GetGapToPrey(Body->GetNeckPlace(), Mouth), 9999.f),
			FMath::Min(GetTrueGap(Victim, Mouth, Channel), 9999.f), PDReach::FindNearestSurface(Victim, Mouth, Channel, Unused));
	}

	const TCHAR* const BurrowerPath = TEXT("Burrower/BP_PD_Burrower.BP_PD_Burrower_C");
	const TCHAR* const ReclaimerPath = TEXT("Reclaimer/BP_PD_Reclaimer.BP_PD_Reclaimer_C");
	const TCHAR* const LasherPath = TEXT("Lasher/BP_PD_Lasher.BP_PD_Lasher_C");
	const TCHAR* const RootRunnerPath = TEXT("RootRunner/BP_PD_RootRunner.BP_PD_RootRunner_C");

	// The seat that the growth and its nests have in a match without roles.
	constexpr int32 GrowthSeat = 4;

	const FCase Cases[] = {
		{TEXT("Burrower_P1"), ETankSubtype::Tank_PD_Burrower, 1, BurrowerPath},
		{TEXT("Burrower_P2"), ETankSubtype::Tank_PD_Burrower, 2, BurrowerPath},
		{TEXT("RootRunner_P1"), ETankSubtype::Tank_PD_RootRunner, 1, RootRunnerPath},
		{TEXT("RootRunner_P2"), ETankSubtype::Tank_PD_RootRunner, 2, RootRunnerPath},
		{TEXT("Lasher_P1"), ETankSubtype::Tank_PD_Lasher, 1, LasherPath},
		{TEXT("Lasher_P2"), ETankSubtype::Tank_PD_Lasher, 2, LasherPath},
		{TEXT("Reclaimer_P1"), ETankSubtype::Tank_PD_Reclaimer, 1, ReclaimerPath},
		{TEXT("Reclaimer_Growth"), ETankSubtype::Tank_PD_Reclaimer, GrowthSeat, ReclaimerPath},
	};
	constexpr int32 NumCases = UE_ARRAY_COUNT(Cases);

	/** @return A vehicle that the worm can hurt; the worker gets one without a gun. */
	uint8 GetVictim(const ETankSubtype Worm)
	{
		switch (Worm)
		{
		case ETankSubtype::Tank_PD_RootRunner: return static_cast<uint8>(ETankSubtype::Tank_PzII_Luchs);
		case ETankSubtype::Tank_PD_Reclaimer: return static_cast<uint8>(ETankSubtype::Tank_PzI_Harvester);
		default: return static_cast<uint8>(ETankSubtype::Tank_PzIII_M);
		}
	}

	constexpr int32 WormSlot = 0;
	constexpr int32 VictimSlot = 1;

	constexpr double StartDelaySeconds = 4.0;
	constexpr double SettleSeconds = 4.0;
	constexpr double SpawnTimeoutSeconds = 40.0;
	constexpr double MoveTimeoutSeconds = 45.0;
	constexpr double AttackTimeoutSeconds = 60.0;
	constexpr double DyingTimeoutSeconds = 30.0;
	constexpr float MoveDistance = 2000.f;
	constexpr float VictimDistance = 1800.f;
	constexpr float ArrivedCm = 500.f;
	constexpr float DefaultAnchorX = -12145.f;
	constexpr float DefaultAnchorY = -20000.f;
	const FVector Along(0.f, 1.f, 0.f);
	const FVector Across(1.f, 0.f, 0.f);

	/** @return The seat of a side; in co-op player 2 is a friend and the computer sits further on. */
	int32 GetSeat(const int32 Side)
	{
		const bool bIsGrowthInCoop = Side == GrowthSeat && FRTSPlayers::HasMatchRoles();
		return Side == 2 || bIsGrowthInCoop ? FRTSPlayers::EnemySeat() : Side;
	}

	/** @param Only Parts of names with + between them; empty wants all. */
	bool GetIsWanted(const FString& Name, const FString& Only)
	{
		TArray<FString> Parts;
		Only.ParseIntoArray(Parts, TEXT("+"));
		return Parts.IsEmpty() || Parts.ContainsByPredicate([&Name](const FString& Part) { return Name.Contains(Part); });
	}

	void Kill(AActor* const Unit)
	{
		constexpr float MoreThanAnyHealth = 100000.f;
		if (IsValid(Unit))
		{
			(void)Unit->TakeDamage(MoreThanAnyHealth, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic),
				nullptr, nullptr);
		}
	}
}

bool UPDWormsMapTest::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("PDWormsTest"));
}

TStatId UPDWormsMapTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDWormsMapTest, STATGROUP_Tickables);
}

double UPDWormsMapTest::GetNow() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}

void UPDWormsMapTest::Enter(const EPDWormsStep Step)
{
	M_Step = Step;
	M_StepStart = GetNow();
	bM_HasOrders = false;
	UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST STEP %s at=%.1f"), *UEnum::GetValueAsString(Step), GetNow());
}

void UPDWormsMapTest::Check(const bool bPassed, const FString& What, const FString& Details)
{
	using namespace PDWormsMapTestPrivate;
	M_NumPassed += bPassed ? 1 : 0;
	M_NumFailed += bPassed ? 0 : 1;
	UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST CHECK %s %s %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       M_Case >= 0 && M_Case < NumCases ? Cases[M_Case].Name : TEXT("-"), *What, *Details);
}

void UPDWormsMapTest::Finish()
{
	UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST RESULT %s passed=%d failed=%d"),
	       M_NumFailed == 0 && M_NumPassed > 0 ? TEXT("PASS") : TEXT("FAIL"), M_NumPassed, M_NumFailed);
	Enter(EPDWormsStep::Finished);
	if (FParse::Param(FCommandLine::Get(), TEXT("PDWormsStay")))
	{
		return;
	}
	if (APlayerController* const Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UPDWormsMapTest::Tick(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	// Without graphics there is no fog, and nobody would see anybody.
	UPDUnitsMapTest::ShowToEverybody(M_Worm.Get());
	UPDUnitsMapTest::ShowToEverybody(M_Victim.Get());
	LogState();
	WatchMouth();
	bM_HasLainDead |= M_Worm.IsValid() && M_Worm->GetIsLyingDead();
	switch (M_Step)
	{
	case EPDWormsStep::WaitingForStart: return TickWaitingForStart();
	case EPDWormsStep::Spawning: return TickSpawning();
	case EPDWormsStep::Passing: return TickPassing();
	case EPDWormsStep::MeetingVictim: return TickMeetingVictim();
	case EPDWormsStep::Attacking: return TickAttacking();
	case EPDWormsStep::Leaving: return TickLeaving();
	case EPDWormsStep::Returning: return TickReturning();
	case EPDWormsStep::Dying: return TickDying();
	case EPDWormsStep::FindingWreck: return TickFindingWreck();
	case EPDWormsStep::Scavenging: return TickScavenging();
	case EPDWormsStep::Finished: return;
	}
}

void UPDWormsMapTest::LogState()
{
	if (GetNow() < M_NextLog || not M_Worm.IsValid())
	{
		return;
	}
	constexpr double LogEverySeconds = 0.5;
	M_NextLog = GetNow() + LogEverySeconds;
	const APDWorm* const Worm = M_Worm.Get();
	const UPDWormAnimInstance* const Body = Worm->GetWormBody();
	UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST STATE at=%s speed=%.0f out=%d underground=%d raised=%d beside=%d ")
	       TEXT("aims=%s health=%.0f victim=%.0f distance=%.0f mouth=%s order=%s gaps=%s"), *Worm->GetActorLocation().ToCompactString(),
	       Worm->GetVelocity().Size2D(), GetIsWormOut(), Worm->GetIsUnderGround(), IsValid(Body) && Body->GetIsRaised(),
	       M_Victim.IsValid() && Worm->GetBite()->GetIsBeside(*M_Victim), *GetNameSafe(Worm->GetBite()->GetCurrentTargetActor()),
	       UPDUnitsMapTest::GetHealth(M_Worm.Get()), UPDUnitsMapTest::GetHealth(M_Victim.Get()),
	       M_Victim.IsValid() ? FVector::Dist2D(Worm->GetActorLocation(), M_Victim->GetActorLocation()) : -1.0,
	       IsValid(Body) ? *(Body->GetMouthPlace() - Worm->GetActorLocation()).ToCompactString() : TEXT("-"),
	       *UEnum::GetValueAsString(M_Worm->GetActiveCommandID()),
	       M_Victim.IsValid() ? *PDWormsMapTestPrivate::DescribeGaps(*Worm, *M_Victim,
		       PDWormsMapTestPrivate::GetSeat(PDWormsMapTestPrivate::Cases[M_Case].Side)) : TEXT("-"));
}

bool UPDWormsMapTest::GetIsBurrower() const
{
	return M_Worm.IsValid() && M_Worm->IsA<APDBurrower>();
}

bool UPDWormsMapTest::GetIsWormOut() const
{
	const APDBurrower* const Burrower = Cast<APDBurrower>(M_Worm.Get());
	return not IsValid(Burrower) || Burrower->GetIsOut();
}

void UPDWormsMapTest::WatchMouth()
{
	const UPDWormAnimInstance* const Body = M_Worm.IsValid() ? M_Worm->GetWormBody() : nullptr;
	if (M_Step != EPDWormsStep::Attacking || not IsValid(Body) || not M_Victim.IsValid()
		|| not (Body->GetIsRaised() || Body->GetIsCoiled() || M_Worm->IsA<APDRootRunner>()))
	{
		return;
	}
	if (M_BesideSince < 0.0 && M_Worm->GetBite()->GetIsBeside(*M_Victim))
	{
		M_BesideSince = GetNow();
	}
	const int32 Seat = PDWormsMapTestPrivate::GetSeat(PDWormsMapTestPrivate::Cases[M_Case].Side);
	const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(Seat);
	const FVector Mouth = Body->GetMouthPlace();
	// The lines can pass far beside a narrow edge, and the points of PDReach lie on the plates: neither ever reads too near.
	FVector Unused;
	const float Gap = FMath::Min(PDWormsMapTestPrivate::GetTrueGap(*M_Victim, Mouth, Channel),
		PDReach::FindNearestSurface(*M_Victim, Mouth, Channel, Unused));
	M_NearestMouth = FMath::Min(M_NearestMouth, Gap);
	// What both can still miss.
	constexpr float LinesMissCm = 8.f;
	M_TouchedAt = Gap <= FPDDrillTouch::TouchCm + LinesMissCm ? GetNow() : M_TouchedAt;
}

FVector UPDWormsMapTest::PutOnGround(const FVector& Location) const
{
	FVector OnGround = Location;
	(void)GlobalAbilityHelpers::TryFindGroundLocation(this, Location, OnGround);
	return OnGround;
}

void UPDWormsMapTest::Spawn(const uint8 Subtype, const int32 Owner, const FVector& Location, const int32 Slot)
{
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FTrainingOption Option(EAllUnitType::UNType_Tank, Subtype);
	if (not IsValid(Spawner) || not Spawner->GetHasClassForTrainingOption(Option))
	{
		Check(false, TEXT("spawner_knows_it"), Option.GetTrainingName());
		return;
	}
	TWeakObjectPtr<UPDWormsMapTest> WeakThis(this);
	(void)Spawner->AsyncSpawnOptionAtLocation(Option, PutOnGround(Location), this, Slot,
		[WeakThis](const FTrainingOption&, AActor* const Actor, const int32 Id)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnSpawned(Actor, Id);
			}
		}, FRotator(0.f, 90.f, 0.f), Owner);
}

void UPDWormsMapTest::OnSpawned(AActor* const Actor, const int32 Slot)
{
	UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST SPAWNED slot=%d %s"), Slot, *GetNameSafe(Actor));
	if (Slot == PDWormsMapTestPrivate::WormSlot)
	{
		M_Worm = Cast<APDWorm>(Actor);
		return;
	}
	M_Victim = Actor;
}

void UPDWormsMapTest::TickWaitingForStart()
{
	using namespace PDWormsMapTestPrivate;
	ACPPController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	UPlayerStartGameControl* const StartControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartControl) && StartControl->GetIsWaitingForPlayerToStart())
	{
		StartControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	M_StartTime = M_StartTime < 0.0 ? GetNow() : M_StartTime;
	if (GetNow() - M_StartTime < StartDelaySeconds)
	{
		return;
	}
	float X = DefaultAnchorX;
	float Y = DefaultAnchorY;
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDWormsAnchorX="), X);
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDWormsAnchorY="), Y);
	M_Anchor = PutOnGround(FVector(X, Y, 0.f));
	AddMissingRows();
	ClearOthers();
	NextCase();
}

void UPDWormsMapTest::AddMissingRows() const
{
	using namespace PDWormsMapTestPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FArrayProperty* const Tanks = CastField<FArrayProperty>(
		ARTSAsyncSpawner::StaticClass()->FindPropertyByName(TEXT("SetupMediumGerVehicles")));
	if (not IsValid(Spawner) || not Tanks)
	{
		return;
	}
	for (const FCase& Case : Cases)
	{
		const uint8 Subtype = static_cast<uint8>(Case.Subtype);
		if (Case.Side != 1 || Spawner->GetHasClassForTrainingOption(FTrainingOption(EAllUnitType::UNType_Tank, Subtype)))
		{
			continue;
		}
		Tanks->ContainerPtrToValuePtr<TArray<FTankTrainingOptionSetup>>(Spawner)->Add({Case.Subtype, TSoftClassPtr<AActor>(
			FSoftObjectPath(FString(TEXT("/Game/RTS_Survival/Units/PurpleDeath/")) + Case.Path))});
		UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST ROW of %s added for this run"), Case.Name);
	}
	// Builds its map from the rows again, also when no row was missing: that leaves out the variants which the player has
	// chosen, so that every case meets the plain vehicle.
	static_cast<AActor*>(Spawner)->PostInitializeComponents();
}

void UPDWormsMapTest::ClearOthers() const
{
	constexpr int32 Enemy = 2;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const URTSComponent* const RTS = It->FindComponentByClass<URTSComponent>();
		// Without its headquarters the enemy has lost and the match ends.
		if (IsValid(RTS) && RTS->GetOwningPlayer() == Enemy && not It->IsA<ANomadicVehicle>())
		{
			It->Destroy();
		}
	}
}

void UPDWormsMapTest::ClearLeftOvers() const
{
	for (AActor* const Unit : {static_cast<AActor*>(M_Worm.Get()), M_Victim.Get(), M_DropOff.Get()})
	{
		if (IsValid(Unit))
		{
			Unit->Destroy();
		}
	}
	constexpr float NearCm = 8000.f;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		// Wrecks of the last case and the crews that left them.
		const FString Type = It->GetClass()->GetName();
		const bool bIsLeftOver = Type.StartsWith(TEXT("Env_Dest_")) || Type.StartsWith(TEXT("Squad_Ger_TankCrew"));
		if (bIsLeftOver && FVector::Dist2D(It->GetActorLocation(), M_Anchor) < NearCm)
		{
			It->Destroy();
		}
	}
}

void UPDWormsMapTest::NextCase()
{
	using namespace PDWormsMapTestPrivate;
	FString Only;
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDWormsOnly="), Only);
	do
	{
		++M_Case;
	}
	while (M_Case < NumCases && not GetIsWanted(Cases[M_Case].Name, Only));
	if (M_Case >= NumCases)
	{
		Finish();
		return;
	}
	ClearLeftOvers();
	M_Worm.Reset();
	M_Victim.Reset();
	M_SecondsOut = 0.f;
	M_NearestMouth = TNumericLimits<float>::Max();
	M_WentBelowAt = -1.0;
	bM_HasLainDead = false;
	M_BothSince = -1.0;
	M_HurtAt = -1.0;
	M_TouchedAt = -1.0;
	M_BesideSince = -1.0;
	bM_WasHeld = false;
	M_HealthCoiled = -1.f;
	Enter(EPDWormsStep::Spawning);
	const FCase& Case = Cases[M_Case];
	if (Case.Side == GrowthSeat && not FRTSPlayers::HasMatchRoles())
	{
		// As the growth itself does when its first nest opens.
		FRTSPlayers::MarkPlayerActive(GrowthSeat);
	}
	Spawn(static_cast<uint8>(Case.Subtype), GetSeat(Case.Side), M_Anchor, WormSlot);
	if (Case.Subtype == ETankSubtype::Tank_PD_Burrower)
	{
		// Only this one passes an enemy; the others would be shot on the way.
		SpawnVictim(M_Anchor + Along * (0.5f * MoveDistance));
	}
}

void UPDWormsMapTest::SpawnVictim(const FVector& Beside)
{
	using namespace PDWormsMapTestPrivate;
	Spawn(GetVictim(Cases[M_Case].Subtype), GetSeat(Cases[M_Case].Side == 1 ? 2 : 1), Beside + Across * VictimDistance, VictimSlot);
}

void UPDWormsMapTest::TickSpawning()
{
	using namespace PDWormsMapTestPrivate;
	const bool bHasAll = M_Worm.IsValid() && (M_Victim.IsValid() || not GetIsBurrower());
	if (not bHasAll)
	{
		if (GetStepSeconds() > SpawnTimeoutSeconds)
		{
			Check(false, TEXT("spawned"));
			NextCase();
		}
		return;
	}
	// The first one takes long to load, and nothing can be selected in its first second.
	M_BothSince = M_BothSince < 0.0 ? GetNow() : M_BothSince;
	if (GetNow() - M_BothSince < SettleSeconds)
	{
		return;
	}
	CheckSpawned();
	Enter(EPDWormsStep::Passing);
	OrderMove(M_Worm->GetActorLocation() + Along * MoveDistance);
	if (M_Victim.IsValid())
	{
		OrderAttack(M_Victim.Get(), M_Worm.Get());
	}
}

void UPDWormsMapTest::CheckSpawned()
{
	using namespace PDWormsMapTestPrivate;
	const FCase& Case = Cases[M_Case];
	const URTSComponent* const RTS = M_Worm->FindComponentByClass<URTSComponent>();
	Check(IsValid(RTS) && RTS->GetOwningPlayer() == GetSeat(Case.Side)
	      && RTS->GetUnitSubType() == static_cast<uint8>(Case.Subtype), TEXT("owner_and_type"));
	const USelectionComponent* const Selection = M_Worm->FindComponentByClass<USelectionComponent>();
	Check(IsValid(Selection) && Selection->GetCanBeSelected(), TEXT("selectable"));
	Check(IsValid(M_Worm->GetWormBody()), TEXT("has_worm_body"));
	M_WormHealth = UPDUnitsMapTest::GetHealth(M_Worm.Get());
	Check(M_WormHealth > 0.f, TEXT("health"), FString::Printf(TEXT("%.0f"), M_WormHealth));
	if (GetIsBurrower())
	{
		Check(M_Worm->GetIsUnderGround() && not GetIsWormOut(), TEXT("starts_under_ground"));
	}
}

void UPDWormsMapTest::OrderMove(const FVector& Goal)
{
	M_Goal = PutOnGround(Goal);
	LogPath();
	Check(M_Worm->MoveToLocation(M_Goal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError, TEXT("takes_move_order"));
}

void UPDWormsMapTest::LogPath() const
{
	const UNavigationPath* const Path =
		UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), M_Worm->GetActorLocation(), M_Goal, M_Worm.Get());
	if (not IsValid(Path) || Path->PathPoints.IsEmpty())
	{
		UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST PATH none to %s"), *M_Goal.ToCompactString());
		return;
	}
	FString Points;
	for (const FVector& Point : Path->PathPoints)
	{
		Points += TEXT(" ") + Point.ToCompactString();
	}
	UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST PATH partial=%d goal=%s ends %.0f cm from it:%s"), Path->IsPartial(),
	       *M_Goal.ToCompactString(), FVector::Dist2D(Path->PathPoints.Last(), M_Goal), *Points);
}

void UPDWormsMapTest::OrderAttack(AActor* const Unit, AActor* const Target) const
{
	if (ICommands* const Commands = Cast<ICommands>(Unit))
	{
		(void)Commands->AttackActor(Target, true);
	}
}

void UPDWormsMapTest::TickPassing()
{
	using namespace PDWormsMapTestPrivate;
	if (not M_Worm.IsValid() || (GetIsBurrower() && not M_Victim.IsValid()))
	{
		Check(false, TEXT("both_alive_after_passing"));
		NextCase();
		return;
	}
	M_SecondsOut += GetIsWormOut() ? GetWorld()->GetDeltaSeconds() : 0.f;
	const float ToGoal = FVector::Dist2D(M_Worm->GetActorLocation(), M_Goal);
	if (ToGoal > ArrivedCm && GetStepSeconds() < MoveTimeoutSeconds)
	{
		return;
	}
	Check(ToGoal <= ArrivedCm, TEXT("arrives"), FString::Printf(TEXT("to_goal=%.0f seconds=%.1f"), ToGoal, GetStepSeconds()));
	const float Health = UPDUnitsMapTest::GetHealth(M_Worm.Get());
	if (GetIsBurrower())
	{
		Check(M_SecondsOut <= 0.f && Health >= M_WormHealth, TEXT("nothing_hits_it_under_ground"),
		      FString::Printf(TEXT("health %.0f -> %.0f, seconds out %.1f"), M_WormHealth, Health, M_SecondsOut));
	}
	if (not M_Victim.IsValid())
	{
		SpawnVictim(M_Worm->GetActorLocation());
	}
	Enter(EPDWormsStep::MeetingVictim);
}

void UPDWormsMapTest::TickMeetingVictim()
{
	using namespace PDWormsMapTestPrivate;
	if (not M_Worm.IsValid() || (not M_Victim.IsValid() && GetStepSeconds() > SpawnTimeoutSeconds))
	{
		Check(false, TEXT("both_alive_after_passing"));
		NextCase();
		return;
	}
	constexpr double VictimSettleSeconds = 1.0;
	if (not M_Victim.IsValid() || GetStepSeconds() < VictimSettleSeconds)
	{
		return;
	}
	M_WormHealth = UPDUnitsMapTest::GetHealth(M_Worm.Get());
	M_VictimHealth = UPDUnitsMapTest::GetHealth(M_Victim.Get());
	Enter(EPDWormsStep::Attacking);
	Check(M_Worm->AttackActor(M_Victim.Get(), true) == ECommandQueueError::NoError, TEXT("takes_attack_order"));
}

void UPDWormsMapTest::TickAttacking()
{
	using namespace PDWormsMapTestPrivate;
	const float Worm = UPDUnitsMapTest::GetHealth(M_Worm.Get());
	const float Prey = UPDUnitsMapTest::GetHealth(M_Victim.Get());
	if (GetIsWormOut() && not bM_HasOrders && not M_Worm->GetIsUnderGround())
	{
		bM_HasOrders = true;
		OrderAttack(M_Victim.Get(), M_Worm.Get());
	}
	const bool bIsLasher = M_Worm.IsValid() && M_Worm->IsA<APDLasher>();
	const bool bIsShotAt = not bIsLasher && Cases[M_Case].Subtype != ETankSubtype::Tank_PD_Reclaimer;
	WatchHold();
	constexpr float LittleShare = 0.35f;
	if (Worm > 0.f && Worm < LittleShare * M_WormHealth)
	{
		// The rest is about its own strike.
		SetVictimMayShoot(false);
	}
	// One or two strikes are enough: a duel to the end is a matter of luck.
	constexpr float EnoughShare = 0.85f;
	if (M_HurtAt < 0.0 && Prey < M_VictimHealth)
	{
		M_HurtAt = GetNow();
		CheckTouchesWhenItHurts();
	}
	// The hull of the Root Runner turns faster than its stiff body bores its way there.
	constexpr double WatchHurtSeconds = 4.0;
	constexpr float TouchesCm = 90.f;
	const bool bIsDone = Prey < EnoughShare * M_VictimHealth && (Worm < M_WormHealth || not bIsShotAt)
		&& (M_NearestMouth < TouchesCm || GetNow() - M_HurtAt >= WatchHurtSeconds);
	if (not bIsDone && Worm > 0.f && Prey > 0.f && GetStepSeconds() < AttackTimeoutSeconds)
	{
		return;
	}
	Check(Prey < M_VictimHealth, TEXT("hurts_its_victim"), FString::Printf(TEXT("victim %.0f -> %.0f in %.1f s"),
		M_VictimHealth, Prey, GetStepSeconds()));
	if (bIsLasher)
	{
		const float Moved = bM_WasHeld && M_Victim.IsValid() ? FVector::Dist2D(M_Victim->GetActorLocation(), M_HeldAt) : 0.f;
		constexpr float StillCm = 150.f;
		Check(bM_WasHeld && Moved < StillCm, TEXT("holds_its_victim"), FString::Printf(TEXT("moved %.0f cm"), Moved));
		Check(M_HealthCoiled > 0.f && Worm >= M_HealthCoiled, TEXT("held_victim_does_not_shoot"),
			FString::Printf(TEXT("own %.0f -> %.0f"), M_HealthCoiled, Worm));
	}
	if (bIsShotAt)
	{
		Check(Worm < M_WormHealth, TEXT("is_hurt_while_out"), FString::Printf(TEXT("own %.0f -> %.0f"), M_WormHealth, Worm));
	}
	Check(M_NearestMouth < TouchesCm, TEXT("mouth_touches_victim"), FString::Printf(TEXT("nearest %.0f cm"), M_NearestMouth));
	if (Worm <= 0.f || Prey <= 0.f)
	{
		Check(false, TEXT("both_alive_for_the_rest"));
		Enter(EPDWormsStep::Dying);
		return;
	}
	// Only the Burrower is safe on its way, once it is below; a salvo while it dives can kill it when it is nearly dead.
	HealWorm();
	SetVictimMayShoot(GetIsBurrower());
	Enter(EPDWormsStep::Leaving);
	OrderMove(M_Anchor + Along * MoveDistance);
}

void UPDWormsMapTest::CheckTouchesWhenItHurts()
{
	if (not M_Worm.IsValid() || not M_Worm->IsA<APDRootRunner>())
	{
		return;
	}
	// One turn of its body, in which the mouth comes by the plate once, and a frame or two.
	constexpr double TurnSeconds = 1.2;
	const double Since = M_TouchedAt < 0.0 ? -1.0 : GetNow() - M_TouchedAt;
	Check(Since >= 0.0 && Since < TurnSeconds, TEXT("first_damage_with_its_mouth_there"),
		FString::Printf(TEXT("%.2f s after its mouth touched, %.1f s after the order"), Since, GetStepSeconds()));
	// The hull may still have to turn, and the stiff body has to go back once to bore in a bend.
	constexpr double LongestSeconds = 6.0;
	const double Beside = M_BesideSince < 0.0 ? -1.0 : GetNow() - M_BesideSince;
	Check(Beside >= 0.0 && Beside < LongestSeconds, TEXT("hurts_soon_once_beside"), FString::Printf(TEXT("after %.1f s"), Beside));
}

void UPDWormsMapTest::WatchHold()
{
	const APDLasher* const Lasher = Cast<APDLasher>(M_Worm.Get());
	if (M_HealthCoiled < 0.f && IsValid(Lasher) && Lasher->GetHold() == EPDLasherHold::Coiled)
	{
		M_HealthCoiled = UPDUnitsMapTest::GetHealth(M_Worm.Get());
	}
	if (bM_WasHeld || not IsValid(Lasher) || Lasher->GetHold() == EPDLasherHold::Free || not M_Victim.IsValid())
	{
		return;
	}
	bM_WasHeld = true;
	M_HeldAt = M_Victim->GetActorLocation();
	// It wants to get away and cannot.
	if (ICommands* const Commands = Cast<ICommands>(M_Victim.Get()))
	{
		(void)Commands->MoveToLocation(PutOnGround(M_HeldAt + PDWormsMapTestPrivate::Along * PDWormsMapTestPrivate::MoveDistance),
			true, FRotator::ZeroRotator);
	}
}

void UPDWormsMapTest::SetVictimMayShoot(const bool bMay)
{
	const ATankMaster* const Tank = Cast<ATankMaster>(M_Victim.Get());
	if (not IsValid(Tank))
	{
		return;
	}
	for (UWeaponState* const Weapon : FRTSWeaponHelpers::GetWeaponsMountedOnTank(Tank))
	{
		if (IsValid(Weapon))
		{
			Weapon->SetModuleFireRestriction(this, not bMay);
		}
	}
}

void UPDWormsMapTest::HealWorm() const
{
	if (UHealthComponent* const Health = M_Worm.IsValid() ? M_Worm->FindComponentByClass<UHealthComponent>() : nullptr)
	{
		(void)Health->Heal(M_WormHealth);
	}
}

void UPDWormsMapTest::TickLeaving()
{
	using namespace PDWormsMapTestPrivate;
	const float Worm = UPDUnitsMapTest::GetHealth(M_Worm.Get());
	if (Worm > 0.f && GetIsBurrower() && M_Worm->GetIsUnderGround() && M_WentBelowAt < 0.0)
	{
		M_WentBelowAt = GetNow();
		M_HealthBelow = Worm;
	}
	constexpr double WatchSeconds = 6.0;
	const bool bIsAway = Worm > 0.f && FVector::Dist2D(M_Worm->GetActorLocation(), M_Goal) <= ArrivedCm;
	if (Worm > 0.f && GetStepSeconds() < MoveTimeoutSeconds && (not bIsAway || GetStepSeconds() < WatchSeconds))
	{
		return;
	}
	Check(bIsAway, TEXT("gets_away"), FString::Printf(TEXT("health %.0f after %.1f s"), Worm, GetStepSeconds()));
	if (GetIsBurrower())
	{
		Check(M_WentBelowAt >= 0.0 && Worm >= M_HealthBelow, TEXT("dives_and_is_safe"),
		      FString::Printf(TEXT("below after %.1f s, health there %.0f -> %.0f"), M_WentBelowAt - M_StepStart, M_HealthBelow, Worm));
	}
	Enter(bIsAway ? EPDWormsStep::Returning : EPDWormsStep::Dying);
	if (bIsAway)
	{
		HealWorm();
		SetVictimMayShoot(true);
		OrderAttack(M_Worm.Get(), M_Victim.Get());
		return;
	}
	PDWormsMapTestPrivate::Kill(M_Worm.Get());
}

void UPDWormsMapTest::TickReturning()
{
	const UPDWormAnimInstance* const Body = M_Worm.IsValid() ? M_Worm->GetWormBody() : nullptr;
	const APDLasher* const Lasher = Cast<APDLasher>(M_Worm.Get());
	const bool bHolds = IsValid(Lasher) && Lasher->GetHold() == EPDLasherHold::Coiled;
	const bool bIsBeside = M_Worm.IsValid() && M_Victim.IsValid() && M_Worm->GetBite()->GetIsBeside(*M_Victim);
	const bool bIsUp = GetIsBurrower() ? GetIsWormOut() && IsValid(Body) && Body->GetIsRaised() : bIsBeside && (bHolds || Lasher == nullptr);
	if (not bIsUp && GetStepSeconds() < PDWormsMapTestPrivate::AttackTimeoutSeconds)
	{
		return;
	}
	Check(bIsUp, TEXT("comes_up_again"), FString::Printf(TEXT("after %.1f s"), GetStepSeconds()));
	PDWormsMapTestPrivate::Kill(M_Victim.Get());
	if (M_Worm.IsValid() && M_Worm->IsA<APDReclaimer>())
	{
		Enter(EPDWormsStep::FindingWreck);
		constexpr float HomeDistance = 1200.f;
		MakeHome(PutOnGround(M_Anchor + PDWormsMapTestPrivate::Along * PDWormsMapTestPrivate::MoveDistance
			- PDWormsMapTestPrivate::Across * HomeDistance));
		return;
	}
	PDWormsMapTestPrivate::Kill(M_Worm.Get());
	Enter(EPDWormsStep::Dying);
}

void UPDWormsMapTest::MakeHome(const FVector& Location)
{
	using namespace PDWormsMapTestPrivate;
	const int32 Seat = GetSeat(Cases[M_Case].Side);
	UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	constexpr float ReachCm = 500.f;
	constexpr float FrontCmPerSecond = 100.f;
	const bool bHasNest = Seat != 1 && IsValid(Growth)
		&& Growth->OpenNest(TEXT("PDWormsTestNest"), Location, ReachCm, FrontCmPerSecond);
	UE_LOG(LogPDWormsTest, Display, TEXT("PD_WORMS_TEST HOME seat=%d nest=%d growth_owner=%d"), Seat, bHasNest,
	       IsValid(Growth) ? Growth->GetGrowthOwner() : -1);
	if (not bHasNest)
	{
		SpawnDropOff(Location, Seat);
	}
}

void UPDWormsMapTest::SpawnDropOff(const FVector& Location, const int32 Seat)
{
	const FTransform Place(Location);
	AActor* const Building = GetWorld()->SpawnActorDeferred<AActor>(AActor::StaticClass(), Place, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(Building, TEXT("DropOffMesh"));
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCanEverAffectNavigation(false);
	Building->SetRootComponent(Mesh);
	Building->AddInstanceComponent(Mesh);
	Mesh->RegisterComponent();
	// The owner is set before BeginPlay, as for Blueprint units.
	URTSComponent* const RTS = NewObject<URTSComponent>(Building, TEXT("RTSComponent"));
	if (const FByteProperty* const Owner = FindFProperty<FByteProperty>(URTSComponent::StaticClass(), TEXT("OwningPlayer")))
	{
		Owner->SetPropertyValue_InContainer(RTS, static_cast<uint8>(Seat));
	}
	RTS->SetUnitType(EAllUnitType::UNType_BuildingExpansion);
	RTS->SetAddToGameState(false);
	Building->AddInstanceComponent(RTS);
	RTS->RegisterComponent();
	UResourceDropOff* const DropOff = NewObject<UResourceDropOff>(Building, TEXT("ResourceDropOff"));
	Building->AddInstanceComponent(DropOff);
	DropOff->RegisterComponent();
	Building->FinishSpawning(Place);
	constexpr int32 Room = 1000;
	DropOff->MapTest_InitResourceDropOff({{ERTSResourceType::Resource_Radixite, Room}, {ERTSResourceType::Resource_Metal, Room}},
		Mesh, TEXT("DropOff"));
	M_DropOff = Building;
}

void UPDWormsMapTest::TickFindingWreck()
{
	using namespace PDWormsMapTestPrivate;
	constexpr double WreckLandsSeconds = 4.0;
	APDReclaimer* const Worker = Cast<APDReclaimer>(M_Worm.Get());
	if (GetStepSeconds() < WreckLandsSeconds)
	{
		return;
	}
	AScavengeableObject* Wreck = nullptr;
	double NearestSquared = FMath::Square(3000.0);
	for (TActorIterator<AScavengeableObject> It(GetWorld()); IsValid(Worker) && It; ++It)
	{
		const double DistanceSquared = FVector::DistSquared2D(It->GetActorLocation(), Worker->GetActorLocation());
		if (DistanceSquared < NearestSquared && It->GetCanHarvesterScavenge())
		{
			Wreck = *It;
			NearestSquared = DistanceSquared;
		}
	}
	const bool bTakesOrder = IsValid(Wreck) && Worker->ScavengeObject(Wreck, true) == ECommandQueueError::NoError;
	Check(bTakesOrder, TEXT("takes_scavenge_order"), GetNameSafe(Wreck));
	if (not bTakesOrder)
	{
		Kill(M_Worm.Get());
		Enter(EPDWormsStep::Dying);
		return;
	}
	M_Wreck = Wreck;
	M_WreckStart = Wreck->GetActorLocation();
	M_WreckMoved = 0.f;
	bM_WreckWasClaimed = false;
	Enter(EPDWormsStep::Scavenging);
}

void UPDWormsMapTest::TickScavenging()
{
	using namespace PDWormsMapTestPrivate;
	const APDReclaimer* const Worker = Cast<APDReclaimer>(M_Worm.Get());
	const bool bHasWreck = M_Wreck.IsValid() && not M_Wreck->GetIsScavengedOrDestroyed();
	if (bHasWreck)
	{
		M_WreckMoved = FVector::Dist2D(M_Wreck->GetActorLocation(), M_WreckStart);
		bM_WreckWasClaimed |= not M_Wreck->GetCanScavenge();
	}
	constexpr double ScavengeTimeoutSeconds = 150.0;
	const bool bGoesOn = IsValid(Worker) && Worker->GetReclaim() != EPDReclaim::Idle;
	constexpr double StartsWithinSeconds = 2.0;
	if (bHasWreck && (bGoesOn || GetStepSeconds() < StartsWithinSeconds) && GetStepSeconds() < ScavengeTimeoutSeconds)
	{
		return;
	}
	Check(bM_WreckWasClaimed, TEXT("claims_the_wreck"));
	Check(M_WreckMoved > ArrivedCm, TEXT("drags_the_wreck"), FString::Printf(TEXT("%.0f cm"), M_WreckMoved));
	Check(not bHasWreck, TEXT("wreck_is_used_up"), FString::Printf(TEXT("after %.1f s"), GetStepSeconds()));
	Kill(M_Worm.Get());
	Enter(EPDWormsStep::Dying);
}

void UPDWormsMapTest::TickDying()
{
	if (M_Worm.IsValid() && GetStepSeconds() < PDWormsMapTestPrivate::DyingTimeoutSeconds)
	{
		return;
	}
	Check(not M_Worm.IsValid(), TEXT("dies_and_is_cleared"), FString::Printf(TEXT("seconds=%.1f"), GetStepSeconds()));
	Check(bM_HasLainDead, TEXT("lies_dead_first"));
	if (M_Victim.IsValid())
	{
		M_Victim->Destroy();
	}
	NextCase();
}

#else

bool UPDWormsMapTest::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDWormsMapTest::Tick(float DeltaTime) {}
TStatId UPDWormsMapTest::GetStatId() const { return TStatId(); }

#endif
