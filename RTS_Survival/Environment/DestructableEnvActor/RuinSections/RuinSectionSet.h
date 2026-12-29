// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"

#include "RuinSectionSet.generated.h"

class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UStaticMesh;

// Data of ruins that fall in sections. Docs/Environment/ParisRuinFall.md.

UENUM(BlueprintType)
enum class ERuinSectionKind : uint8
{
	Facade,
	Wall,
	Chimney,
	Roof,
	// Rubble that already lies there: carries nothing, never breaks loose, goes when the last wall is down.
	Heap
};

/** What a large section breaks into when it hits the ground; same space as the section. */
USTRUCT(BlueprintType)
struct FRuinChunkRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	FVector BoundsMin = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	FVector BoundsMax = FVector::ZeroVector;
};

/** One part of a house. All positions are in the space of the house mesh, cm. */
USTRUCT(BlueprintType)
struct FRuinSectionRow
{
	GENERATED_BODY()

	// Same pivot as the whole house, own collision hulls.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	ERuinSectionKind Kind = ERuinSectionKind::Facade;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	FVector BoundsMin = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	FVector BoundsMax = FVector::ZeroVector;

	// Wall face in square metres (one side); decides the health.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	float WallArea = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	bool bOnGround = false;

	// Street side of the wall; zero when the section has no plain outer face.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	FVector Outward = FVector::ZeroVector;

	// Sections this one stands on, with the contact area of each in square metres.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<int32> RestsOn;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<float> RestsOnArea;

	// Sections it touches sideways: they feel a part of its hits.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<int32> Beside;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<float> BesideArea;

	// Number of 50 cm squares of the ground plan under its walls; zero for parts without a wall (floors, roof pieces).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	int32 Cells = 0;

	// What is right below each square: X the number of the square, Y the section there, -1 for the ground.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<FIntPoint> Feet;

	// Where the section stands on the ground: its navigation blocks once the house is in sections.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<FVector> NavMin;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<FVector> NavMax;

	// Empty for small sections: they stay in one piece.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<FRuinChunkRow> Chunks;

	// Points on the wall as the player sees it, about one in every 50 cm: tells which wall a thing hangs on. The collision hulls
	// of two sections overlap at windows and corners, so they cannot.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin", AdvancedDisplay)
	TArray<FIntVector> WallPoints;

	FBox GetBounds() const { return FBox(BoundsMin, BoundsMax); }
	/** @return Squared distance to the nearest of the wall points; the largest number there is when it has none. */
	double GetSquaredWallDistance(const FVector& LocalPoint) const;
	bool GetIsHeap() const { return Kind == ERuinSectionKind::Heap; }
};

/** The sections of one house piece, written by Tools/ParisMap/ruinfall/ruin_fall_build.py. */
UCLASS(BlueprintType)
class URuinSectionSet : public UDataAsset
{
	GENERATED_BODY()

public:
	// The state mask on the wire has this many bits.
	static constexpr int32 MaxSections = 24;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<FRuinSectionRow> Sections;

	/**
	 * @brief The section a thing hangs on: the one with the nearest wall point, without points the nearest hull. From the data alone, so that everybody gets the same number:
	 * host and guest, before and after the house has changed to its sections.
	 * @param LocalPoint Place of the thing in the space of the house.
	 * @param GetMayHold Sections that may be asked.
	 * @return INDEX_NONE when none may be asked.
	 */
	int32 FindHolder(const FVector& LocalPoint, TFunctionRef<bool(int32)> GetMayHold) const;

	/** @return Distance to the nearest wall point of the whole house; the largest number there is without points. */
	double GetWallDistance(const FVector& LocalPoint) const;

private:
	int32 FindHolderByHulls(const FVector& LocalPoint, TFunctionRef<bool(int32)> GetMayHold) const;
};

/** Sounds of one size of fall. Empty entries are silent. */
USTRUCT(BlueprintType)
struct FRuinFallSounds
{
	GENERATED_BODY()

	// The wall gives way. Not played for walls eaten by the purple growth, which brings its own.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundBase> Crack;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundBase> Fall;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundBase> Impact;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundBase> Trickle;

	// Sections with at least this wall area use this set.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	float FromWallArea = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	float Volume = 1.f;
};

/** One dust effect with its own settings, so the look can change without new code. */
USTRUCT(BlueprintType)
struct FRuinDust
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dust")
	TObjectPtr<UNiagaraSystem> System;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dust")
	float Scale = 1.f;

	// User parameters of the effect; it ignores names it does not have.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dust")
	TMap<FName, FLinearColor> Colours;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dust")
	TMap<FName, float> Numbers;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dust")
	TMap<FName, bool> Switches;
};

/** Everything all falling ruins share: looks, sounds and strength. */
UCLASS(BlueprintType)
class URuinFallSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	// ---- Strength. A 75 mm hit does 167 to 210, so a wide facade bay falls after 5 or 6 hits.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float BaseHealth = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float HealthPerSquareMetre = 22.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float MinHealth = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float MaxHealth = 1000.f;

	// Hits weaker than this (rifles, machine guns) only scratch the plaster.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float MinDamage = 35.f;

	// For a shell that hits a wall itself, not a blast beside it; the growth is not changed by it.
	// -RTSRuinShellFactor=<n> tries another value (not in shipping builds).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float ShellFactor = 1.f;

	// Hits in the lower third of a wall that stands on the ground.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float FootFactor = 1.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float SpillDirect = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float SpillSplash = 0.35f;

	// A section falls when less than this share of its length still has something below it, down to the ground.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float MinStandingShare = 0.5f;

	// A longer end over the air falls in any case, cm.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float MaxOverhang = 300.f;

	// A shorter one may stay hanging on the wall beside it, cm.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Strength")
	float MaxStub = 150.f;

	// ---- What lies under it
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Harm")
	float InfantryHealthShare = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Harm")
	float OtherHealthShare = 0.08f;

	// ---- Look
	// Colour of all three kinds of dust: limestone, half way to the grey of the smoke on the map.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	FLinearColor DustColour = FLinearColor(0.267f, 0.241f, 0.211f);

	// The same for a section that wears the purple coat or was eaten by the growth.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	FLinearColor WornDustColour = FLinearColor(0.060f, 0.045f, 0.070f);

	// Small puffs out of the joints while a section cracks.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	FRuinDust CrackPuff;

	// Thin dust that is torn along behind a falling wall.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	FRuinDust FallVeil;

	// Where it hits the ground, one for about nine square metres of wall.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	FRuinDust ImpactCloud;

	// On top of it when the purple growth brought the section down; may be empty.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	FRuinDust WornSplash;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	TObjectPtr<UNiagaraSystem> DebrisSystem;

	// Loose stones; no collision, no navigation.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	TArray<TObjectPtr<UStaticMesh>> RubbleMeshes;

	// Thick pieces of wall that still show their stone courses.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	TArray<TObjectPtr<UStaticMesh>> BlockMeshes;

	// A bent balcony rail, for some of the upper street walls.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	TObjectPtr<UStaticMesh> RailMesh;

	// Low heaps under the stones where a large section fell.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	TArray<TObjectPtr<UStaticMesh>> HeapMeshes;

	// Beyond this distance rubble is not drawn, cm.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Look")
	float RubbleDrawDistance = 22000.f;

	// ---- Sound, sorted by FromWallArea
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TArray<FRuinFallSounds> Sounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundAttenuation> Attenuation;

	// One limit per layer, so ten walls at once stay a few clear sounds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundConcurrency> CrackConcurrency;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundConcurrency> ImpactConcurrency;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
	TObjectPtr<USoundConcurrency> TrickleConcurrency;

	/** @return The sound set of a section with this much wall; null without sets. */
	const FRuinFallSounds* FindSounds(float WallArea) const;
	/** @return Every mesh that can lie on the ground after a fall. */
	TArray<UStaticMesh*> GetAllRubble() const;
};

/** The ways one house piece can break: a placed house takes one by its place, the same on every machine. */
USTRUCT(BlueprintType)
struct FRuinPatterns
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<TObjectPtr<URuinSectionSet>> Sets;

	// Walls of this piece that a map holds as bare mesh instances become houses of this class (RuinBackWalls.cpp).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TSubclassOf<AActor> HouseClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TObjectPtr<UStaticMesh> HouseMesh;
};

/** All ruins of one map that fall in sections. The house Blueprints know nothing of it. */
UCLASS(BlueprintType)
class URuinFallCatalog : public UDataAsset
{
	GENERATED_BODY()

public:
	// By Blueprint name, for example BP_ParisHaus_P2_PartyWallLow.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TMap<FName, FRuinPatterns> Pieces;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TObjectPtr<URuinFallSettings> Settings;

	// Middles of the map's navigation blocks over courts that nobody can reach. Such a court opens when a wall beside it falls.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ruin")
	TArray<FVector> ClosedCourts;

	/** @return The set of this placed actor, or null when it does not fall in sections. */
	URuinSectionSet* FindSet(const AActor& Actor) const;
};

/** Which maps let their ruins fall in sections. On every other map the same houses die as a whole, as before. */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Ruin Falls"))
class URuinFallProjectSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// Short map name to URuinFallCatalog.
	UPROPERTY(Config, EditAnywhere, Category="Ruin")
	TMap<FName, FSoftObjectPath> CatalogByMap;
};
