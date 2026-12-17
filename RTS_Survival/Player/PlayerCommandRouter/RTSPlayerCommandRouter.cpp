// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerCommandRouter.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/SquadController.h"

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
		if (TryIssueDirectUnitOrder(Unit, Command, UnitResult)
			|| TryIssueDirectSubtypeUnitOrder(Unit, Command, UnitResult)
			|| TryIssueLocationUnitOrder(Unit, Command, CommandUnit, UnitResult)
			|| TryIssueTargetUnitOrder(Unit, Command, UnitResult))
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

	void LogCommand(
		const ACPPController& Issuer,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandResult& Result)
	{
		const UWorld* World = Issuer.GetWorld();
		const AActor* TargetActor = Command.Target.ResolveEvenIfDestroyed();
		UE_LOG(LogRTSPlayerCommands, Log,
		       TEXT("RTS_PLAYER_COMMAND frame=%llu time=%.3f player=%d type=%s flags=0x%02X units=%d accepted=%u")
		       TEXT(" order=%s target=%s"),
		       static_cast<uint64>(GFrameCounter),
		       World ? World->GetTimeSeconds() : 0.0,
		       static_cast<int32>(Command.IssuingPlayer),
		       GetCommandTypeName(Command.Type),
		       static_cast<uint32>(Command.Flags),
		       Command.Units.Num(),
		       Result.NumAccepted,
		       GetUnitOrderKindName(Command.UnitOrderKind),
		       TargetActor ? *TargetActor->GetName() : TEXT("None"));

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

void FRTSPlayerCommandRouter::Submit(
	ACPPController& Issuer,
	FRTSPlayerCommand& Command,
	FRTSPlayerCommandResult& OutResult)
{
	OutResult.NumAccepted = 0;
	OutResult.PerUnit.Reset();

	if (Command.IssuingPlayer == 0)
	{
		Command.IssuingPlayer = RTSPlayerCommandRouterPrivate::GetPlayerOfIssuer(Issuer);
	}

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
	}

	if (RTSPlayerCommandRouterPrivate::GetIsLoggingEnabled())
	{
		RTSPlayerCommandRouterPrivate::LogCommand(Issuer, Command, OutResult);
	}
}
