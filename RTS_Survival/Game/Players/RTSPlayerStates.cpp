// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerStates.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "RTSPlayers.h"
#include "RTSPlayerStatesSubsystem.h"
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

int32 FRTSPlayerStates::GetLocalPlayer(const UObject* /*WorldContextObject*/)
{
	return RTSPlayers::HumanPlayer;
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
