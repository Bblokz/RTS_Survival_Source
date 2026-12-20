#include "RepairPostComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "BuildingExpansion.h"
#include "RepairCrewBehaviour.h"
#include "BuildingExpansionEnums.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairHelpers/RepairHelpers.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

const FName URepairPostComponent::WorkerTag(TEXT("RepairPostWorker"));

void URepairPostComponent::BeginPlay()
{
	Super::BeginPlay();
	ABuildingExpansion* Post = Cast<ABuildingExpansion>(GetOwner());
	if (not IsValid(Post) || not WorkerSquad)
	{
		RTSFunctionLibrary::ReportError("Repair post requires an expansion and a scavenger squad class");
		return;
	}
	Post->OnBxpConstructed.AddUObject(this, &URepairPostComponent::StartService);
	Post->OnBxpPackingUp.AddUObject(this, &URepairPostComponent::DisbandCrew);
	Post->OnBxpCancelPackingUp.AddUObject(this, &URepairPostComponent::StartService);
	if (Post->GetIsStanding())
	{
		StartService();
	}
}

void URepairPostComponent::StartService()
{
	URepairCrewBehaviour::SetAvailable(*GetOwner(), true);
	// A client runs no repair service: it spawns and sends no repair crew.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	constexpr float ScanInterval = 1.f;
	GetWorld()->GetTimerManager().SetTimer(M_ServiceTimer, this, &URepairPostComponent::ServiceCrew, ScanInterval, true);
}

void URepairPostComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed || Reason == EEndPlayReason::RemovedFromWorld)
	{
		DisbandCrew();
	}
	Super::EndPlay(Reason);
}

TArray<ASquadUnit*> URepairPostComponent::GetLivingWorkers() const
{
	TArray<ASquadUnit*> Workers;
	for (const FRepairPostSlot& Slot : M_Slots)
	{
		const ASquadController* Squad = Slot.Squad.Get();
		if (not Slot.bInitialized || not IsValid(Squad))
		{
			continue;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			if (IsValid(Soldier) && Soldier->IsUnitAlive())
			{
				Workers.Add(Soldier);
			}
		}
	}
	return Workers;
}

void URepairPostComponent::DisbandCrew()
{
	URepairCrewBehaviour::SetAvailable(*GetOwner(), false);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ServiceTimer);
	}
	for (FRepairPostSlot& Slot : M_Slots)
	{
		ASquadController* Squad = Slot.Squad.Get();
		Slot = {};
		RemoveWorker(Squad);
	}
}

void URepairPostComponent::RemoveWorker(ASquadController* Squad)
{
	if (not IsValid(Squad))
	{
		return;
	}
	if (not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		Squad->Destroy();
		return;
	}
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		if (IsValid(Soldier) && Soldier->IsUnitAlive())
		{
			Soldier->TakeFatalDamage();
		}
	}
}

FVector URepairPostComponent::GetHome(const int32 Index) const
{
	constexpr float Spacing = 190.f;
	constexpr float PadExit = 480.f;
	const FVector Local((Index - 1) * Spacing, PadExit, 0.f);
	const FVector Home = GetOwner()->GetActorLocation() + GetOwner()->GetActorRotation().RotateVector(Local);
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Projected;
	const FVector SearchExtent(300.f, 300.f, 600.f);
	return Navigation && Navigation->ProjectPointToNavigation(Home, Projected, SearchExtent) ? Projected.Location : Home;
}

void URepairPostComponent::SpawnWorker(const int32 Index, const uint8 Player)
{
	constexpr float SpawnHeight = 100.f;
	const FTransform Spawn(GetHome(Index) + FVector::UpVector * SpawnHeight);
	AActor* Worker = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), WorkerSquad.Get(), Spawn, Player,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn, [](AActor& Actor)
		{
			Actor.Tags.AddUnique(WorkerTag);
			CastChecked<ASquadController>(&Actor)->KeepFirstSquadUnitClasses(1);
		});
	M_Slots[Index].Squad = Cast<ASquadController>(Worker);
}

void URepairPostComponent::InitializeWorker(ASquadController& Squad, const uint8 Player)
{
	// The standard Soviet Hazmat card lacks repair. Only the dedicated HQ detail receives it.
	if (not Squad.HasAbility(EAbilityID::IdRepair))
	{
		Squad.AddAbility(EAbilityID::IdRepair);
	}
	for (ASquadUnit* Soldier : Squad.GetSquadUnitsChecked())
	{
		if (not IsValid(Soldier))
		{
			continue;
		}
		FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, Player);
		if (USelectionComponent* Selection = Soldier->GetSelectionComponent())
		{
			Selection->SetCanBeSelected(false);
		}
	}
}

bool URepairPostComponent::CanRepair(AActor* Candidate, const uint8 Player) const
{
	if (not IsValid(Candidate) || Candidate == GetOwner() ||
		FVector::DistSquared2D(Candidate->GetActorLocation(), GetOwner()->GetActorLocation()) > FMath::Square(RepairAggroRange))
	{
		return false;
	}
	const ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(Candidate);
	if (Expansion && (not Expansion->GetIsStanding() || Expansion->GetStatus() == EBuildingExpansionStatus::BXS_BeingPackedUp))
	{
		return false;
	}
	return FRTSPlayers::IsActorAlliedToPlayer(Candidate, Player) && FRTSRepairHelpers::GetIsUnitValidForRepairs(Candidate);
}

TArray<AActor*> URepairPostComponent::FindJobs(const uint8 Player) const
{
	TArray<AActor*> Jobs;
	const UGameUnitManager* Manager = FRTS_Statics::GetGameUnitManager(this);
	if (not IsValid(Manager) || RepairAggroRange <= 0.f)
	{
		return Jobs;
	}
	const auto Collect = [&](const auto& Units)
	{
		for (AActor* Candidate : Units)
		{
			if (CanRepair(Candidate, Player))
			{
				Jobs.Add(Candidate);
			}
		}
	};
	for (uint8 Ally = RTSPlayers::HumanPlayer; Ally <= RTSPlayers::MaxPlayers; ++Ally)
	{
		if (FRTSPlayers::AreAllied(Player, Ally))
		{
			Collect(Manager->GetTanksOfPlayerView(Ally));
			Collect(Manager->GetPlayerBxps(Ally));
		}
	}
	const FVector Origin = GetOwner()->GetActorLocation();
	Jobs.Sort([Origin](const AActor& Left, const AActor& Right)
	{
		return FVector::DistSquared2D(Origin, Left.GetActorLocation()) < FVector::DistSquared2D(Origin, Right.GetActorLocation());
	});
	return Jobs;
}

void URepairPostComponent::ServiceCrew()
{
	ABuildingExpansion* Post = Cast<ABuildingExpansion>(GetOwner());
	if (not IsValid(Post) || not Post->IsUnitAlive() || not Post->GetIsStanding() ||
		Post->GetStatus() == EBuildingExpansionStatus::BXS_BeingPackedUp)
	{
		DisbandCrew();
		return;
	}
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(Post);
	if (not FRTSPlayers::IsValidPlayer(Player))
	{
		return;
	}
	const TArray<AActor*> Jobs = FindJobs(Player);
	for (int32 Index = 0; Index < CrewSize; ++Index)
	{
		UpdateWorker(Index, Player, Jobs);
	}
}

void URepairPostComponent::UpdateWorker(const int32 Index, const uint8 Player, const TArray<AActor*>& Jobs)
{
	FRepairPostSlot& Slot = M_Slots[Index];
	ASquadController* Squad = Slot.Squad.Get();
	const float Now = GetWorld()->GetTimeSeconds();
	if (not IsValid(Squad) || (Slot.bInitialized && Squad->GetSquadUnitsCount() == 0))
	{
		if (Slot.bInitialized || Slot.Squad.IsStale())
		{
			Slot = {};
			Slot.NextSpawnTime = Now + RespawnSeconds;
		}
		if (Now >= Slot.NextSpawnTime)
		{
			SpawnWorker(Index, Player);
		}
		return;
	}
	if (not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	if (not Slot.bInitialized)
	{
		InitializeWorker(*Squad, Player);
		Slot.bInitialized = true;
	}
	const EAbilityID Command = Squad->GetCurrentActiveCommand();
	if (Command == EAbilityID::IdRepair && Jobs.Contains(Squad->GetActiveCommandTargetActor()))
	{
		return;
	}
	if (not Jobs.IsEmpty())
	{
		Squad->RepairActor(Jobs[Index % Jobs.Num()], true);
		return;
	}
	if (Command == EAbilityID::IdRepair)
	{
		Squad->StopCommand();
	}
	constexpr float ReturnThreshold = 260.f;
	const FVector Home = GetHome(Index);
	if (Command != EAbilityID::IdMove && FVector::DistSquared2D(Squad->GetActorLocation(), Home) > FMath::Square(ReturnThreshold))
	{
		Squad->MoveToLocation(Home, true, GetOwner()->GetActorRotation());
	}
}
