// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnitsMapTest.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PDTrueGap.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDBurster.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCrawler.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskGrowthComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDHuskSoldier.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLandingMark.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDLatcher.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDMortarBloom.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDPodTube.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDReach.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Weapons/Projectile/Tests/ProjectileMapTestHooks.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDUnitsTest, Log, All);

namespace PDUnitsMapTestPrivate
{
	struct FCase
	{
		const TCHAR* Name;
		EAllUnitType Type;
		uint8 Subtype;
		int32 Owner;
		EAllUnitType VictimType;
		uint8 VictimSubtype;
		float VictimDistance;
		bool bRamsWall;
	};

	constexpr uint8 Crawlers = static_cast<uint8>(ESquadSubtype::Squad_PD_Crawlers);
	constexpr uint8 HuskSquad = static_cast<uint8>(ESquadSubtype::Squad_PD_HuskSquad);
	constexpr uint8 Ram = static_cast<uint8>(ETankSubtype::Tank_PD_Ram);
	constexpr uint8 QuillWalker = static_cast<uint8>(ETankSubtype::Tank_PD_QuillWalker);
	constexpr uint8 Latcher = static_cast<uint8>(ETankSubtype::Tank_PD_Latcher);
	constexpr uint8 Burster = static_cast<uint8>(ETankSubtype::Tank_PD_Burster);
	constexpr uint8 MortarBloom = static_cast<uint8>(ETankSubtype::Tank_PD_MortarBloom);
	constexpr uint8 HuskTank = static_cast<uint8>(ETankSubtype::Tank_PD_HuskTank);
	constexpr uint8 PurpleSwarm = static_cast<uint8>(ETankSubtype::Tank_PD_PurpleSwarm);
	constexpr uint8 RustSwarm = static_cast<uint8>(ETankSubtype::Tank_PD_RustSwarm);
	constexpr uint8 Panzer4 = static_cast<uint8>(ETankSubtype::Tank_PzIV_H);
	constexpr uint8 Jaegers = static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k);
	// Carries no gun: what happens to it and beside it is the creature's own work.
	constexpr uint8 Unarmed = static_cast<uint8>(ETankSubtype::Tank_PzIV_Harvester);
	constexpr uint8 Marder = static_cast<uint8>(ETankSubtype::Tank_Marder);
	constexpr uint8 Luchs = static_cast<uint8>(ETankSubtype::Tank_PzII_Luchs);

	const FCase Cases[] = {
		{TEXT("Crawlers_P1"), EAllUnitType::UNType_Squad, Crawlers, 1, EAllUnitType::UNType_Squad, Jaegers, 2200.f, false},
		{TEXT("Crawlers_P2"), EAllUnitType::UNType_Squad, Crawlers, 2, EAllUnitType::UNType_Squad, Jaegers, 2200.f, false},
		// Only the human player's vehicles break walls.
		{TEXT("Ram_P1"), EAllUnitType::UNType_Tank, Ram, 1, EAllUnitType::UNType_Tank, Marder, 2500.f, true},
		{TEXT("Ram_P2"), EAllUnitType::UNType_Tank, Ram, 2, EAllUnitType::UNType_Tank, Marder, 2500.f, false},
		{TEXT("QuillWalker_P1"), EAllUnitType::UNType_Tank, QuillWalker, 1, EAllUnitType::UNType_Tank, Marder, 4000.f, false},
		{TEXT("QuillWalker_P2"), EAllUnitType::UNType_Tank, QuillWalker, 2, EAllUnitType::UNType_Tank, Marder, 4000.f, false},
		{TEXT("Latcher_P1"), EAllUnitType::UNType_Tank, Latcher, 1, EAllUnitType::UNType_Tank, Unarmed, 2500.f, false},
		{TEXT("Latcher_P2"), EAllUnitType::UNType_Tank, Latcher, 2, EAllUnitType::UNType_Tank, Unarmed, 2500.f, false},
		{TEXT("Burster_P1"), EAllUnitType::UNType_Tank, Burster, 1, EAllUnitType::UNType_Tank, Unarmed, 1800.f, false},
		{TEXT("Burster_P2"), EAllUnitType::UNType_Tank, Burster, 2, EAllUnitType::UNType_Tank, Unarmed, 1800.f, false},
		{TEXT("BursterShot_P2"), EAllUnitType::UNType_Tank, Burster, 2, EAllUnitType::UNType_Tank, Unarmed, 1800.f, false},
		// Near enough to see its victim itself: in co-op the fog of war decides, not the marks of this test.
		{TEXT("MortarBloom_P1"), EAllUnitType::UNType_Tank, MortarBloom, 1, EAllUnitType::UNType_Tank, Unarmed, 4200.f, false},
		{TEXT("MortarBloom_P2"), EAllUnitType::UNType_Tank, MortarBloom, 2, EAllUnitType::UNType_Tank, Unarmed, 4200.f, false},
		{TEXT("HuskTank_P1"), EAllUnitType::UNType_Tank, HuskTank, 1, EAllUnitType::UNType_Tank, Panzer4, 3000.f, false},
		{TEXT("HuskTank_P2"), EAllUnitType::UNType_Tank, HuskTank, 2, EAllUnitType::UNType_Tank, Panzer4, 3000.f, false},
		{TEXT("HuskSquad_P1"), EAllUnitType::UNType_Squad, HuskSquad, 1, EAllUnitType::UNType_Squad, Jaegers, 2200.f, false},
		{TEXT("HuskSquad_P2"), EAllUnitType::UNType_Squad, HuskSquad, 2, EAllUnitType::UNType_Squad, Jaegers, 2200.f, false},
		{TEXT("PurpleSwarm_P1"), EAllUnitType::UNType_Tank, PurpleSwarm, 1, EAllUnitType::UNType_Squad, Jaegers, 2200.f, false},
		{TEXT("PurpleSwarm_P2"), EAllUnitType::UNType_Tank, PurpleSwarm, 2, EAllUnitType::UNType_Squad, Jaegers, 2200.f, false},
		{TEXT("RustSwarm_P1"), EAllUnitType::UNType_Tank, RustSwarm, 1, EAllUnitType::UNType_Tank, Panzer4, 2500.f, false},
		{TEXT("RustSwarm_P2"), EAllUnitType::UNType_Tank, RustSwarm, 2, EAllUnitType::UNType_Tank, Panzer4, 2500.f, false},
	};

	/** @return The seat of the first or the second side; in co-op player 2 is a friend and the computer sits further on. */
	int32 GetSeat(const int32 Side)
	{
		return Side == 2 ? FRTSPlayers::EnemySeat() : Side;
	}
	constexpr int32 NumCases = UE_ARRAY_COUNT(Cases);

	const TCHAR* const WallClass = TEXT("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/"
		"BP_BerlinRuin_B2_Facade2St_A.BP_BerlinRuin_B2_Facade2St_A_C");
	const FName NestId(TEXT("Nest_Tower"));

	constexpr int32 UnitSlot = 0;
	constexpr int32 VictimSlot = 1;
	constexpr int32 FriendSlot = 2;
	constexpr int32 FirstCoverSlot = 10;
	constexpr int32 NumCreaturesInCover = 8;
	constexpr int32 NumInCover = 10;

	constexpr double StartDelaySeconds = 4.0;
	constexpr double SettleSeconds = 4.0;
	constexpr double SpawnTimeoutSeconds = 40.0;
	constexpr double MoveTimeoutSeconds = 45.0;
	constexpr double AttackTimeoutSeconds = 75.0;
	constexpr double WallTimeoutSeconds = 40.0;
	constexpr double DyingTimeoutSeconds = 30.0;
	constexpr double GrowTimeoutSeconds = 90.0;
	// The cover takes a light vehicle in 30 s.
	constexpr double CoverSeconds = 60.0;
	constexpr float MoveDistance = 2000.f;
	constexpr float ArrivedCm = 500.f;
	constexpr float WallRunUpCm = 1400.f;
	constexpr float DefaultAnchorX = -12145.f;
	constexpr float DefaultAnchorY = -20000.f;

	float GetRemovedShare(const AActor* const Wall)
	{
		const UWallHoleDamageComponent* const Holes =
			IsValid(Wall) ? Wall->FindComponentByClass<UWallHoleDamageComponent>() : nullptr;
		return IsValid(Holes) ? Holes->GetRemovedFaceShare() : -1.f;
	}

	const FVector Along(0.f, 1.f, 0.f);
	const FVector Across(1.f, 0.f, 0.f);
}

bool UPDUnitsMapTest::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("PDUnitsTest"));
}

TStatId UPDUnitsMapTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDUnitsMapTest, STATGROUP_Tickables);
}

double UPDUnitsMapTest::GetNow() const
{
	const UWorld* const World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.0;
}

void UPDUnitsMapTest::EnterPhase(const EPDUnitsTestPhase Phase)
{
	M_Phase = Phase;
	M_PhaseStart = GetNow();
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST PHASE %s at=%.1f"), *UEnum::GetValueAsString(Phase), GetNow());
}

void UPDUnitsMapTest::Check(const bool bPassed, const FString& What, const FString& Details)
{
	const TCHAR* const CaseName = M_Case < PDUnitsMapTestPrivate::NumCases
		? PDUnitsMapTestPrivate::Cases[M_Case].Name : TEXT("Cover");
	M_NumPassed += bPassed ? 1 : 0;
	M_NumFailed += bPassed ? 0 : 1;
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST CHECK %s %s %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       CaseName, *What, *Details);
}

void UPDUnitsMapTest::Finish()
{
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST RESULT %s passed=%d failed=%d"),
	       M_NumFailed == 0 && M_NumPassed > 0 ? TEXT("PASS") : TEXT("FAIL"), M_NumPassed, M_NumFailed);
	M_Phase = EPDUnitsTestPhase::Finished;
	FProjectileMapTestHooks::OnArmorHit().RemoveAll(this);
	FProjectileMapTestHooks::OnShellLaunched().RemoveAll(this);
	if (FParse::Param(FCommandLine::Get(), TEXT("PDUnitsStay")))
	{
		// Someone else ends the run, such as the script of a match with a guest.
		return;
	}
	if (APlayerController* const Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UPDUnitsMapTest::Tick(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	ShowToEverybody(M_Unit.Get());
	ShowToEverybody(M_Victim.Get());
	ShowToEverybody(M_Friend.Get());
	LogFight();
	LogLosses();
	switch (M_Phase)
	{
	case EPDUnitsTestPhase::WaitingForStart: return TickWaitingForStart();
	case EPDUnitsTestPhase::Spawning: return TickSpawning();
	case EPDUnitsTestPhase::Moving: return TickMoving();
	case EPDUnitsTestPhase::SpawningVictim: return TickSpawningVictim();
	case EPDUnitsTestPhase::Attacking: return TickAttacking();
	case EPDUnitsTestPhase::RammingWall: return TickRammingWall();
	case EPDUnitsTestPhase::Dying: return TickDying();
	case EPDUnitsTestPhase::GrowingCover: return TickGrowingCover();
	case EPDUnitsTestPhase::StandingInCover: return TickStandingInCover();
	case EPDUnitsTestPhase::Finished: return;
	}
}

// ---- Units, squads and vehicles alike ----

void UPDUnitsMapTest::ShowToEverybody(AActor* const Unit)
{
	using namespace DeveloperSettings::GamePlay::FoW;
	TArray<AActor*> Actors = GetBodies(Unit);
	Actors.AddUnique(Unit);
	for (AActor* const Body : Actors)
	{
		if (not IsValid(Body))
		{
			continue;
		}
		Body->Tags.Remove(TagUnitHiddenByFog);
		Body->Tags.AddUnique(TagUnitInEnemyVision);
		if (Body->IsHidden())
		{
			Body->SetActorHiddenInGame(false);
		}
	}
}

void UPDUnitsMapTest::LogFight()
{
	const bool bFights = M_Phase == EPDUnitsTestPhase::Attacking || M_Phase == EPDUnitsTestPhase::RammingWall;
	if (not bFights || GetNow() < M_NextFightLog || not M_Unit.IsValid())
	{
		return;
	}
	constexpr double LogEverySeconds = 1.0;
	M_NextFightLog = GetNow() + LogEverySeconds;
	constexpr double LinesEverySeconds = 8.0;
	if (M_Phase == EPDUnitsTestPhase::Attacking && GetNow() >= M_NextLineLog)
	{
		M_NextLineLog = GetNow() + LinesEverySeconds;
		LogLinesAtVictim();
	}
	ICommands* const Commands = Cast<ICommands>(M_Unit.Get());
	FString Line = FString::Printf(TEXT("order=%s health=%.0f victim=%.0f wall=%.3f"),
	                               Commands ? *UEnum::GetValueAsString(Commands->GetActiveCommandID()) : TEXT("-"),
	                               GetHealth(M_Unit.Get()), GetHealth(M_Victim.Get()),
	                               PDUnitsMapTestPrivate::GetRemovedShare(M_Wall.Get()));
	const TArray<AActor*> Prey = GetBodies(M_Victim.Get());
	for (const AActor* const Body : GetBodies(M_Unit.Get()))
	{
		float Gap = -1.f;
		FVector Surface;
		for (const AActor* const One : Prey)
		{
			const float ToOne = PDReach::FindNearestSurface(*One, Body->GetActorLocation(), ECC_Visibility, Surface);
			Gap = Gap < 0.f ? ToOne : FMath::Min(Gap, ToOne);
		}
		const ASquadUnit* const Soldier = Cast<ASquadUnit>(Body);
		Line += FString::Printf(TEXT(" | %s yaw=%.0f speed=%.0f gap=%.0f %s"), *Body->GetActorLocation().ToCompactString(),
		                        Body->GetActorRotation().Yaw, Body->GetVelocity().Size2D(), Gap,
		                        IsValid(Soldier) ? *UEnum::GetValueAsString(Soldier->GetActiveCommand())
			                        : *DescribeWeapons(*Body));
	}
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST FIGHT %s"), *Line);
}

FString UPDUnitsMapTest::DescribeWeapons(const AActor& Vehicle)
{
	FString Text;
	const auto Describe = [&Text](const AActor* const Target, const TArray<UWeaponState*>& Weapons)
	{
		for (const UWeaponState* const Weapon : Weapons)
		{
			Text += FString::Printf(TEXT(" weapon target=%s mag=%d reloading=%d"), *GetNameSafe(Target),
			                        Weapon->GetCurrentMagCapacity(), Weapon->GetIsReloading());
		}
	};
	if (UHullWeaponComponent* const Hull = Vehicle.FindComponentByClass<UHullWeaponComponent>())
	{
		Describe(Hull->GetCurrentTargetActor(), Hull->GetWeapons());
	}
	TArray<AActor*> Children;
	Vehicle.GetAllChildActors(Children);
	for (AActor* const Child : Children)
	{
		if (ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(Child))
		{
			Describe(Turret->GetCurrentTargetActor(), Turret->GetWeapons());
			Text += FString::Printf(TEXT(" turned=%d yaw=%.0f"), Turret->GetIsRotatedToEngage(), Turret->GetActorRotation().Yaw);
		}
	}
	if (const APDLatcher* const Latcher = Cast<APDLatcher>(&Vehicle))
	{
		Text += FString::Printf(TEXT(" latch=%d prey=%s"), static_cast<int32>(Latcher->GetLatch()), *GetNameSafe(Latcher->GetPrey()));
	}
	if (const APDBracedWalker* const Walker = Cast<APDBracedWalker>(&Vehicle))
	{
		Text += Walker->GetIsBraced() ? TEXT(" braced") : TEXT(" loose");
	}
	return Text;
}

void UPDUnitsMapTest::LogVictimParts() const
{
	const AActor* const Victim = M_Victim.Get();
	const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(PDUnitsMapTestPrivate::GetSeat(PDUnitsMapTestPrivate::Cases[M_Case].Owner));
	constexpr bool bAlsoChildActors = true;
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST PARTS %s collides=%d"), *GetNameSafe(Victim),
	       Victim->GetActorEnableCollision());
	Victim->ForEachComponent<UPrimitiveComponent>(bAlsoChildActors, [Channel](const UPrimitiveComponent* const Part)
	{
		if (Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			return;
		}
		const USkeletalMeshComponent* const Skeletal = Cast<USkeletalMeshComponent>(Part);
		UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST PART %s.%s enabled=%d response=%d bodies=%d box=%s"),
		       *GetNameSafe(Part->GetOwner()), *Part->GetName(), static_cast<int32>(Part->GetCollisionEnabled()),
		       static_cast<int32>(Part->GetCollisionResponseToChannel(Channel)), Skeletal ? Skeletal->Bodies.Num() : -1,
		       *Part->Bounds.BoxExtent.ToCompactString());
	});
}

void UPDUnitsMapTest::LogLinesAtVictim() const
{
	const AActor* const Victim = M_Victim.Get();
	if (not IsValid(Victim) || Cast<ASquadController>(Victim) != nullptr || not M_Unit.IsValid())
	{
		return;
	}
	constexpr float LowestCm = 20.f;
	constexpr float HighestCm = 260.f;
	constexpr float StepCm = 40.f;
	const int32 Owner = PDUnitsMapTestPrivate::GetSeat(PDUnitsMapTestPrivate::Cases[M_Case].Owner);
	const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(Owner);
	const FVector Base = Victim->GetActorLocation();
	const FVector From = GetCentre(M_Unit.Get());
	UPrimitiveComponent* Hull = nullptr;
	Victim->ForEachComponent<UPrimitiveComponent>(false, [&Hull, Channel](UPrimitiveComponent* const Part)
	{
		const bool bCanBeHit = Part->IsQueryCollisionEnabled() && Part->GetCollisionResponseToChannel(Channel) == ECR_Block;
		Hull = bCanBeHit ? Part : Hull;
	});
	FCollisionQueryParams Plain(FName(TEXT("PDTestLine")), false, M_Unit.Get());
	FCollisionQueryParams Masked = Plain;
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Masked, Owner);
	FString Line;
	for (float Height = LowestCm; Height <= HighestCm; Height += StepCm)
	{
		const FVector Start(From.X, From.Y, Base.Z + Height);
		const FVector End = Start + (FVector(Base.X, Base.Y, Start.Z) - Start) * 1.5f;
		FHitResult World;
		FHitResult Mask;
		FHitResult Part;
		GetWorld()->LineTraceSingleByChannel(World, Start, End, Channel, Plain);
		GetWorld()->LineTraceSingleByChannel(Mask, Start, End, Channel, Masked);
		const bool bHitsPart = IsValid(Hull) && Hull->LineTraceComponent(Part, Start, End, Plain);
		Line += FString::Printf(TEXT(" | %.0f: %s %s part=%d"), Height, *GetNameSafe(World.GetComponent()),
		                        *GetNameSafe(Mask.GetComponent()), bHitsPart);
	}
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST LINES victim=%s owner=%d hull=%s at=%s extent=%s physics=%d%s"),
	       *Base.ToCompactString(), Owner, *GetNameSafe(Hull),
	       Hull ? *Hull->Bounds.Origin.ToCompactString() : TEXT("-"),
	       Hull ? *Hull->Bounds.BoxExtent.ToCompactString() : TEXT("-"), Hull && Hull->IsPhysicsStateCreated(), *Line);
}

void UPDUnitsMapTest::LogArmorHit(const FMapTestArmorHitReport& Hit)
{
	const bool bIsOurs = Hit.HitActor.IsValid() && Hit.HitActor.Get() == M_Unit.Get();
	M_NumBounced += bIsOurs && Hit.Verdict == EMapTestArmorHitVerdict::Bounce ? 1 : 0;
	UE_LOG(LogPDUnitsTest, Display,
	       TEXT("PD_UNITS_TEST ARMOR %s plate=%s raw=%.0f effective=%.0f pen=%.0f verdict=%d health %.0f -> %.0f"),
	       *GetNameSafe(Hit.HitActor.Get()), *UEnum::GetValueAsString(Hit.PlateHit), Hit.RawArmor, Hit.EffectiveArmor,
	       Hit.PenAtImpact, static_cast<int32>(Hit.Verdict), Hit.HealthBefore, Hit.HealthAfter);
}

void UPDUnitsMapTest::LogShot(const FMapTestShellLaunchReport& Shot)
{
	const AActor* const Gun = Cast<AActor>(Shot.WeaponOwner.Get());
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST SHOT by %s yaw=%.1f at %.1f s"), *GetNameSafe(Shot.WeaponOwner.Get()),
	       IsValid(Gun) ? Gun->GetActorRotation().Yaw : 0.f, GetPhaseSeconds());
}

void UPDUnitsMapTest::CheckSpacing()
{
	const TArray<AActor*> Pack = GetBodies(M_Unit.Get());
	if (Pack.Num() < 2 || not Pack[0]->IsA<APDCrawler>())
	{
		return;
	}
	float Nearest = TNumericLimits<float>::Max();
	for (int32 One = 0; One < Pack.Num(); ++One)
	{
		for (int32 Other = One + 1; Other < Pack.Num(); ++Other)
		{
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Pack[One]->GetActorLocation(), Pack[Other]->GetActorLocation()));
		}
	}
	// A path point may be moved a little to stay on the navmesh.
	constexpr float LeastShare = 0.75f;
	Check(Nearest >= PDUnitNumbers::Crawler::SpacingCm * LeastShare, TEXT("keeps_apart"),
	      FString::Printf(TEXT("nearest_two=%.0f"), Nearest));
}

void UPDUnitsMapTest::LogLosses()
{
	LogLoss(M_Unit.Get(), TEXT("unit"), M_LastUnitHealth);
	LogLoss(M_Victim.Get(), TEXT("victim"), M_LastVictimHealth);
}

void UPDUnitsMapTest::LogLoss(AActor* const Unit, const TCHAR* const Name, float& InOutLast) const
{
	const float Now = GetHealth(Unit);
	const float Before = InOutLast;
	InOutLast = Now;
	if (Now >= Before || M_Phase != EPDUnitsTestPhase::Attacking)
	{
		return;
	}
	constexpr float NearCm = 3000.f;
	const FVector Centre = GetCentre(Unit);
	FString Shells;
	for (TActorIterator<AProjectile> It(GetWorld()); It; ++It)
	{
		if (not It->IsHidden() && FVector::Dist(It->GetActorLocation(), Centre) < NearCm)
		{
			Shells += FString::Printf(TEXT(" | %s of %s at %s v=%s"), *It->GetName(), *GetNameSafe(It->GetOwner()),
			                          *(It->GetActorLocation() - Centre).ToCompactString(), *It->GetVelocity().ToCompactString());
		}
	}
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST LOSS %s %.0f -> %.0f%s"), Name, Before, Now, *Shells);
}

TArray<AActor*> UPDUnitsMapTest::GetBodies(AActor* const Unit)
{
	TArray<AActor*> Bodies;
	if (not IsValid(Unit))
	{
		return Bodies;
	}
	ASquadController* const Squad = Cast<ASquadController>(Unit);
	if (not IsValid(Squad))
	{
		Bodies.Add(Unit);
		return Bodies;
	}
	for (ASquadUnit* const Soldier : Squad->GetSquadUnitsChecked())
	{
		Bodies.Add(Soldier);
	}
	return Bodies;
}

float UPDUnitsMapTest::GetHealth(AActor* const Unit)
{
	float Sum = 0.f;
	for (AActor* const Body : GetBodies(Unit))
	{
		const UHealthComponent* const Health = Body->FindComponentByClass<UHealthComponent>();
		Sum += IsValid(Health) && Body->IsUnitAlive() ? Health->GetCurrentHealth() : 0.f;
	}
	return Sum;
}

float UPDUnitsMapTest::GetFullHealth(AActor* const Unit)
{
	float Sum = 0.f;
	for (const AActor* const Body : GetBodies(Unit))
	{
		const UHealthComponent* const Health = Body->FindComponentByClass<UHealthComponent>();
		Sum += IsValid(Health) ? Health->GetMaxHealth() : 0.f;
	}
	return Sum;
}

FVector UPDUnitsMapTest::GetCentre(AActor* const Unit)
{
	const TArray<AActor*> Bodies = GetBodies(Unit);
	FVector Sum = FVector::ZeroVector;
	for (const AActor* const Body : Bodies)
	{
		Sum += Body->GetActorLocation();
	}
	return Bodies.IsEmpty() ? FVector::ZeroVector : Sum / Bodies.Num();
}

bool UPDUnitsMapTest::GetIsReady(AActor* const Unit)
{
	ASquadController* const Squad = Cast<ASquadController>(Unit);
	return IsValid(Unit) && (not IsValid(Squad) || Squad->GetIsSquadFullyLoadedAndInitialized());
}

void UPDUnitsMapTest::Kill(AActor* const Unit)
{
	constexpr float MoreThanAnyHealth = 100000.f;
	const FDamageEvent Damage = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	for (AActor* const Body : GetBodies(Unit))
	{
		if (IsValid(Body))
		{
			(void)Body->TakeDamage(MoreThanAnyHealth, Damage, nullptr, nullptr);
		}
	}
}

FVector UPDUnitsMapTest::PutOnGround(const UObject& Context, const FVector& Location)
{
	FVector OnGround = Location;
	(void)GlobalAbilityHelpers::TryFindGroundLocation(&Context, Location, OnGround);
	return OnGround;
}

void UPDUnitsMapTest::Spawn(const uint8 Type, const uint8 Subtype, const int32 Owner, const FVector& Location,
                            const int32 Slot)
{
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FTrainingOption Option(static_cast<EAllUnitType>(Type), Subtype);
	const bool bIsKnown = IsValid(Spawner) && Spawner->GetHasClassForTrainingOption(Option);
	if (not bIsKnown)
	{
		Check(false, TEXT("spawner_knows_it"), Option.GetTrainingName());
		return;
	}
	TWeakObjectPtr<UPDUnitsMapTest> WeakThis(this);
	(void)Spawner->AsyncSpawnOptionAtLocation(Option, PutOnGround(Location), this, Slot,
		[WeakThis](const FTrainingOption&, AActor* const Actor, const int32 Id)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnSpawned(Actor, Id);
			}
		}, FRotator(0.f, 90.f, 0.f), Owner);
}

void UPDUnitsMapTest::OnSpawned(AActor* const Actor, const int32 Slot)
{
	using namespace PDUnitsMapTestPrivate;
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST SPAWNED slot=%d %s"), Slot, *GetNameSafe(Actor));
	if (Slot == UnitSlot)
	{
		M_Unit = Actor;
	}
	else if (Slot == VictimSlot)
	{
		M_Victim = Actor;
	}
	else if (Slot == FriendSlot)
	{
		M_Friend = Actor;
		if (ASquadController* const Squad = Cast<ASquadController>(Actor))
		{
			Squad->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
		}
	}
	else if (M_InCover.IsValidIndex(Slot - FirstCoverSlot))
	{
		M_InCover[Slot - FirstCoverSlot] = Actor;
		if (ASquadController* const Squad = Cast<ASquadController>(Actor))
		{
			// Everybody stays where the cover is.
			Squad->SetAggroStance(ERTSAggroBehaviour::Stance_HoldPosition);
		}
	}
}

// ---- The steps ----

bool UPDUnitsMapTest::StartMatch(UWorld& World)
{
	ACPPController* const Controller = FRTS_Statics::GetRTSController(&World);
	if (not IsValid(Controller))
	{
		return false;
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
	return true;
}

void UPDUnitsMapTest::TickWaitingForStart()
{
	using namespace PDUnitsMapTestPrivate;
	if (not StartMatch(*GetWorld()))
	{
		return;
	}
	M_StartTime = M_StartTime < 0.0 ? GetNow() : M_StartTime;
	if (GetNow() - M_StartTime < StartDelaySeconds)
	{
		return;
	}
	float X = DefaultAnchorX;
	float Y = DefaultAnchorY;
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDUnitsAnchorX="), X);
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDUnitsAnchorY="), Y);
	M_Anchor = PutOnGround(FVector(X, Y, 0.f));
	AddMissingRows(*GetWorld());
	ClearEnemies(*GetWorld());
	FProjectileMapTestHooks::OnArmorHit().AddUObject(this, &UPDUnitsMapTest::LogArmorHit);
	FProjectileMapTestHooks::OnShellLaunched().AddUObject(this, &UPDUnitsMapTest::LogShot);
	M_Case = INDEX_NONE;
	NextCase();
}

void UPDUnitsMapTest::AddMissingRows(UWorld& World)
{
	using namespace PDUnitsMapTestPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	if (not IsValid(Spawner))
	{
		return;
	}
	const auto GetIsMissing = [Spawner](const EAllUnitType Type, const uint8 Subtype)
	{
		return not Spawner->GetHasClassForTrainingOption(FTrainingOption(Type, Subtype));
	};
	const FArrayProperty* const Squads = CastField<FArrayProperty>(
		ARTSAsyncSpawner::StaticClass()->FindPropertyByName(TEXT("SetupGerSquads")));
	const FArrayProperty* const Tanks = CastField<FArrayProperty>(
		ARTSAsyncSpawner::StaticClass()->FindPropertyByName(TEXT("SetupMediumGerVehicles")));
	if (Squads == nullptr || Tanks == nullptr)
	{
		return;
	}
	const auto GetClassAt = [](const TCHAR* const Path)
	{
		return TSoftClassPtr<AActor>(FSoftObjectPath(FString(TEXT("/Game/RTS_Survival/Units/PurpleDeath/")) + Path));
	};
	if (GetIsMissing(EAllUnitType::UNType_Squad, Crawlers))
	{
		Squads->ContainerPtrToValuePtr<TArray<FSquadTrainingOptionSetup>>(Spawner)->Add(
			{ESquadSubtype::Squad_PD_Crawlers, GetClassAt(TEXT("Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C"))});
	}
	if (GetIsMissing(EAllUnitType::UNType_Squad, HuskSquad))
	{
		Squads->ContainerPtrToValuePtr<TArray<FSquadTrainingOptionSetup>>(Spawner)->Add(
			{ESquadSubtype::Squad_PD_HuskSquad, GetClassAt(TEXT("HuskSquad/Squad_PD_HuskSquad.Squad_PD_HuskSquad_C"))});
	}
	TArray<FTankTrainingOptionSetup>& TankRows = *Tanks->ContainerPtrToValuePtr<TArray<FTankTrainingOptionSetup>>(Spawner);
	const TPair<ETankSubtype, const TCHAR*> OurTanks[] = {
		{ETankSubtype::Tank_PD_PurpleSwarm, TEXT("PurpleSwarm/BP_PD_PurpleSwarm.BP_PD_PurpleSwarm_C")},
		{ETankSubtype::Tank_PD_RustSwarm, TEXT("RustSwarm/BP_PD_RustSwarm.BP_PD_RustSwarm_C")},
		{ETankSubtype::Tank_PD_SporeFog, TEXT("SporeFog/BP_PD_SporeFog.BP_PD_SporeFog_C")},
		{ETankSubtype::Tank_PD_Ram, TEXT("Ram/BP_PD_Ram.BP_PD_Ram_C")},
		{ETankSubtype::Tank_PD_QuillWalker, TEXT("QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C")},
		{ETankSubtype::Tank_PD_Latcher, TEXT("Latcher/BP_PD_Latcher.BP_PD_Latcher_C")},
		{ETankSubtype::Tank_PD_Burster, TEXT("Burster/BP_PD_Burster.BP_PD_Burster_C")},
		{ETankSubtype::Tank_PD_MortarBloom, TEXT("MortarBloom/BP_PD_MortarBloom.BP_PD_MortarBloom_C")},
		{ETankSubtype::Tank_PD_HuskTank, TEXT("HuskTank/BP_PD_HuskTank.BP_PD_HuskTank_C")},
		{ETankSubtype::Tank_PD_Carrier, TEXT("Carrier/BP_PD_Carrier.BP_PD_Carrier_C")}};
	for (const TPair<ETankSubtype, const TCHAR*>& Tank : OurTanks)
	{
		if (GetIsMissing(EAllUnitType::UNType_Tank, static_cast<uint8>(Tank.Key)))
		{
			UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST ROWS not in the spawner Blueprint, added for this run: %s"), Tank.Value);
			TankRows.Add({Tank.Key, GetClassAt(Tank.Value)});
		}
	}
	// Builds its map from the rows again.
	static_cast<AActor*>(Spawner)->PostInitializeComponents();
}

void UPDUnitsMapTest::ClearEnemies(UWorld& World)
{
	constexpr int32 Enemy = 2;
	FString Names;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		const URTSComponent* const RTS = It->FindComponentByClass<URTSComponent>();
		// Without its headquarters the enemy has lost and the match ends.
		if (not IsValid(RTS) || RTS->GetOwningPlayer() != Enemy || It->IsA<ANomadicVehicle>())
		{
			continue;
		}
		Names += TEXT(" ") + It->GetName();
		It->Destroy();
	}
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST CLEARED%s"), *Names);
}

bool UPDUnitsMapTest::GetIsUnitStanding() const
{
	constexpr float StandingCms = 10.f;
	for (const AActor* const Body : GetBodies(M_Unit.Get()))
	{
		if (Body->GetVelocity().Size2D() > StandingCms)
		{
			return false;
		}
	}
	return true;
}

void UPDUnitsMapTest::ClearWrecksAndCrews() const
{
	constexpr float NearCm = 8000.f;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const FString Type = It->GetClass()->GetName();
		const bool bIsLeftOver = Type.StartsWith(TEXT("Env_Dest_")) || Type.StartsWith(TEXT("Squad_Ger_TankCrew"));
		if (not bIsLeftOver || FVector::Dist2D(It->GetActorLocation(), M_Anchor) > NearCm)
		{
			continue;
		}
		for (AActor* const Body : GetBodies(*It))
		{
			Body->Destroy();
		}
		It->Destroy();
	}
}

void UPDUnitsMapTest::NextCase()
{
	using namespace PDUnitsMapTestPrivate;
	FString Only;
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDUnitsOnly="), Only);
	do
	{
		++M_Case;
	}
	while (M_Case < NumCases && not Only.IsEmpty() && not FString(Cases[M_Case].Name).Contains(Only));
	if (M_Case < NumCases)
	{
		StartCase();
		return;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("PDUnitsNoCover")))
	{
		Finish();
		return;
	}
	StartCover();
}

void UPDUnitsMapTest::StartCase()
{
	const PDUnitsMapTestPrivate::FCase& Case = PDUnitsMapTestPrivate::Cases[M_Case];
	M_Unit.Reset();
	M_Victim.Reset();
	M_Wall.Reset();
	M_Dying.Reset();
	bM_HasLainDead = false;
	M_BracedDrivingSeconds = 0.f;
	bM_OrderedAttack = false;
	if (M_Friend.IsValid())
	{
		Kill(M_Friend.Get());
		M_Friend.Reset();
	}
	M_Notes = FPDFightNotes();
	EnterPhase(EPDUnitsTestPhase::Spawning);
	Spawn(static_cast<uint8>(Case.Type), Case.Subtype, PDUnitsMapTestPrivate::GetSeat(Case.Owner), M_Anchor, PDUnitsMapTestPrivate::UnitSlot);
}

void UPDUnitsMapTest::TickSpawning()
{
	using namespace PDUnitsMapTestPrivate;
	if (not GetIsReady(M_Unit.Get()))
	{
		if (GetPhaseSeconds() > SpawnTimeoutSeconds)
		{
			Check(false, TEXT("spawned"));
			NextCase();
		}
		return;
	}
	if (GetPhaseSeconds() < SettleSeconds)
	{
		return;
	}
	CheckSpawnedUnit(*M_Unit);
	M_MoveStart = GetCentre(M_Unit.Get());
	M_MoveGoal = PutOnGround(M_MoveStart + Along * MoveDistance);
	ICommands* const Commands = Cast<ICommands>(M_Unit.Get());
	const bool bAccepted = Commands != nullptr
		&& Commands->MoveToLocation(M_MoveGoal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError;
	Check(bAccepted, TEXT("takes_move_order"));
	EnterPhase(EPDUnitsTestPhase::Moving);
}

void UPDUnitsMapTest::CheckSpawnedUnit(AActor& Unit)
{
	const PDUnitsMapTestPrivate::FCase& Case = PDUnitsMapTestPrivate::Cases[M_Case];
	constexpr int32 PackSize = 6;
	const TArray<AActor*> Bodies = GetBodies(&Unit);
	const int32 Expected = Case.Type == EAllUnitType::UNType_Squad ? PackSize : 1;
	Check(Bodies.Num() == Expected, TEXT("number"), FString::Printf(TEXT("%d of %d"), Bodies.Num(), Expected));
	const URTSComponent* const RTS = Unit.FindComponentByClass<URTSComponent>();
	Check(IsValid(RTS) && RTS->GetOwningPlayer() == PDUnitsMapTestPrivate::GetSeat(Case.Owner) && RTS->GetUnitSubType() == Case.Subtype,
	      TEXT("owner_and_type"), IsValid(RTS) ? FString::Printf(TEXT("player=%d subtype=%d"), RTS->GetOwningPlayer(),
	                                                          RTS->GetUnitSubType()) : TEXT("no RTS component"));
	int32 NumSelectable = 0;
	for (const AActor* const Body : Bodies)
	{
		const USelectionComponent* const Selection = Body->FindComponentByClass<USelectionComponent>();
		NumSelectable += IsValid(Selection) && Selection->GetCanBeSelected() ? 1 : 0;
	}
	Check(NumSelectable == Bodies.Num(), TEXT("selectable"), FString::FromInt(NumSelectable));
	M_UnitHealth = GetHealth(&Unit);
	Check(M_UnitHealth > 0.f, TEXT("health"), FString::Printf(TEXT("%.0f"), M_UnitHealth));
}

void UPDUnitsMapTest::KeepBonesMoving() const
{
	const APDVehicle* const Creature = Cast<APDVehicle>(M_Unit.Get());
	const UPDVehicleLegsAnimInstance* const Legs = IsValid(Creature) ? Creature->GetLegs() : nullptr;
	USkeletalMeshComponent* const Mesh = IsValid(Legs) ? Legs->GetSkelMeshComponent() : nullptr;
	if (not IsValid(Mesh) || Creature->GetFootMarkCm() <= 0.f)
	{
		return;
	}
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->SetComponentTickEnabled(true);
}

void UPDUnitsMapTest::CheckFootMarks()
{
	const APDVehicle* const Creature = Cast<APDVehicle>(M_Unit.Get());
	if (not IsValid(Creature))
	{
		return;
	}
	const FPDFootMarks& Marks = Creature->GetFootMarks();
	const FString Details = FString::Printf(TEXT("claws=%d landed=%d"), Marks.GetNumClaws(), Marks.GetNumLanded());
	if (Creature->GetFootMarkCm() <= 0.f)
	{
		Check(Marks.GetNumLanded() == 0, TEXT("leaves_no_foot_marks"), Details);
		return;
	}
	// Where it stood and at least two steps.
	constexpr int32 LeastPerClaw = 3;
	Check(Marks.GetNumClaws() > 0 && Marks.GetNumLanded() >= LeastPerClaw * Marks.GetNumClaws(), TEXT("leaves_foot_marks"), Details);
}

void UPDUnitsMapTest::TickMoving()
{
	using namespace PDUnitsMapTestPrivate;
	if (not M_Unit.IsValid())
	{
		Check(false, TEXT("alive_while_moving"));
		NextCase();
		return;
	}
	KeepBonesMoving();
	const FVector Centre = GetCentre(M_Unit.Get());
	const APDBracedWalker* const Walker = Cast<APDBracedWalker>(M_Unit.Get());
	constexpr float DrivingCms = 150.f;
	const bool bDrivesBraced = IsValid(Walker) && Walker->GetIsBraced() && Walker->GetVelocity().Size2D() > DrivingCms;
	M_BracedDrivingSeconds += bDrivesBraced ? GetWorld()->GetDeltaSeconds() : 0.f;
	const float ToGoal = FVector::Dist2D(Centre, M_MoveGoal);
	if (ToGoal > ArrivedCm && GetPhaseSeconds() < MoveTimeoutSeconds)
	{
		return;
	}
	const float Moved = FVector::Dist2D(Centre, M_MoveStart);
	Check(ToGoal <= ArrivedCm, TEXT("arrives"), FString::Printf(TEXT("to_goal=%.0f moved=%.0f seconds=%.1f mean_cms=%.0f"),
	                                                         ToGoal, Moved, GetPhaseSeconds(), Moved / GetPhaseSeconds()));
	CheckFootMarks();
	if (Cases[M_Case].bRamsWall)
	{
		EnterPhase(EPDUnitsTestPhase::RammingWall);
		return;
	}
	EnterPhase(EPDUnitsTestPhase::SpawningVictim);
	const FCase& Case = Cases[M_Case];
	Spawn(static_cast<uint8>(Case.VictimType), Case.VictimSubtype, GetSeat(3 - Case.Owner), Centre + Across * Case.VictimDistance,
	      VictimSlot);
	if (Case.Subtype == Burster && Case.Type == EAllUnitType::UNType_Tank)
	{
		// Its own soldiers stand in the burst.
		constexpr float BesideVictimCm = 350.f;
		Spawn(static_cast<uint8>(EAllUnitType::UNType_Squad), Jaegers, GetSeat(Case.Owner),
		      Centre + Across * Case.VictimDistance + Along * BesideVictimCm, FriendSlot);
	}
}

void UPDUnitsMapTest::StartWall()
{
	using namespace PDUnitsMapTestPrivate;
	EnterPhase(EPDUnitsTestPhase::RammingWall);
	UClass* const Class = LoadClass<AActor>(nullptr, WallClass);
	UWorld* const World = GetWorld();
	const FVector Centre = GetCentre(M_Unit.Get());
	// The last order left it looking along X, and the face of this wall looks along X too.
	const FVector Road = FVector::ForwardVector;
	if (IsValid(Class) && IsValid(World))
	{
		M_Wall = World->SpawnActor<AActor>(Class, PutOnGround(Centre + Road * WallRunUpCm), FRotator::ZeroRotator);
	}
	M_MoveGoal = PutOnGround(Centre + Road * WallRunUpCm * 2.f);
}

void UPDUnitsMapTest::TickRammingWall()
{
	using namespace PDUnitsMapTestPrivate;
	ICommands* const Commands = Cast<ICommands>(M_Unit.Get());
	// Without a wall yet it still drives and turns for its last order.
	constexpr float StandStillSeconds = 6.f;
	if (not M_Wall.IsValid() && not bM_OrderedAttack && GetPhaseSeconds() < StandStillSeconds)
	{
		return;
	}
	if (not M_Wall.IsValid() && not bM_OrderedAttack && Commands != nullptr)
	{
		StartWall();
	}
	if (Commands == nullptr || not M_Wall.IsValid())
	{
		Check(false, TEXT("wall_test_ready"));
		StartDying();
		return;
	}
	if (GetPhaseSeconds() < SettleSeconds)
	{
		return;
	}
	if (not bM_OrderedAttack)
	{
		bM_OrderedAttack = true;
		(void)Commands->MoveToLocation(M_MoveGoal, true, FRotator::ZeroRotator);
	}
	const FVector Centre = GetCentre(M_Unit.Get());
	const float ToGoal = FVector::Dist2D(Centre, M_MoveGoal);
	if (ToGoal > ArrivedCm && GetPhaseSeconds() < WallTimeoutSeconds)
	{
		return;
	}
	const float Removed = GetRemovedShare(M_Wall.Get());
	Check(ToGoal <= ArrivedCm && Removed > 0.f, TEXT("drives_through_wall"),
	      FString::Printf(TEXT("to_goal=%.0f removed_share=%.3f seconds=%.1f"), ToGoal, Removed, GetPhaseSeconds()));
	M_Wall->Destroy();
	bM_OrderedAttack = false;
	EnterPhase(EPDUnitsTestPhase::SpawningVictim);
	const FCase& Case = Cases[M_Case];
	Spawn(static_cast<uint8>(Case.VictimType), Case.VictimSubtype, GetSeat(3 - Case.Owner), Centre + Across * Case.VictimDistance,
	      VictimSlot);
}

void UPDUnitsMapTest::TickSpawningVictim()
{
	using namespace PDUnitsMapTestPrivate;
	if (not GetIsReady(M_Victim.Get()))
	{
		if (GetPhaseSeconds() > SpawnTimeoutSeconds)
		{
			Check(false, TEXT("victim_spawned"));
			StartDying();
		}
		return;
	}
	constexpr float LastStepsSeconds = 4.f;
	if (not GetIsUnitStanding() && GetPhaseSeconds() < LastStepsSeconds)
	{
		return;
	}
	ICommands* const Commands = Cast<ICommands>(M_Unit.Get());
	if (Commands == nullptr)
	{
		Check(false, TEXT("alive_before_attack"));
		StartDying();
		return;
	}
	ClearWrecksAndCrews();
	// The unit may already have hit it while it came to rest.
	M_VictimHealth = GetFullHealth(M_Victim.Get());
	M_UnitHealth = GetHealth(M_Unit.Get());
	M_LowestUnitHealth = M_UnitHealth;
	CheckSpacing();
	M_Notes.FriendHealth = GetHealth(M_Friend.Get());
	if (ATankMaster* const Vehicle = Cast<ATankMaster>(M_Victim.Get()))
	{
		CheckFooting(*Vehicle);
	}
	const TArray<AActor*> Victims = GetBodies(M_Victim.Get());
	const ECommandQueueError Result = Victims.IsEmpty() ? ECommandQueueError::QueueInactive
		: Commands->AttackActor(Victims[0], true);
	Check(Result == ECommandQueueError::NoError, TEXT("takes_attack_order"), UEnum::GetValueAsString(Result));
	LogVictimParts();
	ICommands* const VictimCommands = Cast<ICommands>(M_Victim.Get());
	const TArray<AActor*> Bodies = GetBodies(M_Unit.Get());
	const bool bVictimStays = M_Unit->IsA<APDBurster>() || M_Unit->IsA<APDMortarBloom>();
	if (VictimCommands != nullptr && not Bodies.IsEmpty() && not bVictimStays)
	{
		// So that it surely shoots back.
		(void)VictimCommands->AttackActor(Bodies[0], true);
	}
	EnterPhase(EPDUnitsTestPhase::Attacking);
}

void UPDUnitsMapTest::TickAttacking()
{
	using namespace PDUnitsMapTestPrivate;
	NoteFight();
	if (GetWatchesEndOfRide())
	{
		return;
	}
	M_LowestUnitHealth = FMath::Min(M_LowestUnitHealth, GetHealth(M_Unit.Get()));
	const float Victim = GetHealth(M_Victim.Get());
	// Long enough for a few hits, so the numbers in the log say something.
	constexpr float FightShare = 0.4f;
	const APDLatcher* const Rider = Cast<APDLatcher>(M_Unit.Get());
	const bool bRides = IsValid(Rider) && Victim > 0.f;
	const bool bBothHurt = not bRides && Victim < M_VictimHealth * FightShare
		&& (M_LowestUnitHealth < M_UnitHealth || Victim <= 0.f);
	const bool bUnitLives = M_Unit.IsValid() && GetHealth(M_Unit.Get()) > 0.f;
	if (not bBothHurt && bUnitLives && GetPhaseSeconds() < AttackTimeoutSeconds)
	{
		return;
	}
	if (M_Unit.IsValid() && M_Unit->IsA<APDBurster>() && not bUnitLives)
	{
		// The game works out area damage beside the game thread, so it comes a few frames after the burst.
		constexpr float AreaDamageSeconds = 0.4f;
		M_Notes.SecondsSinceBurst += GetWorld()->GetDeltaSeconds();
		if (M_Notes.SecondsSinceBurst < AreaDamageSeconds)
		{
			return;
		}
	}
	FinishAttack(Victim < M_VictimHealth);
}

void UPDUnitsMapTest::FinishAttack(const bool bHurt)
{
	Check(bHurt, TEXT("hurts_its_victim"), FString::Printf(TEXT("victim %.0f -> %.0f in %.1f s"), M_VictimHealth,
	                                                    GetHealth(M_Victim.Get()), GetPhaseSeconds()));
	const bool bIsHurt = M_LowestUnitHealth < M_UnitHealth;
	const FString Own = FString::Printf(TEXT("own %.0f -> %.0f bounced=%d"), M_UnitHealth, M_LowestUnitHealth, M_NumBounced);
	M_NumBounced = 0;
	const bool bNobodyShot = M_Unit.IsValid() && (M_Unit->IsA<APDLatcher>() || M_Unit->IsA<APDMortarBloom>());
	if (not bIsHurt && (GetHealth(M_Victim.Get()) <= 0.f || bNobodyShot))
	{
		UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST CHECK NONE %s is_hurt_by_weapons nobody hit it, %s"),
		       PDUnitsMapTestPrivate::Cases[M_Case].Name, *Own);
	}
	else
	{
		Check(bIsHurt, TEXT("is_hurt_by_weapons"), Own);
	}
	CheckNotes();
	if (const APDBracedWalker* const Walker = Cast<APDBracedWalker>(M_Unit.Get()))
	{
		constexpr float NoticesWithinSeconds = 0.3f;
		Check(M_Notes.bWasBraced && M_BracedDrivingSeconds <= NoticesWithinSeconds, TEXT("braces_only_when_standing"),
		      FString::Printf(TEXT("braced=%d drove_braced_seconds=%.2f"), Walker->GetIsBraced(), M_BracedDrivingSeconds));
	}
	StartDying();
}

// ---- What is special about each ----

void UPDUnitsMapTest::NoteFight()
{
	if (not M_Unit.IsValid())
	{
		return;
	}
	if (const APDBracedWalker* const Walker = Cast<APDBracedWalker>(M_Unit.Get()))
	{
		M_Notes.bWasBraced |= Walker->GetIsBraced();
	}
	if (const APDMortarBloom* const Bloom = Cast<APDMortarBloom>(M_Unit.Get()); IsValid(Bloom) && IsValid(Bloom->GetPodTube()))
	{
		M_Notes.NumMarks = Bloom->GetPodTube()->GetNumMarks();
	}
	if (const UPDHuskGrowthComponent* const Growth = M_Unit->FindComponentByClass<UPDHuskGrowthComponent>())
	{
		M_Notes.NumGrowthPieces = Growth->GetNumPieces();
	}
	NoteReach();
	NoteHusks();
	if (APDBurster* const Burster = Cast<APDBurster>(M_Unit.Get()))
	{
		NoteBurster(*Burster);
	}
	if (APDLatcher* const Latcher = Cast<APDLatcher>(M_Unit.Get()))
	{
		PlaceCamera();
		NoteLatcher(*Latcher);
		OrderLatcherOff(*Latcher);
	}
}

void UPDUnitsMapTest::NoteReach()
{
	const bool bStruck = GetHealth(M_Victim.Get()) < M_VictimHealth;
	if (bStruck || not M_Victim.IsValid())
	{
		return;
	}
	const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(
		PDUnitsMapTestPrivate::GetSeat(PDUnitsMapTestPrivate::Cases[M_Case].Owner));
	bool bIsInReach = false;
	for (const AActor* const Body : GetBodies(M_Unit.Get()))
	{
		const PDTrueGap::FStand Stand = PDTrueGap::FindStand(*Body, GetBodies(M_Victim.Get()), Channel);
		M_Notes.bHasToTouch |= Stand.ReachCm > 0.f;
		M_Notes.MostSecondsInReach = PDTrueGap::GetMostSecondsToStrike(*Body);
		bIsInReach |= Stand.GetIsInReach();
	}
	M_Notes.SecondsInReach += bIsInReach ? GetWorld()->GetDeltaSeconds() : 0.f;
}

void UPDUnitsMapTest::NoteHusks()
{
	int32 NumHusks = 0;
	int32 NumWearing = 0;
	for (const AActor* const Body : GetBodies(M_Unit.Get()))
	{
		const APDHuskSoldier* const Husk = Cast<APDHuskSoldier>(Body);
		NumHusks += IsValid(Husk) ? 1 : 0;
		NumWearing += IsValid(Husk) && Husk->GetWearsGrowth() ? 1 : 0;
	}
	M_Notes.NumHuskSoldiers = FMath::Max(M_Notes.NumHuskSoldiers, NumHusks);
	M_Notes.NumWearGrowth = FMath::Max(M_Notes.NumWearGrowth, NumWearing);
}

void UPDUnitsMapTest::NoteBurster(APDBurster& Burster)
{
	using namespace PDUnitsMapTestPrivate;
	M_Notes.SwellSeconds += Burster.GetIsSwelling() && Burster.IsUnitAlive() ? GetWorld()->GetDeltaSeconds() : 0.f;
	const bool bIsToBeShot = FString(Cases[M_Case].Name).Contains(TEXT("Shot"));
	// Somebody is quick enough while it swells.
	constexpr float ShotAfterSeconds = 0.3f;
	if (bIsToBeShot && Burster.IsUnitAlive() && M_Notes.SwellSeconds > ShotAfterSeconds)
	{
		UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST SHOT DOWN after swelling %.2f s"), M_Notes.SwellSeconds);
		Kill(&Burster);
	}
}

bool UPDUnitsMapTest::GetIsFarOutOfView(const AActor& Creature)
{
	const URTSOptimizer* const Optimizer = Creature.FindComponentByClass<URTSOptimizer>();
	return IsValid(Optimizer) && Optimizer->GetCurrentOptimizationDistance() == ERTSOptimizationDistance::OutFOVFar;
}

void UPDUnitsMapTest::PlaceCamera()
{
	APlayerController* const Player = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Player) || not M_Unit.IsValid())
	{
		return;
	}
	if (not M_Camera.IsValid())
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>();
	}
	const FVector Unit = M_Unit->GetActorLocation();
	const bool bIsSeen = PDUnitsMapTestPrivate::Cases[M_Case].Owner == 2;
	const FVector Near(-2000.f, 0.f, 2000.f);
	const FVector Far(-20000.f, 0.f, 3000.f);
	const FVector Eye = Unit + (bIsSeen ? Near : Far);
	const FVector Way = bIsSeen ? Unit - Eye : -FVector::ForwardVector;
	M_Camera->SetActorLocationAndRotation(Eye, Way.Rotation());
	// The game's own camera takes the view back.
	Player->SetViewTarget(M_Camera.Get());
}

void UPDUnitsMapTest::NoteLatcher(const APDLatcher& Latcher)
{
	const bool bLeaps = Latcher.GetLatch() == EPDLatch::Leaping;
	M_Notes.LeapsUnseen += bLeaps && not M_Notes.bWasLeaping && GetIsFarOutOfView(Latcher) ? 1 : 0;
	M_Notes.bWasLeaping = bLeaps;
	const UPDVehicleLegsAnimInstance* const Legs = Latcher.GetLegs();
	const USkeletalMeshComponent* const Mesh = IsValid(Legs) ? Legs->GetSkelMeshComponent() : nullptr;
	M_Notes.bPoseIsGivenBack |= M_Notes.LetGoStep == 1 && Latcher.GetLatch() == EPDLatch::OnGround
		&& GetIsFarOutOfView(Latcher) && IsValid(Mesh) && not Mesh->IsComponentTickEnabled();
	ATankMaster* const Prey = Latcher.GetPrey();
	if (Latcher.GetLatch() != EPDLatch::Riding || not IsValid(Prey))
	{
		return;
	}
	M_Notes.RideSeconds += GetWorld()->GetDeltaSeconds();
	M_Notes.UnseenRideSeconds += GetIsFarOutOfView(Latcher) ? GetWorld()->GetDeltaSeconds() : 0.f;
	M_Notes.bHangsOnVictim |= Latcher.GetAttachParentActor() == Prey && Prey == M_Victim.Get();
	// A shot of somebody of the victim's side, from the side and a little above.
	const int32 Shooter = PDUnitsMapTestPrivate::GetSeat(3 - PDUnitsMapTestPrivate::Cases[M_Case].Owner);
	const FVector Middle = Latcher.GetComponentsBoundingBox().GetCenter();
	const FVector From = Middle + FVector(1500.f, 700.f, 500.f);
	FCollisionQueryParams Line(FName(TEXT("PDTestLine")), false, Prey);
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(Line, Shooter);
	FHitResult Hit;
	const bool bHits = GetWorld()->LineTraceSingleByChannel(Hit, From, Middle + (Middle - From) * 0.2f,
	                                                        FRTSPlayerCollision::GetWeaponTraceChannel(Shooter), Line);
	M_Notes.bCanBeShotOff |= bHits && Hit.GetActor() == &Latcher;
	NoteVictimUnderLatcher(*Prey);
}

void UPDUnitsMapTest::NoteVictimUnderLatcher(ATankMaster& Prey)
{
	if (not M_Notes.bVictimDrives)
	{
		// Its owner still commands it.
		M_Notes.bVictimDrives = true;
		constexpr float DriveCm = 4000.f;
		const FTankData Data = URTSBlueprintFunctionLibrary::BP_GetTankDataOfPlayer(
			Prey.GetRTSComponent()->GetOwningPlayer(), Prey.GetRTSComponent()->GetSubtypeAsTankSubtype(), this);
		constexpr float KmhToCms = 27.78f;
		M_Notes.VictimFreeCms = Data.VehicleMaxSpeedKmh * KmhToCms;
		(void)Prey.MoveToLocation(PutOnGround(Prey.GetActorLocation() + PDUnitsMapTestPrivate::Along * DriveCm), true,
		                          FRotator::ZeroRotator);
	}
	// It may still roll from before.
	constexpr float SlowedAfterSeconds = 1.5f;
	if (M_Notes.RideSeconds > SlowedAfterSeconds)
	{
		M_Notes.VictimCms = FMath::Max(M_Notes.VictimCms, Prey.GetVelocity().Size2D());
	}
}

void UPDUnitsMapTest::OrderLatcherOff(APDLatcher& Latcher)
{
	constexpr float RideFirstSeconds = 4.f;
	constexpr double LookAfterSeconds = 6.0;
	constexpr float WayOffCm = 1500.f;
	if (M_Notes.LetGoStep == 0 && M_Notes.RideSeconds > RideFirstSeconds)
	{
		M_Notes.LetGoStep = 1;
		M_Notes.LetGoTime = GetNow();
		const FVector Goal = PutOnGround(Latcher.GetActorLocation() - PDUnitsMapTestPrivate::Along * WayOffCm);
		(void)Latcher.MoveToLocation(Goal, true, FRotator::ZeroRotator);
		return;
	}
	if (M_Notes.LetGoStep != 1 || GetNow() - M_Notes.LetGoTime < LookAfterSeconds)
	{
		return;
	}
	M_Notes.LetGoStep = 2;
	const float ToVictim = M_Victim.IsValid() ? FVector::Dist2D(Latcher.GetActorLocation(), M_Victim->GetActorLocation()) : -1.f;
	const float Height = Latcher.GetActorLocation().Z - PutOnGround(Latcher.GetActorLocation()).Z;
	constexpr float OnGroundCm = 200.f;
	Check(Latcher.GetLatch() == EPDLatch::OnGround && Latcher.GetIsOnGround() && Latcher.GetAttachParentActor() == nullptr
	      && FMath::Abs(Height) < OnGroundCm, TEXT("lets_go_when_ordered"),
	      FString::Printf(TEXT("latch=%d from_victim=%.0f height=%.0f"), static_cast<int32>(Latcher.GetLatch()), ToVictim, Height));
	if (M_Victim.IsValid())
	{
		(void)Latcher.AttackActor(M_Victim.Get(), true);
	}
}

bool UPDUnitsMapTest::GetWatchesEndOfRide()
{
	const APDLatcher* const Latcher = Cast<APDLatcher>(M_Unit.Get());
	ATankMaster* const Prey = Cast<ATankMaster>(M_Victim.Get());
	if (Latcher == nullptr)
	{
		return false;
	}
	const bool bVictimLives = GetHealth(Prey) > 0.f;
	const bool bIsToBeKilled = PDUnitsMapTestPrivate::Cases[M_Case].Owner == 2 && M_Notes.LetGoStep == 2;
	if (M_Notes.RideEndTime <= 0.0 && bVictimLives && bIsToBeKilled && Latcher->GetLatch() == EPDLatch::Riding)
	{
		M_Notes.bKilledOnVictim = true;
		M_Notes.RideEndTime = GetNow();
		Kill(M_Unit.Get());
		constexpr float DriveCm = 5000.f;
		(void)Prey->MoveToLocation(PutOnGround(Prey->GetActorLocation() - PDUnitsMapTestPrivate::Along * DriveCm), true,
		                           FRotator::ZeroRotator);
	}
	if (M_Notes.RideEndTime <= 0.0 && not bVictimLives)
	{
		M_Notes.RideEndTime = GetNow();
	}
	if (M_Notes.RideEndTime <= 0.0)
	{
		return false;
	}
	if (M_Notes.bKilledOnVictim && bVictimLives)
	{
		M_Notes.VictimCmsAfterRide = FMath::Max(M_Notes.VictimCmsAfterRide, Prey->GetVelocity().Size2D());
	}
	constexpr double LookSeconds = 7.0;
	return GetNow() - M_Notes.RideEndTime < LookSeconds;
}

void UPDUnitsMapTest::CheckEndOfRide()
{
	const APDLatcher* const Latcher = Cast<APDLatcher>(M_Unit.Get());
	const bool bHangs = Latcher != nullptr && Latcher->GetAttachParentActor() != nullptr;
	if (PDUnitsMapTestPrivate::Cases[M_Case].Owner == 2)
	{
		constexpr float Margin = 1.15f;
		const float SlowedCms = M_Notes.VictimFreeCms * PDUnitNumbers::Latcher::PreyTravelMlt * Margin;
		Check(M_Notes.bKilledOnVictim && not bHangs && M_Notes.VictimCmsAfterRide > SlowedCms, TEXT("its_death_frees_the_vehicle"),
		      FString::Printf(TEXT("killed_on_it=%d fastest_after=%.0f slowed=%.0f cm/s"), M_Notes.bKilledOnVictim,
		                      M_Notes.VictimCmsAfterRide, SlowedCms));
		return;
	}
	const bool bLives = Latcher != nullptr && GetHealth(M_Unit.Get()) > 0.f;
	Check(bLives && not bHangs && GetHealth(M_Victim.Get()) <= 0.f && Latcher->GetLatch() == EPDLatch::OnGround
	      && Latcher->GetIsOnGround(), TEXT("outlives_its_victim"),
	      FString::Printf(TEXT("lives=%d hangs=%d"), bLives, bHangs));
}

void UPDUnitsMapTest::CheckNotes()
{
	using namespace PDUnitsMapTestPrivate;
	const uint8 Subtype = Cases[M_Case].Subtype;
	if (M_Notes.bHasToTouch)
	{
		Check(M_Notes.SecondsInReach <= M_Notes.MostSecondsInReach, TEXT("strikes_soon_in_reach"),
		      FString::Printf(TEXT("seconds=%.2f of %.0f"), M_Notes.SecondsInReach, M_Notes.MostSecondsInReach));
	}
	if (M_Notes.NumHuskSoldiers > 0)
	{
		Check(M_Notes.NumWearGrowth == M_Notes.NumHuskSoldiers && PDUnits::GetIsOfGrowth(M_Unit.Get()), TEXT("wears_its_growth"),
		      FString::Printf(TEXT("%d of %d"), M_Notes.NumWearGrowth, M_Notes.NumHuskSoldiers));
	}
	if (Cases[M_Case].Type != EAllUnitType::UNType_Tank)
	{
		return;
	}
	if (Subtype == Latcher)
	{
		CheckLatcherNotes();
	}
	if (Subtype == Burster)
	{
		CheckBursterNotes();
	}
	if (Subtype == MortarBloom)
	{
		Check(M_Notes.NumMarks > 0, TEXT("marks_where_pods_land"), FString::Printf(TEXT("marks=%d"), M_Notes.NumMarks));
	}
	if (Subtype == HuskTank)
	{
		constexpr int32 HullAndTurret = 2;
		Check(M_Notes.NumGrowthPieces == HullAndTurret && PDUnits::GetIsOfGrowth(M_Unit.Get()), TEXT("wears_its_growth"),
		      FString::Printf(TEXT("pieces=%d"), M_Notes.NumGrowthPieces));
	}
}

void UPDUnitsMapTest::CheckLatcherNotes()
{
	Check(M_Notes.bHangsOnVictim, TEXT("rides_its_victim"), FString::Printf(TEXT("seconds=%.1f"), M_Notes.RideSeconds));
	Check(M_Notes.bCanBeShotOff, TEXT("can_be_shot_off"));
	constexpr float DrivesCms = 60.f;
	constexpr float Margin = 1.15f;
	Check(M_Notes.VictimCms > DrivesCms && M_Notes.VictimCms < M_Notes.VictimFreeCms * PDUnitNumbers::Latcher::PreyTravelMlt * Margin,
	      TEXT("victim_drives_but_slower"),
	      FString::Printf(TEXT("fastest=%.0f without=%.0f cm/s"), M_Notes.VictimCms, M_Notes.VictimFreeCms));
	Check(M_Notes.LetGoStep == 2, TEXT("was_ordered_off"));
	CheckEndOfRide();
	const FString Unseen = FString::Printf(TEXT("leaps_unseen=%d unseen_ride=%.1f of %.1f s given_back=%d"), M_Notes.LeapsUnseen,
	                                       M_Notes.UnseenRideSeconds, M_Notes.RideSeconds, M_Notes.bPoseIsGivenBack);
	if (PDUnitsMapTestPrivate::Cases[M_Case].Owner == 1)
	{
		Check(M_Notes.LeapsUnseen > 0 && M_Notes.UnseenRideSeconds > 0.f && M_Notes.bPoseIsGivenBack,
		      TEXT("leaps_where_nobody_looks"), Unseen);
		return;
	}
	Check(M_Notes.LeapsUnseen == 0 && M_Notes.UnseenRideSeconds <= 0.f, TEXT("leaps_before_the_camera"), Unseen);
}

void UPDUnitsMapTest::CheckBursterNotes()
{
	const bool bIsAlive = M_Unit.IsValid() && M_Unit->IsUnitAlive();
	Check(not bIsAlive, TEXT("bursts_once"));
	if (FString(PDUnitsMapTestPrivate::Cases[M_Case].Name).Contains(TEXT("Shot")))
	{
		const float Loss = M_VictimHealth - GetHealth(M_Victim.Get());
		Check(Loss > 0.f && Loss < PDUnitNumbers::Burster::DirectDamage, TEXT("bursts_weaker_when_shot"),
		      FString::Printf(TEXT("loss=%.0f"), Loss));
	}
	else
	{
		constexpr float ToleranceSeconds = 0.35f;
		Check(FMath::Abs(M_Notes.SwellSeconds - PDUnitNumbers::Burster::SwellSeconds) < ToleranceSeconds, TEXT("swells_first"),
		      FString::Printf(TEXT("seconds=%.2f"), M_Notes.SwellSeconds));
	}
	const float FriendNow = GetHealth(M_Friend.Get());
	Check(M_Notes.FriendHealth > 0.f && FriendNow >= M_Notes.FriendHealth, TEXT("own_side_unhurt"),
	      FString::Printf(TEXT("%.0f -> %.0f"), M_Notes.FriendHealth, FriendNow));
}

void UPDUnitsMapTest::CheckFooting(ATankMaster& Vehicle)
{
	const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Vehicle);
	const int32 Viewer = PDUnitsMapTestPrivate::GetSeat(PDUnitsMapTestPrivate::Cases[M_Case].Owner);
	const auto Describe = [&Vehicle, Owner, Viewer]()
	{
		return FString::Printf(TEXT("%d/%d/%d"), RTSFunctionLibrary::RTSGetVisibleToMask(&Vehicle, Owner),
		                       RTSFunctionLibrary::RTSIsVisibleTarget(&Vehicle, Viewer),
		                       RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(&Vehicle, Owner, Viewer));
	};
	const FString Hidden = TEXT("0/0/0");
	const FString Before = Describe();
	Vehicle.SetCanBeDamaged(false);
	const FString Invulnerable = Describe();
	Vehicle.SetFooting(EVehicleFooting::UnderGround);
	const FString Under = Describe();
	Vehicle.SetFooting(EVehicleFooting::OnGround);
	const bool bStaysInvulnerable = not Vehicle.CanBeDamaged();
	Vehicle.SetCanBeDamaged(true);
	Vehicle.SetFooting(EVehicleFooting::UnderGround);
	const FString UnderToo = Describe();
	Vehicle.SetFooting(EVehicleFooting::OnGround);
	Check(Before != Hidden && Invulnerable == Before && Under == Hidden && UnderToo == Hidden && Describe() == Before
	      && bStaysInvulnerable && Vehicle.CanBeDamaged(), TEXT("only_under_ground_is_unseen"),
	      FString::Printf(TEXT("before=%s invulnerable=%s under=%s/%s restored=%d/%d"), *Before, *Invulnerable, *Under, *UnderToo,
	                      bStaysInvulnerable, Vehicle.CanBeDamaged()));
}

void UPDUnitsMapTest::StartDying()
{
	M_Dying.Reset();
	for (AActor* const Body : GetBodies(M_Unit.Get()))
	{
		M_Dying.Add(Body);
	}
	Kill(M_Unit.Get());
	Kill(M_Victim.Get());
	for (const TWeakObjectPtr<AActor>& Body : M_Dying)
	{
		const APDHuskSoldier* const Husk = Cast<APDHuskSoldier>(Body.Get());
		M_Notes.NumHeadsBurst += IsValid(Husk) && Husk->GetHasHeadBurst() ? 1 : 0;
	}
	if (M_Notes.NumHuskSoldiers > 0)
	{
		Check(M_Notes.NumHeadsBurst > 0 && M_Notes.NumHeadsBurst == M_Dying.Num(), TEXT("heads_burst"),
		      FString::Printf(TEXT("%d of %d"), M_Notes.NumHeadsBurst, M_Dying.Num()));
	}
	EnterPhase(EPDUnitsTestPhase::Dying);
}

void UPDUnitsMapTest::TickDying()
{
	using namespace PDUnitsMapTestPrivate;
	int32 NumLeft = 0;
	for (const TWeakObjectPtr<AActor>& Body : M_Dying)
	{
		NumLeft += Body.IsValid() ? 1 : 0;
		const APDVehicle* const Vehicle = Cast<APDVehicle>(Body.Get());
		bM_HasLainDead |= IsValid(Vehicle) && Vehicle->GetIsLyingDead();
	}
	if (NumLeft > 0 && GetPhaseSeconds() < DyingTimeoutSeconds)
	{
		return;
	}
	Check(NumLeft == 0, TEXT("dies_and_is_cleared"), FString::Printf(TEXT("left=%d seconds=%.1f"), NumLeft, GetPhaseSeconds()));
	if (Cases[M_Case].Type == EAllUnitType::UNType_Tank && Cases[M_Case].Subtype != HuskTank)
	{
		Check(bM_HasLainDead, TEXT("lies_dead_first"));
	}
	NextCase();
}

// ---- The cover ----

void UPDUnitsMapTest::StartCover()
{
	using namespace PDUnitsMapTestPrivate;
	EnterPhase(EPDUnitsTestPhase::GrowingCover);
	UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	if (not IsValid(Growth))
	{
		Check(false, TEXT("growth_here"));
		Finish();
		return;
	}
	constexpr float ReachCm = 4000.f;
	constexpr float FrontCms = 400.f;
	Growth->SetDangerous(true);
	Check(Growth->OpenNest(NestId, M_Anchor, ReachCm, FrontCms), TEXT("nest_opens"));
}

void UPDUnitsMapTest::TickGrowingCover()
{
	using namespace PDUnitsMapTestPrivate;
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	constexpr float CircleCm = 2500.f;
	constexpr float GrownShare = 0.7f;
	const float Share = Growth->GetCoveredFraction(M_Anchor, CircleCm);
	if (Share < GrownShare && GetPhaseSeconds() < GrowTimeoutSeconds)
	{
		return;
	}
	Check(Share >= GrownShare, TEXT("cover_grew"), FString::Printf(TEXT("%.2f"), Share));
	M_InCover.SetNum(NumInCover);
	EnterPhase(EPDUnitsTestPhase::StandingInCover);
	constexpr float RingCm = 1900.f;
	const TPair<EAllUnitType, uint8> Units[NumInCover] = {
		{EAllUnitType::UNType_Squad, Crawlers}, {EAllUnitType::UNType_Tank, Ram}, {EAllUnitType::UNType_Tank, QuillWalker},
		{EAllUnitType::UNType_Tank, Latcher}, {EAllUnitType::UNType_Tank, Burster}, {EAllUnitType::UNType_Tank, MortarBloom},
		{EAllUnitType::UNType_Tank, HuskTank}, {EAllUnitType::UNType_Squad, HuskSquad}, {EAllUnitType::UNType_Squad, Jaegers}, {EAllUnitType::UNType_Tank, Luchs}};
	for (int32 Index = 0; Index < NumInCover; ++Index)
	{
		// All of the human player: the rule holds for every owner, and nobody shoots at anybody.
		const FVector Place = M_Anchor + FRotator(0.f, 360.f / NumInCover * Index, 0.f).RotateVector(Across * RingCm);
		Spawn(static_cast<uint8>(Units[Index].Key), Units[Index].Value, 1, Place, FirstCoverSlot + Index);
	}
}

void UPDUnitsMapTest::TickStandingInCover()
{
	using namespace PDUnitsMapTestPrivate;
	const bool bAllThere = not TArrayView<const TWeakObjectPtr<AActor>>(M_InCover).Left(NumCreaturesInCover).ContainsByPredicate(
		[](const TWeakObjectPtr<AActor>& Unit) { return not GetIsReady(Unit.Get()) || GetHealth(Unit.Get()) <= 0.f; });
	if (GetPhaseSeconds() < SettleSeconds || (M_CoverHealth.IsEmpty() && not bAllThere && GetPhaseSeconds() < CoverSeconds))
	{
		return;
	}
	if (M_CoverHealth.IsEmpty())
	{
		M_PhaseStart = GetNow() - SettleSeconds;
		for (const TWeakObjectPtr<AActor>& Unit : M_InCover)
		{
			M_CoverHealth.Add(GetHealth(Unit.Get()));
		}
		return;
	}
	if (GetPhaseSeconds() < CoverSeconds)
	{
		return;
	}
	const UPurpleDeathGrowthSubsystem* const Growth = GetWorld()->GetSubsystem<UPurpleDeathGrowthSubsystem>();
	static const TCHAR* const Names[NumInCover] = {
		TEXT("Crawlers"), TEXT("Ram"), TEXT("QuillWalker"), TEXT("Latcher"), TEXT("Burster"), TEXT("MortarBloom"),
		TEXT("HuskTank"), TEXT("HuskSquad"), TEXT("Jaegers"), TEXT("Luchs")};
	for (int32 Index = 0; Index < NumInCover; ++Index)
	{
		AActor* const Unit = M_InCover[Index].Get();
		const float Now = GetHealth(Unit);
		const bool bUnhurt = IsValid(Unit) && M_CoverHealth[Index] > 0.f && Now >= M_CoverHealth[Index];
		const bool bIsCreature = Index < NumCreaturesInCover;
		const bool bCovered = IsValid(Unit) && Growth->IsCovered(GetCentre(Unit));
		Check(bUnhurt == bIsCreature, bIsCreature ? TEXT("creature_unhurt_in_cover") : TEXT("other_hurt_in_cover"),
		      FString::Printf(TEXT("%s %.0f -> %.0f covered=%d"), Names[Index], M_CoverHealth[Index], Now, bCovered));
	}
	Finish();
}

#else

bool UPDUnitsMapTest::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDUnitsMapTest::Tick(float DeltaTime) {}
TStatId UPDUnitsMapTest::GetStatId() const { return TStatId(); }

#endif
