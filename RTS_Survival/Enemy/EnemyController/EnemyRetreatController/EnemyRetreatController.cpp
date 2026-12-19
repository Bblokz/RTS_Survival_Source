// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyRetreatController.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "DrawDebugHelpers.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Enemy/EnemyAISettings/EnemyAISettings.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace EnemyRetreatControllerConstants
{
	const float RetreatLocationTolerance = 450.f;
	const float RetreatLocationToleranceSquared = RetreatLocationTolerance * RetreatLocationTolerance;
	// An idle unit farther than this from its retreat location stopped on a partial path and is sent on again.
	const float IdleShortOfRetreatDistance = 1500.f;
	// Re-sends of an idle unit that brought it less than MinIdleProgress closer; after this many it counts as arrived
	// (the old rule), so a unit that truly cannot get there does not keep the retreat open.
	const int32 MaxIdleReissuesWithoutProgress = 4;
	const float MinIdleProgress = 300.f;
	// A unit this close to an intermediate leg point goes on to the next one.
	const float LegReachedDistance = 900.f;
	const float DebugTextZOffset = 250.f;
	const float DebugTextDuration = 6.f;
	const float CounterattackLocationZeroTolerance = 1.f;
	const int32 DefaultCounterAttackFormationWidth = 2;
	const float DefaultCounterAttackFormationOffset = 1.f;
}

UEnemyRetreatController::UEnemyRetreatController()
{
	PrimaryComponentTick.bCanEverTick = false;
	CacheGenerationSeedFromGameInstance();
}

void UEnemyRetreatController::InitRetreatController(AEnemyController* EnemyController)
{
	M_EnemyController = EnemyController;
	CacheGenerationSeedFromGameInstance();
}

void UEnemyRetreatController::BeginPlay()
{
	Super::BeginPlay();

	// Re-bind the owning controller at runtime; constructor-time InitRetreatController(this) captures the
	// class default object for a placed controller.
	M_EnemyController = Cast<AEnemyController>(GetOwner());

	CacheGenerationSeedFromGameInstance();
}

bool UEnemyRetreatController::GetIsUnitRetreating(const AActor* UnitActor) const
{
	if (not IsValid(UnitActor))
	{
		return false;
	}
	auto IsElementOfUnit = [UnitActor](const FRetreatElement& RetreatElement)
	{
		return RetreatElement.Unit.IsValid() && RetreatElement.Unit->GetOwnerActor() == UnitActor;
	};
	for (const FEnemyRetreatData& RetreatData : M_ActiveRetreats)
	{
		if (RetreatData.RetreatingSquadControllers.ContainsByPredicate(IsElementOfUnit)
			|| RetreatData.ReverseRetreatUnits.ContainsByPredicate(IsElementOfUnit))
		{
			return true;
		}
	}
	return false;
}

void UEnemyRetreatController::StartRetreat(
	const TArray<FRetreatElement>& RetreatingSquadControllers,
	const TArray<FRetreatElement>& ReverseRetreatUnits,
	const FVector& CounterattackLocation,
	const EPostRetreatCounterStrategy PostRetreatCounterStrategy,
	const float TimeTillCounterAttackAfterLastRetreatingUnitReached,
	const float MaxTimeWaitTillCounterAttack)
{
	// A client starts no retreat: it would remove the retreating units by itself.
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not EnsureEnemyControllerIsValid())
	{
		return;
	}

	if (RetreatingSquadControllers.IsEmpty() && ReverseRetreatUnits.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"Retreat request had no valid units. \nAt UEnemyRetreatController::StartRetreat()");
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(
			"Retreat request could not start because world was invalid. "
			"\nAt UEnemyRetreatController::StartRetreat()");
		return;
	}

	if (PostRetreatCounterStrategy == EPostRetreatCounterStrategy::Attack
		&& CounterattackLocation.IsNearlyZero(EnemyRetreatControllerConstants::CounterattackLocationZeroTolerance))
	{
		RTSFunctionLibrary::ReportError(
			"Counterattack strategy was set to Attack but the counterattack location was near zero. "
			"\nAt UEnemyRetreatController::StartRetreat()");
		DestroyRetreatElements(RetreatingSquadControllers);
		DestroyRetreatElements(ReverseRetreatUnits);
		return;
	}

	FEnemyRetreatData NewRetreatData;
	NewRetreatData.RetreatID = GenerateRetreatID();
	NewRetreatData.RetreatingSquadControllers = RetreatingSquadControllers;
	NewRetreatData.ReverseRetreatUnits = ReverseRetreatUnits;
	NewRetreatData.CounterattackLocation = CounterattackLocation;
	NewRetreatData.PostRetreatCounterStrategy = PostRetreatCounterStrategy;
	NewRetreatData.TimeTillCounterAttackAfterLastRetreatingUnitReached = TimeTillCounterAttackAfterLastRetreatingUnitReached;
	NewRetreatData.MaxTimeWaitTillCounterAttack = MaxTimeWaitTillCounterAttack;
	NewRetreatData.RetreatStartTimeSeconds = World->GetTimeSeconds();

	const int32 RetreatIndex = M_ActiveRetreats.Add(NewRetreatData);
	FEnemyRetreatData& AddedRetreat = M_ActiveRetreats[RetreatIndex];

	if (AddedRetreat.PostRetreatCounterStrategy == EPostRetreatCounterStrategy::Attack)
	{
		TWeakObjectPtr<UEnemyRetreatController> WeakThis(this);
		const int32 RetreatID = AddedRetreat.RetreatID;
		FTimerDelegate TimerDelegate;
		TimerDelegate.BindLambda([WeakThis, RetreatID]()
		{
			if (UEnemyRetreatController* This = WeakThis.Get())
			{
				This->OnCounterAttackTimerExpired(RetreatID, TEXT("Max wait timer"));
			}
		});

		World->GetTimerManager().SetTimer(
			AddedRetreat.MaxWaitCounterAttackTimerHandle,
			TimerDelegate,
			AddedRetreat.MaxTimeWaitTillCounterAttack,
			false);
	}

	StartRetreatCheckTimer();
}

bool UEnemyRetreatController::EnsureEnemyControllerIsValid() const
{
	// The cached controller must be this component's actual owner; a mismatch means a stale reference
	// (e.g. the class default object captured at construction) and is treated as invalid.
	const AEnemyController* EnemyController = M_EnemyController.Get();
	if (IsValid(EnemyController) && EnemyController == GetOwner())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_EnemyController",
		"UEnemyRetreatController::EnsureEnemyControllerIsValid",
		this);
	return false;
}

void UEnemyRetreatController::CacheGenerationSeedFromGameInstance()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	UGameInstance* const GameInstance = World->GetGameInstance();
	URTSGameInstance* const RTSGameInstance = Cast<URTSGameInstance>(GameInstance);
	if (not IsValid(RTSGameInstance))
	{
		RTSFunctionLibrary::ReportError("Enemy retreat controller could not cache generation seed.");
		return;
	}

	const FCampaignGenerationSettings CampaignGenerationSettings = RTSGameInstance->GetCampaignGenerationSettings();
	M_CachedGenerationSeed = CampaignGenerationSettings.GenerationSeed;
}

int32 UEnemyRetreatController::GetSeededIndex(const int32 OptionCount, const int32 DecisionSalt) const
{
	if (OptionCount <= 0)
	{
		return INDEX_NONE;
	}

	const uint32 CombinedSeed = static_cast<uint32>(M_CachedGenerationSeed)
		+ static_cast<uint32>(DecisionSalt)
		+ static_cast<uint32>(M_SeedDecisionCounter);
	FRandomStream SeededRandomStream(static_cast<int32>(CombinedSeed));
	++M_SeedDecisionCounter;
	return SeededRandomStream.RandRange(0, OptionCount - 1);
}

void UEnemyRetreatController::StartRetreatCheckTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	if (World->GetTimerManager().IsTimerActive(M_RetreatCheckTimerHandle))
	{
		return;
	}

	World->GetTimerManager().SetTimer(
		M_RetreatCheckTimerHandle,
		this,
		&UEnemyRetreatController::CheckRetreatingUnits,
		EnemyAISettings::EnemyRetreatControllerCheckInterval,
		true);
}

void UEnemyRetreatController::StopRetreatCheckTimerIfIdle()
{
	if (M_ActiveRetreats.Num() > 0)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RetreatCheckTimerHandle);
	}
}

void UEnemyRetreatController::CheckRetreatingUnits()
{
	if (M_ActiveRetreats.IsEmpty())
	{
		StopRetreatCheckTimerIfIdle();
		return;
	}

	UWorld* World = GetWorld();
	const float CurrentTimeSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.f;

	for (int32 RetreatIndex = M_ActiveRetreats.Num() - 1; RetreatIndex >= 0; --RetreatIndex)
	{
		FEnemyRetreatData& RetreatData = M_ActiveRetreats[RetreatIndex];
		CleanupInvalidRetreatUnits(RetreatData);

		if (RetreatData.RetreatingSquadControllers.IsEmpty() && RetreatData.ReverseRetreatUnits.IsEmpty())
		{
			ClearRetreatTimers(RetreatData);
			M_ActiveRetreats.RemoveAtSwap(RetreatIndex);
			continue;
		}

		bool bAllUnitsReached = true;
		ProcessRetreatElementsForCheck(RetreatData, RetreatData.RetreatingSquadControllers, false, bAllUnitsReached);
		ProcessRetreatElementsForCheck(RetreatData, RetreatData.ReverseRetreatUnits, true, bAllUnitsReached);

		if (RetreatData.RetreatingSquadControllers.IsEmpty() && RetreatData.ReverseRetreatUnits.IsEmpty())
		{
			ClearRetreatTimers(RetreatData);
			M_ActiveRetreats.RemoveAtSwap(RetreatIndex);
			continue;
		}

		if (RetreatData.PostRetreatCounterStrategy != EPostRetreatCounterStrategy::Attack)
		{
			continue;
		}

		if (bAllUnitsReached && not RetreatData.bM_HasAllUnitsReached)
		{
			RetreatData.bM_HasAllUnitsReached = true;
			RetreatData.AllUnitsReachedTimeSeconds = CurrentTimeSeconds;
#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
			OnRetreatAllUnitsReachedForTest.Broadcast(RetreatData.RetreatID,
			                                          CurrentTimeSeconds - RetreatData.RetreatStartTimeSeconds);
#endif

			if (IsValid(World))
			{
				const float Delay = FMath::Max(0.f, RetreatData.TimeTillCounterAttackAfterLastRetreatingUnitReached);
				TWeakObjectPtr<UEnemyRetreatController> WeakThis(this);
				const int32 RetreatID = RetreatData.RetreatID;
				FTimerDelegate TimerDelegate;
				TimerDelegate.BindLambda([WeakThis, RetreatID]()
				{
					if (UEnemyRetreatController* This = WeakThis.Get())
					{
						This->OnCounterAttackTimerExpired(RetreatID, TEXT("All units reached timer"));
					}
				});

				World->GetTimerManager().SetTimer(
					RetreatData.PostReachCounterAttackTimerHandle,
					TimerDelegate,
					Delay,
					false);
			}
		}
	}

	StopRetreatCheckTimerIfIdle();
}

void UEnemyRetreatController::CleanupInvalidRetreatUnits(FEnemyRetreatData& RetreatData) const
{
	RetreatData.RetreatingSquadControllers.RemoveAllSwap([](const FRetreatElement& Element)
	{
		return not Element.Unit.IsValid();
	});

	RetreatData.ReverseRetreatUnits.RemoveAllSwap([](const FRetreatElement& Element)
	{
		return not Element.Unit.IsValid();
	});
}

void UEnemyRetreatController::ClearRetreatTimers(FEnemyRetreatData& RetreatData) const
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RetreatData.MaxWaitCounterAttackTimerHandle);
		World->GetTimerManager().ClearTimer(RetreatData.PostReachCounterAttackTimerHandle);
	}
}

void UEnemyRetreatController::DestroyRetreatUnit(ICommands* Commands) const
{
	if (not Commands)
	{
		return;
	}

	AActor* OwnerActor = Commands->GetOwnerActor();
	if (not IsValid(OwnerActor))
	{
		return;
	}

	const FVector DebugLocation = OwnerActor->GetActorLocation() + FVector(0.f, 0.f,
		EnemyRetreatControllerConstants::DebugTextZOffset);
	DrawDebugTextAtLocation("Destroying retreat unit", DebugLocation, FColor::Red);

	OwnerActor->Destroy();
}

void UEnemyRetreatController::DestroyRetreatElements(const TArray<FRetreatElement>& RetreatElements) const
{
	for (const FRetreatElement& RetreatElement : RetreatElements)
	{
		if (RetreatElement.Unit.IsValid())
		{
			DestroyRetreatUnit(RetreatElement.Unit.Get());
		}
	}
}

bool UEnemyRetreatController::GetHasReachedRetreatLocation(const ICommands* Commands,
                                                           const FVector& RetreatLocation) const
{
	if (not Commands)
	{
		return false;
	}

	const FVector UnitLocation = Commands->GetOwnerLocation();
	const float DistanceSquared = FVector::DistSquared(UnitLocation, RetreatLocation);
	return DistanceSquared <= EnemyRetreatControllerConstants::RetreatLocationToleranceSquared;
}

void UEnemyRetreatController::ProcessRetreatElementsForCheck(
	FEnemyRetreatData& RetreatData,
	TArray<FRetreatElement>& RetreatElements,
	const bool bUseReverseMove,
	bool& bAllUnitsReached)
{
	for (int32 ElementIndex = RetreatElements.Num() - 1; ElementIndex >= 0; --ElementIndex)
	{
		FRetreatElement& RetreatElement = RetreatElements[ElementIndex];
		if (not RetreatElement.Unit.IsValid())
		{
			RetreatElements.RemoveAtSwap(ElementIndex);
			continue;
		}

		ICommands* Commands = RetreatElement.Unit.Get();
		if (not Commands)
		{
			RetreatElements.RemoveAtSwap(ElementIndex);
			continue;
		}

		if (RetreatElement.GetIsOnLeg())
		{
			AdvanceRetreatLeg(Commands, RetreatElement, bUseReverseMove);
			bAllUnitsReached = false;
			continue;
		}

		bool bHasReachedRetreat = false;
		if (Commands->GetIsUnitIdle())
		{
			if (GetShouldReissueIdleRetreat(Commands, RetreatElement, RetreatElement.RetreatLocation))
			{
				TryReissueRetreatOrder(Commands, RetreatElement.RetreatLocation, bUseReverseMove);
				bAllUnitsReached = false;
				continue;
			}
			bHasReachedRetreat = true;
		}
		else if (GetHasReachedRetreatLocation(Commands, RetreatElement.RetreatLocation))
		{
			bHasReachedRetreat = true;
		}
		else
		{
			TryReissueRetreatOrder(Commands, RetreatElement.RetreatLocation, bUseReverseMove);
			bAllUnitsReached = false;
			const FVector DebugLocation = Commands->GetOwnerLocation() + FVector(0.f, 0.f,
				EnemyRetreatControllerConstants::DebugTextZOffset);
			DrawDebugTextAtLocation("Reissuing retreat", DebugLocation, FColor::Orange);
			continue;
		}

		const FVector DebugLocation = Commands->GetOwnerLocation() + FVector(0.f, 0.f,
			EnemyRetreatControllerConstants::DebugTextZOffset);
		DrawDebugTextAtLocation("Reached retreat", DebugLocation, FColor::Green);

		if (RetreatData.PostRetreatCounterStrategy == EPostRetreatCounterStrategy::None
			|| RetreatData.PostRetreatCounterStrategy == EPostRetreatCounterStrategy::RemoveUnits)
		{
			if (RetreatData.PostRetreatCounterStrategy == EPostRetreatCounterStrategy::None
				&& not RetreatData.bM_HasReportedNoneStrategy)
			{
				RTSFunctionLibrary::ReportError(
					"Post retreat strategy was None; destroying units instead. "
					"\nAt UEnemyRetreatController::CheckRetreatingUnits()");
				RetreatData.bM_HasReportedNoneStrategy = true;
			}

			DestroyRetreatUnit(Commands);
			RetreatElements.RemoveAtSwap(ElementIndex);
			continue;
		}

		bAllUnitsReached = bAllUnitsReached && bHasReachedRetreat;
	}
}

void UEnemyRetreatController::AdvanceRetreatLeg(ICommands* Commands, FRetreatElement& RetreatElement,
                                                const bool bUseReverseMove) const
{
	using namespace EnemyRetreatControllerConstants;
	const float DistanceToLeg = FVector::Dist2D(Commands->GetOwnerLocation(), RetreatElement.GetCurrentTarget());
	const bool bReachedLeg = DistanceToLeg <= LegReachedDistance;
	// Idle short of the leg with no more progress: skip the leg rather than stand there.
	const bool bGaveUpOnLeg = not bReachedLeg && Commands->GetIsUnitIdle()
		&& not GetShouldReissueIdleRetreat(Commands, RetreatElement, RetreatElement.GetCurrentTarget());
	if (bReachedLeg || bGaveUpOnLeg)
	{
		RetreatElement.NextLegIndex++;
		RetreatElement.IdleReissueCount = 0;
		RetreatElement.ClosestIdleDistance = TNumericLimits<float>::Max();
		TryReissueRetreatOrder(Commands, RetreatElement.GetCurrentTarget(), bUseReverseMove);
		return;
	}
	if (Commands->GetIsUnitIdle())
	{
		TryReissueRetreatOrder(Commands, RetreatElement.GetCurrentTarget(), bUseReverseMove);
	}
}

bool UEnemyRetreatController::GetShouldReissueIdleRetreat(const ICommands* Commands,
                                                           FRetreatElement& RetreatElement,
                                                           const FVector& Target) const
{
	using namespace EnemyRetreatControllerConstants;
	if (not Commands)
	{
		return false;
	}
	const float Distance = FVector::Dist2D(Commands->GetOwnerLocation(), Target);
	if (Distance <= IdleShortOfRetreatDistance)
	{
		return false;
	}
	if (Distance < RetreatElement.ClosestIdleDistance - MinIdleProgress)
	{
		// Got closer since the last stop: the partial paths still lead there.
		RetreatElement.ClosestIdleDistance = Distance;
		RetreatElement.IdleReissueCount = 0;
		return true;
	}
	RetreatElement.IdleReissueCount++;
	return RetreatElement.IdleReissueCount <= MaxIdleReissuesWithoutProgress;
}

bool UEnemyRetreatController::TryReissueRetreatOrder(
	ICommands* Commands,
	const FVector& RetreatLocation,
	const bool bUseReverseMove) const
{
	if (not Commands)
	{
		return false;
	}

	const ECommandQueueError CommandError = bUseReverseMove
		? Commands->ReverseUnitToLocation(RetreatLocation, true)
		: Commands->RetreatToLocation(RetreatLocation, true);

	if (CommandError != ECommandQueueError::NoError)
	{
		const FString UnitName = Commands->GetOwnerName();
		RTSFunctionLibrary::ReportError(
			"Failed to reissue retreat order for unit: " + UnitName
			+ "\nAt UEnemyRetreatController::TryReissueRetreatOrder()");
		return false;
	}

	return true;
}

void UEnemyRetreatController::DrawDebugTextAtLocation(const FString& Message, const FVector& Location,
                                                      const FColor& Color) const
{
	if constexpr (DeveloperSettings::Debugging::GEnemyController_Compile_DebugSymbols)
	{
		if (UWorld* World = GetWorld())
		{
			DrawDebugString(World, Location, Message, nullptr, Color,
				EnemyRetreatControllerConstants::DebugTextDuration, false);
		}
	}
}

void UEnemyRetreatController::OnCounterAttackTimerExpired(const int32 RetreatID, const FString& TriggerReason)
{
	const int32 RetreatIndex = M_ActiveRetreats.IndexOfByPredicate(
		[RetreatID](const FEnemyRetreatData& RetreatData)
		{
			return RetreatData.RetreatID == RetreatID;
		});

	if (RetreatIndex == INDEX_NONE)
	{
		return;
	}

	TriggerCounterAttack(M_ActiveRetreats[RetreatIndex], TriggerReason);
	ClearRetreatTimers(M_ActiveRetreats[RetreatIndex]);
	M_ActiveRetreats.RemoveAtSwap(RetreatIndex);
	StopRetreatCheckTimerIfIdle();
}

void UEnemyRetreatController::TriggerCounterAttack(FEnemyRetreatData& RetreatData, const FString& TriggerReason)
{
	if (not EnsureEnemyControllerIsValid())
	{
		return;
	}

	if (RetreatData.CounterattackLocation.IsNearlyZero(EnemyRetreatControllerConstants::CounterattackLocationZeroTolerance))
	{
		RTSFunctionLibrary::ReportError(
			"Counterattack location was near zero when attempting to counterattack. "
			"\nAt UEnemyRetreatController::TriggerCounterAttack()");
		DestroyRetreatElements(RetreatData.RetreatingSquadControllers);
		DestroyRetreatElements(RetreatData.ReverseRetreatUnits);
		return;
	}

	TArray<ASquadController*> SquadControllers;
	TArray<ATankMaster*> TankMasters;

	auto AppendUnitFromElement = [&SquadControllers, &TankMasters](const FRetreatElement& RetreatElement)
	{
		if (not RetreatElement.Unit.IsValid())
		{
			return;
		}

		AActor* OwnerActor = RetreatElement.Unit->GetOwnerActor();
		if (not IsValid(OwnerActor))
		{
			return;
		}

		if (ASquadController* SquadController = Cast<ASquadController>(OwnerActor))
		{
			SquadControllers.Add(SquadController);
			return;
		}

		if (ATankMaster* TankMaster = Cast<ATankMaster>(OwnerActor))
		{
			TankMasters.Add(TankMaster);
		}
	};

	for (const FRetreatElement& RetreatElement : RetreatData.RetreatingSquadControllers)
	{
		AppendUnitFromElement(RetreatElement);
	}
	for (const FRetreatElement& RetreatElement : RetreatData.ReverseRetreatUnits)
	{
		AppendUnitFromElement(RetreatElement);
	}

	if (SquadControllers.IsEmpty() && TankMasters.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"No valid retreat units found to counterattack. "
			"\nAt UEnemyRetreatController::TriggerCounterAttack()");
		return;
	}

	const FVector AverageSpawnLocation = GetAverageLocationFromRetreatData(RetreatData);
	TArray<FVector> Waypoints;
	Waypoints.Add(RetreatData.CounterattackLocation);

	DrawDebugTextAtLocation(
		"Triggering counterattack: " + TriggerReason,
		RetreatData.CounterattackLocation + FVector(0.f, 0.f, EnemyRetreatControllerConstants::DebugTextZOffset),
		FColor::Yellow);

	M_EnemyController->MoveFormationToLocation(
		SquadControllers,
		TankMasters,
		Waypoints,
		FRotator::ZeroRotator,
		EnemyRetreatControllerConstants::DefaultCounterAttackFormationWidth,
		EnemyRetreatControllerConstants::DefaultCounterAttackFormationOffset,
		AverageSpawnLocation);
}

FVector UEnemyRetreatController::GetAverageLocationFromRetreatData(const FEnemyRetreatData& RetreatData) const
{
	FVector AccumulatedLocation = FVector::ZeroVector;
	int32 ValidUnitCount = 0;

	auto AccumulateLocation = [&AccumulatedLocation, &ValidUnitCount](const FRetreatElement& RetreatElement)
	{
		if (not RetreatElement.Unit.IsValid())
		{
			return;
		}

		AActor* OwnerActor = RetreatElement.Unit->GetOwnerActor();
		if (not IsValid(OwnerActor))
		{
			return;
		}

		AccumulatedLocation += OwnerActor->GetActorLocation();
		ValidUnitCount++;
	};

	for (const FRetreatElement& RetreatElement : RetreatData.RetreatingSquadControllers)
	{
		AccumulateLocation(RetreatElement);
	}
	for (const FRetreatElement& RetreatElement : RetreatData.ReverseRetreatUnits)
	{
		AccumulateLocation(RetreatElement);
	}

	if (ValidUnitCount <= 0)
	{
		return FVector::ZeroVector;
	}

	return AccumulatedLocation / static_cast<float>(ValidUnitCount);
}

int32 UEnemyRetreatController::GenerateRetreatID()
{
	return ++M_LastRetreatID;
}
