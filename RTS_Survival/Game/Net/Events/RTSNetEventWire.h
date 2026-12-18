// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSNetEventTypes.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"

enum class ERTSNetEventRead : uint8
{
	Ok, Malformed, UnknownType, Full
};

/** @brief A bounded byte cursor shared by body constructors and package players. */
struct FRTSNetEventBytes
{
	explicit FRTSNetEventBytes(FRTSNetEvent& Event);
	FRTSNetEventBytes(const uint8* Data, int32 Length);
	bool Put(uint64 Value, int32 Width = 1);
	bool Point(const FVector& Position);
	bool Address(FRTSNetAddress Value);
	uint64 Take(int32 Width = 1);
	bool ReadAddress(FRTSNetAddress& Out);
	FVector ReadPoint();
	int32 Used() const;
	bool Good() const;
	bool Skip(int32 Width);

private:
	const uint8* M_Data = nullptr;
	FRTSNetEvent* M_Output = nullptr;
	int32 M_Length = 0;
	int32 M_Used = 0;
	bool bM_Ok = true;
};

/** @brief Use identical size and flag rules when staging a send and walking an untrusted batch. */
struct FRTSNetEventWire
{
	static constexpr int32 MaxEntryBytes = FRTSNetEvent::Capacity + FRTSNetUnitIdWire::MaxBytes + 8;
	static bool Valid(const FRTSNetEvent& Event);
	/**
	 * @brief Rebuild the age on every resend.
	 * @param Event Packed body and original stamp.
	 * @param StampMs Current batch stamp.
	 * @param Out Entry scratch of MaxEntryBytes.
	 * @return Bytes written or zero on failure.
	 */
	static int32 Write(const FRTSNetEvent& Event, uint32 StampMs, uint8* Out);
	/**
	 * @brief Stage the whole batch before acknowledging any part.
	 * @param Header Supplies stamp, kind and count.
	 * @param Bytes Payload after the nine-byte header.
	 * @param Out Reusable scratch. Look masks split into individual fields.
	 * @return Only Ok permits admission.
	 */
	static ERTSNetEventRead Read(const FRTSNetBatchHeader& Header, TConstArrayView<uint8> Bytes,
	                             TArray<FRTSNetEvent>& Out);
	static bool HasGeneration(ERTSNetBatchEntryKind Kind);
	static bool Launch(const FRTSNetShellLaunch& Data, FRTSNetEvent& Out);
	static bool Impact(const FRTSNetShellImpact& Data, FRTSNetEvent& Out);
	static bool ReadLaunch(const FRTSNetEvent& Event, FRTSNetShellLaunch& Out);
	static bool ReadImpact(const FRTSNetEvent& Event, FRTSNetShellImpact& Out);
	static uint32 Aim(const FVector& Offset);
	static FVector AimOffset(uint32 Packed);

private:
	friend class FRTSNetEventSender;
	friend class FRTSNetStateSender;
	/**
	 * @brief A sender validates on admission. Retries only need to refresh the envelope.
	 * @param Event Sender-owned entry with unchanged address and body.
	 * @param StampMs Current batch stamp.
	 * @param Out Entry scratch of MaxEntryBytes.
	 * @return Number of bytes staged.
	 */
	static int32 WriteValidated(const FRTSNetEvent& Event, uint32 StampMs, uint8* Out);
};
