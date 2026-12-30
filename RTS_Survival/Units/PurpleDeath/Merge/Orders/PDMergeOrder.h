#pragma once

#include "CoreMinimal.h"

class AActor;
class ICommands;
class UCommandData;
class ASquadController;
enum class ECommandQueueError : uint8;
struct FPDMergeOffer;
struct FQueueCommand;
struct FRTSPlayerCommand;

namespace PDMergeOrders
{
	bool HasGiftSlot(const UCommandData& Data);
	bool IsGiftHost(const AActor* Actor);
	bool ReadGiftPoint(const FRTSPlayerCommand& Command, FVector& OutPoint);
	ECommandQueueError IssueMergeOrder(ICommands& Unit, const FRTSPlayerCommand& Command, AActor* Target);
	ECommandQueueError IssueGiftOrder(ICommands& Unit, const FRTSPlayerCommand& Command);
	FPDMergeOffer RestrictOffer(const FPDMergeOffer& Offer, const FPDMergeOffer& Current);
	int32 StoreOffer(UCommandData& Queue, const FPDMergeOffer& Offer);
	bool HasOffer(const UCommandData& Queue, int32 OfferId);
	bool CanStartAcceptedMerge(AActor* Source, const FQueueCommand& Entry);
	void DropOffer(const UCommandData& Queue, int32 OfferId);
	void Start(AActor* Source, AActor* Host, const UCommandData& Queue, int32 OfferId, uint64 Serial);
	void Terminate(ASquadController& Source, uint64 Serial);
	void Abandon(ASquadController& Source, const UCommandData* Queue);
}
