// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Containers/StringConv.h"

/** Shortening what a player typed. A sign such as an emoji takes two characters, and half of one becomes another sign in a file. */
namespace WorldBuilderTextCut
{
	/** Keeps at most this many characters, and never half a sign at the end. */
	inline void Shorten(FString& Text, const int32 MaxLength)
	{
		if (Text.Len() <= MaxLength)
		{
			return;
		}
		Text.LeftInline(MaxLength);
		if (not Text.IsEmpty() && StringConv::IsHighSurrogate(Text[Text.Len() - 1]))
		{
			Text.LeftChopInline(1);
		}
	}

	inline FString Left(FString Text, const int32 MaxLength)
	{
		Shorten(Text, MaxLength);
		return Text;
	}

	/** @return Whether a sign turns the direction of the text around it, up to the end of the line. */
	inline bool GetTurnsText(const TCHAR Sign)
	{
		return (Sign >= 0x202A && Sign <= 0x202E) || (Sign >= 0x2066 && Sign <= 0x2069);
	}

	/** Takes out what no player types in a name: ends of lines and other signs that move the text around them. */
	inline void MakeOneLine(FString& Text)
	{
		constexpr TCHAR FirstLetter = 0x20;
		FString Line;
		for (const TCHAR Sign : Text)
		{
			const bool bIsControl = Sign < FirstLetter || (Sign >= 0x7F && Sign < 0xA0) || Sign == 0x2028 || Sign == 0x2029;
			if (not GetTurnsText(Sign))
			{
				Line.AppendChar(bIsControl ? TEXT(' ') : Sign);
			}
		}
		Text = Line.TrimStartAndEnd();
	}

	/** A changed file can hold a character that ends the text wherever it is shown, but not in its length. */
	inline FString MakeFromFile(const TArray<uint8>& Utf8)
	{
		const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Utf8.GetData()), Utf8.Num());
		FString Text(Converted.Length(), Converted.Get());
		int32 End = INDEX_NONE;
		if (Text.FindChar(TEXT('\0'), End))
		{
			Text.LeftInline(End);
		}
		return Text;
	}
}
