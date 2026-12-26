// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisSnapshot.h"
#include "GameFramework/Info.h"

#include "CoopParisStatus.generated.h"

/** A piece of the growth's own bytes on its way to the guest. */
USTRUCT()
struct FCoopParisGrowthPacket
{
	GENERATED_BODY()

	// Live rows count up by one; the parts of a full state all carry the number of the last row the state contains.
	UPROPERTY()
	uint32 Sequence = 0;
	// Zero parts means a live row.
	UPROPERTY()
	uint16 Part = 0;
	UPROPERTY()
	uint16 PartCount = 0;
	UPROPERTY()
	TArray<uint8> Bytes;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCoopParisGrowthPacket, const FCoopParisGrowthPacket&);

/**
 * @brief Carries the match from the host to the guest. Both PCs make this actor under the same name before anything
 * begins to play; only the host writes it.
 */
UCLASS(NotPlaceable)
class ACoopParisStatus : public AInfo
{
	GENERATED_BODY()

public:
	ACoopParisStatus();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Makes the actor on this PC; call it on both before actors begin play. */
	static ACoopParisStatus* Create(UWorld& World);

	/** The guest cannot tell its own empty copy from the real state until this has arrived. */
	bool GetIsFromHost() const { return bM_IsFromHost; }
	const FCoopParisSnapshot& GetSnapshot() const { return M_Snapshot; }
	const FCoopParisFilmRow& GetFilm() const { return M_Film; }
	const TArray<FCoopParisCueRow>& GetCues() const { return M_Cues; }

	/** @param Snapshot Replaces what the guest sees; unchanged fields cost nothing on the wire. */
	void SetSnapshot(const FCoopParisSnapshot& Snapshot);
	void SetFilm(const FCoopParisFilmRow& Film);
	/**
	 * @brief Sends a spoken line to one or both players.
	 * @param Cue Entry of the cue catalogue.
	 * @param Now Simulation milliseconds.
	 * @param Audience A bit per player.
	 */
	void AddCue(uint16 Cue, int64 Now, uint8 Audience = CoopParis::BothPlayers);

	/** Host: sends growth bytes to the guest, reliable and in order. */
	void SendGrowth(const FCoopParisGrowthPacket& Packet);
	/** Guest: raised for every packet; the host never hears it. */
	FOnCoopParisGrowthPacket OnGrowthPacket;

private:
	UFUNCTION(NetMulticast, Reliable)
	void MulticastGrowth(const FCoopParisGrowthPacket& Packet);

	UPROPERTY(Replicated)
	bool bM_IsFromHost = false;

	UPROPERTY(Replicated)
	FCoopParisSnapshot M_Snapshot;

	UPROPERTY(Replicated)
	FCoopParisFilmRow M_Film;

	UPROPERTY(Replicated)
	TArray<FCoopParisCueRow> M_Cues;

	uint16 M_NextCueSerial = 1;
};
