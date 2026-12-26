// Copyright (C) Bas Blokzijl - All rights reserved.

// -SquadNoPathValidate: gives move orders to soldiers who stand where there is no path, one case at a time, and looks who
// walks, who is put beside his squad and whether the order ends. Logs RTS_NOPATH_TEST lines and quits. Run it as
// -AttackMoveValidate is run, on the same map; the place is given with -NoPathAt=X,Y.

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "AIController.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Navigation/PathFollowingComponent.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/TeamWeapons/Tests/TeamWeaponStateWatch.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"
#include "SquadStrandTestHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNoPathTest, Display, All);

namespace SquadNoPathMapTestPrivate
{
	constexpr uint8 PlayerOwner = 1;
	constexpr float SettleSeconds = 4.f;
	constexpr float LoadSeconds = 60.f;
	constexpr float CaseSeconds = 45.f;
	// The gun is slow: it is not awaited at the goal, only its crew has to be complete by then.
	constexpr float CrewSeconds = 25.f;
	constexpr double CrewTogetherCm = 1500.0;
	constexpr double GoalCm = 3500.0;
	constexpr double BlockCm = 1500.0;
	constexpr double ArrivedCm = 1200.0;
	constexpr double BlockHeightCm = 500.0;
	// So high that no place near the squad is found either.
	constexpr double OutOfReachCm = 6000.0;

	const TCHAR* const LocationSwitch = TEXT("NoPathAt=");
	const TCHAR* const SquadClass =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/SteelFistAssaultSquad/Squad_Ger_Faust.Squad_Ger_Faust_C");
	const TCHAR* const GunClass =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak38_50mm/Ger_SquadTW_Pak38.Ger_SquadTW_Pak38_C");

	enum class ECase : uint8
	{
		OneSoldier,
		BehindWall,
		LostPath,
		LostPathWithPlannedPlaces,
		WholeSquad,
		OneSoldierWithPlannedPlaces,
		OrderAtSpawn,
		GunCrew,
		GunCrewBehindWall,
		GunOrderAtSpawn,
		NoWayAtAll,
		Count
	};

	const TCHAR* const CaseNames[] = {
		TEXT("one_soldier"), TEXT("behind_wall"), TEXT("lost_path"), TEXT("lost_path_planned"), TEXT("whole_squad"), TEXT("planned_places"), TEXT("order_at_spawn"), TEXT("gun_crew"), TEXT("gun_crew_behind_wall"), TEXT("gun_order_at_spawn"), TEXT("no_way_at_all")
	};

	UWorld* FindGameWorld()
	{
		if (GEngine == nullptr)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* const World = Context.World();
			if (IsValid(World) && World->IsGameWorld() && World->HasBegunPlay())
			{
				return World;
			}
		}
		return nullptr;
	}
}

/** @brief Runs the cases from a core ticker, so nothing in the game has to know about this test. */
class FSquadNoPathMapTest
{
public:
	bool Tick()
	{
		using namespace SquadNoPathMapTestPrivate;
		UWorld* const World = FindGameWorld();
		if (World == nullptr)
		{
			return true;
		}
		if (not bM_HasStarted)
		{
			bM_HasStarted = FGrenadeTestHelpers::TryStartGame(*World, M_Controller)
				&& FGrenadeTestHelpers::FindTestSpot(*World, LocationSwitch, M_Start);
			return true;
		}
		FGrenadeTestHelpers::KeepGameRunning(*World, M_Controller.Get());
		if (M_Case == ECase::Count)
		{
			UE_LOG(LogRTSNoPathTest, Display, TEXT("RTS_NOPATH_TEST RESULT %s failed_checks=%d"),
			       M_Failed == 0 ? TEXT("PASS") : TEXT("FAIL"), M_Failed);
			FPlatformMisc::RequestExit(false);
			return false;
		}
		if (not M_Squad.IsValid())
		{
			SpawnSquad(*World);
			return true;
		}
		bM_IsOrdered ? StepCase(*World) : TryOrder(*World);
		return true;
	}

private:
	void Check(const bool bCondition, const TCHAR* const Name, const FString& Details)
	{
		using namespace SquadNoPathMapTestPrivate;
		M_Failed += bCondition ? 0 : 1;
		UE_LOG(LogRTSNoPathTest, Display, TEXT("RTS_NOPATH_TEST %s case=%s check=%s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"),
		       CaseNames[static_cast<int32>(M_Case)], Name, *Details);
	}

	void SpawnSquad(UWorld& World)
	{
		using namespace SquadNoPathMapTestPrivate;
		const TCHAR* const Class = GetIsCrew() ? GunClass : SquadClass;
		M_Squad = Cast<ASquadController>(FGrenadeTestHelpers::SpawnUnitForPlayer(World, Class, FTransform(M_Start), PlayerOwner));
		M_Seconds = World.GetTimeSeconds();
		bM_IsOrdered = false;
		bM_HasLostPath = false;
		if (not M_Squad.IsValid())
		{
			Check(false, TEXT("spawns"), Class);
			EndCase();
		}
	}

	void TryOrder(UWorld& World)
	{
		using namespace SquadNoPathMapTestPrivate;
		const float Waited = World.GetTimeSeconds() - M_Seconds;
		if (Waited > LoadSeconds)
		{
			Check(false, TEXT("gets_ready"), TEXT("no order was accepted"));
			EndCase();
			return;
		}
		const bool bHasSettled = GetIsOrderedAtSpawn() || Waited > SettleSeconds;
		if (not M_Squad->GetIsSquadFullyLoadedAndInitialized() || not bHasSettled)
		{
			return;
		}
		KeepAwake();
		FVector Block = M_Start + FVector(0.0, BlockCm, 0.0);
		FGrenadeTestHelpers::ProjectOntoNavMesh(World, Block, FVector(500.0));
		Strand(World, Block);
		FVector Goal = M_Start + FVector(GoalCm, 0.0, 0.0);
		FGrenadeTestHelpers::ProjectOntoNavMesh(World, Goal, FVector(1000.0));
		M_Goal = Goal;
		if (M_Case == ECase::OneSoldierWithPlannedPlaces || M_Case == ECase::LostPathWithPlannedPlaces)
		{
			PlanPlaces();
		}
		constexpr bool bReplacesOrders = true;
		ICommands* const Commands = Cast<ICommands>(M_Squad.Get());
		const ECommandQueueError Answer = M_Case == ECase::GunOrderAtSpawn
			? Commands->AttackMoveToLocation(M_Goal, bReplacesOrders, FRotator::ZeroRotator)
			: Commands->MoveToLocation(M_Goal, bReplacesOrders, FRotator::ZeroRotator);
		bM_IsOrdered = Answer == ECommandQueueError::NoError;
		M_GunStates = FTeamWeaponStateWatch();
		M_Seconds = bM_IsOrdered ? World.GetTimeSeconds() : M_Seconds;
	}

	void Strand(UWorld& World, const FVector& Ground)
	{
		using namespace SquadNoPathMapTestPrivate;
		TArray<ASquadUnit*> Soldiers = SquadStrandTestHelpers::GetLivingSoldiers(*M_Squad);
		if (M_Block.IsValid() || Soldiers.IsEmpty() || GetIsOrderedAtSpawn() || GetLosesPath())
		{
			return;
		}
		const bool bWholeSquad = M_Case == ECase::WholeSquad || M_Case == ECase::NoWayAtAll;
		M_Stranded = Soldiers.Last();
		M_Block = SquadStrandTestHelpers::StrandOnBlock(World, bWholeSquad ? Soldiers : TArray<ASquadUnit*>{Soldiers.Last()}, Ground,
		                                                M_Case == ECase::NoWayAtAll ? OutOfReachCm : BlockHeightCm);
		if ((M_Case == ECase::BehindWall || M_Case == ECase::GunCrewBehindWall) && M_Block.IsValid())
		{
			SquadStrandTestHelpers::WallIn(*M_Block);
		}
	}

	/** As the player's drawn move does it: every soldier has his own place, which he starts for by himself. */
	void PlanPlaces() const
	{
		constexpr double ApartCm = 150.0;
		TArray<FSquadUnitPlannedDestination> Places;
		for (ASquadUnit* const Soldier : SquadStrandTestHelpers::GetLivingSoldiers(*M_Squad))
		{
			FSquadUnitPlannedDestination& Place = Places.AddDefaulted_GetRef();
			Place.SquadUnit = Soldier;
			Place.Position.Type = ESquadPlannedPositionType::RegularStanding;
			Place.Position.Location = M_Goal + FVector(0.0, ApartCm * Places.Num(), 0.0);
		}
		M_Squad->SetPlannedMoveDestinations(M_Goal, MoveTemp(Places));
	}

	void KeepAwake() const
	{
		for (const ASquadUnit* const Soldier : SquadStrandTestHelpers::GetLivingSoldiers(*M_Squad))
		{
			if (URTSOptimizer* const Optimizer = Soldier->FindComponentByClass<URTSOptimizer>(); IsValid(Optimizer))
			{
				Optimizer->SetOptimizationEnabled(false);
			}
		}
	}

	bool GetIsCrew() const
	{
		using SquadNoPathMapTestPrivate::ECase;
		return M_Case == ECase::GunCrew || M_Case == ECase::GunCrewBehindWall || M_Case == ECase::GunOrderAtSpawn;
	}

	bool GetIsOrderedAtSpawn() const
	{
		using SquadNoPathMapTestPrivate::ECase;
		return M_Case == ECase::OrderAtSpawn || M_Case == ECase::GunOrderAtSpawn;
	}

	double GetFurthestFromGunCm() const
	{
		double FurthestCm = 0.0;
		for (const ASquadUnit* const Soldier : SquadStrandTestHelpers::GetLivingSoldiers(*M_Squad))
		{
			FurthestCm = FMath::Max(FurthestCm, FVector::Dist2D(Soldier->GetActorLocation(), M_Squad->GetActorLocation()));
		}
		return FurthestCm;
	}

	bool GetLosesPath() const
	{
		using SquadNoPathMapTestPrivate::ECase;
		return M_Case == ECase::LostPath || M_Case == ECase::LostPathWithPlannedPlaces;
	}

	/** As when the navmesh is rebuilt and no new path is found from where he stands. */
	void LosePath()
	{
		const TArray<ASquadUnit*> Soldiers = SquadStrandTestHelpers::GetLivingSoldiers(*M_Squad);
		const AAIController* const Controller = Soldiers.IsEmpty() ? nullptr : Cast<AAIController>(Soldiers.Last()->GetController());
		const UPathFollowingComponent* const Following = IsValid(Controller) ? Controller->GetPathFollowingComponent() : nullptr;
		const FNavPathSharedPtr Path = IsValid(Following) ? Following->GetPath() : nullptr;
		Check(Path.IsValid(), TEXT("has_a_path_to_lose"), GetNameSafe(Controller));
		if (Path.IsValid())
		{
			Path->EnableRecalculationOnInvalidation(false);
			Path->Invalidate();
		}
	}

	void StepCase(const UWorld& World)
	{
		using namespace SquadNoPathMapTestPrivate;
		const float Seconds = World.GetTimeSeconds() - M_Seconds;
		M_GunStates.Step(World, Seconds);
		constexpr float WalkSeconds = 1.f;
		if (GetLosesPath() && not bM_HasLostPath && Seconds > WalkSeconds)
		{
			bM_HasLostPath = true;
			LosePath();
		}
		const bool bIsCrew = GetIsCrew();
		const bool bIsOver = bIsCrew ? Seconds > CrewSeconds : M_Squad->GetIsUnitIdle() || Seconds > CaseSeconds;
		if (not bIsOver)
		{
			return;
		}
		int32 Placed = 0;
		int32 MostForOne = 0;
		double FurthestCm = 0.0;
		const TArray<ASquadUnit*> Soldiers = SquadStrandTestHelpers::GetLivingSoldiers(*M_Squad);
		for (const ASquadUnit* const Soldier : Soldiers)
		{
			Placed += Soldier->GetTimesPlacedNearMates();
			MostForOne = FMath::Max(MostForOne, Soldier->GetTimesPlacedNearMates());
			FurthestCm = FMath::Max(FurthestCm, FVector::Dist2D(Soldier->GetActorLocation(), M_Goal));
		}
		const FString Details = FString::Printf(TEXT("after=%.1fs soldiers=%d placed=%d furthest=%.0f idle=%d stranded_at=%s"), Seconds,
			Soldiers.Num(), Placed, FurthestCm, M_Squad->GetIsUnitIdle(),
			M_Stranded.IsValid() ? *M_Stranded->GetActorLocation().ToCompactString() : TEXT("none"));
		CheckCase(Placed, MostForOne, FurthestCm < ArrivedCm, Details);
		EndCase();
	}

	void CheckCase(const int32 Placed, const int32 MostForOne, const bool bAllArrived, const FString& Details)
	{
		using namespace SquadNoPathMapTestPrivate;
		if (GetIsCrew())
		{
			Check(MostForOne <= 1 && Placed <= 1, TEXT("only_one_crewman_is_placed"), Details);
			// A gun on the move sets a lost crewman back on his post by itself, often before his own tries are over.
			Check(M_GunStates.GetGunsSeen() > 0 && M_GunStates.GetGunsDeployedOnTheMove() == 0, TEXT("gun_is_not_deployed_while_it_moves"), Details);
			const double FurthestCm = GetFurthestFromGunCm();
			Check(FurthestCm < CrewTogetherCm, TEXT("crew_is_together"), FString::Printf(TEXT("furthest from the gun %.0f cm"), FurthestCm));
			return;
		}
		Check(M_Squad->GetIsUnitIdle(), TEXT("order_ends"), Details);
		Check(MostForOne <= 1, TEXT("nobody_placed_twice"), Details);
		if (M_Case == ECase::NoWayAtAll)
		{
			Check(Placed == 0, TEXT("nobody_is_placed_without_a_place"), Details);
			return;
		}
		Check(bAllArrived, TEXT("every_soldier_arrives"), Details);
		// In a plain squad order he walks off the block on the path that the squad found for all.
		const bool bWantsOne = M_Case == ECase::OneSoldierWithPlannedPlaces || M_Case == ECase::BehindWall;
		Check(not bWantsOne || (Placed == 1 && M_Stranded.IsValid() && M_Stranded->GetTimesPlacedNearMates() == 1),
		      TEXT("only_the_stranded_one_is_placed"), Details);
		Check(not GetLosesPath() || Placed == 0, TEXT("a_lost_path_is_only_searched_again"), Details);
		Check(M_Case != ECase::WholeSquad || Placed > 0, TEXT("a_stranded_squad_is_placed"), Details);
	}

	void EndCase()
	{
		using namespace SquadNoPathMapTestPrivate;
		if (M_Squad.IsValid())
		{
			for (ASquadUnit* const Soldier : SquadStrandTestHelpers::GetLivingSoldiers(*M_Squad))
			{
				Soldier->Destroy();
			}
			if (M_Squad.IsValid())
			{
				M_Squad->Destroy();
			}
		}
		if (M_Block.IsValid())
		{
			M_Block->Destroy();
		}
		M_Squad.Reset();
		M_Block.Reset();
		M_Stranded.Reset();
		M_Case = static_cast<ECase>(static_cast<uint8>(M_Case) + 1);
	}

	TWeakObjectPtr<ACPPController> M_Controller;
	TWeakObjectPtr<ASquadController> M_Squad;
	TWeakObjectPtr<ASquadUnit> M_Stranded;
	FTeamWeaponStateWatch M_GunStates;
	TWeakObjectPtr<AActor> M_Block;
	FVector M_Start = FVector::ZeroVector;
	FVector M_Goal = FVector::ZeroVector;
	SquadNoPathMapTestPrivate::ECase M_Case = SquadNoPathMapTestPrivate::ECase::OneSoldier;
	float M_Seconds = 0.f;
	int32 M_Failed = 0;
	bool bM_HasStarted = false;
	bool bM_IsOrdered = false;
	bool bM_HasLostPath = false;
};

static FDelayedAutoRegisterHelper GRegisterSquadNoPathMapTest(EDelayedRegisterRunPhase::EndOfEngineInit, []()
{
	if (not FParse::Param(FCommandLine::Get(), TEXT("SquadNoPathValidate")))
	{
		return;
	}
	const TSharedRef<FSquadNoPathMapTest> Test = MakeShared<FSquadNoPathMapTest>();
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Test](float)
	{
		return Test->Tick();
	}));
});

#endif
