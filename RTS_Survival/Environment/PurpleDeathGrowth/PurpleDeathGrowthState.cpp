// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Compression.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "PurpleDeathOrganism.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace PurpleDeathGrowthState
{
	constexpr uint8 Version = 3;
	constexpr int32 MaxDevourBytes = 1024 * 1024;
	constexpr int32 MaxBodies = 32;
	// 512 x 512 cells at the most.
	constexpr int32 MaxFieldBytes = 8 * 1024 * 1024;

	bool Pack(const TArray<uint8>& Bytes, TArray<uint8>& OutPacked)
	{
		int32 PackedSize = FCompression::CompressMemoryBound(NAME_Zlib, Bytes.Num());
		OutPacked.SetNumUninitialized(PackedSize);
		const bool bPacked = FCompression::CompressMemory(NAME_Zlib, OutPacked.GetData(), PackedSize, Bytes.GetData(),
		                                                  Bytes.Num());
		OutPacked.SetNum(bPacked ? PackedSize : 0);
		return bPacked;
	}
}

void UPurpleDeathGrowthSubsystem::CaptureState(TArray<uint8>& Out) const
{
	using namespace PurpleDeathGrowthState;
	Out.Reset();
	FMemoryWriter Writer(Out);
	uint8 StateVersion = Version;
	float Time = M_Time;
	int32 NumBodies = M_Bodies.Num();
	Writer << StateVersion << Time << NumBodies;
	for (FPurpleDeathBody Body : M_Bodies)
	{
		Body.Serialize(Writer);
	}
	TArray<uint8> FieldBytes;
	FMemoryWriter FieldWriter(FieldBytes);
	FPurpleDeathField Field = M_Field;
	const bool bWritten = Field.Serialize(FieldWriter);
	int32 NumFieldBytes = bWritten ? FieldBytes.Num() : 0;
	TArray<uint8> Packed;
	if (NumFieldBytes > 0 && not Pack(FieldBytes, Packed))
	{
		NumFieldBytes = 0;
	}
	Writer << NumFieldBytes << Packed;
	bool bDangerous = bM_IsDangerous;
	Writer << bDangerous;
	if (not bDangerous)
	{
		return;
	}
	FPurpleDeathSpineSet Spines = M_Spines;
	Spines.Serialize(Writer);
	TArray<uint8> Devoured;
	M_Devour.Capture(Devoured, M_Time);
	Writer << Devoured;
}

bool UPurpleDeathGrowthSubsystem::ApplyState(const TConstArrayView<uint8> State)
{
	using namespace PurpleDeathGrowthState;
	FMemoryReaderView Reader(State);
	Reader.ArMaxSerializeSize = State.Num();
	uint8 StateVersion = 0;
	float Time = 0.f;
	int32 NumBodies = 0;
	Reader << StateVersion << Time << NumBodies;
	if (Reader.IsError() || StateVersion != Version || NumBodies < 0 || NumBodies > MaxBodies || not FMath::IsFinite(Time))
	{
		return false;
	}
	TArray<FPurpleDeathBody> Bodies;
	Bodies.SetNum(NumBodies);
	for (FPurpleDeathBody& Body : Bodies)
	{
		Body.Serialize(Reader);
	}
	int32 NumFieldBytes = 0;
	TArray<uint8> Packed;
	Reader << NumFieldBytes << Packed;
	if (Reader.IsError() || NumFieldBytes < 0 || NumFieldBytes > MaxFieldBytes)
	{
		return false;
	}
	FPurpleDeathField Field;
	if (NumFieldBytes > 0)
	{
		TArray<uint8> FieldBytes;
		FieldBytes.SetNumUninitialized(NumFieldBytes);
		if (not FCompression::UncompressMemory(NAME_Zlib, FieldBytes.GetData(), NumFieldBytes, Packed.GetData(), Packed.Num()))
		{
			return false;
		}
		FMemoryReader FieldReader(FieldBytes);
		if (not Field.Serialize(FieldReader))
		{
			return false;
		}
	}
	bool bDangerous = false;
	FPurpleDeathSpineSet Spines;
	TArray<uint8> Devoured;
	Reader << bDangerous;
	if (bDangerous)
	{
		Spines.Serialize(Reader);
		Reader << Devoured;
	}
	if (Reader.IsError() || Devoured.Num() > MaxDevourBytes)
	{
		return false;
	}
	// Only now is anything of the old picture thrown away.
	for (const FPurpleDeathBody& Old : M_Bodies)
	{
		if (Old.Organism.IsValid())
		{
			Old.Organism->Destroy();
		}
	}
	M_Field = MoveTemp(Field);
	M_Bodies = MoveTemp(Bodies);
	M_Time = Time;
	bM_FollowsHost = true;
	// What the state tells already happened.
	M_PendingCues.Reset();
	PrepareWorld();
	if (bDangerous != bM_IsDangerous)
	{
		ApplyDanger(bDangerous);
	}
	if (bDangerous)
	{
		TakeSpines(MoveTemp(Spines));
		M_Devour.Restore(*this, Devoured, M_Time);
	}
	for (FPurpleDeathBody& Body : M_Bodies)
	{
		SpawnOrganism(Body);
		const bool bIsClosedHeart = Body.Kind == EPurpleDeathBodyKind::Heart && Body.GetIsAlive() && not Body.bIsVulnerable;
		if (bIsClosedHeart && Body.Organism.IsValid())
		{
			Body.Organism->SetStopsShots(true);
		}
	}
	return true;
}
