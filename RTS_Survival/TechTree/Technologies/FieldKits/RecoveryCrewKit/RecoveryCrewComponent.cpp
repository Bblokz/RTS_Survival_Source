// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "RecoveryCrewComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/RepairCrewBehaviour.h"

#include "NavigationSystem.h"
#include "TimerManager.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairHelpers/RepairHelpers.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace RecoveryCrewPrivate
{
	// How far round the wanted post the navmesh is searched for a spot the crew can stand on.
	const FVector PostProjectionExtent(400.f, 400.f, 600.f);
	// Without a trainer exit the post goes this many post offsets to the factory's side.
	constexpr float FallbackPostOffsetMultiplier = 2.f;
}

URecoveryCrewComponent::URecoveryCrewComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URecoveryCrewComponent::ApplyKit(const FRecoveryCrewSettings& Settings)
{
	M_Settings = Settings;
	if (bM_IsKitApplied)
	{
		return;
	}
	M_Factory = Cast<ANomadicVehicle>(GetOwner());
	if (not GetIsValidFactory())
	{
		return;
	}
	bM_IsKitApplied = true;
	BindToFactory();
	TrySpawnCrew();
}

FVector URecoveryCrewComponent::GetCrewPostLocation() const
{
	using namespace RecoveryCrewPrivate;
	if (not GetIsValidFactory())
	{
		return FVector::ZeroVector;
	}
	const ANomadicVehicle* Factory = M_Factory.Get();
	FVector WantedPost = Factory->GetActorLocation()
		+ Factory->GetActorRightVector() * M_Settings.PostSideOffsetCm * FallbackPostOffsetMultiplier;
	// Beside the exit the factory's new vehicles come out of, not in their way.
	FTransform ExitTransform;
	if (const UTrainerComponent* Trainer = const_cast<ANomadicVehicle*>(Factory)->GetTrainerComponent();
		IsValid(Trainer) && Trainer->GetSpawnTransform(ExitTransform))
	{
		WantedPost = ExitTransform.GetLocation()
			+ ExitTransform.GetRotation().GetRightVector() * M_Settings.PostSideOffsetCm;
	}
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation OnNavMesh;
	if (NavigationSystem != nullptr
		&& NavigationSystem->ProjectPointToNavigation(WantedPost, OnNavMesh, PostProjectionExtent))
	{
		return OnNavMesh.Location;
	}
	return WantedPost;
}

void URecoveryCrewComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CrewTickHandle);
	}
	if (M_CrewClassLoadHandle.IsValid())
	{
		M_CrewClassLoadHandle->CancelHandle();
		M_CrewClassLoadHandle.Reset();
	}
	HideYardRadius();
	// When the level closes the world takes everything down by itself.
	if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
	{
		RemoveCrew();
	}
	UnbindFromFactory();
	Super::EndPlay(EndPlayReason);
}

void URecoveryCrewComponent::BindToFactory()
{
	ANomadicVehicle* Factory = M_Factory.Get();
	M_FinishedBuildingHandle = Factory->OnNomadFinishedConvertToBuilding.AddUObject(
		this, &URecoveryCrewComponent::OnFactoryFinishedBuilding);
	M_ConvertToVehicleHandle = Factory->OnNomadConvertToVehicle.AddUObject(
		this, &URecoveryCrewComponent::OnFactoryStartsPackingUp);
	M_CancelledConvertHandle = Factory->OnNomadCancelledConvertToVehicle.AddUObject(
		this, &URecoveryCrewComponent::OnFactoryPackUpCancelled);
	M_FactoryDiesHandle = Factory->OnUnitDies.AddUObject(this, &URecoveryCrewComponent::OnFactoryDies);

	USelectionComponent* Selection = Factory->GetSelectionComponent();
	if (not IsValid(Selection))
	{
		RTSFunctionLibrary::ReportError("Recovery Crews field kit: no selection component on " + Factory->GetName()
			+ "; the repair range disc will not show.");
		return;
	}
	M_FactorySelection = Selection;
	M_SelectedHandle = Selection->OnUnitSelected.AddUObject(this, &URecoveryCrewComponent::UpdateYardRadius);
	M_DeselectedHandle = Selection->OnUnitDeselected.AddUObject(this, &URecoveryCrewComponent::UpdateYardRadius);
}

void URecoveryCrewComponent::UnbindFromFactory()
{
	if (ANomadicVehicle* Factory = M_Factory.Get())
	{
		Factory->OnNomadFinishedConvertToBuilding.Remove(M_FinishedBuildingHandle);
		Factory->OnNomadConvertToVehicle.Remove(M_ConvertToVehicleHandle);
		Factory->OnNomadCancelledConvertToVehicle.Remove(M_CancelledConvertHandle);
		Factory->OnUnitDies.Remove(M_FactoryDiesHandle);
	}
	if (USelectionComponent* Selection = M_FactorySelection.Get())
	{
		Selection->OnUnitSelected.Remove(M_SelectedHandle);
		Selection->OnUnitDeselected.Remove(M_DeselectedHandle);
	}
	if (ASquadController* Crew = M_Crew.Get())
	{
		Crew->OnSquadFullyLoaded.Remove(M_CrewLoadedHandle);
	}
}

void URecoveryCrewComponent::OnFactoryFinishedBuilding()
{
	TrySpawnCrew();
}

void URecoveryCrewComponent::OnFactoryStartsPackingUp()
{
	RemoveCrew();
}

void URecoveryCrewComponent::OnFactoryPackUpCancelled()
{
	TrySpawnCrew();
}

void URecoveryCrewComponent::OnFactoryDies()
{
	RemoveCrew();
	// A dead factory never deploys again.
	bM_IsKitApplied = false;
	UnbindFromFactory();
}

void URecoveryCrewComponent::TrySpawnCrew()
{
	if (not bM_IsKitApplied || M_State != ERecoveryCrewState::NoCrew || not GetIsValidFactory()
		|| M_Factory->GetNomadicStatus() != ENomadStatus::Building)
	{
		return;
	}
	if (M_Settings.CrewSquadClass.IsNull())
	{
		RTSFunctionLibrary::ReportError("Recovery Crews field kit: no crew squad class set on the kit's TEBP.");
		return;
	}
	if (M_Settings.CrewSquadClass.IsValid())
	{
		SpawnCrewOfLoadedClass();
		return;
	}
	if (M_CrewClassLoadHandle.IsValid() && M_CrewClassLoadHandle->IsActive())
	{
		return;
	}
	FStreamableManager& StreamableManager = UAssetManager::GetStreamableManager();
	M_CrewClassLoadHandle = StreamableManager.RequestAsyncLoad(
		M_Settings.CrewSquadClass.ToSoftObjectPath(),
		FStreamableDelegate::CreateUObject(this, &URecoveryCrewComponent::SpawnCrewOfLoadedClass));
}

void URecoveryCrewComponent::SpawnCrewOfLoadedClass()
{
	M_CrewClassLoadHandle.Reset();
	// The factory may have packed up while the class loaded.
	if (not bM_IsKitApplied || M_State != ERecoveryCrewState::NoCrew || not GetIsValidFactory()
		|| M_Factory->GetNomadicStatus() != ENomadStatus::Building)
	{
		return;
	}
	UClass* CrewClass = M_Settings.CrewSquadClass.Get();
	UWorld* World = GetWorld();
	const URTSComponent* FactoryRTS = M_Factory->FindComponentByClass<URTSComponent>();
	if (not IsValid(CrewClass) || not IsValid(World) || not IsValid(FactoryRTS))
	{
		RTSFunctionLibrary::ReportError("Recovery Crews field kit: could not load the crew squad "
			+ M_Settings.CrewSquadClass.ToString() + " or the factory has no RTS component.");
		return;
	}
	const FVector Post = GetCrewPostLocation();
	const FRotator FacingAwayFromFactory(0.f, (Post - M_Factory->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw,
	                                     0.f);
	AActor* Spawned = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*World, CrewClass, FTransform(FacingAwayFromFactory, Post), FactoryRTS->GetOwningPlayer(),
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	ASquadController* Crew = Cast<ASquadController>(Spawned);
	if (not IsValid(Crew))
	{
		RTSFunctionLibrary::ReportError("Recovery Crews field kit: " + M_Settings.CrewSquadClass.ToString()
			+ " did not spawn a squad.");
		if (IsValid(Spawned))
		{
			Spawned->Destroy();
		}
		return;
	}
	const URTSComponent* CrewRTS = Crew->GetRTSComponent();
	if (not IsValid(CrewRTS) || not CrewRTS->GetSkipTechnologyUpgrades())
	{
		RTSFunctionLibrary::ReportError("Recovery Crews field kit: the crew squad " + Crew->GetName()
			+ " does not set bSkipTechnologyUpgrades on its RTS component, so squad kits will change it.");
	}
	M_Crew = Crew;
	++M_CrewsSpawnedCount;
	M_State = ERecoveryCrewState::Spawning;
	if (Crew->GetIsSquadFullyLoadedAndInitialized())
	{
		OnCrewFullyLoaded(Crew);
	}
	else
	{
		M_CrewLoadedHandle = Crew->OnSquadFullyLoaded.AddUObject(this, &URecoveryCrewComponent::OnCrewFullyLoaded);
	}
	World->GetTimerManager().SetTimer(M_CrewTickHandle, this, &URecoveryCrewComponent::TickCrew,
	                                  M_Settings.SearchIntervalSeconds, true);
	UpdateYardRadius();
}

void URecoveryCrewComponent::OnCrewFullyLoaded(ASquadController* Crew)
{
	if (not IsValid(Crew) || Crew != M_Crew.Get())
	{
		return;
	}
	Crew->OnSquadFullyLoaded.Remove(M_CrewLoadedHandle);
	MakeCrewNonCombatant(*Crew);
	M_State = ERecoveryCrewState::Working;
	URepairCrewBehaviour::SetAvailable(*GetOwner(), true);
}

void URecoveryCrewComponent::MakeCrewNonCombatant(ASquadController& Crew) const
{
	if (URTSTargetAcquisition* TargetAcquisition = Crew.FindComponentByClass<URTSTargetAcquisition>())
	{
		// Never walks off after enemies on its own.
		TargetAcquisition->SetEngagementStance(ERTSAggroBehaviour::Stance_HoldPosition);
	}
	for (ASquadUnit* Soldier : Crew.GetSquadUnitsChecked())
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		if (AInfantryWeaponMaster* Weapon = Soldier->GetInfantryWeapon())
		{
			Weapon->LockWeaponFire();
		}
		// The soldier Blueprint must make him unkillable, unselectable and invisible to enemy target searches.
		const UHealthComponent* Health = Soldier->FindComponentByClass<UHealthComponent>();
		const USelectionComponent* Selection = Soldier->FindComponentByClass<USelectionComponent>();
		const URTSComponent* SoldierRTS = Soldier->FindComponentByClass<URTSComponent>();
		const bool bIsSetUp = IsValid(Health) && Health->GetIsInvulnerable()
			&& IsValid(Selection) && not Selection->GetCanBeSelected()
			&& IsValid(SoldierRTS) && not SoldierRTS->GetAddToGameState();
		if (not bIsSetUp)
		{
			RTSFunctionLibrary::ReportError("Recovery Crews field kit: crew soldier " + Soldier->GetName()
				+ " is not invulnerable, unselectable and out of the game state; check its Blueprint.");
		}
	}
}

void URecoveryCrewComponent::RemoveCrew()
{
	URepairCrewBehaviour::SetAvailable(*GetOwner(), false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CrewTickHandle);
	}
	M_RepairTarget.Reset();
	ASquadController* Crew = M_Crew.Get();
	M_Crew.Reset();
	M_State = ERecoveryCrewState::NoCrew;
	UpdateYardRadius();
	if (not IsValid(Crew))
	{
		return;
	}
	Crew->OnSquadFullyLoaded.Remove(M_CrewLoadedHandle);
	// The squad goes first: a soldier that ends play with his squad still alive reports a death to it, and the last
	// one would make the announcer report a lost squad.
	const TArray<ASquadUnit*> Soldiers = Crew->GetSquadUnitsChecked();
	Crew->Destroy();
	for (ASquadUnit* Soldier : Soldiers)
	{
		if (IsValid(Soldier))
		{
			Soldier->Destroy();
		}
	}
}

void URecoveryCrewComponent::TickCrew()
{
	if (M_State != ERecoveryCrewState::Working)
	{
		return;
	}
	ASquadController* Crew = M_Crew.Get();
	if (not IsValid(Crew))
	{
		// Nothing should take the crew away; bring a new one rather than leave the factory without.
		RTSFunctionLibrary::ReportError("Recovery Crews field kit: the crew of " + GetNameSafe(GetOwner())
			+ " is gone while the factory stands; spawning a new one.");
		RemoveCrew();
		TrySpawnCrew();
		return;
	}
	TickCrew_KeepOrDropRepairTarget(*Crew);
	TickCrew_StartRepairOrReturn(*Crew);
}

void URecoveryCrewComponent::TickCrew_KeepOrDropRepairTarget(ASquadController& Crew)
{
	AActor* Target = M_RepairTarget.Get();
	if (not M_RepairTarget.IsValid())
	{
		M_RepairTarget.Reset();
		return;
	}
	if (Crew.GetActiveCommandID() != EAbilityID::IdRepair)
	{
		// Repaired: the squad finished its repair order.
		M_RepairTarget.Reset();
		return;
	}
	if (not FRTSRepairHelpers::GetIsUnitValidForRepairs(Target)
		|| not GetIsInRepairRange(*Target, M_Settings.LeaveRadiusMarginCm))
	{
		// Drove off (or died): the crew does not follow it out of the yard.
		Crew.StopCommand();
		M_RepairTarget.Reset();
	}
}

void URecoveryCrewComponent::TickCrew_StartRepairOrReturn(ASquadController& Crew)
{
	if (M_RepairTarget.IsValid())
	{
		return;
	}
	if (ATankMaster* Target = FindMostDamagedVehicleInRange())
	{
		if (Crew.RepairActor(Target, true) == ECommandQueueError::NoError)
		{
			M_RepairTarget = Target;
			return;
		}
	}
	if (Crew.GetActiveCommandID() == EAbilityID::IdMove || GetIsCrewNearPost(Crew))
	{
		return;
	}
	const FVector Post = GetCrewPostLocation();
	const FRotator FacingAwayFromFactory(0.f, (Post - M_Factory->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw,
	                                     0.f);
	Crew.MoveToLocation(Post, true, FacingAwayFromFactory);
}

ATankMaster* URecoveryCrewComponent::FindMostDamagedVehicleInRange() const
{
	const URTSComponent* FactoryRTS = GetIsValidFactory() ? M_Factory->FindComponentByClass<URTSComponent>() : nullptr;
	const UGameUnitManager* UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(FactoryRTS) || not IsValid(UnitManager))
	{
		return nullptr;
	}
	ATankMaster* MostDamaged = nullptr;
	float LowestHealthFraction = TNumericLimits<float>::Max();
	for (ATankMaster* Vehicle : UnitManager->GetTanksOfPlayerView(FactoryRTS->GetOwningPlayer()))
	{
		if (not IsValid(Vehicle) || Vehicle == M_Factory.Get())
		{
			continue;
		}
		// Deployed buildings are not vehicles; trucks are.
		if (const ANomadicVehicle* Nomadic = Cast<ANomadicVehicle>(Vehicle); IsValid(Nomadic)
			&& not Nomadic->GetIsInTruckMode())
		{
			continue;
		}
		if (not GetIsInRepairRange(*Vehicle, 0.f) || not FRTSRepairHelpers::GetIsUnitValidForRepairs(Vehicle))
		{
			continue;
		}
		const UHealthComponent* Health = Vehicle->FindComponentByClass<UHealthComponent>();
		const float HealthFraction = IsValid(Health) ? Health->GetHealthPercentage() : 1.f;
		if (HealthFraction < LowestHealthFraction)
		{
			LowestHealthFraction = HealthFraction;
			MostDamaged = Vehicle;
		}
	}
	return MostDamaged;
}

bool URecoveryCrewComponent::GetIsInRepairRange(const AActor& Vehicle, const float ExtraMarginCm) const
{
	if (not GetIsValidFactory())
	{
		return false;
	}
	const float Range = M_Settings.RepairRadiusCm + ExtraMarginCm;
	return FVector::DistSquared2D(Vehicle.GetActorLocation(), M_Factory->GetActorLocation()) <= FMath::Square(Range);
}

bool URecoveryCrewComponent::GetIsCrewNearPost(ASquadController& Crew) const
{
	const TArray<ASquadUnit*> Soldiers = Crew.GetSquadUnitsChecked();
	if (Soldiers.IsEmpty())
	{
		return true;
	}
	FVector Centre = FVector::ZeroVector;
	for (const ASquadUnit* Soldier : Soldiers)
	{
		Centre += Soldier->GetActorLocation();
	}
	Centre /= static_cast<float>(Soldiers.Num());
	return FVector::DistSquared2D(Centre, GetCrewPostLocation()) <= FMath::Square(M_Settings.ReturnToPostDistanceCm);
}

void URecoveryCrewComponent::UpdateYardRadius()
{
	if (GetShouldShowYardRadius())
	{
		ShowYardRadius();
		return;
	}
	HideYardRadius();
}

bool URecoveryCrewComponent::GetShouldShowYardRadius() const
{
	const USelectionComponent* Selection = M_FactorySelection.Get();
	return M_State != ERecoveryCrewState::NoCrew && IsValid(Selection) && Selection->GetIsSelected();
}

void URecoveryCrewComponent::ShowYardRadius()
{
	if (M_RadiusId > 0 || not GetIsValidFactory() || not GetIsValidRadiusPoolSubsystem())
	{
		return;
	}
	M_RadiusId = M_RadiusPoolSubsystem->CreateRTSRadius(M_Factory->GetActorLocation(), M_Settings.RepairRadiusCm,
	                                                    M_Settings.YardRadiusType);
	if (M_RadiusId <= 0)
	{
		RTSFunctionLibrary::ReportError("Recovery Crews field kit: could not create the repair range disc.");
		M_RadiusId = INDEX_NONE;
	}
}

void URecoveryCrewComponent::HideYardRadius()
{
	if (M_RadiusId <= 0)
	{
		return;
	}
	if (M_RadiusPoolSubsystem.IsValid())
	{
		M_RadiusPoolSubsystem->HideRTSRadiusById(M_RadiusId);
	}
	M_RadiusId = INDEX_NONE;
}

bool URecoveryCrewComponent::GetIsValidFactory() const
{
	if (M_Factory.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Recovery Crews field kit: component without a nomadic factory owner on "
		+ GetNameSafe(GetOwner()));
	return false;
}

bool URecoveryCrewComponent::GetIsValidRadiusPoolSubsystem()
{
	if (M_RadiusPoolSubsystem.IsValid())
	{
		return true;
	}
	if (const UWorld* World = GetWorld())
	{
		M_RadiusPoolSubsystem = World->GetSubsystem<URTSRadiusPoolSubsystem>();
	}
	if (M_RadiusPoolSubsystem.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Recovery Crews field kit: no radius pool subsystem; the disc will not show.");
	return false;
}
