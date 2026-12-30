// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerCommandRouter.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/FieldDefenses/TrainerFieldDefenses.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionTypes/FieldConstructionTypes.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSPlayerCommands, Log, All);

namespace RTSPlayerCommandRouterPrivate
{
	TAutoConsoleVariable<int32> CVarLogPlayerCommands(
		TEXT("RTS.PlayerCommands.Log"),
		0,
		TEXT("1 writes every player command and its per-unit results to the log. ")
		TEXT("Also switched on by -RTSLogPlayerCommands."),
		ECVF_Default);

	bool GetIsLoggingEnabled()
	{
		// The command line is read once; after that the console variable alone decides.
		static const bool bCommandLineApplied = []()
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("RTSLogPlayerCommands")))
			{
				CVarLogPlayerCommands->Set(1, ECVF_SetByCommandline);
			}
			return true;
		}();
		return bCommandLineApplied && CVarLogPlayerCommands.GetValueOnGameThread() != 0;
	}

	const TCHAR* GetCommandTypeName(const ERTSPlayerCommandType Type)
	{
		switch (Type)
		{
		case ERTSPlayerCommandType::MoveUnits:
			return TEXT("MoveUnits");
		case ERTSPlayerCommandType::MoveSquadsPlanned:
			return TEXT("MoveSquadsPlanned");
		case ERTSPlayerCommandType::UnitOrder:
			return TEXT("UnitOrder");
		case ERTSPlayerCommandType::SetUnitToIdle:
			return TEXT("SetUnitToIdle");
		case ERTSPlayerCommandType::SetAggroStance:
			return TEXT("SetAggroStance");
		case ERTSPlayerCommandType::SetTargetPreference:
			return TEXT("SetTargetPreference");
		case ERTSPlayerCommandType::SetResourceConversionEnabled:
			return TEXT("SetResourceConversionEnabled");
		case ERTSPlayerCommandType::TrainerQueueAdd:
			return TEXT("TrainerQueueAdd");
		case ERTSPlayerCommandType::TrainerQueueRemoveLast:
			return TEXT("TrainerQueueRemoveLast");
		case ERTSPlayerCommandType::TrainerSetOptionOnHold:
			return TEXT("TrainerSetOptionOnHold");
		case ERTSPlayerCommandType::SetRallyPoint:
			return TEXT("SetRallyPoint");
		case ERTSPlayerCommandType::StartResearch:
			return TEXT("StartResearch");
		case ERTSPlayerCommandType::SellActor:
			return TEXT("SellActor");
		case ERTSPlayerCommandType::SetWeaponShellType:
			return TEXT("SetWeaponShellType");
		case ERTSPlayerCommandType::TrainerQueueFieldDefense:
			return TEXT("TrainerQueueFieldDefense");
		case ERTSPlayerCommandType::StartFieldTrench:
			return TEXT("StartFieldTrench");
		case ERTSPlayerCommandType::StartBarrierLine:
			return TEXT("StartBarrierLine");
		case ERTSPlayerCommandType::SetTrenchModification:
			return TEXT("SetTrenchModification");
		case ERTSPlayerCommandType::StartBxpConstruction:
			return TEXT("StartBxpConstruction");
		case ERTSPlayerCommandType::CancelBxpPlacement:
			return TEXT("CancelBxpPlacement");
		case ERTSPlayerCommandType::CancelBxpConstruction:
			return TEXT("CancelBxpConstruction");
		case ERTSPlayerCommandType::ExecuteGlobalAbility:
			return TEXT("ExecuteGlobalAbility");
		}
		return TEXT("Unknown");
	}

	const TCHAR* GetUnitOrderKindName(const ERTSUnitOrderKind OrderKind)
	{
#define RTS_UNIT_ORDER_KIND_NAME(KindName) case ERTSUnitOrderKind::KindName: return TEXT(#KindName)
		switch (OrderKind)
		{
		RTS_UNIT_ORDER_KIND_NAME(None);
		RTS_UNIT_ORDER_KIND_NAME(StopCommand);
		RTS_UNIT_ORDER_KIND_NAME(DigIn);
		RTS_UNIT_ORDER_KIND_NAME(Reinforce);
		RTS_UNIT_ORDER_KIND_NAME(FireRockets);
		RTS_UNIT_ORDER_KIND_NAME(CancelFireRockets);
		RTS_UNIT_ORDER_KIND_NAME(ReturnToBase);
		RTS_UNIT_ORDER_KIND_NAME(ExitCargo);
		RTS_UNIT_ORDER_KIND_NAME(DetachTow);
		RTS_UNIT_ORDER_KIND_NAME(ActivateShield);
		RTS_UNIT_ORDER_KIND_NAME(BreakCover);
		RTS_UNIT_ORDER_KIND_NAME(EnterCoverAndHold);
		RTS_UNIT_ORDER_KIND_NAME(CancelThrowingGrenade);
		RTS_UNIT_ORDER_KIND_NAME(CancelAimAbility);
		RTS_UNIT_ORDER_KIND_NAME(SwapTurret);
		RTS_UNIT_ORDER_KIND_NAME(ActivateBehaviourAbility);
		RTS_UNIT_ORDER_KIND_NAME(ActivateModeAbility);
		RTS_UNIT_ORDER_KIND_NAME(DisableModeAbility);
		RTS_UNIT_ORDER_KIND_NAME(ReturnCargo);
		RTS_UNIT_ORDER_KIND_NAME(SwitchWeapons);
		RTS_UNIT_ORDER_KIND_NAME(CrewRepair);
		RTS_UNIT_ORDER_KIND_NAME(CancelHeal);
		RTS_UNIT_ORDER_KIND_NAME(ResearchTechnology);
		RTS_UNIT_ORDER_KIND_NAME(ConvertToVehicle);
		RTS_UNIT_ORDER_KIND_NAME(PickUpBridge);
		RTS_UNIT_ORDER_KIND_NAME(RetreatToLocation);
		RTS_UNIT_ORDER_KIND_NAME(AttackGround);
		RTS_UNIT_ORDER_KIND_NAME(ReverseUnitToLocation);
		RTS_UNIT_ORDER_KIND_NAME(PatrolToLocation);
		RTS_UNIT_ORDER_KIND_NAME(MarchToLocation);
		RTS_UNIT_ORDER_KIND_NAME(GrappleToLocation);
		RTS_UNIT_ORDER_KIND_NAME(ThrowGrenade);
		RTS_UNIT_ORDER_KIND_NAME(AimAbility);
		RTS_UNIT_ORDER_KIND_NAME(FireAttachedWeaponAbility);
		RTS_UNIT_ORDER_KIND_NAME(RotateTowards);
		RTS_UNIT_ORDER_KIND_NAME(AttackActor);
		RTS_UNIT_ORDER_KIND_NAME(RepairActor);
		RTS_UNIT_ORDER_KIND_NAME(HealTarget);
		RTS_UNIT_ORDER_KIND_NAME(HarvestResource);
		RTS_UNIT_ORDER_KIND_NAME(ScavengeObject);
		RTS_UNIT_ORDER_KIND_NAME(PickupItem);
		RTS_UNIT_ORDER_KIND_NAME(CaptureActor);
		RTS_UNIT_ORDER_KIND_NAME(EnterCargo);
		RTS_UNIT_ORDER_KIND_NAME(ManAbandonedTeamWeapon);
		RTS_UNIT_ORDER_KIND_NAME(TowActor);
		RTS_UNIT_ORDER_KIND_NAME(ReturnCargoToDropOff);
		RTS_UNIT_ORDER_KIND_NAME(ChangeHomeAirfield);
		RTS_UNIT_ORDER_KIND_NAME(FieldConstruction);
		RTS_UNIT_ORDER_KIND_NAME(CreateBuildingAtLocation);
		RTS_UNIT_ORDER_KIND_NAME(PDMerge);
		RTS_UNIT_ORDER_KIND_NAME(PDGift);
		}
#undef RTS_UNIT_ORDER_KIND_NAME
		return TEXT("Unknown");
	}

	/** @return The owner index of the issuing controller, or 0 when it holds no player slot. */
	uint8 GetPlayerOfIssuer(const ACPPController& Issuer)
	{
		const UWorld* World = Issuer.GetWorld();
		const URTSPlayerStatesSubsystem* PlayerStates = World ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr;
		if (not PlayerStates)
		{
			return 0;
		}
		const int32 Player = PlayerStates->GetPlayerOfController(&Issuer);
		return FRTSPlayers::IsValidPlayer(Player) ? static_cast<uint8>(Player) : static_cast<uint8>(0);
	}

	ECommandQueueError IssueMove(
		ICommands& Unit,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandUnit& CommandUnit)
	{
		const bool bSetUnitToIdle = Command.HasFlag(RTSPlayerCommandFlags::ResetQueue);
		const bool bForceFinalRotationRegardlessOfReverse = Command.HasFlag(RTSPlayerCommandFlags::ForceFinalRotation);
		if (Command.HasFlag(RTSPlayerCommandFlags::AttackMove))
		{
			return Unit.AttackMoveToLocation(
				CommandUnit.Location,
				bSetUnitToIdle,
				CommandUnit.Rotation,
				bForceFinalRotationRegardlessOfReverse);
		}
		return Unit.MoveToLocation(
			CommandUnit.Location,
			bSetUnitToIdle,
			CommandUnit.Rotation,
			bForceFinalRotationRegardlessOfReverse);
	}

	void AddUnitResult(const ECommandQueueError UnitResult, FRTSPlayerCommandResult& OutResult)
	{
		OutResult.PerUnit.Add(UnitResult);
		OutResult.NumAccepted += UnitResult == ECommandQueueError::NoError ? 1u : 0u;
	}

	void ExecuteMoveUnits(const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
	{
		for (const FRTSPlayerCommandUnit& CommandUnit : Command.Units)
		{
			ICommands* Unit = Cast<ICommands>(CommandUnit.Unit.ResolveEvenIfDestroyed());
			if (not Unit)
			{
				AddUnitResult(ECommandQueueError::CommandDataInvalid, OutResult);
				continue;
			}
			AddUnitResult(IssueMove(*Unit, Command, CommandUnit), OutResult);
		}
	}

	/**
	 * @brief Takes one squad's soldier destinations out of the command.
	 * @param Command The command; a slice that covers the whole array is moved out instead of copied.
	 * @param CommandUnit The squad entry that names the slice.
	 * @return The destinations of that squad's soldiers.
	 */
	TArray<FSquadUnitPlannedDestination> TakeSoldierDestinations(
		FRTSPlayerCommand& Command,
		const FRTSPlayerCommandUnit& CommandUnit)
	{
		const int32 NumAvailable = Command.SoldierDestinations.Num();
		const int32 First = FMath::Clamp(CommandUnit.FirstSoldierDestination, 0, NumAvailable);
		const int32 Num = FMath::Clamp(CommandUnit.NumSoldierDestinations, 0, NumAvailable - First);
		if (First == 0 && Num == NumAvailable)
		{
			return MoveTemp(Command.SoldierDestinations);
		}
		return TArray<FSquadUnitPlannedDestination>(Command.SoldierDestinations.GetData() + First, Num);
	}

	void ExecuteMoveSquadsPlanned(FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
	{
		for (const FRTSPlayerCommandUnit& CommandUnit : Command.Units)
		{
			ASquadController* SquadController = Cast<ASquadController>(CommandUnit.Unit.ResolveEvenIfDestroyed());
			if (not SquadController)
			{
				AddUnitResult(ECommandQueueError::CommandDataInvalid, OutResult);
				continue;
			}
			// The squad matches the starting move to its plan by this exact location.
			SquadController->SetPlannedMoveDestinations(
				CommandUnit.Location, TakeSoldierDestinations(Command, CommandUnit));
			AddUnitResult(IssueMove(*SquadController, Command, CommandUnit), OutResult);
		}
	}

	/**
	 * @brief Calls the order function of a unit order that takes no location and no target.
	 * @param Unit The unit that gets the order.
	 * @param Command The unit order.
	 * @param OutUnitResult What the order function returned; only written when the order kind is handled here.
	 * @return Whether the order kind is one of these orders.
	 */
	bool TryIssueDirectUnitOrder(ICommands& Unit, const FRTSPlayerCommand& Command, ECommandQueueError& OutUnitResult)
	{
		const bool bSetUnitToIdle = Command.HasFlag(RTSPlayerCommandFlags::ResetQueue);
		switch (Command.UnitOrderKind)
		{
		case ERTSUnitOrderKind::StopCommand:
			OutUnitResult = Unit.StopCommand();
			return true;
		case ERTSUnitOrderKind::DigIn:
			OutUnitResult = Unit.DigIn(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::Reinforce:
			OutUnitResult = Unit.Reinforce(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::FireRockets:
			OutUnitResult = Unit.FireRockets(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::CancelFireRockets:
			OutUnitResult = Unit.CancelFireRockets(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ReturnToBase:
			OutUnitResult = Unit.ReturnToBase(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ExitCargo:
			OutUnitResult = Unit.ExitCargo(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::DetachTow:
			OutUnitResult = Unit.DetachTow(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ActivateShield:
			OutUnitResult = Unit.ActivateShield(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::BreakCover:
			OutUnitResult = Unit.BreakCover(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::EnterCoverAndHold:
			OutUnitResult = Unit.EnterCoverAndHold(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ReturnCargo:
			OutUnitResult = Unit.ReturnCargo(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::SwitchWeapons:
			OutUnitResult = Unit.SwitchWeapons(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::CancelHeal:
			OutUnitResult = Unit.CancelHeal();
			return true;
		case ERTSUnitOrderKind::ConvertToVehicle:
			OutUnitResult = Unit.ConvertToVehicle(bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::PickUpBridge:
			OutUnitResult = Unit.PickUpBridge(bSetUnitToIdle);
			return true;
		default:
			return false;
		}
	}

	/**
	 * @brief Calls the order function of a unit order that takes no location and no target, but a subtype.
	 * @param Unit The unit that gets the order.
	 * @param Command The unit order; CustomType holds the subtype.
	 * @param OutUnitResult What the order function returned; only written when the order kind is handled here.
	 * @return Whether the order kind is one of these orders.
	 */
	bool TryIssueDirectSubtypeUnitOrder(
		ICommands& Unit,
		const FRTSPlayerCommand& Command,
		ECommandQueueError& OutUnitResult)
	{
		const bool bSetUnitToIdle = Command.HasFlag(RTSPlayerCommandFlags::ResetQueue);
		switch (Command.UnitOrderKind)
		{
		case ERTSUnitOrderKind::CancelThrowingGrenade:
			OutUnitResult = Unit.CancelThrowingGrenade(
				bSetUnitToIdle, static_cast<EGrenadeAbilityType>(Command.CustomType));
			return true;
		case ERTSUnitOrderKind::CancelAimAbility:
			OutUnitResult = Unit.CancelAimAbility(bSetUnitToIdle, static_cast<EAimAbilityType>(Command.CustomType));
			return true;
		case ERTSUnitOrderKind::SwapTurret:
			OutUnitResult = Unit.SwapTurret(bSetUnitToIdle, static_cast<ETurretSwapAbility>(Command.CustomType));
			return true;
		case ERTSUnitOrderKind::ActivateBehaviourAbility:
			OutUnitResult = Unit.ActivateBehaviourAbility(
				static_cast<EBehaviourAbilityType>(Command.CustomType), bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ActivateModeAbility:
			OutUnitResult = Unit.ActivateModeAbility(static_cast<EModeAbilityType>(Command.CustomType), bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::DisableModeAbility:
			OutUnitResult = Unit.DisableModeAbility(static_cast<EModeAbilityType>(Command.CustomType), bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::CrewRepair:
			OutUnitResult = Unit.CrewRepair(static_cast<ECrewRepairAbilityType>(Command.CustomType), bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ResearchTechnology:
			OutUnitResult = Unit.ResearchTechnology(
				static_cast<ETechnology>(Command.CustomType), Command.RequiredTechnologies, bSetUnitToIdle);
			return true;
		default:
			return false;
		}
	}

	/**
	 * @brief Calls the order function of a unit order that takes the unit entry's location or rotation.
	 * @param Unit The unit that gets the order.
	 * @param Command The unit order.
	 * @param CommandUnit The unit's entry with its location and rotation.
	 * @param OutUnitResult What the order function returned; only written when the order kind is handled here.
	 * @return Whether the order kind is one of these orders.
	 */
	bool TryIssueLocationUnitOrder(
		ICommands& Unit,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandUnit& CommandUnit,
		ECommandQueueError& OutUnitResult)
	{
		const bool bSetUnitToIdle = Command.HasFlag(RTSPlayerCommandFlags::ResetQueue);
		switch (Command.UnitOrderKind)
		{
		case ERTSUnitOrderKind::RetreatToLocation:
			OutUnitResult = Unit.RetreatToLocation(CommandUnit.Location, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::AttackGround:
			OutUnitResult = Unit.AttackGround(CommandUnit.Location, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ReverseUnitToLocation:
			OutUnitResult = Unit.ReverseUnitToLocation(CommandUnit.Location, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::PatrolToLocation:
			OutUnitResult = Unit.PatrolToLocation(CommandUnit.Location, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::MarchToLocation:
			OutUnitResult = Unit.MarchToLocation(CommandUnit.Location, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::GrappleToLocation:
			OutUnitResult = Unit.GrappleToLocation(CommandUnit.Location, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ThrowGrenade:
			OutUnitResult = Unit.ThrowGrenade(
				CommandUnit.Location, bSetUnitToIdle, static_cast<EGrenadeAbilityType>(Command.CustomType));
			return true;
		case ERTSUnitOrderKind::AimAbility:
			OutUnitResult = Unit.AimAbility(
				CommandUnit.Location, bSetUnitToIdle, static_cast<EAimAbilityType>(Command.CustomType));
			return true;
		case ERTSUnitOrderKind::FireAttachedWeaponAbility:
			OutUnitResult = Unit.FireAttachedWeaponAbility(
				CommandUnit.Location, bSetUnitToIdle, static_cast<EAttachWeaponAbilitySubType>(Command.CustomType));
			return true;
		case ERTSUnitOrderKind::RotateTowards:
			OutUnitResult = Unit.RotateTowards(CommandUnit.Rotation, bSetUnitToIdle);
			return true;
		default:
			return false;
		}
	}

	/**
	 * @brief Makes an airfield the home of an aircraft; an aircraft that already lives there flies back to it.
	 * @param Unit The aircraft, as its order interface.
	 * @param Target The deployed airfield.
	 * @param bSetUnitToIdle Whether a flight back replaces the aircraft's command queue.
	 * @return CommandDataInvalid, with nothing called, when either of the two is something else.
	 */
	ECommandQueueError IssueChangeHomeAirfield(ICommands& Unit, AActor* Target, const bool bSetUnitToIdle)
	{
		AAircraftMaster* const Aircraft = Cast<AAircraftMaster>(&Unit);
		const ANomadicVehicle* const Airfield = Cast<ANomadicVehicle>(Target);
		UAircraftOwnerComp* const NewHome = IsValid(Airfield) ? Airfield->GetAircraftOwnerComp() : nullptr;
		if (not IsValid(Aircraft) || not IsValid(NewHome))
		{
			return ECommandQueueError::CommandDataInvalid;
		}
		if (Aircraft->GetOwnerAircraft() == NewHome)
		{
			return Unit.ReturnToBase(bSetUnitToIdle);
		}
		Aircraft->ChangeOwnerForAircraft(NewHome);
		return ECommandQueueError::NoError;
	}

	/**
	 * @brief Calls the order function of a unit order that takes the command's target actor.
	 * @param Unit The unit that gets the order.
	 * @param Command The unit order.
	 * @param OutUnitResult What the order function returned; only written when the order kind is handled here.
	 * @return Whether the order kind is one of these orders.
	 */
	bool TryIssueTargetUnitOrder(ICommands& Unit, const FRTSPlayerCommand& Command, ECommandQueueError& OutUnitResult)
	{
		const bool bSetUnitToIdle = Command.HasFlag(RTSPlayerCommandFlags::ResetQueue);
		// The order functions do their own validity checks on the target, so they get the pointer the issuer held.
		AActor* Target = Command.Target.ResolveEvenIfDestroyed();
		switch (Command.UnitOrderKind)
		{
		case ERTSUnitOrderKind::PDMerge:
			OutUnitResult = PDMergeOrders::IssueMergeOrder(Unit, Command, Target);
			return true;
		case ERTSUnitOrderKind::AttackActor:
			OutUnitResult = Unit.AttackActor(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::RepairActor:
			OutUnitResult = Unit.RepairActor(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::HealTarget:
			OutUnitResult = Unit.HealTarget(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::HarvestResource:
			OutUnitResult = Unit.HarvestResource(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ScavengeObject:
			OutUnitResult = Unit.ScavengeObject(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::PickupItem:
			OutUnitResult = Unit.PickupItem(Cast<AItemsMaster>(Target), bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::CaptureActor:
			OutUnitResult = Unit.CaptureActor(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::EnterCargo:
			OutUnitResult = Unit.EnterCargo(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ManAbandonedTeamWeapon:
			OutUnitResult = Unit.ManAbandonedTeamWeapon(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::TowActor:
			OutUnitResult = Unit.TowActor(Target, static_cast<ETowedActorTarget>(Command.CustomType), bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ReturnCargoToDropOff:
			OutUnitResult = Unit.ReturnCargoToDropOff(Target, bSetUnitToIdle);
			return true;
		case ERTSUnitOrderKind::ChangeHomeAirfield:
			OutUnitResult = IssueChangeHomeAirfield(Unit, Target, bSetUnitToIdle);
			return true;
		default:
			return false;
		}
	}

	/**
	 * @brief Hands the static preview to a nomadic vehicle and orders it to build there; a refused order takes the
	 * static preview off the vehicle again.
	 * @param Unit The unit that gets the order, as its order interface.
	 * @param Command The unit order; Target is the static preview.
	 * @param CommandUnit The unit's entry with the building's location and rotation.
	 * @return What the order function returned; CommandDataInvalid, with nothing called, when the unit is not a
	 * nomadic vehicle.
	 */
	ECommandQueueError IssueCreateBuildingAtLocation(
		ICommands& Unit,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandUnit& CommandUnit)
	{
		ANomadicVehicle* NomadicVehicle = Cast<ANomadicVehicle>(CommandUnit.Unit.ResolveEvenIfDestroyed());
		if (not NomadicVehicle)
		{
			return ECommandQueueError::CommandDataInvalid;
		}
		// The order can start at once when the truck already stands at the spot, and the start of the construction
		// reads the static preview's transform: the vehicle gets the preview before the order.
		NomadicVehicle->SetStaticPreviewMesh(Cast<AStaticPreviewMesh>(Command.Target.ResolveEvenIfDestroyed()));
		const ECommandQueueError Error = Unit.CreateBuildingAtLocation(
			CommandUnit.Location,
			CommandUnit.Rotation,
			Command.HasFlag(RTSPlayerCommandFlags::ResetQueue));
		if (Error == ECommandQueueError::NoError)
		{
			return Error;
		}
		NomadicVehicle->SetStaticPreviewMesh(nullptr);
		return Error;
	}

	/**
	 * @brief Calls the order function of a placement order: the unit entry's location and rotation plus the static
	 * preview in the command's target.
	 * @param Unit The unit that gets the order.
	 * @param Command The unit order.
	 * @param CommandUnit The unit's entry with its location and rotation.
	 * @param OutUnitResult What the order function returned; only written when the order kind is handled here.
	 * @return Whether the order kind is one of these orders.
	 */
	bool TryIssuePlacementUnitOrder(
		ICommands& Unit,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandUnit& CommandUnit,
		ECommandQueueError& OutUnitResult)
	{
		switch (Command.UnitOrderKind)
		{
		case ERTSUnitOrderKind::FieldConstruction:
			// A missing static preview is handed over as null, like the issuer would.
			OutUnitResult = Unit.FieldConstruction(
				static_cast<EFieldConstructionType>(Command.CustomType),
				Command.HasFlag(RTSPlayerCommandFlags::ResetQueue),
				CommandUnit.Location,
				CommandUnit.Rotation,
				Command.Target.ResolveEvenIfDestroyed());
			return true;
		case ERTSUnitOrderKind::CreateBuildingAtLocation:
			OutUnitResult = IssueCreateBuildingAtLocation(Unit, Command, CommandUnit);
			return true;
		default:
			return false;
		}
	}

	ECommandQueueError IssueUnitOrder(
		ICommands& Unit,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandUnit& CommandUnit)
	{
		ECommandQueueError UnitResult = ECommandQueueError::CommandDataInvalid;
		if (Command.UnitOrderKind == ERTSUnitOrderKind::PDGift)
		{
			return PDMergeOrders::IssueGiftOrder(Unit, Command);
		}
		if (TryIssueDirectUnitOrder(Unit, Command, UnitResult)
			|| TryIssueDirectSubtypeUnitOrder(Unit, Command, UnitResult)
			|| TryIssueLocationUnitOrder(Unit, Command, CommandUnit, UnitResult)
			|| TryIssueTargetUnitOrder(Unit, Command, UnitResult)
			|| TryIssuePlacementUnitOrder(Unit, Command, CommandUnit, UnitResult))
		{
			return UnitResult;
		}
		// Not an order kind: nothing was called.
		return ECommandQueueError::CommandDataInvalid;
	}

	void ExecuteUnitOrders(const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
	{
		for (const FRTSPlayerCommandUnit& CommandUnit : Command.Units)
		{
			// The issuer calls the order on the unit it holds, so the unit is not dropped for being marked destroyed.
			ICommands* Unit = Cast<ICommands>(CommandUnit.Unit.ResolveEvenIfDestroyed());
			if (not Unit)
			{
				AddUnitResult(ECommandQueueError::CommandDataInvalid, OutResult);
				continue;
			}
			AddUnitResult(IssueUnitOrder(*Unit, Command, CommandUnit), OutResult);
		}
	}

	void ExecuteSetUnitToIdle(const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
	{
		for (const FRTSPlayerCommandUnit& CommandUnit : Command.Units)
		{
			ICommands* Unit = Cast<ICommands>(CommandUnit.Unit.ResolveEvenIfDestroyed());
			if (not Unit)
			{
				AddUnitResult(ECommandQueueError::CommandDataInvalid, OutResult);
				continue;
			}
			Unit->SetUnitToIdle();
			AddUnitResult(ECommandQueueError::NoError, OutResult);
		}
	}

	/**
	 * @brief Gives every unit the aggro stance through the function of its own class.
	 * Squads, pawn units and actor units share no base class for stances, so the unit's class picks the function.
	 */
	void ExecuteSetAggroStance(const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
	{
		const ERTSAggroBehaviour NewStance = static_cast<ERTSAggroBehaviour>(Command.CustomType);
		for (const FRTSPlayerCommandUnit& CommandUnit : Command.Units)
		{
			AActor* UnitActor = CommandUnit.Unit.ResolveEvenIfDestroyed();
			if (const ASquadController* Squad = Cast<ASquadController>(UnitActor))
			{
				Squad->SetAggroStance(NewStance);
			}
			else if (ASelectablePawnMaster* Pawn = Cast<ASelectablePawnMaster>(UnitActor))
			{
				Pawn->PropagateNewAggroStance(NewStance);
			}
			else if (ASelectableActorObjectsMaster* Actor = Cast<ASelectableActorObjectsMaster>(UnitActor))
			{
				Actor->PropagateNewAggroStance(NewStance);
			}
			else
			{
				AddUnitResult(ECommandQueueError::CommandDataInvalid, OutResult);
				continue;
			}
			AddUnitResult(ECommandQueueError::NoError, OutResult);
		}
	}

	/** @brief Gives every unit the target preference through the function of its own class, like the stance. */
	void ExecuteSetTargetPreference(const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
	{
		const ETargetPreference TargetPreference = static_cast<ETargetPreference>(Command.CustomType);
		for (const FRTSPlayerCommandUnit& CommandUnit : Command.Units)
		{
			AActor* UnitActor = CommandUnit.Unit.ResolveEvenIfDestroyed();
			if (ASquadController* Squad = Cast<ASquadController>(UnitActor))
			{
				Squad->SetTargetPreference(TargetPreference);
			}
			else if (ASelectablePawnMaster* Pawn = Cast<ASelectablePawnMaster>(UnitActor))
			{
				Pawn->PropagateNewTargetPreference(TargetPreference);
			}
			else if (ASelectableActorObjectsMaster* Actor = Cast<ASelectableActorObjectsMaster>(UnitActor))
			{
				Actor->PropagateNewTargetPreference(TargetPreference);
			}
			else
			{
				AddUnitResult(ECommandQueueError::CommandDataInvalid, OutResult);
				continue;
			}
			AddUnitResult(ECommandQueueError::NoError, OutResult);
		}
	}

	void ExecuteSetResourceConversionEnabled(const FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
	{
		const bool bEnabled = Command.HasFlag(RTSPlayerCommandFlags::Enable);
		for (const FRTSPlayerCommandUnit& CommandUnit : Command.Units)
		{
			ICommands* Unit = Cast<ICommands>(CommandUnit.Unit.ResolveEvenIfDestroyed());
			if (not Unit)
			{
				AddUnitResult(ECommandQueueError::CommandDataInvalid, OutResult);
				continue;
			}
			Unit->NoQueue_SetResourceConversionTypeEnabled(bEnabled, Command.CustomType);
			AddUnitResult(ECommandQueueError::NoError, OutResult);
		}
	}

	/**
	 * @brief Carries out an action on a trainer component.
	 * @return What the trainer's function returned; false when the command names no trainer component.
	 */
	bool ExecuteTrainerAction(const FRTSPlayerCommand& Command)
	{
		UTrainerComponent* Trainer = Command.SubObject.ResolveEvenIfDestroyed<UTrainerComponent>();
		if (not Trainer)
		{
			return false;
		}
		switch (Command.Type)
		{
		case ERTSPlayerCommandType::TrainerQueueAdd:
			return Trainer->SubmitTrainingItem(Command.TrainingItem);
		case ERTSPlayerCommandType::TrainerQueueRemoveLast:
			return Trainer->RemoveLastInstanceOfTypeFromQueue(Command.TrainingOption);
		case ERTSPlayerCommandType::TrainerSetOptionOnHold:
			return Trainer->SetOptionOnHold(Command.TrainingOption, Command.HasFlag(RTSPlayerCommandFlags::Enable));
		case ERTSPlayerCommandType::SetRallyPoint:
			// The rally target is handed over as the issuer held it; the trainer checks it.
			Trainer->MoveRallyPointToTarget(
				Command.Location,
				Command.Target.ResolveEvenIfDestroyed(),
				static_cast<ERallyPointAction>(Command.CustomType));
			return true;
		case ERTSPlayerCommandType::TrainerQueueFieldDefense:
			{
				FFieldDefensePlacement Placement;
				Placement.BxpType = static_cast<EBuildingExpansionType>(Command.CustomType);
				Placement.Location = Command.Location;
				Placement.Rotation = Command.Rotation;
				Placement.StaticPreview = Cast<AStaticPreviewMesh>(Command.Target.ResolveEvenIfDestroyed());
				// The requirement may be missing; the trainer then queues the item without one.
				return Trainer->AddFieldDefenseToQueue(
					Command.TrainingItem,
					Command.SecondSubObject.ResolveEvenIfDestroyed<URTSRequirement>(),
					Placement);
			}
		default:
			return false;
		}
	}

	bool ExecuteStartResearch(const FRTSPlayerCommand& Command)
	{
		UPlayerTechManager* TechManager = Command.SubObject.ResolveEvenIfDestroyed<UPlayerTechManager>();
		if (not TechManager)
		{
			return false;
		}
		return TechManager->TryPayAndStartResearch(
			static_cast<ETechnology>(Command.CustomType), Command.ResourceCosts, Command.Duration);
	}

	bool ExecuteSellActor(const FRTSPlayerCommand& Command)
	{
		// The sale prices the target again and refuses what is no longer sellable, a missing target included.
		FRTSSellQuote PaidQuote;
		return RTSSellRules::ExecuteSale(
			Command.Target.ResolveEvenIfDestroyed(),
			Command.SubObject.ResolveEvenIfDestroyed<UPrimitiveComponent>(),
			PaidQuote);
	}

	bool ExecuteSetWeaponShellType(const FRTSPlayerCommand& Command)
	{
		UWeaponState* WeaponState = Command.SubObject.ResolveEvenIfDestroyed<UWeaponState>();
		if (not WeaponState)
		{
			return false;
		}
		return WeaponState->ChangeWeaponShellType(static_cast<EWeaponShellType>(Command.CustomType));
	}

	/** @return False when the command names no trench; the trench's function itself returns nothing. */
	bool ExecuteStartFieldTrench(const FRTSPlayerCommand& Command)
	{
		ARTSFieldTrench* Trench = Cast<ARTSFieldTrench>(Command.Target.ResolveEvenIfDestroyed());
		if (not Trench)
		{
			return false;
		}
		// No pieces are handed over: the trench digs the plan the issuer left on it.
		Trench->StartConstruction({}, Command.OwningPlayer, Command.ResourceCosts);
		return true;
	}

	/** @return False when the command names no barrier line; the line's function itself returns nothing. */
	bool ExecuteStartBarrierLine(const FRTSPlayerCommand& Command)
	{
		ARTSBarbedWireLine* Line = Cast<ARTSBarbedWireLine>(Command.Target.ResolveEvenIfDestroyed());
		if (not Line)
		{
			return false;
		}
		Line->StartConstruction(Command.OwningPlayer, Command.ResourceCosts);
		return true;
	}

	/**
	 * @brief Sets a trench position onto the trench piece and takes its price; the position is taken off again when
	 * the price cannot be taken.
	 * @return The position that was set and paid for; null when none was.
	 */
	ARTSTrenchModification* ExecuteSetTrenchModification(const FRTSPlayerCommand& Command)
	{
		ARTSFieldTrench* Trench = Cast<ARTSFieldTrench>(Command.Target.ResolveEvenIfDestroyed());
		UPlayerResourceManager* ResourceManager = Command.SubObject.ResolveEvenIfDestroyed<UPlayerResourceManager>();
		if (not Trench || not ResourceManager)
		{
			return nullptr;
		}
		ARTSTrenchModification* Position = Trench->AddModification(
			Command.PieceIndex, static_cast<EBuildingExpansionType>(Command.CustomType), Command.Location);
		if (not IsValid(Position))
		{
			return nullptr;
		}
		if (not ResourceManager->PayForCosts(Command.ResourceCosts))
		{
			// The issuer checked the price right before; the position is not given away when it cannot be taken
			// after all.
			Trench->RemoveModification(Command.PieceIndex);
			return nullptr;
		}
		// Remembered on the position: selling its trench piece gives part of it back.
		Position->SetPaidCost(Command.ResourceCosts);
		return Position;
	}

	/** @return False when the command names no building expansion; the expansion's functions return nothing. */
	bool ExecuteStartBxpConstruction(const FRTSPlayerCommand& Command)
	{
		ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(Command.Target.ResolveEvenIfDestroyed());
		if (not Expansion)
		{
			return false;
		}
		if (Command.HasFlag(RTSPlayerCommandFlags::PaidConstruction))
		{
			Expansion->StartPaidExpansionConstructionAtLocation(
				Command.Location,
				Command.Rotation,
				Command.SocketName,
				Command.SubObject.ResolveEvenIfDestroyed<UPlayerResourceManager>());
			return true;
		}
		Expansion->StartExpansionConstructionAtLocation(Command.Location, Command.Rotation, Command.SocketName);
		return true;
	}

	/** @return False when the command names no building expansion owner; the owner's function returns nothing. */
	bool ExecuteCancelBxpPlacement(const FRTSPlayerCommand& Command)
	{
		IBuildingExpansionOwner* BxpOwner = Command.SubObject.ResolveEvenIfDestroyed<IBuildingExpansionOwner>();
		if (not BxpOwner)
		{
			return false;
		}
		// The owner checks the expansion itself, so it gets the pointer the issuer held.
		BxpOwner->DestroyBuildingExpansion(
			Cast<ABuildingExpansion>(Command.Target.ResolveEvenIfDestroyed()),
			Command.HasFlag(RTSPlayerCommandFlags::PackedExpansion));
		return true;
	}

	/**
	 * @brief Gives back what a building expansion under construction cost and has its owner destroy it, each when
	 * its flag asks for it.
	 * @return False when the command names no building expansion.
	 */
	bool ExecuteCancelBxpConstruction(const FRTSPlayerCommand& Command)
	{
		ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(Command.Target.ResolveEvenIfDestroyed());
		if (not Expansion)
		{
			return false;
		}
		UPlayerResourceManager* ResourceManager =
			Command.SecondSubObject.ResolveEvenIfDestroyed<UPlayerResourceManager>();
		if (Command.HasFlag(RTSPlayerCommandFlags::Refund) && ResourceManager)
		{
			if (Expansion->GetIsUnfinishedPaidConstruction())
			{
				// It paid per construction second: only what it paid so far comes back.
				(void)ResourceManager->RefundCosts(Expansion->GetPaidConstructionCost());
			}
			else
			{
				ResourceManager->RefundBxp(Expansion->GetBuildingExpansionType());
			}
		}
		IBuildingExpansionOwner* BxpOwner = Command.SubObject.ResolveEvenIfDestroyed<IBuildingExpansionOwner>();
		if (Command.HasFlag(RTSPlayerCommandFlags::DestroyExpansion) && BxpOwner)
		{
			BxpOwner->DestroyBuildingExpansion(Expansion, Command.HasFlag(RTSPlayerCommandFlags::PackedExpansion));
		}
		return true;
	}

	/** @return False when the command names no global ability; the ability's functions return nothing. */
	bool ExecuteGlobalAbility(const FRTSPlayerCommand& Command)
	{
		UGlobalAbility* GlobalAbility = Command.SubObject.ResolveEvenIfDestroyed<UGlobalAbility>();
		if (not GlobalAbility)
		{
			return false;
		}
		if (Command.HasFlag(RTSPlayerCommandFlags::AbilityLine))
		{
			GlobalAbility->OnClickedAbilityLine(Command.Location, Command.SecondLocation);
			return true;
		}
		GlobalAbility->OnClickedAbilityLocation(Command.Location);
		return true;
	}

	/** @return The costs as "<resource type>:<amount>,..." for the log line; "None" when there are none. */
	FString GetCostsLogText(const TMap<ERTSResourceType, int32>& Costs)
	{
		FString CostsText;
		for (const TPair<ERTSResourceType, int32>& Cost : Costs)
		{
			CostsText += FString::Printf(
				TEXT("%s%d:%d"),
				CostsText.IsEmpty() ? TEXT("") : TEXT(","),
				static_cast<int32>(Cost.Key),
				Cost.Value);
		}
		return CostsText.IsEmpty() ? FString(TEXT("None")) : CostsText;
	}

	/** @return The command's location for the log line, with a leading space. */
	FString GetLocationLogText(const FRTSPlayerCommand& Command)
	{
		return FString::Printf(
			TEXT(" loc=(%.0f,%.0f,%.0f)"), Command.Location.X, Command.Location.Y, Command.Location.Z);
	}

	/** @return The command's rotation for the log line, with a leading space. */
	FString GetRotationLogText(const FRTSPlayerCommand& Command)
	{
		return FString::Printf(
			TEXT(" rot=(%.1f,%.1f,%.1f)"), Command.Rotation.Pitch, Command.Rotation.Yaw, Command.Rotation.Roll);
	}

	/**
	 * @return The values of a placement or global ability command for the log line, each with a leading space; empty
	 * for every other type.
	 */
	FString GetPlacementLogText(
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandResult& Result,
		const FString& ObjectText)
	{
		constexpr bool bEvenIfPendingKill = true;
		const int32 ActionResult = Result.bActionResult ? 1 : 0;

		switch (Command.Type)
		{
		case ERTSPlayerCommandType::UnitOrder:
			if (Command.UnitOrderKind == ERTSUnitOrderKind::FieldConstruction)
			{
				return FString::Printf(TEXT(" construction=%d"), Command.CustomType);
			}
			return FString();
		case ERTSPlayerCommandType::TrainerQueueFieldDefense:
			{
				const UObject* Requirement = Command.SecondSubObject.LocalObjectPointer.Get(bEvenIfPendingKill);
				return ObjectText + FString::Printf(
					TEXT(" option=%d:%d time=%d optionindex=%d bxp=%d"),
					static_cast<int32>(Command.TrainingItem.ItemID.UnitType),
					static_cast<int32>(Command.TrainingItem.ItemID.SubtypeValue),
					Command.TrainingItem.TotalTrainingTime,
					Command.TrainingItem.WidgetIndex,
					Command.CustomType) + GetLocationLogText(Command) + GetRotationLogText(Command) + FString::Printf(
					TEXT(" requirement=%s actionresult=%d"),
					Requirement ? *Requirement->GetName() : TEXT("None"),
					ActionResult);
			}
		case ERTSPlayerCommandType::StartFieldTrench:
		case ERTSPlayerCommandType::StartBarrierLine:
			return FString::Printf(
				TEXT(" owningplayer=%d costs=%s actionresult=%d"),
				Command.OwningPlayer,
				*GetCostsLogText(Command.ResourceCosts),
				ActionResult);
		case ERTSPlayerCommandType::SetTrenchModification:
			{
				const AActor* Position = Result.SpawnedActor.Get(bEvenIfPendingKill);
				return ObjectText + FString::Printf(
					TEXT(" piece=%d bxp=%d"), Command.PieceIndex, Command.CustomType) + GetLocationLogText(Command) + FString::Printf(
					TEXT(" costs=%s spawned=%s"),
					*GetCostsLogText(Command.ResourceCosts),
					Position ? *Position->GetName() : TEXT("None"));
			}
		case ERTSPlayerCommandType::StartBxpConstruction:
			return ObjectText + GetLocationLogText(Command) + GetRotationLogText(Command) + FString::Printf(
				TEXT(" socket=%s paid=%d actionresult=%d"),
				*Command.SocketName.ToString(),
				Command.HasFlag(RTSPlayerCommandFlags::PaidConstruction) ? 1 : 0,
				ActionResult);
		case ERTSPlayerCommandType::CancelBxpPlacement:
			return ObjectText + FString::Printf(
				TEXT(" packed=%d actionresult=%d"),
				Command.HasFlag(RTSPlayerCommandFlags::PackedExpansion) ? 1 : 0,
				ActionResult);
		case ERTSPlayerCommandType::CancelBxpConstruction:
			return ObjectText + FString::Printf(
				TEXT(" refund=%d destroy=%d packed=%d actionresult=%d"),
				Command.HasFlag(RTSPlayerCommandFlags::Refund) ? 1 : 0,
				Command.HasFlag(RTSPlayerCommandFlags::DestroyExpansion) ? 1 : 0,
				Command.HasFlag(RTSPlayerCommandFlags::PackedExpansion) ? 1 : 0,
				ActionResult);
		case ERTSPlayerCommandType::ExecuteGlobalAbility:
			return ObjectText + GetLocationLogText(Command) + FString::Printf(
				TEXT(" line=%d end=(%.0f,%.0f,%.0f) actionresult=%d"),
				Command.HasFlag(RTSPlayerCommandFlags::AbilityLine) ? 1 : 0,
				Command.SecondLocation.X,
				Command.SecondLocation.Y,
				Command.SecondLocation.Z,
				ActionResult);
		default:
			return FString();
		}
	}

	/**
	 * @return The values of an action or setting command for the log line, each with a leading space; empty for
	 * moves and unit orders, whose line is complete without them.
	 */
	FString GetActionLogText(const FRTSPlayerCommand& Command, const FRTSPlayerCommandResult& Result)
	{
		constexpr bool bEvenIfPendingKill = true;
		const UObject* SubObject = Command.SubObject.LocalObjectPointer.Get(bEvenIfPendingKill);
		const AActor* SubObjectOwner = Command.SubObject.Owner.ResolveEvenIfDestroyed();
		const FString ObjectText = FString::Printf(
			TEXT(" object=%s owner=%s"),
			SubObject ? *SubObject->GetName() : TEXT("None"),
			SubObjectOwner ? *SubObjectOwner->GetName() : TEXT("None"));
		const int32 ActionResult = Result.bActionResult ? 1 : 0;
		const int32 Enable = Command.HasFlag(RTSPlayerCommandFlags::Enable) ? 1 : 0;

		switch (Command.Type)
		{
		case ERTSPlayerCommandType::SetAggroStance:
			return FString::Printf(TEXT(" stance=%d"), Command.CustomType);
		case ERTSPlayerCommandType::SetTargetPreference:
			return FString::Printf(TEXT(" preference=%d"), Command.CustomType);
		case ERTSPlayerCommandType::SetResourceConversionEnabled:
			return FString::Printf(TEXT(" conversion=%d enable=%d"), Command.CustomType, Enable);
		case ERTSPlayerCommandType::TrainerQueueAdd:
			return ObjectText + FString::Printf(
				TEXT(" option=%d:%d time=%d optionindex=%d requirement=%d fielddefense=%d actionresult=%d"),
				static_cast<int32>(Command.TrainingItem.ItemID.UnitType),
				static_cast<int32>(Command.TrainingItem.ItemID.SubtypeValue),
				Command.TrainingItem.TotalTrainingTime,
				Command.TrainingItem.WidgetIndex,
				Command.TrainingItem.RequirementKey,
				Command.TrainingItem.FieldDefenseId,
				ActionResult);
		case ERTSPlayerCommandType::TrainerQueueRemoveLast:
			return ObjectText + FString::Printf(
				TEXT(" option=%d:%d actionresult=%d"),
				static_cast<int32>(Command.TrainingOption.UnitType),
				static_cast<int32>(Command.TrainingOption.SubtypeValue),
				ActionResult);
		case ERTSPlayerCommandType::TrainerSetOptionOnHold:
			return ObjectText + FString::Printf(
				TEXT(" option=%d:%d hold=%d actionresult=%d"),
				static_cast<int32>(Command.TrainingOption.UnitType),
				static_cast<int32>(Command.TrainingOption.SubtypeValue),
				Enable,
				ActionResult);
		case ERTSPlayerCommandType::SetRallyPoint:
			return ObjectText + FString::Printf(
				TEXT(" loc=(%.0f,%.0f,%.0f) action=%d"),
				Command.Location.X,
				Command.Location.Y,
				Command.Location.Z,
				Command.CustomType);
		case ERTSPlayerCommandType::StartResearch:
			{
				FString CostsText;
				for (const TPair<ERTSResourceType, int32>& Cost : Command.ResourceCosts)
				{
					CostsText += FString::Printf(
						TEXT("%s%d:%d"),
						CostsText.IsEmpty() ? TEXT("") : TEXT(","),
						static_cast<int32>(Cost.Key),
						Cost.Value);
				}
				return ObjectText + FString::Printf(
					TEXT(" technology=%d time=%.1f costs=%s actionresult=%d"),
					Command.CustomType,
					Command.Duration,
					CostsText.IsEmpty() ? TEXT("None") : *CostsText,
					ActionResult);
			}
		case ERTSPlayerCommandType::SellActor:
			return ObjectText + FString::Printf(TEXT(" actionresult=%d"), ActionResult);
		case ERTSPlayerCommandType::SetWeaponShellType:
			return ObjectText + FString::Printf(
				TEXT(" weapon=%u shell=%d actionresult=%d"), Command.WeaponName, Command.CustomType, ActionResult);
		default:
			return GetPlacementLogText(Command, Result, ObjectText);
		}
	}

	void LogCommand(
		const UWorld* World,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandResult& Result)
	{
		const AActor* TargetActor = Command.Target.ResolveEvenIfDestroyed();
		const FString ActionText = GetActionLogText(Command, Result);
		UE_LOG(LogRTSPlayerCommands, Log,
		       TEXT("RTS_PLAYER_COMMAND frame=%llu time=%.3f player=%d type=%s flags=0x%02X units=%d accepted=%u")
		       TEXT(" order=%s target=%s%s"),
		       static_cast<uint64>(GFrameCounter),
		       World ? World->GetTimeSeconds() : 0.0,
		       static_cast<int32>(Command.IssuingPlayer),
		       GetCommandTypeName(Command.Type),
		       static_cast<uint32>(Command.Flags),
		       Command.Units.Num(),
		       Result.NumAccepted,
		       GetUnitOrderKindName(Command.UnitOrderKind),
		       TargetActor ? *TargetActor->GetName() : TEXT("None"),
		       *ActionText);

		for (int32 UnitIndex = 0; UnitIndex < Command.Units.Num(); ++UnitIndex)
		{
			const FRTSPlayerCommandUnit& CommandUnit = Command.Units[UnitIndex];
			const AActor* UnitActor = CommandUnit.Unit.ResolveEvenIfDestroyed();
			const int32 UnitResult = Result.PerUnit.IsValidIndex(UnitIndex)
				                         ? static_cast<int32>(Result.PerUnit[UnitIndex])
				                         : INDEX_NONE;
			UE_LOG(LogRTSPlayerCommands, Log,
			       TEXT("RTS_PLAYER_COMMAND_UNIT %s loc=(%.0f,%.0f,%.0f) rot=(%.1f,%.1f,%.1f) result=%d"),
			       UnitActor ? *UnitActor->GetName() : TEXT("None"),
			       CommandUnit.Location.X,
			       CommandUnit.Location.Y,
			       CommandUnit.Location.Z,
			       CommandUnit.Rotation.Pitch,
			       CommandUnit.Rotation.Yaw,
			       CommandUnit.Rotation.Roll,
			       UnitResult);
		}
	}
}

#include "RTS_Survival/Game/Net/Orders/RTSOrderSubmit.inl"

void FRTSPlayerCommandRouter::ExecuteResolved(FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult)
{
	switch (Command.Type)
	{
	case ERTSPlayerCommandType::MoveUnits:
		RTSPlayerCommandRouterPrivate::ExecuteMoveUnits(Command, OutResult);
		break;
	case ERTSPlayerCommandType::MoveSquadsPlanned:
		RTSPlayerCommandRouterPrivate::ExecuteMoveSquadsPlanned(Command, OutResult);
		break;
	case ERTSPlayerCommandType::UnitOrder:
		RTSPlayerCommandRouterPrivate::ExecuteUnitOrders(Command, OutResult);
		break;
	case ERTSPlayerCommandType::SetUnitToIdle:
		RTSPlayerCommandRouterPrivate::ExecuteSetUnitToIdle(Command, OutResult);
		break;
	case ERTSPlayerCommandType::SetAggroStance:
		RTSPlayerCommandRouterPrivate::ExecuteSetAggroStance(Command, OutResult);
		break;
	case ERTSPlayerCommandType::SetTargetPreference:
		RTSPlayerCommandRouterPrivate::ExecuteSetTargetPreference(Command, OutResult);
		break;
	case ERTSPlayerCommandType::SetResourceConversionEnabled:
		RTSPlayerCommandRouterPrivate::ExecuteSetResourceConversionEnabled(Command, OutResult);
		break;
	case ERTSPlayerCommandType::TrainerQueueAdd:
	case ERTSPlayerCommandType::TrainerQueueRemoveLast:
	case ERTSPlayerCommandType::TrainerSetOptionOnHold:
	case ERTSPlayerCommandType::SetRallyPoint:
	case ERTSPlayerCommandType::TrainerQueueFieldDefense:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteTrainerAction(Command);
		break;
	case ERTSPlayerCommandType::StartResearch:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteStartResearch(Command);
		break;
	case ERTSPlayerCommandType::SellActor:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteSellActor(Command);
		break;
	case ERTSPlayerCommandType::SetWeaponShellType:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteSetWeaponShellType(Command);
		break;
	case ERTSPlayerCommandType::StartFieldTrench:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteStartFieldTrench(Command);
		break;
	case ERTSPlayerCommandType::StartBarrierLine:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteStartBarrierLine(Command);
		break;
	case ERTSPlayerCommandType::SetTrenchModification:
		OutResult.SpawnedActor = RTSPlayerCommandRouterPrivate::ExecuteSetTrenchModification(Command);
		OutResult.bActionResult = OutResult.SpawnedActor.IsValid();
		break;
	case ERTSPlayerCommandType::StartBxpConstruction:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteStartBxpConstruction(Command);
		break;
	case ERTSPlayerCommandType::CancelBxpPlacement:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteCancelBxpPlacement(Command);
		break;
	case ERTSPlayerCommandType::CancelBxpConstruction:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteCancelBxpConstruction(Command);
		break;
	case ERTSPlayerCommandType::ExecuteGlobalAbility:
		OutResult.bActionResult = RTSPlayerCommandRouterPrivate::ExecuteGlobalAbility(Command);
		break;
	}

}

void FRTSPlayerCommandRouter::LogResolved(const UWorld* World, const FRTSPlayerCommand& Command,
	const FRTSPlayerCommandResult& OutResult)
{
	if (RTSPlayerCommandRouterPrivate::GetIsLoggingEnabled())
	{
		RTSPlayerCommandRouterPrivate::LogCommand(World, Command, OutResult);
	}
}
