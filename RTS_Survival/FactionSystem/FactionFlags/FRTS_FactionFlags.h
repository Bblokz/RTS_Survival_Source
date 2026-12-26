#pragma once

#include "CoreMinimal.h"

enum class ERTSFaction : uint8;
enum class EEnemyDirector : uint8;

/**
 * @brief Chooses which logo of the faction atlas a unit wears (custom primitive data 0) and gives real flags the team
 * colour of their holder. The logo materials paint only the marked part of a logo, and only when a colour was picked.
 * See Docs/Rendering/TeamColorShaders.md, "Faction logos and flags".
 */
class FRTS_FactionFlags
{
public:
	static void SetupFactionFlagsForActorPrimitives(AActor* ActorToSetDataOn);

	/**
	 * @brief For actors without an RTS component of their own (guns on building expansions).
	 * @param Actor The actor that wears the logo; its child actors get it too.
	 * @param OwningPlayer The player the actor fights for.
	 */
	static void SetupFactionFlagsForOwner(const AActor& Actor, int32 OwningPlayer);

	/** @brief Gives every vehicle and gun of an AI player its director's logo, for units placed before it registered. */
	static void RefreshFactionFlagsOfPlayer(const UWorld& World, int32 OwningPlayer);

	/**
	 * @brief Writes a team colour to the flags and banners of an actor; other meshes on it stay as they are.
	 * @param Actor The flag, or something that carries flags.
	 * @param TeamColor Alpha 0 gives the flag its original colours back.
	 */
	static void PaintFlags(const AActor& Actor, const FLinearColor& TeamColor);
	static void PaintFlagMesh(UMeshComponent& FlagMesh, const FLinearColor& TeamColor);

	/** @return Whether a material of the mesh shows a faction logo that can take the team colour. */
	static bool GetIsFlagMesh(const UMeshComponent& Mesh);

	/** @return The director an AI player fights for: its own one, else the one of the mission. */
	static EEnemyDirector GetDirectorOfPlayer(const UObject* WorldContextObject, int32 OwningPlayer);

	/**
	 * @brief A human on Shield (Rails) has a German faction too, which would give them its logo.
	 * @param OutDirector The director whose emblem the player wears; unchanged for a German player.
	 * @return Whether the player wears a Soviet emblem: every AI player, and a human who picked Shield (Rails).
	 */
	static bool TryGetEmblemDirector(const UObject* WorldContextObject, int32 OwningPlayer, EEnemyDirector& OutDirector);

	/** @return The atlas tile for an owner: the emblem of its director, or the logo of its German faction. */
	static int32 GetFlagIndexOfOwner(const UObject* WorldContextObject, ERTSFaction Faction, int32 OwningPlayer);
	static int32 GetFlagIndexOfDirector(EEnemyDirector Director);
	static void SetFlagOnActorAndAllChildren(const AActor* TargetActor, int32 FlagPrimitiveData);

	static int32 GetPrimitiveDataFlagIndexForFaction(ERTSFaction Faction, int32 OwningPlayer);
	
	private:
	
	
	static int32 FlagPrimitiveDataIndex;
	static int32 BreakThroughFactionAtlasIndex;
	static int32 StrikeDivisionFactionAtlasIndex;
	// The star of the Director of Shield, also for AI players without a director.
	static int32 SovietFactionAtlasIndex;
	static int32 ItalianFactionAtlasIndex;
	static int32 ForgeDirectorAtlasIndex;
	static int32 HarvestDirectorAtlasIndex;
	
};
