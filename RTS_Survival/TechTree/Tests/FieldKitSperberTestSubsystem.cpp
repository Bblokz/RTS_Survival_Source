// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitSperberTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/ChildActorComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/SperberNightSight/BehSperberNightSight.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/SperberNightSight/TE_SperberNightSightKit.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFieldKitSperberTest, Log, All);

namespace FieldKitSperberTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_SperberNightSight;
	constexpr int32 TestPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float StartDelaySeconds = 2.f;
	constexpr float UnitsTimeoutSeconds = 40.f;
	constexpr double TechMapTimeoutRealSeconds = 30.0;
	constexpr float LateTankAtSeconds = 1.f;
	constexpr float AfterResearchSeconds = 8.f;
	constexpr float AfterDeathSeconds = 4.f;
	constexpr float TankSpacing = 1400.f;
	// Far enough that the enemy Panther and the player Panthers do not fight before the checks.
	constexpr float EnemyTankDistance = 12000.f;
	constexpr float TruckDistance = 2200.f;
	constexpr float GroundTraceHalfHeight = 200000.f;
	constexpr float KillDamage = 1.0e8f;
	// The lamp must keep world scale 1 on every Panther, also on the Panther II whose turret is scaled ~1.45.
	constexpr float LampScaleTolerance = 0.03f;
	// Lamp forward must stay along the turret forward, before and after a turret turn.
	constexpr float MinForwardAlignment = 0.98f;
	constexpr float TestTurretTurnDegrees = 90.f;
	// The truck's beam starts at the lamp lens, where its existing spotlight sits.
	constexpr float MaxBeamToSpotlightCm = 1.f;
	// The owner's numbers for the Sperber buff (2026-12-15).
	constexpr float ExpectedVisionMultiplier = 1.1f;
	constexpr float ExpectedAccuracyMultiplier = 1.2f;
	constexpr float VisionToleranceCm = 0.5f;
	const TCHAR* const LateTankBaselineLabel = TEXT("PantherG_Enemy");
	const FVector2D DefaultAnchor = FVector2D(16796.f, -15808.f);
	const FName TruckBeamComponentName(TEXT("SearchlightBeam"));
	const FName SearchlightSocketName(TEXT("Beam"));
	const TCHAR* const BeamSlotFragment = TEXT("Beam");
	const TCHAR* const SearchlightTruckClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz7_Flak/"
		"Ger_Vehicle_Sdkfz7Flak_SearchlightTruck.Ger_Vehicle_Sdkfz7Flak_SearchlightTruck_C");

	bool GetHasBeamSlot(const UStaticMesh* Mesh)
	{
		if (not IsValid(Mesh))
		{
			return false;
		}
		for (const FStaticMaterial& Material : Mesh->GetStaticMaterials())
		{
			if (Material.MaterialSlotName.ToString().Contains(BeamSlotFragment))
			{
				return true;
			}
		}
		return false;
	}

	TArray<AActor*> GetTurretActors(const AActor* Vehicle)
	{
		TArray<AActor*> Turrets;
		TArray<UChildActorComponent*> ChildActorComponents;
		Vehicle->GetComponents<UChildActorComponent>(ChildActorComponents);
		for (const UChildActorComponent* ChildActorComponent : ChildActorComponents)
		{
			if (IsValid(ChildActorComponent) && IsValid(ChildActorComponent->GetChildActor()))
			{
				Turrets.Add(ChildActorComponent->GetChildActor());
			}
		}
		return Turrets;
	}
}

bool UFieldKitSperberTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("FieldKitSperberValidate"));
}

TStatId UFieldKitSperberTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitSperberTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitSperberTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitSperberTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitSperberTestPhase::WaitingForUnits:
		TickWaitingForUnits();
		return;
	case EFieldKitSperberTestPhase::WaitingForTechMap:
		TickWaitingForTechMap();
		return;
	case EFieldKitSperberTestPhase::AfterResearch:
		TickAfterResearch();
		return;
	case EFieldKitSperberTestPhase::AfterDeath:
		TickAfterDeath();
		return;
	case EFieldKitSperberTestPhase::Finished:
		return;
	}
}

void UFieldKitSperberTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSFieldKitSperberTest, Display, TEXT("RTS_FIELDKIT_SPERBER CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSFieldKitSperberTest, Error, TEXT("RTS_FIELDKIT_SPERBER CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitSperberTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitSperberTestSubsystem::EnterPhase(const EFieldKitSperberTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitSperberTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSFieldKitSperberTest, Display, TEXT("RTS_FIELDKIT_SPERBER RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitSperberTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitSperberTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitSperberTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = GetNow();
		return;
	}
	if (GetNow() - M_PhaseStartSeconds < StartDelaySeconds)
	{
		return;
	}
	if (not GetGroundAt(DefaultAnchor, M_Anchor))
	{
		M_Anchor = FVector(DefaultAnchor.X, DefaultAnchor.Y, 0.f);
	}
	RequestTank(TEXT("PantherD_Player"), ETankSubtype::Tank_PantherD, TestPlayer, true, M_Anchor);
	RequestTank(TEXT("PantherG_Player"), ETankSubtype::Tank_PantherG, TestPlayer, true,
	            M_Anchor + FVector(0.f, TankSpacing, 0.f));
	RequestTank(TEXT("PantherII_Player"), ETankSubtype::Tank_PantherII, TestPlayer, true,
	            M_Anchor + FVector(0.f, 2.f * TankSpacing, 0.f));
	RequestTank(TEXT("PantherG_Enemy"), ETankSubtype::Tank_PantherG, EnemyPlayer, false,
	            M_Anchor + FVector(-EnemyTankDistance, 0.f, 0.f));
	SpawnSearchlightTruck();
	EnterPhase(EFieldKitSperberTestPhase::WaitingForUnits);
}

void UFieldKitSperberTestSubsystem::RequestTank(const FString& Label, const ETankSubtype Subtype, const int32 Player,
                                                const bool bExpectLamp, const FVector& Location)
{
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	Check(IsValid(Spawner), TEXT("async_spawner_found"), Label);
	if (not IsValid(Spawner))
	{
		return;
	}
	FVector Ground = Location;
	GetGroundAt(FVector2D(Location), Ground);
	const int32 EntryIndex = M_Vehicles.AddDefaulted();
	M_Vehicles[EntryIndex].Label = Label;
	M_Vehicles[EntryIndex].Player = Player;
	M_Vehicles[EntryIndex].bExpectLamp = bExpectLamp;
	TWeakObjectPtr<UFieldKitSperberTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype)), Ground, this, EntryIndex,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnID)
		{
			if (WeakThis.IsValid() && WeakThis->M_Vehicles.IsValidIndex(SpawnID))
			{
				WeakThis->M_Vehicles[SpawnID].Tank = Cast<ATankMaster>(SpawnedActor);
			}
		},
		FRotator::ZeroRotator, Player);
	Check(bRequested, TEXT("spawner_accepted_tank"), Label);
}

void UFieldKitSperberTestSubsystem::SpawnSearchlightTruck()
{
	using namespace FieldKitSperberTestPrivate;
	UWorld* World = GetWorld();
	UClass* TruckClass = LoadClass<AActor>(nullptr, SearchlightTruckClassPath);
	Check(IsValid(TruckClass), TEXT("searchlight_truck_class_loaded"));
	if (not IsValid(World) || not IsValid(TruckClass))
	{
		return;
	}
	FVector Ground = M_Anchor + FVector(TruckDistance, 0.f, 0.f);
	GetGroundAt(FVector2D(Ground), Ground);
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	M_SearchlightTruck = World->SpawnActor<AActor>(TruckClass, Ground, FRotator::ZeroRotator, SpawnParameters);
	Check(M_SearchlightTruck.IsValid(), TEXT("searchlight_truck_spawned"));
}

void UFieldKitSperberTestSubsystem::TickWaitingForUnits()
{
	using namespace FieldKitSperberTestPrivate;
	bool bAllLoaded = true;
	for (const FFieldKitSperberVehicleUnderTest& Entry : M_Vehicles)
	{
		bAllLoaded &= Entry.Tank.IsValid() && not FieldKitSperberTestPrivate::GetTurretActors(Entry.Tank.Get()).IsEmpty();
	}
	if (not bAllLoaded)
	{
		if (GetNow() - M_PhaseStartSeconds >= UnitsTimeoutSeconds)
		{
			Check(false, TEXT("tanks_loaded"));
			Finish();
		}
		return;
	}
	for (FFieldKitSperberVehicleUnderTest& Entry : M_Vehicles)
	{
		CheckVehicleLamp(Entry, false);
		RecordBuffBaseline(Entry);
	}
	CheckSearchlightBeam();
	EnterPhase(EFieldKitSperberTestPhase::WaitingForTechMap);
}

void UFieldKitSperberTestSubsystem::CheckSearchlightBeam()
{
	using namespace FieldKitSperberTestPrivate;
	const AActor* Truck = M_SearchlightTruck.Get();
	if (not IsValid(Truck))
	{
		Check(false, TEXT("searchlight_truck_alive"));
		return;
	}
	const UStaticMeshComponent* Beam = FindComponentOnTurrets(Truck, TruckBeamComponentName);
	Check(IsValid(Beam), TEXT("searchlight_truck_has_beam"));
	if (not IsValid(Beam))
	{
		return;
	}
	const FString MeshName = GetNameSafe(Beam->GetStaticMesh());
	Check(Beam->IsVisible(), TEXT("searchlight_beam_visible"), MeshName);
	Check(GetHasBeamSlot(Beam->GetStaticMesh()), TEXT("searchlight_beam_has_beam_slot"), MeshName);
	Check(Beam->GetCollisionEnabled() == ECollisionEnabled::NoCollision, TEXT("searchlight_beam_no_collision"));
	const USpotLightComponent* Spotlight = Cast<USpotLightComponent>(Beam->GetAttachParent());
	if (not IsValid(Spotlight))
	{
		Check(false, TEXT("searchlight_beam_under_spotlight"), GetNameSafe(Beam->GetAttachParent()));
		return;
	}
	// The embedded turret yaws by its anim BP; the turret graph re-attaches the spotlight to the lamp's socket on the
	// skeletal turret mesh at BeginPlay, and the beam rides along as the spotlight's child.
	const USkinnedMeshComponent* TurretMesh = Cast<USkinnedMeshComponent>(Spotlight->GetAttachParent());
	const FName SocketBone = IsValid(TurretMesh) ? TurretMesh->GetSocketBoneName(Spotlight->GetAttachSocketName())
		                         : NAME_None;
	Check(Spotlight->GetAttachSocketName() == SearchlightSocketName && SocketBone != NAME_None,
	      TEXT("searchlight_rides_turret_socket"), FString::Printf(TEXT("socket=%s bone=%s"),
		      *Spotlight->GetAttachSocketName().ToString(), *SocketBone.ToString()));
	const float Distance = FVector::Dist(Beam->GetComponentLocation(), Spotlight->GetComponentLocation());
	Check(Distance <= MaxBeamToSpotlightCm, TEXT("searchlight_beam_starts_at_lens"),
	      FString::Printf(TEXT("beam_to_spotlight=%.1fcm"), Distance));
	const float Alignment = FVector::DotProduct(Beam->GetForwardVector(), Spotlight->GetForwardVector());
	Check(Alignment >= MinForwardAlignment, TEXT("searchlight_beam_points_like_spotlight"),
	      FString::Printf(TEXT("dot=%.3f"), Alignment));
}

void UFieldKitSperberTestSubsystem::TickWaitingForTechMap()
{
	using namespace FieldKitSperberTestPrivate;
	if (M_TechMapWaitStartRealSeconds < 0.0)
	{
		M_TechMapWaitStartRealSeconds = FPlatformTime::Seconds();
	}
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	const bool bReady = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	if (not bReady && FPlatformTime::Seconds() - M_TechMapWaitStartRealSeconds < TechMapTimeoutRealSeconds)
	{
		return;
	}
	ResearchKit();
	EnterPhase(EFieldKitSperberTestPhase::AfterResearch);
}

void UFieldKitSperberTestSubsystem::ResearchKit()
{
	using namespace FieldKitSperberTestPrivate;
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	// No direct fallback: research must work the way the player researches, or the test fails.
	if (bInControllerMap && IsValid(TechManager))
	{
		TechManager->OnTechResearched(KitTechnology);
	}
}

void UFieldKitSperberTestSubsystem::TickAfterResearch()
{
	using namespace FieldKitSperberTestPrivate;
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if (not bM_RequestedLateTank && Elapsed >= LateTankAtSeconds)
	{
		bM_RequestedLateTank = true;
		const int32 VehicleCountBefore = M_Vehicles.Num();
		RequestTank(TEXT("PantherG_TrainedAfterResearch"), ETankSubtype::Tank_PantherG, TestPlayer, true,
		            M_Anchor + FVector(-TankSpacing, TankSpacing, 0.f));
		if (M_Vehicles.Num() > VehicleCountBefore)
		{
			M_Vehicles.Last().BaselineEntryIndex = M_Vehicles.IndexOfByPredicate(
				[](const FFieldKitSperberVehicleUnderTest& Entry) { return Entry.Label == LateTankBaselineLabel; });
		}
	}
	if (Elapsed < AfterResearchSeconds)
	{
		return;
	}
	for (const FFieldKitSperberVehicleUnderTest& Entry : M_Vehicles)
	{
		CheckVehicleLamp(Entry, true);
		CheckVehicleBuff(Entry);
	}
	CheckSearchlightBeam();
	KillFirstPlayerPanther();
	EnterPhase(EFieldKitSperberTestPhase::AfterDeath);
}

void UFieldKitSperberTestSubsystem::CheckVehicleLamp(const FFieldKitSperberVehicleUnderTest& Entry,
                                                     const bool bAfterResearch)
{
	const ATankMaster* Tank = Entry.Tank.Get();
	Check(IsValid(Tank), TEXT("tank_alive"), Entry.Label);
	if (not IsValid(Tank))
	{
		return;
	}
	UStaticMeshComponent* Lamp = FindLamp(Tank);
	const FString Details = FString::Printf(TEXT("%s class=%s"), *Entry.Label, *Tank->GetClass()->GetName());
	if (not bAfterResearch || not Entry.bExpectLamp)
	{
		Check(not IsValid(Lamp), TEXT("panther_has_no_lamp"), Details);
		return;
	}
	Check(IsValid(Lamp), TEXT("panther_has_lamp"), Details);
	if (not IsValid(Lamp))
	{
		return;
	}
	CheckLampOnTurret(Details, Lamp);
	CheckLampTurnsWithTurret(Details, Lamp);
}

void UFieldKitSperberTestSubsystem::RecordBuffBaseline(FFieldKitSperberVehicleUnderTest& Entry) const
{
	const ATankMaster* Tank = Entry.Tank.Get();
	if (not IsValid(Tank))
	{
		return;
	}
	Entry.VisionRadiusBefore = GetVisionRadius(Tank);
	Entry.AccuracyBefore = GetWeaponAccuracies(Tank);
}

void UFieldKitSperberTestSubsystem::CheckVehicleBuff(const FFieldKitSperberVehicleUnderTest& Entry)
{
	using namespace FieldKitSperberTestPrivate;
	const ATankMaster* Tank = Entry.Tank.Get();
	if (not IsValid(Tank))
	{
		return;
	}
	const FFieldKitSperberVehicleUnderTest& Baseline = M_Vehicles.IsValidIndex(Entry.BaselineEntryIndex)
		                                                    ? M_Vehicles[Entry.BaselineEntryIndex]
		                                                    : Entry;
	const UBehaviourComp* BehaviourComponent = Tank->FindComponentByClass<UBehaviourComp>();
	const bool bHasBuff = IsValid(BehaviourComponent)
		&& IsValid(BehaviourComponent->GetBehaviourByClass(UBehSperberNightSight::StaticClass()));
	const TCHAR* const BuffCheckName = Entry.bExpectLamp
		                                   ? TEXT("panther_has_sperber_buff")
		                                   : TEXT("panther_has_no_sperber_buff");
	Check(bHasBuff == Entry.bExpectLamp, BuffCheckName, Entry.Label);

	const float VisionAfter = GetVisionRadius(Tank);
	const float ExpectedVision = Baseline.VisionRadiusBefore * (Entry.bExpectLamp ? ExpectedVisionMultiplier : 1.f);
	Check(Baseline.VisionRadiusBefore > 0.f && FMath::Abs(VisionAfter - ExpectedVision) <= VisionToleranceCm,
	      Entry.bExpectLamp ? TEXT("vision_plus_10_percent") : TEXT("vision_unchanged"),
	      FString::Printf(TEXT("%s before=%.1f after=%.1f expected=%.1f"), *Entry.Label, Baseline.VisionRadiusBefore,
	                      VisionAfter, ExpectedVision));
	CheckBuffedAccuracy(Entry.Label, Baseline.AccuracyBefore, GetWeaponAccuracies(Tank), Entry.bExpectLamp);
}

void UFieldKitSperberTestSubsystem::CheckBuffedAccuracy(const FString& Details, const TArray<int32>& Before,
                                                        const TArray<int32>& After, const bool bExpectBuff)
{
	using namespace FieldKitSperberTestPrivate;
	Check(not Before.IsEmpty() && Before.Num() == After.Num(), TEXT("weapons_found_for_accuracy"),
	      FString::Printf(TEXT("%s before=%d after=%d"), *Details, Before.Num(), After.Num()));
	if (Before.IsEmpty() || Before.Num() != After.Num())
	{
		return;
	}
	for (int32 WeaponIndex = 0; WeaponIndex < Before.Num(); ++WeaponIndex)
	{
		// The same rounding UBehaviourWeapon uses for integer attributes.
		const float RawBonus = static_cast<float>(Before[WeaponIndex]) * (ExpectedAccuracyMultiplier - 1.f);
		const int32 Bonus = bExpectBuff ? FMath::CeilToInt(RawBonus) : 0;
		const int32 Expected = Before[WeaponIndex] + Bonus;
		Check(After[WeaponIndex] == Expected,
		      bExpectBuff ? TEXT("accuracy_plus_20_percent") : TEXT("accuracy_unchanged"),
		      FString::Printf(TEXT("%s weapon=%d before=%d after=%d expected=%d"), *Details, WeaponIndex,
		                      Before[WeaponIndex], After[WeaponIndex], Expected));
	}
}

float UFieldKitSperberTestSubsystem::GetVisionRadius(const ATankMaster* Tank)
{
	const UFowComp* FowComponent = IsValid(Tank) ? Tank->FindComponentByClass<UFowComp>() : nullptr;
	return IsValid(FowComponent) ? FowComponent->GetVisionRadius() : -1.f;
}

TArray<int32> UFieldKitSperberTestSubsystem::GetWeaponAccuracies(const ATankMaster* Tank)
{
	TArray<int32> Accuracies;
	for (AActor* TurretActor : FieldKitSperberTestPrivate::GetTurretActors(Tank))
	{
		ACPPTurretsMaster* Turret = Cast<ACPPTurretsMaster>(TurretActor);
		if (not IsValid(Turret))
		{
			continue;
		}
		for (const UWeaponState* Weapon : Turret->GetWeapons())
		{
			if (IsValid(Weapon))
			{
				Accuracies.Add(Weapon->GetRawWeaponData().Accuracy);
			}
		}
	}
	return Accuracies;
}

void UFieldKitSperberTestSubsystem::CheckLampOnTurret(const FString& Details, const UStaticMeshComponent* Lamp)
{
	using namespace FieldKitSperberTestPrivate;
	const USceneComponent* TurretMesh = Lamp->GetAttachParent();
	const FString MeshDetails = Details + TEXT(" turret_mesh=") + GetNameSafe(TurretMesh);
	Check(IsValid(TurretMesh) && TurretMesh->GetOwner() == Lamp->GetOwner()
	      && Lamp->GetOwner()->IsA<ACPPTurretsMaster>(), TEXT("lamp_on_turret_mesh"), MeshDetails);
	Check(Lamp->IsVisible(), TEXT("lamp_visible"), MeshDetails);
	Check(GetHasBeamSlot(Lamp->GetStaticMesh()), TEXT("lamp_mesh_has_beam_slot"),
	      Details + TEXT(" mesh=") + GetNameSafe(Lamp->GetStaticMesh()));
	const FVector WorldScale = Lamp->GetComponentScale();
	Check(WorldScale.Equals(FVector::OneVector, LampScaleTolerance), TEXT("lamp_not_stretched"),
	      Details + TEXT(" scale=") + WorldScale.ToString());
	if (not IsValid(TurretMesh))
	{
		return;
	}
	const FBox TurretBox = TurretMesh->Bounds.GetBox();
	const FVector LampLocation = Lamp->GetComponentLocation();
	Check(LampLocation.Z > TurretBox.GetCenter().Z && TurretBox.ExpandBy(50.f).IsInsideOrOn(LampLocation),
	      TEXT("lamp_sits_on_turret_top"), Details + TEXT(" lamp=") + LampLocation.ToString()
	      + TEXT(" turret_box=") + TurretBox.ToString());
}

void UFieldKitSperberTestSubsystem::CheckLampTurnsWithTurret(const FString& Details, UStaticMeshComponent* Lamp)
{
	using namespace FieldKitSperberTestPrivate;
	USceneComponent* TurretMesh = Lamp->GetAttachParent();
	if (not IsValid(TurretMesh))
	{
		return;
	}
	const float AlignmentBefore = FVector::DotProduct(Lamp->GetForwardVector(), TurretMesh->GetForwardVector());
	TurretMesh->AddLocalRotation(FRotator(0.f, TestTurretTurnDegrees, 0.f));
	const float AlignmentAfter = FVector::DotProduct(Lamp->GetForwardVector(), TurretMesh->GetForwardVector());
	TurretMesh->AddLocalRotation(FRotator(0.f, -TestTurretTurnDegrees, 0.f));
	Check(AlignmentBefore >= MinForwardAlignment && AlignmentAfter >= MinForwardAlignment,
	      TEXT("lamp_turns_with_turret"),
	      Details + FString::Printf(TEXT(" dot_before=%.3f dot_after_turn=%.3f"), AlignmentBefore, AlignmentAfter));
}

void UFieldKitSperberTestSubsystem::KillFirstPlayerPanther()
{
	using namespace FieldKitSperberTestPrivate;
	for (const FFieldKitSperberVehicleUnderTest& Entry : M_Vehicles)
	{
		ATankMaster* Tank = Entry.Tank.Get();
		if (Entry.Player != TestPlayer || not IsValid(Tank))
		{
			continue;
		}
		M_KilledTankLamp = FindLamp(Tank);
		Check(M_KilledTankLamp.IsValid(), TEXT("killed_panther_had_lamp"), Entry.Label);
		Tank->TakeDamage(KillDamage, FDamageEvent(), nullptr, nullptr);
		return;
	}
	Check(false, TEXT("player_panther_to_kill"));
}

void UFieldKitSperberTestSubsystem::TickAfterDeath()
{
	using namespace FieldKitSperberTestPrivate;
	if (GetNow() - M_PhaseStartSeconds < AfterDeathSeconds)
	{
		return;
	}
	const UStaticMeshComponent* Lamp = M_KilledTankLamp.Get();
	const bool bGone = not IsValid(Lamp) || not Lamp->IsRegistered() || not Lamp->IsVisible()
		|| not IsValid(Lamp->GetOwner()) || Lamp->GetOwner()->IsHidden();
	Check(bGone, TEXT("lamp_gone_with_dead_panther"),
	      IsValid(Lamp) ? FString::Printf(TEXT("owner=%s visible=%d"), *GetNameSafe(Lamp->GetOwner()),
	                                      Lamp->IsVisible() ? 1 : 0)
	                    : TEXT("lamp destroyed"));
	Finish();
}

UStaticMeshComponent* UFieldKitSperberTestSubsystem::FindLamp(const ATankMaster* Tank)
{
	if (not IsValid(Tank))
	{
		return nullptr;
	}
	for (const AActor* Turret : FieldKitSperberTestPrivate::GetTurretActors(Tank))
	{
		if (UStaticMeshComponent* Lamp = Turret->FindComponentByTag<UStaticMeshComponent>(
			UTE_SperberNightSightKit::LampComponentName))
		{
			return Lamp;
		}
	}
	return nullptr;
}

UStaticMeshComponent* UFieldKitSperberTestSubsystem::FindComponentOnTurrets(const AActor* Vehicle,
                                                                           const FName ComponentName)
{
	for (const AActor* Turret : FieldKitSperberTestPrivate::GetTurretActors(Vehicle))
	{
		TArray<UStaticMeshComponent*> Meshes;
		Turret->GetComponents<UStaticMeshComponent>(Meshes);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->GetName().StartsWith(ComponentName.ToString()))
			{
				return Mesh;
			}
		}
	}
	return nullptr;
}

bool UFieldKitSperberTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitSperberTestPrivate;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Start(Location2D.X, Location2D.Y, GroundTraceHalfHeight);
	const FVector End(Location2D.X, Location2D.Y, -GroundTraceHalfHeight);
	FHitResult GroundHit;
	const FCollisionObjectQueryParams ObjectParams(ECC_WorldStatic);
	if (not World->LineTraceSingleByObjectType(GroundHit, Start, End, ObjectParams))
	{
		return false;
	}
	OutGround = GroundHit.Location;
	return true;
}

#else

bool UFieldKitSperberTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UFieldKitSperberTestSubsystem::Tick(float DeltaTime) {}
TStatId UFieldKitSperberTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitSperberTestSubsystem, STATGROUP_Tickables);
}

#endif
