// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleDeathBlastTestSubsystem.h"

#if RTS_WITH_MAP_TESTS

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSDeathBlastTest, Log, All);

namespace VehicleDeathBlastTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("VehicleDeathBlastTest");
	const TCHAR* const LocationSwitch = TEXT("VehicleDeathBlastTestAt=");
	const TCHAR* const SmallVehicleClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Keubel/"
			"Ger_ArmoredCar_Keubel.Ger_ArmoredCar_Keubel_C");
	const TCHAR* const LargeVehicleClassPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Maus/"
			"Ger_Vehicle_Maus.Ger_Vehicle_Maus_C");
	const TCHAR* const SquadClassPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	// The flat field the vehicle duel bench and the wall gate test use on RTS_ToCopySmall.
	const FVector DefaultArenaLocation(16796.f, -15808.f, 0.f);

	constexpr double HudBuildSeconds = 5.0;
	constexpr float UnitLoadTimeoutSeconds = 40.f;
	constexpr float SpawnLiftCm = 150.f;
	// The two vehicles stand this far apart, so neither blast reaches the other's squads.
	constexpr float VehicleSpacingCm = 6000.f;
	constexpr float SquadSpawnBackCm = 3500.f;
	constexpr float SoldierSpacingCm = 60.f;
	constexpr float CloseBandCm = 100.f;
	// Beyond both reaches by this much.
	constexpr float FarBandMarginCm = 500.f;
	// The mover walks along the Maus' side and is knocked down this long after it set off.
	constexpr float MoverHeadStartSeconds = 0.6f;
	constexpr float MoverWalkCm = 2500.f;
	// A squad stops in formation around its goal, so its centre can be a few metres off.
	constexpr float MoverArrivedCm = 600.f;
	constexpr float MoverTimeoutSeconds = 35.f;
	// The soldier on his last legs: any blast damage kills him.
	constexpr float LastHealth = 1.f;
	constexpr float GroundTraceUpCm = 5000.f;
	constexpr float GroundTraceDownCm = 20000.f;
}

bool UVehicleDeathBlastTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() &&
		FParse::Param(FCommandLine::Get(), VehicleDeathBlastTestPrivate::TestSwitch);
}

TStatId UVehicleDeathBlastTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleDeathBlastTestSubsystem, STATGROUP_Tickables);
}

void UVehicleDeathBlastTestSubsystem::Tick(const float DeltaTime)
{
	using namespace VehicleDeathBlastTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EVehicleDeathBlastTestStep::Done)
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds();
	if (M_StartRealSeconds < 0.0)
	{
		M_StartRealSeconds = RealSeconds;
	}
	if (M_Step != EVehicleDeathBlastTestStep::StartGame)
	{
		KeepGameRunning();
		HoldVehicleFire();
	}
	const float InStep = GetGameSeconds() - M_StepStartSeconds;
	switch (M_Step)
	{
	case EVehicleDeathBlastTestStep::StartGame:
		if (RealSeconds - M_StartRealSeconds >= HudBuildSeconds && TryStartGame())
		{
			KeepGameRunning();
			SpawnUnits();
		}
		return;
	case EVehicleDeathBlastTestStep::WaitUnits:
		{
			bool bAllLoaded = true;
			for (const FBandSquad& Band : M_Squads)
			{
				bAllLoaded &= Band.Squad.IsValid() && Band.Squad->GetIsSquadFullyLoadedAndInitialized();
			}
			for (const FBlastVehicle& Vehicle : M_Vehicles)
			{
				bAllLoaded &= Vehicle.Vehicle.IsValid();
			}
			if (bAllLoaded && InStep > 3.f)
			{
				PlaceSquads();
				return;
			}
			if (InStep > UnitLoadTimeoutSeconds)
			{
				Check(false, TEXT("units_loaded"), TEXT("timeout"));
				Finish(TEXT("units_not_loaded"));
			}
			return;
		}
	case EVehicleDeathBlastTestStep::Detonate:
		if (InStep >= MoverHeadStartSeconds)
		{
			Detonate();
		}
		return;
	case EVehicleDeathBlastTestStep::CheckHits:
		if (InStep >= 0.3f)
		{
			CheckHits();
		}
		return;
	case EVehicleDeathBlastTestStep::CheckRecovered:
		if (InStep >= UBehSquadKnockedDown::GetKnockedDownSeconds() + 1.5f)
		{
			CheckRecovered();
		}
		return;
	case EVehicleDeathBlastTestStep::WaitMover:
		TickMover();
		return;
	case EVehicleDeathBlastTestStep::Done:
		return;
	}
}

bool UVehicleDeathBlastTestSubsystem::TryStartGame() const
{
	ACPPController* const PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(PlayerController))
	{
		return false;
	}
	UPlayerStartGameControl* const StartGameControl = PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	return true;
}

void UVehicleDeathBlastTestSubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		if (UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(VehicleDeathBlastTestPrivate::DifficultyButtonName)))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	ACPPController* const PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
	{
		PlayerController->PauseAndLockGame(false);
		PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void UVehicleDeathBlastTestSubsystem::SpawnUnits()
{
	using namespace VehicleDeathBlastTestPrivate;
	M_Arena = DefaultArenaLocation;
	FString At;
	if (FParse::Value(FCommandLine::Get(), LocationSwitch, At, false))
	{
		FString X, Y;
		if (At.Split(TEXT(","), &X, &Y))
		{
			M_Arena = FVector(FCString::Atof(*X), FCString::Atof(*Y), 0.f);
		}
	}
	float GroundZ = 0.f;
	if (not TryGetGroundZ(M_Arena, GroundZ))
	{
		Finish(TEXT("no_ground"));
		return;
	}
	M_Arena.Z = GroundZ;
	// Player 3 joins player 1's team: nobody fights, and the blast hits own and allied soldiers alike.
	FRTSPlayers::ResetToFreeForAll();
	FRTSPlayers::SetPlayerTeam(3, RTSPlayers::HumanPlayer);

	UClass* const SmallClass = LoadClass<AActor>(nullptr, SmallVehicleClassPath);
	UClass* const LargeClass = LoadClass<AActor>(nullptr, LargeVehicleClassPath);
	UClass* const SquadClass = LoadClass<AActor>(nullptr, SquadClassPath);
	if (not IsValid(SmallClass) || not IsValid(LargeClass) || not IsValid(SquadClass))
	{
		Finish(TEXT("classes_not_found"));
		return;
	}
	M_Vehicles.SetNum(2);
	M_Vehicles[0].Label = TEXT("kubelwagen");
	M_Vehicles[0].Location = M_Arena;
	M_Vehicles[1].Label = TEXT("maus");
	M_Vehicles[1].Location = M_Arena + FVector(0.f, VehicleSpacingCm, 0.f);
	UClass* const VehicleClasses[] = {SmallClass, LargeClass};
	for (int32 Index = 0; Index < M_Vehicles.Num(); ++Index)
	{
		FBlastVehicle& Vehicle = M_Vehicles[Index];
		FVector Spot = Vehicle.Location;
		float SpotGroundZ = Spot.Z;
		(void)TryGetGroundZ(Spot, SpotGroundZ);
		Spot.Z = SpotGroundZ;
		Vehicle.Vehicle = Cast<ATankMaster>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), VehicleClasses[Index], FTransform(FRotator::ZeroRotator, Spot + FVector(0.f, 0.f, SpawnLiftCm)),
			RTSPlayers::HumanPlayer));
	}

	// Kubelwagen squads stand on its -Y side, Maus squads on its +Y side; the mover walks along the Maus' -Y side.
	M_Squads = {
		{TEXT("kubel_close"), 0, 1, CloseBandCm, -1.f},
		{TEXT("kubel_between"), 0, 1, 0.f, -1.f},
		{TEXT("kubel_far"), 0, 1, 0.f, -1.f},
		{TEXT("maus_close"), 1, 3, CloseBandCm, 1.f},
		{TEXT("maus_between"), 1, 3, 0.f, 1.f},
		{TEXT("maus_far"), 1, 3, 0.f, 1.f},
		{TEXT("maus_mover"), 1, 1, CloseBandCm, -1.f, true},
	};
	for (int32 Index = 0; Index < M_Squads.Num(); ++Index)
	{
		FBandSquad& Band = M_Squads[Index];
		const FVector Spawn = M_Arena + FVector(-SquadSpawnBackCm, Index * 500.f, SpawnLiftCm);
		Band.Squad = Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), SquadClass, FTransform(Spawn), Band.Player));
	}
	UE_LOG(LogRTSDeathBlastTest, Display, TEXT("RTS_DEATH_BLAST_TEST spawned arena=%s"), *M_Arena.ToCompactString());
	M_Step = EVehicleDeathBlastTestStep::WaitUnits;
	M_StepStartSeconds = GetGameSeconds();
}

void UVehicleDeathBlastTestSubsystem::PlaceSquads()
{
	using namespace VehicleDeathBlastTestPrivate;
	for (FBlastVehicle& Vehicle : M_Vehicles)
	{
		Vehicle.Footprint = FVehicleDeathBlast::GetHullFootprint(*Vehicle.Vehicle.Get(), Vehicle.YawFrame);
		const FVector Size = Vehicle.Footprint.GetSize();
		// Killed by plain kinetic damage: no cook-off, no fuel explosion.
		Vehicle.Params = FVehicleDeathBlast::MakeParams((Size.X + Size.Y) * 0.5f, false);
		UE_LOG(LogRTSDeathBlastTest, Display, TEXT("RTS_DEATH_BLAST_TEST vehicle %s footprint=%s size_cm=%.0f "
			       "reach_cm=%.0f edge_damage=%.1f"), *Vehicle.Label, *Size.ToCompactString(),
		       Vehicle.Params.VehicleSizeCm, Vehicle.Params.ReachCm, Vehicle.Params.HullEdgeDamage);
	}
	const float SmallReach = M_Vehicles[0].Params.ReachCm;
	const float LargeReach = M_Vehicles[1].Params.ReachCm;
	Check(LargeReach > SmallReach, TEXT("maus_reaches_further"),
	      FString::Printf(TEXT("maus=%.0f kubel=%.0f"), LargeReach, SmallReach));
	Check(M_Vehicles[1].Params.HullEdgeDamage > M_Vehicles[0].Params.HullEdgeDamage, TEXT("maus_hits_harder"),
	      FString::Printf(TEXT("maus=%.1f kubel=%.1f"), M_Vehicles[1].Params.HullEdgeDamage,
	                      M_Vehicles[0].Params.HullEdgeDamage));
	const float BetweenBand = (SmallReach + LargeReach) * 0.5f;
	const float FarBand = FMath::Max(SmallReach, LargeReach) + FarBandMarginCm;

	for (FBandSquad& Band : M_Squads)
	{
		if (Band.Label.EndsWith(TEXT("between")))
		{
			Band.DistanceCm = BetweenBand;
		}
		else if (Band.Label.EndsWith(TEXT("far")))
		{
			Band.DistanceCm = FarBand;
		}
		const FBlastVehicle& Vehicle = M_Vehicles[Band.VehicleIndex];
		Band.bExpectHit = Band.DistanceCm <= Vehicle.Params.ReachCm;
		const float EdgeY = Band.Side > 0.f ? Vehicle.Footprint.Max.Y : Vehicle.Footprint.Min.Y;
		const float LocalY = EdgeY + Band.Side * Band.DistanceCm;
		const float CentreX = Vehicle.Footprint.GetCenter().X;
		TArray<ASquadUnit*> Soldiers = Band.Squad->GetSquadUnitsChecked();
		int32 Index = 0;
		for (ASquadUnit* const Soldier : Soldiers)
		{
			if (not IsValid(Soldier))
			{
				continue;
			}
			FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, Band.Player);
			// One file parallel to the hull side, all at the band's distance from the edge.
			const float LocalX = CentreX + (Index - (Soldiers.Num() - 1) * 0.5f) * SoldierSpacingCm;
			FVector Spot = Vehicle.YawFrame.TransformPosition(FVector(LocalX, LocalY, 0.f));
			float GroundZ = Spot.Z;
			(void)TryGetGroundZ(Spot, GroundZ);
			Spot.Z = GroundZ + Soldier->GetSimpleCollisionHalfHeight() + 2.f;
			Soldier->Force_TerminateMovement();
			Soldier->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			Band.Soldiers.Add(Soldier);
			++Index;
		}
		UE_LOG(LogRTSDeathBlastTest, Display, TEXT("RTS_DEATH_BLAST_TEST band %s player=%d soldiers=%d distance_cm=%.0f "
			       "expect_hit=%d"), *Band.Label, Band.Player, Index, Band.DistanceCm, Band.bExpectHit ? 1 : 0);
	}
	for (FBandSquad& Band : M_Squads)
	{
		if (Band.Label == TEXT("maus_close") && Band.Soldiers.Num() > 0)
		{
			M_LastHealthSoldier = Band.Soldiers[0];
		}
		if (not Band.bIsMover)
		{
			continue;
		}
		const FBlastVehicle& Vehicle = M_Vehicles[Band.VehicleIndex];
		Band.MoveGoal = GetSquadCentre(Band) + Vehicle.YawFrame.GetRotation().GetForwardVector() * MoverWalkCm;
		ICommands* const SquadCommands = Cast<ICommands>(Band.Squad.Get());
		const bool bOrdered = SquadCommands != nullptr &&
			SquadCommands->MoveToLocation(Band.MoveGoal, true, FRotator::ZeroRotator) == ECommandQueueError::NoError;
		Check(bOrdered, TEXT("mover_ordered"), Band.MoveGoal.ToCompactString());
	}
	M_Step = EVehicleDeathBlastTestStep::Detonate;
	M_StepStartSeconds = GetGameSeconds();
}

void UVehicleDeathBlastTestSubsystem::HoldVehicleFire() const
{
	for (const FBlastVehicle& BlastVehicle : M_Vehicles)
	{
		ATankMaster* const Vehicle = BlastVehicle.Vehicle.Get();
		if (not IsValid(Vehicle) || not Vehicle->IsUnitAlive())
		{
			continue;
		}
		for (ACPPTurretsMaster* const Turret : Vehicle->GetTurrets())
		{
			if (IsValid(Turret))
			{
				Turret->DisableTurret();
			}
		}
		for (UHullWeaponComponent* const HullWeapon : Vehicle->GetHullWeapons())
		{
			if (IsValid(HullWeapon))
			{
				HullWeapon->DisableHullWeapon();
			}
		}
	}
}

void UVehicleDeathBlastTestSubsystem::Detonate()
{
	using namespace VehicleDeathBlastTestPrivate;
	if (ASquadUnit* const LastHealthSoldier = M_LastHealthSoldier.Get())
	{
		if (UHealthComponent* const Health = LastHealthSoldier->GetHealthComponent())
		{
			Health->SetCurrentHealth(LastHealth);
		}
	}
	for (FBandSquad& Band : M_Squads)
	{
		Band.HealthBefore.Reset();
		for (const TWeakObjectPtr<ASquadUnit>& Soldier : Band.Soldiers)
		{
			const UHealthComponent* const Health = Soldier.IsValid() ? Soldier->GetHealthComponent() : nullptr;
			Band.HealthBefore.Add(IsValid(Health) ? Health->GetCurrentHealth() : 0.f);
		}
	}
	for (const FBlastVehicle& BlastVehicle : M_Vehicles)
	{
		ATankMaster* const Vehicle = BlastVehicle.Vehicle.Get();
		const UHealthComponent* const Health = IsValid(Vehicle) ? Vehicle->GetHealthComponent() : nullptr;
		if (not IsValid(Health))
		{
			Check(false, TEXT("vehicle_alive_before_blast"), BlastVehicle.Label);
			continue;
		}
		FDamageEvent KillEvent;
		KillEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(ERTSDamageType::Kinetic);
		Vehicle->TakeDamage(Health->GetMaxHealth() * 10.f, KillEvent, nullptr, nullptr);
		Check(not Vehicle->IsUnitAlive(), TEXT("vehicle_destroyed"), BlastVehicle.Label);
	}
	M_Step = EVehicleDeathBlastTestStep::CheckHits;
	M_StepStartSeconds = GetGameSeconds();
}

void UVehicleDeathBlastTestSubsystem::CheckHits()
{
	for (FBandSquad& Band : M_Squads)
	{
		const FVehicleDeathBlastParams& Params = M_Vehicles[Band.VehicleIndex].Params;
		int32 Damaged = 0;
		int32 Killed = 0;
		float MaxLoss = 0.f;
		for (int32 Index = 0; Index < Band.Soldiers.Num(); ++Index)
		{
			ASquadUnit* const Soldier = Band.Soldiers[Index].Get();
			if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
			{
				++Killed;
				continue;
			}
			const float Loss = Band.HealthBefore[Index] - Soldier->GetHealthComponent()->GetCurrentHealth();
			MaxLoss = FMath::Max(MaxLoss, Loss);
			Damaged += Loss > 0.01f ? 1 : 0;
		}
		Band.bWasKnockedDown = Band.Squad.IsValid() && GetIsSquadKnockedDown(*Band.Squad.Get());
		const FString Detail = FString::Printf(TEXT("damaged=%d killed=%d of %d max_loss=%.1f knocked=%d"), Damaged,
		                                       Killed, Band.Soldiers.Num(), MaxLoss, Band.bWasKnockedDown ? 1 : 0);
		if (Band.bExpectHit)
		{
			Check(Damaged + Killed == Band.Soldiers.Num(), Band.Label + TEXT("_all_damaged"), Detail);
			Check(Band.bWasKnockedDown, Band.Label + TEXT("_knocked_down"), Detail);
			// A little damage: never more than the hull-edge damage, with room for armour multipliers.
			Check(MaxLoss <= Params.HullEdgeDamage * 1.5f + 0.1f, Band.Label + TEXT("_little_damage"), Detail);
		}
		else
		{
			Check(Damaged + Killed == 0 && not Band.bWasKnockedDown, Band.Label + TEXT("_untouched"), Detail);
		}
	}
	ASquadUnit* const LastHealthSoldier = M_LastHealthSoldier.Get();
	Check(not IsValid(LastHealthSoldier) || not LastHealthSoldier->IsUnitAlive(), TEXT("last_health_soldier_killed"),
	      IsValid(LastHealthSoldier) ? LastHealthSoldier->GetName() : TEXT("gone"));
	M_Step = EVehicleDeathBlastTestStep::CheckRecovered;
	M_StepStartSeconds = GetGameSeconds();
}

void UVehicleDeathBlastTestSubsystem::CheckRecovered()
{
	for (const FBandSquad& Band : M_Squads)
	{
		if (not Band.bWasKnockedDown || not Band.Squad.IsValid())
		{
			continue;
		}
		int32 StillDown = 0;
		int32 StillProne = 0;
		for (const TWeakObjectPtr<ASquadUnit>& WeakSoldier : Band.Soldiers)
		{
			ASquadUnit* const Soldier = WeakSoldier.Get();
			if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
			{
				continue;
			}
			StillDown += Soldier->GetIsSuppressed() ? 1 : 0;
			const USquadUnitAnimInstance* const AnimInstance = Soldier->GetAnimBP_SquadUnit();
			StillProne += IsValid(AnimInstance) &&
			              AnimInstance->GetIdleAnimationPose() == ESquadIdleAnimationPose::ProneCover
				              ? 1
				              : 0;
		}
		Check(not GetIsSquadKnockedDown(*Band.Squad.Get()) && StillDown == 0 && StillProne == 0,
		      Band.Label + TEXT("_up_again"),
		      FString::Printf(TEXT("knocked=%d suppressed=%d prone=%d"),
		                      GetIsSquadKnockedDown(*Band.Squad.Get()) ? 1 : 0, StillDown, StillProne));
	}
	M_Step = EVehicleDeathBlastTestStep::WaitMover;
	M_StepStartSeconds = GetGameSeconds();
}

void UVehicleDeathBlastTestSubsystem::TickMover()
{
	using namespace VehicleDeathBlastTestPrivate;
	const FBandSquad* Mover = M_Squads.FindByPredicate([](const FBandSquad& Band) { return Band.bIsMover; });
	if (Mover == nullptr || not Mover->Squad.IsValid())
	{
		Check(false, TEXT("mover_finished_move"), TEXT("mover gone"));
		Finish(TEXT("done"));
		return;
	}
	const float Distance = FVector::Dist2D(GetSquadCentre(*Mover), Mover->MoveGoal);
	const bool bArrived = Distance < MoverArrivedCm;
	if (not bArrived && GetGameSeconds() - M_StepStartSeconds < MoverTimeoutSeconds)
	{
		return;
	}
	Check(Mover->bWasKnockedDown, TEXT("mover_was_knocked_down"), TEXT(""));
	Check(bArrived, TEXT("mover_finished_move"), FString::Printf(TEXT("dist=%.0f after_s=%.1f"), Distance,
	                                                              GetGameSeconds() - M_StepStartSeconds));
	Finish(TEXT("done"));
}

FVector UVehicleDeathBlastTestSubsystem::GetSquadCentre(const FBandSquad& Band) const
{
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (const TWeakObjectPtr<ASquadUnit>& Soldier : Band.Soldiers)
	{
		if (Soldier.IsValid() && Soldier->IsUnitAlive())
		{
			Sum += Soldier->GetActorLocation();
			++Count;
		}
	}
	return Count > 0 ? Sum / Count : FVector::ZeroVector;
}

bool UVehicleDeathBlastTestSubsystem::GetIsSquadKnockedDown(const ASquadController& Squad)
{
	const UBehaviourComp* const BehaviourComp = Squad.GetBehaviourComponentOfSquad();
	return IsValid(BehaviourComp) && IsValid(BehaviourComp->GetBehaviourByClass(UBehSquadKnockedDown::StaticClass()));
}

void UVehicleDeathBlastTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	(bCondition ? M_Passed : M_Failed)++;
	UE_LOG(LogRTSDeathBlastTest, Display, TEXT("RTS_DEATH_BLAST_TEST CHECK %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail);
}

void UVehicleDeathBlastTestSubsystem::Finish(const FString& Reason)
{
	M_Step = EVehicleDeathBlastTestStep::Done;
	const bool bPass = M_Failed == 0 && M_Passed > 0;
	UE_LOG(LogRTSDeathBlastTest, Display, TEXT("RTS_DEATH_BLAST_TEST RESULT %s reason=%s passed=%d failed=%d"),
	       bPass ? TEXT("PASS") : TEXT("FAIL"), *Reason, M_Passed, M_Failed);
	FPlatformMisc::RequestExit(false, TEXT("VehicleDeathBlastTest"));
}

bool UVehicleDeathBlastTestSubsystem::TryGetGroundZ(const FVector& Location, float& OutGroundZ) const
{
	using namespace VehicleDeathBlastTestPrivate;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VehicleDeathBlastTestGround), false);
	FHitResult GroundHit;
	const FVector TraceStart(Location.X, Location.Y, Location.Z + GroundTraceUpCm);
	const FVector TraceEnd(Location.X, Location.Y, Location.Z - GroundTraceDownCm);
	if (not GetWorld()->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE,
	                                             QueryParams))
	{
		return false;
	}
	OutGroundZ = GroundHit.ImpactPoint.Z;
	return true;
}

float UVehicleDeathBlastTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

#else

bool UVehicleDeathBlastTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UVehicleDeathBlastTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UVehicleDeathBlastTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleDeathBlastTestSubsystem, STATGROUP_Tickables);
}

#endif
