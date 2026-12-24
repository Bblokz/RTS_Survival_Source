// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

/** Makes map files as older versions of the game wrote them, for the unit tests: without the sections that came later. */
class FWorldBuilderOldFile
{
public:
	/**
	 * @param File From FWorldBuilderDocument::ToBytes.
	 * @param Dropped Numbers of the sections to leave out.
	 * @return The older file; empty when the file is not built as expected.
	 */
	static TArray<uint8> Make(const TArray<uint8>& File, const TSet<uint8>& Dropped)
	{
		const int32 SizesAt = FindSizes(File);
		TArray<uint8> Body = SizesAt == INDEX_NONE ? TArray<uint8>() : Unpack(File, SizesAt);
		const int32 SectionsAt = FindSections(Body);
		if (SectionsAt == INDEX_NONE)
		{
			return {};
		}
		TArray<uint8> Kept;
		int32 KeptCount = 0;
		const int32 Count = Read(Body, SectionsAt);
		for (int32 Index = 0, At = SectionsAt + sizeof(int32); Index < Count; ++Index)
		{
			const int32 Size = SectionHead + Read(Body, At + 1);
			if (not Dropped.Contains(Body[At]))
			{
				Kept.Append(&Body[At], Size);
				++KeptCount;
			}
			At += Size;
		}
		Body.SetNum(SectionsAt);
		Append(Body, KeptCount);
		Body.Append(Kept);
		return Pack(File, SizesAt, Body);
	}

private:
	// The number of a section and its size.
	static constexpr int32 SectionHead = 5;
	// Size, checksum and packed size of the body.
	static constexpr int32 SizesLength = 12;

	static int32 Read(const TArray<uint8>& Bytes, const int32 At)
	{
		int32 Value = 0;
		FMemory::Memcpy(&Value, &Bytes[At], sizeof(Value));
		return Value;
	}

	template <typename NumberType>
	static void Append(TArray<uint8>& Bytes, const NumberType Value)
	{
		Bytes.Append(reinterpret_cast<const uint8*>(&Value), sizeof(Value));
	}

	/** The packed body is the end of the file, and its size stands right before it. */
	static int32 FindSizes(const TArray<uint8>& File)
	{
		for (int32 At = 0; At + SizesLength < File.Num(); ++At)
		{
			if (Read(File, At + SizesLength - sizeof(int32)) == File.Num() - At - SizesLength && not Unpack(File, At).IsEmpty())
			{
				return At;
			}
		}
		return INDEX_NONE;
	}

	static TArray<uint8> Unpack(const TArray<uint8>& File, const int32 SizesAt)
	{
		constexpr int32 MaxBody = 64 * 1024 * 1024;
		const int32 Size = Read(File, SizesAt);
		TArray<uint8> Body;
		if (Size <= 0 || Size > MaxBody)
		{
			return Body;
		}
		Body.SetNumUninitialized(Size);
		const int32 PackedAt = SizesAt + SizesLength;
		return FCompression::UncompressMemory(NAME_Zlib, Body.GetData(), Size, &File[PackedAt], File.Num() - PackedAt)
			       ? Body : TArray<uint8>();
	}

	/** The sections begin with that of the mission and reach exactly to the end. */
	static int32 FindSections(const TArray<uint8>& Body)
	{
		constexpr uint8 FirstSection = 1;
		for (int32 At = 0; At + static_cast<int32>(sizeof(int32)) < Body.Num(); ++At)
		{
			if (Body[At + sizeof(int32)] == FirstSection && GetReachesEnd(Body, At))
			{
				return At;
			}
		}
		return INDEX_NONE;
	}

	static bool GetReachesEnd(const TArray<uint8>& Body, const int32 SectionsAt)
	{
		constexpr int32 MaxSections = 64;
		const int32 Count = Read(Body, SectionsAt);
		int64 At = SectionsAt + sizeof(int32);
		for (int32 Index = 0; Index < Count && Count <= MaxSections; ++Index)
		{
			const int32 Size = At + SectionHead <= Body.Num() ? Read(Body, static_cast<int32>(At) + 1) : INDEX_NONE;
			if (Size < 0)
			{
				return false;
			}
			At += SectionHead + Size;
		}
		return Count > 0 && At == Body.Num();
	}

	static TArray<uint8> Pack(const TArray<uint8>& File, const int32 SizesAt, const TArray<uint8>& Body)
	{
		FWorldBuilderMapHeader Header;
		int32 PackedSize = FCompression::CompressMemoryBound(NAME_Zlib, Body.Num());
		TArray<uint8> Packed;
		Packed.SetNumUninitialized(PackedSize);
		if (not FWorldBuilderDocument::ReadHeader(File, Header)
			|| not FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), PackedSize, Body.GetData(), Body.Num()))
		{
			return {};
		}
		const uint8 Rules[] = {static_cast<uint8>(Header.Type), static_cast<uint8>(Header.bIsPlayable ? 1 : 0),
			static_cast<uint8>(Header.bIsFitForLan ? 1 : 0)};
		TArray<uint8> Old(File.GetData(), SizesAt);
		Append(Old, Body.Num());
		Append(Old, FCrc::MemCrc32(Body.GetData(), Body.Num(), FCrc::MemCrc32(Rules, sizeof(Rules))));
		Append(Old, PackedSize);
		Old.Append(Packed.GetData(), PackedSize);
		return Old;
	}
};
