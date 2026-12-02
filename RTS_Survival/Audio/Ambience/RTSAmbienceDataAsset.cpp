// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSAmbienceDataAsset.h"

#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "RTSAmbienceDataAsset"

EDataValidationResult URTSAmbienceDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	const bool bIsPlaylist = BedTracks.Num() > 1;
	for (const TObjectPtr<USoundBase>& Track : BedTracks)
	{
		if (not IsValid(Track))
		{
			Context.AddWarning(LOCTEXT("EmptyBedTrack", "Bed Tracks has an empty entry; it is skipped."));
			continue;
		}
		// A looping wave still plays one pass in a playlist; any other looping sound never hands over to the next track.
		if (bIsPlaylist && Track->IsLooping() && not Track->IsA<USoundWave>())
		{
			Context.AddError(FText::Format(
				LOCTEXT("LoopingBedTrack", "Bed track {0} loops forever, so the tracks after it never play. Remove its "
				        "Looping node or use it as the only track."),
				FText::FromString(Track->GetName())));
			Result = EDataValidationResult::Invalid;
		}
		if (not Track->IsPlayWhenSilent())
		{
			Context.AddWarning(FText::Format(
				LOCTEXT("BedNotPlayWhenSilent", "Bed track {0}: set Virtualization Mode to Play When Silent, so the bed "
				        "keeps its place while the Ambience volume slider is at zero."),
				FText::FromString(Track->GetName())));
		}
	}
	for (const FRTSAmbienceOneShotGroup& Group : OneShotGroups)
	{
		for (const TObjectPtr<USoundBase>& Sound : Group.Sounds)
		{
			if (not IsValid(Sound) || not Sound->IsLooping())
			{
				continue;
			}
			Context.AddError(FText::Format(
				LOCTEXT("LoopingOneShot", "One-shot group {0}: {1} is set to loop and would never end; it is not played."),
				FText::FromName(Group.GroupName), FText::FromString(Sound->GetName())));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}

#undef LOCTEXT_NAMESPACE
#endif
