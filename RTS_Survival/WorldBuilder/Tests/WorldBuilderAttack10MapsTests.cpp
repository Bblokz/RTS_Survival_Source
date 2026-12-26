// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the maps that the co-op lobby offers and that both PCs load. WRITES to Saved/CustomMaps, as the other tests of maps do: only new
// files whose names start with WBAttack10_, which it deletes again.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/Net/Start/RTSStartBarrier.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopDirector.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopMaps.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace WorldBuilderAttack10MapsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double StartCm = 15000.0;

	/** Files of new maps in the folder of the player; they go away with this. */
	struct FOwnFiles
	{
		TArray<FString> Paths;

		FOwnFiles() = default;
		FOwnFiles(const FOwnFiles&) = delete;
		FOwnFiles& operator=(const FOwnFiles&) = delete;

		~FOwnFiles()
		{
			for (const FString& Path : Paths)
			{
				(void)IFileManager::Get().Delete(*Path, false, true, true);
			}
		}

		bool Write(const FGuid& Id, const TArray<uint8>& Bytes)
		{
			const FString Name = FString::Printf(TEXT("WBAttack10_%s.rwbmap"), *Id.ToString(EGuidFormats::Digits));
			const FString Path = WorldBuilderMapLibrary::GetFolder() / Name;
			Paths.Add(Path);
			return WorldBuilderMapLibrary::WriteFile(Path, Bytes);
		}
	};

	/** @return A new map with a start in each corner, saved as one that passed the map check. */
	TSharedRef<FWorldBuilderDocument> MakeMap(const FName LandscapeId, const EWorldBuilderMapType Type, const FString& Name)
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(Name, LandscapeId, WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = Type;
		Map->Header.bIsPlayable = true;
		Map->Header.SavedAt = FDateTime::UtcNow();
		for (const FVector2D& Corner : {FVector2D(1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0), FVector2D(-1.0, -1.0)})
		{
			Map->Header.Starts.AddDefaulted_GetRef().Position = Corner * StartCm;
		}
		const int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		return Map;
	}

	/** @return The first landscape, or none when the catalog is missing. */
	FName FindLandscape()
	{
		const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
		return IsValid(Catalog) && not Catalog->Landscapes.IsEmpty() ? Catalog->Landscapes[0].Id : NAME_None;
	}

	/** @return The map as the list of the lobby offers it to the host; nothing when it is not in there. */
	TOptional<FRTSCoopCustomMap> FindInLobby(const FGuid& Id)
	{
		WorldBuilderCoopMaps::Register();
		const TArray<FRTSCoopCustomMap> Maps = FRTSCoopCustomMapSource::GetMaps();
		const FRTSCoopCustomMap* const Map = Maps.FindByPredicate([&Id](const FRTSCoopCustomMap& Each) { return Each.Id == Id; });
		return Map ? *Map : TOptional<FRTSCoopCustomMap>();
	}

	/** @return The choice of the host on the PC of the guest; nothing when the guest's game refuses the lobby. */
	TOptional<FRTSCoopCustomMap> SendChoice(const FRTSCoopCustomMap& Map)
	{
		FRTSLobbyView View;
		View.Setup.Shared.Map = ERTSCoopMap::Custom;
		View.Setup.Shared.Custom = Map;
		View.Setup.Shared.Skirmish = FRTSCoopSkirmish::MakeFor(Map.StartCount);
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		bool bIsGood = false;
		View.NetSerialize(Writer, nullptr, bIsGood);
		FRTSLobbyView Received;
		FMemoryReader Reader(Bytes);
		Received.NetSerialize(Reader, nullptr, bIsGood);
		return bIsGood ? Received.Setup.Shared.Custom : TOptional<FRTSCoopCustomMap>();
	}

	/** Follows one map from the list of the host to the match on the other PC. @return What goes wrong, or nothing. */
	FString FollowToTheMatch(const FWorldBuilderDocument& Map, const FWorldBuilderLandscapeTheme& Landscape)
	{
		const TOptional<FRTSCoopCustomMap> Offered = FindInLobby(Map.Header.Id);
		if (not Offered.IsSet())
		{
			return TEXT("is not in the list of the lobby");
		}
		const TOptional<FRTSCoopCustomMap> Chosen = SendChoice(*Offered);
		if (not Chosen.IsSet() || not (*Chosen == *Offered))
		{
			return FString::Printf(TEXT("does not reach the guest; its name there is \"%s\""), Chosen.IsSet() ? *Chosen->Name : TEXT(""));
		}
		if (not Chosen->GetIsInstalled() || Chosen->Package() != Landscape.TemplateMap.ToSoftObjectPath().GetLongPackageName())
		{
			return FString::Printf(TEXT("counts as missing, or gets the level %s"), *Chosen->Package());
		}
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = WorldBuilderCoopMaps::Load(*Chosen, Error);
		if (not Loaded.IsValid() || not Loaded->Header.Name.Equals(Map.Header.Name, ESearchCase::CaseSensitive))
		{
			return FString::Printf(TEXT("does not load: %s"), *Error.ToString());
		}
		// The first start is in the north west: the upper left corner of the picture.
		const TArray<FVector2D> Places = FRTSCoopCustomMapSource::Get().ListStarts(*Chosen);
		constexpr double Middle = 0.5;
		const bool bIsRight = Places.Num() == Map.Header.Starts.Num() && Places[0].X > 0.0 && Places[0].X < Middle && Places[0].Y > 0.0
			&& Places[0].Y < Middle && Places[2].X > Middle && Places[2].X < 1.0 && Places[2].Y > Middle && Places[2].Y < 1.0;
		return bIsRight ? FString() : TEXT("has its starts at wrong places on the picture");
	}

	/** @return The first class of a list that this game does not have or cannot send, or nothing. */
	FString FindBadClass(const TArray<FString>& Paths)
	{
		for (const FString& Path : Paths)
		{
			const FString Package = FSoftObjectPath(Path).GetLongPackageName();
			const bool bIsNative = Package.StartsWith(TEXT("/Script/"));
			const bool bFits = FTCHARToUTF8(*Path).Length() <= FRTSNetWorldRecordWire::MaxClassPathBytes;
			if (not Path.IsEmpty() && (not bFits || not (bIsNative || FPackageName::DoesPackageExist(Package))))
			{
				return Path;
			}
		}
		return FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10UnfitTest, "RTS.WorldBuilder.Attack10.SkirmishMapsWithoutCrystalsAreOffered",
	WorldBuilderAttack10MapsPrivate::Flags)

/**
 * Every playable skirmish map is in the list of the co-op lobby, also one without crystals: the map check only gives advice about that.
 */
bool FWorldBuilderAttack10UnfitTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10MapsPrivate;
	const FName Landscape = FindLandscape();
	FOwnFiles Files;
	const TSharedRef<FWorldBuilderDocument> Bare = MakeMap(Landscape, EWorldBuilderMapType::Skirmish, TEXT("WBAttack10 bare"));
	// As UW_WorldBuilder::Save does it.
	Bare->Header.bIsFitForLan = WorldBuilderValidation::GetIsFitForLan(*Bare);
	TestFalse(TEXT("The map check says that a map without crystals is fit for two PCs"), Bare->Header.bIsFitForLan);
	const TSharedRef<FWorldBuilderDocument> Fit = MakeMap(Landscape, EWorldBuilderMapType::Skirmish, TEXT("WBAttack10 fit"));
	Fit->Header.bIsFitForLan = true;
	const bool bAreWritten = Files.Write(Bare->Header.Id, Bare->ToBytes()) && Files.Write(Fit->Header.Id, Fit->ToBytes());
	if (not TestTrue(TEXT("Both files are written"), bAreWritten))
	{
		return false;
	}
	TestTrue(TEXT("A map that is fit for two PCs is in the list"), FindInLobby(Fit->Header.Id).IsSet());
	TestTrue(TEXT("A map without crystals is in the list too"), FindInLobby(Bare->Header.Id).IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10HalfFileTest, "RTS.WorldBuilder.Attack10.HalfAFileIsNotOffered",
	WorldBuilderAttack10MapsPrivate::Flags)

/**
 * A map from a friend that was cut off on its way. Its head is whole, so the lobby shows it with its name and picture, lets both people get
 * ready and start; only then does the game find out that the file is damaged.
 */
bool FWorldBuilderAttack10HalfFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10MapsPrivate;
	constexpr int32 Quarter = 4;
	FOwnFiles Files;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(FindLandscape(), EWorldBuilderMapType::Coop, TEXT("WBAttack10 half"));
	const TArray<uint8> Whole = Map->ToBytes();
	const TArray<uint8> Half(Whole.GetData(), Whole.Num() - Whole.Num() / Quarter);
	FWorldBuilderMapHeader Header;
	FText Error;
	const bool bHasOnlyHead = FWorldBuilderDocument::ReadHeader(Half, Header) && not FWorldBuilderDocument::FromBytes(Half, Error).IsValid();
	if (not TestTrue(TEXT("The head of the cut file is whole and the rest is not"), bHasOnlyHead)
		|| not TestTrue(TEXT("The cut file is written"), Files.Write(Map->Header.Id, Half)))
	{
		return false;
	}
	const TOptional<FRTSCoopCustomMap> Offered = FindInLobby(Map->Header.Id);
	const bool bLetsStart = Offered.IsSet() && Offered->GetIsInstalled();
	const bool bLoads = Offered.IsSet() && WorldBuilderCoopMaps::Load(*Offered, Error).IsValid();
	TestTrue(FString::Printf(TEXT("The lobby offers the map and lets the match start, but then the match says: %s"), *Error.ToString()),
	         bLoads == bLetsStart);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10LandscapesTest, "RTS.WorldBuilder.Attack10.EveryLandscapeReachesTheGuest",
	WorldBuilderAttack10MapsPrivate::Flags)

/**
 * The lobby has a list of levels, a longest name and a number of starts of its own, apart from those of the builder. A landscape or name that
 * only one of the two knows gives a map that is saved as playable and never shows up in the lobby, or not at the guest.
 */
bool FWorldBuilderAttack10LandscapesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10MapsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestTrue(TEXT("The catalog has landscapes"), IsValid(Catalog) && not Catalog->Landscapes.IsEmpty()))
	{
		return false;
	}
	FOwnFiles Files;
	const FString Emoji = FString() + static_cast<TCHAR>(0xD83D) + static_cast<TCHAR>(0xDE00);
	FString LongestName = TEXT("WBAttack10");
	while (LongestName.Len() < WorldBuilderLimits::MaxNameLength)
	{
		LongestName += Emoji;
	}
	for (int32 Index = 0; Index < Catalog->Landscapes.Num(); ++Index)
	{
		const FWorldBuilderLandscapeTheme& Landscape = Catalog->Landscapes[Index];
		const EWorldBuilderMapType Type = Index % 2 == 0 ? EWorldBuilderMapType::Coop : EWorldBuilderMapType::Skirmish;
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap(Landscape.Id, Type, LongestName);
		Map->Header.bIsFitForLan = true;
		TestEqual(TEXT("Letters in the name"), Map->Header.Name.Len(), WorldBuilderLimits::MaxNameLength);
		const bool bIsWritten = Files.Write(Map->Header.Id, Map->ToBytes());
		const FString Problem = bIsWritten ? FollowToTheMatch(*Map, Landscape) : TEXT("cannot be written");
		TestTrue(FString::Printf(TEXT("A map on the landscape %s %s"), *Landscape.Id.ToString(), *Problem), Problem.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10OtherChoiceTest, "RTS.WorldBuilder.Attack10.ChoiceMustFitTheFile",
	WorldBuilderAttack10MapsPrivate::Flags)

/** The other PC says what it has chosen. When the kind, the starts, the version or the map differ from the file here, the match must not start. */
bool FWorldBuilderAttack10OtherChoiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10MapsPrivate;
	FOwnFiles Files;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(FindLandscape(), EWorldBuilderMapType::Coop, TEXT("WBAttack10 choice"));
	const bool bIsWritten = Files.Write(Map->Header.Id, Map->ToBytes());
	const TOptional<FRTSCoopCustomMap> Right = FindInLobby(Map->Header.Id);
	if (not TestTrue(TEXT("The map is offered and installed"), bIsWritten && Right.IsSet() && Right->GetIsInstalled()))
	{
		return false;
	}
	FRTSCoopCustomMap Kind = *Right;
	Kind.bIsSkirmish = true;
	FRTSCoopCustomMap Starts = *Right;
	--Starts.StartCount;
	FRTSCoopCustomMap Id = *Right;
	Id.Id = FGuid::NewGuid();
	FRTSCoopCustomMap Version = *Right;
	const int32 Last = Version.Digest.Len() - 1;
	Version.Digest[Last] = Version.Digest[Last] == TEXT('0') ? TEXT('1') : TEXT('0');
	const TArray<TPair<FString, FRTSCoopCustomMap>> Wrong = {
		{TEXT("another kind"), Kind}, {TEXT("a start less"), Starts}, {TEXT("another id"), Id}, {TEXT("another version"), Version}
	};
	for (const TPair<FString, FRTSCoopCustomMap>& Choice : Wrong)
	{
		FText Error;
		TestTrue(FString::Printf(TEXT("A choice with %s has the form of a choice"), *Choice.Key), Choice.Value.Legal());
		TestFalse(FString::Printf(TEXT("A choice with %s counts as this map"), *Choice.Key), Choice.Value.GetIsInstalled());
		const bool bLoads = WorldBuilderCoopMaps::Load(Choice.Value, Error).IsValid();
		TestTrue(FString::Printf(TEXT("A choice with %s loads this map, or fails without a word"), *Choice.Key),
		         not bLoads && not Error.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack10AllClassesTest, "RTS.WorldBuilder.Attack10.MapWithEveryUnitCanStart",
	WorldBuilderAttack10MapsPrivate::Flags)

/**
 * Both PCs load the classes of the placed units before they start. One that this game does not have, or one too many, and the match of a map
 * on which everything looks right in the builder never starts.
 */
bool FWorldBuilderAttack10AllClassesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack10MapsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("The catalog"), Catalog))
	{
		return false;
	}
	FWorldBuilderDocument Map;
	Map.Mission.EnemyAI.bHasBase = true;
	Map.Mission.EnemyAI.bIsForge = true;
	for (const FWorldBuilderCatalogEntry& Entry : Catalog->Entries)
	{
		if (not Entry.GetHasOwner())
		{
			continue;
		}
		Map.Objects.AddDefaulted_GetRef().CatalogId = Entry.Id;
		TestFalse(FString::Printf(TEXT("%s has an owner but no class"), *Entry.Id.ToString()),
		          Entry.ActorClass.IsNull() && Entry.TrenchPiece == EFieldTrenchPiece::None);
	}
	for (const EWorldBuilderMapType Type : {EWorldBuilderMapType::Coop, EWorldBuilderMapType::Skirmish})
	{
		Map.Header.Type = Type;
		const TArray<FString> Paths = UWorldBuilderCoopDirector::ListClasses(Map);
		const FString Bad = FindBadClass(Paths);
		TestTrue(FString::Printf(TEXT("The match needs the class %s, which this game does not have or cannot send"), *Bad), Bad.IsEmpty());
		// The spawner of the game brings its own classes on top of these.
		constexpr int32 Room = RTSStart::MaxClasses / 2;
		TestTrue(FString::Printf(TEXT("Classes of a map with everything: %d, expected at most %d"), Paths.Num(), Room), Paths.Num() <= Room);
	}
	return true;
}

#endif
