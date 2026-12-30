#pragma once

#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Gifts/PDMergeGiftGeometry.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "PDMergeGiftHit.generated.h"

class ASquadUnit;

enum class EPDMergeGiftHit : uint8
{
	Miss, Armour, Sting
};

namespace PDMergeGifts
{
	/** @brief A body sampled at the instant a fan or burst resolves. */
	struct FGiftCandidate
	{
		TWeakObjectPtr<ASquadUnit> Soldier;
		FVector Feet = FVector::ZeroVector;
		FCandidatePriority Priority;
	};

	/** @brief Records eligible soldier positions across two wire checks, including bodies outside the strand. */
	struct FWireSample
	{
		TMap<TWeakObjectPtr<ASquadUnit>, FVector> Feet;
		// Keep departures for this sweep and its burst, then drop them from the next baseline.
		TArray<TWeakObjectPtr<ASquadUnit>> Departed;
		double Seconds = 0.0;
	};

	/** @brief Chooses the first unoccluded ground crossing within the wire's active window.
	 * @param Source Host to ignore for line of sight.
	 * @param Owner Player whose weapon collision applies.
	 * @param Cast Frozen wire geometry and timing origin.
	 * @param Settings Wire dimensions and times.
	 * @param Previous Last sample, which may precede arming.
	 * @param Current Current sample of eligible ground soldiers.
	 * @return The crossing soldier and interpolated point, if the wire should spring.
	 */
	TOptional<FGiftCandidate> FirstCrossing(const AActor& Source, int32 Owner, const FPDGiftCast& Cast,
	                                      const FPDMergeSettings& Settings, const FWireSample& Previous,
	                                      const FWireSample& Current);

	/** @brief Owns one wire's samples and disarms it before trigger callbacks or expiry. */
	class FWireState
	{
	public:
		const FWireSample& Previous() const { return M_Previous; }
		bool IsFinished() const { return bM_Finished; }

		/** @brief Advances the wire once and preserves the pulse's two samples if it springs.
		 * @param Source Host to ignore for line of sight.
		 * @param Owner Player whose weapon collision applies.
		 * @param Cast Frozen wire geometry and timing origin.
		 * @param Settings Wire dimensions and times.
		 * @param Current Nearby sample, moved into the baseline only if the wire remains active.
		 * @return The single crossing that springs this wire, if any.
		 */
		TOptional<FGiftCandidate> Advance(const AActor& Source, int32 Owner, const FPDGiftCast& Cast,
		                                 const FPDMergeSettings& Settings, FWireSample& Current);

	private:
		FWireSample M_Previous;
		bool bM_Finished = false;
	};

	FGiftCandidate MakeCandidate(ASquadUnit& Soldier, const FVector& Position, double Metric);

	bool CanHit(ASquadUnit& Soldier, int32 Owner);

	/** @brief Checks ground placement and the wire strand with the ordinary weapon obstruction channel.
	 * @param Source Host to ignore in the trace.
	 * @param Owner Player whose weapon collision applies.
	 * @param From Trace origin.
	 * @param To Trace destination.
	 * @param ContactSoldier Soldier whose own body may occupy the endpoint.
	 * @return Whether the line reaches its destination.
	 */
	bool HasClearLine(const AActor& Source, int32 Owner, const FVector& From, const FVector& To,
	                  const ASquadUnit* ContactSoldier = nullptr);

	bool HasClearAimLine(const AActor& Source, int32 Owner, const FPDGiftCast& Cast,
	                     FHitResult* OutBlocker = nullptr, int32* OutPassed = nullptr);
}

/** @brief Resolves gift hits through the native trace penetration and damage code without mounting a weapon. */
UCLASS()
class UPDMergeGiftHit : public UWeaponState
{
	GENERATED_BODY()

public:
	void Init(const FWeaponData& Payload, int32 Owner, float DamageMultiplier);

	/** @brief Resolves cover, armour and venom on one candidate sampled by the delivery.
	 * @param Source Authoritative host of the active gift.
	 * @param Soldier Living candidate to hit.
	 * @param From Fan origin or burst centre.
	 * @param SampledCentre Soldier's body centre at the instant of the pulse.
	 * @param ContactSoldier Wire crosser to ignore as cover for the rest of the burst.
	 * @return Whether the ray missed, met armour or delivered a sting.
	 */
	EPDMergeGiftHit Sting(AActor& Source, ASquadUnit& Soldier, const FVector& From,
	                    const FVector& SampledCentre, const ASquadUnit* ContactSoldier = nullptr);

	/** @brief Orders this pulse's hits, testing the live source again after each damage callback.
	 * @param From The frozen fan origin or burst centre.
	 * @param Candidates The sampled bodies, sorted in this call.
	 * @param MaxVictims Number of contacts that may resolve against armour or health.
	 * @param GetSource Returns the live source while this cast is active.
	 * @param Crosser Wire crosser to ignore as cover for the rest of the burst.
	 * @return Number of resolved contacts.
	 */
	int32 StingPulse(const FVector& From, TArray<PDMergeGifts::FGiftCandidate>& Candidates, int32 MaxVictims,
	                 TFunctionRef<AActor*()> GetSource, TWeakObjectPtr<ASquadUnit> Crosser = {});
};
