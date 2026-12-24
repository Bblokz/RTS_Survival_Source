// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

namespace HarvesterText
{
	enum class EMessage : uint8
	{
		NoDropOff,
		Waiting,
		StorageFull,
		// Higher ids encode the resource so the full signed amount remains available.
		Dumped
	};

	inline uint8 DumpId(const ERTSResourceType Resource)
	{
		return uint8(EMessage::Dumped) + uint8(Resource);
	}

	inline const TCHAR* Warning(const EMessage Message)
	{
		switch (Message)
		{
		case EMessage::NoDropOff:
			return TEXT("No Drop-Offs Available!");
		case EMessage::Waiting:
			return TEXT("Waiting for Drop-Off");
		case EMessage::StorageFull:
			return TEXT("Waiting for Drop-Off: Storage Full");
		default:
			return nullptr;
		}
	}
}
