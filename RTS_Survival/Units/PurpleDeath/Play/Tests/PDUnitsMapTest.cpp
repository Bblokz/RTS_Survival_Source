// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnitsMapTest.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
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
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillWalker.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDReach.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDQuillTurret.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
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
	constexpr uint8 Ram = static_cast<uint8>(ETankSubtype::Tank_PD_Ram);
	constexpr uint8 QuillWalker = static_cast<uint8>(ETankSubtype::Tank_PD_QuillWalker);
	constexpr uint8 Jaegers = static_cast<uint8>(ESquadSubtype::Squad_Ger_JagerTruppKar98k);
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
	constexpr int32 FirstCoverSlot = 10;
	constexpr int32 NumCreaturesInCover = 3;
	constexpr int32 NumInCover = 5;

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
	LogFight();
	LogLosses();
	FollowQuill();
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
	if (const APDQuillWalker* const Walker = Cast<APDQuillWalker>(&Vehicle))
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
	if (IsValid(Gun) && Gun->IsA<APDQuillTurret>())
	{
		M_GunOfQuill = const_cast<AActor*>(Gun);
		M_Quill.Reset();
	}
}

void UPDUnitsMapTest::FollowQuill()
{
	if (M_GunOfQuill.IsValid())
	{
		constexpr float NearMuzzleCm = 1500.f;
		float NearestCm = NearMuzzleCm;
		for (TActorIterator<AProjectile> It(GetWorld()); It; ++It)
		{
			const float Cm = FVector::Dist(It->GetActorLocation(), M_GunOfQuill->GetActorLocation());
			if (Cm < NearestCm && not It->IsHidden())
			{
				NearestCm = Cm;
				M_Quill = *It;
			}
		}
		UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST QUILL gun=%s muzzle=%s victim=%s found=%s"),
		       *M_GunOfQuill->GetActorLocation().ToCompactString(),
		       *Cast<APDQuillTurret>(M_GunOfQuill.Get())->GetQuillDirection().ToCompactString(),
		       *GetCentre(M_Victim.Get()).ToCompactString(), *GetNameSafe(M_Quill.Get()));
		M_GunOfQuill.Reset();
		M_QuillWas = FVector::ZeroVector;
	}
	if (not M_Quill.IsValid() || M_Quill->GetActorLocation().Equals(M_QuillWas, 1.f))
	{
		M_Quill.Reset();
		return;
	}
	M_QuillWas = M_Quill->GetActorLocation();
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST QUILL at %s hidden=%d"), *M_QuillWas.ToCompactString(),
	       M_Quill->IsHidden());
}

void UPDUnitsMapTest::CheckSpacing()
{
	const TArray<AActor*> Pack = GetBodies(M_Unit.Get());
	if (Pack.Num() < 2)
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

FVector UPDUnitsMapTest::PutOnGround(const FVector& Location) const
{
	FVector OnGround = Location;
	(void)GlobalAbilityHelpers::TryFindGroundLocation(this, Location, OnGround);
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

void UPDUnitsMapTest::TickWaitingForStart()
{
	using namespace PDUnitsMapTestPrivate;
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
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDUnitsAnchorX="), X);
	(void)FParse::Value(FCommandLine::Get(), TEXT("PDUnitsAnchorY="), Y);
	M_Anchor = PutOnGround(FVector(X, Y, 0.f));
	AddMissingRows();
	ClearEnemies();
	FProjectileMapTestHooks::OnArmorHit().AddUObject(this, &UPDUnitsMapTest::LogArmorHit);
	FProjectileMapTestHooks::OnShellLaunched().AddUObject(this, &UPDUnitsMapTest::LogShot);
	M_Case = INDEX_NONE;
	NextCase();
}

void UPDUnitsMapTest::AddMissingRows()
{
	using namespace PDUnitsMapTestPrivate;
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const bool bIsMissing = IsValid(Spawner)
		&& not Spawner->GetHasClassForTrainingOption(FTrainingOption(EAllUnitType::UNType_Tank, Ram));
	UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST ROWS %s"),
	       bIsMissing ? TEXT("missing in the spawner Blueprint, added for this run") : TEXT("in the spawner Blueprint"));
	const FArrayProperty* const Squads = CastField<FArrayProperty>(
		ARTSAsyncSpawner::StaticClass()->FindPropertyByName(TEXT("SetupGerSquads")));
	const FArrayProperty* const Tanks = CastField<FArrayProperty>(
		ARTSAsyncSpawner::StaticClass()->FindPropertyByName(TEXT("SetupMediumGerVehicles")));
	if (not bIsMissing || Squads == nullptr || Tanks == nullptr)
	{
		return;
	}
	const auto GetClassAt = [](const TCHAR* const Path)
	{
		return TSoftClassPtr<AActor>(FSoftObjectPath(FString(TEXT("/Game/RTS_Survival/Units/PurpleDeath/")) + Path));
	};
	Squads->ContainerPtrToValuePtr<TArray<FSquadTrainingOptionSetup>>(Spawner)->Add(
		{ESquadSubtype::Squad_PD_Crawlers, GetClassAt(TEXT("Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C"))});
	TArray<FTankTrainingOptionSetup>& TankRows = *Tanks->ContainerPtrToValuePtr<TArray<FTankTrainingOptionSetup>>(Spawner);
	TankRows.Add({ETankSubtype::Tank_PD_Ram, GetClassAt(TEXT("Ram/BP_PD_Ram.BP_PD_Ram_C"))});
	TankRows.Add({ETankSubtype::Tank_PD_QuillWalker, GetClassAt(TEXT("QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C"))});
	// Builds its map from the rows again.
	static_cast<AActor*>(Spawner)->PostInitializeComponents();
}

void UPDUnitsMapTest::ClearEnemies() const
{
	constexpr int32 Enemy = 2;
	FString Names;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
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

void UPDUnitsMapTest::TickMoving()
{
	using namespace PDUnitsMapTestPrivate;
	if (not M_Unit.IsValid())
	{
		Check(false, TEXT("alive_while_moving"));
		NextCase();
		return;
	}
	const FVector Centre = GetCentre(M_Unit.Get());
	const APDQuillWalker* const Walker = Cast<APDQuillWalker>(M_Unit.Get());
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
	if (Cases[M_Case].bRamsWall)
	{
		EnterPhase(EPDUnitsTestPhase::RammingWall);
		return;
	}
	EnterPhase(EPDUnitsTestPhase::SpawningVictim);
	const FCase& Case = Cases[M_Case];
	Spawn(static_cast<uint8>(Case.VictimType), Case.VictimSubtype, GetSeat(3 - Case.Owner), Centre + Across * Case.VictimDistance,
	      VictimSlot);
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
	ICommands* const Commands = Cast<ICommands>(M_Unit.Get());
	if (Commands == nullptr)
	{
		Check(false, TEXT("alive_before_attack"));
		StartDying();
		return;
	}
	M_VictimHealth = GetHealth(M_Victim.Get());
	M_UnitHealth = GetHealth(M_Unit.Get());
	M_LowestUnitHealth = M_UnitHealth;
	CheckSpacing();
	const TArray<AActor*> Victims = GetBodies(M_Victim.Get());
	const ECommandQueueError Result = Victims.IsEmpty() ? ECommandQueueError::QueueInactive
		: Commands->AttackActor(Victims[0], true);
	Check(Result == ECommandQueueError::NoError, TEXT("takes_attack_order"), UEnum::GetValueAsString(Result));
	LogVictimParts();
	ICommands* const VictimCommands = Cast<ICommands>(M_Victim.Get());
	const TArray<AActor*> Bodies = GetBodies(M_Unit.Get());
	if (VictimCommands != nullptr && not Bodies.IsEmpty())
	{
		// So that it surely shoots back.
		(void)VictimCommands->AttackActor(Bodies[0], true);
	}
	EnterPhase(EPDUnitsTestPhase::Attacking);
}

void UPDUnitsMapTest::TickAttacking()
{
	using namespace PDUnitsMapTestPrivate;
	M_LowestUnitHealth = FMath::Min(M_LowestUnitHealth, GetHealth(M_Unit.Get()));
	const float Victim = GetHealth(M_Victim.Get());
	// Long enough for a few hits, so the numbers in the log say something.
	constexpr float FightShare = 0.4f;
	const bool bBothHurt = Victim < M_VictimHealth * FightShare && (M_LowestUnitHealth < M_UnitHealth || Victim <= 0.f);
	if (not bBothHurt && M_Unit.IsValid() && GetHealth(M_Unit.Get()) > 0.f && GetPhaseSeconds() < AttackTimeoutSeconds)
	{
		return;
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
	if (not bIsHurt && GetHealth(M_Victim.Get()) <= 0.f)
	{
		UE_LOG(LogPDUnitsTest, Display, TEXT("PD_UNITS_TEST CHECK NONE %s is_hurt_by_weapons its victim died first, %s"),
		       PDUnitsMapTestPrivate::Cases[M_Case].Name, *Own);
	}
	else
	{
		Check(bIsHurt, TEXT("is_hurt_by_weapons"), Own);
	}
	if (const APDQuillWalker* const Walker = Cast<APDQuillWalker>(M_Unit.Get()))
	{
		constexpr float NoticesWithinSeconds = 0.3f;
		Check(Walker->GetIsBraced() && M_BracedDrivingSeconds <= NoticesWithinSeconds, TEXT("braces_only_when_standing"),
		      FString::Printf(TEXT("braced=%d drove_braced_seconds=%.2f"), Walker->GetIsBraced(), M_BracedDrivingSeconds));
	}
	StartDying();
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
	if (Cases[M_Case].Type == EAllUnitType::UNType_Tank)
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
		{EAllUnitType::UNType_Squad, Jaegers}, {EAllUnitType::UNType_Tank, Luchs}};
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
	if (GetPhaseSeconds() < SettleSeconds)
	{
		return;
	}
	if (M_CoverHealth.IsEmpty())
	{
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
		TEXT("Crawlers"), TEXT("Ram"), TEXT("QuillWalker"), TEXT("Jaegers"), TEXT("Luchs")};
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
