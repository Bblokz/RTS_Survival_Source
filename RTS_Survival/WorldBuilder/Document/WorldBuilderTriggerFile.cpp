// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerFile.h"

#include "WorldBuilderBlocks.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderNumbers.h"
#include "WorldBuilderStatementTable.h"
#include "WorldBuilderTextCut.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerFile"

namespace WorldBuilderTriggerFilePrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;

	constexpr uint8 FirstLayout = 1;
	// Triggers also have a maximum number of runs.
	constexpr uint8 NewestLayout = 2;
	constexpr int32 MaxTextBytes = 1024;
	constexpr int32 MaxKey = 100000000;

	/** Reads or writes the length of a list and fails the archive when a file claims an impossible one. */
	bool SerializeCount(FArchive& Archive, int32& Count, const int32 MaxCount)
	{
		Archive << Count;
		if (Archive.IsLoading() && (Archive.IsError() || Count < 0 || Count > MaxCount))
		{
			Archive.SetError();
			Count = 0;
			return false;
		}
		return not Archive.IsError();
	}

	/** The engine's own reader allocates whatever length a damaged file claims. */
	void SerializeText(FArchive& Archive, FString& Text, const int32 MaxLength)
	{
		TArray<uint8> Utf8;
		if (Archive.IsSaving())
		{
			const FTCHARToUTF8 Converted(*Text);
			Utf8.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
		}
		int32 Count = Utf8.Num();
		if (not SerializeCount(Archive, Count, MaxTextBytes))
		{
			return;
		}
		if (Archive.IsLoading() && Count > Archive.TotalSize() - Archive.Tell())
		{
			Archive.SetError();
			return;
		}
		Utf8.SetNumZeroed(Count);
		Archive.Serialize(Utf8.GetData(), Count);
		if (Archive.IsLoading())
		{
			Text = WorldBuilderTextCut::Left(WorldBuilderTextCut::MakeFromFile(Utf8), MaxLength);
		}
	}

	void SerializeId(FArchive& Archive, int32& Id)
	{
		Archive << Id;
		if (Id <= 0 || Id > WorldBuilderTriggerLimits::MaxId)
		{
			Archive.SetError();
		}
	}

	/** Something that is not on the map becomes empty later; here only the number itself must make sense. */
	void SerializeKey(FArchive& Archive, FWorldBuilderStatement& Statement, const EField Field)
	{
		int32 Key = Statement.GetKey(Field);
		Archive << Key;
		const bool bIsLost = Field == EField::SearchRegion && Key == WorldBuilderFields::LostRegion;
		const bool bIsOfVariable = WorldBuilderFields::GetIsOfVariable(Field, Key)
			&& WorldBuilderFields::GetVariableOf(Key) <= WorldBuilderTriggerLimits::MaxId;
		const bool bIsPossible = (Key >= 0 && Key <= MaxKey) || WorldBuilderFields::GetIsValue(Field, Key) || bIsOfVariable || bIsLost;
		Statement.SetKey(Field, bIsPossible ? Key : INDEX_NONE);
	}

	void SerializeUnit(FArchive& Archive, FName& Unit)
	{
		FString Text = Archive.IsSaving() ? Unit.ToString() : FString();
		SerializeText(Archive, Text, NAME_SIZE - 1);
		if (Archive.IsLoading())
		{
			// Names are never made from a file: the engine keeps every name forever.
			Unit = Archive.IsError() ? FName() : FName(*Text, FNAME_Find);
		}
	}

	void SerializeStatement(FArchive& Archive, FWorldBuilderStatement& Statement, EWorldBuilderStatementRole Role);

	/** A source is a statement again, but it has no calculated numbers itself: ReadFields refuses those. */
	void SerializeSteps(FArchive& Archive, TArray<FWorldBuilderNumberStep>& Steps)
	{
		constexpr int32 MostSteps = WorldBuilderNumbers::MaxSteps * static_cast<int32>(EField::Count);
		int32 Count = Steps.Num();
		SerializeCount(Archive, Count, MostSteps);
		// One by one, because a damaged file can claim far more than it has.
		Steps.SetNum(Archive.IsLoading() ? 0 : Count);
		for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
		{
			FWorldBuilderNumberStep& Step = Archive.IsLoading() ? Steps.AddDefaulted_GetRef() : Steps[Index];
			uint8 Field = static_cast<uint8>(Step.Field);
			uint8 Operation = static_cast<uint8>(Step.Operation);
			Archive << Field << Operation;
			if (Field >= static_cast<uint8>(EField::Count) || Operation >= static_cast<uint8>(EWorldBuilderOperation::Count))
			{
				Archive.SetError();
				return;
			}
			Step.Field = static_cast<EField>(Field);
			Step.Operation = static_cast<EWorldBuilderOperation>(Operation);
			SerializeStatement(Archive, Step.Source, EWorldBuilderStatementRole::Number);
		}
	}

	void SerializeValue(FArchive& Archive, FWorldBuilderStatement& Statement, const EField Field)
	{
		switch (WorldBuilderFields::GetType(Field))
		{
		case EWorldBuilderFieldType::Key:
			SerializeKey(Archive, Statement, Field);
			break;
		case EWorldBuilderFieldType::Choice:
		{
			uint8 Choice = Statement.GetChoice(Field);
			Archive << Choice;
			Statement.SetChoice(Field, Choice);
			break;
		}
		case EWorldBuilderFieldType::Text:
			SerializeText(Archive, Statement.EditText(Field), WorldBuilderTriggerLimits::MaxMessageLength);
			break;
		case EWorldBuilderFieldType::Unit:
			SerializeUnit(Archive, Statement.EditUnit(Field));
			break;
		case EWorldBuilderFieldType::Owners:
			Archive << Statement.Bases;
			break;
		case EWorldBuilderFieldType::Steps:
			SerializeSteps(Archive, Statement.Numbers);
			break;
		default:
		{
			float Number = Statement.GetNumber(Field);
			Archive << Number;
			// Whole numbers cannot hold what a damaged file may claim.
			constexpr float Largest = 1000000.f;
			Statement.SetNumber(Field, FMath::IsFinite(Number) ? FMath::Clamp(Number, -Largest, Largest) : 0.f);
			break;
		}
		}
	}

	/** @return What the field is in files. Until December 2026 the player chose a film by its number. */
	EField GetSavedField(const EField Field)
	{
		return Field == EField::Film ? EField::Number : Field == EField::Route ? EField::Force : Field;
	}

	/** @return Whether older games would refuse the field although the map does not need it. */
	bool GetIsLeftOut(const FWorldBuilderStatement& Statement, const FWorldBuilderStatementInfo& Info, const FWorldBuilderFieldInfo& Field)
	{
		return Field.bIsLater && Statement.GetChoice(Field.Field) == Info.Default.GetChoice(Field.Field);
	}

	/** Each value has the number of its field in front, so a later game can give a statement more fields. */
	void WriteFields(FArchive& Archive, FWorldBuilderStatement& Statement)
	{
		const FWorldBuilderStatementInfo& Kind = WorldBuilderStatements::Get(Statement.Kind);
		TArray<EField> Fields;
		WorldBuilderStatements::ForEachField(Statement, [&](const FWorldBuilderFieldInfo& Info)
		{
			if (not GetIsLeftOut(Statement, Kind, Info))
			{
				Fields.Add(GetSavedField(Info.Field));
			}
		});
		WorldBuilderStatements::ForEachExtra(Statement, [&Fields](const EField Field) { Fields.Add(Field); });
		int32 Count = Fields.Num();
		Archive << Count;
		for (const EField Saved : Fields)
		{
			uint8 Field = static_cast<uint8>(Saved);
			Archive << Field;
			SerializeValue(Archive, Statement, Saved);
		}
	}

	void ReadFields(FArchive& Archive, FWorldBuilderStatement& Statement)
	{
		int32 Count = 0;
		SerializeCount(Archive, Count, static_cast<int32>(EField::Count));
		for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
		{
			uint8 Raw = 0;
			Archive << Raw;
			if (Raw >= static_cast<uint8>(EField::Count))
			{
				Archive.SetError();
				return;
			}
			const EField Field = static_cast<EField>(Raw);
			// A field that the kind no longer has is read and forgotten.
			FWorldBuilderStatement Nowhere;
			const FWorldBuilderStatementInfo& Kind = WorldBuilderStatements::Get(Statement.Kind);
			if (Field == EField::Numbers && Kind.Role == EWorldBuilderStatementRole::Number)
			{
				// A damaged file could go on like this until there is no more memory.
				Archive.SetError();
				return;
			}
			// What a place needs can stand in front of the way to find it.
			const bool bIsOfPlace = WorldBuilderStatements::GetCanUse(Statement.Kind, Field) && not Kind.FindField(Field);
			const bool bIsExtra = WorldBuilderStatements::GetCanHaveExtra(Statement.Kind, Field);
			const bool bIsUsed = bIsOfPlace || bIsExtra || Kind.Fields.ContainsByPredicate([Field](const FWorldBuilderFieldInfo& Info)
			{
				return GetSavedField(Info.Field) == Field;
			});
			SerializeValue(Archive, bIsUsed ? Statement : Nowhere, Field);
		}
		WorldBuilderStatements::KeepWithinLimits(Statement);
	}

	/** @return Whether a statement of this kind can be in a list for this role: among actions also the conditions of an If. */
	bool GetFitsList(const EWorldBuilderStatementRole KindRole, const EWorldBuilderStatementRole Role)
	{
		return KindRole == Role
			|| (Role == EWorldBuilderStatementRole::Action && KindRole == EWorldBuilderStatementRole::Condition);
	}

	void SerializeStatement(FArchive& Archive, FWorldBuilderStatement& Statement, const EWorldBuilderStatementRole Role)
	{
		uint8 Kind = static_cast<uint8>(Statement.Kind);
		Archive << Kind;
		if (Kind >= static_cast<uint8>(EKind::Count) || not GetFitsList(WorldBuilderStatements::Get(static_cast<EKind>(Kind)).Role, Role))
		{
			Archive.SetError();
			return;
		}
		if (Archive.IsLoading())
		{
			Statement = WorldBuilderStatements::Make(static_cast<EKind>(Kind));
		}
		Archive << Statement.bIsEnabled << Statement.bIsNegated;
		Statement.bIsNegated &= WorldBuilderStatements::Get(Statement.Kind).Role == EWorldBuilderStatementRole::Condition;
		if (Archive.IsSaving())
		{
			WriteFields(Archive, Statement);
			return;
		}
		ReadFields(Archive, Statement);
	}

	void SerializeTrigger(FArchive& Archive, FWorldBuilderTrigger& Trigger, const uint8 Layout)
	{
		using namespace WorldBuilderTriggerLimits;
		SerializeId(Archive, Trigger.Id);
		SerializeText(Archive, Trigger.Name, MaxNameLength);
		SerializeText(Archive, Trigger.Comment, MaxCommentLength);
		// Older games only know once, or without an end.
		bool bRepeats = Trigger.GetCanRunAgain();
		Archive << Trigger.FolderId << Trigger.bIsEnabled << Trigger.bIsInitiallyOn << bRepeats << Trigger.PauseSeconds;
		Archive << Trigger.bNeedsAllConditions;
		if (Layout == FirstLayout)
		{
			Trigger.MaxRuns = bRepeats ? NoMaxRuns : 1;
		}
		else
		{
			Archive << Trigger.MaxRuns;
			Trigger.MaxRuns = FMath::Clamp(Trigger.MaxRuns, NoMaxRuns, MostMaxRuns);
		}
		Trigger.PauseSeconds = FMath::IsFinite(Trigger.PauseSeconds)
			                       ? FMath::Clamp(Trigger.PauseSeconds, MinPauseSeconds, MaxPauseSeconds)
			                       : MinPauseSeconds;
		for (const EWorldBuilderStatementRole Role : {EWorldBuilderStatementRole::Event, EWorldBuilderStatementRole::Condition,
			     EWorldBuilderStatementRole::Action})
		{
			WorldBuilderTriggerFile::SerializeStatements(Archive, Trigger.GetStatements(Role), Role);
		}
	}

	/** Two triggers with one id would answer to each other's name. */
	template <typename ItemType>
	bool GetHasUniqueIds(const TArray<ItemType>& Items)
	{
		TSet<int32> Ids;
		for (const ItemType& Item : Items)
		{
			Ids.Add(Item.Id);
		}
		return Ids.Num() == Items.Num();
	}

	/** Until December 2026 a trigger waited for one of these. */
	enum class EOldCause : uint8
	{
		Time,
		EnterRegion,
		Destroyed,
		ObjectiveDone,
		Count
	};

	/** A trigger as the old maps have it. */
	struct FOldTrigger
	{
		EOldCause Cause = EOldCause::Time;
		float Minutes = 0.f;
		int32 PointKey = INDEX_NONE;
		int32 TargetKey = INDEX_NONE;
		int32 Objective = INDEX_NONE;
		int32 StartedObjective = INDEX_NONE;
		int32 RevealedKey = INDEX_NONE;
		int32 Resources[3] = {0, 0, 0};
		TArray<int32> Forces;
		FString Message;
		uint8 Speaker = 0;
	};

	void ReadOldTrigger(FArchive& Archive, FOldTrigger& Old)
	{
		constexpr int32 MaxOldForces = 10;
		uint8 Cause = 0;
		Archive << Cause << Old.Minutes << Old.PointKey << Old.TargetKey << Old.Objective << Old.StartedObjective << Old.RevealedKey;
		if (Cause >= static_cast<uint8>(EOldCause::Count))
		{
			Archive.SetError();
			return;
		}
		Old.Cause = static_cast<EOldCause>(Cause);
		for (int32& Amount : Old.Resources)
		{
			Archive << Amount;
		}
		int32 ForceCount = 0;
		SerializeCount(Archive, ForceCount, MaxOldForces);
		Old.Forces.SetNumZeroed(ForceCount);
		for (int32& Force : Old.Forces)
		{
			Archive << Force;
		}
		SerializeText(Archive, Old.Message, WorldBuilderTriggerLimits::MaxMessageLength);
		Archive << Old.Speaker;
	}

	FWorldBuilderStatement MakeOldEvent(const FOldTrigger& Old)
	{
		FWorldBuilderStatement Event;
		switch (Old.Cause)
		{
		case EOldCause::EnterRegion:
			Event = WorldBuilderStatements::Make(EKind::UnitsEnter);
			Event.PointKey = Old.PointKey;
			break;
		case EOldCause::Destroyed:
			Event = WorldBuilderStatements::Make(EKind::TargetDestroyed);
			Event.TargetKey = Old.TargetKey;
			break;
		case EOldCause::ObjectiveDone:
			Event = WorldBuilderStatements::Make(EKind::ObjectiveCompleted);
			Event.Objective = Old.Objective;
			break;
		default:
			Event = WorldBuilderStatements::Make(EKind::TimePassed);
			Event.Minutes = Old.Minutes;
			break;
		}
		WorldBuilderStatements::KeepWithinLimits(Event);
		return Event;
	}

	/** The results in the order in which the match ran them. */
	TArray<FWorldBuilderStatement> MakeOldActions(const FOldTrigger& Old)
	{
		TArray<FWorldBuilderStatement> Actions;
		const auto Add = [&Actions](const EKind Kind) -> FWorldBuilderStatement&
		{
			return Actions.Add_GetRef(WorldBuilderStatements::Make(Kind));
		};
		for (const int32 Force : Old.Forces)
		{
			Add(EKind::SendForce).TargetKey = Force;
		}
		if (Old.StartedObjective != INDEX_NONE)
		{
			Add(EKind::StartObjective).Objective = Old.StartedObjective;
		}
		for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderTriggerResource::Count); ++Index)
		{
			if (Old.Resources[Index] > 0)
			{
				FWorldBuilderStatement& Gift = Add(EKind::GiveResource);
				Gift.Resource = static_cast<EWorldBuilderTriggerResource>(Index);
				Gift.Amount = Old.Resources[Index];
				WorldBuilderStatements::KeepWithinLimits(Gift);
			}
		}
		if (Old.RevealedKey != INDEX_NONE)
		{
			Add(EKind::RevealRegion).PointKey = Old.RevealedKey;
		}
		if (not Old.Message.TrimStartAndEnd().IsEmpty())
		{
			FWorldBuilderStatement& Message = Add(EKind::ShowMessage);
			Message.Text = Old.Message;
			Message.SetChoice(EField::Speaker, Old.Speaker);
		}
		return Actions;
	}
}

void WorldBuilderTriggerFile::Serialize(FArchive& Archive, FWorldBuilderMission& Mission)
{
	using namespace WorldBuilderTriggerFilePrivate;
	const bool bHasMaxRuns = Mission.Triggers.ContainsByPredicate([](const FWorldBuilderTrigger& Trigger) { return Trigger.MaxRuns > 1; });
	uint8 Layout = bHasMaxRuns ? NewestLayout : FirstLayout;
	Archive << Layout;
	if (Layout < FirstLayout || Layout > NewestLayout)
	{
		Archive.SetError();
		return;
	}
	int32 FolderCount = Mission.TriggerFolders.Num();
	SerializeCount(Archive, FolderCount, WorldBuilderTriggerLimits::MaxFolders);
	Mission.TriggerFolders.SetNum(FolderCount);
	for (FWorldBuilderTriggerFolder& Folder : Mission.TriggerFolders)
	{
		SerializeId(Archive, Folder.Id);
		SerializeText(Archive, Folder.Name, WorldBuilderTriggerLimits::MaxNameLength);
	}
	int32 Count = Mission.Triggers.Num();
	SerializeCount(Archive, Count, WorldBuilderTriggerLimits::MaxTriggers);
	Mission.Triggers.SetNum(Count);
	for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
	{
		SerializeTrigger(Archive, Mission.Triggers[Index], Layout);
	}
	if (Archive.IsSaving())
	{
		return;
	}
	if (not GetHasUniqueIds(Mission.Triggers) || not GetHasUniqueIds(Mission.TriggerFolders))
	{
		Archive.SetError();
	}
	WorldBuilderTriggers::ForgetMissing(Mission);
}

void WorldBuilderTriggerFile::SerializeStatements(FArchive& Archive, TArray<FWorldBuilderStatement>& Statements,
                                                  const EWorldBuilderStatementRole Role)
{
	using namespace WorldBuilderTriggerFilePrivate;
	int32 Count = Statements.Num();
	SerializeCount(Archive, Count, FWorldBuilderTrigger::GetLimit(Role));
	Statements.SetNum(Count);
	for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
	{
		SerializeStatement(Archive, Statements[Index], Role);
	}
	const bool bHasBlocks = Role == EWorldBuilderStatementRole::Action;
	if (Archive.IsLoading() && bHasBlocks && not Archive.IsError() && not WorldBuilderBlocks::GetIsRight(Statements))
	{
		Archive.SetError();
	}
}

void WorldBuilderTriggerFile::SerializeText(FArchive& Archive, FString& Text, const int32 MaxLength)
{
	WorldBuilderTriggerFilePrivate::SerializeText(Archive, Text, MaxLength);
}

void WorldBuilderTriggerFile::ReadOld(FArchive& Archive, FWorldBuilderMission& Mission)
{
	using namespace WorldBuilderTriggerFilePrivate;
	int32 Count = 0;
	SerializeCount(Archive, Count, WorldBuilderTriggerLimits::MaxTriggers);
	TArray<FWorldBuilderTrigger> Triggers;
	for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
	{
		FOldTrigger Old;
		ReadOldTrigger(Archive, Old);
		FWorldBuilderTrigger& Trigger = Triggers.AddDefaulted_GetRef();
		Trigger.Id = Index + 1;
		Trigger.Name = FText::Format(LOCTEXT("OldName", "Trigger {0}"), Index + 1).ToString();
		Trigger.Events = {MakeOldEvent(Old)};
		Trigger.Actions = MakeOldActions(Old);
	}
	if (Mission.Triggers.IsEmpty())
	{
		Mission.Triggers = MoveTemp(Triggers);
	}
	WorldBuilderTriggers::ForgetMissing(Mission);
}

#undef LOCTEXT_NAMESPACE
