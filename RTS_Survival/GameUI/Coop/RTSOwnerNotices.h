#pragma once

#include "CoreMinimal.h"

enum class EPlayerError : uint8;
enum class ERTSResourceType : uint8;
class UPlayerResourceManager;
struct FOwnerNotice;

/**
 * @brief Short messages about the client's own economy: a payment that failed on the host, a building site that waits
 * for a resource, a supply load that came in. The host decides all three, so without these the client hears nothing.
 */
struct FRTSOwnerNotices
{
	/** @return Whether the message was for the other player and is on its way to them; false when it is shown here. */
	static bool RouteError(const UPlayerResourceManager& Payer, EPlayerError Error);

	/**
	 * @brief The text above a building site that cannot go on.
	 * @param Site The actor under construction, or a component of it.
	 * @return Whether the message was for the other player; false when it is shown here.
	 */
	static bool RouteShortage(const UObject* Site, EPlayerError Error, const FVector& Location, int32 MissingAmount);

	/** @brief What the client's supply truck brought in, above the place where it unloaded. */
	static void NoteDelivery(const UWorld* World, ERTSResourceType Resource, int32 Amount, const FVector& Location);

	/** @return Whether this was one of the messages above. */
	static bool Play(UWorld& World, const FOwnerNotice& Notice);

	/** @brief A location in whole centimetres, small enough for the free number of a notice. */
	static uint64 PackPoint(const FVector& Point);
	static FVector UnpackPoint(uint64 Packed);
};
