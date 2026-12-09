// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RadixitePoolTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "LandscapeProxy.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GameResourceManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/HarvesterPosition/HarvestLocation.h"
#include "RTS_Survival/Resources/RadixitePool/RadixitePoolCrystalsComponent.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSRadixitePoolTest, Log, All);

namespace RadixitePoolTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("RadixitePoolValidate");
	const TCHAR* const PoolPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Environment/RadixitePools/BP_RadixitePool_Siedetopf.BP_RadixitePool_Siedetopf_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Environment/RadixitePools/BP_RadixitePool_Spaltquelle.BP_RadixitePool_Spaltquelle_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Environment/RadixitePools/BP_RadixitePool_Trichterkette.BP_RadixitePool_Trichterkette_C")
	};
	const TCHAR* const HarvesterPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer1/Ger_Harvester_Panzer1.Ger_Harvester_Panzer1_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C")
	};
	constexpr uint8 HumanPlayer = 1;
	constexpr float StartDelaySeconds = 3.f;
	constexpr float NavSettleSeconds = 6.f;
	constexpr float PoolSpacingCm = 6000.f;
	constexpr float HarvesterDistanceFromPoolCm = 2600.f;
	constexpr float HarvesterSpawnLiftCm = 150.f;
	// The harvest spot must lie this close (2D) to its crystal, or the saw cuts air.
	constexpr float MaxReachCm = 900.f;
	constexpr float PathEndToleranceCm = 150.f;
	constexpr int32 SlotsToHarvestPerPool = 5;
	// Headless the harvest montage may end only through the 18 s watchdog.
	constexpr float HarvestTimeoutSeconds = 100.f;
	constexpr float TestRegrowDelaySeconds = 6.f;
	constexpr float TestGrowSeconds = 1.f;
	constexpr float TestAmountShare = 0.5f;
	constexpr float TestBlockedRetrySeconds = 1.f;
	constexpr float RegrowWaitSeconds = TestRegrowDelaySeconds + TestGrowSeconds + 3.f;
	constexpr float UnblockedRegrowWaitSeconds = TestBlockedRetrySeconds + TestGrowSeconds + 3.f;
	constexpr int32 MaxDrainCalls = 100000;
	constexpr int32 FramesBeforeExit = 3;
}

bool URadixitePoolTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), RadixitePoolTestPrivate::ValidateSwitch);
}

TStatId URadixitePoolTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URadixitePoolTestSubsystem, STATGROUP_Tickables);
}

void URadixitePoolTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_IsExitPending)
	{
		TickExitPending();
		return;
	}
	const UWorld* World = GetWorld();
	if (M_Phase == ERadixitePoolTestPhase::Inactive || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = World->GetTimeSeconds();
		UE_LOG(LogRTSRadixitePoolTest, Display, TEXT("RTS_RADIXITE_POOL_TEST started map=%s"), *World->GetName());
	}
	StartGameAndUnpause();
	switch (M_Phase)
	{
	case ERadixitePoolTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case ERadixitePoolTestPhase::WaitingForNav:
		TickWaitingForNav();
		return;
	case ERadixitePoolTestPhase::Harvesting:
		TickHarvesting();
		return;
	case ERadixitePoolTestPhase::WaitingForRegrow:
		TickWaitingForRegrow();
		return;
	case ERadixitePoolTestPhase::WaitingForUnblockedRegrow:
		TickWaitingForUnblockedRegrow();
		return;
	case ERadixitePoolTestPhase::HarvestingRegrown:
		TickHarvestingRegrown();
		return;
	default:
		return;
	}
}

void URadixitePoolTestSubsystem::TickWaitingForStart()
{
	if (GetPhaseSeconds() < RadixitePoolTestPrivate::StartDelaySeconds)
	{
		return;
	}
	if (not SpawnPools())
	{
		Finish();
		return;
	}
	EnterPhase(ERadixitePoolTestPhase::WaitingForNav);
}

bool URadixitePoolTestSubsystem::SpawnPools()
{
	using namespace RadixitePoolTestPrivate;
	UWorld* World = GetWorld();
	FVector Centre = FVector::ZeroVector;
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		Centre = It->GetComponentsBoundingBox().GetCenter();
		break;
	}
	FRadixitePoolRegrowthSettings Regrowth;
	Regrowth.RegrowDelaySeconds = TestRegrowDelaySeconds;
	Regrowth.GrowSeconds = TestGrowSeconds;
	Regrowth.RegrowAmountShare = TestAmountShare;
	Regrowth.BlockedRetrySeconds = TestBlockedRetrySeconds;

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(PoolPaths); ++Index)
	{
		UClass* PoolClass = LoadClass<AActor>(nullptr, PoolPaths[Index]);
		FVector Ground;
		const FVector Desired = Centre + FVector((Index - 1) * PoolSpacingCm, 0.f, 0.f);
		const bool bHasGround = GlobalAbilityHelpers::TryFindGroundLocation(this, Desired, Ground);
		Check(IsValid(PoolClass) && bHasGround, TEXT("pool_class_and_ground"), PoolPaths[Index]);
		if (not IsValid(PoolClass) || not bHasGround)
		{
			return false;
		}
		AActor* Pool = World->SpawnActor<AActor>(PoolClass, FTransform(Ground));
		URadixitePoolCrystalsComponent* Crystals = IsValid(Pool)
			                                           ? Pool->FindComponentByClass<URadixitePoolCrystalsComponent>()
			                                           : nullptr;
		Check(IsValid(Crystals), TEXT("pool_has_crystals_component"), GetNameSafe(PoolClass));
		if (not IsValid(Crystals))
		{
			return false;
		}
		// Read only when a crystal empties, so setting them after BeginPlay is in time.
		Crystals->MapTest_SetRegrowthSettings(Regrowth);

		FRadixitePoolTestPool& TestPool = M_Pools.AddDefaulted_GetRef();
		TestPool.Pool = Pool;
		TestPool.Crystals = Crystals;
		TestPool.Name = PoolClass->GetName();
		FVector HarvesterGround;
		if (GlobalAbilityHelpers::TryFindGroundLocation(
			this, Ground + FVector(0.f, -HarvesterDistanceFromPoolCm, 0.f), HarvesterGround))
		{
			TestPool.HarvesterActor = SpawnHarvester(HarvesterGround, Ground);
		}
		TestPool.Harvester = TestPool.HarvesterActor.IsValid()
			                     ? TestPool.HarvesterActor->FindComponentByClass<UHarvester>()
			                     : nullptr;
		Check(TestPool.Harvester.IsValid(), TEXT("harvester_spawned"), TestPool.Name);
		if (not TestPool.Harvester.IsValid())
		{
			return false;
		}
		UE_LOG(LogRTSRadixitePoolTest, Display, TEXT("RTS_RADIXITE_POOL_TEST pool=%s at=%s slots=%d"),
		       *TestPool.Name, *Ground.ToString(), Crystals->GetSlotCount());
	}
	// Only its nav agent is used (reach check); parked well away from the pools.
	FVector MediumGround;
	if (GlobalAbilityHelpers::TryFindGroundLocation(this, Centre + FVector(0.f, 2.f * PoolSpacingCm, 0.f), MediumGround))
	{
		M_MediumHarvesterActor = SpawnHarvesterOfClass(HarvesterPaths[1], MediumGround, Centre);
	}
	M_MediumHarvester = M_MediumHarvesterActor.IsValid()
		                    ? M_MediumHarvesterActor->FindComponentByClass<UHarvester>()
		                    : nullptr;
	Check(M_MediumHarvester.IsValid(), TEXT("medium_harvester_spawned"));
	return true;
}

void URadixitePoolTestSubsystem::TickWaitingForNav()
{
	if (GetPhaseSeconds() < RadixitePoolTestPrivate::NavSettleSeconds)
	{
		return;
	}
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (IsValid(NavigationSystem) && NavigationSystem->IsNavigationBuildInProgress()
		&& GetPhaseSeconds() < RadixitePoolTestPrivate::NavSettleSeconds * 5.f)
	{
		return;
	}
	for (FRadixitePoolTestPool& TestPool : M_Pools)
	{
		CheckSlotsAndReach(TestPool);
		OrderHarvest(TestPool, TestPool.SlotsToHarvest.IsEmpty() ? INDEX_NONE : TestPool.SlotsToHarvest[0]);
	}
	EnterPhase(ERadixitePoolTestPhase::Harvesting);
}

void URadixitePoolTestSubsystem::CheckSlotsAndReach(FRadixitePoolTestPool& TestPool)
{
	using namespace RadixitePoolTestPrivate;
	URadixitePoolCrystalsComponent* Crystals = TestPool.Crystals.Get();
	UHarvester* Harvester = TestPool.Harvester.Get();
	UWorld* World = GetWorld();
	const ACPPGameState* GameState = World->GetGameState<ACPPGameState>();
	const UGameResourceManager* GameResources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	const TArray<TWeakObjectPtr<UResourceComponent>> MapResources = IsValid(GameResources)
		                                                                ? GameResources->GetCopyOfMapResources()
		                                                                : TArray<TWeakObjectPtr<UResourceComponent>>();
	const int32 SlotCount = IsValid(Crystals) ? Crystals->GetSlotCount() : 0;
	Check(SlotCount > 0, TEXT("pool_has_slots"), FString::Printf(TEXT("%s slots=%d"), *TestPool.Name, SlotCount));
	// Every crystal from the four sides of the pool, for the light (Pz I, 120 cm) and medium (Pz IV, 160 cm) tank
	// nav agents: candidates are sorted by distance to the harvester, so each side picks other harvest spots.
	struct FReachAgent
	{
		AActor* Actor;
		UHarvester* Harvester;
	};
	TArray<FReachAgent> Agents = {{TestPool.HarvesterActor.Get(), Harvester}};
	if (M_MediumHarvester.IsValid() && M_MediumHarvesterActor.IsValid())
	{
		Agents.Add({M_MediumHarvesterActor.Get(), M_MediumHarvester.Get()});
	}
	TArray<FVector> Starts;
	const FVector PoolLocation = TestPool.Pool->GetActorLocation();
	for (int32 Side = 0; Side < 4; ++Side)
	{
		FVector Ground;
		const FVector Direction = FVector::ForwardVector.RotateAngleAxis(Side * 90.f, FVector::UpVector);
		if (GlobalAbilityHelpers::TryFindGroundLocation(this, PoolLocation + Direction * HarvesterDistanceFromPoolCm,
		                                                Ground))
		{
			Starts.Add(Ground + FVector(0.f, 0.f, 50.f));
		}
	}
	int32 Unreachable = 0;
	int32 Unregistered = 0;
	float WorstReach = 0.f;
	TArray<int32> ReachableSlots;
	for (int32 Slot = 0; Slot < SlotCount; ++Slot)
	{
		ACPPResourceMaster* Crystal = Crystals->GetCrystalInSlot(Slot);
		UResourceComponent* Resource = IsValid(Crystal) ? Crystal->GetResourceComponent() : nullptr;
		if (not IsValid(Resource) || not Resource->StillContainsResources()
			|| not MapResources.Contains(Resource))
		{
			++Unregistered;
			UE_LOG(LogRTSRadixitePoolTest, Display, TEXT("RTS_RADIXITE_POOL_TEST %s slot=%d crystal missing"),
			       *TestPool.Name, Slot);
			continue;
		}
		bool bSlotOk = true;
		FString Failures;
		float SlotWorstReach = 0.f;
		for (int32 AgentIndex = 0; AgentIndex < Agents.Num(); ++AgentIndex)
		{
			for (int32 Side = 0; Side < Starts.Num(); ++Side)
			{
				const FVector& Start = Starts[Side];
				FHarvestLocation HarvestLocation;
				const bool bHasSpot = Resource->GetHarvestLocationClosestTo(
					Start, Agents[AgentIndex].Harvester, Agents[AgentIndex].Harvester->MapTest_GetHarvesterRadius(),
					HarvestLocation);
				const float Reach = bHasSpot
					                    ? FVector::Dist2D(HarvestLocation.Location, Crystal->GetActorLocation())
					                    : -1.f;
				const UNavigationPath* Path = bHasSpot
					                              ? UNavigationSystemV1::FindPathToLocationSynchronously(
						                              World, Start, HarvestLocation.Location, Agents[AgentIndex].Actor)
					                              : nullptr;
				const bool bPathOk = IsValid(Path) && Path->IsValid() && not Path->IsPartial()
					&& Path->PathPoints.Num() > 0
					&& FVector::Dist2D(Path->PathPoints.Last(), HarvestLocation.Location) <= PathEndToleranceCm;
				SlotWorstReach = FMath::Max(SlotWorstReach, Reach);
				if (not bPathOk || not bHasSpot || Reach > MaxReachCm)
				{
					bSlotOk = false;
					Failures += FString::Printf(TEXT(" agent%d/side%d:reach=%.0f,path=%s"), AgentIndex, Side, Reach,
					                            bPathOk ? TEXT("ok") : TEXT("NONE"));
				}
			}
		}
		WorstReach = FMath::Max(WorstReach, SlotWorstReach);
		if (bSlotOk)
		{
			ReachableSlots.Add(Slot);
		}
		else
		{
			++Unreachable;
		}
		UE_LOG(LogRTSRadixitePoolTest, Display,
		       TEXT("RTS_RADIXITE_POOL_TEST %s slot=%d amount=%d worst_reach=%.0f crystal=%s%s"),
		       *TestPool.Name, Slot, Resource->GetTotalAmount(), SlotWorstReach,
		       *Crystal->GetActorLocation().ToString(), bSlotOk ? TEXT(" ok") : *(TEXT(" FAILED") + Failures));
	}
	Check(Agents.Num() == 2 && Starts.Num() == 4, TEXT("reach_checked_for_two_agents_four_sides"),
	      FString::Printf(TEXT("agents=%d sides=%d"), Agents.Num(), Starts.Num()));
	Check(Unregistered == 0, TEXT("every_slot_has_registered_crystal"),
	      FString::Printf(TEXT("%s missing=%d/%d"), *TestPool.Name, Unregistered, SlotCount));
	Check(Unreachable == 0, TEXT("every_crystal_reachable"),
	      FString::Printf(TEXT("%s unreachable=%d/%d worst_reach=%.0f"), *TestPool.Name, Unreachable, SlotCount,
	                      WorstReach));
	// A spread over the slot list: rp_build writes the rim crystals first, then the field.
	const int32 Count = FMath::Min(SlotsToHarvestPerPool, ReachableSlots.Num());
	for (int32 Pick = 0; Pick < Count; ++Pick)
	{
		TestPool.SlotsToHarvest.Add(ReachableSlots[Pick * ReachableSlots.Num() / Count]);
	}
}

bool URadixitePoolTestSubsystem::OrderHarvest(FRadixitePoolTestPool& TestPool, const int32 SlotIndex)
{
	ACPPResourceMaster* Crystal = TestPool.Crystals.IsValid() ? TestPool.Crystals->GetCrystalInSlot(SlotIndex) : nullptr;
	ICommands* Commands = Cast<ICommands>(TestPool.HarvesterActor.Get());
	if (not IsValid(Crystal) || Commands == nullptr || not TestPool.Harvester.IsValid())
	{
		TestPool.bIsDone = true;
		return false;
	}
	TestPool.Harvester->MapTest_SetCargo(ERTSResourceType::Resource_Radixite, 0);
	const ECommandQueueError Error = Commands->HarvestResource(Crystal, true);
	Check(Error == ECommandQueueError::NoError, TEXT("harvest_ordered"),
	      FString::Printf(TEXT("%s slot=%d"), *TestPool.Name, SlotIndex));
	TestPool.CurrentSlot = SlotIndex;
	TestPool.OrderTime = GetWorld()->GetTimeSeconds();
	return Error == ECommandQueueError::NoError;
}

void URadixitePoolTestSubsystem::TickHarvesting()
{
	using namespace RadixitePoolTestPrivate;
	const float Now = GetWorld()->GetTimeSeconds();
	bool bAllDone = true;
	for (FRadixitePoolTestPool& TestPool : M_Pools)
	{
		if (TestPool.bIsDone)
		{
			continue;
		}
		bAllDone = false;
		UHarvester* Harvester = TestPool.Harvester.Get();
		const int32 Cargo = IsValid(Harvester) ? Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Radixite) : 0;
		const bool bTimedOut = Now - TestPool.OrderTime > HarvestTimeoutSeconds;
		if (Cargo <= 0 && not bTimedOut)
		{
			continue;
		}
		Check(Cargo > 0, TEXT("crystal_harvested"),
		      FString::Printf(TEXT("%s slot=%d cargo=%d after=%.1fs status=%s"), *TestPool.Name, TestPool.CurrentSlot,
		                      Cargo, Now - TestPool.OrderTime,
		                      IsValid(Harvester) ? *GetStringHarvesterAIStatus(Harvester->MapTest_GetHarvestStatus())
		                                         : TEXT("-")));
		++TestPool.NextHarvest;
		if (not TestPool.SlotsToHarvest.IsValidIndex(TestPool.NextHarvest))
		{
			TestPool.bIsDone = true;
			if (ICommands* Commands = Cast<ICommands>(TestPool.HarvesterActor.Get()))
			{
				Commands->StopCommand();
			}
			continue;
		}
		OrderHarvest(TestPool, TestPool.SlotsToHarvest[TestPool.NextHarvest]);
	}
	if (not bAllDone)
	{
		return;
	}
	// Regrowth on the first pool: one spot emptied freely, one under a parked unit.
	FRadixitePoolTestPool& First = M_Pools[0];
	URadixitePoolCrystalsComponent* Crystals = First.Crystals.Get();
	if (not IsValid(Crystals) || Crystals->GetSlotCount() < 2)
	{
		Check(false, TEXT("first_pool_has_two_slots"));
		Finish();
		return;
	}
	M_FreeSlot = First.SlotsToHarvest.IsEmpty() ? 0 : First.SlotsToHarvest[0];
	M_BlockedSlot = M_FreeSlot == Crystals->GetSlotCount() - 1 ? 0 : Crystals->GetSlotCount() - 1;
	M_Blocker = SpawnHarvester(Crystals->GetSlotWorldLocation(M_BlockedSlot),
	                           Crystals->GetSlotWorldLocation(M_FreeSlot));
	Check(M_Blocker.IsValid(), TEXT("blocker_spawned"));
	M_PropBlockedSlot = Crystals->GetSlotCount() / 2;
	if (M_PropBlockedSlot == M_FreeSlot || M_PropBlockedSlot == M_BlockedSlot)
	{
		M_PropBlockedSlot = (M_PropBlockedSlot + 1) % Crystals->GetSlotCount();
	}
	M_PropBlocker = SpawnPropBlocker(Crystals->GetSlotWorldLocation(M_PropBlockedSlot));
	Check(M_PropBlocker.IsValid(), TEXT("prop_blocker_spawned"));
	const ACPPResourceMaster* FreeCrystal = Crystals->GetCrystalInSlot(M_FreeSlot);
	M_FreeSlotAmountBefore = IsValid(FreeCrystal) && IsValid(FreeCrystal->GetResourceComponent())
		                         ? FreeCrystal->GetResourceComponent()->GetOriginalTotalAmount()
		                         : 0;
	M_FreeSlotScaleBefore = IsValid(FreeCrystal) ? FreeCrystal->GetActorScale3D().X : 0.f;
	DrainCrystal(Crystals->GetCrystalInSlot(M_FreeSlot));
	DrainCrystal(Crystals->GetCrystalInSlot(M_BlockedSlot));
	DrainCrystal(Crystals->GetCrystalInSlot(M_PropBlockedSlot));
	Check(Crystals->GetIsRegrowPending(M_FreeSlot) && Crystals->GetIsRegrowPending(M_BlockedSlot),
	      TEXT("emptied_slots_pending_regrow"));
	EnterPhase(ERadixitePoolTestPhase::WaitingForRegrow);
}

void URadixitePoolTestSubsystem::DrainCrystal(ACPPResourceMaster* Crystal) const
{
	UResourceComponent* Resource = IsValid(Crystal) ? Crystal->GetResourceComponent() : nullptr;
	for (int32 Call = 0; IsValid(Resource) && Resource->StillContainsResources()
	     && Call < RadixitePoolTestPrivate::MaxDrainCalls; ++Call)
	{
		Resource->HarvestResource(MAX_int32);
	}
}

void URadixitePoolTestSubsystem::TickWaitingForRegrow()
{
	using namespace RadixitePoolTestPrivate;
	if (GetPhaseSeconds() < RegrowWaitSeconds)
	{
		return;
	}
	URadixitePoolCrystalsComponent* Crystals = M_Pools[0].Crystals.Get();
	const ACPPResourceMaster* Regrown = Crystals->GetCrystalInSlot(M_FreeSlot);
	const UResourceComponent* Resource = IsValid(Regrown) ? Regrown->GetResourceComponent() : nullptr;
	const int32 ExpectedAmount = FMath::Max(1, FMath::RoundToInt(Crystals->GetFirstAmount(M_FreeSlot) * TestAmountShare));
	Check(Crystals->GetRegrowthCount(M_FreeSlot) == 1 && IsValid(Resource) && Resource->StillContainsResources(),
	      TEXT("free_slot_regrown"), FString::Printf(TEXT("regrowths=%d"), Crystals->GetRegrowthCount(M_FreeSlot)));
	Check(IsValid(Resource) && Resource->GetTotalAmount() == ExpectedAmount
	      && Crystals->GetFirstAmount(M_FreeSlot) == M_FreeSlotAmountBefore, TEXT("regrown_amount_is_share_of_first"),
	      FString::Printf(TEXT("amount=%d expected=%d first=%d before=%d"),
	                      IsValid(Resource) ? Resource->GetTotalAmount() : -1, ExpectedAmount,
	                      Crystals->GetFirstAmount(M_FreeSlot), M_FreeSlotAmountBefore));
	Check(IsValid(Regrown) && FMath::IsNearlyEqual(Regrown->GetActorScale3D().X, M_FreeSlotScaleBefore, 0.05f),
	      TEXT("regrown_at_full_size"),
	      FString::Printf(TEXT("scale=%.2f first=%.2f"), IsValid(Regrown) ? Regrown->GetActorScale3D().X : -1.f,
	                      M_FreeSlotScaleBefore));
	const ACPPGameState* GameState = GetWorld()->GetGameState<ACPPGameState>();
	const UGameResourceManager* GameResources = IsValid(GameState) ? GameState->GetGameResourceManager() : nullptr;
	Check(IsValid(GameResources) && GameResources->GetCopyOfMapResources().Contains(Resource),
	      TEXT("regrown_registered"));
	Check(Crystals->GetRegrowthCount(M_BlockedSlot) == 0 && Crystals->GetIsRegrowPending(M_BlockedSlot),
	      TEXT("blocked_slot_waits"), FString::Printf(TEXT("regrowths=%d blocker_at=%s slot=%s"),
	                                                 Crystals->GetRegrowthCount(M_BlockedSlot),
	                                                 M_Blocker.IsValid()
		                                                 ? *M_Blocker->GetActorLocation().ToString()
		                                                 : TEXT("-"),
	                                                 *Crystals->GetSlotWorldLocation(M_BlockedSlot).ToString()));
	Check(Crystals->GetRegrowthCount(M_PropBlockedSlot) == 0 && Crystals->GetIsRegrowPending(M_PropBlockedSlot),
	      TEXT("prop_blocked_slot_waits"), FString::Printf(TEXT("slot=%d regrowths=%d"), M_PropBlockedSlot,
	                                                      Crystals->GetRegrowthCount(M_PropBlockedSlot)));
	if (M_Blocker.IsValid())
	{
		M_Blocker->Destroy();
	}
	if (M_PropBlocker.IsValid())
	{
		M_PropBlocker->Destroy();
	}
	EnterPhase(ERadixitePoolTestPhase::WaitingForUnblockedRegrow);
}

void URadixitePoolTestSubsystem::TickWaitingForUnblockedRegrow()
{
	if (GetPhaseSeconds() < RadixitePoolTestPrivate::UnblockedRegrowWaitSeconds)
	{
		return;
	}
	URadixitePoolCrystalsComponent* Crystals = M_Pools[0].Crystals.Get();
	Check(Crystals->GetRegrowthCount(M_BlockedSlot) == 1 && IsValid(Crystals->GetCrystalInSlot(M_BlockedSlot)),
	      TEXT("blocked_slot_regrown_after_unit_left"));
	Check(Crystals->GetRegrowthCount(M_PropBlockedSlot) == 1 && IsValid(Crystals->GetCrystalInSlot(M_PropBlockedSlot)),
	      TEXT("prop_blocked_slot_regrown_after_prop_left"));
	Check(OrderHarvest(M_Pools[0], M_FreeSlot), TEXT("regrown_harvest_ordered"));
	EnterPhase(ERadixitePoolTestPhase::HarvestingRegrown);
}

void URadixitePoolTestSubsystem::TickHarvestingRegrown()
{
	const UHarvester* Harvester = M_Pools[0].Harvester.Get();
	const int32 Cargo = IsValid(Harvester) ? Harvester->MapTest_GetCargo(ERTSResourceType::Resource_Radixite) : 0;
	if (Cargo <= 0 && GetPhaseSeconds() < RadixitePoolTestPrivate::HarvestTimeoutSeconds)
	{
		return;
	}
	Check(Cargo > 0, TEXT("regrown_crystal_harvested"),
	      FString::Printf(TEXT("cargo=%d after=%.1fs"), Cargo, GetPhaseSeconds()));
	Finish();
}

AActor* URadixitePoolTestSubsystem::SpawnHarvester(const FVector& Location, const FVector& FacingTarget) const
{
	for (const TCHAR* const Path : RadixitePoolTestPrivate::HarvesterPaths)
	{
		if (AActor* Spawned = SpawnHarvesterOfClass(Path, Location, FacingTarget))
		{
			return Spawned;
		}
	}
	return nullptr;
}

AActor* URadixitePoolTestSubsystem::SpawnHarvesterOfClass(const TCHAR* const ClassPath, const FVector& Location,
                                                          const FVector& FacingTarget) const
{
	using namespace RadixitePoolTestPrivate;
	UWorld* World = GetWorld();
	const FTransform SpawnTransform(FRotator(0.f, (FacingTarget - Location).Rotation().Yaw, 0.f),
	                                Location + FVector(0.f, 0.f, HarvesterSpawnLiftCm));
	UClass* HarvesterClass = LoadClass<AActor>(nullptr, ClassPath);
	AActor* Spawned = IsValid(HarvesterClass)
		                  ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, HarvesterClass, SpawnTransform,
		                                                              HumanPlayer)
		                  : nullptr;
	const UHarvester* Harvester = IsValid(Spawned) ? Spawned->FindComponentByClass<UHarvester>() : nullptr;
	if (IsValid(Harvester) && Harvester->GetCanHarvestResource(ERTSResourceType::Resource_Radixite))
	{
		return Spawned;
	}
	if (IsValid(Spawned))
	{
		Spawned->Destroy();
	}
	return nullptr;
}

AActor* URadixitePoolTestSubsystem::SpawnPropBlocker(const FVector& Location) const
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	AStaticMeshActor* Prop = IsValid(Cube)
		                         ? GetWorld()->SpawnActor<AStaticMeshActor>(Location + FVector(0.f, 0.f, 50.f),
		                                                                    FRotator::ZeroRotator)
		                         : nullptr;
	if (not IsValid(Prop))
	{
		return nullptr;
	}
	Prop->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Prop->GetStaticMeshComponent()->SetStaticMesh(Cube);
	Prop->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Prop->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
	return Prop;
}

void URadixitePoolTestSubsystem::StartGameAndUnpause() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerStartGameControl* StartGameControl = IsValid(Controller)
		                                            ? Controller->FindComponentByClass<UPlayerStartGameControl>()
		                                            : nullptr;
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

float URadixitePoolTestSubsystem::GetPhaseSeconds() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) && M_PhaseStartSeconds >= 0.f ? World->GetTimeSeconds() - M_PhaseStartSeconds : 0.f;
}

void URadixitePoolTestSubsystem::EnterPhase(const ERadixitePoolTestPhase NewPhase)
{
	M_Phase = NewPhase;
	const UWorld* World = GetWorld();
	M_PhaseStartSeconds = IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

void URadixitePoolTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSRadixitePoolTest, Display, TEXT("RTS_RADIXITE_POOL_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void URadixitePoolTestSubsystem::Finish()
{
	M_Phase = ERadixitePoolTestPhase::Inactive;
	UE_LOG(LogRTSRadixitePoolTest, Display, TEXT("RTS_RADIXITE_POOL_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	bM_IsExitPending = true;
	M_ExitFramesLeft = RadixitePoolTestPrivate::FramesBeforeExit;
}

void URadixitePoolTestSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	bM_IsExitPending = false;
	FPlatformMisc::RequestExit(false, TEXT("RadixitePoolValidate"));
}

#else

bool URadixitePoolTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void URadixitePoolTestSubsystem::Tick(float DeltaTime)
{
}

TStatId URadixitePoolTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URadixitePoolTestSubsystem, STATGROUP_Tickables);
}

#endif
