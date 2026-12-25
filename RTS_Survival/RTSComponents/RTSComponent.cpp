// Copyright (C) Bas Blokzijl - All rights reserved.


#include "RTSComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"
#include "RTS_Survival/UnitTests/TestTurrets/ATestTurretOwner.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "TacticalAIComponents/TacticalAISquad/EnemySquadTacticalAI.h"
#include "TacticalAIComponents/TacticalAITank/EnemyTankTacticalAI.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpBonuses/PanzerwerferReloadBonus/PanzerwerferReloadBonusSubsystem.h"


URTSComponent::URTSComponent()
	: OwningPlayer(1),
	  UnitType(EAllUnitType::UNType_Squad),
	  bAddToGameState(false), M_UnitSubType(0)

{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URTSComponent::SetUnitInCombat(const bool bInCombat)
{
	if (not bInCombat)
	{
		// Unit not in combat anymore, instant reset.
		bM_IsUnitInCombat = false;
		return;
	}
	if (const UWorld* World = GetWorld())
	{
		M_LastCombatEventSeconds = World->GetTimeSeconds();
	}
	if (bM_IsUnitInCombat)
	{
		// Unit already in combat, no need to set it again.
		return;
	}
	bM_IsUnitInCombat = true;
	if (GetHasTacticalAI())
	{
		M_EnemyTatcicalAIComp->OnUnitInCombat();
	}
	TWeakObjectPtr<URTSComponent> WeakThis(this);
	auto OnOutOfCombat = [WeakThis]()-> void
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->bM_IsUnitInCombat = false;
	};
	if (UWorld* World = GetWorld())
	{
		// Only reached when the unit goes from not fighting to fighting, at most once per in-combat period; the
		// subsystem returns at once on maps that do not run the dynamic battle music.
		if (URTSDynamicMusicSubsystem* const DynamicMusicSubsystem = World->GetSubsystem<URTSDynamicMusicSubsystem>())
		{
			DynamicMusicSubsystem->ReportUnitEnteredCombat(*this);
		}
		FTimerDelegate TimerDelegate;
		TimerDelegate.BindLambda(OnOutOfCombat);
		World->GetTimerManager().SetTimer(M_UnitInCombatTimerHandle,
		                                  OnOutOfCombat, M_UnitInCombatTimeElapse, false);
	}
	OnUnitEnteredCombat.Broadcast();
}

float URTSComponent::GetSecondsSinceLastCombatEvent() const
{
	const UWorld* World = GetWorld();
	if (M_LastCombatEventSeconds < 0.f || not IsValid(World))
	{
		return TNumericLimits<float>::Max();
	}
	return World->GetTimeSeconds() - M_LastCombatEventSeconds;
}

FString URTSComponent::GetDisplayName(bool& bOutIsValidString) const
{
	switch (UnitType)
	{
	case EAllUnitType::UNType_None:
		bOutIsValidString = false;
		return "";
	case EAllUnitType::UNType_Squad:
		bOutIsValidString = true;
		return Global_GetSquadDisplayName(GetSubtypeAsSquadSubtype());
	case EAllUnitType::UNType_Harvester:
		bOutIsValidString = true;
		return "Harvester";
	case EAllUnitType::UNType_Tank:
		bOutIsValidString = true;
		return Global_GetTankDisplayName(GetSubtypeAsTankSubtype());
	case EAllUnitType::UNType_Nomadic:
		bOutIsValidString = true;
		return Global_GetNomadicDisplayName(GetSubtypeAsNomadicSubtype());
	case EAllUnitType::UNType_BuildingExpansion:
		bOutIsValidString = true;
		return "Building Expansion";
	case EAllUnitType::UNType_Aircraft:
		bOutIsValidString = true;
		return Global_GetAircraftDisplayName(GetSubtypeAsAircraftSubtype());
	case EAllUnitType::UNType_StandaloneTurret:
		bOutIsValidString = true;
		return StaticEnum<EStandaloneTurretSubtype>()->GetDisplayNameTextByValue(
			static_cast<int64>(GetSubtypeAsStandaloneTurretSubtype())).ToString();
	case EAllUnitType::UNType_GarrisonBuilding:
		bOutIsValidString = true;
		return "Apartment Building";
	}
	bOutIsValidString = false;
	return "None";
}

void URTSComponent::DeregisterFromGameState() const
{
	if (FRTSPlayers::HasMatchRoles() && not FRTSPlayers::IsPlayerInMask(OwningPlayer, FRTSMatchSlots::Active()))
	{
		return;
	}
	if (GetWorld() == nullptr)
	{
		return;
	}
	AActor* ParentActor = GetOwner();
	UGameUnitManager* GameUnitManager = FindGameUnitManager();
	if (not IsValid(ParentActor) || not IsValid(GameUnitManager) || not bAddToGameState)
	{
		RTSFunctionLibrary::ReportError("Could not obtain valid"
			"GameUnitManager in URTSComponent::DeregisterFromGameState");
		return;
	}
	RemoveOwnerFromUnitManager(*GameUnitManager, *ParentActor, OwningPlayer);
}

UGameUnitManager* URTSComponent::FindGameUnitManager() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}
	const ACPPGameState* GameState = Cast<ACPPGameState>(World->GetGameState());
	if (not IsValid(GameState))
	{
		return nullptr;
	}
	return GameState->GetGameUnitManager();
}

bool URTSComponent::AddOwnerToUnitManager(UGameUnitManager& GameUnitManager, AActor& ParentActor,
                                          const uint8 Player) const
{
	if (ASquadUnit* SquadUnit = Cast<ASquadUnit>(&ParentActor))
	{
		GameUnitManager.AddSquadUnitForPlayer(SquadUnit, Player);
		return true;
	}
	if (ATankMaster* Tank = Cast<ATankMaster>(&ParentActor))
	{
		GameUnitManager.AddTankForPlayer(Tank, Player);
		return true;
	}
	if (AAircraftMaster* Aircraft = Cast<AAircraftMaster>(&ParentActor))
	{
		GameUnitManager.AddAircraftForPlayer(Aircraft, Player);
		return true;
	}
	if (ABuildingExpansion* Bxp = Cast<ABuildingExpansion>(&ParentActor))
	{
		GameUnitManager.AddBxpForPlayer(Bxp, Player);
		return true;
	}
	// Test turret owners, standalone turrets and every other pawn or actor with health share the generic list.
	if (ParentActor.IsA(ATestTurretOwner::StaticClass())
		|| ParentActor.IsA(AHpPawnMaster::StaticClass())
		|| ParentActor.IsA(AHPActorObjectsMaster::StaticClass()))
	{
		GameUnitManager.AddActorForPlayer(&ParentActor, Player);
		return true;
	}
	return false;
}

void URTSComponent::RemoveOwnerFromUnitManager(UGameUnitManager& GameUnitManager, AActor& ParentActor,
                                               const uint8 Player) const
{
	if (ASquadUnit* SquadUnit = Cast<ASquadUnit>(&ParentActor))
	{
		GameUnitManager.RemoveSquadUnitForPlayer(SquadUnit, Player);
		return;
	}
	if (ATankMaster* Tank = Cast<ATankMaster>(&ParentActor))
	{
		GameUnitManager.RemoveTankForPlayer(Tank, Player);
		return;
	}
	if (AAircraftMaster* Aircraft = Cast<AAircraftMaster>(&ParentActor))
	{
		GameUnitManager.RemoveAircraftForPlayer(Aircraft, Player);
		return;
	}
	if (ABuildingExpansion* Bxp = Cast<ABuildingExpansion>(&ParentActor))
	{
		GameUnitManager.RemoveBxpForPlayer(Bxp, Player);
		return;
	}
	GameUnitManager.RemoveActorForPlayer(&ParentActor, Player);
}

void URTSComponent::MoveOwnerInGameState(const uint8 OldOwningPlayer, const uint8 NewOwningPlayer) const
{
	AActor* ParentActor = GetOwner();
	UGameUnitManager* GameUnitManager = FindGameUnitManager();
	// Silent: an owner that is not kept in the game state has nothing to move.
	if (not bAddToGameState || not IsValid(ParentActor) || not IsValid(GameUnitManager))
	{
		return;
	}
	// Moves the unit between the lists of the two players (target search, tech counts, base clusters).
	if (FRTSPlayers::HasMatchRoles())
	{
		if (OldOwningPlayer != RTSPlayers::NeutralOwner)
		{
			RemoveOwnerFromUnitManager(*GameUnitManager, *ParentActor, OldOwningPlayer);
		}
		if (NewOwningPlayer != RTSPlayers::NeutralOwner)
		{
			AddOwnerToUnitManager(*GameUnitManager, *ParentActor, NewOwningPlayer);
		}
		return;
	}
	RemoveOwnerFromUnitManager(*GameUnitManager, *ParentActor, OldOwningPlayer);
	AddOwnerToUnitManager(*GameUnitManager, *ParentActor, NewOwningPlayer);
}

void URTSComponent::SetUnitSubtype(
	ENomadicSubtype NewNomadicSubtype,
	ETankSubtype NewTankSubtype, ESquadSubtype NewSquadSubtype,
	EBuildingExpansionType NewBxpSubType,
	EAircraftSubtype NewAircraftSubtype)
{
	if (NewNomadicSubtype != ENomadicSubtype::Nomadic_None)
	{
		M_UnitSubType = static_cast<uint8>(NewNomadicSubtype);
		if (NewTankSubtype != ETankSubtype::Tank_None)
		{
			RTSFunctionLibrary::ReportError(
				"Ambiguous Unit Subtype, both Nomadic and Tank Subtypes are set in SetUnitSubtype"
				"\n name of unit: " + GetOwner()->GetName());
		}
	}
	else if (NewTankSubtype != ETankSubtype::Tank_None)
	{
		M_UnitSubType = static_cast<uint8>(
			M_TankSubtypeVersion != ETankSubtype::Tank_None ? M_TankSubtypeVersion : NewTankSubtype);
	}
	else if (NewSquadSubtype != ESquadSubtype::Squad_None)
	{
		M_UnitSubType = static_cast<uint8>(NewSquadSubtype);
	}
	else if (NewBxpSubType != EBuildingExpansionType::BXT_Invalid)
	{
		M_UnitSubType = static_cast<uint8>(NewBxpSubType);
	}
	else if(NewAircraftSubtype != EAircraftSubtype::Aircarft_None)
	{
		M_UnitSubType = static_cast<uint8>(NewAircraftSubtype);
	}
	else
	{
		RTSFunctionLibrary::ReportError("No Unit Subtype set in SetUnitSubtype"
			"\n name of unit: " + GetOwner()->GetName());
	}
	RecountSubtypeInGameState();
	OnSubTypeInitialized.Broadcast();
}

void URTSComponent::RecountSubtypeInGameState() const
{
	// Before BeginPlay the unit has not registered yet; it is counted under this subtype when it does.
	if (not HasBegunPlay() || not bAddToGameState || not IsValid(GetOwner()))
	{
		return;
	}
	UGameUnitManager* const GameUnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(GameUnitManager))
	{
		return;
	}
	GameUnitManager->RecountUnitSubtype(GetOwner());
}

void URTSComponent::SetStandaloneTurretSubtype(const EStandaloneTurretSubtype NewStandaloneTurretSubtype)
{
	if (NewStandaloneTurretSubtype == EStandaloneTurretSubtype::StandaloneTurret_None)
	{
		RTSFunctionLibrary::ReportError(
			"No standalone turret subtype set for unit: " + GetOwner()->GetName());
		return;
	}

	M_UnitSubType = static_cast<uint8>(NewStandaloneTurretSubtype);
	OnSubTypeInitialized.Broadcast();
}

ETankSubtype URTSComponent::GetSubtypeAsTankSubtype() const
{
	// interpret the stored integer value as a tank subtype
	return static_cast<ETankSubtype>(M_UnitSubType);
}

ENomadicSubtype URTSComponent::GetSubtypeAsNomadicSubtype() const
{
	return static_cast<ENomadicSubtype>(M_UnitSubType);
}

ESquadSubtype URTSComponent::GetSubtypeAsSquadSubtype() const
{
	return static_cast<ESquadSubtype>(M_UnitSubType);
}

EBuildingExpansionType URTSComponent::GetSubtypeAsBxpSubtype() const
{
	return static_cast<EBuildingExpansionType>(M_UnitSubType);
}

EAircraftSubtype URTSComponent::GetSubtypeAsAircraftSubtype() const
{
	return static_cast<EAircraftSubtype>(M_UnitSubType);
}

EStandaloneTurretSubtype URTSComponent::GetSubtypeAsStandaloneTurretSubtype() const
{
	return static_cast<EStandaloneTurretSubtype>(M_UnitSubType);
}

FTrainingOption URTSComponent::GetUnitTrainingOption() const
{
	FTrainingOption TrainingOption;
	TrainingOption.UnitType = UnitType;
	TrainingOption.SubtypeValue = M_UnitSubType;
	return TrainingOption;
}

void URTSComponent::SetSelectionPriority(const int32 NewSelectionPriority)
{
	if (NewSelectionPriority >= 0)
	{
		SelectionPriority = NewSelectionPriority;
	}
}

namespace RTSComponentPrivate
{
	const AActor* NewUnit = nullptr;
	uint8 OwnerOfNewUnit = 0;
}

URTSComponent::FOwnerOfNewUnit::FOwnerOfNewUnit(const AActor& Unit, const uint8 Owner)
	: M_OuterUnit(RTSComponentPrivate::NewUnit)
	, M_OuterOwner(RTSComponentPrivate::OwnerOfNewUnit)
{
	RTSComponentPrivate::NewUnit = &Unit;
	RTSComponentPrivate::OwnerOfNewUnit = Owner;
}

URTSComponent::FOwnerOfNewUnit::~FOwnerOfNewUnit()
{
	RTSComponentPrivate::NewUnit = M_OuterUnit;
	RTSComponentPrivate::OwnerOfNewUnit = M_OuterOwner;
}

void URTSComponent::OnComponentCreated()
{
	Super::OnComponentCreated();
	const AActor* const Unit = GetOwner();
	if (Unit && Unit == RTSComponentPrivate::NewUnit)
	{
		OwningPlayer = RTSComponentPrivate::OwnerOfNewUnit;
	}
}

void URTSComponent::OnRegister()
{
	// The tracked master reads this SCS component before the mortar's child Blueprint sets its subtype.
	// Seed only the initial value. Its normal SetUnitSubtype still broadcasts and updates counts.
	if (FRTSPlayers::HasMatchRoles() && not M_UnitSubType && not HasBegunPlay())
	{
		static const FName MortarClass(TEXT("Ger_ArmoredCar_251_MortarTW_C"));
		static const FName MortarDecksClass(TEXT("Ger_ArmoredCar_251_MortarTW_WorkingDecks_C"));
		const auto* const Unit = GetOwner();
		const FName UnitClass = IsValid(Unit) ? Unit->GetClass()->GetFName() : NAME_None;
		if (UnitClass == MortarClass || UnitClass == MortarDecksClass)
		{
			M_UnitSubType = uint8(ETankSubtype::Tank_Sdkfz251_Mortar);
		}
	}
	Super::OnRegister();
}

void URTSComponent::BeginPlay()
{
	Super::BeginPlay();

	CheckExposedUVariables();
	if (FRTSPlayers::HasMatchRoles())
	{
		if (not FRTSMatchSlots::ValidOwner(OwningPlayer))
		{
			RTSFunctionLibrary::ReportError("Invalid match owner on " + GetNameSafe(GetOwner()));
			return;
		}
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(GetOwner(), OwningPlayer);
		OnMatchPresentationReady.Broadcast();
	}

	if (bAddToGameState)
	{
		if (OwningPlayer != 0)
		{
			(void)AddUnitToGameState();
		}
	}
	// Marks the bodies of the unit with its owner so the shots of that player and its allies pass through them.
	// Neutral things carry no mark.
	if (not FRTSPlayers::IsNeutralOwner(OwningPlayer))
	{
		FRTSPlayerCollision::ApplyOwnerMaskToActor(GetOwner(), OwningPlayer);
	}
	DetermineCreateTacticalAI();
}

void URTSComponent::AwaitMatchPresentation()
{
	UWorld* const World = GetWorld();
	if (not World)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_PresentationRetry);
	if (not FRTSNetRole::GetIsNetworkedMatch(World) || not OnMatchPresentationReady.IsBound())
	{
		return;
	}
	if (URTSPlayerStatesSubsystem::Match(World))
	{
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(GetOwner(), OwningPlayer);
		OnMatchPresentationReady.Broadcast();
		return;
	}

	const auto* const Start = FRTSMatchStart::Find(World);
	if ((Start && (Start->bLegacyFight || Start->Failed())) || World->bIsTearingDown)
	{
		return;
	}
	constexpr float RetrySeconds = 0.1f;
	World->GetTimerManager().SetTimer(M_PresentationRetry, this, &URTSComponent::AwaitMatchPresentation,
		RetrySeconds, false);
}

void URTSComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_UnitInCombatTimerHandle);
		if (M_PresentationRetry.IsValid())
		{
			World->GetTimerManager().ClearTimer(M_PresentationRetry);
		}
	}
}


void URTSComponent::SetOwningPlayerRuntime(const uint8 NewOwningPlayer)
{
	ChangeOwningPlayer(NewOwningPlayer);
}


void URTSComponent::ChangeOwningPlayer(const uint8 NewOwningPlayer)
{
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	if (OwningPlayer == NewOwningPlayer || (bMatch ? not FRTSMatchSlots::ValidOwner(NewOwningPlayer)
		: FRTSPlayers::IsNeutralOwner(NewOwningPlayer)))
	{
		return;
	}
	const uint8 OldOwningPlayer = OwningPlayer;
	OwningPlayer = NewOwningPlayer;
	if (bMatch)
	{
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(GetOwner(), OwningPlayer);
	}
	// Before BeginPlay nothing is set up for the old owner yet: BeginPlay registers the unit, marks its collision
	// and creates its tactical AI, all for the owner it has by then.
	if (not HasBegunPlay())
	{
		if (bMatch)
		{
			OnMatchPresentationReady.Broadcast();
		}
		return;
	}
	MoveOwnerInGameState(OldOwningPlayer, NewOwningPlayer);
	UpdateTacticalAIForOwner();
	// Between the human and an AI player the collision side changes too; between AI players only the owner bit.
	FRTSPlayerCollision::ApplySideChangeToActor(GetOwner(), OldOwningPlayer, NewOwningPlayer);
	FRTSPlayerCollision::ApplyOwnerMaskToActor(GetOwner(), NewOwningPlayer);
	// Weapons that hold this unit as a target check again whether it is still hostile.
	FRTSPlayers::NotifyUnitOwnerChanged();
	OnOwningPlayerChanged.Broadcast(OldOwningPlayer, NewOwningPlayer);
}

bool URTSComponent::AddUnitToGameState() const
{
	if (FRTSPlayers::HasMatchRoles() && not FRTSPlayers::IsPlayerInMask(OwningPlayer, FRTSMatchSlots::Active()))
	{
		return false;
	}
	if (GetWorld() == nullptr)
	{
		return false;
	}
	UGameUnitManager* GameUnitManager = FindGameUnitManager();
	AActor* ParentActor = GetOwner();
	if (not IsValid(GameUnitManager) || not IsValid(ParentActor))
	{
		RTSFunctionLibrary::ReportError("Could not obtain valid"
			"GameUnitManager in URTSComponent::AddUnitToGameState");
		return false;
	}
	return AddOwnerToUnitManager(*GameUnitManager, *ParentActor, OwningPlayer);
}

void URTSComponent::CheckExposedUVariables()
{
	if (OwningPlayer == 222)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"OwningPlayer (set to default 222	)",
			"URTSComponent::CheckExposedUVariables",
			GetOwner());
	}

	if (UnitType == EAllUnitType::UNType_None)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"UnitType",
			"URTSComponent::CheckExposedUVariables",
			GetOwner());
	}
	if (FormationUnitInnerRadius == -1)
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(
			this,
			"FormationUnitInnerRadius",
			"URTSComponent::CheckExposedUVariables",
			GetOwner());
	}
}

void URTSComponent::UpdateTacticalAIForOwner()
{
	const bool bOwnerNeedsTacticalAI = FRTSPlayers::IsAIPlayer(OwningPlayer);
	if (bOwnerNeedsTacticalAI == GetHasTacticalAI())
	{
		return;
	}
	if (bOwnerNeedsTacticalAI)
	{
		DetermineCreateTacticalAI();
		return;
	}
	M_EnemyTatcicalAIComp->DestroyComponent();
	M_EnemyTatcicalAIComp = nullptr;
}

bool URTSComponent::GetHasTacticalAI() const
{
	return M_EnemyTatcicalAIComp.Get() != nullptr;
}

void URTSComponent::DetermineCreateTacticalAI()
{
	if ((FRTSPlayers::HasMatchRoles() && FRTSNetRole::GetIsConnectedClient(*this)) || not FRTSPlayers::IsAIPlayer(OwningPlayer))
	{
		return;
	}
	if(UnitType == EAllUnitType::UNType_Tank)
	{
		CreateTankTacticalAIAtOwner();
		return;
	}
	// Make sure to only create at the squad controller and not the squad units.
	const ASquadController* OwnerSquad = Cast<ASquadController>(GetOwner());
	if(UnitType == EAllUnitType::UNType_Squad && IsValid(OwnerSquad))
	{
		CreateSquadTacticalAIAtOwner();
	}
}

void URTSComponent::CreateTankTacticalAIAtOwner()
{
	UEnemyTankTacticalAI* TankTacticalAI = NewObject<UEnemyTankTacticalAI>(GetOwner(), UEnemyTankTacticalAI::StaticClass());
	if (IsValid(TankTacticalAI))
	{
		TankTacticalAI->RegisterComponent();
		M_EnemyTatcicalAIComp = TankTacticalAI;
	}
	else
	{
		RTSFunctionLibrary::ReportError("Failed to create Tank Tactical AI Component at owner.");
	}
}

void URTSComponent::CreateSquadTacticalAIAtOwner()
{
	UEnemySquadTacticalAI* SquadTacticalAI = NewObject<UEnemySquadTacticalAI>(GetOwner(), UEnemySquadTacticalAI::StaticClass());
	if (IsValid(SquadTacticalAI))
	{
		SquadTacticalAI->RegisterComponent();
		M_EnemyTatcicalAIComp = SquadTacticalAI;
	}
	else
	{
		RTSFunctionLibrary::ReportError("Failed to create Squad Tactical AI Component at owner.");
	}
}


bool URTSComponent::HasTechnologyApplied(const ETechnology Technology) const
{
	return M_TechAppliedToUnit.Contains(Technology);
}

void URTSComponent::AddAppliedTechnology(const ETechnology Technology)
{
	M_TechAppliedToUnit.AddUnique(Technology);
}

void URTSComponent::OnTankInitializedLookingForUpgrades(ATankMaster* Tank)
{
	// Expansion bonuses come from the owner's standing expansions, for every owner (not only researched player techs).
	if (UWorld* World = GetWorld())
	{
		if (UPanzerwerferReloadBonusSubsystem* ReloadBonusSubsystem =
			World->GetSubsystem<UPanzerwerferReloadBonusSubsystem>())
		{
			ReloadBonusSubsystem->OnTankReady(Tank);
		}
	}
	if (not FRTSPlayers::IsHumanPlayer(OwningPlayer) || not IsValid(Tank))
	{
		return;
	}

	if (UPlayerTechManager* PlayerTechManager = FRTSPlayerStates::GetTechManagerOfPlayer(this, OwningPlayer))
	{
		PlayerTechManager->CheckTechsToApplyToTank(Tank);
	}
}

void URTSComponent::OnNomadicInitializedLookingForUpgrades(ANomadicVehicle* Nomadic)
{
	if (not FRTSPlayers::IsHumanPlayer(OwningPlayer) || not IsValid(Nomadic))
	{
		return;
	}

	if (UPlayerTechManager* PlayerTechManager = FRTSPlayerStates::GetTechManagerOfPlayer(this, OwningPlayer))
	{
		PlayerTechManager->CheckTechsToApplyToNomadic(Nomadic);
	}
}

void URTSComponent::OnSquadInitializedLookingForUpgrades(ASquadController* Squad)
{
	if (bSkipTechnologyUpgrades || not FRTSPlayers::IsHumanPlayer(OwningPlayer) || not IsValid(Squad))
	{
		return;
	}

	if (UPlayerTechManager* PlayerTechManager = FRTSPlayerStates::GetTechManagerOfPlayer(this, OwningPlayer))
	{
		PlayerTechManager->CheckTechsToApplyToSquad(Squad);
	}
}

void URTSComponent::OnBuildingExpansionInitializedLookingForUpgrades(ABuildingExpansion* BuildingExpansion)
{
	if (not FRTSPlayers::IsHumanPlayer(OwningPlayer) || not IsValid(BuildingExpansion))
	{
		return;
	}

	if (UPlayerTechManager* PlayerTechManager = FRTSPlayerStates::GetTechManagerOfPlayer(this, OwningPlayer))
	{
		PlayerTechManager->CheckTechsToApplyToBuildingExpansion(BuildingExpansion);
	}
}

void URTSComponent::OnAircraftInitializedLookingForUpgrades(AAircraftMaster* Aircraft)
{
	if (not FRTSPlayers::IsHumanPlayer(OwningPlayer) || not IsValid(Aircraft))
	{
		return;
	}

	if (UPlayerTechManager* PlayerTechManager = FRTSPlayerStates::GetTechManagerOfPlayer(this, OwningPlayer))
	{
		PlayerTechManager->CheckTechsToApplyToAircraft(Aircraft);
	}
}
