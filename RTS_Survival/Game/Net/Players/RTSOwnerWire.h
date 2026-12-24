#pragma once

#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"

// Shared reliable control codes.
namespace RTSOwnerWire
{
	constexpr auto Begin = ERTSControl::OwnerBegin;
	constexpr auto Rows = ERTSControl::OwnerRows;
	constexpr auto End = ERTSControl::OwnerEnd;
	constexpr auto Delta = ERTSControl::OwnerDelta;
	constexpr auto Applied = ERTSControl::OwnerApplied;
	constexpr auto Need = ERTSControl::NeedOwnerBaseline;
	constexpr auto Notice = ERTSControl::OwnerNotice;
	constexpr uint8 SupplyCategory = 1;
	// Played by FRTSOwnerNotices.
	constexpr uint8 ErrorCategory = 2;
	constexpr uint8 ShortageCategory = 3;
	constexpr uint8 DeliveryCategory = 4;
	constexpr int32 MaxRows = 8192;
	constexpr int32 Chunk = FRTSControlPacket::MaxPayload - 8;
	constexpr int32 MaxChanges = MaxRows * 2;
	constexpr uint32 Unity = 1000;

	inline bool Handles(const ERTSControl Kind, const bool bHost)
	{
		return bHost ? Kind == Applied || Kind == Need
			: Kind == Begin || Kind == Rows || Kind == End || Kind == Delta || Kind == Notice;
	}
}

enum class EOwnerField : uint8
{
	Resource = 1, Energy, Population, Headquarters, Storage, Producer, Job, Paid, Rally, Socket,
	Zone, Research, Pending, Requirement, Modifier, Variant, Card, Commander, Command, Order,
	Ammo, Price, Global, Charge, Choice, OrderPose
};

struct FOwnerKey
{
	EOwnerField Field = EOwnerField::Resource;
	uint64 Address = 0;
	uint32 Id = 0;
	uint32 Sub = 0;

	bool operator==(const FOwnerKey&) const = default;
	bool operator<(const FOwnerKey& Other) const;
	friend uint32 GetTypeHash(const FOwnerKey& Key)
	{
		return HashCombineFast(HashCombineFast(GetTypeHash(Key.Address), Key.Id), HashCombineFast(uint8(Key.Field), Key.Sub));
	}
};

struct FOwnerTimer
{
	uint64 Start = 0;
	uint32 Duration = 0;
	uint32 Elapsed = 0;
	uint32 Rate = RTSOwnerWire::Unity;
	bool bHeld = false;
	uint32 Revision = 0;
	uint64 End = 0;
	bool operator==(const FOwnerTimer&) const = default;
	uint32 Display(uint64 Simulation) const;
	uint64 Deadline() const;
	bool Valid() const;
};

struct FOwnerValue
{
	int32 Amount = 0;
	int32 Capacity = 0;
	int32 Reserved = 0;
	int32 Income = 0;
	int32 Drain = 0;
	uint64 Target = 0;
	FOwnerTimer Timer;
	bool operator==(const FOwnerValue&) const = default;
};

using FOwnerRows = TMap<FOwnerKey, FOwnerValue>;

struct FOwnerFrame
{
	FOwnerRows Values;
	uint32 Revision = 0;
	uint64 Stamp = 0;
	FString Digest() const;
	FString DigestOrdered(const TArray<FOwnerKey>& Order) const;
	/** @brief Compare only recorded mutations on the send interval.
	 * @param Previous Last acknowledged transaction.
	 * @param bIncomeDue Whether passive income is due for delivery.
	 * @param Changes Null requests a complete comparison.
	 * @return True when a delivery is needed.
	 */
	bool Changed(const FOwnerFrame& Previous, bool bIncomeDue, const TSet<FOwnerKey>* Changes = nullptr) const;
};

struct FOwnerPacket
{
	ERTSControl Kind = RTSOwnerWire::Begin;
	FRTSStartWire Body;
};

struct FOwnerNotice
{
	uint32 Id = 0;
	uint8 Category = 0;
	uint16 LocalizedKey = 0;
	int32 First = 0;
	int32 Second = 0;
	uint64 Address = 0;
	uint64 Expiry = 0;
	FOwnerPacket Encode() const;
	bool Decode(FRTSStartWire& Body);
};

namespace RTSOwnerWire
{
	void WriteChange(FRTSStartWire& Wire, const FOwnerKey& Key, const FOwnerValue* Value);
	bool ReadChange(FRTSStartWire& Wire, FOwnerKey& Key, TOptional<FOwnerValue>& Value);
}
