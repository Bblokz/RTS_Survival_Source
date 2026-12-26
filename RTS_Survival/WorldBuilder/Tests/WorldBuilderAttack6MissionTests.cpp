// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 6: everything together. Random missions with every kind of event, condition and action, with calculated numbers, loops,
// waits, variables, units that come later and an objective, in a match that keeps the books of what the runner has to remember.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack6MissionPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using EPart = EWorldBuilderTriggerPart;
	using FProgress = FWorldBuilderObjectiveProgress;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 RunnerSeed = 1945;
	constexpr int32 Missions = 25;
	constexpr int32 Looks = 400;
	constexpr float LookSeconds = 0.5f;
	// Triggers that wake each other can do very much; a match stops here, so that the test stays fast.
	constexpr int32 MostActions = 20000;
	const FName UnitId(TEXT("test_unit"));
	// The triggers have the numbers from 1; the last one decides an objective.
	constexpr int32 PlainTriggers = 6;
	constexpr int32 ObjectiveCount = 3;

	/** @return Any value of an enumeration that ends with Count. */
	template <typename TEnum>
	TEnum PickAny(const FRandomStream& Random)
	{
		return static_cast<TEnum>(Random.RandRange(0, static_cast<int32>(TEnum::Count) - 1));
	}

	// ----------------------------------------------------------------------------------------------------------- Match

	/** A match in which things happen at random, but the same things at the same look, whatever keys the map has. */
	class FBusyWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		TArray<FString> Trace;
		TArray<FString> Faults;
		TSet<int32> Held;
		TArray<int32> ObjectivesLeft;
		// Nothing new happens any more.
		bool bIsQuiet = false;

		explicit FBusyWorld(const int32 Seed)
			: M_Seed(Seed)
		{
		}

		void BeginLook()
		{
			++M_Look;
			M_Moment += bIsQuiet ? 0 : 1;
		}

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return Pick(1, 3); }
		virtual int32 CountArrivals(int32) const override { return M_Moment / 9; }
		virtual int32 CountLiving(int32) const override { return Pick(2, 3); }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return Pick(3, 5) * 100; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Hard; }
		virtual bool GetIsBaseAttacked(uint8) const override { return Pick(4, 4) == 0; }
		virtual int32 CountMatching(int32, const FWorldBuilderPlace&) const override { return Pick(5, 4); }
		virtual bool GetDoesFit(int32, const FWorldBuilderPlace&) const override { return Pick(6, 2) == 0; }
		virtual int32 CountUnitsOf(EWorldBuilderTriggerSide) const override { return Pick(7, 4); }
		virtual int32 CountUnitsOfKind(EWorldBuilderTriggerSide, FName) const override { return Pick(8, 4); }
		virtual int32 CountDugOut(int32, EWorldBuilderTriggerSide) const override { return M_Moment / 11; }
		virtual int32 CountCaptures(int32, EWorldBuilderTriggerSide) const override { return M_Moment / 13; }
		virtual TOptional<FString> GetNameOf(int32) const override { return FString(TEXT("Tiger")); }
		virtual void SetWords(const TArray<FString>& NewWords) override { M_Words = NewWords; }
		virtual int32 HoldMade(int32) override { return Hold(); }
		virtual void Report(const FString&) override {}

		virtual int32 GetObjectiveLeft(const int32 Objective) const override
		{
			return ObjectivesLeft.IsValidIndex(Objective) ? ObjectivesLeft[Objective] : FProgress::Waiting;
		}

		virtual TArray<int32> HoldMatching(int32, const FWorldBuilderPlace&) override
		{
			TArray<int32> Units;
			for (int32 Left = Pick(9, 4); Left > 0; --Left)
			{
				Units.Add(Hold());
			}
			return Units;
		}

		virtual TArray<int32> ListHappened(const FWorldBuilderStatement& Event, const bool bNotes) override
		{
			TArray<int32> Numbers;
			const int32 Chance = Pick(100 + static_cast<int32>(Event.Kind), 12);
			for (int32 Left = bIsQuiet || Chance > 2 ? 0 : Chance; Left > 0; --Left)
			{
				Numbers.Add(bNotes ? Hold() : INDEX_NONE);
			}
			return Numbers;
		}

		virtual int32 NoteCause(const FWorldBuilderStatement& Event, const int32 Known) override
		{
			if (Known != INDEX_NONE)
			{
				CheckHeld(Known, TEXT("a known cause"));
				return Known;
			}
			constexpr bool bIsPlace = true;
			const int32 Cause = WorldBuilderFields::Cause;
			const bool bGives = WorldBuilderEventValues::GetGives(Event.Kind, Cause, bIsPlace)
				|| WorldBuilderEventValues::GetGives(Event.Kind, Cause, not bIsPlace);
			return bGives ? Hold() : INDEX_NONE;
		}

		virtual EWorldBuilderUnitsState GetStateOf(const int32 Units) const override
		{
			constexpr int32 LooksUntilReady = 4;
			const FUnits* const Known = M_Units.Find(Units);
			if (not Known || Known->bIsNobody)
			{
				return EWorldBuilderUnitsState::Nobody;
			}
			return M_Look - Known->Look < LooksUntilReady ? EWorldBuilderUnitsState::Coming : EWorldBuilderUnitsState::Ready;
		}

		virtual void ForgetCause(const int32 Cause) override
		{
			if (Held.Remove(Cause) == 0)
			{
				Faults.Add(FString::Printf(TEXT("look %d: forgets the units %d, which nobody holds (any more)"), M_Look, Cause));
			}
		}

		virtual int32 GetAttackerOf(const int32 Cause) const override { return Cause % 2 == 0 ? Cause - AttackerStep : INDEX_NONE; }

		virtual int32 Execute(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement) override
		{
			CheckKeys(Trigger, Action, Statement);
			AddTrace(Trigger, Action, Statement);
			ChangeObjective(Statement);
			if (Statement.Kind == EKind::SetUnitVariable || Statement.Kind == EKind::SetPointVariable)
			{
				return Hold();
			}
			if (not WorldBuilderStatements::GetBringsUnits(Statement.Kind) || Pick(10, 4) == 0)
			{
				return INDEX_NONE;
			}
			M_Brought.Add(--M_LastNumber);
			return M_LastNumber;
		}

	private:
		struct FUnits
		{
			int32 Look = 0;
			bool bIsNobody = false;
		};

		// The number of who attacked a unit is that of the unit less this.
		static constexpr int32 AttackerStep = 10000000;

		/** @return What the match answers to a question at this moment, from 0. */
		int32 Pick(const int32 Question, const int32 Choices) const
		{
			const uint32 Mixed = HashCombine(HashCombine(GetTypeHash(M_Moment), GetTypeHash(Question)), GetTypeHash(M_Seed));
			return static_cast<int32>(Mixed % static_cast<uint32>(Choices));
		}

		int32 Hold()
		{
			Held.Add(--M_LastNumber);
			FUnits& Units = M_Units.Add(M_LastNumber);
			Units.Look = M_Look;
			Units.bIsNobody = Pick(11, 6) == 0;
			return M_LastNumber;
		}

		void CheckHeld(const int32 Number, const TCHAR* const What)
		{
			const int32 Unit = Number < -AttackerStep ? Number + AttackerStep : Number;
			if (not Held.Contains(Unit) && not M_Brought.Contains(Unit))
			{
				Faults.Add(FString::Printf(TEXT("look %d: %s names the units %d, which the match has forgotten"), M_Look, What, Number));
			}
		}

		/** Whatever an action names has to be of the map or a number that the match has given out. */
		void CheckKeys(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement)
		{
			const FString What = FString::Printf(TEXT("trigger %d action %d (kind %d)"), Trigger, Action, static_cast<int32>(Statement.Kind));
			FWorldBuilderStatement Copy = Statement;
			WorldBuilderStatements::ForEachKey(Copy, [this, &What](const EField Field, const int32& Key)
			{
				if (WorldBuilderFields::GetIsElse(Field) || not WorldBuilderFields::GetCanBeOfMatch(Field))
				{
					return;
				}
				if (Key < INDEX_NONE)
				{
					CheckHeld(Key, *What);
				}
				if (Key == INDEX_NONE || WorldBuilderFields::GetIsOfMatch(Field, Key))
				{
					Faults.Add(FString::Printf(TEXT("look %d: %s runs with the value %d in field %d, which is no thing"), M_Look, *What, Key,
					                           static_cast<int32>(Field)));
				}
			});
		}

		void AddTrace(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement)
		{
			const int32 Kind = static_cast<int32>(Statement.Kind);
			FString Line = FString::Printf(TEXT("look %d: trigger %d action %d kind %d"), M_Look, Trigger, Action, Kind);
			WorldBuilderStatements::ForEachField(Statement, [&Line, &Statement](const FWorldBuilderFieldInfo& Info)
			{
				const bool bIsNumber = WorldBuilderFields::GetType(Info.Field) == EWorldBuilderFieldType::Number;
				Line += bIsNumber ? FString::Printf(TEXT(" %.2f"), Statement.GetNumber(Info.Field)) : FString();
			});
			Trace.Add(Line + TEXT(" ") + WorldBuilderVariableTexts::Fill(Statement.Text, M_Words));
		}

		void ChangeObjective(const FWorldBuilderStatement& Statement)
		{
			if (not ObjectivesLeft.IsValidIndex(Statement.Objective))
			{
				return;
			}
			int32& Left = ObjectivesLeft[Statement.Objective];
			if (Statement.Kind == EKind::StartObjective && Left == FProgress::Waiting)
			{
				Left = 1;
			}
			const bool bIsOpen = Left > FProgress::Done;
			if (bIsOpen && Statement.Kind == EKind::CompleteObjective)
			{
				Left = FProgress::Done;
			}
			if (bIsOpen && Statement.Kind == EKind::FailObjective)
			{
				Left = FProgress::Lost;
			}
		}

		int32 M_Seed = 0;
		int32 M_Look = 0;
		int32 M_Moment = 0;
		int32 M_LastNumber = -100;
		TArray<FString> M_Words;
		TSet<int32> M_Brought;
		TMap<int32, FUnits> M_Units;
	};
}

namespace WorldBuilderAttack6MissionPrivate
{
	// --------------------------------------------------------------------------------------------------------- Mission

	/** Makes one random mission that the editor could have made too. */
	class FMissionMaker
	{
	public:
		explicit FMissionMaker(const int32 Seed)
			: M_Random(Seed)
		{
		}

		TSharedRef<FWorldBuilderDocument> Make()
		{
			const TSharedRef<FWorldBuilderDocument> Document =
				FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
			Document->Header.Type = EWorldBuilderMapType::Mission;
			AddThings(*Document);
			for (int32 Id = 1; Id <= PlainTriggers; ++Id)
			{
				Document->Mission.Triggers.Add(MakePlainTrigger(Id));
			}
			Document->Mission.Triggers.Add(MakeTriggerOfObjective(PlainTriggers + 1));
			return Document;
		}

	private:
		bool GetIsOneIn(const int32 Times) { return M_Random.RandRange(1, Times) == 1; }
		int32 PickOne(const TArray<int32>& Keys) { return Keys.IsEmpty() ? INDEX_NONE : Keys[M_Random.RandRange(0, Keys.Num() - 1)]; }

		void AddThings(FWorldBuilderDocument& Document)
		{
			for (int32 Index = 0; Index < 3; ++Index)
			{
				FWorldBuilderPoint& Point = Document.Mission.Points.AddDefaulted_GetRef();
				Point.Key = Document.TakeKey();
				Point.Name = FString::Printf(TEXT("Place %d"), Index + 1);
				Point.Position = FVector2D(Index * 3000.0, 0.0);
				Point.Shape = Index == 0 ? EWorldBuilderRegionShape::None : EWorldBuilderRegionShape::Circle;
				Point.HalfSize = Index == 0 ? FVector2D::ZeroVector : FVector2D(1000.0, 1000.0);
				M_Places.Add(Point.Key);
				M_Regions.Append(Index == 0 ? TArray<int32>() : TArray<int32>({Point.Key}));
			}
			using EGroup = EWorldBuilderGroupType;
			for (const EGroup Type : {EGroup::AttackWave, EGroup::Guard, EGroup::Own})
			{
				FWorldBuilderGroup Force;
				Force.Type = Type;
				Force.Units.Add({UnitId, 2});
				M_Forces.Add(Document.AddGroup(Force));
			}
			for (int32 Index = 0; Index < ObjectiveCount; ++Index)
			{
				FWorldBuilderObjective& Objective = Document.Mission.Objectives.AddDefaulted_GetRef();
				Objective.Title = FString::Printf(TEXT("Task %d"), Index + 1);
				Objective.Kind = Index == ObjectiveCount - 1 ? EWorldBuilderObjectiveKind::ByTrigger : EWorldBuilderObjectiveKind::Survive;
				Objective.Minutes = Objective.GetHasTime() ? 5.f : 0.f;
			}
			AddVariables(Document.Mission.Variables);
		}

		/** Two variables of each type. */
		void AddVariables(TArray<FWorldBuilderVariable>& Variables)
		{
			constexpr int32 Types = static_cast<int32>(EWorldBuilderVariableType::Count);
			for (int32 Index = 0; Index < Types * 2; ++Index)
			{
				FWorldBuilderVariable& Variable = Variables.AddDefaulted_GetRef();
				Variable.Id = Index + 1;
				Variable.Name = FString::Printf(TEXT("Value %d"), Index + 1);
				Variable.Type = static_cast<EWorldBuilderVariableType>(Index % Types);
			}
			M_Variables = Variables;
		}

		int32 PickVariable(const EField Field)
		{
			TArray<int32> Ids;
			for (const FWorldBuilderVariable& Variable : M_Variables)
			{
				if (WorldBuilderVariables::GetFits(Field, Variable.Type))
				{
					Ids.Add(Variable.Id);
				}
			}
			return PickOne(Ids);
		}

		/** @return Something that only the match knows, for a field that can name that. */
		int32 PickValueOfMatch(const EField Field)
		{
			TArray<int32> Keys = {WorldBuilderFields::Cause, WorldBuilderFields::Attacker, WorldBuilderFields::Picked};
			for (int32 Made = 1; Made <= M_LastMade; ++Made)
			{
				Keys.Add(WorldBuilderFields::GetKeyOfMade(Made));
			}
			for (const FWorldBuilderVariable& Variable : M_Variables)
			{
				if (WorldBuilderVariables::GetGives(Field, Variable.Type))
				{
					Keys.Add(WorldBuilderFields::GetKeyOfVariable(Variable.Id));
				}
			}
			if (WorldBuilderFields::GetIsAttackers(Field))
			{
				Keys.Add(WorldBuilderFields::JustCreated);
			}
			return PickOne(Keys);
		}

		int32 PickKey(const EKind Kind, const EField Field)
		{
			if (WorldBuilderFields::GetIsVariable(Field))
			{
				return PickVariable(Field);
			}
			if (Field == EField::Objective)
			{
				return M_Random.RandRange(0, ObjectiveCount - 1);
			}
			if (Field == EField::Trigger)
			{
				return M_Random.RandRange(1, PlainTriggers);
			}
			if (WorldBuilderFields::GetIsRegion(Field))
			{
				return PickOne(M_Regions);
			}
			if (WorldBuilderStatements::Get(Kind).GetCanNameCause(Field) && GetIsOneIn(2))
			{
				return PickValueOfMatch(Field);
			}
			return PickOne(WorldBuilderFields::GetIsPlace(Field) ? M_Places : M_Forces);
		}

		void FillNumber(FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info)
		{
			constexpr int32 Steps = 4;
			const float Least = FMath::Max(Info.Min, -2.f * Info.Step);
			const float Near = Least + Info.Step * static_cast<float>(M_Random.RandRange(0, Steps));
			const float Anywhere = static_cast<float>(M_Random.FRandRange(Info.Min, Info.Max));
			const bool bIsTime = Info.Field == EField::Seconds || Info.Field == EField::Minutes;
			Statement.SetNumber(Info.Field, FMath::Min(bIsTime || not GetIsOneIn(3) ? Near : Anywhere, Info.Max));
		}

		void FillField(FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info)
		{
			switch (WorldBuilderFields::GetType(Info.Field))
			{
			case EWorldBuilderFieldType::Number:
				FillNumber(Statement, Info);
				break;
			case EWorldBuilderFieldType::Key:
				Statement.SetKey(Info.Field, PickKey(Statement.Kind, Info.Field));
				break;
			case EWorldBuilderFieldType::Choice:
				Statement.SetChoice(Info.Field, static_cast<uint8>(M_Random.RandRange(0, WorldBuilderFields::GetChoiceCount(Info.Field) - 1)));
				break;
			case EWorldBuilderFieldType::Text:
				Statement.EditText(Info.Field) = Info.Field == EField::Text
					? TEXT("Now ") + WorldBuilderVariableTexts::MakeMark(PickOne(ListNamed())) : FString(TEXT("Later"));
				break;
			case EWorldBuilderFieldType::Unit:
				Statement.EditUnit(Info.Field) = UnitId;
				break;
			default:
				break;
			}
		}

		/** @return The variables that a text can show: a place has no name to write. */
		TArray<int32> ListNamed() const
		{
			TArray<int32> Ids;
			for (const FWorldBuilderVariable& Variable : M_Variables)
			{
				Ids.Append(Variable.Type == EWorldBuilderVariableType::Point ? TArray<int32>() : TArray<int32>({Variable.Id}));
			}
			return Ids;
		}

		/** Fills every field that the statement has; the choices among them decide which others it has. */
		void FillFields(FWorldBuilderStatement& Statement)
		{
			constexpr int32 Passes = 2;
			for (int32 Pass = 0; Pass < Passes; ++Pass)
			{
				TArray<FWorldBuilderFieldInfo> Fields;
				WorldBuilderStatements::ForEachField(Statement, [&Fields](const FWorldBuilderFieldInfo& Info) { Fields.Add(Info); });
				for (const FWorldBuilderFieldInfo& Info : Fields)
				{
					FillField(Statement, Info);
				}
			}
		}

		void AddCalculatedNumbers(FWorldBuilderStatement& Statement)
		{
			TArray<EField> Fields;
			WorldBuilderStatements::ForEachField(Statement, [&Fields, &Statement](const FWorldBuilderFieldInfo& Info)
			{
				if (WorldBuilderNumbers::GetCanCalculate(Statement.Kind, Info.Field))
				{
					Fields.Add(Info.Field);
				}
			});
			for (const EField Field : Fields)
			{
				for (int32 Left = GetIsOneIn(4) ? M_Random.RandRange(1, 3) : 0; Left > 0; --Left)
				{
					FWorldBuilderNumberStep Step;
					Step.Field = Field;
					Step.Operation = PickAny<EWorldBuilderOperation>(M_Random);
					Step.Source = WorldBuilderStatements::Make(PickKind(FWorldBuilderTrigger(), ERole::Number, EPart::Main));
					FillFields(Step.Source);
					(void)WorldBuilderNumbers::Add(Statement, Field, Step);
				}
			}
		}

		FWorldBuilderStatement MakeRandom(const EKind Kind)
		{
			const ERole Role = WorldBuilderStatements::Get(Kind).Role;
			FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Kind);
			if (WorldBuilderStatements::GetHasPlace(Kind) && GetIsOneIn(3))
			{
				Statement.Place.Kind = PickAny<EWorldBuilderPlaceKind>(M_Random);
			}
			FillFields(Statement);
			AddCalculatedNumbers(Statement);
			Statement.bIsEnabled = not GetIsOneIn(12);
			Statement.bIsNegated = Role == ERole::Condition && GetIsOneIn(4);
			if (Role == ERole::Action && WorldBuilderStatements::GetBringsUnits(Kind))
			{
				Statement.EventId = ++M_LastMade;
			}
			WorldBuilderStatements::KeepWithinLimits(Statement);
			return Statement;
		}

		/** @return A kind that may stand there. Marks of blocks, films and questions about events of the trigger are left out. */
		EKind PickKind(const FWorldBuilderTrigger& Trigger, const ERole Role, const EPart Part)
		{
			static const TArray<EKind> OfRunner = {EKind::SetVariable, EKind::ChangeVariable, EKind::SetSwitchVariable, EKind::SetTextVariable,
				EKind::SetPointVariable, EKind::SetUnitVariable, EKind::ForgetVariable, EKind::StartTimer, EKind::ControlTimer, EKind::RunTrigger,
				EKind::TurnTriggerOn, EKind::TurnTriggerOff, EKind::Wait, EKind::CreateUnits, EKind::PromoteTarget, EKind::OrderAttack,
				EKind::ShowMessage, EKind::ShowTimer};
			TArray<EKind> Kinds;
			for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
			{
				const bool bIsLeftOut = WorldBuilderBlocks::GetIsMark(Info.Kind) || Info.Kind == EKind::LeaveLoop || Info.Kind == EKind::NextRound
					|| Info.FindField(EField::Event) || Info.FindField(EField::Film);
				const bool bIsAllowed = Role == ERole::Number || WorldBuilderObjectiveTriggers::GetIsAllowed(Trigger, Part, Info.Kind);
				if (Info.Role == Role && not bIsLeftOut && bIsAllowed)
				{
					Kinds.Add(Info.Kind);
				}
			}
			const EKind Usual = OfRunner[M_Random.RandRange(0, OfRunner.Num() - 1)];
			const bool bIsUsual = Role == ERole::Action && Kinds.Contains(Usual) && GetIsOneIn(2);
			return bIsUsual ? Usual : Kinds[M_Random.RandRange(0, Kinds.Num() - 1)];
		}

		FStatements MakeList(const FWorldBuilderTrigger& Trigger, const ERole Role, const EPart Part, const int32 Count)
		{
			FStatements Lines;
			for (int32 Left = Count; Left > 0; --Left)
			{
				Lines.Add(MakeRandom(PickKind(Trigger, Role, Part)));
			}
			return Lines;
		}

		/** @return A block with something in it. A loop whose end nobody knows waits in each round. */
		FStatements MakeRandomBlock(const FWorldBuilderTrigger& Trigger, const EPart Part, const int32 Depth, const bool bIsInLoop)
		{
			const EKind Openers[] = {EKind::IfBlock, EKind::WaitUntil, EKind::RepeatTimes, EKind::RepeatWhile, EKind::RepeatForever,
				EKind::RepeatForUnits};
			const EKind Kind = Openers[M_Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Openers)) - 1)];
			const FStatements Conditions = WorldBuilderBlocks::GetHasConditions(Kind)
				? MakeList(Trigger, ERole::Condition, Part, M_Random.RandRange(1, 2)) : FStatements();
			FWorldBuilderStatement Opener = MakeRandom(Kind);
			// A wait for conditions that nobody fulfils would keep the trigger from ever running again.
			Opener.Seconds = Kind == EKind::WaitUntil ? 3.f : Opener.Seconds;
			Opener.Number = Kind == EKind::RepeatTimes ? FMath::Min(Opener.Number, 5) : Opener.Number;
			if (Kind == EKind::WaitUntil)
			{
				Opener.Numbers.Reset();
				return MakeBlock(Opener, {}, Conditions);
			}
			if (Kind == EKind::IfBlock)
			{
				const FStatements Then = MakeActions(Trigger, Part, Depth + 1, bIsInLoop);
				const FStatements Else = MakeActions(Trigger, Part, Depth + 1, bIsInLoop);
				FStatements Branch = MakeBranch(Conditions, Then, Else);
				Branch[0] = Opener;
				return Branch;
			}
			constexpr bool bIsLoop = true;
			FStatements Body = MakeActions(Trigger, Part, Depth + 1, bIsLoop);
			Body.Insert(MakeWait(1.f), 0);
			return MakeBlock(Opener, Body, Conditions);
		}

		FStatements MakeActions(const FWorldBuilderTrigger& Trigger, const EPart Part, const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostDepth = 2;
			constexpr int32 MostLines = 5;
			FStatements Lines;
			for (int32 Left = M_Random.RandRange(1, MostLines); Left > 0; --Left)
			{
				if (Depth < MostDepth && GetIsOneIn(4))
				{
					Lines.Append(MakeRandomBlock(Trigger, Part, Depth, bIsInLoop));
					continue;
				}
				if (bIsInLoop && GetIsOneIn(8))
				{
					Lines.Add(WorldBuilderStatements::Make(GetIsOneIn(2) ? EKind::LeaveLoop : EKind::NextRound));
					continue;
				}
				Lines.Add(MakeRandom(PickKind(Trigger, ERole::Action, Part)));
			}
			return Lines;
		}

		/** @return Actions that fit in one trigger. */
		FStatements MakeFittingActions(const FWorldBuilderTrigger& Trigger, const EPart Part)
		{
			constexpr bool bIsInLoop = false;
			FStatements Lines;
			do
			{
				M_LastMade = 0;
				Lines = MakeActions(Trigger, Part, 0, bIsInLoop);
			}
			while (Lines.Num() > WorldBuilderTriggerLimits::MaxActions);
			return Lines;
		}

		FWorldBuilderTrigger MakePlainTrigger(const int32 Id)
		{
			constexpr int32 MostRuns = 3;
			FWorldBuilderTrigger Trigger = MakeTrigger(Id, {}, {});
			Trigger.bIsEnabled = not GetIsOneIn(10);
			Trigger.bIsInitiallyOn = not GetIsOneIn(4);
			// 0 for as often as it happens.
			Trigger.MaxRuns = GetIsOneIn(2) ? WorldBuilderTriggerLimits::NoMaxRuns : M_Random.RandRange(1, MostRuns);
			Trigger.PauseSeconds = static_cast<float>(M_Random.RandRange(1, 15));
			Trigger.bNeedsAllConditions = GetIsOneIn(2);
			M_LastMade = 0;
			Trigger.Events = MakeList(Trigger, ERole::Event, EPart::Main, M_Random.RandRange(1, 3));
			Trigger.Conditions = MakeList(Trigger, ERole::Condition, EPart::Main, M_Random.RandRange(0, 1));
			Trigger.Actions = MakeFittingActions(Trigger, EPart::Main);
			return Trigger;
		}

		FWorldBuilderTrigger MakeTriggerOfObjective(const int32 Id)
		{
			FWorldBuilderTrigger Trigger = MakeTrigger(Id, {}, {});
			Trigger.bIsForObjective = true;
			Trigger.Objective = ObjectiveCount - 1;
			for (const EPart Part : {EPart::Main, EPart::Complete, EPart::Fail})
			{
				M_LastMade = 0;
				Trigger.GetStatements(ERole::Condition, Part) = MakeList(Trigger, ERole::Condition, Part, Part == EPart::Main ? 0 : 2);
				// The objective stays open during the wait, so meanwhile the other end or another trigger can decide it.
				FStatements Actions = {MakeWait(1.f)};
				if (Part != EPart::Main)
				{
					Actions.Add(WorldBuilderStatements::Make(WorldBuilderObjectiveTriggers::GetDecidingAction(Part)));
				}
				Trigger.GetStatements(ERole::Action, Part) = Actions;
			}
			return Trigger;
		}

		FRandomStream M_Random;
		TArray<int32> M_Places;
		TArray<int32> M_Regions;
		TArray<int32> M_Forces;
		TArray<FWorldBuilderVariable> M_Variables;
		// The last number of an action of this trigger that brings units.
		int32 M_LastMade = 0;
	};
}

namespace WorldBuilderAttack6MissionPrivate
{
	// ------------------------------------------------------------------------------------------------------------ Play

	/** What a match has done with a mission, and which rules it broke. */
	struct FPlayed
	{
		TArray<FString> Trace;
		TArray<FString> Faults;
		TArray<int32> Runs;
		// Whether everything came to rest in the end, so that the books could be closed.
		bool bIsClosed = false;
	};

	/** @return Whether only its pause and its events decide when the trigger runs, and it counts nothing that happened before. */
	bool GetKeepsPause(const FWorldBuilderTrigger& Trigger)
	{
		return not Trigger.bIsForObjective && not Trigger.Events.ContainsByPredicate([](const FWorldBuilderStatement& Event)
		{
			switch (Event.Kind)
			{
			case EKind::EveryMinutes:
			case EKind::TimerEnds:
			case EKind::TriggerRan:
			case EKind::TargetDestroyed:
			case EKind::ObjectiveCompleted:
			case EKind::ObjectiveFailed:
			case EKind::AnyLost:
			case EKind::AnyEnters:
			case EKind::AnyLeaves:
			case EKind::BuildingBuilt:
			case EKind::UnitTrained:
			case EKind::TechResearched:
			case EKind::Scavenged:
			case EKind::StrikeCalled: return true;
			default: return false;
			}
		});
	}

	/** @return Whether nothing in the mission can make this trigger run. */
	bool GetNeverRuns(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger)
	{
		const bool bIsWoken = Mission.Triggers.ContainsByPredicate([&Trigger](const FWorldBuilderTrigger& Other)
		{
			return Other.GetHasAction(EKind::RunTrigger, EField::Trigger, Trigger.Id)
				|| Other.GetHasAction(EKind::TurnTriggerOn, EField::Trigger, Trigger.Id);
		});
		return not Trigger.bIsEnabled || (not Trigger.bIsInitiallyOn && not bIsWoken);
	}

	/** Watches the rules of each trigger from one look to the next. */
	class FReferee
	{
	public:
		explicit FReferee(const FWorldBuilderMission& Mission)
			: M_Mission(Mission)
		{
			M_Runs.Init(0, Mission.Triggers.Num());
			M_LastRun.Init(-WorldBuilderTriggerLimits::MaxPauseSeconds, Mission.Triggers.Num());
		}

		void Look(const FWorldBuilderTriggerRunner& Runner, const double Seconds, TArray<FString>& Faults)
		{
			for (int32 Index = 0; Index < M_Runs.Num(); ++Index)
			{
				const FWorldBuilderTrigger& Trigger = M_Mission.Triggers[Index];
				const int32 Now = Runner.GetRuns(Index);
				const int32 New = Now - M_Runs[Index];
				M_Runs[Index] = Now;
				if (New == 0)
				{
					continue;
				}
				const FString What = FString::Printf(TEXT("after %.1f s trigger %d has run %d times"), Seconds, Index, Now);
				if (Trigger.GetIsThrough(Now - 1))
				{
					Faults.Add(FString::Printf(TEXT("%s, but at most %d are allowed"), *What, Trigger.MaxRuns));
				}
				if (GetNeverRuns(M_Mission, Trigger))
				{
					Faults.Add(What + TEXT(", although it is off and nothing turns it on or runs it"));
				}
				if (GetKeepsPause(Trigger) && (New > 1 || Seconds - M_LastRun[Index] < Trigger.PauseSeconds))
				{
					Faults.Add(FString::Printf(TEXT("%s, %d in this look, %.1f s after the run before, with a pause of %.1f s"), *What, New,
					                           Seconds - M_LastRun[Index], Trigger.PauseSeconds));
				}
				M_LastRun[Index] = Seconds;
			}
		}

	private:
		const FWorldBuilderMission& M_Mission;
		TArray<int32> M_Runs;
		TArray<double> M_LastRun;
	};

	bool GetIsAnyWaiting(const FWorldBuilderTriggerRunner& Runner, const int32 Triggers)
	{
		for (int32 Index = 0; Index < Triggers; ++Index)
		{
			for (const EPart Part : {EPart::Main, EPart::Complete, EPart::Fail})
			{
				if (Runner.GetIsWaiting(Index, Part))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** @return How many numbers the runner may still hold when no trigger waits: one for each variable, and one for each event about a loss. */
	int32 CountMayHold(const FWorldBuilderMission& Mission)
	{
		int32 Count = 0;
		for (const FWorldBuilderVariable& Variable : Mission.Variables)
		{
			Count += Variable.Type == EWorldBuilderVariableType::Point || Variable.Type == EWorldBuilderVariableType::Unit ? 1 : 0;
		}
		for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			for (const FWorldBuilderStatement& Event : Trigger.Events)
			{
				const bool bIsAboutLoss = Event.Kind == EKind::UnitsLeave || Event.Kind == EKind::TargetDestroyed
					|| Event.Kind == EKind::TargetWeakened;
				Count += bIsAboutLoss ? 1 : 0;
			}
		}
		return Count;
	}

	/** Lets the match go on without anything new, until no trigger waits any more, and then counts what is still remembered. */
	void CloseBooks(const FWorldBuilderMission& Mission, FWorldBuilderTriggerRunner& Runner, FBusyWorld& World, FPlayed& Played)
	{
		constexpr int32 MostLooks = 500;
		World.bIsQuiet = true;
		for (int32 Look = 0; Look < MostLooks && not Played.bIsClosed && World.Trace.Num() < MostActions * 2; ++Look)
		{
			World.BeginLook();
			Runner.Advance(LookSeconds);
			Played.bIsClosed = Look > 1 && not GetIsAnyWaiting(Runner, Mission.Triggers.Num());
		}
		const int32 MayHold = CountMayHold(Mission);
		if (Played.bIsClosed && World.Held.Num() > MayHold)
		{
			World.Faults.Add(FString::Printf(TEXT("no trigger waits any more, but the match still has to remember %d units or places; at most ")
			                                 TEXT("%d can be in variables and events"), World.Held.Num(), MayHold));
		}
	}

	FPlayed Play(const FWorldBuilderMission& Mission, const int32 Seed)
	{
		FBusyWorld World(Seed);
		for (int32 Index = 0; Index < Mission.Objectives.Num(); ++Index)
		{
			World.ObjectivesLeft.Add(WorldBuilderTriggers::GetIsObjectiveHeld(Mission, Index) ? FProgress::Waiting : 1);
		}
		FWorldBuilderTriggerRunner Runner(Mission.Triggers, World, RunnerSeed, Mission.Variables);
		FReferee Referee(Mission);
		FPlayed Played;
		for (int32 Look = 1; Look <= Looks && World.Trace.Num() < MostActions; ++Look)
		{
			World.BeginLook();
			Runner.Advance(LookSeconds);
			Referee.Look(Runner, Look * LookSeconds, World.Faults);
		}
		Played.Trace = World.Trace;
		for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
		{
			Played.Runs.Add(Runner.GetRuns(Index));
		}
		CloseBooks(Mission, Runner, World, Played);
		Played.Faults = World.Faults;
		return Played;
	}

	/** @return The first thing that differs between two matches, or nothing. */
	FString Compare(const FPlayed& One, const FPlayed& Other)
	{
		for (int32 Line = 0; Line < FMath::Max(One.Trace.Num(), Other.Trace.Num()); ++Line)
		{
			const FString Before = One.Trace.IsValidIndex(Line) ? One.Trace[Line] : FString(TEXT("nothing more"));
			const FString After = Other.Trace.IsValidIndex(Line) ? Other.Trace[Line] : FString(TEXT("nothing more"));
			if (not Before.Equals(After))
			{
				return FString::Printf(TEXT("first \"%s\", then \"%s\""), *Before, *After);
			}
		}
		return One.Runs == Other.Runs ? FString() : FString(TEXT("the numbers of runs"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6RandomRulesTest, "RTS.WorldBuilder.Attack6.RandomMissionsKeepTheRules",
	WorldBuilderAttack6MissionPrivate::Flags)

/**
 * No trigger runs more often than it may, while it is off or within its pause; no action gets a value that is unknown or forgotten; and
 * when everything has come to rest, the match does not have to remember units that nobody can ask for any more.
 */
bool FWorldBuilderAttack6RandomRulesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6MissionPrivate;
	constexpr int32 MostShown = 3;
	int32 Actions = 0;
	int32 Closed = 0;
	for (int32 Seed = 1; Seed <= Missions; ++Seed)
	{
		const TSharedRef<FWorldBuilderDocument> Map = FMissionMaker(Seed).Make();
		const FPlayed Played = Play(Map->Mission, Seed);
		Actions += Played.Trace.Num();
		Closed += Played.bIsClosed ? 1 : 0;
		for (int32 Index = 0; Index < FMath::Min(Played.Faults.Num(), MostShown); ++Index)
		{
			AddError(FString::Printf(TEXT("Random mission %d, fault %d of %d: %s"), Seed, Index + 1, Played.Faults.Num(), *Played.Faults[Index]));
		}
	}
	AddInfo(FString::Printf(TEXT("%d missions did %d actions; %d of them came to rest"), Missions, Actions, Closed));
	TestTrue(TEXT("The missions do something, and some of them come to rest"), Actions > Missions && Closed > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6RandomSavedTest, "RTS.WorldBuilder.Attack6.RandomMissionsPlayTheSameAfterSaving",
	WorldBuilderAttack6MissionPrivate::Flags)

/** A mission plays the same before it was saved, after it was opened again, and after it was saved and opened once more. */
bool FWorldBuilderAttack6RandomSavedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6MissionPrivate;
	for (int32 Seed = 1; Seed <= Missions; ++Seed)
	{
		const TSharedRef<FWorldBuilderDocument> Map = FMissionMaker(Seed).Make();
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Once = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
		const TSharedPtr<FWorldBuilderDocument> Twice = Once.IsValid() ? FWorldBuilderDocument::FromBytes(Once->ToBytes(), Error) : nullptr;
		if (not TestTrue(FString::Printf(TEXT("Random mission %d opens again; the game says: %s"), Seed, *Error.ToString()), Twice.IsValid()))
		{
			continue;
		}
		const FPlayed First = Play(Map->Mission, Seed);
		const FPlayed Opened = Play(Once->Mission, Seed);
		const FPlayed OpenedTwice = Play(Twice->Mission, Seed);
		const FString Changed = Compare(First, Opened);
		TestTrue(FString::Printf(TEXT("Random mission %d plays another way after it was saved and opened: %s"), Seed, *Changed), Changed.IsEmpty());
		const FString ChangedLater = Compare(Opened, OpenedTwice);
		TestTrue(FString::Printf(TEXT("Random mission %d plays another way after it was saved and opened again: %s"), Seed, *ChangedLater),
		         ChangedLater.IsEmpty());
	}
	return true;
}

#endif
