// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Game/Players/RTSLocalViewer.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/GameUI/RTSPlayerOneUI.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Audio/SpacialVoiceLinePlayer/SpatialVoiceLinePlayer.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Units/Tanks/BridgeLayer/BridgeSiteCheck.h"

namespace RTSNoticeRouting
{
	bool NeedsNotice(const UObject& Source, const int32 Owner)
	{
		return RTSLocalViewer::ShouldSendNotice(Owner, FRTSPlayerStates::GetLocalPlayer(&Source),
		                                     FRTSPlayerStates::HasPlayerState(&Source, Owner));
	}

	int32 OwnerOf(const UActorComponent& Manager)
	{
		if (FRTSPlayers::HasMatchRoles())
		{
			if (const auto* Resources = Cast<UPlayerResourceManager>(&Manager))
			{
				return Resources->EconomicOwner();
			}
			if (&Manager == FRTSPlayerStates::GetTechManagerOfPlayer(&Manager, FRTSMatchSlots::Guest))
			{
				return FRTSMatchSlots::Guest;
			}
		}
		const auto* const Controller = Cast<ACPPController>(Manager.GetOwner());
		const auto* const Table = Manager.GetWorld()->GetSubsystem<URTSPlayerStatesSubsystem>();
		return Table ? Table->GetPlayerOfController(Controller) : INDEX_NONE;
	}

	bool RouteAnnouncer(const UActorComponent& Manager, const uint8 Line)
	{
		UWorld* const World = Manager.GetWorld();
		const int32 Owner = OwnerOf(Manager);
		if (FRTSPlayerStates::IsLocalPlayer(World, Owner))
		{
			return true;
		}
		if (NeedsNotice(Manager, Owner))
		{
			FRTSNetEventNotes::NotePlayerNotice(World, uint8(Owner), ERTSNetNoticeKind::Announcer, Line, nullptr);
		}
		return false;
	}

	bool RouteTraining(const AActor& Trained)
	{
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Trained);
		if (FRTSPlayerStates::IsLocalPlayer(&Trained, Owner))
		{
			return true;
		}
		if (NeedsNotice(Trained, Owner))
		{
			FRTSNetEventNotes::NotePlayerNotice(uint8(Owner), ERTSNetNoticeKind::Voice,
			                                   uint8(ERTSVoiceLine::OnUnitTrained), &Trained);
		}
		return false;
	}

	bool RouteUnitAnnouncer(const AActor& Unit, const EAnnouncerVoiceLineType Line)
	{
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&Unit);
		if (FRTSPlayerStates::IsLocalPlayer(&Unit, Owner))
		{
			return true;
		}
		if (not FRTSNetRole::GetIsConnectedClient(Unit) && NeedsNotice(Unit, Owner))
		{
			// Without the unit as source: a dying unit may leave the guest before the notice arrives.
			FRTSNetEventNotes::NotePlayerNotice(Unit.GetWorld(), uint8(Owner), ERTSNetNoticeKind::Announcer, uint8(Line), nullptr);
		}
		return false;
	}

	void ShowBridgeRefusal(const AActor& BridgeLayer, const EBridgeSiteIssue Issue)
	{
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(&BridgeLayer);
		if (FRTSPlayerStates::IsLocalPlayer(&BridgeLayer, Owner))
		{
			ACPPController* const Controller = FRTS_Statics::GetRTSController(BridgeLayer.GetWorld());
			if (IsValid(Controller))
			{
				Controller->DisplayErrorText(FBridgeSiteCheck::GetIssueText(Issue));
			}
			return;
		}
		if (not FRTSNetRole::GetIsConnectedClient(BridgeLayer) && NeedsNotice(BridgeLayer, Owner))
		{
			FRTSNetEventNotes::NotePlayerNotice(BridgeLayer.GetWorld(), uint8(Owner),
			                                   ERTSNetNoticeKind::BridgeRefusal, uint8(Issue), nullptr);
		}
	}

	void TellOtherPlayers(UWorld* const World, const EAnnouncerVoiceLineType Line)
	{
		if (not World || not FRTSPlayers::HasMatchRoles() || FRTSNetRole::GetIsConnectedClient(World))
		{
			return;
		}
		const FRTSPlayerRoles Remote = RTSPlayerOneUI::RemoteAnnouncerRecipients(FRTSPlayers::CaptureRoles(),
			FRTSPlayerStates::GetLocalPlayer(World));
		RTSPlayerOneUI::ForEachHuman(Remote, [World, Line](const uint8 Player)
		{
			FRTSNetEventNotes::NotePlayerNotice(World, Player, ERTSNetNoticeKind::Announcer, uint8(Line), nullptr);
		});
	}

	bool RouteResearch(const UActorComponent& Manager, const AActor* Source, const uint8 Technology)
	{
		const int32 Owner = OwnerOf(Manager);
		if (FRTSPlayerStates::IsLocalPlayer(&Manager, Owner))
		{
			return false;
		}
		if (NeedsNotice(Manager, Owner))
		{
			// Research rewards use the technology byte. The owning client chooses its own custom cue.
			FRTSNetEventNotes::NotePlayerNotice(Manager.GetWorld(), uint8(Owner), ERTSNetNoticeKind::Reward,
			                                   Technology, Source);
		}
		return true;
	}

	void PlayReward(ACPPController& Controller, AActor* Source, const uint8 Line)
	{
		if (auto* const Scavenge = Cast<AScavengeableObject>(Source))
		{
			Scavenge->NetCopy_Reward(Line);
			return;
		}
		if (IsValid(Source))
		{
			TInlineComponentArray<UResearchTechnologyAbilityComp*> Components(Source);
			for (auto* const Component : Components)
			{
				if (IsValid(Component) && Component->TryPlayCompletedAnnouncerVoiceLine(ETechnology(Line)))
				{
					return;
				}
			}
		}
		Controller.PlayAnnouncerVoiceLine(EAnnouncerVoiceLineType::ResearchComplete, true, true);
	}

	void Play(const FRTSNetEventPlayArgs& Args)
	{
		if (not FRTSNetRole::GetIsConnectedClient(Args.World))
		{
			return;
		}
		ACPPController* const Controller = FRTS_Statics::GetRTSController(Args.World);
		if (Args.NumBytes != 2 || not IsValid(Controller) || not Controller->IsLocalController())
		{
			return;
		}
		const auto Kind = ERTSNetNoticeKind(Args.Body[0]);
		const uint8 Line = Args.Body[1];
		if (Kind == ERTSNetNoticeKind::Announcer)
		{
			const auto Cue = EAnnouncerVoiceLineType(Line);
			const bool bInterrupt = Cue != EAnnouncerVoiceLineType::RadixiteStorageFull
				&& Cue != EAnnouncerVoiceLineType::MetalStorageFull && Cue != EAnnouncerVoiceLineType::VehiclePartsStorageFull
				&& Cue != EAnnouncerVoiceLineType::ReinforcementsHaveArrived && Cue != EAnnouncerVoiceLineType::LostSquad
				&& Cue != EAnnouncerVoiceLineType::NotEnoughSquadUnitsToCapture;
			Controller->PlayAnnouncerVoiceLine(Cue, true, bInterrupt);
			return;
		}
		if (Kind == ERTSNetNoticeKind::Reward)
		{
			if (IsValid(Args.Target) || (Args.Event && Args.Event->Address.Id == 0))
			{
				PlayReward(*Controller, Args.Target, Line);
			}
			return;
		}
		if (Kind == ERTSNetNoticeKind::BridgeRefusal)
		{
			if (Line < uint8(EBridgeSiteIssue::Count))
			{
				Controller->DisplayErrorText(FBridgeSiteCheck::GetIssueText(EBridgeSiteIssue(Line)));
			}
			return;
		}
		if (not IsValid(Args.Target))
		{
			return;
		}
		if (Kind == ERTSNetNoticeKind::Voice)
		{
			Controller->PlayVoiceLine(Args.Target, ERTSVoiceLine(Line), ERTSVoiceLine(Line) == ERTSVoiceLine::OnUnitTrained, true);
			return;
		}
		auto* const Spatial = Args.Target->FindComponentByClass<USpatialVoiceLinePlayer>();
		if (not IsValid(Spatial))
		{
			return;
		}
		const auto* const Selection = Args.Target->FindComponentByClass<USelectionComponent>();
		if (IsValid(Selection) && Selection->GetIsSelected())
		{
			Spatial->PlayVoiceLineOverRadio(ERTSVoiceLine(Line), false, ERTSVoiceLine(Line) != ERTSVoiceLine::CommandCompleted);
			return;
		}
		Spatial->PlaySpatialVoiceLine(ERTSVoiceLine(Line), Args.Target->GetActorLocation(), false);
	}
}
