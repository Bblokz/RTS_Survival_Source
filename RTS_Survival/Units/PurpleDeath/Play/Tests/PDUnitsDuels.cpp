// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDUnitsDuels.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PDUnitsMapTest.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDUnitsDuels, Log, All);

namespace PDUnitsDuelsPrivate
{
	constexpr double LookEverySeconds = 0.5;
	constexpr float ArenaCm = 6000.f;
	constexpr float ClearCm = 20000.f;
	// A squad has all its soldiers, and the picture stands still for a moment before they start.
	constexpr float WaitSeconds = 1.2f;
	constexpr float SpawnedTogetherSeconds = 0.5f;

	/** @return What it is doing, and where its bodies are. */
	FString Describe(AActor* const Unit)
	{
		ICommands* const Commands = Cast<ICommands>(Unit);
		FString Text = Commands != nullptr ? UEnum::GetValueAsString(Commands->GetActiveCommandID()) : FString();
		for (const AActor* const Body : UPDUnitsMapTest::GetBodies(Unit))
		{
			Text += FString::Printf(TEXT(" (%.0f %.0f yaw=%.0f speed=%.0f)"), Body->GetActorLocation().X,
			                        Body->GetActorLocation().Y, Body->GetActorRotation().Yaw, Body->GetVelocity().Size2D());
		}
		return Text;
	}

	bool GetIsUnit(const AActor& Actor)
	{
		return Actor.IsA<ASquadController>() || Actor.IsA<ATankMaster>();
	}
}

static FAutoConsoleCommandWithWorld GClearDuel(TEXT("PDUnits.ClearDuel"), TEXT("Takes the pair of -PDUnitsDuels away."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* const World)
	{
		if (UPDUnitsDuels* const Duels = IsValid(World) ? World->GetSubsystem<UPDUnitsDuels>() : nullptr)
		{
			Duels->ClearDuel();
		}
	}));

bool UPDUnitsDuels::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("PDUnitsDuels"));
}

TStatId UPDUnitsDuels::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPDUnitsDuels, STATGROUP_Tickables);
}

void UPDUnitsDuels::Tick(const float DeltaTime)
{
	using namespace PDUnitsDuelsPrivate;
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || World->GetTimeSeconds() < M_NextLook)
	{
		return;
	}
	M_NextLook = World->GetTimeSeconds() + LookEverySeconds;
	AActor* const Creature = FindCreature();
	if (not IsValid(Creature))
	{
		return;
	}
	AActor* const Opponent = FindOpponent(*Creature);
	ClearBystanders(*Creature);
	if (not IsValid(Opponent) || Creature->GetGameTimeSinceCreation() < WaitSeconds)
	{
		return;
	}
	UPDUnitsMapTest::ShowToEverybody(Creature);
	UPDUnitsMapTest::ShowToEverybody(Opponent);
	AttackWhenIdle(*Creature, *Opponent);
	AttackWhenIdle(*Opponent, *Creature);
	UE_LOG(LogPDUnitsDuels, Display, TEXT("PD_DUELS %s health=%.0f against %s health=%.0f %s %s"),
	       *Creature->GetClass()->GetName(), UPDUnitsMapTest::GetHealth(Creature), *Opponent->GetClass()->GetName(),
	       UPDUnitsMapTest::GetHealth(Opponent), *PDUnitsDuelsPrivate::Describe(Creature),
	       *PDUnitsDuelsPrivate::Describe(Opponent));
}

AActor* UPDUnitsDuels::FindCreature() const
{
	AActor* Newest = nullptr;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (not PDUnitsDuelsPrivate::GetIsUnit(**It) || not PDUnits::GetIsOfGrowth(*It))
		{
			continue;
		}
		if (not IsValid(Newest) || It->GetGameTimeSinceCreation() < Newest->GetGameTimeSinceCreation())
		{
			Newest = *It;
		}
	}
	return Newest;
}

AActor* UPDUnitsDuels::FindOpponent(const AActor& Creature) const
{
	AActor* Nearest = nullptr;
	float NearestCm = PDUnitsDuelsPrivate::ArenaCm;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const float SpawnedApart = FMath::Abs(It->GetGameTimeSinceCreation() - Creature.GetGameTimeSinceCreation());
		if (not PDUnitsDuelsPrivate::GetIsUnit(**It) || PDUnits::GetIsOfGrowth(*It)
			|| SpawnedApart > PDUnitsDuelsPrivate::SpawnedTogetherSeconds)
		{
			continue;
		}
		const float Cm = FVector::Dist2D(It->GetActorLocation(), Creature.GetActorLocation());
		Nearest = Cm < NearestCm ? *It : Nearest;
		NearestCm = FMath::Min(Cm, NearestCm);
	}
	return Nearest;
}

void UPDUnitsDuels::ClearBystanders(const AActor& Creature) const
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const float SpawnedApart = FMath::Abs(It->GetGameTimeSinceCreation() - Creature.GetGameTimeSinceCreation());
		// The parts of a unit and the soldiers of a squad go with it; those of the pair must stay.
		const bool bIsPart = IsValid(It->GetParentActor()) || It->IsA<ASquadUnit>();
		const bool bIsNear = FVector::Dist2D(It->GetActorLocation(), Creature.GetActorLocation()) < PDUnitsDuelsPrivate::ClearCm;
		// Without its headquarters a side has lost, and the match ends in the middle of the film.
		if (bIsPart || not bIsNear || SpawnedApart <= PDUnitsDuelsPrivate::SpawnedTogetherSeconds || It->IsA<ANomadicVehicle>()
			|| not IsValid(It->FindComponentByClass<URTSComponent>()))
		{
			continue;
		}
		UE_LOG(LogPDUnitsDuels, Display, TEXT("PD_DUELS clears %s"), *It->GetName());
		for (AActor* const Body : UPDUnitsMapTest::GetBodies(*It))
		{
			Body->Destroy();
		}
		It->Destroy();
	}
}

void UPDUnitsDuels::ClearDuel()
{
	AActor* const Creature = FindCreature();
	AActor* const Opponent = IsValid(Creature) ? FindOpponent(*Creature) : nullptr;
	for (AActor* const Unit : {Creature, Opponent})
	{
		if (not IsValid(Unit))
		{
			continue;
		}
		for (AActor* const Body : UPDUnitsMapTest::GetBodies(Unit))
		{
			Body->Destroy();
		}
		Unit->Destroy();
	}
}

void UPDUnitsDuels::AttackWhenIdle(AActor& Unit, AActor& Enemy)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	const TArray<AActor*> Bodies = UPDUnitsMapTest::GetBodies(&Enemy);
	if (Commands == nullptr || Bodies.IsEmpty() || Commands->GetActiveCommandID() != EAbilityID::IdIdle)
	{
		return;
	}
	constexpr bool bInsteadOfOtherOrders = true;
	(void)Commands->AttackActor(Bodies[0], bInsteadOfOtherOrders);
}

#else

bool UPDUnitsDuels::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UPDUnitsDuels::Tick(float DeltaTime) {}
TStatId UPDUnitsDuels::GetStatId() const { return TStatId(); }
void UPDUnitsDuels::ClearDuel() {}

#endif
