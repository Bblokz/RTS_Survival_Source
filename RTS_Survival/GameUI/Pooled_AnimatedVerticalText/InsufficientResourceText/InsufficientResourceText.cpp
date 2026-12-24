// Copyright (C) Bas Blokzijl - All rights reserved.

#include "InsufficientResourceText.h"

#include "Components/ActorComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerNotices.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace InsufficientResourceTextPrivate
{
	// Long enough for the previous text to fade out before the next one rises from the site.
	constexpr float MinTimeBetweenTexts = 5.f;
	// Lifts the text off the ground so it starts above the construction.
	constexpr float TextHeightAboveSite = 150.f;
	constexpr float TextRiseDeltaZ = 75.f;
	constexpr float TextVisibleDuration = 1.5f;
	constexpr float TextFadeOutDuration = 1.f;
	constexpr float TextWrapAt = 400.f;
}

bool FInsufficientResourceText::TryShow(
	const UObject* WorldContextObject,
	const EPlayerError PlayerError,
	const FVector& WorldLocation,
	const int32 MissingAmount)
{
	using namespace InsufficientResourceTextPrivate;
	const UWorld* World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	if (not World)
	{
		return false;
	}
	// Trainer queues pass the component paying for the field defense. Lines check their own owner before calling.
	if (FRTSPlayers::HasMatchRoles())
	{
		const UActorComponent* const Trainer = Cast<UActorComponent>(WorldContextObject);
		if (IsValid(Trainer) && not FRTSPlayers::IsActorAlliedToPlayer(
			Trainer->GetOwner(), FRTSPlayerStates::GetLocalPlayer(WorldContextObject)))
		{
			return false;
		}
	}
	const float TimeNow = World->GetTimeSeconds();
	const bool bHasShownTextBefore = M_LastShownTime >= 0.f;
	if (bHasShownTextBefore && TimeNow - M_LastShownTime < MinTimeBetweenTexts)
	{
		return false;
	}
	if (FRTSOwnerNotices::RouteShortage(WorldContextObject, PlayerError, WorldLocation, MissingAmount))
	{
		// The other player's building site: the text belongs on their screen.
		M_LastShownTime = TimeNow;
		return true;
	}
	const FString Text = GetNotEnoughResourceRichText(PlayerError, MissingAmount);
	UAnimatedTextWidgetPoolManager* TextPoolManager =
		FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(WorldContextObject);
	if (Text.IsEmpty() || not IsValid(TextPoolManager))
	{
		return false;
	}
	FRTSVerticalAnimTextSettings Settings;
	Settings.DeltaZ = TextRiseDeltaZ;
	Settings.VisibleDuration = TextVisibleDuration;
	Settings.FadeOutDuration = TextFadeOutDuration;
	M_LastShownTime = TimeNow;
	return TextPoolManager->ShowAnimatedText(
		Text,
		WorldLocation + FVector(0.f, 0.f, TextHeightAboveSite),
		false,
		TextWrapAt,
		ETextJustify::Type::Center,
		Settings);
}

int32 FInsufficientResourceText::GetMissingAmountToFinish(
	const UPlayerResourceManager& ResourceManager,
	const EPlayerError PlayerError,
	const TMap<ERTSResourceType, int32>& RemainingCost)
{
	const ERTSResourceType ShortResource = UPlayerResourceManager::GetShortResourceOfPlayerError(PlayerError);
	const int32* RemainingAmount = RemainingCost.Find(ShortResource);
	if (ShortResource == ERTSResourceType::Resource_None || RemainingAmount == nullptr)
	{
		return 0;
	}
	int32 MissingAmount = 0;
	ResourceManager.GetShortfallForCost({{ShortResource, *RemainingAmount}}, MissingAmount);
	return MissingAmount;
}

FString FInsufficientResourceText::AppendMissingAmount(const FString& NotEnoughMessage, const int32 MissingAmount)
{
	if (MissingAmount <= 0)
	{
		return NotEnoughMessage;
	}
	return FString::Printf(TEXT("%s (%d missing)"), *NotEnoughMessage, MissingAmount);
}

FString FInsufficientResourceText::GetNotEnoughResourceRichText(const EPlayerError PlayerError,
                                                                const int32 MissingAmount)
{
	FString Message;
	switch (PlayerError)
	{
	case EPlayerError::Error_NotEnoughRadixite:
		Message = "Not Enough Radixite!";
		break;
	case EPlayerError::Error_NotEnoughMetal:
		Message = "Not Enough Metal!";
		break;
	case EPlayerError::Error_NotEnoughVehicleParts:
		Message = "Not Enough Vehicle Parts!";
		break;
	case EPlayerError::Error_NotEnoughtFuel:
		Message = "Not Enough Fuel!";
		break;
	case EPlayerError::Error_NotENoughAmmo:
		Message = "Not Enough Ammo!";
		break;
	case EPlayerError::Error_NotEnoughIntel:
		Message = "Not Enough Intel!";
		break;
	default:
		// Not a resource shortfall: nothing to tell at the construction site.
		return FString();
	}
	return FRTSRichTextConverter::MakeRTSRich(AppendMissingAmount(Message, MissingAmount), ERTSRichText::Text_Bad14);
}
