// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFormulaTexts.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "WorldBuilderStatementTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFormulaTexts"

namespace WorldBuilderFormulaTextsPrivate
{
	using EOperation = EWorldBuilderOperation;

	/** How loosely the parts of a formula hang together: a looser one needs brackets in a tighter one. */
	enum class EBond : uint8
	{
		// One number, nothing to calculate.
		Single,
		Tight,
		Sum,
		Limit,
		// The words "rest of" stand in front, so without brackets nobody sees where it ends.
		Rest
	};

	EBond GetBond(const EOperation Operation)
	{
		switch (Operation)
		{
		case EOperation::Plus:
		case EOperation::Minus: return EBond::Sum;
		case EOperation::AtLeast:
		case EOperation::AtMost: return EBond::Limit;
		case EOperation::Remainder: return EBond::Rest;
		default: return EBond::Tight;
		}
	}

	FText Join(const EOperation Operation, const FText& Before, const FText& Source)
	{
		switch (Operation)
		{
		case EOperation::Minus: return FText::Format(LOCTEXT("Minus", "{0} - {1}"), Before, Source);
		case EOperation::Times: return FText::Format(LOCTEXT("Times", "{0} \u00D7 {1}"), Before, Source);
		case EOperation::Divide: return FText::Format(LOCTEXT("Divide", "{0} \u00F7 {1}"), Before, Source);
		case EOperation::Remainder: return FText::Format(LOCTEXT("Remainder", "rest of {0} \u00F7 {1}"), Before, Source);
		case EOperation::AtLeast: return FText::Format(LOCTEXT("AtLeast", "{0}, at least {1}"), Before, Source);
		case EOperation::AtMost: return FText::Format(LOCTEXT("AtMost", "{0}, at most {1}"), Before, Source);
		default: return FText::Format(LOCTEXT("Plus", "{0} + {1}"), Before, Source);
		}
	}

	FText InBrackets(const FText& Text) { return FText::Format(LOCTEXT("Brackets", "({0})"), Text); }

	/** @return Whether the source is one word, so that it stands well between two signs. */
	bool GetIsShort(const FWorldBuilderStatement& Source)
	{
		return Source.Kind == EWorldBuilderStatementKind::NumberInVariable || Source.Kind == EWorldBuilderStatementKind::NumberOfRound
			|| (Source.Kind == EWorldBuilderStatementKind::FixedNumber && Source.GetNumber(EWorldBuilderField::Value) >= 0.f);
	}
}

FText WorldBuilderFormulaTexts::GetSign(const EWorldBuilderOperation Operation)
{
	switch (Operation)
	{
	case EWorldBuilderOperation::Minus: return LOCTEXT("MinusSign", "-");
	case EWorldBuilderOperation::Times: return LOCTEXT("TimesSign", "\u00D7");
	case EWorldBuilderOperation::Divide: return LOCTEXT("DivideSign", "\u00F7");
	case EWorldBuilderOperation::Remainder: return LOCTEXT("RemainderSign", "Rest");
	case EWorldBuilderOperation::AtLeast: return LOCTEXT("AtLeastSign", "At least");
	case EWorldBuilderOperation::AtMost: return LOCTEXT("AtMostSign", "At most");
	default: return LOCTEXT("PlusSign", "+");
	}
}

FText WorldBuilderFormulaTexts::GetHint(const EWorldBuilderOperation Operation)
{
	switch (Operation)
	{
	case EWorldBuilderOperation::Remainder:
		return LOCTEXT("RemainderHint", "What is left after dividing. The rest of a wave number and 3 is 0 for every third wave.");
	case EWorldBuilderOperation::AtLeast: return LOCTEXT("AtLeastHint", "The result is never lower than this.");
	case EWorldBuilderOperation::AtMost: return LOCTEXT("AtMostHint", "The result is never higher than this.");
	default: return FText();
	}
}

FText WorldBuilderFormulaTexts::GetSource(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                          const FWorldBuilderStatement& Source, const FWorldBuilderTrigger* const Trigger)
{
	return WorldBuilderStatementTexts::GetSentence(Document, Catalog, Source, Trigger);
}

FText WorldBuilderFormulaTexts::Get(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                    const FWorldBuilderStatement& Statement, const EWorldBuilderField Field,
                                    const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderFormulaTextsPrivate;
	const TArray<int32> Steps = WorldBuilderNumbers::ListSteps(Statement, Field);
	FText Formula;
	EBond Bond = EBond::Single;
	for (const int32 Index : Steps)
	{
		const FWorldBuilderNumberStep& Step = Statement.Numbers[Index];
		const FText Name = GetSource(Document, Catalog, Step.Source, Trigger);
		const FText Source = Steps.Num() > 1 && not GetIsShort(Step.Source) ? InBrackets(Name) : Name;
		if (Formula.IsEmpty())
		{
			Formula = Source;
			continue;
		}
		const EBond Next = GetBond(Step.Operation);
		const bool bNeedsBrackets = Next == EBond::Rest ? Bond != EBond::Single : Bond > Next;
		Formula = Join(Step.Operation, bNeedsBrackets ? InBrackets(Formula) : Formula, Source);
		Bond = Next;
	}
	return Formula;
}

#undef LOCTEXT_NAMESPACE
