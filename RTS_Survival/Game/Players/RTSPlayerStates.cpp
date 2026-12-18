// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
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

int32 FRTSPlayerStates::GetLocalPlayer(const UObject* WorldContextObject)
{
	if (not FRTSPlayerStates::NetworkWorlds)
	{
		return RTSPlayers::HumanPlayer;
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

bool FRTSPlayerStates::IsLocalPlayer(const UObject* WorldContextObject, const int32 Player)
{
	return Player == GetLocalPlayer(WorldContextObject);
}

bool FRTSPlayerStates::HasPlayerState(const UObject* WorldContextObject, const int32 Player)
{
	if (const URTSPlayerStatesSubsystem* SlotTable = RTSPlayerStatesPrivate::GetSlotTable(WorldContextObject))
	{
		return SlotTable->HasPlayerState(Player);
	}
	return FRTSPlayers::IsHumanPlayer(Player);
}

ACPPController* FRTSPlayerStates::GetControllerOfPlayer(const UObject* WorldContextObject, const int32 Player)
{
	if (const URTSPlayerStatesSubsystem* SlotTable = RTSPlayerStatesPrivate::GetSlotTable(WorldContextObject))
	{
		return SlotTable->GetControllerOfPlayer(Player);
	}
	// A world without the slot table: only player 1 has state, held by the first player controller.
	return FRTSPlayers::IsHumanPlayer(Player) ? FRTS_Statics::GetRTSController(WorldContextObject) : nullptr;
}

UPlayerResourceManager* FRTSPlayerStates::GetResourceManagerOfPlayer(const UObject* WorldContextObject,
                                                                     const int32 Player)
{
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
	const ACPPController* Controller = GetControllerOfPlayer(WorldContextObject, Player);
	if (not Controller)
	{
		return nullptr;
	}
	UPlayerTechManager* TechManager = Controller->GetPlayerTechManager();
	return IsValid(TechManager) ? TechManager : nullptr;
}
