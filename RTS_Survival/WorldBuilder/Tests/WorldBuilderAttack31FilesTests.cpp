// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutosave.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderCoopMapsPrivate
{
	// The lobby's revision lookup takes a path, so it can use a map outside the player's library.
	FString GetDigest(const FString& FilePath);
}

namespace WorldBuilderAttack31FilesPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadMeshesMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, EditorDocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, SessionDocumentMember, UWorldBuilderSession, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderEditor>, ControllerEditorMember, AWorldBuilderController, M_Editor);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(UWorldBuilderSession&) const), KeepUnsavedChangesMember,
		AWorldBuilderController, KeepUnsavedChanges);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bPreview = false;
	constexpr bool bReleased = true;
	constexpr float FirstCloudStrength = 0.25f;
	constexpr float StrongerClouds = 0.75f;
	constexpr EWorldBuilderCloudSetting Strength = EWorldBuilderCloudSetting::Strength;

	struct FTestFolder
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WorldBuilder")
			/ (TEXT("Attack31Files-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));

		~FTestFolder()
		{
			constexpr bool bMustExist = false;
			constexpr bool bWithContents = true;
			(void)IFileManager::Get().DeleteDirectory(*Path, bMustExist, bWithContents);
		}
	};

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		constexpr int32 Quads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
		const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(TEXT("The valley"), TEXT("Highlands"),
			WorldBuilderLimits::SmallMapComponents);
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("GrassCastle"))});
		Map->LightFunction = WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::DriftingClouds);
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
		Editor.*EditorDocumentMember = Map.ToSharedPtr();
		return Editor;
	}

	void SetCloudStrength(UWorldBuilderEditor& Editor, const float Value, const bool bIsFinal)
	{
		FWorldBuilderLightFunction Function = Editor.GetDocument()->LightFunction;
		Function.Set(Strength, Value);
		Editor.SetLightFunction(Function, bIsFinal);
	}

	bool ExpectRecoveredCloudStrength(FAutomationTestBase& Test, const FTestFolder& Folder, const FGuid& MapId, const float ExpectedStrength)
	{
		FWorldBuilderRecovery NextGame(Folder.Path);
		const FWorldBuilderRecovery::FLeftCopy* const Left = NextGame.FindLeftCopy();
		if (not Test.TestTrue(TEXT("The next builder offers a recovery copy of this map"), Left && Left->Document->Header.Id == MapId))
		{
			return false;
		}
		return Test.TestEqual(TEXT("Restoring the copy shows the cloud strength the player left"),
			Left->Document->LightFunction.Get(Strength), ExpectedStrength);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31FilesQuitDuringFirstEditTest,
	"RTS.WorldBuilder.Attack31.FilesQuitDuringFirstEdit", WorldBuilderAttack31FilesPrivate::Flags)

bool FWorldBuilderAttack31FilesQuitDuringFirstEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31FilesPrivate;
	const FTestFolder Folder;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	Map->LightFunction.Set(Strength, FirstCloudStrength);
	UWorldBuilderEditor& Editor = BindEditor(Map);
	AWorldBuilderController& Controller = *NewObject<AWorldBuilderController>(GetTransientPackage());
	Controller.*ControllerEditorMember = &Editor;
	UWorldBuilderSession& Session = *NewObject<UWorldBuilderSession>(NewObject<UGameInstance>(GetTransientPackage()));
	Session.*SessionDocumentMember = Map.ToSharedPtr();
	Session.UseRecoveryFolder(Folder.Path);

	TestFalse(TEXT("Opening the map leaves it clean"), Editor.GetHasUnsavedChanges());
	SetCloudStrength(Editor, StrongerClouds, bPreview);
	if (not TestTrue(TEXT("The player's first drag shows stronger clouds while the slider is still held"),
	                 Editor.GetIsChanging() && Map->LightFunction.Get(Strength) == StrongerClouds))
	{
		return false;
	}
	(Controller.*KeepUnsavedChangesMember)(Session);
	Session.Deinitialize();
	return ExpectRecoveredCloudStrength(*this, Folder, Map->Header.Id, StrongerClouds);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31FilesLongSliderRoundTripRecoveryTest,
	"RTS.WorldBuilder.Attack31.FilesLongSliderRoundTripRecovery", WorldBuilderAttack31FilesPrivate::Flags)

bool FWorldBuilderAttack31FilesLongSliderRoundTripRecoveryTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31FilesPrivate;
	const FTestFolder Folder;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	UWorldBuilderEditor& Editor = BindEditor(Map);
	FWorldBuilderRecovery Recovery(Folder.Path);
	FWorldBuilderAutosave Autosave;
	constexpr double Start = 0.0;
	constexpr double Frame = 0.125;
	constexpr double Interval = FWorldBuilderAutosave::IntervalSeconds;
	constexpr double LongHold = Interval + Interval;

	SetCloudStrength(Editor, FirstCloudStrength, bReleased);
	if (not TestTrue(TEXT("The first cloud change is committed and awaits a recovery copy"), Editor.GetHasUnsavedChanges()))
	{
		return false;
	}
	const uint32 Revision = Editor.GetHistory().GetRevision();
	Autosave.Tick(Editor, Recovery, Start);
	SetCloudStrength(Editor, StrongerClouds, bPreview);
	Autosave.Tick(Editor, Recovery, Interval);
	Autosave.Tick(Editor, Recovery, LongHold);
	Recovery.FinishWriting();
	SetCloudStrength(Editor, FirstCloudStrength, bReleased);
	TestEqual(TEXT("Returning the slider to its starting value creates no undo step"), Editor.GetHistory().GetRevision(), Revision);
	Autosave.Tick(Editor, Recovery, LongHold + Frame);
	Autosave.Tick(Editor, Recovery, LongHold + Frame + Interval);
	Recovery.Abandon();
	return ExpectRecoveredCloudStrength(*this, Folder, Map->Header.Id, FirstCloudStrength);
}

#endif
