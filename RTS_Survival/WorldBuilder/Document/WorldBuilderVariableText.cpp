// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderVariableText.h"

#include "WorldBuilderTrigger.h"
#include "WorldBuilderVariable.h"

namespace WorldBuilderVariableTextsPrivate
{
	// From the area of Unicode that never gets a meaning.
	constexpr TCHAR Open = static_cast<TCHAR>(0xE0F0);
	constexpr TCHAR Close = static_cast<TCHAR>(0xE0F1);

	FString MakeName(const FWorldBuilderVariable& Variable)
	{
		return FString::Printf(TEXT("[%s]"), *Variable.Name);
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
		while (At < Text.Len() && Text[At] >= TEXT('0') && Text[At] <= TEXT('9') && Id <= WorldBuilderTriggerLimits::MaxId)
		{
			constexpr int32 Ten = 10;
			Id = Id * Ten + (Text[At] - TEXT('0'));
			++At;
		}
		const bool bIsMark = Id > 0 && Id <= WorldBuilderTriggerLimits::MaxId && At < Text.Len() && Text[At] == Close;
		OutEnd = At + 1;
		return bIsMark ? Id : INDEX_NONE;
	}
}

FString WorldBuilderVariableTexts::MakeMark(const int32 Id)
{
	using namespace WorldBuilderVariableTextsPrivate;
	return FString::Printf(TEXT("%c%d%c"), Open, Id, Close);
}

FString WorldBuilderVariableTexts::Replace(const FString& Text, const TFunctionRef<TOptional<FString>(int32 Place, int32 Id)> Write)
{
	using namespace WorldBuilderVariableTextsPrivate;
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

FString WorldBuilderVariableTexts::Fill(const FString& Text, const TArray<int32>& Values)
{
	return Replace(Text, [&Values](const int32 Place, int32)
	{
		return TOptional<FString>(FString::FromInt(Values.IsValidIndex(Place) ? Values[Place] : 0));
	});
}

FString WorldBuilderVariableTexts::FillStart(const FString& Text, const TArray<FWorldBuilderVariable>& Variables)
{
	return Replace(Text, [&Variables](int32, const int32 Id)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Variables, Id);
		return TOptional<FString>(FString::FromInt(Variable ? Variable->Start : 0));
	});
}

FString WorldBuilderVariableTexts::FillNames(const FString& Text, const TArray<FWorldBuilderVariable>& Variables)
{
	return Replace(Text, [&Variables](int32, const int32 Id)
	{
		const FWorldBuilderVariable* const Variable = WorldBuilderVariables::Find(Variables, Id);
		return Variable ? TOptional<FString>(WorldBuilderVariableTextsPrivate::MakeName(*Variable)) : TOptional<FString>();
	});
}

FString WorldBuilderVariableTexts::ReadNames(const FString& Typed, const TArray<FWorldBuilderVariable>& Variables)
{
	FString Text = Typed;
	for (const FWorldBuilderVariable& Variable : Variables)
	{
		if (not Variable.Name.IsEmpty())
		{
			Text.ReplaceInline(*WorldBuilderVariableTextsPrivate::MakeName(Variable), *MakeMark(Variable.Id));
		}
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
	Text.LeftInline(MaxLength);
	int32 LastOpen = INDEX_NONE;
	int32 End = 0;
	if (Text.FindLastChar(Open, LastOpen) && ReadMark(Text, LastOpen, End) == INDEX_NONE)
	{
		Text.LeftInline(LastOpen);
	}
}

void WorldBuilderVariableTexts::ForgetMissing(FString& Text, const TArray<FWorldBuilderVariable>& Variables)
{
	Text = Replace(Text, [&Variables](int32, const int32 Id)
	{
		return WorldBuilderVariables::Find(Variables, Id) ? TOptional<FString>() : TOptional<FString>(FString());
	});
}
