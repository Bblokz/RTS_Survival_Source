// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

struct FRTSPlayerRoles
{
	uint8 Human;
	uint8 Active;
};

namespace RTSPlayers
{
	// Owner of things that belong to nobody (supply points before capture): never registered as a unit, hostile to
	// nobody and allied to nobody.
	inline constexpr int32 NeutralOwner = 0;
	// Solo defaults. The match supplies role masks independently of physical sides.
	inline constexpr int32 HumanPlayer = 1;
	// The one player on side A of the two-sided collision setup (see FRTSPlayers::IsCollisionSideA).
	inline constexpr int32 CollisionSideAPlayer = HumanPlayer;
	// Solo first AI. An unset owner (222) retains this fallback only outside a match.
	inline constexpr int32 FirstAIPlayer = 2;
	inline constexpr uint8 MatchEnemy = 3;
	inline constexpr int32 MaxPlayers = 4;
	// Arrays indexed by player number use this size; slot 0 is the neutral owner.
	inline constexpr int32 PlayerArraySize = MaxPlayers + 1;

	inline constexpr uint8 HumanPlayerBit = 1 << (HumanPlayer - 1);
	inline constexpr uint8 AllPlayersMask = (1 << MaxPlayers) - 1;
	inline constexpr uint8 AIPlayersMask = AllPlayersMask & ~HumanPlayerBit;
	// Players every world starts with: the human and the first AI player, as in the two-player game.
	inline constexpr uint8 DefaultActivePlayersMask = HumanPlayerBit | (1 << (FirstAIPlayer - 1));
}

/** @brief Who takes part in a network match and who is on whose side: fixed at the start and equal on both PCs. */
struct FRTSMatchSides
{
	// By player number, zero for a player that does not take part. The default is co-op: both humans against one AI.
	uint8 Teams[RTSPlayers::PlayerArraySize] = {0, 1, 1, 2, 0};

	bool GetPlays(const int32 Player) const
	{
		return Player > RTSPlayers::NeutralOwner && Player <= RTSPlayers::MaxPlayers && Teams[Player] != 0;
	}

	bool GetAreAllied(const int32 PlayerA, const int32 PlayerB) const
	{
		return GetPlays(PlayerA) && GetPlays(PlayerB) && Teams[PlayerA] == Teams[PlayerB];
	}

	/** Players 1 and 2 are the humans of every network match. */
	FRTSPlayerRoles GetRoles() const
	{
		constexpr uint8 BothHumans = 0x03;
		FRTSPlayerRoles Roles{BothHumans, 0};
		for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
		{
			Roles.Active |= GetPlays(Player) ? static_cast<uint8>(1 << (Player - 1)) : 0;
		}
		return Roles;
	}
};

/**
 * @brief Answers who a player is and who it fights, for up to RTSPlayers::MaxPlayers players.
 * Relations come from teams: players on one team are allied, everyone else is hostile. The default is free for all.
 * Everything that reads teams or relations is game thread only; give other threads a copy of the masks they need
 * (see FGetAsyncTarget). Capture roles on the game thread and use the explicit overloads in workers.
 */
class RTS_SURVIVAL_API FRTSPlayers
{
public:
	// ----------------- Who is this player -----------------

	static FORCEINLINE bool IsValidPlayer(const int32 Player)
	{
		return Player >= RTSPlayers::HumanPlayer && Player <= RTSPlayers::MaxPlayers;
	}

	static FORCEINLINE bool MenuCanPause(const FRTSPlayerRoles Roles)
	{
		return Roles.Human == RTSPlayers::HumanPlayerBit;
	}

	static FORCEINLINE bool HasMatchRoles()
	{
		return M_Roles.Human != RTSPlayers::HumanPlayerBit;
	}

	template<typename Visitor>
	static FORCEINLINE void ForEachHuman(const FRTSPlayerRoles Roles, Visitor&& Visit)
	{
		if (Roles.Human == RTSPlayers::HumanPlayerBit && (Roles.Active & RTSPlayers::HumanPlayerBit))
		{
			Visit(RTSPlayers::HumanPlayer);
			return;
		}
		uint32 Remaining = Roles.Human & Roles.Active;
		while (Remaining)
		{
			const uint8 Player = uint8(FMath::CountTrailingZeros(Remaining) + 1);
			Remaining &= Remaining - 1;
			Visit(Player);
		}
	}

	static FORCEINLINE FRTSPlayerRoles CaptureRoles()
	{
		return M_Roles;
	}

	static FORCEINLINE bool IsHumanPlayer(const int32 Player, const FRTSPlayerRoles Roles)
	{
		return IsPlayerInMask(Player, Roles.Human & Roles.Active);
	}

	static FORCEINLINE bool IsValidAIPlayer(const int32 Player, const FRTSPlayerRoles Roles)
	{
		return IsPlayerInMask(Player, Roles.Active & ~Roles.Human);
	}

	static FORCEINLINE bool IsAIPlayer(const int32 Player, const FRTSPlayerRoles Roles)
	{
		return IsValidAIPlayer(Player, Roles);
	}

	/** Only configured AI seats can register a controller in a match. */
	static FORCEINLINE bool IsValidAIPlayer(const int32 Player)
	{
		return HasMatchRoles() ? IsValidAIPlayer(Player, M_Roles)
			: Player >= RTSPlayers::FirstAIPlayer && Player <= RTSPlayers::MaxPlayers;
	}

	static FORCEINLINE bool IsNeutralOwner(const int32 Player)
	{
		return Player == RTSPlayers::NeutralOwner;
	}

	// Only legacy enemy defaults pass here. A live owner, including a guest capture, is already exact.
	static FORCEINLINE int32 EnemySeat()
	{
		return HasMatchRoles() ? RTSPlayers::MatchEnemy : RTSPlayers::FirstAIPlayer;
	}

	/** @return Whether this is a match of both humans on one team against the one AI player 3, as on the Berlin map. */
	static bool IsStandardCoop()
	{
		return HasMatchRoles() && M_Roles.Active == FRTSMatchSides().GetRoles().Active
			&& AreAllied(RTSPlayers::HumanPlayer, RTSPlayers::HumanPlayer + 1)
			&& AreHostile(RTSPlayers::HumanPlayer, RTSPlayers::MatchEnemy);
	}

	static FORCEINLINE int32 AuthoredAIPlayer(const int32 Owner)
	{
		const int32 Seat = Owner == RTSPlayers::FirstAIPlayer ? EnemySeat() : Owner;
		return IsValidAIPlayer(Seat) ? Seat : RTSPlayers::NeutralOwner;
	}

	static FORCEINLINE uint8 AuthoredSupplyOwner(const uint8 Owner)
	{
		if (not HasMatchRoles() || Owner == RTSPlayers::HumanPlayer)
		{
			return Owner;
		}
		return static_cast<uint8>(AuthoredAIPlayer(Owner));
	}

	static FORCEINLINE int32 CommandOwner(const int32 Owner)
	{
		if (HasMatchRoles())
		{
			return Owner == RTSPlayers::NeutralOwner || IsPlayerInMask(Owner, M_Roles.Active) ? Owner : INDEX_NONE;
		}
		return Owner == INDEX_NONE ? RTSPlayers::HumanPlayer : Owner;
	}

	// A missing manager means free AI or neutral orders only for an explicitly resolved owner.
	static FORCEINLINE bool HasMatchEconomyExemption(const int32 Owner)
	{
		return IsNeutralOwner(Owner) || IsValidAIPlayer(Owner, M_Roles);
	}

	static FORCEINLINE bool IsOnHumanTeam(const int32 Player)
	{
		return HasMatchRoles() ? (GetFriendlyMask(Player) & M_Roles.Human) != 0 : Player == RTSPlayers::HumanPlayer;
	}

	static FORCEINLINE bool IsHumanPlayer(const int32 Player)
	{
		return HasMatchRoles() ? IsHumanPlayer(Player, M_Roles) : Player == RTSPlayers::HumanPlayer;
	}

	/**
	 * In solo, everything that is not the human, neutral and unset owners included: the side that used to be "the enemy".
	 * Use it for "which stat table"; use IsCollisionSideB for "which side of the collision channels" and AreHostile
	 * for "do they fight".
	 */
	static FORCEINLINE bool IsAIPlayer(const int32 Player)
	{
		return HasMatchRoles() ? IsAIPlayer(Player, M_Roles) : Player != RTSPlayers::HumanPlayer;
	}

	/**
	 * Collision, hull physics and the two-sided nav areas know two sides. Side A is RTSPlayers::CollisionSideAPlayer:
	 * its bodies sit on COLLISION_OBJ_PLAYER (hull boxes on ECC_Vehicle) and its weapons trace on
	 * COLLISION_TRACE_HUMAN_WEAPONS. Says nothing about who controls the player or who fights whom.
	 */
	static FORCEINLINE bool IsCollisionSideA(const int32 Player)
	{
		return Player == RTSPlayers::CollisionSideAPlayer;
	}

	/**
	 * Every owner that is not on side A, neutral and unset owners included: bodies on COLLISION_OBJ_ENEMY (hull boxes
	 * on COLLISION_OBJ_ENEMY_HULL), weapons on COLLISION_TRACE_AI_WEAPONS. Players sharing this side are told apart
	 * by their owner bit (GetPlayerBit).
	 */
	static FORCEINLINE bool IsCollisionSideB(const int32 Player)
	{
		return not IsCollisionSideA(Player);
	}

	/**
	 * @return The slot to store and compare this owner with: players 1..MaxPlayers and the neutral owner map to
	 * themselves, any other value (unset 222) to neutral in co-op or the first AI player in solo.
	 */
	static FORCEINLINE int32 NormalizePlayer(const int32 Player)
	{
		return (Player >= RTSPlayers::NeutralOwner && Player <= RTSPlayers::MaxPlayers)
			       ? Player
			       : (HasMatchRoles() ? RTSPlayers::NeutralOwner : RTSPlayers::FirstAIPlayer);
	}

	/**
	 * @return The one bit of this player in every player mask (hostile, friendly, visible-to, collision filter);
	 * zero for the neutral owner, which is in no mask.
	 */
	static FORCEINLINE uint8 GetPlayerBit(const int32 Player)
	{
		const int32 Slot = NormalizePlayer(Player);
		return Slot == RTSPlayers::NeutralOwner ? 0 : static_cast<uint8>(1 << (Slot - 1));
	}

	/**
	 * @brief Exact test of a player against a mask copied to another thread: no normalizing of unset owners.
	 * @return False for every owner outside 1..MaxPlayers, so neutral and unset owners match no mask.
	 */
	static FORCEINLINE bool IsPlayerInMask(const int32 Player, const uint8 PlayerMask)
	{
		return IsValidPlayer(Player) && (PlayerMask & static_cast<uint8>(1 << (Player - 1))) != 0;
	}

	// ----------------- Who fights whom -----------------

	/** @return Bits of all players this player fights; none for the neutral owner. */
	static FORCEINLINE uint8 GetHostileMask(const int32 Player)
	{
		return M_HostileMaskByPlayer[NormalizePlayer(Player)];
	}

	/**
	 * @return Bits of the player itself and its allies; weapon queries ignore bodies carrying one of these bits.
	 * Zero for inactive slots and the neutral owner: they have no allies, and a full mask would let its shots pass through every unit.
	 */
	static FORCEINLINE uint8 GetFriendlyMask(const int32 Player)
	{
		const int32 Slot = NormalizePlayer(Player);
		if (IsNeutralOwner(Slot) || (HasMatchRoles() && not IsPlayerInMask(Slot, M_Roles.Active)))
		{
			return 0;
		}
		return static_cast<uint8>(~M_HostileMaskByPlayer[Slot] & M_Roles.Active);
	}

	/** False when either side is the neutral owner. */
	static FORCEINLINE bool AreHostile(const int32 PlayerA, const int32 PlayerB)
	{
		return (GetHostileMask(PlayerA) & GetPlayerBit(PlayerB)) != 0;
	}

	/** True for the same player and for players on one team; false when either side is the neutral owner. */
	static FORCEINLINE bool AreAllied(const int32 PlayerA, const int32 PlayerB)
	{
		return (GetFriendlyMask(PlayerA) & GetPlayerBit(PlayerB)) != 0;
	}

	/**
	 * @brief Whether damage of a player's weapon or area effect applies to something with this owner.
	 * @return True for hostile owners. Neutral things can only be damaged by the human, as before four players:
	 * they sit on the AI side of the collision channels, where only the human's weapons reach them.
	 */
	static FORCEINLINE bool CanPlayerDamageOwner(const int32 AttackingPlayer, const int32 TargetOwner)
	{
		return AreHostile(AttackingPlayer, TargetOwner)
			|| (IsNeutralOwner(TargetOwner) && IsHumanPlayer(AttackingPlayer));
	}

	static FORCEINLINE bool IsHostileToHuman(const int32 Player)
	{
		return (GetHostileMask(Player) & M_Roles.Human) != 0;
	}

	/** @return Whether at least one AI player is hostile to this player. */
	static FORCEINLINE bool HasHostileAIPlayer(const int32 Player)
	{
		return (GetHostileMask(Player) & M_Roles.Active & ~M_Roles.Human) != 0;
	}

	/**
	 * @return A number that changes whenever teams change or a unit changes owner. Whoever holds on to a target
	 * (weapons) stores it and re-checks hostility only when it differs, instead of on every tick.
	 */
	static FORCEINLINE uint32 GetRelationsVersion()
	{
		return M_RelationsVersion;
	}

	/** Called by URTSComponent after a unit changed owner at runtime, so held targets get re-checked. */
	static void NotifyUnitOwnerChanged();

	// ----------------- Who takes part -----------------

	/**
	 * @return Bits of the players that take part in this world: the human, the first AI player and every player that
	 * has had a unit. Per-shot area queries use it to leave out channels no hostile unit can be on.
	 */
	static FORCEINLINE uint8 GetActivePlayersMask()
	{
		return M_ActivePlayersMask;
	}

	/** @return Bits of the players this player fights that take part in this world. */
	static FORCEINLINE uint8 GetActiveHostileMask(const int32 Player)
	{
		return GetHostileMask(Player) & M_ActivePlayersMask;
	}

	/** Called by the unit manager when a unit of the player registers; a player stays active for the whole world. */
	static void MarkPlayerActive(int32 Player);

	// ----------------- Teams -----------------

	static int32 GetPlayerTeam(int32 Player);

	/**
	 * @brief Puts a player on a team; players sharing a team stop fighting each other from the next shot on.
	 * @param Player Player to move, 1..MaxPlayers.
	 * @param Team Any team number; the default is the player's own number (free for all).
	 */
	static void SetPlayerTeam(int32 Player, int32 Team);

	/** Every player on its own team: the state each world starts in. */
	static void ResetToFreeForAll();

	/** Free for all and only the default players active: called once for every new game world. */
	static void ResetForNewWorld();

	// ----------------- Actors -----------------

	/**
	 * @brief Finds who owns an actor; turrets and infantry weapons are child actors without an RTS component of
	 * their own, so the parent actors are asked too.
	 * @return Owning player of the first RTS component found on the actor or its parent actors (can be the neutral
	 * owner), or INDEX_NONE when there is none.
	 */
	static int32 GetOwningPlayerOfActor(const AActor* Actor);

	/** @return True when the actor is owned by a player hostile to Player; unowned and neutral actors never are. */
	static bool IsActorHostileToPlayer(const AActor* Actor, int32 Player);

	/** @return True when the actor is owned by Player or one of its allies; unowned and neutral actors never are. */
	static bool IsActorAlliedToPlayer(const AActor* Actor, int32 Player);

private:
	friend class URTSPlayerStatesSubsystem;
	friend class FRTSMatchRoleTest;
	friend class FRTSPlayerOneUITest;
	friend class FGlobalAirRosterTest;
	friend class FRTSEconomyOwnerTest;
	friend class FRTSEconomyCollisionTest;
	static void InstallMatchRoles(FRTSPlayerRoles Roles, const FRTSMatchSides& Sides = FRTSMatchSides());
	static void ClearMatchRoles();
	static FRTSPlayerRoles M_Roles;
	static void RebuildHostileMasks();

	static uint8 M_TeamByPlayer[RTSPlayers::PlayerArraySize];
	// Cached per player so the hot paths (every trace, every target request) are one array read.
	static uint8 M_HostileMaskByPlayer[RTSPlayers::PlayerArraySize];
	static uint8 M_ActivePlayersMask;
	static uint32 M_RelationsVersion;
};
