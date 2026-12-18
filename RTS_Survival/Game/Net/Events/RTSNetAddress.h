// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/State/RTSNetSquadSlotId.h"

enum class ERTSNetAddressKind : uint8
{
	Pawn, Soldier, Runtime, Map
};

/** @brief Capture the identity at the hook, before destruction or reuse of a slot. Zero means no target. */
struct FRTSNetAddress
{
	uint64 Id = 0;
	ERTSNetAddressKind Kind = ERTSNetAddressKind::Pawn;

	uint64 Key() const
	{
		return (Id << 2) | static_cast<uint8>(Kind);
	}

	bool IsWellFormed() const
	{
		FRTSNetSquadSlotId Slot;
		switch (Kind)
		{
		case ERTSNetAddressKind::Pawn:
			return Id != 1 && Id <= (MAX_uint64 >> 2);
		case ERTSNetAddressKind::Soldier:
			return FRTSNetSquadSlotId::TryFromUnitId(FRTSNetUnitId{Id}, Slot);
		case ERTSNetAddressKind::Runtime:
		case ERTSNetAddressKind::Map:
			return Id > 0 && Id <= MAX_uint32;
		}
		return false;
	}

	static uint8 WeaponByte(const uint8 Mount, const uint8 Weapon)
	{
		return (Mount & 7) | ((Weapon & 7) << 3);
	}
};
