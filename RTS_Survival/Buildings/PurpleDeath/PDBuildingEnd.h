// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** What the living buildings of the Purple Death share: their death lasts longer than their health, and they make sounds. */
namespace PDBuilding
{
	/** @brief For the seconds in which a building without health still falls together. */
	void HideHealthBar(const AActor& Building);

	/** @brief Destroys the building and puts the husk in its place. @param OnHuskSpawned Told right after it stands there. */
	void LeaveHusk(AActor& Building, const TSoftClassPtr<AActor>& HuskClass, TFunction<void(AActor*)> OnHuskSpawned = nullptr);

	struct FSoundSettings
	{
		USoundAttenuation* Attenuation = nullptr;
		USoundConcurrency* Concurrency = nullptr;
		float Volume = 1.f;
	};

	/** @brief Plays nothing for a building in the fog of war, which the sound would give away. @param LocalPlace In the space of the building. */
	void PlaySound(const AActor& Building, USoundBase* Sound, const FVector& LocalPlace, const FSoundSettings& Settings);
}
