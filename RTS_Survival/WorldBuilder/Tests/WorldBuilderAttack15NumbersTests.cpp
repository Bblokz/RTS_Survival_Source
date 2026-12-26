// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 15: calculated numbers, as the player reads them and as the match works them out.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFormulaTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack15NumbersPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using EOperation = EWorldBuilderOperation;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("WBAttack15"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		return Map;
	}

	/** Reads a formula as somebody does who has learned it at school: brackets first, then times and divide, then plus and minus. */
	class FReader
	{
	public:
		explicit FReader(const FString& Text)
			: M_Text(Text)
		{
		}

		/** @return The result, or nothing when the text is no formula. */
		TOptional<double> Read()
		{
			const double Result = ReadWhole();
			return bM_IsRight && M_At == M_Text.Len() ? TOptional<double>(Result) : TOptional<double>();
		}

	private:
		bool Take(const TCHAR* const Word)
		{
			const bool bIsThere = M_Text.Mid(M_At).StartsWith(Word, ESearchCase::CaseSensitive);
			M_At += bIsThere ? FCString::Strlen(Word) : 0;
			return bIsThere;
		}

		double ReadWhole()
		{
			if (not Take(TEXT("rest of ")))
			{
				return ReadLimits();
			}
			const double Before = ReadPart();
			bM_IsRight &= Take(TEXT(" \u00F7 "));
			const double Divisor = ReadPart();
			bM_IsRight &= not FMath::IsNearlyZero(Divisor);
			return bM_IsRight ? FMath::Fmod(Before, Divisor) : 0.0;
		}

		double ReadLimits()
		{
			double Result = ReadSum();
			while (bM_IsRight)
			{
				if (Take(TEXT(", at least ")))
				{
					Result = FMath::Max(Result, ReadSum());
				}
				else if (Take(TEXT(", at most ")))
				{
					Result = FMath::Min(Result, ReadSum());
				}
				else
				{
					break;
				}
			}
			return Result;
		}

		double ReadSum()
		{
			double Result = ReadProduct();
			while (bM_IsRight)
			{
				if (Take(TEXT(" + ")))
				{
					Result += ReadProduct();
				}
				else if (Take(TEXT(" - ")))
				{
					Result -= ReadProduct();
				}
				else
				{
					break;
				}
			}
			return Result;
		}

		double ReadProduct()
		{
			double Result = ReadPart();
			while (bM_IsRight)
			{
				if (Take(TEXT(" \u00D7 ")))
				{
					Result *= ReadPart();
				}
				else if (Take(TEXT(" \u00F7 ")))
				{
					const double Divisor = ReadPart();
					bM_IsRight &= not FMath::IsNearlyZero(Divisor);
					Result = bM_IsRight ? Result / Divisor : 0.0;
				}
				else
				{
					break;
				}
			}
			return Result;
		}

		/** Something in brackets, or a number. */
		double ReadPart()
		{
			if (Take(TEXT("(")))
			{
				const double Inner = ReadWhole();
				bM_IsRight &= Take(TEXT(")"));
				return Inner;
			}
			const int32 Start = M_At;
			(void)Take(TEXT("-"));
			const int32 FirstDigit = M_At;
			while (M_At < M_Text.Len() && FChar::IsDigit(M_Text[M_At]))
			{
				++M_At;
			}
			bM_IsRight &= M_At > FirstDigit;
			return FCString::Atod(*M_Text.Mid(Start, M_At - Start));
		}

		FString M_Text;
		int32 M_At = 0;
		bool bM_IsRight = true;
	};

	/** @return A wait whose seconds are worked out with these numbers. @param Formula Its digits are the operations between them. */
	FWorldBuilderStatement MakeWaitWith(const TConstArrayView<int32> Operands, const int32 Formula, double& OutResult)
	{
		constexpr int32 Operations = static_cast<int32>(EOperation::Count);
		FWorldBuilderStatement Wait = MakeStatement(EKind::Wait);
		int32 Rest = Formula;
		for (int32 Index = 0; Index < Operands.Num(); ++Index)
		{
			FWorldBuilderNumberStep Step;
			Step.Source = MakeStatement(EKind::FixedNumber);
			Step.Source.Value = Operands[Index];
			Step.Operation = Index == 0 ? EOperation::Plus : static_cast<EOperation>(Rest % Operations);
			Rest /= Index == 0 ? 1 : Operations;
			OutResult = Index == 0 ? Operands[0] : WorldBuilderNumbers::Work(OutResult, Step.Operation, Operands[Index]);
			(void)WorldBuilderNumbers::Add(Wait, EField::Seconds, Step);
		}
		return Wait;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15FormulaTest, "RTS.WorldBuilder.Attack15.FormulaReadsAsItWorks",
	WorldBuilderAttack15NumbersPrivate::Flags)

/**
 * The player reads a calculated number in the line of the trigger and works it out as learned at school. The match has to come to the same
 * number, also with numbers below zero.
 */
bool FWorldBuilderAttack15FormulaTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15NumbersPrivate;
	constexpr int32 Operations = static_cast<int32>(EOperation::Count);
	constexpr int32 Formulas = Operations * Operations * Operations;
	constexpr double Nearly = 0.0001;
	const int32 Numbers[][4] = {{20, 5, 3, 2}, {-7, 4, -2, 9}};
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	TArray<FString> Wrong;
	for (int32 Index = 0; Index < Formulas * static_cast<int32>(UE_ARRAY_COUNT(Numbers)); ++Index)
	{
		double Result = 0.0;
		const FWorldBuilderStatement Wait = MakeWaitWith(MakeArrayView(Numbers[Index / Formulas]), Index % Formulas, Result);
		const FString Text = WorldBuilderFormulaTexts::Get(*Map, Catalog, Wait, EField::Seconds, nullptr).ToString();
		const TOptional<double> Read = FReader(Text).Read();
		if (not Read || not FMath::IsNearlyEqual(*Read, Result, Nearly))
		{
			Wrong.Add(FString::Printf(TEXT("\"%s\" reads as %s and works out as %.3f"), *Text,
			                          Read ? *FString::Printf(TEXT("%.3f"), *Read) : TEXT("nothing"), Result));
		}
	}
	TestEqual(FString::Printf(TEXT("Formulas that read as another number than the match gets, such as %s"),
	                          Wrong.IsEmpty() ? TEXT("none") : *Wrong[0]), Wrong.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack15HalfTest, "RTS.WorldBuilder.Attack15.CalculatingKeepsHalfMinutes",
	WorldBuilderAttack15NumbersPrivate::Flags)

/**
 * An event happens after 2:30, a step of its slider. The player opens the calculation and takes "Fixed number", to add something to it
 * later. The calculation should begin with what stood there, but the half minute is gone: 2:30 has become 3 minutes.
 */
bool FWorldBuilderAttack15HalfTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack15NumbersPrivate;
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	for (const float Minutes : {3.f, 2.5f, 0.5f})
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		FWorldBuilderStatement Later = MakeStatement(EKind::TimePassed);
		Later.Minutes = Minutes;
		Map->Mission.Triggers = {MakeTrigger(1, {Later}, {MakeStatement(EKind::WinMatch)})};
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(*Map, Catalog, [](FWorldBuilderEdit&&) {});
		FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
		Commands.SelectTrigger(1);
		Commands.SelectStatement({ERole::Event, 0});
		TestTrue(TEXT("The time can be calculated"), Commands.AddStep(EField::Minutes, EKind::FixedNumber));
		const FWorldBuilderStatement Filled = WorldBuilderNumbers::Fill(Map->Mission.Triggers[0].Events[0],
			[](const FWorldBuilderStatement& Source) { return static_cast<double>(Source.GetNumber(EField::Value)); });
		TestEqual(FString::Printf(TEXT("Minutes after \"Fixed number\" was chosen for a time of %.1f"), Minutes), Filled.Minutes, Minutes);
	}
	return true;
}

#endif
