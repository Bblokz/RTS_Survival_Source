// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleModuleMountTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Damage/TankEngineFire/TankEngineFireBehaviour.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleMountLayouts.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSModuleMount, Log, All);

namespace VehicleModuleMountTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("VehicleModuleMountValidate");
	const TCHAR* const LocationSwitch = TEXT("VehicleModuleMountAt=");
	// One tank per layout group, through both master Blueprints that install modules.
	const TCHAR* const TankClassPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/"
			"Rus_Vehicle_T3485.Rus_Vehicle_T3485_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/"
			"Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/"
			"Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/"
			"Rus_Vehicle_IS-2.Rus_Vehicle_IS-2_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Puma/"
			"Ger_ArmoredCar_Puma.Ger_ArmoredCar_Puma_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Kettenkrad/"
			"Ger_ArmoredCar_Kettenkrad.Ger_ArmoredCar_Kettenkrad_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz251_Transport/"
			"Ger_ArmoredCar_251_Transport.Ger_ArmoredCar_251_Transport_C")
	};
	constexpr uint8 PlayerOwner = 1;
	constexpr float TankSpacing = 1500.f;
	// Second, untouched row for the destroy checks so the routing volleys cannot pre-wreck or pre-ignite it.
	constexpr float DestroyRowOffset = 2000.f;

	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr double MaxRunRealSeconds = 300.0;
	constexpr float MaxModuleSetupSeconds = 20.f;
	constexpr float BehaviourSettleSeconds = 1.f;

	// Penetrating 75 mm hit; the lowest facing chance is 15%, so 128 misses in a row is about one in a billion.
	constexpr float EffectiveArmor = 50.f;
	constexpr float HitDamage = 400.f;
	constexpr float HitCalibreMm = 75.f;
	constexpr int32 ImpactsPerPlate = 128;
	constexpr float DestroyingDamage = 1000000.f;

	constexpr int32 TransmissionModuleId = VehicleModuleBalance::SlotOffset::Transmission;
	constexpr int32 FirstFuelTankModuleId = VehicleModuleBalance::SlotOffset::FuelTank;
	constexpr int32 SecondFuelTankModuleId = VehicleModuleBalance::SlotOffset::FuelTank + 1;
}

// ---------------------------------------------------------------------------------------------------------------
// Subsystem lifecycle

bool UVehicleModuleMountTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), VehicleModuleMountTestPrivate::ValidateSwitch);
}

void UVehicleModuleMountTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Error dialogs stall unattended runs; they still reach the log.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	bM_IsActive = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	UE_LOG(LogRTSModuleMount, Display, TEXT("RTS_MODULEMOUNT started"));
}

void UVehicleModuleMountTestSubsystem::Deinitialize()
{
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	Super::Deinitialize();
}

TStatId UVehicleModuleMountTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleModuleMountTestSubsystem, STATGROUP_Tickables);
}

float UVehicleModuleMountTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

float UVehicleModuleMountTestSubsystem::GetSecondsInStep() const
{
	return GetGameSeconds() - M_StepStartGameSeconds;
}

void UVehicleModuleMountTestSubsystem::EnterStep(const EVehicleModuleMountTestStep NewStep)
{
	M_Step = NewStep;
	M_StepStartGameSeconds = GetGameSeconds();
}

void UVehicleModuleMountTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	(bCondition ? M_PassedCheckCount : M_FailedCheckCount)++;
	UE_LOG(LogRTSModuleMount, Display, TEXT("RTS_MODULEMOUNT check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UVehicleModuleMountTestSubsystem::Finish(const TCHAR* Reason)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	EnterStep(EVehicleModuleMountTestStep::Done);
	UE_LOG(LogRTSModuleMount, Display, TEXT("RTS_MODULEMOUNT RESULT %s passed=%d failed=%d reason=%s real_s=%.0f"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount, Reason,
	       FPlatformTime::Seconds() - M_StartRealSeconds);
	FPlatformMisc::RequestExit(false, TEXT("VehicleModuleMountTest"));
}

void UVehicleModuleMountTestSubsystem::Tick(const float DeltaTime)
{
	using namespace VehicleModuleMountTestPrivate;
	UWorld* World = GetWorld();
	if (not bM_IsActive || bM_IsFinished || not IsValid(World))
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds() - M_StartRealSeconds;
	if (M_Step == EVehicleModuleMountTestStep::WaitingForGameStart)
	{
		TickWaitingForGameStart(RealSeconds);
		return;
	}
	FGrenadeTestHelpers::KeepGameRunning(*World, M_PlayerController.Get());
	if (RealSeconds > MaxRunRealSeconds)
	{
		Check(false, TEXT("finished_in_time"), TEXT(""));
		Finish(TEXT("timeout"));
		return;
	}
	switch (M_Step)
	{
	case EVehicleModuleMountTestStep::WaitingForModules:
		TickWaitingForModules();
		break;
	case EVehicleModuleMountTestStep::WaitingForBehaviours:
		TickWaitingForBehaviours();
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Steps

void UVehicleModuleMountTestSubsystem::TickWaitingForGameStart(const double RealSeconds)
{
	using namespace VehicleModuleMountTestPrivate;
	if (RealSeconds > MaxStartRealSeconds)
	{
		Check(false, TEXT("game_started"), TEXT(""));
		Finish(TEXT("no_start"));
		return;
	}
	UWorld& World = *GetWorld();
	if (RealSeconds < HudBuildSeconds || not FGrenadeTestHelpers::TryStartGame(World, M_PlayerController))
	{
		return;
	}
	if (not FGrenadeTestHelpers::FindTestSpot(World, LocationSwitch, M_Centre))
	{
		Check(false, TEXT("test_spot_found"), TEXT("pass -VehicleModuleMountAt=X,Y"));
		Finish(TEXT("no_spot"));
		return;
	}
	SpawnTankRow(World, 0.f, M_Tanks);
	SpawnTankRow(World, DestroyRowOffset, M_DestroyTanks);
	EnterStep(EVehicleModuleMountTestStep::WaitingForModules);
}

void UVehicleModuleMountTestSubsystem::SpawnTankRow(UWorld& World, const float RowOffsetX,
                                                    TArray<TWeakObjectPtr<ATankMaster>>& OutRow)
{
	using namespace VehicleModuleMountTestPrivate;
	int32 TankIndex = 0;
	for (const TCHAR* const ClassPath : TankClassPaths)
	{
		const FVector Location = M_Centre + FVector(RowOffsetX, TankSpacing * TankIndex++, 0.f);
		ATankMaster* Tank = Cast<ATankMaster>(FGrenadeTestHelpers::SpawnUnitForPlayer(
			World, ClassPath, FTransform(FRotator::ZeroRotator, Location), PlayerOwner));
		Check(IsValid(Tank), TEXT("tank_spawned"), ClassPath);
		OutRow.Add(Tank);
	}
}

bool UVehicleModuleMountTestSubsystem::GetAreRowModulesFinalized(const TArray<TWeakObjectPtr<ATankMaster>>& Row)
{
	for (const TWeakObjectPtr<ATankMaster>& WeakTank : Row)
	{
		const ATankMaster* Tank = WeakTank.Get();
		const UArmorCalculation* Armor = IsValid(Tank) ? Tank->GetVehicleModuleArmor() : nullptr;
		if (not IsValid(Armor) || not Armor->GetAreModulesFinalized())
		{
			return false;
		}
	}
	return true;
}

UArmorCalculation* UVehicleModuleMountTestSubsystem::GetReadyArmor(const TWeakObjectPtr<ATankMaster>& WeakTank)
{
	ATankMaster* Tank = WeakTank.Get();
	UArmorCalculation* Armor = IsValid(Tank) ? Tank->GetVehicleModuleArmor() : nullptr;
	const bool bReady = IsValid(Armor) && Armor->GetAreModulesFinalized();
	Check(bReady, TEXT("modules_finalized"), IsValid(Tank) ? GetTankLabel(*Tank) : TEXT("missing tank"));
	return bReady ? Armor : nullptr;
}

void UVehicleModuleMountTestSubsystem::TickWaitingForModules()
{
	const bool bAllFinalized = GetAreRowModulesFinalized(M_Tanks) && GetAreRowModulesFinalized(M_DestroyTanks);
	if (not bAllFinalized && GetSecondsInStep() < VehicleModuleMountTestPrivate::MaxModuleSetupSeconds)
	{
		return;
	}
	for (const TWeakObjectPtr<ATankMaster>& WeakTank : M_Tanks)
	{
		UArmorCalculation* Armor = GetReadyArmor(WeakTank);
		if (not IsValid(Armor))
		{
			continue;
		}
		CheckTankMounts(*WeakTank.Get(), *Armor);
		CheckTankPlateRouting(*WeakTank.Get(), *Armor);
	}
	for (const TWeakObjectPtr<ATankMaster>& WeakTank : M_DestroyTanks)
	{
		UArmorCalculation* Armor = GetReadyArmor(WeakTank);
		if (not IsValid(Armor))
		{
			continue;
		}
		CheckTankMounts(*WeakTank.Get(), *Armor);
		DestroyMountedModules(*WeakTank.Get(), *Armor);
	}
	EnterStep(EVehicleModuleMountTestStep::WaitingForBehaviours);
}

void UVehicleModuleMountTestSubsystem::TickWaitingForBehaviours()
{
	using namespace VehicleModuleMountTestPrivate;
	if (GetSecondsInStep() < BehaviourSettleSeconds)
	{
		return;
	}
	for (const TWeakObjectPtr<ATankMaster>& WeakTank : M_DestroyTanks)
	{
		const ATankMaster* Tank = WeakTank.Get();
		const UArmorCalculation* Armor = IsValid(Tank) ? Tank->GetVehicleModuleArmor() : nullptr;
		if (not IsValid(Armor))
		{
			Check(false, TEXT("destroy_row_tank_survives"), TEXT(""));
			continue;
		}
		if (not Armor->GetModuleSnapshot(TransmissionModuleId).bInstalled)
		{
			continue;
		}
		Check(GetHasTransmissionBehaviour(*Tank), TEXT("destroyed_transmission_applies_its_behaviour"),
		      GetTankLabel(*Tank));
	}

	int32 FuelFires = 0;
	for (const TWeakObjectPtr<ATankMaster>& WeakTank : M_FuelFireCandidates)
	{
		const ATankMaster* Tank = WeakTank.Get();
		const bool bBurning = IsValid(Tank) && GetIsBurning(*Tank);
		FuelFires += bBurning ? 1 : 0;
		UE_LOG(LogRTSModuleMount, Display, TEXT("RTS_MODULEMOUNT fuel_fire %s burning=%d"),
		       IsValid(Tank) ? *GetTankLabel(*Tank) : TEXT("-"), bBurning ? 1 : 0);
	}
	// Destroyed fuel tanks ignite 60% of the time; with several tanks at least one fire is all but certain.
	Check(M_FuelFireCandidates.Num() > 0 && FuelFires > 0, TEXT("destroyed_fuel_tanks_start_fires"),
	      FString::Printf(TEXT("fires=%d of %d"), FuelFires, M_FuelFireCandidates.Num()));
	Finish(TEXT("done"));
}

// ---------------------------------------------------------------------------------------------------------------
// Checks

void UVehicleModuleMountTestSubsystem::CheckTankMounts(ATankMaster& Tank, UArmorCalculation& Armor)
{
	using namespace VehicleModuleMountTestPrivate;
	const URTSComponent* RTSComponent = Tank.FindComponentByClass<URTSComponent>();
	const ETankSubtype Subtype = IsValid(RTSComponent) ? RTSComponent->GetSubtypeAsTankSubtype() : ETankSubtype::Tank_None;
	FVehicleModuleMountLayout Expected;
	Check(VehicleModuleMountLayouts::TryGetMountLayout(Subtype, Expected), TEXT("subtype_has_layout"),
	      GetTankLabel(Tank));
	const TPair<int32, EVehicleModuleMount> Slots[] = {
		{TransmissionModuleId, Expected.TransmissionMount},
		{FirstFuelTankModuleId, Expected.FirstFuelTankMount},
		{SecondFuelTankModuleId, Expected.SecondFuelTankMount}
	};
	for (const TPair<int32, EVehicleModuleMount>& Slot : Slots)
	{
		const FVehicleModuleSnapshot Snapshot = Armor.GetModuleSnapshot(Slot.Key);
		const bool bShouldBeInstalled = Slot.Value != EVehicleModuleMount::Unspecified;
		const bool bMatches = Snapshot.bInstalled == bShouldBeInstalled
			&& (not bShouldBeInstalled || Snapshot.Mount == Slot.Value);
		Check(bMatches, TEXT("mounted_module_matches_layout"), FString::Printf(
			      TEXT("%s slot=%d expected=%s installed=%d mount=%s hp=%.0f"), *GetTankLabel(Tank), Slot.Key,
			      *UEnum::GetValueAsString(Slot.Value), Snapshot.bInstalled ? 1 : 0,
			      *UEnum::GetValueAsString(Snapshot.Mount), Snapshot.MaxHp));
	}
}

void UVehicleModuleMountTestSubsystem::CheckTankPlateRouting(const ATankMaster& Tank, UArmorCalculation& Armor)
{
	using namespace VehicleModuleMountTestPrivate;
	TArray<int32> MountedIds;
	for (const int32 ModuleId : {TransmissionModuleId, FirstFuelTankModuleId, SecondFuelTankModuleId})
	{
		if (Armor.GetModuleSnapshot(ModuleId).bInstalled)
		{
			MountedIds.Add(ModuleId);
		}
	}
	// Every module first takes fire from the plates that face away from it; only then from its own side.
	for (const int32 ModuleId : MountedIds)
	{
		const EVehicleModuleMount Mount = Armor.GetModuleMountForSlot(ModuleId);
		if (GetIsModuleHit(Armor, ModuleId))
		{
			continue;
		}
		HitPlates(Armor, GetNonFacingPlates(Mount), ImpactsPerPlate);
		Check(not GetIsModuleHit(Armor, ModuleId), TEXT("non_facing_plates_never_reach_module"), FString::Printf(
			      TEXT("%s slot=%d mount=%s"), *GetTankLabel(Tank), ModuleId, *UEnum::GetValueAsString(Mount)));
	}
	for (const int32 ModuleId : MountedIds)
	{
		const EVehicleModuleMount Mount = Armor.GetModuleMountForSlot(ModuleId);
		for (const EArmorPlate Plate : GetFacingPlates(Mount))
		{
			if (GetIsModuleHit(Armor, ModuleId))
			{
				break;
			}
			HitPlates(Armor, {Plate}, ImpactsPerPlate);
		}
		const FVehicleModuleSnapshot Snapshot = Armor.GetModuleSnapshot(ModuleId);
		Check(Snapshot.CurrentHp < Snapshot.MaxHp, TEXT("facing_plates_damage_module"), FString::Printf(
			      TEXT("%s slot=%d mount=%s hp=%.0f/%.0f state=%s"), *GetTankLabel(Tank), ModuleId,
			      *UEnum::GetValueAsString(Mount), Snapshot.CurrentHp, Snapshot.MaxHp,
			      *UEnum::GetValueAsString(Snapshot.State)));
	}
}

void UVehicleModuleMountTestSubsystem::DestroyMountedModules(ATankMaster& Tank, UArmorCalculation& Armor)
{
	using namespace VehicleModuleMountTestPrivate;
	if (Armor.GetModuleSnapshot(TransmissionModuleId).bInstalled)
	{
		Armor.DamageModule(TransmissionModuleId, DestroyingDamage);
		Check(Armor.GetModuleSnapshot(TransmissionModuleId).State == EVehicleModuleState::Destroyed,
		      TEXT("transmission_can_be_destroyed"), GetTankLabel(Tank));
	}
	if (not Armor.GetModuleSnapshot(FirstFuelTankModuleId).bInstalled)
	{
		return;
	}
	// Plate hits may already have set the engine or fuel alight; only tanks not burning yet show a fuel fire.
	if (not GetIsBurning(Tank) && Armor.GetModuleSnapshot(FirstFuelTankModuleId).State != EVehicleModuleState::Destroyed)
	{
		M_FuelFireCandidates.Add(&Tank);
	}
	Armor.DamageModule(FirstFuelTankModuleId, DestroyingDamage);
	Check(Armor.GetModuleSnapshot(FirstFuelTankModuleId).State == EVehicleModuleState::Destroyed,
	      TEXT("fuel_tank_can_be_destroyed"), GetTankLabel(Tank));
}

// ---------------------------------------------------------------------------------------------------------------
// Helpers

bool UVehicleModuleMountTestSubsystem::GetIsModuleHit(const UArmorCalculation& Armor, const int32 ModuleId)
{
	const FVehicleModuleSnapshot Snapshot = Armor.GetModuleSnapshot(ModuleId);
	return Snapshot.CurrentHp < Snapshot.MaxHp;
}

void UVehicleModuleMountTestSubsystem::HitPlates(UArmorCalculation& Armor, const TArray<EArmorPlate>& Plates,
                                                 const int32 ImpactsPerPlate)
{
	using namespace VehicleModuleMountTestPrivate;
	for (const EArmorPlate Plate : Plates)
	{
		for (int32 ImpactIndex = 0; ImpactIndex < ImpactsPerPlate; ++ImpactIndex)
		{
			Armor.CalculateModuleDamage(Plate, EffectiveArmor, true, HitDamage, HitDamage, HitCalibreMm);
		}
	}
}

TArray<EArmorPlate> UVehicleModuleMountTestSubsystem::GetFacingPlates(const EVehicleModuleMount Mount)
{
	switch (Mount)
	{
	case EVehicleModuleMount::Front:
		return {EArmorPlate::Plate_Front, EArmorPlate::Plate_FrontUpperGlacis, EArmorPlate::Plate_FrontLowerGlacis};
	case EVehicleModuleMount::Rear:
		return {EArmorPlate::Plate_Rear, EArmorPlate::Plate_RearUpperGlacis, EArmorPlate::Plate_RearLowerGlacis};
	case EVehicleModuleMount::Left:
		return {EArmorPlate::Plate_SideLeft, EArmorPlate::Plate_SideLowerLeft};
	case EVehicleModuleMount::Right:
		return {EArmorPlate::Plate_SideRight, EArmorPlate::Plate_SideLowerRight};
	case EVehicleModuleMount::BothSides:
		return {EArmorPlate::Plate_SideLeft, EArmorPlate::Plate_SideLowerLeft, EArmorPlate::Plate_SideRight,
		        EArmorPlate::Plate_SideLowerRight};
	default:
		return {};
	}
}

TArray<EArmorPlate> UVehicleModuleMountTestSubsystem::GetNonFacingPlates(const EVehicleModuleMount Mount)
{
	switch (Mount)
	{
	case EVehicleModuleMount::Front:
		return GetFacingPlates(EVehicleModuleMount::Rear);
	case EVehicleModuleMount::Rear:
		return GetFacingPlates(EVehicleModuleMount::Front);
	case EVehicleModuleMount::Left:
		return GetFacingPlates(EVehicleModuleMount::Right);
	case EVehicleModuleMount::Right:
		return GetFacingPlates(EVehicleModuleMount::Left);
	case EVehicleModuleMount::BothSides:
		{
			TArray<EArmorPlate> Plates = GetFacingPlates(EVehicleModuleMount::Front);
			Plates.Append(GetFacingPlates(EVehicleModuleMount::Rear));
			return Plates;
		}
	default:
		return {};
	}
}

bool UVehicleModuleMountTestSubsystem::GetIsBurning(const ATankMaster& Tank)
{
	const UBehaviourComp* Behaviours = Tank.FindComponentByClass<UBehaviourComp>();
	if (not IsValid(Behaviours))
	{
		return false;
	}
	for (const UBehaviour* Behaviour : Behaviours->GetBehaviours())
	{
		if (IsValid(Behaviour) && Behaviour->IsA<UTankEngineFireBehaviour>())
		{
			return true;
		}
	}
	return false;
}

bool UVehicleModuleMountTestSubsystem::GetHasTransmissionBehaviour(const ATankMaster& Tank)
{
	const UBehaviourComp* Behaviours = Tank.FindComponentByClass<UBehaviourComp>();
	if (not IsValid(Behaviours))
	{
		return false;
	}
	for (const UBehaviour* Behaviour : Behaviours->GetBehaviours())
	{
		if (IsValid(Behaviour) && Behaviour->GetClass()->GetName().Contains(TEXT("DestroyedTransmission")))
		{
			return true;
		}
	}
	return false;
}

FString UVehicleModuleMountTestSubsystem::GetTankLabel(const ATankMaster& Tank)
{
	const URTSComponent* RTSComponent = Tank.FindComponentByClass<URTSComponent>();
	return FString::Printf(TEXT("%s(%s)"), *Tank.GetClass()->GetName(),
	                       IsValid(RTSComponent)
		                       ? *UEnum::GetValueAsString(RTSComponent->GetSubtypeAsTankSubtype())
		                       : TEXT("-"));
}

#else

bool UVehicleModuleMountTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UVehicleModuleMountTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void UVehicleModuleMountTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UVehicleModuleMountTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UVehicleModuleMountTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleModuleMountTestSubsystem, STATGROUP_Tickables);
}

#endif
