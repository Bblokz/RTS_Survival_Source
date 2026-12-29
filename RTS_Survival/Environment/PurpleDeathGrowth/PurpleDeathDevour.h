// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathDevourHouses.h"
#include "PurpleDeathDevourMounds.h"
#include "PurpleDeathDevourRubble.h"
#include "PurpleDeathDevourStreets.h"
#include "PurpleDeathDevourVehicles.h"
#include "PurpleDeathDevourWarmup.h"

class AActor;
class UPurpleDeathGrowthSubsystem;
struct FPurpleDeathGrip;
struct FStreamableHandle;

/**
 * @brief What the Purple Death does to houses and vehicles: it climbs ruins and wears them down, and it takes vehicles
 * that stay in it. Owned by UPurpleDeathGrowthSubsystem, which calls it only while the growth is dangerous.
 */
class FPurpleDeathDevour
{
public:
	FPurpleDeathDevour() = default;
	// The parts write into the stats of their owner.
	FPurpleDeathDevour(const FPurpleDeathDevour&) = delete;
	FPurpleDeathDevour& operator=(const FPurpleDeathDevour&) = delete;

	/** @brief Host only: decides, and sends rows through UPurpleDeathGrowthSubsystem::SendDevourRow. */
	void TickHost(UPurpleDeathGrowthSubsystem& Growth);
	/** @brief Host and guest: coats, mounds and clocks between two rows. */
	void TickShared(UPurpleDeathGrowthSubsystem& Growth);
	/**
	 * @brief Host and guest, before the first nest opens: one step of asking the renderer for everything that it will show,
	 * so that a packaged game has compiled it by then. Call it in every tick until it says no.
	 * @param World World of the growth.
	 * @return Whether there is more to do; at once no when nothing is ever drawn.
	 */
	bool PrepareNextLook(const UWorld& World);
	/** @return The meshes of the growth that PrepareNextLook asks for. */
	static TArray<FString> GetBodyNames();
	/**
	 * @brief Host and guest: one row of the host.
	 * @param Growth Owner of this object.
	 * @param Payload The bytes that went into SendDevourRow.
	 * @param Time Growth time of the row.
	 */
	void ApplyRow(UPurpleDeathGrowthSubsystem& Growth, TConstArrayView<uint8> Payload, float Time);

	/** @param Time Growth time that goes into the same state. */
	void Capture(TArray<uint8>& Out, float Time) const;
	/** @brief Guest: replaces everything; coming again with the same content changes nothing that is seen or heard. */
	void Restore(UPurpleDeathGrowthSubsystem& Growth, TConstArrayView<uint8> State, float Time);
	/** @brief All growth is dead and dry: lets the vehicles go; the coats of houses and the mounds stay as they are. */
	void Sleep();
	void Reset();

	/** @brief Host and guest: what the speaker has to hum and creak for. */
	void AppendGrips(TArray<FPurpleDeathGrip>& Out, float Time) const;

	const FPurpleDeathDevourStats& GetStats() const { return M_Stats; }

	/** @return Whether this vehicle is sinking into the growth: nothing else may touch it any more. */
	static bool GetIsTaken(const AActor& Actor) { return FPurpleDeathDevourVehicles::GetIsTaken(Actor); }

	/**
	 * @brief Host: how far the cover is with a vehicle or gun, for an AI that wants to pull it out in time. Cheap: it only
	 * looks through the units that the cover knows.
	 * @param Unit Any unit.
	 * @return 0 to 1; 1 when it is taken, 0 when it does not stand in the cover or can never be taken.
	 */
	static float GetClockShare(const AActor& Unit);

	/**
	 * @brief Damage of the cover to a vehicle: it never kills one that stands in it, because the cover takes that one
	 * at its time. Fire of anybody else is not limited, and a vehicle that drives gets all of the damage.
	 * @param Vehicle Vehicle in the cover.
	 * @param Damage Damage of the step.
	 * @return The damage that leaves such a vehicle a last bit of health; Damage itself for all others.
	 */
	static float LimitDamage(const AActor& Vehicle, float Damage);

	/**
	 * @brief Host: damage of a spine to any unit. All of it, until the cover has slowed the vehicle; from then on a last
	 * bit of health stays, so that it is taken and does not end as a wreck. Driving makes no difference here.
	 * @param Unit Whoever the spine hits.
	 * @param Damage Damage of the hit.
	 * @return The damage to do. 0 means: do not call TakeDamage.
	 */
	static float LimitSpineDamage(const AActor& Unit, float Damage);

private:
	/** @brief Loads the coat and the mounds in the background, so that the first vehicle in the cover costs no hitch. */
	void LoadLooks();
	/** @return Whether the renderer is still busy with the nests, the heart and the arteries. */
	bool PrepareBodies();
	/** @brief Counts the time of a tick, and names the parts of one that took long. */
	void NoteTick(const TCHAR* What, float Time, TConstArrayView<double> PartMs);

	FPurpleDeathDevourStats M_Stats;
	TSharedPtr<FStreamableHandle> M_Looks;
	FPurpleDeathCoatWarmup M_Warmup;
	FPurpleDeathDevourHouses M_Houses{M_Stats};
	FPurpleDeathDevourStreets M_Streets{M_Stats};
	FPurpleDeathDevourVehicles M_Vehicles{M_Stats};
	FPurpleDeathDevourMounds M_Mounds;
	FPurpleDeathDevourRubble M_Rubble;
};
