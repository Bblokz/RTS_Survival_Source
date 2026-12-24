// Copyright (C) Bas Blokzijl - All rights reserved.

// UW_Mission's description typewriter: the first time a mission's description shows it types in letter by letter
// while one randomly picked typing loop replays back to back. See Source/Docs/UI/MissionObjectivePlates.md.
#include "RTS_Survival/Missions/MissionWidgets/W_Mission.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/GameUI/InfoTakeover/PauseSafeProtoRichTextBlock.h"
#include "RTS_Survival/Missions/MissionWidgets/ObjectivePlate/MissionObjectivePlateSettings.h"
#include "RTS_Survival/Units/Variants/UnitVariantPresentationLibrary.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace MissionDescriptionTypewriter
{
	constexpr float TwoSecondsTyping = 2.f;
	constexpr float ThreeSecondsTyping = 3.f;
	// Below this Proto prints several letters per frame anyway.
	constexpr float MinLetterInterval = 0.002f;
	constexpr float SoundFadeOutSeconds = 0.12f;
	// Longer than the last letters take to fade in after the print has ended.
	constexpr float LetterFadeSeconds = 2.f;
}

void UW_Mission::NativeDestruct()
{
	StopConvoyCountdown();
	bM_IsTypingDescription = false;
	StopTypewriterSound();
	StopRedrawingDescription();
	Super::NativeDestruct();
}

void UW_Mission::SetDescriptionText(const FText& Description)
{
	// Proto types only tagged runs; DT_AnimatedRichText has no "text" row, so <text> keeps the Default look.
	const FText TypewriterText = UPauseSafeProtoRichTextBlock::MakeTypewriterText(Description);
	if (M_RichDescription->GetText().EqualTo(TypewriterText))
	{
		return;
	}
	// A refresh mid-typing would leave Proto's print blocks on the old text.
	FinishDescriptionTypewriter();
	M_RichDescription->SetText(TypewriterText);
}

void UW_Mission::TryStartDescriptionTypewriter(const EMissionTextSpeed TextSpeed)
{
	// Hidden UI would type with nobody watching; OnHideAllGameUI retries when the UI comes back.
	if (bM_HasTypedDescription || bM_IsTypingDescription || bM_WasHiddenByAllGameUI || not bM_IsInUse
		|| not GetIsExpandedState() || not GetIsValidRichTextBlocks())
	{
		return;
	}
	bM_HasTypedDescription = true;
	// Proto stops an empty print without its finish event.
	if (M_RichDescription->GetText().IsEmpty())
	{
		return;
	}
	M_RichDescription->SetPrintLetterIntervalOverride(
		GetDescriptionLetterInterval(M_RichDescription->GetText(), TextSpeed));
	M_RichDescription->OnFinishLetterByLetterPrint.AddUniqueDynamic(this, &UW_Mission::HandleDescriptionPrintFinished);
	bM_IsTypingDescription = true;
	M_TypewriterLoopSound = PickTypewriterLoopSound();
	PlayTypewriterLoopSound();
	RedrawDescriptionEveryFrame();
	M_RichDescription->PrintLetterByLetter();
	UE_LOG(LogTemp, Log, TEXT("MISSION_TYPEWRITER %s typing (%.3f s per letter, loop %s, printing %d)"), *GetName(),
	       M_RichDescription->PrintLetterInterval, *GetNameSafe(M_TypewriterLoopSound),
	       M_RichDescription->IsLetterByLetterPrintInProgress() ? 1 : 0);
	if (not M_RichDescription->IsLetterByLetterPrintInProgress())
	{
		// Printed in one go (all letters within one interval): nothing left to type over.
		bM_IsTypingDescription = false;
		StopTypewriterSound();
		StopRedrawingAfterLetterFade();
	}
}

void UW_Mission::RedrawDescriptionEveryFrame()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StopRedrawTimer);
	}
	M_RichDescription->ForceVolatile(true);
}

void UW_Mission::StopRedrawingAfterLetterFade()
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_StopRedrawTimer, this, &UW_Mission::StopRedrawingDescription,
	                                  MissionDescriptionTypewriter::LetterFadeSeconds, false);
}

void UW_Mission::StopRedrawingDescription()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StopRedrawTimer);
	}
	if (IsValid(M_RichDescription))
	{
		M_RichDescription->ForceVolatile(false);
	}
}

void UW_Mission::FinishDescriptionTypewriter()
{
	if (not bM_IsTypingDescription)
	{
		return;
	}
	// Cleared first: ShowText broadcasts the early-stop finish event.
	bM_IsTypingDescription = false;
	bM_HasTypedDescription = true;
	if (IsValid(M_RichDescription) && M_RichDescription->IsLetterByLetterPrintInProgress())
	{
		M_RichDescription->ShowText();
	}
	StopTypewriterSound();
	StopRedrawingAfterLetterFade();
}

USoundBase* UW_Mission::PickTypewriterLoopSound() const
{
	const UMissionObjectivePlateSettings* const Settings = GetDefault<UMissionObjectivePlateSettings>();
	if (not IsValid(Settings) || Settings->DescriptionTypewriterLoopSounds.IsEmpty())
	{
		return nullptr;
	}
	const TArray<TSoftObjectPtr<USoundBase>>& LoopSounds = Settings->DescriptionTypewriterLoopSounds;
	const int32 PickedIndex = FMath::RandRange(0, LoopSounds.Num() - 1);
	USoundBase* PickedSound = LoopSounds[PickedIndex].LoadSynchronous();
	if (IsValid(PickedSound))
	{
		return PickedSound;
	}
	RTSFunctionLibrary::ReportError("Mission description typewriter loop sound failed to load: "
		+ LoopSounds[PickedIndex].ToString() + "; trying the others.");
	for (const TSoftObjectPtr<USoundBase>& LoopSound : LoopSounds)
	{
		PickedSound = LoopSound.LoadSynchronous();
		if (IsValid(PickedSound))
		{
			return PickedSound;
		}
	}
	return nullptr;
}

void UW_Mission::PlayTypewriterLoopSound()
{
	StopTypewriterSound();
	if (not IsValid(M_TypewriterLoopSound))
	{
		return;
	}
	M_TypewriterSoundComponent = UGameplayStatics::CreateSound2D(this, M_TypewriterLoopSound);
	if (not IsValid(M_TypewriterSoundComponent))
	{
		return;
	}
	// Proto types on world timers, so the sound pauses with the game instead of clattering over a frozen line.
	M_TypewriterSoundComponent->bIsUISound = false;
	M_TypewriterSoundComponent->OnAudioFinished.AddDynamic(this, &UW_Mission::HandleTypewriterSoundFinished);
	M_TypewriterSoundComponent->Play();
}

void UW_Mission::StopTypewriterSound()
{
	if (IsValid(M_TypewriterSoundComponent))
	{
		// Unbound first: the fade's end fires OnAudioFinished, which would replay the loop.
		M_TypewriterSoundComponent->OnAudioFinished.RemoveAll(this);
		M_TypewriterSoundComponent->FadeOut(MissionDescriptionTypewriter::SoundFadeOutSeconds, 0.f);
	}
	M_TypewriterSoundComponent = nullptr;
}

void UW_Mission::HandleDescriptionPrintFinished(bool bStoppedEarly)
{
	if (not bM_IsTypingDescription)
	{
		return;
	}
	bM_IsTypingDescription = false;
	StopTypewriterSound();
	StopRedrawingAfterLetterFade();
	UE_LOG(LogTemp, Log, TEXT("MISSION_TYPEWRITER %s done (stopped early %d)"), *GetName(), bStoppedEarly ? 1 : 0);
}

void UW_Mission::HandleTypewriterSoundFinished()
{
	if (not bM_IsTypingDescription)
	{
		M_TypewriterSoundComponent = nullptr;
		return;
	}
	// The loop sounds are one-shot waves (shared with the info takeovers), so replay the same pick back to back.
	PlayTypewriterLoopSound();
}

float UW_Mission::GetDescriptionLetterInterval(const FText& Description, const EMissionTextSpeed TextSpeed)
{
	using namespace MissionDescriptionTypewriter;
	const int32 LetterCount = FMath::Max(
		UUnitVariantPresentationLibrary::StripRichTextMarkup(Description).ToString().Len(), 1);
	const UMissionObjectivePlateSettings* const Settings = GetDefault<UMissionObjectivePlateSettings>();
	const float LetterInterval = IsValid(Settings) ? Settings->DescriptionLetterInterval : 0.02f;
	const float MaxTypingSeconds = IsValid(Settings) ? Settings->DescriptionMaxTypingSeconds : 5.f;
	float TypingSeconds = FMath::Min(LetterCount * LetterInterval, MaxTypingSeconds);
	if (TextSpeed == EMissionTextSpeed::TS_2Seconds)
	{
		TypingSeconds = TwoSecondsTyping;
	}
	else if (TextSpeed == EMissionTextSpeed::TS_3Seconds)
	{
		TypingSeconds = ThreeSecondsTyping;
	}
	return FMath::Max(TypingSeconds / LetterCount, MinLetterInterval);
}
