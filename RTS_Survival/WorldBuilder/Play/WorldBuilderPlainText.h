// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** For the widgets of the game that read marks like <b>: the words of a map maker have none. */
namespace WorldBuilderPlainText
{
	inline FText Make(const FString& Text)
	{
		return FText::FromString(Text.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;")));
	}
}
