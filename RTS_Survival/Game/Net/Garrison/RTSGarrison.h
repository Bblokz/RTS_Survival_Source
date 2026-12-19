#pragma once

#include "CoreMinimal.h"

class AApartmentDestructibleActor;
class ASquadUnit;
class ASquadController;
struct FRTSOrderIntent;
struct FRTSPlayerCommand;

/** @brief A soldier is the versioned identity. Its map building and authored socket change atomically. */
struct FRTSGarrison
{
	static constexpr uint16 WindowMove = 4;
	static TArray<uint8> Encode(uint32 Apartment, uint16 Socket);
	static void Publish(AApartmentDestructibleActor& Apartment, ASquadUnit& Soldier, bool bOccupied);
	static bool Apply(AActor& Actor, TConstArrayView<uint8> Bytes);
	static bool Observe(AActor& Actor, TArray<uint8>& Out);
	static FVector Position(const ASquadUnit& Soldier, const FVector& Sample);
	static bool ExitRequest(AActor* Proxy, TArray<ASquadController*>& Squads, FRTSOrderIntent& Intent);
	/**
	 * @brief Derive destinations exclusively from live host sockets or the authored door.
	 * @param World Match owning the verified map table.
	 * @param Intent Validated movement request with an apartment id.
	 * @param Command Resolved sources checked against the issuing seat.
	 * @return False for stale, occupied or hostile destinations.
	 */
	static bool Plan(UWorld& World, const FRTSOrderIntent& Intent, FRTSPlayerCommand& Command);
private:
	static bool Enter(AApartmentDestructibleActor& Home, FRTSPlayerCommand& Command);
};
