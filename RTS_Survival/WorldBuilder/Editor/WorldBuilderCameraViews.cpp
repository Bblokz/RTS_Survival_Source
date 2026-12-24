// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCameraViews.h"

#include "Misc/ConfigCacheIni.h"

namespace WorldBuilderCameraViewsPrivate
{
	const TCHAR* const Section = TEXT("WorldBuilderCameraViews");
	const TCHAR* const Separator = TEXT(" ");
	constexpr int32 NumberCount = 5;
	// The settings do not grow for ever; the maps that were kept first go first.
	constexpr int32 MostKept = 200;
	constexpr float FlightSeconds = 0.35f;

	FString GetKey(const FGuid& MapId, const int32 Slot)
	{
		return FString::Printf(TEXT("%s_%d"), *MapId.ToString(EGuidFormats::Digits), Slot);
	}

	/** Makes room for one more. */
	void DropOldest()
	{
		TArray<FString> Lines;
		GConfig->GetSection(Section, Lines, GGameUserSettingsIni);
		for (int32 Index = 0; Index <= Lines.Num() - MostKept; ++Index)
		{
			FString Key;
			FString Value;
			if (Lines[Index].Split(TEXT("="), &Key, &Value))
			{
				GConfig->RemoveKey(Section, *Key, GGameUserSettingsIni);
			}
		}
	}
}

FString WorldBuilderCameraViews::ToText(const FWorldBuilderView& View)
{
	return FString::Printf(TEXT("%.1f %.1f %.2f %.2f %.1f"), View.Focus.X, View.Focus.Y, View.Yaw, View.Pitch, View.DistanceCm);
}

TOptional<FWorldBuilderView> WorldBuilderCameraViews::FromText(const FString& Text)
{
	using namespace WorldBuilderCameraViewsPrivate;
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, Separator);
	const bool bIsDamaged = Parts.Num() != NumberCount || Parts.ContainsByPredicate([](const FString& Part)
	{
		return not Part.IsNumeric();
	});
	if (bIsDamaged)
	{
		return TOptional<FWorldBuilderView>();
	}
	FWorldBuilderView View;
	View.Focus = FVector2D(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]));
	View.Yaw = FCString::Atof(*Parts[2]);
	View.Pitch = FCString::Atof(*Parts[3]);
	View.DistanceCm = FCString::Atof(*Parts[4]);
	return View;
}

void WorldBuilderCameraViews::Keep(const FGuid& MapId, const int32 Slot, const FWorldBuilderView& View)
{
	using namespace WorldBuilderCameraViewsPrivate;
	if (not GConfig)
	{
		return;
	}
	const FString Key = GetKey(MapId, Slot);
	// Written anew it is the youngest line, so it stays the longest.
	GConfig->RemoveKey(Section, *Key, GGameUserSettingsIni);
	// First, because a new line can take the place of a removed one and would then look like the oldest.
	DropOldest();
	GConfig->SetString(Section, *Key, *ToText(View), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

TOptional<FWorldBuilderView> WorldBuilderCameraViews::Find(const FGuid& MapId, const int32 Slot)
{
	using namespace WorldBuilderCameraViewsPrivate;
	FString Text;
	const bool bIsKept = GConfig && GConfig->GetString(Section, *GetKey(MapId, Slot), Text, GGameUserSettingsIni);
	return bIsKept ? FromText(Text) : TOptional<FWorldBuilderView>();
}

void WorldBuilderCameraViews::Forget(const FGuid& MapId)
{
	using namespace WorldBuilderCameraViewsPrivate;
	if (not GConfig)
	{
		return;
	}
	for (int32 Slot = 0; Slot < SlotCount; ++Slot)
	{
		GConfig->RemoveKey(Section, *GetKey(MapId, Slot), GGameUserSettingsIni);
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FWorldBuilderCameraFlight::Start(const FWorldBuilderView& From, const FWorldBuilderView& To)
{
	M_From = From;
	M_To = To;
	M_Seconds = 0.f;
	bM_IsFlying = true;
}

FWorldBuilderView FWorldBuilderCameraFlight::Advance(const float DeltaSeconds)
{
	using namespace WorldBuilderCameraViewsPrivate;
	M_Seconds += DeltaSeconds;
	if (M_Seconds >= FlightSeconds)
	{
		Stop();
		return M_To;
	}
	return WorldBuilderShots::Blend(M_From, M_To, FMath::SmoothStep(0.f, FlightSeconds, M_Seconds));
}

FWorldBuilderViewOptions FWorldBuilderKeptView::GetFor(const FGuid& OpenedMap) const
{
	FWorldBuilderViewOptions Wanted = Options;
	if (OpenedMap != MapId)
	{
		Wanted.ShowAll();
	}
	return Wanted;
}
