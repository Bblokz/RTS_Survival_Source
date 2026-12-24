// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/World.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFormationController/EnemyFormationController.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackWave.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "WorldBuilderMissionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderOrders, Log, All);

// The orders that triggers give to forces: attack, retreat and dig in.

namespace WorldBuilderOrdersPrivate
{
	constexpr bool bAtOnce = true;

	/** Who has dug in has no orders to move until the pit is left. */
	void LeavePits(const TArray<AActor*>& Units)
	{
		for (AActor* const Unit : Units)
		{
			ICommands* const Commands = Cast<ICommands>(Unit);
			if (Commands && RTSFunctionLibrary::RTSIsValid(Unit) && Commands->HasAbility(EAbilityID::IdBreakCover))
			{
				(void)Commands->BreakCover(bAtOnce);
			}
		}
	}

	FRotator GetFacing(const FVector& From, const FVector& To)
	{
		return FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X)), 0.0);
	}
}

void FWorldBuilderTriggerWorld::OrderUnits(const int32 Key, const FVector2D& Place, const EWorldBuilderUnitOrder Order)
{
	if (const FWorldBuilderSentUnits* const Sent = M_SentUnits.Find(Key))
	{
		// The last order counts.
		M_WaitingAttacks.RemoveAll([Sent](const FWorldBuilderWaitingAttack& Waiting) { return Waiting.GetUnits().Key == Sent->Key; });
		M_WaitingAttacks.Emplace(*Sent, Place, Order);
		return;
	}
	const FWorldBuilderGroup* const Force = M_Mission.M_Document->Mission.FindGroup(Key);
	if (Force && not Force->GetIsOwn())
	{
		constexpr bool bIsEnemy = true;
		GiveOrder(M_Mission.GetActors(Key), Place, Order, bIsEnemy);
	}
}

void FWorldBuilderTriggerWorld::AdvanceOrder(FWorldBuilderWaitingAttack& Waiting) const
{
	const FWorldBuilderSentUnits& Sent = Waiting.GetUnits();
	const TArray<TWeakObjectPtr<AActor>>* const Arrived = M_Mission.M_Actors.Find(Sent.Key);
	TArray<bool> IsReady;
	for (int32 Index = Sent.FirstUnit; Arrived && Index < Arrived->Num(); ++Index)
	{
		const AActor* const Unit = (*Arrived)[Index].Get();
		const ASquadController* const Squad = Cast<ASquadController>(Unit);
		IsReady.Add(IsValid(Unit) && (not IsValid(Squad) || Squad->GetIsSquadFullyLoaded()));
	}
	TArray<AActor*> Units;
	for (const int32 Index : Waiting.Look(IsReady, M_Mission.GetWorld()->GetTimeSeconds()))
	{
		if (AActor* const Unit = (*Arrived)[Sent.FirstUnit + Index].Get())
		{
			Units.Add(Unit);
		}
	}
	if (not Units.IsEmpty())
	{
		GiveOrder(Units, Waiting.GetPlace(), Waiting.GetOrder(), Sent.bIsEnemy);
	}
}

void FWorldBuilderTriggerWorld::GiveOrder(const TArray<AActor*>& Units, const FVector2D& Place, const EWorldBuilderUnitOrder Order,
                                          const bool bIsEnemy) const
{
	UE_LOG(LogWorldBuilderOrders, Display, TEXT("RTS_CUSTOM_MISSION %d units get order %d"), Units.Num(), static_cast<int32>(Order));
	if (Order != EWorldBuilderUnitOrder::DigIn)
	{
		WorldBuilderOrdersPrivate::LeavePits(Units);
	}
	if (Order == EWorldBuilderUnitOrder::Attack)
	{
		SendToAttack(Units, Place, bIsEnemy);
		return;
	}
	if (bIsEnemy)
	{
		TakeFromFormations(Units);
	}
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		ICommands* const Commands = Cast<ICommands>(Units[Index]);
		if (not Commands || not RTSFunctionLibrary::RTSIsValid(Units[Index]))
		{
			continue;
		}
		if (Order == EWorldBuilderUnitOrder::Retreat)
		{
			SendBack(*Units[Index], Place + FVector2D(EnemyPlacement::GetRingSpreadOffset(Index)));
			continue;
		}
		if (Commands->HasAbility(EAbilityID::IdDigIn))
		{
			(void)Commands->DigIn(WorldBuilderOrdersPrivate::bAtOnce);
		}
	}
}

void FWorldBuilderTriggerWorld::SendToAttack(const TArray<AActor*>& Units, const FVector2D& Place, const bool bIsEnemy) const
{
	if (bIsEnemy)
	{
		AEnemyController* const Enemy = FRTS_Statics::GetEnemyControllerForPlayer(&M_Mission, M_Mission.GetEnemyPlayer());
		if (IsValid(Enemy))
		{
			(void)Enemy->SendUnitsToAttackLocation(Units, M_Mission.GetStandingPlace(Place), FAttackMoveWaveSettings());
		}
		return;
	}
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		ICommands* const Commands = Cast<ICommands>(Units[Index]);
		if (not Commands || not RTSFunctionLibrary::RTSIsValid(Units[Index]))
		{
			continue;
		}
		const FVector Goal = M_Mission.GetStandingPlace(Place + FVector2D(EnemyPlacement::GetRingSpreadOffset(Index)));
		const FRotator Facing = WorldBuilderOrdersPrivate::GetFacing(Units[Index]->GetActorLocation(), Goal);
		(void)Commands->AttackMoveToLocation(Goal, WorldBuilderOrdersPrivate::bAtOnce, Facing);
	}
}

void FWorldBuilderTriggerWorld::SendBack(AActor& Unit, const FVector2D& Goal) const
{
	using namespace WorldBuilderOrdersPrivate;
	ICommands* const Commands = Cast<ICommands>(&Unit);
	constexpr float NoStop = 0.f;
	const FVector Start(GetPlaceOf(Unit), Unit.GetActorLocation().Z);
	// The retreat itself is one order for one path, and a path cannot be longer than the search for it.
	const TArray<FVector> Route = FEnemyAttackRoute::BuildLeggedRoute(&M_Mission, Start, M_Mission.GetStandingPlace(Goal),
	                                                                  EnemyAttackRouteConstants::DefaultMaxLegLength, NoStop);
	FVector Last = Start;
	for (int32 Index = 0; Index < Route.Num(); ++Index)
	{
		const FRotator Facing = GetFacing(Last, Route[Index]);
		const bool bIsFirst = Index == 0;
		const bool bIsSquad = Unit.IsA<ASquadController>();
		ECommandQueueError Error = ECommandQueueError::AbilityNotAllowed;
		if (bIsFirst)
		{
			Error = bIsSquad ? Commands->RetreatToLocation(Route[Index], bAtOnce) : Commands->ReverseUnitToLocation(Route[Index], bAtOnce);
		}
		if (Error != ECommandQueueError::NoError)
		{
			// Also for units that have no order of their own to go back.
			(void)Commands->MoveToLocation(Route[Index], bIsFirst, Facing);
		}
		Last = Route[Index];
	}
}

void FWorldBuilderTriggerWorld::TakeFromFormations(const TArray<AActor*>& Units) const
{
	const AEnemyController* const Enemy = FRTS_Statics::GetEnemyControllerForPlayer(&M_Mission, M_Mission.GetEnemyPlayer());
	if (not IsValid(Enemy))
	{
		return;
	}
	TArray<ASquadController*> Squads;
	TArray<ATankMaster*> Vehicles;
	for (AActor* const Unit : Units)
	{
		if (ASquadController* const Squad = Cast<ASquadController>(Unit))
		{
			Squads.Add(Squad);
		}
		else if (ATankMaster* const Vehicle = Cast<ATankMaster>(Unit))
		{
			Vehicles.Add(Vehicle);
		}
	}
	if (UEnemyFormationController* const Formations = Enemy->GetEnemyFormationController(); IsValid(Formations))
	{
		(void)Formations->RemoveUnitsFromAnyFormation(Squads, Vehicles);
	}
	if (UEnemyDirectControlComponent* const DirectControl = Enemy->GetEnemyDirectControlComponent(); IsValid(DirectControl))
	{
		DirectControl->DeregisterDirectControlUnits(Units);
	}
}
