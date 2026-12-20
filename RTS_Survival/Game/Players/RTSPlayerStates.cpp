// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/Game/Players/RTSLocalViewer.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSPlayerStatesPrivate
{
	const URTSPlayerStatesSubsystem* GetSlotTable(const UObject* WorldContextObject)
	{
		if (not GEngine)
		{
			return nullptr;
		}
		const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
		return World ? World->GetSubsystem<URTSPlayerStatesSubsystem>() : nullptr;
	}
}

int32 FRTSPlayerStates::GetLocalPlayerInMatch(const UObject* WorldContextObject)
{
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto* const Match = URTSPlayerStatesSubsystem::Match(WorldContextObject ? WorldContextObject->GetWorld() : nullptr);
		return Match ? Match->Viewer() : RTSPlayers::HumanPlayer;
	}
	const UWorld* const World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (not FRTSNetRole::GetIsNetworkedMatch(World))
	{
		return RTSPlayers::HumanPlayer;
	}
	const auto* const Table = World->GetSubsystem<URTSPlayerStatesSubsystem>();
	const auto* const Local = GEngine ? Cast<ACPPController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
	const int32 Registered = Table && IsValid(Local) && Local->IsLocalController()
		? Table->GetRegisteredSlot(Local) : INDEX_NONE;
	return RTSLocalViewer::Resolve(true, FRTSNetRole::GetIsConnectedClient(World), Registered);
}

bool FRTSPlayerStates::CanInspect(const ACPPController* Driver, const int32 Owner)
{
	if (not FRTSPlayers::HasMatchRoles())
	{
		return Owner == RTSPlayers::HumanPlayer;
	}
	const auto* const World = IsValid(Driver) ? Driver->GetWorld() : nullptr;
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(World);
	const int32 Seat = Slots ? World->GetSubsystem<URTSPlayerStatesSubsystem>()->GetRegisteredSlot(Driver) : INDEX_NONE;
	return Slots && Slots->CanInspect(Seat, Owner) && FRTSPlayers::AreAllied(Seat, Owner);
}

uint8 FRTSPlayerStates::SelectionMask(const ACPPController* Driver)
{
	const auto* const World = IsValid(Driver) ? Driver->GetWorld() : nullptr;
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(World);
	return Slots ? Slots->ControlMask(World->GetSubsystem<URTSPlayerStatesSubsystem>()->GetRegisteredSlot(Driver)) : 0;
}

bool FRTSPlayerStates::CanControlInMatch(const ACPPController* Driver, const int32 Owner)
{
	const auto* const World = IsValid(Driver) ? Driver->GetWorld() : nullptr;
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(World);
	return Slots && Slots->Controls(World->GetSubsystem<URTSPlayerStatesSubsystem>()->GetRegisteredSlot(Driver), Owner);
}

bool FRTSPlayerStates::CanLocalControlInMatch(const UObject* Context, const int32 Owner)
{
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(IsValid(Context) ? Context->GetWorld() : nullptr);
	return Slots && Slots->Controls(Slots->Viewer(), Owner);
}

ERTSFaction FRTSPlayerStates::FactionFor(const UObject* Context, const int32 Owner)
{
	if (not FRTSPlayers::HasMatchRoles())
	{
		return FRTS_Statics::GetPlayerFaction(Context);
	}
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(IsValid(Context) ? Context->GetWorld() : nullptr);
	const auto* const Seat = Slots ? Slots->Find(Owner) : nullptr;
	return Seat ? Seat->Faction : ERTSFaction::NotInitialised;
}

bool FRTSPlayerStates::HasPlayerState(const UObject* WorldContextObject, const int32 Player)
{
	if (const URTSPlayerStatesSubsystem* SlotTable = RTSPlayerStatesPrivate::GetSlotTable(WorldContextObject))
	{
		return SlotTable->HasPlayerState(Player);
	}
	return not FRTSPlayers::HasMatchRoles() && Player == RTSPlayers::HumanPlayer;
}

ACPPController* FRTSPlayerStates::GetControllerOfPlayer(const UObject* WorldContextObject, const int32 Player)
{
	if (const URTSPlayerStatesSubsystem* SlotTable = RTSPlayerStatesPrivate::GetSlotTable(WorldContextObject))
	{
		return SlotTable->GetControllerOfPlayer(Player);
	}
	// A world without the slot table: only player 1 has state, held by the first player controller.
	return not FRTSPlayers::HasMatchRoles() && Player == RTSPlayers::HumanPlayer ? FRTS_Statics::GetRTSController(WorldContextObject) : nullptr;
}

UPlayerResourceManager* FRTSPlayerStates::GetResourceManagerOfPlayer(const UObject* WorldContextObject,
                                                                     const int32 Player)
{
	if (FRTSPlayers::HasMatchRoles() && Player == FRTSMatchSlots::Guest && WorldContextObject
		&& not FRTSNetRole::GetIsConnectedClient(WorldContextObject->GetWorld()))
	{
		auto* const Seat = ARTSSeatAuthority::Find(WorldContextObject);
		return Seat && IsValid(Seat->Resources) ? Seat->Resources.Get() : nullptr;
	}
	const ACPPController* Controller = GetControllerOfPlayer(WorldContextObject, Player);
	if (not Controller)
	{
		return nullptr;
	}
	UPlayerResourceManager* ResourceManager = Controller->GetPlayerResourceManager();
	return IsValid(ResourceManager) ? ResourceManager : nullptr;
}

UPlayerTechManager* FRTSPlayerStates::GetTechManagerOfPlayer(const UObject* WorldContextObject, const int32 Player)
{
	if (FRTSPlayers::HasMatchRoles() && Player == FRTSMatchSlots::Guest && WorldContextObject
		&& not FRTSNetRole::GetIsConnectedClient(WorldContextObject->GetWorld()))
	{
		auto* const Seat = ARTSSeatAuthority::Find(WorldContextObject);
		return Seat && IsValid(Seat->Tech) ? Seat->Tech.Get() : nullptr;
	}
	const ACPPController* Controller = GetControllerOfPlayer(WorldContextObject, Player);
	if (not Controller)
	{
		return nullptr;
	}
	UPlayerTechManager* TechManager = Controller->GetPlayerTechManager();
	return IsValid(TechManager) ? TechManager : nullptr;
}
