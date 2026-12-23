#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTSMatchLink.generated.h"

enum class ERTSControl : uint8
{
	Prepare = 1, ManifestPart = 2, Probe = 3, Echo = 4, Ready = 5, Arm = 6, Armed = 7,
	Commit = 8, Seen = 9, Abort = 10, Anchor = 11, Confirm = 12, SlotTable = 13, SlotsApplied = 14, Present = 15, Loaded = 16,
	OrderBind = 17, OrderUnbind = 18, OrderPart = 19, OrderReceipt = 20,
	ReceiptQuery = 21, ReceiptReply = 22, OwnerBegin = 23, OwnerRows = 24,
	OwnerEnd = 25, OwnerDelta = 26, OwnerApplied = 27, NeedOwnerBaseline = 28,
	OwnerNotice = 29, VisionChange = 30, MineView = 31, ResumePlannedDrop = 32,
	Life = 33, PauseState = 34, Rights = 35, ResumeInventory = 36,
	SnapshotBegin = 37, SnapshotPart = 38, SnapshotReceipt = 39, SectionApplied = 40,
	ReplaceSection = 41, SnapshotEnd = 42, SnapshotApplied = 43,
	NeedMissionFull = 44, CoopFilmVote = 45, PauseWish = 46
};

/** @brief Bound the RPC allocation before accepting any bytes from a peer. */
USTRUCT()
struct FRTSControlPacket
{
	GENERATED_BODY()

	static constexpr int32 Header = 32;
	static constexpr int32 MaxPayload = 768;
	UPROPERTY()
	TArray<uint8> Bytes;
	bool NetSerialize(FArchive& Archive, UPackageMap*, bool& bSuccess);
};

template<>
struct TStructOpsTypeTraits<FRTSControlPacket> : TStructOpsTypeTraitsBase2<FRTSControlPacket>
{
	enum
	{
		WithNetSerializer = true
	};
};

/** @brief Keep admission and clock exchange available before the state stream begins. */
UCLASS(Transient, NotBlueprintable)
class ARTSMatchLink final : public AActor
{
	GENERATED_BODY()
public:
	ARTSMatchLink();
	void Send(const FRTSControlPacket& Packet, bool bReliable);
private:
	UFUNCTION(Server, Reliable)
	void ServerControl(const FRTSControlPacket& Packet);
	UFUNCTION(Client, Reliable)
	void ClientControl(const FRTSControlPacket& Packet);
	UFUNCTION(Server, Unreliable)
	void ServerSample(const FRTSControlPacket& Packet);
	UFUNCTION(Client, Unreliable)
	void ClientSample(const FRTSControlPacket& Packet);
	void Receive(const FRTSControlPacket& Packet, bool bReliable);
};
