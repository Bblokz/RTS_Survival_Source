#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

class AActor;
class ASquadController;
class ASquadUnit;
class UPDMergeComponent;
class UPDMergeSubsystem;
class UCommandData;
struct FPDMergeOffer;
struct FPDMergeSettings;

namespace PDMerge::Core
{
	/** @brief Records an approved permanent spawn before it becomes eligible for Merge. */
	void MarkPermanentSpawn(AActor& Unit);

	/** @brief Keeps the first loaded roster available to an early or late producer notification. */
	class FInitialCrawlerRoster
	{
	public:
		void Capture(bool bRosterReady, TArray<FObjectKey> Members);
		TArray<FObjectKey> TakeMembers(TConstArrayView<FObjectKey> PresentMembers);

	private:
		TArray<FObjectKey> M_Members;
		bool bM_Captured = false;
	};

	bool HasGiftGrant(const UCommandData& Data);
	bool CanSettle(const AActor& Host, const ASquadUnit& Member, float SpeedLimit);
	bool HasPermanentOrigin(const AActor& Actor);
	bool IsSupportedClass(const AActor& Actor);
	uint8 Pick(const AActor& Actor);
	uint8 Owner(const AActor& Actor);
	bool HasAuthority(const AActor& Actor);
	bool IsGuest(const AActor& Actor);
	bool IsHostAlive(const AActor& Actor);
	bool CanUseHost(const AActor& Actor);
	bool CanUseSource(const ASquadController& Source);
	bool CanKeepMember(const ASquadUnit& Member, const FPDMergeSettings& Settings);
	bool CanUseMember(const ASquadUnit& Member, const FPDMergeSettings& Settings);
	bool MatchesExecution(ASquadController& Source, const AActor& Host, uint64 Serial);
	void SortOffer(FPDMergeOffer& Offer, const AActor& Host);
	UPDMergeSubsystem* Subsystem(const AActor& Actor);
	UPDMergeComponent* Component(const AActor& Actor);
}

