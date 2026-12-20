#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../Stages/CoopMissionStage.h"
#include "CoopMissionHost.h"
#include "CoopMissionManager.generated.h"

class ASupplyPoint;
struct FCoopBerlinEffects;
struct FCoopMatchContext;

USTRUCT(BlueprintType)
struct FCoopViewerRow
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	int32 Kind = 0;

	UPROPERTY(BlueprintReadOnly)
	int32 Id = 0;

	UPROPERTY(BlueprintReadOnly)
	TArray<int64> Fields;
};

struct FCoopUnitObservation
{
	uint64 Unit = 0;
	uint8 Owner = 0;
	bool bInfantry = false;
	bool bAlive = false;
	FVector2D Position = FVector2D::ZeroVector;
};

/**
 * @brief Place once in the copy. Only the released host context may advance stages.
 */
UCLASS(Blueprintable)
class ACoopMissionManager : public AActor
{
	GENERATED_BODY()

public:
	static FString Suffix(uint32 Id);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Coop")
	void ForecourtEntered(AActor* Unit);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Coop")
	void SalvageAccepted(AActor* Target, uint8 EconomicOwner);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Coop")
	void TargetDestroyed(AActor* Target);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Coop")
	void ForgeObserved(bool bHostSight, bool bGuestSight, bool bEngaged);

	/**
	 * @brief Rebuild persistent HUD state without replaying expired cues on a replacement viewer.
	 * @param Stamp Undelayed host simulation milliseconds.
	 * @param Persistent Complete filtered journal picture.
	 * @param Live Newly committed transient cues only.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="Coop")
	void PresentCoop(int64 Stamp, const TArray<FCoopViewerRow>& Persistent, const TArray<FCoopViewerRow>& Live);
	/**
	 * @brief Detect omissions and references back to solo packages before cooking.
	 * @param Sources Original asset names in Berlin.
	 * @param Copies New stage asset names.
	 * @param Dependencies Hard and soft paths including instance overrides.
	 * @return True only for the reviewed inventory.
	 */
	static bool ValidInventory(const TArray<FString>& Sources, const TArray<FString>& Copies,
	                           const TArray<FString>& Dependencies);
	bool ValidateStages() const;
#if WITH_EDITOR
	bool AuditGraphs(FString& Error) const;
#endif
	bool Release(uint64 Generation, FBerlinRules Rules);
	/**
	 * @brief Capture current team occupancy without creating overlap actors during loading.
	 * @param Unit A living unit snapshot from the host roster.
	 * @param Frame Fresh step inputs with Forge sight supplied separately.
	 */
	void ObserveUnit(const FCoopUnitObservation& Unit, FBerlinMissionFrame& Frame) const;
	/**
	 * @brief Dispatch co-op map operations on authority while forwarding external commands to the context.
	 * @param Frame End-of-step observations.
	 * @param External P2, P4 and match actions in issue order.
	 * @param Out Journal packets to feed both viewers.
	 * @return False on an invalid generation or content error.
	 */
	bool Advance(FBerlinMissionFrame& Frame, TArray<FBerlinEffect>& External, CoopMissionWire::FParts& Out);
	const FCoopMissionHost& Host() const;
	const UCoopMissionStage* FindStage(int32 Id) const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend struct FCoopMatchContext;
	friend struct FCoopBerlinEffects;
	TSharedPtr<FCoopBerlinEffects> M_Effects;

	UPROPERTY(Transient)
	TWeakObjectPtr<ASupplyPoint> M_Relay;

	bool GetIsValidRelay() const;
	void SetRelayOwner(uint8 Owner);
	void CloseEffects();

	// Keep local archive notifications idempotent while pictures refresh and links reconnect.
	uint32 M_PendingLore = 0;
	uint32 M_ShownLore = 0;
	UPROPERTY(EditAnywhere, Instanced, Category="Coop")
	TArray<TObjectPtr<UCoopMissionStage>> M_Stages;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 M_PatrolDelayMs = 3000;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 M_TransferMs = 150000;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 M_FinishMs = 4000;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 M_HoldMs = 8000;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 M_SabotageMs = 90000;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 M_SecondSquadMs = 4000;

	struct FArea
	{
		EBerlinStage Id;
		FVector2D Centre;
		double RadiusSquared;
	};

	// Freeze geometry at release so roster sampling never traverses authored UObjects.
	TArray<FArea> M_Areas;
	FCoopMissionHost M_Host;
	bool bM_Dispatching = false;
	bool bM_Released = false;

	bool GetIsValidStage(int32 Index) const;
	void Dispatch(const FBerlinEffect& Effect, TArray<FBerlinEffect>& External);
};
