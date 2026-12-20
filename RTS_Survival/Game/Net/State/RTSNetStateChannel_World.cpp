// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of ARTSNetStateChannel that tells the client which classes the match uses and which actors of the
// map are gone.

#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

#include "Engine/ActorChannel.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannelPrivate.h"

void ARTSNetStateChannel::LearnEquippedFeedback(const UClass& BehaviourClass)
{
	M_ClientWorld.Feedback.Learn(BehaviourClass.GetPathName());
}

void ARTSNetStateChannel::NoteClassInUse(const FString& ClassPath)
{
	if (not bM_IsHostSide)
	{
		return;
	}
	M_HostWorldRecords.AddClassInUse(ClassPath);
}

void ARTSNetStateChannel::BeginPlay_SetUpWorldRecords(UWorld& World)
{
	// Before this client's first replication, as for the pawns: what is set up here reaches it with the join.
	M_HostPlainActors.AddAllOf(World);
	FString ClassPath;
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		const AActor* const Actor = *Iterator;
		if (IsValid(Actor) && FRTSNetWorldRules::TryGetClassToAnnounce(*Actor, ClassPath))
		{
			M_HostWorldRecords.AddClassInUse(ClassPath);
		}
	}
}

void ARTSNetStateChannel::NoteSpawnedActorForWorldRecords(AActor* SpawnedActor)
{
	if (not IsValid(SpawnedActor))
	{
		return;
	}
	M_HostPlainActors.AddActor(SpawnedActor);
	FString ClassPath;
	if (FRTSNetWorldRules::TryGetClassToAnnounce(*SpawnedActor, ClassPath))
	{
		M_HostWorldRecords.AddClassInUse(ClassPath);
	}
}

void ARTSNetStateChannel::FeedRemovedMapActors(const UWorld& World)
{
	const UGameInstance* const GameInstance = World.GetGameInstance();
	const URTSNetMatchBootstrap* const Bootstrap =
		GameInstance != nullptr ? GameInstance->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (Bootstrap == nullptr)
	{
		return;
	}
	const TArray<FRTSNetMapActorKey>& Keys = Bootstrap->GetRemovedMapActorKeys(&World);
	// The list only grows; a new world starts a new channel.
	for (; M_NumRemovedMapActorsFed < Keys.Num(); ++M_NumRemovedMapActorsFed)
	{
		const FRTSNetMapActorKey& Key = Keys[M_NumRemovedMapActorsFed];
		M_HostWorldRecords.AddRemovedMapActor(Key.ActorName, Key.LevelPackage);
	}
}

bool ARTSNetStateChannel::SendWorldRecordsIfDue(UNetConnection& Connection)
{
	using namespace RTSNetStateChannelPrivate;
	if (not M_HostWorldRecords.GetHasUnsent())
	{
		bM_WorldRecordsWereHeld = false;
		return false;
	}
	const int32 LargestSendBytes = FRTSNetWorldRecordWire::MaxMessageBytes + AssumedRpcOverheadBytes;
	const UActorChannel* const ActorChannel = Connection.FindActorChannelRef(TWeakObjectPtr<AActor>(this));
	const bool bHasRoom = ActorChannel != nullptr && ActorChannel->NumOutRec < MaxReliableBunchesUnderWay
		&& Connection.IsNetReady(false) != 0
		&& M_SendBudget.GetAvailableBytes() >= static_cast<double>(LargestSendBytes);
	// Asked before the message is built: the records count what is built as sent.
	if (not bHasRoom || not M_HostWorldRecords.BuildMessage(M_WorldPayload))
	{
		++M_Stats.WorldSendsHeld;
		bM_WorldRecordsWereHeld = true;
		return false;
	}
	bM_WorldRecordsWereHeld = false;
	if (M_SendBudget.TryTake(ERTSNetSendClass::Events, M_WorldPayload.Num() + AssumedRpcOverheadBytes, true)
		!= ERTSNetSendBudgetResult::Taken)
	{
		M_CopyBudget.Refused(FPlatformTime::Seconds());
	}
	++M_Stats.WorldMessagesSent;
	M_Stats.WorldBytesSent += M_WorldPayload.Num();
	ClientReceiveWorld(M_WorldPayload);
	return true;
}

void ARTSNetStateChannel::ClientReceiveWorld_Implementation(const TArray<uint8>& Payload)
{
	// The host never takes its own messages, whatever the engine makes of a channel without a connection.
	UWorld* const World = GetWorld();
	if (World == nullptr || not FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	if (bM_HasWireMismatch)
	{
		++M_Stats.ReceivedUnderWireMismatch;
		return;
	}
	++M_Stats.WorldMessagesReceived;
	// A message that cannot be read is counted by the reader; its records are lost, nothing else is.
	M_ClientWorld.ReadMessage(*World, Payload.GetData(), Payload.Num(), bM_EventsEnabled ? &M_ClientObjects : nullptr,
	                          bM_EventsEnabled ? &M_ClientSquads : nullptr);
}
