// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "WallSectionFallMotion.h"

#include "WallSectionFallSubsystem.generated.h"

class AActor;
class ATankMaster;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class URuinFallSettings;
class USoundBase;
class USoundConcurrency;
class UStaticMesh;
class UStaticMeshComponent;
class UWallFallSettings;
enum class EWallGroundSmokeImpact : uint8;
struct FRuinDust;
struct FRuinFallSounds;

/** One section that comes off a wall, ready to fall: pieces with their materials already made. */
struct FWallSectionFallRequest
{
	EWallFallKind Kind = EWallFallKind::Loose;
	// The wall it comes from: mesh, transform and custom primitive data (tint, soot).
	UStaticMeshComponent* Wall = nullptr;
	URuinFallSettings* Look = nullptr;
	FVector Direction = FVector::ForwardVector;
	TArray<FBox> Pieces;
	// cm2 of wall.
	TArray<float> Areas;
	// Per piece one material for every slot of the wall mesh.
	TArray<TArray<UMaterialInterface*>> Materials;
	// A breach leaves rubble of its own; this scales what the pieces leave.
	float RubbleShare = 1.f;
	int32 Seed = 0;
};

USTRUCT()
struct FWallActiveFall
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Meshes;

	UPROPERTY()
	TObjectPtr<URuinFallSettings> Look;

	FWallSectionFallMotion Motion;
	EWallFallKind Kind = EWallFallKind::Loose;
	TArray<float> Areas;
	TArray<TWeakObjectPtr<ATankMaster>> Tanks;
	// Where the section stood.
	FBox StoodIn = FBox(ForceInit);
	FVector Direction = FVector::ForwardVector;
	// Square metres of all pieces.
	float Area = 0.f;
	float RubbleShare = 1.f;
	float DustWait = 0.f;
	float LastImpact = -10.f;
	float Seconds = 0.f;
	// Carries the fractional share of clouds between ground contacts.
	double GroundSmokeOwed = 0.;
	bool bHasMoved = false;
	bool bHasHit = false;
	TBitArray<> HasRubble;
	int32 Seed = 0;
};

USTRUCT()
struct FWallQueuedGroundSmoke
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWallFallSettings> Settings;

	FVector Place = FVector::ZeroVector;
	double SpawnAt = 0.;
	float Scale = 0.f;
	float AliveSeconds = 0.f;
};

/**
 * @brief The pieces of walls that lose a section (UWallHoleDamageComponent, FWallSectionFallSettings): flies them, and gives
 * them their dust, sounds, camera shake and rubble. Ticks while pieces fall or ground smoke is waiting.
 */
UCLASS()
class UWallSectionFallSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return not M_Falls.IsEmpty() || not M_GroundSmokeQueue.IsEmpty(); }
	virtual ETickableTickType GetTickableTickType() const override
	{
		return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Conditional;
	}
	virtual TStatId GetStatId() const override;

	/** @brief Lets a section fall. A wall hidden by the fog of war only leaves its rubble. */
	void StartFall(const FWallSectionFallRequest& Request);

	/**
	 * @brief A ruin without falling pieces goes down: one bank of dust, the sounds of its size and rubble around it.
	 * @param Ruin The actor that goes down.
	 * @param Look Dust, sounds and rubble.
	 * @param Box World box of the ruin.
	 * @param Area Square metres of wall that go down.
	 */
	void PlayCollapse(const AActor& Ruin, URuinFallSettings& Look, const FBox& Box, float Area);

	/** @return How many pieces may still be made at this moment; walls ask before they cut a section. */
	int32 GetFreePieces() const;

	/** @return How many of the free pieces one section gets, so that walls falling together all have some. */
	static int32 GetPieceShare(int32 Wanted, int32 Free);

	/**
	 * @brief Which texels of a wall's field have wall behind them, traced once per mesh.
	 * @param Wall The wall, with its collision.
	 * @param Columns Field width.
	 * @param Rows Field height.
	 * @param GetSpan Gives the mesh-space line through the wall at a texel.
	 * @return Null when the mesh has no collision that knows its openings.
	 */
	TSharedPtr<const TBitArray<>> FindMasonry(const UStaticMeshComponent& Wall, int32 Columns, int32 Rows,
	                                          TFunctionRef<void(int32, FVector&, FVector&)> GetSpan);

	int32 GetFallCount() const { return M_Falls.Num(); }
	// Counted for tests.
	int32 GetStartedCount(const EWallFallKind Kind) const { return M_Started[int32(Kind)]; }
	int32 GetRubbleCount() const;

private:
	void TickFall(FWallActiveFall& Fall, float DeltaTime);
	void TickDust(FWallActiveFall& Fall, float DeltaTime);
	void OnPieceHit(FWallActiveFall& Fall, const FWallFallHit& Hit);
	void EndFall(FWallActiveFall& Fall);
	void FindTanks(FWallActiveFall& Fall) const;
	static void GetHulls(const FWallActiveFall& Fall, TArray<FWallFallHull>& OutHulls);

	// Look and sound (WallSectionFallEffects.cpp).
	bool GetIsNearCamera(const FVector& Place) const;
	void SpawnDust(const URuinFallSettings& Look, const FRuinDust& Dust, const FVector& Place, float Scale, bool bIsLarge);
	void SpawnBank(const URuinFallSettings& Look, const FBox& Box, float GroundZ, int32 MaxClouds, float Scale);
	/**
	 * @brief Reserves smoke slots for a rolling ground impact that can outlast the fall.
	 * @param Look The ruin look, which may include wall smoke.
	 * @param Box The piece or ruin's world bounds at impact.
	 * @param GroundZ Ground height to start the traces from and use if they miss.
	 * @param PieceArea Wall area of the piece, in square metres.
	 * @param SectionArea Wall area of the whole fall, in square metres.
	 * @param Speed Downward impact speed in cm/s, unused for a collapse without pieces.
	 * @param Impact How the wall meets the ground.
	 * @param CloudsOwed Running balance so later hits can use fractions left by earlier ones.
	 */
	void SpawnGroundSmoke(URuinFallSettings& Look, const FBox& Box, float GroundZ, float PieceArea, float SectionArea,
	                      float Speed, EWallGroundSmokeImpact Impact, double& CloudsOwed);
	void TickGroundSmoke();
	void SpawnGroundSmokeCloud(const FWallQueuedGroundSmoke& Smoke, double Now);
	/** @brief Plays one layer of the sound set for a wall of this size. */
	void PlayLayer(const URuinFallSettings& Look, float Area, TObjectPtr<USoundBase> FRuinFallSounds::* Layer,
	               USoundConcurrency* Limit, const FVector& Place, float Volume) const;
	void Shake(const FBox& Box, float Area) const;
	void ThrowStones(const URuinFallSettings& Look, const FBox& Box, float GroundZ, float Area, const FVector& Direction) const;
	/** @brief Stones, blocks and a low heap that stay. */
	void LeaveRubble(const URuinFallSettings& Look, const FBox& Box, float Area, float Share, FRandomStream& Random);
	void AddRubble(UStaticMesh* Mesh, const FTransform& Place, float DrawDistance);
	float FindGround(const FVector& Place, float Fallback) const;
	AActor* GetStage();

	UPROPERTY()
	TArray<FWallActiveFall> M_Falls;

	// Earliest spawn at the end so ticking can pop it before activating Niagara.
	UPROPERTY(Transient)
	TArray<FWallQueuedGroundSmoke> M_GroundSmokeQueue;

	// Holds the falling pieces and the rubble: the walls themselves sink or go.
	UPROPERTY()
	TObjectPtr<AActor> M_Stage;

	UPROPERTY()
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> M_Rubble;

	TMap<TObjectKey<UStaticMesh>, int32> M_RubbleReuse;
	TMap<TObjectKey<UStaticMesh>, TSharedPtr<const TBitArray<>>> M_Masonry;
	TArray<double> M_PuffTimes;
	TArray<double> M_CloudTimes;
	TArray<double> M_GroundSmokeExpiries;
	int32 M_Started[4] = {};
};
