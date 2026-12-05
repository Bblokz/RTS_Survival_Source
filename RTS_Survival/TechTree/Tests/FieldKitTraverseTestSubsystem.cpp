// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitTraverseTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

UFieldKitTraverseTestVeterancy::UFieldKitTraverseTestVeterancy()
{
	constexpr float TestVeterancyTurretMultiplier = 1.1f;
	TurretRotationSpeedMultiplier = TestVeterancyTurretMultiplier;
}

#if RTS_WITH_MAP_TESTS
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourVehicleStunned/BehVehicleStunned.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/ElectricTurretDrive/TE_ElectricTurretDrive.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSFieldKitTraverseTest, Log, All);

namespace FieldKitTraverseTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_ElectricTurretDrive;
	constexpr float KitMultiplier = 1.33f;
	constexpr float VeterancyMultiplier = 1.1f;
	constexpr float SpeedTolerance = 0.02f;
	constexpr float StartDelaySeconds = 2.f;
	constexpr float BeforeResearchSeconds = 2.f;
	// Real seconds, not game seconds: -benchmark runs game time ahead of the wall clock, and the Blueprint fills
	// the controller tech map after async loads that take real time.
	constexpr double TechMapTimeoutRealSeconds = 30.0;
	constexpr float VeteranLevelUpSeconds = 1.f;
	// The stun lasts 4 s; checking after 6 s means its restore has run.
	constexpr float AfterResearchCheckSeconds = 6.f;
	constexpr float GroundTraceHalfHeight = 100000.f;
	constexpr float UnitLift = 100.f;
	constexpr int32 HostsPerRow = 12;
	constexpr float HostSpacing = 850.f;
	constexpr float RowSpacing = 2600.f;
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

	FString SpeedsToString(const TArray<float>& Speeds)
	{
		FString Result;
		for (const float Speed : Speeds)
		{
			Result += FString::Printf(TEXT("%.2f "), Speed);
		}
		return Result.TrimEnd();
	}

	bool GetSpeedsMatch(const TArray<float>& Actual, const TArray<float>& Before, const float Multiplier)
	{
		if (Actual.Num() != Before.Num() || Actual.Num() == 0)
		{
			return false;
		}
		for (int32 Index = 0; Index < Actual.Num(); ++Index)
		{
			const float Expected = Before[Index] * Multiplier;
			if (not FMath::IsNearlyEqual(Actual[Index], Expected, FMath::Max(SpeedTolerance * Expected, 0.01f)))
			{
				return false;
			}
		}
		return true;
	}
}

bool UFieldKitTraverseTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("FieldKitTraverseValidate"));
}

TStatId UFieldKitTraverseTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitTraverseTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitTraverseTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitTraverseTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitTraverseTestPhase::BeforeResearch:
		TickBeforeResearch();
		return;
	case EFieldKitTraverseTestPhase::AfterResearch:
		TickAfterResearch();
		return;
	case EFieldKitTraverseTestPhase::Finished:
		return;
	}
}

void UFieldKitTraverseTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE CHECK PASS %s %s"), *Description,
		       *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSFieldKitTraverseTest, Error, TEXT("RTS_FIELDKIT_TRAVERSE CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitTraverseTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitTraverseTestSubsystem::EnterPhase(const EFieldKitTraverseTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitTraverseTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitTraverseTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitTraverseTestSubsystem::InitHostList()
{
	const FString Root = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/");
	const auto Add = [this, &Root](const TCHAR* Label, const FString& RelativePackage,
	                               const EFieldKitTraverseHostRole Role)
	{
		FFieldKitTraverseHostUnderTest Host;
		Host.Label = Label;
		const FString AssetName = FPaths::GetBaseFilename(RelativePackage);
		Host.ClassPath = Root + RelativePackage + TEXT(".") + AssetName + TEXT("_C");
		Host.Role = Role;
		M_Hosts.Add(Host);
	};
	constexpr EFieldKitTraverseHostRole Eligible = EFieldKitTraverseHostRole::Eligible;
	Add(TEXT("Pz38t"), TEXT("Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T"), Eligible);
	Add(TEXT("Pz38t_ATAmmoStock"), TEXT("Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T_ATAmmoStock"), Eligible);
	Add(TEXT("Pz38t_Rocketeer"), TEXT("Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T_Rocketeer"), Eligible);
	Add(TEXT("PzII_F"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F"), Eligible);
	Add(TEXT("PzII_F_RadixiteAutocannon"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F_RadixiteAutocannon"),
	    Eligible);
	Add(TEXT("PzII_F_SpacedArmor"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F_SpacedArmor"), Eligible);
	Add(TEXT("PzII_F_Strike"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F_Strike"), Eligible);
	Add(TEXT("PzIII_J"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J"), Eligible);
	Add(TEXT("PzIII_J_Commander"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J_Commander"), Eligible);
	Add(TEXT("PzIII_J_RadixiteCannon"), TEXT("Ger_Medium/PanzerIII/RadixiteCannon/Ger_Vehicle_PanzerIII_J_RadixiteCannon"),
	    Eligible);
	Add(TEXT("PzIII_J_RocketLauncher"), TEXT("Ger_Medium/PanzerIII/RocketLauncher/Ger_Vehicle_PanzerIII_J_RocketLauncher"),
	    Eligible);
	Add(TEXT("PzIII_AA"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_AA"), Eligible);
	Add(TEXT("PzIII_AA_Drilling"), TEXT("Ger_Medium/PanzerIII/Drilling/Ger_Vehicle_PanzerIII_AA_Drilling"), Eligible);
	Add(TEXT("PzIII_AA_Flak41"), TEXT("Ger_Medium/PanzerIII/Flak41/Ger_Vehicle_PanzerIII_AA_Flak41"), Eligible);
	Add(TEXT("Puma"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma"), Eligible);
	Add(TEXT("Puma_DualBarrel"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma_DualBarrel"), Eligible);
	Add(TEXT("Puma_OverchargedBeam"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma_OverchargedBeam"), Eligible);
	Add(TEXT("Puma_RadixiteSniper"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma_RadixiteSniper"), Eligible);
	Add(TEXT("FlamePuma"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_FlamePuma"), Eligible);
	Add(TEXT("Control_PzIII_M"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_M"),
	    EFieldKitTraverseHostRole::Control);
	Add(TEXT("Control_Pz38t_R"), TEXT("Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T_R"),
	    EFieldKitTraverseHostRole::Control);
	Add(TEXT("PzII_F_Stunned"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F"),
	    EFieldKitTraverseHostRole::StunnedAtResearch);
	Add(TEXT("PzIII_J_Veteran"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J"),
	    EFieldKitTraverseHostRole::VeteranLevelsUp);
	Add(TEXT("Puma_BuiltAfterResearch"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma"),
	    EFieldKitTraverseHostRole::BuiltAfterResearch);
}

void UFieldKitTraverseTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitTraverseTestPrivate;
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
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (M_Hosts[HostIndex].Role != EFieldKitTraverseHostRole::BuiltAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host"), M_Hosts[HostIndex].Label);
		}
	}
	UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE START hosts=%d"), M_Hosts.Num());
	EnterPhase(EFieldKitTraverseTestPhase::BeforeResearch);
}

bool UFieldKitTraverseTestSubsystem::SpawnHost(FFieldKitTraverseHostUnderTest& Host, const int32 SlotIndex)
{
	using namespace FieldKitTraverseTestPrivate;
	const int32 Row = SlotIndex / HostsPerRow;
	const int32 Column = SlotIndex % HostsPerRow;
	const FVector2D Spot(M_Anchor.X - Row * RowSpacing, M_Anchor.Y + Column * HostSpacing);
	FVector Ground;
	if (not GetGroundAt(Spot, Ground))
	{
		Ground = FVector(Spot.X, Spot.Y, M_Anchor.Z);
	}
	Host.Tank = SpawnUnitForPlayer(Host.ClassPath, FTransform(Ground + FVector(0.f, 0.f, UnitLift)), 1);
	return Host.Tank.IsValid();
}

void UFieldKitTraverseTestSubsystem::TickBeforeResearch()
{
	using namespace FieldKitTraverseTestPrivate;
	KeepHostsAlive();
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if (Elapsed < BeforeResearchSeconds)
	{
		return;
	}
	// The Blueprint hands the controller its tech map some seconds into the match; research through it once it has.
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	const bool bTechMapReady = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	if (M_TechMapWaitStartRealSeconds < 0.0)
	{
		M_TechMapWaitStartRealSeconds = FPlatformTime::Seconds();
	}
	const double RealWaitSeconds = FPlatformTime::Seconds() - M_TechMapWaitStartRealSeconds;
	if (not bTechMapReady && RealWaitSeconds < TechMapTimeoutRealSeconds)
	{
		return;
	}
	UE_LOG(LogRTSFieldKitTraverseTest, Display,
	       TEXT("RTS_FIELDKIT_TRAVERSE tech map ready=%d after %.1f game s, %.1f real s"),
	       bTechMapReady ? 1 : 0, Elapsed, RealWaitSeconds);
	if (IsValid(Controller))
	{
		FString Keys;
		for (const TPair<ETechnology, TSoftClassPtr<UTechnologyEffect>>& Entry : Controller->GetTechnologyEffectsMap())
		{
			Keys += FString::Printf(TEXT("%s(%d) "), *UEnum::GetValueAsString(Entry.Key), static_cast<int32>(Entry.Key));
		}
		UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE controller=%s map_num=%d kit=%d keys=%s"),
		       *Controller->GetClass()->GetPathName(), Controller->GetTechnologyEffectsMap().Num(),
		       static_cast<int32>(KitTechnology), *Keys);
		LogBlueprintPlayerTechs(const_cast<ACPPController*>(Controller));
	}
	for (FFieldKitTraverseHostUnderTest& Host : M_Hosts)
	{
		MeasureAndCheckHostBeforeResearch(Host);
	}
	for (const FFieldKitTraverseHostUnderTest& Host : M_Hosts)
	{
		PrepareRoleBeforeResearch(Host);
	}
	ResearchKit();
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (M_Hosts[HostIndex].Role == EFieldKitTraverseHostRole::BuiltAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host_after_research"),
			      M_Hosts[HostIndex].Label);
		}
	}
	EnterPhase(EFieldKitTraverseTestPhase::AfterResearch);
}

void UFieldKitTraverseTestSubsystem::MeasureAndCheckHostBeforeResearch(FFieldKitTraverseHostUnderTest& Host)
{
	if (not Host.Tank.IsValid())
	{
		return;
	}
	Host.SpeedsBefore = GetEffectiveSpeeds(Host.Tank.Get());
	const bool bExpectKit = Host.Role != EFieldKitTraverseHostRole::Control;
	Check(GetIsKitSubtype(Host.Tank.Get()) == bExpectKit, TEXT("subtype_in_kit_list"),
	      FString::Printf(TEXT("%s expected=%d"), *Host.Label, bExpectKit ? 1 : 0));
	Check(Host.SpeedsBefore.Num() > 0, TEXT("has_turrets"),
	      FString::Printf(TEXT("%s speeds_before=[%s]"), *Host.Label,
	                      *FieldKitTraverseTestPrivate::SpeedsToString(Host.SpeedsBefore)));
}

void UFieldKitTraverseTestSubsystem::PrepareRoleBeforeResearch(const FFieldKitTraverseHostUnderTest& Host) const
{
	UBehaviourComp* BehaviourComponent = Host.Tank.IsValid()
		? Host.Tank->FindComponentByClass<UBehaviourComp>()
		: nullptr;
	if (not IsValid(BehaviourComponent))
	{
		return;
	}
	if (Host.Role == EFieldKitTraverseHostRole::StunnedAtResearch)
	{
		BehaviourComponent->AddBehaviour(UBehVehicleStunned::StaticClass());
		return;
	}
	if (Host.Role == EFieldKitTraverseHostRole::VeteranLevelsUp)
	{
		BehaviourComponent->AddBehaviour(UFieldKitTraverseTestVeterancy::StaticClass());
	}
}

void UFieldKitTraverseTestSubsystem::ResearchKit()
{
	using namespace FieldKitTraverseTestPrivate;
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	if (bInControllerMap && IsValid(TechManager))
	{
		TechManager->OnTechResearched(KitTechnology);
		UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE research path=tech_manager"));
		return;
	}
	// Without the map entry, apply the effect directly so the speed checks still run (a tank built afterwards
	// then gets nothing, which the after-research check reports).
	UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE research path=direct"));
	UTE_ElectricTurretDrive* Effect = NewObject<UTE_ElectricTurretDrive>(this);
	for (const FFieldKitTraverseHostUnderTest& Host : M_Hosts)
	{
		ATankMaster* Tank = Cast<ATankMaster>(Host.Tank.Get());
		if (IsValid(Tank) && GetIsKitSubtype(Tank))
		{
			Effect->ApplyOnTank(Tank);
		}
	}
}

void UFieldKitTraverseTestSubsystem::TickAfterResearch()
{
	using namespace FieldKitTraverseTestPrivate;
	KeepHostsAlive();
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if (not bM_VeteranLeveledUp && Elapsed >= VeteranLevelUpSeconds)
	{
		bM_VeteranLeveledUp = true;
		for (const FFieldKitTraverseHostUnderTest& Host : M_Hosts)
		{
			if (Host.Role == EFieldKitTraverseHostRole::VeteranLevelsUp)
			{
				PrepareRoleBeforeResearch(Host);
				continue;
			}
			// End the stun now (its restore path runs) instead of trusting the timed lifetime.
			UBehaviourComp* BehaviourComponent = Host.Role == EFieldKitTraverseHostRole::StunnedAtResearch
				&& Host.Tank.IsValid() ? Host.Tank->FindComponentByClass<UBehaviourComp>() : nullptr;
			if (IsValid(BehaviourComponent))
			{
				BehaviourComponent->RemoveBehaviour(UBehVehicleStunned::StaticClass());
			}
		}
	}
	if (Elapsed < AfterResearchCheckSeconds)
	{
		return;
	}
	for (const FFieldKitTraverseHostUnderTest& Host : M_Hosts)
	{
		CheckHostAfterResearch(Host);
	}
	Finish();
}

void UFieldKitTraverseTestSubsystem::CheckHostAfterResearch(const FFieldKitTraverseHostUnderTest& Host)
{
	using namespace FieldKitTraverseTestPrivate;
	if (not Host.Tank.IsValid())
	{
		Check(false, TEXT("host_alive_after_research"), Host.Label);
		return;
	}
	if (Host.Role == EFieldKitTraverseHostRole::VeteranLevelsUp)
	{
		CheckVeteranAfterLevelUp(Host);
		return;
	}
	const TArray<float> SpeedsAfter = GetEffectiveSpeeds(Host.Tank.Get());
	const ATankMaster* Tank = Cast<ATankMaster>(Host.Tank.Get());
	const FString Details = FString::Printf(TEXT("%s before=[%s] after=[%s]"), *Host.Label,
	                                        *SpeedsToString(Host.SpeedsBefore), *SpeedsToString(SpeedsAfter));
	if (Host.Role == EFieldKitTraverseHostRole::Control)
	{
		Check(GetSpeedsMatch(SpeedsAfter, Host.SpeedsBefore, 1.f), TEXT("control_speed_unchanged"), Details);
		return;
	}
	if (Host.Role == EFieldKitTraverseHostRole::BuiltAfterResearch)
	{
		// No before-measurement: compare each turret's effective speed with its own base speed.
		TArray<float> BaseSpeeds;
		for (const ACPPTurretsMaster* Turret : Tank->GetTurrets())
		{
			if (IsValid(Turret))
			{
				BaseSpeeds.Add(Turret->GetBaseTurretRotationSpeed());
			}
		}
		Check(GetSpeedsMatch(SpeedsAfter, BaseSpeeds, KitMultiplier), TEXT("built_after_research_boosted"),
		      FString::Printf(TEXT("%s base=[%s]"), *Details, *SpeedsToString(BaseSpeeds)));
		return;
	}
	const TCHAR* CheckName = Host.Role == EFieldKitTraverseHostRole::StunnedAtResearch
		? TEXT("stunned_host_boost_survives_stun_restore")
		: TEXT("eligible_speed_boosted");
	Check(GetSpeedsMatch(SpeedsAfter, Host.SpeedsBefore, KitMultiplier), CheckName, Details);
}

void UFieldKitTraverseTestSubsystem::CheckVeteranAfterLevelUp(const FFieldKitTraverseHostUnderTest& Host)
{
	using namespace FieldKitTraverseTestPrivate;
	const TArray<float> SpeedsAfter = GetEffectiveSpeeds(Host.Tank.Get());
	const FString Details = FString::Printf(TEXT("%s before=[%s] after=[%s]"), *Host.Label,
	                                        *SpeedsToString(Host.SpeedsBefore), *SpeedsToString(SpeedsAfter));
	// Veterancy rewrites the base speed on every level; the kit must still sit on top of whatever base it wrote.
	TArray<float> BaseSpeeds;
	for (const ACPPTurretsMaster* Turret : Cast<ATankMaster>(Host.Tank.Get())->GetTurrets())
	{
		if (IsValid(Turret))
		{
			BaseSpeeds.Add(Turret->GetBaseTurretRotationSpeed());
		}
	}
	const bool bVeterancyApplied = BaseSpeeds.Num() > 0 && Host.SpeedsBefore.Num() > 0
		&& BaseSpeeds[0] >= Host.SpeedsBefore[0] * VeterancyMultiplier * (1.f - SpeedTolerance);
	Check(bVeterancyApplied, TEXT("veteran_levels_applied"),
	      FString::Printf(TEXT("%s base=[%s]"), *Details, *SpeedsToString(BaseSpeeds)));
	Check(GetSpeedsMatch(SpeedsAfter, BaseSpeeds, KitMultiplier), TEXT("veteran_boost_survives_level_up"),
	      FString::Printf(TEXT("%s base=[%s]"), *Details, *SpeedsToString(BaseSpeeds)));
}

TArray<float> UFieldKitTraverseTestSubsystem::GetEffectiveSpeeds(const AActor* Tank) const
{
	TArray<float> Speeds;
	const ATankMaster* TankMaster = Cast<ATankMaster>(Tank);
	if (not IsValid(TankMaster))
	{
		return Speeds;
	}
	for (const ACPPTurretsMaster* Turret : TankMaster->GetTurrets())
	{
		if (IsValid(Turret))
		{
			Speeds.Add(Turret->GetTurretRotationSpeed());
		}
	}
	return Speeds;
}

bool UFieldKitTraverseTestSubsystem::GetIsKitSubtype(const AActor* Tank) const
{
	const ATankMaster* TankMaster = Cast<ATankMaster>(Tank);
	const URTSComponent* RTSComponent = IsValid(TankMaster) ? TankMaster->GetRTSComponent() : nullptr;
	if (not IsValid(RTSComponent))
	{
		return false;
	}
	const UTE_ElectricTurretDrive* Defaults = GetDefault<UTE_ElectricTurretDrive>();
	return Defaults->GetTanksToApplyTo().Contains(RTSComponent->GetSubtypeAsTankSubtype());
}

bool UFieldKitTraverseTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitTraverseTestPrivate;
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

AActor* UFieldKitTraverseTestSubsystem::SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform,
                                                           const uint8 OwningPlayer) const
{
	using namespace FieldKitTraverseTestPrivate;
	UWorld* World = GetWorld();
	UClass* UnitClass = LoadClass<AActor>(nullptr, *ClassPath);
	if (not IsValid(World) || not IsValid(UnitClass))
	{
		UE_LOG(LogRTSFieldKitTraverseTest, Error, TEXT("RTS_FIELDKIT_TRAVERSE cannot load %s"), *ClassPath);
		return nullptr;
	}
	// The owner must be in place before BeginPlay, so the tank looks for the player's technologies.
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

void UFieldKitTraverseTestSubsystem::LogBlueprintPlayerTechs(ACPPController* Controller) const
{
	UFunction* Function = IsValid(Controller) ? Controller->FindFunction(FName(TEXT("GetPlayerTechs"))) : nullptr;
	if (not Function)
	{
		UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE bp_get_player_techs missing"));
		return;
	}
	uint8* Params = static_cast<uint8*>(FMemory::Malloc(FMath::Max<int32>(Function->ParmsSize, 1)));
	FMemory::Memzero(Params, Function->ParmsSize);
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->InitializeValue_InContainer(Params);
	}
	Controller->ProcessEvent(Function, Params);
	FString Report;
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		Report += FString::Printf(TEXT("%s[%s%s] "), *It->GetName(), *It->GetCPPType(),
		                          It->HasAnyPropertyFlags(CPF_OutParm) ? TEXT(",out") : TEXT(""));
		if (const FMapProperty* MapProperty = CastField<FMapProperty>(*It))
		{
			FScriptMapHelper Helper(MapProperty, MapProperty->ContainerPtrToValuePtr<void>(Params));
			Report += FString::Printf(TEXT("num=%d "), Helper.Num());
		}
	}
	for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
	{
		It->DestroyValue_InContainer(Params);
	}
	FMemory::Free(Params);
	UE_LOG(LogRTSFieldKitTraverseTest, Display, TEXT("RTS_FIELDKIT_TRAVERSE bp_get_player_techs %s async_spawner=%d"),
	       *Report, IsValid(Controller->GetRTSAsyncSpawner()) ? 1 : 0);
}

void UFieldKitTraverseTestSubsystem::KeepHostsAlive() const
{
	for (const FFieldKitTraverseHostUnderTest& Host : M_Hosts)
	{
		UHealthComponent* Health = Host.Tank.IsValid() ? Host.Tank->FindComponentByClass<UHealthComponent>() : nullptr;
		if (IsValid(Health))
		{
			Health->AddHealth(Health->GetMaxHealth());
		}
	}
}

#else

bool UFieldKitTraverseTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldKitTraverseTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldKitTraverseTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitTraverseTestSubsystem, STATGROUP_Tickables);
}

#endif
