// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderVariable.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderTrigger.h"
#include "WorldBuilderTriggerFile.h"
#include "WorldBuilderVariableText.h"

#define LOCTEXT_NAMESPACE "WorldBuilderVariables"

namespace WorldBuilderVariablesPrivate
{
	constexpr uint8 NewestLayout = 1;

	bool GetHasUniqueIds(const TArray<FWorldBuilderVariable>& Variables)
	{
		TSet<int32> Ids;
		for (const FWorldBuilderVariable& Variable : Variables)
		{
			Ids.Add(Variable.Id);
		}
		return Ids.Num() == Variables.Num();
	}

	void SerializeOne(FArchive& Archive, FWorldBuilderVariable& Variable)
	{
		Archive << Variable.Id;
		if (Variable.Id <= 0 || Variable.Id > WorldBuilderTriggerLimits::MaxId)
		{
			Archive.SetError();
		}
		WorldBuilderTriggerFile::SerializeText(Archive, Variable.Name, WorldBuilderVariableLimits::MaxNameLength);
		Archive << Variable.Start;
		Variable.Start = WorldBuilderVariables::KeepWithinLimits(Variable.Start);
	}
}

bool FWorldBuilderVariable::operator==(const FWorldBuilderVariable& Other) const
{
	// The engine compares strings without looking at capitals.
	return Id == Other.Id && Start == Other.Start && Name.Equals(Other.Name, ESearchCase::CaseSensitive);
}

const FWorldBuilderVariable* WorldBuilderVariables::Find(const TArray<FWorldBuilderVariable>& Variables, const int32 Id)
{
	return Variables.FindByPredicate([Id](const FWorldBuilderVariable& Variable) { return Variable.Id == Id; });
}

int32 WorldBuilderVariables::GetFreeId(const TArray<FWorldBuilderVariable>& Variables)
{
	int32 Id = 1;
	while (Find(Variables, Id))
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
	const FString Name = (Clean.IsEmpty() ? Unnamed : Clean).Left(WorldBuilderVariableLimits::MaxNameLength).TrimEnd();
	if (not GetIsTaken(Name))
	{
		return Name;
	}
	constexpr int32 RoomForNumber = 4;
	const FString Base = Name.Left(WorldBuilderVariableLimits::MaxNameLength - RoomForNumber);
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
		return Statement.VariableId == Id || WorldBuilderVariableTexts::ListIds(Statement.Text).Contains(Id);
	};
	return Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&Trigger, &GetIsNamedIn](const FWorldBuilderStatementList& List)
	{
		return Algo::AnyOf(Trigger.GetStatements(List.Role, List.Part), GetIsNamedIn);
	});
}

void WorldBuilderVariables::Serialize(FArchive& Archive, TArray<FWorldBuilderVariable>& Variables)
{
	using namespace WorldBuilderVariablesPrivate;
	uint8 Layout = NewestLayout;
	int32 Count = Variables.Num();
	Archive << Layout << Count;
	const bool bIsPossible = Layout == NewestLayout && Count >= 0 && Count <= WorldBuilderVariableLimits::MaxVariables;
	if (Archive.IsError() || not bIsPossible)
	{
		Archive.SetError();
		return;
	}
	Variables.SetNum(Count);
	for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
	{
		SerializeOne(Archive, Variables[Index]);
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
