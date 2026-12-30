// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTerrain.h"

#include "AI/NavigationSystemBase.h"
#include "Components/RuntimeVirtualTextureComponent.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeLayerInfoObject.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "WorldBuilderTerrainTextures.h"

namespace WorldBuilderTerrainPrivate
{
	const FName HeightmapParameter(TEXT("Heightmap"));
	// Room above and below the ground in a component's bounds, so a stroke does not outgrow them every frame.
	constexpr float BoundsMarginCm = 400.f;
	constexpr float RaycastStepQuads = 0.5f;
	constexpr int32 RaycastRefineSteps = 12;
	constexpr float RaycastBoundsMarginCm = 100.f;

	FVector4 GetHeightmapScaleBias(const int32 TextureSize)
	{
		return FVector4(1.0 / TextureSize, 1.0 / TextureSize, 0.0, 0.0);
	}

	FVector4 GetWeightmapScaleBias(const int32 TextureSize)
	{
		return FVector4(1.0 / TextureSize, 1.0 / TextureSize, 0.5 / TextureSize, 0.5 / TextureSize);
	}

#if WITH_EDITORONLY_DATA
	template <typename BulkDataType, typename ElementType>
	void WriteBulkData(BulkDataType& BulkData, const TArray<ElementType>& Elements)
	{
		BulkData.Lock(LOCK_READ_WRITE);
		void* Destination = BulkData.Realloc(Elements.Num());
		FMemory::Memcpy(Destination, Elements.GetData(), Elements.Num() * sizeof(ElementType));
		BulkData.Unlock();
	}
#endif
}

ALandscape* UWorldBuilderTerrain::FindLandscape(const UWorld& World)
{
	for (TActorIterator<ALandscape> It(&World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

bool UWorldBuilderTerrain::Bind(ALandscape* Landscape, const int32 ComponentsPerSide, FString& OutError)
{
	M_Patches.Reset();
	if (not IsValid(Landscape) || Landscape->LandscapeComponents.IsEmpty())
	{
		OutError = TEXT("the level has no landscape");
		return false;
	}
	RemoveOuterComponents(*Landscape, ComponentsPerSide);

	M_ComponentQuads = Landscape->ComponentSizeQuads;
	M_LandscapeScale = Landscape->GetActorScale3D();
	FIntPoint LowestBase(MAX_int32, MAX_int32);
	FIntPoint HighestBase(MIN_int32, MIN_int32);
	for (const ULandscapeComponent* Component : Landscape->LandscapeComponents)
	{
		if (not IsValid(Component) || not GetCanEditComponent(*Component, OutError))
		{
			return false;
		}
		LowestBase = LowestBase.ComponentMin(Component->GetSectionBase());
		HighestBase = HighestBase.ComponentMax(Component->GetSectionBase());
	}
	M_FirstSectionBase = LowestBase;
	M_Origin = Landscape->GetActorLocation() + FVector(LowestBase.X, LowestBase.Y, 0.0) * M_LandscapeScale;

	CollectLayers(*Landscape->LandscapeComponents[0]);
	TArray<FName> LayerNames;
	for (const ULandscapeLayerInfoObject* LayerInfo : M_LayerInfos)
	{
		LayerNames.Add(LayerInfo->LayerName);
	}
	M_Data.Initialise(HighestBase - LowestBase + FIntPoint(M_ComponentQuads, M_ComponentQuads), LayerNames);

	Landscape->bUseDynamicMaterialInstance = true;
	for (ULandscapeComponent* Component : Landscape->LandscapeComponents)
	{
		if (not CreatePatch(*Component, OutError))
		{
			M_Patches.Reset();
			return false;
		}
	}
	CollectRuntimeVirtualTextures(*Landscape->GetWorld());
	return true;
}

void UWorldBuilderTerrain::LoadData(const FWorldBuilderTerrainData& Source)
{
	if (not Source.GetIsValid() || Source.GetVertexCount() != M_Data.GetVertexCount())
	{
		return;
	}
	const TArray<FName> LayerNames = M_Data.GetLayerNames();
	M_Data.Initialise(Source.GetQuadCount(), LayerNames);
	M_Data.GetMutableHeights() = Source.GetHeights();
	const int32 VertexCount = Source.GetHeights().Num();
	TArray<int32> FreeWeight;
	FreeWeight.Init(FWorldBuilderTerrainData::FullWeight, VertexCount);
	for (int32 Layer = 0; Layer < LayerNames.Num(); ++Layer)
	{
		const int32 SourceLayer = Source.GetLayerNames().IndexOfByKey(LayerNames[Layer]);
		TArray<uint8>& Weights = M_Data.GetMutableWeights(Layer);
		for (int32 Index = 0; Index < VertexCount; ++Index)
		{
			const int32 Weight = SourceLayer == INDEX_NONE ? 0 : Source.GetWeights(SourceLayer)[Index];
			Weights[Index] = static_cast<uint8>(FMath::Min(Weight, FreeWeight[Index]));
			FreeWeight[Index] -= Weights[Index];
		}
	}
	TArray<uint8>& BaseWeights = M_Data.GetMutableWeights(0);
	for (int32 Index = 0; Index < VertexCount; ++Index)
	{
		BaseWeights[Index] = static_cast<uint8>(BaseWeights[Index] + FreeWeight[Index]);
	}
}

void UWorldBuilderTerrain::ApplyAll()
{
	const FIntRect Everything = M_Data.GetVertexRect();
	ApplyHeights(Everything);
	ApplyWeights(Everything);
	ApplyCollision(Everything);
}

void UWorldBuilderTerrain::ApplyHeights(const FIntRect& ChangedVertices)
{
	for (const FWorldBuilderTerrainPatch& Patch : M_Patches)
	{
		if (GetTouchesPatch(Patch, ChangedVertices))
		{
			ApplyPatchHeights(Patch);
		}
	}
	InvalidateRuntimeVirtualTextures(ChangedVertices);
}

void UWorldBuilderTerrain::ApplyWeights(const FIntRect& ChangedVertices)
{
	for (const FWorldBuilderTerrainPatch& Patch : M_Patches)
	{
		if (GetTouchesPatch(Patch, ChangedVertices))
		{
			ApplyPatchWeights(Patch);
		}
	}
	InvalidateRuntimeVirtualTextures(ChangedVertices);
}

void UWorldBuilderTerrain::ApplyCollision(const FIntRect& ChangedVertices)
{
	for (const FWorldBuilderTerrainPatch& Patch : M_Patches)
	{
		if (GetTouchesPatch(Patch, ChangedVertices))
		{
			ApplyPatchCollision(Patch);
		}
	}
}

FVector2D UWorldBuilderTerrain::WorldToVertex(const FVector& WorldLocation) const
{
	const FVector Local = (WorldLocation - M_Origin) / M_LandscapeScale;
	return FVector2D(Local.X, Local.Y);
}

FVector UWorldBuilderTerrain::VertexToWorld(const FVector2D& VertexPosition) const
{
	return M_Origin + FVector(VertexPosition.X * M_LandscapeScale.X, VertexPosition.Y * M_LandscapeScale.Y,
	                          M_Data.GetInterpolatedHeight(VertexPosition));
}

float UWorldBuilderTerrain::TraceLevelGround(const FVector& WorldLocation) const
{
	// The same reach as the skirmish uses for its starts.
	const FVector Up(0.0, 0.0, 60000.0);
	const FVector Flat(WorldLocation.X, WorldLocation.Y, 0.0);
	FHitResult Hit;
	const bool bHasGround = GetWorld()->LineTraceSingleByChannel(Hit, Flat + Up, Flat - Up, COLLISION_TRACE_LANDSCAPE);
	return static_cast<float>(bHasGround ? Hit.ImpactPoint.Z : WorldLocation.Z);
}

float UWorldBuilderTerrain::GetGroundZ(const FVector& WorldLocation) const
{
	if (bM_ReadsLevel)
	{
		return TraceLevelGround(WorldLocation);
	}
	return static_cast<float>(M_Origin.Z) + M_Data.GetInterpolatedHeight(WorldToVertex(WorldLocation));
}

FBox UWorldBuilderTerrain::GetWorldBounds() const
{
	const FIntPoint Quads = M_Data.GetQuadCount();
	float Lowest = 0.f;
	float Highest = 0.f;
	if (M_Data.GetIsValid())
	{
		Lowest = FMath::Min(M_Data.GetHeights());
		Highest = FMath::Max(M_Data.GetHeights());
	}
	return FBox(M_Origin + FVector(0.0, 0.0, Lowest),
	            M_Origin + FVector(Quads.X * M_LandscapeScale.X, Quads.Y * M_LandscapeScale.Y, Highest));
}

bool UWorldBuilderTerrain::Raycast(const FVector& RayStart, const FVector& RayDirection, FVector& OutLocation) const
{
	using namespace WorldBuilderTerrainPrivate;
	const FBox Bounds = GetWorldBounds().ExpandBy(FVector(0.0, 0.0, RaycastBoundsMarginCm));
	const double Reach = (Bounds.GetCenter() - RayStart).Size() + Bounds.GetSize().Size();
	FVector Entry;
	FVector Normal;
	float EntryTime = 0.f;
	const bool bStartsInside = Bounds.IsInsideOrOn(RayStart);
	if (not bStartsInside
		&& not FMath::LineExtentBoxIntersection(Bounds, RayStart, RayStart + RayDirection * Reach, FVector::ZeroVector, Entry, Normal, EntryTime))
	{
		return false;
	}
	const double Step = RaycastStepQuads * M_LandscapeScale.X;
	double Previous = bStartsInside ? 0.0 : EntryTime * Reach;
	for (double Distance = Previous + Step; Distance < Reach; Distance += Step)
	{
		const FVector Point = RayStart + RayDirection * Distance;
		if (not Bounds.IsInsideOrOn(Point))
		{
			return false;
		}
		if (Point.Z > GetGroundZ(Point))
		{
			Previous = Distance;
			continue;
		}
		double Below = Distance;
		for (int32 Refine = 0; Refine < RaycastRefineSteps; ++Refine)
		{
			const double Middle = (Previous + Below) * 0.5;
			const FVector MiddlePoint = RayStart + RayDirection * Middle;
			(MiddlePoint.Z > GetGroundZ(MiddlePoint) ? Previous : Below) = Middle;
		}
		OutLocation = RayStart + RayDirection * Below;
		return true;
	}
	return false;
}

void UWorldBuilderTerrain::RemoveOuterComponents(ALandscape& Landscape, const int32 ComponentsPerSide) const
{
	if (ComponentsPerSide <= 0)
	{
		return;
	}
	FIntRect Sections(MAX_int32, MAX_int32, MIN_int32, MIN_int32);
	for (const ULandscapeComponent* Component : Landscape.LandscapeComponents)
	{
		const FIntPoint Section = Component->GetSectionBase() / Component->ComponentSizeQuads;
		Sections.Min = Sections.Min.ComponentMin(Section);
		Sections.Max = Sections.Max.ComponentMax(Section + FIntPoint(1, 1));
	}
	const FIntPoint Border = (Sections.Size() - FIntPoint(ComponentsPerSide, ComponentsPerSide)) / 2;
	const FIntRect Kept(Sections.Min + Border.ComponentMax(FIntPoint::ZeroValue),
	                    Sections.Max - Border.ComponentMax(FIntPoint::ZeroValue));
	const TArray<ULandscapeComponent*> AllComponents(ObjectPtrDecay(Landscape.LandscapeComponents));
	for (ULandscapeComponent* Component : AllComponents)
	{
		if (Kept.Contains(Component->GetSectionBase() / Component->ComponentSizeQuads))
		{
			continue;
		}
		if (ULandscapeHeightfieldCollisionComponent* Collision = Component->GetCollisionComponent())
		{
			Collision->DestroyComponent();
		}
		Component->DestroyComponent();
		Landscape.LandscapeComponents.Remove(Component);
	}
}

bool UWorldBuilderTerrain::GetCanEditComponent(const ULandscapeComponent& Component, FString& OutError) const
{
	if (Component.NumSubsections != 1 || not FMath::IsPowerOfTwo(Component.ComponentSizeQuads + 1))
	{
		OutError = FString::Printf(TEXT("%s needs one section per component"), *Component.GetName());
		return false;
	}
	if (Component.GetWeightmapLayerAllocations().IsEmpty() || not IsValid(Component.GetCollisionComponent()))
	{
		OutError = FString::Printf(TEXT("%s has no painted layers or no collision"), *Component.GetName());
		return false;
	}
	return true;
}

void UWorldBuilderTerrain::CollectLayers(const ULandscapeComponent& Component)
{
	M_LayerInfos.Reset();
	for (const FWeightmapLayerAllocationInfo& Allocation : Component.GetWeightmapLayerAllocations())
	{
		if (IsValid(Allocation.LayerInfo))
		{
			M_LayerInfos.Add(Allocation.LayerInfo);
		}
	}
}

void UWorldBuilderTerrain::CollectRuntimeVirtualTextures(const UWorld& World)
{
	M_RuntimeVirtualTextures.Reset();
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (URuntimeVirtualTextureComponent* VirtualTexture = It->FindComponentByClass<URuntimeVirtualTextureComponent>())
		{
			M_RuntimeVirtualTextures.Add(VirtualTexture);
		}
	}
}

bool UWorldBuilderTerrain::CreatePatch(ULandscapeComponent& Component, FString& OutError)
{
	const TArray<FWeightmapLayerAllocationInfo>& Allocations = Component.GetWeightmapLayerAllocations();
	if (Allocations.Num() != M_LayerInfos.Num())
	{
		OutError = FString::Printf(TEXT("%s has %d painted layers, expected %d"), *Component.GetName(), Allocations.Num(),
		                           M_LayerInfos.Num());
		return false;
	}
	FWorldBuilderTerrainPatch& Patch = M_Patches.AddDefaulted_GetRef();
	Patch.Component = &Component;
	Patch.FirstVertex = Component.GetSectionBase() - M_FirstSectionBase;
	for (const FWeightmapLayerAllocationInfo& Allocation : Allocations)
	{
		const int32 Layer = M_LayerInfos.IndexOfByKey(Allocation.LayerInfo);
		if (Layer == INDEX_NONE || Allocation.WeightmapTextureChannel >= 4)
		{
			OutError = FString::Printf(TEXT("%s has a layer that the first component lacks"), *Component.GetName());
			return false;
		}
		if (Patch.WeightTextures.Num() <= Allocation.WeightmapTextureIndex)
		{
			Patch.WeightTextures.SetNum(Allocation.WeightmapTextureIndex + 1);
		}
		Patch.WeightTextures[Allocation.WeightmapTextureIndex].ChannelLayers[Allocation.WeightmapTextureChannel] = Layer;
	}

	const int32 VertexCount = M_ComponentQuads + 1;
	Patch.HeightTexture = WorldBuilderTerrainTextures::CreateTexture(
		this, WorldBuilderTerrainTextures::BuildHeightMips(M_Data, Patch.FirstVertex, VertexCount, M_LandscapeScale));
	for (FWorldBuilderWeightTexture& WeightTexture : Patch.WeightTextures)
	{
		WeightTexture.Texture = WorldBuilderTerrainTextures::CreateTexture(
			this, WorldBuilderTerrainTextures::BuildWeightMips(M_Data, Patch.FirstVertex, VertexCount, WeightTexture.ChannelLayers));
	}
	AssignPatchTextures(Patch, Component);
	return true;
}

void UWorldBuilderTerrain::AssignPatchTextures(FWorldBuilderTerrainPatch& Patch, ULandscapeComponent& Component) const
{
	using namespace WorldBuilderTerrainPrivate;
	const int32 TextureSize = M_ComponentQuads + 1;
	Component.SetHeightmap(Patch.HeightTexture);
	Component.HeightmapScaleBias = GetHeightmapScaleBias(TextureSize);
	Component.WeightmapScaleBias = GetWeightmapScaleBias(TextureSize);
	TArray<UTexture2D*> WeightTextures;
	for (const FWorldBuilderWeightTexture& WeightTexture : Patch.WeightTextures)
	{
		WeightTextures.Add(WeightTexture.Texture);
	}
	Component.SetWeightmapTextures(WeightTextures);

	// Cooked landscape materials are constant instances that hold the old textures; dynamic ones can take the new.
	Component.MaterialInstancesDynamic.Reset();
	for (UMaterialInterface* Material : Component.MaterialInstances)
	{
		UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Material, &Component);
		Component.MaterialInstancesDynamic.Add(Dynamic);
		if (not IsValid(Dynamic))
		{
			continue;
		}
		Dynamic->SetTextureParameterValue(HeightmapParameter, Patch.HeightTexture);
		for (int32 Index = 0; Index < WeightTextures.Num(); ++Index)
		{
			Dynamic->SetTextureParameterValue(FName(*FString::Printf(TEXT("Weightmap%d"), Index)), WeightTextures[Index]);
		}
	}
	Component.CachedLocalBox = GetPatchLocalBox(Patch);
	Component.UpdateBounds();
	Component.MarkRenderStateDirty();
}

void UWorldBuilderTerrain::ApplyPatchHeights(const FWorldBuilderTerrainPatch& Patch) const
{
	ULandscapeComponent* Component = Patch.Component.Get();
	if (not IsValid(Component) || not IsValid(Patch.HeightTexture))
	{
		return;
	}
	const FWorldBuilderMipChain Mips = WorldBuilderTerrainTextures::BuildHeightMips(
		M_Data, Patch.FirstVertex, M_ComponentQuads + 1, M_LandscapeScale);
	WorldBuilderTerrainTextures::UploadTexture(*Patch.HeightTexture, Mips);

	const FBox GroundBox = GetPatchLocalBox(Patch);
	if (Component->CachedLocalBox.IsInsideOrOn(GroundBox.Min) && Component->CachedLocalBox.IsInsideOrOn(GroundBox.Max))
	{
		return;
	}
	const double Margin = WorldBuilderTerrainPrivate::BoundsMarginCm / M_LandscapeScale.Z;
	Component->CachedLocalBox = GroundBox.ExpandBy(FVector(0.0, 0.0, Margin));
	Component->UpdateBounds();
	Component->MarkRenderStateDirty();
}

void UWorldBuilderTerrain::ApplyPatchWeights(const FWorldBuilderTerrainPatch& Patch) const
{
	for (const FWorldBuilderWeightTexture& WeightTexture : Patch.WeightTextures)
	{
		if (not IsValid(WeightTexture.Texture))
		{
			continue;
		}
		WorldBuilderTerrainTextures::UploadTexture(*WeightTexture.Texture, WorldBuilderTerrainTextures::BuildWeightMips(
			                                           M_Data, Patch.FirstVertex, M_ComponentQuads + 1, WeightTexture.ChannelLayers));
	}
}

void UWorldBuilderTerrain::ApplyPatchCollision(const FWorldBuilderTerrainPatch& Patch) const
{
	ULandscapeComponent* Component = Patch.Component.Get();
	if (not IsValid(Component))
	{
		return;
	}
	const FBox GroundBox = GetPatchLocalBox(Patch);
	Component->CachedLocalBox = GroundBox;
	Component->MipToMipMaxDeltas = WorldBuilderTerrainTextures::ComputeMipDeltas(WorldBuilderTerrainTextures::BuildHeightMips(
		M_Data, Patch.FirstVertex, M_ComponentQuads + 1, M_LandscapeScale));
	Component->UpdateBounds();
	// A new scene proxy also makes the cached shadow maps draw this ground again.
	Component->MarkRenderStateDirty();

	ULandscapeHeightfieldCollisionComponent* Collision = Component->GetCollisionComponent();
	if (not IsValid(Collision))
	{
		return;
	}
	TArray<uint16> Heights;
	TArray<uint8> DominantLayers;
	AppendCollisionSamples(Patch.FirstVertex, Collision->CollisionSizeQuads, Heights, DominantLayers);
	const int32 FullSampleCount = Heights.Num();
	if (Collision->SimpleCollisionSizeQuads > 0)
	{
		AppendCollisionSamples(Patch.FirstVertex, Collision->SimpleCollisionSizeQuads, Heights, DominantLayers);
	}
	Collision->CachedLocalBox = GroundBox;
	WriteCollision(*Collision, Heights, DominantLayers, FullSampleCount);
	Collision->RecreateCollision();
	Collision->UpdateBounds();
	FNavigationSystem::UpdateComponentData(*Collision);
}

void UWorldBuilderTerrain::WriteCollision(ULandscapeHeightfieldCollisionComponent& Collision, TArray<uint16>& Heights,
                                          TArray<uint8>& DominantLayers, const int32 FullSampleCount) const
{
	Collision.ComponentLayerInfos = M_LayerInfos;
#if WITH_EDITORONLY_DATA
	// Editor builds cook the collision again from these when it is recreated and ignore the runtime data below.
	WorldBuilderTerrainPrivate::WriteBulkData(Collision.CollisionHeightData, Heights);
	WorldBuilderTerrainPrivate::WriteBulkData(Collision.DominantLayerData, DominantLayers);
	Collision.PhysicalMaterialRenderData.RemoveBulkData();
	Collision.CollisionHash = 0;
#endif
	ULandscapeHeightfieldCollisionComponent::FWriteRuntimeDataParams Params;
	const int32 SimpleSampleCount = Heights.Num() - FullSampleCount;
	Params.bProcessRenderIndices = false;
	Params.bProcessVisibilityLayer = false;
	Params.Heights = MakeArrayView(Heights.GetData(), FullSampleCount);
	Params.SimpleHeights = MakeArrayView(Heights.GetData() + FullSampleCount, SimpleSampleCount);
	Params.DominantLayers = MakeArrayView(DominantLayers.GetData(), FullSampleCount);
	Params.SimpleDominantLayers = MakeArrayView(DominantLayers.GetData() + FullSampleCount, SimpleSampleCount);
	Params.ComponentLayerInfos = MakeArrayView(M_LayerInfos.GetData(), M_LayerInfos.Num());

	TArray<uint8> RuntimeData;
	TArray<UPhysicalMaterial*> Materials;
	if (not Collision.WriteRuntimeData(Params, RuntimeData, Materials))
	{
		return;
	}
	Collision.CookedCollisionData = MoveTemp(RuntimeData);
	Collision.CookedPhysicalMaterials = ObjectPtrWrap(Materials);
	Collision.bCookedCollisionDataWasDeleted = false;
}

void UWorldBuilderTerrain::AppendCollisionSamples(const FIntPoint& FirstVertex, const int32 CollisionQuads,
                                                  TArray<uint16>& OutHeights, TArray<uint8>& OutDominantLayers) const
{
	const float VerticesPerSample = static_cast<float>(M_ComponentQuads) / CollisionQuads;
	for (int32 SampleY = 0; SampleY <= CollisionQuads; ++SampleY)
	{
		const int32 Y = FirstVertex.Y + FMath::RoundToInt32(SampleY * VerticesPerSample);
		for (int32 SampleX = 0; SampleX <= CollisionQuads; ++SampleX)
		{
			const int32 X = FirstVertex.X + FMath::RoundToInt32(SampleX * VerticesPerSample);
			OutHeights.Add(WorldBuilderTerrainTextures::PackHeight(M_Data.GetHeight(X, Y), M_LandscapeScale.Z));
			OutDominantLayers.Add(static_cast<uint8>(M_Data.GetDominantLayer(M_Data.GetClampedVertexIndex(X, Y))));
		}
	}
}

FBox UWorldBuilderTerrain::GetPatchLocalBox(const FWorldBuilderTerrainPatch& Patch) const
{
	float Lowest = MAX_flt;
	float Highest = -MAX_flt;
	for (int32 Y = Patch.FirstVertex.Y; Y <= Patch.FirstVertex.Y + M_ComponentQuads; ++Y)
	{
		for (int32 X = Patch.FirstVertex.X; X <= Patch.FirstVertex.X + M_ComponentQuads; ++X)
		{
			const float Height = M_Data.GetHeight(X, Y);
			Lowest = FMath::Min(Lowest, Height);
			Highest = FMath::Max(Highest, Height);
		}
	}
	// A box without thickness flickers; the engine pads flat components by the same single unit.
	return FBox(FVector(0.0, 0.0, Lowest / M_LandscapeScale.Z - 1.0),
	            FVector(M_ComponentQuads, M_ComponentQuads, Highest / M_LandscapeScale.Z + 1.0));
}

bool UWorldBuilderTerrain::GetTouchesPatch(const FWorldBuilderTerrainPatch& Patch, const FIntRect& ChangedVertices) const
{
	if (ChangedVertices.Area() <= 0)
	{
		return false;
	}
	// One vertex wider: the normals of a vertex depend on its neighbours in the next component.
	return ChangedVertices.Min.X <= Patch.FirstVertex.X + M_ComponentQuads + 1
		&& ChangedVertices.Max.X >= Patch.FirstVertex.X
		&& ChangedVertices.Min.Y <= Patch.FirstVertex.Y + M_ComponentQuads + 1
		&& ChangedVertices.Max.Y >= Patch.FirstVertex.Y;
}

void UWorldBuilderTerrain::InvalidateRuntimeVirtualTextures(const FIntRect& ChangedVertices) const
{
	if (ChangedVertices.Area() <= 0)
	{
		return;
	}
	const FBox Bounds = GetWorldBounds();
	FBox Changed(M_Origin + FVector(ChangedVertices.Min.X, ChangedVertices.Min.Y, 0.0) * M_LandscapeScale,
	             M_Origin + FVector(ChangedVertices.Max.X, ChangedVertices.Max.Y, 0.0) * M_LandscapeScale);
	Changed.Min.Z = Bounds.Min.Z;
	Changed.Max.Z = Bounds.Max.Z;
	for (const TWeakObjectPtr<URuntimeVirtualTextureComponent>& VirtualTexture : M_RuntimeVirtualTextures)
	{
		if (VirtualTexture.IsValid())
		{
			VirtualTexture->Invalidate(FBoxSphereBounds(Changed));
		}
	}
}
