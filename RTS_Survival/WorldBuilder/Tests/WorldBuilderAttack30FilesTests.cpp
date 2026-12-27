// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Math/RandomStream.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSamples.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "Serialization/MemoryReader.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack30FilesPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 30301;
	constexpr double ActionSeconds = 0.1;

	struct FTestFolder
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WorldBuilder")
			/ (TEXT("Attack30Files-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));

		~FTestFolder()
		{
			constexpr bool bMustExist = false;
			constexpr bool bRemoveContents = true;
			(void)IFileManager::Get().DeleteDirectory(*Path, bMustExist, bRemoveContents);
		}
	};

	TSharedPtr<FWorldBuilderDocument> Open(const TArray<uint8>& File)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(File, Error);
	}

	int32 ReadInt(const TArray<uint8>& Bytes, const int32 At)
	{
		int32 Value = 0;
		FMemory::Memcpy(&Value, &Bytes[At], sizeof(Value));
		return Value;
	}

	template <typename NumberType>
	void Append(TArray<uint8>& Bytes, const NumberType Value)
	{
		Bytes.Append(reinterpret_cast<const uint8*>(&Value), static_cast<int32>(sizeof(Value)));
	}

	/** The unpacked body of a map file, which can be changed and packed again with a right checksum. */
	struct FBody
	{
		TArray<uint8> Front;
		TArray<uint8> Bytes;
		uint8 Rules[3] = {0, 0, 0};

		bool Unpack(const TArray<uint8>& File)
		{
			constexpr int32 SizesLength = 3 * sizeof(int32);
			FWorldBuilderMapHeader Header;
			const bool bIsRead = FWorldBuilderDocument::ReadHeader(File, Header);
			Rules[0] = static_cast<uint8>(Header.Type);
			Rules[1] = Header.bIsPlayable ? 1 : 0;
			Rules[2] = Header.bIsFitForLan ? 1 : 0;
			int32 At = 0;
			while (At + SizesLength < File.Num()
				&& ReadInt(File, At + SizesLength - static_cast<int32>(sizeof(int32))) != File.Num() - At - SizesLength)
			{
				++At;
			}
			if (not bIsRead || At + SizesLength >= File.Num())
			{
				return false;
			}
			Front = TArray<uint8>(File.GetData(), At);
			Bytes.SetNumUninitialized(ReadInt(File, At));
			const int32 PackedAt = At + SizesLength;
			return FCompression::UncompressMemory(NAME_Zlib, Bytes.GetData(), Bytes.Num(), &File[PackedAt], File.Num() - PackedAt);
		}

		TArray<uint8> Pack() const
		{
			int32 PackedSize = FCompression::CompressMemoryBound(NAME_Zlib, Bytes.Num());
			TArray<uint8> Packed;
			Packed.SetNumUninitialized(PackedSize);
			verify(FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), PackedSize, Bytes.GetData(), Bytes.Num()));
			TArray<uint8> File = Front;
			Append(File, Bytes.Num());
			Append(File, FCrc::MemCrc32(Bytes.GetData(), Bytes.Num(), FCrc::MemCrc32(Rules, static_cast<int32>(sizeof(Rules)))));
			Append(File, PackedSize);
			File.Append(Packed.GetData(), PackedSize);
			return File;
		}
	};

	FWorldBuilderOwnSound MakeSound()
	{
		FWorldBuilderSamples Samples;
		Samples.Samples.SetNumZeroed(WorldBuilderOwnSoundLimits::SampleRate / 5);
		FWorldBuilderOwnSound Sound;
		Sound.Name = TEXT("Radio");
		Sound.Data = WorldBuilderSoundCodec::Pack(Samples, Sound.Track);
		Sound.Id = Sound.Data ? WorldBuilderOwnSounds::MakeId(*Sound.Data) : FString();
		return Sound;
	}

	/** A small map with everything that came after the older test of changed files: the cutting room, sounds, clouds, fog and lights. */
	TSharedRef<FWorldBuilderDocument> MakeFilmMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Films"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		Map->Header.Starts.AddDefaulted();
		Map->Mission.EnemyAI.Faction = EWorldBuilderEnemyFaction::Breakthrough;
		Map->Mission.Shots.SetNum(3);
		Map->Mission.Shots[1].Flight = 1;
		Map->Mission.Shots[2].WayStart = 0.25f;
		Map->Mission.OwnSounds = {MakeSound()};
		for (int32 Track = 0; Track < static_cast<int32>(EWorldBuilderFilmTrack::Count); ++Track)
		{
			FWorldBuilderFilmClip& Clip = Map->Mission.FilmClips.AddDefaulted_GetRef();
			Clip.Track = static_cast<EWorldBuilderFilmTrack>(Track);
			Clip.Text = TEXT("The bridge");
			Clip.SoundId = Clip.GetIsHeard() ? Map->Mission.OwnSounds[0].Id : FString();
		}
		Map->Mission.FilmMarkers.AddDefaulted_GetRef().Note = TEXT("Cut here");
		Map->LightFunction.Layers.SetNum(2);
		Map->Lamps.AddDefaulted_GetRef().Key = Map->TakeKey();
		Map->Fog.AddDefaulted_GetRef().Key = Map->TakeKey();
		Map->Fog[0].bIsHiddenAtStart = true;
		return Map;
	}

	void Damage(TArray<uint8>& Bytes, FRandomStream& Random)
	{
		const uint32 Numbers[] = {0u, 1u, MAX_uint32, static_cast<uint32>(MAX_int32), 0x80000000u, 0x7FC00000u, 0x7F800000u};
		const int32 Which = Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Numbers)));
		if (Which == static_cast<int32>(UE_ARRAY_COUNT(Numbers)))
		{
			Bytes[Random.RandRange(0, Bytes.Num() - 1)] = static_cast<uint8>(Random.RandRange(0, MAX_uint8));
			return;
		}
		FMemory::Memcpy(&Bytes[Random.RandRange(0, Bytes.Num() - static_cast<int32>(sizeof(uint32)))], &Numbers[Which], sizeof(uint32));
	}

	/** @return What is wrong with a map that was opened; empty when nothing is. */
	FString FindProblem(const FWorldBuilderDocument& Map)
	{
		for (const FWorldBuilderFilmClip& Clip : Map.Mission.FilmClips)
		{
			if (not FMath::IsFinite(Clip.Start + Clip.Seconds + Clip.FadeIn + Clip.FadeOut + Clip.SoundOffset + Clip.Volume)
				|| not FMath::IsFinite(Clip.Position.X + Clip.Position.Y) || Clip.Seconds <= 0.f)
			{
				return TEXT("a piece of the timeline has a value that is no number");
			}
		}
		const TSharedPtr<FWorldBuilderDocument> Again = Open(Map.ToBytes());
		if (not Again)
		{
			return TEXT("after saving it does not open any more");
		}
		const FWorldBuilderMission& Before = Map.Mission;
		const FWorldBuilderMission& After = Again->Mission;
		const bool bHasAll = After.Shots == Before.Shots && After.FilmClips == Before.FilmClips && After.FilmMarkers == Before.FilmMarkers
			&& After.OwnSounds == Before.OwnSounds && Again->Lamps.Num() == Map.Lamps.Num() && Again->Fog.Num() == Map.Fog.Num()
			&& Again->LightFunction == Map.LightFunction;
		return bHasAll ? FString() : FString(TEXT("saving changes its films, sounds, lights, fog or clouds"));
	}

	void FillWithObjects(FWorldBuilderDocument& Map)
	{
		for (int32 Index = 0; Index < WorldBuilderLimits::MaxPlaced; ++Index)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = TEXT("Test");
			Object.Position = FVector2D(Index, -Index);
			Map.AddObject(Object);
		}
	}

	void WriteText(const FString& FilePath, const ANSICHAR* const Text)
	{
		const TArray<uint8> Bytes(reinterpret_cast<const uint8*>(Text), FCStringAnsi::Strlen(Text));
		(void)WorldBuilderMapLibrary::WriteFile(FilePath, Bytes);
	}

	void LeaveCopy(const FString& Folder, const TArray<uint8>& Bytes, const FDateTime& WrittenAt)
	{
		const FString FilePath = Folder / FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".rwbcopy");
		(void)WorldBuilderMapLibrary::WriteFile(FilePath, Bytes);
		(void)IFileManager::Get().SetTimeStamp(*FilePath, WrittenAt);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30FilesChangedFilmTest, "RTS.WorldBuilder.Attack30.FilesChangedFilmIsRefusedOrWhole",
	WorldBuilderAttack30FilesPrivate::Flags)

bool FWorldBuilderAttack30FilesChangedFilmTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30FilesPrivate;
	constexpr int32 AnyNumber = 0;
	constexpr int32 Tries = 3000;
	constexpr int32 MostReports = 4;
	AddExpectedMessagePlain(TEXT("Invalid boolean encountered"), EAutomationExpectedMessageFlags::Contains, AnyNumber);
	FBody Whole;
	const TSharedPtr<FWorldBuilderDocument> Map = Open(MakeFilmMap()->ToBytes());
	if (not TestTrue(TEXT("The whole map opens and can be taken apart"), Map && Map->Mission.OwnSounds.Num() == 1 && Whole.Unpack(Map->ToBytes())))
	{
		return false;
	}
	FRandomStream Random(Seed);
	TSet<FString> Problems;
	int32 Opened = 0;
	for (int32 Try = 0; Try < Tries && Problems.Num() < MostReports; ++Try)
	{
		FBody Changed = Whole;
		Damage(Changed.Bytes, Random);
		const TSharedPtr<FWorldBuilderDocument> Read = Open(Changed.Pack());
		Opened += Read ? 1 : 0;
		const FString Problem = Read ? FindProblem(*Read) : FString();
		if (not Problem.IsEmpty() && not Problems.Contains(Problem))
		{
			Problems.Add(Problem);
			AddError(FString::Printf(TEXT("Try %d: a changed file opens, but %s"), Try, *Problem));
		}
	}
	return TestTrue(FString::Printf(TEXT("Some changed files open and some do not: %d of %d"), Opened, Tries), Opened > 0 && Opened < Tries);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30FilesUndoFullMapTest, "RTS.WorldBuilder.Attack30.FilesUndoOnFullMapIsQuick",
	WorldBuilderAttack30FilesPrivate::Flags)

bool FWorldBuilderAttack30FilesUndoFullMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30FilesPrivate;
	const TSharedRef<FWorldBuilderDocument> Map =
		FWorldBuilderDocument::MakeNew(TEXT("Full"), TEXT("Test"), WorldBuilderLimits::LargeMapComponents);
	FillWithObjects(*Map);
	const TArray<FWorldBuilderObject> Before = Map->Objects;
	FWorldBuilderEdit Edit;
	for (const FWorldBuilderObject& Object : Before)
	{
		Edit.Objects.Add({Object, TOptional<FWorldBuilderObject>()});
	}
	FWorldBuilderHistory History;
	Map->Objects.Reset();
	History.Add(MoveTemp(Edit));
	const double Start = FPlatformTime::Seconds();
	(void)History.Undo(*Map, Map->Terrain);
	const double UndoSeconds = FPlatformTime::Seconds() - Start;
	TestTrue(TEXT("Undo brings back every object of a full map in its old order"), Map->Objects == Before);
	(void)History.Redo(*Map, Map->Terrain);
	TestTrue(TEXT("Redo deletes them all again"), Map->Objects.IsEmpty());
	return TestTrue(FString::Printf(TEXT("Undo of deleting everything takes %.3f s"), UndoSeconds), UndoSeconds < ActionSeconds);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30FilesSaveTargetsTest, "RTS.WorldBuilder.Attack30.FilesCopyOfFullTriggersIsQuick",
	WorldBuilderAttack30FilesPrivate::Flags)

bool FWorldBuilderAttack30FilesSaveTargetsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30FilesPrivate;
	using namespace WorldBuilderTriggerTestParts;
	constexpr int32 ActionsEach = 8;
	constexpr double SaveSeconds = 1.0;
	const TSharedRef<FWorldBuilderDocument> Map =
		FWorldBuilderDocument::MakeNew(TEXT("Full"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	Map->Header.Type = EWorldBuilderMapType::Mission;
	FillWithObjects(*Map);
	TArray<FWorldBuilderStatement> Actions;
	Actions.Init(MakeStatement(EWorldBuilderStatementKind::MarkTarget, Map->Objects.Last().Key), ActionsEach);
	for (int32 Id = 1; Id <= WorldBuilderTriggerLimits::MaxTriggers; ++Id)
	{
		Map->Mission.Triggers.Add(MakeTrigger(Id, {}, Actions));
	}
	const double Start = FPlatformTime::Seconds();
	const TArray<uint8> File = Map->ToBytes();
	const TSharedPtr<FWorldBuilderDocument> Read = Open(File);
	const double Seconds = FPlatformTime::Seconds() - Start;
	TestTrue(TEXT("Every trigger still names the last object"), Read && Read->Mission.Triggers == Map->Mission.Triggers);
	return TestTrue(FString::Printf(TEXT("Saving and opening all triggers and objects takes %.2f s"), Seconds), Seconds < SaveSeconds);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30FilesRecoveryTest, "RTS.WorldBuilder.Attack30.FilesRecoveryPicksLastGoodCopy",
	WorldBuilderAttack30FilesPrivate::Flags)

bool FWorldBuilderAttack30FilesRecoveryTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30FilesPrivate;
	constexpr int32 GoodCopies = 2;
	const FTestFolder Folder;
	const FDateTime Now = FDateTime::UtcNow();
	const TSharedRef<FWorldBuilderDocument> Map =
		FWorldBuilderDocument::MakeNew(TEXT("Copy"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	for (int32 Copy = GoodCopies; Copy > 0; --Copy)
	{
		Map->Header.Name = FString::Printf(TEXT("Copy %d"), Copy);
		LeaveCopy(Folder.Path, Map->ToBytes(), Now - FTimespan::FromHours(Copy + 1));
	}
	const TArray<uint8> Good = Map->ToBytes();
	LeaveCopy(Folder.Path, TArray<uint8>(Good.GetData(), Good.Num() / 2), Now - FTimespan::FromHours(1));
	TArray<uint8> Zeros;
	Zeros.SetNumZeroed(Good.Num());
	LeaveCopy(Folder.Path, Zeros, Now);
	WriteText(Folder.Path / TEXT("notes.txt"), "of the player");
	FWorldBuilderRecovery Recovery(Folder.Path);
	const FWorldBuilderRecovery::FLeftCopy* const Left = Recovery.FindLeftCopy();
	TestTrue(TEXT("The last whole copy is offered, not a newer one that a power cut spoiled"),
	         Left && Left->Document && Left->Document->Header.Name.Equals(TEXT("Copy 1"), ESearchCase::CaseSensitive));
	return TestTrue(TEXT("A file of the player in the folder stays"), IFileManager::Get().FileExists(*(Folder.Path / TEXT("notes.txt"))));
}

#endif
