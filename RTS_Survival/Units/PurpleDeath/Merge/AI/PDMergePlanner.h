#pragma once

#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

class AActor;
class ASquadUnit;
class AEnemyController;
class URTSComponent;
enum class EAbilityID : uint8;

namespace PDMerge::AI
{
	enum class ERefusal : uint8
	{
		Allowed, Locked, TooEarly, Danger, Route, LastPack, NoInfantry, WrongRole, Quote, TooFewBodies, Aim, TooFewTargets
	};

	struct FMergeFacts
	{
		bool bAuthority = false;
		bool bStrategyAllows = false;
		bool bOrdersFree = false;
		bool bGroupClaimed = false;
		bool bDanger = false;
		bool bSafeRoute = false;
		bool bDefendedGap = false;
		bool bClosingInfantry = false;
		double InfantryAgeSeconds = -1.0;
		double InfantryDistanceCm = 0.0;
		double NowSeconds = 0.0;
		double QuietSeconds = 0.0;
		double TripCm = 0.0;
		float HostHealthFraction = 0.f;
		int32 OtherFreePacks = 0;
	};

	struct FMergePlan
	{
		ERefusal Result = ERefusal::Quote;
		int32 Members = 0;
		bool bFinishes = false;
		bool bPreferredHost = false;
		double TripCm = 0.0;
		uint32 StableId = 0;
	};

	FMergePlan PlanMerge(const FMergeFacts& Facts, const FPDMergeSettings& Settings, const FPDMergeQuote& Quote,
	                     uint32 StableId);
	bool Prefer(const FMergePlan& Candidate, const FMergePlan& Current);
	ERefusal CheckGift(EPDGiftShape Shape, bool bStationary, bool bObservedClosing, int32 VisibleTargets,
	                   EPDMergeResult AimResult, const FPDMergeSettings& Settings);

	struct FDonation
	{
		int32 Index = INDEX_NONE;
		int32 Bodies = 0;
		double TripCm = 0.0;
		uint32 StableId = 0;
		bool bAllowed = false;
	};

	TArray<FDonation> SelectDonors(TArray<FDonation> Packs, int32 KeepPacks, int32 MaxSources, int32 Required, int32 ToFinish);
	bool IsFreshEvidence(double Seen, double Now, double Memory);
	bool IsRecentDanger(double Seen, double Now, const FPDMergeSettings& Settings);
	bool IsQuietEvidence(double Seen, double Now, const FPDMergeSettings& Settings);
	bool HasUsefulInfantryEvidence(const FMergeFacts& Facts, const FPDMergeSettings& Settings);
	bool CanReviewGift(double Now, double NextSuccessfulCast);
	double GiftReviewDeadline(double Current, double Now, double Interval, bool bCast);
	bool CanKeepClaim(int32 Paid, int32 Goal, int32 LiveCredit, bool bAllowed);
	bool IsCandidate(const URTSComponent& Unit, bool bSquad);

	/** @brief Reviews gift targets and one investment per enemy owner on the existing ability timer. */
	class FPlanner
	{
	public:
		void SetCandidates(TArray<TWeakObjectPtr<AActor>>&& Candidates);
		void Tick(AEnemyController& Controller, TConstArrayView<TWeakObjectPtr<AActor>> RetreatUnits,
		          double Now, int32 Budget, bool bSquadsAllowed, bool bTanksAllowed);

	private:
		struct FContact
		{
			TWeakObjectPtr<ASquadUnit> Soldier;
			FVector Position = FVector::ZeroVector;
			FVector Previous = FVector::ZeroVector;
			double Seen = -1.0;
			double PreviousSeen = -1.0;
		};

		struct FDonor
		{
			TWeakObjectPtr<ASquadController> Squad;
			FPDMergeOffer Offer;
			double TripCm = 0.0;
			FVector PackPosition = FVector::ZeroVector;
			FVector HostPosition = FVector::ZeroVector;
		};

		struct FSearch
		{
			TWeakObjectPtr<AActor> Host;
			TArray<FDonor> Donors;
			int32 PacksVisited = 0;
			int32 FirstPack = 0;
		};

		struct FGroup
		{
			TWeakObjectPtr<AActor> Host;
			TArray<FDonor> Donors;
			TArray<FDonor> SparePacks;
			FMergePlan Rank;
			int32 Goal = 0;
			int32 InitialPaid = 0;
			double RankedSeconds = 0.0;
		};

		struct FClaim
		{
			TWeakObjectPtr<ASquadController> Squad;
			FPDMergeOffer Offer;
			uint64 Serial = 0;
		};

		struct FEvaluation;
		FMergeFacts ReadHostEvidence(AActor& Host, const FPDMergeSettings& Settings, const FEvaluation& Evaluation) const;
		bool IsHostSafe(AActor& Host, const FPDMergeSettings& Settings, const FEvaluation& Evaluation) const;
		bool IsPackSafe(ASquadController& Pack, const AActor& Host, EAbilityID Command,
		                const FPDMergeSettings& Settings, const FEvaluation& Evaluation) const;
		TArray<ASquadUnit*> Observe(AActor& Observer, int32 Owner, double Now, double Radius, bool* OutComplete = nullptr);
		bool BuildGiftPoint(const AActor& Host, const ASquadUnit& Soldier, const FPDMergeSettings& Settings,
		                    double Now, FVector& OutPoint, FVector& OutVelocity) const;
		bool ReviewGift(AActor& Host, TConstArrayView<ASquadUnit*> Visible, const FPDMergeSettings& Settings,
		                const FEvaluation& Evaluation);
		void ReviewInvestment(const FPDMergeSettings& Settings, const FEvaluation& Evaluation, int32 PackBudget);
		void CheckPack(ASquadController& Pack, AActor& Host, const FPDMergeSettings& Settings, const FEvaluation& Evaluation);
		void RankSearch(AActor& Host, const FPDMergeSettings& Settings, const FEvaluation& Evaluation);
		ECommandQueueError TryIssueMerge(AActor& Host, const FDonor& Donor, const FEvaluation& Evaluation);
		bool IssueGroup(const FEvaluation& Evaluation);
		void ReviewClaim(const FEvaluation& Evaluation);
		void EndClaim(double Now, double Backoff);
		bool HasRecentDanger(const FVector& Start, const FVector& End, double Now, const FPDMergeSettings& Settings) const;

		TArray<TWeakObjectPtr<AActor>> M_Hosts;
		TArray<TWeakObjectPtr<ASquadController>> M_Packs;
		TArray<FContact> M_Contacts;
		int32 M_NextHostIndex = 0;
		int32 M_NextInvestmentHostIndex = 0;
		int32 M_NextPackIndex = 0;
		double M_NextGiftPlanSeconds = 0.0;
		double M_NextInvestmentSeconds = 0.0;
		double M_ClaimBackoffSeconds = 0.0;
		bool bM_HasStrategicResult = false;
		FSearch M_Search;
		FGroup M_Best;
		TWeakObjectPtr<AActor> M_ClaimHost;
		TArray<FClaim> M_Claims;
		int32 M_ClaimGoal = 0;
	};
}
