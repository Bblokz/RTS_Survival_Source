// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PurpleDeathGround.generated.h"

struct FHitResult;
class FPurpleDeathField;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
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

	/** @brief Makes one of the parts that are still missing, to spread the work. @return False when there was none. */
	bool MakeNextPart();

	/** @brief The wet cover of a dangerous growth; a look that does not exist yet leaves the plain one. */
	void SetIsWet(bool bIsWet);

	/**
	 * @brief A material on something else that reads the same field as the cover, for instance rubble that lies in it.
	 * @param Name Name of the material in the folder of the growth.
	 * @return One shared instance for each name, kept up to date by this actor; null without a cover or without the material.
	 */
	UMaterialInstanceDynamic* GetFieldMaterial(const TCHAR* Name);

	/**
	 * @brief Dried cover thins out slowly in the picture, while its ground is free for a neighbour at once.
	 * @param Painted What the picture shows in a cell.
	 * @param Now What the growth says there.
	 * @param Time Growth time.
	 * @return Whether the picture keeps what it shows. A shell hole goes at once: it never dried.
	 */
	static bool GetKeepsDryCoat(const FPurpleDeathTexel& Painted, const FPurpleDeathTexel& Now, float Time);
	FPurpleDeathTexel GetPainted(int32 Cell) const { return M_Pixels.IsValidIndex(Cell) ? M_Pixels[Cell] : FPurpleDeathTexel(); }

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

	// Worn by things that are not part of the cover. A list of its own: the one above is made anew with the cover.
	UPROPERTY()
	TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> M_SharedMaterials;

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
	float M_Now = 0.f;
	// When the last dry coat that is kept may go; far away without one.
	float M_CoatEnd = MAX_flt;
	bool bM_IsWet = false;
	bool bM_HasTiles = false;

	void SetupTiles();
	void AddDetailKind(int32 Kind);
	UMaterialInterface* FindCoverMaterial(const TCHAR* Wet, const TCHAR* Plain) const;
	void SetFieldParameters() const;
	void SetFieldParametersOn(UMaterialInstanceDynamic& Material) const;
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
