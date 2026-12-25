// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderVariable.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderEventValues.h"
#include "WorldBuilderStatement.h"
#include "WorldBuilderTextCut.h"
#include "WorldBuilderTrigger.h"
#include "WorldBuilderTriggerFile.h"
#include "WorldBuilderVariableText.h"

#define LOCTEXT_NAMESPACE "WorldBuilderVariables"

namespace WorldBuilderVariablesPrivate
{
	// Only numbers.
	constexpr uint8 FirstLayout = 1;
	constexpr uint8 NewestLayout = 2;
	// The things of a map count from 1.
	constexpr int32 MaxKey = 100000000;

	bool GetHasUniqueIds(const TArray<FWorldBuilderVariable>& Variables)
	{
		TSet<int32> Ids;
		for (const FWorldBuilderVariable& Variable : Variables)
		{
			Ids.Add(Variable.Id);
		}
		return Ids.Num() == Variables.Num();
	}

	void SerializeOne(FArchive& Archive, FWorldBuilderVariable& Variable, const uint8 Layout)
	{
		Archive << Variable.Id;
		if (Variable.Id <= 0 || Variable.Id > WorldBuilderTriggerLimits::MaxId)
		{
			Archive.SetError();
		}
		WorldBuilderTriggerFile::SerializeText(Archive, Variable.Name, WorldBuilderVariableLimits::MaxNameLength);
		Archive << Variable.Start;
		Variable.Start = WorldBuilderVariables::KeepWithinLimits(Variable.Start);
		if (Layout == FirstLayout)
		{
			return;
		}
		uint8 Type = static_cast<uint8>(Variable.Type);
		Archive << Type << Variable.StartKey;
		if (Type >= static_cast<uint8>(EWorldBuilderVariableType::Count))
		{
			Archive.SetError();
			return;
		}
		Variable.Type = static_cast<EWorldBuilderVariableType>(Type);
		Variable.StartKey = Variable.StartKey > 0 && Variable.StartKey <= MaxKey ? Variable.StartKey : INDEX_NONE;
		WorldBuilderTriggerFile::SerializeText(Archive, Variable.StartText, WorldBuilderVariableLimits::MaxTextLength);
	}
}

bool FWorldBuilderVariable::operator==(const FWorldBuilderVariable& Other) const
{
	// The engine compares strings without looking at capitals.
	return Id == Other.Id && Type == Other.Type && Start == Other.Start && StartKey == Other.StartKey
		&& Name.Equals(Other.Name, ESearchCase::CaseSensitive) && StartText.Equals(Other.StartText, ESearchCase::CaseSensitive);
}

bool FWorldBuilderVariable::GetStartsEmpty() const
{
	switch (Type)
	{
	case EWorldBuilderVariableType::Text: return StartText.IsEmpty();
	case EWorldBuilderVariableType::Point:
	case EWorldBuilderVariableType::Unit: return StartKey == INDEX_NONE;
	default: return false;
	}
}

bool WorldBuilderVariables::GetFits(const EWorldBuilderField Field, const EWorldBuilderVariableType Type)
{
	return Field == EWorldBuilderField::FilledVariable
		       ? Type == EWorldBuilderVariableType::Text || Type == EWorldBuilderVariableType::Point || Type == EWorldBuilderVariableType::Unit
		       : GetTypeFor(Field) == Type;
}

bool WorldBuilderVariables::GetGives(const EWorldBuilderField Field, const EWorldBuilderVariableType Type)
{
	// A unit is also a place: where it is.
	const bool bIsPlace = Type == EWorldBuilderVariableType::Point || Type == EWorldBuilderVariableType::Unit;
	return WorldBuilderFields::GetIsPlace(Field)
		       ? bIsPlace
		       : Type == EWorldBuilderVariableType::Unit && WorldBuilderFields::GetCanBeOfMatch(Field);
}

EWorldBuilderVariableType WorldBuilderVariables::GetTypeFor(const EWorldBuilderField Field)
{
	switch (Field)
	{
	case EWorldBuilderField::Variable: return EWorldBuilderVariableType::Number;
	case EWorldBuilderField::SwitchVariable: return EWorldBuilderVariableType::YesNo;
	case EWorldBuilderField::TextVariable: return EWorldBuilderVariableType::Text;
	case EWorldBuilderField::PointVariable: return EWorldBuilderVariableType::Point;
	case EWorldBuilderField::UnitVariable:
	case EWorldBuilderField::FilledVariable: return EWorldBuilderVariableType::Unit;
	case EWorldBuilderField::TimerVariable: return EWorldBuilderVariableType::Timer;
	default: return EWorldBuilderVariableType::Count;
	}
}

FString WorldBuilderVariables::GetYesNo(const bool bIsYes)
{
	return (bIsYes ? LOCTEXT("Yes", "yes") : LOCTEXT("No", "no")).ToString();
}

FString WorldBuilderVariables::GetClock(const int32 Seconds)
{
	constexpr int32 SecondsPerMinute = 60;
	const int32 Shown = FMath::Max(Seconds, 0);
	return FString::Printf(TEXT("%d:%02d"), Shown / SecondsPerMinute, Shown % SecondsPerMinute);
}

const FWorldBuilderVariable* WorldBuilderVariables::Find(const TArray<FWorldBuilderVariable>& Variables, const int32 Id)
{
	return Variables.FindByPredicate([Id](const FWorldBuilderVariable& Variable) { return Variable.Id == Id; });
}

int32 WorldBuilderVariables::GetFreeId(const TArray<FWorldBuilderVariable>& Variables)
{
	TSet<int32> Taken;
	for (const FWorldBuilderVariable& Variable : Variables)
	{
		Taken.Add(Variable.Id);
	}
	int32 Id = 1;
	while (Taken.Contains(Id))
	{
		++Id;
	}
	return Id;
}

FString WorldBuilderVariables::MakeName(const TArray<FWorldBuilderVariable>& Variables, const FString& Wanted, const int32 Id)
{
	const auto GetIsTaken = [&Variables, Id](const FString& Name)
	{
		return Variables.ContainsByPredicate([&Name, Id](const FWorldBuilderVariable& Each) { return Each.Id != Id && Each.Name == Name; });
	};
	const FString Clean = Wanted.Replace(TEXT("["), TEXT("")).Replace(TEXT("]"), TEXT("")).TrimStartAndEnd();
	const FString Unnamed = LOCTEXT("Unnamed", "Variable").ToString();
	const FString Name = WorldBuilderTextCut::Left(Clean.IsEmpty() ? Unnamed : Clean, WorldBuilderVariableLimits::MaxNameLength).TrimEnd();
	if (not GetIsTaken(Name))
	{
		return Name;
	}
	constexpr int32 RoomForNumber = 4;
	const FString Base = WorldBuilderTextCut::Left(Name, WorldBuilderVariableLimits::MaxNameLength - RoomForNumber);
	int32 Number = 2;
	while (GetIsTaken(FString::Printf(TEXT("%s %d"), *Base, Number)))
	{
		++Number;
	}
	return FString::Printf(TEXT("%s %d"), *Base, Number);
}

int32 WorldBuilderVariables::KeepWithinLimits(const int64 Value)
{
	constexpr int64 Most = WorldBuilderVariableLimits::MaxValue;
	return static_cast<int32>(FMath::Clamp(Value, -Most, Most));
}

bool WorldBuilderVariables::GetIsUsedBy(const FWorldBuilderTrigger& Trigger, const int32 Id)
{
	const auto GetIsNamedIn = [Id](const FWorldBuilderStatement& Statement)
	{
		const int32 Key = WorldBuilderFields::GetKeyOfVariable(Id);
		return Statement.VariableId == Id || WorldBuilderVariableTexts::ListIds(Statement.Text).Contains(Id)
			|| WorldBuilderEventValues::GetUses(Statement, Key, true) || WorldBuilderEventValues::GetUses(Statement, Key, false)
			|| Statement.Numbers.ContainsByPredicate([Id](const FWorldBuilderNumberStep& Step) { return Step.Source.VariableId == Id; });
	};
	return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger, &GetIsNamedIn](const FWorldBuilderStatementList& List)
	{
		return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), GetIsNamedIn);
	});
}

void WorldBuilderVariables::Serialize(FArchive& Archive, TArray<FWorldBuilderVariable>& Variables)
{
	using namespace WorldBuilderVariablesPrivate;
	// Games from before the other types can still read a map that has only numbers.
	const bool bHasTypes = Algo::AnyOf(Variables, [](const FWorldBuilderVariable& Variable)
	{
		return Variable.Type != EWorldBuilderVariableType::Number;
	});
	uint8 Layout = bHasTypes ? NewestLayout : FirstLayout;
	int32 Count = Variables.Num();
	Archive << Layout << Count;
	const bool bIsPossible = Layout >= FirstLayout && Layout <= NewestLayout && Count >= 0 && Count <= WorldBuilderVariableLimits::MaxVariables;
	if (Archive.IsError() || not bIsPossible)
	{
		Archive.SetError();
		return;
	}
	Variables.SetNum(Count);
	for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
	{
		SerializeOne(Archive, Variables[Index], Layout);
	}
	if (not GetHasUniqueIds(Variables))
	{
		Archive.SetError();
		return;
	}
	for (FWorldBuilderVariable& Variable : Variables)
	{
		// The editor finds a variable in a text by its name. One that it has made stays as it is.
		Variable.Name = MakeName(Variables, Variable.Name, Variable.Id);
	}
}

#undef LOCTEXT_NAMESPACE
