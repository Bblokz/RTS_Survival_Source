// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "FieldKitRepairCellTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DamageEvents.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/RadixRepairCellKit/RadixRepairCellComponent.h"
#include "RTS_Survival/TechTree/Technologies/FieldKits/RadixRepairCellKit/TE_RadixRepairCellKit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRepairCellTest, Log, All);

namespace FieldKitRepairCellTestPrivate
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_RadixRepairCell;
	constexpr float StartDelaySeconds = 2.f;
	constexpr float BeforeResearchSeconds = 2.f;
	constexpr float CellTimeoutSeconds = 8.f;
	// Past the cell's placement grace period (10 ticks of 0.5 s), so a late variant hull swap is placed too.
	constexpr float CellSettleSeconds = 6.f;
	constexpr float DumpSettleSeconds = 4.f;
	constexpr float RepairHealthBeforeHit = 0.24f;
	constexpr float AboveCeilingHealthBeforeHit = 0.84f;
	constexpr float HitFractionOfMaxHealth = 0.04f;
	constexpr float SecondHitFractionOfMaxHealth = 0.02f;
	constexpr float KillDamageMaxHealthMultiplier = 10.f;
	// The second hit lands while the first repair runs (quiet period 10 s, so the repair started at 10 s).
	constexpr float SecondHitSeconds = 14.f;
	// 10 s quiet + (60 % - 20 %) at 2 %/s = 30 s; the second hit adds 14 s; then a hold to see the ceiling stays.
	constexpr float RepairPhaseSeconds = 56.f;
	// The cell ticks every 0.5 s; allow that much slack at the end of the quiet period.
	constexpr float QuietPeriodSlackSeconds = 0.6f;
	constexpr float HealthFractionTolerance = 0.002f;
	constexpr float GroundTraceHalfHeight = 100000.f;
	constexpr float UnitLift = 100.f;
	constexpr int32 HostsPerRow = 12;
	constexpr float HostSpacing = 850.f;
	constexpr float RowSpacing = 2600.f;
	const FVector2D DefaultAnchor = FVector2D(16796.f, -15808.f);
	const TCHAR* const VehicleRoot = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles");

	void OverrideRTSComponentTemplateOwners(UClass* UnitClass, const uint8 OwningPlayer,
	                                        TArray<TPair<TWeakObjectPtr<UObject>, uint8>>& OutRestore);
	void RestoreRTSComponentTemplateOwners(const TArray<TPair<TWeakObjectPtr<UObject>, uint8>>& Restore);
	TArray<UActorComponent*> GetComponentTemplatesMostDerivedFirst(UClass* UnitClass);

	const URTSComponent* FindRTSComponentTemplate(UClass* UnitClass)
	{
		for (UActorComponent* Template : GetComponentTemplatesMostDerivedFirst(UnitClass))
		{
			if (const URTSComponent* RTSComponent = Cast<URTSComponent>(Template))
			{
				return RTSComponent;
			}
		}
		return nullptr;
	}

	TArray<UActorComponent*> GetComponentTemplatesMostDerivedFirst(UClass* UnitClass)
	{
		TArray<UActorComponent*> Templates;
		for (UClass* Class = UnitClass; Class != nullptr; Class = Class->GetSuperClass())
		{
			UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
			if (BlueprintClass == nullptr)
			{
				continue;
			}
			// Overrides of inherited components first: they hold the variant's values.
			if (UInheritableComponentHandler* Handler = BlueprintClass->GetInheritableComponentHandler(false))
			{
				for (auto RecordIterator = Handler->CreateRecordIterator(); RecordIterator; ++RecordIterator)
				{
					Templates.Add(RecordIterator->ComponentTemplate);
				}
			}
			if (BlueprintClass->SimpleConstructionScript != nullptr)
			{
				for (const USCS_Node* Node : BlueprintClass->SimpleConstructionScript->GetAllNodes())
				{
					Templates.Add(Node != nullptr ? Node->ComponentTemplate : nullptr);
				}
			}
		}
		Templates.RemoveAll([](const UActorComponent* Template) { return not IsValid(Template); });
		return Templates;
	}

	void OverrideRTSComponentTemplateOwners(UClass* UnitClass, const uint8 OwningPlayer,
	                                        TArray<TPair<TWeakObjectPtr<UObject>, uint8>>& OutRestore)
	{
		const FByteProperty* OwnerProperty = FindFProperty<FByteProperty>(URTSComponent::StaticClass(), TEXT("OwningPlayer"));
		if (OwnerProperty == nullptr)
		{
			return;
		}
		for (UActorComponent* Template : GetComponentTemplatesMostDerivedFirst(UnitClass))
		{
			if (not Template->IsA<URTSComponent>())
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

	FString GetMeshAssetName(const UMeshComponent* Mesh)
	{
		if (const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Mesh))
		{
			return GetPathNameSafe(StaticMesh->GetStaticMesh());
		}
		if (const USkinnedMeshComponent* SkinnedMesh = Cast<USkinnedMeshComponent>(Mesh))
		{
			return GetPathNameSafe(SkinnedMesh->GetSkinnedAsset());
		}
		return TEXT("?");
	}

	FString FormatTransform(const FTransform& Transform)
	{
		const FVector Location = Transform.GetLocation();
		const FRotator Rotation = Transform.Rotator();
		const FVector Scale = Transform.GetScale3D();
		return FString::Printf(TEXT("loc=(%.1f,%.1f,%.1f) rot=(p%.1f,y%.1f,r%.1f) scale=(%.3f,%.3f,%.3f)"),
		                       Location.X, Location.Y, Location.Z, Rotation.Pitch, Rotation.Yaw, Rotation.Roll,
		                       Scale.X, Scale.Y, Scale.Z);
	}
}

bool UFieldKitRepairCellTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("FieldKitRepairCellValidate"))
		|| FParse::Param(FCommandLine::Get(), TEXT("FieldKitRepairCellDump"));
}

TStatId UFieldKitRepairCellTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRepairCellTestSubsystem, STATGROUP_Tickables);
}

void UFieldKitRepairCellTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Phase)
	{
	case EFieldKitRepairCellTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EFieldKitRepairCellTestPhase::BeforeResearch:
		TickBeforeResearch();
		return;
	case EFieldKitRepairCellTestPhase::WaitingForCells:
		TickWaitingForCells();
		return;
	case EFieldKitRepairCellTestPhase::Repairing:
		TickRepairing();
		return;
	case EFieldKitRepairCellTestPhase::Finished:
		return;
	}
}

void UFieldKitRepairCellTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSRepairCellTest, Display, TEXT("RTS_REPAIRCELL_TEST CHECK PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSRepairCellTest, Error, TEXT("RTS_REPAIRCELL_TEST CHECK FAIL %s %s"), *Description, *Details);
}

float UFieldKitRepairCellTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void UFieldKitRepairCellTestSubsystem::EnterPhase(const EFieldKitRepairCellTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNow();
}

void UFieldKitRepairCellTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSRepairCellTest, Display, TEXT("RTS_REPAIRCELL_TEST RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	M_Phase = EFieldKitRepairCellTestPhase::Finished;
	if (APlayerController* Controller = FRTS_Statics::GetRTSController(GetWorld()))
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UFieldKitRepairCellTestSubsystem::InitHostList()
{
	const FString Root = FString(FieldKitRepairCellTestPrivate::VehicleRoot) + TEXT("/TrackBasedVehicle/");
	const auto Add = [this, &Root](const TCHAR* Label, const FString& RelativePackage,
	                               const EFieldKitRepairCellHostRole Role)
	{
		FFieldKitRepairCellHost Host;
		Host.Label = Label;
		Host.ClassPath = Root + RelativePackage + TEXT(".") + FPaths::GetBaseFilename(RelativePackage) + TEXT("_C");
		Host.Role = Role;
		M_Hosts.Add(Host);
	};
	using ERole = EFieldKitRepairCellHostRole;
	Add(TEXT("PzII_F"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F"), ERole::RepairToCeiling);
	Add(TEXT("PzII_F_RadixiteAutocannon"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F_RadixiteAutocannon"),
	    ERole::RepairToCeiling);
	Add(TEXT("PzII_F_SpacedArmor"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F_SpacedArmor"),
	    ERole::RepairToCeiling);
	Add(TEXT("PzII_F_Strike"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F_Strike"), ERole::RepairToCeiling);
	Add(TEXT("Puma"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma"), ERole::AboveCeiling);
	Add(TEXT("Puma_DualBarrel"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma_DualBarrel"), ERole::RepairToCeiling);
	Add(TEXT("Puma_OverchargedBeam"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma_OverchargedBeam"),
	    ERole::RepairToCeiling);
	Add(TEXT("Puma_RadixiteSniper"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma_RadixiteSniper"),
	    ERole::RepairToCeiling);
	Add(TEXT("FlamePuma"), TEXT("Ger_ArmoredCar/Puma/Ger_ArmoredCar_FlamePuma"), ERole::RepairToCeiling);
	Add(TEXT("PzJager_Laser"), TEXT("Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager_Laser"), ERole::RepairToCeiling);
	Add(TEXT("PzIII_J"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J"), ERole::HitDuringRepair);
	Add(TEXT("PzIII_J_Commander"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J_Commander"),
	    ERole::OwnSelfRepair);
	Add(TEXT("PzIII_J_RadixiteCannon"), TEXT("Ger_Medium/PanzerIII/RadixiteCannon/Ger_Vehicle_PanzerIII_J_RadixiteCannon"),
	    ERole::RepairToCeiling);
	Add(TEXT("PzIII_J_RocketLauncher"),
	    TEXT("Ger_Medium/PanzerIII/RocketLauncher/Ger_Vehicle_PanzerIII_J_RocketLauncher"), ERole::RepairToCeiling);
	Add(TEXT("PzIII_AA"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_AA"), ERole::RepairToCeiling);
	Add(TEXT("PzIII_AA_Drilling"), TEXT("Ger_Medium/PanzerIII/Drilling/Ger_Vehicle_PanzerIII_AA_Drilling"),
	    ERole::RepairToCeiling);
	Add(TEXT("PzIII_AA_Flak41"), TEXT("Ger_Medium/PanzerIII/Flak41/Ger_Vehicle_PanzerIII_AA_Flak41"),
	    ERole::RepairToCeiling);
	Add(TEXT("Pz38t_R"), TEXT("Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T_R"), ERole::RepairToCeiling);
	Add(TEXT("Pz38t_R_IncendiarySalvo"),
	    TEXT("Ger_Light/Panzer38T/IncendiarySalvo/Ger_Vehicle_Panzer38T_R_IncendiarySalvo"), ERole::RepairToCeiling);
	Add(TEXT("Pz38t_R_PrecisionMissile"),
	    TEXT("Ger_Light/Panzer38T/PrecisionMissile/Ger_Vehicle_Panzer38T_R_PrecisionMissile"), ERole::RepairToCeiling);
	Add(TEXT("PzII_F_Killed"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F"), ERole::Killed);
	// Controls: left out of the kit on purpose.
	Add(TEXT("Control_PzII_HFire"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_HFire"), ERole::Control);
	Add(TEXT("Control_PzJager1"), TEXT("Ger_Light/PanzerJager1/Ger_Vehicle_PanzerJager1"), ERole::Control);
	Add(TEXT("Control_PzIII_M"), TEXT("Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_M"), ERole::Control);
	Add(TEXT("Control_Pz38t"), TEXT("Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T"), ERole::Control);
	// Built after the research: the kit must reach new vehicles too.
	Add(TEXT("PzII_F_BuiltAfterResearch"), TEXT("Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F"), ERole::RepairToCeiling);
	M_Hosts.Last().bSpawnedAfterResearch = true;
}

void UFieldKitRepairCellTestSubsystem::TickWaitingForStart()
{
	using namespace FieldKitRepairCellTestPrivate;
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
	bM_IsDumpOnly = FParse::Param(FCommandLine::Get(), TEXT("FieldKitRepairCellDump"));
	FString CaptureDirectory;
	if (FParse::Value(FCommandLine::Get(), TEXT("FKCapture="), CaptureDirectory))
	{
		M_CaptureRig.Init(*GetWorld(), CaptureDirectory);
	}
	InitHostList();
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (not M_Hosts[HostIndex].bSpawnedAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host"), M_Hosts[HostIndex].Label);
		}
	}
	UE_LOG(LogRTSRepairCellTest, Display, TEXT("RTS_REPAIRCELL_TEST START hosts=%d anchor=%s dump=%d"), M_Hosts.Num(),
	       *M_Anchor.ToCompactString(), bM_IsDumpOnly ? 1 : 0);
	EnterPhase(EFieldKitRepairCellTestPhase::BeforeResearch);
}

bool UFieldKitRepairCellTestSubsystem::SpawnHost(FFieldKitRepairCellHost& Host, const int32 SlotIndex)
{
	using namespace FieldKitRepairCellTestPrivate;
	const int32 Row = SlotIndex / HostsPerRow;
	const int32 Column = SlotIndex % HostsPerRow;
	const FVector2D Spot(M_Anchor.X - Row * RowSpacing, M_Anchor.Y + Column * HostSpacing);
	FVector Ground;
	if (not GetGroundAt(Spot, Ground))
	{
		Ground = FVector(Spot.X, Spot.Y, M_Anchor.Z);
	}
	Host.Tank = Cast<ATankMaster>(SpawnUnitForPlayer(Host.ClassPath, FTransform(Ground + FVector(0.f, 0.f, UnitLift)), 1));
	return Host.Tank.IsValid();
}

void UFieldKitRepairCellTestSubsystem::TickBeforeResearch()
{
	using namespace FieldKitRepairCellTestPrivate;
	const float SettleSeconds = bM_IsDumpOnly ? DumpSettleSeconds : BeforeResearchSeconds;
	if (GetNow() - M_PhaseStartSeconds < SettleSeconds)
	{
		return;
	}
	if (bM_IsDumpOnly)
	{
		DumpVehicleClasses();
		for (const FFieldKitRepairCellHost& Host : M_Hosts)
		{
			DumpHostMeshes(Host);
		}
		Check(true, TEXT("dump_written"));
		Finish();
		return;
	}
	for (const FFieldKitRepairCellHost& Host : M_Hosts)
	{
		if (Host.Tank.IsValid())
		{
			Check(GetCells(Host.Tank.Get()).IsEmpty(), TEXT("no_cell_before_research"), Host.Label);
		}
	}
	ResearchKit();
	for (int32 HostIndex = 0; HostIndex < M_Hosts.Num(); ++HostIndex)
	{
		if (M_Hosts[HostIndex].bSpawnedAfterResearch)
		{
			Check(SpawnHost(M_Hosts[HostIndex], HostIndex), TEXT("spawned_host_after_research"),
			      M_Hosts[HostIndex].Label);
		}
	}
	EnterPhase(EFieldKitRepairCellTestPhase::WaitingForCells);
}

void UFieldKitRepairCellTestSubsystem::ResearchKit()
{
	using namespace FieldKitRepairCellTestPrivate;
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	Check(bInControllerMap, TEXT("kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	if (not bInControllerMap || not IsValid(TechManager))
	{
		return;
	}
	TechManager->OnTechResearched(KitTechnology);
	UE_LOG(LogRTSRepairCellTest, Display, TEXT("RTS_REPAIRCELL_TEST research path=tech_manager"));
}

bool UFieldKitRepairCellTestSubsystem::GetIsEligible(const FFieldKitRepairCellHost& Host) const
{
	return Host.Role != EFieldKitRepairCellHostRole::Control;
}

void UFieldKitRepairCellTestSubsystem::TickWaitingForCells()
{
	using namespace FieldKitRepairCellTestPrivate;
	bool bAllPlaced = true;
	for (const FFieldKitRepairCellHost& Host : M_Hosts)
	{
		if (not GetIsEligible(Host) || not Host.Tank.IsValid())
		{
			continue;
		}
		const TArray<URadixRepairCellComponent*> Cells = GetCells(Host.Tank.Get());
		bAllPlaced &= Cells.Num() == 1 && IsValid(Cells[0]->GetCellHullMeshComponent());
	}
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	if ((not bAllPlaced || Elapsed < CellSettleSeconds) && Elapsed < CellTimeoutSeconds)
	{
		return;
	}
	for (const FFieldKitRepairCellHost& Host : M_Hosts)
	{
		CheckCellAfterResearch(Host);
		CheckRepeatedStartAddsNothing(Host);
		CaptureHost(Host);
	}
	HitHosts();
	EnterPhase(EFieldKitRepairCellTestPhase::Repairing);
}

void UFieldKitRepairCellTestSubsystem::CheckCellAfterResearch(const FFieldKitRepairCellHost& Host)
{
	if (not Host.Tank.IsValid())
	{
		Check(false, TEXT("host_alive"), Host.Label);
		return;
	}
	const TArray<URadixRepairCellComponent*> Cells = GetCells(Host.Tank.Get());
	if (not GetIsEligible(Host))
	{
		Check(Cells.IsEmpty(), TEXT("control_has_no_cell"), Host.Label);
		return;
	}
	Check(Cells.Num() == 1, TEXT("one_cell"), FString::Printf(TEXT("%s count=%d"), *Host.Label, Cells.Num()));
	if (Cells.IsEmpty())
	{
		DumpHostMeshes(Host);
		return;
	}
	const URadixRepairCellComponent* Cell = Cells[0];
	const UStaticMeshComponent* CellMesh = Cell->GetCellMeshComponent();
	const UMeshComponent* HullMesh = Cell->GetCellHullMeshComponent();
	const bool bPlaced = IsValid(CellMesh) && IsValid(HullMesh) && HullMesh->GetOwner() == Host.Tank.Get()
		&& CellMesh->GetAttachParent() == HullMesh;
	if (not bPlaced)
	{
		DumpHostMeshes(Host);
	}
	const FTransform TankTransform = Host.Tank->GetActorTransform();
	Check(bPlaced, TEXT("cell_on_hull_mesh"), FString::Printf(TEXT("%s hull=%s cell_local=%s"), *Host.Label,
		      *FieldKitRepairCellTestPrivate::GetMeshAssetName(HullMesh),
		      IsValid(CellMesh) ? *TankTransform.InverseTransformPosition(CellMesh->GetComponentLocation()).ToCompactString()
		      : TEXT("none")));
	if (not bPlaced)
	{
		return;
	}
	Check(CellMesh->IsVisible() && CellMesh->GetStaticMesh() == Cell->GetSettings().CellMesh, TEXT("cell_visible"),
	      FString::Printf(TEXT("%s mesh=%s bounds=%s"), *Host.Label, *GetNameSafe(CellMesh->GetStaticMesh()),
	                      *CellMesh->Bounds.BoxExtent.ToCompactString()));
	CheckCellIsClean(Host, *Cell);
}

void UFieldKitRepairCellTestSubsystem::CheckCellIsClean(const FFieldKitRepairCellHost& Host,
                                                        const URadixRepairCellComponent& Cell)
{
	const UStaticMeshComponent* CellMesh = Cell.GetCellMeshComponent();
	const bool bClean = CellMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision
		&& not CellMesh->CanEverAffectNavigation() && not CellMesh->bUseAttachParentBound;
	Check(bClean, TEXT("no_collision_or_navigation"), Host.Label);
}

void UFieldKitRepairCellTestSubsystem::CheckRepeatedStartAddsNothing(const FFieldKitRepairCellHost& Host)
{
	if (not GetIsEligible(Host) || not Host.Tank.IsValid())
	{
		return;
	}
	TArray<URadixRepairCellComponent*> Cells = GetCells(Host.Tank.Get());
	if (Cells.IsEmpty())
	{
		return;
	}
	Cells[0]->StartCell(Cells[0]->GetSettings());
	TArray<UStaticMeshComponent*> StaticMeshes;
	Host.Tank->GetComponents<UStaticMeshComponent>(StaticMeshes);
	int32 CellMeshCount = 0;
	for (const UStaticMeshComponent* StaticMesh : StaticMeshes)
	{
		CellMeshCount += StaticMesh->GetStaticMesh() == Cells[0]->GetSettings().CellMesh ? 1 : 0;
	}
	Check(GetCells(Host.Tank.Get()).Num() == 1 && CellMeshCount == 1, TEXT("repeated_start_adds_nothing"),
	      FString::Printf(TEXT("%s cell_meshes=%d"), *Host.Label, CellMeshCount));
}

void UFieldKitRepairCellTestSubsystem::HitHosts()
{
	using namespace FieldKitRepairCellTestPrivate;
	for (FFieldKitRepairCellHost& Host : M_Hosts)
	{
		if (not Host.Tank.IsValid() || Host.Role == EFieldKitRepairCellHostRole::Control)
		{
			continue;
		}
		if (Host.Role == EFieldKitRepairCellHostRole::Killed)
		{
			const float MaxHealth = Host.Tank->FindComponentByClass<UHealthComponent>()->GetMaxHealth();
			Host.Tank->TakeDamage(MaxHealth * KillDamageMaxHealthMultiplier, FDamageEvent(), nullptr, nullptr);
			continue;
		}
		const bool bAboveCeiling = Host.Role == EFieldKitRepairCellHostRole::AboveCeiling;
		HitHost(Host, bAboveCeiling ? AboveCeilingHealthBeforeHit : RepairHealthBeforeHit);
	}
}

void UFieldKitRepairCellTestSubsystem::HitHost(FFieldKitRepairCellHost& Host, const float HealthFractionBeforeHit)
{
	using namespace FieldKitRepairCellTestPrivate;
	UHealthComponent* Health = Host.Tank->FindComponentByClass<UHealthComponent>();
	if (not IsValid(Health))
	{
		Check(false, TEXT("host_has_health"), Host.Label);
		return;
	}
	const bool bIsSecondHit = Host.LastHitSeconds >= 0.f;
	if (not bIsSecondHit)
	{
		Health->SetCurrentHealth(Health->GetMaxHealth() * HealthFractionBeforeHit);
	}
	// A real hit: the tank's damage path marks it in combat, as a shell would.
	const float HitFraction = bIsSecondHit ? SecondHitFractionOfMaxHealth : HitFractionOfMaxHealth;
	Host.Tank->TakeDamage(Health->GetMaxHealth() * HitFraction, FDamageEvent(), nullptr, nullptr);
	Host.HealthFractionAfterHit = GetHealthFraction(Host.Tank.Get());
	Host.HighestHealthFraction = FMath::Max(Host.HighestHealthFraction, Host.HealthFractionAfterHit);
	Host.LastHitSeconds = GetNow();
	UE_LOG(LogRTSRepairCellTest, Display, TEXT("RTS_REPAIRCELL_TEST hit %s health=%.3f second=%d"), *Host.Label,
	       Host.HealthFractionAfterHit, bIsSecondHit ? 1 : 0);
}

void UFieldKitRepairCellTestSubsystem::TickRepairing()
{
	using namespace FieldKitRepairCellTestPrivate;
	const float Elapsed = GetNow() - M_PhaseStartSeconds;
	for (FFieldKitRepairCellHost& Host : M_Hosts)
	{
		if (Host.Role == EFieldKitRepairCellHostRole::HitDuringRepair && not Host.bWasHitDuringRepair
			&& Elapsed >= SecondHitSeconds && Host.Tank.IsValid())
		{
			Check(GetHealthFraction(Host.Tank.Get()) > Host.HealthFractionAfterHit + HealthFractionTolerance,
			      TEXT("was_repairing_before_second_hit"), Host.Label);
			Host.bWasHitDuringRepair = true;
			HitHost(Host, 0.f);
		}
		TrackHostHealth(Host, Elapsed);
	}
	if (Elapsed < RepairPhaseSeconds)
	{
		return;
	}
	for (const FFieldKitRepairCellHost& Host : M_Hosts)
	{
		CheckHostAfterRepair(Host);
	}
	Finish();
}

void UFieldKitRepairCellTestSubsystem::TrackHostHealth(FFieldKitRepairCellHost& Host, const float Elapsed)
{
	using namespace FieldKitRepairCellTestPrivate;
	if (not Host.Tank.IsValid() || Host.LastHitSeconds < 0.f)
	{
		return;
	}
	const float HealthFraction = GetHealthFraction(Host.Tank.Get());
	Host.HighestHealthFraction = FMath::Max(Host.HighestHealthFraction, HealthFraction);
	const URadixRepairCellComponent* Cell = Host.Tank->FindComponentByClass<URadixRepairCellComponent>();
	const float QuietSeconds = IsValid(Cell) ? Cell->GetSettings().OutOfCombatSeconds : 0.f;
	const bool bInQuietPeriod = GetNow() - Host.LastHitSeconds < QuietSeconds - QuietPeriodSlackSeconds;
	if (bInQuietPeriod && HealthFraction > Host.HealthFractionAfterHit + HealthFractionTolerance)
	{
		Host.bHealedTooEarly = true;
	}
	const float Ceiling = IsValid(Cell) ? Cell->GetSettings().RepairCeilingFraction : 1.f;
	if (Host.ReachedCeilingSeconds < 0.f && HealthFraction >= Ceiling - HealthFractionTolerance)
	{
		Host.ReachedCeilingSeconds = Elapsed;
	}
}

void UFieldKitRepairCellTestSubsystem::CheckHostAfterRepair(const FFieldKitRepairCellHost& Host)
{
	using namespace FieldKitRepairCellTestPrivate;
	if (Host.Role == EFieldKitRepairCellHostRole::Control)
	{
		return;
	}
	if (Host.Role == EFieldKitRepairCellHostRole::Killed)
	{
		const bool bGone = not Host.Tank.IsValid();
		const float HealthFraction = bGone ? 0.f : GetHealthFraction(Host.Tank.Get());
		const URadixRepairCellComponent* Cell = bGone ? nullptr : Host.Tank->FindComponentByClass<URadixRepairCellComponent>();
		const bool bCellHidden = not IsValid(Cell) || not IsValid(Cell->GetCellMeshComponent())
			|| not Cell->GetCellMeshComponent()->IsVisible();
		Check(HealthFraction <= 0.f && bCellHidden, TEXT("killed_host_not_repaired"),
		      FString::Printf(TEXT("%s gone=%d health=%.3f cell_hidden=%d"), *Host.Label, bGone ? 1 : 0, HealthFraction,
		                      bCellHidden ? 1 : 0));
		return;
	}
	if (not Host.Tank.IsValid())
	{
		Check(false, TEXT("host_alive_after_repair"), Host.Label);
		return;
	}
	const URadixRepairCellComponent* Cell = Host.Tank->FindComponentByClass<URadixRepairCellComponent>();
	const float Ceiling = IsValid(Cell) ? Cell->GetSettings().RepairCeilingFraction : 0.f;
	const float HealthFraction = GetHealthFraction(Host.Tank.Get());
	const FString Details = FString::Printf(TEXT("%s health=%.4f highest=%.4f after_hit=%.4f reached_at=%.1f"),
	                                        *Host.Label, HealthFraction, Host.HighestHealthFraction,
	                                        Host.HealthFractionAfterHit, Host.ReachedCeilingSeconds);
	if (Host.Role == EFieldKitRepairCellHostRole::AboveCeiling)
	{
		Check(FMath::IsNearlyEqual(HealthFraction, Host.HealthFractionAfterHit, HealthFractionTolerance),
		      TEXT("above_ceiling_unchanged"), Details);
		return;
	}
	if (Host.Role == EFieldKitRepairCellHostRole::OwnSelfRepair)
	{
		// Its own repair runs in combat and past the ceiling; the cell only adds below the ceiling.
		Check(HealthFraction >= Ceiling - HealthFractionTolerance, TEXT("own_self_repair_at_or_above_ceiling"), Details);
		return;
	}
	Check(not Host.bHealedTooEarly, TEXT("no_repair_during_quiet_period"), Details);
	Check(FMath::Abs(HealthFraction - Ceiling) <= HealthFractionTolerance, TEXT("repaired_to_ceiling"), Details);
	Check(Host.HighestHealthFraction <= Ceiling + HealthFractionTolerance, TEXT("never_above_ceiling"), Details);
}

float UFieldKitRepairCellTestSubsystem::GetHealthFraction(const ATankMaster* Tank) const
{
	const UHealthComponent* Health = IsValid(Tank) ? Tank->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(Health) || Health->GetMaxHealth() <= 0.f)
	{
		return 0.f;
	}
	return Health->GetCurrentHealth() / Health->GetMaxHealth();
}

TArray<URadixRepairCellComponent*> UFieldKitRepairCellTestSubsystem::GetCells(const AActor* Tank) const
{
	TArray<URadixRepairCellComponent*> Cells;
	if (IsValid(Tank))
	{
		Tank->GetComponents<URadixRepairCellComponent>(Cells);
	}
	return Cells;
}

void UFieldKitRepairCellTestSubsystem::DumpVehicleClasses() const
{
	using namespace FieldKitRepairCellTestPrivate;
	const IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	TArray<FAssetData> Assets;
	AssetRegistry.GetAssetsByPath(FName(VehicleRoot), Assets, true);
	for (const FAssetData& Asset : Assets)
	{
		if (Asset.AssetClassPath.GetAssetName() != TEXT("Blueprint"))
		{
			continue;
		}
		const FString ClassPath = Asset.PackageName.ToString() + TEXT(".") + Asset.AssetName.ToString() + TEXT("_C");
		UClass* VehicleClass = LoadClass<ATankMaster>(nullptr, *ClassPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (not IsValid(VehicleClass))
		{
			continue;
		}
		const URTSComponent* RTSComponent = FindRTSComponentTemplate(VehicleClass);
		const FString Subtype = IsValid(RTSComponent)
			? UEnum::GetValueAsString(RTSComponent->GetSubtypeAsTankSubtype())
			: TEXT("none");
		UE_LOG(LogRTSRepairCellTest, Display, TEXT("RTS_REPAIRCELL_TEST CLASS %s subtype=%s parent=%s"), *ClassPath,
		       *Subtype, *GetNameSafe(VehicleClass->GetSuperClass()));
	}
}

void UFieldKitRepairCellTestSubsystem::DumpHostMeshes(const FFieldKitRepairCellHost& Host) const
{
	using namespace FieldKitRepairCellTestPrivate;
	if (not Host.Tank.IsValid())
	{
		return;
	}
	const FTransform TankTransform = Host.Tank->GetActorTransform();
	TArray<AActor*> Actors = {Host.Tank.Get()};
	Host.Tank->GetAttachedActors(Actors, false, true);
	for (const AActor* Actor : Actors)
	{
		TArray<UMeshComponent*> Meshes;
		Actor->GetComponents<UMeshComponent>(Meshes);
		for (const UMeshComponent* Mesh : Meshes)
		{
			const FTransform Local = Mesh->GetComponentTransform().GetRelativeTransform(TankTransform);
			UE_LOG(LogRTSRepairCellTest, Display,
			       TEXT("RTS_REPAIRCELL_TEST MESH %s actor=%s component=%s parent=%s socket=%s asset=%s visible=%d %s"
				       " bounds_center=%s bounds_extent=%s"),
			       *Host.Label, *Actor->GetClass()->GetName(), *Mesh->GetName(), *GetNameSafe(Mesh->GetAttachParent()),
			       *Mesh->GetAttachSocketName().ToString(), *GetMeshAssetName(Mesh), Mesh->IsVisible() ? 1 : 0,
			       *FormatTransform(Local),
			       *TankTransform.InverseTransformPosition(Mesh->Bounds.Origin).ToCompactString(),
			       *Mesh->Bounds.BoxExtent.ToCompactString());
		}
	}
}

bool UFieldKitRepairCellTestSubsystem::GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const
{
	using namespace FieldKitRepairCellTestPrivate;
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

AActor* UFieldKitRepairCellTestSubsystem::SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform,
                                                             const uint8 OwningPlayer) const
{
	using namespace FieldKitRepairCellTestPrivate;
	UWorld* World = GetWorld();
	UClass* UnitClass = LoadClass<AActor>(nullptr, *ClassPath);
	if (not IsValid(World) || not IsValid(UnitClass))
	{
		UE_LOG(LogRTSRepairCellTest, Error, TEXT("RTS_REPAIRCELL_TEST cannot load %s"), *ClassPath);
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

void UFieldKitRepairCellTestSubsystem::CaptureHost(const FFieldKitRepairCellHost& Host)
{
	if (not M_CaptureRig.GetIsEnabled() || not Host.Tank.IsValid())
	{
		return;
	}
	const TArray<FB4HowitzerCameraView> Views = {
		{TEXT("RearQuarter"), FVector(-640.f, -420.f, 520.f), FVector(-90.f, 0.f, 170.f), 45.f},
		{TEXT("Side"), FVector(-80.f, -760.f, 300.f), FVector(-80.f, 0.f, 170.f), 50.f},
		{TEXT("Top"), FVector(-150.f, -30.f, 950.f), FVector(-80.f, 0.f, 150.f), 50.f},
	};
	M_CaptureRig.CaptureViews(*GetWorld(), Host.Tank->GetActorTransform(), Views, Host.Label);
}

#else

bool UFieldKitRepairCellTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UFieldKitRepairCellTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UFieldKitRepairCellTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFieldKitRepairCellTestSubsystem, STATGROUP_Tickables);
}

#endif
