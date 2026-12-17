// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerCommandRouter.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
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
		}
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
			ICommands* Unit = Cast<ICommands>(CommandUnit.Unit.Resolve());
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
			ASquadController* SquadController = Cast<ASquadController>(CommandUnit.Unit.Resolve());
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

	void LogCommand(
		const ACPPController& Issuer,
		const FRTSPlayerCommand& Command,
		const FRTSPlayerCommandResult& Result)
	{
		const UWorld* World = Issuer.GetWorld();
		UE_LOG(LogRTSPlayerCommands, Log,
		       TEXT("RTS_PLAYER_COMMAND frame=%llu time=%.3f player=%d type=%s flags=0x%02X units=%d accepted=%u"),
		       static_cast<uint64>(GFrameCounter),
		       World ? World->GetTimeSeconds() : 0.0,
		       static_cast<int32>(Command.IssuingPlayer),
		       GetCommandTypeName(Command.Type),
		       static_cast<uint32>(Command.Flags),
		       Command.Units.Num(),
		       Result.NumAccepted);

		for (int32 UnitIndex = 0; UnitIndex < Command.Units.Num(); ++UnitIndex)
		{
			const FRTSPlayerCommandUnit& CommandUnit = Command.Units[UnitIndex];
			const AActor* UnitActor = CommandUnit.Unit.Resolve();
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
	}

	if (RTSPlayerCommandRouterPrivate::GetIsLoggingEnabled())
	{
		RTSPlayerCommandRouterPrivate::LogCommand(Issuer, Command, OutResult);
	}
}
