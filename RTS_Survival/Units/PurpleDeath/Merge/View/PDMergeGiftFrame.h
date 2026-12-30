#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
class UStaticMeshComponent;

namespace PDMergeView
{
	// An observation of an actual displayed component. Never synthesise a cue from the ledger.
	struct FGiftFrame
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		uint32 Serial = 0;
		int32 Phase = -1;
		float Age = 0.f;
		float EventAge = 0.f;
	};

	void AuditGiftFrame(const FGiftFrame& Frame);
	bool ReadGiftFrame(AActor& Host, FGiftFrame& Out);
}
#endif
