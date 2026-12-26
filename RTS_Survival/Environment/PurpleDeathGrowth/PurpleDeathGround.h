// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PurpleDeathGround.generated.h"

struct FHitResult;
class FPurpleDeathField;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
struct FPurpleDeathCell;

/** One texel of the field texture as the shader reads it: 16 bits for each channel. */
struct FPurpleDeathTexel
{
	uint16 Arrival = MAX_uint16;
	uint16 Leave = MAX_uint16;
	uint16 Height = 0;
	// High byte: direction of the growth. Lowest bit: the height is known.
	uint16 Flags = 0;

	bool operator==(const FPurpleDeathTexel&) const = default;
};

/**
 * @brief Draws the cover: tiles whose vertices the material lifts onto the ground from a small texture with the arrival
 * times. The shader does the creeping and drying from the time alone, so a resting or growing cover costs no CPU;
 * only cells whose times changed are painted again, a few tiles per frame.
 */
UCLASS(NotBlueprintable, Transient)
class APurpleDeathGround : public AActor
{
	GENERATED_BODY()

public:
	APurpleDeathGround();

	/**
	 * @brief Paints what is due this frame.
	 * @param Field The growth.
	 * @param Time Growth time; the shader gets the difference with the world time.
	 */
	void Update(const FPurpleDeathField& Field, float Time);
	// Paints this place in the next update, before its turn: a shell hole has to be there at once.
	void PaintSoon(const FPurpleDeathField& Field, const FVector2D& Location, float RadiusCm);

	int32 GetNumTiles() const;
	int32 GetNumDetails() const { return M_NumDetails; }
	int32 GetNumWallDetails() const { return M_NumWallDetails; }
	int32 GetLastPaintedTiles() const { return M_LastPaintedTiles; }

private:
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_Tiles;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> M_Details;

	UPROPERTY()
	TObjectPtr<UTexture2D> M_FieldTexture;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> M_Materials;

	// What the texture holds now, to leave tiles alone that did not change.
	TArray<FPurpleDeathTexel> M_Pixels;
	TArray<int32> M_UrgentTiles;
	// Tiles that have an instance; it stays, the material hides dry ground.
	TBitArray<> M_TileIsDrawn;
	FIntPoint M_Size = FIntPoint::ZeroValue;
	FIntPoint M_MinCell = FIntPoint::ZeroValue;
	FIntPoint M_SizeInTiles = FIntPoint::ZeroValue;
	uint32 M_PaintedRevision = MAX_uint32;
	uint32 M_SweepRevision = 0;
	int32 M_NextTile = INDEX_NONE;
	int32 M_NumDetails = 0;
	// Cells whose small pieces are decided, whether they got one or not.
	TBitArray<> M_CellHasDetail;
	uint32 M_DetailRevision = MAX_uint32;
	int32 M_NextDetailTile = INDEX_NONE;
	int32 M_NumWallDetails = 0;
	int32 M_WallTracesLeft = 0;
	int32 M_LastPaintedTiles = 0;
	float M_TimeOffset = MAX_flt;

	void SetupTiles();
	void SetupDetails();
	void Resize(const FPurpleDeathField& Field);
	void SetTimeOffset(float Offset);
	void Sweep(const FPurpleDeathField& Field, TArray<int32>& OutChanged);
	/** @return True when a pixel changed. */
	bool PaintTile(const FPurpleDeathField& Field, int32 Tile);
	void DrawTile(const FPurpleDeathField& Field, int32 Tile);
	void SweepDetails(const FPurpleDeathField& Field);
	bool GetIsReadyForDetail(const FPurpleDeathField& Field, int32 Index) const;
	/** @return False when this frame has no wall traces left; the tile is finished next time. */
	bool AddDetails(const FPurpleDeathField& Field, int32 Tile);
	void AddDetailInCell(const FPurpleDeathField& Field, const FIntPoint& Local);
	void AddDetail(int32 Kind, const FIntPoint& Local, const FTransform& Place);
	bool FindWallPlace(const FPurpleDeathCell& Cell, const FVector2D& Centre, uint32 Hash, FTransform& OutPlace);
	bool GetHitsWall(const FVector& From, const FVector& Ahead, FHitResult& OutHit);
	static FTransform GetDetailPlace(bool bAlongGrowth, const FPurpleDeathCell& Cell, const FVector2D& Centre,
	                                 uint32 Hash);
	void Upload(TConstArrayView<int32> Tiles) const;
	static FPurpleDeathTexel PackCell(const FPurpleDeathField& Field, int32 Index);
	static FPurpleDeathTexel PackBlockedCell(const FPurpleDeathField& Field, int32 Index);
};
