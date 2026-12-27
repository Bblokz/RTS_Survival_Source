// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Math/RandomStream.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutosave.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSamples.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderPaintMemory.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderOldFiles.h"

namespace WorldBuilderCoopMapsPrivate
{
	// Exercise the lobby's file lookup without reading from the player's map folder.
	FString GetDigest(const FString& FilePath);
}

namespace WorldBuilderAttack29FilesPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadMeshesMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), AddEditMember, UWorldBuilderEditor, AddEdit);
	UE_DEFINE_PRIVATE_MEMBER_PTR(int64, MemoryBytesMember, FWorldBuilderHistory, M_MemoryBytes);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
	constexpr bool bPreview = false;
	constexpr bool bFinal = true;
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;

	struct FTestFolder
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WorldBuilder")
			/ (TEXT("Attack29Files-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));

		~FTestFolder()
		{
			constexpr bool bMustExist = false;
			constexpr bool bRemoveContents = true;
			(void)IFileManager::Get().DeleteDirectory(*Path, bMustExist, bRemoveContents);
		}
	};

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(TEXT("The switchback"), TEXT("Highlands"),
			WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("GrassCastle"))});
		return Map;
	}

	TSharedRef<FWorldBuilderDocument> MakeCoopMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		Map->Header.Type = EWorldBuilderMapType::Coop;
		Map->Header.bIsPlayable = true;
		constexpr double StartOffsetCm = 9000.0;
		Map->Header.Starts = {{FVector2D(-StartOffsetCm, 0.0)}, {FVector2D(StartOffsetCm, 0.0)}, {FVector2D(0.0, StartOffsetCm)}};
		return Map;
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
		const auto AddEdit = [&Editor](FWorldBuilderEdit&& Edit)
		{
			constexpr bool bMayMirror = true;
			(Editor.*AddEditMember)(MoveTemp(Edit), bMayMirror);
		};
		Editor.GetMission().Begin(*Map, *Catalog, AddEdit);
		Editor.GetRoads().Begin(*Map, AddEdit, [] {});
		return Editor;
	}

	void LayRoad(FWorldBuilderRoadEditor& Roads)
	{
		constexpr bool bStartsNew = true;
		constexpr bool bContinues = false;
		constexpr double RoadLengthCm = 4000.0;
		Roads.Press(FVector2D::ZeroVector, bStartsNew);
		Roads.Release();
		Roads.Press(FVector2D(RoadLengthCm, 0.0), bContinues);
		Roads.Release();
	}

	void ChangeLandscape(FWorldBuilderPaintMemory& Memory, const TSharedRef<FWorldBuilderDocument>& Map,
	                     const FName Landscape, const TArray<FName>& Layers)
	{
		Memory.Change(Map, Landscape);
		Map->Header.LandscapeId = Landscape;
		FWorldBuilderTerrainData Shown;
		Shown.Initialise(Map->Terrain.GetQuadCount(), Layers);
		WorldBuilderPaint::Convert(Map->Terrain, Shown);
		Shown.GetMutableHeights() = Map->Terrain.GetHeights();
		Map->Terrain = MoveTemp(Shown);
	}

	FWorldBuilderOwnSound MakeRecording()
	{
		using namespace WorldBuilderOwnSoundLimits;
		constexpr int32 Seed = 29411;
		constexpr int32 Seconds = 2;
		constexpr int32 Peak = 16000;
		const FRandomStream Random(Seed);
		FWorldBuilderSamples Samples;
		Samples.Samples.SetNumUninitialized(SampleRate * Seconds);
		for (int16& Sample : Samples.Samples)
		{
			Sample = static_cast<int16>(Random.RandRange(-Peak, Peak));
		}
		FWorldBuilderOwnSound Sound;
		Sound.Name = TEXT("Radio static");
		Sound.Data = WorldBuilderSoundCodec::Pack(Samples, Sound.Track);
		if (Sound.Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
		}
		return Sound;
	}

	TSharedPtr<FWorldBuilderDocument> Reopen(const FWorldBuilderDocument& Map)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Map.ToBytes(), Error);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilesRecoveryKeepsCommittedRoadWidthTest,
	"RTS.WorldBuilder.Attack29.FilesRecoveryKeepsCommittedRoadWidth", WorldBuilderAttack29FilesPrivate::Flags)

bool FWorldBuilderAttack29FilesRecoveryKeepsCommittedRoadWidthTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilesPrivate;
	const FTestFolder Folder;
	FWorldBuilderRecovery Recovery(Folder.Path);
	FWorldBuilderAutosave Autosave;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderEditor& Editor = BindEditor(Map);
	FWorldBuilderRoadEditor& Roads = Editor.GetRoads();
	LayRoad(Roads);
	if (not TestTrue(TEXT("The newly drawn road is selected and has an unsaved change"),
	                 Roads.GetSelectedRoad() && Map->Roads.Num() == 1 && Editor.GetHasUnsavedChanges()))
	{
		return false;
	}
	const float CommittedWidth = Map->Roads[0].WidthCm;
	const float Wider = WorldBuilderRoadLimits::MaxWidthCm;
	const uint32 Revision = Editor.GetHistory().GetRevision();
	constexpr double Start = 0.0;
	constexpr double Due = Start + FWorldBuilderAutosave::IntervalSeconds;
	constexpr double NextFrame = 0.125;
	Autosave.Tick(Editor, Recovery, Start);
	Roads.SetWidth(Wider, bPreview);
	TestTrue(TEXT("The wider road is visible while the width slider is held"), Wider != CommittedWidth && Map->Roads[0].WidthCm == Wider);
	Autosave.Tick(Editor, Recovery, Due);
	Recovery.FinishWriting();
	Roads.SetWidth(CommittedWidth, bFinal);
	TestEqual(TEXT("Returning the slider to its starting width adds no undo step"), Editor.GetHistory().GetRevision(), Revision);
	Autosave.Tick(Editor, Recovery, Due + NextFrame);
	Recovery.FinishWriting();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Opened = WorldBuilderMapLibrary::Load(Recovery.GetFilePath(), Error);
	return TestTrue(TEXT("Recovery keeps the road at the width the player left it"), Opened && Opened->Roads.Num() == 1
	                && Opened->Roads[0].WidthCm == CommittedWidth);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilesUndoFollowsNumberSourceTest,
	"RTS.WorldBuilder.Attack29.FilesUndoFollowsNumberSource", WorldBuilderAttack29FilesPrivate::Flags)

bool FWorldBuilderAttack29FilesUndoFollowsNumberSourceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilesPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderEditor& Editor = BindEditor(Map);
	FWorldBuilderTriggerEditor& Triggers = Editor.GetMission().GetTriggers();
	constexpr int32 FirstStep = 0;
	constexpr int32 SecondStep = 1;
	if (not TestTrue(TEXT("The wait combines a fixed time with a random amount"), Triggers.AddTrigger() && Triggers.AddStatement(EKind::Wait)
	                 && Triggers.AddStep(EField::Seconds, EKind::FixedNumber) && Triggers.AddStep(EField::Seconds, EKind::RandomNumber)))
	{
		return false;
	}
	if (not TestTrue(TEXT("The player removes the fixed amount"), Triggers.RemoveStep(FirstStep)))
	{
		return false;
	}
	Triggers.SelectStep(FirstStep);
	const FWorldBuilderStatement* const BeforeUndo = Triggers.GetStatement();
	if (not TestTrue(TEXT("The player opens the random amount for editing"), BeforeUndo && BeforeUndo->Kind == EKind::RandomNumber))
	{
		return false;
	}
	Editor.Undo();
	const FWorldBuilderStatement* const AfterUndo = Triggers.GetStatement();
	TestTrue(TEXT("Undo puts the fixed amount back and keeps the random amount open for editing"), AfterUndo
	         && AfterUndo->Kind == EKind::RandomNumber && Triggers.GetStep() == SecondStep);
	constexpr float NewUpperBound = 18.f;
	Triggers.EditStatement(FText::FromString(TEXT("Change upper bound")), [](FWorldBuilderStatement& Source)
	{
		Source.SetNumber(EField::SecondValue, NewUpperBound);
	});
	const TSharedPtr<FWorldBuilderDocument> Opened = Reopen(*Map);
	if (not TestTrue(TEXT("The reopened trigger still contains a wait"), Opened && Opened->Mission.Triggers.Num() == 1
	                 && Opened->Mission.Triggers[0].Actions.Num() == 1 && Opened->Mission.Triggers[0].Actions[0].Kind == EKind::Wait))
	{
		return false;
	}
	const TArray<FWorldBuilderNumberStep>& Steps = Opened->Mission.Triggers[0].Actions[0].Numbers;
	return TestTrue(TEXT("The edit made after Undo saves the new upper bound on the random amount"), Steps.IsValidIndex(SecondStep)
	                && Steps[SecondStep].Source.Kind == EKind::RandomNumber
	                && Steps[SecondStep].Source.GetNumber(EField::SecondValue) == NewUpperBound);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilesPaintSurvivesIntermediateReturnTest,
	"RTS.WorldBuilder.Attack29.FilesPaintSurvivesIntermediateReturn", WorldBuilderAttack29FilesPrivate::Flags)

bool FWorldBuilderAttack29FilesPaintSurvivesIntermediateReturnTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilesPrivate;
	const FName City(TEXT("City"));
	const FName Desert(TEXT("Desert"));
	const FName Forest(TEXT("Forest"));
	const FName Grass(TEXT("Grass"));
	const TArray<FName> CityLayers{FName(TEXT("Rubble")), FName(TEXT("Mud")), Grass};
	const TArray<FName> DesertLayers{FName(TEXT("Sand")), Grass};
	const TArray<FName> ForestLayers{FName(TEXT("Moss"))};
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->Header.LandscapeId = City;
	Map->Terrain.Initialise(FIntPoint(Quads, Quads), CityLayers);
	constexpr int32 Vertex = 20;
	constexpr int32 MudLayer = 1;
	constexpr int32 CityGrassLayer = 2;
	constexpr int32 DesertGrassLayer = 1;
	constexpr uint8 GrassWeight = 100;
	constexpr uint8 MudWeight = FWorldBuilderTerrainData::FullWeight - GrassWeight;
	Map->Terrain.GetMutableWeights(MudLayer)[Vertex] = MudWeight;
	Map->Terrain.GetMutableWeights(CityGrassLayer)[Vertex] = GrassWeight;
	Map->Terrain.GetMutableWeights(0)[Vertex] = 0;
	FWorldBuilderPaintMemory Memory;
	ChangeLandscape(Memory, Map, Desert, DesertLayers);
	ChangeLandscape(Memory, Map, Forest, ForestLayers);
	ChangeLandscape(Memory, Map, Desert, DesertLayers);
	TestEqual(TEXT("The first return restores the grass shared by the desert and city"),
	          Map->Terrain.GetWeights(DesertGrassLayer)[Vertex], GrassWeight);
	ChangeLandscape(Memory, Map, City, CityLayers);
	return TestEqual(TEXT("Returning to the city restores the original mud beneath the grass without a new brush stroke"),
	                 Map->Terrain.GetWeights(MudLayer)[Vertex], MudWeight);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilesLobbyRefreshesReplacedMapTest,
	"RTS.WorldBuilder.Attack29.FilesLobbyRefreshesReplacedMap", WorldBuilderAttack29FilesPrivate::Flags)

bool FWorldBuilderAttack29FilesLobbyRefreshesReplacedMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilesPrivate;
	const FTestFolder Folder;
	const FString Path = Folder.Path / TEXT("Switchback.rwbmap");
	const TSharedRef<FWorldBuilderDocument> Map = MakeCoopMap();
	const TArray<uint8> Earlier = Map->ToBytes();
	if (not TestTrue(TEXT("The co-op map is initially installed"), WorldBuilderMapLibrary::WriteFile(Path, Earlier)))
	{
		return false;
	}
	const FString EarlierDigest = WorldBuilderCoopMapsPrivate::GetDigest(Path);
	const FDateTime EarlierStamp = IFileManager::Get().GetTimeStamp(*Path);
	Map->Header.Description = TEXT("New briefing from the host, with a different file size.");
	const TArray<uint8> Replacement = Map->ToBytes();
	if (not TestTrue(TEXT("A different-sized revision replaces the installed file"), Earlier.Num() != Replacement.Num()
	                 && not EarlierDigest.IsEmpty() && WorldBuilderMapLibrary::WriteFile(Path, Replacement)))
	{
		return false;
	}
	IFileManager::Get().SetTimeStamp(*Path, EarlierStamp);
	if (not TestTrue(TEXT("The copied revision has the same modification time as the earlier file"),
	                 IFileManager::Get().GetTimeStamp(*Path) == EarlierStamp))
	{
		return false;
	}
	const FString CurrentDigest = WorldBuilderCoopMapsPrivate::GetDigest(Path);
	return TestTrue(TEXT("The lobby reads the replacement as a different installed map revision"),
	                not CurrentDigest.IsEmpty() && not CurrentDigest.Equals(EarlierDigest, ESearchCase::CaseSensitive));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29FilesUndoCountsRemovedRecordingTest,
	"RTS.WorldBuilder.Attack29.FilesUndoCountsRemovedRecording", WorldBuilderAttack29FilesPrivate::Flags)

bool FWorldBuilderAttack29FilesUndoCountsRemovedRecordingTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29FilesPrivate;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	const TSharedRef<FWorldBuilderDocument> Original = MakeMap();
	FWorldBuilderMissionEditor Importer;
	Importer.Begin(*Original, *Catalog, [](FWorldBuilderEdit&&) {});
	const FWorldBuilderOwnSound Recording = MakeRecording();
	FText Error;
	if (not TestTrue(TEXT("The cutting room imports the recording into the map"),
	                 Recording.Data && Importer.GetFilms().AddOwnSounds({Recording}, TOptional<float>(), Error) == 1))
	{
		return false;
	}
	const TSharedPtr<FWorldBuilderDocument> Map = Reopen(*Original);
	if (not TestTrue(TEXT("The reopened map contains the imported recording"), Map && Map->Mission.OwnSounds.Num() == 1
	                 && Map->Mission.OwnSounds[0].Data.IsValid()))
	{
		return false;
	}
	const int64 PacketBytes = Map->Mission.OwnSounds[0].Data->Packets.Num();
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Mission;
	Mission.Begin(*Map, *Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	Mission.GetFilms().RemoveOwnSound(Recording.Id);
	if (not TestTrue(TEXT("Removing the recording takes it out of the map"), Map->Mission.OwnSounds.IsEmpty()))
	{
		return false;
	}
	const int64 RetainedBytes = History.*MemoryBytesMember;
	const FWorldBuilderEdit* const Edit = History.Undo(*Map, Map->Terrain);
	if (not TestTrue(TEXT("Undo brings the removed recording back with its audio"), Edit && Map->Mission.OwnSounds.Num() == 1
	                 && Map->Mission.OwnSounds[0].Data && Map->Mission.OwnSounds[0].Data->Packets.Num() == PacketBytes))
	{
		return false;
	}
	return TestTrue(TEXT("The undo memory budget accounts for at least the retained packets of the removed recording"),
	                RetainedBytes >= PacketBytes);
}

#endif
