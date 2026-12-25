// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderNumbers.h"

#include "Algo/AllOf.h"
#include "WorldBuilderStatementTable.h"

namespace WorldBuilderNumbersPrivate
{
	/** @return The number that says how much an action brings, gives or takes, or Count for one that does no such thing. */
	EWorldBuilderField GetFieldOfAmount(const EWorldBuilderStatementKind Kind)
	{
		switch (Kind)
		{
		case EWorldBuilderStatementKind::GiveResource:
		case EWorldBuilderStatementKind::TakeResource:
		case EWorldBuilderStatementKind::DropCrate: return EWorldBuilderField::Amount;
		case EWorldBuilderStatementKind::CreateUnits:
		case EWorldBuilderStatementKind::FlyInUnits:
		case EWorldBuilderStatementKind::GrantStrike: return EWorldBuilderField::Number;
		default: return EWorldBuilderField::Count;
		}
	}
}

bool WorldBuilderNumbers::GetCanCalculate(const EWorldBuilderStatementKind Kind, const EWorldBuilderField Field)
{
	// A source of a source would need a screen of its own again.
	return WorldBuilderStatements::Get(Kind).Role != EWorldBuilderStatementRole::Number
		&& WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Number && WorldBuilderStatements::GetCanUse(Kind, Field);
}

bool WorldBuilderNumbers::GetIsCalculated(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	return Statement.Numbers.ContainsByPredicate([Field](const FWorldBuilderNumberStep& Step) { return Step.Field == Field; });
}

TArray<int32> WorldBuilderNumbers::ListSteps(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	TArray<int32> Steps;
	for (int32 Index = 0; Index < Statement.Numbers.Num(); ++Index)
	{
		if (Statement.Numbers[Index].Field == Field)
		{
			Steps.Add(Index);
		}
	}
	return Steps;
}

bool WorldBuilderNumbers::GetIsComplete(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	return Algo::AllOf(Statement.Numbers, [Field](const FWorldBuilderNumberStep& Step)
	{
		return Step.Field != Field || WorldBuilderStatements::GetIsComplete(Step.Source);
	});
}

int32 WorldBuilderNumbers::Add(FWorldBuilderStatement& Statement, const EWorldBuilderField Field, const FWorldBuilderNumberStep& Step)
{
	if (not GetCanCalculate(Statement.Kind, Field) || ListSteps(Statement, Field).Num() >= MaxSteps)
	{
		return INDEX_NONE;
	}
	const int32 Place = Statement.Numbers.Add(Step);
	Statement.Numbers[Place].Field = Field;
	return Place;
}

void WorldBuilderNumbers::Forget(FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	Statement.Numbers.RemoveAll([Field](const FWorldBuilderNumberStep& Step) { return Step.Field == Field; });
}

void WorldBuilderNumbers::KeepWithinLimits(FWorldBuilderStatement& Statement)
{
	TMap<EWorldBuilderField, int32> Counts;
	const int32 Removed = Statement.Numbers.RemoveAll([&Statement, &Counts](const FWorldBuilderNumberStep& Step)
	{
		return not GetCanCalculate(Statement.Kind, Step.Field) || ++Counts.FindOrAdd(Step.Field) > MaxSteps
			|| WorldBuilderStatements::Get(Step.Source.Kind).Role != EWorldBuilderStatementRole::Number;
	});
	if (Removed > 0)
	{
		// A damaged file can have hundreds for each line.
		Statement.Numbers.Shrink();
	}
	for (FWorldBuilderNumberStep& Step : Statement.Numbers)
	{
		WorldBuilderStatements::KeepWithinLimits(Step.Source);
	}
}

TArray<EWorldBuilderField> WorldBuilderNumbers::ListFields(const FWorldBuilderStatement& Statement)
{
	TArray<EWorldBuilderField> Fields;
	for (const FWorldBuilderNumberStep& Step : Statement.Numbers)
	{
		Fields.AddUnique(Step.Field);
	}
	return Fields;
}

TArray<float> WorldBuilderNumbers::ListResults(const FWorldBuilderStatement& Statement, const FWorldBuilderStatement& Filled)
{
	TArray<float> Results;
	for (const EWorldBuilderField Field : ListFields(Statement))
	{
		Results.Add(Filled.GetNumber(Field));
	}
	return Results;
}

FWorldBuilderStatement WorldBuilderNumbers::FillResults(const FWorldBuilderStatement& Statement, const TArray<float>& Results)
{
	const TArray<EWorldBuilderField> Fields = ListFields(Statement);
	FWorldBuilderStatement Filled = Statement;
	Filled.Numbers.Reset();
	for (int32 Index = 0; Index < Fields.Num(); ++Index)
	{
		// They came over the net.
		if (Results.IsValidIndex(Index) && FMath::IsFinite(Results[Index]))
		{
			Filled.SetNumber(Fields[Index], Results[Index]);
		}
	}
	WorldBuilderStatements::KeepWithinLimits(Filled);
	return Filled;
}

double WorldBuilderNumbers::Work(const double Before, const EWorldBuilderOperation Operation, const double Number)
{
	const bool bIsNothing = FMath::IsNearlyZero(Number);
	switch (Operation)
	{
	case EWorldBuilderOperation::Minus: return Before - Number;
	case EWorldBuilderOperation::Times: return Before * Number;
	case EWorldBuilderOperation::Divide: return bIsNothing ? Before : Before / Number;
	case EWorldBuilderOperation::Remainder: return bIsNothing ? Before : FMath::Fmod(Before, Number);
	case EWorldBuilderOperation::AtLeast: return FMath::Max(Before, Number);
	case EWorldBuilderOperation::AtMost: return FMath::Min(Before, Number);
	default: return Before + Number;
	}
}

bool WorldBuilderNumbers::GetIsForNothing(const FWorldBuilderStatement& Filled)
{
	const EWorldBuilderField Amount = WorldBuilderNumbersPrivate::GetFieldOfAmount(Filled.Kind);
	return Amount != EWorldBuilderField::Count && Filled.GetNumber(Amount) <= 0.f;
}

FWorldBuilderStatement WorldBuilderNumbers::Fill(const FWorldBuilderStatement& Statement,
                                                 const TFunctionRef<double(const FWorldBuilderStatement& Source)> GetNumber)
{
	TMap<EWorldBuilderField, double> Results;
	for (const FWorldBuilderNumberStep& Step : Statement.Numbers)
	{
		const double Number = GetNumber(Step.Source);
		double* const Before = Results.Find(Step.Field);
		if (Before)
		{
			*Before = Work(*Before, Step.Operation, Number);
			continue;
		}
		Results.Add(Step.Field, Number);
	}
	FWorldBuilderStatement Filled = Statement;
	Filled.Numbers.Reset();
	for (const TPair<EWorldBuilderField, double>& Result : Results)
	{
		if (const FWorldBuilderFieldInfo* const Info = WorldBuilderStatements::FindField(Statement, Result.Key))
		{
			// Six times a large number does not fit in a whole one.
			const bool bCanBeNothing = Result.Key == WorldBuilderNumbersPrivate::GetFieldOfAmount(Statement.Kind);
			const double Least = bCanBeNothing ? 0.0 : static_cast<double>(Info->Min);
			const double Fitting = FMath::Clamp(Result.Value, Least, static_cast<double>(Info->Max));
			Filled.SetNumber(Result.Key, static_cast<float>(Fitting));
		}
	}
	return Filled;
}
