#pragma once

#include "CoreMinimal.h"

/** @brief One rule set for the name a player types, the name sent to another PC and the name read from a listing. */
namespace RTSPlayerName
{
	constexpr int32 MaxLength = 16;

	// What the text box may hold while typing: no forbidden characters, no leading or double spaces, never too long.
	FString Filter(const FString& Input);

	// The filtered name without a space at the end; empty when it holds no letter or digit.
	FString Clean(const FString& Input);

	// Plain hex, so spaces, accents and other scripts survive a travel URL.
	FString Encode(const FString& Name);

	// Empty for anything that Encode cannot have made.
	FString Decode(const FString& Code);

	// The name saved on this PC, empty until the player has chosen one.
	FString Saved();

	// Cleans and saves; refuses a name without a letter or digit.
	bool Save(const FString& Input);
}
