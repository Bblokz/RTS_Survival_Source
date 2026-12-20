#pragma once

#include "Components/AudioComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"

namespace CoopBerlinSpeech
{
	// RTSLocalAudio binds playback progress only on the controller's shared portrait/announcer component.
	inline UAudioComponent* FindVoice(ACPPController& Viewer)
	{
		auto* Audio = Viewer.GetPlayerAudioController();
		if (not IsValid(Audio))
		{
			return nullptr;
		}
		const TInlineComponentArray<UAudioComponent*> Components(&Viewer);
		for (auto* Component : Components)
		{
			if (IsValid(Component) && Component->OnAudioPlaybackPercentNative.IsBoundToObject(Audio))
			{
				return Component;
			}
		}
		return nullptr;
	}
}
