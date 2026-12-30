#pragma once

#include "CoreMinimal.h"

class AActor;
class ASquadUnit;
class ASquadController;
class UWorld;
struct FPDMergeOrderGrant;
enum class ECommandQueueError : uint8;

/** Result of checking a proposed feeding order or gift. */
enum class EPDMergeResult : uint8
{
	Allowed, Unavailable, WrongOwner, WrongPair, Busy, Full, Wounded, NoRoom, OutOfRange, Growing, Spent, Cooling, InvalidGround, NoSight, AimBlocked
};

/** The two ways of delivering a Crawler sting. */
enum class EPDGiftShape : uint8
{
	None, Fan, Wire
};

/** A local upper bound on one squad's donation. Never transmit object pointers. */
struct FPDMergeOffer
{
	TArray<TWeakObjectPtr<ASquadUnit>> Members;
	int32 Limit = 0;
	TSharedPtr<const FPDMergeOrderGrant> Grant;
};

/** A side-effect-free answer for the cursor, the order queue and the AI. */
struct FPDMergeQuote
{
	EPDMergeResult Result = EPDMergeResult::Unavailable;
	FPDMergeOffer Offer;
	int32 Paid = 0;
	int32 Reserved = 0;
	int32 Capacity = 0;
};

/** Resolved numbers from the owner-editable data table, in centimetres and seconds. */
struct FPDMergeSettings
{
	EPDGiftShape Shape = EPDGiftShape::None;
	int32 Capacity = 0;
	int32 Weight = 0;
	int32 MaxSources = 0;
	float MinHealthFraction = 0.f;
	float TrialFraction = 0.f;
	float GapCm = 0.f;
	float SettleSpeedCms = 0.f;
	float SettleSeconds = 0.f;
	float StepSeconds = 0.f;
	float RepathSeconds = 0.f;
	float TimeoutSeconds = 0.f;
	float FeedSeconds = 0.f;
	float GrowthFeedSeconds = 0.f;
	float QuietSeconds = 0.f;
	float InterruptSeconds = 0.f;
	float RipenSecondsPerPoint = 0.f;
	float CooldownSeconds = 0.f;
	float MinRangeCm = 0.f;
	float RangeCm = 0.f;
	float AimHalfAngleDegrees = 0.f;
	float FanHalfAngleDegrees = 0.f;
	float DelaySeconds = 0.f;
	float WireLengthCm = 0.f;
	float WireWidthCm = 0.f;
	float WireLifeSeconds = 0.f;
	float BurstRadiusCm = 0.f;
	float DamageMultiplier = 0.f;
	int32 MaxVictims = 0;
	float AIStartSeconds = 0.f;
	float AIPlanSeconds = 0.f;
	float AIQuietSeconds = 0.f;
	float AIRadiusCm = 0.f;
	float AIHostHealthFraction = 0.f;
	float AIBackoffSeconds = 0.f;
	float AIThreatRangeCm = 0.f;
	float AIMemorySeconds = 0.f;
	int32 AIKeepPacks = 0;
	int32 AIMinFanTargets = 0;
};

/** A frozen aim shared by damage, previews and the visible warning. */
struct FPDGiftCast
{
	EPDGiftShape Shape = EPDGiftShape::None;
	FVector Origin = FVector::ZeroVector;
	FVector Aim = FVector::ZeroVector;
	double StartSeconds = 0.0;
	uint32 Serial = 0;
};

/** Value copy for one host. Times use the simulation clock, positions use world space. */
struct FPDMergeSnapshot
{
	int32 Paid = 0;
	float Ripe = 0.f;
	bool bTrialSpent = false;
	double ReadySeconds = 0.0;
	uint32 Revision = 0;
	TWeakObjectPtr<ASquadUnit> FeedingMember;
	double FeedStartSeconds = 0.0;
	double FeedEndSeconds = 0.0;
	FPDGiftCast Cast;
};

/** A source has a link only while it holds a live lease. No private queue or offer in this view. */
enum class EPDMergePhase : uint8
{
	None, Waiting, Approaching, Settling, Feeding
};

struct FPDMergeSourceSnapshot
{
	TWeakObjectPtr<AActor> Host;
	TWeakObjectPtr<ASquadUnit> FeedingMember;
	uint64 ExecutionSerial = 0;
	EPDMergePhase Phase = EPDMergePhase::None;
	double PhaseStartSeconds = 0.0;
	double PhaseDueSeconds = 0.0;
	uint8 ClosedMembers = 0;
};

namespace PDMerge
{
	inline constexpr uint8 Crawler = 4;
	inline constexpr uint8 Ram = 12;
	inline constexpr uint8 QuillWalker = 15;

	// Core owns the catalog, payment, ripening and shared gift clock.
	bool GetSettings(const AActor& Host, FPDMergeSettings& OutSettings);
	uint32 CatalogDigest(UWorld& World);
	bool Read(const AActor& Host, FPDMergeSnapshot& OutSnapshot);
	bool ReadSource(const ASquadController& Source, FPDMergeSourceSnapshot& OutSnapshot);
	FPDMergeQuote Quote(const ASquadController& Source, const AActor& Host);
	EPDMergeResult CanSpend(const AActor& Host);
	bool TrySpend(AActor& Host, FPDGiftCast& InOutCast);
	void EndCast(AActor& Host, uint32 Serial);

	// Orders own approach and retirement. Core owns the ordered reservations.
	EPDMergeResult Reserve(ASquadController& Source, AActor& Host, const FPDMergeOffer& Offer, uint64 Serial);
	ASquadUnit* FrontMember(const ASquadController& Source, uint64 Serial);
	bool HasReservation(const ASquadController& Source, uint64 Serial);
	void Release(ASquadController& Source, uint64 Serial);
	void StopIntake(AActor& Host);
	/** @brief Report continuous contact of the front member. Core resolves payment and may destroy the source.
	 * @param Source Command owner of the offered member.
	 * @param Serial Current command execution.
	 * @param Member The living body in contact.
	 * @param bInReach Whether the path to the host surface is clear and short enough.
	 */
	void Contact(ASquadController& Source, uint64 Serial, ASquadUnit& Member, bool bInReach);
	bool CanRetire(const ASquadController& Source, const ASquadUnit& Member);
	void Retire(ASquadController& Source, ASquadUnit& Member);
	bool CanFitGift(const AActor& Host);
	void SyncCard(AActor& Unit);
	ECommandQueueError IssueMerge(ASquadController& Source, AActor& Host, const FPDMergeOffer& Offer, bool bResetQueue);
	ECommandQueueError IssueGift(AActor& Host, const FVector& Point);

	// Gifts own aim geometry, damage and field lifetime.
	EPDMergeResult Aim(const AActor& Host, const FVector& Point, FPDGiftCast& OutCast);
	EPDMergeResult CastGift(AActor& Host, const FVector& Point);

	// Core publishes changes. Views, UI and transport consume copies only.
	void Show(AActor& Host, const FPDMergeSnapshot& State, bool bBaseline);
	void ShowTrigger(AActor& Host, const FVector& Point, uint32 Serial);
	void RefreshPanel(AActor& Unit);
	void BeforeRetire(ASquadController& Source, AActor& Host, ASquadUnit& Member);
	void Publish(AActor& Host, const FPDMergeSnapshot& State);
	void ApplyRemote(AActor& Host, const FPDMergeSnapshot& State, bool bBaseline);
}
