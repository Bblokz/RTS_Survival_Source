// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTerrainTextures.h"

#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "WorldBuilderTerrainData.h"

namespace WorldBuilderTerrainTexturesPrivate
{
	constexpr float PackedZeroHeight = 32768.f;
	// LANDSCAPE_ZSCALE: one packed step is 1/128 of a landscape unit.
	constexpr float PackedStepsPerUnit = 128.f;
	constexpr int32 SmallestMipVertices = 2;
	constexpr float NormalHalfRange = 127.5f;

	uint16 GetPackedHeight(const FColor& Texel)
	{
		return static_cast<uint16>((Texel.R << 8) | Texel.G);
	}

	void SetPackedHeight(FColor& Texel, const uint16 Height)
	{
		Texel.R = static_cast<uint8>(Height >> 8);
		Texel.G = static_cast<uint8>(Height & 0xFF);
	}

	FVector3f GetNormal(const FWorldBuilderTerrainData& Terrain, const int32 X, const int32 Y, const FVector& LandscapeScale)
	{
		const float SlopeX = (Terrain.GetHeight(X + 1, Y) - Terrain.GetHeight(X - 1, Y)) / (2.f * LandscapeScale.X);
		const float SlopeY = (Terrain.GetHeight(X, Y + 1) - Terrain.GetHeight(X, Y - 1)) / (2.f * LandscapeScale.Y);
		return FVector3f(-SlopeX, -SlopeY, 1.f).GetSafeNormal();
	}

	uint8 PackNormalAxis(const float Value)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Value * NormalHalfRange + NormalHalfRange), 0, 255));
	}

	/** Where a vertex of a mip lies in the mip before it: the outer vertices of both stay on the component's border. */
	struct FMipSample
	{
		int32 Low = 0;
		int32 High = 0;
		float Fraction = 0.f;
	};

	FMipSample GetMipSample(const int32 Vertex, const int32 MipVertices, const int32 PreviousVertices)
	{
		const float Position = static_cast<float>(Vertex) * (PreviousVertices - 1) / (MipVertices - 1);
		FMipSample Sample;
		Sample.Low = FMath::Min(FMath::FloorToInt32(Position), PreviousVertices - 1);
		Sample.High = FMath::Min(Sample.Low + 1, PreviousVertices - 1);
		Sample.Fraction = Position - Sample.Low;
		return Sample;
	}

	template <typename ReadValueType>
	float SampleBilinear(const FMipSample& X, const FMipSample& Y, const int32 Stride, const ReadValueType& ReadValue)
	{
		const float Top = FMath::Lerp(ReadValue(Y.Low * Stride + X.Low), ReadValue(Y.Low * Stride + X.High), X.Fraction);
		const float Bottom = FMath::Lerp(ReadValue(Y.High * Stride + X.Low), ReadValue(Y.High * Stride + X.High), X.Fraction);
		return FMath::Lerp(Top, Bottom, Y.Fraction);
	}

	FColor SampleTexel(const TArray<FColor>& Previous, const FMipSample& X, const FMipSample& Y, const int32 Stride,
	                   const bool bIsHeight)
	{
		auto SampleChannel = [&](uint8 FColor::* Channel) -> uint8
		{
			return static_cast<uint8>(FMath::RoundToInt32(SampleBilinear(X, Y, Stride, [&](const int32 Index)
			{
				return static_cast<float>(Previous[Index].*Channel);
			})));
		};
		FColor Texel;
		Texel.B = SampleChannel(&FColor::B);
		Texel.A = SampleChannel(&FColor::A);
		if (not bIsHeight)
		{
			Texel.R = SampleChannel(&FColor::R);
			Texel.G = SampleChannel(&FColor::G);
			return Texel;
		}
		// The two height bytes belong together: blending them apart gives spikes.
		const float Height = SampleBilinear(X, Y, Stride, [&](const int32 Index)
		{
			return static_cast<float>(GetPackedHeight(Previous[Index]));
		});
		SetPackedHeight(Texel, static_cast<uint16>(FMath::RoundToInt32(Height)));
		return Texel;
	}

	void AppendSmallerMips(FWorldBuilderMipChain& Mips, const int32 VertexCount, const bool bIsHeight)
	{
		int32 PreviousVertices = VertexCount;
		while (PreviousVertices > SmallestMipVertices)
		{
			const int32 MipVertices = PreviousVertices / 2;
			TArray<FColor> Mip;
			Mip.Reserve(MipVertices * MipVertices);
			for (int32 Y = 0; Y < MipVertices; ++Y)
			{
				const FMipSample SampleY = GetMipSample(Y, MipVertices, PreviousVertices);
				for (int32 X = 0; X < MipVertices; ++X)
				{
					const FMipSample SampleX = GetMipSample(X, MipVertices, PreviousVertices);
					Mip.Add(SampleTexel(Mips.Last(), SampleX, SampleY, PreviousVertices, bIsHeight));
				}
			}
			Mips.Add(MoveTemp(Mip));
			PreviousVertices = MipVertices;
		}
	}

	int32 GetMipVertices(const TArray<FColor>& Mip)
	{
		return FMath::RoundToInt32(FMath::Sqrt(static_cast<float>(Mip.Num())));
	}

	double GetLargestHeightError(const TArray<FColor>& Fine, const TArray<FColor>& Coarse)
	{
		const int32 FineVertices = GetMipVertices(Fine);
		const int32 CoarseVertices = GetMipVertices(Coarse);
		float LargestError = 0.f;
		for (int32 Y = 0; Y < FineVertices; ++Y)
		{
			const FMipSample SampleY = GetMipSample(Y, FineVertices, CoarseVertices);
			for (int32 X = 0; X < FineVertices; ++X)
			{
				const FMipSample SampleX = GetMipSample(X, FineVertices, CoarseVertices);
				const float CoarseHeight = SampleBilinear(SampleX, SampleY, CoarseVertices, [&](const int32 Index)
				{
					return static_cast<float>(GetPackedHeight(Coarse[Index]));
				});
				LargestError = FMath::Max(LargestError, FMath::Abs(CoarseHeight - GetPackedHeight(Fine[Y * FineVertices + X])));
			}
		}
		return LargestError / PackedStepsPerUnit;
	}

	void FillPlatformMip(FTexturePlatformData& PlatformData, const TArray<FColor>& Pixels)
	{
		const int32 Size = GetMipVertices(Pixels);
		FTexture2DMipMap* Mip = new FTexture2DMipMap(Size, Size, 1);
		PlatformData.Mips.Add(Mip);
		Mip->BulkData.Lock(LOCK_READ_WRITE);
		void* Destination = Mip->BulkData.Realloc(Pixels.Num() * sizeof(FColor));
		FMemory::Memcpy(Destination, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		Mip->BulkData.Unlock();
	}
}

uint16 WorldBuilderTerrainTextures::PackHeight(const float HeightCm, const float LandscapeScaleZ)
{
	using namespace WorldBuilderTerrainTexturesPrivate;
	const float Steps = HeightCm / LandscapeScaleZ * PackedStepsPerUnit + PackedZeroHeight;
	return static_cast<uint16>(FMath::Clamp(FMath::RoundToInt32(Steps), 0, static_cast<int32>(MAX_uint16)));
}

float WorldBuilderTerrainTextures::UnpackHeight(const uint16 PackedHeight, const float LandscapeScaleZ)
{
	using namespace WorldBuilderTerrainTexturesPrivate;
	return (PackedHeight - PackedZeroHeight) / PackedStepsPerUnit * LandscapeScaleZ;
}

FWorldBuilderMipChain WorldBuilderTerrainTextures::BuildHeightMips(const FWorldBuilderTerrainData& Terrain,
                                                                   const FIntPoint& FirstVertex, const int32 VertexCount,
                                                                   const FVector& LandscapeScale)
{
	using namespace WorldBuilderTerrainTexturesPrivate;
	FWorldBuilderMipChain Mips;
	TArray<FColor>& Base = Mips.AddDefaulted_GetRef();
	Base.Reserve(VertexCount * VertexCount);
	for (int32 Y = FirstVertex.Y; Y < FirstVertex.Y + VertexCount; ++Y)
	{
		for (int32 X = FirstVertex.X; X < FirstVertex.X + VertexCount; ++X)
		{
			const FVector3f Normal = GetNormal(Terrain, X, Y, LandscapeScale);
			FColor& Texel = Base.AddDefaulted_GetRef();
			SetPackedHeight(Texel, PackHeight(Terrain.GetHeight(X, Y), LandscapeScale.Z));
			Texel.B = PackNormalAxis(Normal.X);
			Texel.A = PackNormalAxis(Normal.Y);
		}
	}
	AppendSmallerMips(Mips, VertexCount, true);
	return Mips;
}

FWorldBuilderMipChain WorldBuilderTerrainTextures::BuildWeightMips(const FWorldBuilderTerrainData& Terrain,
                                                                   const FIntPoint& FirstVertex, const int32 VertexCount,
                                                                   const FChannelLayers& ChannelLayers)
{
	using namespace WorldBuilderTerrainTexturesPrivate;
	auto GetChannel = [&Terrain, &ChannelLayers](const int32 Channel, const int32 X, const int32 Y) -> uint8
	{
		return ChannelLayers[Channel] == INDEX_NONE ? 0 : Terrain.GetWeight(ChannelLayers[Channel], X, Y);
	};
	FWorldBuilderMipChain Mips;
	TArray<FColor>& Base = Mips.AddDefaulted_GetRef();
	Base.Reserve(VertexCount * VertexCount);
	for (int32 Y = FirstVertex.Y; Y < FirstVertex.Y + VertexCount; ++Y)
	{
		for (int32 X = FirstVertex.X; X < FirstVertex.X + VertexCount; ++X)
		{
			Base.Add(FColor(GetChannel(0, X, Y), GetChannel(1, X, Y), GetChannel(2, X, Y), GetChannel(3, X, Y)));
		}
	}
	AppendSmallerMips(Mips, VertexCount, false);
	return Mips;
}

TArray<double> WorldBuilderTerrainTextures::ComputeMipDeltas(const FWorldBuilderMipChain& HeightMips)
{
	TArray<double> Deltas;
	for (int32 Source = 0; Source < HeightMips.Num() - 1; ++Source)
	{
		for (int32 Destination = Source + 1; Destination < HeightMips.Num(); ++Destination)
		{
			Deltas.Add(WorldBuilderTerrainTexturesPrivate::GetLargestHeightError(HeightMips[Source], HeightMips[Destination]));
		}
	}
	return Deltas;
}

UTexture2D* WorldBuilderTerrainTextures::CreateTexture(UObject* Outer, const FWorldBuilderMipChain& Mips)
{
	using namespace WorldBuilderTerrainTexturesPrivate;
	const int32 Size = GetMipVertices(Mips[0]);
	UTexture2D* Texture = NewObject<UTexture2D>(Outer, NAME_None, RF_Transient);
	FTexturePlatformData* PlatformData = new FTexturePlatformData();
	PlatformData->SizeX = Size;
	PlatformData->SizeY = Size;
	PlatformData->SetNumSlices(1);
	PlatformData->PixelFormat = PF_B8G8R8A8;
	Texture->SetPlatformData(PlatformData);
	for (const TArray<FColor>& Mip : Mips)
	{
		FillPlatformMip(*PlatformData, Mip);
	}
	Texture->SRGB = false;
	Texture->NeverStream = true;
	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;
	Texture->LODGroup = TEXTUREGROUP_Terrain_Heightmap;
	Texture->UpdateResource();
	return Texture;
}

void WorldBuilderTerrainTextures::UploadTexture(UTexture2D& Texture, const FWorldBuilderMipChain& Mips)
{
	for (int32 MipIndex = 0; MipIndex < Mips.Num(); ++MipIndex)
	{
		const TArray<FColor>& Mip = Mips[MipIndex];
		const uint32 Size = WorldBuilderTerrainTexturesPrivate::GetMipVertices(Mip);
		// The render thread reads both later and hands them back to the cleanup function.
		FColor* Pixels = new FColor[Mip.Num()];
		FMemory::Memcpy(Pixels, Mip.GetData(), Mip.Num() * sizeof(FColor));
		const FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Size, Size);
		Texture.UpdateTextureRegions(MipIndex, 1, Region, Size * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels),
		                             [](uint8* SourceData, const FUpdateTextureRegion2D* Regions)
		                             {
			                             delete[] reinterpret_cast<FColor*>(SourceData);
			                             delete Regions;
		                             });
	}
}
