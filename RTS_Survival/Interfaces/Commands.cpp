// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerNotices.h"
#include "RTS_Survival/Interfaces/AttackMove/AttackMoveSight.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Airburst/AirburstFragComponent.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/CaptureMechanic/CaptureMechanicHelpers.h"
#include "RTS_Survival/Enemy/EnemyAISettings/EnemyAISettings.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/ActionUI/ActionUIManager/ActionUIManager.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Units/Squads/Reinforcement/ReinforcementPoint.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponBarrageLog.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachedWeaponAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapComp.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSTargetAcquisition.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldOwner/ShieldOwner.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderExecutor.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
namespace CommandDataPrivate
{
	constexpr float AttackMoveScanSeconds = 0.8f;

	/** @return The player whose resources and technologies this unit uses. Only solo defaults to player 1. */
	int32 GetPayingPlayerOfUnit(const AActor* OwnerActor)
	{
		const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(OwnerActor);
		return FRTSPlayers::CommandOwner(OwningPlayer);
	}
}
UCommandData::UCommandData(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
	  , bM_IsCommandQueueEnabled(false)
	  , bM_IsSpawning(false)
	  , NumCommands(0)
	  , CurrentIndex(-1)
	  , M_Owner(nullptr)
{
	// Initialize array
	for (int32 i = 0; i < MAX_COMMANDS; i++)
	{
		M_TCommands[i] = FQueueCommand();
	}
	M_FinalRotation = {FRotator::ZeroRotator, false};
}

void UCommandData::BeginDestroy()
{
	StopAbilityCooldownTimer();
	StopAttackMoveScan();
	ClearCommands(ECommandQueueClearReason::OwnerDestroyed);
	UObject::BeginDestroy();
}

bool UCommandData::EnsureAbilitySlot(const int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex >= DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI)
	{
		return false;
	}
	if (not M_Abilities.IsValidIndex(SlotIndex))
	{
		M_Abilities.SetNum(SlotIndex + 1);
	}
	return true;
}
void UCommandData::SetAbilities(const TArray<FUnitAbilityEntry>& Abilities)
{
	TArray<FUnitAbilityEntry> ValidAbilities = Abilities;
	if (Abilities.Num() > DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI)
	{
		RTSFunctionLibrary::ReportError("The number of abilities exceeds the maximum allowed for the Action UI."
			"UCommandData::SetAbilities");
		ValidAbilities.SetNum(DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI);
	}
	if (bM_IsCrewRepairSlotReserved)
	{
		// Runtime ability rebuilds preserve the reserved final slot and its current CrewRepair entry.
		const FUnitAbilityEntry CrewRepairEntry = GetCrewRepairAbilityEntry();
		ValidAbilities.SetNum(DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI);
		FUnitAbilityEntry& ReservedEntry = ValidAbilities[VehicleModuleBalance::CrewRepairAbilitySlotIndex];
		if (ReservedEntry.AbilityId != EAbilityID::IdNoAbility)
		{
			RTSFunctionLibrary::ReportError(TEXT("SetAbilities: the loadout uses the final command-card slot that is")
				TEXT(" reserved for CrewRepair; dropping ") + Global_GetAbilityIDAsString(ReservedEntry.AbilityId));
		}
		ReservedEntry = CrewRepairEntry;
	}
	M_Abilities = ValidAbilities;
	// Hidden entries are re-derived from the new grants; revoked abilities are never restored.
	RebuildAbilitySuppressionsForNewCard();
}
void UCommandData::SetPlayerResourceManger(UPlayerResourceManager* PlayerResourceManager)
{
	M_PlayerResourceManager = PlayerResourceManager;
}

TArray<EAbilityID> UCommandData::GetAbilityIds(const bool bExcludeNoAbility) const
{
	return FAbilityHelpers::ExtractAbilityIdsFromEntries(M_Abilities, bExcludeNoAbility);
}

bool UCommandData::SwapAbility(const EAbilityID OldAbility, const EAbilityID NewAbility)
{
	return SwapAbility(OldAbility, FAbilityHelpers::CreateAbilityEntryFromId(NewAbility));
}

bool UCommandData::SwapAbility(const EAbilityID OldAbility, const FUnitAbilityEntry& NewAbility)
{
	const int32 Index = GetAbilityIndexById(OldAbility);
	if (Index != INDEX_NONE)
	{
		M_Abilities[Index] = NewAbility;
		HideNewlyAddedAbilityIfSuppressed(Index);
		return true;
	}

	// Hidden entries are swapped in their backing storage and reappear when their suppression ends.
	return TrySwapSuppressedBackingEntry(OldAbility, INDEX_NONE, NewAbility);
}

bool UCommandData::SwapAbility(const EAbilityID OldAbility, const int32 OldCustomType,
                               const FUnitAbilityEntry& NewAbility)
{
	const int32 Index = M_Abilities.IndexOfByPredicate(
		[OldAbility, OldCustomType](const FUnitAbilityEntry& AbilityEntry)
		{
			return AbilityEntry.AbilityId == OldAbility && AbilityEntry.CustomType == OldCustomType;
		});

	if (Index == INDEX_NONE)
	{
		return TrySwapSuppressedBackingEntry(OldAbility, OldCustomType, NewAbility);
	}

	M_Abilities[Index] = NewAbility;
	HideNewlyAddedAbilityIfSuppressed(Index);
	return true;
}

bool UCommandData::AddAbility(const EAbilityID NewAbility, const int32 AtIndex, const FUnitCost& Costs)
{
	return AddAbility(FAbilityHelpers::CreateAbilityEntryFromId(NewAbility, Costs), AtIndex);
}

bool UCommandData::AddAbility(const FUnitAbilityEntry& NewAbility, const int32 AtIndex)
{
	if (NewAbility.AbilityId == EAbilityID::IdNoAbility)
	{
		return false;
	}

	if (GetHasDuplicateAbilityEntry(NewAbility))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("Attempted to add an ability that already exists: ")
			+ Global_GetAbilityIDAsString(NewAbility.AbilityId)
			+ TEXT(" in UCommandData::AddAbility")
			+ TEXT(" Custom type: ") + FString::FromInt(NewAbility.CustomType));
		return false;
	}

	if (AtIndex == INDEX_NONE || AtIndex < 0)
	{
		return PlaceAbilityInFreeGenericSlot(NewAbility);
	}
	if (AtIndex < M_Abilities.Num())
	{
		// Hidden slots and the reserved CrewRepair slot count as occupied for generic additions.
		if (GetIsCardSlotAvailableForGenericAbility(AtIndex))
		{
			M_Abilities[AtIndex] = NewAbility;
			HideNewlyAddedAbilityIfSuppressed(AtIndex);
			return true;
		}
		const FString OwnerName = M_Owner ? M_Owner->GetOwnerName() : "Unknown Owner";
		RTSFunctionLibrary::ReportError(
			TEXT("Attempted to add ability at index that is not empty: ") + FString::FromInt(AtIndex) +
			TEXT(" in UCommandData::AddAbility")
			+ "\n Owner: " + OwnerName);
		return PlaceAbilityInFreeGenericSlot(NewAbility);
	}
	RTSFunctionLibrary::ReportError(
		TEXT("Attempted to add ability at invalid index: ") + FString::FromInt(AtIndex) +
		TEXT(" in UCommandData::AddAbility"));
	return false;
}

bool UCommandData::RemoveAbility(const EAbilityID AbilityToRemove)
{
	if (AbilityToRemove == EAbilityID::IdNoAbility)
	{
		return false;
	}

	const int32 Index = GetAbilityIndexById(AbilityToRemove);
	if (Index != INDEX_NONE)
	{
		M_Abilities[Index] = FUnitAbilityEntry();
		return true;
	}

	// A revoked hidden entry is dropped from its backing storage and never restored.
	if (TryRemoveSuppressedBackingEntry(AbilityToRemove, INDEX_NONE))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(
		TEXT("Attempted to remove an ability that does not exist: ") + Global_GetAbilityIDAsString(AbilityToRemove) +
		TEXT(" in UCommandData::RemoveAbility"));
	return false;
}

bool UCommandData::RemoveAbility(const EAbilityID AbilityToRemove, const int32 CustomType)
{
	if (AbilityToRemove == EAbilityID::IdNoAbility)
	{
		return false;
	}

	const int32 Index = M_Abilities.IndexOfByPredicate(
		[AbilityToRemove, CustomType](const FUnitAbilityEntry& AbilityEntry)
		{
			return AbilityEntry.AbilityId == AbilityToRemove && AbilityEntry.CustomType == CustomType;
		});

	if (Index != INDEX_NONE)
	{
		M_Abilities[Index] = FUnitAbilityEntry();
		return true;
	}

	if (TryRemoveSuppressedBackingEntry(AbilityToRemove, CustomType))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(
		TEXT("Attempted to remove an ability subtype that does not exist: ")
		+ Global_GetAbilityIDAsString(AbilityToRemove)
		+ TEXT(" with custom type: ") + FString::FromInt(CustomType)
		+ TEXT(" in UCommandData::RemoveAbility"));
	return false;
}

int32 UCommandData::GetAbilityIndexById(const EAbilityID AbilityId) const
{
	return M_Abilities.IndexOfByPredicate([AbilityId](const FUnitAbilityEntry& AbilityEntry)
	{
		return AbilityEntry.AbilityId == AbilityId;
	});
}

FUnitAbilityEntry* UCommandData::GetAbilityEntry(const EAbilityID AbilityId)
{
	return M_Abilities.FindByPredicate([AbilityId](const FUnitAbilityEntry& AbilityEntry)
	{
		return AbilityEntry.AbilityId == AbilityId;
	});
}

FUnitAbilityEntry* UCommandData::GetAbilityEntryOfCustomType(const EAbilityID AbilityID, int32 CustomType)
{
	return M_Abilities.FindByPredicate([AbilityID, CustomType](const FUnitAbilityEntry& AbilityEntry)
	{
		return AbilityEntry.AbilityId == AbilityID && AbilityEntry.CustomType == CustomType;
	});
}

const FUnitAbilityEntry* UCommandData::GetAbilityEntry(const EAbilityID AbilityId) const
{
	return M_Abilities.FindByPredicate([AbilityId](const FUnitAbilityEntry& AbilityEntry)
	{
		return AbilityEntry.AbilityId == AbilityId;
	});
}

bool UCommandData::HasAbilityOnCooldown() const
{
	for (const FUnitAbilityEntry& AbilityEntry : M_Abilities)
	{
		if (AbilityEntry.CooldownRemaining > 0)
		{
			return true;
		}
	}

	// Hidden cooldowns keep running in the existing scheduler.
	return GetHasSuppressedAbilityOnCooldown();
}

void UCommandData::StartAbilityCooldownTimer()
{
	if (not HasAbilityOnCooldown())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	FTimerManager& TimerManager = World->GetTimerManager();
	if (TimerManager.IsTimerActive(M_AbilityCooldownTimerHandle))
	{
		return;
	}
	UpdateActionUI();
	// A client counts no cooldown down: the remaining time comes from the host.
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}

	constexpr float AbilityCooldownTickRate = 1.0f;
	FTimerDelegate TimerDelegate;
	TimerDelegate.BindUObject(this, &UCommandData::AbilityCoolDownTick);
	TimerManager.SetTimer(M_AbilityCooldownTimerHandle, TimerDelegate, AbilityCooldownTickRate, true);
}

void UCommandData::StopAbilityCooldownTimer()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}

	World->GetTimerManager().ClearTimer(M_AbilityCooldownTimerHandle);
}

void UCommandData::AbilityCoolDownTick()
{
	bool bHasAnyCooldown = false;

	for (FUnitAbilityEntry& AbilityEntry : M_Abilities)
	{
		if (AbilityEntry.CooldownRemaining <= 0)
		{
			continue;
		}

		AbilityEntry.CooldownRemaining = FMath::Max(AbilityEntry.CooldownRemaining - 1, 0);

		if (AbilityEntry.CooldownRemaining > 0)
		{
			bHasAnyCooldown = true;
		}
	}
	bHasAnyCooldown |= TickSuppressedAbilityCooldowns();

	if (not bHasAnyCooldown)
	{
		StopAbilityCooldownTimer();
	}
	// Notify UI manager to update ability UI for primary selected unit.
	UpdateActionUI();
}

void UCommandData::StartCooldownForCommand(const FQueueCommand& Command)
{
	FUnitAbilityEntry* AbilityEntry = nullptr;

	if (GetDoesQueuedCommandRequireSubtypeEntry(Command.CommandType))
	{
		AbilityEntry = GetAbilityEntryForQueuedCommandSubtype(Command);
	}
	else
	{
		AbilityEntry = GetAbilityEntry(Command.CommandType);
	}

	if (not AbilityEntry)
	{
		return;
	}

	if (AbilityEntry->CooldownDuration <= 0)
	{
		return;
	}

	AbilityEntry->CooldownRemaining = AbilityEntry->CooldownDuration;
	StartAbilityCooldownTimer();
}

void UCommandData::InitCommandData(ICommands* Owner)
{
	if (not Owner)
	{
		RTSFunctionLibrary::ReportError(TEXT("Attempted to setup command data with a nullptr owner.")
			TEXT("at function UCommandData::InitCommandData"));
		return;
	}

	M_Owner = Owner;
	bM_IsCommandQueueEnabled = true;
	NumCommands = 0;
	CurrentIndex = -1;
}

EAbilityID UCommandData::GetCurrentActiveCommand() const
{
	return GetCurrentlyActiveCommandType();
}

bool UCommandData::GetHasQueuedMovementCommandAfterActive() const
{
	if (bM_IsStoppingActiveForInsertedCommand)
	{
		return false;
	}

	const int32 NextCommandIndex = CurrentIndex + 1;
	if (NextCommandIndex < 0 || NextCommandIndex >= NumCommands)
	{
		return false;
	}

	const EAbilityID NextCommandAbility = M_TCommands[NextCommandIndex].CommandType;
	return NextCommandAbility == EAbilityID::IdMove || NextCommandAbility == EAbilityID::IdReverseMove;
}

bool UCommandData::GetIsCurrentCommandAMovementCommand() const
{
	if (CurrentIndex < 0 || CurrentIndex >= NumCommands)
	{
		return false;
	}
	const EAbilityID CurrentCommandAbility = M_TCommands[CurrentIndex].CommandType;
	return CurrentCommandAbility == EAbilityID::IdMove || CurrentCommandAbility == EAbilityID::IdReverseMove;
}

bool UCommandData::GetHasPreviousMovementCommandBeforeActive() const
{
	const int32 PreviousCommandIndex = CurrentIndex - 1;
	if (PreviousCommandIndex < 0 || PreviousCommandIndex >= NumCommands)
	{
		return false;
	}

	const EAbilityID PreviousCommandAbility = M_TCommands[PreviousCommandIndex].CommandType;
	return PreviousCommandAbility == EAbilityID::IdMove || PreviousCommandAbility == EAbilityID::IdReverseMove;
}


/** Return the currently active command's EAbilityID. */
EAbilityID UCommandData::GetCurrentlyActiveCommandType() const
{
	if (CurrentIndex >= 0 && CurrentIndex < NumCommands)
	{
		return M_TCommands[CurrentIndex].CommandType;
	}
	return EAbilityID::IdIdle;
}

TOptional<FVector> UCommandData::GetLastMoveGoal() const
{
	const auto GetIsMove = [](const FQueueCommand& Command)
	{
		return Command.CommandType == EAbilityID::IdMove || Command.CommandType == EAbilityID::IdReverseMove ||
			Command.CommandType == EAbilityID::IdRetreat;
	};
	const FQueueCommand* const Active = GetCurrentQueuedCommand();
	if (Active == nullptr)
	{
		return {};
	}
	const int32 Next = CurrentIndex + 1;
	const bool bFightsOnTheWay = Active->CommandType == EAbilityID::IdAttack && Next < NumCommands && M_TCommands[Next].bIsAttackMove;
	if (not GetIsMove(*Active) && not bFightsOnTheWay)
	{
		return {};
	}
	TOptional<FVector> Goal;
	for (int32 Index = CurrentIndex; Index < NumCommands; ++Index)
	{
		if (GetIsMove(M_TCommands[Index]))
		{
			Goal = M_TCommands[Index].TargetLocation;
		}
	}
	return Goal;
}

bool UCommandData::GetIsActiveCommandAttackMove() const
{
	const FQueueCommand* const ActiveCommand = GetCurrentQueuedCommand();
	return ActiveCommand != nullptr && ActiveCommand->bIsAttackMove;
}

bool UCommandData::GetIsQueueFull() const
{
	return NumCommands >= MAX_COMMANDS;
}

int32 UCommandData::GetQueuedFieldConstructionCommandCount(const EFieldConstructionType ConstructionType) const
{
	int32 CommandCount = 0;
	for (int32 CommandIndex = 0; CommandIndex < NumCommands; CommandIndex++)
	{
		const FQueueCommand& QueuedCommand = M_TCommands[CommandIndex];
		if (QueuedCommand.CommandType != EAbilityID::IdFieldConstruction)
		{
			continue;
		}

		if (QueuedCommand.GetFieldConstructionSubtype() != ConstructionType)
		{
			continue;
		}

		CommandCount++;
	}

	return CommandCount;
}

void UCommandData::UpdateActionUI()
{
	if (GetIsPrimarySelected())
	{
		M_ActionUIManager->RequestUpdateAbilityUIForPrimary(M_Owner);
	}
}

bool UCommandData::StartCooldownOnAbility(const EAbilityID AbilityID, const int32 CustomType)
{
	for (auto& AbilityEntry : M_Abilities)
	{
		if (AbilityEntry.AbilityId == AbilityID && (CustomType == INDEX_NONE || AbilityEntry.CustomType == CustomType))
		{
			if (AbilityEntry.CooldownDuration <= 0)
			{
				return false;
			}

			AbilityEntry.CooldownRemaining = AbilityEntry.CooldownDuration;
			StartAbilityCooldownTimer();
			return true;
		}
	}
	return false;
}

bool UCommandData::EnsureIsValidPlayerResourceManager() const
{
	const AActor* OwnerActor = M_Owner ? M_Owner->GetOwnerActor() : nullptr;
	// Asked per payment, not cached for good: a unit can change owner (a captured gun or truck) and its orders are
	// paid by the owner it has when they are given.
	if (IsValid(OwnerActor) || FRTSPlayers::HasMatchRoles())
	{
		const_cast<UCommandData*>(this)->M_PayingPlayer = CommandDataPrivate::GetPayingPlayerOfUnit(OwnerActor);
	}
	const int32 PayingPlayer = FRTSPlayers::CommandOwner(M_PayingPlayer);
	if (not FRTSPlayerStates::HasPlayerState(OwnerActor, PayingPlayer))
	{
		// An AI or neutral owner has no resources: its orders cost nothing and nobody else pays for them.
		const_cast<UCommandData*>(this)->M_PlayerResourceManager = nullptr;
		return false;
	}
	if (UPlayerResourceManager* PlayerResourceManager =
		FRTSPlayerStates::GetResourceManagerOfPlayer(OwnerActor, PayingPlayer))
	{
		const_cast<UCommandData*>(this)->M_PlayerResourceManager = PlayerResourceManager;
		return true;
	}
	if (not FRTSPlayers::HasMatchRoles() && M_PlayerResourceManager.IsValid())
	{
		// The owner's controller is on its way out but the manager found for it earlier still stands.
		return true;
	}
	// The pre-game hangar has no resources; its units only take the preview's move and attack orders.
	// While the world tears down (map change, quit) the resource manager is already gone and units ending their
	// orders ask for it: expected, not an error.
	const UWorld* OwnerWorld = IsValid(OwnerActor) ? OwnerActor->GetWorld() : nullptr;
	const bool bIsWorldTearingDown = IsEngineExitRequested() || (IsValid(OwnerWorld) && OwnerWorld->bIsTearingDown);
	if (not bIsWorldTearingDown && not FRTS_Statics::GetIsInPreGameHangar(OwnerActor))
	{
		RTSFunctionLibrary::ReportError(
			"Player resource manager is not valid in UCommandData. This is required for certain commands to function "
			"properly.");
	}
	return false;
}

const FQueueCommand* UCommandData::GetCurrentQueuedCommand() const
{
	if (CurrentIndex >= 0 && CurrentIndex < NumCommands)
	{
		return &M_TCommands[CurrentIndex];
	}
	return nullptr;
}


bool UCommandData::GetIsQueuedCommandStillAllowed(const FQueueCommand& QueuedCommand)
{
	const EAbilityID CommandType = QueuedCommand.CommandType;
	if (M_Owner && not M_Owner->CanExecuteWhilePerched(CommandType))
	{
		return false;
	}
	if (CommandType == EAbilityID::IdThrowGrenade && QueuedCommand.GetGrenadeAbilitySubtype() == EGrenadeAbilityType::AirburstFrag)
	{
		AActor* Owner = M_Owner ? M_Owner->GetOwnerActor() : nullptr;
		const auto* Airburst = IsValid(Owner) ? Owner->FindComponentByClass<UAirburstFragComponent>() : nullptr;
		if (not IsValid(Airburst) || not Airburst->CanCast(QueuedCommand.TargetLocation))
		{
			return false;
		}
	}
	if (CommandType == EAbilityID::IdActivateShield && not GetCanQueuedShieldActivationExecute())
	{
		return false;
	}
	if (CommandType == EAbilityID::IdCrewRepair)
	{
		return GetIsQueuedCrewRepairStillAllowed(QueuedCommand);
	}
	if (not IsAbilityRequiredOnCommandCard(CommandType))
	{
		// cannot use cooldown as it has no ability entry and is therefore always allowed.
		return true;
	}
	if (GetDoesQueuedCommandRequireSubtypeEntry(CommandType))
	{
		// Make sure for behaviours or the mode abilty that the specific subtype is still in the ability array
		// Multiple different abilities of these are possible and so we need to check for the specific one.
		const FUnitAbilityEntry* const SubtypeAbilityEntry = GetAbilityEntryForQueuedCommandSubtype(QueuedCommand);
		if (SubtypeAbilityEntry == nullptr)
		{
			RTSFunctionLibrary::ReportError(
				"Queued subtype ability command is no longer allowed: "
				+ Global_GetAbilityIDAsString(CommandType)
				+ GetQueuedCommandSubtypeSuffix(QueuedCommand));
			return false;
		}

		if (GetIsAbilityEntryOnCooldown(CommandType, SubtypeAbilityEntry,
		                                GetQueuedCommandSubtypeSuffix(QueuedCommand)))
		{
			return false;
		}

		return true;
	}

	// Check whether the queued ability is still in the ability array.
	if (not GetIsQueuedCommandAbilityIdStillOnUnit(CommandType))
	{
		return false;
	}

	const FUnitAbilityEntry* const AbilityEntry = GetAbilityEntry(CommandType);
	if (GetIsAbilityEntryOnCooldown(CommandType, AbilityEntry, FString{}))
	{
		return false;
	}

	return true;
}

bool UCommandData::GetCanQueuedShieldActivationExecute() const
{
	if (M_Owner == nullptr)
	{
		return false;
	}

	IShieldOwner* ShieldOwner = Cast<IShieldOwner>(M_Owner->GetOwnerActor());
	if (ShieldOwner == nullptr)
	{
		return false;
	}

	const UShieldComponent* ShieldComponent = ShieldOwner->GetShield();
	return IsValid(ShieldComponent) && ShieldComponent->CanActivateShield();
}

bool UCommandData::GetIsQueuedCommandAbilityIdStillOnUnit(const EAbilityID AbilityId) const
{
	const TArray<EAbilityID>& UnitAbilities = GetAbilityIds();
	if (UnitAbilities.Contains(AbilityId))
	{
		return true;
	}

	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(
			"Queued command is no longer allowed: " + Global_GetAbilityIDAsString(AbilityId),
			FColor::Red);
	}

	return false;
}

bool UCommandData::GetDoesQueuedCommandRequireSubtypeEntry(const EAbilityID AbilityId) const
{
	return (AbilityId == EAbilityID::IdApplyBehaviour)
		|| (AbilityId == EAbilityID::IdCrewRepair)
		|| (AbilityId == EAbilityID::IdPDGift)
		|| (AbilityId == EAbilityID::IdActivateMode)
		|| (AbilityId == EAbilityID::IdDisableMode)
		|| (AbilityId == EAbilityID::IdFieldConstruction)
		|| (AbilityId == EAbilityID::IdThrowGrenade)
		|| (AbilityId == EAbilityID::IdCancelThrowGrenade)
		|| (AbilityId == EAbilityID::IdAimAbility)
		|| (AbilityId == EAbilityID::IdCancelAimAbility)
		|| (AbilityId == EAbilityID::IdAttachedWeapon)
		|| (AbilityId == EAbilityID::IdSwapTurret)
		|| (AbilityId == EAbilityID::IdTowActor)
		|| (AbilityId == EAbilityID::IdResearchTechnology);
}

FUnitAbilityEntry* UCommandData::GetAbilityEntryForQueuedCommandSubtype(const FQueueCommand& QueuedCommand)
{
	return GetAbilityEntryOfCustomType(QueuedCommand.CommandType, QueuedCommand.CustomType);
}

FString UCommandData::GetQueuedCommandSubtypeSuffix(const FQueueCommand& QueuedCommand) const
{
	if (QueuedCommand.CommandType == EAbilityID::IdApplyBehaviour)
	{
		return " with behaviour type: " + UEnum::GetValueAsString(QueuedCommand.GetBehaviourAbilitySubtype());
	}

	if ((QueuedCommand.CommandType == EAbilityID::IdActivateMode) || (QueuedCommand.CommandType ==
		EAbilityID::IdDisableMode))
	{
		return " with mode type: " + UEnum::GetValueAsString(QueuedCommand.GetModeAbilitySubtype());
	}

	if (QueuedCommand.CommandType == EAbilityID::IdFieldConstruction)
	{
		return " with field construction type: " + UEnum::GetValueAsString(
			QueuedCommand.GetFieldConstructionSubtype());
	}

	if ((QueuedCommand.CommandType == EAbilityID::IdThrowGrenade)
		|| (QueuedCommand.CommandType == EAbilityID::IdCancelThrowGrenade))
	{
		return " with grenade type: " + UEnum::GetValueAsString(QueuedCommand.GetGrenadeAbilitySubtype());
	}

	if ((QueuedCommand.CommandType == EAbilityID::IdAimAbility)
		|| (QueuedCommand.CommandType == EAbilityID::IdCancelAimAbility))
	{
		return " with aim ability type: " + UEnum::GetValueAsString(QueuedCommand.GetAimAbilitySubtype());
	}

	if (QueuedCommand.CommandType == EAbilityID::IdAttachedWeapon)
	{
		return " with attached weapon type: " + UEnum::GetValueAsString(
			QueuedCommand.GetAttachedWeaponAbilitySubtype());
	}

	if (QueuedCommand.CommandType == EAbilityID::IdSwapTurret)
	{
		return " with turret swap type: " + UEnum::GetValueAsString(QueuedCommand.GetTurretSwapAbilitySubtype());
	}

	if (QueuedCommand.CommandType == EAbilityID::IdTowActor)
	{
		return " with tow subtype: " + UEnum::GetValueAsString(QueuedCommand.GetTowActorAbilitySubtype());
	}

	if (QueuedCommand.CommandType == EAbilityID::IdResearchTechnology)
	{
		return " with technology: " + UEnum::GetValueAsString(QueuedCommand.GetResearchTechnologySubtype());
	}

	if (QueuedCommand.CommandType == EAbilityID::IdCrewRepair)
	{
		return " with crew repair type: " + UEnum::GetValueAsString(QueuedCommand.GetCrewRepairAbilitySubtype());
	}

	return FString{};
}

bool UCommandData::GetIsAbilityEntryOnCooldown(
	const EAbilityID AbilityId,
	const FUnitAbilityEntry* const AbilityEntry,
	const FString& SubtypeSuffix) const
{
	if (AbilityEntry == nullptr)
	{
		return false;
	}

	if (AbilityEntry->CooldownRemaining <= 0)
	{
		return false;
	}

	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		const FString DebugText =
			"Queued command is on cooldown: "
			+ Global_GetAbilityIDAsString(AbilityId)
			+ SubtypeSuffix;

		RTSFunctionLibrary::PrintString(DebugText, FColor::Red);
	}

	return true;
}

void UCommandData::OnCommandInQueueCancelled(const FQueueCommand& CancelledCommand)
{
	if (CancelledCommand.CommandType == EAbilityID::IdPDMerge)
	{
		PDMergeOrders::DropOffer(*this, CancelledCommand.CustomType);
	}
	RefundCommand(CancelledCommand);

	if (CancelledCommand.CommandType == EAbilityID::IdFieldConstruction)
	{
		// If we had a field construction command cancelled, we need to remove any static preview meshes related to it.
		AActor* StaticPreviewActor = CancelledCommand.TargetActor.IsValid()
			                             ? CancelledCommand.TargetActor.Get()
			                             : nullptr;
		if (StaticPreviewActor)
		{
			StaticPreviewActor->Destroy();
		}
	}
}


void UCommandData::PrintCommands() const
{
	if (not M_Owner)
	{
		return;
	}

	FString DebugString = "Command queue (size=" + FString::FromInt(NumCommands) + "):";

	for (int32 i = 0; i < NumCommands; i++)
	{
		const FQueueCommand& Cmd = M_TCommands[i];
		FString CommandName = Global_GetAbilityIDAsString(Cmd.CommandType);
		FString ActiveStr = (i == CurrentIndex) ? TEXT(" [ACTIVE]") : TEXT("");
		DebugString += FString::Printf(TEXT("\n  Index %d: %s%s"), i, *CommandName, *ActiveStr);
	}

	// Draw debug string 300 units above the unit
	FVector Location = M_Owner->GetOwnerLocation();
	if (UWorld* World = GetWorld())
	{
		DrawDebugString(World, Location + FVector(0, 0, 300), DebugString, nullptr, FColor::White, 5.0f);
	}
}


bool UCommandData::GetHasCommandInQueue(EAbilityID CommandToCheck) const
{
	for (int32 i = 0; i < NumCommands; i++)
	{
		if (M_TCommands[i].CommandType == CommandToCheck)
		{
			return true;
		}
	}
	return false;
}

ECommandQueueError UCommandData::AddAbilityToTCommands(
	const EAbilityID Ability,
	const FVector& Location,
	AActor* TargetActor,
	const FRotator& Rotation,
	const int32 CustomType)
{
	// Check if we have an active queue and if we are not patrolling.
	// In case we shift click while the queue 
	if (const ECommandQueueError QueueError = GetCanAddAnythingNewToQueue(); QueueError != ECommandQueueError::NoError)
	{
		return QueueError;
	}
	if (const ECommandQueueError QueueError = PayForAbilityCosts(Ability, CustomType); QueueError != ECommandQueueError::NoError)
	{
		return QueueError;
	}
	const bool bInsertBeforeActive = bM_InsertNewCommandBeforeActive && M_Owner && CurrentIndex >= 0 && CurrentIndex < NumCommands;
	if (not bInsertBeforeActive)
	{
		// An inserted command is never the last one, so it leaves the final rotation of the queue alone.
		SetRotationFlagForFinalMovementCommand(Ability, Rotation);
	}
	if (bM_IsSpawning)
	{
		// The unit has obtained its first command.
		bM_IsSpawning = false;
	}

	// Fill the struct
	FQueueCommand NewCmd;
	NewCmd.CommandType = Ability;
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOrderExecutor::Stamp(M_Owner ? M_Owner->GetOwnerActor() : nullptr, NewCmd);
	}
	NewCmd.TargetLocation = Location;
	NewCmd.TargetActor = TargetActor;
	NewCmd.TargetRotator = Rotation;
	NewCmd.CustomType = CustomType;
	NewCmd.bIsAttackMove = bM_QueueNextMoveAsAttackMove && Ability == EAbilityID::IdMove;

	if (bInsertBeforeActive)
	{
		// Consume the request: commands added while the inserted one starts executing are appended as usual.
		bM_InsertNewCommandBeforeActive = false;
		InsertCommandBeforeActive(NewCmd);
		return ECommandQueueError::NoError;
	}

	// Insert at the end
	M_TCommands[NumCommands] = NewCmd;
	if (FRTSPlayers::HasMatchRoles())
	{
		M_TCommands[NumCommands].OwnerSerial = ++M_LastOwnerSerial;
	}
	NumCommands++;
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Added command: " + FString::FromInt((int32)Ability), FColor::Blue);
		PrintCommands();
	}
	// If this is the very first command, we start executing it immediately
	if (NumCommands == 1)
	{
		// If we had any old leftover index
		if (CurrentIndex >= 0)
		{
			RTSFunctionLibrary::ReportError("Index was not reset while attempting to execute first command in queue!");
		}
		ExecuteCommand(false);
	}
	return ECommandQueueError::NoError;
}


void UCommandData::ExecuteCommand(const bool bExecuteCurrentCommand)
{
	if (not M_Owner)
	{
		RTSFunctionLibrary::ReportError("UCommandData::ExecuteCommand - M_Owner is null");
		return;
	}

	if (not bExecuteCurrentCommand)
	{
		// Move to next
		if (CurrentIndex >= 0 && CurrentIndex < NumCommands &&
			M_TCommands[CurrentIndex].CommandType == EAbilityID::IdPDMerge)
		{
			PDMergeOrders::DropOffer(*this, M_TCommands[CurrentIndex].CustomType);
		}
		CurrentIndex++;
		if (CurrentIndex >= NumCommands)
		{
			ClearCommands(ECommandQueueClearReason::QueueCompleted);
			if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
			{
				RTSFunctionLibrary::PrintString("No valid next command index; all done!", FColor::Blue);
			}
			M_Owner->OnUnitIdleAndNoNewCommands();
			return;
		}
	}

	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		PrintCommands();
	}

	if (CurrentIndex < 0 || CurrentIndex >= NumCommands)
	{
		RTSFunctionLibrary::ReportError("ExecuteCommand index is out of bounds!");
		return;
	}

	if (GetIsCommandExecutionHeld() || M_Owner->GetMustDelayCommand(M_TCommands[CurrentIndex].CommandType))
	{
		// Starts when the last hold (or the owner's delay) ends, checked against cooldowns and the card as it is then.
		bM_IsActiveCommandWaitingForHoldRelease = true;
		return;
	}
	bM_IsActiveCommandWaitingForHoldRelease = false;
	FQueueCommand& Cmd = M_TCommands[CurrentIndex];

	// If the command is invalid or something, we skip. 
	if (Cmd.CommandType == EAbilityID::IdNoAbility)
	{
		RTSFunctionLibrary::PrintString("The command is IdNoAbility, skipping...");
		ExecuteCommand(false);
		return;
	}

	if ((Cmd.OrderSeat && not FRTSOrderExecutor::StillAllowed(M_Owner ? M_Owner->GetOwnerActor() : nullptr, Cmd))
		|| not GetIsQueuedCommandStillAllowed(Cmd))
	{
		if (FTeamWeaponBarrageLog::GetIsOn())
		{
			FTeamWeaponBarrageLog::Ends(M_Owner->GetOwnerActor(), Cmd.CommandType, TEXT("queue: skipped, no longer allowed"));
		}
		OnCommandInQueueCancelled(Cmd);
		// This ability is now either on cooldown or entirely removed from the unit; skip it.
		ExecuteCommand(false);
		return;
	}

	++M_CurrentCommandExecutionSerial;
	if (M_CurrentCommandExecutionSerial == 0)
	{
		// Zero is reserved for callers that do not own a command execution.
		++M_CurrentCommandExecutionSerial;
	}
	M_Owner->OnCommandExecutionStarting(Cmd.CommandType);

	StartCooldownForCommand(Cmd);

	// Now we call ICommands methods based on the type:
	switch (Cmd.CommandType)
	{
	case EAbilityID::IdMove:
		{
			if (Cmd.bIsAttackMove)
			{
				StartAttackMoveScan();
			}
			M_Owner->ExecuteMoveCommand(Cmd.TargetLocation);
		}
		break;
	case EAbilityID::IdPatrol:
		{
			M_Owner->ExecutePatrolCommand(Cmd.TargetLocation);
		}
		break;
	case EAbilityID::IdGrapple:
		M_Owner->ExecuteGrappleCommand(Cmd.TargetLocation);
		break;
	case EAbilityID::IdMarch:
		{
			M_Owner->ExecuteMarchCommand(Cmd.TargetLocation);
		}
		break;
	case EAbilityID::IdReverseMove:
		{
			M_Owner->ExecuteReverseCommand(Cmd.TargetLocation);
		}
		break;
	case EAbilityID::IdAttack:
		{
			M_Owner->ExecuteAttackCommand(Cmd.TargetActor.Get());
		}
		break;

	case EAbilityID::IdAttackGround:
		{
			M_Owner->ExecuteAttackGroundCommand(Cmd.TargetLocation);
		}
		break;
	case EAbilityID::IdRotateTowards:
		{
			M_Owner->ExecuteRotateTowardsCommand(Cmd.TargetRotator, true);
		}
		break;
	case EAbilityID::IdCreateBuilding:
		{
			M_Owner->ExecuteCreateBuildingCommand(Cmd.TargetLocation, Cmd.TargetRotator);
		}
		break;
	case EAbilityID::IdConvertToVehicle:
		{
			M_Owner->ExecuteConvertToVehicleCommand();
		}
		break;
	case EAbilityID::IdHarvestResource:
		{
			ACPPResourceMaster* TargetResource = Cmd.TargetActor.IsValid()
				                                     ? Cast<ACPPResourceMaster>(Cmd.TargetActor.Get())
				                                     : nullptr;
			M_Owner->ExecuteHarvestResourceCommand(TargetResource);
		}
		break;
	case EAbilityID::IdReturnCargo:
		{
			M_Owner->ExecuteReturnCargoCommand(Cmd.TargetActor.Get());
		}
		break;
	case EAbilityID::IdPickupItem:
		{
			AActor* TargetItem = Cmd.TargetActor.Get();
			AItemsMaster* Item = Cast<AItemsMaster>(TargetItem);
			M_Owner->ExecutePickupItemCommand(Item);
		}
		break;
	case EAbilityID::IdScavenge:
		{
			AActor* TargetItem = Cmd.TargetActor.Get();
			M_Owner->ExecuteScavengeObject(TargetItem);
		}
		break;
	case EAbilityID::IdRepair:
		{
			AActor* TargetActor = Cmd.TargetActor.Get();
			M_Owner->ExecuteRepairCommand(TargetActor);
			break;
		}
	case EAbilityID::IdReinforceSquad:
		{
			M_Owner->ExecuteReinforceCommand(Cmd.TargetActor.Get());
		}
		break;
	// Also switch weapon case if we want:
	case EAbilityID::IdSwitchWeapon:
		{
			M_Owner->ExecuteSwitchWeaponsCommand();
		}
		break;
	case EAbilityID::IdDigIn:
		{
			M_Owner->ExecuteDigIn();
		}
		break;
	case EAbilityID::IdBreakCover:
		{
			M_Owner->ExecuteBreakCover();
		}
		break;
	case EAbilityID::IdPickUpBridge:
		{
			M_Owner->ExecutePickUpBridge();
		}
		break;
	case EAbilityID::IdFireRockets:
		{
			M_Owner->ExecuteFireRockets();
		}
		break;
	case EAbilityID::IdCancelRocketFire:
		{
			M_Owner->ExecuteCancelFireRockets();
		}
		break;
	case EAbilityID::IdThrowGrenade:
		{
			if (Cmd.GetGrenadeAbilitySubtype() == EGrenadeAbilityType::AirburstFrag)
			{
				auto* Airburst = M_Owner->GetOwnerActor()->FindComponentByClass<UAirburstFragComponent>();
				if (IsValid(Airburst))
				{
					Airburst->Launch(Cmd.TargetLocation);
				}
				M_Owner->DoneExecutingCommand(EAbilityID::IdThrowGrenade);
				break;
			}
			M_Owner->ExecuteThrowGrenadeCommand(Cmd.TargetLocation, Cmd.GetGrenadeAbilitySubtype());
		}
		break;
	case EAbilityID::IdCancelThrowGrenade:
		{
			M_Owner->ExecuteCancelThrowGrenadeCommand(Cmd.GetGrenadeAbilitySubtype());
		}
		break;
	case EAbilityID::IdAimAbility:
		{
			M_Owner->ExecuteAimAbilityCommand(Cmd.TargetLocation, Cmd.GetAimAbilitySubtype());
		}
		break;
	case EAbilityID::IdAttachedWeapon:
		{
			M_Owner->ExecuteAttachedWeaponAbilityCommand(Cmd.TargetLocation, Cmd.GetAttachedWeaponAbilitySubtype());
		}
		break;
	case EAbilityID::IdSwapTurret:
		{
			M_Owner->ExecuteTurretSwapCommand(Cmd.GetTurretSwapAbilitySubtype());
		}
		break;
	case EAbilityID::IdCancelAimAbility:
		{
			M_Owner->ExecuteCancelAimAbilityCommand(Cmd.GetAimAbilitySubtype());
		}
		break;
	case EAbilityID::IdReturnToBase:
		{
			M_Owner->ExecuteReturnToBase();
		}
		break;
	case EAbilityID::IdRetreat:
		{
			M_Owner->ExecuteRetreatCommand(Cmd.TargetLocation);
		}
		break;
	case EAbilityID::IdPDMerge:
		PDMergeOrders::Start(M_Owner->GetOwnerActor(), Cmd.TargetActor.Get(), *this, Cmd.CustomType,
		                    M_CurrentCommandExecutionSerial);
		break;
	case EAbilityID::IdEnterCargo:
		{
			M_Owner->ExecuteEnterCargoCommand(Cmd.TargetActor.Get());
		}
		break;
	case EAbilityID::IdManAbandonedTeamWeapon:
		{
			M_Owner->ExecuteManAbandonedTeamWeaponCommand(Cmd.TargetActor.Get());
		}
		break;
	case EAbilityID::IdExitCargo:
		{
			M_Owner->ExecuteExitCargoCommand();
		}
		break;
	case EAbilityID::IdCapture:
		{
			M_Owner->ExecuteCaptureCommand(Cmd.TargetActor.Get());
		}
		break;
	case EAbilityID::IdApplyBehaviour:
		{
			ExecuteBehaviourAbility(Cmd.GetBehaviourAbilitySubtype(), false);
		}
		break;
	case EAbilityID::IdActivateMode:
		{
			ExecuteModeAbility(Cmd.GetModeAbilitySubtype());
		}
		break;
	case EAbilityID::IdDisableMode:
		{
			ExecuteDisableModeAbility(Cmd.GetModeAbilitySubtype());
		}
		break;
	case EAbilityID::IdFieldConstruction:
		{
			AActor* StaticPreviewActor = Cmd.TargetActor.IsValid() ? Cmd.TargetActor.Get() : nullptr;
			M_Owner->ExecuteFieldConstructionCommand(Cmd.GetFieldConstructionSubtype(), Cmd.TargetLocation,
			                                         Cmd.TargetRotator, StaticPreviewActor);
		}
		break;
	case EAbilityID::IdTowActor:
		{
			M_Owner->ExecuteTowActorCommand(Cmd.TargetActor.Get(), Cmd.GetTowActorAbilitySubtype());
		}
		break;
	case EAbilityID::IdDetachTow:
		{
			M_Owner->ExecuteDetachTowCommand();
		}
		break;
	case EAbilityID::IdCrewRepair:
		M_Owner->ExecuteCrewRepairCommand(Cmd.GetCrewRepairAbilitySubtype());
		break;
	case EAbilityID::IdHeal:
		M_Owner->ExecuteHealCommand(Cmd.TargetActor.Get());
		break;
	case EAbilityID::IdEnterCoverAndHold:
		M_Owner->ExecuteEnterCoverAndHoldCommand();
		break;
	case EAbilityID::IdActivateShield:
		{
			M_Owner->ExecuteActivateShieldCommand();
		}
		break;
	case EAbilityID::IdRegisterUnitAsBlackboardIdle:
		{
			M_Owner->ExecuteRegisterUnitAsBlackboardIdleCommand();
		}
		break;
	case EAbilityID::IdResearchTechnology:
		{
			M_Owner->ExecuteResearchTechnologyCommand(Cmd.GetResearchTechnologySubtype());
		}
		break;
	default:
		RTSFunctionLibrary::PrintString(
			"Command not implemented in ExecuteCommand: " + Global_GetAbilityIDAsString(Cmd.CommandType)
			+ "\n See ICommands!");
	}
}


void UCommandData::ClearCommands(const ECommandQueueClearReason Reason)
{
	const bool bRefundCommandsThatHaveNotStarted = (Reason == ECommandQueueClearReason::Cancelled ||
		Reason == ECommandQueueClearReason::ReplacedByImmediateCommand || Reason ==
		ECommandQueueClearReason::OwnerDestroyed);

	// Not when the owner is destroyed: M_Owner may be gone by then.
	if (M_Owner && Reason != ECommandQueueClearReason::OwnerDestroyed && FTeamWeaponBarrageLog::GetIsOn())
	{
		FTeamWeaponBarrageLog::Ends(M_Owner->GetOwnerActor(), GetCurrentlyActiveCommandType(),
			*(TEXT("queue: cleared, ") + UEnum::GetValueAsString(Reason)));
	}
	if (bRefundCommandsThatHaveNotStarted)
	{
		// Those abilities that are planned that cost resources are refunded to the player resource manager.
		RefundCommandsThatHaveNotStarted();
	}
	if (NumCommands > 0)
	{
		bM_IsCommandQueueEnabled = true;
		for (int32 i = 0; i < NumCommands; i++)
		{
			if (M_TCommands[i].CommandType == EAbilityID::IdPDMerge)
			{
				PDMergeOrders::DropOffer(*this, M_TCommands[i].CustomType);
			}
			const bool bIsFieldConstructionCommand = M_TCommands[i].CommandType == EAbilityID::IdFieldConstruction;
			if (bIsFieldConstructionCommand)
			{
				AActor* const TargetActor = M_TCommands[i].TargetActor.IsValid()
					                            ? M_TCommands[i].TargetActor.Get()
					                            : nullptr;
				if (TargetActor)
				{
					TargetActor->Destroy();
				}
			}
			M_TCommands[i] = FQueueCommand();
		}
	}
	NumCommands = 0;
	CurrentIndex = -1;
	bM_IsActiveCommandWaitingForHoldRelease = false;
	M_AttackMoveGiveUp.ForgetAll();
}

void UCommandData::InsertCommandBeforeActive(const FQueueCommand& NewCommand)
{
	// Stop the running command first; it stays in the queue and runs again once the new command is done.
	// One that waits for a hold to end is not running, so there is nothing to stop.
	if (not bM_IsActiveCommandWaitingForHoldRelease)
	{
		if (FTeamWeaponBarrageLog::GetIsOn())
		{
			FTeamWeaponBarrageLog::Ends(M_Owner->GetOwnerActor(), GetCurrentlyActiveCommandType(),
				TEXT("queue: paused for an inserted order"));
		}
		TGuardValue<bool> StoppingGuard(bM_IsStoppingActiveForInsertedCommand, true);
		M_Owner->TerminateCommand(M_TCommands[CurrentIndex].CommandType);
	}
	for (int32 QueueIndex = NumCommands; QueueIndex > CurrentIndex; --QueueIndex)
	{
		M_TCommands[QueueIndex] = M_TCommands[QueueIndex - 1];
	}
	M_TCommands[CurrentIndex] = NewCommand;
	if (FRTSPlayers::HasMatchRoles())
	{
		M_TCommands[CurrentIndex].OwnerSerial = ++M_LastOwnerSerial;
	}
	NumCommands++;
	ExecuteCommand(true);
}

void UCommandData::DropExecutedCommandsBeforeActive()
{
	if (CurrentIndex <= 0 || CurrentIndex >= NumCommands)
	{
		return;
	}
	const int32 RemainingCommands = NumCommands - CurrentIndex;
	for (int32 QueueIndex = 0; QueueIndex < RemainingCommands; ++QueueIndex)
	{
		M_TCommands[QueueIndex] = M_TCommands[QueueIndex + CurrentIndex];
	}
	for (int32 QueueIndex = RemainingCommands; QueueIndex < NumCommands; ++QueueIndex)
	{
		M_TCommands[QueueIndex] = FQueueCommand();
	}
	NumCommands = RemainingCommands;
	CurrentIndex = 0;
}

void UCommandData::StartAttackMoveScan()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	// The first scan runs on the next frame: after a fight the next enemy must be picked up before the unit is off.
	constexpr float FirstScanDelaySeconds = 0.f;
	World->GetTimerManager().SetTimer(
		M_AttackMoveScanTimerHandle,
		this,
		&UCommandData::AttackMoveScanTick,
		CommandDataPrivate::AttackMoveScanSeconds,
		true,
		FirstScanDelaySeconds);
}

void UCommandData::StopAttackMoveScan()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_AttackMoveScanTimerHandle);
}

void UCommandData::BeginCommandExecutionHold(UObject* Source)
{
	if (not IsValid(Source))
	{
		return;
	}
	PruneDestroyedCommandExecutionHoldSources();
	const bool bAlreadyHolding = M_CommandExecutionHoldSources.ContainsByPredicate(
		[Source](const TWeakObjectPtr<UObject>& HoldSource)
		{
			return HoldSource.Get() == Source;
		});
	if (bAlreadyHolding)
	{
		return;
	}
	M_CommandExecutionHoldSources.Add(Source);
	StopActiveCommandForHold();
}

void UCommandData::EndCommandExecutionHold(UObject* Source)
{
	M_CommandExecutionHoldSources.RemoveAll([Source](const TWeakObjectPtr<UObject>& HoldSource)
	{
		return not HoldSource.IsValid() || HoldSource.Get() == Source;
	});
	StartCommandDelayedByOwner();
}

void UCommandData::StartCommandDelayedByOwner()
{
	if (GetIsCommandExecutionHeld() || not bM_IsActiveCommandWaitingForHoldRelease)
	{
		return;
	}
	bM_IsActiveCommandWaitingForHoldRelease = false;
	if (CurrentIndex < 0 || CurrentIndex >= NumCommands)
	{
		return;
	}
	ExecuteCommand(true);
}

bool UCommandData::GetIsCommandExecutionHeld() const
{
	for (const TWeakObjectPtr<UObject>& HoldSource : M_CommandExecutionHoldSources)
	{
		if (HoldSource.IsValid())
		{
			return true;
		}
	}
	return false;
}

void UCommandData::StopActiveCommandForHold()
{
	if (bM_IsActiveCommandWaitingForHoldRelease || CurrentIndex < 0 || CurrentIndex >= NumCommands || not M_Owner)
	{
		return;
	}
	// Set first: whatever the termination calls back into must see a command that is no longer running.
	bM_IsActiveCommandWaitingForHoldRelease = true;
	// Executing an attack move again starts a new scan.
	StopAttackMoveScan();
	// As for an inserted command: a move queued behind this one is no hand-off, so the unit brakes.
	TGuardValue<bool> StoppingGuard(bM_IsStoppingActiveForInsertedCommand, true);
	M_Owner->TerminateCommand(M_TCommands[CurrentIndex].CommandType);
}

void UCommandData::PruneDestroyedCommandExecutionHoldSources()
{
	M_CommandExecutionHoldSources.RemoveAll([](const TWeakObjectPtr<UObject>& HoldSource)
	{
		return not HoldSource.IsValid();
	});
}

void UCommandData::AttackMoveScanTick()
{
	const FQueueCommand* const ActiveCommand = GetCurrentQueuedCommand();
	if (ActiveCommand == nullptr || M_Owner == nullptr)
	{
		StopAttackMoveScan();
		return;
	}
	if (ActiveCommand->bIsAttackMove)
	{
		RequestAttackMoveTarget();
		return;
	}
	const bool bIsEngaging = ActiveCommand->CommandType == EAbilityID::IdAttack &&
		M_AttackMoveEngagementSerial == M_CurrentCommandExecutionSerial;
	if (bIsEngaging)
	{
		EndAttackMoveEngagementIfTargetIsGone(*ActiveCommand);
		return;
	}
	// Executing the attack move again starts a new scan, so a command that was put in front of it needs no watching.
	StopAttackMoveScan();
}

#include "RTS_Survival/Interfaces/Commands_RequestAttackMoveTarget.inl"
void UCommandData::EndAttackMoveEngagementIfTargetIsGone(const FQueueCommand& EngagementCommand)
{
	const AActor* OwnerActor = M_Owner->GetOwnerActor();
	const URTSTargetAcquisition* TargetAcquisition = IsValid(OwnerActor)
		                                                 ? OwnerActor->FindComponentByClass<URTSTargetAcquisition>()
		                                                 : nullptr;
	if (not IsValid(TargetAcquisition))
	{
		return;
	}
	AActor* const Target = EngagementCommand.TargetActor.Get();
	if (TargetAcquisition->GetIsEngageableTarget(Target) && not GetMustLeaveAttackMoveTarget(*OwnerActor, *Target))
	{
		return;
	}
	// Vehicles only finish an attack when the target dies; one that slips out of sight would hold up the march forever.
	M_Owner->TryDoneExecutingCommand(EAbilityID::IdAttack, M_AttackMoveEngagementSerial);
}

bool UCommandData::GetMustLeaveAttackMoveTarget(const AActor& Unit, const AActor& Target)
{
	if (not UAttackMoveRule::GetIsOn(Unit.GetWorld()))
	{
		return false;
	}
	const bool bCanFight = M_Owner->GetCanStartAttackMoveEngagement();
	return M_AttackMoveGiveUp.GetMustLeave(FAttackMoveSight::Look(Unit, Target, bCanFight),
	                                       CommandDataPrivate::AttackMoveScanSeconds);
}

bool UCommandData::GetIsLeftAloneOnAttackMove(const AActor& Target)
{
	const AActor* const Unit = M_Owner ? M_Owner->GetOwnerActor() : nullptr;
	if (not IsValid(Unit) || not UAttackMoveRule::GetIsOn(Unit->GetWorld()))
	{
		return false;
	}
	return M_AttackMoveGiveUp.GetIsLeftAlone(Target, FAttackMoveSight::GetPlace(*Unit), [Unit, &Target]
	{
		return FAttackMoveSight::GetIsLineClear(*Unit, Target);
	});
}

void UCommandData::ClearQueuedCommandsAfterActive()
{
	if (CurrentIndex < 0 || CurrentIndex >= NumCommands)
	{
		return;
	}
	const int32 FirstQueuedIndex = CurrentIndex + 1;
	if (FirstQueuedIndex >= NumCommands)
	{
		return;
	}
	// The final rotation belonged to the last queued command; the running command is now the last one.
	SetRotationFlagForFinalMovementCommand(M_TCommands[CurrentIndex].CommandType,
	                                       M_TCommands[CurrentIndex].TargetRotator);
	for (int32 QueuedIndex = FirstQueuedIndex; QueuedIndex < NumCommands; ++QueuedIndex)
	{
		// Copy first: the cancel handler may destroy a field construction preview held by the entry.
		const FQueueCommand DroppedCommand = M_TCommands[QueuedIndex];
		M_TCommands[QueuedIndex] = FQueueCommand();
		OnCommandInQueueCancelled(DroppedCommand);
	}
	NumCommands = FirstQueuedIndex;
}

ECommandQueueError UCommandData::PayForAbilityCosts(const EAbilityID AbilityId,
                                                    const int32 Subtype) const
{
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	if (not M_Owner || (not bMatch && not EnsureIsValidPlayerResourceManager()))
	{
		return bMatch ? ECommandQueueError::CommandDataInvalid : ECommandQueueError::NoError;
	}
	const FUnitCost AbilityCosts = M_Owner->GetAbilityCosts(AbilityId, Subtype);
	if (AbilityCosts.IsEmpty())
	{
		return ECommandQueueError::NoError;
	}
	// Free orders on a spectator's units need no economy. Keep the original lookup order in solo.
	if (bMatch && not EnsureIsValidPlayerResourceManager())
	{
		return FRTSPlayers::HasMatchEconomyExemption(M_PayingPlayer)
			? ECommandQueueError::NoError : ECommandQueueError::CommandDataInvalid;
	}
	const EPlayerError PaymentError = M_PlayerResourceManager->GetCanPayForCost(AbilityCosts.ResourceCosts);
	ECommandQueueError CommandQueueError = ECommandQueueError::NoError;
	switch (PaymentError)
	{
	case EPlayerError::Error_NotEnoughRadixite:
		CommandQueueError = ECommandQueueError::NotEnoughRadixite;
		break;
	case EPlayerError::Error_NotEnoughMetal:
		CommandQueueError = ECommandQueueError::NotEnoughMetal;
		break;
	case EPlayerError::Error_NotEnoughVehicleParts:
		CommandQueueError = ECommandQueueError::NotEnoughVehicleParts;
		break;
	default:
		break;
	}
	if (CommandQueueError != ECommandQueueError::NoError)
	{
		if (FRTSOwnerNotices::RouteError(*M_PlayerResourceManager, PaymentError))
		{
			return CommandQueueError;
		}
		if (ACPPController* PlayerController = Cast<ACPPController>(M_PlayerResourceManager->GetOwner()))
		{
			PlayerController->DisplayErrorMessage(PaymentError);
		}
		return CommandQueueError;
	}
	if (not M_PlayerResourceManager->PayForCosts(AbilityCosts.ResourceCosts))
	{
		return ECommandQueueError::NotEnoughRadixite;
	}
	return ECommandQueueError::NoError;
}

void UCommandData::RefundCommandsThatHaveNotStarted() const
{
	const int32 FirstPendingCommandIndex = CurrentIndex < 0 ? 0 : CurrentIndex + 1;
	for (int32 CommandIndex = FirstPendingCommandIndex; CommandIndex < NumCommands; CommandIndex++)
	{
		RefundCommand(M_TCommands[CommandIndex]);
	}
}

void UCommandData::RefundCommand(const FQueueCommand& CommandToRefund) const
{
	// Merge never pays a queue price, and its payload can outlive the source until the queue is cleared.
	if (CommandToRefund.CommandType == EAbilityID::IdPDMerge)
	{
		return;
	}
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	if (not M_Owner || (not bMatch && not EnsureIsValidPlayerResourceManager()))
	{
		return;
	}
	const FUnitCost AbilityCosts = M_Owner->GetAbilityCosts(CommandToRefund.CommandType, CommandToRefund.CustomType);
	if (AbilityCosts.IsEmpty() || (bMatch && not EnsureIsValidPlayerResourceManager()))
	{
		return;
	}
	M_PlayerResourceManager->RefundCosts(AbilityCosts);
}

ECommandQueueError UCommandData::IsQueueActiveAndNoPatrol() const
{
	if (not bM_IsCommandQueueEnabled)
	{
		return ECommandQueueError::QueueInactive;
	}
	// A march is a patrol too: it never ends by itself, so nothing may queue behind it.
	return GetHasCommandInQueue(EAbilityID::IdPatrol) || GetHasCommandInQueue(EAbilityID::IdMarch)
		       ? ECommandQueueError::QueueHasPatrol
		       : ECommandQueueError::NoError;
}


ECommandQueueError UCommandData::GetCanAddAnythingNewToQueue() const
{
	ECommandQueueError QueueError = IsQueueActiveAndNoPatrol();
	if (QueueError != ECommandQueueError::NoError)
	{
		return QueueError;
	}
	if (GetIsQueueFull())
	{
		return ECommandQueueError::QueueFull;
	}
	return ECommandQueueError::NoError;
}


void UCommandData::SetRotationFlagForFinalMovementCommand(const EAbilityID NewFinalCommand, const FRotator& Rotation)
{
	if (NewFinalCommand == EAbilityID::IdMove)
	{
		M_FinalRotation.Rotation = Rotation;
		M_FinalRotation.bIsSet = true;
		return;
	}
	M_FinalRotation.bIsSet = false;
}

void UCommandData::ExecuteBehaviourAbility(const EBehaviourAbilityType BehaviourAbility, const bool bByPassQueue) const
{
	const UApplyBehaviourAbilityComponent* Comp = FAbilityHelpers::GetBehaviourAbilityCompOfType(
		BehaviourAbility, M_Owner->GetOwnerActor());
	if (not IsValid(Comp))
	{
		if (bByPassQueue)
		{
			return;
		}
		M_Owner->DoneExecutingCommand(EAbilityID::IdApplyBehaviour);
		return;
	}
	Comp->ExecuteBehaviourAbility();
	if (bByPassQueue)
	{
		return;
	}
	M_Owner->DoneExecutingCommand(EAbilityID::IdApplyBehaviour);
}

void UCommandData::ExecuteModeAbility(const EModeAbilityType ModeAbility) const
{
	if (not M_Owner)
	{
		return;
	}

	UModeAbilityComponent* Comp = FAbilityHelpers::GetModeAbilityCompOfType(
		ModeAbility, M_Owner->GetOwnerActor());
	if (not IsValid(Comp))
	{
		M_Owner->DoneExecutingCommand(EAbilityID::IdActivateMode);
		return;
	}

	Comp->ActivateMode();
}

void UCommandData::ExecuteDisableModeAbility(const EModeAbilityType ModeAbility) const
{
	if (not M_Owner)
	{
		return;
	}

	UModeAbilityComponent* Comp = FAbilityHelpers::GetModeAbilityCompOfType(
		ModeAbility, M_Owner->GetOwnerActor());
	if (not IsValid(Comp))
	{
		M_Owner->DoneExecutingCommand(EAbilityID::IdDisableMode);
		return;
	}

	Comp->DeactivateMode();
}

bool UCommandData::IsAbilityRequiredOnCommandCard(const EAbilityID CommandType) const
{
	switch (CommandType)
	{
	// Explicitly not on the command card (or gated via other rules).
	case EAbilityID::IdCreateBuilding:
	case EAbilityID::IdConvertToVehicle:
	case EAbilityID::IdAttackGround:
	case EAbilityID::IdReturnCargo:
	case EAbilityID::IdEnterCargo:
	case EAbilityID::IdManAbandonedTeamWeapon:
	case EAbilityID::IdCapture:
	case EAbilityID::IdTowActor:
	case EAbilityID::IdRegisterUnitAsBlackboardIdle:
	// Scripted from missions and blueprints; squads do not carry a march button.
	case EAbilityID::IdMarch:
		return false;

	default:
		return true;
	}
}

void UCommandData::TerminateFieldConstructionCommand()
{
	const FQueueCommand* const CurrentCmd = GetCurrentQueuedCommand();
	if (CurrentCmd == nullptr)
	{
		return;
	}

	if (CurrentCmd->CommandType != EAbilityID::IdFieldConstruction)
	{
		return;
	}

	AActor* const StaticPreviewActor = CurrentCmd->TargetActor.Get();
	const EFieldConstructionType ConstructionType = CurrentCmd->GetFieldConstructionSubtype();

	M_Owner->TerminateFieldConstructionCommand(ConstructionType, StaticPreviewActor);
}

void ICommands::SetPrimarySelected(UActionUIManager* ActionUIManager)
{
	if (UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		UnitCommandData->M_ActionUIManager = ActionUIManager;
	}
}

int32 ICommands::GetConstructionAbilityCount()
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return 0;
	}
	int32 Count = 0;
	for (const FUnitAbilityEntry& AbilityEntry : UnitCommandData->GetAbilities())
	{
		if (AbilityEntry.AbilityId == EAbilityID::IdFieldConstruction)
		{
			Count++;
		}
	}
	return Count;
}

FUnitCost ICommands::GetAbilityCosts(const EAbilityID Ability, const int32 Subtype)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if(not UnitCommandData)
	{
		return FUnitCost();
	}
	FUnitAbilityEntry* Entry =  UnitCommandData->GetAbilityEntryOfCustomType(Ability, Subtype);
	if(not Entry)
	{
		return FUnitCost();
	}
	return Entry->Costs;
}

EAbilityID ICommands::GetCurrentActiveCommand()
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return EAbilityID::IdNoAbility;
	}
	return UnitCommandData->GetCurrentActiveCommand();
}

int32 ICommands::GetQueuedFieldConstructionCommandCount(const EFieldConstructionType ConstructionType)
{
	const UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return 0;
	}
	return UnitCommandData->GetQueuedFieldConstructionCommandCount(ConstructionType);
}

void ICommands::UnstuckSquadMoveUp(const float ZOffset)
{
	return;
}

void ICommands::SetRTSOverlapEvasionEnabled(const bool bEnabled)
{
}

bool ICommands::GetIsUnitInCombat() const
{
	return false;
}

void ICommands::SetIsSpawning(const bool bIsSpawning)
{
	if (UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		UnitCommandData->bM_IsSpawning = bIsSpawning;
	}
}

void ICommands::InitAbilityArray(const TArray<FUnitAbilityEntry>& Abilities)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return;
	}

	UnitCommandData->SetAbilities(Abilities);
	if (not IsValid(GetOwnerActor()))
	{
		RTSFunctionLibrary::ReportError("ICommands::InitAbilityArray - Owner Actor is not valid");
		return;
	}

	// Null for an AI or neutral owner: its orders are free (see UCommandData::EnsureIsValidPlayerResourceManager).
	UnitCommandData->SetPlayerResourceManger(FRTSPlayerStates::GetResourceManagerOfPlayer(
		GetOwnerActor(), CommandDataPrivate::GetPayingPlayerOfUnit(GetOwnerActor())));
}

void ICommands::InitAbilityArray(const TArray<EAbilityID>& Abilities)
{
	InitAbilityArray(FAbilityHelpers::ConvertAbilityIdsToEntries(Abilities));
}

TArray<FUnitAbilityEntry> ICommands::GetUnitAbilityEntries()
{
	if (const UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		return UnitCommandData->GetAbilities();
	}
	return TArray<FUnitAbilityEntry>();
}

TArray<EAbilityID> ICommands::GetUnitAbilities()
{
	if (const UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		return UnitCommandData->GetAbilityIds();
	}
	return TArray<EAbilityID>();
}

void ICommands::SetUnitAbilitiesRunTime(const TArray<FUnitAbilityEntry>& Abilities)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return;
	}
	UnitCommandData->SetAbilities(Abilities);
	UnitCommandData->UpdateActionUI();
}

void ICommands::SetUnitAbilitiesRunTime(const TArray<EAbilityID>& Abilities)
{
	SetUnitAbilitiesRunTime(FAbilityHelpers::ConvertAbilityIdsToEntries(Abilities));
}

bool ICommands::AddAbility(const EAbilityID NewAbility, const int32 AtIndex, const FUnitCost& Costs)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}
	const bool bAdded = UnitCommandData->AddAbility(NewAbility, AtIndex, Costs);
	UnitCommandData->UpdateActionUI();
	return bAdded;
}

bool ICommands::AddAbility(const FUnitAbilityEntry& NewAbility, const int32 AtIndex)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}
	const bool bAdded = UnitCommandData->AddAbility(NewAbility, AtIndex);
	UnitCommandData->UpdateActionUI();
	return bAdded;
}

bool ICommands::RemoveAbility(const EAbilityID AbilityToRemove)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}
	const bool bAbilityRemoved = UnitCommandData->RemoveAbility(AbilityToRemove);
	UnitCommandData->UpdateActionUI();
	return bAbilityRemoved;
}

bool ICommands::RemoveAbility(const EAbilityID AbilityToRemove, const int32 CustomType)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}

	const bool bAbilityRemoved = UnitCommandData->RemoveAbility(AbilityToRemove, CustomType);
	UnitCommandData->UpdateActionUI();
	return bAbilityRemoved;
}

bool ICommands::SwapAbility(const EAbilityID OldAbility, const EAbilityID NewAbility)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}
	const bool bIsAbilitySwapped = UnitCommandData->SwapAbility(OldAbility, NewAbility);
	UnitCommandData->UpdateActionUI();
	return bIsAbilitySwapped;
}

bool ICommands::SwapAbility(const EAbilityID OldAbility, const FUnitAbilityEntry& NewAbility)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}
	const bool bIsAbilitySwapped = UnitCommandData->SwapAbility(OldAbility, NewAbility);
	UnitCommandData->UpdateActionUI();
	return bIsAbilitySwapped;
}

bool ICommands::SwapAbility(const EAbilityID OldAbility, const int32 OldCustomType,
                            const FUnitAbilityEntry& NewAbility)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}

	const bool bIsAbilitySwapped = UnitCommandData->SwapAbility(OldAbility, OldCustomType, NewAbility);
	UnitCommandData->UpdateActionUI();
	return bIsAbilitySwapped;
}

bool ICommands::HasAbility(const EAbilityID AbilityToCheck)
{
	if (UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		return UnitCommandData->GetAbilityIds().Contains(AbilityToCheck);
	}
	return false;
}

bool ICommands::StartCooldownOnAbility(const EAbilityID AbilityID, const int32 CustomType)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return false;
	}
	const bool bDidStartCooldown = UnitCommandData->StartCooldownOnAbility(AbilityID, CustomType);
	UnitCommandData->UpdateActionUI();
	return bDidStartCooldown;
}


bool ICommands::GetIsSpawning()
{
	if (UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		return UnitCommandData->bM_IsSpawning;
	}
	return false;
}

void ICommands::NoQueue_SetResourceConversionEnabled(const bool bEnabled)
{
	NoQueue_ExecuteSetResourceConversionEnabled(bEnabled);
}

void ICommands::NoQueue_SetResourceConversionTypeEnabled(const bool bEnabled, const int32 ConversionType)
{
	NoQueue_ExecuteSetResourceConversionTypeEnabled(bEnabled, ConversionType);
}

ECommandQueueError ICommands::MoveToLocation(
	const FVector& Location,
	const bool bSetUnitToIdle,
	const FRotator& FinishedMovementRotation, const bool bForceFinalRotationRegardlessOfReverse)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdMove);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		// Takes into account the previous ability (may be movement related, in which case velocity will not be reset)
		PrepareForImmediateMovementCommand(UnitCommandData);
	}
	// By default this is false which means that the vehicle reversing to the location will completely disregard the
	// final rotation set. This is set to true when the player uses a rotation arrow to determine the final rotation,
	// in which case the final rotation overrides the reversing logic.
	UnitCommandData->M_FinalRotation.bForceFinalRotationRegardlessOfReverse = bForceFinalRotationRegardlessOfReverse;

	// We add the final movement rotation as the rotation parameter here.
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(EAbilityID::IdMove, Location, nullptr,
	                                                                        FinishedMovementRotation);
	return Error;
}

ECommandQueueError ICommands::AttackMoveToLocation(
	const FVector& Location,
	const bool bSetUnitToIdle,
	const FRotator& FinishedMovementRotation,
	const bool bForceFinalRotationRegardlessOfReverse)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	// Selections are often mixed: a unit that cannot fight simply walks along with the others.
	TGuardValue<bool> AttackMoveGuard(UnitCommandData->bM_QueueNextMoveAsAttackMove, HasAbility(EAbilityID::IdAttack));
	return MoveToLocation(Location, bSetUnitToIdle, FinishedMovementRotation, bForceFinalRotationRegardlessOfReverse);
}

ECommandQueueError ICommands::Reinforce(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	USquadReinforcementComponent* ReinforcementComp = FAbilityHelpers::GetReinforcementAbilityComp(GetOwnerActor());

	if (not IsValid(ReinforcementComp))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	UReinforcementPoint* ActivePoint = ReinforcementComp->GetActiveReinforcementPoint();
	if (not IsValid(ActivePoint))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdReinforceSquad);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdReinforceSquad, FVector::ZeroVector, ActivePoint->GetOwner(), FRotator::ZeroRotator);
	return Error;
}

void ICommands::SetForceFinalRotationRegardlessOfReverse(const bool ForceUseFinalRotation)
{
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		CommandData->M_FinalRotation.bForceFinalRotationRegardlessOfReverse = ForceUseFinalRotation;
	}
}


bool ICommands::GetForceFinalRotationRegardlessOfReverse()
{
	if (const UCommandData* CommandData = GetIsValidCommandData())
	{
		return CommandData->M_FinalRotation.bForceFinalRotationRegardlessOfReverse;
	}
	// Safe default is the legacy behavior.
	return true;
}


ECommandQueueError ICommands::StopCommand()
{
	if (AActor* Owner = GetOwnerActor(); PDMergeOrders::IsGiftHost(Owner))
	{
		return StopPDMergeHost(*Owner);
	}
	SetUnitToIdleForNewOrder();
	ExecuteStopCommand();
	return ECommandQueueError::NoError;
}


ECommandQueueError ICommands::AttackActor(
	AActor* Target,
	const bool bSetUnitToIdle)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdAttack);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdAttack, FVector::ZeroVector, Target, FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::CaptureActor(AActor* CaptureTarget, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	if (not FCaptureMechanicHelpers::GetValidCaptureInterface(CaptureTarget) || not GetCanCaptureUnits())
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdCapture, FVector::ZeroVector, CaptureTarget, FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::ActivateBehaviourAbility(const EBehaviourAbilityType BehaviourAbility,
                                                       const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	FUnitAbilityEntry BehaviourAbilityEntry;
	if (not FAbilityHelpers::GetHasBehaviourAbility(UnitCommandData->GetAbilities(), BehaviourAbility,
	                                                BehaviourAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (BehaviourAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}
	// If the flag was not set then the unit has added the ability with shift meaning we want it to happen at the end of the queue.
	// else: the ability should fire immediately without stopping the current queue ability.
	if (not bSetUnitToIdle)
	{
		return UnitCommandData->AddAbilityToTCommands(
			EAbilityID::IdApplyBehaviour,
			FVector::ZeroVector,
			/*TargetActor=*/nullptr,
			/*Rotation=*/FRotator::ZeroRotator,
			static_cast<int32>(BehaviourAbility));
	}

	// no queuing but do start the cooldown if needed to prevent spam.
	if (BehaviourAbilityEntry.CooldownDuration > 0)
	{
		if (not UnitCommandData->StartCooldownOnAbility(EAbilityID::IdApplyBehaviour,
		                                                static_cast<int32>(BehaviourAbility)))
		{
			RTSFunctionLibrary::ReportError(
				"Failed to start cooldown on behaviour ability when activating without queueing"
				"\n eventhough the behaviour has a non zero cooldown: " + UEnum::GetValueAsString(BehaviourAbility) +
				" with: " + FString::FromInt(BehaviourAbilityEntry.CooldownDuration));
		}
	}
	UnitCommandData->ExecuteBehaviourAbility(BehaviourAbility, true);
	return ECommandQueueError::NoError;
}

ECommandQueueError ICommands::ResearchTechnology(const ETechnology Technology,
                                                  const TArray<ETechnology>& RequiredTechnologies,
                                                  const bool bSetUnitToIdle)
{
	if (Technology == ETechnology::Tech_NONE)
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	FUnitAbilityEntry ResearchTechnologyAbilityEntry;
	if (not FAbilityHelpers::GetHasResearchTechnologyAbility(
		UnitCommandData->GetAbilities(),
		Technology,
		ResearchTechnologyAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (not GetAreTechnologyRequirementsMet(RequiredTechnologies))
	{
		return ECommandQueueError::MissingTechRequirement;
	}

	const UResearchTechnologyAbilityComp* ResearchTechnologyComp =
		FAbilityHelpers::GetResearchTechnologyAbilityCompOfType(Technology, GetOwnerActor());
	if (IsValid(ResearchTechnologyComp) && not ResearchTechnologyComp->GetIsRequiredBuildingPresent())
	{
		return ECommandQueueError::MissingBuildingRequirement;
	}

	UPlayerTechManager* PlayerTechManager = GetPlayerTechManagerForOwner();
	if (not IsValid(PlayerTechManager))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	if (PlayerTechManager->GetIsTechnologyResearchedOrPending(Technology))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdResearchTechnology,
		FVector::ZeroVector,
		/*TargetActor=*/nullptr,
		/*Rotation=*/FRotator::ZeroRotator,
		static_cast<int32>(Technology));
}

ECommandQueueError ICommands::FieldConstruction(const EFieldConstructionType FieldConstruction,
                                                const bool bSetUnitToIdle, const FVector& ConstructionLocation,
                                                const FRotator& ConstructionRotation, AActor*
                                                StaticPreview)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	FUnitAbilityEntry OutFieldConstructionAbilityEntry;
	if (not FAbilityHelpers::GetHasFieldConstructionAbility(UnitCommandData->GetAbilities(), FieldConstruction,
	                                                        OutFieldConstructionAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	// Field construction abilities may have a cooldown.
	if (OutFieldConstructionAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdFieldConstruction,
		ConstructionLocation,
		/*TargetActor=*/StaticPreview,
		ConstructionRotation,
		static_cast<int32>(FieldConstruction));
}

ECommandQueueError ICommands::ActivateModeAbility(const EModeAbilityType ModeAbilityType, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	FUnitAbilityEntry ModeAbilityEntry;
	if (not FAbilityHelpers::GetHasModeAbility(UnitCommandData->GetAbilities(), ModeAbilityType, ModeAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	// Not allowed because the unit can only deactivate the mode now.
	if (ModeAbilityEntry.AbilityId != EAbilityID::IdActivateMode)
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (ModeAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdActivateMode,
		FVector::ZeroVector,
		/*TargetActor=*/nullptr,
		/*Rotation=*/FRotator::ZeroRotator,
		static_cast<int32>(ModeAbilityType));
}

ECommandQueueError ICommands::DisableModeAbility(const EModeAbilityType ModeAbilityType, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	FUnitAbilityEntry ModeAbilityEntry;
	if (not FAbilityHelpers::GetHasModeAbility(UnitCommandData->GetAbilities(), ModeAbilityType, ModeAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (ModeAbilityEntry.AbilityId != EAbilityID::IdDisableMode)
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (ModeAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdDisableMode,
		FVector::ZeroVector,
		/*TargetActor=*/nullptr,
		/*Rotation=*/FRotator::ZeroRotator,
		static_cast<int32>(ModeAbilityType));
}

ECommandQueueError ICommands::AttackGround(const FVector& Location, const bool bSetUnitToIdle)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	// Check for regular attack ability; attack ground is not on the command card.
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdAttack);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdAttackGround,
		Location,
		/*TargetActor=*/nullptr,
		/*Rotation=*/FRotator::ZeroRotator);
}

ECommandQueueError ICommands::PatrolToLocation(const FVector& Location, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdPatrol);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdPatrol, Location, nullptr, FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::GrappleToLocation(const FVector& Location, const bool bSetUnitToIdle)
{
	UCommandData* Data = GetIsValidCommandData();
	if (not IsValid(Data))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError Check = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdGrapple);
	if (Check != ECommandQueueError::NoError)
	{
		return Check;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	return Data->AddAbilityToTCommands(EAbilityID::IdGrapple, Location, nullptr, FRotator::ZeroRotator);
}

void ICommands::ExecuteGrappleCommand(const FVector& Location)
{
	DoneExecutingCommand(EAbilityID::IdGrapple);
}

ECommandQueueError ICommands::MarchToLocation(const FVector& Location, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	// Scripted order (missions, blueprints): squads do not carry a march button, so the card is not checked.
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdMarch, Location, nullptr, FRotator::ZeroRotator);
}


ECommandQueueError ICommands::ReverseUnitToLocation(
	const FVector& Location,
	const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdReverseMove);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		PrepareForImmediateMovementCommand(UnitCommandData);
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdReverseMove, Location, nullptr, FRotator::ZeroRotator);
	return Error;
}


ECommandQueueError ICommands::RotateTowards(
	const FRotator& WorldRotation,
	const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdRotateTowards);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdRotateTowards, FVector::ZeroVector, nullptr,
		WorldRotation);
	return Error;
}


ECommandQueueError ICommands::CreateBuildingAtLocation(const FVector Location, const FRotator WorldRotation,
                                                       const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	// No ability allowed check as this ability is not part of the command card.
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdCreateBuilding, Location, nullptr, WorldRotation);
	return Error;
}


ECommandQueueError ICommands::HarvestResource(
	AActor* TargetResource,
	const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdHarvestResource);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		// Before the reset ends the queue wait: an order for another resource then dumps the cargo on board.
		if (UHarvester* Harvester = GetIsHarvester())
		{
			Harvester->OnHarvestOrderInterruptsCommand();
		}
		SetUnitToIdleForNewOrder();
	}
	ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(EAbilityID::IdHarvestResource,
	                                                                  FVector::ZeroVector, TargetResource,
	                                                                  FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::ReturnCargo(const bool bSetUnitToIdle)
{
	return ReturnCargoToDropOff(nullptr, bSetUnitToIdle);
}

ECommandQueueError ICommands::ReturnCargoToDropOff(AActor* DropOffActor, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdHarvestResource);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		// Already queued for a bay with that cargo: go to a quicker free bay elsewhere if there is one, else keep the
		// place in the queue (it says it is waiting) instead of starting over at the back.
		if (UHarvester* Harvester = GetIsHarvester();
			Harvester && Harvester->TryAbsorbReturnCargoOrderWhileQueued(DropOffActor))
		{
			return ECommandQueueError::NoError;
		}
		SetUnitToIdleForNewOrder();
	}
	// The clicked building rides along as the target, so a shift-queued order still goes to that building.
	ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(EAbilityID::IdReturnCargo,
	                                                                  FVector::ZeroVector, DropOffActor,
	                                                                  FRotator::ZeroRotator);
	return Error;
}


ECommandQueueError ICommands::PickupItem(AItemsMaster* TargetItem, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdPickupItem);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(EAbilityID::IdPickupItem, FVector::ZeroVector,
	                                                                  TargetItem,
	                                                                  FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::DigIn(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdDigIn);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdDigIn, FVector::ZeroVector, nullptr,
		FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::BreakCover(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdBreakCover);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdBreakCover, FVector::ZeroVector, nullptr,
		FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::PickUpBridge(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdPickUpBridge);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdPickUpBridge, FVector::ZeroVector, nullptr, FRotator::ZeroRotator);
}

ECommandQueueError ICommands::EnterCoverAndHold(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(
		EAbilityID::IdEnterCoverAndHold);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdEnterCoverAndHold, FVector::ZeroVector, nullptr,
		FRotator::ZeroRotator);
}

void ICommands::ExecuteEnterCoverAndHoldCommand()
{
	// Unsupported owners reject safely without stalling the queue.
	DoneExecutingCommand(EAbilityID::IdEnterCoverAndHold);
}

void ICommands::TerminateEnterCoverAndHoldCommand()
{
}


ECommandQueueError ICommands::SwitchWeapons(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdSwitchWeapon);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdSwitchWeapon, FVector::ZeroVector, nullptr,
		FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::ThrowGrenade(const FVector& Location, const bool bSetUnitToIdle,
                                           const EGrenadeAbilityType GrenadeAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	FUnitAbilityEntry GrenadeAbilityEntry;
	if (not FAbilityHelpers::GetHasGrenadeAbility(UnitCommandData->GetAbilities(), EAbilityID::IdThrowGrenade,
	                                              GrenadeAbilityType, GrenadeAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	if (GrenadeAbilityType == EGrenadeAbilityType::AirburstFrag && (bSetUnitToIdle || GetIsUnitIdle()))
	{
		AActor* Owner = GetOwnerActor();
		const auto* Airburst = IsValid(Owner) ? Owner->FindComponentByClass<UAirburstFragComponent>() : nullptr;
		if (not IsValid(Airburst) || not Airburst->CanCast(Location))
		{
			return ECommandQueueError::AbilityNotInCastRange;
		}
	}
	if (GrenadeAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdThrowGrenade, Location, nullptr,
		FRotator::ZeroRotator, static_cast<int32>(GrenadeAbilityType));
	return Error;
}

ECommandQueueError ICommands::CancelThrowingGrenade(const bool bSetUnitToIdle,
                                                    const EGrenadeAbilityType GrenadeAbilityType)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	FUnitAbilityEntry GrenadeAbilityEntry;
	if (not FAbilityHelpers::GetHasGrenadeAbility(UnitCommandData->GetAbilities(), EAbilityID::IdCancelThrowGrenade,
	                                              GrenadeAbilityType, GrenadeAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	if (GrenadeAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdCancelThrowGrenade, FVector::ZeroVector, nullptr,
		FRotator::ZeroRotator, static_cast<int32>(GrenadeAbilityType));
	return Error;
}

ECommandQueueError ICommands::AimAbility(const FVector& Location, const bool bSetUnitToIdle,
                                         const EAimAbilityType AimAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	FUnitAbilityEntry AimAbilityEntry;
	if (not FAbilityHelpers::GetHasAimAbility(UnitCommandData->GetAbilities(), EAbilityID::IdAimAbility,
	                                          AimAbilityType, AimAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	if (AimAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdAimAbility, Location, nullptr, FRotator::ZeroRotator, static_cast<int32>(AimAbilityType));
	return Error;
}

ECommandQueueError ICommands::CancelAimAbility(const bool bSetUnitToIdle, const EAimAbilityType AimAbilityType)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	FUnitAbilityEntry AimAbilityEntry;
	if (not FAbilityHelpers::GetHasAimAbility(UnitCommandData->GetAbilities(), EAbilityID::IdCancelAimAbility,
	                                          AimAbilityType, AimAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	if (AimAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
		// Going idle terminated the aim ability: its move to range stopped and the card shows the aim ability again.
		// A cancel queued now would find no cancel entry and be refused with an error; the cancel is already done.
		// The refused command used to end the (now empty) queue, which is what tells the unit it is idle.
		if (not FAbilityHelpers::GetHasAimAbility(UnitCommandData->GetAbilities(), EAbilityID::IdCancelAimAbility,
		                                          AimAbilityType, AimAbilityEntry))
		{
			OnUnitIdleAndNoNewCommands();
			return ECommandQueueError::NoError;
		}
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdCancelAimAbility, FVector::ZeroVector, nullptr, FRotator::ZeroRotator,
		static_cast<int32>(AimAbilityType));
	return Error;
}

ECommandQueueError ICommands::FireAttachedWeaponAbility(const FVector& TargetLocation, const bool bSetUnitToIdle,
                                                        const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	FUnitAbilityEntry AbilityEntry;
	if (not FAbilityHelpers::GetHasAttachedWeaponAbility(UnitCommandData->GetAbilities(), EAbilityID::IdAttachedWeapon,
	                                                     AttachedWeaponAbilityType, AbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (AbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}

	AActor* OwnerActor = GetOwnerActor();
	UAttachedWeaponAbilityComponent* AbilityComponent = FAbilityHelpers::GetAttachedWeaponAbilityComponent(
		AttachedWeaponAbilityType, OwnerActor);
	if (not IsValid(AbilityComponent))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	const float AbilityRange = AbilityComponent->GetAttachedWeaponAbilityRange();
	const FVector OwnerLocation = GetOwnerLocation();
	const float DistanceSquared = FVector::DistSquared(OwnerLocation, TargetLocation);
	if (AbilityRange <= 0.0f || DistanceSquared > FMath::Square(AbilityRange))
	{
		return ECommandQueueError::AbilityNotInCastRange;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdAttachedWeapon,
		TargetLocation,
		nullptr,
		FRotator::ZeroRotator,
		static_cast<int32>(AttachedWeaponAbilityType));
	return Error;
}

ECommandQueueError ICommands::SwapTurret(const bool bSetUnitToIdle, const ETurretSwapAbility TurretSwapAbilityType)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	FUnitAbilityEntry TurretSwapAbilityEntry;
	if (not FAbilityHelpers::GetHasTurretSwapAbility(UnitCommandData->GetAbilities(), TurretSwapAbilityType,
	                                                 TurretSwapAbilityEntry))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (TurretSwapAbilityEntry.CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}

	UTurretSwapComp* SwapComp = FAbilityHelpers::GetTurretSwapAbilityComponent(TurretSwapAbilityType, GetOwnerActor());
	if (not IsValid(SwapComp))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdSwapTurret,
		FVector::ZeroVector,
		nullptr,
		FRotator::ZeroRotator,
		static_cast<int32>(TurretSwapAbilityType));
}

ECommandQueueError ICommands::FireRockets(const bool bSetUnitToIdle)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdFireRockets);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdFireRockets, FVector::ZeroVector, nullptr,
		FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::CancelFireRockets(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdCancelRocketFire);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdCancelRocketFire, FVector::ZeroVector, nullptr,
		FRotator::ZeroRotator);
	return Error;
}

UHarvester* ICommands::GetIsHarvester()
{
	return nullptr;
	// Find if the unit has a harvester component.
	// const AActor* Owner = Cast<AActor>(this);
	// if (IsValid(Owner))
	// {
	// 	UActorComponent* HarvesterComp = Owner->GetComponentByClass(UHarvester::StaticClass());
	// 	if (IsValid(HarvesterComp))
	// 	{
	// 		UHarvester* Harvester = Cast<UHarvester>(HarvesterComp);
	// 		if (IsValid(Harvester))
	// 		{
	// 			return Harvester;
	// 		}
	// 		RTSFunctionLibrary::ReportFailedCastError(
	// 			"HarvesterComp",
	// 			"UHarvester", "ICommands::GetIsHarvester");
	// 	}
	// }
	// else
	// {
	// 	RTSFunctionLibrary::ReportFailedCastError("Owner",
	// 	                                          "AActor", "ICommands::GetIsHarvester");
	// }
	// return nullptr;
}


bool ICommands::GetHasCommandInQueue(const EAbilityID CommandToCheck)
{
	if (UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		return UnitCommandData->GetHasCommandInQueue(CommandToCheck);
	}
	return false;
}

ECommandQueueError ICommands::ConvertToVehicle(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	// No ability allowed check as this ability is not part of the command card.
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(EAbilityID::IdConvertToVehicle,
	                                                                        FVector::ZeroVector, nullptr,
	                                                                        FRotator::ZeroRotator);
	return Error;
}


ECommandQueueError ICommands::ScavengeObject(AActor* TargetObject, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdScavenge);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(EAbilityID::IdScavenge, FVector::ZeroVector,
	                                                                        TargetObject,
	                                                                        FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::RepairActor(AActor* TargetObject, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdRepair);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(EAbilityID::IdRepair, FVector::ZeroVector,
	                                                                        TargetObject,
	                                                                        FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::ReturnToBase(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdReturnToBase);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	const ECommandQueueError Error = UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdReturnToBase, FVector::ZeroVector,
		nullptr,
		FRotator::ZeroRotator);
	return Error;
}

ECommandQueueError ICommands::RetreatToLocation(const FVector& RetreatLocation, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();

	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdRetreat);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}
	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}
	if (UnitCommandData->GetHasCommandInQueue(EAbilityID::IdRetreat))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}
	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdRetreat, RetreatLocation,
		nullptr,
		FRotator::ZeroRotator);
}


EAbilityID ICommands::GetActiveCommandID()
{
	// Get the current command of the unit
	if (const UCommandData* CommandData = GetIsValidCommandData())
	{
		return CommandData->GetCurrentlyActiveCommandType();
	}
	return EAbilityID::IdIdle;
}

bool ICommands::GetIsUnitIdle()
{
	return GetActiveCommandID() == EAbilityID::IdIdle;
}

AActor* ICommands::GetActiveCommandTargetActor()
{
	const UCommandData* CommandData = GetIsValidCommandData();
	if (not CommandData)
	{
		return nullptr;
	}
	const FQueueCommand* ActiveCommand = CommandData->GetCurrentQueuedCommand();
	if (not ActiveCommand || not ActiveCommand->TargetActor.IsValid())
	{
		return nullptr;
	}
	return ActiveCommand->TargetActor.Get();
}

void ICommands::ClearQueuedCommandsAfterActive()
{
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		CommandData->ClearQueuedCommandsAfterActive();
	}
}

ECommandQueueError ICommands::ThrowGrenadeBeforeActiveCommand(const FVector& Location,
                                                              const EGrenadeAbilityType GrenadeAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* CommandData = GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	TGuardValue<bool> InsertGuard(CommandData->bM_InsertNewCommandBeforeActive, true);
	return ThrowGrenade(Location, false, GrenadeAbilityType);
}

ECommandQueueError ICommands::AimAbilityBeforeActiveCommand(const FVector& Location,
                                                            const EAimAbilityType AimAbilityType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* CommandData = GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	TGuardValue<bool> InsertGuard(CommandData->bM_InsertNewCommandBeforeActive, true);
	return AimAbility(Location, false, AimAbilityType);
}

void ICommands::ExecuteMoveCommand(const FVector MoveToLocation)
{
	// non-pure so no overwrite needed in base-classes that don't use this.
}

void ICommands::TerminateMoveCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Terminated move command! (in ICommands)");
	}
}

void ICommands::TerminateMoveCommandForMovementReplacement()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Terminated move command for movement replacement! (in ICommands)");
	}
}

void ICommands::ExecuteReinforceCommand(AActor* ReinforcementTarget)
{
}

void ICommands::TerminateReinforceCommand()
{
}

void ICommands::ExecuteStopCommand()
{
}

void ICommands::ExecuteAttackCommand(AActor* TargetActor)
{
	// non-pure so no overwrite needed in base-classes that don't use this.
}

void ICommands::TerminateAttackCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished attack command! (in ICommands)");
	}
}

void ICommands::ExecuteAttackGroundCommand(const FVector GroundLocation)
{
}

void ICommands::TerminateAttackGroundCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished attack ground command! (in ICommands)");
	}
}

void ICommands::ExecutePatrolCommand(const FVector PatrolToLocation)
{
	// non-pure so no overwrite needed in base-classes that don't use this.
}

void ICommands::TerminatePatrolCommand()
{
	// non-pure so no overwrite needed in base-classes that don't use this.
}

void ICommands::ExecuteMarchCommand(const FVector MarchToLocation)
{
	// Only squads march; anything else rejects the order without stalling its queue.
	DoneExecutingCommand(EAbilityID::IdMarch);
}

void ICommands::TerminateMarchCommand()
{
	// non-pure so no overwrite needed in base-classes that don't use this.
}

void ICommands::ExecuteReverseCommand(const FVector ReverseToLocation)
{
	// non-pure so no overwrite needed in base-classes that don't use this.
}

void ICommands::TerminateRotateTowardsCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished Rotate to command! (in ICommands)");
	}
}

void ICommands::ExecuteCreateBuildingCommand(const FVector BuildingLocation, const FRotator BuildingRotation)
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("start create building commands! (in ICommands)");
	}
}

void ICommands::TerminateCreateBuildingCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished create building commands! (in ICommands)");
	}
}

void ICommands::ExecuteConvertToVehicleCommand()
{
}

void ICommands::TerminateConvertToVehicleCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Terminate convert to vehicle command! (in ICommands)");
	}
}

void ICommands::ExecuteHarvestResourceCommand(ACPPResourceMaster* TargetResource)
{
}

void ICommands::ExecuteReturnCargoCommand(AActor* PlayerChosenDropOffActor)
{
}

void ICommands::TerminateReturnCargoCommand()
{
}

void ICommands::TerminateHarvestResourceCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished harvest resource command! (in ICommands)");
	}
}

void ICommands::ExecutePickupItemCommand(AItemsMaster* TargetItem)
{
}

void ICommands::TerminatePickupItemCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished pickup item command! (in ICommands)");
	}
}

void ICommands::ExecuteSwitchWeaponsCommand()
{
}

void ICommands::TerminateSwitchWeaponsCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished Switch weapon command! (In ICommands)");
	}
}

void ICommands::ExecuteScavengeObject(AActor* TargetObject)
{
}

void ICommands::TerminateScavengeObject()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished Scavenge object command! (In ICommands)");
	}
}

void ICommands::ExecuteDigIn()
{
}

void ICommands::TerminateDigIn()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished DigIn command! (in ICommands)");
	}
}

void ICommands::ExecuteBreakCover()
{
}

void ICommands::TerminateBreakCover()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished BreakCover Command! (in ICommands)");
	}
}

void ICommands::ExecutePickUpBridge()
{
	DoneExecutingCommand(EAbilityID::IdPickUpBridge);
}

void ICommands::TerminatePickUpBridge()
{
}

void ICommands::ExecuteFireRockets()
{
	// Uses component, implement in childs.
}

void ICommands::TerminateFireRockets()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished FireRockets Command! (in ICommands)");
	}
}

void ICommands::ExecuteCancelFireRockets()
{
}

void ICommands::TerminateCancelFireRockets()
{
	// nothing to do, instant ability.
}


void ICommands::ExecuteThrowGrenadeCommand(const FVector TargetLocation,
                                           const EGrenadeAbilityType GrenadeAbilityType)
{
}

void ICommands::TerminateThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType)
{
}

void ICommands::ExecuteCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType)
{
}

void ICommands::TerminateCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType)
{
}

void ICommands::ExecuteAimAbilityCommand(const FVector TargetLocation, const EAimAbilityType AimAbilityType)
{
}

void ICommands::TerminateAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
}

void ICommands::ExecuteAttachedWeaponAbilityCommand(const FVector TargetLocation,
                                                    const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
}

void ICommands::TerminateAttachedWeaponAbilityCommand(const EAttachWeaponAbilitySubType AttachedWeaponAbilityType)
{
}

void ICommands::ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType)
{
}

void ICommands::TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType)
{
}

void ICommands::ExecuteCancelAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
}

void ICommands::TerminateCancelAimAbilityCommand(const EAimAbilityType AimAbilityType)
{
}

void ICommands::ExecuteRepairCommand(AActor* TargetActor)
{
}

void ICommands::TerminateRepairCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished Repair Command! (in ICommands)");
	}
}

void ICommands::ExecuteReturnToBase()
{
}

void ICommands::TerminateReturnToBase()
{
}

void ICommands::ExecuteRetreatCommand(const FVector RetreatLocation)
{
	static_cast<void>(RetreatLocation);
}

void ICommands::TerminateRetreatCommand()
{
}

void ICommands::ExecuteEnterCargoCommand(AActor* CarrierActor)
{
	// Non-pure; override in concrete controllers. Typically:
	// - validate CarrierActor
	// - start pathing/boarding logic
	// - when boarded, call DoneExecutingCommand(EAbilityID::IdEnterCargo)
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("ExecuteEnterCargoCommand (base)", FColor::Blue);
	}
}

void ICommands::TerminateEnterCargoCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("TerminateEnterCargoCommand (base)", FColor::Blue);
	}
}

void ICommands::ExecuteManAbandonedTeamWeaponCommand(AActor* TeamWeaponActor)
{
	static_cast<void>(TeamWeaponActor);
}

void ICommands::TerminateManAbandonedTeamWeaponCommand()
{
}

void ICommands::ExecuteExitCargoCommand()
{
	// Non-pure; override in concrete controllers. Typically:
	// - start disembark logic (pick egress, unattach, enable movement)
	// - when done, call DoneExecutingCommand(EAbilityID::IdExitCargo)
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("ExecuteExitCargoCommand (base)", FColor::Blue);
	}
}

void ICommands::TerminateExitCargoCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("TerminateExitCargoCommand (base)", FColor::Blue);
	}
}

void ICommands::ExecuteCaptureCommand(AActor* CaptureTarget)
{
}

void ICommands::TerminateCaptureCommand()
{
}

void ICommands::ExecuteFieldConstructionCommand(const EFieldConstructionType FieldConstruction,
                                                const FVector& ConstructionLocation,
                                                const FRotator& ConstructionRotation, AActor* StaticPreviewActor)
{
}

void ICommands::TerminateFieldConstructionCommand(EFieldConstructionType FieldConstructionType,
                                                  AActor* StaticPreviewActor)
{
}

void ICommands::ExecuteResearchTechnologyCommand(const ETechnology Technology)
{
	UPlayerTechManager* PlayerTechManager = GetPlayerTechManagerForOwner();
	if (not IsValid(PlayerTechManager))
	{
		DoneExecutingCommand(EAbilityID::IdResearchTechnology);
		return;
	}

	// The tech manager is the single post-research authority: it blocks duplicates, applies effects,
	// plays component-defined custom voice lines, and tells all research command cards to prune themselves.
	PlayerTechManager->OnTechResearched(Technology);

	// Do not play the generic research-complete line here; tech audio must come from component custom lines.
	DoneExecutingCommand(EAbilityID::IdResearchTechnology);
}

void ICommands::TerminateResearchTechnologyCommand(const ETechnology Technology)
{
	static_cast<void>(Technology);
}

void ICommands::NoQueue_ExecuteSetResourceConversionEnabled(const bool bEnabled)
{
}

void ICommands::NoQueue_ExecuteSetResourceConversionTypeEnabled(const bool bEnabled, const int32 ConversionType)
{
	static_cast<void>(ConversionType);
	NoQueue_ExecuteSetResourceConversionEnabled(bEnabled);
}


void ICommands::ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand)
{
	// non-pure so no overwrite needed in base-classes that don't use this.
}

void ICommands::TerminateReverseCommand()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Finished turn reverse command! (in ICommands)");
	}
}

void ICommands::TerminateReverseCommandForMovementReplacement()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Terminated reverse command for movement replacement! (in ICommands)");
	}
}

void ICommands::SetUnitToIdle()
{
	if (UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		if (UnitCommandData->GetCurrentActiveCommand() == EAbilityID::IdPDMerge)
		{
			SetPDMergeSourceIdle(*UnitCommandData);
			return;
		}
		TerminateActiveCommand(UnitCommandData);
		// Clear command queue.
		UnitCommandData->ClearCommands(ECommandQueueClearReason::Cancelled);
		// Custom reset logic that is unit-specific.
		SetUnitToIdleSpecificLogic();
	}
}

void ICommands::SetUnitToIdleForNewOrder()
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not UnitCommandData)
	{
		return;
	}
	const bool bHasActiveCommand = UnitCommandData->GetCurrentQueuedCommand() != nullptr;
	if (not bHasActiveCommand || not GetMustFinishActiveCommandBeforeNewOrder())
	{
		SetUnitToIdle();
		return;
	}
	// The running command may not be interrupted: drop (and refund) what waited behind it, so the new order is
	// appended right after it and runs once it is done. A second order replaces the first held one.
	UnitCommandData->ClearQueuedCommandsAfterActive();
	OnNewOrderHeldBehindActiveCommand();
}

void ICommands::TerminateActiveCommand(const UCommandData* CommandData)
{
	// A command that waits for a hold to end is not running: terminating it again could undo another command's setup.
	if (not CommandData || CommandData->GetIsActiveCommandWaitingForHoldRelease())
	{
		return;
	}
	// Terminate logic for the last active command type.
	const EAbilityID LastActiveCommand = CommandData->GetCurrentActiveCommand();
	TerminateCommand(LastActiveCommand);
}

void ICommands::PrepareForImmediateMovementCommand(UCommandData* UnitCommandData)
{
	if (not IsValid(UnitCommandData))
	{
		return;
	}

	// A held move is not running, so there is no locomotion to hand over to the new one.
	if (not UnitCommandData->GetIsCurrentCommandAMovementCommand() ||
		UnitCommandData->GetIsActiveCommandWaitingForHoldRelease())
	{
		SetUnitToIdleForNewOrder();
		return;
	}

	TerminateActiveMovementCommandForMovementReplacement(UnitCommandData);
	UnitCommandData->ClearCommands(ECommandQueueClearReason::ReplacedByImmediateCommand);
	SetUnitToIdleSpecificLogic();
}

void ICommands::TerminateActiveMovementCommandForMovementReplacement(const UCommandData* CommandData)
{
	if (not CommandData)
	{
		return;
	}

	const EAbilityID LastActiveCommand = CommandData->GetCurrentActiveCommand();
	switch (LastActiveCommand)
	{
	case EAbilityID::IdMove:
		TerminateMoveCommandForMovementReplacement();
		break;
	case EAbilityID::IdReverseMove:
		TerminateReverseCommandForMovementReplacement();
		break;
	default:
		break;
	}
}

void ICommands::OnUnitIdleAndNoNewCommands()
{
	if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString("Unit Idle and no commands left! (in ICommands)");
	}
	if (UCommandData* UnitCommandData = GetIsValidCommandData())
	{
		if (UnitCommandData->M_FinalRotation.bFinishedCommandQueueWithFinalRotation)
		{
			// Reset guard flag; the final rotation was just completed.
			UnitCommandData->M_FinalRotation.bFinishedCommandQueueWithFinalRotation = false;
		}
		else
		{
			OnUnitIdleAndNoNewCommandsDelegate.Broadcast();
		}
	}
}


void ICommands::DoneExecutingCommand(const EAbilityID AbilityFinished)
{
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		// The active command waits for a hold to end and is not running: this report is stale, and acting on it would
		// drop the command the hold is keeping.
		if (CommandData->GetIsActiveCommandWaitingForHoldRelease())
		{
			return;
		}
		if constexpr (DeveloperSettings::Debugging::GCommands_Compile_DebugSymbols)
		{
			RTSFunctionLibrary::PrintString("Unit done executing command!", FColor::Red);
		}
		if (FTeamWeaponBarrageLog::GetIsOn())
		{
			FTeamWeaponBarrageLog::Ends(GetOwnerActor(), CommandData->GetCurrentlyActiveCommandType(),
				*(TEXT("queue: reported done ") + Global_GetAbilityIDAsString(AbilityFinished)));
		}
		if (AbilityFinished == EAbilityID::IdPDMerge)
		{
			FinishPDMergeExecution(*CommandData);
			return;
		}
		TerminateCommand(AbilityFinished);
		CommandData->ExecuteCommand(false);
	}
}

bool ICommands::TryDoneExecutingCommand(
	const EAbilityID AbilityFinished,
	const uint64 CommandExecutionSerial)
{
	if (not GetDoesCurrentCommandExecutionMatch(AbilityFinished, CommandExecutionSerial))
	{
		return false;
	}

	DoneExecutingCommand(AbilityFinished);
	return true;
}

bool ICommands::GetDoesCurrentCommandExecutionMatch(
	const EAbilityID ExpectedAbility,
	const uint64 CommandExecutionSerial)
{
	const UCommandData* const CommandData = GetIsValidCommandData();
	if (not IsValid(CommandData) || CommandExecutionSerial == 0)
	{
		return false;
	}

	return CommandData->GetCurrentlyActiveCommandType() == ExpectedAbility &&
		CommandData->GetCurrentCommandExecutionSerial() == CommandExecutionSerial;
}

void ICommands::OnCommandExecutionStarting(const EAbilityID AbilityStarting)
{
	(void)AbilityStarting;
}

ECommandQueueError ICommands::EnterCargo(AActor* CarrierActor, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	if (IsValid(CarrierActor) && not IsValid(CarrierActor->FindComponentByClass<UCargo>()))
	{
		return EnterCargo_TakeCoverAtTargetInstead(*CarrierActor, bSetUnitToIdle);
	}

	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdEnterCargo);
	if (AbilityError != ECommandQueueError::NoError) { return AbilityError; }

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdEnterCargo,
		FVector::ZeroVector,
		CarrierActor,
		FRotator::ZeroRotator);
}

ECommandQueueError ICommands::EnterCargo_TakeCoverAtTargetInstead(const AActor& CoverActor, const bool bSetUnitToIdle)
{
	// Trenches no longer carry a UCargo: soldiers use the cover system there. Mission and level orders that still
	// send squads "into" a trench walk them to it and, where the card allows, have them take the cover and hold.
	const ECommandQueueError MoveError = MoveToLocation(CoverActor.GetActorLocation(), bSetUnitToIdle,
	                                                   FRotator::ZeroRotator);
	if (MoveError != ECommandQueueError::NoError)
	{
		return MoveError;
	}
	// Squads whose card has the cover order also hold in the trench's cover; the others take it through the automatic
	// cover system once they idle there.
	if (GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdEnterCoverAndHold) == ECommandQueueError::NoError)
	{
		EnterCoverAndHold(false);
	}
	return ECommandQueueError::NoError;
}

ECommandQueueError ICommands::ManAbandonedTeamWeapon(AActor* TeamWeaponActor, const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdManAbandonedTeamWeapon,
		FVector::ZeroVector,
		TeamWeaponActor,
		FRotator::ZeroRotator);
}

ECommandQueueError ICommands::TowActor(AActor* ActorToTow, const ETowedActorTarget TowSubtype,
                                       const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(EAbilityID::IdTowActor, FVector::ZeroVector, ActorToTow,
	                                              FRotator::ZeroRotator, static_cast<int32>(TowSubtype));
}

ECommandQueueError ICommands::DetachTow(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	if (not FAbilityHelpers::GetCanExecuteDetachTow(GetOwnerActor()))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdDetachTow);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(EAbilityID::IdDetachTow, FVector::ZeroVector, nullptr,
	                                              FRotator::ZeroRotator);
}

ECommandQueueError ICommands::ActivateShield(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(
		EAbilityID::IdActivateShield);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}

	IShieldOwner* ShieldOwner = Cast<IShieldOwner>(GetOwnerActor());
	UShieldComponent* ShieldComponent = ShieldOwner == nullptr ? nullptr : ShieldOwner->GetShield();
	if (not IsValid(ShieldComponent) || not ShieldComponent->CanActivateShield() ||
		GetHasCommandInQueue(EAbilityID::IdActivateShield))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(EAbilityID::IdActivateShield);
}

void ICommands::ExecuteActivateShieldCommand()
{
	IShieldOwner* ShieldOwner = Cast<IShieldOwner>(GetOwnerActor());
	UShieldComponent* ShieldComponent = ShieldOwner == nullptr ? nullptr : ShieldOwner->GetShield();
	if (IsValid(ShieldComponent))
	{
		ShieldComponent->ActivateShield(FShieldActivationOverrides());
	}

	DoneExecutingCommand(EAbilityID::IdActivateShield);
}

void ICommands::TerminateActivateShieldCommand()
{
}

ECommandQueueError ICommands::RegisterAsBlackboardIdle(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdRegisterUnitAsBlackboardIdle,
		FVector::ZeroVector,
		nullptr,
		FRotator::ZeroRotator);
}

ECommandQueueError ICommands::ExitCargo(const bool bSetUnitToIdle)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	const ECommandQueueError AbilityError = GetIsAbilityOnCommandCardAndNotOnCooldown(EAbilityID::IdExitCargo);
	if (AbilityError != ECommandQueueError::NoError)
	{
		return AbilityError;
	}

	if (bSetUnitToIdle)
	{
		SetUnitToIdleForNewOrder();
	}

	return UnitCommandData->AddAbilityToTCommands(
		EAbilityID::IdExitCargo,
		FVector::ZeroVector,
		nullptr,
		FRotator::ZeroRotator);
}

void ICommands::SetCommandQueueEnabled(const bool bSetEnabled)
{
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		if (bSetEnabled)
		{
			SetUnitToIdle();
		}
		CommandData->bM_IsCommandQueueEnabled = bSetEnabled;
	}
}

void ICommands::RotateTowardsFinalMovementRotation()
{
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		if (CommandData->M_FinalRotation.bIsSet)
		{
			// To guard the broadcast on unit idle, so we don't get a double call of finishing the rotation after
			// we finished a command queue and execute the final rotation.
			CommandData->M_FinalRotation.bFinishedCommandQueueWithFinalRotation = true;
			RotateTowards(CommandData->M_FinalRotation.Rotation, true);
			CommandData->M_FinalRotation.bIsSet = false;
		}
	}
}

void ICommands::ResetRotateTowardsFinalMovementRotation()
{
	if (UCommandData* CommandData = GetIsValidCommandData())
	{
		// Reset the flag, the rotation will be repopulated when the set flag is set too.
		CommandData->M_FinalRotation.bIsSet = false;
	}
}

void ICommands::TerminateCommand(const EAbilityID AbilityToKill)
{
	switch (AbilityToKill)
	{
	case EAbilityID::IdMove:
		TerminateMoveCommand();
		break;
	case EAbilityID::IdPatrol:
		TerminatePatrolCommand();
		break;
	case EAbilityID::IdGrapple:
		TerminateGrappleCommand();
		break;
	case EAbilityID::IdMarch:
		TerminateMarchCommand();
		break;
	case EAbilityID::IdAttack:
		TerminateAttackCommand();
		break;
	case EAbilityID::IdAttackGround:
		TerminateAttackGroundCommand();
		break;
	case EAbilityID::IdReverseMove:
		TerminateReverseCommand();
		break;
	case EAbilityID::IdRotateTowards:
		TerminateRotateTowardsCommand();
		break;
	case EAbilityID::IdIdle:
		break;
	case EAbilityID::IdCreateBuilding:
		TerminateCreateBuildingCommand();
		break;
	case EAbilityID::IdConvertToVehicle:
		TerminateConvertToVehicleCommand();
		break;
	case EAbilityID::IdHarvestResource:
		TerminateHarvestResourceCommand();
		break;
	case EAbilityID::IdReturnCargo:
		TerminateReturnCargoCommand();
		break;
	case EAbilityID::IdPickupItem:
		TerminatePickupItemCommand();
		break;
	case EAbilityID::IdSwitchWeapon:
		TerminateSwitchWeaponsCommand();
		break;
	case EAbilityID::IdScavenge:
		TerminateScavengeObject();
		break;
	case EAbilityID::IdDigIn:
		TerminateDigIn();
		break;
	case EAbilityID::IdBreakCover:
		TerminateBreakCover();
		break;
	case EAbilityID::IdPickUpBridge:
		TerminatePickUpBridge();
		break;
	case EAbilityID::IdFireRockets:
		TerminateFireRockets();
		break;
	case EAbilityID::IdCancelRocketFire:
		TerminateCancelFireRockets();
		break;
	case EAbilityID::IdThrowGrenade:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}

			const FQueueCommand* CurrentCommand = CommandData->GetCurrentQueuedCommand();
			if (CurrentCommand == nullptr)
			{
				return;
			}

			TerminateThrowGrenadeCommand(CurrentCommand->GetGrenadeAbilitySubtype());
		}
		break;
	case EAbilityID::IdCancelThrowGrenade:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}

			const FQueueCommand* CurrentCommand = CommandData->GetCurrentQueuedCommand();
			if (CurrentCommand == nullptr)
			{
				return;
			}

			TerminateCancelThrowGrenadeCommand(CurrentCommand->GetGrenadeAbilitySubtype());
		}
		break;
	case EAbilityID::IdAimAbility:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}

			const FQueueCommand* CurrentCommand = CommandData->GetCurrentQueuedCommand();
			if (CurrentCommand == nullptr)
			{
				return;
			}

			TerminateAimAbilityCommand(CurrentCommand->GetAimAbilitySubtype());
		}
		break;
	case EAbilityID::IdAttachedWeapon:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}

			const FQueueCommand* CurrentCommand = CommandData->GetCurrentQueuedCommand();
			if (CurrentCommand == nullptr)
			{
				return;
			}

			TerminateAttachedWeaponAbilityCommand(CurrentCommand->GetAttachedWeaponAbilitySubtype());
		}
		break;
	case EAbilityID::IdSwapTurret:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}

			const FQueueCommand* CurrentCommand = CommandData->GetCurrentQueuedCommand();
			if (CurrentCommand == nullptr)
			{
				return;
			}

			TerminateTurretSwapCommand(CurrentCommand->GetTurretSwapAbilitySubtype());
		}
		break;
	case EAbilityID::IdCancelAimAbility:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}

			const FQueueCommand* CurrentCommand = CommandData->GetCurrentQueuedCommand();
			if (CurrentCommand == nullptr)
			{
				return;
			}

			TerminateCancelAimAbilityCommand(CurrentCommand->GetAimAbilitySubtype());
		}
		break;
	case EAbilityID::IdRepair:
		TerminateRepairCommand();
		break;
	case EAbilityID::IdReturnToBase:
		TerminateReturnToBase();
		break;
	case EAbilityID::IdRetreat:
		TerminateRetreatCommand();
		break;
	case EAbilityID::IdPDMerge:
		TerminatePDMergeCommand();
		break;
	case EAbilityID::IdEnterCargo:
		TerminateEnterCargoCommand();
		break;
	case EAbilityID::IdManAbandonedTeamWeapon:
		TerminateManAbandonedTeamWeaponCommand();
		break;
	case EAbilityID::IdExitCargo:
		TerminateExitCargoCommand();
		break;
	case EAbilityID::IdCapture:
		TerminateCaptureCommand();
		break;
	case EAbilityID::IdTowActor:
		TerminateTowActorCommand();
		break;
	case EAbilityID::IdDetachTow:
		TerminateDetachTowCommand();
		break;
	case EAbilityID::IdCrewRepair:
		TerminateCrewRepairCommandForCurrentQueue();
		break;
	case EAbilityID::IdHeal:
		TerminateHealCommand();
		break;
	case EAbilityID::IdEnterCoverAndHold:
		TerminateEnterCoverAndHoldCommand();
		break;
	case EAbilityID::IdActivateShield:
		TerminateActivateShieldCommand();
		break;
	case EAbilityID::IdRegisterUnitAsBlackboardIdle:
		TerminateRegisterUnitAsBlackboardIdleCommand();
		break;
	case EAbilityID::IdResearchTechnology:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}

			const FQueueCommand* CurrentCommand = CommandData->GetCurrentQueuedCommand();
			if (CurrentCommand == nullptr)
			{
				return;
			}

			TerminateResearchTechnologyCommand(CurrentCommand->GetResearchTechnologySubtype());
		}
		break;
	case EAbilityID::IdApplyBehaviour:
		// No terminate; behaviour auto expires.
		break;
	case EAbilityID::IdActivateMode:
		break;
	case EAbilityID::IdDisableMode:
		break;
	case EAbilityID::IdReinforceSquad:
		TerminateReinforceCommand();
		break;
	case EAbilityID::IdFieldConstruction:
		{
			UCommandData* CommandData = GetIsValidCommandData();
			if (not CommandData)
			{
				return;
			}
			// Will call back the terminate logic on the Owner but with the preview actor and the subtype
			// so we know which ability was cancelled.
			CommandData->TerminateFieldConstructionCommand();
		}
		break;
	default:
		RTSFunctionLibrary::PrintString(
			"Command has no termination logic implemented."
			"\n at function TerminateCommand"
			"\n for command: " + Global_GetAbilityIDAsString(AbilityToKill));
		break;
	}
}

bool ICommands::GetAreTechnologyRequirementsMet(const TArray<ETechnology>& RequiredTechnologies) const
{
	AActor* OwnerActor = const_cast<ICommands*>(this)->GetOwnerActor();
	const int32 Owner = CommandDataPrivate::GetPayingPlayerOfUnit(OwnerActor);
	if (IsValid(OwnerActor) && not FRTSPlayerStates::HasPlayerState(OwnerActor, Owner))
	{
		// An unresolved match owner must never inherit the AI exemption.
		return not FRTSPlayers::HasMatchRoles() || FRTSPlayers::HasMatchEconomyExemption(Owner);
	}
	UPlayerTechManager* PlayerTechManager = GetPlayerTechManagerForOwner();
	if (not IsValid(PlayerTechManager))
	{
		return false;
	}

	return PlayerTechManager->HasAllRequiredTechnologies(RequiredTechnologies);
}

UPlayerTechManager* ICommands::GetPlayerTechManagerForOwner() const
{
	AActor* OwnerActor = const_cast<ICommands*>(this)->GetOwnerActor();
	if (not IsValid(OwnerActor))
	{
		return nullptr;
	}

	// Null for an AI or neutral owner: it has no technologies and does not read another player's.
	return FRTSPlayerStates::GetTechManagerOfPlayer(OwnerActor, CommandDataPrivate::GetPayingPlayerOfUnit(OwnerActor));
}

ECommandQueueError ICommands::GetIsAbilityOnCommandCardAndNotOnCooldown(const EAbilityID AbilityToCheck)
{
	UCommandData* UnitCommandData = GetIsValidCommandData();
	if (not IsValid(UnitCommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}

	const TArray<EAbilityID> UnitAbilities = UnitCommandData->GetAbilityIds();
	if (not UnitAbilities.Contains(AbilityToCheck))
	{
		return ECommandQueueError::AbilityNotAllowed;
	}

	const FUnitAbilityEntry* AbilityEntry = UnitCommandData->GetAbilityEntry(AbilityToCheck);
	if (AbilityEntry && AbilityEntry->CooldownRemaining > 0)
	{
		return ECommandQueueError::AbilityOnCooldown;
	}

	return ECommandQueueError::NoError;
}


void ICommands::ExecuteTowActorCommand(AActor* TowTargetActor, const ETowedActorTarget TowSubtype)
{
	DoneExecutingCommand(EAbilityID::IdTowActor);
}

void ICommands::TerminateTowActorCommand()
{
}

void ICommands::ExecuteDetachTowCommand()
{
	DoneExecutingCommand(EAbilityID::IdDetachTow);
}

void ICommands::TerminateDetachTowCommand()
{
}

void ICommands::ExecuteRegisterUnitAsBlackboardIdleCommand()
{
	AActor* OwnerActor = GetOwnerActor();
	if (not IsValid(OwnerActor))
	{
		RTSFunctionLibrary::ReportError(
			"Unable to register unit as blackboard idle because the ICommands owner actor is invalid.");
		DoneExecutingCommand(EAbilityID::IdRegisterUnitAsBlackboardIdle);
		return;
	}

	// The unit goes on the blackboard of the controller that plays its own player.
	AEnemyController* EnemyController = FRTS_Statics::GetEnemyControllerOfUnit(OwnerActor);
	if (not IsValid(EnemyController))
	{
		DoneExecutingCommand(EAbilityID::IdRegisterUnitAsBlackboardIdle);
		return;
	}

	// Harvesters keep harvesting (UHarvester::StartAutonomousHarvest); they never join the AI's unit pools.
	if (FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(OwnerActor))
	{
		DoneExecutingCommand(EAbilityID::IdRegisterUnitAsBlackboardIdle);
		return;
	}
	UEnemyDirectControlComponent* EnemyDirectControlComponent = EnemyController->GetEnemyDirectControlComponent();
	if (not IsValid(EnemyDirectControlComponent))
	{
		DoneExecutingCommand(EAbilityID::IdRegisterUnitAsBlackboardIdle);
		return;
	}
	using namespace EnemyAISettings;
	if constexpr (DeveloperSettings::Debugging::GEnemyController_StrategicAI_Compile_DebugSymbols &&
		Debugging::RegisteringByIcommandsDebugging)
	{
		const FVector Location = OwnerActor->GetActorLocation() +
			FVector(0, 0, Debugging::RegisteringByICommandsOffset);
		const FString DebugText = "Blackboard Idle through Icommands!";
		DrawDebugString(OwnerActor->GetWorld(), Location, DebugText, nullptr, FColor::Red, 20.0f, false);
	}

	EnemyDirectControlComponent->RegisterDirectControlUnit(OwnerActor);
	DoneExecutingCommand(EAbilityID::IdRegisterUnitAsBlackboardIdle);
}

void ICommands::TerminateRegisterUnitAsBlackboardIdleCommand()
{
}

void ICommands::OnActorBeingTowed(AActor* TowingVehicle, UVehicleTowComponent* TowComp)
{
}
