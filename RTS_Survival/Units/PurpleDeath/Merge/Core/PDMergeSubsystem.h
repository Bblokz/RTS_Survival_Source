#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "Engine/EngineTypes.h"
#include "TimerManager.h"
#include "UObject/ObjectKey.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeCatalog.h"
#include "PDMergeSubsystem.generated.h"

class UPDMergeComponent;

/** @brief Registers eligible command owners and refreshes only pending registrations and active hosts. */
UCLASS()
class UPDMergeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	bool HasPermanentOrigin(const AActor& Unit) const;
	bool GetSettings(uint8 Host, FPDMergeSettings& OutSettings);
	uint32 GetCatalogDigest();
	UPDMergeComponent* FindIntake(const ASquadController& Source, uint64 Serial) const;
	void Activate(UPDMergeComponent& Host);
	void Remove(UPDMergeComponent& Host);
	bool IsRetiring(const ASquadUnit& Member) const;
	void MarkRetiring(ASquadUnit& Member);
	void ClearRetiring(FObjectKey Member);

private:
	friend void PDMerge::Core::MarkPermanentSpawn(AActor& Unit);

	double LoadCatalogOnce();
	void MarkPermanent(AActor& Unit);
	void CaptureInitialRoster(ASquadController* Squad);
	void MarkInitialRoster(ASquadController& Squad, PDMerge::Core::FInitialCrawlerRoster& Roster);
	UFUNCTION()
	void OnTrackedActorEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	void OnActorSpawned(AActor* Actor);
	void TryRegister(const TWeakObjectPtr<AActor>& WeakActor);
	void Update();
	void EnsureUpdate();

	PDMerge::Catalog::FResolved M_Catalog;
	double M_NextLoadAttempt = 0.;
	bool bM_ReportedDigest = false;
	bool bM_ShuttingDown = false;
	FDelegateHandle M_SpawnHandle;
	TMap<FObjectKey, PDMerge::Core::FInitialCrawlerRoster> M_InitialRosters;
	TSet<FObjectKey> M_PermanentUnits;
	FTimerHandle M_UpdateTimer;
	TSet<TWeakObjectPtr<AActor>> M_Pending;
	TSet<TWeakObjectPtr<UPDMergeComponent>> M_Active;
	TSet<FObjectKey> M_Retiring;
};

