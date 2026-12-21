#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace RTSLan
{
	// A bare PC name looks like a map to FURL, and PC:port looks like a protocol.
	constexpr auto TravelPrefix = TEXT("unreal://");
	FString ParseAddress(const FString& Input);
	TArray<FString> HostAddresses(UWorld& World);
	FString LastAddress();
	void RememberAddress(const FString& Input);
	FString Key();
	bool MatchesKey(const FString& Options);
	/**
	 * @brief Require an unambiguous target before admitting either kind of guest.
	 * @param Options Login options from the remote connection.
	 * @param Lobby Current open lobby after the game mode checks seat availability.
	 * @return True for a matching version and either the current ID or an explicit direct join.
	 */
	bool Compatible(const FString& Options, FGuid Lobby);
}
