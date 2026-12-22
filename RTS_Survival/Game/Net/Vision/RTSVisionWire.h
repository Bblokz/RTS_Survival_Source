#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetAddress.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"

namespace RTSVision
{
	// Integration assigns both control kinds in the shared enum.
	constexpr ERTSControl Change = ERTSControl::VisionChange;
	constexpr ERTSControl Mine = ERTSControl::MineView;
	constexpr int32 MaxRows = 16384;
	constexpr uint32 MaxRadius = 1000000;
	constexpr uint16 HumanPermille = 900;
	constexpr uint16 FullPermille = 1000;
	constexpr uint8 Host = 1;
	constexpr uint8 Guest = 2;
	constexpr uint8 Enemy = 3;
	// The highest player number; not every match has all four.
	constexpr uint8 Last = 4;
	constexpr uint8 Humans = 3;
	constexpr int32 Side = 256;
	constexpr int32 HistoryBytes = Side * Side / 8;
}

struct FRTSVisionKey
{
	uint64 Address = 0;
	uint32 Incarnation = 0;
	// Nonzero only for reveals. A moving reveal shares the carrier's identity.
	uint32 Reveal = 0;

	bool operator==(const FRTSVisionKey& Other) const = default;
	friend uint32 GetTypeHash(const FRTSVisionKey& Key)
	{
		return HashCombineFast(::GetTypeHash(Key.Address), HashCombineFast(Key.Incarnation, Key.Reveal));
	}
	bool Valid() const;
};

struct FRTSVisionRow
{
	FRTSVisionKey Key;
	uint32 Revision = 0;
	uint64 Effective = 0;
	uint64 Expiry = 0;
	uint32 Radius = 0;
	uint16 Modifier = RTSVision::FullPermille;
	uint8 Owner = 0;
	bool bEnabled = false;
	bool bRemoved = false;
	FIntPoint Centre = FIntPoint::ZeroValue;

	bool operator==(const FRTSVisionRow& Other) const = default;
	bool Active(uint64 Now) const
	{
		return bEnabled && not bRemoved && Now >= Effective && (not Expiry || Now < Expiry);
	}
	float Range() const
	{
		return float(Radius) * Modifier / RTSVision::FullPermille;
	}
	bool Valid(bool bMine) const;
	void Write(FRTSStartWire& Wire, bool bMine) const;
	static bool Read(FRTSStartWire& Wire, bool bMine, FRTSVisionRow& Out);
};

struct FRTSVisionStream
{
	uint32 LayoutRevision = 0;
	TSet<FRTSVisionKey> Reveals;
	TSet<FRTSVisionKey> Changed;
	TMap<FRTSVisionKey, FRTSVisionRow> Current;
	bool Apply(const FRTSVisionRow& Row, uint64 Now);
	void Advance(uint64 Now);
	void Forget(const FRTSVisionKey& Key);
private:
	// Ordered revisions can arrive together before either one reaches the movement draw time.
	TMap<FRTSVisionKey, TArray<FRTSVisionRow>> M_Pending;
	int32 M_NumPending = 0;
	void Commit(const FRTSVisionRow& Row);
};
