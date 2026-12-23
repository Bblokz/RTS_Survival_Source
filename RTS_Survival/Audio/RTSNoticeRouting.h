// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"

struct FRTSNetEventPlayArgs;
enum class EAnnouncerVoiceLineType : uint8;
enum class EBridgeSiteIssue : uint8;

namespace RTSNoticeRouting
{
	inline void Count(const UWorld* World, const TCHAR* Name)
	{
#if RTS_WITH_MAP_TESTS
		if (FRTSNetRole::GetIsNetworkedMatch(World))
		{
			FRTSNetSmokeEventLines::Sound(World, FName(Name));
		}
#endif
	}

	bool RouteAnnouncer(const UActorComponent& Manager, uint8 Line);
	bool RouteResearch(const UActorComponent& Manager, const AActor* Source, uint8 Technology);
	bool RouteTraining(const AActor& Trained);
	/**
	 * @brief Tell the player whose unit it is, on whichever machine that player sits.
	 * @param Unit Unit the line is about; it may be dying.
	 * @param Line Announcer line.
	 * @return Whether the caller must play the line here.
	 */
	bool RouteUnitAnnouncer(const AActor& Unit, EAnnouncerVoiceLineType Line);
	/** @brief Lines about the whole mission: also send them to every other human player. */
	void TellOtherPlayers(UWorld* World, EAnnouncerVoiceLineType Line);
	/** @brief Shows the owner of a bridge layer why its order is refused, on whichever machine that player sits. */
	void ShowBridgeRefusal(const AActor& BridgeLayer, EBridgeSiteIssue Issue);
	void Play(const FRTSNetEventPlayArgs& Args);
}
