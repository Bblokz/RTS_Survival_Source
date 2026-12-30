#pragma once

#include "Containers/ArrayView.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"

class UTexture2D;
class UImage;
class ACPPController;
struct FQueueCommand;
struct FRTSPlayerCommand;
struct FRTSOrderAddress;
struct FRTSOrderIntent;
struct FRTSOrderReceipt;
enum class EAbilityID : uint8;

namespace PDMergeUI
{
	inline constexpr int32 GiftSubtype = PDMerge::Crawler;

	enum class EIconMark : uint8
	{
		Ordinary, Trial, Spent, Barred
	};

	struct FSourcePreview
	{
		TWeakObjectPtr<ASquadController> Source;
		FPDMergeOffer Offer;
	};

	struct FMergePreview
	{
		TWeakObjectPtr<AActor> Host;
		EPDMergeResult Result = EPDMergeResult::Unavailable;
		FPDMergeSettings Settings;
		FPDMergeSnapshot State;
		TArray<FSourcePreview> Sources;
		int32 Reserved = 0;
		int32 Consumes = 0;
		int32 Living = 0;
		int32 Wounded = 0;
		int32 BusyPacks = 0;
	};

	/** @brief Keep the member identities frozen while distributing the available seats. */
	FPDMergeOffer TakePreviewShare(const FPDMergeOffer& Offer, int32& RemainingBodies);
	bool MakeMergeCommand(ASquadController* Source, AActor* Host, const FPDMergeOffer& Offer,
	                      bool bResetQueue, FRTSPlayerCommand& OutCommand);
	bool MakeGiftCommand(AActor* Primary, const FVector& Point, int32 Subtype, FRTSPlayerCommand& OutCommand);
	bool IsSelectionCurrent(uint64 IssuedRevision, uint64 CurrentRevision);
	bool CanHandOff(uint64 IssuedRevision, uint64 CurrentRevision, bool bRemoved,
	                int32 NumSelected, bool bHostSelectable);
	bool CanUseGuestProjection(bool bVisible, bool bCanControl, bool bBound);
	bool IsGuestReceiptFor(uint32 Request, const FRTSOrderIntent& Sent, const FRTSOrderIntent& Intent,
	                       const FRTSOrderReceipt& Receipt);
	bool IsGuestRetirementFor(const FRTSOrderIntent& Sent, const FRTSOrderAddress& Source,
	                          const FRTSOrderAddress& Host);
	bool CanApplyGuestHandoff(bool bAccepted, bool bFinalPayment, uint64 IssuedRevision, uint64 CurrentRevision,
	                          bool bRemoved, int32 NumSelected, bool bHostSelectable);

	enum class EGuestSourcePresence : uint8
	{
		Invalid, Bound, BindingGap, Removed
	};

	bool IsGuestOrderContextCurrent(uint32 IssuedConnection, uint32 CurrentConnection, bool bBaseline,
	                                bool bCanControl, uint64 IssuedRevision, uint64 CurrentRevision);
	bool IsGuestMergeAnchorCurrent(uint32 Issued, uint32 Current);

	/**
	 * @brief Keep the admitted owner through retirement without supplying an owner for an unresolved live source.
	 * @param Source The original order address.
	 * @param BindingOwner Current resolver owner, or unset after unbind. Map bindings carry INDEX_NONE.
	 * @param LiveActorOwner Actual owner while the original is live, or unset during terminal removal.
	 * @param VerifiedOwner Owner from the current roster for a live map source, or the actor owner for a pawn.
	 * @param AdmittedOwner Verified owner at submission.
	 */
	bool IsGuestMergeSourceOwnerCurrent(const FRTSOrderAddress& Source, TOptional<int32> BindingOwner,
	                                    TOptional<int32> LiveActorOwner, int32 VerifiedOwner, int32 AdmittedOwner);

	/**
	 * @brief Distinguish the old source's lifetime from the resolver revisions changed by paid bodies.
	 * @param Issued The unchanged request key.
	 * @param Binding Current source binding if one still exists.
	 * @param bPuppetPresent The original puppet still exists or is bound by the roster.
	 * @param bSameActor Every live actor found for the address or squad is the original puppet.
	 * @param bSameOwner The actual owner and any current binding agree with the admitted owner.
	 * @param bVisible A live original still passes fog and visibility checks.
	 * @param bMapRosterGap The admitted map row is gone but its original puppet still awaits removal.
	 * @return Presence for handoff tracking only.
	 */
	EGuestSourcePresence GuestMergeSourcePresence(const FRTSOrderAddress& Issued, const FRTSOrderAddress* Binding,
	                                              bool bPuppetPresent, bool bSameActor, bool bSameOwner, bool bVisible,
	                                              bool bMapRosterGap = false);

	/** @brief Keep the order acknowledgment and final paid evidence through either arrival order. */
	struct FGuestRetirementProgress
	{
		bool HasAccepted() const { return bM_Accepted; }
		bool AcceptReceipt(const FRTSOrderReceipt& Receipt);
		bool IsCurrent(EGuestSourcePresence Presence, double Now) const;
		bool ObserveSource(EGuestSourcePresence Presence, double Now);
		void NoteFinalPayment(double Now);
		bool CanTransfer(EGuestSourcePresence Presence, double Now, uint64 IssuedRevision, uint64 CurrentRevision,
		                 int32 NumSelected, bool bHostSelectable) const;

	private:
		double M_AwaitingSince = -1.0;
		bool bM_Accepted = false;
		bool bM_FinalPayment = false;
	};

	/**
	 * @brief Stage an installed, authoritative final payment notice for deferred local selection.
	 * @param World The guest world that installed the verified notice.
	 * @param Connection The notice's authenticated connection generation.
	 * @param Request The original guest order that paid for the final source member.
	 * @param Source The source order identity captured before removal.
	 * @param Host The original recipient order identity.
	 */
	void NoteGuestRetirement(UWorld& World, uint32 Connection, uint32 Request,
	                         const FRTSOrderAddress& Source, const FRTSOrderAddress& Host);
	int32 FindAcceptedOffer(TConstArrayView<FQueueCommand> Before, TConstArrayView<FQueueCommand> After,
	                        const TWeakObjectPtr<AActor>& Target);
	bool HasLiveOffer(TConstArrayView<FQueueCommand> Orders, int32 OfferId, const TWeakObjectPtr<AActor>& Target);
	TOptional<uint64> CaptureRetirementSelection(TConstArrayView<FQueueCommand> Orders, int32 OfferId,
	                                              const TWeakObjectPtr<AActor>& Target, uint64 IssuedRevision);

	FString Refusal(EPDMergeResult Result);
	FString QueueRefusal(ECommandQueueError Result);
	FString PreviewText(const FMergePreview& Preview);
	FString ProgressText(const FPDMergeSettings& Settings, const FPDMergeSnapshot& State,
	                     EPDMergeResult Spend, double Now);
	float CooldownFraction(const FPDMergeSettings& Settings, const FPDMergeSnapshot& State, double Now);
	const TCHAR* GiftName(EPDGiftShape Shape);
	bool IsPanelAbility(EAbilityID Ability);
	bool HasCard(AActor& Actor, EAbilityID Ability, int32 Subtype);
	UTexture2D* CardIcon(EAbilityID Ability, EPDGiftShape Shape, EIconMark Mark = EIconMark::Ordinary);
	UTexture2D* CardIconForPrimary(EAbilityID Ability, const AActor* Primary);
	EIconMark GiftIconMark(const FPDMergeSettings& Settings, const FPDMergeSnapshot& State);
	float UpdateGiftImage(UImage* Image, const AActor* Primary, int32 Subtype, double Now);
	bool IsGiftDescriptionSampleDue(double Now, float DeltaTime);
	bool HasMultipleSelections(const ACPPController& Controller);
	bool CardDescription(AActor* Primary, EAbilityID Ability, bool bMultiSelection,
	                     FText& OutTitle, FText& OutDescription);
}
