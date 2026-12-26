// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ACPPController;
class UCoopCueCatalogue;

/** @brief Plays a line through the portrait of the player: with its recording, or as typed words while there is none. */
class FCoopParisVoice
{
public:
	void Start(ACPPController& Viewer, const UCoopCueCatalogue* Catalogue);
	/** @return Whether any portrait or announcer line plays, also one that did not come from here. */
	bool GetIsSpeaking() const;
	/** Cuts off what plays. */
	void Play(uint16 Cue);
	void Stop();
	/** Takes the last line of this class off the screen, and nothing else. */
	void StopOwn();

private:
	TWeakObjectPtr<ACPPController> M_Viewer;
	TWeakObjectPtr<const UCoopCueCatalogue> M_Catalogue;
	bool bM_HasStartedLine = false;
};
