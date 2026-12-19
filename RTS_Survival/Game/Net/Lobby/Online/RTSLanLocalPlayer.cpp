#include "RTSLanLocalPlayer.h"
#include "../RTSLobbyService.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
FString URTSLanLocalPlayer::GetGameLoginOptions() const
{
	auto* const Instance = GetGameInstance();
	const auto* const Context = Instance ? Instance->GetWorldContext() : nullptr;
	auto* const Pending = Context ? Context->PendingNetGame.Get() : nullptr;
	auto* const Driver = Pending ? Pending->GetNetDriver() : nullptr;
	const auto* const Connection = Driver ? Driver->ServerConnection.Get() : nullptr;
	const auto* const Service = Instance ? Instance->GetSubsystem<URTSLobbyService>() : nullptr;
	if (not Connection || not Service || not Service->IsMatchTravel(Pending->URL.ToString()))
	{
		return Super::GetGameLoginOptions();
	}
	return Service->LoginProof(Connection->Challenge);
}
