// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadSuppressed.h"

#include "BehSquadKnockedDown.generated.h"

class UAnimMontage;
class UAnimSequence;

/**
 * @brief A vehicle blew up next to the squad (FVehicleDeathBlast) or an HE shell of 75 mm or more landed close by
 * (FHEShellKnockdown): like suppression the whole squad goes down and its
 * orders wait, and the soldiers the blast reached are thrown flat (a hard fall, a moment lying, then a stand-up),
 * while the rest of the squad hits the dirt. The fall, the lying and the stand-up run on the FullBody slot with the
 * crew escape's clips; they are timed on this behaviour's lifetime, not on montage events, so soldiers off screen,
 * whose animation does not tick, still end up standing.
 */
UCLASS(Blueprintable)
class UBehSquadKnockedDown : public UBehSquadSuppressed
{
	GENERATED_BODY()

public:
	UBehSquadKnockedDown();

	/** @return Seconds from the blast until the squad stands again. */
	static float GetKnockedDownSeconds();

	/** @return Seconds of that the thrown soldiers take to stand up; the behaviour ends as they are up. */
	static float GetGetUpSeconds();

	/** @return Seconds after the squad is up again during which no blast knocks it down again. */
	static float GetRecoveryWindowSeconds();

	/**
	 * @brief A late fall still plays its clip without overwriting a newer pose.
	 * @param Soldier Puppet receiving the impact.
	 * @param Yaw Direction away from the blast.
	 * @param bApplyPose Whether the event may still set the facing and prone pose.
	 */
	static void NetCopy_Fall(ASquadUnit& Soldier, uint8 Yaw, bool bApplyPose);
	/**
	 * @brief Throws one soldier of the squad flat; call it right after the behaviour was added.
	 * @param Soldier A soldier of this behaviour's squad that the blast reached and that survived it.
	 * @param Epicenter Where the blast came from; he falls away from it.
	 */
	void KnockDownSoldier(ASquadUnit* Soldier, const FVector& Epicenter);

	/** @return How many soldiers this behaviour threw flat; tests read it. */
	int32 GetKnockedDownCount() const { return M_KnockedSoldiers.Num(); }

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRefreshed(UBehaviour* RefreshingBehaviour) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;
	virtual void OnTick(const float DeltaTime) override;

private:
	enum class EKnockedPhase : uint8
	{
		Falling,
		Lying,
		StandingUp
	};

	struct FKnockedSoldier
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		TWeakObjectPtr<UAnimMontage> Montage;
		EKnockedPhase Phase = EKnockedPhase::Falling;
		float FallEndSeconds = 0.f;
	};

	TArray<FKnockedSoldier> M_KnockedSoldiers;

	// World seconds at which the behaviour was added; the stand-up is timed from it.
	float M_AddedWorldSeconds = 0.f;

	float GetNowSeconds() const;
	float GetStandUpAtSeconds() const;
	void AdvanceSoldier(FKnockedSoldier& Knocked, float NowSeconds) const;
	void BeginLying(FKnockedSoldier& Knocked) const;
	void BeginStandUp(FKnockedSoldier& Knocked, float NowSeconds) const;
	void ReleaseKnockedSoldiers();

	static UAnimSequence* LoadRandomClip(const TArray<TSoftObjectPtr<UAnimSequence>>& Clips);
};
