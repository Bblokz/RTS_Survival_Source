#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

class UDataTable;

namespace PDMerge::Catalog
{
	inline constexpr TCHAR AssetPath[] = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Merge/DT_PDMerge.DT_PDMerge");

	/** @brief Resolves the same authored rows for the game asset and the CSV fixture. */
	struct FResolved
	{
		bool Get(uint8 Host, FPDMergeSettings& OutSettings) const;
		bool IsLoaded() const { return M_Digest != 0; }
		uint32 GetDigest() const { return M_Digest; }
		void Load(const UDataTable* Table, bool bReportErrors);

	private:
		TMap<uint8, FPDMergeSettings> M_Pairs;
		uint32 M_Digest = 0;
	};
}

