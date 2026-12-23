// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ForgeMeltNetwork.h"

/** @brief How far metal has run in one channel. */
struct FForgeMeltChannelFlow
{
	int32 ChannelId = INDEX_NONE;
	// Metal lies in the channel from its start to here.
	double WetLength = 0.0;
	// Metal is let in at the start now. When it is not, what lies in the channel cools.
	bool bIsFed = false;
	// 1 glows and runs, 0 is set hard.
	double Heat = 0.0;
};

/**
 * @brief Runs metal through a network over time. Only for display and for telling whether a mould gets metal; it is not part of the
 * network, so a network can be replaced at any time and channels that stay keep their metal.
 */
class FForgeMeltFlow
{
public:
	/** Moves the metal on. Planned channels stay dry. A channel gets metal once the one before it is full up to its end. */
	void Advance(const FForgeMeltNetwork& Network, double Seconds);
	/** Fills everything that can be reached at once. */
	void FillAll(const FForgeMeltNetwork& Network);
	/** @return Null for a channel that is dry or unknown. */
	const FForgeMeltChannelFlow* Find(int32 ChannelId) const;
	/** @return Whether hot metal arrives at a node now. */
	bool GetIsNodeFed(const FForgeMeltNetwork& Network, int32 NodeId) const;
	/** @return Whether anything still changes; false when another Advance would do nothing. */
	bool GetIsMoving() const { return bM_IsMoving; }

private:
	TArray<FForgeMeltChannelFlow> M_Channels;
	bool bM_IsMoving = false;
};
