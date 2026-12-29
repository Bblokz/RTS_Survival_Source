// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathGround.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PurpleDeathField.h"
#include "PurpleDeathMeshes.h"
#include "PurpleDeathTarget.h"

namespace PurpleDeathGround
{
	constexpr int32 TileCells = 8;
	constexpr int32 TilePixels = TileCells * TileCells;
	constexpr int32 TilesPerFrame = 24;
	// Tenths of a second since the first growth: enough for a match of 100 minutes.
	constexpr float TimeSteps = 10.f;
	constexpr uint16 NeverStep = MAX_uint16;
	constexpr float HeightOffset = 32768.f;
	// Beside a wall the cover climbs this high up its foot, and a moment later than the ground in front of it.
	constexpr float WallClimbCm = 75.f;
	constexpr float WallDelaySeconds = 1.5f;
	constexpr float OffsetToleranceSeconds = 0.02f;
	constexpr uint16 KnownGroundBit = 1;
	// The material thins a dry coat out until 21 seconds after the cell dried.
	constexpr float DryCoatSeconds = 22.f;

	constexpr int32 MaxDetails = 4000;
	// Finishes the tile it is in, so a few more are possible.
	constexpr int32 DetailsPerFrame = 12;
	constexpr int32 DetailDataFloats = 2;
	constexpr int32 DetailFadeCm = 7000;
	constexpr int32 DetailCullCm = 9000;
	const FName FieldName(TEXT("Field"));
	const FName FieldMinName(TEXT("FieldMin"));
	const FName TimeOffsetName(TEXT("TimeOffset"));

	constexpr uint32 PerMilleRange = 1000;
	constexpr uint32 SaltWall = 71;
	constexpr uint32 WallPerMille = 550;
	constexpr int32 WallTracesPerFrame = 48;
	constexpr float WallLookCm = 130.f;
	constexpr float WallLookUpCm = 70.f;
	constexpr float WallHalfWidthCm = 60.f;

	/** Which organisms stand in the cover and in how many of a thousand cells. */
	struct FDetailKind
	{
		const TCHAR* Mesh;
		uint32 PerMille;
		bool bAlongGrowth;
	};
	constexpr FDetailKind DetailKinds[] = {
		{TEXT("SM_PD_VeinFan_A"), 26, true},
		{TEXT("SM_PD_VeinFan_B"), 30, true},
		{TEXT("SM_PD_Pustules_A"), 34, false},
		{TEXT("SM_PD_Pustules_B"), 34, false},
		{TEXT("SM_PD_Tendril"), 9, false},
		{TEXT("SM_PD_Skirt_A"), 0, false},
		{TEXT("SM_PD_Skirt_B"), 0, false},
	};
	// The last ones stand at walls only.
	constexpr int32 NumWallKinds = 2;
	constexpr int32 FirstWallKind = UE_ARRAY_COUNT(DetailKinds) - NumWallKinds;

	uint16 PackTime(const float Time)
	{
		return Time >= PurpleDeath::Never ? NeverStep
			: uint16(FMath::Clamp(FMath::RoundToInt(Time * TimeSteps), 0, NeverStep - 1));
	}

	uint16 PackHeight(const float Height)
	{
		return uint16(FMath::Clamp(FMath::RoundToInt(Height + HeightOffset), 0, int32(MAX_uint16)));
	}

	uint32 HashCell(const FIntPoint& Cell, const uint32 Salt)
	{
		return MurmurFinalize32(HashCombineFast(HashCombineFast(uint32(Cell.X), uint32(Cell.Y) * 73856093u), Salt));
	}

	const FIntPoint Around[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
}

APurpleDeathGround::APurpleDeathGround()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Tiles = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Tiles"));
	SetRootComponent(M_Tiles);
	M_Tiles->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Tiles->SetCanEverAffectNavigation(false);
	M_Tiles->SetCastShadow(false);
	M_Tiles->bReceivesDecals = false;
	// A flat tile has no volume, so the distance field scene cannot hold it.
	M_Tiles->bAffectDistanceFieldLighting = false;
}

int32 APurpleDeathGround::GetNumTiles() const
{
	return M_Tiles->GetInstanceCount();
}

void APurpleDeathGround::Update(const FPurpleDeathField& Field, const float Time)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(APurpleDeathGround::Update);
	M_LastPaintedTiles = 0;
	M_Now = Time;
	if (Field.GetIsEmpty())
	{
		return;
	}
	if (M_Size != Field.GetSize() || M_MinCell != Field.GetMinCell())
	{
		Resize(Field);
	}
	SetTimeOffset(Time - GetWorld()->GetTimeSeconds());
	TArray<int32> Changed;
	for (const int32 Tile : M_UrgentTiles)
	{
		if (PaintTile(Field, Tile))
		{
			Changed.AddUnique(Tile);
		}
	}
	M_UrgentTiles.Reset();
	Sweep(Field, Changed);
	SweepDetails(Field);
	if (not Changed.IsEmpty())
	{
		Upload(Changed);
	}
	M_LastPaintedTiles = Changed.Num();
}

void APurpleDeathGround::Sweep(const FPurpleDeathField& Field, TArray<int32>& OutChanged)
{
	const int32 NumTiles = M_SizeInTiles.X * M_SizeInTiles.Y;
	if (M_NextTile == INDEX_NONE)
	{
		const bool bIsCoatOver = M_Now > M_CoatEnd;
		if (M_PaintedRevision == Field.GetRevision() && not bIsCoatOver)
		{
			return;
		}
		// Coats that are still kept set it again.
		M_CoatEnd = MAX_flt;
		M_SweepRevision = Field.GetRevision();
		M_NextTile = 0;
	}
	const int32 End = FMath::Min(M_NextTile + PurpleDeathGround::TilesPerFrame, NumTiles);
	for (; M_NextTile < End; ++M_NextTile)
	{
		if (PaintTile(Field, M_NextTile))
		{
			OutChanged.AddUnique(M_NextTile);
		}
	}
	if (M_NextTile >= NumTiles)
	{
		// Changes made during the sweep raise the revision again and start the next one.
		M_NextTile = INDEX_NONE;
		M_PaintedRevision = M_SweepRevision;
	}
}

void APurpleDeathGround::PaintSoon(const FPurpleDeathField& Field, const FVector2D& Location, const float RadiusCm)
{
	using namespace PurpleDeathGround;
	if (M_Size != Field.GetSize() || M_MinCell != Field.GetMinCell())
	{
		return;
	}
	const auto ToTile = [this](const FVector2D& Place)
	{
		const FIntPoint Cell(FMath::FloorToInt(Place.X / PurpleDeath::CellCm), FMath::FloorToInt(Place.Y / PurpleDeath::CellCm));
		return FIntPoint(FMath::Clamp((Cell.X - M_MinCell.X) / TileCells, 0, M_SizeInTiles.X - 1),
		                 FMath::Clamp((Cell.Y - M_MinCell.Y) / TileCells, 0, M_SizeInTiles.Y - 1));
	};
	const FIntPoint Low = ToTile(Location - FVector2D(RadiusCm));
	const FIntPoint High = ToTile(Location + FVector2D(RadiusCm));
	for (int32 Y = Low.Y; Y <= High.Y; ++Y)
	{
		for (int32 X = Low.X; X <= High.X; ++X)
		{
			M_UrgentTiles.AddUnique(Y * M_SizeInTiles.X + X);
		}
	}
}

void APurpleDeathGround::Resize(const FPurpleDeathField& Field)
{
	using namespace PurpleDeathGround;
	const TArray<FPurpleDeathTexel> OldPixels = MoveTemp(M_Pixels);
	const FIntPoint OldSize = M_Size;
	const FIntPoint OldShift = M_MinCell - Field.GetMinCell();
	M_Size = Field.GetSize();
	M_MinCell = Field.GetMinCell();
	M_SizeInTiles = FIntPoint(FMath::DivideAndRoundUp(M_Size.X, TileCells), FMath::DivideAndRoundUp(M_Size.Y, TileCells));
	const int32 NumTiles = M_SizeInTiles.X * M_SizeInTiles.Y;
	M_Pixels.Init(FPurpleDeathTexel(), M_Size.X * M_Size.Y);
	// A dry coat is only in the picture, so it moves to the new one.
	for (int32 Index = 0; Index < OldPixels.Num(); ++Index)
	{
		const FIntPoint Local = FIntPoint(Index % OldSize.X, Index / OldSize.X) + OldShift;
		if (Local.X >= 0 && Local.Y >= 0 && Local.X < M_Size.X && Local.Y < M_Size.Y)
		{
			M_Pixels[Local.Y * M_Size.X + Local.X] = OldPixels[Index];
		}
	}
	M_UrgentTiles.Reset();
	M_TileIsDrawn.Init(false, NumTiles);
	M_NextTile = INDEX_NONE;
	M_NumDetails = 0;
	M_NumWallDetails = 0;
	M_CellHasDetail.Init(false, M_Pixels.Num());
	M_NextDetailTile = INDEX_NONE;
	M_DetailRevision = MAX_uint32;
	while (MakeNextPart())
	{
	}
	M_Tiles->ClearInstances();
	for (UInstancedStaticMeshComponent* const Detail : M_Details)
	{
		if (IsValid(Detail))
		{
			Detail->ClearInstances();
		}
	}

	M_FieldTexture = UTexture2D::CreateTransient(M_Size.X, M_Size.Y, PF_A16B16G16R16);
	if (not IsValid(M_FieldTexture))
	{
		return;
	}
	M_FieldTexture->SRGB = false;
	M_FieldTexture->Filter = TF_Nearest;
	M_FieldTexture->NeverStream = true;
	for (int32 Tile = 0; Tile < NumTiles; ++Tile)
	{
		(void)PaintTile(Field, Tile);
	}
	FTexture2DMipMap& Mip = M_FieldTexture->GetPlatformData()->Mips[0];
	void* const Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, M_Pixels.GetData(), M_Pixels.Num() * sizeof(FPurpleDeathTexel));
	Mip.BulkData.Unlock();
	M_FieldTexture->UpdateResource();
	M_PaintedRevision = Field.GetRevision();
	SetFieldParameters();
	M_TimeOffset = MAX_flt;
}

void APurpleDeathGround::SetFieldParameters() const
{
	if (not IsValid(M_FieldTexture))
	{
		return;
	}
	for (UMaterialInstanceDynamic* const Material : M_Materials)
	{
		SetFieldParametersOn(*Material);
	}
	for (const TPair<FName, TObjectPtr<UMaterialInstanceDynamic>>& Shared : M_SharedMaterials)
	{
		SetFieldParametersOn(*Shared.Value);
	}
}

void APurpleDeathGround::SetFieldParametersOn(UMaterialInstanceDynamic& Material) const
{
	using namespace PurpleDeathGround;
	Material.SetTextureParameterValue(FieldName, M_FieldTexture);
	Material.SetVectorParameterValue(FieldMinName, FLinearColor(M_MinCell.X, M_MinCell.Y, M_Size.X, M_Size.Y));
}

UMaterialInstanceDynamic* APurpleDeathGround::GetFieldMaterial(const TCHAR* Name)
{
	if (not IsValid(M_FieldTexture))
	{
		return nullptr;
	}
	if (const TObjectPtr<UMaterialInstanceDynamic>* const Known = M_SharedMaterials.Find(FName(Name)))
	{
		return *Known;
	}
	UMaterialInterface* const Material = FPurpleDeathMeshes::FindMaterial(Name);
	UMaterialInstanceDynamic* const Dynamic = Material != nullptr ? UMaterialInstanceDynamic::Create(Material, this) : nullptr;
	if (Dynamic == nullptr)
	{
		return nullptr;
	}
	SetFieldParametersOn(*Dynamic);
	// Right after the texture was made anew there is no offset yet; the next update sets it.
	if (M_TimeOffset < MAX_flt)
	{
		Dynamic->SetScalarParameterValue(PurpleDeathGround::TimeOffsetName, M_TimeOffset);
	}
	M_SharedMaterials.Add(FName(Name), Dynamic);
	return Dynamic;
}

UMaterialInterface* APurpleDeathGround::FindCoverMaterial(const TCHAR* Wet, const TCHAR* Plain) const
{
	UMaterialInterface* const Material = bM_IsWet ? FPurpleDeathMeshes::FindMaterial(Wet) : nullptr;
	return Material != nullptr ? Material : FPurpleDeathMeshes::FindMaterial(Plain);
}

void APurpleDeathGround::SetIsWet(const bool bIsWet)
{
	if (bM_IsWet == bIsWet)
	{
		return;
	}
	bM_IsWet = bIsWet;
	if (not bM_HasTiles)
	{
		return;
	}
	// Tiles and small pieces stay where they are; only what they wear changes.
	M_Materials.Reset();
	const auto Wear = [this](UInstancedStaticMeshComponent* const Part, UMaterialInterface* const Material)
	{
		if (not IsValid(Part) || Material == nullptr)
		{
			return;
		}
		UMaterialInstanceDynamic* const Dynamic = UMaterialInstanceDynamic::Create(Material, this);
		for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
		{
			Part->SetMaterial(Slot, Dynamic);
		}
		M_Materials.Add(Dynamic);
	};
	Wear(M_Tiles, FindCoverMaterial(TEXT("M_PD_GroundWet"), TEXT("M_PD_Ground")));
	UMaterialInterface* const Detail = FindCoverMaterial(TEXT("M_PD_DetailWet"), TEXT("M_PD_Detail"));
	for (UInstancedStaticMeshComponent* const Part : M_Details)
	{
		Wear(Part, Detail);
	}
	SetFieldParameters();
	M_TimeOffset = MAX_flt;
}

bool APurpleDeathGround::MakeNextPart()
{
	if (not bM_HasTiles)
	{
		bM_HasTiles = true;
		SetupTiles();
		return true;
	}
	if (M_Details.Num() < UE_ARRAY_COUNT(PurpleDeathGround::DetailKinds))
	{
		AddDetailKind(M_Details.Num());
		return true;
	}
	return false;
}

void APurpleDeathGround::SetupTiles()
{
	UStaticMesh* const Tile = FPurpleDeathMeshes::Find(TEXT("SM_PD_GroundTile"));
	UMaterialInterface* const Material = FindCoverMaterial(TEXT("M_PD_GroundWet"), TEXT("M_PD_Ground"));
	if (Tile == nullptr || Material == nullptr)
	{
		return;
	}
	(void)M_Tiles->SetStaticMesh(Tile);
	UMaterialInstanceDynamic* const Dynamic = UMaterialInstanceDynamic::Create(Material, this);
	M_Tiles->SetMaterial(0, Dynamic);
	M_Materials.Add(Dynamic);
}

void APurpleDeathGround::AddDetailKind(const int32 Kind)
{
	using namespace PurpleDeathGround;
	UMaterialInterface* const Material = FindCoverMaterial(TEXT("M_PD_DetailWet"), TEXT("M_PD_Detail"));
	UStaticMesh* const Mesh = FPurpleDeathMeshes::Find(DetailKinds[Kind].Mesh);
	if (Mesh == nullptr || Material == nullptr)
	{
		// Keeps its place in the list, so kinds and components stay in step.
		M_Details.Add(nullptr);
		return;
	}
	UInstancedStaticMeshComponent* const Detail = NewObject<UInstancedStaticMeshComponent>(this);
	Detail->SetupAttachment(GetRootComponent());
	(void)Detail->SetStaticMesh(Mesh);
	Detail->SetNumCustomDataFloats(DetailDataFloats);
	Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Detail->SetCanEverAffectNavigation(false);
	Detail->SetCastShadow(false);
	Detail->bAffectDistanceFieldLighting = false;
	Detail->bReceivesDecals = false;
	Detail->SetCullDistances(DetailFadeCm, DetailCullCm);
	UMaterialInstanceDynamic* const Dynamic = UMaterialInstanceDynamic::Create(Material, this);
	for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
	{
		Detail->SetMaterial(Slot, Dynamic);
	}
	Detail->RegisterComponent();
	M_Materials.Add(Dynamic);
	M_Details.Add(Detail);
}

void APurpleDeathGround::SetTimeOffset(const float Offset)
{
	if (FMath::Abs(Offset - M_TimeOffset) < PurpleDeathGround::OffsetToleranceSeconds)
	{
		return;
	}
	M_TimeOffset = Offset;
	for (UMaterialInstanceDynamic* const Material : M_Materials)
	{
		Material->SetScalarParameterValue(PurpleDeathGround::TimeOffsetName, Offset);
	}
	for (const TPair<FName, TObjectPtr<UMaterialInstanceDynamic>>& Shared : M_SharedMaterials)
	{
		Shared.Value->SetScalarParameterValue(PurpleDeathGround::TimeOffsetName, Offset);
	}
}

FPurpleDeathTexel APurpleDeathGround::PackCell(const FPurpleDeathField& Field, const int32 Index)
{
	using namespace PurpleDeathGround;
	const FPurpleDeathCell& Cell = Field.GetCell(Index);
	if (Cell.Terrain != FPurpleDeathField::TerrainOpen)
	{
		return PackBlockedCell(Field, Index);
	}
	return FPurpleDeathTexel{PackTime(Cell.Arrival), PackTime(Cell.Leave), PackHeight(Cell.Height),
	                         uint16(uint16(Cell.Direction) << 8 | KnownGroundBit)};
}

FPurpleDeathTexel APurpleDeathGround::PackBlockedCell(const FPurpleDeathField& Field, const int32 Index)
{
	using namespace PurpleDeathGround;
	const FIntPoint Size = Field.GetSize();
	const FIntPoint Local(Index % Size.X, Index / Size.X);
	const bool bIsWall = Field.GetCell(Index).Terrain >= FPurpleDeathField::TerrainRefused;
	const FPurpleDeathCell* First = nullptr;
	for (const FIntPoint& Step : Around)
	{
		const FIntPoint Next = Local + Step;
		if (Next.X < 0 || Next.Y < 0 || Next.X >= Size.X || Next.Y >= Size.Y)
		{
			continue;
		}
		const FPurpleDeathCell& Beside = Field.GetCell(Next.Y * Size.X + Next.X);
		const bool bIsBetter = Beside.Terrain == FPurpleDeathField::TerrainOpen &&
			(First == nullptr || Beside.Arrival < First->Arrival);
		First = bIsBetter ? &Beside : First;
	}
	if (First == nullptr)
	{
		return FPurpleDeathTexel{NeverStep, NeverStep, PackHeight(0.f), 0};
	}
	if (not bIsWall)
	{
		// Ground nobody looked at yet: only its height helps the slope towards it.
		return FPurpleDeathTexel{NeverStep, NeverStep, PackHeight(First->Height), KnownGroundBit};
	}
	const float Arrival = First->Arrival < PurpleDeath::Never ? First->Arrival + WallDelaySeconds : First->Arrival;
	return FPurpleDeathTexel{PackTime(Arrival), PackTime(First->Leave), PackHeight(First->Height + WallClimbCm),
	                         uint16(uint16(First->Direction) << 8 | KnownGroundBit)};
}

bool APurpleDeathGround::PaintTile(const FPurpleDeathField& Field, const int32 Tile)
{
	using namespace PurpleDeathGround;
	const FIntPoint Low = FIntPoint(Tile % M_SizeInTiles.X, Tile / M_SizeInTiles.X) * TileCells;
	const FIntPoint High = (Low + FIntPoint(TileCells)).ComponentMin(M_Size);
	bool bChanged = false;
	bool bHasGrowth = false;
	for (int32 Y = Low.Y; Y < High.Y; ++Y)
	{
		for (int32 X = Low.X; X < High.X; ++X)
		{
			const int32 Index = Y * M_Size.X + X;
			const FPurpleDeathTexel Pixel = PackCell(Field, Index);
			FPurpleDeathTexel& Painted = M_Pixels[Index];
			if (bM_IsWet && GetKeepsDryCoat(Painted, Pixel, M_Now))
			{
				const float End = Painted.Leave / TimeSteps + DryCoatSeconds;
				M_CoatEnd = M_CoatEnd < MAX_flt ? FMath::Max(M_CoatEnd, End) : End;
			}
			else if (not (Painted == Pixel))
			{
				Painted = Pixel;
				bChanged = true;
			}
			bHasGrowth |= Painted.Arrival != NeverStep;
		}
	}
	if (bHasGrowth && not M_TileIsDrawn[Tile])
	{
		DrawTile(Field, Tile);
	}
	return bChanged;
}

bool APurpleDeathGround::GetKeepsDryCoat(const FPurpleDeathTexel& Painted, const FPurpleDeathTexel& Now, const float Time)
{
	using namespace PurpleDeathGround;
	// Only cover of a dead nest is painted with both times, the leaving last: a hole loses its arrival when it is cut.
	const bool bHasDried = Painted.Arrival != NeverStep && Painted.Leave != NeverStep && Painted.Arrival <= Painted.Leave;
	return bHasDried && Now.Arrival == NeverStep && Time < Painted.Leave / TimeSteps + DryCoatSeconds;
}

void APurpleDeathGround::DrawTile(const FPurpleDeathField& Field, const int32 Tile)
{
	using namespace PurpleDeathGround;
	M_TileIsDrawn[Tile] = true;
	if (M_Tiles->GetStaticMesh() == nullptr)
	{
		return;
	}
	const FIntPoint TileAt(Tile % M_SizeInTiles.X, Tile / M_SizeInTiles.X);
	const FIntPoint FirstCell = M_MinCell + TileAt * TileCells;
	const int32 Middle = FMath::Min((TileAt.Y * TileCells + TileCells / 2), M_Size.Y - 1) * M_Size.X +
		FMath::Min(TileAt.X * TileCells + TileCells / 2, M_Size.X - 1);
	// The material sets the height; this one only keeps the bounds near the ground.
	const float Height = float(M_Pixels[Middle].Height) - HeightOffset;
	const FVector Corner(FirstCell.X * PurpleDeath::CellCm, FirstCell.Y * PurpleDeath::CellCm,
	                     M_Pixels[Middle].Flags != 0 ? Height : 0.f);
	(void)M_Tiles->AddInstance(FTransform(Corner), true);
}

void APurpleDeathGround::SweepDetails(const FPurpleDeathField& Field)
{
	using namespace PurpleDeathGround;
	if (M_NextDetailTile == INDEX_NONE)
	{
		if (M_DetailRevision == Field.GetRevision())
		{
			return;
		}
		M_DetailRevision = Field.GetRevision();
		M_NextDetailTile = 0;
	}
	const int32 LastDetail = FMath::Min(M_NumDetails + DetailsPerFrame, MaxDetails);
	const int32 End = FMath::Min(M_NextDetailTile + TilesPerFrame, M_TileIsDrawn.Num());
	M_WallTracesLeft = WallTracesPerFrame;
	while (M_NextDetailTile < End && M_NumDetails < LastDetail)
	{
		if (M_TileIsDrawn[M_NextDetailTile] && not AddDetails(Field, M_NextDetailTile))
		{
			return;
		}
		++M_NextDetailTile;
	}
	if (M_NextDetailTile >= M_TileIsDrawn.Num() || M_NumDetails >= MaxDetails)
	{
		M_NextDetailTile = INDEX_NONE;
	}
}

bool APurpleDeathGround::AddDetails(const FPurpleDeathField& Field, const int32 Tile)
{
	using namespace PurpleDeathGround;
	const FIntPoint Low = FIntPoint(Tile % M_SizeInTiles.X, Tile / M_SizeInTiles.X) * TileCells;
	// The outer cells of the grid have no neighbours to look at.
	const FIntPoint High = (Low + FIntPoint(TileCells)).ComponentMin(M_Size - FIntPoint(1));
	const FIntPoint First = Low.ComponentMax(FIntPoint(1));
	for (int32 Y = First.Y; Y < High.Y; ++Y)
	{
		for (int32 X = First.X; X < High.X; ++X)
		{
			const int32 Index = Y * M_Size.X + X;
			if (M_CellHasDetail[Index] || not GetIsReadyForDetail(Field, Index))
			{
				continue;
			}
			if (M_WallTracesLeft <= 0)
			{
				return false;
			}
			M_CellHasDetail[Index] = true;
			AddDetailInCell(Field, FIntPoint(X, Y));
		}
	}
	return true;
}

bool APurpleDeathGround::GetIsReadyForDetail(const FPurpleDeathField& Field, const int32 Index) const
{
	const FPurpleDeathCell& Cell = Field.GetCell(Index);
	if (Cell.Terrain != FPurpleDeathField::TerrainOpen || Cell.Arrival >= PurpleDeath::Never)
	{
		return false;
	}
	// Whether it stands at a wall is only known once the ground check looked at all four sides.
	for (const int32 Side : {Index - 1, Index + 1, Index - M_Size.X, Index + M_Size.X})
	{
		if (Field.GetCell(Side).Terrain == FPurpleDeathField::TerrainUnknown)
		{
			return false;
		}
	}
	return true;
}

void APurpleDeathGround::AddDetailInCell(const FPurpleDeathField& Field, const FIntPoint& Local)
{
	using namespace PurpleDeathGround;
	const int32 Index = Local.Y * M_Size.X + Local.X;
	const FPurpleDeathCell& Cell = Field.GetCell(Index);
	const uint32 WallHash = HashCell(M_MinCell + Local, SaltWall);
	FTransform Place;
	if (WallHash % PerMilleRange < WallPerMille && FindWallPlace(Cell, Field.GetCellCentre(Index), WallHash, Place))
	{
		++M_NumWallDetails;
		AddDetail(FirstWallKind + int32(WallHash / PerMilleRange % NumWallKinds), Local, Place);
		return;
	}
	for (int32 Kind = 0; Kind < FirstWallKind; ++Kind)
	{
		const uint32 Hash = HashCell(M_MinCell + Local, Kind);
		if (Hash % PerMilleRange < DetailKinds[Kind].PerMille)
		{
			AddDetail(Kind, Local, GetDetailPlace(DetailKinds[Kind].bAlongGrowth, Cell, Field.GetCellCentre(Index), Hash));
			return;
		}
	}
}

void APurpleDeathGround::AddDetail(const int32 Kind, const FIntPoint& Local, const FTransform& Place)
{
	UInstancedStaticMeshComponent* const Detail = M_Details[Kind];
	if (M_NumDetails >= PurpleDeathGround::MaxDetails || not IsValid(Detail))
	{
		return;
	}
	const FIntPoint WorldCell = M_MinCell + Local;
	const int32 Instance = Detail->AddInstance(Place, true);
	(void)Detail->SetCustomData(Instance, {float(WorldCell.X), float(WorldCell.Y)}, true);
	++M_NumDetails;
}

bool APurpleDeathGround::FindWallPlace(const FPurpleDeathCell& Cell, const FVector2D& Centre, const uint32 Hash,
                                       FTransform& OutPlace)
{
	using namespace PurpleDeathGround;
	// Walls are thinner than a cell, so the field does not know them: this looks for the real face.
	const FVector From(Centre, Cell.Height + WallLookUpCm);
	constexpr int32 StraightSides = 4;
	for (const FIntPoint& Side : MakeArrayView(Around, StraightSides))
	{
		const FVector Ahead = FVector(Side.X, Side.Y, 0.0) * WallLookCm;
		FHitResult Wall;
		if (not GetHitsWall(From, Ahead, Wall))
		{
			continue;
		}
		// Wide enough to carry the piece: a lamp post is not a wall.
		const FVector Along = FVector::CrossProduct(Wall.ImpactNormal, FVector::UpVector).GetSafeNormal() * WallHalfWidthCm;
		FHitResult Unused;
		if (not GetHitsWall(From + Along, Ahead, Unused) || not GetHitsWall(From - Along, Ahead, Unused))
		{
			continue;
		}
		// The model's back is its X 0 plane: it stands against the wall and looks away from it.
		const FRandomStream Random(int32(MurmurFinalize32(Hash)));
		OutPlace = FTransform(FRotator(0.f, Wall.ImpactNormal.Rotation().Yaw, 0.f),
		                      FVector(Wall.ImpactPoint.X, Wall.ImpactPoint.Y, Cell.Height),
		                      FVector(Random.FRandRange(0.8f, 1.25f)));
		return true;
	}
	return false;
}

bool APurpleDeathGround::GetHitsWall(const FVector& From, const FVector& Ahead, FHitResult& OutHit)
{
	constexpr float SteepestNormalZ = 0.35f;
	--M_WallTracesLeft;
	return GetWorld()->LineTraceSingleByObjectType(OutHit, From, From + Ahead, FCollisionObjectQueryParams(ECC_WorldStatic)) &&
		not OutHit.bStartPenetrating && FMath::Abs(OutHit.ImpactNormal.Z) < SteepestNormalZ &&
		Cast<APurpleDeathTarget>(OutHit.GetActor()) == nullptr;
}

FTransform APurpleDeathGround::GetDetailPlace(const bool bAlongGrowth, const FPurpleDeathCell& Cell,
                                              const FVector2D& Centre, const uint32 Hash)
{
	constexpr float TurnDegrees = 360.f;
	constexpr float DirectionSteps = 256.f;
	constexpr float AlongJitter = 25.f;
	constexpr float PlaceJitterCm = 80.f;
	const FRandomStream Random(int32(MurmurFinalize32(Hash)));
	const FVector Scale(Random.FRandRange(0.8f, 1.25f));
	const float Yaw = bAlongGrowth
		? Cell.Direction * TurnDegrees / DirectionSteps + Random.FRandRange(-AlongJitter, AlongJitter)
		: Random.FRand() * TurnDegrees;
	const FVector2D Shift(Random.FRandRange(-PlaceJitterCm, PlaceJitterCm), Random.FRandRange(-PlaceJitterCm, PlaceJitterCm));
	return FTransform(FRotator(0.f, Yaw, 0.f), FVector(Centre + Shift, Cell.Height), Scale);
}

void APurpleDeathGround::Upload(const TConstArrayView<int32> Tiles) const
{
	using namespace PurpleDeathGround;
	if (not IsValid(M_FieldTexture) || M_FieldTexture->GetResource() == nullptr)
	{
		return;
	}
	// One strip of tiles, owned by the render thread until it is copied.
	FPurpleDeathTexel* const Strip = new FPurpleDeathTexel[Tiles.Num() * TilePixels];
	FUpdateTextureRegion2D* const Regions = new FUpdateTextureRegion2D[Tiles.Num()];
	for (int32 Slot = 0; Slot < Tiles.Num(); ++Slot)
	{
		const FIntPoint Low = FIntPoint(Tiles[Slot] % M_SizeInTiles.X, Tiles[Slot] / M_SizeInTiles.X) * TileCells;
		const FIntPoint Extent = (M_Size - Low).ComponentMin(FIntPoint(TileCells));
		for (int32 Row = 0; Row < Extent.Y; ++Row)
		{
			FMemory::Memcpy(Strip + Slot * TilePixels + Row * TileCells, &M_Pixels[(Low.Y + Row) * M_Size.X + Low.X],
			                Extent.X * sizeof(FPurpleDeathTexel));
		}
		Regions[Slot] = FUpdateTextureRegion2D(Low.X, Low.Y, 0, Slot * TileCells, Extent.X, Extent.Y);
	}
	constexpr uint32 BytesPerPixel = sizeof(FPurpleDeathTexel);
	M_FieldTexture->UpdateTextureRegions(0, Tiles.Num(), Regions, TileCells * BytesPerPixel, BytesPerPixel,
	                                     reinterpret_cast<uint8*>(Strip),
	                                     [](uint8* Data, const FUpdateTextureRegion2D* UsedRegions)
	                                     {
		                                     delete[] reinterpret_cast<FPurpleDeathTexel*>(Data);
		                                     delete[] UsedRegions;
	                                     });
}
