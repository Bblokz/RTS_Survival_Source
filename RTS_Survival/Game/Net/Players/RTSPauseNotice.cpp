#include "RTSPauseNotice.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Player/CPPController.h"

namespace RTSPauseNotice
{
	// Dimmed on purpose: the paused battlefield stays readable behind it.
	const FLinearColor Color(0.75f, 0.75f, 0.72f, 0.45f);
	constexpr float ReferenceHeight = 1080.f;
	constexpr float Centre = 0.5f;
	constexpr float LineGap = 46.f;
	constexpr int32 TitleSize = 34;
	constexpr int32 NameSize = 18;

	/** @return The player who paused. The match start and a lost connection freeze the world with the class default. */
	static const APlayerState* FindPauser(const UWorld& World)
	{
		const auto* const Settings = World.GetWorldSettings();
		const APlayerState* const Pauser = IsValid(Settings) ? Settings->GetPauserPlayerState() : nullptr;
		return IsValid(Pauser) && not Pauser->IsTemplate() ? Pauser : nullptr;
	}

	static void DrawLine(UCanvas& Canvas, const FText& Text, const int32 Size, const float Offset)
	{
		const float Scale = Canvas.ClipY / ReferenceHeight;
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(1, FMath::RoundToInt32(Size * Scale)));
		FCanvasTextItem Item(FVector2D(Canvas.ClipX * Centre, Canvas.ClipY * Centre + Offset * Scale), Text, Font, Color);
		Item.bCentreX = true;
		Item.bCentreY = true;
		Item.BlendMode = SE_BLEND_Translucent;
		Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, Color.A));
		Canvas.DrawItem(Item);
	}
}

void FRTSPauseNotice::Draw(UCanvas& Canvas, const ACPPController& Viewer, const FString& OtherName)
{
	const UWorld* const World = Viewer.GetWorld();
	if (not World)
	{
		return;
	}
	const APlayerState* const Pauser = RTSPauseNotice::FindPauser(*World);
	const APlayerState* const Previous = M_Pauser.Get();
	if (Pauser != Previous)
	{
		const APlayerState* const Actor = Pauser ? Pauser : Previous;
		M_Pauser = Pauser;
		UE_LOG(LogTemp, Display, TEXT("RTS_PAUSE paused=%d own=%d"), int32(Pauser != nullptr), int32(Actor == Viewer.PlayerState));
		if (Actor != Viewer.PlayerState)
		{
			OnOtherPlayerChangedPause(Viewer, Pauser != nullptr);
		}
	}
	if (not Pauser)
	{
		return;
	}
	RTSPauseNotice::DrawLine(Canvas, NSLOCTEXT("CoopPause", "Paused", "GAME PAUSED"), RTSPauseNotice::TitleSize, 0.f);
	RTSPauseNotice::DrawLine(Canvas, Describe(Viewer, *Pauser, OtherName), RTSPauseNotice::NameSize, RTSPauseNotice::LineGap);
}

void FRTSPauseNotice::OnOtherPlayerChangedPause(const ACPPController& Viewer, const bool bPaused)
{
	constexpr bool bQueueIfNotPlayed = false;
	constexpr bool bInterruptRegularVoiceLines = true;
	Viewer.PlayAnnouncerVoiceLine(bPaused ? EAnnouncerVoiceLineType::GamePaused : EAnnouncerVoiceLineType::GameResumed,
		bQueueIfNotPlayed, bInterruptRegularVoiceLines);
	if (FRTSNetRole::GetIsConnectedClient(Viewer))
	{
		// The pausing machine sets this for itself in PauseGame.
		Viewer.GetWorld()->bIsCameraMoveableWhenPaused = bPaused;
	}
}

FText FRTSPauseNotice::Describe(const ACPPController& Viewer, const APlayerState& Pauser, const FString& OtherName)
{
	if (&Pauser == Viewer.PlayerState)
	{
		return NSLOCTEXT("CoopPause", "ByYou", "Paused by you");
	}
	if (not OtherName.IsEmpty())
	{
		return FText::Format(NSLOCTEXT("CoopPause", "ByName", "Paused by {0}"), FText::FromString(OtherName));
	}
	return FRTSNetRole::GetIsConnectedClient(Viewer) ? NSLOCTEXT("CoopPause", "ByHost", "Paused by the host")
		: NSLOCTEXT("CoopPause", "ByGuest", "Paused by the other player");
}
