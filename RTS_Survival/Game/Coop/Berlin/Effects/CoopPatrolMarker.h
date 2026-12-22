#pragma once

#include "../../Missions/Host/CoopMissionContracts.h"

struct FAttackWaveRequest;

/** @brief Keep the solo heading filter on the host so a returning viewer sees the same arrow. */
struct FCoopPatrolMarker
{
	static constexpr uint32 AirIndex = CoopBerlin::PatrolCount;
	static constexpr uint32 Count = AirIndex + 1;
	static constexpr uint32 First = CoopMissionWire::FirstPatrolMarker;
	static_assert(First > CoopBerlin::MaxRunners && First + AirIndex == CoopMissionWire::LastPatrolMarker);

	FVector Location = FVector::ZeroVector;
	FVector Anchor = FVector::ZeroVector;
	float Heading = 0.f;
	bool bPresent = false;

	static bool IsGroup(const uint32 Id)
	{
		return Id >= First && Id <= CoopMissionWire::LastPatrolMarker;
	}

	void FaceRoute(const FAttackWaveRequest* Movement);
	void Face(const FVector& Target);
	FCoopRow Row(uint32 Index) const;
	void Sample(TArray<TWeakObjectPtr<AActor>>& Units);
};
