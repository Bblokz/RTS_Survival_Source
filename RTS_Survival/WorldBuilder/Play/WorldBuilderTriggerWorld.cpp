// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerWorld.h"

#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GameUI/MiniMap/CombatPings/RTSCombatPingSubsystem.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "TimerManager.h"
#include "WorldBuilderEnemyController.h"
#include "WorldBuilderMissionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorldBuilderTriggers, Log, All);

namespace WorldBuilderTriggerWorldPrivate
{
	using EKind = EWorldBuilderStatementKind;

	constexpr uint8 FirstPlayer = 1;
	constexpr float DeadlyDamage = 1.0e7f;
	constexpr double BaseRadiusCm = 6000.0;
	constexpr double AttackSeconds = 5.0;
	// Created units appear at once and load in a few seconds; after this long something is wrong.
	constexpr double CreatedUnitsWaitSeconds = 60.0;
}

FWorldBuilderTriggerWorld::FWorldBuilderTriggerWorld(UWorldBuilderMissionSubsystem& Mission)
	: M_Mission(Mission)
	, M_PlaceRandom(FMath::Rand())
	, M_UnitOrders(Mission)
{
	RememberSupplies();
	RememberCapturePoints();
	ListenToMatch();
}

TArray<uint8> FWorldBuilderTriggerWorld::ListPeople(const EWorldBuilderTriggerSide Side) const
{
	return FWorldBuilderHappenedRules::ListPeople(Side, M_Mission.bM_IsCoop);
}

// ------------------------------------------------------------------------------------------------------------ Asking

int32 FWorldBuilderTriggerWorld::CountUnitsIn(const int32 PointKey, const EWorldBuilderTriggerSide Side) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(PointKey);
	if (not Region)
	{
		return 0;
	}
	if (Side == EWorldBuilderTriggerSide::Enemy)
	{
		return M_Mission.CountUnitsIn(*Region, static_cast<uint8>(M_Mission.GetEnemyPlayer()));
	}
	int32 Units = 0;
	for (const uint8 Player : ListPeople(Side))
	{
		Units += M_Mission.CountUnitsIn(*Region, Player);
	}
	return Units;
}

int32 FWorldBuilderTriggerWorld::CountArrivals(const int32 Key) const
{
	// Those that stand on the map from the start were never sent.
	return M_Mission.CountArrived(Key) > 0 ? FMath::Max(M_Mission.M_ArrivalCounts.FindRef(Key), 1) : 0;
}

int32 FWorldBuilderTriggerWorld::CountLiving(const int32 Key) const
{
	return M_Mission.CountLiving(Key);
}

int32 FWorldBuilderTriggerWorld::GetObjectiveLeft(const int32 Objective) const
{
	const TArray<FWorldBuilderObjectiveProgress>& Progress = M_Mission.M_Progress;
	return Progress.IsValidIndex(Objective) ? Progress[Objective].Left : FWorldBuilderObjectiveProgress::Waiting;
}

int32 FWorldBuilderTriggerWorld::GetResource(const EWorldBuilderTriggerResource Resource, const EWorldBuilderTriggerSide Side) const
{
	int32 Most = 0;
	for (const uint8 Player : ListPeople(Side))
	{
		Most = FMath::Max(Most, WorldBuilderTriggerEffects::GetResource(M_Mission, Resource, Player));
	}
	return Most;
}

ERTSGameDifficulty FWorldBuilderTriggerWorld::GetDifficulty() const
{
	const URTSGameInstance* const Game = FRTS_Statics::GetRTSGameInstance(&M_Mission);
	return IsValid(Game) ? Game->GetSelectedGameDifficulty().DifficultyLevel : ERTSGameDifficulty::Normal;
}

uint8 FWorldBuilderTriggerWorld::GetPlayerOfBase(const EWorldBuilderOwner Owner) const
{
	using namespace WorldBuilderTriggerWorldPrivate;
	constexpr uint8 Nobody = 0;
	switch (Owner)
	{
	case EWorldBuilderOwner::Player1: return FirstPlayer;
	case EWorldBuilderOwner::Player2: return M_Mission.bM_IsCoop ? static_cast<uint8>(FRTSMatchSlots::Guest) : Nobody;
	case EWorldBuilderOwner::Enemy:
		return M_Mission.M_Document->GetHasEnemyBase() ? static_cast<uint8>(M_Mission.GetEnemyPlayer()) : Nobody;
	default: return Nobody;
	}
}

bool FWorldBuilderTriggerWorld::GetIsBaseAttacked(const uint8 Owners) const
{
	return FindAttackedPlayer(Owners) != 0;
}

uint8 FWorldBuilderTriggerWorld::FindAttackedPlayer(const uint8 Owners) const
{
	constexpr uint8 Nobody = 0;
	using namespace WorldBuilderTriggerWorldPrivate;
	const URTSCombatPingSubsystem* const Hits = M_Mission.GetWorld()->GetSubsystem<URTSCombatPingSubsystem>();
	const TArray<FWorldBuilderStart>& Starts = M_Mission.M_Document->Header.Starts;
	if (not IsValid(Hits))
	{
		return Nobody;
	}
	for (const EWorldBuilderOwner Owner : WorldBuilderOwners::Get(M_Mission.M_Document->Header.Type))
	{
		const uint8 Player = (Owners & WorldBuilderFields::GetOwnerBit(Owner)) != 0 ? GetPlayerOfBase(Owner) : Nobody;
		// The host sees what is hit of everybody; the players start in the order of their numbers.
		const int32 Start = static_cast<int32>(Player) - FirstPlayer;
		if (Starts.IsValidIndex(Start) && Hits->GetWasHitNear(Player, Starts[Start].Position, BaseRadiusCm, AttackSeconds))
		{
			return Player;
		}
	}
	return Nobody;
}

AActor* FWorldBuilderTriggerWorld::FindHitInBase(const uint8 Owners) const
{
	using namespace WorldBuilderTriggerWorldPrivate;
	const URTSCombatPingSubsystem* const Hits = M_Mission.GetWorld()->GetSubsystem<URTSCombatPingSubsystem>();
	const uint8 Player = FindAttackedPlayer(Owners);
	const int32 Start = static_cast<int32>(Player) - FirstPlayer;
	const TArray<FWorldBuilderStart>& Starts = M_Mission.M_Document->Header.Starts;
	return IsValid(Hits) && Starts.IsValidIndex(Start)
		       ? Hits->FindHitNear(Player, Starts[Start].Position, BaseRadiusCm, AttackSeconds)
		       : nullptr;
}

void FWorldBuilderTriggerWorld::Report(const FString& Text)
{
	UE_LOG(LogWorldBuilderTriggers, Display, TEXT("RTS_CUSTOM_MISSION %s"), *Text);
}

// ------------------------------------------------------------------------------------------------------------- Doing

int32 FWorldBuilderTriggerWorld::Execute(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Asked)
{
	using namespace WorldBuilderTriggerWorldPrivate;
	const TOptional<FWorldBuilderStatement> Resolved = ResolvePlace(Trigger, Action, Asked);
	if (not Resolved)
	{
		return INDEX_NONE;
	}
	const FWorldBuilderStatement& Statement = Resolved.GetValue();
	if (M_LogLimit.TryTake(M_Mission.GetWorld()->GetTimeSeconds()))
	{
		UE_LOG(LogWorldBuilderTriggers, Display, TEXT("RTS_CUSTOM_MISSION trigger %d does action %d of kind %d"), Trigger, Action,
		       static_cast<int32>(Statement.Kind));
	}
	if (Statement.Kind == EKind::SendForce)
	{
		return SendForce(Statement.TargetKey);
	}
	if (Statement.Kind == EKind::CreateUnits)
	{
		return CreateUnits(Statement);
	}
	if (Statement.Kind == EKind::FlyInUnits || Statement.Kind == EKind::DeliverBuilding)
	{
		return BringByAir(Statement);
	}
	if (Statement.Kind == EKind::SetPointVariable || Statement.Kind == EKind::SetUnitVariable)
	{
		return Statement.Kind == EKind::SetPointVariable ? HoldPlace(Statement.PointKey) : HoldUnits(Statement.TargetKey);
	}
	if (Statement.Kind == EKind::MarkTarget || Statement.Kind == EKind::UnmarkTarget)
	{
		MarkTarget(Trigger, Action, Statement);
		return INDEX_NONE;
	}
	const bool bIsNews = WorldBuilderTriggerEffects::GetIsNews(Statement.Kind, GetObjectiveLeft(Statement.Objective));
	if (not ExecuteOnUnits(Statement))
	{
		ExecuteOnMatch(Statement);
	}
	if (bIsNews)
	{
		Show(Trigger, Action, Statement);
	}
	return INDEX_NONE;
}

void FWorldBuilderTriggerWorld::Advance()
{
	M_ShownActions.ForgetOld(M_Mission.GetWorld()->GetTimeSeconds());
	for (FWorldBuilderWaitingAttack& Waiting : M_WaitingAttacks)
	{
		AdvanceOrder(Waiting);
	}
	M_WaitingAttacks.RemoveAll([](const FWorldBuilderWaitingAttack& Waiting) { return Waiting.GetIsOver(); });
	M_UnitOrders.Advance();
	AdvancePromotions();
	AdvanceStops();
	AdvanceBuriedVehicles();
	AdvanceCapturePoints();
	AdvanceGivenStrikes();
	AdvanceCauses();
	AdvanceSeen();
	AdvanceMarks();
	AdvanceRunning(M_Countdown);
	AdvanceRunning(M_LightChange);
}

bool FWorldBuilderTriggerWorld::ExecuteOnUnits(const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderTriggerWorldPrivate;
	if (TryOrder(Statement))
	{
		return true;
	}
	const TOptional<FVector2D> Place = FindPlace(Statement.PointKey);
	switch (Statement.Kind)
	{
	case EKind::CallStrike:
		if (Place)
		{
			CallStrike(Statement, M_Mission.GetStandingPlace(Place.GetValue()));
		}
		return true;
	case EKind::DropCrate:
		if (Place)
		{
			DropCrates(Statement, Place.GetValue());
		}
		return true;
	case EKind::DestroyTarget:
		DestroyTarget(Statement.TargetKey);
		return true;
	case EKind::PromoteTarget:
		PromoteTarget(Statement.TargetKey, Statement.Number);
		return true;
	case EKind::RepairTarget:
		RepairTarget(Statement.TargetKey, Statement.Percent);
		return true;
	case EKind::StopTarget:
		StopTarget(Statement.TargetKey, Statement.Seconds);
		return true;
	case EKind::EndQuietTime:
	case EKind::SetEnemyIncome:
	case EKind::SetEnemyArmyLimit:
		ChangeEnemyBase(Statement);
		return true;
	default:
		return false;
	}
}

void FWorldBuilderTriggerWorld::ExecuteOnMatch(const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderTriggerWorldPrivate;
	constexpr bool bGives = true;
	constexpr bool bIsDone = true;
	switch (Statement.Kind)
	{
	case EKind::StartObjective:
		M_Mission.StartObjective(Statement.Objective);
		break;
	case EKind::CompleteObjective:
		FinishObjective(Statement.Objective, bIsDone);
		break;
	case EKind::FailObjective:
		FinishObjective(Statement.Objective, not bIsDone);
		break;
	case EKind::AddObjectiveTime:
		AddObjectiveTime(Statement.Objective, Statement.Seconds);
		break;
	case EKind::AllowUnits:
		M_Mission.ChangePlayerRules(Statement.UnitKind, false);
		break;
	case EKind::BlockUnits:
		M_Mission.ChangePlayerRules(Statement.UnitKind, true);
		break;
	case EKind::SetObjectiveTitle:
	case EKind::SetObjectiveDescription:
	case EKind::SetEndText:
		ExecuteWithText(Statement);
		break;
	case EKind::RevealRegion:
		RevealRegion(Statement);
		break;
	case EKind::GiveResource:
		ChangeResource(Statement, bGives);
		break;
	case EKind::TakeResource:
		ChangeResource(Statement, not bGives);
		break;
	case EKind::GrantStrike:
		GrantStrike(Statement);
		break;
	case EKind::WinMatch:
		M_Outcome = M_Outcome == EWorldBuilderOutcome::Open ? EWorldBuilderOutcome::Won : M_Outcome;
		break;
	case EKind::LoseMatch:
		M_Outcome = M_Outcome == EWorldBuilderOutcome::Open ? EWorldBuilderOutcome::Lost : M_Outcome;
		break;
	default:
		break;
	}
}

void FWorldBuilderTriggerWorld::ExecuteWithText(const FWorldBuilderStatement& Statement)
{
	FWorldBuilderStatement Filled = Statement;
	Filled.Text = WorldBuilderStatements::FillText(Statement, M_Words);
	switch (Statement.Kind)
	{
	case EWorldBuilderStatementKind::SetEndText:
		M_Mission.M_EndText = Filled.Text.TrimStartAndEnd();
		Report(TEXT("changes the words of the end screen"));
		return;
	default:
		M_Mission.ShowObjectiveText(Filled);
		return;
	}
}

int32 FWorldBuilderTriggerWorld::SendForce(const int32 Key)
{
	const FWorldBuilderGroup* const Force = M_Mission.M_Document->Mission.FindGroup(Key);
	if (not Force || not Force->GetHasTiming())
	{
		return INDEX_NONE;
	}
	const TArray<TWeakObjectPtr<AActor>>* const Earlier = M_Mission.M_Actors.Find(Key);
	FWorldBuilderSentUnits& Sent = M_SentUnits.Add(--M_LastSent);
	Sent.Key = Key;
	Sent.FirstUnit = Earlier ? Earlier->Num() : 0;
	Sent.bIsEnemy = not Force->GetIsOwn();
	const FTimerHandle* const Timer = M_Mission.M_SendTimerHandles.Find(Key);
	if (Timer && M_Mission.GetWorld()->GetTimerManager().IsTimerActive(*Timer))
	{
		Report(FString::Printf(TEXT("force %d is on its way already"), Key));
		return M_LastSent;
	}
	// A trigger that repeats sends the whole force once more.
	M_Mission.M_SentCounts.Remove(Key);
	M_Mission.StartTimedGroup(*Force);
	return M_LastSent;
}

int32 FWorldBuilderTriggerWorld::CreateUnits(const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderTriggerWorldPrivate;
	const TOptional<FVector2D> Place = FindPlace(Statement.PointKey);
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(&M_Mission);
	if (not Place || not IsValid(Catalog) || not IsValid(Spawner))
	{
		return INDEX_NONE;
	}
	const bool bIsEnemy = Statement.Side == EWorldBuilderTriggerSide::Enemy;
	FWorldBuilderGroup Units;
	Units.Type = bIsEnemy ? EWorldBuilderGroupType::Guard : EWorldBuilderGroupType::Own;
	Units.Position = Place.GetValue();
	Units.Key = --M_LastSent;
	Units.Units = {{Statement.UnitId, Statement.Number}};
	TArray<uint8> Owners = ListPeople(Statement.Side);
	if (bIsEnemy)
	{
		Owners = {static_cast<uint8>(M_Mission.GetEnemyPlayer())};
	}
	bool bHasCreated = false;
	for (const uint8 Owner : Owners)
	{
		if (M_Mission.GetRoomFor(Owner) <= 0)
		{
			Report(FString::Printf(TEXT("creates no units: player %d has too many"), Owner));
			continue;
		}
		Units.bForSecondPlayer = not bIsEnemy && Owner != FirstPlayer;
		M_Mission.SpawnUnits(Units, *Catalog, *Spawner);
		bHasCreated = true;
	}
	if (not bHasCreated)
	{
		return INDEX_NONE;
	}
	FWorldBuilderSentUnits& Sent = M_SentUnits.Add(Units.Key);
	Sent.Key = Units.Key;
	Sent.bIsEnemy = bIsEnemy;
	Sent.GiveUpSeconds = M_Mission.GetWorld()->GetTimeSeconds() + CreatedUnitsWaitSeconds;
	return Units.Key;
}

// ----------------------------------------------------------------------------------------------------- Other actions

void FWorldBuilderTriggerWorld::DestroyTarget(const int32 Key)
{
	const auto Kill = [](AActor* const Actor)
	{
		if (RTSFunctionLibrary::RTSIsValid(Actor))
		{
			Actor->TakeDamage(WorldBuilderTriggerWorldPrivate::DeadlyDamage, FDamageEvent(), nullptr, nullptr);
		}
	};
	for (AActor* const Actor : M_Mission.GetActors(Key))
	{
		ASquadController* const Squad = Cast<ASquadController>(Actor);
		if (not IsValid(Squad))
		{
			Kill(Actor);
			continue;
		}
		// The squad itself takes no damage, and its list gets shorter with each soldier that dies.
		const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
		for (ASquadUnit* const Soldier : Soldiers)
		{
			Kill(Soldier);
		}
	}
}

void FWorldBuilderTriggerWorld::ChangeEnemyBase(const FWorldBuilderStatement& Statement) const
{
	AWorldBuilderBaseController* const Enemy = Cast<AWorldBuilderBaseController>(
		FRTS_Statics::GetEnemyControllerForPlayer(&M_Mission, M_Mission.GetEnemyPlayer()));
	if (not IsValid(Enemy))
	{
		// A map without an enemy base has nobody to tell.
		return;
	}
	if (Statement.Kind == EWorldBuilderStatementKind::SetEnemyIncome)
	{
		Enemy->SetIncomePercent(Statement.Percent);
		return;
	}
	if (Statement.Kind == EWorldBuilderStatementKind::SetEnemyArmyLimit)
	{
		Enemy->SetArmyLimit(Statement.Number);
		return;
	}
	Enemy->EndQuietTime();
}

void FWorldBuilderTriggerWorld::AddObjectiveTime(const int32 Objective, const float Seconds)
{
	TArray<FWorldBuilderObjectiveProgress>& Progress = M_Mission.M_Progress;
	const TArray<FWorldBuilderObjective>& Objectives = M_Mission.M_Document->Mission.Objectives;
	if (not Progress.IsValidIndex(Objective) || not Objectives[Objective].GetCountsTime())
	{
		return;
	}
	const int32 Left = Progress[Objective].Left;
	if (Left != FWorldBuilderObjectiveProgress::Done && Left != FWorldBuilderObjectiveProgress::Lost)
	{
		Progress[Objective].Seconds -= Seconds;
	}
}

void FWorldBuilderTriggerWorld::FinishObjective(const int32 Objective, const bool bIsDone)
{
	TArray<FWorldBuilderObjectiveProgress>& Progress = M_Mission.M_Progress;
	if (not Progress.IsValidIndex(Objective))
	{
		return;
	}
	int32& Left = Progress[Objective].Left;
	const bool bIsOver = Left == FWorldBuilderObjectiveProgress::Done || Left == FWorldBuilderObjectiveProgress::Lost;
	if (bIsOver)
	{
		return;
	}
	const bool bIsSeen = Left != FWorldBuilderObjectiveProgress::Waiting;
	Left = bIsDone ? FWorldBuilderObjectiveProgress::Done : FWorldBuilderObjectiveProgress::Lost;
	if (bIsSeen)
	{
		M_Mission.ShowObjective(Objective);
	}
}

void FWorldBuilderTriggerWorld::RevealRegion(const FWorldBuilderStatement& Statement) const
{
	const FWorldBuilderPoint* const Region = M_Mission.M_Document->Mission.FindRegion(Statement.PointKey);
	if (not Region || not IsValid(M_Mission.M_Terrain))
	{
		return;
	}
	for (const uint8 Player : ListPeople(EWorldBuilderTriggerSide::Players))
	{
		WorldBuilderTriggerEffects::RevealRegion(*M_Mission.GetWorld(), *M_Mission.M_Terrain, *Region, Statement.Seconds, Player);
	}
}

void FWorldBuilderTriggerWorld::ChangeResource(const FWorldBuilderStatement& Statement, const bool bGives) const
{
	const int32 Amount = bGives ? Statement.Amount : -Statement.Amount;
	for (const uint8 Player : ListPeople(Statement.Side))
	{
		WorldBuilderTriggerEffects::ChangeResource(M_Mission, Statement.Resource, Amount, Player);
	}
}

void FWorldBuilderTriggerWorld::Show(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement)
{
	const TArray<int32> Numbers = ListNumbers(Statement);
	const bool bIsRoute = Statement.Kind == EWorldBuilderStatementKind::ShowRoute;
	if (bIsRoute && Numbers.IsEmpty())
	{
		Report(FString::Printf(TEXT("force %d has no route to show"), Statement.TargetKey));
		return;
	}
	NoteRunning(Trigger, Action, Statement);
	if (not M_Mission.bM_IsCoop)
	{
		FWorldBuilderShownAction Shown;
		Shown.Trigger = Trigger;
		Shown.Action = Action;
		Shown.Numbers = Numbers;
		Shown.Words = M_Words;
		if (IsValid(M_Mission.M_Terrain))
		{
			WorldBuilderTriggerEffects::Show(*M_Mission.GetWorld(), *M_Mission.M_Terrain, M_Mission.M_Document->Mission,
			                                 WorldBuilderTriggerEffects::Fill(Statement, Shown), Shown);
		}
		return;
	}
	if (Action == INDEX_NONE)
	{
		// It stands in no list where the other PC could look it up; the numbers of the objectives say it already.
		return;
	}
	const TArray<FWorldBuilderTrigger>& Triggers = M_Mission.M_Document->Mission.Triggers;
	const FWorldBuilderStatement* const Listed = Triggers.IsValidIndex(Trigger) ? Triggers[Trigger].FindAction(Action) : nullptr;
	const TArray<float> Results = Listed ? WorldBuilderNumbers::ListResults(*Listed, Statement) : TArray<float>();
	M_ShownActions.Add(Trigger, Action, WorldBuilderTriggerEffects::GetStaysVisible(Statement.Kind),
	                   M_Mission.GetWorld()->GetTimeSeconds(), Numbers, M_Words, Results, WorldBuilderTriggerEffects::GetTopic(Statement));
}
