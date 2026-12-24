// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerFile.h"

#include "WorldBuilderBlocks.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderStatementTable.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerFile"

namespace WorldBuilderTriggerFilePrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;

	constexpr uint8 NewestLayout = 1;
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
			const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Utf8.GetData()), Count);
			Text = FString(Converted.Length(), Converted.Get()).Left(MaxLength);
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
		const bool bIsPossible = (Key >= 0 && Key <= MaxKey) || WorldBuilderFields::GetIsCause(Field, Key);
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
			SerializeUnit(Archive, Statement.UnitId);
			break;
		case EWorldBuilderFieldType::Owners:
			Archive << Statement.Bases;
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

	/** @return Whether older games would refuse the field although the map does not need it. */
	bool GetIsLeftOut(const FWorldBuilderStatement& Statement, const FWorldBuilderStatementInfo& Info, const FWorldBuilderFieldInfo& Field)
	{
		return Field.bIsLater && Statement.GetChoice(Field.Field) == Info.Default.GetChoice(Field.Field);
	}

	/** Each value has the number of its field in front, so a later game can give a statement more fields. */
	void WriteFields(FArchive& Archive, FWorldBuilderStatement& Statement)
	{
		const FWorldBuilderStatementInfo& Kind = WorldBuilderStatements::Get(Statement.Kind);
		const TArray<FWorldBuilderFieldInfo> Fields = Kind.Fields.FilterByPredicate([&](const FWorldBuilderFieldInfo& Field)
		{
			return not GetIsLeftOut(Statement, Kind, Field);
		});
		int32 Count = Fields.Num();
		Archive << Count;
		for (const FWorldBuilderFieldInfo& Info : Fields)
		{
			uint8 Field = static_cast<uint8>(Info.Field);
			Archive << Field;
			SerializeValue(Archive, Statement, Info.Field);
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
			const bool bIsUsed = WorldBuilderStatements::Get(Statement.Kind).FindField(Field) != nullptr;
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

	void SerializeTrigger(FArchive& Archive, FWorldBuilderTrigger& Trigger)
	{
		using namespace WorldBuilderTriggerLimits;
		SerializeId(Archive, Trigger.Id);
		SerializeText(Archive, Trigger.Name, MaxNameLength);
		SerializeText(Archive, Trigger.Comment, MaxCommentLength);
		Archive << Trigger.FolderId << Trigger.bIsEnabled << Trigger.bIsInitiallyOn << Trigger.bRepeats << Trigger.PauseSeconds;
		Archive << Trigger.bNeedsAllConditions;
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
	uint8 Layout = NewestLayout;
	Archive << Layout;
	if (Layout != NewestLayout)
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
		SerializeTrigger(Archive, Mission.Triggers[Index]);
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
