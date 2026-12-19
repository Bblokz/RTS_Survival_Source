// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"

#include "Engine/World.h"
#include "RTSLocalViewer.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSPlayerStatesSubsystemPrivate
{
	// A person in a slot other than player 1 looks at a screen the host cannot read: the host's visibility grid
	// then answers what that player sees. Player 1 never reaches the grid.
	void TellVisibilityGridWhoIsHuman(const UWorld* World, const int32 Player, const bool bIsHuman)
	{
		if (FRTSPlayers::IsHumanPlayer(Player) || World == nullptr)
		{
			return;
		}
		if (URTSHostVisibilitySubsystem* VisibilityGrid = World->GetSubsystem<URTSHostVisibilitySubsystem>())
		{
			VisibilityGrid->SetIsHumanPlayer(Player, bIsHuman);
		}
	}
}

bool URTSPlayerStatesSubsystem::RegisterPlayerController(const int32 Player, ACPPController* Controller)
{
	if (not GetIsValidSlot(Player) || not IsValid(Controller))
	{
		return false;
	}
	if (M_Match && (M_Endpoints[Player].Get() != Controller || not FRTSPlayers::IsHumanPlayer(Player, FRTSMatchSlots::Roles)))
	{
		return false;
	}
	M_ControllerOfPlayer[Player] = Controller;
	RTSPlayerStatesSubsystemPrivate::TellVisibilityGridWhoIsHuman(GetWorld(), Player, true);
	return true;
}

void URTSPlayerStatesSubsystem::UnregisterPlayer(const int32 Player)
{
	if (M_Match || not GetIsValidSlot(Player))
	{
		return;
	}
	M_ControllerOfPlayer[Player].Reset();
	RTSPlayerStatesSubsystemPrivate::TellVisibilityGridWhoIsHuman(GetWorld(), Player, false);
}

bool URTSPlayerStatesSubsystem::HasPlayerState(const int32 Player) const
{
	// Player 1 is driven by a person in every game, registered or not.
	return FRTSPlayers::IsHumanPlayer(Player) || IsValid(GetRegisteredController(Player));
}

ACPPController* URTSPlayerStatesSubsystem::GetControllerOfPlayer(const int32 Player) const
{
	if (ACPPController* Registered = GetRegisteredController(Player))
	{
		return Registered;
	}
	if (not RTSLocalViewer::AllowFirstController(M_Match != nullptr, Player))
	{
		return nullptr;
	}
	// Nobody registered player 1: it is the first player controller, the only one in a single-player game.
	return FRTS_Statics::GetRTSController(this);
}

int32 URTSPlayerStatesSubsystem::GetRegisteredSlot(const ACPPController* Controller) const
{
	if (not IsValid(Controller))
	{
		return INDEX_NONE;
	}
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (GetRegisteredController(Player) == Controller)
		{
			return Player;
		}
	}
	return INDEX_NONE;
}

int32 URTSPlayerStatesSubsystem::GetPlayerOfController(const ACPPController* Controller) const
{
	const int32 Slot = GetRegisteredSlot(Controller);
	if (M_Match || Slot != INDEX_NONE || not IsValid(Controller))
	{
		return Slot;
	}
	const bool bIsUnregisteredPlayerOne = not IsValid(GetRegisteredController(RTSPlayers::HumanPlayer))
		&& FRTS_Statics::GetRTSController(this) == Controller;
	return bIsUnregisteredPlayerOne ? RTSPlayers::HumanPlayer : INDEX_NONE;
}

bool URTSPlayerStatesSubsystem::GetIsValidSlot(const int32 Player) const
{
	return FRTSPlayers::IsValidPlayer(Player);
}

ACPPController* URTSPlayerStatesSubsystem::GetRegisteredController(const int32 Player) const
{
	if (not GetIsValidSlot(Player))
	{
		return nullptr;
	}
	ACPPController* Controller = M_ControllerOfPlayer[Player].Get();
	return IsValid(Controller) ? Controller : nullptr;
}
