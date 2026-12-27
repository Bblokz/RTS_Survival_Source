// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack29MatchPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using WorldBuilderBranchTestParts::MakeBlock;
	using EField = EWorldBuilderField;
	using EGroup = EWorldBuilderGroupType;
	using EKind = EWorldBuilderStatementKind;
	using EVariable = EWorldBuilderVariableType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 29481;
	constexpr int32 TriggerId = 1;
	constexpr int32 FirstLine = 0;
	constexpr int32 OneSquad = 1;
	constexpr float LookSeconds = 0.5f;
	const FVector2D ArrivalPlace(-6000.0, 0.0);
	const FVector2D RouteEnd(6000.0, 0.0);
	const FName EnemySquad(TEXT("attack29_match_squad"));

	/** The mission with no engine level, using the editor's normal commands and undo history. */
	struct FBuilder
	{
		FBuilder()
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack 29"), TEXT("Tester"), WorldBuilderLimits::SmallMapComponents))
			  , Catalog(NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Catalog->Units.AddDefaulted_GetRef().Id = EnemySquad;
			Editor.Begin(*Document, *Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		}

		int32 AddForce(const EGroup Type) const
		{
			FWorldBuilderGroup Force;
			Force.Type = Type;
			Force.Position = ArrivalPlace;
			Force.bGoToPlayerBase = false;
			Force.Units = {{EnemySquad, OneSquad}};
			return Document->AddGroup(MoveTemp(Force));
		}

		int32 AddPoint(const TCHAR* const Name, const FVector2D& Position) const
		{
			FWorldBuilderPoint& Point = Document->Mission.Points.AddDefaulted_GetRef();
			Point.Key = Document->TakeKey();
			Point.Name = Name;
			Point.Position = Position;
			return Point.Key;
		}

		bool HasWarningForTrigger() const
		{
			return WorldBuilderTriggerCheck::Find(*Document, *Catalog).ContainsByPredicate([](const FWorldBuilderTriggerIssue& Issue)
			{
				return Issue.TriggerId == TriggerId;
			});
		}

		TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderCatalog* Catalog;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	/** The runner's observations and the actions that it actually reaches. */
	class FRecordedWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		TArray<FWorldBuilderStatement> Actions;

		virtual int32 CountUnitsIn(const int32, const EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(const int32) const override { return 0; }
		virtual int32 CountLiving(const int32) const override { return 0; }
		virtual int32 GetObjectiveLeft(const int32) const override { return FWorldBuilderObjectiveProgress::Waiting; }
		virtual int32 GetResource(const EWorldBuilderTriggerResource, const EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(const uint8) const override { return false; }
		virtual void Report(const FString&) override {}

		virtual int32 Execute(const int32, const int32, const FWorldBuilderStatement& Action) override
		{
			Actions.Add(Action);
			return INDEX_NONE;
		}
	};

	FWorldBuilderTrigger MakeAtStart(const TArray<FWorldBuilderStatement>& Actions)
	{
		return MakeTrigger(TriggerId, {MakeStatement(EKind::MatchStarts)}, Actions);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29MatchGuestCameraHoldFormulaTest,
	"RTS.WorldBuilder.Attack29.MatchGuestCameraHoldFormula", WorldBuilderAttack29MatchPrivate::Flags)

bool FWorldBuilderAttack29MatchGuestCameraHoldFormulaTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29MatchPrivate;
	constexpr int32 DurationId = 1;
	constexpr int32 FormulaSeconds = 12;
	constexpr int32 ActionsExpected = 1;
	FWorldBuilderStatement Hold = MakeStatement(EKind::HoldCamera);
	const FWorldBuilderNumberStep Formula = {EField::Seconds, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberInVariable, DurationId)};
	if (not TestTrue(TEXT("The camera hold accepts a duration from a variable"),
	                 WorldBuilderNumbers::Add(Hold, EField::Seconds, Formula) != INDEX_NONE))
	{
		return false;
	}
	FRecordedWorld World;
	FWorldBuilderTriggerRunner Runner({MakeAtStart({Hold})}, World, Seed, {{DurationId, TEXT("Camera seconds"), EVariable::Number, FormulaSeconds}});
	Runner.Advance(LookSeconds);
	if (not TestEqual(TEXT("The host runs the camera hold"), World.Actions.Num(), ActionsExpected))
	{
		return false;
	}
	const FWorldBuilderStatement& Played = World.Actions[FirstLine];
	TestEqual(TEXT("The host holds the camera for the duration in the variable"), Played.Seconds, static_cast<float>(FormulaSeconds));
	// This action has no coordinates. The host sends its calculated duration in Results.
	FWorldBuilderShownAction Shown;
	Shown.Results = WorldBuilderNumbers::ListResults(Hold, Played);
	const FWorldBuilderStatement Guest = WorldBuilderTriggerEffects::Fill(Hold, Shown);
	TestEqual(TEXT("The guest holds the camera for the same duration as the host"), Guest.Seconds, Played.Seconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29MatchPatrolRouteIsSelectableTest,
	"RTS.WorldBuilder.Attack29.MatchPatrolRouteIsSelectable", WorldBuilderAttack29MatchPrivate::Flags)

bool FWorldBuilderAttack29MatchPatrolRouteIsSelectableTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29MatchPrivate;
	FBuilder Builder;
	const int32 PatrolKey = Builder.AddForce(EGroup::Patrol);
	const int32 FirstStop = Builder.AddPoint(TEXT("Gate"), ArrivalPlace);
	const int32 SecondStop = Builder.AddPoint(TEXT("Pass"), RouteEnd);
	Builder.Editor.SelectGroup(PatrolKey);
	Builder.Editor.AddStopAtPoint(FirstStop);
	Builder.Editor.AddStopAtPoint(SecondStop);
	const FWorldBuilderStatement Route = MakeStatement(EKind::ShowRoute, PatrolKey);
	const FWorldBuilderStatementInfo& Info = WorldBuilderStatements::Get(Route.Kind);
	if (not TestFalse(TEXT("Show a route has a field for choosing the force"), Info.Fields.IsEmpty()))
	{
		return false;
	}
	const TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*Builder.Document, *Builder.Catalog,
	                                                                                   Info.Fields[FirstLine].Field);
	TestTrue(TEXT("Show a route offers a patrol that has a route to show"), Choices.ContainsByPredicate([PatrolKey](const auto& Choice)
	{
		return Choice.Key == PatrolKey;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29MatchRouteWarningFollowsEndpointEditTest,
	"RTS.WorldBuilder.Attack29.MatchRouteWarningFollowsEndpointEdit", WorldBuilderAttack29MatchPrivate::Flags)

bool FWorldBuilderAttack29MatchRouteWarningFollowsEndpointEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29MatchPrivate;
	FBuilder Builder;
	const int32 WaveKey = Builder.AddForce(EGroup::AttackWave);
	const int32 StartPoint = Builder.AddPoint(TEXT("Gate"), ArrivalPlace);
	const int32 EndPoint = Builder.AddPoint(TEXT("Pass"), RouteEnd);
	Builder.Editor.SelectGroup(WaveKey);
	Builder.Editor.SetPlace(INDEX_NONE, StartPoint);
	Builder.Editor.AddStopAtPoint(EndPoint);
	Builder.Document->Mission.Triggers = {MakeAtStart({MakeStatement(EKind::ShowRoute, WaveKey)})};
	TestFalse(TEXT("The route from the gate to the pass has nothing to warn about"), Builder.HasWarningForTrigger());
	Builder.Editor.SetPlace(FirstLine, StartPoint);
	TestTrue(TEXT("The check warns when the route ends where it begins and cannot draw a line"), Builder.HasWarningForTrigger());
	FWorldBuilderTerrainData Terrain;
	TestNotNull(TEXT("Undo takes back the change of endpoint"), Builder.History.Undo(*Builder.Document, Terrain));
	TestFalse(TEXT("Undo restores a drawable route and clears the warning"), Builder.HasWarningForTrigger());
	return true;
}

#endif
