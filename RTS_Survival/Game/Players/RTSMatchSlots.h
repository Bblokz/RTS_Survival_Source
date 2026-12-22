#pragma once

#include "RTSPlayers.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"

struct FRTSCoopMatchSetup;
struct FRTSStartWire;

enum class ERTSSeatState : uint8
{
	Empty,
	Configured,
	Bound,
	Active,
	Suspended,
	Delegated,
	Released
};

// Only the installer can restore the process-wide defaults during travel cleanup.
struct FRTSMatchRegistration
{
	uint64 Next = 0;
	uint64 Live = 0;

	uint64 Claim()
	{
		if (Live)
		{
			return 0;
		}
		Live = ++Next;
		return Live;
	}

	bool Release(const uint64 Token)
	{
		if (not Token || Token != Live)
		{
			return false;
		}
		Live = 0;
		return true;
	}
};

struct FRTSSeatBinding
{
	ERTSSeatState State = ERTSSeatState::Empty;
	uint32 Generation = 0;

	bool Bind(uint32 NewGeneration);
	bool Activate();
	bool Suspend(uint32 ExpectedGeneration);
	bool Delegate();
	bool CanAttach(uint32 ExpectedGeneration) const;
};

struct FRTSSeatChoice
{
	uint8 Owner = 0;
	ERTSFaction Faction = ERTSFaction::NotInitialised;
	uint8 Palette = 0;
	uint32 Start = 0;
};

/** @brief Both peers derive identical rows from their frozen setup. Only the local viewer and bindings differ. */
class FRTSMatchSlots
{
public:
	static constexpr uint8 Host = 1;
	static constexpr uint8 Guest = 2;
	static constexpr uint8 Soviet = RTSPlayers::MatchEnemy;

	// Only for enemy providers and AI lists. Explicit human owners keep their original slot.
	static FORCEINLINE int32 FirstEnemy()
	{
		return FRTSPlayers::EnemySeat();
	}
	static bool GermanCrew(const FRTSMatchSlots* Slots, const int32 Owner)
	{
		const auto* const Choice = Slots ? Slots->Find(Owner) : nullptr;
		return Choice ? Choice->Faction != ERTSFaction::NotInitialised : Owner == Host;
	}
	static bool GuestAuthority(const bool bNetworkMatch, const int32 Player)
	{
		return bNetworkMatch && Player == Guest;
	}
	static constexpr uint8 AlliedTeam = 1;
	static constexpr uint8 SovietTeam = 2;
	// The humans are the same in every match; who else takes part differs, see Active.
	static constexpr FRTSPlayerRoles Roles = { 0x03, 0x07 };
	/** @return Bits of the players of the running match, or of a co-op match while there is none. */
	static uint8 Active()
	{
		return FRTSPlayers::HasMatchRoles() ? FRTSPlayers::CaptureRoles().Active : Roles.Active;
	}

	/** @brief Compare frozen lobby choices locally before accepting the host table.
	 * @param Setup Locally acknowledged value.
	 * @param Revision Revision acknowledged at freeze.
	 * @param Viewer Seat from authenticated travel.
	 * @return False leaves the table unchanged.
	 */
	bool Configure(const FRTSCoopMatchSetup& Setup, uint32 Revision, uint8 Viewer);
	bool ConfigureSmoke(uint8 Viewer, bool bCamo);
	/** @brief Validate the complete projection atomically, including seat order.
	 * @param Revision Frozen revision.
	 * @param First Host choice.
	 * @param Second Guest choice.
	 * @param EnemyPalette Camo or unused picker index.
	 * @param Viewer Local admitted seat.
	 * @param Sides Who takes part, and the teams.
	 * @param FourthPalette Colour of player 4, when it takes part.
	 * @return True only on first valid configuration.
	 */
	bool ConfigureRows(uint32 Revision, FRTSSeatChoice First, FRTSSeatChoice Second, uint8 EnemyPalette, uint8 Viewer,
		const FRTSMatchSides& Sides = FRTSMatchSides(), uint8 FourthPalette = 0);
	uint8 Viewer() const { return M_Viewer; }
	const FRTSMatchSides& Sides() const { return M_Sides; }
	/** @return Whether the two humans fight each other. */
	bool HumansAreRivals() const { return not M_Sides.GetAreAllied(Host, Guest); }
	const FRTSSeatChoice* Find(int32 Owner) const;
	FLinearColor Paint(int32 Owner) const;
	FLinearColor Icon(int32 Owner) const;
	FRTSSeatBinding* Binding(int32 Owner);
	bool Controls(int32 Driver, int32 Owner) const;
	/** @brief Keep inspection separate from takeover rights in the frozen cooperative team.
	 * @param Driver Registered input seat.
	 * @param Owner Seat of the visible target.
	 * @return Both human seats are active, or the driver holds control.
	 */
	bool CanInspect(int32 Driver, int32 Owner) const;
	uint8 ControlMask(int32 Driver) const;
	void WriteTable(FRTSStartWire& Body) const;
	bool ApplyTable(const FRTSStartWire& Body, FRTSStartWire& Reply);
	bool AcceptApplied(const FRTSStartWire& Body);
	bool Agreed() const { return bM_Agreed; }
	const FString& Digest() const { return M_Digest; }
	static bool ValidOwner(int32 Owner);
	static uint8 EnemySpawnOwner(int32 LegacyOwner);
	static bool ValidWireOwner(int32 Owner)
	{
		return not FRTSPlayers::HasMatchRoles() || ValidOwner(Owner);
	}

private:
	uint8 M_Viewer = 0;
	FRTSMatchSides M_Sides;
	FRTSSeatChoice M_Choices[RTSPlayers::PlayerArraySize];
	FLinearColor M_Paint[RTSPlayers::PlayerArraySize];
	FRTSSeatBinding M_Bindings[RTSPlayers::PlayerArraySize];
	// Retain the canonical bytes to reject noncanonical fields without parsing untrusted counts.
	TArray<uint8> M_Shared;
	FString M_Digest;
	bool bM_Agreed = false;
	void Encode(uint32 Revision);
	void WriteApplied(FRTSStartWire& Body) const;
};
