// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutosave.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmHandles.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderOldFiles.h"

namespace WorldBuilderAttack27FilesPrivate
{
	// The autosave test supplies the parts that Begin would bind to the level.
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadMeshesMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), AddEditMember, UWorldBuilderEditor, AddEdit);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const TCHAR* const MapName = TEXT("Bridge at dawn");
	const TCHAR* const BackupSuffix = TEXT(".bak");
	const TCHAR* const TemporarySuffix = TEXT(".tmp");

	struct FTestFolder
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WorldBuilder")
			/ (TEXT("Attack27Files-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));

		~FTestFolder()
		{
			constexpr bool bMustExist = false;
			constexpr bool bRemoveContents = true;
			(void)IFileManager::Get().DeleteDirectory(*Path, bMustExist, bRemoveContents);
		}
	};

	TSharedRef<FWorldBuilderDocument> MakeMap(const int32 Components = WorldBuilderLimits::SmallMapComponents)
	{
		const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(MapName, TEXT("Highlands"), Components);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		const int32 Quads = Components * WorldBuilderLimits::ComponentQuads;
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		return Map;
	}

	void TestOfferedMap(FAutomationTestBase& Test, const FTestFolder& Folder)
	{
		FWorldBuilderRecovery NextGame(Folder.Path);
		const FWorldBuilderRecovery::FLeftCopy* const Left = NextGame.FindLeftCopy();
		Test.TestTrue(TEXT("Opening the builder offers the last complete copy of the map"),
		              Left && Left->Document->Header.Name.Equals(MapName, ESearchCase::CaseSensitive));
	}

	bool StageInterruptedReplacement(const FString& CopyPath, const TArray<uint8>& Good, const TArray<uint8>& Damaged)
	{
		return WorldBuilderMapLibrary::WriteFile(CopyPath, Damaged) && WorldBuilderMapLibrary::WriteFile(CopyPath + BackupSuffix, Good);
	}

	UWorldBuilderEditor& BindEditor(const TSharedRef<FWorldBuilderDocument>& Map)
	{
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>(GetTransientPackage());
		UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>(GetTransientPackage());
		Terrain->GetMutableData() = Map->Terrain;
		Editor.*TerrainMember = Terrain;
		Editor.*StageMember = NewObject<AWorldBuilderObjectStage>(GetTransientPackage());
		Editor.*RoadMeshesMember = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
		Editor.*DocumentMember = Map.ToSharedPtr();
		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		Editor.GetMission().Begin(*Map, *Catalog, [&Editor](FWorldBuilderEdit&& Edit)
		{
			constexpr bool bMayMirror = true;
			(Editor.*AddEditMember)(MoveTemp(Edit), bMayMirror);
		});
		return Editor;
	}

	void TestFilmAtCorner(FAutomationTestBase& Test, const int32 Components)
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap(Components);
		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderMissionEditor Mission;
		Mission.Begin(*Map, *Catalog, [](FWorldBuilderEdit&&) {});
		FWorldBuilderFilmEditor& Film = Mission.GetFilms();
		const double Half = Map->Header.GetHalfExtentCm();
		const FVector2D Corner(Half, -Half);
		constexpr bool bIsFinal = true;
		const bool bHasShot = Film.AddShot(FWorldBuilderView());
		const FWorldBuilderFilmHandle Camera{EWorldBuilderFilmHandle::Shot, Film.GetSelected(), FVector2D::ZeroVector};
		WorldBuilderFilmHandles::Move(Film, Camera, Corner, Half, bIsFinal);
		FWorldBuilderFilmClip Explosion;
		Explosion.Track = EWorldBuilderFilmTrack::World;
		Explosion.Effect = EWorldBuilderFilmEffect::Explosion;
		const bool bHasExplosion = Film.AddClip(Explosion, 0.f);
		const FWorldBuilderFilmHandle Effect{EWorldBuilderFilmHandle::Effect, Film.GetSelected(), FVector2D::ZeroVector};
		WorldBuilderFilmHandles::Move(Film, Effect, Corner, Half, bIsFinal);
		if (not Test.TestTrue(TEXT("The cutting room accepts the camera and explosion at the corner"), bHasShot && bHasExplosion
		                      && Map->Mission.Shots[0].From.Focus == Corner && Map->Mission.FilmClips[0].Position == Corner))
		{
			return;
		}
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Map->ToBytes(), Error);
		if (not Test.TestTrue(TEXT("The saved film opens with its camera and explosion"),
		                      Loaded.IsValid() && Loaded->Mission.Shots.Num() == 1 && Loaded->Mission.FilmClips.Num() == 1))
		{
			return;
		}
		const FWorldBuilderShot& Shot = Loaded->Mission.Shots[0];
		Test.TestTrue(FString::Printf(TEXT("On a map %d components wide, the reopened camera still looks at the corner"), Components),
		              Shot.From.Focus == Corner && Shot.To.Focus == Corner);
		Test.TestTrue(FString::Printf(TEXT("On a map %d components wide, the reopened explosion still hits the corner"), Components),
		              Loaded->Mission.FilmClips[0].Position == Corner);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27FilesFilmCornerTest, "RTS.WorldBuilder.Attack27.FilesFilmCorner",
	WorldBuilderAttack27FilesPrivate::Flags)

bool FWorldBuilderAttack27FilesFilmCornerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27FilesPrivate;
	TestFilmAtCorner(*this, WorldBuilderLimits::SmallMapComponents);
	TestFilmAtCorner(*this, WorldBuilderLimits::LargeMapComponents);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27FilesRecoveryAfterDamagedSignatureTest,
	"RTS.WorldBuilder.Attack27.FilesRecoveryAfterDamagedSignature", WorldBuilderAttack27FilesPrivate::Flags)

bool FWorldBuilderAttack27FilesRecoveryAfterDamagedSignatureTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27FilesPrivate;
	const FTestFolder Folder;
	const FWorldBuilderRecovery PreviousGame(Folder.Path);
	const TArray<uint8> Complete = MakeMap()->ToBytes();
	if (not TestTrue(TEXT("There is a complete map to leave as the backup"), FWorldBuilderDocument::GetIsWhole(Complete)))
	{
		return false;
	}
	TArray<uint8> Damaged = Complete;
	constexpr uint8 FlippedBit = 1u;
	Damaged[0] ^= FlippedBit;
	if (not TestTrue(TEXT("The current copy has a damaged signature and a readable backup sits beside it"),
		              StageInterruptedReplacement(PreviousGame.GetFilePath(), Complete, Damaged)))
	{
		return false;
	}
	TestOfferedMap(*this, Folder);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27FilesAutosaveIgnoresCancelledDragTest,
	"RTS.WorldBuilder.Attack27.FilesAutosaveIgnoresCancelledDrag", WorldBuilderAttack27FilesPrivate::Flags)

bool FWorldBuilderAttack27FilesAutosaveIgnoresCancelledDragTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27FilesPrivate;
	const FTestFolder Folder;
	FWorldBuilderRecovery Game(Folder.Path);
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderEditor& Editor = BindEditor(Map);
	FWorldBuilderFilmEditor& Film = Editor.GetMission().GetFilms();
	if (not TestTrue(TEXT("Adding a flag is an unsaved change"), Film.AddMarker(EWorldBuilderMarkerColor::Red)
	                  && Editor.GetHasUnsavedChanges()))
	{
		return false;
	}
	FWorldBuilderAutosave Autosave;
	constexpr double StartTime = 0.0;
	constexpr double Due = StartTime + FWorldBuilderAutosave::IntervalSeconds;
	constexpr double NextFrame = 0.125;
	constexpr float DraggedToSeconds = 3.f;
	constexpr bool bIgnoresMagnet = true;
	const float OriginalSeconds = Map->Mission.FilmMarkers[0].Seconds;
	const uint32 RevisionBeforeDrag = Editor.GetHistory().GetRevision();
	Autosave.Tick(Editor, Game, StartTime);
	Film.BeginDrag(Film.GetSelected(), EWorldBuilderFilmGrip::Body, OriginalSeconds, 0.f);
	Film.DragTo(DraggedToSeconds, bIgnoresMagnet);
	TestEqual(TEXT("The flag follows the drag before the mouse is released"), Map->Mission.FilmMarkers[0].Seconds, DraggedToSeconds);
	Autosave.Tick(Editor, Game, Due);
	Game.FinishWriting();
	Film.CancelDrag();
	TestEqual(TEXT("Cancelling the drag leaves the flag at its original time"), Map->Mission.FilmMarkers[0].Seconds, OriginalSeconds);
	TestEqual(TEXT("A cancelled drag does not add an undo step"), Editor.GetHistory().GetRevision(), RevisionBeforeDrag);
	Autosave.Tick(Editor, Game, Due + NextFrame);
	Game.Abandon();
	FWorldBuilderRecovery NextGame(Folder.Path);
	const FWorldBuilderRecovery::FLeftCopy* const Left = NextGame.FindLeftCopy();
	if (not TestTrue(TEXT("The earlier edit that added the flag is kept in the copy"), Left && Left->Document->Mission.FilmMarkers.Num() == 1))
	{
		return false;
	}
	TestEqual(TEXT("The recovered flag is at the original time after a cancelled drag"),
	          Left->Document->Mission.FilmMarkers[0].Seconds, OriginalSeconds);
	return true;
}

#endif
