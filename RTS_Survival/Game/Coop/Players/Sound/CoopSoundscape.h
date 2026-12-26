// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FRTSDynamicMusicProfile;

/**
 * @brief The ambience and the battle music of a co-op match on one PC. No co-op map has a mission manager that starts
 * them, so the HUD of each map does it with this, on both PCs.
 */
struct FCoopSoundscape
{
	/** @return Silence when calm, tension in combat, the orchestra in intense combat. */
	static FRTSDynamicMusicProfile MakeBattleProfile();

	/** Safe to call every frame. Leaves alone what the map already plays. */
	void Start(const UWorld& World);
	/** Fades both out. Does nothing when this has not started them. */
	void Stop(const UWorld& World);

	bool GetIsActive() const { return bM_IsActive; }

private:
	bool bM_IsActive = false;
};
