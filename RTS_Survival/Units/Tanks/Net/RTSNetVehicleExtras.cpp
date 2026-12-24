// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Units/Tanks/BridgeLayer/BridgeLayerComponent.h"
#include "RTS_Survival/Units/Tanks/FuelTrailer/InfernusFuelTrailer.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"

namespace RTSNetVehicleExtras
{
	// First byte of the payload: which equipment the rest is about. A vehicle has at most one of them.
	// The field is shared with the harvesters' stock, which has a resource type here: keep these above every ERTSResourceType.
	enum class EKind : uint8
	{
		FuelTrailer = 0xE1, BridgeLayer
	};

	int32 Read(const AActor& Actor, const uint8, const TArrayView<uint8> Out)
	{
		const auto* const Tank = Cast<ATrackedTankMaster>(&Actor);
		if (not Tank || Out.Num() < 2)
		{
			return 0;
		}
		const int32 Bytes = Tank->NetCopy_ReadExtras(Out.RightChop(1));
		if (Bytes <= 0 || Bytes > MAX_uint8)
		{
			return 0;
		}
		Out[0] = uint8(Bytes);
		return Bytes + 1;
	}

	void Apply(AActor& Actor, const TConstArrayView<uint8> Data, const float LateSeconds)
	{
		auto* const Tank = Cast<ATrackedTankMaster>(&Actor);
		if (Tank && not Data.IsEmpty() && Data.Num() == int32(Data[0]) + 1)
		{
			Tank->NetCopy_ApplyExtras(Data.RightChop(1), LateSeconds);
		}
	}

	bool Register()
	{
		FRTSNetLookFields::Register(ERTSNetLookField::Stock, Read, Apply);
		return true;
	}

	const bool Registered = Register();
}

int32 ATrackedTankMaster::NetCopy_ReadExtras(const TArrayView<uint8> Out) const
{
	using RTSNetVehicleExtras::EKind;
	constexpr int32 TrailerBytes = 2;
	if (Out.Num() < TrailerBytes)
	{
		return 0;
	}
	const AInfernusFuelTrailer* const Trailer = GetFuelTrailer();
	if (bM_IsFuelTrailerLost || IsValid(Trailer))
	{
		Out[0] = uint8(EKind::FuelTrailer);
		Out[1] = bM_IsFuelTrailerLost ? 0 : Trailer->NetCopy_ReadHealthByte();
		return TrailerBytes;
	}
	const int32 BridgeBytes = IsValid(M_BridgeLayer) ? M_BridgeLayer->NetCopy_Read(Out.RightChop(1)) : 0;
	if (BridgeBytes <= 0)
	{
		return 0;
	}
	Out[0] = uint8(EKind::BridgeLayer);
	return BridgeBytes + 1;
}

void ATrackedTankMaster::NetCopy_ApplyExtras(const TConstArrayView<uint8> Bytes, const float LateSeconds)
{
	using RTSNetVehicleExtras::EKind;
	if (Bytes.Num() < 2)
	{
		return;
	}
	if (EKind(Bytes[0]) == EKind::BridgeLayer)
	{
		if (IsValid(M_BridgeLayer))
		{
			M_BridgeLayer->NetCopy_Apply(Bytes.RightChop(1), LateSeconds);
		}
		return;
	}
	if (EKind(Bytes[0]) != EKind::FuelTrailer)
	{
		return;
	}
	const uint8 HealthByte = Bytes[1];
	if (AInfernusFuelTrailer* const Trailer = GetFuelTrailer())
	{
		Trailer->NetCopy_ApplyHealthByte(HealthByte);
	}
	if (HealthByte == 0)
	{
		OnFuelTrailerLost();
	}
}
