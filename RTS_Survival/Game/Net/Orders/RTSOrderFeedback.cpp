#include "RTSOrderSession.h"
#include "../Players/RTSOwnerSession.h"
#include "../Lobby/RTSLobbyService.h"
#include "../Resume/RTSReturnLobby.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/HUD.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Audio/RTSVoiceLineHelpers/RTS_VoiceLineHelpers.h"

namespace RTSOrderVoice
{
	using T = ERTSPlayerCommandType;

	EAnnouncerVoiceLineType Training(const FRTSOrderIntent& Intent)
	{
		if (Intent.Type == T::TrainerQueueRemoveLast)
		{
			return EAnnouncerVoiceLineType::Cancelled;
		}
		const bool bHold = Intent.Type == T::TrainerSetOptionOnHold && (Intent.Flags & RTSPlayerCommandFlags::Enable);
		return bHold ? EAnnouncerVoiceLineType::OnHold : EAnnouncerVoiceLineType::Training;
	}
}

void FRTSOrderSession::Announce(const FRTSOrderFeedback& Feedback, const bool bHadPreview)
{
	using T = ERTSPlayerCommandType;
	const auto* const Controller = Feedback.Issuer.Get();
	const auto& Intent = Feedback.Intent;
	if (not IsValid(Controller))
	{
		return;
	}
	switch (Intent.Type)
	{
	case T::TrainerQueueAdd:
	case T::TrainerQueueRemoveLast:
	case T::TrainerSetOptionOnHold:
		Controller->PlayAnnouncerVoiceLine(RTSOrderVoice::Training(Intent));
		return;
	case T::TrainerQueueFieldDefense:
		Controller->PlayAnnouncerVoiceLine(FRTS_VoiceLineHelpers::GetAnnouncerForBxp(EBxpOptionSection::BOS_Defense), true);
		return;
	case T::StartBxpConstruction:
		if (bHadPreview && Controller->GetIsPreviewBuildingActive())
		{
			Controller->HandleBxpPlacementVoiceLine(Controller->M_AsyncBxpRequestState.GetOwnerIfAlive(),
				EBuildingExpansionType(Intent.Subtype));
		}
		return;
	case T::UnitOrder:
		break;
	default:
		return;
	}
	EAnnouncerVoiceLineType Line = EAnnouncerVoiceLineType::None;
	if (FRTS_VoiceLineHelpers::NeedToPlayAnnouncerLineForAbility(FRTSOrderCodec::Ability(Intent.Kind), ECommandType::Movement, Line))
	{
		Controller->PlayAnnouncerVoiceLine(Line, true, true);
	}
}

void FRTSOrderSession::RememberRefusal(const FRTSOrderFeedback& Feedback, const FRTSOrderReceipt& Result,
	const FText& Message)
{
	constexpr double Duration = 2.5;
	Refusal = Message;
	RefusalUntil = FPlatformTime::Seconds() + Duration;
	RefusedUnits.Reset();
	for (int32 Index = 0; Index < Feedback.Intent.Sources.Num(); ++Index)
	{
		if (Result.Errors.IsValidIndex(Index) && not Result.Errors[Index])
		{
			continue;
		}
		const auto& Key = Feedback.Intent.Sources[Index];
		const auto* const Binding = Resolver.Bindings.Find(Key.Address.Key());
		if (Binding && Binding->Key.Matches(Key))
		{
			RefusedUnits.Add(Binding->Actor);
		}
	}
}

void FRTSOrderSession::DrawFeedback(AHUD* Hud, UCanvas* Canvas)
{
	const bool bShowRefusal = FPlatformTime::Seconds() < RefusalUntil;
	if (not bOpen || not IsValid(Hud) || not IsValid(Canvas) || not GEngine)
	{
		return;
	}
	const auto* const Start = FRTSMatchStart::Find(Hud->GetWorld());
	auto* const Viewer = Hud->GetOwningPlayerController();
	if (not Start || Start->Orders.Get() != this || not IsValid(Viewer) || not Viewer->IsLocalController())
	{
		return;
	}
	if (const auto* const Player = Cast<ACPPController>(Viewer); Player && Start->bReleased)
	{
		const auto* const Lobby = URTSLobbyService::Active(Hud->GetWorld());
		PauseNotice.Draw(*Canvas, *Player, Lobby && Lobby->Return ? Lobby->Return->Name : FString());
	}
	const int32 PendingCount = not Start->bHost && Start->Owner ? Start->Owner->View.Pending.Num() : Pending.Num();
	if (not PendingCount && not bShowRefusal)
	{
		return;
	}
	constexpr float Height = .20f;
	constexpr float Spacing = 24.f;
	const FVector2D Center(Canvas->SizeX * .5f, Canvas->SizeY * Height);
	const FLinearColor Red(1.f, .28f, .20f);
	const FLinearColor Gold(1.f, .85f, .35f);
	auto* const Font = GEngine->GetMediumFont();
	if (PendingCount)
	{
		const FText Label = FText::Format(NSLOCTEXT("Orders", "Count", "Orders pending ({0})"), PendingCount);
		Canvas->K2_DrawText(Font, Label.ToString(), Center, FVector2D::UnitVector, Gold, 0, FLinearColor::Black,
			FVector2D::UnitVector, true);
	}
	if (not bShowRefusal)
	{
		return;
	}
	Canvas->K2_DrawText(Font, Refusal.ToString(), Center + FVector2D(0, Spacing), FVector2D::UnitVector, Red,
		0, FLinearColor::Black, FVector2D::UnitVector, true);
	for (const auto& Weak : RefusedUnits)
	{
		const auto* const Actor = Weak.Get();
		FVector2D Pixel;
		if (Actor && Viewer->ProjectWorldLocationToScreen(Actor->GetActorLocation(), Pixel))
		{
			Canvas->K2_DrawText(Font, TEXT("X"), Pixel, FVector2D::UnitVector, Red, 0, FLinearColor::Black,
				FVector2D::UnitVector, true, true);
		}
	}
}
