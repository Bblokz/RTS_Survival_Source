// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinFallTankProbe.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinFallTankProbe, Log, All);

namespace RuinFallTankProbePrivate
{
	constexpr double PlanSeconds = 20.;
	constexpr double OrderSeconds = 6.;
	constexpr double MinuteSeconds = 60.;
	constexpr double LongestSeconds = 420.;
	constexpr double EndSeconds = 5.;
	constexpr int32 MostDuels = 8;
	const TCHAR* const TankClass = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1.Ger_Vehicle_PanzerIV_F1_C");
}

bool URuinFallTankProbe::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	FString Case;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFall="), Case);
	return World != nullptr && World->IsGameWorld() && Case == TEXT("Tank");
}

void URuinFallTankProbe::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	URuinFallSubsystem* const Falls = InWorld.GetSubsystem<URuinFallSubsystem>();
	if (Falls == nullptr || not FRuinTankPictures::GetIsWanted())
	{
		return;
	}
	Falls->OnSectionLoosened.AddWeakLambda(this, [this](const FRuinSectionEvent& Event) { M_Pictures.NoteFall(Event, false, M_Seconds); });
	Falls->OnSectionLanded.AddWeakLambda(this, [this](const FRuinSectionEvent& Event) { M_Pictures.NoteFall(Event, true, M_Seconds); });
}

TStatId URuinFallTankProbe::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URuinFallTankProbe, STATGROUP_Tickables);
}

UWeaponState* URuinFallTankProbe::FindGun(const ATankMaster& Tank)
{
	UWeaponState* Gun = nullptr;
	for (ACPPTurretsMaster* const Turret : Tank.GetTurrets())
	{
		if (not IsValid(Turret))
		{
			continue;
		}
		for (UWeaponState* const Weapon : Turret->GetWeapons())
		{
			const bool bBigger = IsValid(Weapon)
				&& (Gun == nullptr || Weapon->GetRawWeaponData().WeaponCalibre > Gun->GetRawWeaponData().WeaponCalibre);
			Gun = bBigger ? Weapon : Gun;
		}
	}
	return Gun;
}

bool URuinFallTankProbe::FindPlaces(const ADestructableEnvActor& House, const int32 Tanks, TArray<FTransform>& OutPlaces) const
{
	const URuinSectionComponent* const Sections = House.FindComponentByClass<URuinSectionComponent>();
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (Sections == nullptr || not Sections->GetIsUsable() || Navigation == nullptr)
	{
		return false;
	}
	int32 Front = INDEX_NONE;
	for (int32 Section = 0; Section < Sections->GetModel().Num(); ++Section)
	{
		const FRuinSectionRow& Row = Sections->GetRow(Section);
		const bool bFits = Row.bOnGround && Row.Kind == ERuinSectionKind::Facade && not Row.Outward.IsNearlyZero();
		Front = bFits && (Front == INDEX_NONE || Row.WallArea > Sections->GetRow(Front).WallArea) ? Section : Front;
	}
	if (Front == INDEX_NONE)
	{
		return false;
	}
	const FVector Outward = Sections->GetHouseTransform().TransformVectorNoScale(Sections->GetRow(Front).Outward);
	const FVector Wall = Sections->GetWorldBounds(Front).GetCenter();
	const FVector Along = FVector::CrossProduct(FVector::UpVector, Outward);
	double Away = 2200.;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallTankAway="), Away);
	constexpr double Spacing = 550.;
	constexpr double DropCm = 120.;
	for (int32 Index = 0; Index < Tanks; ++Index)
	{
		const FVector Wanted = Wall + Outward * Away + Along * (Index - (Tanks - 1) * 0.5) * Spacing;
		FNavLocation Place;
		if (not Navigation->ProjectPointToNavigation(Wanted, Place, FVector(200., 200., 600.)))
		{
			return false;
		}
		// Nothing else may stand in the line of fire.
		FHitResult Between;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinFallTankProbe), false);
		const bool bMeets = GetWorld()->LineTraceSingleByChannel(Between, Place.Location + FVector(0., 0., 200.), Wall, ECC_Visibility, Query);
		if (bMeets && Between.GetActor() != &House)
		{
			return false;
		}
		OutPlaces.Add(FTransform((-Outward).Rotation(), Place.Location + FVector(0., 0., DropCm)));
	}
	return true;
}

bool URuinFallTankProbe::AddDuel(ADestructableEnvActor& House, const int32 Tanks)
{
	FString ClassPath = RuinFallTankProbePrivate::TankClass;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallTank="), ClassPath);
	UClass* const Class = LoadClass<ATankMaster>(nullptr, *ClassPath);
	TArray<FTransform> Places;
	if (Class == nullptr || not FindPlaces(House, Tanks, Places))
	{
		return false;
	}
	const bool bOldAim = FParse::Param(FCommandLine::Get(), TEXT("RTSRuinFallOldAim")) && M_Duels.Num() % 2 == 1;
	House.FindComponentByClass<URuinSectionComponent>()->SetDoAimPointsFollow(not bOldAim);
	for (const FTransform& Place : Places)
	{
		constexpr uint8 Player = 1;
		ATankMaster* const Tank = Cast<ATankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Class, Place, Player));
		if (Tank == nullptr)
		{
			continue;
		}
		FDuel& Duel = M_Duels.AddDefaulted_GetRef();
		Duel.House = &House;
		Duel.Tank = Tank;
		Duel.bOldAim = bOldAim;
		UE_LOG(LogRuinFallTankProbe, Display, TEXT("RTS_RUINTANK DUEL %s kind=%s aim=%s tank=%s"), *House.GetName(), *House.GetClass()->GetName(),
		       bOldAim ? TEXT("old") : TEXT("new"), *Tank->GetName());
	}
	return true;
}

void URuinFallTankProbe::Plan()
{
	FString Wanted;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallHouse="), Wanted);
	TArray<ADestructableEnvActor*> Houses;
	for (TActorIterator<ADestructableEnvActor> It(GetWorld()); It; ++It)
	{
		if (It->GetClass()->GetName().Contains(Wanted))
		{
			Houses.Add(*It);
		}
	}
	Houses.Sort([](const ADestructableEnvActor& A, const ADestructableEnvActor& B) { return A.GetName() < B.GetName(); });
	int32 Tanks = 1;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallTanks="), Tanks);
	// Several tanks at one house, or one tank at each of several houses.
	const bool bHasPictures = FRuinTankPictures::GetIsWanted();
	const int32 Most = Tanks > 1 || bHasPictures ? 1 : RuinFallTankProbePrivate::MostDuels;
	int32 Skip = 0;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallSkip="), Skip);
	Houses.RemoveAt(0, FMath::Clamp(Skip, 0, Houses.Num()));
	for (ADestructableEnvActor* const House : Houses)
	{
		if (M_Duels.Num() < Most)
		{
			(void)AddDuel(*House, Tanks);
		}
	}
	UE_LOG(LogRuinFallTankProbe, Display, TEXT("RTS_RUINTANK PLAN houses=%d duels=%d"), Houses.Num(), M_Duels.Num());
	if (bHasPictures && not M_Duels.IsEmpty())
	{
		M_Pictures.Start(*GetWorld(), *M_Duels[0].House, *M_Duels[0].Tank);
	}
	SpawnCrowd();
}

void URuinFallTankProbe::SpawnCrowd() const
{
	int32 Wanted = 0;
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallCrowd="), Wanted);
	UClass* const Class = LoadClass<ATankMaster>(nullptr, RuinFallTankProbePrivate::TankClass);
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ATankMaster* const Middle = M_Duels.IsEmpty() ? nullptr : M_Duels[0].Tank.Get();
	if (Wanted <= 0 || Class == nullptr || Navigation == nullptr || Middle == nullptr)
	{
		return;
	}
	constexpr float Radius = 20000.f;
	constexpr double DropCm = 120.;
	constexpr uint8 Player = 1;
	int32 Spawned = 0;
	for (int32 Index = 0; Index < Wanted; ++Index)
	{
		FNavLocation Place;
		if (Navigation->GetRandomPointInNavigableRadius(Middle->GetActorLocation(), Radius, Place))
		{
			const FTransform There(FRotator::ZeroRotator, Place.Location + FVector(0., 0., DropCm));
			Spawned += FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Class, There, Player) != nullptr ? 1 : 0;
		}
	}
	UE_LOG(LogRuinFallTankProbe, Display, TEXT("RTS_RUINTANK CROWD wanted=%d spawned=%d"), Wanted, Spawned);
}

void URuinFallTankProbe::CountShot(FDuel& Duel, const ATankMaster& Tank, const ADestructableEnvActor& House) const
{
	ACPPTurretsMaster* const Turret = Tank.GetTurrets().IsEmpty() ? nullptr : Tank.GetTurrets()[0];
	const URuinSectionComponent* const Sections = House.FindComponentByClass<URuinSectionComponent>();
	if (not IsValid(Turret) || Turret->GetCurrentTargetActor() != &House || Sections == nullptr)
	{
		return;
	}
	const FVector From = Turret->GetActorLocation();
	const FVector Aim = Duel.Aim.GetActiveTargetLocation();
	// A shell flies on behind its aim point.
	constexpr double Behind = 3000.;
	const FVector To = Aim + (Aim - From).GetSafeNormal() * Behind;
	TArray<UStaticMeshComponent*> Meshes;
	Sections->GetVisibleMeshes(Meshes);
	const bool bMeetsWall = Meshes.ContainsByPredicate([&From, &To](UStaticMeshComponent* const Mesh)
	{
		FHitResult Hit;
		return Mesh->LineTraceComponent(Hit, From, To, FCollisionQueryParams(SCENE_QUERY_STAT(RuinFallTankProbe), false));
	});
	const FString AimText = Aim.ToCompactString();
	const bool bFirstMinute = M_Seconds < M_OrderAt + RuinFallTankProbePrivate::MinuteSeconds;
	++Duel.Shots;
	Duel.Gaps += bMeetsWall ? 0 : 1;
	Duel.ShotsFirstMinute += bFirstMinute ? 1 : 0;
	Duel.GapsFirstMinute += bFirstMinute && not bMeetsWall ? 1 : 0;
	UE_LOG(LogRuinFallTankProbe, Display, TEXT("RTS_RUINTANK SHOT %s aim=%s t=%.0f shot=%d gap=%d standing=%.2f from=%s aim_at=%s"), *House.GetName(),
	       Duel.bOldAim ? TEXT("old") : TEXT("new"), M_Seconds - M_OrderAt, Duel.Shots, not bMeetsWall,
	       Sections->GetModel().GetStandingShare(), *From.ToCompactString(), *AimText);
}

int32 URuinFallTankProbe::FindDuelNear(const FVector& Place) const
{
	// A shell of the battle elsewhere is no shell of a duel.
	double Nearest = 1500.;
	int32 Best = INDEX_NONE;
	for (int32 Index = 0; Index < M_Duels.Num(); ++Index)
	{
		const ATankMaster* const Tank = M_Duels[Index].Tank.Get();
		const double Distance = Tank != nullptr ? FVector::Dist(Tank->GetActorLocation(), Place) : Nearest;
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Best = Index;
		}
	}
	return Best;
}

void URuinFallTankProbe::LogShellEnd(const FShell& Shell) const
{
	if (not M_Duels.IsValidIndex(Shell.Duel))
	{
		return;
	}
	const FDuel& Duel = M_Duels[Shell.Duel];
	// A shell stops within one step behind its last place.
	const FVector Step = Shell.Last - Shell.Before;
	constexpr int32 Player = 1;
	FHitResult Hit;
	(void)GetWorld()->LineTraceSingleByChannel(Hit, Shell.Before, Shell.Last + Step * 2., FRTSPlayerCollision::GetWeaponTraceChannel(Player));
	const TCHAR* const What = Hit.GetActor() == nullptr ? TEXT("nothing") : Hit.GetActor() == Duel.House.Get() ? TEXT("house") : TEXT("other");
	const FVector End = Hit.GetActor() != nullptr ? Hit.ImpactPoint : Shell.Last;
	UE_LOG(LogRuinFallTankProbe, Display, TEXT("RTS_RUINTANK SHELL %s aim=%s t=%.0f what=%s meets=%s part=%s at=%s aim_at=%s off=%.0f"),
	       *GetNameSafe(Duel.House.Get()), Duel.bOldAim ? TEXT("old") : TEXT("new"), M_Seconds - M_OrderAt, What, *GetNameSafe(Hit.GetActor()),
	       *GetNameSafe(Hit.GetComponent()), *End.ToCompactString(), *Shell.Aim.ToCompactString(), FVector::Dist(End, Shell.Aim));
}

void URuinFallTankProbe::FollowShells()
{
	for (TActorIterator<AProjectile> It(GetWorld()); It; ++It)
	{
		const FVector Place = It->GetActorLocation();
		const FShell* const Known = M_Shells.Find(*It);
		if (It->IsHidden() && Known == nullptr)
		{
			continue;
		}
		if (It->IsHidden())
		{
			LogShellEnd(*Known);
			M_Shells.Remove(*It);
			continue;
		}
		FShell Now;
		Now.Before = Known != nullptr ? Known->Last : Place;
		Now.Last = Place;
		Now.Duel = Known != nullptr ? Known->Duel : FindDuelNear(Place);
		if (Known != nullptr)
		{
			Now.Aim = Known->Aim;
		}
		else if (M_Duels.IsValidIndex(Now.Duel))
		{
			Now.Aim = M_Duels[Now.Duel].Aim.GetActiveTargetLocation();
		}
		M_Shells.Add(*It, Now);
	}
}

void URuinFallTankProbe::LogEnd(FDuel& Duel, const TCHAR* const Why) const
{
	Duel.bEnded = true;
	ATankMaster* const Tank = Duel.Tank.Get();
	const ACPPTurretsMaster* const Turret = Tank != nullptr && not Tank->GetTurrets().IsEmpty() ? Tank->GetTurrets()[0] : nullptr;
	const AActor* const Target = IsValid(Turret) ? Turret->GetCurrentTargetActor() : nullptr;
	const URuinSectionComponent* const Sections = Duel.House.IsValid() ? Duel.House->FindComponentByClass<URuinSectionComponent>() : nullptr;
	UE_LOG(LogRuinFallTankProbe, Display,
	       TEXT("RTS_RUINTANK END %s aim=%s why=%s minute=%d/%d all=%d/%d down_after=%.0f standing=%.2f tank=%d attacking=%d idle=%d target=%s"),
	       *GetNameSafe(Duel.House.Get()), Duel.bOldAim ? TEXT("old") : TEXT("new"), Why, Duel.GapsFirstMinute, Duel.ShotsFirstMinute,
	       Duel.Gaps, Duel.Shots, Duel.DownAt < 0. ? -1. : Duel.DownAt - M_OrderAt,
	       Sections != nullptr ? Sections->GetModel().GetStandingShare() : 0.f, Tank != nullptr,
	       Tank != nullptr && Tank->GetActiveCommandID() == EAbilityID::IdAttack, Tank != nullptr && Tank->GetIsUnitIdle(), *GetNameSafe(Target));
}

void URuinFallTankProbe::StepDuel(FDuel& Duel)
{
	using namespace RuinFallTankProbePrivate;
	ATankMaster* const Tank = Duel.Tank.Get();
	ADestructableEnvActor* const House = Duel.House.Get();
	if (Duel.bEnded || M_Seconds < M_OrderAt)
	{
		return;
	}
	const bool bIsDown = House == nullptr || not House->IsUnitAlive();
	Duel.DownAt = bIsDown && Duel.DownAt < 0. ? M_Seconds : Duel.DownAt;
	if (Tank == nullptr || M_Seconds > M_OrderAt + LongestSeconds)
	{
		LogEnd(Duel, Tank == nullptr ? TEXT("tank_lost") : TEXT("time"));
		return;
	}
	if (bIsDown)
	{
		if (M_Seconds > Duel.DownAt + EndSeconds)
		{
			LogEnd(Duel, TEXT("down"));
		}
		return;
	}
	const UWeaponState* const Gun = FindGun(*Tank);
	if (not Duel.bOrdered)
	{
		Duel.bOrdered = true;
		Duel.Aim.SetTargetActor(House);
		const bool bTaken = Tank->AttackActor(House, true) == ECommandQueueError::NoError;
		UE_LOG(LogRuinFallTankProbe, Display, TEXT("RTS_RUINTANK ORDER %s taken=%d gun=%s calibre=%.0f"), *House->GetName(), bTaken, *GetNameSafe(Gun != nullptr ? Gun->GetClass() : nullptr),
		       Gun != nullptr ? float(Gun->GetRawWeaponData().WeaponCalibre) : 0.f);
	}
	const int32 Rounds = Gun != nullptr ? Gun->GetCurrentMagCapacity() : 0;
	if (Rounds < Duel.Rounds)
	{
		CountShot(Duel, *Tank, *House);
		M_Pictures.NoteShot();
	}
	Duel.Rounds = Rounds;
}

void URuinFallTankProbe::StepPictures()
{
	if (not FRuinTankPictures::GetIsWanted() || not bM_IsPlanned || M_Duels.IsEmpty())
	{
		return;
	}
	M_Pictures.HoldView(*GetWorld());
	if (M_Seconds < M_OrderAt)
	{
		const bool bWaits = FRuinTankPictures::GetIsWaitingForMaterials();
		M_OrderAt = bWaits ? M_Seconds + RuinFallTankProbePrivate::OrderSeconds : M_OrderAt;
		return;
	}
	M_Pictures.Step(*GetWorld(), M_Seconds);
	if (M_Pictures.GetIsDone(M_Seconds) && not M_Duels[0].bEnded)
	{
		LogEnd(M_Duels[0], TEXT("pictures"));
	}
}

void URuinFallTankProbe::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (UGameplayStatics::IsGamePaused(GetWorld()))
	{
		(void)UGameplayStatics::SetGamePaused(GetWorld(), false);
	}
	M_Seconds += DeltaTime;
	if (not bM_IsPlanned && M_Seconds > RuinFallTankProbePrivate::PlanSeconds)
	{
		bM_IsPlanned = true;
		Plan();
		M_OrderAt = M_Seconds + RuinFallTankProbePrivate::OrderSeconds;
	}
	FollowShells();
	for (FDuel& Duel : M_Duels)
	{
		StepDuel(Duel);
	}
	StepPictures();
	const bool bAllEnded = bM_IsPlanned && not M_Duels.ContainsByPredicate([](const FDuel& Duel) { return not Duel.bEnded; });
	if (bAllEnded)
	{
		UE_LOG(LogRuinFallTankProbe, Display, TEXT("RTS_RUINTANK DONE"));
		FPlatformMisc::RequestExit(false);
	}
}

#else

bool URuinFallTankProbe::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void URuinFallTankProbe::OnWorldBeginPlay(UWorld& InWorld) { Super::OnWorldBeginPlay(InWorld); }
void URuinFallTankProbe::Tick(float DeltaTime) { Super::Tick(DeltaTime); }
TStatId URuinFallTankProbe::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(URuinFallTankProbe, STATGROUP_Tickables); }

#endif
