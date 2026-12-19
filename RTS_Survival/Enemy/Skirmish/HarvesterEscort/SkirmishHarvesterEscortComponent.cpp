// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishHarvesterEscortComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "SkirmishHarvesterEscortData.h"

#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/Fallback/EnemyFallbackSubsystem.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

const FName SkirmishHarvesterEscort::EscortTag(TEXT("SkirmishHarvesterEscort"));

namespace SkirmishHarvesterEscortPrivate
{
	constexpr float ThinkSeconds = 1.f;
	// A harvester seen for the first time waits this long for its escort drop, so a freshly trained one has left
	// the refinery exit before the transport comes down.
	constexpr double FirstDropDelaySeconds = 3.0;
	// After a drop with no usable vehicle (missing spawner rows), try again this much later.
	constexpr double NoOptionsRetrySeconds = 60.0;
	// A standing escort further than this times the follow distance from its harvester drives back to it.
	constexpr float IdleRecallFactor = 1.6f;
	// Below this speed (cm/s) the harvester counts as standing; the escort then keeps its side of it.
	constexpr float MovingSpeed = 50.f;
	const FVector NavProjectExtent(600.f, 600.f, 1000.f);
	const TCHAR* const DefaultDataPath =
		TEXT("/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishHarvesterEscorts.DA_SkirmishHarvesterEscorts");
}

USkirmishHarvesterEscortComponent::USkirmishHarvesterEscortComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	EscortData = TSoftObjectPtr<USkirmishHarvesterEscortData>(
		FSoftObjectPath(SkirmishHarvesterEscortPrivate::DefaultDataPath));
}

void USkirmishHarvesterEscortComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not GetOwner() || not GetOwner()->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this) || not GetIsEscortSideActive())
	{
		return;
	}
	if (not IsValid(GetEscortData()))
	{
		RTSFunctionLibrary::ReportError("Skirmish harvester escort on " + GetNameSafe(GetOwner()) +
			" has no escort data asset (" + EscortData.ToString() + "); harvesters get no escort.");
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(M_ThinkTimer, this, &USkirmishHarvesterEscortComponent::Think,
	                                       SkirmishHarvesterEscortPrivate::ThinkSeconds, true);
}

void USkirmishHarvesterEscortComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThinkTimer);
	}
	for (const FSkirmishHarvesterEscortPair& Pair : M_Pairs)
	{
		if (AEnemyAirDrop* AirDrop = Pair.PendingDrop.Get())
		{
			AirDrop->OnUnitDelivered.RemoveAll(this);
			AirDrop->OnAirDropFinished.RemoveDynamic(this, &USkirmishHarvesterEscortComponent::OnEscortDropFinished);
		}
	}
	Super::EndPlay(EndPlayReason);
}

AActor* USkirmishHarvesterEscortComponent::GetEscortOfHarvester(const AActor* Harvester) const
{
	const FSkirmishHarvesterEscortPair* Pair = M_Pairs.FindByPredicate([Harvester](const FSkirmishHarvesterEscortPair& Entry)
	{
		return Entry.Harvester.Get() == Harvester;
	});
	return Pair ? Pair->Escort.Get() : nullptr;
}

const USkirmishHarvesterEscortData* USkirmishHarvesterEscortComponent::GetEscortData() const
{
	if (not IsValid(M_LoadedData) && not EscortData.IsNull())
	{
		const_cast<USkirmishHarvesterEscortComponent*>(this)->M_LoadedData = EscortData.LoadSynchronous();
	}
	return M_LoadedData;
}

bool USkirmishHarvesterEscortComponent::GetIsEscortSideActive() const
{
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	return IsValid(Controller) && not Controller->GetIsStrikeDivision();
}

int32 USkirmishHarvesterEscortComponent::GetControlledPlayer() const
{
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	return IsValid(Controller) ? Controller->GetControlledPlayer() : INDEX_NONE;
}

float USkirmishHarvesterEscortComponent::GetRedropDelay() const
{
#if RTS_WITH_MAP_TESTS
	if (M_TestRedropDelay >= 0.f)
	{
		return M_TestRedropDelay;
	}
#endif
	const USkirmishHarvesterEscortData* Data = GetEscortData();
	return IsValid(Data) ? Data->RedropDelaySeconds : 90.f;
}

void USkirmishHarvesterEscortComponent::Think()
{
	if (not GetIsEscortSideActive())
	{
		return;
	}
	const int32 Player = GetControlledPlayer();
	if (not FRTSPlayers::IsValidAIPlayer(Player))
	{
		return;
	}
	PruneLostUnits();
	FindNewHarvesters(Player);
	const double Now = GetWorld()->GetTimeSeconds();
	for (FSkirmishHarvesterEscortPair& Pair : M_Pairs)
	{
		if (Pair.Escort.IsValid())
		{
			GuardHarvester(Pair);
			continue;
		}
		if (not Pair.PendingDrop.IsValid() && Now >= Pair.NextDropTime)
		{
			RequestEscortDrop(Pair, Player);
		}
	}
}

void USkirmishHarvesterEscortComponent::FindNewHarvesters(const int32 Player)
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		ATankMaster* Tank = *It;
		if (FRTSPlayers::GetOwningPlayerOfActor(Tank) != Player
			|| not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Tank)
			|| not IsValid(Tank->FindComponentByClass<UHarvester>())
			|| M_Pairs.ContainsByPredicate([Tank](const FSkirmishHarvesterEscortPair& Pair)
			{
				return Pair.Harvester.Get() == Tank;
			}))
		{
			continue;
		}
		FSkirmishHarvesterEscortPair& Pair = M_Pairs.AddDefaulted_GetRef();
		Pair.Harvester = Tank;
		Pair.NextDropTime = Now + SkirmishHarvesterEscortPrivate::FirstDropDelaySeconds;
		Pair.Side = (M_Pairs.Num() % 2 == 0) ? -1.f : 1.f;
		UE_LOG(LogTemp, Log, TEXT("SKIRMISH_HARVESTER_ESCORT harvester=%s player=%d pairs=%d"), *Tank->GetName(),
		       Player, M_Pairs.Num());
	}
}

void USkirmishHarvesterEscortComponent::PruneLostUnits()
{
	const double Now = GetWorld()->GetTimeSeconds();
	TArray<AActor*> FreedEscorts;
	for (int32 Index = M_Pairs.Num() - 1; Index >= 0; --Index)
	{
		FSkirmishHarvesterEscortPair& Pair = M_Pairs[Index];
		if (Pair.Escort.IsValid() && not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Pair.Escort.Get()))
		{
			UE_LOG(LogTemp, Log, TEXT("SKIRMISH_HARVESTER_ESCORT lost escort harvester=%s"),
			       *GetNameSafe(Pair.Harvester.Get()));
			Pair.Escort.Reset();
			Pair.bHasFollowOrder = false;
			Pair.NextDropTime = Now + GetRedropDelay();
		}
		if (UEnemyFallbackSubsystem::GetIsUnitActorAlive(Pair.Harvester.Get()))
		{
			continue;
		}
		if (AActor* Escort = Pair.Escort.Get())
		{
			FreedEscorts.Add(Escort);
		}
		// A transport still on the way delivers into OnEscortDelivered, which finds no pair and reassigns the unit.
		M_Pairs.RemoveAt(Index);
	}
	for (AActor* Escort : FreedEscorts)
	{
		ReassignOrReleaseEscort(Escort);
	}
}

bool USkirmishHarvesterEscortComponent::TryPickEscortVehicle(const ERTSGameDifficulty Difficulty, uint8& OutSubtype)
{
	const USkirmishHarvesterEscortData* Data = GetEscortData();
	const ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Data) || not IsValid(Spawner))
	{
		return false;
	}
	TArray<ETankSubtype> Usable;
	for (const ETankSubtype Subtype : Data->GetVehicleOptionsForDifficulty(Difficulty))
	{
		const FTrainingOption Option(EAllUnitType::UNType_Tank, static_cast<uint8>(Subtype));
		if (Subtype != ETankSubtype::Tank_None && Spawner->GetHasClassForTrainingOption(Option))
		{
			Usable.Add(Subtype);
		}
	}
	if (Usable.IsEmpty())
	{
		if (not bM_HasReportedNoOptions)
		{
			bM_HasReportedNoOptions = true;
			RTSFunctionLibrary::ReportError("Skirmish harvester escort: " + GetNameSafe(Data) +
				" has no spawnable vehicle for " + UEnum::GetValueAsString(Difficulty) + ".");
		}
		return false;
	}
	OutSubtype = static_cast<uint8>(Usable[FMath::RandRange(0, Usable.Num() - 1)]);
	return true;
}

void USkirmishHarvesterEscortComponent::RequestEscortDrop(FSkirmishHarvesterEscortPair& Pair, const int32 Player)
{
#if RTS_WITH_MAP_TESTS
	if (bM_TestDropsDisabled)
	{
		return;
	}
#endif
	const AActor* Harvester = Pair.Harvester.Get();
	const USkirmishHarvesterEscortData* Data = GetEscortData();
	if (not IsValid(Harvester) || not IsValid(Data))
	{
		return;
	}
	// Read now, not at BeginPlay: the skirmish setup may set the difficulty after the controller spawned.
	ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
	EnemyPlacement::TryGetGameDifficulty(this, Difficulty);
	uint8 Subtype = 0;
	if (not TryPickEscortVehicle(Difficulty, Subtype))
	{
		Pair.NextDropTime = GetWorld()->GetTimeSeconds() + SkirmishHarvesterEscortPrivate::NoOptionsRetrySeconds;
		return;
	}

	FEnemyAirDropUnitEntry Entry;
	Entry.UnitOptions.Add(FEnemyPlacementUnit::MakeVehicle(static_cast<ETankSubtype>(Subtype)));
	Entry.Count = 1;
	FEnemyAirDropUnits Units;
	Units.BaseUnits = {Entry};
	FEnemyAirDropDeliverySettings Delivery;
	Delivery.Delivery = EEnemyAirDropDelivery::CargoPlane;
	Delivery.CargoPlaneAbility = Data->CargoPlaneAbility;
	Delivery.bRopeSlungVehicles = Data->bRopeSlungVehicle;
	Delivery.bWarnPlayer = Data->bWarnPlayer;
	// This component orders the escort.
	Delivery.bHandUnitsToEnemyAI = false;

	const FTransform SpawnTransform(GetDropLocation(*Harvester));
	AEnemyAirDrop* AirDrop = GetWorld()->SpawnActorDeferred<AEnemyAirDrop>(
		AEnemyAirDrop::StaticClass(), SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(AirDrop))
	{
		RTSFunctionLibrary::ReportError("Skirmish harvester escort could not spawn its air drop.");
		Pair.NextDropTime = GetWorld()->GetTimeSeconds() + GetRedropDelay();
		return;
	}
	// The drop runs on this side's enemy controller, so players 3 and 4 get their own escorts.
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->ReserveEscort(*AirDrop,Subtype))
	{
		AirDrop->Destroy();
		Pair.NextDropTime = GetWorld()->GetTimeSeconds() + GetRedropDelay();
		return;
	}
	AirDrop->EnemyPlayer = Player;
	++M_DropsStarted;
	const FName AirDropId(*FString::Printf(TEXT("HarvesterEscort_%u_%d"), GetUniqueID(), M_DropsStarted));
	constexpr float NoDelay = 0.f;
	AirDrop->InitRuntimeAirDrop(AirDropId, Units, Delivery, NoDelay);
	AirDrop->SetDestroyWhenFinished(true);
	AirDrop->OnUnitDelivered.AddUObject(this, &USkirmishHarvesterEscortComponent::OnEscortDelivered);
	AirDrop->OnAirDropFinished.AddDynamic(this, &USkirmishHarvesterEscortComponent::OnEscortDropFinished);
	Pair.PendingDrop = AirDrop;
	AirDrop->FinishSpawning(SpawnTransform);
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_HARVESTER_ESCORT drop harvester=%s player=%d vehicle=%s difficulty=%s "
		       "number=%d at=%s"), *Harvester->GetName(), Player,
	       *UEnum::GetValueAsString(static_cast<ETankSubtype>(Subtype)), *UEnum::GetValueAsString(Difficulty),
	       M_DropsStarted, *SpawnTransform.GetLocation().ToCompactString());
}

FVector USkirmishHarvesterEscortComponent::GetDropLocation(const AActor& Harvester) const
{
	const USkirmishHarvesterEscortData* Data = GetEscortData();
	const float Offset = IsValid(Data) ? Data->DropOffsetCm : 1500.f;
	const FVector Desired = Harvester.GetActorLocation() - Harvester.GetActorForwardVector().GetSafeNormal2D() * Offset;
	FVector Projected;
	return TryProjectToNavigation(Desired, Projected) ? Projected : Harvester.GetActorLocation();
}

bool USkirmishHarvesterEscortComponent::TryProjectToNavigation(const FVector& Point, FVector& OutPoint) const
{
	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Projected;
	if (not IsValid(NavSystem)
		|| not NavSystem->ProjectPointToNavigation(Point, Projected, SkirmishHarvesterEscortPrivate::NavProjectExtent))
	{
		return false;
	}
	OutPoint = Projected.Location;
	return true;
}

FVector USkirmishHarvesterEscortComponent::GetGuardPoint(const AActor& Harvester, const float Side) const
{
	const USkirmishHarvesterEscortData* Data = GetEscortData();
	const float Follow = IsValid(Data) ? Data->FollowDistanceCm : 900.f;
	const FVector Velocity = Harvester.GetVelocity();
	const FVector Forward = Velocity.Size2D() > SkirmishHarvesterEscortPrivate::MovingSpeed
		? Velocity.GetSafeNormal2D()
		: Harvester.GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	// Behind and to one side: out of the harvester's lane, its bay and its harvest spot.
	return Harvester.GetActorLocation() - Forward * Follow * 0.7f + Right * Side * Follow * 0.7f;
}

void USkirmishHarvesterEscortComponent::GuardHarvester(FSkirmishHarvesterEscortPair& Pair) const
{
	AActor* Escort = Pair.Escort.Get();
	const AActor* Harvester = Pair.Harvester.Get();
	ICommands* Commands = Cast<ICommands>(Escort);
	const USkirmishHarvesterEscortData* Data = GetEscortData();
	if (not IsValid(Harvester) || Commands == nullptr || not IsValid(Data))
	{
		return;
	}
	const FVector HarvesterLocation = Harvester->GetActorLocation();
	const float Distance = FVector::Dist2D(Escort->GetActorLocation(), HarvesterLocation);
	const bool bBeyondLeash = Distance > Data->LeashDistanceCm;
	if (not bBeyondLeash && Commands->GetIsUnitInCombat())
	{
		// Fighting close to its harvester: that is the job.
		return;
	}
	const bool bHarvesterMoved = not Pair.bHasFollowOrder
		|| FVector::Dist2D(Pair.LastOrderHarvesterLocation, HarvesterLocation) > Data->RepositionDistanceCm;
	const bool bIdleAway = Commands->GetCurrentActiveCommand() == EAbilityID::IdNoAbility
		&& Distance > Data->FollowDistanceCm * SkirmishHarvesterEscortPrivate::IdleRecallFactor;
	if (not bBeyondLeash && not bHarvesterMoved && not bIdleAway)
	{
		return;
	}
	FVector Target;
	if (not TryProjectToNavigation(GetGuardPoint(*Harvester, Pair.Side), Target)
		&& not TryProjectToNavigation(GetGuardPoint(*Harvester, -Pair.Side), Target))
	{
		// No navigable spot beside the harvester (it is inside a base the escort cannot enter): hold where it is.
		return;
	}
	const FRotator Facing(0.f, (HarvesterLocation - Target).Rotation().Yaw, 0.f);
	constexpr bool bSetUnitToIdle = true;
	// Beyond the leash it drives straight back; within it, it fights what it meets on the way.
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->Order(*Escort,Target,false))
	{
		return;
	}
	const ECommandQueueError Result = bBeyondLeash
		? Commands->MoveToLocation(Target, bSetUnitToIdle, Facing)
		: Commands->AttackMoveToLocation(Target, bSetUnitToIdle, Facing);
	if (Result == ECommandQueueError::NoError)
	{
		Pair.bHasFollowOrder = true;
		Pair.LastOrderHarvesterLocation = HarvesterLocation;
	}
}

void USkirmishHarvesterEscortComponent::AssignEscort(FSkirmishHarvesterEscortPair& Pair, AActor* Escort)
{
	Escort->Tags.AddUnique(SkirmishHarvesterEscort::EscortTag);
	Pair.Escort = Escort;
	Pair.bHasFollowOrder = false;
	Pair.PendingDrop.Reset();
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_HARVESTER_ESCORT assigned escort=%s harvester=%s"), *Escort->GetName(),
	       *GetNameSafe(Pair.Harvester.Get()));
	GuardHarvester(Pair);
}

void USkirmishHarvesterEscortComponent::ReassignOrReleaseEscort(AActor* Escort)
{
	if (not UEnemyFallbackSubsystem::GetIsUnitActorAlive(Escort))
	{
		return;
	}
	FSkirmishHarvesterEscortPair* Unguarded = M_Pairs.FindByPredicate([](const FSkirmishHarvesterEscortPair& Pair)
	{
		return not Pair.Escort.IsValid() && UEnemyFallbackSubsystem::GetIsUnitActorAlive(Pair.Harvester.Get());
	});
	if (Unguarded)
	{
		// Its own transport, if one is on the way, then finds no pair and goes on to the next harvester or the army.
		Unguarded->PendingDrop.Reset();
		AssignEscort(*Unguarded, Escort);
		return;
	}
	Escort->Tags.Remove(SkirmishHarvesterEscort::EscortTag);
	++M_EscortsReleased;
	const ASkirmishEnemyController* Controller = Cast<ASkirmishEnemyController>(GetOwner());
	UEnemyDirectControlComponent* DirectControl = IsValid(Controller)
		? Controller->GetEnemyDirectControlComponent()
		: nullptr;
	if (IsValid(DirectControl))
	{
		DirectControl->RegisterDirectControlUnit(Escort);
	}
	UE_LOG(LogTemp, Display, TEXT("SKIRMISH_HARVESTER_ESCORT released escort=%s to the army"), *Escort->GetName());
}

void USkirmishHarvesterEscortComponent::OnEscortDelivered(AEnemyAirDrop* AirDrop, AActor* Unit)
{
	if (not IsValid(Unit))
	{
		return;
	}
	if (FCoopEnemyPolicy::AppliesTo(this) && IsValid(AirDrop))
	{
		FCoopEnemyPolicy::Active->FinishEscort(*AirDrop,Unit);
	}
	++M_EscortsDelivered;
	FSkirmishHarvesterEscortPair* Pair = M_Pairs.FindByPredicate([AirDrop](const FSkirmishHarvesterEscortPair& Entry)
	{
		return Entry.PendingDrop.Get() == AirDrop;
	});
	if (Pair && not Pair->Escort.IsValid() && UEnemyFallbackSubsystem::GetIsUnitActorAlive(Pair->Harvester.Get()))
	{
		AssignEscort(*Pair, Unit);
		return;
	}
	// Its harvester was lost while the transport flew in.
	ReassignOrReleaseEscort(Unit);
}

void USkirmishHarvesterEscortComponent::OnEscortDropFinished(AEnemyAirDrop* AirDrop)
{
	if (FCoopEnemyPolicy::AppliesTo(this) && IsValid(AirDrop))
	{
		FCoopEnemyPolicy::Active->FinishEscort(*AirDrop,nullptr);
	}
	FSkirmishHarvesterEscortPair* Pair = M_Pairs.FindByPredicate([AirDrop](const FSkirmishHarvesterEscortPair& Entry)
	{
		return Entry.PendingDrop.Get() == AirDrop;
	});
	if (Pair == nullptr)
	{
		return;
	}
	// Finished without delivering (the transport was shot down): wait before the next one.
	Pair->PendingDrop.Reset();
	if (not Pair->Escort.IsValid())
	{
		Pair->NextDropTime = GetWorld()->GetTimeSeconds() + GetRedropDelay();
		UE_LOG(LogTemp, Display, TEXT("SKIRMISH_HARVESTER_ESCORT drop finished without escort harvester=%s"),
		       *GetNameSafe(Pair->Harvester.Get()));
	}
}
