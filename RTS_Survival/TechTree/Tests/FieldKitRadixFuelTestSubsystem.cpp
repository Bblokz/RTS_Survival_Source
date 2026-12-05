// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitRadixFuelTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NavigationSystem.h"
#include "Engine/DamageEvents.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ApplyBehaviourAbilityComponent/BehaviourAbilityTypes/BehaviourAbilityTypes.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/RadixFuelInjectionKit/BehRadixFuelInjection.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/ChassisAnimationBase/ChassisAnimInstance.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRadixFuelTest, Log, All);

namespace FieldKitRadixFuelTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_RadixFuelInjection;
	constexpr EBehaviourAbilityType KitAbility = EBehaviourAbilityType::EngineOverclocking;
	const FString BehaviourClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits/RadixFuel/BP_Beh_RadixFuelInjection.BP_Beh_RadixFuelInjection_C");
	constexpr int32 ExpectedAbilitySlot = 8;
	constexpr float ExpectedCooldownSeconds = 45.f;
	constexpr float CooldownToleranceSeconds = 2.5f;

	constexpr float StartDelaySeconds = 2.f;
	// Past ATankMaster's one-second desired-speed setup, so the recorded base speed is the real one.
	constexpr float BeforeResearchSeconds = 2.5f;
	// Real seconds: the controller fills its tech map after async loads that take wall-clock time.
	constexpr double TechMapTimeoutRealSeconds = 90.0;
	constexpr float AbilitySettleSeconds = 2.5f;
	constexpr float AbilityTimeoutSeconds = 8.f;

	// Stationary timeline, seconds after the activation (the burst and overheat lengths come from the behaviour).
	constexpr float InPhaseCheckDelaySeconds = 1.f;
	constexpr float KillInBurstSeconds = 3.f;
	constexpr float CooldownCheckSeconds = 20.f;

	// Driving timeline.
	constexpr float DriverWarmUpSeconds = 6.f;
	constexpr float BeforeWindowSeconds = 3.f;
	constexpr float BurstWindowStartSeconds = 5.f;
	constexpr float OverheatWindowStartAfterBurstSeconds = 1.5f;
	constexpr float AfterWindowStartSeconds = 1.5f;
	constexpr float AfterWindowLengthSeconds = 3.f;
	constexpr float LaneEndReachedDistance = 2000.f;
	constexpr float MinimumBeforeWindowSampledSeconds = 2.5f;
	constexpr float MinimumBurstWindowSampledSeconds = 8.f;
	constexpr float MinimumOverheatWindowSampledSeconds = 1.2f;
	constexpr float MinimumAfterWindowSampledSeconds = 0.3f;
	constexpr float LaneEdgeMargin = 4000.f;
	constexpr float LaneSpacing = 3500.f;
	constexpr float FallbackLaneHalfLength = 40000.f;

	float GetDistanceToLine2D(const FVector2D& Point, const FVector2D& LineStart, const FVector2D& LineEnd)
	{
		const FVector2D Direction = (LineEnd - LineStart).GetSafeNormal();
		return FMath::Abs(FVector2D::CrossProduct(Direction, Point - LineStart));
	}
	constexpr int32 NavProjectionSteps = 10;
	// Each step moves this share of the lane towards its other end.
	constexpr float NavProjectionStepFraction = 0.04f;
	const FVector NavProjectionExtent = FVector(800.f, 800.f, 5000.f);
	// Real speed ratios against the warmed-up speed; loose because slopes and the throttle controller vary them.
	constexpr float MinimumBurstSpeedRatio = 1.12f;
	constexpr float MaximumOverheatSpeedRatio = 0.8f;
	constexpr float MinimumAfterSpeedRatio = 0.85f;

	constexpr int32 DriftRounds = 5;
	constexpr float OtherSpeedModifier = 1.15f;
	constexpr float SpeedTolerance = 0.5f;
	constexpr float KillDamage = 1000000.f;
	constexpr float GroundTraceHalfHeight = 100000.f;
	constexpr float UnitLift = 100.f;
	constexpr int32 HostsPerRow = 8;
	constexpr float HostSpacing = 900.f;
	constexpr float RowSpacing = 1600.f;
	const FVector2D DefaultAnchor = FVector2D(16796.f, -15808.f);

	void OverrideRTSComponentTemplateOwners(UClass* UnitClass, const uint8 OwningPlayer,
	                                        TArray<TPair<TWeakObjectPtr<UObject>, uint8>>& OutRestore)
	{
		const FByteProperty* OwnerProperty = FindFProperty<FByteProperty>(URTSComponent::StaticClass(), TEXT("OwningPlayer"));
		if (OwnerProperty == nullptr)
		{
			return;
		}
		TArray<UActorComponent*> Templates;
		for (UClass* Class = UnitClass; Class != nullptr; Class = Class->GetSuperClass())
		{
			UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
			if (BlueprintClass == nullptr)
			{
				continue;
			}
			if (BlueprintClass->SimpleConstructionScript != nullptr)
			{
				for (const USCS_Node* Node : BlueprintClass->SimpleConstructionScript->GetAllNodes())
				{
					Templates.Add(Node != nullptr ? Node->ComponentTemplate : nullptr);
				}
			}
			if (UInheritableComponentHandler* Handler = BlueprintClass->GetInheritableComponentHandler(false))
			{
				for (auto RecordIterator = Handler->CreateRecordIterator(); RecordIterator; ++RecordIterator)
				{
					Templates.Add(RecordIterator->ComponentTemplate);
				}
			}
		}
		for (UActorComponent* Template : Templates)
		{
			if (not IsValid(Template) || not Template->IsA<URTSComponent>())
			{
				continue;
			}
			uint8* Value = OwnerProperty->ContainerPtrToValuePtr<uint8>(Template);
			OutRestore.Add({Template, *Value});
			*Value = OwningPlayer;
		}
	}

	void RestoreRTSComponentTemplateOwners(const TArray<TPair<TWeakObjectPtr<UObject>, uint8>>& Restore)
	{
		const FByteProperty* OwnerProperty = FindFProperty<FByteProperty>(URTSComponent::StaticClass(), TEXT("OwningPlayer"));
		for (const TPair<TWeakObjectPtr<UObject>, uint8>& Entry : Restore)
		{
			if (OwnerProperty != nullptr && Entry.Key.IsValid())
			{
				*OwnerProperty->ContainerPtrToValuePtr<uint8>(Entry.Key.Get()) = Entry.Value;
			}
		}
	}

	bool GetIsNearlySpeed(const float Actual, const float Expected)
	{
		return FMath::IsNearlyEqual(Actual, Expected, SpeedTolerance);
	}
}

bool UFieldKitRadixFuelTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("FieldKitRadixFuelValidate"));
}

TStatId UFieldKitRadixFuelTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRadixFuelTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitRadixFuelTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitRadixFuelTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitRadixFuelTestPhase::BeforeResearch:
		TickBeforeResearch();
		return;
	case EFieldKitRadixFuelTestPhase::WaitingForAbility:
		TickWaitingForAbility();
		return;
	case EFieldKitRadixFuelTestPhase::Running:
		TickRunning();
		return;
	case EFieldKitRadixFuelTestPhase::Finished:
		return;
	}
}

void UFieldKitRadixFuelTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSRadixFuelTest, Error, TEXT("RTS_RADIXFUEL_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitRadixFuelTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitRadixFuelTestSubsystem::EnterPhase(const EFieldKitRadixFuelTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitRadixFuelTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitRadixFuelTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitRadixFuelTestSubsystem::InitHostList()
{
	const FString Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/");
	const auto Add = [this, &Root](const TCHAR* Label, const FString& RelativePackage,
	                               const EFieldKitRadixFuelHostRole Role)
	{
		FFieldKitRadixFuelHostUnderTest Host;
		Host.Label = Label;
		Host.ClassPath = Root + RelativePackage + TEXT(".") + FPaths::GetBaseFilename(RelativePackage) + TEXT("_C");
		Host.Role = Role;
		M_Hosts.Add(Host);
	};
	using ERole = EFieldKitRadixFuelHostRole;
	const FString PzII = TEXT("Ger_Light/PanzerII/");
	const FString Puma = TEXT("Ger_ArmoredCar/Puma/");
	const FString PzIII = TEXT("Ger_Medium/PanzerIII/");
	Add(TEXT("PzII_F"), PzII + TEXT("Ger_Vehicle_PanzerII_F"), ERole::Stationary);
	Add(TEXT("PzII_F_RadixiteAutocannon"), PzII + TEXT("Ger_Vehicle_PanzerII_F_RadixiteAutocannon"), ERole::Stationary);
	Add(TEXT("PzII_F_SpacedArmor"), PzII + TEXT("Ger_Vehicle_PanzerII_F_SpacedArmor"), ERole::Stationary);
	Add(TEXT("PzII_F_Strike"), PzII + TEXT("Ger_Vehicle_PanzerII_F_Strike"), ERole::DiesInBurst);
	Add(TEXT("Puma"), Puma + TEXT("Ger_ArmoredCar_Puma"), ERole::Stationary);
	Add(TEXT("Puma_DualBarrel"), Puma + TEXT("Ger_ArmoredCar_Puma_DualBarrel"), ERole::Stationary);
	Add(TEXT("Puma_OverchargedBeam"), Puma + TEXT("Ger_ArmoredCar_Puma_OverchargedBeam"), ERole::DiesInOverheat);
	Add(TEXT("Puma_RadixiteSniper"), Puma + TEXT("Ger_ArmoredCar_Puma_RadixiteSniper"), ERole::Stationary);
	Add(TEXT("FlamePuma"), Puma + TEXT("Ger_ArmoredCar_FlamePuma"), ERole::Stationary);
	Add(TEXT("PzIII_J"), PzIII + TEXT("Ger_Vehicle_PanzerIII_J"), ERole::Stationary);
	Add(TEXT("PzIII_J_Commander"), PzIII + TEXT("Ger_Vehicle_PanzerIII_J_Commander"), ERole::Stationary);
	Add(TEXT("PzIII_J_RadixiteCannon"), PzIII + TEXT("RadixiteCannon/Ger_Vehicle_PanzerIII_J_RadixiteCannon"),
	    ERole::Stationary);
	Add(TEXT("PzIII_J_RocketLauncher"), PzIII + TEXT("RocketLauncher/Ger_Vehicle_PanzerIII_J_RocketLauncher"),
	    ERole::Stationary);
	// The HFire Blueprint carries TankSubtype Tank_PzII_F (copied from the F), so the kit reaches it like every other
	// Pz II F tech. Controls below are vehicles with another subtype.
	Add(TEXT("PzII_HFire"), PzII + TEXT("Ger_Vehicle_PanzerII_HFire"), ERole::Stationary);
	Add(TEXT("Control_Luchs"), TEXT("Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs"), ERole::Control);
	Add(TEXT("Control_PzIII_AA"), PzIII + TEXT("Ger_Vehicle_PanzerIII_AA"), ERole::Control);
	// One driver per family for the real speed.
	Add(TEXT("Driver_PzII_F"), PzII + TEXT("Ger_Vehicle_PanzerII_F"), ERole::Driver);
	Add(TEXT("Driver_Puma"), Puma + TEXT("Ger_ArmoredCar_Puma"), ERole::Driver);
	Add(TEXT("Driver_PzIII_J"), PzIII + TEXT("Ger_Vehicle_PanzerIII_J"), ERole::Driver);
	// Built after the research: the kit must reach new vehicles too.
	Add(TEXT("Puma_BuiltAfterResearch"), Puma + TEXT("Ger_ArmoredCar_Puma"), ERole::Stationary);
	M_Hosts.Last().bSpawnedAfterResearch = true;
}

void UFieldKitRadixFuelTestSubsystem::PlanDriverLanes()
{
	using namespace FieldKitRadixFuelTestPrivate;
	const FBox Bounds = GetLandscapeBounds();
	FVector2D Minimum(M_Anchor.X - FallbackLaneHalfLength, M_Anchor.Y - FallbackLaneHalfLength);
	FVector2D Maximum(M_Anchor.X + FallbackLaneHalfLength, M_Anchor.Y + FallbackLaneHalfLength);
	if (Bounds.IsValid)
	{
		Minimum = FVector2D(Bounds.Min) + FVector2D(LaneEdgeMargin);
		Maximum = FVector2D(Bounds.Max) - FVector2D(LaneEdgeMargin);
	}
	// Lanes run corner to corner (the longest straight on the map, so a Puma at x1.4 still fits the timeline), on the
	// diagonal farther from the stationary hosts, offset sideways from each other.
	const FVector2D Anchor2D(M_Anchor.X, M_Anchor.Y);
	const FVector2D RisingStart = Minimum;
	const FVector2D RisingEnd = Maximum;
	const FVector2D FallingStart(Minimum.X, Maximum.Y);
	const FVector2D FallingEnd(Maximum.X, Minimum.Y);
	const bool bUseRising = GetDistanceToLine2D(Anchor2D, RisingStart, RisingEnd)
		>= GetDistanceToLine2D(Anchor2D, FallingStart, FallingEnd);
	const FVector2D DiagonalStart = bUseRising ? RisingStart : FallingStart;
	const FVector2D DiagonalEnd = bUseRising ? RisingEnd : FallingEnd;
	const FVector2D Along = (DiagonalEnd - DiagonalStart).GetSafeNormal();
	const FVector2D Sideways(-Along.Y, Along.X);
	// Pull the ends in so the sideways offsets stay inside the bounds.
	const FVector2D EndInset = Along * (LaneSpacing * 2.f);
	int32 LaneIndex = 0;
	for (FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (Host.Role != EFieldKitRadixFuelHostRole::Driver)
		{
			continue;
		}
		const FVector2D Offset = Sideways * ((LaneIndex - 1) * LaneSpacing);
		const FVector2D Start = DiagonalStart + EndInset + Offset;
		const FVector2D End = DiagonalEnd - EndInset + Offset;
		FVector GroundStart;
		FVector GroundEnd;
		if (not GetGroundAt(Start, GroundStart))
		{
			GroundStart = FVector(Start, M_Anchor.Z);
		}
		if (not GetGroundAt(End, GroundEnd))
		{
			GroundEnd = FVector(End, M_Anchor.Z);
		}
		const bool bStartOnNavMesh = ProjectLaneEndToNavMesh(GroundStart, GroundEnd, Host.LaneStart);
		const bool bEndOnNavMesh = ProjectLaneEndToNavMesh(GroundEnd, GroundStart, Host.LaneEnd);
		Check(bStartOnNavMesh && bEndOnNavMesh, TEXT("lane_on_navmesh"), Host.Label);
		UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST lane %s from=%s to=%s length_m=%.0f landscape=%d"),
		       *Host.Label, *Host.LaneStart.ToCompactString(), *Host.LaneEnd.ToCompactString(),
		       FVector::Dist2D(Host.LaneStart, Host.LaneEnd) / 100.f, Bounds.IsValid ? 1 : 0);
		++LaneIndex;
	}
}

void UFieldKitRadixFuelTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitRadixFuelTestPrivate;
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
		Check(false, TEXT("found_ground_anchor"), DefaultAnchor.ToString());
		Finish();
		return;
	}
	InitHostList();
	PlanDriverLanes();
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (not M_Hosts[HostIndex].bSpawnedAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host"), M_Hosts[HostIndex].Label);
		}
	}
	UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST START hosts=%d anchor=%s"), M_Hosts.Num(),
	       *M_Anchor.ToCompactString());
	EnterPhase(EFieldKitRadixFuelTestPhase::BeforeResearch);
}

bool UFieldKitRadixFuelTestSubsystem::SpawnHost(FFieldKitRadixFuelHostUnderTest& Host, const int32 SlotIndex)
{
	using namespace FieldKitRadixFuelTestPrivate;
	FTransform SpawnTransform;
	if (Host.Role == EFieldKitRadixFuelHostRole::Driver)
	{
		const FRotator FacingLane = (Host.LaneEnd - Host.LaneStart).GetSafeNormal2D().Rotation();
		SpawnTransform = FTransform(FacingLane, Host.LaneStart + FVector(0.f, 0.f, UnitLift));
	}
	else
	{
		const int32 Row = SlotIndex / HostsPerRow;
		const int32 Column = SlotIndex % HostsPerRow;
		const FVector2D Spot(M_Anchor.X - Row * RowSpacing, M_Anchor.Y + Column * HostSpacing);
		FVector Ground;
		if (not GetGroundAt(Spot, Ground))
		{
			Ground = FVector(Spot.X, Spot.Y, M_Anchor.Z);
		}
		SpawnTransform = FTransform(Ground + FVector(0.f, 0.f, UnitLift));
	}
	Host.Tank = Cast<ATankMaster>(SpawnUnitForPlayer(Host.ClassPath, SpawnTransform, 1));
	return Host.Tank.IsValid();
}

void UFieldKitRadixFuelTestSubsystem::TickBeforeResearch()
{
	using namespace FieldKitRadixFuelTestPrivate;
	KeepHostsAlive();
	if (GetNow() - M_PhaseStartSeconds < BeforeResearchSeconds)
	{
		return;
	}
	if (M_TechMapWaitStartRealSeconds < 0.0)
	{
		M_TechMapWaitStartRealSeconds = FPlatformTime::Seconds();
	}
	const double TechMapWaitRealSeconds = FPlatformTime::Seconds() - M_TechMapWaitStartRealSeconds;
	if (not GetIsKitInControllerTechMap() && TechMapWaitRealSeconds < TechMapTimeoutRealSeconds)
	{
		return;
	}
	UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST research tech_map_wait_real_s=%.1f"),
	       TechMapWaitRealSeconds);
	for (FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (not Host.Tank.IsValid())
		{
			continue;
		}
		Check(GetAbilitySlot(Host.Tank.Get()) == INDEX_NONE, TEXT("no_ability_before_research"), Host.Label);
		Host.BaseDesiredSpeed = GetDesiredSpeed(Host.Tank.Get());
		Host.OriginalExhaust = GetExhaustSystem(Host.Tank.Get());
	}
	LoadBehaviourClass();
	ResearchKit();
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (M_Hosts[HostIndex].bSpawnedAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host_after_research"),
			      M_Hosts[HostIndex].Label);
		}
	}
	EnterPhase(EFieldKitRadixFuelTestPhase::WaitingForAbility);
}

void UFieldKitRadixFuelTestSubsystem::LoadBehaviourClass()
{
	using namespace FieldKitRadixFuelTestPrivate;
	M_BehaviourClass = LoadClass<UBehRadixFuelInjection>(nullptr, *BehaviourClassPath);
	Check(M_BehaviourClass != nullptr, TEXT("behaviour_blueprint_loaded"), BehaviourClassPath);
	const UBehRadixFuelInjection* Defaults = GetBehaviourDefaults();
	if (Defaults == nullptr)
	{
		return;
	}
	UE_LOG(LogRTSRadixFuelTest, Display,
	       TEXT("RTS_RADIXFUEL_TEST settings burst_s=%.1f overheat_s=%.1f burst_x=%.2f overheat_x=%.2f looks=%d"),
	       Defaults->GetBurstSeconds(), Defaults->GetOverheatSeconds(), Defaults->GetBurstSpeedMultiplier(),
	       Defaults->GetOverheatSpeedMultiplier(), Defaults->GetExhaustLooksBySource().Num());
	Check(Defaults->GetExhaustLooksBySource().Num() >= 2, TEXT("exhaust_looks_configured"));
}

bool UFieldKitRadixFuelTestSubsystem::GetIsKitInControllerTechMap() const
{
	using namespace FieldKitRadixFuelTestPrivate;
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	return IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
}

void UFieldKitRadixFuelTestSubsystem::ResearchKit()
{
	using namespace FieldKitRadixFuelTestPrivate;
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = GetIsKitInControllerTechMap();
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	if (not bInControllerMap || not IsValid(TechManager))
	{
		return;
	}
	TechManager->OnTechResearched(KitTechnology);
	UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST research path=tech_manager"));
}

void UFieldKitRadixFuelTestSubsystem::TickWaitingForAbility()
{
	using namespace FieldKitRadixFuelTestPrivate;
	KeepHostsAlive();
	bool bAllHaveAbility = true;
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (GetIsEligible(Host) && Host.Tank.IsValid())
		{
			bAllHaveAbility &= GetAbilitySlot(Host.Tank.Get()) != INDEX_NONE;
		}
	}
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if ((not bAllHaveAbility || Elapsed < AbilitySettleSeconds) && Elapsed < AbilityTimeoutSeconds)
	{
		return;
	}
	for (FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (Host.bSpawnedAfterResearch && Host.Tank.IsValid())
		{
			Host.BaseDesiredSpeed = GetDesiredSpeed(Host.Tank.Get());
			Host.OriginalExhaust = GetExhaustSystem(Host.Tank.Get());
		}
		CheckAbilityAfterResearch(Host);
	}
	StartDrivers();
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (GetIsInStationaryRun(Host))
		{
			ActivateAbility(Host);
		}
	}
	M_StationaryRun.ActivationSeconds = GetNow();
	EnterPhase(EFieldKitRadixFuelTestPhase::Running);
}

void UFieldKitRadixFuelTestSubsystem::CheckAbilityAfterResearch(const FFieldKitRadixFuelHostUnderTest& Host)
{
	using namespace FieldKitRadixFuelTestPrivate;
	if (not Host.Tank.IsValid())
	{
		Check(false, TEXT("host_alive"), Host.Label);
		return;
	}
	const int32 Slot = GetAbilitySlot(Host.Tank.Get());
	if (not GetIsEligible(Host))
	{
		Check(Slot == INDEX_NONE, TEXT("control_has_no_ability"), Host.Label);
		return;
	}
	Check(Slot == ExpectedAbilitySlot, TEXT("ability_in_slot"),
	      FString::Printf(TEXT("%s slot=%d expected=%d base_speed_cms=%.0f exhaust=%s"), *Host.Label, Slot,
	                      ExpectedAbilitySlot, Host.BaseDesiredSpeed, *GetNameSafe(Host.OriginalExhaust.Get())));
	Check(Host.BaseDesiredSpeed > 0.f, TEXT("base_speed_known"), Host.Label);
}

void UFieldKitRadixFuelTestSubsystem::ActivateAbility(const FFieldKitRadixFuelHostUnderTest& Host)
{
	using namespace FieldKitRadixFuelTestPrivate;
	ICommands* Commands = Cast<ICommands>(Host.Tank.Get());
	const ECommandQueueError Error = Commands != nullptr
		? Commands->ActivateBehaviourAbility(KitAbility, true)
		: ECommandQueueError::AbilityNotAllowed;
	Check(Error == ECommandQueueError::NoError, TEXT("ability_activated"),
	      FString::Printf(TEXT("%s error=%d"), *Host.Label, static_cast<int32>(Error)));
}

void UFieldKitRadixFuelTestSubsystem::TickRunning()
{
	KeepHostsAlive();
	if (not M_StationaryRun.bDone)
	{
		TickStationaryRun();
	}
	if (not M_DrivingRun.bDone)
	{
		TickDrivingRun();
	}
	if (M_StationaryRun.bDone && M_DrivingRun.bDone)
	{
		Finish();
	}
}

void UFieldKitRadixFuelTestSubsystem::TickStationaryRun()
{
	using namespace FieldKitRadixFuelTestPrivate;
	const UBehRadixFuelInjection* Defaults = GetBehaviourDefaults();
	const float BurstSeconds = Defaults != nullptr ? Defaults->GetBurstSeconds() : 15.f;
	const float OverheatSeconds = Defaults != nullptr ? Defaults->GetOverheatSeconds() : 3.f;
	const float Since = GetNow() - M_StationaryRun.ActivationSeconds;
	if (not M_StationaryRun.bCheckedBurst && Since >= InPhaseCheckDelaySeconds)
	{
		M_StationaryRun.bCheckedBurst = true;
		for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
		{
			if (GetIsInStationaryRun(Host))
			{
				CheckHostInBurst(Host);
			}
		}
	}
	if (Since >= KillInBurstSeconds)
	{
		KillHostsWithRole(EFieldKitRadixFuelHostRole::DiesInBurst);
	}
	if (not M_StationaryRun.bCheckedOverheat && Since >= BurstSeconds + InPhaseCheckDelaySeconds)
	{
		M_StationaryRun.bCheckedOverheat = true;
		for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
		{
			if (GetIsInStationaryRun(Host) && Host.Role != EFieldKitRadixFuelHostRole::DiesInBurst)
			{
				CheckHostInOverheat(Host);
			}
		}
		KillHostsWithRole(EFieldKitRadixFuelHostRole::DiesInOverheat);
	}
	if (not M_StationaryRun.bCheckedAfter && Since >= BurstSeconds + OverheatSeconds + InPhaseCheckDelaySeconds)
	{
		M_StationaryRun.bCheckedAfter = true;
		for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
		{
			if (Host.Role == EFieldKitRadixFuelHostRole::Stationary)
			{
				CheckHostAfter(Host);
			}
		}
		CheckKilledHostsCleanedUp();
	}
	if (Since < CooldownCheckSeconds)
	{
		return;
	}
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (Host.Role == EFieldKitRadixFuelHostRole::Stationary)
		{
			CheckCooldown(Host, Since);
		}
	}
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (Host.Role == EFieldKitRadixFuelHostRole::Stationary && Host.Tank.IsValid())
		{
			CheckRepeatedUseLeavesNoDrift(Host);
			break;
		}
	}
	M_StationaryRun.bDone = true;
}

void UFieldKitRadixFuelTestSubsystem::CheckHostInBurst(const FFieldKitRadixFuelHostUnderTest& Host)
{
	using namespace FieldKitRadixFuelTestPrivate;
	const ATankMaster* Tank = Host.Tank.Get();
	const UBehRadixFuelInjection* Behaviour = GetActiveBehaviour(Tank);
	const UBehRadixFuelInjection* Defaults = GetBehaviourDefaults();
	const bool bInBurst = IsValid(Behaviour) && Behaviour->GetPhase() == ERadixFuelInjectionPhase::Burst;
	Check(bInBurst, TEXT("burst_running"), Host.Label);
	const float Multiplier = Defaults != nullptr ? Defaults->GetBurstSpeedMultiplier() : 1.f;
	const float Desired = GetDesiredSpeed(Tank);
	Check(GetIsNearlySpeed(Desired, Host.BaseDesiredSpeed * Multiplier), TEXT("burst_desired_speed"),
	      FString::Printf(TEXT("%s desired=%.1f base=%.1f x%.2f"), *Host.Label, Desired, Host.BaseDesiredSpeed,
	                      Multiplier));
	UNiagaraSystem* Expected = GetExpectedLook(Host, true);
	Check(Expected != nullptr && GetExhaustSystem(Tank) == Expected, TEXT("burst_exhaust_look"),
	      FString::Printf(TEXT("%s now=%s expected=%s"), *Host.Label, *GetNameSafe(GetExhaustSystem(Tank)),
	                      *GetNameSafe(Expected)));
	ICommands* Commands = Cast<ICommands>(Host.Tank.Get());
	const ECommandQueueError SecondUse = Commands != nullptr
		? Commands->ActivateBehaviourAbility(KitAbility, true)
		: ECommandQueueError::NoError;
	Check(SecondUse == ECommandQueueError::AbilityOnCooldown, TEXT("second_use_in_burst_refused"),
	      FString::Printf(TEXT("%s error=%d"), *Host.Label, static_cast<int32>(SecondUse)));
}

void UFieldKitRadixFuelTestSubsystem::CheckHostInOverheat(const FFieldKitRadixFuelHostUnderTest& Host)
{
	const ATankMaster* Tank = Host.Tank.Get();
	const UBehRadixFuelInjection* Behaviour = GetActiveBehaviour(Tank);
	const bool bInOverheat = IsValid(Behaviour) && Behaviour->GetPhase() == ERadixFuelInjectionPhase::Overheat;
	Check(bInOverheat, TEXT("overheat_running"), Host.Label);
	// The overheat limits travel through the mobility restriction; the desired speed is back at its base value.
	const float Desired = GetDesiredSpeed(Tank);
	Check(FieldKitRadixFuelTestPrivate::GetIsNearlySpeed(Desired, Host.BaseDesiredSpeed),
	      TEXT("overheat_desired_speed_restored"),
	      FString::Printf(TEXT("%s desired=%.1f base=%.1f"), *Host.Label, Desired, Host.BaseDesiredSpeed));
	UNiagaraSystem* Expected = GetExpectedLook(Host, false);
	Check(Expected != nullptr && GetExhaustSystem(Tank) == Expected, TEXT("overheat_exhaust_look"),
	      FString::Printf(TEXT("%s now=%s expected=%s"), *Host.Label, *GetNameSafe(GetExhaustSystem(Tank)),
	                      *GetNameSafe(Expected)));
}

void UFieldKitRadixFuelTestSubsystem::CheckHostAfter(const FFieldKitRadixFuelHostUnderTest& Host)
{
	const ATankMaster* Tank = Host.Tank.Get();
	if (not IsValid(Tank))
	{
		Check(false, TEXT("host_alive_after"), Host.Label);
		return;
	}
	Check(GetActiveBehaviour(Tank) == nullptr, TEXT("behaviour_ended"), Host.Label);
	const float Desired = GetDesiredSpeed(Tank);
	Check(FieldKitRadixFuelTestPrivate::GetIsNearlySpeed(Desired, Host.BaseDesiredSpeed),
	      TEXT("after_desired_speed_restored"),
	      FString::Printf(TEXT("%s desired=%.1f base=%.1f"), *Host.Label, Desired, Host.BaseDesiredSpeed));
	Check(GetExhaustSystem(Tank) == Host.OriginalExhaust.Get(), TEXT("after_exhaust_restored"),
	      FString::Printf(TEXT("%s now=%s original=%s"), *Host.Label, *GetNameSafe(GetExhaustSystem(Tank)),
	                      *GetNameSafe(Host.OriginalExhaust.Get())));
}

void UFieldKitRadixFuelTestSubsystem::CheckCooldown(const FFieldKitRadixFuelHostUnderTest& Host,
                                                    const float SecondsSinceActivation)
{
	using namespace FieldKitRadixFuelTestPrivate;
	if (not Host.Tank.IsValid())
	{
		return;
	}
	const int32 Remaining = GetAbilityCooldownRemaining(Host.Tank.Get());
	const float Expected = ExpectedCooldownSeconds - SecondsSinceActivation;
	Check(FMath::Abs(Remaining - Expected) <= CooldownToleranceSeconds, TEXT("cooldown_counts_from_activation"),
	      FString::Printf(TEXT("%s remaining=%d expected=%.1f"), *Host.Label, Remaining, Expected));
	ICommands* Commands = Cast<ICommands>(Host.Tank.Get());
	const ECommandQueueError Error = Commands != nullptr
		? Commands->ActivateBehaviourAbility(KitAbility, true)
		: ECommandQueueError::NoError;
	Check(Error == ECommandQueueError::AbilityOnCooldown, TEXT("use_on_cooldown_refused"),
	      FString::Printf(TEXT("%s error=%d"), *Host.Label, static_cast<int32>(Error)));
	Check(GetActiveBehaviour(Host.Tank.Get()) == nullptr, TEXT("refused_use_adds_no_behaviour"), Host.Label);
}

void UFieldKitRadixFuelTestSubsystem::KillHostsWithRole(const EFieldKitRadixFuelHostRole Role)
{
	using namespace FieldKitRadixFuelTestPrivate;
	const FDamageEvent DamageEvent;
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (Host.Role != Role || not RTSFunctionLibrary::RTSIsValid(Host.Tank.Get()))
		{
			continue;
		}
		const UBehRadixFuelInjection* Behaviour = GetActiveBehaviour(Host.Tank.Get());
		UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST kill %s phase=%d"), *Host.Label,
		       IsValid(Behaviour) ? static_cast<int32>(Behaviour->GetPhase()) : -1);
		Host.Tank->TakeDamage(KillDamage, DamageEvent, nullptr, nullptr);
	}
}

void UFieldKitRadixFuelTestSubsystem::CheckKilledHostsCleanedUp()
{
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		const bool bKilled = Host.Role == EFieldKitRadixFuelHostRole::DiesInBurst
			|| Host.Role == EFieldKitRadixFuelHostRole::DiesInOverheat;
		if (not bKilled)
		{
			continue;
		}
		const bool bDead = not RTSFunctionLibrary::RTSIsValid(Host.Tank.Get());
		Check(bDead, TEXT("killed_host_dead"), Host.Label);
		// A wreck that stays may keep the behaviour only until it times out; by now it must be gone.
		const bool bNoBehaviourLeft = not Host.Tank.IsValid() || GetActiveBehaviour(Host.Tank.Get()) == nullptr;
		Check(bNoBehaviourLeft, TEXT("killed_host_no_behaviour_left"),
		      FString::Printf(TEXT("%s actor_exists=%d"), *Host.Label, Host.Tank.IsValid() ? 1 : 0));
	}
}

void UFieldKitRadixFuelTestSubsystem::CheckRepeatedUseLeavesNoDrift(const FFieldKitRadixFuelHostUnderTest& Host)
{
	using namespace FieldKitRadixFuelTestPrivate;
	ATankMaster* Tank = Host.Tank.Get();
	UTrackPathFollowingComponent* PathFollowing = GetPathFollowing(Tank);
	UBehaviourComp* BehaviourComp = IsValid(Tank) ? Tank->FindComponentByClass<UBehaviourComp>() : nullptr;
	if (not IsValid(PathFollowing) || not IsValid(BehaviourComp) || M_BehaviourClass == nullptr)
	{
		Check(false, TEXT("drift_setup"), Host.Label);
		return;
	}
	const float StartSpeed = PathFollowing->BP_GetDesiredSpeed();
	// Another multiplying modifier (veterancy) comes and goes in both orders around the burst.
	for (int32 Round = 0; Round < DriftRounds; ++Round)
	{
		const bool bOtherFirst = Round % 2 == 0;
		if (bOtherFirst)
		{
			PathFollowing->SetDesiredSpeed(PathFollowing->BP_GetDesiredSpeed() * OtherSpeedModifier,
			                               ESpeedUnits::CentimetersPerSecond);
		}
		BehaviourComp->AddBehaviour(M_BehaviourClass);
		if (not bOtherFirst)
		{
			PathFollowing->SetDesiredSpeed(PathFollowing->BP_GetDesiredSpeed() * OtherSpeedModifier,
			                               ESpeedUnits::CentimetersPerSecond);
		}
		BehaviourComp->RemoveBehaviour(M_BehaviourClass);
		PathFollowing->SetDesiredSpeed(PathFollowing->BP_GetDesiredSpeed() / OtherSpeedModifier,
		                               ESpeedUnits::CentimetersPerSecond);
	}
	const float EndSpeed = PathFollowing->BP_GetDesiredSpeed();
	Check(GetIsNearlySpeed(EndSpeed, StartSpeed), TEXT("no_speed_drift_after_repeats"),
	      FString::Printf(TEXT("%s start=%.3f end=%.3f rounds=%d"), *Host.Label, StartSpeed, EndSpeed, DriftRounds));
	Check(GetExhaustSystem(Tank) == Host.OriginalExhaust.Get(), TEXT("no_exhaust_left_after_repeats"), Host.Label);
	Check(GetActiveBehaviour(Tank) == nullptr, TEXT("no_behaviour_left_after_repeats"), Host.Label);
}

void UFieldKitRadixFuelTestSubsystem::StartDrivers()
{
	M_DrivingStartSeconds = GetNow();
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (Host.Role != EFieldKitRadixFuelHostRole::Driver || not Host.Tank.IsValid())
		{
			continue;
		}
		ICommands* Commands = Cast<ICommands>(Host.Tank.Get());
		const FRotator FacingLane = (Host.LaneEnd - Host.LaneStart).GetSafeNormal2D().Rotation();
		const ECommandQueueError Error = Commands != nullptr
			? Commands->MoveToLocation(Host.LaneEnd, true, FacingLane)
			: ECommandQueueError::AbilityNotAllowed;
		Check(Error == ECommandQueueError::NoError, TEXT("driver_move_ordered"), Host.Label);
	}
}

void UFieldKitRadixFuelTestSubsystem::TickDrivingRun()
{
	using namespace FieldKitRadixFuelTestPrivate;
	const UBehRadixFuelInjection* Defaults = GetBehaviourDefaults();
	const float BurstSeconds = Defaults != nullptr ? Defaults->GetBurstSeconds() : 15.f;
	const float OverheatSeconds = Defaults != nullptr ? Defaults->GetOverheatSeconds() : 3.f;
	if (M_DrivingRun.ActivationSeconds < 0.f)
	{
		const float SinceStart = GetNow() - M_DrivingStartSeconds;
		SampleDriverSpeeds(SinceStart - DriverWarmUpSeconds);
		if (SinceStart < DriverWarmUpSeconds)
		{
			return;
		}
		for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
		{
			if (Host.Role == EFieldKitRadixFuelHostRole::Driver && Host.Tank.IsValid())
			{
				ActivateAbility(Host);
			}
		}
		M_DrivingRun.ActivationSeconds = GetNow();
		return;
	}
	const float Since = GetNow() - M_DrivingRun.ActivationSeconds;
	SampleDriverSpeeds(Since);
	const auto ForEachDriver = [this](const TFunctionRef<void(const FFieldKitRadixFuelHostUnderTest&)> Action)
	{
		for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
		{
			if (Host.Role == EFieldKitRadixFuelHostRole::Driver && Host.Tank.IsValid())
			{
				Action(Host);
			}
		}
	};
	if (not M_DrivingRun.bCheckedBurst && Since >= InPhaseCheckDelaySeconds)
	{
		M_DrivingRun.bCheckedBurst = true;
		ForEachDriver([this](const FFieldKitRadixFuelHostUnderTest& Host) { CheckHostInBurst(Host); });
	}
	if (not M_DrivingRun.bCheckedOverheat && Since >= BurstSeconds + InPhaseCheckDelaySeconds)
	{
		M_DrivingRun.bCheckedOverheat = true;
		ForEachDriver([this](const FFieldKitRadixFuelHostUnderTest& Host) { CheckHostInOverheat(Host); });
	}
	if (not M_DrivingRun.bCheckedAfter && Since >= BurstSeconds + OverheatSeconds + InPhaseCheckDelaySeconds)
	{
		M_DrivingRun.bCheckedAfter = true;
		ForEachDriver([this](const FFieldKitRadixFuelHostUnderTest& Host) { CheckHostAfter(Host); });
	}
	if (not M_DrivingRun.bCheckedCooldown && Since >= CooldownCheckSeconds)
	{
		M_DrivingRun.bCheckedCooldown = true;
		ForEachDriver([this, Since](const FFieldKitRadixFuelHostUnderTest& Host) { CheckCooldown(Host, Since); });
	}
	if (Since < BurstSeconds + OverheatSeconds + AfterWindowStartSeconds + AfterWindowLengthSeconds)
	{
		return;
	}
	ForEachDriver([this](const FFieldKitRadixFuelHostUnderTest& Host) { CheckDriverSpeedRatios(Host); });
	M_DrivingRun.bDone = true;
}

void UFieldKitRadixFuelTestSubsystem::SampleDriverSpeeds(const float SecondsSinceActivation)
{
	using namespace FieldKitRadixFuelTestPrivate;
	const UBehRadixFuelInjection* Defaults = GetBehaviourDefaults();
	const float BurstSeconds = Defaults != nullptr ? Defaults->GetBurstSeconds() : 15.f;
	const float OverheatEnd = BurstSeconds + (Defaults != nullptr ? Defaults->GetOverheatSeconds() : 3.f);
	const float AfterStart = OverheatEnd + AfterWindowStartSeconds;
	for (FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		if (Host.Role != EFieldKitRadixFuelHostRole::Driver || not Host.Tank.IsValid())
		{
			continue;
		}
		if (FVector::Dist2D(Host.Tank->GetActorLocation(), Host.LaneEnd) < LaneEndReachedDistance)
		{
			Host.bReachedLaneEnd = true;
		}
		if (Host.bReachedLaneEnd)
		{
			continue;
		}
		const FVector Location = Host.Tank->GetActorLocation();
		const float Now = GetNow();
		const bool bHasPreviousSample = Host.LastSampleSeconds >= 0.f;
		const float StepDistance = bHasPreviousSample ? FVector::Dist2D(Location, Host.LastSampleLocation) : 0.f;
		const float StepSeconds = bHasPreviousSample ? Now - Host.LastSampleSeconds : 0.f;
		Host.LastSampleLocation = Location;
		Host.LastSampleSeconds = Now;
		if (not bHasPreviousSample || StepSeconds <= 0.f)
		{
			continue;
		}
		if (SecondsSinceActivation >= -BeforeWindowSeconds && SecondsSinceActivation < 0.f)
		{
			Host.BeforeWindow.Add(StepDistance, StepSeconds);
		}
		else if (SecondsSinceActivation >= BurstWindowStartSeconds && SecondsSinceActivation < BurstSeconds)
		{
			Host.BurstWindow.Add(StepDistance, StepSeconds);
		}
		else if (SecondsSinceActivation >= BurstSeconds + OverheatWindowStartAfterBurstSeconds
			&& SecondsSinceActivation < OverheatEnd)
		{
			Host.OverheatWindow.Add(StepDistance, StepSeconds);
		}
		else if (SecondsSinceActivation >= AfterStart && SecondsSinceActivation < AfterStart + AfterWindowLengthSeconds)
		{
			Host.AfterWindow.Add(StepDistance, StepSeconds);
		}
	}
}

void UFieldKitRadixFuelTestSubsystem::CheckDriverSpeedRatios(const FFieldKitRadixFuelHostUnderTest& Host)
{
	using namespace FieldKitRadixFuelTestPrivate;
	const float Before = Host.BeforeWindow.GetAverage();
	const float Burst = Host.BurstWindow.GetAverage();
	const float Overheat = Host.OverheatWindow.GetAverage();
	const float After = Host.AfterWindow.GetAverage();
	const FString Details = FString::Printf(
		TEXT("%s before=%.0f burst=%.0f overheat=%.0f after=%.0f cm/s (samples %d/%d/%d/%d) lane_end_reached=%d"),
		*Host.Label, Before, Burst, Overheat, After, Host.BeforeWindow.SampleCount, Host.BurstWindow.SampleCount,
		Host.OverheatWindow.SampleCount, Host.AfterWindow.SampleCount, Host.bReachedLaneEnd ? 1 : 0);
	UE_LOG(LogRTSRadixFuelTest, Display, TEXT("RTS_RADIXFUEL_TEST SPEED %s"), *Details);
	// A fast vehicle (Puma, ~23 m/s in the burst) may reach the lane end during the after window; what matters is
	// that every window got enough driving time, not that the lane never ran out.
	const bool bWindowsSampled = Host.BeforeWindow.Seconds >= MinimumBeforeWindowSampledSeconds
		&& Host.BurstWindow.Seconds >= MinimumBurstWindowSampledSeconds
		&& Host.OverheatWindow.Seconds >= MinimumOverheatWindowSampledSeconds
		&& Host.AfterWindow.Seconds >= MinimumAfterWindowSampledSeconds;
	Check(bWindowsSampled, TEXT("speed_windows_sampled"), FString::Printf(
		      TEXT("%s seconds before=%.1f burst=%.1f overheat=%.1f after=%.1f"), *Host.Label, Host.BeforeWindow.Seconds,
		      Host.BurstWindow.Seconds, Host.OverheatWindow.Seconds, Host.AfterWindow.Seconds));
	if (Before <= KINDA_SMALL_NUMBER)
	{
		Check(false, TEXT("driver_moved_before_ability"), Details);
		return;
	}
	Check(Burst / Before >= MinimumBurstSpeedRatio, TEXT("burst_real_speed_up"),
	                   FString::Printf(TEXT("%s ratio=%.2f"), *Host.Label, Burst / Before));
	Check(Host.OverheatWindow.SampleCount > 0 && Overheat / Before <= MaximumOverheatSpeedRatio,
	                   TEXT("overheat_real_speed_down"), FString::Printf(TEXT("%s ratio=%.2f"), *Host.Label,
		                   Overheat / Before));
	Check(Host.AfterWindow.SampleCount > 0 && After / Before >= MinimumAfterSpeedRatio,
	                   TEXT("after_real_speed_back"), FString::Printf(TEXT("%s ratio=%.2f"), *Host.Label,
		                   After / Before));
}

bool UFieldKitRadixFuelTestSubsystem::GetIsEligible(const FFieldKitRadixFuelHostUnderTest& Host) const
{
	return Host.Role != EFieldKitRadixFuelHostRole::Control;
}

bool UFieldKitRadixFuelTestSubsystem::GetIsInStationaryRun(const FFieldKitRadixFuelHostUnderTest& Host) const
{
	return GetIsEligible(Host) && Host.Role != EFieldKitRadixFuelHostRole::Driver && Host.Tank.IsValid();
}

int32 UFieldKitRadixFuelTestSubsystem::GetAbilitySlot(ATankMaster* Tank) const
{
	ICommands* Commands = Cast<ICommands>(Tank);
	if (Commands == nullptr)
	{
		return INDEX_NONE;
	}
	const TArray<FUnitAbilityEntry> Entries = Commands->GetUnitAbilityEntries();
	for (int32 Slot = 0; Slot < Entries.Num(); ++Slot)
	{
		if (Entries[Slot].AbilityId == EAbilityID::IdApplyBehaviour
			&& Entries[Slot].CustomType == static_cast<int32>(FieldKitRadixFuelTestPrivate::KitAbility))
		{
			return Slot;
		}
	}
	return INDEX_NONE;
}

int32 UFieldKitRadixFuelTestSubsystem::GetAbilityCooldownRemaining(ATankMaster* Tank) const
{
	ICommands* Commands = Cast<ICommands>(Tank);
	const int32 Slot = GetAbilitySlot(Tank);
	if (Commands == nullptr || Slot == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	const TArray<FUnitAbilityEntry> Entries = Commands->GetUnitAbilityEntries();
	return Entries.IsValidIndex(Slot) ? Entries[Slot].CooldownRemaining : INDEX_NONE;
}

UTrackPathFollowingComponent* UFieldKitRadixFuelTestSubsystem::GetPathFollowing(const ATankMaster* Tank) const
{
	const AAITankMaster* Controller = IsValid(Tank) ? Tank->GetAIController() : nullptr;
	return IsValid(Controller) ? Cast<UTrackPathFollowingComponent>(Controller->GetPathFollowingComponent()) : nullptr;
}

float UFieldKitRadixFuelTestSubsystem::GetDesiredSpeed(const ATankMaster* Tank) const
{
	const UTrackPathFollowingComponent* PathFollowing = GetPathFollowing(Tank);
	return IsValid(PathFollowing) ? PathFollowing->BP_GetDesiredSpeed() : 0.f;
}

UNiagaraSystem* UFieldKitRadixFuelTestSubsystem::GetExhaustSystem(const ATankMaster* Tank) const
{
	const USkeletalMeshComponent* TankMesh = IsValid(Tank) ? Tank->GetTankMesh() : nullptr;
	const UChassisAnimInstance* ChassisAnim = IsValid(TankMesh)
		? Cast<UChassisAnimInstance>(TankMesh->GetAnimInstance())
		: nullptr;
	const UNiagaraComponent* Exhaust = IsValid(ChassisAnim) ? ChassisAnim->GetExhaustParticleComponent() : nullptr;
	if (IsValid(Exhaust))
	{
		return Exhaust->GetAsset();
	}
	// Same fallback as the behaviour: the first Niagara component running a known exhaust or one of its looks.
	const UBehRadixFuelInjection* Defaults = GetBehaviourDefaults();
	if (not IsValid(Tank) || Defaults == nullptr)
	{
		return nullptr;
	}
	TArray<UNiagaraComponent*> NiagaraComponents;
	Tank->GetComponents<UNiagaraComponent>(NiagaraComponents);
	for (const UNiagaraComponent* NiagaraComponent : NiagaraComponents)
	{
		UNiagaraSystem* Asset = IsValid(NiagaraComponent) ? NiagaraComponent->GetAsset() : nullptr;
		for (const TPair<TObjectPtr<UNiagaraSystem>, FRadixFuelExhaustLooks>& Entry : Defaults->GetExhaustLooksBySource())
		{
			if (Asset != nullptr && (Asset == Entry.Key || Asset == Entry.Value.BurstSystem
				|| Asset == Entry.Value.OverheatSystem))
			{
				return Asset;
			}
		}
	}
	return nullptr;
}

UBehRadixFuelInjection* UFieldKitRadixFuelTestSubsystem::GetActiveBehaviour(const ATankMaster* Tank) const
{
	const UBehaviourComp* BehaviourComp = IsValid(Tank) ? Tank->FindComponentByClass<UBehaviourComp>() : nullptr;
	if (not IsValid(BehaviourComp))
	{
		return nullptr;
	}
	for (UBehaviour* Behaviour : BehaviourComp->GetBehaviours())
	{
		if (UBehRadixFuelInjection* RadixFuel = Cast<UBehRadixFuelInjection>(Behaviour))
		{
			return RadixFuel;
		}
	}
	return nullptr;
}

const UBehRadixFuelInjection* UFieldKitRadixFuelTestSubsystem::GetBehaviourDefaults() const
{
	return M_BehaviourClass != nullptr ? M_BehaviourClass->GetDefaultObject<UBehRadixFuelInjection>() : nullptr;
}

UNiagaraSystem* UFieldKitRadixFuelTestSubsystem::GetExpectedLook(const FFieldKitRadixFuelHostUnderTest& Host,
                                                                 const bool bBurst) const
{
	const UBehRadixFuelInjection* Defaults = GetBehaviourDefaults();
	if (Defaults == nullptr)
	{
		return nullptr;
	}
	for (const TPair<TObjectPtr<UNiagaraSystem>, FRadixFuelExhaustLooks>& Entry : Defaults->GetExhaustLooksBySource())
	{
		if (Entry.Key == Host.OriginalExhaust.Get())
		{
			return bBurst ? Entry.Value.BurstSystem.Get() : Entry.Value.OverheatSystem.Get();
		}
	}
	return nullptr;
}

bool UFieldKitRadixFuelTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitRadixFuelTestPrivate;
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

bool UFieldKitRadixFuelTestSubsystem::ProjectLaneEndToNavMesh(const FVector& Wanted, const FVector& Towards,
                                                              FVector& OutOnNavMesh) const
{
	using namespace FieldKitRadixFuelTestPrivate;
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not IsValid(NavigationSystem))
	{
		OutOnNavMesh = Wanted;
		return false;
	}
	for (int32 Step = 0; Step < NavProjectionSteps; ++Step)
	{
		const FVector Candidate = FMath::Lerp(Wanted, Towards, Step * NavProjectionStepFraction);
		FNavLocation Projected;
		if (NavigationSystem->ProjectPointToNavigation(Candidate, Projected, NavProjectionExtent))
		{
			OutOnNavMesh = Projected.Location;
			return true;
		}
	}
	OutOnNavMesh = Wanted;
	return false;
}

FBox UFieldKitRadixFuelTestSubsystem::GetLandscapeBounds() const
{
	FBox Bounds(ForceInit);
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return Bounds;
	}
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		Bounds += It->GetComponentsBoundingBox(true);
	}
	return Bounds;
}

AActor* UFieldKitRadixFuelTestSubsystem::SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform,
                                                            const uint8 OwningPlayer) const
{
	using namespace FieldKitRadixFuelTestPrivate;
	UWorld* World = GetWorld();
	UClass* UnitClass = LoadClass<AActor>(nullptr, *ClassPath);
	if (not IsValid(World) || not IsValid(UnitClass))
	{
		UE_LOG(LogRTSRadixFuelTest, Error, TEXT("RTS_RADIXFUEL_TEST cannot load %s"), *ClassPath);
		return nullptr;
	}
	// The owner must be in place before BeginPlay, so the vehicle looks for the player's technologies.
	TArray<TPair<TWeakObjectPtr<UObject>, uint8>> TemplateOwnersToRestore;
	OverrideRTSComponentTemplateOwners(UnitClass, OwningPlayer, TemplateOwnersToRestore);
	AActor* Unit = World->SpawnActorDeferred<AActor>(UnitClass, Transform, nullptr, nullptr,
	                                                 ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Unit))
	{
		RestoreRTSComponentTemplateOwners(TemplateOwnersToRestore);
		return nullptr;
	}
	if (URTSComponent* RTSComponent = Unit->FindComponentByClass<URTSComponent>())
	{
		RTSComponent->SetOwningPlayerRuntime(OwningPlayer);
	}
	Unit->FinishSpawning(Transform);
	RestoreRTSComponentTemplateOwners(TemplateOwnersToRestore);
	if (APawn* Pawn = Cast<APawn>(Unit); IsValid(Pawn) && not Pawn->GetController())
	{
		Pawn->SpawnDefaultController();
	}
	return Unit;
}

void UFieldKitRadixFuelTestSubsystem::KeepHostsAlive() const
{
	for (const FFieldKitRadixFuelHostUnderTest& Host : M_Hosts)
	{
		const bool bMeantToDie = Host.Role == EFieldKitRadixFuelHostRole::DiesInBurst
			|| Host.Role == EFieldKitRadixFuelHostRole::DiesInOverheat;
		if (bMeantToDie || not RTSFunctionLibrary::RTSIsValid(Host.Tank.Get()))
		{
			continue;
		}
		UHealthComponent* Health = Host.Tank->FindComponentByClass<UHealthComponent>();
		if (IsValid(Health))
		{
			Health->AddHealth(Health->GetMaxHealth());
		}
	}
}

#else

bool UFieldKitRadixFuelTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldKitRadixFuelTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldKitRadixFuelTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRadixFuelTestSubsystem, STATGROUP_Tickables);
}

#endif
