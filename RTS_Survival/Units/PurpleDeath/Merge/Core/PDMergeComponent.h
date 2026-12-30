#pragma once

#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"
#include "PDMergeComponent.generated.h"

class UCommandData;
class UHealthComponent;
class URTSComponent;
class UPDMergeSubsystem;

/** @brief Local merge state attached only to supported, initialized command owners. */
UCLASS()
class UPDMergeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	void Install(uint8 Pick, const FPDMergeSettings& Settings);
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	bool Update();
	bool HasLease(const ASquadController& Source, uint64 Serial) const;
	ASquadUnit* FrontMember(const ASquadController& Source, uint64 Serial);
	void Release(const ASquadController& Source, uint64 Serial);
	void Stop();
	bool CanReserve(const ASquadController& Source) const;
	int32 Room() const;
	int32 ReservedPoints() const;
	bool Reserve(ASquadController& Source, const FPDMergeOffer& Offer, uint64 Serial);
	void Contact(ASquadController& Source, uint64 Serial, ASquadUnit& Member, bool bInReach);
	FPDMergeSnapshot Read() const;
	bool HasRemoteSnapshot() const;
	bool ReadSourceLease(const ASquadController& Source, FPDMergeSourceSnapshot& OutSnapshot) const;
	uint8 GetClosedMembers() const { return M_ClosedMembers; }
	EPDMergeResult CanSpend() const;
	bool TrySpend(FPDGiftCast& Cast);
	void EndCast(uint32 Serial);
	void ApplyRemote(const FPDMergeSnapshot& Snapshot, bool bBaseline);

private:
	friend class UPDMergeSubsystem;
	friend class UPDMergeScenario;
	friend class FPDMergeCoreHealthWatch;
	friend class FPDMergeCoreGiftGrant;
	friend class FPDMergeRemoteCoreProjection;
	friend class FPDMergeRemoteCoreSourceChanges;

	void OnOwnerChanged(uint8 Previous, uint8 Current);
	void OnHealthLost(FObjectKey Member, uint32 Epoch);
	void OnRosterChanged();
	void WatchHealth(FObjectKey Member, UHealthComponent* HostHealth, UHealthComponent* MemberHealth);
	void ClearHealthWatch();
	bool Prune();
	bool PruneLease(const PDMerge::Core::FLease& Lease);
	bool ReleaseTrackedLease(FObjectKey Source, uint64 Serial);
	bool DropTrackedMember(FObjectKey Source, uint64 Serial, FObjectKey Member);
	bool StopTrackedIntake();
	void NoteFrontChange(FObjectKey PreviousFront);
	void QueueSourceChange(FObjectKey Source);
	void FlushSourceChanges();
	void ResolveContact(ASquadController& Source, uint64 Serial, ASquadUnit& Member, bool bInReach);
	void Commit(ASquadController& Source, uint64 Serial, ASquadUnit& Member, double Now);
	bool CreditReadyMember(UPDMergeComponent& SourceState, FObjectKey Source, uint64 Serial, FObjectKey Member, bool bCanRetire,
		const UCommandData* Card, double Now);
	/**
	 * @brief Keeps a current binding's view separate from authority state and ignores stale packets.
	 * @param Snapshot Resolved viewer snapshot on the guest game clock.
	 * @param bBaseline Whether the resolved view is a silent installation.
	 * @param Owner Current bound owner of the host.
	 * @param Current Guest game time at installation.
	 * @return True when the snapshot replaces the previous projection.
	 */
	bool StoreRemote(const FPDMergeSnapshot& Snapshot, bool bBaseline, uint8 Owner, double Current);
	void Changed(bool bBaseline = false);
	void Notify(bool bBaseline);
	void RefreshCardAndPanel();
	double Now() const;

	PDMerge::Core::FIntake M_Intake;
	TSet<FObjectKey> M_DirtySources;
	FPDMergeSettings M_Settings;
	FPDMergeSnapshot M_Remote;
	double M_RemoteReceived = 0.0;
	uint32 M_Revision = 0;
	uint8 M_Pick = 0;
	uint8 M_ClosedMembers = 0;
	uint8 M_RemoteOwner = 0;
	bool bM_Ended = false;
	bool bM_RemoteReceived = false;
	bool bM_RemoteOnly = false;
	bool bM_RemoteCurrent = false;
	bool bM_RemoteSilentFeed = false;
	bool bM_Committing = false;
	bool bM_Publishing = false;
	bool bM_FlushingSources = false;
	bool bM_IntakeDirty = false;
	bool bM_NotifyBaseline = false;

	EPDMergeResult M_LastGiftResult = EPDMergeResult::Unavailable;
	int32 M_LastRipePercent = 0;
	UPROPERTY()
	TWeakObjectPtr<UHealthComponent> M_ObservedHostHealth;
	UPROPERTY()
	TWeakObjectPtr<UHealthComponent> M_ObservedMemberHealth;
	FObjectKey M_ObservedMember;
	uint32 M_HealthWatchEpoch = 0;
	FDelegateHandle M_HostLossHandle;
	FDelegateHandle M_MemberLossHandle;
	FDelegateHandle M_OwnerHandle;
	FDelegateHandle M_PresentationHandle;
	FDelegateHandle M_RosterHandle;
};

