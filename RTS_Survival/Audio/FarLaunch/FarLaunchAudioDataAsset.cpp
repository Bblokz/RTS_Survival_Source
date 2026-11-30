// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FarLaunchAudioDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

namespace FarLaunchAudioValidation
{
	void ValidateLayers(const TMap<TObjectPtr<USoundBase>, FFarLaunchSound>& Layers,
	                    const TMap<EFarLaunchSizeClass, FFarLaunchSizeClassAudio>& Classes, const TCHAR* Kind,
	                    FDataValidationContext& Context, EDataValidationResult& Result)
	{
		for (const TPair<TObjectPtr<USoundBase>, FFarLaunchSound>& Pair : Layers)
		{
			if (not IsValid(Pair.Key) || not IsValid(Pair.Value.FarSound))
			{
				Context.AddError(FText::FromString(FString(Kind) + TEXT(" far layer entry has no sound or no far sound.")));
				Result = EDataValidationResult::Invalid;
				continue;
			}
			const FFarLaunchSizeClassAudio* const ClassAudio = Classes.Find(Pair.Value.SizeClass);
			if (ClassAudio == nullptr || not IsValid(ClassAudio->NearAttenuation)
				|| not IsValid(ClassAudio->FarAttenuation))
			{
				Context.AddError(FText::FromString(Pair.Key->GetName() + TEXT(": its size class has no near/far attenuation in ")
					+ Kind + TEXT(" size classes.")));
				Result = EDataValidationResult::Invalid;
			}
		}
	}
}

EDataValidationResult UFarLaunchAudioDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	FarLaunchAudioValidation::ValidateLayers(FarLayersByLaunchSound, SizeClasses, TEXT("Launch"), Context, Result);
	FarLaunchAudioValidation::ValidateLayers(FarLayersByImpactSound, ImpactSizeClasses, TEXT("Impact"), Context, Result);
	return Result;
}
#endif
