// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Misc/Crc.h"
#include "UObject/UObjectIterator.h"

/**
 * @brief Names an asset in four bytes. It is only looked for among the assets the guest has loaded, which are the ones
 * the abilities, units and mission of both players use. An asset that is not there is simply not shown.
 */
namespace RTSNetLoadedAsset
{
	inline int32 Key(const UObject* const Asset)
	{
		return Asset ? int32(FCrc::StrCrc32(*Asset->GetPathName())) : 0;
	}

	/** @brief Walks every loaded asset of the class, so call it for rare things only. */
	template <typename AssetType>
	AssetType* Find(const int32 Wanted)
	{
		if (Wanted == 0)
		{
			return nullptr;
		}
		for (TObjectIterator<AssetType> Asset; Asset; ++Asset)
		{
			if (Asset->IsAsset() && Key(*Asset) == Wanted)
			{
				return *Asset;
			}
		}
		return nullptr;
	}
}
