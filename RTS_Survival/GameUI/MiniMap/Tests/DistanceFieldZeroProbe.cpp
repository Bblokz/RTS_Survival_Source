// Copyright (C) Bas Blokzijl - All rights reserved.

#include "DistanceFieldZeroProbe.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DistanceFieldAtlas.h"
#include "Math/DoubleFloat.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "InstanceDataSceneProxy.h"
#include "Misc/CoreDelegates.h"
#include "PrimitiveSceneProxy.h"
#include "RenderingThread.h"
#include "UObject/UObjectIterator.h"

namespace DistanceFieldZeroProbePrivate
{
	constexpr int32 FramesToProbe = 4;
	int32 FramesProbed = 0;
	FDelegateHandle BeginFrameHandle;
	TWeakObjectPtr<UWorld> ProbedWorld;

	bool GetIsZeroAxes(const FMatrix& Matrix)
	{
		return Matrix.GetScaledAxis(EAxis::X).IsNearlyZero(UE_SMALL_NUMBER)
			&& Matrix.GetScaledAxis(EAxis::Y).IsNearlyZero(UE_SMALL_NUMBER)
			&& Matrix.GetScaledAxis(EAxis::Z).IsNearlyZero(UE_SMALL_NUMBER);
	}

	struct FProbeEntry
	{
		const FPrimitiveSceneProxy* Proxy = nullptr;
		FString Description;
		int32 GameThreadInstances = 0;
		int32 GameThreadZeroInstances = 0;
		bool bComponentScaleZero = false;
	};

	/** Repeats FDistanceFieldSceneData's add + upload math for one instance; true when its InverseFast would see NIL. */
	bool GetIsDistanceFieldNil(const FMatrix& LocalToWorld, const FDistanceFieldVolumeData& DistanceFieldData,
	                           FString& OutDetail)
	{
		const double MinScale = LocalToWorld.GetMinimumAxisScale();
		if (MinScale < 0.0001)
		{
			return false;
		}
		const FBox WorldBounds = ((FBox)DistanceFieldData.LocalSpaceMeshBounds).TransformBy(LocalToWorld);
		const FVector Origin(LocalToWorld.M[3][0], LocalToWorld.M[3][1], LocalToWorld.M[3][2]);
		const FBox3f RelativeBounds = (FBox3f)(WorldBounds.ShiftBy(-Origin));
		const FDFVector3 WorldPosition(Origin + FVector(RelativeBounds.GetCenter()));
		FMatrix Rows = FMatrix::Identity;
		for (int32 Row = 0; Row < 3; ++Row)
		{
			for (int32 Column = 0; Column < 3; ++Column)
			{
				Rows.M[Row][Column] = (float)LocalToWorld.M[Row][Column];
			}
		}
		Rows.M[3][0] = Origin.X;
		Rows.M[3][1] = Origin.Y;
		Rows.M[3][2] = Origin.Z;
		const FMatrix44f Relative = FDFMatrix::MakeToRelativeWorldMatrix(FVector3f(WorldPosition.High), Rows).M;
		const bool bNil = Relative.GetScaledAxis(EAxis::X).IsNearlyZero(UE_SMALL_NUMBER)
			&& Relative.GetScaledAxis(EAxis::Y).IsNearlyZero(UE_SMALL_NUMBER)
			&& Relative.GetScaledAxis(EAxis::Z).IsNearlyZero(UE_SMALL_NUMBER);
		if (bNil && OutDetail.IsEmpty())
		{
			OutDetail = FString::Printf(TEXT("minscale=%g mesh_bounds=%s world_bounds=%s origin=%s pos_high=%s rel_x=%s"),
			                            MinScale, *DistanceFieldData.LocalSpaceMeshBounds.ToString(),
			                            *WorldBounds.ToString(), *Origin.ToString(),
			                            *FVector3f(WorldPosition.High).ToString(),
			                            *Relative.GetScaledAxis(EAxis::X).ToString());
		}
		return bNil;
	}

	FString DescribeComponent(const UPrimitiveComponent& Component)
	{
		const AActor* Owner = Component.GetOwner();
		const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(&Component);
		const UStaticMesh* Mesh = MeshComponent ? MeshComponent->GetStaticMesh() : nullptr;
		return FString::Printf(TEXT("class=%s owner=%s ownerclass=%s comp=%s mesh=%s"),
		                       *Component.GetClass()->GetName(),
		                       Owner ? *Owner->GetName() : TEXT("none"),
		                       Owner ? *Owner->GetClass()->GetName() : TEXT("none"),
		                       *Component.GetName(),
		                       Mesh ? *Mesh->GetPathName() : TEXT("none"));
	}
}

void FDistanceFieldZeroProbe::Run(UWorld& World, const TCHAR* Stage)
{
	using namespace DistanceFieldZeroProbePrivate;
	if (not FParse::Param(FCommandLine::Get(), TEXT("DFZeroProbe")))
	{
		return;
	}

	TArray<FProbeEntry> Entries;
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		const UPrimitiveComponent* Component = *It;
		if (not IsValid(Component) || Component->GetWorld() != &World || Component->SceneProxy == nullptr)
		{
			continue;
		}
		FProbeEntry Entry;
		Entry.Proxy = Component->SceneProxy;
		Entry.Description = DescribeComponent(*Component);
		Entry.bComponentScaleZero = Component->GetComponentTransform().GetScale3D().IsNearlyZero(UE_SMALL_NUMBER);
		if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
		{
			Entry.GameThreadInstances = Instanced->PerInstanceSMData.Num();
			for (const FInstancedStaticMeshInstanceData& Instance : Instanced->PerInstanceSMData)
			{
				Entry.GameThreadZeroInstances += GetIsZeroAxes(Instance.Transform) ? 1 : 0;
			}
		}
		Entries.Add(MoveTemp(Entry));
	}

	const FString StageName(Stage);
	UE_LOG(LogTemp, Display, TEXT("RTS_DF_ZERO stage=%s frame=%llu primitives=%d"), *StageName, GFrameCounter,
	       Entries.Num());
	ENQUEUE_RENDER_COMMAND(RTSDistanceFieldZeroProbe)(
		[Entries = MoveTemp(Entries), StageName](FRHICommandListImmediate&)
		{
			int32 TotalZero = 0;
			int32 TotalZeroWithDistanceField = 0;
			int32 TotalDistanceFieldNil = 0;
			for (const FProbeEntry& Entry : Entries)
			{
				const FDistanceFieldVolumeData* DistanceFieldData = nullptr;
				float SelfShadowBias = 0.f;
				Entry.Proxy->GetDistanceFieldAtlasData(DistanceFieldData, SelfShadowBias);
				int32 RenderInstances = 1;
				int32 RenderZero = 0;
				int32 DistanceFieldNil = 0;
				FString NilDetail;
				const bool bDistanceFieldValid = DistanceFieldData != nullptr && DistanceFieldData->IsValid();
				auto CheckInstance = [&](const FMatrix& LocalToWorld)
				{
					RenderZero += GetIsZeroAxes(LocalToWorld) ? 1 : 0;
					if (bDistanceFieldValid)
					{
						DistanceFieldNil += GetIsDistanceFieldNil(LocalToWorld, *DistanceFieldData, NilDetail) ? 1 : 0;
					}
				};
				const FInstanceSceneDataBuffers* Buffers = Entry.Proxy->GetInstanceSceneDataBuffers();
				if (Buffers != nullptr && not Buffers->IsInstanceDataGPUOnly())
				{
					RenderInstances = Buffers->GetNumInstances();
					for (int32 Index = 0; Index < RenderInstances; ++Index)
					{
						CheckInstance(Buffers->GetInstanceToWorld(Index));
					}
				}
				else
				{
					CheckInstance(Entry.Proxy->GetLocalToWorld());
				}
				if (DistanceFieldNil > 0)
				{
					TotalDistanceFieldNil += DistanceFieldNil;
					UE_LOG(LogTemp, Display, TEXT("RTS_DF_NIL_PRIM stage=%s df_nil=%d/%d %s %s"), *StageName,
					       DistanceFieldNil, RenderInstances, *Entry.Description, *NilDetail);
				}
				if (RenderZero == 0 && Entry.GameThreadZeroInstances == 0 && not Entry.bComponentScaleZero)
				{
					continue;
				}
				TotalZero += RenderZero;
				TotalZeroWithDistanceField += DistanceFieldData != nullptr ? RenderZero : 0;
				UE_LOG(LogTemp, Display,
				       TEXT("RTS_DF_ZERO_PRIM stage=%s render_zero=%d/%d gt_zero=%d/%d comp_scale_zero=%d df=%d gpu_only=%d %s"),
				       *StageName, RenderZero, RenderInstances, Entry.GameThreadZeroInstances,
				       Entry.GameThreadInstances, Entry.bComponentScaleZero ? 1 : 0, DistanceFieldData != nullptr ? 1 : 0,
				       Buffers != nullptr && Buffers->IsInstanceDataGPUOnly() ? 1 : 0, *Entry.Description);
			}
			UE_LOG(LogTemp, Display, TEXT("RTS_DF_ZERO_TOTAL stage=%s render_zero=%d with_df=%d df_nil=%d"), *StageName,
			       TotalZero, TotalZeroWithDistanceField, TotalDistanceFieldNil);
		});

	if (BeginFrameHandle.IsValid())
	{
		return;
	}
	ProbedWorld = &World;
	BeginFrameHandle = FCoreDelegates::OnBeginFrame.AddLambda([]()
	{
		++FramesProbed;
		UWorld* const ProbeWorld = ProbedWorld.Get();
		if (FramesProbed > FramesToProbe || ProbeWorld == nullptr)
		{
			return;
		}
		Run(*ProbeWorld, *FString::Printf(TEXT("begin_frame_%d"), FramesProbed));
	});
}
