// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderVariableText.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderEventValues.h"
#include "WorldBuilderTextCut.h"
#include "WorldBuilderTrigger.h"
#include "WorldBuilderVariable.h"

#define LOCTEXT_NAMESPACE "WorldBuilderVariableText"

namespace WorldBuilderVariableTextsPrivate
{
	// From the area of Unicode that never gets a meaning.
	constexpr TCHAR Open = static_cast<TCHAR>(0xE0F0);
	constexpr TCHAR Close = static_cast<TCHAR>(0xE0F1);

	// The marks of what an event was about.
	constexpr int32 CauseId = WorldBuilderTriggerLimits::MaxId + 1;
	constexpr int32 AttackerId = CauseId + 1;
	// With the number of an action added: the units that it has brought.
	constexpr int32 FirstMadeId = AttackerId;
	constexpr int32 PickedId = FirstMadeId + WorldBuilderTriggerLimits::MaxId + 1;
	constexpr int32 LastMark = PickedId;

	FString MakeName(const FString& Name)
	{
		return FString::Printf(TEXT("[%s]"), *Name);
	}

	FString MakeNameOfEvent(const FWorldBuilderTrigger* const Trigger, const int32 Key)
	{
		constexpr bool bIsPlace = false;
		return MakeName(WorldBuilderEventValues::Describe(Trigger, Key, bIsPlace).Name.ToString());
	}

	/** @return What a text can name of the events and actions of a trigger. */
	TArray<int32> ListEventKeys(const FWorldBuilderTrigger* const Trigger)
	{
		TArray<int32> Keys = {WorldBuilderFields::Cause, WorldBuilderFields::Attacker};
		for (const FWorldBuilderEventValue& Value : Trigger ? WorldBuilderEventValues::ListMade(*Trigger) : TArray<FWorldBuilderEventValue>())
		{
			Keys.AddUnique(Value.Key);
		}
		return Keys;
	}

	/** @return The name of a variable in the text of a trigger: another one than its own when an event value is called the same. */
	FString MakeNameOfVariable(const FWorldBuilderVariable& Variable, const TArray<FWorldBuilderVariable>& Variables,
	                           const FWorldBuilderTrigger* const Trigger, const TArray<int32>& EventKeys)
	{
		const auto GetIsOfEvent = [&](const FString& Name)
		{
			return EventKeys.ContainsByPredicate([&](const int32 Key) { return MakeNameOfEvent(Trigger, Key) == MakeName(Name); });
		};
		FString Name = Variable.Name;
		bool bIsTaken = GetIsOfEvent(Name);
		while (bIsTaken)
		{
			Name = FText::Format(LOCTEXT("NameOfVariable", "{0} (variable)"), FText::FromString(Name)).ToString();
			bIsTaken = GetIsOfEvent(Name) || Variables.ContainsByPredicate([&](const FWorldBuilderVariable& Other)
			{
				return Other.Id != Variable.Id && Other.Name == Name;
			});
		}
		return MakeName(Name);
	}

	/**
	 * @param Start Where the first character of a mark stands.
	 * @param OutEnd Behind the mark, when there is one.
	 * @return The id in a mark that begins here, or INDEX_NONE for every other text.
	 */
	int32 ReadMark(const FString& Text, const int32 Start, int32& OutEnd)
	{
		int32 Id = 0;
		int32 At = Start + 1;
		while (At < Text.Len() && Text[At] >= TEXT('0') && Text[At] <= TEXT('9') && Id <= LastMark)
		{
			constexpr int32 Ten = 10;
			Id = Id * Ten + (Text[At] - TEXT('0'));
			++At;
		}
		const bool bIsMark = Id > 0 && Id <= LastMark && At < Text.Len() && Text[At] == Close;
		OutEnd = At + 1;
		return bIsMark ? Id : INDEX_NONE;
	}
}

FString WorldBuilderVariableTexts::MakeMark(const int32 Id)
{
	using namespace WorldBuilderVariableTextsPrivate;
	return FString::Printf(TEXT("%c%d%c"), Open, Id, Close);
}

int32 WorldBuilderVariableTexts::GetIdOfEvent(const int32 Key)
{
	using namespace WorldBuilderVariableTextsPrivate;
	const int32 Made = WorldBuilderFields::GetMadeOf(Key);
	if (Made != INDEX_NONE)
	{
		return FirstMadeId + Made;
	}
	return Key == WorldBuilderFields::Attacker ? AttackerId : Key == WorldBuilderFields::Picked ? PickedId : CauseId;
}

int32 WorldBuilderVariableTexts::GetEventKey(const int32 Id)
{
	using namespace WorldBuilderVariableTextsPrivate;
	if (Id == AttackerId)
	{
		return WorldBuilderFields::Attacker;
	}
	if (Id == PickedId)
	{
		return WorldBuilderFields::Picked;
	}
	if (Id > FirstMadeId && Id < PickedId)
	{
		return WorldBuilderFields::GetKeyOfMade(Id - FirstMadeId);
	}
	return Id == CauseId ? WorldBuilderFields::Cause : INDEX_NONE;
}

FString WorldBuilderVariableTexts::Replace(const FString& Text, const TFunctionRef<TOptional<FString>(int32 Place, int32 Id)> Write)
{
	using namespace WorldBuilderVariableTextsPrivate;
	int32 First = INDEX_NONE;
	if (not Text.FindChar(Open, First))
	{
		// Most texts name nothing, and a full map has thousands of them.
		return Text;
	}
	FString Written;
	int32 Marks = 0;
	int32 At = 0;
	while (At < Text.Len())
	{
		int32 End = At + 1;
		const int32 Id = Text[At] == Open ? ReadMark(Text, At, End) : INDEX_NONE;
		End = Id == INDEX_NONE ? At + 1 : End;
		const TOptional<FString> Wanted = Id == INDEX_NONE ? TOptional<FString>() : Write(Marks++, Id);
		Written += Wanted.Get(Text.Mid(At, End - At));
		At = End;
	}
	return Written;
}

TArray<int32> WorldBuilderVariableTexts::ListIds(const FString& Text)
{
	TArray<int32> Ids;
	(void)Replace(Text, [&Ids](int32, const int32 Id)
	{
		Ids.Add(Id);
		return TOptional<FString>();
	});
	return Ids;
}

FString WorldBuilderVariableTexts::Fill(const FString& Text, const TArray<FString>& Words)
{
	return Replace(Text, [&Words](const int32 Place, int32)
	{
		return TOptional<FString>(Words.IsValidIndex(Place) ? Words[Place] : FString());
	});
}

FString WorldBuilderVariableTexts::FillStart(const FString& Text, const TArray<FWorldBuilderVariable>& Variables)
{
	return Replace(Text, [&Variables](int32, const int32 Id)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Variables, Id);
		switch (Variable ? Variable->Type : EWorldBuilderVariableType::Point)
		{
		case EWorldBuilderVariableType::Number: return TOptional<FString>(FString::FromInt(Variable->Start));
		case EWorldBuilderVariableType::YesNo: return TOptional<FString>(WorldBuilderVariables::GetYesNo(Variable->Start != 0));
		case EWorldBuilderVariableType::Text: return TOptional<FString>(Variable->StartText);
		default: return TOptional<FString>(FString());
		}
	});
}

FString WorldBuilderVariableTexts::FillNames(const FString& Text, const TArray<FWorldBuilderVariable>& Variables,
                                             const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderVariableTextsPrivate;
	return Replace(Text, [&Variables, Trigger](int32, const int32 Id)
	{
		const int32 EventKey = GetEventKey(Id);
		if (EventKey != INDEX_NONE)
		{
			return TOptional<FString>(MakeNameOfEvent(Trigger, EventKey));
		}
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Variables, Id);
		return Variable ? TOptional<FString>(MakeNameOfVariable(*Variable, Variables, Trigger, ListEventKeys(Trigger))) : TOptional<FString>();
	});
}

FString WorldBuilderVariableTexts::ReadNames(const FString& Typed, const TArray<FWorldBuilderVariable>& Variables,
                                             const FWorldBuilderTrigger* const Trigger)
{
	using namespace WorldBuilderVariableTextsPrivate;
	FString Text = Typed;
	const TArray<int32> Keys = ListEventKeys(Trigger);
	for (const FWorldBuilderVariable& Variable : Variables)
	{
		// A place has no name to write.
		if (not Variable.Name.IsEmpty() && Variable.Type != EWorldBuilderVariableType::Point)
		{
			Text.ReplaceInline(*MakeNameOfVariable(Variable, Variables, Trigger, Keys), *MakeMark(Variable.Id));
		}
	}
	for (const int32 Key : Keys)
	{
		Text.ReplaceInline(*MakeNameOfEvent(Trigger, Key), *MakeMark(GetIdOfEvent(Key)));
	}
	return Text;
}

void WorldBuilderVariableTexts::Shorten(FString& Text, const int32 MaxLength)
{
	using namespace WorldBuilderVariableTextsPrivate;
	if (Text.Len() <= MaxLength)
	{
		return;
	}
	WorldBuilderTextCut::Shorten(Text, MaxLength);
	int32 LastOpen = INDEX_NONE;
	int32 End = 0;
	const bool bHasOpen = Text.FindLastChar(Open, LastOpen);
	// Words behind it mean that it never was a mark, so nothing was cut through.
	const bool bEndsInNumber = bHasOpen && not Algo::AnyOf(Text.RightChop(LastOpen + 1), [](const TCHAR Sign)
	{
		return Sign != TEXT('\0') && not FChar::IsDigit(Sign);
	});
	if (bEndsInNumber && ReadMark(Text, LastOpen, End) == INDEX_NONE)
	{
		Text.LeftInline(LastOpen);
	}
}

void WorldBuilderVariableTexts::ForgetMissing(FString& Text, const TArray<FWorldBuilderVariable>& Variables)
{
	int32 First = INDEX_NONE;
	if (not Text.FindChar(WorldBuilderVariableTextsPrivate::Open, First))
	{
		return;
	}
	Text = Replace(Text, [&Variables](int32, const int32 Id)
	{
		const bool bIsThere = GetEventKey(Id) != INDEX_NONE || WorldBuilderVariables::Find(Variables, Id);
		return bIsThere ? TOptional<FString>() : TOptional<FString>(FString());
	});
}

#undef LOCTEXT_NAMESPACE
