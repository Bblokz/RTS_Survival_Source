#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetAddress.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorRecords.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"

namespace RTSOrders
{
	// Shared control codes live in RTSMatchLink.
	inline constexpr auto Bind = ERTSControl::OrderBind;
	inline constexpr auto Unbind = ERTSControl::OrderUnbind;
	inline constexpr auto Part = ERTSControl::OrderPart;
	inline constexpr auto Receipt = ERTSControl::OrderReceipt;
	inline constexpr auto Query = ERTSControl::ReceiptQuery;
	inline constexpr auto Reply = ERTSControl::ReceiptReply;
	inline constexpr auto LinePart = ERTSNetRuntimeActorRecord::LinePart;

	inline constexpr int32 MaxSources = 512;
	inline constexpr int32 MaxAnchors = 256;
	inline constexpr int32 MaxPending = 32;
	inline constexpr int32 MaxBytes = 64 * 1024;
	inline constexpr int32 FrameBytes = FRTSControlPacket::Header + sizeof(uint16) + 16;
	inline constexpr int32 DigestBytes = 32;
	inline constexpr int32 PartHeader = 12 + DigestBytes;
	inline constexpr int32 Slice = FRTSControlPacket::MaxPayload - PartHeader;
	inline constexpr double Timeout = 2.;
	inline constexpr uint32 LastId = MAX_uint32 - 1;
}

enum class ERTSOrderReason : uint8
{
	None, Unavailable, Invalid, Foreign, Stale, RateLimited, Busy, Gap, Conflict, Expired, Paused, Queue, Placement
};

enum class ERTSOrderStatus : uint8
{
	Rejected, Partial, Accepted
};

struct FRTSOrderAddress
{
	FRTSNetAddress Address;
	uint32 Incarnation = 0;
	uint32 Ownership = 0;
	uint32 Capability = 0;

	bool Valid() const;
	bool Matches(const FRTSOrderAddress& Other) const;
	void Write(FRTSStartWire& Wire) const;
	static FRTSOrderAddress Read(FRTSStartWire& Wire);
};

/** @brief Slot reuse changes this generation even when the new soldier has the same class. */
struct FRTSPDMergeOrderMember
{
	uint8 Slot = 0;
	uint32 Generation = 0;
};

/** @brief Consent copied from the original viewer roster before the packet is queued. */
struct FRTSPDMergeOrderOffer
{
	uint32 SquadId = 0;
	uint8 Limit = 0;
	TArray<FRTSPDMergeOrderMember> Members;
	// Host-local only. The session restores this after its own inbox decodes the wire fields.
	TSharedPtr<const FPDMergeOffer> HostOriginals;
};

struct FRTSOrderIntent
{
	ERTSPlayerCommandType Type = ERTSPlayerCommandType::MoveUnits;
	ERTSUnitOrderKind Kind = ERTSUnitOrderKind::None;
	uint16 Flags = 0;
	uint16 Subtype = 0;
	uint16 Component = 0;
	uint16 Option = 0;
	uint32 Revision = 0;
	TArray<FRTSOrderAddress> Sources;
	FRTSOrderAddress Target;
	FVector Point = FVector::ZeroVector;
	double Yaw = 0;
	TArray<FVector> Anchors;
	TSharedPtr<const FRTSPDMergeOrderOffer> PDMergeOffer;
};

struct FRTSOrderReceipt
{
	uint32 Id = 0;
	uint32 Tick = 0;
	uint32 Revision = 0;
	uint32 Job = 0;
	uint16 RetryMs = 0;
	uint16 Accepted = 0;
	ERTSOrderReason Reason = ERTSOrderReason::None;
	TArray<uint8> Errors;

	ERTSOrderStatus Status() const;
	void Write(FRTSStartWire& Wire) const;
	bool Read(FRTSStartWire& Wire);
};

/** @brief Both ends enforce one canonical shape before attempting to resolve live objects. */
struct FRTSOrderCodec
{
	static bool Encode(const FRTSOrderIntent& Intent, TArray<uint8>& Bytes);
	static bool Decode(const TArray<uint8>& Bytes, FRTSOrderIntent& Intent);
	static uint16 AllowedFlags(ERTSPlayerCommandType Type);
	static EAbilityID Ability(ERTSUnitOrderKind Kind);
	static bool HasPoint(const FRTSOrderIntent& Intent);
	static bool HasSubtype(ERTSUnitOrderKind Kind);
	static bool ActorTarget(ERTSUnitOrderKind Kind);
	static TArray<FRTSStartWire> Parts(uint32 Id, const TArray<uint8>& Bytes);
	static TArray<uint8> Digest(const TArray<uint8>& Bytes);
};
