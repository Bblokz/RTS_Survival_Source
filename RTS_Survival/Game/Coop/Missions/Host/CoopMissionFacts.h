#pragma once

#include "CoopMissionContracts.h"

enum class EBerlinTarget : uint8
{
	Ramp, SwitchTower, Drill, Cooling, Bunker, Factory
};

/** @brief Retain stable P5 identities across death callbacks and connection changes. */
class FCoopMissionFacts
{
public:
	bool Bind(uint64 Key, EBerlinTarget Kind);
	bool Ready() const;
	uint32 FactoryCount() const;
	bool Destroyed(uint64 Key);
	bool Salvaged(uint64 Key, uint8 EconomicOwner);
	/**
	 * @brief Distinguish a replacement HQ body during packing from destruction of the current HQ.
	 * @param Owner Economic seat, independent of temporary control.
	 * @param Life Monotonic P4 registration incarnation.
	 * @param Home Explicit P4 state, with destruction valid only after registration.
	 * @return True on a new accepted transition.
	 */
	bool HQChanged(uint32 Owner, uint32 Life, ECoopHome Home);
	void Capture(FBerlinMissionFrame& Frame) const;

private:
	struct FHome
	{
		uint32 Life = 0;
		ECoopHome State = ECoopHome::Pending;
	};

	FHome M_Homes[CoopBerlin::Seats];
	TMap<uint64, EBerlinTarget> M_Keys;
	TSet<uint64> M_Lost;
	uint32 M_Factories = 0;
	uint32 M_FactoriesLost = 0;
	uint8 M_Bindings = 0;
	uint8 M_Salvaged = 0;
	uint8 M_Forge = 0;
};
