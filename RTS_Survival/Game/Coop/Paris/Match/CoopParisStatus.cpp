// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisStatus.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

namespace CoopParisStatusPrivate
{
	const FName StatusName(TEXT("CoopParisStatus"));
	// Lines older than this many are never played late, so the guest does not need them.
	constexpr int32 KeptCues = 8;
}

ACoopParisStatus::ACoopParisStatus()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = false;
}

void ACoopParisStatus::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACoopParisStatus, bM_IsFromHost);
	DOREPLIFETIME(ACoopParisStatus, M_Snapshot);
	DOREPLIFETIME(ACoopParisStatus, M_Film);
	DOREPLIFETIME(ACoopParisStatus, M_Cues);
}

ACoopParisStatus* ACoopParisStatus::Create(UWorld& World)
{
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Name = CoopParisStatusPrivate::StatusName;
	ACoopParisStatus* const Status = World.SpawnActor<ACoopParisStatus>(SpawnParameters);
	if (not IsValid(Status))
	{
		return nullptr;
	}
	// Both PCs have it from the start, like an actor that is saved in the level.
	Status->bNetStartup = true;
	if (World.GetNetMode() == NM_Client)
	{
		// ExchangeNetRoles works once per actor, and the spawn has already used that up.
		Status->SwapRoles();
	}
	return Status;
}

void ACoopParisStatus::SetSnapshot(const FCoopParisSnapshot& Snapshot)
{
	if (not HasAuthority())
	{
		return;
	}
	const bool bIsNews = not bM_IsFromHost || M_Snapshot.Phase != Snapshot.Phase || M_Snapshot.Result != Snapshot.Result;
	bM_IsFromHost = true;
	M_Snapshot = Snapshot;
	if (bIsNews)
	{
		ForceNetUpdate();
	}
}

void ACoopParisStatus::SetFilm(const FCoopParisFilmRow& Film)
{
	if (not HasAuthority() || M_Film == Film)
	{
		return;
	}
	M_Film = Film;
	ForceNetUpdate();
}

void ACoopParisStatus::AddCue(const uint16 Cue, const int64 Now, const uint8 Audience)
{
	if (not HasAuthority() || Cue == 0)
	{
		return;
	}
	if (M_Cues.Num() >= CoopParisStatusPrivate::KeptCues)
	{
		M_Cues.RemoveAt(0);
	}
	FCoopParisCueRow& Row = M_Cues.AddDefaulted_GetRef();
	Row.Cue = Cue;
	Row.Serial = M_NextCueSerial++;
	Row.At = Now;
	Row.Audience = Audience;
	ForceNetUpdate();
}

void ACoopParisStatus::SendGrowth(const FCoopParisGrowthPacket& Packet)
{
	if (HasAuthority() && GetNetMode() != NM_Standalone)
	{
		MulticastGrowth(Packet);
	}
}

void ACoopParisStatus::MulticastGrowth_Implementation(const FCoopParisGrowthPacket& Packet)
{
	if (not HasAuthority())
	{
		OnGrowthPacket.Broadcast(Packet);
	}
}
